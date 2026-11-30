# 41 · 进程级：950 结果

> **状态：八轮已填（2026-11-17、11-18、11-23 两轮、11-27、11-28、11-30）。** 第一轮是 `criu-rollback/deploy/950.sh all`，13 步全部 PASS（§0～§7），各表由同一轮结果目录经 `bash criu-rollback/deploy/950.sh report handbook` 取数填写，“串口关键词命中”一行是事后用新版取数脚本补取的（正则与 `analyze_stress.py` 相同）。第二轮是同一天 `test950.sh standard` 里的进程级验收与压测，全部 PASS（§9）。第三轮是 2026-11-18 重新部署后 `test950.sh` extended、native、compare 三档里的进程级各步，全部 PASS（§10）。第四轮是 2026-11-23 的 `test950.sh dbm`：换上带补丁 0004 的 guest 内核之后的验收与 soft-dirty 开关 A/B，全部 PASS（§11）。第五轮是同一天换上带补丁 0005 的 guest 内核之后的 `test950.sh standard --stack criu`，全部 PASS（§12）。第六轮是 2026-11-27 宿主重启、停掉 smap 之后的 `test950.sh compare --rounds 5`，12 步全部 PASS（§13）。第七轮是 2026-11-28 的 DBM 交替复测，11 步全部 PASS（§14）。第八轮是 2026-11-30 换上修过 `TUNSETOFFLOAD` 的沙箱级 Firecracker 之后的 compare，12 步全部 PASS（§15）。原始文件留在 950 上。这是填写 950 结果的唯一位置。

## 本章目标

读完本章，你应该能：

1. 知道 950 的进程级验证由哪几步组成，每一步的结果落在哪个文件；
2. 按本章的表收集和填写 950 的部署条件、功能验收、探针、四组压测和分档性能；
3. 填数之前核对条件，判断一轮结果是否有效。

本章不给通过阈值。950 的第一轮结果是它自己的基线，920B 的耗时不能作为 950 的通过标准。四组压测和功能验收的判据在 [33](33-testing-and-debug-kernel.md)，表的结构与 [35](35-920b-functional.md)、[37](37-criu-920b-performance.md) §1、[38](38-920b-stress.md) §2 相同，以便并排阅读。同一流程在新 920B 上跑出的结果就是那几节。

---

## 0. 第一轮概况

| 项 | 值 |
|---|---|
| 平台 | 950（141.61.11.24），宿主内核 `6.6.0-159.4.3.154.oe2403sp4.aarch64` |
| 结果目录 | `criu-rollback/deploy/results/20261117-142121-all/`（14:21:21 开始，导入镜像一步停过三次，15:21:53 续跑到完成） |
| 仓库提交 | e2b-infra `57b333e` |
| `all` 逐步用时 | 校验、展开、conda 与 SDK、凭据、导入镜像、预检与基线、落位合计 7 秒；切到进程级 59 秒；建模板 10 秒；必跑验收 189 秒；探针与四组压测 167 秒；切回沙箱级 59 秒；沙箱级冒烟 54 秒 |
| 判定 | 13 步全部 PASS；切换前后宿主上非 e2b 的网卡、路由、策略路由、iptables 规则无变化 |

导入镜像一步停下的三次都与 950 的 docker 配置有关，处理后不影响本轮结果：

1. 950 的 docker 使用 containerd 镜像存储，导入时读归档里的 `index.json` 及其指向的 OCI 清单。当时仓库里的归档缺这份清单，导入出 0B 的空镜像。补上后归档同时满足两种存储（`criu-rollback/deploy/README.md` 第 14 节）。
2. docker daemon 配了代理，`harbor` 不在 `NO_PROXY` 里，推送 `harbor:443` 返回 504。现在推送走 Harbor 的 http 端口 `SERVER_IP:2900`，模板仍引用 `harbor:443/...`（[50](50-deployment.md) §7）。
3. 重启 docker 后 Harbor 的 2900 端口没有恢复，重新执行沙箱级部署（`build.sh -d/-i/-s`）后正常。

---

## 1. 结果从哪里来

入口是仓库里的 `criu-rollback/deploy/950.sh`，在仓库根目录执行 `bash criu-rollback/deploy/950.sh all`，结束时把逐步结论和各项摘要打印到终端，细节用 `950.sh report acceptance|stress|smoke` 打印（不打包）；本章各表要的数用 `950.sh report handbook` 一次打印，每段标明来源文件。结果目录 `criu-rollback/deploy/results/<时间>-all/` 里与验证相关的三部分：

| `all` 里的步骤 | 内容 | 结果目录下 |
|---|---|---|
| 验收（也可单独 `950.sh acceptance`） | guest 自检、`verify_gsd.py`、`verify_fixes.py`、`verify_multitree.py --skip V12`、`verify_clear_refs_race.py`、`demo_checkpoint_perf.py` 三轮 | `acceptance/` |
| 压测（也可单独 `950.sh stress`） | `probe_whiteout_bug.py` 七个用例，然后 all、noworkers、multitree、deldense 四组 | `stress/` |
| 切回沙箱级并冒烟（也可单独 `950.sh sandbox`、`950.sh smoke`） | 切回后用原模板试建沙箱，再跑沙箱级冒烟 | `sandbox-smoke/` |

`all` 之后的分档测试由仓库根的 `test950.sh` 调度（`test950/README.md`），结果用 `bash test950.sh report` 打印，结果目录是 `test950/results/<时间>-<档>/`，进程级各步的目录名为 `criu-<命令>`，内部结构与下面相同。extended 档另有 `criu-stress-ext/`（八组压测、多种子与兼容矩阵），long 档另有 `criu-soak/`（按时长的长跑与宿主资源前后对比）。

包里另有 `all.log`（每步进度与结论）、`summary.json`（每步状态与用时）和 `netcheck.txt`（切换前后宿主上非 e2b 网络配置的比对）。验收和压测两个目录里都有 `summary.json`（每一步的命令和状态、判定 `verdict`、机器名、起止时间、Python 与 SDK 路径）和 `deliverables.sha256`（三个运行文件的 sha256）。`acceptance` 的 `summary.json` 还有 `slow_calls` 和 `skipped`。下面各表的"来源"列写的都是相对这两个目录的文件名。

分档性能的三轮结果用 `criu-rollback/scripts/acceptance/summarize_checkpoint_perf.py` 校验并汇总，命令见 [验证摘要](../../criu-rollback/validation/README.md)。950 的摘要另建带平台与日期的目录，放在 `criu-rollback/validation/` 下，不覆盖 920B 的目录。

结果里有几项不进入这些文件，要在运行时另外记下：机器名、起止时间、宿主内核版本、未跑的项目和回切冒烟结果。回传时不带 `criu-rollback/scripts/.env`、状态目录、Nomad job JSON 和登录配置。

---

## 2. 部署条件

| 项 | 值 | 来源 |
|---|---|---|
| 平台 | 950（141.61.11.24） | 运行时记录 |
| 日期与起止时间 | 2026-11-17；验收 15:23:09.68～15:26:17.79（`summary.json`），压测 15:26:17～15:29:04（`all.log`） | `summary.json` 的 `started`、`finished`；核对机器时钟 |
| 宿主内核 | `6.6.0-159.4.3.154.oe2403sp4.aarch64` | 宿主上 `uname -r` |
| 部署版本 | e2b-infra `57b333e` 的 `criu-rollback/deploy/`（gsd 与内核为 `259f1a25c`，orchestrator 为 `259f1a25c-e2bv`） | 运行时记录 |
| 提交：`gsd -commit` | `259f1a25c` | `guest-check.log` 的 `commit` |
| 提交：SDK | `2.19.0+gsd.dcca61266` | wheel 版本号 |
| gsd sha256（宿主 / guest） | 宿主 `421597e59cdc89f6538fa5b6ee8238903269f2de230f401e2ee72f82e5c7c0fe` / guest 相同 | `deliverables.sha256`；`guest-check.log` 的 `gsd_sha256` |
| orchestrator sha256 | `063e580e38becbbb3246e8822ccff5ac65c4f0bff266d1badefa7adff32dd870` | `deliverables.sha256` |
| guest 内核 sha256 | `b81306e76540a0e69a4cc1b9e943137deb317054e74809894754e8cd5e75d66c` | `deliverables.sha256` |
| guest 内核版本串 | `Linux version 6.1.158+ … #4 SMP Thu Oct  8 20:06:40 CST 2026` | `guest-check.log` 的 `kernel` |
| CRIU 版本 | 4.2.1 | `guest-check.log` 的 `criu` |
| THP | `always madvise [never]` | `guest-check.log` 的 `thp` |
| `rcu_expedited` | 1 | `guest-check.log` 的 `rcu` |
| guest 规格（vCPU / 内存） | 2 / `MemTotal: 2035188 kB` | `guest-check.log` 的 `vcpus`、`memory` |
| `/`、`/tmp` 的权限与 `/tmp` 所在文件系统 | `/` 0755 root:root，`/tmp` 1777 root:root，overlay | `guest-check.log` 的 `root`、`tmp`、`tmp_fs` |
| 模板别名与 ID | `base-criu` / `00gzphcgb2l55nmokvs8` | `summary.json` 的 `template`；`guest-check.log` 首行 |
| 建模板耗时 | 8.1 s（首个沙箱 94 ms） | `build_template.py` 末行 |
| Python 与 SDK 路径 | Python 3.14.10；`/root/miniconda3/envs/jll-e2b-criu/lib/python3.14/site-packages/e2b/__init__.py` | `summary.json` 的 `python`、`sdk` |

