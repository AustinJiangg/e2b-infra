# 01 · 项目、交付范围与阅读方法

## 本章目标

读完本章，应当能回答这几个问题：

- 两套快照回滚各解决什么问题、交付物是什么，和 E2B 原生 pause / resume 是什么关系；
- 全书的主要结论是什么，每条结论在什么条件下成立，哪些范围测过、哪些没有测过；
- 沙箱级、进程级一次 checkpoint、一次 restore 各经过哪几章；
- 按自己的目标该读哪几章。

本章的数字全部摘自后面的章节，条件和样本量随数字一起写出，完整数据在所链接的章节里。

## 1. 这个项目解决什么问题

AI Agent 在 E2B 沙箱里执行任意命令，中途经常需要退回到之前某一步的状态重试。扔掉沙箱重做一遍有三个问题：耗时长，会重复调用外部 API，重做的环境也不保证和原来逐字节相同。这个需求有三个特征：一个任务里要退十几次（高频）；回退发生在 Agent 的决策循环里（低延迟）；沙箱的 IP、端口映射和连接不能中断（[第 2 章](02-background.md)）。

E2B 原生的 pause / resume 要停掉沙箱，resume 时新建 Firecracker 进程，代价由固定开销和工作集决定，不随回退量变小（[第 3 章](03-goals-and-boundaries.md)）。本特性增加了另一条路径：**在同一个活沙箱里保存和恢复虚拟机状态**。

- `sandbox.checkpoint` 提供四个接口：`create`（执行 checkpoint）、`restore`、`list`、`delete`。
- 保存的状态包括 guest 内存、vCPU、中断控制器、设备逻辑状态和根盘。restore 保留当前的 Firecracker 进程、宿主资源和沙箱标识。
- 历史是一棵树，可以分支，也可以在保留的 checkpoint 之间前滚和回退。
- checkpoint 绑定所属活沙箱的当前生命周期，不跨 orchestrator 重启、不跨节点，也不跨原生 pause / resume。长期保存和重建用原生快照（[第 31 章](31-native-cooperation-and-cost.md)）。
- 外部数据库、已发出的 API 请求和跨 restore 的 TCP 连接不随 guest 回退，使用方按[接口语义](47-api-semantics.md)处理。

客户参考线是**增量 checkpoint ≤ 200 ms、原地 restore ≤ 100 ms**，按客户端墙钟 p50 判定，p99 并列给出，首次全量 checkpoint 单列不判定（[第 3 章](03-goals-and-boundaries.md)）。

上面说的是**沙箱级快照回滚**（第二篇）：在虚拟机外面，由宿主保存和写回整台虚拟机的状态。本项目还交付了另一套做法，**进程级快照回滚**（第三篇）：在沙箱内部由守护进程 gsd 用 CRIU 保存和恢复用户进程，用 overlayfs 热切层回滚文件，Firecracker 不需要改动。两套用同一组 SDK 接口名（`create` / `restore` / `list` / `delete`），回滚的范围、代价的形状和失败的后果都不同：

| | 沙箱级 | 进程级 |
|---|---|---|
| 回滚什么 | 整台虚拟机：guest 内存、vCPU、设备状态、根盘 | uid 1000 的用户进程树和 overlay 根文件系统 |
| 谁来做 | 宿主侧 orchestrator 和分叉的 Firecracker | guest 内的 gsd 守护进程，Firecracker 不改 |
| restore 怎么做 | 向活的 Firecracker 进程原地写回变化的页和设备状态 | 杀掉当前用户进程，由 CRIU 按镜像重建 |
| 代价随什么变 | 回退跨度（改了多少） | 被恢复进程的大小、进程树数 |

两套都和 E2B 原生的 pause / resume 并列：原生快照负责长期保存和跨节点，两套快照回滚负责同一个活沙箱里的高频回退。原生 pause 的导出量在本项目里也做了精确增量（第四篇）。逐项对比、同负载的性能对照和选型在[第 44 章](44-sandbox-vs-process-level.md)。

## 2. 交付物与代码基准

| 内容 | 位置 | 属于交付物吗 |
|---|---|---|
| 沙箱级功能代码 | KASandbox 同仓 `deltabox-dev` 分支的 `packages/`、`firecracker/` 和 `py-sdk/` | 是 |
| 进程级功能代码 | KASandbox 同仓 `criu-rollback-dev` 分支：`packages/gsd/`（gsd）、`packages/orchestrator/`（模板注入）、`fc-kernels/`（guest 内核补丁）、`py-sdk/` | 是 |
| 单元测试 | 同仓的 Go、Rust 和 SDK 测试 | 随代码保留 |
| 本手册 | 单文件 HTML，包含理解两套机制、使用接口和审阅结果所需的内容 | 是 |
| e2b-infra 与 RPM | 950 测试部署方式，包括上机测试工具、进程级的切栈入口 `criu-rollback/deploy/` 和手册源文件 | 否 |

客户已有 E2B 和配套 SDK，采用自己的部署方式。本书说明两套的前提、组件配对、配置和能力自检（沙箱级[第 49 章](49-build-and-self-check.md)，进程级[第 50 章](50-deployment.md)），不讲完整的 E2B 部署。

**沙箱级的代码基准**是 `KASandbox_0904` 的 `deltabox-dev@57a30632cb9cb8eb67a35dd226d9ef4b40458af4`。已合入 openEuler KASandbox `deltabox` 的首次 MR 基线是 `0f9b58f`，此后的开发改动合入交付分支尚未完成，所以本书讲的是这个固定开发版本，不表示所有分支内容一致。各轮测试的被测版本分别记录，不从讲解基准推定。

**进程级的代码基准与记法**：

