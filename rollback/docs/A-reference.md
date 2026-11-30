# 附录 A · 术语、代码地图、文件格式与速查

## 本章目标

本附录是全书的查询入口，不用从头读。需要时能在这里查到：

1. 两套用到的术语，以及它们在哪一章展开（§1）；
2. 两套的文件格式、运行时目录和 `state.json`（§2）；
3. SDK 方法、RPC 与 Firecracker、内核接口（§3）；
4. 不变量速查（§4）；
5. 进程级每个机制的代码在哪里，位置以 `criu-rollback-dev@bc3cce913` 为准（§5；沙箱级的代码地图在[第 58 章](58-development.md) §5）；
6. 进程级结果文件里的开发期名字对应本书的什么说法（§6），进程级的 28 个提交（§7）；
7. 合并前的旧章号对应现在的哪一章（§8）。

沙箱级的实现推导与代码阅读顺序见第二篇和[第 58 章](58-development.md)。进程级的开关与计时键见 [53](53-configuration-and-observability.md)，错误码与异常见 [25](25-failure-semantics.md)，已知限制见 [27](27-known-limits.md)，问题编号见[附录 D](D-issue-resolution.md)。

**路径简写**（进程级各章通用，在这里声明一次）：`ckpt/` = `packages/gsd/internal/services/checkpoint/`。
内核补丁只引"补丁文件名 + 函数名"，不引补丁文件的行号（合并后的补丁行号没有意义）。

## 1. 术语表

两套共用 checkpoint、restore、增量、全量这些词，但落到实现上含义不同：沙箱级的“增量”指一个纪元里写过的 guest 内存页，进程级的“增量”指 CRIU 按 soft-dirty 只写改过的进程内存页；沙箱级的“层”是根盘的封存层文件，进程级的“层”是 overlayfs 的 lower 目录。下面 1.1～1.5 是沙箱级与原生快照的术语，1.6～1.8 是进程级的术语，同一个词在两边各有一行时以所在小节为准。

### 1.1 沙箱级的概念

| 术语 | 英文 / 标识 | 一句话 | 详见 |
|---|---|---|---|
| **checkpoint** | checkpoint | 沙箱某一时刻的状态记录，也指拍它的操作（与 restore 成对）。RPC 名是 `CreateCheckpoint`，SDK 方法名是 `create` | [第 45 章](45-sdk-quickstart.md)、[第 6 章](06-memory-diff-tree.md) |
| **restore / 回滚** | restore / rollback | 把活着的沙箱原地退回某个 checkpoint，沙箱 ID 与 FC 进程不变 | [第 9 章](09-in-place-rollback.md) |
| **纪元** | epoch | 两次"脏页跟踪被重置"之间的时间段 | [第 6 章](06-memory-diff-tree.md) |
| **纪元位图 / 侧车** | `E_x`、`mem_bitmap`、sidecar | 记录一个纪元里写过哪些页 | [第 6 章](06-memory-diff-tree.md)、[第 8 章](08-firecracker-contract.md) |
| **差分树** | diff tree | 以 `ParentID` 组织的 checkpoint 树 | [第 6 章](06-memory-diff-tree.md) |
| **基准** | base | 下一个 checkpoint 的父节点；每沙箱一个 | [第 6 章](06-memory-diff-tree.md) |
| **回滚集** | revert set | restore 时需要写回的页集合：从基准到目标路径上各纪元位图的并集，去掉最近公共祖先以上的部分 | [第 6 章](06-memory-diff-tree.md) |
| **物化** | materialize | 把回滚集在目标时刻的内容聚成一个稀疏文件，连同位图交给 FC | [第 6 章](06-memory-diff-tree.md) |
| **全量根** | full root | 树根存完整内存，使整棵树自足；它的回滚因子恒为全 1 | [第 6 章](06-memory-diff-tree.md) |
| **隐藏条目** | hidden entry | 在树里、不在 API 里的条目：被删但仍有后代要经过它解析 | [第 6 章](06-memory-diff-tree.md)、[第 11 章](11-failures-and-invariants.md) |
| **合并** | fold / compact | 隐藏、非基准、恰有一个子节点的条目并入它的子节点：子节点接管它的父节点，回滚集取并集，内容以子节点为准，rootfs 层成对合并。在 delete 结尾同步执行，由 `CHECKPOINT_COMPACT` 控制 | [第 6 章](06-memory-diff-tree.md)、[第 7 章](07-disk-layering.md) |
| **条目数上界** | 2V + 1 | 合并追平后，一个沙箱的条目数不超过 2 × 可见数 + 1 | [第 6 章](06-memory-diff-tree.md) |
| **字节配额** | `CHECKPOINT_MAX_BYTES_PER_SANDBOX` | 每沙箱 checkpoint 占用磁盘实际块数的上限，默认关；超限拒绝 checkpoint（reason `checkpoint_bytes_limit`），restore 不受限 | [第 51 章](51-configuration-and-capacity.md)、[第 47 章](47-api-semantics.md) |
| **层引用计数** | layer refs | 每个封存层被多少个已发布视图和活账本引用；最后一个引用消失时回收该层 | [第 7 章](07-disk-layering.md) |
| **断链** | broken chain | 纪元丢失，此后下一次 checkpoint 是新的全量根 | [第 11 章](11-failures-and-invariants.md) |
| **封存** | seal | 把活写层原地变成只读层，零数据搬运 | [第 7 章](07-disk-layering.md) |
| **封存层** | sealed layer，`layer-<uuid>` | 封存后的只读层文件 | [第 7 章](07-disk-layering.md) |
| **视图** | rootfs view | 某个 checkpoint 的磁盘由哪些层按什么顺序叠成 | [第 7 章](07-disk-layering.md) |
| **块归属索引** | `LayerStack` | 每块由哪一层提供的数组，读一块只查一次，与层数无关 | [第 7 章](07-disk-layering.md) |
| **合并 header** | merged header | "模板映射 + 各封存层恒等映射"的序列化结果 | [第 7 章](07-disk-layering.md) |
| **提交点** | commit point | 回滚中开始改 guest 状态的那一刻 | [第 9 章](09-in-place-rollback.md) |
| **撕裂** | torn / `Faulted` | 虚机介于两个时刻之间，只能重建沙箱 | [第 11 章](11-failures-and-invariants.md) |
| **账本污染** | poisoned | 账本与活的层栈不一致，此后拒绝服务直到下一次成功 restore | [第 7 章](07-disk-layering.md) |
| **冻结窗口** | freeze window | 虚机从暂停到恢复的时间；业务感受到的停顿，不用来判定达标 | [第 2 章](02-background.md)、[第 32 章](32-test-methodology.md) |

### 1.2 平台与底层

| 术语 | 全称 | 一句话 | 详见 |
|---|---|---|---|
| **microVM** | —— | 保留硬件隔离、设备模型砍到最小的虚拟机 | [第 2 章](02-background.md) |
| **Firecracker** | —— | AWS 开源的 microVM 监控器 | [第 2 章](02-background.md) |
| **HDBSS** | Hardware Dirty state tracking Structure | ARMv9.5 的硬件脏页跟踪，950 上有，920B 上没有 | [第 5 章](05-dirty-tracking-and-hdbss.md) |
| **kvm-wp** | —— | KVM 软件写保护脏页跟踪，每个干净页第一次写陷出一次 | [第 5 章](05-dirty-tracking-and-hdbss.md) |
| **Stage-2** | —— | KVM 管理的第二层地址翻译（IPA → 宿主物理） | [第 5 章](05-dirty-tracking-and-hdbss.md) |
| **DBM** | Dirty Bit Modifier | 页表项上让硬件自己标脏的位 | [第 5 章](05-dirty-tracking-and-hdbss.md) |
| **VHE** | Virtualization Host Extensions | ARM 虚拟化宿主扩展，HDBSS 要求它 | [第 5 章](05-dirty-tracking-and-hdbss.md) |
| **UFFD** | userfaultfd | 用户态处理缺页的内核机制 | [第 2 章](02-background.md) |
| **NBD** | Network Block Device | 把用户态对象暴露成内核块设备 | [第 7 章](07-disk-layering.md) |
| **VMGenID** | VM Generation ID | ACPI 设备，代号变化告诉 guest"你被恢复了" | [第 10 章](10-device-network-time.md) |
| **conntrack** | connection tracking | 宿主内核的连接跟踪表，restore 时要清掉沙箱地址的条目 | [第 10 章](10-device-network-time.md) |
| **稀疏文件** | sparse file | 未写过的区间不占物理块 | [第 6 章](06-memory-diff-tree.md) |
| **MADV_POPULATE** | `MADV_POPULATE_READ` / `MADV_POPULATE_WRITE` | 在系统调用里预先把映射的页缺进来，Linux 5.14+ | [第 12 章](12-state-and-lifecycle.md) |
| **STW** | stop-the-world | Go GC 暂停所有 goroutine 的阶段 | [第 12 章](12-state-and-lifecycle.md) |

### 1.3 e2b 的概念