---

## 3. 功能验收

### 3.1 各步判定

| 步骤 | 判定 | 来源 |
|---|---|---|
| guest 自检 | PASS | `guest-check.log` |
| `verify_gsd.py`（8 次 restore） | PASS | `verify_gsd.log` |
| `verify_fixes.py` | PASS | `verify_fixes.log`、`verify_fixes.json` |
| `verify_multitree.py --skip V12` | PASS | `verify_multitree.log`、`verify_multitree.json` |
| `verify_clear_refs_race.py` | PASS | `clear_refs_race.log`、`clear_refs_race.jsonl` |
| 性能三轮 | PASS（三轮各自判定） | `perf-run1.json`、`perf-run2.json`、`perf-run3.json` |
| `acceptance` 总判定 | PASS（用时 189 秒） | `summary.json` 的 `verdict` |

### 3.2 计数与读数

| 项 | 值 | 来源 |
|---|---|---|
| `verify_fixes.py` PASS / FAIL / SKIP | 26 / 0 / 2 | `verify_fixes.json` 的 `status` 计数 |
| `verify_fixes.py` SKIP 的项 | G-19、G-36 | 同上 |
| `verify_multitree.py` PASS 项数 | 12 / 12；日志无 `BAD` 行 | `verify_multitree.json` 的 `items` |
| 慢调用次数 | 0 | `verify_multitree.json` 的 `slow_calls` |
| 漏页：有漏页的轮数 / 总轮数，漏页合计 | 0 / 30，0 | `clear_refs_race.log` 的汇总段 |
| 漏页：恢复后状态、哈希相等的轮数、写入进程卡死的轮数 | 全部 T，30，0 | `clear_refs_race.jsonl` 的 `restored_state`、`sha_eq`、`wedged` |
| 漏页：checkpoint A 的 `stopped_ms` p50 / 最小 / 最大 | 0.47 / 0.40 / 5.56 | `clear_refs_race.log` 的 `A_stopped_ms` |
| 漏页：checkpoint A 的 `criu_dump_ms` p50 / 最小 / 最大 | 14.99 / 10.93 / 30.70 | `clear_refs_race.log` 的 `A_dump_ms` |
| 漏页：checkpoint A 的 `overlay_sink_ms` p50 | 0.02 | `clear_refs_race.log` 的 `A_sink_ms` |
| 漏页：checkpoint B 的页镜像大小 p50 / 最小 / 最大 | 908 / 8 / 2552 KiB | `clear_refs_race.log` 的 `cpB 增量 pages` |
| G-06 全量镜像 / 增量镜像 | 272420864 字节 / 1097728 字节（1.05 MiB） | `verify_fixes.json` 的 G-06 |
| G-08 成功次数、被拒时的选项串长度 | 190 次；第 191 次 4105 字节 > 4096 被拒（最后一次成功时 3871） | `verify_fixes.json` 的 G-08 |
| G-11 `df /` 增量、journal 增量、扣除后净增 | 19296 KB、19264 KB、32 KB（40 轮） | `verify_fixes.json` 的 G-11 |
| G-20 secure 与非 secure 的鉴权差 | 带鉴权的 `ListCheckpoints` 比 `/health` 慢：secure 0.54 ms，非 secure 0.74 ms | `verify_fixes.json` 的 G-20 |
| G-21 被拒时的估算、快照存储剩余、`MemAvailable` | 580.4 MiB、1082.5 MiB、457.6 MiB | `verify_fixes.json` 的 G-21 |
| PERF `find_pids_ms` 中位数：checkpoint / restore | 0.50 / 0.47 | `verify_fixes.json` 的 PERF |
| V5 全量 / 不改内存 / 起第三棵树后的镜像大小 | 133.2 / 0.37 / 66.9 MiB | `verify_multitree.json` 的 V5 |

`verify_multitree.py --skip V12` 不产生 V12 的两部分结果。V12 需要一份仅版本不同的进程级模板作对照，首次部署没有这样的模板，所以第 37 章 §3 的逐轮交错和一、二、三棵树分段在本章没有对应的表。

---

## 4. 探针

`probe_whiteout_bug.py` 七个用例，来源是 `whiteout.json`。

| 用例 | `crashed` | 开机时的 whiteout 数 | dmesg |
|---|---|---|---|
| `bug` | false | upper=0 layers=0 | 空 |
| `ctl` | false | upper=0 layers=0 | 空 |
| `nodel` | false | upper=0 layers=0 | 空 |
| `masked` | false | upper=0 layers=0 | 空 |
| `trap` 第 1 次 | false | upper=0 layers=0 | 空 |
| `trap` 第 2 次 | false | upper=0 layers=0 | 空 |
| `trap` 第 3 次 | false | upper=0 layers=0 | 空 |

---

## 5. 四组压测

all 与 noworkers 的来源是各子目录的 `stress-summary.json`，多棵树是 `multitree/multitree-summary.json`，删文件密集是 `deldense/deldense-summary.json`；看门狗结果是各子目录的 `RESULT`，串口证据是 `console.txt`。

| 项 | all（6 个 worker） | noworkers | 多棵树 | 删文件密集 |
|---|---|---|---|---|
| 轮数 | 300 | 300 | 200 | 200 |
| 判定 | PASS | PASS | PASS | PASS |
| 看门狗 | `DONE rc=0` | `DONE rc=0` | `DONE rc=0` | `DONE rc=0` |
| dmesg 新命中 | 0 | 0 | 0 | 0 |
| 串口关键词命中 | 0（`console.txt` 56798 字节） | 0（55262 字节） | 0（140638 字节） | 0（205470 字节） |
| checkpoint / restore / delete 成功次数 | 77 / 153 / 15 | 75 / 155 / 13 | 92 / 100 / 9 | 92 / 100 / 9 |
| gsd 侧错误 | `create:resource_exhausted` 55 | `create:resource_exhausted` 57 | 无 | 无 |
| worker 操作总数 | 1794503 | 0 | — | 713015 |
| worker 错误（按 errno） | `ENOENT` 101890，`ESTALE` 71639 | — | — | `ENOENT` 322957，`ENOTEMPTY` 17，`ESTALE` 5，`EEXIST` 4；预期之外的 errno 0 |
| 校验次数与失败数 | 不校验 | 不校验 | 192 / 0 | 192 / 0 |
| `mnt_cache` 起 → 止 | 334 → 324（−10） | 334 → 335（+1） | 301 → 357（+56） | 301 → 340（+39） |
| 结束时 `/health` | ok | ok | ok | ok |

| 项 | 值 | 来源 |
|---|---|---|
| 多棵树结束时的 `state.json`（版本、checkpoint 条目数、层数） | 2、88、7 | `multitree-summary.json` 的 `state` |
| 多棵树 checkpoint 的 p50：`total_ms` / `criu_dump_ms` / `stopped_ms` | 38.36 / 35.76 / 26.52 | `multitree.log` 的"性能 p50"行 |
| 多棵树 restore 的 p50：`total_ms` / `criu_restore_ms` / `kill_ms` | 26.72 / 22.24 / 3.40 | 同上 |
| 删文件密集的宿主侧变更：删文件 / 整目录删除 / 重建目录 / 建文件 | 4544 / 1093 / 1132 / 6236 | `deldense-summary.json` 的 `stats.mutate` |
| 删文件密集结束时的 whiteout / opaque 目录 | 3181 / 2832 | `deldense-summary.json` 的 `marks_end` |
| `stress` 总判定 | PASS（含探针，用时 167 秒） | `summary.json` 的 `verdict` |

---

## 6. 分档性能

结构与 [37](37-criu-920b-performance.md) §1 相同。服务端 `total_ms` 三轮中位数和墙钟中位数，单位 ms，来源是汇总出的 `summary.json`。

