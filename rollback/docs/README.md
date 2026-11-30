# E2B快照回滚技术手册

> 约 42 万字\
> 沙箱级、进程级两套快照回滚与 E2B 原生快照，九篇：完整教学、技术交接与评审验收共用一套内容。

本书讲两套在同一个活 E2B 沙箱里回退状态的做法：

- **沙箱级**（第二篇）：宿主侧保存和原地写回整台虚拟机的状态，按 `KASandbox_0904/deltabox-dev@57a30632cb9cb8eb67a35dd226d9ef4b40458af4` 讲解；
- **进程级**（第三篇）：guest 内的守护进程 gsd 用 CRIU 保存和恢复用户进程、用 overlayfs 热切层回滚文件，Firecracker 不改，按 `criu-rollback-dev@bc3cce913` 讲解，只支持 arm64 guest。

E2B 原生的 pause / resume 是两套共同的参照，它的精确增量在第四篇。两套的逐项对比、同负载性能对照和选型只在[第 44 章](44-sandbox-vs-process-level.md)。正式交付为本单文件 HTML 与 KASandbox 功能代码；各轮被测版本分别记录，不从讲解 SHA 推定。

默认客户已有 E2B、配套 SDK 和自己的部署方式。第八篇说明两套的使用、前提、配置、自检与验收。

全书的结论、条件和已测范围先看[第 1 章](01-delivery-and-reading.md)。

## 阅读入口

| 我想做什么 | 从这里开始 |
|---|---|
| 了解结论和边界 | [项目、交付范围与阅读方法](01-delivery-and-reading.md) → 沙箱级[能力与边界](03-goals-and-boundaries.md)、进程级[目标与取舍](15-goals-and-tradeoffs.md) |
| 选型：两套该用哪个 | [问题与定位](13-problem-and-scope.md) → [沙箱级与进程级](44-sandbox-vs-process-level.md) |
| 从头学习 | 第一篇 → [第二篇：沙箱级](04-architecture-and-flow.md) → [第三篇：进程级](13-problem-and-scope.md) → [第四篇：原生快照](29-native-snapshot.md) → [第五、六篇：验证与实测](32-test-methodology.md) → [第七篇：对比](44-sandbox-vs-process-level.md) |
| 评审和验收 | 测试体系（[沙箱级](32-test-methodology.md)、[进程级](33-testing-and-debug-kernel.md)）→ 功能（[沙箱级](34-functional-verification.md)、[进程级](35-920b-functional.md)）→ 950（[沙箱级](39-950-performance.md)、[原生](40-native-pause-resume.md)、[进程级](41-950-results.md)）→ [并发与长跑](42-concurrency-and-longrun.md) → 结论边界（[沙箱级](56-acceptance.md)、[进程级](43-gaps-and-boundaries.md)） |
| 使用接口 | 沙箱级：[SDK 快速上手](45-sdk-quickstart.md) → [语义、错误与并发](47-api-semantics.md)；进程级：[快速上手](46-quickstart.md) → [语义与使用边界](48-semantics-and-limits.md) → [失败语义](25-failure-semantics.md) |
| 部署、配置和排障 | 沙箱级：[前提与自检](49-build-and-self-check.md) → [配置与容量](51-configuration-and-capacity.md) → [观测](52-observability.md) → [排障](54-troubleshooting.md)；进程级：[部署](50-deployment.md) → [配置与可观测性](53-configuration-and-observability.md) → [排障](55-criu-troubleshooting.md) |
| 上机验收 | [沙箱级](56-acceptance.md)、[进程级](57-acceptance-runbook.md) |
| 接手开发 | 沙箱级：[总体架构](04-architecture-and-flow.md) → [开发与验证](58-development.md)；进程级：[总体架构](16-architecture.md) → [继续开发](59-extending.md)；[现状与方向](60-status-and-directions.md) |

950 是实测主线；沙箱级 920B 的性能与平台差异在第 36 章，详细数据在附录 B；工程修复案例沙箱级在附录 C，进程级在附录 D～F。已测、跳过和待验证范围随结果标注。

HTML 支持分篇折叠目录、章节小节展开和当前章高亮。右上角的太阳／月亮图标可切换阅读配色，并在浏览器允许本地存储时记住选择。点击流程图或附录配图可居中放大查看，滚轮或双指缩放，放大后拖动查看细节；双击切换细节与全图，点击图外空白或按 Esc 关闭。

## 怎么读

