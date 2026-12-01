// nbd 部分发送缺陷（缺上游 8337b029f788）的最小复现，不依赖任何外部 NBD 工具。
//
// 做法：进程内用 socketpair 起一个内存后端的 NBD 服务端（多条连接），用 ioctl 把一个空闲的
// /dev/nbdN 接上；若干写线程对设备做大块缓冲写 + fsync，另一个线程不停给写线程发信号。
// 客户端一侧的 socket 发送缓冲区设得很小、服务端读得慢，让请求经常发到一半就要等缓冲区，
// 这时信号到达，驱动走 "was_interrupted" 分支。缺修复的内核上会出现 "Double reply" 和
// "Connection timed out"，写线程的某次 I/O 卡住到超时。
//
// 编译：gcc -O2 -pthread -o nbd_partial_repro nbd_partial_repro.c
// 运行：root；./nbd_partial_repro [秒数，默认 120] [设备号，-1 或不给则自动选最大的空闲设备] [发信号 1/0，默认 1]
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <linux/nbd.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <endian.h>

#define NCONN 4
#define NWRITERS 8
#define DEV_SIZE (256ULL << 20)
#define IO_SIZE (1 << 20)
#define TIMEOUT_S 10

static char *backing;
static int dev_fd = -1, nbd_index = -1;
static volatile int stop;
static pthread_t writers[NWRITERS];
static long ios, slow_ios, io_errors;
static double max_io_s;
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;

static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

static int read_full(int fd, void *buf, size_t n) {
    char *p = buf;
    while (n) {
        ssize_t r = read(fd, p, n);
        if (r <= 0) {
            if (r < 0 && errno == EINTR) continue;
            return -1;
        }
        p += r;
        n -= r;
    }
    return 0;
}

static int write_full(int fd, const void *buf, size_t n) {
    const char *p = buf;
    while (n) {
        ssize_t r = write(fd, p, n);
        if (r <= 0) {
            if (r < 0 && errno == EINTR) continue;
            return -1;
        }
        p += r;
        n -= r;
    }
    return 0;
}

// 服务端：一条连接一个线程。读数据时每次只读 64 KiB 并稍停，让客户端的发送缓冲区经常是满的。
static long bad_headers;

static void *server(void *arg) {
    int fd = (int)(intptr_t)arg;
    struct nbd_request rq;
    struct nbd_reply rp = {.magic = htobe32(NBD_REPLY_MAGIC)};
    for (;;) {
        if (read_full(fd, &rq, sizeof(rq))) return NULL;
        uint32_t type = be32toh(rq.type) & 0xffff, len = be32toh(rq.len);
        uint64_t from = be64toh(rq.from);
        if (be32toh(rq.magic) != NBD_REQUEST_MAGIC || from + len > DEV_SIZE) {
            // 请求流错位：驱动把一个请求只发了一部分，之后又从别处接着发
            __sync_fetch_and_add(&bad_headers, 1);
            fprintf(stderr, "  服务端：连接 fd %d 收到不合法的请求头（magic 0x%08x，from %llu，len %u），请求流已错位，关闭这条连接\n",
                    fd, be32toh(rq.magic), (unsigned long long)from, len);
            close(fd);
            return NULL;
        }
        memcpy(rp.handle, rq.handle, sizeof(rp.handle));
        rp.error = 0;
        if (type == NBD_CMD_DISC) return NULL;
        if (type == NBD_CMD_WRITE) {
            for (uint32_t off = 0; off < len;) {
                uint32_t n = len - off < 65536 ? len - off : 65536;
                if (read_full(fd, backing + from + off, n)) return NULL;
                off += n;
                usleep(50);
            }
        }
        if (write_full(fd, &rp, sizeof(rp))) return NULL;
        if (type == NBD_CMD_READ && write_full(fd, backing + from, len)) return NULL;
    }
}

static void *do_it(void *arg) {
    (void)arg;
    ioctl(dev_fd, NBD_DO_IT);
    return NULL;
}

static void on_sig(int s) { (void)s; }

static void *writer(void *arg) {
    int id = (int)(intptr_t)arg;
    char path[64];
    snprintf(path, sizeof(path), "/dev/nbd%d", nbd_index);
    // 不用 O_DIRECT：O_DIRECT 的请求由块层转给 kblockd 的 kworker 发送，kworker 不收信号。
    // 缓冲写之后 fsync，脏页回写的请求在调用 fsync 的线程里发出，这正是出事时的路径。
    int fd = open(path, O_RDWR);
    if (fd < 0) { perror("open writer"); return NULL; }
    void *buf;
    if (posix_memalign(&buf, 4096, IO_SIZE)) return NULL;
    memset(buf, id, IO_SIZE);
    unsigned seed = id * 7919;
    while (!stop) {
        off_t off = (off_t)(rand_r(&seed) % (DEV_SIZE / IO_SIZE)) * IO_SIZE;
        double t0 = now();
        int bad = pwrite(fd, buf, IO_SIZE, off) != IO_SIZE;
        bad |= fsync(fd) != 0;
        double dt = now() - t0;
        pthread_mutex_lock(&mu);
        ios++;
        if (bad) {
            io_errors++;
            if (io_errors <= 3) fprintf(stderr, "  写线程 %d：I/O 出错：%s\n", id, strerror(errno));
        }
        if (dt > TIMEOUT_S / 2.0) slow_ios++;
        if (dt > max_io_s) max_io_s = dt;
        pthread_mutex_unlock(&mu);
        if (bad && io_errors > 20) break;
    }
    close(fd);
    free(buf);
    return NULL;
}