| 总改动量 MiB | 内存 / 文件 MiB | 全量基点 | 增量 checkpoint | restore | 全量基点墙钟 | 增量 checkpoint 墙钟 | restore 墙钟 |
|---|---|---:|---:|---:|---:|---:|---:|
| 0 | 0 / 0 | 18.7 | 8.2 | 8.5 | 22.2 | 10.0 | 11.1 |
| 16 | 12 / 4 | 23.9 | 14.6 | 14.7 | 27.6 | 16.6 | 16.8 |
| 32 | 24 / 8 | 28.1 | 20.8 | 21.0 | 31.5 | 22.7 | 22.8 |
| 64 | 48 / 16 | 38.6 | 30.9 | 26.2 | 43.3 | 33.2 | 28.4 |
| 128 | 96 / 32 | 67.4 | 52.0 | 51.1 | 71.8 | 54.4 | 53.2 |
| 256 | 192 / 64 | 96.1 | 88.7 | 83.6 | 99.9 | 90.8 | 86.3 |

128 档第 2 轮的全量基点和 restore（78.8、68.8 ms）比另两轮高出 10～25 ms，同一轮的增量 checkpoint 不高，原因没有查。这一轮没有记录机器上是否有别的负载（§8 第 11 条）。

三轮的服务端逐轮样本：

| 总改动量 MiB | 全量基点 轮 1 | 轮 2 | 轮 3 | 增量 checkpoint 轮 1 | 轮 2 | 轮 3 | restore 轮 1 | 轮 2 | 轮 3 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 0 | 18.7 | 17.4 | 19.7 | 7.3 | 8.2 | 8.4 | 8.5 | 8.2 | 8.7 |
| 16 | 22.8 | 31.4 | 23.9 | 14.6 | 14.1 | 17.9 | 12.7 | 18.4 | 14.7 |
| 32 | 28.1 | 27.6 | 33.9 | 20.8 | 20.7 | 24.9 | 21.0 | 19.1 | 21.6 |
| 64 | 38.5 | 45.6 | 38.6 | 30.8 | 33.9 | 30.9 | 25.7 | 27.9 | 26.2 |
| 128 | 57.4 | 78.8 | 67.4 | 46.6 | 52.0 | 62.2 | 43.7 | 68.8 | 51.1 |
| 256 | 85.7 | 97.3 | 96.1 | 84.4 | 88.7 | 92.0 | 79.1 | 84.4 | 83.6 |

各档实测 RSS：

| 总改动量 MiB | 轮 1 MiB | 轮 2 MiB | 轮 3 MiB |
|---|---:|---:|---:|
| 0 | 11.6 | 11.6 | 11.6 |
| 16 | 24.8 | 24.8 | 24.8 |
| 32 | 36.7 | 36.8 | 36.8 |
| 64 | 60.8 | 60.8 | 60.8 |
| 128 | 108.8 | 108.8 | 108.8 |
| 256 | 204.8 | 204.8 | 204.8 |

| 项 | 值 | 来源 |
|---|---|---|
| 恢复校验通过次数 | 18 / 18 | 汇总 `summary.json` 的 `restore_checks_passed` |
| SDK 与 journal 分段最大差 | 0.0 ms | 汇总 `summary.json` 的 `max_sdk_journal_diff_ms` |

`verify_gsd.py` 单棵 192 MiB、全脏、连续 restore 8 次的分段，结构与 [37](37-criu-920b-performance.md) §2 相同，来源是 `verify_gsd.log`：

| 分段 | p50 | 最小 | 最大 |
|---|---:|---:|---:|
| `total_ms` | 68.9 | 67.0 | 76.7 |
| `criu_restore_ms` | 58.1 | 55.6 | 65.8 |
| `kill_ms` | 10.3 | 9.2 | 10.7 |
| `find_pids_ms` | 0.6 | 0.5 | 0.6 |
| `overlay_restore_ms` | 0.4 | 0.3 | 0.4 |
| `precheck_ms` | 0.1 | 0.1 | 0.1 |

| 项 | 值 |
|---|---|
| 根盘已用量起点与每次增量 | 266 MB，8 次都是 +0 |

---

## 7. 回切沙箱级

| 项 | 值 | 来源 |
|---|---|---|
| `sandbox` 切换 | 成功，59 秒；切回后用原模板 `base` 建沙箱 90 ms | 入口输出 |
| `status` 显示的二进制与 `/health` | `/usr/bin/template-manager`（`a5d03902…`），`/health` 200 | 入口输出 |
| 沙箱级冒烟 PASS / FAIL / SKIP | 5 / 0 / 0（宿主预检 19 项 PASS、SDK 覆盖层自检、能力文件、Firecracker sha256、59 项正确性） | `sandbox-smoke/` 下的 `SUMMARY.md` |

---

## 8. 填数时要核对的条件

下面每一条都要在填表之前确认。有一条不符，先查原因，不把这轮结果填进来。

**产物与模板。**

1. `deliverables.sha256` 里 gsd、orchestrator、guest 内核三个 sha256 与 `criu-rollback/deploy/manifest.json` 里的 `sha256` 一致（是去掉调试段后的版本），acceptance 和 stress 两个目录也互相一致。
2. `base-criu` 是在 950 的进程级栈下新建的，不是沙箱级模板，也不是从别的机器带来的；建模板时没有加 `--use-cache`。
3. guest 自检通过：`gsd -commit` 为 `259f1a25c`，内核构建标识为 `#4 SMP Thu Oct  8 20:06:40 CST 2026`，CRIU 为 4.2.1，THP 为 `[never]`，`rcu_expedited` 为 1，vCPU 为 2。
4. 客户端用的是带 checkpoint 接口的进程级 SDK，`summary.json` 的 `sdk` 落在进程级 conda 环境里。

**功能。**

5. `verify_fixes.py` 是 PASS 26 / FAIL 0 / SKIP 2，SKIP 只能是 G-19、G-36。
6. `verify_multitree.py --skip V12` 是 12 项全 PASS。日志里没有 `BAD` 和 dmesg 可疑行。
7. 漏页测试完整跑满 30 轮，每轮漏页 0，恢复后状态都是 T，哈希相等，写入进程没有卡死。

**压测。**

8. 四组的 `RESULT` 都以 `DONE rc=0` 开头，`console.txt` 存在且非空。取不到串口日志时结果无效，缺证据不算通过。
9. 没有 `*-create-fail-*` 文件；dmesg 新命中为 0；worker 的错误只有 `ENOENT`、`ESTALE`（删文件密集组按 [33](33-testing-and-debug-kernel.md) §5.4 的允许范围）；心跳未过期；gsd 侧只有 `create:resource_exhausted`。

**性能。**

10. 性能 JSON 是 `schema_version=2`、`measurement_mode=per-tier-size`，恢复路径是 `modified-child-to-full-baseline`，六档负载和恢复目标与脚本一致，三轮 18 次恢复全部校验通过。
11. 这轮运行期间机器上没有别的沙箱或模板构建。有就记下来，并在本章注明。
12. 记录的是服务端 `total_ms`。墙钟单列，不混用。
13. 三轮结果来自同一次部署、同一个模板。换过任何一样要重建模板，并作为新的一轮。

**填写。**

14. 每个数字都能追到本轮结果目录里的文件。摘要放进 `criu-rollback/validation/` 下带平台与日期的新目录，不覆盖 920B 的目录，也不和 920B 的结果混合统计。
15. 950 与 920B 的数字并列阅读时不相减、不算倍数。920B 的耗时不作通过阈值。与沙箱级的对比只写在 [44](44-sandbox-vs-process-level.md)。
16. 跳过的项写明原因，失败的项保留完整目录并写明状态。填完后把开头的状态说明、[43](43-gaps-and-boundaries.md) 的缺口表和各章里"950 尚未运行"的说法一起更新。

---

## 9. 第二轮：test950 standard

同一天 17:01 起，`test950.sh standard` 在沙箱级各步之后切到进程级，又跑了一遍验收（`criu-acceptance`）和探针加四组压测（`criu-stress`），再切回沙箱级冒烟。结果目录 `test950/results/20261117-161710-standard/`，取数用与 `950.sh report handbook` 相同的脚本。这一轮前后机器由我们独占（§8 第 11 条满足），并有沙箱级的分档在 15 分钟前跑完，用来做 [44](44-sandbox-vs-process-level.md) §5 的同机对比。

### 9.1 条件与判定

| 项 | 值 |
|---|---|
| 仓库提交 | e2b-infra `c27b6f8` |
| 被测文件 | gsd `421597e5…`、orchestrator `063e580e…`、guest 内核 `b81306e7…`，与第一轮相同，acceptance 与 stress 两个目录一致 |
| guest 自检 | `gsd -commit` 为 `259f1a25c`，与第一轮相同 |
| 验收 | 17:03:01–17:06:10，3 分 09 秒，**PASS**：guest-check、verify_gsd、verify_fixes、verify_multitree、clear_refs_race、perf-run1..3 全部 PASS；`slow_calls` 为空 |
| 压测 | 3 分 52 秒，**PASS**：whiteout、all、noworkers、multitree、deldense 全部 PASS。开跑前 e2b netns 有 1539 个，超过 1500，`test950.sh` 先自动清理到 294（2 分 10 秒） |
| 回切冒烟 | `sandbox/smoke-after` PASS 5 / FAIL 0 / SKIP 0 |