| 术语 | 一句话 | 详见 |
|---|---|---|
| **template** | 沙箱的出厂状态，构建产出一份可反复加载的快照 | [第 2 章](02-background.md) |
| **sandbox** | 一个运行中的沙箱实例 | [第 2 章](02-background.md) |
| **envd** | guest 里执行命令、读写文件的守护进程 | [第 2 章](02-background.md) |
| **orchestrator** | 宿主上管沙箱生命周期、网络、存储、代理的进程 | [第 4 章](04-architecture-and-flow.md) |
| **client-proxy** | 集群入口代理，把客户端请求转给所在节点的 orchestrator | [第 4 章](04-architecture-and-flow.md) |
| **hyperloop** | orchestrator 在宿主上给每个沙箱提供的 HTTP 服务，guest 经 `192.0.2.1:80` 访问（宿主侧端口 5010）；不限入口网卡的 80 → 3002 转发规则会劫持这条链路 | [附录 C §6](C-evolution-and-cases.md#6-80-端口的转发规则劫持-hyperloop-请求) |
| **SandboxID / ExecutionID / LifecycleID** | 三个不同层次的身份标识 | [第 29 章](29-native-snapshot.md) |

### 1.4 测试与测量

| 术语 | 一句话 | 详见 |
|---|---|---|
| **静默失效** | 断言全过、内容全对，坏的是成本、覆盖范围或判据本身 | [第 32 章](32-test-methodology.md) |
| **`mem_mode` / `memMode`** | 服务端每次 checkpoint 回报本次是 `full` 还是 `incremental`；除了沙箱的第一个，出现 `full` 就是有问题 | [第 52 章](52-observability.md)、[第 32 章](32-test-methodology.md) |
| **条件标签** | 一个耗时或体积数字必须随身携带的机型、脏页后端、产物盘、模板规格、二进制、脚本参数 | [第 32 章](32-test-methodology.md) |
| **名义改动量 / 档位** | 基准里每次迭代请求改多少（内存:文件 = 3:1），判定表按它分档 | [第 32 章](32-test-methodology.md) |
| **时机成本** | "写完立刻拍"减"`sync` 后再拍"，回写争用的代价，不是快照机制的代价 | [第 32 章](32-test-methodology.md) |
| **浅集 / 深集** | restore 回退一步与回到链根两种形态，把回滚集大小和链深拆开 | [第 32 章](32-test-methodology.md) |
| **底噪** | 冻结窗口采样器自身的间隔抖动；冻结值不高于 2 倍底噪时不作数 | [第 32 章](32-test-methodology.md) |
| **工作集**（对比脏页） | 被碰过的页集；脏页是被写过的页集。把读也算脏时增量退化成工作集 | [第 5 章](05-dirty-tracking-and-hdbss.md)、[第 30 章](30-native-precise-increment.md) |
| **`REFUSED` / `BROKEN`** | 兼容矩阵的两种非 OK 判定：前者是安全的拒绝（边界），后者是真问题 | [第 32 章](32-test-methodology.md) |
| **真实链深** | 沿 `parent_id` 走到根的最大深度，含隐藏条目 | [第 32 章](32-test-methodology.md) |
| **上限 60 / 滚动保留 10** | 长跑的两种常规负载：服务端数量上限 60；客户端只保留最新 10 个、删最旧。另有只用来找问题、耗时不进判定的无上限压测 | [第 32 章](32-test-methodology.md)、[第 42 章](42-concurrency-and-longrun.md) |
| **走平** | 长跑中资源量（占盘、目录数、真实链深等）在最后 15 min 的最小二乘斜率接近 0；只看终值不算 | [第 32 章](32-test-methodology.md) |

### 1.5 原生快照的精确增量

这一组术语属于 e2b 原生 pause 路径上的修复（第四篇），不是 checkpoint / restore 的一部分；写法以 [第 30 章](30-native-precise-increment.md)–[第 31 章](31-native-cooperation-and-cost.md) 为准。

| 术语 | 英文 / 标识 | 一句话 | 详见 |
|---|---|---|---|
| **判 / 存 / 填** | ① ② ③ | 原生 pause 内存增量的三层：① 判（这一代导出哪些页）、② 存（按 header 的 `BlockSize` 把页存进紧凑差分，header 记映射链）、③ 填（恢复时 uffd 按 guest 页缺页，从映射链取内容填进去） | [第 30 章](30-native-precise-increment.md) |
| **驻留即脏** | resident-page criterion | 原生 pause 修复前的脏页判据"页驻留（mincore）且 uffd 写保护位未置"在 arm64 上塌缩成"驻留过就算脏"：arm64 6.6 没有 uffd 写保护，ARM 适配补丁注释掉了填页时的写保护，于是读进来的页也算脏、增量退化成工作集。修复后它仍是所有退路的落脚点 | [第 30 章](30-native-precise-increment.md)、[第 5 章](05-dirty-tracking-and-hdbss.md) |
| **2 MiB 归并地板** | —— | 只把判据换成 4 KiB 写跟踪位图、差分块仍是 2 MiB 时，每代零散的本底写被归并到 2 MiB 块后留下的、与改动量无关的导出量下限 | [第 30 章](30-native-precise-increment.md) |
| **粒度锁** | `BlockSize` == guest 页 | 把三层钉在 2 MiB 上的链条：guest 内存由 2 MiB 大页背衬 → uffd 只能按 2 MiB 填 → 起沙箱时硬检查"页大小等于块大小" → header 块大小逐代继承 | [第 30 章](30-native-precise-increment.md) |
| **写跟踪差分** | 4 KiB 写跟踪差分；"4 KiB 存、2 MiB 拼" | 修复后的原生增量：① 判据换成 Firecracker 的写跟踪位图（`save-dirty-bitmap`），② header 块大小降到 4 KiB，③ 缺页仍按 2 MiB，内容从 4 KiB 映射拼回；Firecracker 零改动 | [第 30 章](30-native-precise-increment.md) |
| **三级取源** | `block.ReadPage` | 一次 2 MiB 缺页取内容的三条路：块等于页走原来的 `Slice`；单个映射覆盖整页时直接返回那一代的切片（零拷贝）；跨代的块才从缓冲池取 2 MiB、按 4 KiB 拼 | [第 30 章](30-native-precise-increment.md) |
| **自启动以来脏页集** | `DirtySinceBoot`；累积位图 | 每虚机一份：在 checkpoint、restore 让 Firecracker 清零写跟踪位图之前，把即将被忘掉的位图并进来；原生 pause 时并回写跟踪位图，保证导出 guest 启动以来写过的每一页。有任何一份并不进去就整个标为不可信 | [第 30 章](30-native-precise-increment.md)、[第 6 章](06-memory-diff-tree.md) |
| **退路（四道门）** | `tracked` / `tracked+accumulated` / `resident` | 跟踪没开、脏页集不可信、Firecracker 没有 `save-dirty-bitmap` 端点、并入时几何不符，任一成立就退回驻留判据；pause 日志写明本次导出依据是三者中的哪一种 | [第 30 章](30-native-precise-increment.md) |
| **宁可多导，不可少导** | —— | 判据改动的安全方向：多导一页只费时间与空间，少导一页会让恢复出的 guest 内存由两个时刻拼成，而 pause 本身报成功 | [第 30 章](30-native-precise-increment.md) |



### 1.6 进程级的概念

| 术语 | 英文 / 标识 | 一句话 | 详见 |
|---|---|---|---|
| **gsd** | Guest Sandbox Daemon | guest 内以 root 运行的守护进程，监听 49984，提供四个 RPC 和 `/health` | [13](13-problem-and-scope.md)、[16](16-architecture.md) |
| **checkpoint** | checkpoint | 沙箱某一时刻"用户进程 + 根文件系统"的记录，也指拍它的操作；RPC 名 `CreateCheckpoint`，SDK 方法名 `create()` | [22](22-checkpoint.md) |
| **restore / 回滚** | restore | 在沙箱不停机的前提下，把用户进程和根文件系统退回某个 checkpoint | [23](23-restore.md) |
| **进程级 / 沙箱级** | — | 本书的两套快照回滚：进程级是第三篇的方案（guest 内 gsd 用 CRIU 加 overlayfs 热切层）；沙箱级是第二篇的方案（宿主 orchestrator 加分叉 Firecracker 的整机原地回滚） | [44](44-sandbox-vs-process-level.md) |
| **用户进程树** | process tree | uid 1000 的一个进程连同它的全部子孙；CRIU 一次 dump 或 restore 的单位 | [21](21-process-trees.md) |
| **根** | root（pid） | 一棵用户进程树的最上面那个进程：uid 1000、父进程不是用户进程、祖先里没有别的根 | [21](21-process-trees.md) |
| **范围外进程** | — | 不被 gsd 冻结或杀掉的进程：PID 1、envd、gsd 自己、root 起的服务 | [13](13-problem-and-scope.md)、[20](20-overlay-cache-and-reclaim.md) |
| **层** | layer | overlay 的一个只读目录（lower）；gsd 管理的层在 `/overlay/layers/L<n>` | [16](16-architecture.md)、[18](18-overlay-hot-switch.md) |
| **upper / work** | upperdir / workdir | overlay 当前可写的目录，以及与它配对、供 copy-up 等操作周转用的目录 | [18](18-overlay-hot-switch.md)、[19](19-overlay-switch-consistency.md) |
| **层栈** | layer stack | 当前（或某个 checkpoint 记录的）自上而下的一组层 | [18](18-overlay-hot-switch.md) |
| **切换** | hot switch | 一次热切层 ioctl（`OVL_IOCTL_CHECKPOINT`） | [18](18-overlay-hot-switch.md) |
| **下沉** | sink | checkpoint 时把当前 upper 原地变成最上面一个层、换上空的新 upper | [18](18-overlay-hot-switch.md) |
| **自动加入的最上层** | auto lower | checkpoint 模式下内核自动把旧 upper 作为第一个 lower，gsd 不必（也不能）再传一次 | [18](18-overlay-hot-switch.md) |
| **时间线 / 被丢弃的时间线** | timeline | 一段连续的历史；restore 丢弃的是"目标 checkpoint 之后到 restore 那一刻"的那一段 | [20](20-overlay-cache-and-reclaim.md) |
| **提交点** | commit point | 一个操作里开始做不可逆修改的那一刻。gsd 的 restore 是"杀进程"；内核 ioctl 是"发布新层栈" | [25](25-failure-semantics.md)、[19](19-overlay-switch-consistency.md) |
| **degraded** | degraded | gsd 的三类受限状态，`/health` 的 body 里给出原因 | [25](25-failure-semantics.md) |
| **隐藏的 checkpoint** | deleted（标记） | 已被删除、但还有增量子节点依赖其镜像的 checkpoint：list 不返回，镜像保留到子节点删完 | [26](26-state-concurrency-capacity.md) |
| **增量 / 全量** | incremental / full dump | CRIU 只写上次 dump 之后脏的页 / 写全部页 | [14](14-criu-and-incremental-memory.md) |
| **父镜像** | parent image | 一棵树的增量 dump 所依赖的上一份镜像（上一个 checkpoint 里同一棵树的目录） | [22](22-checkpoint.md)、[26](26-state-concurrency-capacity.md) |
| **假全量** | — | 名义上是增量、实际写出接近全量的镜像（THP 或 VMA 合并造成） | [14](14-criu-and-incremental-memory.md) |
| **snapshot store** | `/var/lib/gsd/snapshots` | 放 CRIU 镜像和 `state.json` 的 2 GiB tmpfs，占 guest 内存 | [16](16-architecture.md)、[26](26-state-concurrency-capacity.md) |
| **注入** | injection | 建模板时 orchestrator 把 gsd、gsd.service、overlay-init 放进模板并自检 | [17](17-guest-boot-and-injection.md) |
| **模板固化** | — | 模板快照里带着建模板时的内核、gsd、overlay-init；换其中任何一样都要重建模板 | [17](17-guest-boot-and-injection.md)、[附录 F](F-regression-case.md) |
| **冻结窗口** | `stopped_ms` | 用户进程从被停住到被放开的时间；多树时从第一棵 dump 完算起 | [24](24-end-to-end.md)、[53](53-configuration-and-observability.md) |

### 1.7 进程级的内核侧（overlayfs 热切层）

| 术语 | 标识 | 一句话 | 详见 |
|---|---|---|---|
| **copy-up** | — | 修改只在 lower 里的文件前，先把它拷到 upper | [19](19-overlay-switch-consistency.md) |
| **whiteout** | 0/0 字符设备 | upper 里表示"这个名字被删了"的占位项；内核会在 work 目录里缓存一个共享的 | [19](19-overlay-switch-consistency.md)、[20](20-overlay-cache-and-reclaim.md) |
| **opaque 目录** | — | 盖在 whiteout 上重建的目录，不与下层同名目录合并 | [20](20-overlay-cache-and-reclaim.md) |
| **后端状态** | `__upperdentry`、`lowerpath`、`ovl_entry`、`realfile` | overlay 的 inode、dentry、打开文件所记录的"背后是哪个真实文件" | [19](19-overlay-switch-consistency.md) |
| **层数组** | `ofs->layers` | 文件系统级的各层描述，每层一个私有 mount | [19](19-overlay-switch-consistency.md) |
| **trap inode** | `ovl_get_trap_inode` | 陷阱 inode。overlay 在自己的 inode 缓存里给层根目录、work 目录放的占位项，用来发现层嵌套（命中返回 `ELOOP`） | [19](19-overlay-switch-consistency.md)、[20](20-overlay-cache-and-reclaim.md) |
| **inode 哈希键** | — | overlay inode 在缓存里的键，是它背后某个真实 inode 的内存地址 | [19](19-overlay-switch-consistency.md) |
| **代数** | `checkpoint_gen` | 层栈每切换一次加一；inode 上记着它最后一次被确认时的代数 | [18](18-overlay-hot-switch.md) |
| **计划** | `struct ovl_ckpt_item` | ioctl 在提交点之前为每个受影响的缓存 inode 备好的改写项 | [19](19-overlay-switch-consistency.md) |
| **promote** | — | 提升。checkpoint 时把一个有 upper 的 inode 改成"以原 upper 为 lower"的 inode | [18](18-overlay-hot-switch.md)、[19](19-overlay-switch-consistency.md) |
| **detach** | `OVL_DETACHED` | restore 时把一个有 upper 的非目录 inode 从哈希里摘出，保留数据，只对还拿着它的进程可见 | [19](19-overlay-switch-consistency.md) |
| **陈旧** | `OVL_E_STALE` | 被 restore 丢弃的 dentry（及经它查出来的一切）；只读可见，修改返回 `ESTALE` | [20](20-overlay-cache-and-reclaim.md) |
| **复活** | `ovl_splice_alias` | restore 后一次新的 lookup 把被钉住的旧目录 dentry 接回当前时间线 | [20](20-overlay-cache-and-reclaim.md) |
| **延迟释放** | `ovl_defer_put` | 被换下的引用不当场释放，等下一次 ioctl 拿到写锁后再放 | [19](19-overlay-switch-consistency.md) |

### 1.8 CRIU 与内存

| 术语 | 标识 | 一句话 | 详见 |
|---|---|---|---|
| **CRIU** | `/usr/sbin/criu` | 用户态的进程 checkpoint/restore 工具；本方案固定用基础镜像里源码编译的 4.2.1 | [14](14-criu-and-incremental-memory.md) |
| **soft-dirty** | `PTE_SOFT_DIRTY` | 页表项上的"上次清零之后被写过"标志，增量 dump 靠它；arm64 上由补丁 0002 提供，补丁 0004 改由硬件脏位记录写入 | [14](14-criu-and-incremental-memory.md) |
| **DBM** | `PTE_DBM`（即 `PTE_WRITE`） | arm64 的硬件脏位管理：可写而干净的页被写时，处理器自己把它记成脏，不缺页；补丁 0004 让 soft-dirty 用上它，开关 `soft_dirty_dbm` | [14](14-criu-and-incremental-memory.md) |
| **clear_refs** | `/proc/<pid>/clear_refs` 写 `4` | 清掉一个进程全部页的 soft-dirty 标志 | [14](14-criu-and-incremental-memory.md)、[22](22-checkpoint.md) |
| **THP** | 透明大页 | 必须是 never，否则 soft-dirty 按 2 MiB 记 | [14](14-criu-and-incremental-memory.md) |
| **MMDS** | — | Firecracker 提供给 guest 的元数据服务；gsd 每个请求从这里读访问令牌的哈希 | [16](16-architecture.md) |
| **调试内核** | — | 在发布版配置上打开 KASAN、lockdep 等检查的 guest 内核，只用于压测 | [33](33-testing-and-debug-kernel.md) |

## 2. 文件格式

### 2.1 沙箱级的文件格式索引

产物目录布局见 [第 4 章](04-architecture-and-flow.md)。每个 checkpoint 一个目录 `ckpt_<UnixNano>/`，沙箱级的封存层在 `layers/`。

| 文件 | 格式 | 写者 | 读者 | 详见 |
|---|---|---|---|---|
| `snapfile` | FC vmstate（二进制） | FC | FC | —— |
| `mem_diff` | 稀疏文件，页写在各自的偏移上；全量根也用这个名字 | FC | orchestrator | [第 6 章](06-memory-diff-tree.md) |
| `mem_bitmap` | FCDB 位图（[§2.2](#22-fcdb-逐字节)） | FC | orchestrator | [第 8 章](08-firecracker-contract.md) |
| `mem_diff.<id>`、`mem_bitmap.<id>` | 合并后子节点的新内存文件与并集侧车，`<id>` 是被并入条目的 ID；用新名字而不是改名，避免切换失败时两个条目共享 inode | orchestrator | orchestrator | [第 6 章](06-memory-diff-tree.md) |
| `rootfs.header` | 序列化的合并 header | orchestrator | orchestrator | [第 7 章](07-disk-layering.md) |
| `layers/layer-<uuid>` | 原写层文件改名而来，块在原偏移上 | guest（经 NBD） | 运行中的沙箱 / restore | [第 7 章](07-disk-layering.md) |
| `layers/layer-<uuid>.meta` | 8 字节小端一条的块偏移列表 | orchestrator | orchestrator | [第 7 章](07-disk-layering.md) |
| `layers/layer-<uuid>.<id>` | 层合并产生的合成层（及其 `.meta`），`<uuid>` 是接收方那一层的，`<id>` 是被并入条目的 ID | orchestrator | 同上 | [第 7 章](07-disk-layering.md) |
| `manifest.json` | 单条目的完整 JSON | orchestrator | 无人（事后排查） | [第 4 章](04-architecture-and-flow.md) |
| `index.json` | 沙箱的条目清单；**默认不写**，`CHECKPOINT_DEBUG_INDEX=true` 时后台最多每 5 s 写一次 | orchestrator | 无人（调试） | [第 4 章](04-architecture-and-flow.md) |
| `timings.json` | `{计时键: 毫秒}`，每个 checkpoint 一份 | orchestrator | 基准脚本 | [第 52 章](52-observability.md) |
| `last-restore-timings.json` | 沙箱目录下，每次 restore 覆写 | orchestrator | 基准脚本 | [第 52 章](52-observability.md) |
| `revert_mem.tmp`、`revert_bitmap.tmp` | 物化结果：稀疏内存文件与 FCDB，写在目标 checkpoint 目录下，只存在于一次 restore 期间 | orchestrator | FC | [第 6 章](06-memory-diff-tree.md) |
| `<store>/.trash-<uuid>` | 被丢弃的整个沙箱目录，锁内改名、锁外删除；启动时清空 store 根会顺带删掉残留 | orchestrator | —— | [第 12 章](12-state-and-lifecycle.md) |
| `<DEFAULT_CACHE_DIR>/checkpoint-capabilities.json` | 启动能力的 JSON（能力行的键 + `pid`、`started_at`、`version`、`commit`），在 store 根的父目录，每次启动整份替换 | orchestrator | 运维、`run.sh smoke` | [第 51 章 §3.1](51-configuration-and-capacity.md#31-能力文件) |

### 2.2 FCDB 逐字节

| 偏移 | 长度 | 内容 |
|---|---|---|
| 0 | 4 | magic `"FCDB"` |
| 4 | 4 | version，u32 小端，当前 `1`（`DIRTY_BITMAP_VERSION`） |
| 8 | 8 | `page_size`，u64 小端 |
| 16 | 8 | `num_pages`，u64 小端 |
| 24 | 8 × ⌈num_pages / 64⌉ | 位图字，u64 小端 |

第 `w` 个字的第 `i` 位对应页索引 `w × 64 + i`。页索引是内存文件偏移 ÷ 页大小，不是 guest 物理地址。
尾字超出 `num_pages` 的位必须为 0。FC 对全量快照写全 1 的侧车；orchestrator 对全量根不读侧车，直接取全 1。

### 2.3 进程级的运行时布局

2026-11-17 之前的布局是 `/fc-gsd/`。

| 位置 | 路径 | 内容 |
|---|---|---|
| 宿主 | `/fc-criu/gsd` | gsd 二进制（部署时用 `HOST_GSD_PATH` 指过来；内置默认 `/fc-gsd/gsd` 是旧布局） |
| 宿主 | `/fc-criu/orchestrator` | 带注入逻辑的 orchestrator |
| 宿主 | `/fc-criu/kernels/vmlinux-6.1.158/vmlinux.bin` | 打过补丁的 guest 内核（与沙箱级共用的机器用 `HOST_KERNELS_DIR=/fc-criu/kernels` 指过来） |
| guest | `/usr/bin/gsd`、`/usr/bin/overlay-init`、`/usr/sbin/criu` | 注入的 gsd 与 init；基础镜像自带的 CRIU |
| guest | `/mnt/lower` | 基础层（ext4 根的 bind） |
| guest | `/overlay/workspace/{upper,work}` | 开机时的初始 upper 与 work |
| guest | `/overlay/layers/` | gsd 管理的层与临时目录，见 §2.4 |
| guest | `/var/lib/gsd/snapshots/` | snapshot store，见 §2.5 |

完整的目录与层布局表在 [16](16-architecture.md)（全书唯一），这里只列查询用的要点。

### 2.4 进程级 `/overlay/layers/` 下的名字

| 名字 | 是什么 | 生命周期 |
|---|---|---|
| `L<n>` | 一个层（下沉后的 upper）。`n` 在 guest 的一次开机内单调递增（`layerName`，`ckpt/overlay.go:464`） | 被当前层栈或任何 checkpoint 条目引用时保留，否则回收 |
| `upper_<ckpt>_next`、`work_<ckpt>_next` | 一次 checkpoint 换上的新 upper 与 work | 是当前 upper/work 时保留；被切走后即为垃圾 |
| `restore_<ckpt>_<seq>_upper`、`restore_<ckpt>_<seq>_work` | 一次 restore 换上的新 upper 与 work；`seq` 每次 restore 加一（`restoreDirs`，`ckpt/overlay.go:323`） | 同上 |
| `.trash/` | 回收站：待删目录先在锁内改名进来，再在锁外删除 | — |
| `layer_*` | 修复之前的旧层名，仍被认作层 | 只在从旧状态升级时出现 |

`<ckpt>` 是 checkpoint 的 ID，形如 `ckpt_<纳秒时间戳>`（`generateCheckpointID`，`ckpt/service.go:895`）。

### 2.5 进程级 snapshot store 下的名字

| 名字 | 是什么 |
|---|---|
| `<ckpt>_mem/` | 一个 checkpoint 的镜像目录。没有用户进程时是空目录 |
| `<ckpt>_mem/t<i>/` | 第 `i` 棵用户进程树的 CRIU 镜像（按根 pid 升序编号，一棵树时是 `t0`） |
| `<ckpt>_mem/t<i>/inventory.img`、`pstree.img`、`pages-*.img`、`pagemap-*.img` 等 | CRIU 的镜像文件。restore 前检查 `inventory.img` 可读 |
| `<ckpt>_mem/t<i>/parent` | 增量镜像里 CRIU 留下的符号链接，指向父镜像目录（上一个 checkpoint 里同一棵树的目录）。restore 沿它读父镜像 |
| `<ckpt>_mem/t<i>/criu-dump.log` | dump 的详细日志，CRIU 自己写。dump 失败时随镜像目录删除，尾部进错误信息，完整一份拷到 `last-failed-criu-dump.log` |
| `last-failed-criu-dump.log` | 在 snapshot store 根下，最近一次失败的 dump 的完整日志 |
| `<ckpt>_mem/t<i>/criu-lazy-pages.log`、`lazy-pages.socket` | 延迟页恢复时补页守护进程的日志和它的 socket（默认关，[23](23-restore.md) §4.5） |
| `<ckpt>_mem/t<i>/criu-restore.log` | 最近一次 restore 的日志（每次覆盖），失败时尾部进错误信息 |
| `state.json` | gsd 的持久化状态，见 §2.6 |
| `.trash/` | 回收站 |

### 2.6 进程级 `state.json`（版本 2）

每次 checkpoint、restore、delete 结束时原子写入（临时文件、fsync、rename、fsync 目录），gsd 启动时加载。字段（`ckpt/state.go:39-96`）：

| 字段 | 类型 | 含义 |
|---|---|---|
| `version` | 整数 | 2。版本 1（单树、镜像直接在 `<ckpt>_mem/` 下）仍可加载 |
| `overlay.current_upper`、`overlay.current_work` | 字符串 | 当前的 upper 与 work 目录 |
| `overlay.layers` | 字符串数组 | 当前层栈，自上而下 |
| `overlay.layer_seq`、`overlay.restore_seq` | 整数 | 层序号与 restore 序号的当前值 |
| `last_trees[]` | 数组 | 每棵树下一次增量 dump 的父镜像：`root_pid`、`root_start`（根进程的启动时间，用来认"同一棵树"）、`checkpoint_id`、`dir`。为空表示下一次全部全量 |
| `restore_failure` | 字符串 | 上一次半途失败的 restore 留下的 degraded 原因；空表示没有 |
| `checkpoints[]` | 数组 | 全部条目，含已删除但因子节点而保留的 |
| `checkpoints[].id`、`name`、`mem_path`、`layers`、`created_at` | — | ID、名字、镜像目录、这个 checkpoint 的层栈、创建时间（Unix 纳秒） |
| `checkpoints[].trees[]` | 数组 | 每棵树：`root_pid`、`root_start`、`dir`（子目录名）、`parent_id`（父镜像所在的 checkpoint，全量为空）、`image_bytes` |
| `checkpoints[].parent_id`、`had_processes`、`image_bytes` | — | 整个 checkpoint 的汇总值，由 `trees` 推出，写出来方便人读 |
| `checkpoints[].deleted` | 布尔 | 已被删除、只是隐藏 |

排障时这是第一手状态：当前层栈以它为准（`/proc/mounts` 不反映切换，见 [27](27-known-limits.md)）。

## 3. 接口速查

### 3.1 沙箱级

SDK 与 RPC 的调用方式见 [第 45 章](45-sdk-quickstart.md)，超时、不重放与错误处置见 [第 47 章](47-api-semantics.md)。

| SDK 方法 | RPC（宿主侧端口 49984） |
|---|---|
| `sandbox.checkpoint.create(name=None)` | `/checkpoint.Checkpoint/CreateCheckpoint` |
| `sandbox.checkpoint.restore(checkpoint_id)` | `/checkpoint.Checkpoint/RestoreCheckpoint` |
| `sandbox.checkpoint.delete(checkpoint_id)` | `/checkpoint.Checkpoint/DeleteCheckpoint` |
| `sandbox.checkpoint.list()` | `/checkpoint.Checkpoint/ListCheckpoints` |
| `sandbox.checkpoint.is_available()`（旧名 `is_running()`） | `/health`，由宿主应答，不进沙箱 |

Firecracker 的三处扩展：`CreateSnapshotParams.dirty_bitmap_path`（已有端点的可选字段）、`PUT /snapshot/rollback`、
`PUT /snapshot/save-dirty-bitmap`（均为新端点）。

### 3.2 进程级

gsd 监听 guest 的 `0.0.0.0:49984`，Connect 协议，服务名 `checkpoint.Checkpoint`。除 `GET`/`HEAD /health` 外每个请求校验 `X-Access-Token`。

| RPC | 作用 | 关键返回 |
|---|---|---|
| `CreateCheckpoint` | 保存全部用户进程树并下沉 upper | `checkpoint_id`、`timings`、`created_at`、`has_process_image`、`process_trees`、`parent_checkpoint_id`、`image_bytes`、`clear_refs_failed` |
| `RestoreCheckpoint` | 杀掉当前全部用户进程，切回目标层栈，恢复目标里的全部树 | `success`、`timings` |
| `ListCheckpoints` | 列出未被隐藏的 checkpoint | 每项的 ID、名字、`created_at`、`image_bytes`、`has_process_image`、`process_trees`、`parent_checkpoint_id` |
| `DeleteCheckpoint` | 删除一个 checkpoint（有子节点时只隐藏） | `success` |
| `GET /health` | 恒为 HTTP 200；body 是 `{"status":"ok"}` 或 `{"reason":"...","status":"degraded"}`（键按字母序输出，不要依赖键序） | — |

错误码与每种错误之后的状态见 [25](25-failure-semantics.md)；计时键的定义见 [53](53-configuration-and-observability.md)。

内核接口只有一个：`OVL_IOCTL_CHECKPOINT`（`_IOW('O', 1, struct ovl_checkpoint_args)`），对 overlay 挂载点的目录 fd 调用，需要 `CAP_SYS_ADMIN`；
参数是一个长度不超过 4096 字节的选项串（[18](18-overlay-hot-switch.md)）。以及一个模块参数 `overlay.ckpt_move_open`（0、1、2，默认 2）。

## 4. 不变量速查

### 4.1 沙箱级

沙箱级的不变量共 19 条，**编号、定义、破坏后果和是否静默只在 [第 11 章 §9](11-failures-and-invariants.md#9-不变量清单) 列出**，其他篇引用时都用那里的编号。
改代码前过一遍那张表；其中 #15–#19 对应合并、full 根回滚因子、子节点计数表、层引用计数与字节计数，
属性测试怎么检查它们见 [第 32 章](32-test-methodology.md)。

### 4.2 进程级

改代码前过一遍；每条的论证在所链接的章，改动后的检查办法在[第 59 章](59-extending.md)。

**gsd 侧**（[25](25-failure-semantics.md)）：

1. 从一棵树 dump 完到 `clear_refs` 写完，这棵树的进程必须一直停着。
2. restore 换层之前，当前的用户进程必须已经杀干净。
3. 父镜像必须活得比所有以它为父的镜像久。
4. 删除时先把状态文件写好，再删目录。
5. 任何一步失败之后，下一次 dump 必须是全量。
6. 杀进程之前的失败"什么都没动"；杀进程之后的失败一律是 `DataLoss`（唯一的例外：沙箱里本来就没有用户进程可杀、切层又失败时，沙箱仍是原样，按普通错误返回并带 `nothing was changed`，不进 degraded）。

这六条是速查；完整的十二条及各自"破坏后是否静默"在 [25](25-failure-semantics.md) 的"不变量清单"一节，[第 59 章](59-extending.md) 的检查表与之逐条对应。

**内核侧**（[19](19-overlay-switch-consistency.md)、[20](20-overlay-cache-and-reclaim.md)）：

1. ioctl 里可能失败的步骤都在提交点之前。
2. 读任何后端状态都必须持 `switch_sem` 读锁；读锁不递归、不在 `mmap_lock` 下等待。
3. 被换下的对象延迟一个切换周期释放，涉及 RCU 路径的再等一个宽限期。
4. 属于 work 目录或某一层的缓存，必须随它一起更新；以真实 inode 地址为键的缓存，必须有东西钉住那个 inode。

## 5. 进程级代码地图

代码在 `KASandbox_0904` 仓库的 `criu-rollback-dev` 分支。gsd、orchestrator 的注入逻辑、Python SDK、guest 内核补丁同仓。

### 5.1 gsd（`packages/gsd/`）

| 文件 | 职责 | 主要入口 |
|---|---|---|
| `main.go` | 进程入口：命令行参数、HTTP 服务、`/health` 免鉴权、启动时的两项内核设置 | `parseFlags`（`:55`）、`withOpenHealth`（`:103`）、`main`（`:113`）、`enableExpeditedRCU`（`:178`）、`ensureTHPNever`（`:196`） |
| `internal/api/store.go` | `/health`：正常或 degraded 加原因 | `GetHealth`（`:23`） |
| `internal/permissions/authenticate.go` | 校验 `X-Access-Token` | `HashAccessToken`（`:20`）、`Authenticate`（`:53`） |
| `internal/permissions/mmds.go` | 从 MMDS 读访问令牌的哈希，不缓存 | `AccessTokenHash`（`:49`） |
| `ckpt/service.go` | 四个 RPC 的编排，degraded 状态 | `Handle`（`:115`）、`CreateCheckpoint`（`:163`）、`RestoreCheckpoint`（`:463`）、`ListCheckpoints`（`:745`）、`DeleteCheckpoint`（`:764`）；`incrementalParent`（`:396`）、`clearSoftDirty`（`:418`）、`restoreFailed`（`:635`）、`DegradedReason`（`:661`）、`checkReady`（`:677`）、`checkImages`（`:703`）、`discardFailedCheckpoint`（`:825`）、`resumeAfterFailedDump`（`:840`）、`criuErrorCode`（`:865`）、`overlayErrorCode`（`:874`） |
| `ckpt/overlay.go` | overlay 管理器：发 ioctl、下沉、restore 的两段式、目录回收 | `NewOverlayManager`（`:75`）、`SinkUpper`（`:125`）、`PrepareRestore`（`:203`）、`CommitRestore`（`:240`）、`AbortRestore`（`:260`）、`makeUpperWork`（`:285`）、`restoreDirs`（`:323`）、`reclaimOrphans`（`:372`）、`moveOrphansToTrash`（`:383`）、`isTransientLayerDir`（`:451`）、`layerName`（`:464`）、`overlayOptions`（`:533`）、`checkOverlayOptionsLen`（`:540`）、`applyOverlaySwitch`（`:549`） |
| `ckpt/criu.go` | CRIU 命令的组装与执行（带时限），restore 前杀进程 | `runCriuCmd`（`:28`）、`buildCriuDumpCmd`（`:51`）、`buildCriuRestoreCmd`（`:100`）、`logTail`（`:144`）、`killTrees`（`:215`） |
| `ckpt/pid.go` | 一次 `/proc` 扫描、找根、排除集合、dump 前的状态 | `parseStat`（`:52`）、`scanProcs`（`:83`）、`kernelThreads`（`:131`）、`envdPID`（`:207`）、`userRootsIn`（`:259`）、`scanUsers`（`:305`）、`resumable`（`:414`） |
| `ckpt/shared.go` | 多棵树时的预检：树间共用的管道与 socket | `crossTreeShared`（`:49`）；文件头注释是这条规则的论证 |
| `ckpt/pool.go` | checkpoint 条目、增量父子关系、延迟删除、层引用 | `linkParents`（`:114`）、`remove`（`:151`）、`layerRefs`（`:197`） |
| `ckpt/state.go` | `state.json` 的保存、加载与校验 | `treesOf`（`:98`）、`importState`（`:137`）、`persist`（`:256`）、`writeStateFile`（`:296`）、`loadState`（`:341`） |
| `ckpt/snapshot_store.go` | 回收无主的镜像目录 | `reclaimSnapshotStore`（`:25`） |
| `ckpt/capacity.go` | checkpoint 前的容量预检 | `estimateDump`（`:60`）；文件头注释说明估算口径 |
| `ckpt/sysops.go` | 对外部世界的依赖（`/proc`、信号、CRIU、systemctl）集中成可注入的字段 | `defaultSysOps`（`:38`） |
| `ckpt/*_test.go` | 单测；`fake_test.go` 提供假的 `/proc` 与假的 CRIU | — |
| `spec/checkpoint/checkpoint.proto` | 线协议（与仓库根 `spec/gsd/checkpoint/checkpoint.proto` 必须逐字节相同） | `service Checkpoint`（`:105`）、`message Timings`（`:17`） |
| `docker/Dockerfile.criu421` | guest 基础镜像：ubuntu 22.04 加源码编译的 CRIU 4.2.1 | — |
| `README.md` | 现状描述，已与代码对齐 | — |

### 5.2 orchestrator 的注入（`packages/orchestrator/internal/`）

注入只发生在建模板时，由 `GSDEnabled()` 控制（`cfg/model.go:39`；`HOST_GSD_PATH` 默认 `/fc-gsd/gsd`，设为小写 `off` 关闭，`cfg/model.go:22`、`:48`）。它管五处：

| 序 | 位置 | 做什么 |
|---|---|---|
| 1 | `template/build/core/rootfs/rootfs.go:233` | 往模板的根文件系统里加 gsd 相关文件 |
| 2 | `template/build/core/rootfs/gsd.go` — `addGSDFiles`（`:33`） | 读宿主上的 gsd 二进制（读不到则建模板报错），加入 gsd、`gsd.service`、`overlay-init` |
| 3 | `template/build/layer/create_sandbox.go:102` | init 用 `/usr/bin/overlay-init`（`GSDInitPath`，`core/rootfs/gsd.go:24`）而不是 systemd |
| 4 | `template/build/layer/layer_executor.go:122` → `layer/gsd.go` — `injectGsdInSandbox`（`:50`）、`gsdCheckScript`（`:22`） | 每建一层后把 gsd 注入沙箱、重启并自检 |
| 5 | `template/build/phases/base/hash.go:55` | base 层缓存键多一个 `"gsd"`，两种模式的 base 层不互相复用 |

模板文件在 `template/build/core/rootfs/gsdfiles/`：`overlay-init.sh.tpl`（guest 的 init，头注释是布局说明）和 `gsd.service.tpl`。
gsd 的启动参数取值在 `template/build/core/rootfs/templates.go:57-61`。

### 5.3 Python SDK（`py-sdk/`）

| 文件 | 内容 |
|---|---|
| `e2b/sandbox_sync/checkpoint.py`、`e2b/sandbox_async/checkpoint.py` | `sbx.checkpoint` 的同步与异步实现：`create`、`restore`、`list`、`delete`、`is_running` |
| `e2b/sandbox/checkpoint/types.py` | `CheckpointInfo` 与计时字典的转换 |
| `e2b/gsd/api.py` | 发给 gsd 的请求头（`checkpointd_headers`，`:28`）、错误码映射（`CHECKPOINT_RPC_ERROR_MAP`，`:70`） |
| `e2b/gsd/checkpoint/` | 由 proto 生成的三个文件 |
| `e2b/connection_config.py` | gsd 地址的选择（`get_checkpointd_url`，`:168`） |
| `e2b/exceptions.py` | `NotEnoughSpaceException`（`:50`）、`CheckpointRestoreException`（`:122`） |
| `tests/test_gsd_checkpoint.py`、`test_gsd_errors.py`、`test_gsd_headers.py` | 单测 |

### 5.4 guest 内核（`fc-kernels/`）

| 文件 | 内容 |
|---|---|
| `kernel_base_tags.txt` | 每个内核版本对应的上游基线 tag。6.1.158 固定为 `microvm-kernel-6.1.158-15.288.amzn2023` |
| `build.sh` | 取基线、依次打 `patches/<版本>/` 下的补丁、编译 |
| `configs/arm64/6.1.158.config` | 发布版内核配置（已开 `CHECKPOINT_RESTORE`、`MEM_SOFT_DIRTY`） |
| `patches/6.1.158/0001-virtio_balloon-Support-wait-on-ACK-for-hinting.patch` | 上游的 virtio_balloon 补丁，与 gsd 无关 |
| `patches/6.1.158/0002-overlayfs-hot-switch-checkpoint.patch` | 初始实现的补丁：热切层 ioctl、arm64 soft-dirty。未改动 |
| `patches/6.1.158/0003-overlayfs-hot-switch-fixes.patch` | 全部修复，合并成一个；文件头的提交说明按主题列出 |
| `patches/6.1.158/0004-arm64-soft-dirty-record-writes-with-hardware-DBM-ins.patch` | 2026-11-23 加入：清 soft-dirty 时可写的页不写保护，写入由硬件脏位（DBM）记录；`pte_soft_dirty` 把硬件脏也算作写过；开关 `soft_dirty_dbm` 默认开 |
| `patches/6.1.158/0005-mm-ksm-keep-soft-dirty-when-merging-a-page.patch` | 2026-11-23 加入：回移上游 `2efc6332f18b`，KSM 合并页时 `replace_page` 把原页表项的 soft-dirty 带到新页表项上 |

补丁 0003 按主题到函数（主题名与提交说明的六组一一对应，机制都在 [19](19-overlay-switch-consistency.md)、[20](20-overlay-cache-and-reclaim.md)）：

| 主题 | 函数或字段 |
|---|---|
| mmap 与调试输出 | `ovl_mmap`；`fs/proc/task_mmu.c` 去掉调试计数器 |
| 失败处理与发布 | `ovl_ioctl_checkpoint`、`ovl_do_ioctl_checkpoint`、`ovl_ckpt_create_workdir`、`ovl_layers_snapshot`、`layers_seq`、`ckpt_mutex`、`ovl_path_next_oe` |
| 切换与 overlay 操作的互斥 | `switch_sem`、`ovl_switch_lock_read` / `ovl_switch_trylock_read` / `ovl_switch_unlock_read`；`ovl_ckpt_build_plan`、`ovl_ckpt_plan_inode`、`ovl_ckpt_move_entry`、`ovl_ckpt_apply_item`；`ovl_defer_put`、`ovl_release_deferred`；各入口的 `__ovl_xxx` 内层函数 |
| 打开的文件与目录跨切换的语义 | `ovl_write_switch`、`struct ovl_file`、`ovl_inode_lower_is_private`；`ovl_ckpt_want_move`、`ovl_ckpt_move_upper`、`ovl_ckpt_copy_file`、模块参数 `ckpt_move_open`；`ovl_get_inode`、`ovl_refresh_reused_inode`、`ovl_splice_alias`、`ovl_dentry_is_stale`；`ovl_rename`、`__ovl_rename`、`FS_RENAME_DOES_D_MOVE` |
| 回收被换下的对象 | `ovl_inode_keep_real`、`ovl_dentry_release`、`struct ovl_layer_set`、`ovl_ckpt_retarget`、`ovl_ckpt_retarget_layers`、`ovl_layer_set_release`、`ovl_layer_sets_reap`、`ovl_layer::mnt_peer` |
| 属于 work 目录的状态、跨 restore 的删除 | `ovl_whiteout`、`ovl_whiteout_cache_ok`、`ofs->workdir_trap`；`ovl_do_remove`、`ovl_do_remove_locked`、`ovl_dir_read_merged` |

### 5.5 测试脚本

随手册附带，在 `e2b-infra/criu-rollback/scripts/` 下分三类（各脚本测什么见 [33](33-testing-and-debug-kernel.md)）：

| 目录 | 脚本 |
|---|---|
| `acceptance/` | `verify_gsd.py`、`verify_fixes.py`、`verify_multitree.py`、`verify_clear_refs_race.py`、`demo_checkpoint_perf.py`、`summarize_checkpoint_perf.py`、`test_demo_checkpoint_perf.py` |
| `stress/` | `stress_overlay_ckpt.py`、`stress_multitree.py`、`stress_delete_dense.py`、`stress_gsd.py`、`run_stress_watch.sh`、`fc_console.sh`、`analyze_stress.py` |
| `probes/` | `probe_fd_rollback.py`、`probe_mmap_rollback.py`、`probe_move_cost.py`、`probe_estale.py`、`probe_estale_file.py`、`probe_rename_race.py`、`probe_leak.py`、`probe_umount.py`、`probe_whiteout_bug.py`、`probe_first_rpc.py`、`probe_user_roots.py`、`probe_proc_cost.py`、`probe_tpl_env.py`、`exp_gsd_swap.py` |

## 6. 进程级结果文件里的名字与本书说法的对照

本书正文按主题讲、不用开发期的编号。但结果文件和构建记录里用的都是这些编号，核对原始数据时需要这几张表。

### 6.1 内核补丁的开发期编号（2026-09-30 到 10-08）

结果文件按开发期的编号记录内核修复。这些修复全部合并在入库的 `0003-overlayfs-hot-switch-fixes.patch` 里。

| 开发期编号或提交 | 当时的标题（文件名里的部分） | 主题（0003 提交说明里的组） | 最终归属 |
|---|---|---|---|
| 0003（开发期） | mmap-no-copyup-drop-debug-printk | mmap 与调试输出 | 进 0003 |
| 0004 | fix-late-failure-uaf-drop-debug-printk | 失败处理与发布；调试输出 | 进 0003 |
| 0005 | publish-layers-numlayer-consistently | 失败处理与发布 | 进 0003 |
| 0006 | retire-root-oe-pin-readdir-serialize-ioctl | 失败处理与发布（串行化、readdir 用一个 entry）；其中"保留旧的根 entry"后来被回收方案取代 | 进 0003 |
| 0007 | exclude-overlay-operations-from-checkpoint-ioctl | 切换与 overlay 操作的互斥（读写锁、计划、延迟释放） | 进 0003 |
| 0008 | move-writes-of-pre-checkpoint-fds-to-new-upper | 打开的文件跨切换的语义（第一次写时切到新 upper） | 进 0003 |
| 0009 | revive-directories-with-replaced-lower-after-restore | 目录跨 restore 的语义（祖先链 `ESTALE`） | 进 0003 |
| 0010 | keep-open-for-write-files-in-upper-on-checkpoint | 打开的文件跨切换的语义（checkpoint 时搬走） | 进 0003 |
| 0011 | lib-pin-lib-text-address-phase-for-arm64-guest | 与 overlayfs 无关：用填充固定内核代码布局的相位，追回约 8.7 ms（[附录 F](F-regression-case.md)） | **没有入库**，接受普通布局 |
| `dc44545bf` | keep the replaced lower of a regular file with its inode | 回收 | 进 0003 |
| `4ab286374` | drop the lower stack references of a released dentry | 回收 | 进 0003 |
| `31a7069f7` | release replaced layer arrays and root entries | 回收 | 进 0003 |
| `3d270b5ad` | do not let a restore split a rename | 目录跨 restore 的语义（rename 竞争） | 进 0003 |
| `a2fb16545` | drop the whiteout cache and work dir trap on a switch | 属于 work 目录的状态 | 进 0003 |
| `123915cfb` | do not remove through a dentry that a restore dropped | 跨 restore 的删除 | 进 0003 |

最后六行没有开发期编号，是内核源码树上的提交号，不在代码仓库里；入库的 0003 等于"开发期 0003 到 0010 加这六个提交"合成一个补丁。
从基线 tag 依次打 0001、0002、0003 得到的源码树与编出发布版内核的源码树逐字节相同（结果目录 `gsd-release-20261008` 的 `applycheck.txt`）。

### 6.2 内核构建代号

| 代号 | 包含的补丁 | 构建时间（版本串） | 出现在哪些结果目录 | 备注 |
|---|---|---|---|---|
| v1 | 0001 至开发期 0003 | 2026-09-23 07:36 | `gsd-new920b-20260923`、`gsd-fixes-20260930`、`gsd-fix3-20260930` | 并发相关代码与初始实现相同 |
| v2 | 0001 至 0006 | 2026-09-30 11:48 | `gsd-fixes-20260930`、`gsd-fix3-20260930` | |
| dbg | v2 加 KASAN、lockdep、`DEBUG_LIST`、`DEBUG_OBJECTS` | 无记录 | `gsd-fixes-20260930` | lockdep 实际没有生效（未关 `VMGENID`，[33](33-testing-and-debug-kernel.md)） |
| bisect-0003 / 0004 / 0005 | 0001 至对应编号 | 2026-09-30 16:50 / 15:55 / 15:56 | `gsd-fix3-20260930`、`gsd-fix4-20260930` | 定位那 8.7 ms 用的二分构建 |
| v3 / dbg3 | 0001 至 0008 | 2026-09-30 15:44 | `gsd-fix3-20260930` | dbg3 起调试内核关掉 `VMGENID`，lockdep 有效 |
| v4 / dbg4 | 0001 至 0011 | 2026-09-30 19:20 | `gsd-fix4-20260930` | 唯一带布局填充的一代 |
| v5 / dbg5 | 0001 至 0010 加 §6.1 的前四个提交 | 2026-10-08 16:00 | `gsd-fix5-20261008`、`gsd-final-20261008` | 不含 0011 |
| v6 / dbg6 | v5 加 §6.1 的后两个提交 | 2026-10-08 20:06 | `gsd-fix6-20261008`、`gsd-release-20261008` | **v6 即入库补丁对应的发布版内核**，最终验证用的就是它（未重编） |

没有名为 dbg2 的构建记录。结果目录里以 `c-` 开头的内核目录名（例如各轮的候选与诊断构建）是未入库的中间产物，不对应任何交付。

### 6.3 gsd 的开发期提交号

下表前四个提交号**不在** `criu-rollback-dev` 的历史里，只出现在结果文件和二进制文件名中：

| 提交号 | 是什么 | 对应最终历史 |
|---|---|---|
| `5f6b66b42` | 修复之前的 gsd，各轮对照里的"旧 gsd" | 初始实现 `e47d09d04` 的 gsd 包与它同源 |
| `a35ce1993` | 第一版修复（当时 21 个提交） | 约相当于 [附录 D](D-issue-resolution.md) 提交表的第 1 至 18 项 |
| `5882e84d7` | 加上性能回退的修复、dump 失败带日志尾部、SDK 错误映射、systemd 启动限制 | 约相当于第 19 至 22 项 |
| `c0630349c` | 加上默认注入、多棵树、`/tmp` 回滚、根目录 755；Go 代码与最终提交相同 | 第 23 至 27 项 |
| `259f1a25c` | 只把仓库里的 0003 换成最终版；2026-10-08 确认验证所用的版本 | 第 28 项 |

对应关系标"约"的两行是按各提交的内容推断的，结果文件里没有逐一对照的记录。

### 6.4 模板代号

本书统一把模板叫 `base-criu`（2026-11-17 之前叫 `base-gsd`，下表与第 35、37、38 章的结果文件保留当时的名字）。验证时每换一次内核或 gsd 都要重建模板（模板固化），所以结果文件里有一串带序号的名字：

| 代号 | 内核 | gsd | 规格 | 模板 ID | 出现在 |
|---|---|---|---|---|---|
| base-gsd（旧） | v1 | `5f6b66b42` | 无记录 | `py4zonipnqq5s4gd36en` | `gsd-fixes-20260930` |
| base-gsd2 | v2 | `a35ce1993` | 2 vCPU / 2048 MB | `8fsnsgjhszc0u2tf2yjq` | `gsd-fixes-20260930` |
| base-gsd-dbg | dbg | `a35ce1993` | 2 vCPU / 4096 MB | `92rsazy24poj23o0z7ju` | `gsd-fixes-20260930` |
| base-gsd3 | v2 | `5882e84d7` | 无记录 | `j70pk1gv55353n26dk0j` | `gsd-fixes-20260930`（`perf-fix/`）、`gsd-fix3-20260930` |
| base-gsd3-kv1 | v1 | 与 base-gsd3 同一版 gsd（提交号无单独记录） | 无记录 | `fwhlnxm9rcd72d9bnayp` | 同上；只用于内核归因 |
| base-gsd4 / base-gsd-dbg3 | v3 / dbg3 | `5882e84d7` | 2048 MB / 4096 MB | `s7ia9wgg7s7m36tq7d1e` / `h0wxz2pl9m5likrkqkn7` | `gsd-fix3-20260930` |
| base-gsd5 / base-gsd-dbg4 | v4 / dbg4 | `5882e84d7` | 2048 MB / 4096 MB | `mw5jk6w5c5tlcyhvbjr1` / `y6oom1x646mjie49327q` | `gsd-fix4-20260930` |
| base-gsd6 / base-gsd-dbg5 | v5 / dbg5 | `5882e84d7` | 2048 MB / 4096 MB | 无记录 | `gsd-fix5-20261008` |
| base-gsd7 / base-gsd-dbg7 | v5 / dbg5 | `c0630349c` | 2048 MB / 4096 MB | `1476srajq7fyorycvcvf` / `51wgpyhzqzzdn4ai3k9e` | `gsd-final-20261008`；这一代模板有 whiteout 缓存等三个内核问题，不要再用 |
| base-gsd8 / base-gsd-dbg8 | v6 / dbg6 | `c0630349c` | 2048 MB / 4096 MB | `6hyb7dt8339ohdashug1` / `begv1gydjcbg8okcvmxq` | `gsd-fix6-20261008` |
| base-gsd9 | v6 | `259f1a25c` | 2 vCPU / 2048 MB | `afw242v9c4zvx0m3w6r1` | `gsd-release-20261008`；**2026-10-08 确认验证所用的模板** |

没有名为 base-gsd-dbg2、base-gsd-dbg6 的模板记录。以 `kab-` 开头的模板是内核 A/B 对照专用的（每个内核各建一到两个），不在此表。
验证时宿主上的产物名（`gsd-stack/bin/gsd-<提交号>`、`gsd-stack/bin/orchestrator-gsd-<提交号>`、`gsd-stack/fc-kernels-<代号>/`）与本书运行时布局的对照在 [35](35-920b-functional.md) 的条件标签表里。

### 6.5 结果目录与过程记录

结果目录在 `deltabox/e2b/results/` 下，过程记录在 `deltabox/e2b/docs/` 下，2026-10-16 与 2026-11-06 的结果在 `rollback-reports/` 下，都不在代码仓库里，也不随手册入库。

| 名字 | 日期 | 是什么 |
|---|---|---|
| `gsd-920b-20260911` | 2026-09-11 起 | 旧 920B（已退役）上修复之前的微基准与压测 |
| `gsd-new920b-20260923` | 2026-09-23 | 新 920B 上修复之前的性能与 `clear_refs` 竞态对照数据 |
| `gsd-fixes-20260930` | 2026-09-30 | 第一版修复的实机验证（`SUMMARY.md`，注意文末"更正与后续"） |
| `gsd-fix3-20260930` | 2026-09-30 | 并发互斥与写入切换两项内核修复的验证；那 8.7 ms 的定位 |
| `gsd-fix4-20260930` | 2026-09-30 | 祖先链 `ESTALE`、搬走打开的文件、布局填充三项的验证 |
| `gsd-fix5-20261008` | 2026-10-08 | 去掉布局填充、回收、rename 竞争的验证 |
| `gsd-final-20261008` | 2026-10-08 | 最终版 gsd（多棵树等）的整体验证；发现 whiteout 缓存问题 |
| `gsd-fix6-20261008` | 2026-10-08 | whiteout 缓存、work 目录 trap、rmdir 竞争三项的修复与验证 |
| `gsd-release-20261008` | 2026-10-08 | `259f1a25c` 的重编、重建模板与确认性验证；19、21 章完整功能与压测数字的来源 |
| `920b-gsd-per-tier-20261016` | 2026-10-16 | 六档独立分档性能，摘要在 `criu-rollback/validation/920b-20261016/` |
| `920b-gsd-20261106` | 2026-11-06 | 新部署上的全流程复测，摘要在 `criu-rollback/validation/920b-20261106/` |
| `gsd-code-issues.md` | 2026-09-30 | 初始实现的问题清单（36 条）原文 |
| `checkpoint-bench-comparison.md`、`gsd-restore-fix-plan.md`、`gsd-restore-report.md` | 2026-09 | restore 变慢的归因过程（[附录 E](E-restore-slowness-case.md) 的材料） |

三处被后一轮推翻的说法，读这些结果文件时以后一轮为准：`gsd-fix3-20260930` 对祖先链 `ESTALE` 触发条件的描述（由 `gsd-fix4-20260930` 更正）；
`gsd-fix4-20260930` 对 rename `ENOTEMPTY`"不是内核缺陷"的判断（由 `gsd-fix5-20261008` 更正）；
`gsd-final-20261008` 把四种错误归为"同一个条件"（由 `gsd-fix6-20261008` 更正为两个独立的缺陷）。
另外 `gsd-fixes-20260930` 正文里"内核影响不超过约 3 ms"的对照已由它自己文末的更正作废。

## 7. 进程级的 28 个提交

`git log --reverse e47d09d04..259f1a25c`。每个提交处理了哪些问题见 [附录 D](D-issue-resolution.md) 的提交表。之后到代码基准 `bc3cce913` 还有两个提交：`dcca61266`（SDK 给 gsd 的请求带上入口流量令牌）和 `bc3cce913`（`slot.go` 的 `VethName()`），都不改 gsd 和内核补丁。

| 提交号 | 标题 |
|---|---|
| `73db6f055` | gsd: make checkpoint orchestration testable with injectable system ops |
| `326821e7e` | gsd: rewrite user process discovery (stat parsing, numeric roots, pre-dump states) |
| `21e388b8a` | gsd: kill whole user process trees on restore and drop the PID cache |
| `fdce8c8f2` | gsd: serialize checkpoint ops, bound criu runtime, clean up failed dumps |
| `7fe4d3f51` | gsd: force transparent hugepages off and stop provisioning distro criu |
| `f6af4a718` | gsd: make overlay sink transactional, reclaim via trash, short layer names |
| `aedd4cf84` | gsd: stop passing the just-sunk layer twice in ckpt-mode overlay switches |
| `8b8239f59` | gsd: keep incremental parents until children are gone, reclaim unreferenced layers |
| `5cd4a980b` | gsd: check before killing on restore, report half-done restores, degrade instead of silently skipping |
| `8cdeadc1f` | gsd: persist checkpoint state to snapshot store and reload it on restart |
| `328e4ad62` | gsd: authenticate RPCs with the sandbox access token from MMDS |
| `b1e36e23e` | orchestrator: make gsd an opt-in via HOST_GSD_PATH and fail builds when gsd is unhealthy |
| `7fd56c485` | gsd: refuse checkpoints that would not fit and record image sizes |
| `d4b876813` | gsd: return stage timings and checkpoint metadata to the SDK |
| `91c42ab94` | py-sdk: honour URL overrides for gsd, stop per-Checkpoint HTTP clients, drop Basic auth |
| `a9dc9f93f` | gsd: remove dead code and the overlay-setup scheme, stop making / world-writable |
| `ebc135677` | fc-kernels: pin the upstream base tag the patches are made against |
| `731611b66` | gsd: bring the READMEs and overlay-init comments in line with the code |
| `9c8035627` | gsd: make process discovery cheap again (cache envd MainPID, one /proc scan per op, skip kernel threads) |
| `31439d5d0` | gsd: carry the criu dump log tail in the error instead of pointing at a deleted file |
| `4742c4acb` | py-sdk: map gsd checkpoint errors on their own instead of through envd's defaults |
| `93b90a454` | orchestrator: lift systemd start limit on gsd.service |
| `823fe7b02` | orchestrator: inject gsd by default again, HOST_GSD_PATH=off to opt out |
| `92cfc2f29` | gsd: checkpoint and restore every user process tree, not just one |
| `fe453d270` | py-sdk: report the number of process trees in CheckpointInfo |
| `4c1ba0ef8` | orchestrator: keep /tmp on the overlay root so restore rolls it back |
| `9bd06b942` | orchestrator: stop making the guest's / world-writable in overlay-init |
| `259f1a25c` | fc-kernels: fold all our overlayfs hot-switch fixes into patch 0003 |

## 8. 章目表：新旧编号对照

全书目录见首页和侧栏。两本手册合并之前，沙箱级、进程级各有一套从 01 开始的编号；旧材料（测试报告、PPT 讲稿、提交说明）里写的“第 N 章”“附录 X”按下表换算。

| 新编号 | 标题 | 合并前所在 |
|---|---|---|
| [01](01-delivery-and-reading.md) | 项目、交付范围与阅读方法 | 沙箱级 01、进程级 01 |
| [02](02-background.md) | 沙箱、microVM 与快照基础 | 沙箱级 02 |
| [03](03-goals-and-boundaries.md) | 设计目标、能力边界与方案选择 | 沙箱级 03 |
| [04](04-architecture-and-flow.md) | 总体架构与端到端流程 | 沙箱级 04 |
| [05](05-dirty-tracking-and-hdbss.md) | 脏页跟踪与 HDBSS | 沙箱级 05 |
| [06](06-memory-diff-tree.md) | 内存差分树 | 沙箱级 06 |
| [07](07-disk-layering.md) | 磁盘分层与回收 | 沙箱级 07 |
| [08](08-firecracker-contract.md) | Firecracker 接口契约 | 沙箱级 08 |
| [09](09-in-place-rollback.md) | 进程内原地回滚 | 沙箱级 09 |
| [10](10-device-network-time.md) | 设备、网络与时间状态 | 沙箱级 10 |
| [11](11-failures-and-invariants.md) | 失败语义与正确性不变量 | 沙箱级 11 |
| [12](12-state-and-lifecycle.md) | 状态、并发、持久性与生命周期 | 沙箱级 12 |
| [13](13-problem-and-scope.md) | 进程级回滚：问题与定位 | 进程级 02 |
| [14](14-criu-and-incremental-memory.md) | CRIU 与增量内存原理 | 进程级 03 |
| [15](15-goals-and-tradeoffs.md) | 设计目标、约束与取舍 | 进程级 04 |
| [16](16-architecture.md) | 总体架构、请求路径与鉴权 | 进程级 05 |
| [17](17-guest-boot-and-injection.md) | guest 启动、根文件系统与模板注入 | 进程级 06 |
| [18](18-overlay-hot-switch.md) | overlayfs 热切层：机制 | 进程级 07 |
| [19](19-overlay-switch-consistency.md) | overlayfs 热切层：切换一致性 | 进程级 08 |
| [20](20-overlay-cache-and-reclaim.md) | overlayfs 热切层：缓存、竞争与回收 | 进程级 09 |
| [21](21-process-trees.md) | 用户进程树与多树 | 进程级 10 |
| [22](22-checkpoint.md) | checkpoint 的实现 | 进程级 11 |
| [23](23-restore.md) | restore 的实现 | 进程级 12 |
| [24](24-end-to-end.md) | 端到端走查 | 进程级 13 |
| [25](25-failure-semantics.md) | 失败语义与 degraded | 进程级 14 |
| [26](26-state-concurrency-capacity.md) | 状态、并发与容量 | 进程级 15 |
| [27](27-known-limits.md) | 已知限制与未闭合项 | 进程级 16 |
| [28](28-cost-model.md) | 性能原理：代价模型 | 进程级 17 |
| [29](29-native-snapshot.md) | 原生快照的机制与成本 | 沙箱级 13 |
| [30](30-native-precise-increment.md) | 精确增量的设计与实现 | 沙箱级 14 |
| [31](31-native-cooperation-and-cost.md) | 两种快照的分工、配合与代价 | 沙箱级 15 |
| [32](32-test-methodology.md) | 沙箱级：测试体系、环境与测量口径 | 沙箱级 16 |
| [33](33-testing-and-debug-kernel.md) | 进程级：测试体系与调试内核 | 进程级 18 |
| [34](34-functional-verification.md) | 沙箱级：功能正确性与覆盖范围 | 沙箱级 17 |
| [35](35-920b-functional.md) | 进程级：920B 功能结果 | 进程级 19 |
| [36](36-920b-performance.md) | 沙箱级：920B 性能与平台差异 | 沙箱级 20 |
| [37](37-criu-920b-performance.md) | 进程级：920B 性能结果 | 进程级 20 |
| [38](38-920b-stress.md) | 进程级：920B 压测结果 | 进程级 21 |
| [39](39-950-performance.md) | 沙箱级：950 性能分档与 HDBSS 实测 | 沙箱级 18 |
| [40](40-native-pause-resume.md) | 原生 pause / resume 分档实测 | 沙箱级 19 |
| [41](41-950-results.md) | 进程级：950 结果 | 进程级 22 |
| [42](42-concurrency-and-longrun.md) | 沙箱级：并发与长跑 | 沙箱级 21 |
| [43](43-gaps-and-boundaries.md) | 进程级：缺口与结论边界 | 进程级 23 |
| [44](44-sandbox-vs-process-level.md) | 沙箱级与进程级：设计差异与性能 | 进程级 24 |
| [45](45-sdk-quickstart.md) | 沙箱级：SDK 快速上手 | 沙箱级 23 |
| [46](46-quickstart.md) | 进程级：快速上手 | 进程级 25 |
| [47](47-api-semantics.md) | 沙箱级：接口语义、错误、超时与并发调用 | 沙箱级 24 |
| [48](48-semantics-and-limits.md) | 进程级：语义与使用边界 | 进程级 26 |
| [49](49-build-and-self-check.md) | 沙箱级：构建、部署前提与能力自检 | 沙箱级 25 |
| [50](50-deployment.md) | 进程级：部署 | 进程级 27 |
| [51](51-configuration-and-capacity.md) | 沙箱级：配置与容量规划 | 沙箱级 26 |
| [52](52-observability.md) | 沙箱级：日志、指标与分段计时 | 沙箱级 27 |
| [53](53-configuration-and-observability.md) | 进程级：配置与可观测性 | 进程级 28 |
| [54](54-troubleshooting.md) | 沙箱级：按症状排障 | 沙箱级 28 |
| [55](55-criu-troubleshooting.md) | 进程级：排障 | 进程级 29 |
| [56](56-acceptance.md) | 沙箱级：验收流程、结果判读与结论边界 | 沙箱级 22 |
| [57](57-acceptance-runbook.md) | 进程级：上机验收 | 进程级 30 |
| [58](58-development.md) | 沙箱级：代码入口、修改指引与开发验证 | 沙箱级 29 |
| [59](59-extending.md) | 进程级：继续开发 | 进程级 附录 B |
| [60](60-status-and-directions.md) | 现状与方向 | 沙箱级 30 |
| [附录 A](A-reference.md) | 术语、代码地图、文件格式与速查 | 沙箱级 附录 A、进程级 附录 A |
| [附录 B](B-920b-results.md) | 沙箱级 920B 测试明细 | 沙箱级 附录 B |
| [附录 C](C-evolution-and-cases.md) | 沙箱级工程修复案例 | 沙箱级 附录 C |
| [附录 D](D-issue-resolution.md) | 进程级问题处理与修复历程 | 进程级 附录 C |
| [附录 E](E-restore-slowness-case.md) | 进程级案例：restore 慢的归因 | 进程级 附录 D |
| [附录 F](F-regression-case.md) | 进程级案例：修复后回退的归因 | 进程级 附录 E |
| [附录 G](G-code-size.md) | 代码规模与统计口径 | 沙箱级 附录 D、进程级 附录 F |
| [附录 H](H-environment-and-tools.md) | 测试环境、轮次与工具索引 | 沙箱级 附录 E |

## 本章要点

- 术语以本附录和对应章节为准：checkpoint 与 restore 成对，RPC 和 SDK 里的 `create` 只是接口名；同一个词在两套里含义不同时分两行写。
- 沙箱级每个 checkpoint 一个 `ckpt_<UnixNano>/` 目录，封存层在 `layers/`；`manifest.json`、`index.json` 只供事后查看，没有代码读回。
- FCDB 位图的页索引是内存文件偏移 ÷ 页大小，不是 guest 物理地址。
- 沙箱级不变量的编号和定义只在[第 11 章 §9](11-failures-and-invariants.md#9-不变量清单)；进程级的完整清单在 [25](25-failure-semantics.md) 和[第 59 章](59-extending.md)，改代码前过一遍 §4.2。
- 进程级路径简写 `ckpt/` 指 `packages/gsd/internal/services/checkpoint/`；内核补丁只引补丁文件名和函数名，不引行号。
- 结果文件里的 `v6`、`dbg6`、`base-gsd9`、`gsd-fix6-20261008` 这类名字按 §6 对照，本书正文按主题讲；旧章号按 §8 换算。
