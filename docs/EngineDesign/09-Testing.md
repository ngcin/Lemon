# 09 · 测试方法与实测记录

> 本册回答两个问题：**Lemon 怎么测**（方法/命令/判读）与**测出了什么**（最新结论）。
> 完整的数字历史与事件流水在 `docs/DevLog/`（一条目一文件）；本册记可复现的方法和当前基线。
> 每个里程碑验收、每次新增专项测试后更新本册（§9 约定）。
>
> **编辑器使用级测试**（手测清单 70+ 项 + 一键自动化 `tools/editor-regression.sh`）
> 见 [Editor-Manual-Test-Guide.md](./Editor-Manual-Test-Guide.md)。

## 0. 测试纪律（事故换来的，不可省略）

1. **验证层第一天就开**：任何 Vulkan 改动自测默认带 `--validate`；跑完 grep 确认零错误零警告：
   `./程序 --validate 2>&1 | grep -iE "error|warn|VUID"`（无输出 = 干净）。
2. **探路顺序**：新负载先用小 N + FIFO 确认正确性 → 逐步放大 → 正式数字才用 `--immediate`。
   （M1 曾因跳过此顺序 + 尺寸语义错误造成 5000× 过采样，整机卡死。）
3. **看门狗内置**：所有 bench 帧时间 EMA>250ms 自动中止（exit 1 + `ABORT` 行）——
   出现即说明渲染管线把系统卡死，先查过采样/同步，不要重跑硬扛。
4. **"单测全绿 ≠ 可用"**（Prowl2D 教训）：纯逻辑断言之外，每个结论必须有
   可运行/可量化的验收（本册 §3–§7 的程序就是为此存在）。

## 1. 单元测试（纯逻辑层，无 GPU）

```bash
cmake --build --preset mac
./build/mac/tests/lemon-tests        # 期望末行: "[lemon][info] engine-tests: 11545 checks OK"
```

覆盖：数学（FastSin/FastCos LUT 误差界、Mat3x2）、图集 UV/MakeSpriteInfo、批键合成、
排序稳定性、粒子池（发射计数/颜色插值）、Camera2D（像素完美 snap/阻尼/边界钳制）、
质量分级、5×7 字模；M2 起——PCG32 随机流（同 seed 逐位一致/golden 值防漂移）、
JobSystem（ParallelFor 区间覆盖/单线程诊断档/任务完成）、对象池（槽位复用/延迟归还）、
环形队列（回绕/扩容 FIFO 完整性）、Scene 生命周期（两阶段销毁/句柄回收/重复销毁幂等）、
组件注册表（27 组件/offset 校验/POD 断言）、.scene roundtrip（字段保真/实体引用 remap/
不动点/未知组件前向容错）、Team 关系表、空间哈希（圆/盒/射线/点查询、team/layer 过滤、
命中序确定性）、系统管线（16 系统执行序、端到端模拟、分离力对称性）。
渲染路径（RHI/合批）不在此层，由 §2 程序覆盖。

**结果（2026-09-19）：11545 checks OK（M2 交付 11511 + 复审轮 34；复审轮内容见 DevLog 同日条目）。**

### 1.5 覆盖与 mutation 体检（2026-11-08 批，test/cov-mutation-audit）

checks 数度量断言数量、下限绊线防"测试被删"，但都答不了"分支到没到 / 断言咬没咬住"。
两个**体检工具**（非常设门禁，一次性质量审计口径；背景与首轮结果 =
[Reports/2026-11-08-mutation-audit.md](../Reports/2026-11-08-mutation-audit.md)）：

```bash
# 分支覆盖（llvm-cov 源级插桩，独立 build/mac-cov 目录，不污染常规构建）
tools/coverage.sh [--min-branch N] [--html] [--no-build]
# 首轮基线（2026-11-08）：lines 65.8% / branches 55.2%（分母含 RHI 等 GPU 面 TU——
# 单测不执行但如实计入）；绊线缺省 55.0，低于 exit 1

# 定点 mutation 体检（AST 定位算子变异 + 单 TU 重编 + lemon-tests 全量跑；
# 靶文件 git 干净才开跑，退出前强制还原并重建验证绿）
python3 tools/mutation-audit.py [--list] [--sample N] [--sources FILE ...]
```

判读：mutation 幸存者 = 弱断言候选或等价变异，**人工分诊**后才补断言——工具只出
清单不定罪。两工具都属"证据收集器"：只有在出现"所有 checks 没拦住"类事故时才升格
为定向防线（事故结案铁律的适用对象）。

## 2. 测试程序一览

| 程序 | 路径（build/mac 下） | 用途 |
|---|---|---|
| lemon-tests | `tests/` | 纯逻辑断言（§1） |
| lemon-rhi-smoke | `Samples/rhi-smoke/` | RHI 薄层全链路冒烟（§3） |
| lemon-bench-sprites | `Samples/bench-sprites/` | 精灵流水线单项压测（§4） |
| lemon-bench-particles | `Samples/bench-particles/` | 粒子单项压测（§4） |
| lemon-bench-mow | `Samples/bench-mow/` | M1 终验收官场 + 全部专项开关（§5–§6） |
| lemon-bench-sim | `Samples/bench-sim/` | M2 终验收官场：1 万怪全系统模拟 + 确定性回放（§7） |
| lemon-script-tests | `tests/script/` | M3 脚本桥：布局/blit/roundtrip/RNG golden/域管理/批量/事件/结构命令（§6.9） |
| lemon-bench-script | `Samples/bench-script/` | M3 终验收官场：C# 环绕弹幕 + 毒脚本 + GC 零分配 + 回放（§6.9/§7.6） |
| lemon-bench-td-flow | `Samples/bench-td-flow/` | M9 流场验收官场：1000 FlowFollower @64×64 + 摊销重建（§6.12） |

通用 flags：`--frames N`（跑 N 帧退出）、`--validate`（验证层）、`--immediate`（不限帧率）。
bench-sim 专属：`--n N`（怪数）、`--threads N`（1=单线程诊断档）、`--stats`（每模拟分钟
打印每系统耗时）、`--record F`/`--replay F`（录制/回放输入流+逐帧状态哈希）、`--seed S`。
bench-script 专属：`--n N`（弹数）、`--cpp-compare`（C# 净时 vs 同负载 C++ 等效系统比值）、
`--stats`/`--threads`/`--record`/`--replay` 同 bench-sim（回放档无输入行，场景确定性驱动）。

## 3. rhi-smoke —— RHI 薄层冒烟

```bash
./build/mac/Samples/rhi-smoke/lemon-rhi-smoke --frames 300 --validate
```

覆盖点：动态渲染、bindless 纹理/采样器槽（含槽 3 非零下标）、实例 SSBO、push constant、
管线磁盘缓存落盘与二次启动加载、GPU 时间戳、resize、`--device-loss K` 设备丢失恢复、
**mips 生成链**（256×256 棋盘 9 层；窗口顶部 256→8px 递减一排，缩小后棋盘应收敛为
均匀红灰混合而不是闪烁摩尔纹——肉眼判读 mip 是否生效）。

判读：`exit OK`；无 error/warn 输出；GPU 时间应为 ~0.1ms 量级。
**结果（2026-09-18，验证层开）**：FIFO 67.7fps，GPU 0.093ms，验证层零错误零警告；
管线缓存二次启动命中 `pipeline cache loaded: 9621 bytes`；mip 棋盘收敛正确。

## 4. 单项压测：bench-sprites / bench-particles

```bash
./build/mac/Samples/bench-sprites/lemon-bench-sprites --n 100000 --frames 300 --immediate
./build/mac/Samples/bench-particles/lemon-bench-particles --n 100000 --frames 300
```

| 程序 | 负载 | 实测（2026-09-18） |
|---|---|---|
| bench-sprites | 10 万精灵全流水线 | 152.3fps（IMMEDIATE），渲染 CPU 3.76ms，1 批 |
| bench-particles | 10 万预算粒子 | 222.5fps，GPU 0.741ms（存活 8.7 万时），2 批 |

## 5. bench-mow —— 终验收官场

15 万实例（默认 10 万精灵 + 5 万粒子）+ HUD 位图文本 + 双图集 + 相机剔除窗口运动。