### 9.2 与第一轮对照

| 项 | 第一轮（`950.sh all`） | 第二轮（standard） |
|---|---|---|
| `verify_fixes.py` | PASS 26 / SKIP 2（G-19、G-36） | 相同 |
| `verify_multitree.py --skip V12` | 12 / 12 PASS | 相同，`BAD` 行 0 |
| 漏页测试 | 30 轮，漏页 0 | 30 轮，漏页 0；`A_dump_ms` p50 16.28 ms；恢复后状态都是 T，哈希都相等，没有卡死 |
| `verify_gsd.py` restore `total_ms` p50（最小～最大） | 68.9（67.0～76.7） | 69.7（69.0～78.0）；`criuRestoreMs` 58.8、`killMs` 10.2；根盘 266 MB，8 次都是 +0 |
| 七个 whiteout 探针 | 全部未崩溃 | 全部未崩溃，起点 whiteout 0，dmesg 空 |
| all（6 worker，300 轮） | create 77 / restore 153 / delete 15，p50 65 / 60 ms，`resource_exhausted` 55 | create 77 / restore 153 / delete 15，p50 75.5 / 76.4 ms，`resource_exhausted` 55 |
| noworkers（300 轮） | create 75 / restore 155 / delete 13，p50 33 / 33 ms，`resource_exhausted` 57 | create 75 / restore 155 / delete 13，p50 30.4 / 32.6 ms，`resource_exhausted` 57 |
| multitree / deldense（各 200 轮） | 校验 192 / 0 失败 | 校验 192 / 0 失败；deldense 的文件操作 unlink 4544、rmtree 1093、mkdir 1132、create 6236，失败 0 |
| 四组串口关键词命中 | 0 / 0 / 0 / 0 | 0 / 0 / 0 / 0 |
| 分档恢复校验 | 18 / 18，SDK 与 journal 最大差 0.0 ms | 相同 |

两轮的各组操作计数完全相同，这是压测脚本按固定种子决定操作序列的结果。all 组的 p50 第二轮高约 10～16 ms，noworkers 组没有升高；每组只有一次运行，不判断这是不是稳定差异。

### 9.3 分档性能

服务端 `total_ms` 三轮中位数和墙钟中位数，单位 ms：

| 总改动量 MiB | 内存 / 文件 MiB | 全量基点 | 增量 checkpoint | restore | 全量基点墙钟 | 增量 checkpoint 墙钟 | restore 墙钟 |
|---|---|---:|---:|---:|---:|---:|---:|
| 0 | 0 / 0 | 17.6 | 7.6 | 7.7 | 21.3 | 9.4 | 9.7 |
| 16 | 12 / 4 | 23.4 | 12.7 | 12.8 | 26.8 | 14.9 | 15.1 |
| 32 | 24 / 8 | 29.2 | 20.7 | 21.8 | 33.2 | 23.0 | 24.1 |
| 64 | 48 / 16 | 39.7 | 32.0 | 29.9 | 43.2 | 34.1 | 31.9 |
| 128 | 96 / 32 | 56.2 | 49.4 | 45.4 | 59.8 | 51.7 | 47.5 |
| 256 | 192 / 64 | 96.5 | 88.8 | 79.7 | 100.1 | 91.0 | 82.4 |

三轮的服务端逐轮样本：

| 总改动量 MiB | 全量基点 轮 1 | 轮 2 | 轮 3 | 增量 checkpoint 轮 1 | 轮 2 | 轮 3 | restore 轮 1 | 轮 2 | 轮 3 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 0 | 16.9 | 17.6 | 36.2 | 7.3 | 7.9 | 7.6 | 8.0 | 7.5 | 7.7 |
| 16 | 23.4 | 22.3 | 27.8 | 11.8 | 12.7 | 13.1 | 11.5 | 12.8 | 15.6 |
| 32 | 29.2 | 28.8 | 31.1 | 20.5 | 20.7 | 22.4 | 22.1 | 19.1 | 21.8 |
| 64 | 39.7 | 44.2 | 37.5 | 32.0 | 41.7 | 30.5 | 29.9 | 30.4 | 26.1 |
| 128 | 56.2 | 58.4 | 54.2 | 52.3 | 47.9 | 49.4 | 46.1 | 44.7 | 45.4 |
| 256 | 96.5 | 99.2 | 95.5 | 88.8 | 89.4 | 86.6 | 80.6 | 79.7 | 78.8 |

各档 RSS 与第一轮相同，最多差 0.1 MiB（11.6、24.8、36.8、60.8、108.8、204.8 MiB）。第一轮 128 档第 2 轮偏高的现象（§6）这一轮没有出现，三个样本在 54.2～58.4 ms（全量基点）和 44.7～46.1 ms（restore）之间。这一轮 0 档第 3 轮的全量基点 36.2 ms 比另两轮高约一倍，是每档每轮新沙箱的第一次 checkpoint，增量和 restore 不受影响，原因没有查。

两轮的增量 checkpoint 与 restore 中位数相差 0.1～5.7 ms，差最大的是 128 档的 restore（51.1 对 45.4 ms）；全量基点在 128 档相差 11.2 ms（67.4 对 56.2 ms）。这两处正是第一轮那个偏高样本所在的档。

---

## 10. 第三轮：test950 extended、native、compare（2026-11-18）

2026-11-18 用 e2b-infra `1dd8525` 重新构建 RPM 并重新部署之后，`test950.sh` 依次跑了 extended、native、compare 三档。extended 在 11:22 因宿主宕机中断（调用栈在宿主内核的 NUMA 自动均衡路径上，单独分析），宿主重启后 12:39 起从中断的步骤续跑，已通过的步骤不重跑。下面只列进程级的各步；沙箱级的结果在第 39 章。

### 10.1 条件与判定

| 项 | 值 |
|---|---|
| 仓库提交 | e2b-infra `1dd8525`（950 上工作区里多出来的是用 LFS 拉下来的 tar.gz 包，不是代码改动） |
| UB（灵衢远端内存） | 宿主 11:22 宕机重启之后没有配置 UB，下面各步都在这之后跑；第一、二轮（2026-11-17）跑的时候配置了 UB，当时没有记录进程内存落点 |
| 被测文件 | gsd `1a0a3b67…`（前两轮是 `421597e5…`），orchestrator `063e580e…`、guest 内核 `b81306e7…` 与前两轮相同 |
| 结果目录 | extended `test950/results/20261118-111424-extended/`，native `…/20261118-142626-native/`，compare `…/20261118-144513-compare/` |
| 验收 `criu/acceptance` | 13:49:10 起，3 分 51 秒，**PASS**：guest-check、verify_gsd、verify_fixes、verify_multitree、clear_refs_race、restore_incremental、perf-run1..3 全部 PASS。`restore_incremental` 是本轮新加的一步，核对 [27](27-known-limits.md) 的 L-18 在 950 上已修复 |
| 压测 `criu/stress` | 2 分 54 秒，**PASS**：whiteout、all、noworkers、multitree、deldense |
| 扩展压测 `criu/stress-ext` | 26 分 44 秒，**PASS**，第一次在 950 上跑（§10.3） |
| 原生 pause / resume `criu/native` | 7 分 52 秒，PASS，样本 324、失败 0。数字与沙箱级那套的对照在[第 40 章](40-native-pause-resume.md) |
| 同负载对比 `criu/compare` | 3 分 16 秒，PASS，测量 460 次、失败 0。数字与分析在 [44](44-sandbox-vs-process-level.md) §5.3、§5.4 |
| 回切冒烟 | 三档结尾的 `sandbox/smoke-after` 都是 PASS 5 / FAIL 0 / SKIP 0 |

### 10.2 压测与第二轮对照

| 组 | 第二轮（standard，gsd `421597e5…`） | 第三轮（extended，gsd `1a0a3b67…`） |
|---|---|---|
| all（300 轮） | create 77 / restore 153 / delete 15，p50 75.5 / 76.4 ms，`resource_exhausted` 55 | create 134 / restore 153 / delete 13，p50 46 / 49 ms，没有 `resource_exhausted` |
| noworkers（300 轮） | create 75 / restore 155 / delete 13，p50 30.4 / 32.6 ms，`resource_exhausted` 57 | create 134 / restore 153 / delete 13，p50 14 / 28 ms，没有 `resource_exhausted` |
| multitree / deldense（各 200 轮） | 校验 192 / 0 失败 | 相同 |