这套代码分两个阶段形成。初始实现能跑通主路径；之后审读代码整理出一份 36 条的问题清单，逐批修复，并在新 920B 的验证中又发现和修掉了一批清单之外的内核问题。
结果是初始实现之上的 28 个提交，加上一个合并了全部内核侧修复的补丁（`0003-overlayfs-hot-switch-fixes.patch`，原始的热切层补丁
`0002-overlayfs-hot-switch-checkpoint.patch` 保持原样）。

进程级各章写现状，只有四处保留过程：

- [附录 D](D-issue-resolution.md)：问题清单每一组的处理结果，以及几项方向性决定的理由；
- [附录 E](E-restore-slowness-case.md)、[附录 F](F-regression-case.md)：两个性能案例，保留了"先怀疑什么、后来推翻什么"的过程；
- [19](19-overlay-switch-consistency.md)、[20](20-overlay-cache-and-reclaim.md)：每个修复主题的"根因"小节。

进程级各章说"初始实现""修改前""修复后"时，指的就是这两个阶段。

进程级的代码引用以 `criu-rollback-dev` 分支的提交 `bc3cce913` 为准，写成"函数名（文件:行号）"的形式。
它在 `259f1a25c` 之上多两个提交：`dcca61266`（SDK 向 gsd 发送流量令牌，[16](16-architecture.md)）和 `bc3cce913`（`slot.go` 的 `VethName()`）；gsd 和内核补丁没有变化。
作为测试条件出现的 `259f1a25c` 指当时被测的版本。
gsd 守护进程的核心包路径较长，统一简写为 `ckpt/`，即 `packages/gsd/internal/services/checkpoint/`；
内核补丁只引用补丁文件名和函数名。完整的代码索引在 [附录 A](A-reference.md)。

## 3. 总体结构

### 3.1 沙箱级

![总体结构：SDK、宿主 orchestrator、分叉 Firecracker、KVM 四个层次与产物目录](img/01-1-总体结构.svg)

图中有四个层次：SDK 发请求，orchestrator 编排并持有账本，分叉的 Firecracker 读写内存与设备状态，KVM 和硬件提供脏页信息。全书反复用到两个设计选择：

- **控制面在宿主侧。** 做 checkpoint 要暂停虚机，沙箱里的程序无法暂停自己，所以请求虽然发往沙箱的 49984 端口，却在 orchestrator 的代理处被截下，由宿主应答。沙箱内因此不需要任何代理程序（[第 4 章](04-architecture-and-flow.md)）。
- **restore 是原地写回，不是重建。** restore 不新建 Firecracker 进程，而是向活进程写回发生变化的页和设备状态，代价随回退跨度变化，不随虚机规格变化（原理在[第 2 章](02-background.md)，实现在[第 9 章](09-in-place-rollback.md)）。

### 3.2 进程级

**在沙箱不停机的前提下，把沙箱里的用户进程和根文件系统退回过去某一时刻。**

做这件事的是一个叫 gsd（Guest Sandbox Daemon）的守护进程。它以 root 身份运行在每个沙箱（Firecracker 虚拟机）**内部**，
监听 49984 端口，对外提供四个接口，挂在 Python SDK 的 `sandbox.checkpoint` 下：

- **checkpoint**（`create`）：把此刻的用户进程和根文件系统记下来，得到一个 checkpoint ID；
- **restore**：把用户进程和根文件系统放回某个 checkpoint 那一刻；
- **list / delete**：列出、删除本沙箱的 checkpoint。

本书把 restore 也叫"回滚"，两个词是同一个意思。

实现上它把一次快照拆成两半，各用一种机制：

- **进程那一半用 CRIU**。CRIU 是一个用户态工具，能把一组运行中的进程连同内存、打开的文件、寄存器保存成镜像文件，
  之后再按镜像把它们原样建回来。gsd 对沙箱里的每一棵用户进程树各调一次 CRIU，并利用内核的 soft-dirty 机制做增量：
  第二次起只保存上一次以来改过的内存页（原理见 [14](14-criu-and-incremental-memory.md)）。
- **文件那一半用 overlayfs 热切层**。沙箱的根文件系统是一个 overlay：只读的基础镜像在下，一个可写层在上。
  checkpoint 时把当前可写层原地变成只读层、换上一个新的空可写层；restore 时把整个层栈切回 checkpoint 时的样子。
  切换通过一个自定义的内核 ioctl 完成，根文件系统不卸载，也不搬数据（机制见 [18](18-overlay-hot-switch.md)）。

所以这套方案由四块组成，同在一个代码仓库里：guest 内的 **gsd 守护进程**、打了补丁的 **guest 内核**、
建模板时把 gsd 装进沙箱的 **orchestrator 注入逻辑**，以及 **Python SDK**。Firecracker 本身没有改动。

一个 AI Agent 在沙箱里执行多步任务：装依赖、改配置、跑构建、跑测试。某一步把环境搞坏了，它想回到上一步结束时的状态，
换个做法重试。对很多这样的任务来说，值得保存的状态只有两样：**用户自己起的进程**，和**文件**。
内核里的状态、系统服务的状态、没写完的页缓存，任务并不关心。

gsd 正是按这个范围做的：只保存 uid 1000 的用户进程和 overlay 根文件系统，别的一概不碰。
范围小带来两个直接后果，贯穿进程级各章：

- **拍得少**：一次 checkpoint 写下的只是用户进程改过的内存页；文件那一半只是一次层切换，数据早就在可写层里，不需要再搬一遍
  （唯一的例外是 checkpoint 那一刻正以可写方式打开着的文件，要拷贝一份，见 [19](19-overlay-switch-consistency.md)）；
- **回滚要重建进程**：restore 不能把内存"写回"一个活着的进程，只能把当前的用户进程全部杀掉，再由 CRIU 按镜像重新建出来。
  所以 restore 的耗时主要取决于被恢复的进程有多大，而不是这一步改了多少。

问题的完整定义和定位见 [13](13-problem-and-scope.md)。

适用与不适用：

**适用**：