```bash
./build/mac/Samples/bench-mow/lemon-bench-mow --immediate --frames 900   # 正式数字（无帧率上限；--frames 缺省 = 跑到窗口关闭，无人值守必加）
./build/mac/Samples/bench-mow/lemon-bench-mow --validate --frames 900    # 正确性（vsync 锁 60）
```

flags：`--sprites/--particles N`、`--zoom F`（相机拉近，F=2.58 ≈ 压测 A 的 15% 可见语境）、
`--device-loss K`、`--resize-test`（§6.2）、`--frames N`。

**RESULT 行判读**：

| 字段 | 健康值 | 异常含义 |
|---|---|---|
| `fps≥60` | PASS（IMMEDIATE 场景） | 不足即性能回退，对照 DevLog 上一基线 |
| `batches [min..max]` | 恒定 4（精灵1+粒子2+文本1），波动≤2 | 波动大 = 批键分组不稳（曾因哈希摘要碰撞出现 672 批） |
| `instances min` | ≈ 满额（随剔除窗口小幅波动） | 骤降 = 实例数据丢失（闪烁事故的诊断证据之一） |
| `swapchainRecreates` | 稳态 0（resize/丢失场景除外；启动时 SDL 双建不计入） | 稳态>0 = 交换链异常重建 |
| `skippedFrames` | 0 | >0 = acquire/present 连续失败 |
| `quality` | 稳态 High；超载时应见降档（§6.3） | 高负载仍 High = 降档逻辑没触发 |

## 6. 专项测试方法

### 6.1 设备丢失自动恢复

```bash
./build/mac/Samples/bench-mow/lemon-bench-mow --device-loss 300 --validate --frames 900
```

判读：RESULT 行 `deviceLoss PASS`；验证层零错误；帧计数连续（恢复后画面立即正常）。
**结果（2026-09-18）**：全规模注入恢复，验证层零错误。

### 6.2 resize 满负载压测（--resize-test）

```bash
./build/mac/Samples/bench-mow/lemon-bench-mow --resize-test --validate --frames 1500
```

方法：程序在第 300/500/700/900/1100 帧程序化改窗口尺寸
1600×900 → 640×400 → 320×200（极小）→ 1680×380（极端宽高比）→ 1280×720（复原），
全程 15 万实例渲染。
判读：`resize-test: requested=5 seen≥5`、`skippedFrames=0`、批数恒定；
极小窗口下 `instances min` 应明显下降（剔除联动），最大单帧 ~1s 属 WaitIdle 重建的合理代价。
**结果（2026-09-18）**：requested=5 seen=6（macOS 对一次变化可发两条事件）、
recreates=5 skipped=0、批数恒 4、320×200 时可见 8.5 万、验证层零错误。

### 6.3 质量分级实时降档

```bash
./build/mac/Samples/bench-mow/lemon-bench-mow --sprites 400000 --frames 900 --immediate
```

方法：40 万精灵（4× 验收负载）把帧时间压过 20ms 阈值，观察 EMA 降档链。
判读：日志出现 `quality downgrade -> Med` → （持续超阈 2s）`-> Low`；
RESULT `quality=Low`。
**结果（2026-09-18）**：EMA 24.7ms 降 Med、23.2ms 再降 Low；全程 stddev 0.98ms 稳定。
（反向验证：FIFO 60fps 时 16.6ms < 20ms，浸泡 2 分钟无误降档。）

### 6.4 长时浸泡（查慢泄漏/退化）

```bash
./build/mac/Samples/bench-mow/lemon-bench-mow --frames 7200 --validate   # ≈2 分钟
```

判读：fps 维持 60、recreates=0、skipped=0、quality=High 无抖动。
**结果（2026-09-18）**：7200 帧 60.2fps，全指标无退化。

**M8 批⑥ soak 2h（2026-10-12，lemon-game 全链首跑）**：对象 = svr-test Grass 直开
（昼夜动画灯 + 灯池 + blob + 导演刷怪 + FX 全链在场，08 M8 出口判据 mac 侧口径）。
姿势七轮教训后定型：`--vsync`（60Hz 真实节奏——`--frames N` 自动化默认 Immediate
不限速灌帧，实测 422fps，四轮栈采样同族 = macOS 合成器 drawable 节流 →
`nextDrawable` 长阻塞冻结）+ god-HP 项目副本（防玩家死亡结算暂停）+ `caffeinate -is`
（压显示器睡眠）+ 窗口保持至少部分可见；判据 = **墙钟 ≥7200s + RSS 稳态段无单调上涨
（首 30min 装载/池预热爬坡剔除）+ 零崩溃转储 + 干净 exit 0**；帧数当量下限 432k
（2h@60Hz）。内存曲线靠外部 `ps -o rss=` 60s 采样（soak 是一次性验收，进程内不设
驻留采样口）。**结果（2026-10-12 v5 + 10-13/14 归因与反证，#R1 收口）**：硬判据全过
——墙钟 10022s（600k 帧 @60.4fps）+ rc=0 自然退出 + 崩溃转储零新增；RSS 稳态段
181→282MB +44.5MB/h 完美线性（R²=1.0000）。归因全案：引擎自有内存面（malloc 堆/GC
托管/GPU 驱动堆）两拍差分零增长；增长实体 = 64KB VM_ALLOCATE 块、分配现场在 macOS
SkyLight 私有框架内（焦点/可见性门控 + 双全功能脚本组合触发）；**Windows 同构 61min
反证零斜率（+1.5~2.7MB/h 噪声）——mac 特有性坐实**。判定 = macOS 系统侧行为（疑似
SkyLight 缺陷被特定调用模式触发），引擎侧无泄漏，"内存曲线平"按引擎侧口径 ✅（win
轮佐证）。全部数字与七轮挂机姿势史见 DevLog `2026-10-12-m8-b6-stress-a-and-soak.md`
与 `2026-10-13-r1-soak-leak-diagnosis.md`、`2026-10-14-r1-windows-counterproof.md`。

### 6.5 管线缓存命中

方法：同一程序连跑两次，第二次启动日志应出现 `pipeline cache loaded`（首次为落盘 saved）。
**结果（2026-09-18）**：rhi-smoke 二次启动命中 9621 bytes。

### 6.6 mips 生成链

方法：见 §3（rhi-smoke 棋盘）。此链曾在补测轮发现真 bug：屏障缺 baseLevel 参数全部
打在 level 0 上，blit 源/目的布局双不符——零调用方导致从未被跑过。修复后验证层零错误。

### 6.7 bench-sim —— M2 模拟验收场（无渲染，纯 CPU）

```bash
./build/mac/Samples/bench-sim/lemon-bench-sim --n 10000 --frames 3600 --stats   # 性能
```

负载：1 万怪（Chase 玩家 + 同队分离 + 击退）+ 玩家弹幕 + 命中/死亡/补怪（maxAlive 配额）+
投射物寿命回收，16 系统全链路（4 个里程碑占位空跑）。看门狗：步 EMA>250ms 中止（§0.3）。
RESULT 行判读：`sim avg ≤ 8ms`（08 §3 判据）；`alive` 稳定在 n 附近（配额生效的旁证）；
`--stats` 输出每系统 last/max 耗时（F3 数据源，尖峰看 max 列）。

### 6.8 确定性回放（录输入流 + 逐帧状态哈希比对）

```bash
./build/mac/Samples/bench-sim/lemon-bench-sim --n 10000 --frames 18000 --threads 1 --record r.rpl
./build/mac/Samples/bench-sim/lemon-bench-sim --n 10000 --frames 18000 --threads 1 --replay r.rpl
# 多线程档：去 --threads 1 重录重放（两档独立验收）
```

机制：录制侧每帧写程序化输入（独立 seed 子流）+ 全场景状态哈希（FNV-1a over
组件字段、按注册表序/池序——确定性遍历）；回放侧纯读盘驱动输入，逐帧重算哈希比对。
判读：`replay=PASS mismatches=0`（exit 0）。**双档验收**：单线程档（逻辑基准）与
多线程档（并行确定性：cell 内 id 稳定序 + 分离力截断序 + 逐实体写自身无共享写）
都必须逐帧一致；单线程档同时是"逻辑 bug vs 并行 bug"的诊断隔离基准。
文件格式 `LREPLAY1`（文本可 diff）；改系统注册序/RNG 实现/哈希字段 = 破坏回放兼容。
**金档入库（review 2026-11-02 F44）**：三档金档随仓库版本管理于
`tests/replay-golden/`（换代规程见其 README），ci-daily 末尾逐步回放比对——
跨版本"零重录/零漂移"不再依赖本机 build 目录留存与人工手跑。

