# 34 · 沙箱级：功能正确性与覆盖范围

## 本章目标

- 说明用什么观测量证明“回到了那一刻”，而不只是“没有报错”。
- 列出每个正确性脚本和 crtest 用例测什么、硬判什么。
- 按功能给出 950 与 920B 的实测结果，并分开写已通过、已跳过和不能下结论的部分。

950 的结果来自 2026-11-17 在 950（141.61.11.24）上跑的 `bash test950.sh standard`，各轮结论与验证边界见 [950 测试结果摘要](../evidence/950/README.md)。原始日志与 JSON 只保留在被测机上，不提交或分发。开发分支单测见 [第 58 章](58-development.md)，920B 的历史专项证据见[附录 B](B-920b-results.md)。

## 1. 正确性脚本的判据

### 1.1 三重证据加一条最硬的

回滚的正确性不能用"没报错"来判。restore 返回成功、沙箱还能执行命令，这和"内容真的回到了目标时刻"是两件事——
一个什么都不做、只返回 `true` 的实现也能满足前两条。所以要回答的问题是：**用什么观测量，能把"回到了那一刻"
和所有"看起来像回到了那一刻"的情形区分开？**

把"看起来像"的情形一个个列出来，每一重证据正好排除其中一类：

| 证据 | 观测点 | 它排除的假象 | 它单独证明不了的 |
|---|---|---|---|
| 内存标记 | `/dev/shm/marker` | "只换了磁盘，内存没动"：tmpfs 完全在 guest 内存里、从不落虚拟盘，它变回去只可能是**内存**被搬回去了 | 只有一行字，一页对上不代表一大片 |
| 内存大块 | `/dev/shm/blob`（默认 128 MB 随机数据）的 md5 | "碰巧那一页对了"：一大片逐字节对上，排除零页共享、只回了部分页、回滚集算漏了一段这类局部正确 | 磁盘那一半 |
| 磁盘标记与大文件 | 根文件系统上的标记与几十 MB 文件的 md5 | "只回了内存，磁盘没动"：磁盘视图也被整体换掉了 | 元数据、删除动作 |
| **进程** | 快照前起的心跳进程的 PID 与启动时刻 | "虚机重启 + 按记录重放"：内容可以靠记账重放伪造，进程身份不能 | —— |

为什么内存要两重、磁盘要一重加两个补充：内存回滚走的是"按回滚集写回页"（[第 6 章](06-memory-diff-tree.md)），出错的典型形态是**局部**的——
回滚集算漏几页、某段读错了代——一个小标记抓不住，必须有一大片随机数据兜着；而 tmpfs 的标记负责钉死"是内存本身被搬回来"。
磁盘回滚是整体换视图（[第 7 章](07-disk-layering.md)），出错的典型形态是**层选错**，内容标记加大文件就够抓；
但"只回数据块不回元数据"的实现也能让内容对上，所以另加两样"不好回滚"的东西：**删除**和**权限位**。
新建能回滚不稀奇，被删的文件复活、权限位回到那一刻的值，才说明是块级快照而不是在文件层面打补丁。

前三重都是"内容"，理论上都可以靠重放伪造。最硬的一条是**进程**：快照前起的后台进程，恢复后 PID 和启动时刻都不变，
说明是内存被搬回去了，而不是虚机重启了。`checkpoint_verify.py` 把它推到极限：先 `kill -9` 掉这个进程再回滚，
它必须连同 PID 与启动时刻一起活回来。**复活一个已经被杀掉的进程**，是任何重放式实现都做不到的。

### 1.2 `checkpoint_verify.py`：一条直链上的 59 项