第二轮被拒的 55、57 次 checkpoint 加上成功的 77、75 次都是 132 次，第三轮成功 134 次、一次也没有被拒，说明脚本发出的 checkpoint 次数没变，变的是快照存储不再被写满。两轮之间 gsd 加了两处修复：容量预检与根盘写满时的安全失败（`7cdadccf2`），和 restore 之后的第一次 checkpoint 改回增量（`daae6968f`，L-18）。后者让 restore 之后的那次 checkpoint 不再写出整个进程，镜像占用随之变小，与被拒次数归零、p50 下降的方向一致；本轮没有记录快照存储的占用曲线，不逐项归因。

### 10.3 扩展压测

readonly、wr3、rename、append、reltouch、enospc，多种子对照和两个容量组，以前只在新 920B 上跑过（[38](38-920b-stress.md) §3、[43](43-gaps-and-boundaries.md)）。这一轮是它们第一次在 950 上、在当前的 gsd 上跑，全部 PASS：

| 组 | 轮数 | checkpoint / restore / delete | p50 checkpoint / restore（ms） | 备注 |
|---|---:|---|---|---|
| all | 1000 | 452 / 477 / 71 | 53 / 66 | |
| readonly | 1000 | 452 / 477 / 71 | 87 / 92 | |
| wr3 | 1000 | 452 / 477 / 71 | 32 / 45 | |
| rename | 1000 | 452 / 477 / 71 | 28 / 45 | |
| append | 1000 | 199 / 198 / 67 | 70 / 73 | `resource_exhausted`：checkpoint 262 次、restore 274 次 |
| reltouch | 1000 | 452 / 477 / 71 | 80 / 70 | |
| noworkers | 1000 | 452 / 477 / 71 | 17 / 35 | |
| enospc | —— | —— | —— | 写满根盘之后 restore 到 c0 成功，之后 checkpoint、restore 都正常 |
| multitree、deldense，种子 1～3 | 各 200 | 83～88 / 96～104 / 14～19 | —— | 校验 182～187 次，0 失败 |
| multitree-capacity | 1000 | 403 / 468 / 300 | —— | 校验 871 次，0 失败 |
| deldense-capacity | 1000 | 406 / 424 / 295 | —— | 校验 830 次，0 失败 |
| all，种子 1～5 | 各 300 | 126～134 / 132～146 / 23～34 | 44～58 / 47～67 | |
| noworkers，种子 1～5 | 各 300 | 126～134 / 132～146 / 23～34 | 12～18 / 27～34 | |
| compat_matrix | —— | —— | —— | PASS |

- **append 的 `resource_exhausted` 是预期的保护。** append 组的 worker 一直往文件末尾追加，1000 轮里根盘和快照存储都会被写满；checkpoint 和 restore 在动手之前发现空间不够就拒绝，什么都没改（[25](25-failure-semantics.md) 第 7、8 行，[27](27-known-limits.md) 的 L-19）。判据把它算作保护而不是失败。
- **两个容量组过了 1000 轮。** 2026-11-17 在新 920B 上，修复之前 `multitree-capacity` 约第 306 轮 guest 内存耗尽、`deldense-capacity` 约第 685 轮出现 `data_loss`（[43](43-gaps-and-boundaries.md)）；这一轮 950 上两组都跑满 1000 轮，校验全部一致。
- 各组的 dmesg、串口关键词、worker errno 与 `mnt_cache` 净增，这次终端回传里没有，需要时用 `bash test950.sh report criu/stress-ext --run 20261118-111424-extended` 取。

### 10.4 L-18 在 950 上的复核

两处证据：验收里的 `restore_incremental` 通过；同负载对比里，进程级"restore 后 checkpoint"一列的产物与"连续 checkpoint"一列相同（256 MiB 进程改 16 MiB 时都是 17.5～17.6 MiB），耗时也相同（25.0 对 24.4 ms，[44](44-sandbox-vs-process-level.md) §5.3）。修复之前，这一列在新 920B 上是整个进程全量写出（260.8 MiB）。

### 10.5 验收明细与分档性能

**验收各步。** `verify_fixes` 28 项 FAIL 0（G-19、G-36 两项 SKIP，与前两轮相同）；`verify_multitree` 12 项 FAIL 0，慢调用（墙钟比 gsd 自报多 1.5 秒以上）0 次；`verify_gsd` 反复 restore 同一个 checkpoint（guest 里有一个占 192 MiB 的进程），根盘用量恒定，restore 分段 `totalMs` p50 74.4 ms，其中 `killMs` 11.6、`overlayRestoreMs` 0.5 ms；`clear_refs_race` 的 journald Suppressed 0 行、writer stderr 0 字节；`restore_incremental` 20 轮全部合格，每轮改 1～4 MiB 时 A 镜像 2.6～5.6 MiB（约为改动量加 1.6 MiB），CRIU PID 复用 0 次、替身目录回退 0 次。扩展压测里的 `compat_matrix` 为 OK 15 / REFUSED 1 / BROKEN 0，被拒的一项是“kill 之后 connect”，服务端明确拒绝，不是损坏。

**分档性能。** 三轮 `demo_checkpoint_perf.py` 各自 PASS，内容校验 18 / 18，SDK 与 journal 最大差 0.000 ms。服务端 `total_ms` 和墙钟的三轮中位数，单位 ms：

| 总改动量 MiB | 内存 / 文件 MiB | 全量基点 | 增量 checkpoint | restore | 全量基点墙钟 | 增量 checkpoint 墙钟 | restore 墙钟 |
|---|---|---:|---:|---:|---:|---:|---:|
| 0 | 0 / 0 | 16.6 | 7.9 | 8.6 | 20.4 | 9.8 | 10.4 |
| 16 | 12 / 4 | 23.7 | 14.0 | 13.9 | 27.4 | 16.1 | 15.9 |
| 32 | 24 / 8 | 27.1 | 19.9 | 18.1 | 31.1 | 22.0 | 20.3 |
| 64 | 48 / 16 | 37.3 | 28.5 | 28.1 | 40.7 | 30.8 | 30.3 |
| 128 | 96 / 32 | 57.9 | 47.5 | 44.6 | 61.8 | 49.5 | 47.1 |
| 256 | 192 / 64 | 95.2 | 86.3 | 81.3 | 98.9 | 88.9 | 83.6 |

三轮的服务端逐轮样本：

| 总改动量 MiB | 全量基点 轮 1 | 轮 2 | 轮 3 | 增量 checkpoint 轮 1 | 轮 2 | 轮 3 | restore 轮 1 | 轮 2 | 轮 3 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 0 | 16.6 | 15.5 | 22.8 | 7.9 | 7.9 | 7.3 | 8.6 | 8.3 | 8.6 |
| 16 | 23.7 | 22.7 | 24.9 | 15.0 | 11.8 | 14.0 | 14.8 | 12.4 | 13.9 |
| 32 | 27.0 | 28.1 | 27.1 | 18.1 | 19.9 | 23.1 | 18.6 | 18.1 | 18.0 |
| 64 | 37.3 | 36.4 | 46.6 | 28.5 | 28.1 | 31.9 | 24.8 | 28.1 | 30.6 |
| 128 | 57.9 | 59.4 | 55.5 | 47.0 | 49.5 | 47.5 | 46.7 | 44.6 | 44.4 |
| 256 | 95.2 | 95.4 | 94.2 | 87.8 | 78.7 | 86.3 | 80.6 | 81.3 | 83.2 |

- **与第二轮（§9.3）一致。** 各档中位数相差不超过 3.7 ms（增量 checkpoint 64 档 32.0 对 28.5 ms，restore 32 档 21.8 对 18.1 ms）；各档 RSS 仍是 11.6、24.8、36.8、60.8、108.8、204.8 MiB。gsd 换成 `1a0a3b67…` 之后，分档性能没有可分辨的变化。
- **restore 的构成。** 256 档 restore 服务端 81.3 ms 里，CRIU 恢复三轮都是 67.8～68.1 ms，杀进程 9.4～12.9 ms，切层 0.2～0.5 ms；增量 checkpoint 的切层恒为 0.4～0.5 ms，全量基点的切层 1.3～1.8 ms。
- 本轮的偏高样本：全量基点 0 档第 3 轮 22.8 ms、64 档第 3 轮 46.6 ms，增量 checkpoint 256 档第 2 轮偏低（78.7 ms）。每个都只出现一次，三轮中位数不受影响，原因没有查。

---

## 11. 第四轮：test950 dbm（2026-11-23）

e2b-infra `f3ab5f1` 起，部署包里进程级的 guest 内核换成带补丁 0004 的版本（[14](14-criu-and-incremental-memory.md) §3.4），开关 `soft_dirty_dbm` 默认开。
950 上 `git pull` 之后跑了 `bash test950.sh dbm`。切到进程级栈时，`950.sh` 发现内核变了，重建了模板 `base-criu`（[17](17-guest-boot-and-injection.md) §5）。