> **2026-12-02 第四档 `tilemap`（[M14 批②](../Plans/M14/2026-12-01-b2-terrain-blocking-layers.md)，[ADR-029](../ADR/ADR-029-Dual-Grid-Terrain-Layers-And-Sheet-Tilesets.md)）**：前三档零 tilemap 实例，地形层 / 阻挡层 / 流场确定性另立一档钉住——`bench-td-flow --record/--replay`（`LREPLAY1` + 逐帧 `h`，录制器移植自 bench-sim），夹具改走真合并路径（墙 / 柱 = 手绘阻挡位 + 地形层 blocking 区 + `RebuildMergedWalkable`），固定帧 f∈{60,180,300,420,540} 对 7 个门格 `SetBlockedRuntime` 交替置清 → `collisionEpoch` 真变 → 流场下一窗口重建 → 1000 follower 轨迹随之变化。金档 `m14-b2-tilemap.rpl`（`--followers 1000 --frames 600 --threads 1`，seed 20261109，600 行哈希，<1s）；`tools/replay-golden.sh` 默认四档，`gate.sh` 的 sim / serial / full / gold 四行带跑。旧三档本批零重录（哈希对无 tilemap 场景零新增字节）。

> **零重录先例（M5 批①，2026-09-22）**：管线**中插**新系统（PickupSystem #9）而
> 既有基准场景无其驱动组件（Collectible/XpProgress 皆空）→ 系统空转 → 状态哈希流
> 不变 → **批⓪金档原样 `--replay` 三档 mismatches=0**（sim mt/st + script）。即：
> 行为零漂移的系统插入可以且应当用旧档回放作机械证明，而非默认重录。
>
> **重录先例（M5 批②，2026-09-23）**：`ComputeStateHash` 对注册表**每个组件名
> 无条件入哈希**（schema 漂移绊线，含零实体组件）——故**新增组件（WaveDirector）
> 即全帧哈希漂移**，与布局变更同类，属重录口径（行为零漂移的旁证：bench-sim 终态
> alive/created/destroyed 与旧档逐项一致）。金档换代 m5b0 → **m5b2**（sim mt/st +
> script 三档，重录后 replay mismatches=0）。推论：**加字段可零重录（空组件名已在
> 哈希流），加组件必重录**——批次规划时按此预判。
>
> **零重录先例二（M5 批④，2026-09-23）**：World 级新通道（SaveChannel 存档 KV /
> RtUiCards 三选一卡片 / RtUi 槽着色）+ vtable 尾追 8 项——零新组件、零布局改动，
> 且新通道**不入 StateHash**（呈现与用户数据段）→ m5b2 三档原样 replay
> mismatches=0。即：**凡"World 持有 + 非 ECS"机制一律零重录**，与批②推论合并：
> schema 一字不动 = 旧档即证。（M10 批⑤ 2026-11-23 D8 执行注记：RtUiCards 卡片
> 通道**删除**同族零哈希影响——基准场零调用，三档金回放零重录照跑实证；
> RtUiChannel 数据桥保留。）
>
> **零重录先例三（M6a 批⓪，2026-09-24）**：**给既有组件加字段**（SpriteRenderer
> 12→24B 尾加 spriteGuid + 字段表登记）在**基准场零实例**前提下零重录——空组件名
> 已在哈希流（批②），零实例 → 字段迭代从不发生 → m5b2 三档原样 replay
> mismatches=0（实测落账）。同批 ScriptBox 布局重构零回放影响 = 不入注册表的老
> 口径。先例二的推论族补全：**加组件必重录；加字段看实例——基准场零实例即零重录**
>（给基准场播新字段组件实例 = 全帧漂移，规划红线）。
>
> **先例二通道族扩员（M6a 批②，2026-09-28 落账）**：批② 全程零重录的三处
> 结构性依据——①T2 `TableStore`（World 持有 + 非 ECS，同族第六通道：Clips/
> Controllers/Saves/RtUi/Fx/Tweens/Tables 全家同款）；②T5 存档分档 `saves_[3]`
> （单成员 → 数组化，通道语义零哈希面 = 先例二原例复用）；③T4 `xpCurveK`
> World 级单参数（**默认值 = 原 StatSystem 硬编码 1.25** → 换读点后哈希流逐位
> 不变；TimeScale 同款先例）。三金档（sim-st/mt/script）现录现放 mismatches=0
> 两轮复证（T1/T4 各一轮，T5 后随 T6 全量再证）。

> **先例三第二次应用（M6a 批①，2026-09-24）**：Animator2D 16→28B 尾加换段队列
> 三字段（FIELD_RT）——三金档零 Animator2D 实例 → m5b2 三档原样 replay
> mismatches=0（实测落账，零重录先例首个"同推论两次兑现"复证）。
>
> **零重录先例四（M7c 批⑥，2026-10-08）**：运行时新机制族"场景分组 + 换场编排"
> （SceneMembership 不入注册表 + 场景档案/SceneSwitcher World 持有 + 系统 21 尾插
> 不消费 RNG 子流）→ **跨构建版本三档** mismatches=0（worktree 检出 m7c-b4 构建
> 录档 → 批⑥ 构建回放；历先例均为同构建现录现放，本例首次跨版本证明——录档侧
> 旧构建回放侧新构建，覆盖该批全部引擎 delta）。操作性备注：worktree 全新
> configure 须显式 `CPM_SOURCE_CACHE=~/.cache/Lemon-CPM`，否则 CPM 在线 clone
> 挂本机代理坑。[DevLog](../DevLog/2026-10-08-m7c-b6c-replay-extension.md)。

### 6.9 bench-script —— M3 脚本验收场（无渲染，CoreCLR 域线程）

```bash
./build/mac/Samples/bench-script/lemon-bench-script --n 5000 --frames 3000 --stats --cpp-compare
./build/mac/Samples/bench-script/lemon-bench-script --n 5000 --frames 18000 --threads 1 --record r.rp
./build/mac/Samples/bench-script/lemon-bench-script --n 5000 --frames 18000 --threads 1 --replay r.rp
./build/mac/Samples/bench-script/lemon-bench-script --n 5000 --frames 18000 --threads 4 --replay r.rp  # 双档
```

负载：档② `BoomerangSystem`（Projectile+Transform2D 双组件查询，绕玩家轨道原地写回）
驱动 N 弹 + 档① `PlayerBehaviour`（Lissajous 走位，经 NativeApi 写组件）+ 毒脚本
`PoisonSystem`（每帧抛异常）。判读（ADR-010 修订版判据，D5/D6）：
- `avg ≤8ms`（5k 档）；`--cpp-compare` 比值 ≤1.5× 仅对 100k 档硬判（小规模被 ~66µs
  固定域线程往返支配，见 ADR-010 D5 分档表）；
- `托管分配: 总 0 B`（硬 0，16 帧采样窗逐窗核对；前提 = bench 自设
  `DOTNET_TieredCompilation=0` + 引擎侧导出指针缓存，ADR-010 D6）；
- 毒脚本 stderr 恰 60 条 `Poison ... block 0` 红字后 `disabled after 60 ...`，
  引擎不崩（异常隔离 + 自动禁用活体验收）；
- 回放 `LREPLAY1` 无输入行（场景确定性驱动，仅逐帧哈希行）；金档绑定随引擎分发的
  .NET 运行时版本（ADR-010 D3，跨版本超越函数实现可变）。

**断点通路**（M3 判据"断点可下"的证据链，本机已验证）：
1. 进程内 CoreCLR 诊断 IPC 在线——`lsof -p <pid>` 可见 `dotnet-diagnostic-<pid>-*-socket`
   （Rider/VS/VS Code 托管附加与断点走的就是该通道）；
2. 域线程名 `Lemon.Domain`（`sample <pid> 1` 线程列表可见，附加后线程列表直接可辨）；
3. CoreCLR 自带 `.NET Debugger`/`.NET DebugPipe` 线程在进程内常驻；
4. Debug 配置（`mac-debug` preset）全量测试通过（见 §7.6）。
附加流程（Rider/VS）：Run → Attach to Process → 选 `lemon-bench-script` → 在
`Samples/bench-script/script/*.cs` 下断点 → 命中即停在域线程托管帧。注意：本机
macOS 安全策略拒绝 lldb 原生 attach（Console.app 可见 debugserver 拒绝记录）——
托管调试不受影响（走诊断 IPC 而非原生 ptrace）。