交付态脚本，默认参数直接跑。它只走**一条直链**（三代 A → B → C），图的是好读、跑得快；树形语义交给 `correctness.py`（[§1.3](#13-correctnesspy树语义)）。

**三代现场怎么设计。** 三代不是同一件事做三遍，每代都换掉**全部**观测点，另外各动一样不好回滚的东西：
`victim` 文件 A 建、B 删、C 保持删掉，于是"回到 A"必须让一个已被删除的文件复活；权限位三代分别 600 / 640 / 755，
于是回滚必须连 inode 元数据一起回；标记写在 `/`、`/etc/ckpt-root.conf`、`/ckpt-root/` 下，**不是** `/home/user`——
用户目录在 e2b 里另有挂载，只测它等于只测了一层。

**先自证会失败。** 每次恢复后脚本会判"11 项现场全部一致"。可是如果这 11 项在三代之间本来就一样，这句 PASS 什么也没证明。
所以开始回滚之前，脚本先把三代现场并排，做两条方向相反的断言：9 项现场必须三代**各不相同**；
心跳的 `hb_pid`、`hb_start` 两项必须三代**相同**（它们不是"现场"，是"同一个进程没被重启"的证据）。两条合起来才把这张表钉住。

**活体判据只用计数器，不用时间。** 恢复会把 guest 的单调时钟拨回快照那一刻（[第 10 章](10-device-network-time.md)），时间倒流是对的行为，不是故障，
所以"时间在往前走"不能当活体判据。心跳 0.2 s 一拍往日志追加一行，脚本分两段各数 1.5 s，硬断言只要求 `g1 + g2 >= 1`（在推进），
不要求速率：恢复后头一两秒这个循环偶尔只跳一两下，判成"vCPU 没恢复"是错的诊断。节奏照样打印给人看，**打印但不判定**——
这是噪声大、信息量也大的观测量的正确处理方式。

**`mem_mode` 两条。** 树根必须自包含所以是全量，之后每代只写脏页所以是增量：`gA == full`，`gB / gC == incremental`。
取值写法与跳过规则见 [附录 C §2.4](C-evolution-and-cases.md#24-判据本身静默消失)；配套SDK与工具能够透出并检查`mem_mode`，这条增量判据才有效。SDK 覆盖层只是提供该字段的一种安装方式。

59 项由四种断言单元组合而成：`verify_live` 每次 5 项（还能执行命令 / 根文件系统能写能读回 / 能起新进程 / 新进程能算出正确结果 /
快照前的后台进程仍在推进），`verify_scene` 每次 2 项（restore 的 API 返回成功 / 11 项现场全部一致），外加 `mem_mode` 2 项与区分度 2 项。
按脚本的五节数（默认 `--rounds 3`）：

| 节 | `verify_live`（每次 5 项） | `verify_scene`（每次 2 项） | 其他 | 小计 |
|---|---|---|---|---|
| 1. 建三代现场 | 3 次 = 15 | —— | `mem_mode` 2 + 区分度 2 | 19 |
| 2. 逐级回退 C → B → A | 1 次 = 5 | 2 次 = 4 | —— | 9 |
| 3. 跨 2 代前滚 A → C | 1 次 = 5 | 1 次 = 2 | —— | 7 |
| 4. A / C 交替 3 轮 | 1 次 = 5 | 6 次 = 12 | —— | 17 |
| 5. `kill -9` 心跳后回滚到 A | 1 次 = 5 | 1 次 = 2 | —— | 7 |
| **合计** | 35 | 20 | 4 | **59** |

第 2 节只在第一次回退后做活体检查：活体检查里有两段 1.5 s 的等待，每次都做只会变慢、信息量不增加。

**59 不是常数**，三处会变：`--rounds r` 时第 4 节是 `4r + 5` 项；模板里没有 `python3` 时算术那项跳过，每次活体检查降为 4 项，总数 52；
有 `k` 项现场不一致时 `verify_scene` 记 `1 + k` 项（每个不一致项单独一条 FAIL，附"期望 X 实际 Y"）。
逐项比而不是比一个总哈希，是为了失败时能直接说出**是内存没回来还是文件没回来**。
**57** 说明 SDK 没透出 `mem_mode`，增量判据失效（[附录 C §2.4](C-evolution-and-cases.md#24-判据本身静默消失)）。末尾那张 API 耗时表样本少、每代现场上百 MB，只当量级看，不是性能基准。

读输出时从上到下看四处：开头两行的"脏页后端"与"产物落盘文件系统"（后面所有数字的条件标签）；
每代一行的 `mem_mode`（是不是 `?`，三代是不是 `full` / `incremental` / `incremental`）；三代现场对照表（9 行各异、2 行相同）；末行项数。

### 1.3 `correctness.py`：树语义

交付态脚本只走直链。分叉之后回滚集怎么算、删一个被引用的节点会怎样、算不出回滚集时拒绝还是硬来，
在直链上根本构造不出来，由开发态的 `correctness.py ext4` 负责。每次 restore 都用 [§1.1](#11-三重证据加一条最硬的) 的三重证据判定。

| 节 | 做什么 | 断言 |
|---|---|---|
| 1. 线性链 | ck1..ck5，脏页 0 / 64 / 256 / 512 / 0 MB | 树根 `mem_mode`（随 `CHECKPOINT_FULL_ROOT` 切换期望值）；ck2..ck5 全增量：2 项 |
| 2. 回退与前滚 | ck5→ck4→…→ck1，再前滚到 ck5、再回 ck1 | 7 次 restore：7 项 |
| 3. 分叉跨 LCA | 站在 ck1 建 ck6（ck2..ck5 成旁支），跨支来回；再建 ck7（父 ck5），覆盖 LCA = ck2 | 2 条父节点断言 + 6 次 restore：8 项 |
| 4. 删除 | 删 ck2（有后代，非基准，只有一个子节点 ck3） | 见下 |
| 5. 失败 | 移走 ck5 的 `mem_bitmap`，从 ck7 回 ck4 | 先站到 ck7、被拒绝、拒绝没动沙箱状态、沙箱照常运行、放回后能恢复：5 项 |

几处设计值得说明：

- **0 MB 的两代是故意的**：什么都不改的一代也必须能正确回，它是回滚集为空时的边界。
- **第 3 节先断言父节点**：`ck6.parent_id == ck1` 证明树真的分叉了，不是接在链尾；之后 `ck6 → ck3` 这一跳的回滚集是
  `ck6→ck1` 与 `ck3→ck2→ck1` 两段的并，最近公共祖先是 ck1，正是 [第 6 章](06-memory-diff-tree.md) 里回滚集定义要处理的情形。
- **判据跟着部署配置走**：第 1 节的树根断言读 `CHECKPOINT_FULL_ROOT` 自动切换期望值，第 4 节按合并开关分支，不硬编码。

第 4 节按合并开关分两支（脚本自己判断走哪支）：

- **`CHECKPOINT_COMPACT` 开（默认）**：ck2 不是基准、只有一个子节点，删除结尾被合并进 ck3。
  断言 **ck3 的父节点变成 ck1**（ck2 的目录已消失），1 项。
- **合并关**：ck2 隐藏保留，断言 `hidden == true`、`mem_bitmap` 保留（跨它回滚要用它算回滚集）、`snapfile` 已丢（隐藏条目不再是恢复目标）、
  `mem_diff` 保留（后代靠祖先的差分解析内容），4 项。

两支之后相同：`list` 里看不到 ck2；回 ck1（跨 ck2 纪元）、回 ck4；删叶子 ck6 必须物理删除；回 ck3 其余分支不受影响。
所以默认配置下共 2 + 7 + 8 + 6 + 5 = **28 项**，合并关时 **31 项**。合并为什么不改变任何 restore 的结果，见 [第 6 章](06-memory-diff-tree.md)。

第 5 节要求三件事：**拒绝**（抛异常，而不是返回后继续）、**拒绝没有动沙箱状态**（前后两个标记原封不动）、
**沙箱在拒绝之后照常运行**。报的错形如 `failed to materialize revert files: failed to read sidecar of checkpoint ...`；
侧车放回去之后再回滚立刻成功，说明拒绝没有留下任何半吊子状态。这是"宁可报错，不可静默损坏"（[第 11 章](11-failures-and-invariants.md)）的可执行版本。

### 1.4 `pause_verify.py`：一个自洽的静默损坏

这个脚本是为 [附录 C §2.2](C-evolution-and-cases.md#22-checkpoint-之后原生-pause封层丢了) 那个缺陷写的，它示范了一整类测试盲区的抓法。

结构：checkpoint 前写 `before.bin` → checkpoint（封层）→ 写 `after.bin` → 原生 pause / resume →
两份都用 `dd iflag=direct` 读回比 sha256。每份 16 MiB 随机数据（`--mb` 可改）：大到不可能全留在缓存里，随机到不会被稀疏或去重特殊对待。
抓缺陷的是 `before.bin`：它在被封存的层里，是唯一会丢的那份；`after.bin` 是对照，证明脚本本身在正常工作。
不加 `O_DIRECT` 时，刚写过的数据还在 guest 页缓存里，读回来一定对——修复后的第一版验证就是这样假通过的。

脚本另钉住一条边界：pause / resume 之后回不到 pause 之前的 checkpoint。这是一条**断言**而不是一句注释：
哪天行为变了（无论是变得支持、还是变成静默返回错数据），它会立刻报出来。语义见 [第 47 章](47-api-semantics.md)。

### 1.5 `compat_matrix.py`：与原生生命周期的组合

本方案给 e2b 加了 checkpoint / restore，e2b 原有创建 / connect / pause / kill（connect 对已 pause 的沙箱等于 resume）。
两组操作动的是同一个沙箱的层栈和内存，[附录 C §2.2](C-evolution-and-cases.md#22-checkpoint-之后原生-pause封层丢了) 的缺陷正是在它们的**组合**里。每格三种判定：

| 判定 | 含义 |
|---|---|
| `OK` | 能做，做完沙箱和数据都对 |
| `REFUSED` | 服务端明确拒绝且没留下半吊子状态，**是边界不是缺陷** |
| `BROKEN` | 能调用但结果不对，或本该能做的原生操作被弄坏了，**唯一的真问题** |

`BROKEN` 的后半句是这个脚本存在的理由：它要回答的不是"我们的功能好不好用"，而是"**我们有没有弄坏别人的功能**"。
所以第一组是基线：先在没有 checkpoint 的沙箱上跑一遍 pause → resume，确认原生能力本来就是好的，后面才有资格说"是我们弄坏的"。

六组 16 格：A 基线 1 格；B checkpoint 之后做原生操作 9 格（B8 与 B4 相同，只是改用 pause 之前那个 Sandbox 对象发 restore，2026-11-16 加入，用来区分服务端语义与 `connect` 拿到的新对象）；C restore 之后 3 格；
D 连做三次 checkpoint（多层封存）之后 pause 1 格——[附录 C §2.2](C-evolution-and-cases.md#22-checkpoint-之后原生-pause封层丢了) 缺陷的本质是"当前层之下还有 N 个封存层"，一层测不透；
E 反向（pause / resume 之后走完整 checkpoint 流程）1 格；F kill 1 格。
数据一律 `O_DIRECT` 读回 8 MiB 比 sha256。预期的三个 `REFUSED`：B4、B8 两格是同一条边界，pause / resume 之后回不到之前的 checkpoint
（账本不跨 pause，[第 47 章 §3.1](47-api-semantics.md#31-原生-pause--resume-与-checkpoint-的代际边界)）；kill 之后不能 connect（e2b 原有行为，放进矩阵是为了让基线完整）。
脚本 2026-11-16 移到 `acceptance/compat_matrix.py`，由 `run.sh func` 运行；同一份脚本也在进程级上跑（模板 `base-criu`），那边的账本跨 pause 保留，B8 判 OK。

### 1.6 `hdbss_evidence.py`：能力不等于数据面

| 层 | 问什么 | 怎么问 |
|---|---|---|
| L1 能力 | 宿主 KVM 认不认 cap 502 | `cap_test.c`：`KVM_CHECK_EXTENSION`，再在临时 VM fd 上真的 `KVM_ENABLE_CAP(502)`（两者可能不一致，所以都问） |
| L2 自报 | FC 给**这个沙箱**选了哪个后端 | FC API `GET /` 的 `dirty_tracking`：`hdbss` / `kvm-wp` / `off` |
| L3 数据面 | 硬件是否真在记 | 写密集负载：先把文件整份分配出来，再计时覆写两遍（`conv=notrunc`），比"冷/热"耗时；有 `perf` 时另数 `kvm_exit` |

为什么要三层：前两层说明能力与后端选择，L3 再用实际写入、退出计数和恢复校验检验数据面。
软件写保护下，清图重新武装后每个干净页第一次写会多一次写保护退出；HDBSS 由硬件记录，预期不出现这种逐页首写陷出。
预分配、预映射工作集可以排除首次分配成本，但 cache、TLB、调度和虚机后台活动仍可能使冷写比热写慢，不能把所有差值都归为 stage-2 写故障。

**不以“冷/热是否接近 1”单独判失效。** 应综合 L1、FC 自报、实际启用日志、每页退出数和内容一致性；
950 默认 order 1 的启用与数据面证据已归档在 [第 39 章 §8](39-950-performance.md#8-hdbss-专项默认-order-1-的启用证据与写密集实测)。
920B 可作无 HDBSS 的负样本，但不同机器结果不能直接相减；这轮 950 专项只量 HDBSS 自身，没有软件写保护对照。

同样的三层证据也在上机验收入口里：`run.sh hdbss`（脚本 `crtest/bench/hdbss_bench.py`，[第 56 章 §5.1](56-acceptance.md#51-hdbss-档hdbss-专项)）。它的 L1 直接用 `KVM_CHECK_EXTENSION` 查询，L3 的冷写 / 热写由 guest 里的常驻写者来量，KVM 退出数取自 debugfs，并且多核对一项 `FC_HDBSS_ORDER` 是否生效。

### 1.7 `loop.py`：稳定性

前面几个脚本各跑一遍就给结论，`loop.py` 回答另一个问题：**跳几百次会不会跳着跳着就不对了。**
状态泄漏和累积误差（位图没清干净、层引用计数漂移）通常不会在第一次露出来。

默认在两个 checkpoint 之间**交替**回滚 200 次：交替才会真正换回滚集，反复回同一个的话回滚集每次都一样，测不到路径计算；
`--same` 保留作对照组。每次都做三重证据校验，任何一次内容错误立即停下并打印现场，判据是 `failures: 0`——
判定用的不是"restore 返回成功的比例"，因为静默的内容错误比崩溃危险得多。分位数顺带打印，不判定。

## 2. crtest 用例

`rollback/scripts/crtest/` 覆盖上面几个脚本碰不到的盲区。每个用例失败即停、按"断言失败 / 期望 / 实际 / 依据"三段式打印；
退出码 0 全过、1 断言不过、**3 前置不满足**（`run.sh` 记为 SKIP）。原始数据写 JSON（`ops` 每次操作一条、`assertions` 每条断言一条，
`ok` 为 `null` 的是只记录不判定的观测项）。默认规模都按一次 ≤ 5 分钟定。

| 用例 | 测什么 | 硬断言要点 |
|---|---|---|
| T11 生命周期竞争 | checkpoint / restore 进行中 kill 或 `beta_pause` | 服务端不崩（旁观沙箱全程正常）；在途操作要么成功要么给明确错误，且不超过 200 s（锁排队 60 s + FC 调用 120 s）；kill 后目录、FC 进程、netns 都回收 |
| T12 同沙箱多客户端 | 按沙箱串行化 | 风暴后对账：无幽灵 checkpoint、删掉的不再出现、没删的不失踪、残留的每个都能回 |
| T13 冻结窗口干扰 | 别的沙箱 checkpoint 会不会拉长我的冻结 | 只硬判 restore 全成功、现场一致、心跳有数据；随并发数的曲线只记录 |
| T14 写密集并发正确性 | 大脏集 + 并发 | 默认先 `SIGSTOP` 写者：内存与文件 md5、seq 精确回到快照时刻，写者状态回到 `T`；`--no-stop` 只做页级 / 行级自校验。拍摄时刻正在写的那一页（至多 1 页）放过 |
| T15 树形分支并发 | 分支语义 + 隐藏条目回收 | 每次 restore 现场一致；`list` = 本地账本 |
| T18 orchestrator 重启 | 账本不跨重启 | 重启前 store 下的沙箱目录一个不剩；新沙箱 `list` 为空，第一次 checkpoint 是全量新根且能回；netns 不增长。要 `--allow-restart` 才执行 |
| T21 故障注入 | `CHECKPOINT_FAULT_INJECT` 的 `envd_timeout` / `torn_assemble` / `seal_move` / `commit_late`，每次一条 | 按常开与 `:once` 两套期望：失败后账本没坏（隐藏条目、链没断）或自愈；`envd_timeout` 下一次 checkpoint 的父节点是刚才 restore 的目标。要在宿主机上读 manifest |
| T22 深链随机回滚 | 深链 + 分支下的回滚集 | 随机顺序回每一个都一致；删中间层后后代仍能回；`list` = 账本 |
| T23 文件系统边界 | 写到一半拍、open fd、rename、fsync | 流式文件是快照那一刻的前缀；fd 上行号连续且 restore 后能接着写；rename 被回滚；fsync 过又删掉的文件回来 |
| T24 网络状态 | 活连接跨 restore | guest 内 loopback 长连接仍可用；新连接立刻可用；给了 `--external` 时跨出沙箱的旧连接干净失效 |
| T25 时间与 CPU | restore 后定时器健康 | uptime 必须倒退；`date` 不倒退且与宿主差 < 5 s；`sleep 1` = 1.0±0.1 s；10 s 窗口 CPU0 空闲 ≥ 90%；arch_timer < 200 次/s |
| T26 串口 | 串口自锁回归 | 每轮 restore 前后写 4 KB 到 `/dev/ttyS0`，退出码 0 且 < 3000 ms |
| T32 restore 随脏集 | O(脏页) | `fc_bitmap` 各档 p50 极差 < 2 倍；`fc_memory` 随脏集单调不降 |
| T34 运行期读链深 | 链深会不会拖慢 guest 冷块读 | 只硬判前置（层建得出、`drop_caches` 生效等），曲线只记录 |
| T36 混合稳态 | 长时间乱序负载下漏账、漏回收 | 每个 worker 线程跑满全程且循环体没抛过；restore 后 0 不一致；收尾 `list` = 账本；删干净后为空；活 FC 归零。全规模 `--sandboxes 16 --seconds 1800` |
| T37 两道配额闸 | `CHECKPOINT_MIN_FREE_BYTES` / `CHECKPOINT_MAX_PER_SANDBOX` | 507 `disk_full` / 429 `too_many_checkpoints`，异常类与 `.reason` 对，沙箱不受影响。字节配额没有对应用例 |
| T38 FC 侧 faulted | FC 过了提交点才失败（需带 `rollback-fault-inject` 特性的 FC 与 `FC_ROLLBACK_FAULT_INJECT=post_commit`） | 抛 `CheckpointTornException`、`.reason == "torn"`；之后 checkpoint / restore 都被拒；服务端与 FC 日志有对应行 |
| T39 checkpoint 之后原生 pause/resume | 做过 checkpoint 的沙箱原生 pause 时，导出的内存差分必须含全部该含的页（位图曾被 checkpoint / restore 清过，[第 30 章 §9](30-native-precise-increment.md#9-与-checkpoint-叠加累积位图)） | 三个场景（checkpoint 后直接 pause；checkpoint → 改 → restore → pause；反复 3 轮再 pause）：内存 md5 与 pause 前一致、页级坏页 0、写者 pid 不变、内存与盘上标记符合场景 |
| T40 restore 紧跟请求 | restore 前后流式请求的截断 | 只硬判沙箱存活、账本 = `list`、线程没提前死；截断次数只记录 |
| T41 干净沙箱原生 pause/resume | 没做过 checkpoint 的沙箱 | pause/resume 后内存、盘、进程、连接都正常；连做三轮；resume 后能重新 checkpoint / restore；`list` 为空 |

用例的一个共同写法是"**硬判**"与"**只记录**"分开：能从语义推出唯一正确答案的（现场一致、账本相等、异常类正确）才硬判；
依赖负载与机器的量（曲线、截断次数、并发下的耗时）只记录，留给 [第 39 章](39-950-performance.md) 和 [第 42 章](42-concurrency-and-longrun.md) 去读。
把后者也写成断言，只会得到一批在别的机器上随机失败的用例。

三条口径容易问错，记在这里：

- **并发下"拍那一刻的现场"没有定义**：A 线程写完标记还没拿到锁，B 线程一个 restore 就把标记退回去了。
  所以 T12 只在风暴后对账；T14 / T15 每个沙箱内部串行，现场才良定义。
- **串口只在 T26 里碰**，其余用例一律走 `commands.run`：restore 之后的串口发送不作为采集通道。
- **撕裂的沙箱不再碰 guest**：`torn_assemble` 之后不调用现场采集，否则测试自己会挂住。

`crtest/tests/` 下是离线单测（不需要沙箱），`python3 -m unittest discover -s tests` 即可跑。

## 3. 功能回归结果

`run.sh func` 由 16 个默认 crtest 用例、1 项 SDK pytest 和 4 个需要专门开关的用例组成，不是只有 17 条底层检查。950 和 920B 各有一轮完整结果：

- 950 是 **PASS 17 · FAIL 0 · SKIP 5**（共 22 项）。16 个默认用例全过；多出的 1 个 SKIP 是 SDK pytest，因为客户端环境没装 pytest。
- 920B 是 **PASS 17 · FAIL 0 · SKIP 4**（共 21 项）。
- 950 在 2026-11-18 重新部署之后又跑了一轮：**PASS 18 · FAIL 0 · SKIP 4**，SDK pytest 也通过；T18、T21、T37 在专项里通过，只剩 T38 没有在 950 上跑（[§3.5](#35-950-第二轮与专项2026-11-18)）。§3.1～§3.4 讲的是 2026-11-17 那一轮。

### 3.1 两轮的条件

| 条件 | 950 | 920B |
|---|---|---|
| 结果来源 | `test950.sh standard` 的 `sandbox/func` 步骤，950 上 `test950/results/20261117-161710-standard/sandbox-func/20261117-163014-func/`：`SUMMARY.md`、16 份 `crtest-T*.log` 与各用例 JSON。终端回传的是汇总、T13 / T36 / T40 全文和各用例的只记录行 | 2026-11-06 一轮的 `SUMMARY.md`，结果时间戳 `20261107-052057`。逐用例日志与 JSON 未归档 |
| 起止（+08:00） | 2026-11-17 16:30:14–16:48:47，18 分 33 秒。16:18 第一次开跑，16:21 因他人使用机器手动中断，16:30 从头重跑这一步 | 宿主时钟 2026-11-07 05:20:57–05:38:39 |
| 机器 / 宿主内核 | Kunpeng 950 7592C、384 CPU、2261 GB；`6.6.0-159.4.3.154.oe2403sp4.aarch64` | aarch64；`6.6.0-159.4.3.154.oe2403sp4.aarch64` |
| 部署与身份 | 部署根 `/opt/e2b-infra`；orchestrator `/usr/bin/template-manager` sha256 `a5d03902…`；FC `18f3faa7…`（自报 1.12.1）；身份由 `test950.sh` 在本轮开始时记录 | 部署根 `/opt/e2b-infra`；身份见 [§3.4](#34-结论边界) |
| 客户端 / 模板 | conda 环境 `jll-e2b`，Python 3.14，e2b SDK 2.20.0；模板 `base`、私有沙箱 | Python 3.12.14；模板 `base` |
| 后端 / 产物盘 | 各用例日志自报 **`hdbss` / FC 1.12.1**；`/orchestrator/build/checkpoints`、ext4、块设备 `openeuler-root` | `SUMMARY.md` 不含后端与产物盘。同一部署约 30 分钟后的 smoke 自报 KVM 写保护、FC 1.12.1、ext4，见 [§4.1](#41-两个平台的-smoke) |
| 范围 | 默认参数，未加重启、故障注入与配额专项开关 | 默认范围，四行专项 SKIP 的原因与 950 相同 |
| 汇总 | **PASS 17 · FAIL 0 · SKIP 5** | **PASS 17 · FAIL 0 · SKIP 4** |

### 3.2 按功能的结果

下表是用例日志末行的**硬断言通过数**，不把只记录曲线、参考值的 `note` 算作通过断言。950 日志末尾“原始数据：…（…条断言）”统计的是包含 `note` 的记录数，所以可能更大，不是统计矛盾（例如 T36 末行 110 条、JSON 113 条）。950 的 16 个用例共 **863 条硬断言通过**；920B 的数字取自 `SUMMARY.md` 的逐项记录，没有日志可做同样的交叉核对。

| 功能 | 用例与验证内容 | 950 | 920B |
|---|---|---|---|
| 恢复内容 | T14 写密集并发，内存 / 文件校验 | 92 | 92 |
| 恢复内容 | T15 树形分支与并发恢复 | 84 | 84 |
| 恢复内容 | T22 深链随机回滚 | 77 | 77 |
| 恢复内容 | T23 流式写、open fd、rename、fsync | 19 | 19 |
| 账本 | T12 同沙箱多客户端、删除与账本 | 12 | 11 |
| 生命周期 | T11 生命周期竞争与清理 | 44 | 44 |
| 恢复后的运行状态 | T24 回环旧连接与新连接 | 12 | 12 |
| 恢复后的运行状态 | T25 时间与 CPU 状态 | 81 | 81 |
| 恢复后的运行状态 | T26 串口持续可用 | 63 | 63 |
| 成本结构 | T32 恢复成本随脏集变化 | 18 | 18 |
| 成本结构 | T34 链深增长后的运行期读 | 70 | 70 |
| 跨沙箱与稳态 | T13 跨沙箱大脏集干扰下恢复 | 78 | 78 |
| 跨沙箱与稳态 | T36 混合短稳态，4 沙箱 × 120 s | 110 | 110 |
| 跨沙箱与稳态 | T40 restore 返回后立即请求 | 17 | 17 |
| 原生生命周期 | T39 checkpoint 后原生 pause / resume | 26 | 26 |
| 原生生命周期 | T41 无 checkpoint 的原生生命周期 | 60 | 60 |
| SDK 异常语义 | `test_checkpoint_errors.py`（pytest，单独计） | 未跑（SKIP） | 67 passed |

T12 两轮相差 1 条，原因在用例本身：它对风暴后残留的每个 checkpoint 各断言一次“还能回”，残留数随每次运行的并发交错变化，所以断言数不是常数。

各用例的耗时（括号内为硬断言数）：T12 5 s（12）、T15 5 s（84）、T22 7 s（77）、T24 10 s（12）、T34 10 s（70）、T32 14 s（18）、T39 15 s（26）、T26 24 s（63）、T23 26 s（19）、T14 47 s（92）、T41 62 s（60）、T40 119 s（17）、T25 151 s（81）、T36 174 s（110）、T13 191 s（78）、T11 242 s（44）。

按功能看，这两轮证明了：

- **恢复内容**：测试覆盖的恢复目标内容可以准确还原，覆盖写密集并发、树形分支、深链随机回滚和文件系统边界。
- **账本与生命周期**：同沙箱多调用方的 checkpoint 账本能够收敛；checkpoint / restore 进行中 kill 或 pause，服务端不崩，资源被回收。
- **恢复后的运行状态**：恢复后命令、回环连接、新连接、定时器和串口仍可工作。
- **成本结构**：`fc_bitmap` 各档 p50 极差 < 2 倍、`fc_memory` 随脏集单调不降的判据成立，链深增长后运行期读的前置条件成立。曲线只记录，不作断言。
- **跨沙箱与稳态**：T36 的混合操作和 T40 的恢复后请求没有发现不一致。950 的负载分布与时序见 [第 42 章 §3](42-concurrency-and-longrun.md)，不与 perf 的固定改动量分档混算。
- **原生生命周期**：本次测试覆盖的原生 pause / resume 路径没有被破坏，包括 checkpoint 之后再 pause 的三个场景。
- **SDK 异常语义**：920B 上 10 个 checkpoint 异常类与 `.reason` 的映射符合预期；950 的 11-17 一轮未跑，11-18 一轮 67 passed（[§3.5](#35-950-第二轮与专项2026-11-18)）。

950 各用例的只记录项（参考值，不判定）：

| 用例 | 只记录的观测 |
|---|---|
| T11 | 5 轮在途 checkpoint / restore 都成功；第 3、4 轮在 `beta_pause` 之后再连接沙箱，得到 `SandboxException: 500: Failed to place sandbox`。用例把“唤醒可用”和“明确报错”都算合格；这个错误文字没有说明沙箱处于暂停状态，对调用方不够明确 |
| T13 | N = 1 / 2 / 4 时受害沙箱 restore 客户端 p50 为 0.091 / 0.075 / 0.063 s，frozen p50 为 84.9 / 69.8 / 57.2 ms；心跳 p99 都是 10.1 ms |
| T14 | checkpoint 客户端 p50 / max 0.188 / 0.340 s；restore 0.102 / 0.135 s |
| T15 | restore 客户端 p50 / max 0.024 / 0.042 s |
| T22 | 建链 checkpoint 客户端 p50 / max 0.018 / 0.279 s |
| T23 | 流式写进行中的 checkpoint 客户端耗时 0.204 s |
| T24 | 三轮宿主机 conntrack 计数 806 → 667、733 → 727、762 → 729；服务端 conntrack 段第 1 轮 4.28 ms，后两轮 0 ms |
| T25 | restore 客户端 p50 / max 0.054 / 0.097 s；服务端 frozen p50 / max 46.9 / 90.6 ms |
| T26 | 串口写 4 KB 耗时 p50 restore 前 / 后都是 28.0 ms |
| T32 | 脏集 0 / 64 / 256 MB 的 restore 客户端 p50 为 0.016 / 0.032 / 0.076 s，frozen p50 为 11.4 / 27.7 / 70.7 ms |
| T34 | 链深 0 / 20 / 50 的冷读吞吐（3 遍中位数）：after-create 3979 / 2403 / 2157 MB/s；链深 20、50 的 after-restore 2200 / 2234 MB/s；相对最浅最多 1.84 倍，软线 3 倍内 |
| T36 | 1323 次操作 0 失败，跑动中 `list` 与账本对不上 0 次 |
| T39 | 三个场景的服务端导出日志都是 `source=tracked+accumulated`、`trusted=True`，导出 31974～33581 页 |
| T40 | 400 条请求截断 0、409 0、其它失败 0；restore 200 次 0 失败 |
| T41 | pause / resume 墙钟约 0.39～0.42 / 0.11 s；三个场景的出网连接因沙箱默认私有而跳过 |

### 3.3 跳过项

两轮都跳过同样四个专项用例；950 另外跳过了 SDK pytest。SKIP 是默认测试的预期范围或环境条件，**不是功能失败，也不计通过**。

| 顶层 SKIP | 为什么跳过 | 950 | 920B 的 2026-11-06 一轮 |
|---|---|---|---|
| T18：orchestrator 重启后账本不跨重启 | 要重启 orchestrator，全机沙箱都会消失 | 11-17 未验证；11-18 专项通过 | 未验证 |
| T21：四条服务端故障注入 | 要带 `CHECKPOINT_FAULT_INJECT` 重启 | 11-17 未验证；11-18 专项四条都通过 | 未验证 |
| T37：磁盘水位与个数配额 | 要带 `CHECKPOINT_MIN_FREE_BYTES` / `CHECKPOINT_MAX_PER_SANDBOX` 重启 | 11-17 未验证；11-18 专项两条都通过 | 未验证 |
| T38：FC 过提交点后的 faulted 路径 | 要专用 `rollback-fault-inject` 构建和 `FC_ROLLBACK_FAULT_INJECT=post_commit`，交付的 FC 不带 | 未验证 | 未验证 |
| SDK 异常语义 pytest | 客户端 conda 环境 `jll-e2b` 没装 pytest。本轮结束后已补装 pytest 9.2.0，下一轮会执行 | 11-17 未验证；11-18 67 passed | 已跑，67 passed |

920B 上前四项有更早的专项结果：10 项全过，跑在 `3539c45df` 上，见[附录 B §4](B-920b-results.md#4-重启与注入类)。它不是 2026-11-06 部署的结果。950 上 T18、T21、T37 的结果是 2026-11-18 那一轮（§3.5），T38 仍没有 950 结果。

用例内部还有范围限制：950 的 T41 外部出网连接未测（私有沙箱且未指定 `--external`），已验的是 guest 内回环与本次生命周期场景；T34 的链深 0 没有可恢复目标，其 after-restore 是不适用项，不额外增加顶层 SKIP 数。920B 这一轮没有用例日志，这两项内部范围无法逐项核对。

### 3.4 结论边界

**功能通过不等于所有性能达标。** 例如 950 上 T14 写密集并发的 restore 墙钟 p50 / max 为 102 / 135 ms，超过 100 ms 参考线。它记录的是写密集并发负载，不按耗时判功能失败，也不并入 [第 39 章](39-950-performance.md) 的 perf 分档。不能把 func 的 PASS 解释成所有恢复都在 100 ms 内。

**两个平台的 PASS 不能互相替代。** 950 用 HDBSS，920B 用 KVM 写保护，被测二进制也不同。920B 的结果不能写成 950 已测，950 的结果也不能写成 920B 已测。

**身份与回传边界。**

- 950 这一轮的部署身份（orchestrator 与 FC 的 sha256、宿主内核、机器型号）由 `test950.sh` 在同一轮记录；各用例 JSON 留在被测机上，没有回传，本节的分位数取自用例日志，未独立重算。
- 920B 这一轮只归档了 `SUMMARY.md`，其中没有二进制 sha256。同一部署约 30 分钟后的进程 sha256 是 `3064cda85b6d37ca046a386be4e036c1a6323a7414128feb7c9babc22d0d9ad7`，这只是旁证：两轮之间 orchestrator 重启过（能力文件 `started_at` 为 2026-11-07 05:50:33）。它也不是[第 40 章](40-native-pause-resume.md)原生分档使用的 `10d1d5f8…`。

**长稳不能由短测替代。** 小时级长跑、滚动保留与资源收敛都不能由 120 s 混合运行替代。

### 3.5 950 第二轮与专项（2026-11-18）

2026-11-18 用 e2b-infra `1dd8525` 重新构建 RPM 并重新部署之后，`test950.sh extended` 又跑了一遍默认功能回归（`sandbox/func`），并在 `sandbox/special` 里把需要重启 orchestrator、改 job 环境变量的专项也跑了。结果目录 `test950/results/20261118-111424-extended/`，统计值取自 `bash test950.sh report` 的终端回传。

| 条件 | 值 |
|---|---|
| 部署与身份 | orchestrator `/usr/bin/template-manager` sha256 `e54489e4…`；FC `18f3faa7…`（自报 1.12.1）；能力文件自报 `hdbss`；宿主内核同 §3.1 |
| 默认功能回归 | 12:39 起 17 分 55 秒（11:22 宿主宕机中断过一次，这一步从头重跑），**PASS 18 · FAIL 0 · SKIP 4**：16 个默认用例全过，共 860 条硬断言；兼容矩阵没有 BROKEN；SDK 异常语义 pytest **67 passed**。4 个 SKIP 是 T18、T21、T37、T38，前三项在专项里跑 |
| 专项 | 13:05:50 起 11 分 13 秒，**PASS 14 · FAIL 0 · SKIP 1** |

专项的逐项结果。每改一次 job 的环境变量就重启一次 orchestrator，等 API 重新接单（10～35 s）之后再跑对应用例：

| 项 | 结果 |
|---|---|
| T18：orchestrator 重启后账本不跨重启 | 通过，16 条断言 |
| T21 `envd_timeout` | 通过，9 条断言 |
| T21 `torn_assemble` | 通过，9 条断言 |
| T21 `seal_move` | 通过，7 条断言 |
| T21 `commit_late` | 通过，8 条断言 |
| T37 `disk_full`（`CHECKPOINT_MIN_FREE_BYTES=10995116277760`） | 通过，16 条断言 |
| T37 `too_many`（`CHECKPOINT_MAX_PER_SANDBOX=2`） | 通过，24 条断言 |
| 恢复 job `template-manager-system` | 启动命令与环境变量和改动之前完全相同，进程环境里没有 `FC_HDBSS_ORDER` |
| T38：FC 过提交点后的 faulted 路径 | SKIP：要专用 `rollback-fault-inject` 构建，交付的 FC 不带，950 上不跑 |

两轮默认回归的硬断言数差 3 条：T12 从 12 条变成 10 条，T36 从 110 条变成 109 条，其余 14 个用例相同。两个用例都通过，差别的来源这次没有回传逐条日志，没有查。

## 4. 部署预检与正确性验收

`run.sh smoke` 回答一台机器能不能用、用的是不是增量。一共五项：宿主预检、SDK 覆盖层自检、能力文件、FC 身份采集、`checkpoint_verify.py`。

### 4.1 两个平台的 smoke

| 检查项 | 950（standard 的 `sandbox/smoke`） | 920B（`20261107-055059-smoke`） |
|---|---|---|
| 汇总 | **PASS 5 · FAIL 0 · SKIP 0**；standard 最后一步回切后又跑一次 `sandbox/smoke-after`，同样 PASS 5 | **PASS 5 · FAIL 0 · SKIP 0** |
| 起止（+08:00） | 2026-11-17 16:17:10–16:18:01，50 s；smoke-after 17:13:24–17:14:18，54 s | 宿主时钟 2026-11-07 05:50:59–05:51:44 |
| 机器与内核 | Kunpeng 950 7592C；`6.6.0-159.4.3.154.oe2403sp4.aarch64` | aarch64；`6.6.0-159.4.3.154.oe2403sp4.aarch64` |
| 部署与客户端 | 部署根 `/opt/e2b-infra`，Python 3.14（`jll-e2b`），模板 `base` | 部署根 `/opt/e2b-infra`，Python 3.12.14，模板 `base` |
| 宿主预检 | **PASS 19 / WARN 0 / FAIL 0**；HDBSS 能力探针、内核与模块、产物盘、选定 FC 的回滚接口等检查通过 | **PASS 18 / WARN 1 / FAIL 0**；WARN 是 `KVM cap 502`，本机无 HDBSS，属于平台事实 |
| SDK 覆盖层自检 | PASS；`e2b` 2.20.0 带 checkpoint，httpx 0.28.1 | PASS；`e2b` 2.20.0、21 个 payload 文件在位；干净子进程自检通过 |
| 能力文件 | PASS；文件对应当前进程 PID 3153919；`track_dirty_pages=true`，来源为硬件能力 502；`fault_inject=[]` | PASS；`track_dirty_pages=true`，来源为 `FC_TRACK_DIRTY_PAGES="true"`；`fault_inject=[]` |
| FC 身份采集与核对 | PASS；预检选定 `v1.13.1` 目录，回滚 API 检查通过；该路径与部署件的完整 sha256 一致，见 §4.2 | PASS；在用 `v1.13.1`，sha256 同为 `18f3faa7f47c173a5f47bfc7f578f5073cfbde2ac9bdb50bf88c434341d6d4c9` |
| `checkpoint_verify.py` | **PASS**；**59 / 59**（项数为 59 而不是 57，说明 `mem_mode` 判据生效） | **PASS**；**59 项校验全部通过**；FC 自报 KVM 写保护、FC 1.12.1、产物 ext4，用时 30 s |

950 的来源是 smoke 结果目录里的 `preflight.log`、`capabilities.log`、`fc-sha256.log` 与 `test950.sh report` 的汇总；`sdk-check.log` 与 `checkpoint_verify.log` 全文没有回传。

### 4.2 宿主与版本配套（950）

HDBSS 探针记录 `check_extension=1`，**`KVM_ENABLE_CAP` 成功**，结论为增量快照（`mem_mode=incremental`）；`CONFIG_ARM64_HDBSS=y`。
`/dev/kvm` 可读写，GICv3（split EOI/Deactivate 模式），`CONFIG_KVM`、`CONFIG_USERFAULTFD`、运行时 `/dev/userfaultfd`、NBD、tun 与 `/dev/net/tun` 等检查通过。NBD 槽位参数为 512。
产物目录 `/orchestrator/build/checkpoints` 在 ext4 上，盘余量 **799G**，缓存与产物盘同源（`/dev/mapper/openeuler-root`，封层 rename 零拷贝）。
`vhost_net` 未加载，按当前 Firecracker 直接使用 tap 的实现记为 INFO，不是部署依赖。大页为 2048 kB × 32768 页，开跑时空闲 32730 页；未指定 `--hugepages`，不据此保证某个预期并发规模的大页容量。

预检的 `在用的 FC 版本` 为 **`v1.13.1`**，依据是部署脚本 `/opt/e2b-infra/init-client.sh` 中的 `FIRECRACKER_VERSION=1.13.1`；
预检时没有活着的 FC 进程，api 也未显式设置默认版本，**不是从运行中 FC 的 `/proc/<pid>/exe` 取得路径**。
选定文件的 `SaveDirtyBitmap` / `RollbackSnapshot` 字符串计数为 2 / 3；`/opt/e2b-infra/bin/firecracker` 仅作 INFO 列示，orchestrator 不从那里取。
自报版本 `FC 1.12.1` 与目录查找键 `v1.13.1` 的区别见 [第 49 章 §4](49-build-and-self-check.md#4-版本配对)。

| 核对路径 | 完整 sha256 |
|---|---|
| `/fc-versions/v1.13.1/firecracker` | `18f3faa7f47c173a5f47bfc7f578f5073cfbde2ac9bdb50bf88c434341d6d4c9` |
| `/opt/e2b-infra/bin/firecracker` | `18f3faa7f47c173a5f47bfc7f578f5073cfbde2ac9bdb50bf88c434341d6d4c9` |

脚本的 sha256 项负责身份采集，并不自动比对预期 hash；这里结合预检接口检查、交付件 hash 与功能结果核对，不只依赖该项 PASS。

预检第 10 节列出运行中 orchestrator 的环境：`FC_TRACK_DIRTY_PAGES`、`FC_HDBSS_ORDER`、`FC_HDBSS_REQUIRED`、`CHECKPOINT_FULL_ROOT`、`CHECKPOINT_LOCK_WAIT_TIMEOUT`、`CHECKPOINT_FC_CALL_TIMEOUT`、`CHECKPOINT_FAULT_INJECT`、`ORCHESTRATOR_BASE_PATH`、`FIRECRACKER_VERSIONS_DIR`、`HOST_KERNELS_DIR` 全部未设，用默认值；`ORCHESTRATOR_SERVICES=orchestrator,template-manager`。

### 4.3 正确性与配置证据（950）

`checkpoint_verify.py` 按默认参数，每代改内存 128 MB、根文件系统文件 32 MB，建 A / B / C 三代；执行 C → B → A 逐级回退、A → C 前滚、A / C 交替 3 轮，
再杀掉原有心跳进程并恢复到 A，共 **10 次 restore**。每次恢复比对 11 项现场，包含内存与文件内容、删除文件复活、目录、权限位、进程 PID 与启动时刻；
在检查点及指定恢复阶段确认命令、读写、新进程与心跳可用，**59 项校验全部通过**。59 项里包含首次 checkpoint 为 `full`、后续两次为 `incremental` 的两条判据。

能力文件自报 `version=0.1.0`、`commit=4853232`、启动时间 `2026-11-17T15:52:20+08:00`、PID 3153919；该启动时间不是 smoke 的执行时间。
配置为 `compact=true`、每次最多合并 8 个、`debug_index=false`、个数与字节上限均 0、最低余量 4294967296 字节，
`lock_wait_timeout=1m0s`、`fc_call_timeout=2m0s`，各项来源均为 `default`。`FC_TRACK_DIRTY_PAGES` 与 `FC_HDBSS_ORDER` 均未显式设置；
能力文件 `track_dirty_pages_reason=hardware dirty state tracking present (KVM capability 502)` 说明脏页跟踪由硬件能力自动开启，不能误写为显式设了 `FC_TRACK_DIRTY_PAGES=true`。

**验收范围：** smoke 的宿主预检、SDK 自检、能力信息、FC 配套检查及正确性均通过；不替代重启 / 故障注入专项、小时级长稳或所有模板的覆盖。
`commit=4853232` 是程序自报标签，源码与部署包的对应仍需核实。
这一轮只有 2 次增量与 10 次恢复，不并入 perf 的正式分档、p99 或长期统计，性能数字以 [第 39 章](39-950-performance.md) 与 [第 42 章](42-concurrency-and-longrun.md) 为准。

## 本章要点

- 正确性不能用“没报错”判定。证据分内存标记、内存大块、磁盘标记与大文件、进程四重，每一重排除一类假象；进程身份最难伪造。
- `checkpoint_verify.py` 走一条直链共 59 项，并先自证三代现场确实不同；树语义由 `correctness.py` 负责。
- crtest 把硬判和只记录分开：能从语义推出唯一正确答案的才硬判，依赖负载与机器的量只记录。
- 默认功能回归的 16 个 crtest 用例在 950 和 920B 上都全部通过，950 两轮分别是 863、860 条硬断言。T18、T21、T37 在 950 的 2026-11-18 专项里通过，SDK 异常语义 pytest 同一轮 67 passed；T38 要专用 FC 构建，950 上没有结果。
- smoke 在 950 和 920B 上都是五项全过，`checkpoint_verify.py` 都是 59 项通过。
- 流程成功、断言通过与性能达标是三个独立判断；一个平台的结果不能写成另一个平台已测。
- 950 的部署身份已在同一轮记录；用例 JSON 未回传，920B 的 func 只归档了 `SUMMARY.md`，这些边界要继续标明。