- Agent 或自动化任务在沙箱里逐步执行，需要"走坏了就退回上一步"，而要退回的状态就是用户进程加文件；
- 在同一个起点上尝试多种做法：restore 之后再 checkpoint 会形成分支，历史是一棵树（[26](26-state-concurrency-capacity.md)）；
- 沙箱里除了被回滚的用户进程之外，还有一些不希望跟着回滚的东西：envd、系统服务和内核都不在回滚范围里，restore 前后一直在运行。

**不适用**：

- **需要连内核状态一起回滚**：内核态、页缓存、root 起的系统服务都不在回滚范围里（[13](13-problem-and-scope.md)）；
- **进程用了 CRIU 保存不了的东西**：这样的进程 checkpoint 会失败，错误信息里带 CRIU 日志的尾部（[48](48-semantics-and-limits.md)）；
- **跨沙箱、跨宿主、长期保存**：镜像放在沙箱内部的内存文件系统里，层放在沙箱自己的根盘上，都随沙箱消失（[15](15-goals-and-tradeoffs.md)）；
- **x86 的沙箱**：目前只支持 arm64 的 guest（[15](15-goals-and-tradeoffs.md)）；
- **撤销对外部世界的影响**：已经发出去的请求、写进外部数据库的数据，任何快照都退不回来。

### 3.3 进程级主线：一次 checkpoint、一次 restore 各经过哪几章

第三篇可以看成是在反复放大这两条路径上的某一步。先把路径列出来，读每一章时知道自己在哪一步。

![一次 checkpoint、一次 restore 各段经过的章](img/01-2-全书主线.svg)

#### 一次 checkpoint

| # | 这一步做什么 | 原理 / 实现在哪 |
|---|---|---|
| 1 | SDK 把请求发到沙箱地址的 49984 端口，带上沙箱的 access token | 用法 [46](46-quickstart.md)；请求路径 [16](16-architecture.md) |
| 2 | 宿主的代理把请求转进沙箱；gsd 校验 token | [16](16-architecture.md) |
| 3 | gsd 取串行锁，检查自己是否处于可服务状态 | [26](26-state-concurrency-capacity.md)、[25](25-failure-semantics.md) |
| 4 | 扫描一次 `/proc`，找出全部用户进程树的根，记下每个进程此刻是否停着 | [21](21-process-trees.md) |
| 5 | 预检：树与树之间有没有共用的管道或 socket；镜像放不放得下 | [21](21-process-trees.md)、[26](26-state-concurrency-capacity.md) |
| 6 | 对每棵树各做一次 CRIU dump，做完的树停在原地；能做增量的树只写脏页 | 原理 [14](14-criu-and-incremental-memory.md)；实现 [22](22-checkpoint.md) |
| 7 | 所有树都停住之后，把当前可写层沉成只读层，换上新的空可写层 | 机制 [18](18-overlay-hot-switch.md)；并发与内核侧保证 [19](19-overlay-switch-consistency.md)、[20](20-overlay-cache-and-reclaim.md) |
| 8 | 给刚才保存过的进程重新清一次 soft-dirty，再让它们继续运行 | 为什么要重清 [14](14-criu-and-incremental-memory.md)；实现 [22](22-checkpoint.md) |
| 9 | 记录这个 checkpoint，把状态写进状态文件，把各阶段耗时随响应返回 | [26](26-state-concurrency-capacity.md)、[53](53-configuration-and-observability.md) |
| 10 | 任何一步失败：放开已停住的进程，删掉这次的镜像，沙箱回到原状 | [25](25-failure-semantics.md) |

#### 一次 restore

| # | 这一步做什么 | 原理 / 实现在哪 |
|---|---|---|
| 1 | 请求进到 gsd、校验 token、取串行锁，找到目标 checkpoint | [16](16-architecture.md)、[26](26-state-concurrency-capacity.md) |
| 2 | 杀进程之前把能查的都查完：每棵树的镜像和它依赖的父镜像都在；切层要用的目录建好 | [23](23-restore.md) |
| 3 | 扫描当前的用户进程 | [21](21-process-trees.md) |
| 4 | **把当前的用户进程全部杀掉**（先冻住、确认没有新进程冒出来、再杀）。这是 restore 的提交点 | [21](21-process-trees.md)、[23](23-restore.md) |
| 5 | 把 overlay 的层栈切回目标 checkpoint 的样子，换上全新的可写层 | [18](18-overlay-hot-switch.md)、[19](19-overlay-switch-consistency.md) |
| 6 | 按保存时的顺序，对每棵树各做一次 CRIU restore；恢复出来的进程用原来的 PID 继续运行 | [14](14-criu-and-incremental-memory.md)、[23](23-restore.md) |
| 7 | 记下"下一次增量以这个 checkpoint 为父"，写状态文件，后台回收不再需要的目录 | [23](23-restore.md)、[26](26-state-concurrency-capacity.md) |
| 8 | 失败时分两种：第 4 步之前失败，什么都没动；第 4 步之后失败，进程已经没了，沙箱进入降级状态，只能再 restore 一次 | [25](25-failure-semantics.md) |

把这两条路径完整走一遍、并标出每个计时字段落在哪一步的是 [24](24-end-to-end.md)。

有一点值得先记住：文件系统和进程是在同一段"进程全部停着"的窗口里拍下的（checkpoint 的第 6～8 步），
所以镜像里的进程状态和沉下去的文件系统是同一时刻的；但两次都没有暂停虚拟机，沙箱里的其他进程一直在运行。
这既是"不停机"的含义，也是 [19](19-overlay-switch-consistency.md)、[20](20-overlay-cache-and-reclaim.md) 两章存在的原因：
层在切换的时候，那些不归 gsd 管的进程可能正在读写文件。

沙箱级的同一条主线在[第 4 章](04-architecture-and-flow.md) §7、§8 逐步展开。

## 4. 沙箱级：关键结论

### 4.1 读数规则（两套通用）