### 6.10 bench-survivor —— M5 编辑器内压测场（2026-09-22 建场；同日性能批转 PASS）

```bash
./build/mac/Editor/lemon-editor --bench-survivor --frames 900   # 预热 240 + 测量 660
```

负载：编辑器全链（模拟 + 视口提取 + GameView 渲染 + ImGui 叠加 + present），临时项目
程序化播种——怪 prefab（Health/Knockback/Velocity/Chase/**Hazard（09-24 方案 A 批）**）
经 SpawnFn 桥（清障②）由
Spawner 拉满 1 万（interval 0 / burst 64 / capAlive 10000 = "导演拉满"），玩家作
Chase 目标；**批⓪（M5.md T4）起兼弹幕源**：Shooter 20 发/s + 弹体 prefab
（dmg 12 / pierce 0），命中/击退/击杀/补怪闭环真实发生并计入 destroyed。

**测量口径**（vsync 问题在此定死）：
- 交换链按 **Immediate** 请求（mac MoltenVK 实测可拿到；拿不到回退 FIFO——此时
  fps 被 60Hz 钉住，frameAvg 恒 ~16.7ms 即为信号，数字作废）；
- 帧时 = 全帧 steady clock（含渲染提交与 present 等待），**预热 240 帧剔除**（怪海
  ~156 帧涨满 + 稳态余量）；
- 判据（08 §3）：`alive ≥ 10000 且 frameAvg ≤ 22.2ms（≙ ≥45fps）`；
- **分段计时**（M5 性能批落地）：帧内打点、帧末累计，输出
  `pump / sim / glue / ui / acquire / scene / uidraw / present` 各段均值 + segSum
  （与 frameAvg 对账；resize/acquire 失败的 continue 帧整帧不参与）。

**基线（2026-09-22，本机 6C / RX 590 / MoltenVK）→ 性能批① → 性能批②**：

| 时点 | 分段 avg ms | 全帧 |
|---|---|---|
| 建场基线 | sim 11.22 / scene 19.31 / ui 4.13（其余 <1） | frameAvg 35.43ms fps=28 **FAIL** |
| 性能批①（同日，两跑） | sim 11.14~11.47 / **scene 1.22~1.25** / ui 4.11~4.12 | frameAvg 17.16~17.48ms fps 57~58 **PASS** |
| 性能批②（同日，三跑） | sim 11.04~11.18 / scene 1.21~1.31 / **ui 0.25~0.26** | frameAvg 13.09~13.25ms fps 75~76 **PASS** |
| 批⓪ 战斗化（同日，三跑） | **sim 9.37~9.49** / scene ~1.3 / ui 0.25 | frameAvg 11.48~11.64ms fps 86~87 **PASS** |
| 批① 成长化（同日，三跑） | sim 12.84~13.92（Pickup 1.87）/ scene ~1.5 / ui 0.26 | frameAvg 15.53~16.29ms fps 61~64 **PASS** |
| 批② 导演化（09-23，三跑） | sim 12.55~12.60（Director <0.1）/ scene ~1.3 / ui 0.26 | frameAvg 15.11~15.20ms fps 66 **PASS** |
| 批③ 动画化（09-23，三跑） | sim 12.91~14.25（Animator 0.128）/ scene ~1.3 / ui 0.26 | frameAvg 14.89~17.27ms fps 58~67 **PASS** |
| Hazard 化播种（09-24，修复前红字） | **sim 49.41（Hitbox 36.43）** / scene ~1.4 / ui 0.68 | frameAvg 52.05ms fps=19 **FAIL** |
| 方案 A 查询快路径（09-24，三跑） | sim 9.90~10.05（**Hitbox 1.08** / Rebuild 0.57）/ scene ~1.4 / ui 0.26 | frameAvg 12.17~12.59ms fps 79~82 **PASS** |
| M6a 批① fx 饱和（09-24） | sim 10.30 / scene 1.51 / ui 0.28（fx 渲染并入 scene 段：飘字 256 逐字包 + 血条 128×2 四边形） | frameAvg 12.76ms fps=78 **PASS** |
| 性能批②后复验（09-26） | sim 10.01 / scene ~1.4 / ui 0.28 | frameAvg 12.26ms fps=82 **PASS**（playerHp=275793 逐位一致，第五次） |
| M6a 批② T5 后复验（09-28） | sim 10.29 / scene ~1.0 / ui 0.27 | frameAvg 12.26ms fps=82 **PASS**（playerHp=275793 逐位一致，第六次——表通道/存档分档零热路径开销再证） |

批② 导演化口径变更：Spawner 闸 10000→8000 让 2000 头寸给 BenchDirector（3 波 ×
4 条目 180/s/波，t=1/6/11s）——判据在原两条（alive≥10000、frameAvg≤22.2ms）外加
**导演证据项** `waves≥3 且 teamAlive>8000`（实测 waves=3、teamAlive 10002 顶满
capAlive=10000；alive 10435、三跑逐位一致）。Director 系统成本 <0.1ms（普查与
Spawner 同款 30-tick O(n)）。

批③ 动画化口径变更：BenchMob prefab 增 `Animator2D`（程序化 4 帧表 `anim.clip`
自播种——tempdir 项目 hermetic，不依赖仓库路径；切片/clip 通道全走真实导入），
万怪帧映射进压测口径——判据再加**动画证据项** `anim(切片命中 = Animator2D 总数)`
（实测 10003/10003、三跑逐位一致；含玩家宝石等非动画实体外的全数怪群）。Animator
系统成本 0.128ms（纯函数帧号 + 逐实体 TryGet 写 spriteId；优化路径预留：spriteId
条件写/并行）。

**Hazard 化口径变更（2026-09-24 方案 A 批）**：BenchMob prefab 增 `Hazard`（dps 8 /
radius 24 / tick 0.8——参数对齐 vs-survivor 模板 Mob.prefab）+ 玩家 HP 500→1e6
（防玩家死亡扰计量，Perf10k 同款）——"万怪密团 Hazard 查询"（模板怪真实工作形状）
进回归口径，判据再加 **hazard 证据项** `playerHp<1e6`（掉血实证；红绿两跑与三跑
绿字 playerHp=275793 逐位一致 = 行为零漂移旁证）。来源：Perf10k.scene 压测
（DevLog 2026-09-23——万怪聚堆带 Hazard 51.1ms/帧 vs 去 Hazard 17.2ms，~66% 帧时
在 HazardSystem 拒绝路径）。修复 = SpatialHash 查询侧两级加速（Item 内联 team/layer
位 + cell 级 team 位图整格早退 + `TeamTable::HostileMask` 预过滤，03 §5 修订注）：
Hitbox 36.43→1.08ms（~34×）、Rebuild 仅 +0.05ms（Meta 快照）；命中集合与回调序
零漂移（差分等价单测 + 金回放 m5b2 三档原样 replay mismatches=0 零重录）。判据
阈值不动（22.2ms），历史行不删——本行起"带 Hazard 模板怪海"即判据形状。

批⓪ 战斗化后 fps 反升（76→86）非笔误：iFrames 递减修复使怪进入击杀-补充循环，
蜂群密度被持续疏散，Separation 随之回落（sim 11.1→9.4ms）。frameMax 43~52ms
仍为 Census 30-tick 尖刺（4 个/跑，见下），观察项维持不扩 scope。

批① 成长化增量归因（系统分解实测）：**PickupSystem avg 1.87ms**（玩家 96px 磁力
查询 + ~450 颗地面宝石自程查询，均扫过万怪密团 cell——候选数是主成本）+ Separation
10.78ms（alive 10467 = 万怪 + ~460 宝石存量，随存量缓涨）。宝石 Spawner capAlive
2000 封顶存量；判据余量充足（16.3 vs 22.2ms），**Pickup 密核扫描列 M5 观察项**

**五万场 Battle 台账（2026-09-26，--bench-scene 通用口径；svr-test 项目红蓝
25000/边对穿人海）**：三批性能链——建场 48.5ms/**21fps**（AI 27 首位）→ AISystem
Patrol/Shooter 段并行化（[DevLog](../DevLog/2026-09-26-ai-parallelize.md)）30.0ms/
**33fps** → 性能批②（Rebuild 并行 + 渲染提取共享 + 分离调参下放
[10/26](../DevLog/2026-09-26-perf-batch2-rebuild-extract-separation.md)）**25.2ms/
40fps**（sim 17.2：AI 8.9 / Separation 4.4；scene 6.0：ExtractScene ~2.0）。
三批全程零漂移：金回放 m5b2 三档原样 replay mismatches=0、bench-survivor
playerHp=275793 逐位一致。下轮靶子（认知修正后排序）：AI 段 Shooter 生成段
串行与索敌环扫（Rebuild 实测仅 1.7ms，非上批所估大头）；渲染侧 Bake 并行化。
（优化方向备档：宝石侧查询降频/惰性自检属行为变更需单独批；哈希项内嵌 pos 同
Separation 备档路径）。frameMax 29~60ms 仍为 Census 尖刺口径。

scene 段 19.31→1.25ms 的两处根因（都在编辑器侧视口层，非引擎内核）：
1. **ExtractScene 差集销毁 O(N²)**：`seen` vector + `std::find`，1 万实体 ≈ 每帧
   5000 万次比较——改纪元戳（map 值带 lastSeen，`ViewportRenderer.h`）O(N)；
2. **Scene 视口实体名标签全量画**：1 万次 ComputeWorldTransform + snprintf +
   TextWidth + 字形四边形——改视口 AABB 裁剪（+128px 屏幕边距）+ 预算封顶 256 +
   谓词对齐提取（禁用/悬空精灵不画标签，原先是漏网 bug）。

**后续观察项**（留给 M5 性能批续章）：sim 11.14ms 系统级分解（vs bench-sim 5.1ms
的差距在哪几个系统）、frameMax≈31ms 尖刺归因（GC/生成突发？）、ui 4.11ms（万级
Hierarchy 面板）。回归口径 = 本命令三跑稳定。

**性能批②（同日，本批）**：上三项观察项全部闭案，另补跑 `--smoke` 四要素像素
冒烟（批①欠账）。新增裁决输出：`sim系统分解`（每系统 avg/max，测量窗口 =
预热后 ZeroProfiles 起，Stop 前捕获——Play 世界随 ExitPlay 析构）、frameMax 帧
八段快照、每段 max@帧号、尖刺帧(>25ms)分段均值；`LEMON_BENCH_UI_PROBE=1` 额外
打印 Hierarchy 面板占 ui 段百分比。结论：

1. **sim 11.1ms = Separation 10.18ms（91%）**，其余 15 系统合计 <1ms（SpatialHash
   0.50 / AI 0.28 / Movement 0.10）。vs bench-sim 的差距**不是编辑器回归而是负载
   密度**：bench-survivor 玩家静止（无头无输入）+ Spawner range 600 → 万怪压成
   最高密度团，邻居扫描候选数 ~7×；bench-sim 玩家持续走位拖拽蜂群 + range 1500
   始终较散，**稳态** Separation 仅 ~1.4ms（其 5.1ms 判据均值大半来自
   未收敛帧；两侧怪均不死——iFrames 无递减缺陷，见 DevLog 2026-09-22 P0 条目，
   destroyed 计数实为投射物寿命回收）。sim 优化属余量挖掘，路径备档：哈希项内嵌
   pos 省 try_get、cell 内 id 排序提局部性（均行为保持、不动金档）；邻居选择
   策略类优化会破回放金档。
2. **尖刺归因 = Census 缓存污染**：20~22 个尖刺/660 帧 ≈ 660/30 = SpawnSystem
   每 30 tick 全量扫 1 万 Meta（~480KB 驱逐 L2），紧随的 Separation 当帧 10→22ms。
   另 present 929ms@~287 一次性停顿为系统侧（autosave Play 中跳过且 5 分钟节拍，
   已排除；驱动/合成器，非引擎代码）。ui 段修复后尖刺帧降至 2~3 个/跑，
   frameMax 25.2~25.6ms。
3. **ui 4.14→0.25ms（Hierarchy 3.60→0.06ms，16×）**，frameAvg 13.1ms / fps 76。
   两处修（都在编辑器侧）：`testhooks::Stash` 门控（每行 string 拼接 + map 落位
   曾占 ui 段 87%，仅 --smoke-ui 会话开）；万级平铺（>256 根且全叶）走
   `ImGuiListClipper` 只画可见行（DrawNode 拆行体 DrawNodeRow + 子遍历；带父子
   结构或过滤态仍走原递归——混合结构万级平铺的通用扁平化留 M5 观察）。
   uidraw 随之 0.13→0.03ms（顶点量骤减）。

**压测 A（--bench-survivor-lit，M8 批⑥ 终测 2026-10-12）**：bench-survivor 同构 +
**光照/FX 默认在场**的终验口径（门禁 = alive≥10000 + lights≥64 + fxPass==5 +
fps≥60，帧守卫 ≥600；工具 = 批④ D2）。三跑（frames=900，对齐回归口径；
LEMON_NO_ACTIVATE=1）：

| 跑 | fps | alive | lights | fxPass | frameAvg | frameMax |
|---|---|---|---|---|---|---|
| ① 冷机 | 91 | 10507 | 64 | 5/5 | ≈11.0ms | ≈19ms |
| ② 热机 | 90 | 10507 | 64 | 5/5 | ≈11.0ms | ≈19ms |
| ③ 复跑 | 91 | 10507 | 64 | 5/5 | ≈11.0ms | ≈19ms |

**同日 bench 三口径重锚（A2 结论 = 门禁全维持）**：bench-survivor **fps=92**
（门禁 76.5，余量 +21%）、bench-lights **881**（软门禁 55）、bench-survivor-lit
**90–91**（门禁 60）——批⑤ 尾态 74/76 判热态环境噪声成立（当日冷热三态一致 90+）；
上调门禁反而放大热态 flake 面，76.5/55/60 原值维持即"基线回归 <10%"口径自洽，
`tools/editor-regression.sh` 与 `tools/ci-daily.sh` 零改动。mac 侧数字与 #M4
（批量上传）解耦——切换只影响 Windows 运行路径，Windows 三态对比归 D 组。

### 6.11 光照与后处理专项（M8 批②–④ 建场，2026-10-12 落账；批⑦ C1）

光贴图三段式（sceneRT × lightRT 乘法合成，[02 §8](./02-Rendering-Vulkan.md)）
+ 蒙版光/blob 暗斑 + PostFx 链的机器证口径。**关灯/关链零成本**（08 §0 M8 行
出口判据）由两壳"逐位同"断言机器证，不依赖目测。

**回归四步**（full 26 步内，`tools/editor-regression.sh`）：

| 步 | 壳 | 断言面 |
|---|---|---|
| `smoke-light`（`lemon-editor --smoke-light --frames 240 --validate --no-reopen`） | 编辑器 GameView | **九断言全 1 才 PASS**（verdict 行 = `EditorAppSmokeLight.cpp:306`）：`base` 无灯基线帧就绪 / `onVsBase` 开灯帧与基线有差 / `onDiff` lightRT 灯心 vs 远角 Δ>30（理论 ≈166：r = clamp(0.35+2.0·att)≈1.0 vs ambient 0.35，推导见源码注释）/ `mask` 蒙版光斑 g 通道 Δ>30（实测 166–170）/ `blob` 暗斑 Δ>30（实测 ≈85：Subtract 白×0.5 清 0）/ `plan` 提取计划含灯与 blob / `tier` 三档 lightRT 327×184→654×368→1308×736 / `gizmo` SceneView 圈/楔形像素 >0 / `offIdentical` **关灯帧与基线逐位同（光照默认关闭零成本的机器证）** |
| `light-smoke`（`lemon-game --smoke-light --frames 240`） | lemon-game | 游戏壳三段式：蒙版光斑/暗斑 Δ 同口径（阈值 >30）+ 三档 lightRT 320×180→640×360→1280×720 + **fps≥60** |
| `smoke-fx`（编辑器，--validate 短段） | 编辑器 gameRT | bloom/色调曲线/冲击波各差分（SetParams 0 对照帧）+ **关链帧逐位同** + 质量档位切换 |
| `fx-smoke`（`lemon-game --smoke-fx --frames 240`） | lemon-game | 同款游戏壳（历史读数 fps≈392–474，只判 OK 不设门禁） |

**bench 口径**：`bench-lights`（编辑态 64 灯 + FX 在场，`ci-daily.sh` 软门禁
55）——批② 515 → 批③ blob 渲染生效 919（冷机态）→ 批⑥ 重锚读数 881；
`bench-survivor-lit` 压测 A 终验场数字 = §6.10 尾表。质量档语义：
Low 关 FX 链（`QualityParams.fxChain` Med+ 位，关链帧逐位同两壳各证）+
lightRT 低分辨率档。

**与 §6.8 金回放的关系**：光照纯表现不入金档——基准场零 Light2D 实例
（M8 批① 加组件字段零重录先例），昼夜动画灯（脚本逐帧写组件字段）只存在于
消费场景不进基准场；哈希流成本探针 `TestLightStateHashCostProbe` 实测
10 灯逐帧双字段写 1.6µs/帧（10000 灯 1119µs 纯线性）——#L5 四数量级余量
关账（[08 债表](./08-Development-Roadmap.md) M8 段）。

### 6.12 bench-td-flow —— M9 流场验收场（2026-11-09 建场）

```bash
./build/mac/Samples/bench-td-flow/lemon-bench-td-flow --frames 600             # 多线程档
./build/mac/Samples/bench-td-flow/lemon-bench-td-flow --frames 600 --threads 1 # 单线程档
```

负载：64×64 / cell 32 程序化带墙场（三道竖墙 + 门洞 + 柱阵）；1000 个
`FlowFollower`（速度 60–120 px/s）；`NavGoal` 每 15 tick 在两格间交替移动
（= 重建摊销上限 4 次/秒）。预热 120 帧剔除；测量窗口 600 帧。

**判据（ADR-021 D4 / 08 M9 行）**：`Navigation` 系统净时
（采样+转向+摊销重建）**avg ≤ 2.0ms/帧**；重建单次峰值单独报数（≤8ms 观察项，
不进均值门禁）。退出码 = 门禁裁决；`ci-daily.sh` 单/多线程双档留档。

**基线（2026-11-09，批⑤ 收批态）**：多线程 `nav_avg=0.030ms`
（nav_max 0.189 / rebuild_max 0.160 / rebuilds=41）；单线程 `nav_avg=0.041ms`
（rebuild_max 0.142）。余量 ~50×（TD 64×64 = 4096 格，BFS 全程微秒级）。

## 7. M2 验收结果汇总（2026-09-19，本机 6C）

| 判据（08 §3） | 结果 | 实测 |
|---|---|---|
| bench-sim 1 万怪全系统 ≤8ms/步 | ✅ | avg **5.10ms**（多线程 5 worker，alive 10053；系统时间 ~2.1ms，余为并行调度） |
| 确定性回放同输入 5 分钟逐帧一致 | ✅ | 18000 帧 × **双档 PASS**（--threads 1 与多线程，mismatches=0） |
| F3 面板数据齐全 | ✅ | 每系统 μs + 实体/事件/池统计（--stats 文本；ImGui M4 消费同一数据源） |

## 7.5 M1 验收结果汇总（2026-09-18，本机 RX 590 / MoltenVK 1.3.357）

| 判据（08 §3） | 结果 | 实测 |
|---|---|---|
| bench-mow ≥60fps（10 万精灵+5 万粒子） | ✅ | 107.0fps（IMMEDIATE），GPU 1.52ms |
| CPU 渲染线程 ≤4ms（压测 A 语境） | ✅ | 3.05ms（1 万精灵+10 万粒子全可见） |
| 粒子 10 万 ≤4ms GPU | ✅ | 0.741ms |
| 多图集不闪帧 | ✅ | 批数恒 4，帧间零波动 |
| 设备丢失自动恢复 | ✅ | 验证层零错误 |

完整分场景数字与优化过程见 `docs/DevLog/` 对应日期条目。

## 7.6 M3 验收结果汇总（2026-09-19，本机 6C，.NET 10.0.12）

| 判据（08 §3，ADR-010 修订版） | 结果 | 实测 |
|---|---|---|
| 5k 弹整步 ≤8ms | ✅ | avg **0.248ms**（max 10.1ms 为首帧分配尖峰；18000 帧全程） |
| 100k 弹净时间比 ≤1.5×（D5 分档） | ✅ | **1.43×**（5k/10k/30k/100k = 1.92/1.67/1.52/1.43×，边际比 1.41×） |
| 确定性回放双档 | ✅ | 5k × 18000 帧 ×（--threads 1 + 4）mismatches=0 |
| 毒脚本不崩引擎 + 60 帧自动禁用 | ✅ | stderr 恰 60 条红字后 disabled，进程不崩；引擎侧回归全绿 |
| 示例脚本托管分配 0（D6 前提下） | ✅ | 0 B / 18000 帧（15/15 进程硬 0，16 帧窗逐窗核对） |
| 卸载自检 | ⚠️ 降级 | unload=pin（已知 runtime 限制，ADR-010 D1/D2 修订；断言固化 + 诊断探针） |
| 断点可下 | ✅ | 诊断 IPC socket + Lemon.Domain 线程名 + mac-debug 全量测试通过（§6.9 证据链） |
| 布局护栏 27/27 | ✅ | lemon-script-tests：27 组件 / 91 字段 / 3 数组段 + blit roundtrip + PCG32 golden |
| 脚本桥回归 | ✅ | lemon-script-tests **1264 checks**；lemon-tests **12830 checks**；M2 bench-sim 重录金档双档 PASS（threads=1/4 各 18000 帧 mismatches=0；threads=4 avg 3.21ms ≤8ms） |

规模阶梯（--cpp-compare，--frames 3000）：10k avg 0.445ms / 30k 1.210ms / 100k 3.829ms
（全部 ≤8ms 判距内；100k max ~47ms 为 reserve 首帧大分配尖峰，avg 判据不受影响）。

## 8. 已知未覆盖（记录在案）

- **editor-regression smoke-ui 飘忽（既有，M5 批① 期间定位）**：`--smoke-ui` 的
  rename/scrub 子断言（帧序号注入的像素坐标点击/拖擦）约 2/6 概率 miss——基线
  （批⓪ 代码 stash 复测）同样复现，非批① 引入；批⓪ 的 11/11 为侥幸通过。门禁口径
  = 重跑至全绿（飘忽在子断言级，非产品缺陷）；根治属编辑器测试基建（坐标注入改
  控件命中断言/重试语义），登记 M5 待办。
- **冒烟重锚基建（2026-11-29 立案 / ✅ 2026-11-30 落地，[ADR-030](../ADR/ADR-030-EditorUI-v3-Design-Baseline.md) D-①；落地 = M15 批② 收窄版，[批文件](../Plans/M15/2026-11-30-b2-smoke-reanchor.md)）**：上一条「登记 M5 待办」的根治自此改挂 M15 批②——像素坐标注入改「钩子矩形中心 + 命中断言」，注入失败给可读红字（哪个控件没命中）；出口 = smoke-ui rename / scrub 连跑 20 次零飘忽 + quick 全绿。背景：M15 批③ 起字体换行高，令牌 / 图标 / 框架逐批改布局，全部矩形钩子成批重锚（M11 债表）。批② 若被砍（砍单首位），则每批手工重锚（M11 先例，估 +0.25–0.5 日 / 批）。**落地实况（收窄版）**：侦察发现钩子矩形基建已在用，真实缺口 = miss 时静默跳过 + 位置与按下同帧 + 无重试——修法 = TestHooks 增 hovered 命中通道（`Stash` 第 4 参 + `Hovered()`）、rename / scrub 两段改「位置帧 → hover 命中断言 → 按下」+ miss 重试 1 帧 + 点名红字；实测连跑 20/20 零飘忽、quick 9/9、红字自证（ablation）通过；其余注入点未改造（维持原钩子注入）。
- Dock 最小化时 acquire 的 0 尺寸分支（resize 压测已覆盖退化尺寸的相邻路径）。
- 多窗口（M1 范围外；M4 决议 #7 定单窗口 docking 交付，multi-viewport 补课顺延 **M5+**）。
- Windows 平台（CMake 预设 `win` 待加，见 README）。
- 编辑器交互覆盖边界（M4.md §6 提案已落地）：无头冒烟 `--smoke`（含 overlay
  可见性像素断言）/ `--smoke-close`（关闭状态机）/ `--smoke-drag`（视口注入五段）/
  `--smoke-anim`（切片 + clip + Animator 帧映射链，M5 批③起；批② T3 加 clip
  编辑链 roundtrip + 集按名断言）/ `--smoke-template`
  （向导复制模板 → build → Play → HUD/存档/波次/击杀/升级卡片断言，M5 批④起；
  批④后修④加**死亡链**：2100 帧起压血停火站桩致死 → 断言脚本实体未销毁/未被
  异常禁用 → 对话框复活，帧下限 3000；批② T4 加**数值表**断言 tables=YES；T5 加
  **三档存档**断言——种子 meta.sav（vs.best 载入回显）+ 旧 game.sav（惰性迁移
  链）→ Stop 后 slot_0/meta 落盘 + 迁移内容回读 + 空档 settings 不落文件）/
  `--final`（终验链）经 `tools/editor-regression.sh` 一键 **26 步**（M5 批⓪ 14 步
  → M6c 17 → M7a 批④ 18（game-smoke）→ 批⑤ 19（pkg-smoke：lemon-packager 出包 +
  自检 + 包体零参 smoke + fps≥60 数值判）→ 批⑧ 20（bench-survivor 性能基线门禁
  fps≥76.5 + grep_step 退出码双判 + smoke-drag 两次取优，§9）→ M7c 批⑥b 21
  （scene-smoke：lemon-game `--smoke-scene` 换场编排单跳七面断言；同批 anim-chain
  升级 retry_step——sheet 全选帧锚定注入偶发抖动两次取优，§9 口径）→ 批⑫ 22
  （smoke-anim en 态宽度锚步）→ M8 批② 23（smoke-light：三段式开灯帧 + 关灯帧
  与基线逐位同 + SceneView 灯 gizmo + 三档 lightRT 尺寸断言，02 §8/ADR-019）→
  M8 批③ 24（light-smoke：lemon-game `--smoke-light` 游戏壳三段式 + 蒙版光斑/
  blob 椭圆暗斑 lightRT 断言 + 三档尺寸 + QualityManager 游戏壳 + fps≥60 门禁
  ——"干净包开灯场景跑满 60fps 零 C++"出口判据，02 §8/ADR-019）→ M8 批④
  25/26（smoke-fx 编辑器后处理链：bloom 分离差分/tone 全帧差/冲击波位移+寿终 +
  chainPasses==5 + 关链帧逐位同；fx-smoke 游戏壳同款——合成终点"→FX 链→交换链"
  重构的两壳接线，02 §4 FX Pass））；
   **未脚本化**的纯观感路径
   （Inspector 控件手感、面板排版）仍靠 [Editor-Manual-Test-Guide.md](./Editor-Manual-Test-Guide.md) 真人清单。
- **Scene 工具胶囊冒烟（2026-11-25，并入 `--smoke-ui` 作 L 段；步数不变）**：变换工具六键
  自全局工具栏迁入 Scene 画布右上角悬浮胶囊（[05 §6](05-Editor.md)）的机器证。该步帧
  预算 160 → 168（A–K 段帧号锚定不动，总裁决 f154 → f160，余量 7 帧）。三面：
  ① 点胶囊内「旋转」按钮 → Tool 换挡（按钮真在胶囊里且可点）；② 壳几何（整体在
  画布内、贴右上角、落画布右半）；③ 不穿透——悬停滚轮缩放靶不变 / 内衬按下抬起
  不拾取不清选。裁决行尾部 `pill=click/geom/guard`。
  - **断言要有牙的两个坑**（首版实跑抓到）：`SceneViewPanel::dbgPress_` 只在"真拾取
    到实体"时自增——空白处穿透走"抬起时清选"另一条路不经过该计数 → 胶囊下放诱饵
    实体（Gate 挪到内衬点正下方）+ 预选 Player 作对照，两条路径都吃住；smoke-ui H 段
    的结构 Undo 是整场景重载，其后用实体必须按标签现找句柄（旧句柄已死 → 预选落空
    的确定性假红）。
  - **注入时序坑**：ImGui 输入队列节流——同帧"位置变 + 按键变"时按键推迟一帧处理。
    换位帧与按键帧必须分开（首版"换位并按下"占一帧 → 点击在裁决帧之后才完成 =
    `pill=0` 假红）；且逐帧都要重注位置，否则鼠标跳回真实光标处。
  - 撤闸自证：去 `hovered` 的胶囊扣除 + 胶囊 `NoInputs` → 四轮确定性 `pill=0/1/0`
    rc=1；正确实现四轮 `1/1/1` rc=0。只去显式扣除（胶囊仍是子窗口；该轮按下子断言
    尚空转）滚轮子断言仍成立 = ImGui 叠放悬停裁决是第二层。
- M2：bench-sim 早期怪群聚拢阶段存在 max ~145ms 单步尖峰（avg 判据不受影响；哈希重建
  并行化是已预留路径，触发 M5 压测 B 再做）；投射物穿透去重用全量 iFrames 策略（M5 细化）；
  Patrol 端点暂停未实现（M5 随 clip 资产补）；~~Animator 帧映射待 clip 资产表（M5）~~ 已落（批③，03 §8.1）。
  Director/Navigation/CSharpBatch 三系统为占位空跑（M5/M6/M3 激活）。
- M3：ALC 卸载 pin（runtime 限制，M4 走整域重建，ADR-010）；30k+ 首帧 max 尖峰
  ~45–47ms（块缓冲 reserve 一次性 malloc，avg 判据不受影响；惰性分帧预留是可选优化）；
  脚本调试 lldb 原生 attach 被本机 macOS 策略拒绝（托管附加不受影响，§6.9）；
  金档跨 .NET 版本不保证（D3，随引擎分发收紧 rollForward 后消除）。

## 9. CI 门禁（排期：M7 开工前 Gate C 前置；2026-09-24 登记）

> 登记背景：08 §3/风险 #2/#7 三处把 CI 当既有前提引用，但 CI 从未建设（无 workflow，
> 本册此前零提及）——[全栈审查](../Reports/2026-09-24-code-review-546a755.md) F-13
> 的根源。本节是 CI 的**口径与门禁定义**；落地时 workflow 与 runner 细节随 Plans 条目。
>
> **2026-10-04 用户拍板：自动触发暂停**（workflow 已注释 push/PR 段，仅留
> workflow_dispatch 手动档）——待编辑器可独立打包下载后恢复自动化（随 M7a
> 批⑧/M7b 出包线）；本节口径为恢复后的目标态。
>
> **2026-10-06 批⑧ 落账：每日回归 + 性能基线门禁工具就绪**（形态 D8-1 初版 =
> 本机 launchd + GitHub win scheduled）——**2026-10-07 用户改拍板 = 手动档**：
> launchd 已卸载（模板留档 `Tools/com.lemon.ci-daily.plist` 含恢复配方）、
> workflow schedule 已撤（dispatch-only）。现行口径：**门禁手动一键** =
> `Tools/ci-daily.sh`（增量构建 → `editor-regression.sh full` **26 步**（M7c 批⑥b
> 起 +scene-smoke 换场编排单跳；批⑫ +smoke-anim en 态锚步；M8 批② +smoke-light
> 光贴图三段式/关灯逐位同/gizmo/三档 lightRT——02 §8/ADR-019；M8 批③
> +light-smoke 游戏壳三段式（蒙版光斑/blob 暗斑/三档/fps≥60）；M8 批④
> +smoke-fx/fx-smoke 两壳后处理链（bloom/色调/冲击波 + 关链逐位同，02 §4
> FX Pass 落地注）；末步
> = bench-survivor 门禁 fps≥76.5 = 基线 85×0.9，§10">10% 回退标红"机器化；
> 45fps 硬线在 `BenchVerdict` 退出码内）→ 追加 **bench-lights**（M8 批②：64 灯
> 编辑态三段式单因子基准，软门禁 55fps；数字入本报告，硬验收归批⑥ 压测 A）→
> 报告 `build/ci-reports/`）+ GitHub
> win job 手动 dispatch（逻辑面门禁；macOS runner 10× 计费不跑 GPU 面——性能
> 门禁只在固定硬件数字可比）。恢复定时 = 还原 workflow schedule 段 + 重装
> LaunchAgent（两处配方在批⑧ 批文件 §B）。

- **Runner**：GitHub Actions macOS runner 先行（GPU 不可用——逻辑面门禁）；Windows
  runner 随 M7 移植加入（Vulkan 冒烟跑 llvmpipe/lavapipe 软件光栅档）。
- **每 push / 每 PR**：`cmake --preset mac` 构建 + `ctest` 三项（engine-tests /
  imgui-isolation / script-tests，dotnet 可用为准）——全绿才可合入。
- **每日（scheduled）**：`tools/editor-regression.sh full`（GPU 在 macOS
  self-hosted；无 GPU 则跳过并在报告标注）+ `bench-mow`/`bench-sim` 数字入库，
  **性能回退 >10% 标红**（08 §3 口径）+ `rhi-smoke --validate`（软光栅或
  self-hosted GPU）零 VUID。
- **flake 治理**：smoke-ui 等已知飘忽项按 §8 口径"重跑至全绿"放行，但**同一项
  连续 20 次出现飘忽即转硬阻断**（修测试基建后方可放行——Gate C"连续 20 次
  无 flake"的门禁方向）。**批⑧ 机器化（2026-10-06）**：smoke-drag（注入抖动
  三跑三态，§8/Plans 登记项）= `retry_step` 两次取优（一次红自动重跑，绿 =
  PASS 标 `retry 1`；两次红 = FAIL）——"重跑至全绿"从口头先例转脚本语义；
  连续飘忽观察面 = `build/ci-reports/` 日报里数 `retry 1` 频次（≥20 连续转硬
  阻断待达阈值时处置）。**M15 批⑤ 重锚（2026-11-30）**：shell 尺寸变化（视口
  高度 −10px）会让 smoke-drag 的 90° 旋转断言受 2× 屏「1 注入点 ≈ 1.47 世界
  单位」量化影响——弧心改与 Run 同源（`WorldBoundsOf` 中心）、容差 0.06→**0.10
  rad**（仍抓符号 / 比例级错误）；后续再改 shell 高度先复核此断言。另实证：**回归须前台会话跑**——后台/非 GUI 会话注入
  链（合成点击/拖拽）会话上下文缺失 = smoke-anim flow/pick 位确定性假红
  （批⑧ 首跑实抓；launchd LaunchAgent 属用户 Aqua 会话不受影响）。
- **门禁分流（既有测试基建缺陷，随 CI 落地一并修）**：① ~~`editor-regression.sh`
  的 `grep_step` 增查子进程退出码~~ ✅ 批⑧（输出匹配 AND rc=0 双判）——首跑即
  实抓真果：smoke-template 退出码自 M5 批④ 起恒 1（overlay sel-trio/viewport
  可见性断言不适用于"回主菜单"合理末态），被旧 grep 假绿掩盖一年批次；两处
  按语义适配（无选中跳过 sel-trio / MainMenu 末态豁免 visible）+ 双向验证
  （基础 smoke enforced 路径 169/42/83 像素照常断言）；② ~~`anim-smoke
  --frames 120` 采样数矛盾~~ ✅ 批⑧（采样间隔 60→30 帧：120 帧 4 采样 ≥
  Distinct>=3 判据下限，语义不变）；③ ~~`bench-sim` 录制模式 avg>8ms 混入
  退出码~~ ✅ 批⑧（`--no-gate` 纯诊断档；默认门禁与回放 hash 门禁不动）。

- **分级门禁（2026-11-28 落地；AGENTS.md「分级脚本 L0/L1 待建」兑现）**：
  `tools/gate.sh l0|l1|l2`——l0 = 增量构建 + `editor-regression.sh quick`（首测 33.6s）；
  l1 = l0 的步 + 按改动面（`git diff <base>` + 未跟踪）选出的回归步 + 金回放（改到
  确定性核心才带；档表单源 `tools/replay-golden.sh`）；l2 = `ci-daily.sh` 全量，批收口
  必过。回归脚本新增 `--only <步 id>`（`--list` 查 id；夹具随消费步自动建；未知 id 即红）
  与每步耗时台账 `build/ci-reports/regress-timing.tsv`——首测 full 48 步 **6m39s**
  （smoke-td 1m54s + template-chain 1m08s 占 46%）、金回放三档 **293s**。M15 批⑬
  （2026-11-30）en 回归步 +2（`smoke-ui en` / `package-panel en`）→ full **50 步**
  （[批⑬](../Plans/M15/2026-11-30-b13-closeout.md)）；M15 批⑭（2026-12-01）新增
  `prefs smoke`（设置档经 `LEMON_EDITOR_SETTINGS_PATH` 注入临时文件）→ full **51 步**
  （[批⑭](../Plans/M15/2026-12-01-b14-font-settings.md)）。L1 是「少跑无关
  步」不是「降低判据」：选中步与 full 同源，未入表路径一律升级 full，映射表与 `--list`
  失配即红；回归红先 `--only` 隔离复跑。实测与映射表见
  [DevLog](../DevLog/2026-11-28-tiered-gate.md)。

- **包完整性校验预算门（M7b 批② 2026-11-16 落地；ADR-022 D5）**：包形态启动全量
  校验（`manifest.pkg.json` files[] 逐件 FNV1a64 对账，`VerifyPkgIntegrity`）耗时进
  `包完整性校验过：N 件 X MiB Y ms` 日志行（读数位即测量位）。**svr-test 实包实测
  423–436ms**（530 件 / 273MiB，三跑冷热同读数——FNV-1a 字节链吞吐 ~640MB/s 为
  bound，非 IO）。**观察门 = 500ms（≈1.6ms/MiB）**：超门 = 降采样/提速策略再议
  （批⓪ §2.2 原文——不做静默跳过）；不设硬回归步（机器吞吐噪声面，硬门禁必 flake）。
  小包（回归 fixture 数 MiB 级）毫秒级零感（pkg-smoke fps≥60 门禁内含实证）。

- **M10 批② 绑定门禁（2026-11-23 落账；ADR-023 D10）**：回归 full **42→43**（+uibind
  步：`--smoke-uibind` 内存夹具 → C++ 直驱 ApplyOps → DOM 探针——建表目标数/施加/
  未命中恰 3/#H3 摘除后 re-bind 响亮/克隆 inert/热重载重建/装载卸载事件，31 断言）；
  script-tests TestUiBind 九相位（模型级逐 key 去重同值零 op / park 真证 = 变值被压 /
  resume·Reloaded 全量重推 / Unbind / 重绑，+18 checks）。**T2 建表预算实测**：500
  元素级同构两文档（带/不带绑定声明）装载计时 Δ = **0.284ms < 1ms 判据**（上界口径
  ——属性解析增量在 Δ 内；读数位 = `[t2]` stdout 行）；表内存算术面 = 500 键 ×（键串
  + 单目标）≈ 数十 KB < 64KiB 硬闸。**vtable 63 零新增实证**（NativeApi/导出族零触碰
  ——绑定走 M2 op arena 尾加 + C# 内部注册表）；金回放三档零重录（m7b-p1-sim-st/mt +
  m8b1-script mismatches=0，UI 不入 StateHash 不变量续用）。
>
> **2026-11-27 M7b 批⑥ D6-3 追认（随批⑨ 收官）**：包字节复现以**内容级**为准（解压后逐件
> 字节一致；目录包 / `.app` / NSIS 安装器实测字节级全同——NSIS"头含编译时间戳"预设被
> 实测**推翻**）；zip 容器 mtime **判不做归一**（无消费方，分发渠道按内容校验）。复现
> **非门禁项**——口径登记不进回归链；实测报告 = [Reports/2026-11-26 §4](../Reports/2026-11-26-m7b-b6-eval-registrations.md)。

## 10. 更新约定

- 新测试跑完：在 `docs/DevLog/` 新增条目 `YYYY-MM-DD-<slug>.md`；方法若可复用，写入本册对应节。
- 新里程碑：验收判据在 08；本册 §7 换新表，§2 程序表补新 bench（M2 将加 bench-sim）。
- 性能回退 >10%（对 DevLog 上一基线）视为阻断，先定位再合入。