第二、三篇按套讲设计，彼此不依赖，可以只读其中一篇；第五、六、八篇按主题把两套的章并排放，同一主题下沙箱级在前，标题前写明“沙箱级：”或“进程级：”。每一章开头的“本章目标”列出读完应能回答的问题，结尾的“本章要点”是复习用的摘要。后面的章会用前面的概念；前面的章需要后面的结论时，写明在哪一章。合并前的旧章号对应现在哪一章，查[附录 A §8](A-reference.md#8-章目表新旧编号对照)。

## 全书目录

### 第一篇　导论与基础

- [01　项目、交付范围与阅读方法](01-delivery-and-reading.md)
- [02　沙箱、microVM 与快照基础](02-background.md)

### 第二篇　沙箱级：设计与实现

- [03　设计目标、能力边界与方案选择](03-goals-and-boundaries.md)
- [04　总体架构与端到端流程](04-architecture-and-flow.md)
- [05　脏页跟踪与 HDBSS](05-dirty-tracking-and-hdbss.md)
- [06　内存差分树](06-memory-diff-tree.md)
- [07　磁盘分层与回收](07-disk-layering.md)
- [08　Firecracker 接口契约](08-firecracker-contract.md)
- [09　进程内原地回滚](09-in-place-rollback.md)
- [10　设备、网络与时间状态](10-device-network-time.md)
- [11　失败语义与正确性不变量](11-failures-and-invariants.md)
- [12　状态、并发、持久性与生命周期](12-state-and-lifecycle.md)

### 第三篇　进程级：设计与实现

- [13　进程级回滚：问题与定位](13-problem-and-scope.md)
- [14　CRIU 与增量内存原理](14-criu-and-incremental-memory.md)
- [15　设计目标、约束与取舍](15-goals-and-tradeoffs.md)
- [16　总体架构、请求路径与鉴权](16-architecture.md)
- [17　guest 启动、根文件系统与模板注入](17-guest-boot-and-injection.md)
- [18　overlayfs 热切层：机制](18-overlay-hot-switch.md)
- [19　overlayfs 热切层：切换一致性](19-overlay-switch-consistency.md)
- [20　overlayfs 热切层：缓存、竞争与回收](20-overlay-cache-and-reclaim.md)
- [21　用户进程树与多树](21-process-trees.md)
- [22　checkpoint 的实现](22-checkpoint.md)
- [23　restore 的实现](23-restore.md)
- [24　端到端走查](24-end-to-end.md)
- [25　失败语义与 degraded](25-failure-semantics.md)
- [26　状态、并发与容量](26-state-concurrency-capacity.md)
- [27　已知限制与未闭合项](27-known-limits.md)
- [28　性能原理：代价模型](28-cost-model.md)

### 第四篇　原生快照与精确增量

- [29　原生快照的机制与成本](29-native-snapshot.md)
- [30　精确增量的设计与实现](30-native-precise-increment.md)
- [31　两种快照的分工、配合与代价](31-native-cooperation-and-cost.md)

### 第五篇　测试与功能验证

- [32　沙箱级：测试体系、环境与测量口径](32-test-methodology.md)
- [33　进程级：测试体系与调试内核](33-testing-and-debug-kernel.md)
- [34　沙箱级：功能正确性与覆盖范围](34-functional-verification.md)
- [35　进程级：920B 功能结果](35-920b-functional.md)

### 第六篇　性能实测

- [36　沙箱级：920B 性能与平台差异](36-920b-performance.md)
- [37　进程级：920B 性能结果](37-criu-920b-performance.md)
- [38　进程级：920B 压测结果](38-920b-stress.md)
- [39　沙箱级：950 性能分档与 HDBSS 实测](39-950-performance.md)
- [40　原生 pause / resume 分档实测](40-native-pause-resume.md)
- [41　进程级：950 结果](41-950-results.md)
- [42　沙箱级：并发与长跑](42-concurrency-and-longrun.md)
- [43　进程级：缺口与结论边界](43-gaps-and-boundaries.md)

### 第七篇　两套对比

- [44　沙箱级与进程级：设计差异与性能](44-sandbox-vs-process-level.md)

### 第八篇　使用、部署与运维

- [45　沙箱级：SDK 快速上手](45-sdk-quickstart.md)
- [46　进程级：快速上手](46-quickstart.md)
- [47　沙箱级：接口语义、错误、超时与并发调用](47-api-semantics.md)
- [48　进程级：语义与使用边界](48-semantics-and-limits.md)
- [49　沙箱级：构建、部署前提与能力自检](49-build-and-self-check.md)
- [50　进程级：部署](50-deployment.md)
- [51　沙箱级：配置与容量规划](51-configuration-and-capacity.md)
- [52　沙箱级：日志、指标与分段计时](52-observability.md)
- [53　进程级：配置与可观测性](53-configuration-and-observability.md)
- [54　沙箱级：按症状排障](54-troubleshooting.md)
- [55　进程级：排障](55-criu-troubleshooting.md)
- [56　沙箱级：验收流程、结果判读与结论边界](56-acceptance.md)
- [57　进程级：上机验收](57-acceptance-runbook.md)

### 第九篇　接手开发与后续方向

- [58　沙箱级：代码入口、修改指引与开发验证](58-development.md)
- [59　进程级：继续开发](59-extending.md)
- [60　现状与方向](60-status-and-directions.md)

### 附录

- [附录 A　术语、代码地图、文件格式与速查](A-reference.md)
- [附录 B　沙箱级 920B 测试明细](B-920b-results.md)
- [附录 C　沙箱级工程修复案例](C-evolution-and-cases.md)
- [附录 D　进程级问题处理与修复历程](D-issue-resolution.md)
- [附录 E　进程级案例：restore 慢的归因](E-restore-slowness-case.md)
- [附录 F　进程级案例：修复后回退的归因](F-regression-case.md)
- [附录 G　代码规模与统计口径](G-code-size.md)
- [附录 H　测试环境、轮次与工具索引](H-environment-and-tools.md)

## 体例

**代码引用。** 进程级各章写成"`函数名`（`文件:行号`）"，代码基准是 `criu-rollback-dev@bc3cce913`。gsd 的核心包路径统一简写为 `ckpt/`，即 `packages/gsd/internal/services/checkpoint/`。内核补丁只引用"补丁文件名 + 函数名"，不引行号：`0002-overlayfs-hot-switch-checkpoint.patch` 是初始实现的补丁，`0003-overlayfs-hot-switch-fixes.patch` 是其上的全部修复。完整的代码地图在[附录 A](A-reference.md)。

**交叉引用。** 沙箱级各章的链接文字写成“第 N 章”，进程级各章只写章号，如 `[37](37-criu-920b-performance.md)`；附录写 `[附录 D](D-issue-resolution.md)`；需要指到节时写出节名，章内用 `§x.y`。

**数字纪律。** 判定性的实测数字只在第五、六篇的结果章。进程级完整功能与压测以 2026-10-08 的确认验证为准，2026-10-16 的六档分档和 2026-11-06 的全流程复测单列。进程级的每个数字在 [43](43-gaps-and-boundaries.md) 的出处表里能找到来源文件；沙箱级的轮次与结果来源在[附录 H §5](H-environment-and-tools.md#5-轮次与结果来源索引)，920B 数据的来源与条件在[附录 B §12](B-920b-results.md#12-数据的来源与条件)。其他章举数时当场标明平台、日期、代码版本和口径，这些数只为说明原理或过程，不能与结果章的数相减。不同平台、不同口径的同名指标不互相比较。容量单位用 MiB / GiB，时间用 ms。

**平台标签。** "新 920B"指 192.168.45.47 这台机器；"旧 920B"指已退役的那台，只在案例附录作为历史数据出现。950 是客户平台和实测主线，两套在 950 上的各轮见[第 39 章](39-950-performance.md)、[第 41 章](41-950-results.md)，同负载对照见[第 44 章](44-sandbox-vs-process-level.md)。

**路径与命名。** 进程级的命令和路径按运行时布局写：宿主 `/fc-criu/gsd`、`/fc-criu/orchestrator`、`/fc-criu/kernels/vmlinux-6.1.158/vmlinux.bin`，模板名 `base-criu`。2026-11-17 之前的布局是 `/fc-gsd/`、模板 `base-gsd`，第 35、37、38 章与附录里的实测记录保留当时的名字。结果文件里的开发期产物名只在 [35](35-920b-functional.md) 的条件标签、[43](43-gaps-and-boundaries.md) 的出处表和[附录 A](A-reference.md) 的对照表里出现。

**措辞。** "初始实现"指修复之前的代码；"修改前 / 修复后"指同一份代码的两个阶段；"沙箱级"指第二篇的方案，"进程级"指第三篇的方案；"回滚"即 restore；拍快照的操作写 checkpoint，只有引用接口名时才写 `CreateCheckpoint`、`create()`。过程性的叙述（先怀疑什么、后来推翻什么）只在[附录 E](E-restore-slowness-case.md)、[附录 F](F-regression-case.md) 和 [19](19-overlay-switch-consistency.md)、[20](20-overlay-cache-and-reclaim.md) 各主题的"根因"小节里，其余章只写现状。

**只此一处的表。** 进程级的目录与层布局（[16](16-architecture.md)）、错误表（[25](25-failure-semantics.md)）、已知限制表（[27](27-known-limits.md)）、缺口表（[43](43-gaps-and-boundaries.md)）、两种方案的对比表（[44](44-sandbox-vs-process-level.md)，全书唯一）、开关总表与计时键（[53](53-configuration-and-observability.md)）、问题处理总表（[附录 D](D-issue-resolution.md)）。沙箱级的不变量清单只在[第 11 章 §9](11-failures-and-invariants.md#9-不变量清单)，开关总表在[第 51 章](51-configuration-and-capacity.md)。别的章需要时链接过去，不复述。

## 相关材料

| 位置 | 是什么 |
|---|---|
| [`criu-rollback/deploy/`](../../criu-rollback/deploy/README.md) | 进程级的部署与切换入口（`950.sh`） |
| [`criu-rollback/scripts/`](../../criu-rollback/scripts/README.md) | 进程级的脚本：验收（`acceptance/`）、压测（`stress/`）、探针（`probes/`）、切栈（`ops/`）、调试内核的 config 与说明（`kernel/`） |
| [`criu-rollback/validation/`](../../criu-rollback/validation/README.md) | 进程级已复核的结果摘要、版本和数据依据 |
| [`rollback/scripts/`](../scripts/README.md) | 沙箱级的验收与补充测试脚本 |