### 11.1 条件与判定

| 项 | 值 |
|---|---|
| 仓库提交 | e2b-infra `f3ab5f1`（950 上工作区里多出来的仍是用 LFS 拉下来的包） |
| 被测文件 | guest 内核 `35b25505…`（前三轮是 `b81306e7…`），gsd `8bc5dc49…`，orchestrator `fbe72d14…`，Firecracker v1.13.1 `18f3faa7…`；宿主内核 `6.6.0-159.4.3.154.oe2403sp4.aarch64` |
| 结果目录 | `test950/results/20261123-140916-dbm/` |
| 验收 `criu/acceptance` | 14:10:31 起，3 分 51 秒，**PASS**：guest-check、verify_gsd、verify_fixes、verify_multitree、clear_refs_race、restore_incremental、perf-run1..3 全部 PASS。guest-check 核对了模板里的内核构建标识与 `soft_dirty_dbm` 的默认值 |
| A/B `criu/dbm-off`、`criu/dbm-on` | 4 分 37 秒、3 分 50 秒，都 PASS；每轮测量 352 次、失败 0，每次 restore 之后内存与文件校验一致 |
| 回切冒烟 `sandbox/smoke-after` | PASS 5 / FAIL 0 / SKIP 0 |

做法与 920B 上相同（[37](37-criu-920b-performance.md) §5.5）：同一部署、同一模板，一轮在每个沙箱里把开关写成 0，一轮写成 1，两轮开测前都清过网络命名空间。

### 11.2 宿主上同时有别的负载

| 轮 | 开始时 firecracker 个数 · loadavg（1 分钟） | 结束时 |
|---|---|---|
| 关（`dbm-off`） | 2 · 14.52 | 102 · 43.90 |
| 开（`dbm-on`） | 98 · 97.62 | 101 · 126.31 |

两轮期间 e2b 下的沙箱 cgroup 最多 12 个，多出来的约 100 个 Firecracker 进程不是这个测试起的，机器上另有负载。
开的那一轮全程在更重的宿主负载下跑。§8 第 11 条（运行期间机器上没有别的沙箱）这一轮不满足，所以下表 checkpoint、restore 两列的差不判读。
改写一列在更重的负载下反而快了四倍以上，方向与宿主负载的影响相反，这一列的结论不受影响。

### 11.3 A/B 表

每个测点每轮 20 次，单位 ms，取中位数。"改写"是常驻进程自己计的写内存耗时，取紧跟在一次 checkpoint 之后的那次改写；checkpoint 与 restore 是客户端墙钟。负载的含义同 [37](37-criu-920b-performance.md) §5.5。

| 测点 | 改写：关 / 开 | 连续 checkpoint：关 / 开 | restore：关 / 开 |
|---|---:|---:|---:|
| mix d=0 | — | 9.0 / 8.4 | 11.1 / 9.9 |
| mix d=12 f=4 | 6.4 / 1.4 | 16.6 / 12.9 | 17.3 / 14.5 |
| mix d=24 f=8 | 11.7 / 2.9 | 20.8 / 19.7 | 20.8 / 19.8 |
| mix d=48 f=16 | 24.0 / 6.0 | 30.3 / 29.0 | 33.6 / 27.9 |
| mix d=70 f=0.001 | 51.4 / 7.7 | 38.4 / 32.2 | 38.8 / 35.5 |
| mix d=96 f=32 | 49.4 / 10.7 | 55.1 / 47.1 | 55.0 / 43.8 |
| mix d=192 f=64 | 105.2 / 21.5 | 79.2 / 84.4 | 80.1 / 77.5 |
| dirty d=0 | — | 12.0 / 14.5 | 95.6 / 100.9 |
| dirty d=16 | 9.1 / 2.0 | 22.1 / 18.0 | 111.7 / 93.5 |
| dirty d=32 | 18.3 / 3.9 | 29.7 / 26.6 | 130.9 / 97.3 |
| dirty d=64 | 29.7 / 7.5 | 36.5 / 37.9 | 98.5 / 97.1 |
| dirty d=128 | 61.1 / 14.3 | 58.8 / 59.9 | 100.5 / 98.3 |
| dirty d=256 | 119.1 / 28.5 | 112.9 / 102.5 | 103.8 / 95.0 |
| layout d=16 | 9.3 / 1.4 | 48.7 / 43.1 | 113.2 / 100.0 |
| layout d=64 | 31.9 / 3.5 | 116.3 / 97.2 | 131.8 / 92.2 |
| layout d=256 | 112.7 / 12.8 | 119.4 / 103.5 | 103.7 / 94.9 |

- **950 的 guest 有 DBM。** 没有 DBM 时开关不起作用，两轮的改写耗时应当相同；实测开的一轮降到原来的 1/4～1/9。
- **省下的比 920B 多。** 连续改写每 MiB 关时约 0.47 ms、开时约 0.11 ms，省约 0.35 ms；920B 上是从 0.34 ms 降到 0.08 ms，省约 0.26 ms。
  950 上每次缺页本身更贵，0004 去掉的正是这一部分。散页改写降得最多：256 MiB 从 112.7 ms 降到 12.8 ms。
- **checkpoint 与 restore 不判读。** 开的一轮多数测点略快，差几到十几 ms，也有变慢的（mix d=192 的 checkpoint +5.2 ms）。
  关的一轮里有几档 restore 偏高：dirty d=16、d=32 是 111.7、130.9 ms，layout d=16、d=64 是 113.2、131.8 ms，而同一轮其余 256 MiB 进程的档在 95.6～103.8 ms。
  开的一轮里没有这样的值，差得最多的也正是这几档。原理上 0004 不改变 CRIU 写出和读回的页数，checkpoint 与 restore 不应变化；
  920B 上在没有别的负载时量的结果也是这样，差值两个方向都有、多数在 3 ms 以内。
- **一个周期的效果。** "改写 256 MiB 再 checkpoint 一次"从 232.0 ms 降到 131.0 ms（[28](28-cost-model.md) §7）。

第七轮（§14）在没有别的负载的宿主上交替复测，确认 checkpoint 与 restore 不受 DBM 影响。

原始终端输出存于工作区 `rollback-reports/950-dbm-20261123/`。

---

## 12. 第五轮：换上补丁 0005 之后的验收与压测（2026-11-23）

e2b-infra `26300e3` 起，部署包里进程级的 guest 内核再换一版：在 0004 之上加补丁 0005，回移上游修复 `2efc6332f18b`，让 KSM 合并页时保留 soft-dirty（[27](27-known-limits.md) 的 K-05）。
950 上 `git pull` 之后跑了 `bash test950.sh standard --stack criu`；切到进程级栈时，`950.sh` 换上新内核并重建了 `base-criu`。

| 项 | 值 |
|---|---|
| 仓库提交 | e2b-infra `26300e3`（950 上工作区里多出来的仍是用 LFS 拉下来的包） |
| 被测文件 | guest 内核 `6fdcd2d6…`（0001～0005，构建标识 `#2 SMP Mon Nov 23 15:55:37 CST 2026`；第四轮是 `35b25505…`），gsd `8bc5dc49…`，orchestrator `fbe72d14…`，Firecracker v1.13.1 `18f3faa7…`；宿主内核 `6.6.0-159.4.3.154.oe2403sp4.aarch64` |
| 结果目录 | `test950/results/20261123-165639-standard/` |
| 验收 `criu/acceptance` | 16:57:54 起，3 分 55 秒，**PASS**：guest-check、verify_gsd、verify_fixes、verify_multitree、clear_refs_race、restore_incremental、perf-run1..3 全部 PASS。guest-check 核对了模板里的内核构建标识 |
| 压测 `criu/stress` | 2 分 36 秒，**PASS**：whiteout；all、noworkers 各 300 轮，create 134 / restore 153 / delete 13，p50 31 / 55 ms 与 11 / 28 ms；multitree、deldense 各 200 轮，校验 192 次、0 失败 |
| 回切冒烟 `sandbox/smoke-after` | PASS 5 / FAIL 0 / SKIP 0 |

- **与前几轮一致。** 压测计数与第三轮（§10.2）、新 920B 上同一内核的那一轮相同；0005 只改 KSM 合并时的一条路径，guest 默认不开 KSM，验收与压测不经过它，这一轮确认的是换内核之后进程级功能整体正常。
- **KSM 用例没有在 950 上跑。** 0005 修掉的漏记，是在新 920B 的独立 Firecracker 虚机里用 `sdcheck` 验证的：KSM 合并的漏报从 1585 / 1590 页降到 0（[14](14-criu-and-incremental-memory.md) §3.4）。