- **平台不混用。** 950 的脏页后端是 HDBSS（`hdbss`），是客户平台和实测主线。920B 没有 HDBSS，脏页后端是 KVM 软件写保护（`kvm-wp`），是开发和长跑平台。920B 的数字不是 950 指标，两边的差值也不能算作 HDBSS 收益。
- **口径不混用。** 客户端墙钟包含网络往返和服务端全部工作，用于达标判定；服务端 `total` 是服务端总耗时；`frozen` 是虚机被暂停的时长（[第 32 章](32-test-methodology.md)）。
- **流程、断言和性能分开判断。** 脚本 PASS 表示流程和断言通过，不表示每档性能都在线内。

### 4.2 性能：950 上哪些档位达标

条件：950（Kunpeng 950 7592C），2026-11-18，`hdbss`，宿主没有配置 UB，产物盘 ext4，模板 `base`（内存产物 2048 MiB），单沙箱串行，内存与文件按 3:1 混合，perf-full 1040 次增量迭代全部为增量模式；orchestrator sha256 `e54489e4…`。下表是客户端墙钟，单位 ms；p99 用最近秩法，n = 60 时等于本轮最大值，不代表长期尾延迟。原始 JSONL 没有回传，统计值取自日志（[第 39 章](39-950-performance.md)）。

| 混合档（名义改动） | n | checkpoint p50 / p99 | restore p50 / p99 | 判定 checkpoint / restore |
|---|---|---|---|---|
| 0 MiB | 100 | 15.5 / 20.0 | 19.0 / 28.6 | 达标 / 达标 |
| 64 MiB | 100 | 37.3 / 49.7 | 37.3 / 50.3 | 达标 / 达标 |
| 128 MiB | 60 | 66.2 / 80.1 | 54.5 / 72.6 | 达标 / 达标 |
| 192 MiB | 60 | 91.7 / 113.8 | 76.5 / **109.0** | 达标 / p50 达标、p99 超线 |
| 256 MiB | 60 | 119.0 / 143.2 | 99.8 / **123.2** | 达标 / p50 正好在线上、p99 超线 |
| 512 MiB（极限档） | 30 | **219.5 / 253.1** | **189.6 / 229.0** | 超线 / 超线 |