static int pick_device(void) {
    for (int i = 511; i >= 0; i--) {
        char p[64];
        struct stat st;
        snprintf(p, sizeof(p), "/sys/block/nbd%d", i);
        if (stat(p, &st)) continue;
        snprintf(p, sizeof(p), "/sys/block/nbd%d/pid", i);
        if (stat(p, &st) == 0) continue;  // 有人在用
        snprintf(p, sizeof(p), "/sys/block/nbd%d/size", i);
        FILE *f = fopen(p, "r");
        long long sz = -1;
        if (f) { if (fscanf(f, "%lld", &sz) != 1) sz = -1; fclose(f); }
        if (sz == 0) return i;
    }
    return -1;
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    int secs = argc > 1 ? atoi(argv[1]) : 120;
    long started = (long)time(NULL);
    nbd_index = argc > 2 && atoi(argv[2]) >= 0 ? atoi(argv[2]) : pick_device();
    int send_signals = argc > 3 ? atoi(argv[3]) : 1;  // 0：对照组，不发信号
    if (nbd_index < 0) { fprintf(stderr, "没有空闲的 nbd 设备（先 modprobe nbd）\n"); return 1; }
    char path[64];
    snprintf(path, sizeof(path), "/dev/nbd%d", nbd_index);
    backing = calloc(1, DEV_SIZE);
    dev_fd = open(path, O_RDWR);
    if (!backing || dev_fd < 0) { perror(path); return 1; }

    struct sigaction sa = {.sa_handler = on_sig, .sa_flags = SA_RESTART};
    sigaction(SIGUSR1, &sa, NULL);
    signal(SIGPIPE, SIG_IGN);  // 内核关掉连接后服务端再写会收到 SIGPIPE

    if (ioctl(dev_fd, NBD_SET_BLKSIZE, 4096UL) || ioctl(dev_fd, NBD_SET_SIZE_BLOCKS, DEV_SIZE / 4096) ||
        ioctl(dev_fd, NBD_SET_TIMEOUT, (unsigned long)TIMEOUT_S) ||
        ioctl(dev_fd, NBD_SET_FLAGS, (unsigned long)(NBD_FLAG_HAS_FLAGS | NBD_FLAG_SEND_FLUSH | NBD_FLAG_CAN_MULTI_CONN))) {
        perror("ioctl setup");
        return 1;
    }
    pthread_t srv[NCONN], doit;
    for (int i = 0; i < NCONN; i++) {
        int sv[2];
        if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv)) { perror("socketpair"); return 1; }
        int small = 4096;
        setsockopt(sv[0], SOL_SOCKET, SO_SNDBUF, &small, sizeof(small));
        setsockopt(sv[1], SOL_SOCKET, SO_RCVBUF, &small, sizeof(small));
        if (ioctl(dev_fd, NBD_SET_SOCK, (unsigned long)sv[0])) { perror("NBD_SET_SOCK"); return 1; }
        pthread_create(&srv[i], NULL, server, (void *)(intptr_t)sv[1]);
    }
    pthread_create(&doit, NULL, do_it, NULL);
    sleep(1);

    printf("设备 %s，%d 条连接，%d 个写线程，每次 %d KiB 缓冲写 + fsync，%s，跑 %d 秒\n",
           path, NCONN, NWRITERS, IO_SIZE >> 10, send_signals ? "每 200 微秒给每个写线程发一次 SIGUSR1" : "对照组：不发信号", secs);
    for (int i = 0; i < NWRITERS; i++) pthread_create(&writers[i], NULL, writer, (void *)(intptr_t)i);

    double end = now() + secs, last = now();
    while (now() < end) {
        if (send_signals)
            for (int i = 0; i < NWRITERS; i++) pthread_kill(writers[i], SIGUSR1);
        usleep(200);
        if (now() - last >= 10) {
            last = now();
            pthread_mutex_lock(&mu);
            printf("  已跑 %3.0f 秒：I/O %ld 次，超过 %d 秒的 %ld 次，最慢 %.1f 秒，出错 %ld 次\n",
                   secs - (end - now()), ios, TIMEOUT_S / 2, slow_ios, max_io_s, io_errors);
            pthread_mutex_unlock(&mu);
            fflush(stdout);
        }
    }
    stop = 1;
    for (int i = 0; i < NWRITERS; i++) pthread_kill(writers[i], SIGUSR1);
    for (int i = 0; i < NWRITERS; i++) pthread_join(writers[i], NULL);
    ioctl(dev_fd, NBD_DISCONNECT);
    ioctl(dev_fd, NBD_CLEAR_SOCK);
    printf("结束：I/O %ld 次，超过 %d 秒的 %ld 次，最慢 %.1f 秒，出错 %ld 次；服务端收到不合法请求头 %ld 次\n", ios,
           TIMEOUT_S / 2, slow_ios, max_io_s, io_errors, bad_headers);
    printf("内核日志里本设备的 Double reply / 超时行：\n");
    fflush(stdout);
    char cmd[640];
    snprintf(cmd, sizeof(cmd),
             "journalctl -k --since @%ld --no-pager -o short-precise | grep -E 'nbd%d: (Double reply|Unexpected reply|Connection timed out|Dead connection|Send data failed|Send control failed)'"
             " | awk '{m=$0; sub(/.*nbd[0-9]+: /, \"\", m); sub(/ *\\(.*|,.*/, \"\", m); n[m]++; if (k++ < 8) print} END {for (x in n) print \"  合计 \" x \": \" n[x]}'",
             started, nbd_index);
    return system(cmd) < 0;
}