原始终端输出存于工作区 `rollback-reports/950-ksm-20261123/`。

---

## 13. 第六轮：宿主重启后的 compare（2026-11-27）

2026-11-26 950 宿主多次重启，查明与 smap 迁移 Firecracker 内存有关（工作区 `rollback-reports/950-reboot-20261126/`）。11-27 重启宿主、停掉 `ubturbo`，按 `build.sh -d / -i / -s` 重新部署，再跑同负载 compare。test950 从 e2b-infra `0d9bbc5` 起在开测前和每一步前后检查 smap；`950.sh` 从 `e4041b5` 起在重新部署后自动重存切栈基线。

| 项 | 值 |
|---|---|
| 仓库提交 | e2b-infra `e4041b5`（950 上工作区里多出来的仍是用 LFS 拉下来的包） |
| 命令 | `bash test950.sh compare --rounds 5 --new`：两套各 5 轮，按 ABBA 交替，最后合并成一张对比表，再回切沙箱级做冒烟 |
| 被测文件 | 进程级：orchestrator `fbe72d14…`，gsd `8bc5dc49…`，guest 内核 `6fdcd2d6…`，Firecracker v1.13.1 `18f3faa7…`；沙箱级：orchestrator `3a140cc5…`（RPM `2026.09-3`，e2b-infra `6d29da4` 构建）；宿主内核 `6.6.0-159.4.3.154.oe2403sp4.aarch64` |
| 宿主条件 | 透明大页 `never`（`defrag=never`）、`kernel.numa_balancing=0`、`compaction_proactiveness=0`（与前五轮的 `always`、`1` 不同）；`ubturbo` inactive，没有 smap 模块；开跑时 AgentENV 的 Firecracker 0 个 |
| 结果目录 | `test950/results/20261127-194830-compare/` |
| 时间 | 19:48～21:09，共 81 分钟：沙箱级每轮约 4 分 48 秒，进程级每轮 7 分 30 秒～7 分 40 秒，每步前回收网络命名空间约 1 分 10 秒 |
| 判定 | 12 步全部 **PASS**：sandbox / criu `compare-r1`～`r5`、`criu/compare-table`、`sandbox/smoke-after`（PASS 5 / FAIL 0 / SKIP 0）；进程级每轮测量 900 次、失败 0 |
| smap 检查 | 25 次，全部正常；本次开机迁出请求 0 次，内核迁移记录 0 行 |

- **conc N = 16 没有复现报错。** 11-26 那一轮（宿主处在 smap 崩溃期）进程级 `compare-r3` 在 16 个沙箱并发时报过一次 `incomplete chunked read`；这一轮 5 轮共 400 次并发测量都成功。排查记录在工作区 `950-conc16-incomplete-chunked-read-分析-20261127.md`。e2b-infra `e6c6571` 起 compare 脚本在失败时会记下沙箱 id、正在做的调用和完整回溯，这一轮用的是之前的脚本。
- **数据去向。** 这一轮的数据原先在 [44](44-sandbox-vs-process-level.md) §4.3、§5.3，2026-11-30 起那两节换成第八轮（§15）；两轮的差别见 [44](44-sandbox-vs-process-level.md) §4.3 表后。原始输出仍在下面的工作区目录。
- **进程级每轮比 11-24 那一轮快约 2 分钟。** 11-24 每轮约 9 分 25 秒，这一轮约 7 分 35 秒；沙箱级每轮基本不变。两轮的宿主条件不同，本章不归因。

原始终端输出存于工作区 `rollback-reports/950-test950-20261127/`。

---

## 14. 第七轮：DBM 交替复测（2026-11-28）

第四轮（§11）开的一轮宿主上有别人的负载，checkpoint 与 restore 的差没有判读。11-28 在宿主条件与 §13 相同（透明大页 `never`、`kernel.numa_balancing=0`、`ubturbo` 已停）、开跑时没有别人的 Firecracker 的情况下又跑了两次。

| 项 | 第一次 | 第二次 |
|---|---|---|
| 仓库提交 | e2b-infra `b0e9b9d` | e2b-infra `f9f963d`（test950 的 dbm 档改成多轮交替） |
| 命令 | `bash test950.sh dbm --new` | `bash test950.sh dbm --new`（默认 4 轮） |
| 结果目录 | `test950/results/20261128-180127-dbm/` | `test950/results/20261128-183027-dbm/` |
| 轮次 | 先关一轮、后开一轮，每个测点每侧 n = 20 | 4 轮按 ABBA 交替：第 1、3 轮先关后开，第 2、4 轮先开后关；每轮开测前回收网络命名空间；每个测点每侧 n = 80 |
| 时间 | 18:01～18:16 | 18:30～19:13 |
| 判定 | 5 步全部 **PASS** | 11 步全部 **PASS**：验收、关 / 开各 4 轮、合并表、回切冒烟（PASS 5 / FAIL 0 / SKIP 0） |

被测文件与第五轮（§12）相同：guest 内核 `6fdcd2d6…`，进程级 orchestrator `fbe72d14…`。

### 14.1 第一次：顺序与开关分不开

改写与第四轮一致，降到原来的 1/4～1/8.5。mix 组的 restore 差值都在 ±5 ms 以内，但固定 256 MiB 进程的六档 dirty，开的一侧 restore 都偏高（+1.7～+18.8 ms），散页 16 MiB 一档高 +38.7 ms。
开的一轮总是在关的一轮之后跑，先后顺序与开关是同一个变量，这一次判断不了 restore 变慢是不是 DBM 造成的。920B 同一天的同样测试里，dirty d=0、d=16 也是开的一侧高 16.7、14.4 ms，但 d=32～256 反过来低 4～18 ms。

### 14.2 第二次：交替 4 轮

下表是每一侧 4 轮合并后的中位数，单位 ms；差 = 开 − 关。

| 测点 | 改写：关 / 开 | 连续 checkpoint：关 / 开（差） | restore：关 / 开（差） |
|---|---:|---:|---:|
| mix d=0 | — | 8.6 / 8.8（+0.2） | 10.7 / 10.5（−0.2） |
| mix d=12 f=4 | 5.8 / 1.5 | 15.0 / 14.8（−0.1） | 15.6 / 15.3（−0.2） |
| mix d=24 f=8 | 11.5 / 2.9 | 19.4 / 19.4（+0.0） | 19.8 / 19.8（+0.0） |
| mix d=48 f=16 | 22.4 / 5.3 | 28.1 / 27.7（−0.4） | 28.3 / 27.8（−0.5） |
| mix d=70 f=0.001 | 35.4 / 7.8 | 37.7 / 36.5（−1.1） | 40.5 / 38.8（−1.6） |
| mix d=96 f=32 | 45.1 / 10.4 | 44.7 / 44.3（−0.4） | 44.8 / 44.7（−0.1） |
| mix d=192 f=64 | 90.3 / 20.3 | 84.4 / 90.0（+5.6） | 80.7 / 87.0（+6.2） |
| dirty d=0 | — | 13.8 / 14.4（+0.6） | 100.3 / 103.6（+3.2） |
| dirty d=16 | 7.3 / 2.0 | 17.0 / 20.0（+3.0） | 93.9 / 98.6（+4.6） |
| dirty d=32 | 14.9 / 4.0 | 21.6 / 25.4（+3.8） | 92.2 / 97.2（+5.0） |
| dirty d=64 | 28.8 / 7.1 | 35.4 / 36.4（+1.0） | 94.9 / 101.2（+6.3） |
| dirty d=128 | 57.0 / 13.8 | 54.6 / 56.3（+1.7） | 94.5 / 95.8（+1.3） |
| dirty d=256 | 113.6 / 26.6 | 95.1 / 95.7（+0.6） | 95.1 / 95.5（+0.5） |
| layout d=16 | 8.8 / 1.5 | 42.1 / 43.7（+1.6） | 98.7 / 100.4（+1.7） |
| layout d=64 | 29.7 / 4.2 | 103.6 / 103.6（+0.0） | 98.3 / 98.1（−0.2） |
| layout d=256 | 107.8 / 12.7 | 98.2 / 99.1（+0.9） | 95.2 / 95.2（−0.0） |

固定 256 MiB 进程各档的逐轮差值（开 − 关，中位数，ms）：