- 混合 0～128 MiB 共七档两项的 p50、p99 全部达标，这个结论只覆盖已测档位，不是连续区间的保证。纯内存 4～128 MiB、纯文件 4～64 MiB、只读触碰 192 MiB 也都达标。
- 192 MiB 档 restore 60 个样本里只有最大的一个超线（第二大的是 94.6 ms）。p99 换一种取法（第 59 个排序值）就是 94.6 ms，判达标；[第 39 章](39-950-performance.md)两种都写了。
- checkpoint 的增长主要来自文件：每 MiB 文件约 1.29 ms，每 MiB 内存约 0.09 ms。测试是写完 `sync` 立刻 checkpoint，这是文件代价最贵的情况（[第 39 章 §5.4](39-950-performance.md#54-写文件的代价由什么决定)）。
- 首次全量 checkpoint 单列：三次墙钟为 0.50 / 0.53 / 0.41 s，内存产物 2048 MiB。
- 同一 checkpoint 连续 restore 100 次，墙钟 p50 / p99 / 最大为 9.62 / 16.2 / 17.6 ms。这个负载没有每次制造新改动，不能代替分档结果。
- 2026-11-17 那一轮（宿主配置了 UB，另一份二进制）的十二档判定与此相同，见[第 39 章 §10](39-950-performance.md#10-第一轮2026-11-17-standard配置了-ub)。
- 920B 的单沙箱分档（`kvm-wp`，页缓存全热，1040 次迭代）里，512 MiB 档 checkpoint p50 / p99 为 176.7 / 183.9 ms，restore 为 108.2 / 113.0 ms，restore 超线（[第 36 章](36-920b-performance.md)、[附录 B](B-920b-results.md)）。

与原生路径并列。原生 pause / resume 的数据来自 950 上同一天、同一部署的 `test950.sh native`（每档独立沙箱，n = 24），负载构造不同，所以只说明量级，不是同条件的精确对比（[第 40 章 §3.5](40-native-pause-resume.md#35-两套代码上各跑一遍2026-11-18)）。

| 总改动 | checkpoint 墙钟 p50 | 原生 pause p50 | restore 墙钟 p50 | 原生 resume p50 |
|---|---|---|---|---|
| 0 MiB | 15.5 | 247.2 | 19.0 | 99.2 |
| 16 MiB | 20.0 | 267.9 | 23.6 | 102.4 |
| 64 MiB | 37.3 | 301.0 | 37.3 | 104.7 |
| 128 MiB | 66.2 | 351.5 | 54.5 | 105.7 |
| 256 MiB | 119.0 | 427.1 | 99.8 | 115.8 |

resume 这一列不能只看数字：resume 返回时内存页还没有加载，256 MiB 档恢复后第一次读完内存负载要比快照前慢 92.8 ms；restore 返回时内存已经写回。resume 还换了一代 Firecracker 进程，这一代之前的 checkpoint 全部失效（[第 47 章](47-api-semantics.md)）。

### 4.3 正确性

| 平台与日期 | 项 | 结果 |
|---|---|---|
| 950，2026-11-17 | `smoke` | 5 PASS / 0 FAIL / 0 SKIP（开头、结尾各一次）；宿主预检 19 PASS；`checkpoint_verify.py` 59 / 59 |
| 950，2026-11-17 | 默认 `func` | 17 PASS / 0 FAIL / 5 SKIP：16 个 crtest 用例全过、863 条硬断言；SDK 异常语义 pytest 因客户端未装 pytest 跳过 |
| 950，2026-11-17 | HDBSS 专项 | 69 次增量迭代，MD5 不一致 0，非增量 0 |
| 950，2026-11-18 | HDBSS order 1 与 order 9 | 两个 order 各 63 次增量迭代，MD5 不一致 0，非增量 0 |
| 920B，2026-09-29 | RPM 部署件上的两次回归 | `smoke` 均为 5 / 5，`func` 均为 PASS 17 / FAIL 0 / SKIP 4 |
| 920B | 重启、配额与故障注入（`3539c45df`） | 10 项全过，这些项在 950 上跳过 |
| 开发代码 | Firecracker Rust 单测 | 1554 passed / 0 failed |

详情见[第 34 章](34-functional-verification.md)和[附录 B](B-920b-results.md)。正确性检查的核心是让被 `kill -9` 的进程带着原来的 PID 和启动时刻回来，这个结果证明恢复的是完整内存现场（[第 2 章](02-background.md#65-一个判断快照是否正确的强判据)）。

### 4.4 并发与长跑

| 平台与负载 | 条件 | 结果 |
|---|---|---|
| 950 跨沙箱突发 | 2026-11-17，`hdbss`，ext4，N = 1～16，每代改 48 MiB 内存加 16 MiB 文件；每步只有 N 个样本，客户端墙钟 | N = 16 时 cp1、cp2 的 p50 / max 为 43 / 151、33 / 38 ms；三次 restore 为 202 / 281、142 / 183、365 / 410 ms，同时宿主产物盘写入 37.5 GB；完成的 restore 现场全部一致。**1 次 restore 服务端约 140 ms 已完成，客户端没收到应答，等满 300 s 超时**；原因是 SDK 客户端的连接池，已修，2026-11-18 两次复跑 A / D 段 0 失败（[第 42 章](42-concurrency-and-longrun.md)） |
| 950 同沙箱四调用方 | 同一轮，4 线程各 5 轮 | checkpoint、restore 各 20 / 20 成功，结束后 21 / 21 个 checkpoint 可 restore。另有 18 条 guest `mark` 命令异常，发生在命令与 restore 重叠时，错误为 `409 sandbox_restored` 或流截断。它们不是 RPC 失败，也不是现场不一致 |
| 950 混合短稳态 T36 | 4 沙箱 × 120 s | 1323 次操作 0 失败；restore 272 次，墙钟 p50 / p99 为 38 / 63 ms，不一致 0 |
| 950 恢复后立即请求 T40 | 4 沙箱各 50 轮 | restore 200 / 200；紧接着发出的 400 条命令失败 0；发出时间距 restore 返回最多 1.35 ms |
| 920B 累计 | 2026-09-28、09-29，9 个二进制，三种负载加串口段，链深 10～2352 | **731877 次 restore 逐项一致，0 不一致**。逐项指内存代号、磁盘代号、内存内容、磁盘内容、心跳进程五项 |
| 920B 2 h 滚动长测 long11 | 2026-09-29，部署件 `93ccb02`，16 沙箱，滚动保留 10，7200 s，不计入上面的累计 | 147557 / 147557 一致；服务端 restore `total` p50 从 73.1 升到 94.3 ms，p99 从 131.5 升到 160.5 ms；末段 checkpoint `total` p50 / p99 为 34.3 / 54.9 ms；df 增量 41.1 → 45.2 GiB；结束时 16 / 16 可用 |
| 920B 最终长测 | `8ea5322bf`，16 沙箱，每沙箱上限 60，1800 s。驱动收到 429 不主动删除，checkpoint 发起 139934 次、成功 43117 次 | 服务端 restore `total` p50 / p99 为 87.67 / 171.28 ms，checkpoint 为 30.39 / 70.79 ms；df 峰值 90.3 GiB 后走平；97858 次 restore 0 不一致 |
| 920B 全规模 T36 | 16 沙箱 × 1800 s | 78695 次操作 0 失败、0 不一致；restore 客户端 p50 / p99 / max 为 43 / 62 / 287 ms |
| 920B 无上限极限负载 | RPM 部署件，16 沙箱 × 300 s，每沙箱 checkpoint 最多 586 个 | 8594 / 8594 一致；服务端 restore `total` p50 / p99 为 81.4 / 958.0 ms，p99 接近 1 s |

920B 的长跑数字是服务端、多沙箱口径，不和客户端墙钟的分档表比较。950 的结果是短时证据，不能换算成持续 QPS，也不能证明小时级稳定。详情见[第 42 章](42-concurrency-and-longrun.md)和[附录 B](B-920b-results.md)。

### 4.5 原生精确增量

ARM 适配基线上，原生 pause 用驻留判据决定导出哪些页：被换入过的页都算脏，读也算脏，粒度是 2 MiB。本书交付的代码在脏页跟踪开启时改用 Firecracker 的写跟踪位图，并把差分存储粒度从 2 MiB 降到 4 KiB，恢复时缺页单位仍是 2 MiB，内容从 4 KiB 映射拼接（[第 29 章](29-native-snapshot.md)、[第 30 章](30-native-precise-increment.md)）。

| 平台与日期 | 场景 | 修复前 | 修复后 |
|---|---|---|---|
| 920B，`kvm-wp`，2026-09-10 / 09-11，`pb2.py` | 只读 192 MiB，导出内存 | 358 MiB | **12.7 MiB** |
| 同上 | 只改 12 MiB，导出内存 | 176 MiB | **20.3 MiB** |
| 950，`hdbss`，修复前 2026-09-09～10，修复后 2026-11-06 | 改动 0～256 MiB 六档，导出内存 | 约 400 MiB，不随改动量变化（负载构造不同） | 15.9～294.3 MiB，随改动量增长 |

- 950 修复后这一轮 108 个样本失败 0，内容校验和常驻进程校验全部通过。pause p50 为 251.9～429.9 ms，主要是固定开销；resume p50 在 0～128 MiB 档为 106.1～109.3 ms，256 MiB 档为 120.7 ms，这一点的原因未查。
- 只换判据、不改 2 MiB 粒度不够：920B 上每代有约 130 MiB 的归并地板（[第 30 章](30-native-precise-increment.md)）。
- 兼容是单向的：新 orchestrator 能读旧快照，旧 orchestrator 读新快照会拒绝启动（[第 31 章](31-native-cooperation-and-cost.md)）。
- 没有 HDBSS 的机器默认不开跟踪，原生 pause 走驻留判据。要精确增量需要显式设置 `FC_TRACK_DIRTY_PAGES=true`，并让所有沙箱承担写保护的运行期代价（[附录 B](B-920b-results.md)）。

### 4.6 HDBSS

条件：950，2026-11-18（另有 2026-11-17 一轮），默认 order 1，另测 order 9；Kunpeng 950 7592C，guest 2 vCPU，arena 256 MiB 和 1024 MiB，每组合 n = 3（[第 39 章 §8](39-950-performance.md#8-hdbss-专项默认-order-1-的启用证据与写密集实测)）。

- **已启用的证据有三级。** KVM cap 502 可用；Firecracker 自报 `hdbss`，dmesg 与 Firecracker 日志的 buffer order 都是 1；常驻写者的冷写每页 KVM 退出数为 0.0063（arena 256 MiB），远小于每页首写退出一次，恢复后 MD5 一致。
- **首写仍有代价。** 冷写和热写耗时比约 2.2～2.6。这是这个负载上的估计，不是隔离测出的纯硬件成本。
- **order 9 只减少 KVM 退出。** 每页退出数降到 order 1 的 0.35～0.74 倍，checkpoint、restore 耗时和差分体积没有可分辨的变化，默认保持 1。
- **页分布影响很大。** 单写者 256 MiB，连续页 checkpoint / restore 为 35.5 / 76.8 ms，随机散页为 164.4 / 324.8 ms。2026-11-17 那一轮的完整组合里，随机散页从 64 MiB 起 restore 就超线（116.2 ms）。这张表主要写内存，不能和 §4.2 的混合档拼成一条曲线。
- **没有净收益结论。** 没有同机软件写保护对照，所以不给 HDBSS 相对软件后端的加速倍数。

### 4.7 已测、跳过与待验证

| 范围 | 已测 | 跳过 | 待验证 |
|---|---|---|---|
| 功能 | 950 `smoke`、默认 `func`；920B 同样两档 | 950 这一轮的 SDK 异常语义 pytest（客户端未装 pytest） | 跨树回滚只有单元测试，没有端到端用例 |
| 重启、注入、配额 | 920B 上 T18、T21、T37、T38 共 10 项全过 | 950 上跳过这四类，它们要重启服务或换带注入特性的 Firecracker | 字节配额没有 crtest 用例，默认关闭 |
| 单沙箱性能 | 950 十八档（2026-11-18）与十二档（2026-11-17）、串行 restore 100 次；920B 全表分档 | 无 | 950 原始 JSON / JSONL 未回传、未独立重算；每档 n ≤ 100，不评价长期尾延迟 |
| 并发与长跑 | 950 最多 16 沙箱的短时突发、4 沙箱 × 120 s；920B 小时级长跑 | 无 | 950 的小时级长跑、滚动保留、资源走平、串口段和全规模 T36 都没有结果；920B 上视图块数在 2 h 末仍未饱和 |
| HDBSS | 950 默认 order 1 的启用证据和写密集基准 | 不做 950 上的软件写保护对照 | 其他 order 的比较 |
| 原生路径 | 950 pause / resume 六档；920B 体积、恢复开销和两条原生路径的分档 | 无 | 950 上 `create_snapshot()` 路径、`pb2.py`、T39、T41 待复跑；950 没有逐段拆分，也没有不开跟踪的对照 |
| 已知现象 | 920B 上空闲后直接 restore p50 80.9 ms；16 路并发的首个增量 checkpoint 有约 450 ms 和约 100～130 ms 两簇；`conntrack_bg` 贴近关键路径；950 上 16 路并发有 1 次 restore 应答丢失 | 无 | 第一、二项的根因或触发条件未定位，第三项有方案未实施；第四项是客户端 SDK 连接池问题，SDK 已修 |

完整列表见[第 56 章](56-acceptance.md)和[第 60 章](60-status-and-directions.md)。[950 测试结果摘要](../evidence/950/README.md)逐轮记录了结论和验证边界。各轮身份分别记录，后一轮的哈希不追认前一轮。

## 5. 进程级：关键结论

### 5.1 结论

1. **能做到什么。** 进程级快照回滚在沙箱不停机的前提下，把 uid 1000 的用户进程树和 overlay 根文件系统退回过去某一时刻：
   进程用 CRIU 加 soft-dirty 增量，文件用 overlayfs 热切层。Firecracker 不需要改动。
2. **功能和稳定性在新 920B 上验证通过。** 2026-10-08 的确认验证与 2026-11-06 的全流程复测都没有发现功能问题；
   切换与范围外进程的并发、被换下对象的回收、删除竞争这些内核问题，都有压测或探针证据（§5.2、§5.3）。
3. **性能由两个量决定。** checkpoint 的耗时随本次改动量增长；restore 要杀掉并重建进程，耗时随被恢复进程的大小增长，
   多棵树时随树数近似线性增长（§5.4，代价模型见 [28](28-cost-model.md)）。
4. **边界是清楚的。** 只回滚用户进程和 overlay 根文件系统，范围外的进程可能看到旧时间线或得到 `ESTALE`，
   已知限制集中在 [27](27-known-limits.md)，使用语义在 [48](48-semantics-and-limits.md)。
5. **还有缺口。** 950 只跑了首轮验收和四组压测（全部 PASS，[41](41-950-results.md)），只支持 arm64 的 guest，更大规格、三棵以上的树和小时级连续运行都没有数据（§5.5）。

本节只做汇总，数字和条件从第 [35](35-920b-functional.md)～[38](38-920b-stress.md) 章摘出，详细结果和口径以那三章为准。
三种性能口径的负载和统计方式不同，同名指标不能跨表比较，也不能相减。

### 5.2 功能

条件：新 920B，2 vCPU / 2048 MB 的 guest，透明大页 `never`。2026-10-08 的代码是 `259f1a25c`；
2026-11-06 的 orchestrator 在它之上只改了 `slot.go` 的 `VethName()`，gsd、guest 内核和镜像不变，SDK 为 `dcca61266`。

| 项 | 2026-10-08 确认验证 | 2026-11-06 全流程复测 |
|---|---|---|
| `verify_fixes.py` | PASS 26 / FAIL 0 / SKIP 2 | PASS 26 / FAIL 0 / SKIP 2 |
| `verify_multitree.py` | V0～V12 共 13 项全部 PASS | 12 项通过，V12 跳过 |
| `verify_clear_refs_race.py` | 30 轮，有漏页的轮数 0 | 30 轮通过 |
| `probe_whiteout_bug.py` | 五种用例（`trap` 连跑三次）都不崩 | 探针七例通过 |
| 恢复内容校验 | `verify_gsd.py` 连续 8 次 restore 根盘占用恒定 | 三轮 18 次恢复校验全部通过 |

修改前后的对照也有记录：`verify_clear_refs_race.py` 针对的漏页窗口，修改前的二进制 50 轮里有 31 轮漏页，修改后 30 轮 0 漏页（2026-09-23，新 920B，详见 [35](35-920b-functional.md)）。

### 5.3 压测与专项

| 项 | 规模 | 结果 |
|---|---|---|
| 并发文件操作，全部操作组（2026-10-08） | 300 轮，6 个 worker，操作 3355517 次 | 通过，dmesg 与串口关键词零命中，worker 错误只有 `ENOENT` 和 `ESTALE` |
| 无 worker 对照（2026-10-08） | 300 轮 | 通过 |
| 多棵树（2026-10-08） | 三棵树，200 轮 | 通过，校验 192 次 0 失败 |
| 删文件密集（2026-10-08） | 200 轮，4 个 worker | 通过，清单校验 192 次 0 失败 |
| 八组压测、20 组多种子对照、调试内核（KASAN、lockdep） | 各 200～300 轮 | 通过；这些在前一个提交号 `c0630349c` 上跑过，Go 代码与内核相同（详见 [38](38-920b-stress.md)） |
| 2026-11-06 复测 | 全部操作、无 worker 各 300 轮，多棵树、删文件密集各 200 轮 | 通过 |
| 被删层的回收（`probe_leak.py`，2026-10-08） | 300 轮，每轮写 1 MiB | 被占着的磁盘从每轮 +1040 KB 降到 0 KB，`mnt_cache` 从每轮 +6.0 降到 −0.003 |

### 5.4 性能

**分档结果。** 下表每档一个新沙箱，只分配本档内存，改写后恢复本档全量基点；三轮的服务端 `total_ms` 中位数，单位 ms。
两次都是三轮 18 次恢复，内容校验全部通过。每档只有三个样本，进程大小与改动量同时变化，不能用这张表隔离固定进程大小下的改动量效应。

| 总改动量 MiB | 内存 / 文件 MiB | 增量 checkpoint（2026-10-16） | restore（2026-10-16） | 增量 checkpoint（2026-11-06） | restore（2026-11-06） |
|---|---|---:|---:|---:|---:|
| 0 | 0 / 0 | 10.6 | 9.1 | 9.5 | 8.6 |
| 16 | 12 / 4 | 18.1 | 14.8 | 25.2 | 15.5 |
| 32 | 24 / 8 | 25.9 | 19.8 | 24.9 | 19.4 |
| 64 | 48 / 16 | 37.6 | 31.1 | 40.0 | 30.3 |
| 128 | 96 / 32 | 59.8 | 52.6 | 64.6 | 51.5 |
| 256 | 192 / 64 | 106.2 | 93.9 | 117.8 | 94.3 |

**restore 的构成。** 单棵 192 MiB 全脏的进程树连续 restore 8 次，`total_ms` p50 为 83.3 ms，
其中 CRIU 恢复 71.0 ms、杀进程 11.1 ms、进程扫描 0.7 ms、overlay 切层 0.4 ms（2026-10-08，`verify_gsd.py`）。

**多棵树。** 每棵 64 MiB，一、二、三棵树的 restore `total_ms` p50 为 32.9、60.4、93.3 ms，
内存没有改动的增量 checkpoint 为 11.2、21.8、33.5 ms（2026-10-08，`verify_multitree.py` 的 V12）。

### 5.5 没有覆盖的

| 项 | 现状 |
|---|---|
| 950 | 2026-11-17 首次部署，`950.sh all` 13 步全部 PASS（验收、四组压测、回切沙箱级冒烟）；读数见 [41](41-950-results.md) |
| guest 架构 | 只支持 arm64（原因见 [15](15-goals-and-tradeoffs.md)） |
| 规格与规模 | 只测了 2 vCPU / 2048 MB；性能与功能都只到三棵树 |
| 运行时长 | 最长的单次压测 300 轮，没有小时级连续运行的数据 |
| `HOST_GSD_PATH=off`、若干多树失败分支、pause / resume 之后的 restore | 只有单测或代码论证，没有上机结果 |

完整的缺口表在 [43](43-gaps-and-boundaries.md)，已知限制表在 [27](27-known-limits.md)。

### 5.6 使用上最容易踩到的边界

细节都在 [48](48-semantics-and-limits.md) 和 [27](27-known-limits.md)：

- **被回滚的只有用户进程和 overlay 根文件系统。** `/run`、`/dev/shm`、`/var/log` 不回滚；`/tmp` 回滚。
- **每个后台命令是一棵独立的进程树。** 树和树之间如果用管道或 socket 相连，checkpoint 会被拒绝；
  需要严格一致的一组进程应当由同一个命令启动，成为一棵树。
- **镜像占的是沙箱自己的内存。** gsd 在保存之前先估算，放不下时直接拒绝并给出数字，而不是写到一半把沙箱的内存耗尽。
- **restore 一旦开始杀进程就没有回头路。** 之后再失败，沙箱里的用户进程已经没有了，要再成功 restore 一次才能恢复到一个完整的状态。
- **模板里固化了建模板时的内核和 gsd。** 换了内核或 gsd 之后必须重建模板，已有模板不会跟着变（[17](17-guest-boot-and-injection.md)、[50](50-deployment.md)）。

## 6. 代码规模

<!-- code-stats:summary:start -->

按固定源码版本统计，MR 版净增 **3,788 行有效生产代码**，MR 后修改优化净增 **5,950 行**；当前版相对开发前基线合计净增 **9,738 行**。当前测试与验证代码去重后净增 **28,390 行有效代码**，包含测试框架与诊断工具。以上均排除空行、纯注释与 Python docstring；生产主合计排除自动生成代码。完整口径、分类、版本与物理行复核见 [附录 G](G-code-size.md)。

<!-- code-stats:summary:end -->

进程级的代码规模（有效代码行，按组件分）也在[附录 G](G-code-size.md)。代码演进和工程修复案例：沙箱级见[附录 C](C-evolution-and-cases.md)，进程级见[附录 D](D-issue-resolution.md)、[附录 E](E-restore-slowness-case.md)、[附录 F](F-regression-case.md)。

## 7. 阅读路径

| 目标 | 阅读顺序 |
|---|---|
| 完整学习 | 第一篇 → 第二篇（沙箱级）→ 第三篇（进程级）→ 第四篇（原生快照）→ 第五、六篇（验证与实测）→ 第七篇（对比）；动手时读第八篇 |
| 选型：两套怎么选 | 本章 §1 → [第 44 章](44-sandbox-vs-process-level.md) → 两套的设计目标（[第 3 章](03-goals-and-boundaries.md)、[第 15 章](15-goals-and-tradeoffs.md)） |
| 评审与验收 | 本章 → [第 3 章](03-goals-and-boundaries.md)、[第 15 章](15-goals-and-tradeoffs.md) → 第五、六篇（[第 32～43 章](32-test-methodology.md)）→ 验收（[第 56 章](56-acceptance.md)、[第 57 章](57-acceptance-runbook.md)）→ 按证据回查机制章节和附录 B、D |
| 理解原生精确增量 | [第 2 章](02-background.md)第 5、6 节 → [第 29 章](29-native-snapshot.md) → [第 30 章](30-native-precise-increment.md) → [第 31 章](31-native-cooperation-and-cost.md) → [第 40 章](40-native-pause-resume.md) |
| 使用沙箱级接口 | [第 45 章](45-sdk-quickstart.md) → [第 47 章](47-api-semantics.md) → [第 51 章](51-configuration-and-capacity.md)相关配置 → [第 54 章](54-troubleshooting.md) |
| 使用进程级接口 | [第 46 章](46-quickstart.md) → [第 48 章](48-semantics-and-limits.md) → [第 25 章](25-failure-semantics.md) → [第 55 章](55-criu-troubleshooting.md) |
| 部署、配置与诊断 | 沙箱级[第 49～54 章](49-build-and-self-check.md)，进程级[第 50 章](50-deployment.md)、[第 53 章](53-configuration-and-observability.md)、[第 55 章](55-criu-troubleshooting.md) → [第 39 章](39-950-performance.md)的实测条件 → [附录 H](H-environment-and-tools.md) |
| 接手开发 | 沙箱级：[第 4 章](04-architecture-and-flow.md) → 对应机制章节 → [第 58 章](58-development.md)；进程级：[第 16 章](16-architecture.md) → [第 24 章](24-end-to-end.md) → [第 59 章](59-extending.md)；最后读[第 60 章](60-status-and-directions.md)和附录 C、D |

全书九篇在首页和侧栏按同一顺序组织：第二、三篇按套讲设计，第五、六、八篇按主题并排放两套的章，同一主题下沙箱级在前。附录 A 是两套的术语与速查，B 保存 920B 详细结果，C～F 是两套的工程修复与案例，G 是代码规模，H 是测试环境与工具。

![全书地图：九篇与附录，以及按目标的阅读路径](img/01-3-全书地图.svg)

## 本章要点

- 沙箱级在同一个活沙箱里由宿主做 checkpoint 和 restore，不重建 Firecracker 进程；进程级由 guest 内的 gsd 用 CRIU 加 overlayfs 热切层回滚用户进程和根文件系统，Firecracker 不改；长期保存和跨节点仍用原生快照。
- 沙箱级 950 单沙箱：混合 0～128 MiB 档两项达标，256 MiB 两项 p50 达标、restore p99 超线，512 MiB 的 restore 超线、checkpoint 在线附近；样本少。
- 沙箱级 920B 上 731877 次 restore 逐项一致，另有 long11 的 147557 次；950 目前只有短时并发证据，其中 N=16 有 1 次 restore 应答丢失（客户端 SDK 连接池问题，已修，见[第 42 章](42-concurrency-and-longrun.md) §2.3）。
- 进程级 checkpoint 的耗时随改动量增长，restore 的耗时随进程大小增长、随树数近似线性增长；新 920B 上功能、压测全部通过。
- 原生精确增量让导出量随写入量变化；950 的 pause / resume 六档已测，`create_snapshot()` 路径未测。
- HDBSS 在 950 默认 order 1 上已启用并通过内容校验；没有同机软件对照，也没有其他 order 的比较。
- 读数字时要同时看平台、口径、样本量和负载；两套的同负载对照只看[第 44 章](44-sandbox-vs-process-level.md)。