| 测点 | restore r1 / r2 / r3 / r4 | 连续 checkpoint r1 / r2 / r3 / r4 |
|---|---|---|
| dirty d=0 | +18.1 / −2.3 / +1.9 / +12.1 | +2.0 / +1.8 / +0.5 / +1.8 |
| dirty d=16 | +5.0 / +17.4 / −3.1 / +9.7 | +3.0 / +4.6 / +1.6 / +7.3 |
| dirty d=32 | +1.1 / −31.9 / −2.0 / +25.1 | +2.6 / −3.3 / +0.3 / +6.6 |
| dirty d=64 | +2.8 / +24.6 / +3.8 / +5.8 | −0.3 / +5.1 / +0.7 / +1.2 |
| dirty d=128 | +1.9 / +3.8 / −0.8 / −0.0 | +5.2 / +6.8 / +0.4 / +4.8 |
| dirty d=256 | −6.6 / −2.8 / +0.4 / +20.9 | −10.4 / +0.8 / −0.5 / +18.8 |
| layout d=16 | +5.9 / −12.0 / +2.4 / +21.4 | +4.3 / −0.7 / +2.2 / +3.0 |
| layout d=64 | +4.6 / −13.6 / −1.5 / +14.4 | +0.4 / −11.7 / −0.2 / +8.0 |
| layout d=256 | +15.7 / −5.9 / −13.7 / +0.6 | +9.9 / −1.7 / +0.0 / +8.3 |

- **改写降到原来的 1/3.7～1/8.5，所有测点、每一轮方向都相同。** 与第四轮和第一次一致。
- **restore 不受 DBM 影响。** 固定 256 MiB 的各档合并差值从第一次的 +1.7～+18.8 ms 缩到 +0.5～+6.3 ms，约为 95 ms 的 1%～7%。逐轮差值忽正忽负，单轮波动可达 ±30 ms，9 档里只有 dirty d=64 四轮同号。第一次的大差值主要来自先后顺序。
  原理上也是这样：DBM 只改变 checkpoint 之后负载第一次写页时缺不缺页，CRIU 写出和读回的页数不变。
- **连续 checkpoint 在固定 256 MiB 时可能多 1～4 ms。** dirty d=0、d=16、d=128 三档四轮都是开的一侧慢 0.4～7.3 ms，其余各档两个方向都有；mix 组两个方向都有。这个幅度在单轮波动之内，不算回归。
- **结论不变：** DBM 省的是负载在 checkpoint 之后改写内存的时间，checkpoint 与 restore 本身的耗时不变（[28](28-cost-model.md) §7）。

原始终端输出存于工作区 `rollback-reports/950-dbm-20261128/`（第一次）和 `rollback-reports/950-dbm-ab-20261128/`（第二次）。

---

## 15. 第八轮：修复 TUNSETOFFLOAD 之后的 compare（2026-11-30）

第六轮里沙箱级 restore 在 0～64 MiB 档的 p99 是 81～109 ms。2026-11-28 查明是 Firecracker 回滚恢复 tap 设备时每次都下发 `TUNSETOFFLOAD`，要等宿主的 `rtnl_lock`，而测试刚清完 netns、orchestrator 正在补网络槽位时这把锁很忙；修法是 offload 标志没变时不再下发（[第 54 章 §16](54-troubleshooting.md#16-宿主增删网络命名空间时-restore-变慢)）。这一轮在 950 上按 e2b-infra `f9f963d` 重打 RPM、重新部署之后再跑 compare。

| 项 | 值 |
|---|---|
| 仓库提交 | e2b-infra `f9f963d`（950 上工作区里多出来的仍是用 LFS 拉下来的包） |
| 命令 | `bash test950.sh compare --rounds 5 --new` |
| 被测文件 | 进程级：orchestrator `fbe72d14…`，gsd `8bc5dc49…`，guest 内核 `6fdcd2d6…`；沙箱级：orchestrator `3a140cc5…`；两侧共用的 Firecracker v1.13.1 换成 `ad30a141…`（第六轮是 `18f3faa7…`）；宿主内核 `6.6.0-159.4.3.154.oe2403sp4.aarch64` |
| 宿主条件 | 与第六轮相同：透明大页 `never`、`kernel.numa_balancing=0`、`compaction_proactiveness=0`，`ubturbo` inactive，没有 smap 模块。11-28 22:45 宿主崩溃过一次（kdump 记录为 hard lockup，当时别人加载了 smap 模块），11-30 上午别人又跑过 smap 迁移实验，所以开测前重启宿主，本次开机迁移记录 0 行。开跑时宿主上有 AgentENV 开机自启的 2 个空闲 Firecracker |
| 结果目录 | `test950/results/20261130-121718-compare/` |
| 时间 | 12:17～13:57，共 100 分钟：沙箱级每轮约 5 分钟，进程级每轮约 11 分钟（第六轮约 7 分 35 秒，见下），每步前回收网络命名空间约 1 分 10 秒 |
| 判定 | 12 步全部 **PASS**；进程级每轮测量 900 次、沙箱级 746 次，失败 0 |
| smap 检查 | 25 次，全部正常；本次开机迁出请求 0 次，内核迁移记录 0 行 |

- **沙箱级 restore 的 p99 降下来了。** 0～64 MiB 四档从 88.3、80.8、108.6、106.6 ms 降到 23.0、33.7、40.9、53.4 ms；并发 N = 8 的 restore p99 从 554.4 降到 119.1 ms。详见 [44](44-sandbox-vs-process-level.md) §4.3、§5.3。
- **其余数字与第六轮基本一致。** 各列 p50 相差多在 3 ms 以内，进程级各测点的 checkpoint、restore 没有可归因的变化。
- **进程级每轮慢了约 3 分半，但不在测量里。** 第 3 轮日志里每个测点各批之间的间隔都长了 2～3 秒，没有集中在某一步；表里的 checkpoint、restore、pause、resume 都没有变慢。原生 resume 的“起 Firecracker 到 API 可用”从 34～41 ms 变成 43 ms，是换了 Firecracker 二进制之后唯一能看到的变化。多出的时间在测量之外（建沙箱、删沙箱），没有再查。

原始终端输出存于工作区 `rollback-reports/950-test950-20261130/`。

---

## 本章要点

- 950 上第一轮 `950.sh all` 已跑完（2026-11-17），13 步全部 PASS；§8 的核对条件除第 11 条（运行期间机器上有没有别的负载，没有记录）外都满足。
- 同一天 `test950.sh standard` 的第二轮在独占机器上跑，验收与四组压测全部 PASS，功能计数、压测计数与第一轮相同；分档的增量 checkpoint 与 restore 中位数相差不超过 5.7 ms（§9）。
- 分档性能三轮的服务端中位数从 0 档的 8.2 / 8.5 ms（增量 checkpoint / restore）到 256 档的 88.7 / 83.6 ms；128 档第 2 轮明显偏高（全量基点 78.8、restore 68.8 ms），三轮中位数不受它影响。
- 2026-11-18 的第三轮（gsd `1a0a3b67…`）验收、压测、扩展压测全部 PASS；扩展压测第一次在 950 上跑，两个容量组跑满 1000 轮、校验全部一致；all 与 noworkers 两组的 `resource_exhausted` 从五十多次降到 0（§10）；分档性能三轮中位数与第二轮相差不超过 3.7 ms（§10.5）。
- 2026-11-23 的第四轮（guest 内核 `35b25505…`，带补丁 0004）验收与 A/B 全部 PASS。950 的 guest 有 DBM，checkpoint 之后改写内存的耗时降到原来的 1/4～1/9，每 MiB 省约 0.35 ms；两轮期间宿主上另有约 100 个 Firecracker 进程，checkpoint 与 restore 的差不判读（§11）。
- 同一天的第五轮（guest 内核 `6fdcd2d6…`，加了补丁 0005）验收与压测全部 PASS，压测计数与前几轮相同（§12）。
- 2026-11-27 的第六轮是宿主重启、停掉 smap 之后的 compare，5 轮交替 12 步全部 PASS，smap 检查 25 次全部正常；11-26 在 N = 16 并发时出现过的 `incomplete chunked read` 没有复现（§13）。
- 2026-11-28 的第七轮在没有别的负载的宿主上复测 DBM，关 / 开按 ABBA 交替 4 轮，11 步全部 PASS：改写降到原来的 1/3.7～1/8.5；restore 的差逐轮忽正忽负，不受 DBM 影响；固定 256 MiB 时连续 checkpoint 可能多 1～4 ms，在波动之内（§14）。
- 2026-11-30 的第八轮换上修过 `TUNSETOFFLOAD` 的 Firecracker 之后重跑 compare，12 步全部 PASS：沙箱级 restore 在 0～64 MiB 档的 p99 从 81～109 ms 降到 23～53 ms，其余数字与第六轮基本一致（§15）。
- 结果由 `criu-rollback/deploy/950.sh all` 里的验收、压测和回切冒烟产生，每张表的来源文件都已写明。
- 表的结构与第 35、37、38 章相同；V12 首次部署跳过，没有对应的表。
- 950 的第一轮结果是它自己的基线，920B 的耗时不是通过阈值，两者不相减。
- 填数之前按 §8 逐条核对，这里是之后填写 950 结果的唯一位置。
