# 批⑩ —— 音频 + 系统调度与入口（评审中 #7·17·18 / 低 #56–62）

Status: done ✅（2026-11-03 收口——门禁见 §4 全绿，金回放三档零重录；
[DevLog](../../DevLog/2026-11-03-m85-b10-audio-systems-entry.md)）

> 输入：[全面评审报告](../../Reports/2026-11-03-m85-code-review.md) §三 音频/系统
> 调度 3 条中危 + 7 条低危，[总排期](2026-11-03-m85-review-remediation-schedule.md) 批⑩。
> 主题：暂停态声部生命周期（FadeVoice 感知 paused——「进暂停菜单停音乐」路径）+
> NaN 双闸（空间化入口 + PlayLocked 收口）+ XP 升级循环单 tick 级数封顶 +
> PingPong 帧事件折返区间补发 + 音频四条卫生 + GameEntry 文档对齐。

## 1. 文件级分解

| # | 条目 | 文件 | 动作 |
|---|---|---|---|
| T1 | 中#18 | `Engine/Audio/AudioEngine.cpp` | FadeVoice 慢速路径入口对 paused 声部短路：`to<=0 && stopWhenDone` 时直接 `v.done=true`（声部本不可闻 = 语义等价于淡出完成；立即释放槽位/流式句柄，解暂停不再放出残留淡出尾巴） |
| T2 | 中#17 | `Engine/Audio/Spatial2D.h` + `AudioEngine.cpp` | ComputeSpatial 入口 NaN 闸（`!(d>=0)`/`!(maxDist>=0)` → gain=0/pan=0，SanitizeFx 惯用法；maxDist NaN 的 `1-(d-ref)/(NaN-ref)` 透传面一并关）；PlayLocked 收口二道闸：NaN volume→0、NaN pan→0（clamp 对 NaN 透传） |
| T3 | 中#7 | `Engine/Systems/Systems.cpp` | XP 升级 while 加单 tick 结算级数封顶（kMaxLevelsPerTick=64）：k≤1（线性升级 = 正当设计）或 xp≫阈值时 ceil 收敛假设不成立（1e9 轮 + 1e9 条 LevelUp 事件）；封顶后剩余 xp 留下 tick 续结 |
| T4 | 低#56 | `Engine/Audio/AudioEngine.h` | RegisterClip(ClipData&) 契约注释补「调用方保证 pcm ≥ frameCount*channels 样本」（排期拍板：注释，公开面小——现网唯一调用方 = AudioTests，尺寸正确） |
| T5 | 低#57 | `Engine/Audio/BakedClip.cpp` | LoadBakedClip 分配前用 FILE* 量文件长度：`sz < 32 + payloadBytes` 红字拒绝（32B 假头撑满 frameCount/payloadBytes=1GiB 可迫使 1GiB resize+memset 后才失败；_fseeki64/_ftelli64 口径对齐 SeekBakedFrame） |
| T6 | 低#58 | `Engine/Audio/AudioEngine.cpp` | 删 StreamFeed::underruns 死原子（只写不读，观测面唯 streamUnderruns_ 聚合量；实时线程每块一次 RMW 纯开销） |
| T7 | 低#59 | `Engine/Audio/AudioEngine.cpp` | UnregisterClip 花括号换行（.clang-format 形态，同文件 20+ 函数同款） |
| T8 | 低#60 | `Engine/Systems/Systems.cpp` | PingPong 帧事件折返分支改按**位置区间**判定：由本 tick 位置推进量（speed·dt·fps）反推 prevPos，walked = (prevPos, curPos]（mod period，≤period 步），帧 f 命中 ⇔ f 或其反射像 period-f 落在 walked 内——折返帧（n-1）与跨折返中间帧纳入（loop 回绕分支同款并集思路）；帧映射处 hoist period/pos 供事件段复用 |
| T9 | 低#61 | `Engine/Entry/GameEntry.cpp` | 文件头装配序列改与代码实况一致：ScriptHost 移到 Device/Swapchain 之后、程序化页之前（本机坑引注保留——「设备须先于 ScriptHost」按文档改代码反而踩坑的风险消除） |
| T10 | 低#62 | `Engine/Entry/GameEntry.cpp` | usage() 串与文件头 CLI 块补 `[--screenshot <png>]`（注明须配 --frames N；实现 484-485 已有，文档缺） |
| T11 | 防回归 | `tests/engine/AudioTests.cpp` | ① 暂停期 StopBgm 路径：SetPaused(true) → FadeVoice(id,0,0.5,true) 返回 true 且 VoiceAlive 立即 false（槽位回收；修前 done 永不可达）+ 解暂停后无声部复活 ② ComputeSpatial NaN src/maxDist → 0/0 ③ Play NaN volume/pan → MixOffline 输出有限非 NaN |
| T12 | 防回归 | `tests/engine/GameplayTests.cpp` | ① XP：k=1、xp=1e9、xpToNext=1 → Step tick 内返回（修前 1e9 轮挂死）+ level 恰 +64 + LevelUp 事件恰 64 条 + 剩余 xp 保留下 tick 续结 ② PingPong 折返：n=5（period 8）pos3→pos5（prev==cur==f3，修前整段跳过）→ 折返帧 4 打点发出 + 帧 3 二次经过重发；pos3→pos6 → 帧 4/3/2 齐发（修前只发 2） |

## 2. 拍板与边界

- **#7 选「单 tick 封顶 + 下 tick 续结」而非直算公式**：k>1 时 xpToNext 每级
  几何增长，直算闭式无谓复杂；封顶 64 级/tick 对任何玩法（VS 类爆发升级
  一 tick 至多数级）都是宽裕上界，保证「tick 内返回 + 事件量有界」，语义
  （剩余 xp 续结）与金回放面（常规 xp 量级永不触顶）零漂移。**不选
  SetXpCurveK 钳位**：k=1 线性升级是报告明说的正当设计选择。
- **#18 只短路「淡出到 0 且终结」**（to<=0 && stopWhenDone）：paused 声部本
  不可闻，直接终结 = 淡出完成的语义等价；其余 fade 形态（如暂停中调音量到
  非零）维持原语义（包络挂起待恢复推进——那是设计而非缺陷）。
- **#60 位置区间而非帧区间**：帧 f 在 PingPong 有两个原像（f 与 period-f），
  帧区间 min..max 天生表达不了「同帧两次经过」与跨折返中间帧；位置域是
  单调推进量、walked 集合有精确闭式。事件**文件序**遍历不变（事件序契约），
  只换 hit 判据。既有用例 ⑤（折返端点不误重发）在新判据下逐位保持。
- **#56 选注释不补 pcmSamples 域**（排期既定倾向）：ClipData 是批⓪ 起的稳定
  公开面，为一台告警机（现网零触发）扩域收益为负。
- **金回放口径**：#7 封顶远超金档 xp 量级、#17 双闸只影响 NaN 输入（金档无）、
  #18 只影响 paused+stopAtFadeEnd 组合（金档 smokes 不进暂停菜单）、#60 折返
  区间在常规速度（delta<1 帧/tick）下与旧判据逐位同——**四条理论零重录**，
  门禁实跑三档验证。

## 3. 防回归检查

| 检查 | 覆盖 |
|---|---|
| TestAudioLifecycle 增项（#18） | paused 循环声部 + FadeVoice(0, 0.5s, stop) → 返回 true + VoiceAlive 立即 false；解暂停（SetPaused(false) + MixOffline）后声部不复活不残留淡出尾巴 |
| 新 TestAudioSpatialNanGate（#17） | ComputeSpatial{NaN src, 正常 listener} 与 {正常 src, NaN maxDist} → gain=0/pan=0；正常输入衰减/声像照常 |
| TestAudioLifecycle 增项（#17） | Play{.volume=NaN, .pan=NaN} → 声部存活、MixOffline 输出有限（该声部贡献 0） |
| TestVerifyStatEffectsAndXp 增项（#7） | k=1 + xp=1e9 + xpToNext=1：首 Step 返回（timeout 护栏内）+ level==65（+64）+ LevelUp 恰 64 + 剩余 xp≈1e9-64；次 Step 再 +64 |
| TestAnimEventFrameZeroAndSkip 增项（#60） | ⑥ n=5 fps1 dt=1s（pos 每步 +1）：pos2→pos4（f2→f2 同帧跨折返帧 3）→ 帧 3 打点发 + 帧 2 重发；⑦ speed=2 pos2→pos6（f2→f2 双折返）→ 帧 3/2 齐发 |
| 既有 TestVerifyAnimatorPingPong / 帧事件 ①–⑤ | 帧映射与常规速度事件面零漂移（⑤ 折返端点不误重发在新判据下保持） |
| audio-chain·game smokes + 金回放三档 | #7/#60 触碰帧事件语义 → 金回放零重录是硬门禁 |

## 4. 门禁（2026-11-03 实跑）

- 构建：`cmake --build --preset mac` ✅（零编译告警；仅既有 ld 重复库 note）
- ctest：4/4 ✅——engine-tests **35,242 checks OK**（批⑨ 基线 35,226 +16：
  #18×3 / #17×6 / #7×3 / #60×4）、script-tests / imgui-isolation / pkg-pe-selftest 全绿
- smokes：audio-chain ✅（`--smoke-audio`：entries=1 baked=1 preview=1/1
  voices=1/0 => OK）/ game-smoke ✅（模板夹具 `--frames 900 --smoke`：
  fps=373.7 alive=31 hud=1 cards=1 => OK）
- **金回放三档零重录** ✅：sim-st（replay=PASS mismatches=0，avg 5.943ms）/
  sim-mt（PASS mismatches=0）/ script（PASS）——#7 封顶远超金档 xp 量级、
  #60 位置区间在常规速度（delta<1 位置/tick）与旧判据逐位同，理论预判兑现
- 首跑红一次：帧事件 ⑤ 号既有用例暴露「an.time 已被 fmod 回绕」语义盲区
  （prevTime 负值 → 钳 0 → 区间空），补 wrap 还原（+totalPP）后全绿——
  见 §5 第二条

## 5. 偏差记账

- **#7 选「封顶 64 级/tick + 下 tick 续结」而非排期括号里的「由 xp 与增长量
  直算」**：直算闭式（k>1 几何级数求和取整 + k=1 线性除法）无谓复杂，封顶
  同样保证「tick 内返回 + 事件量有界」且金回放零漂移（常规量级永不触顶）；
  xp=1e9 档另有 float ULP 减不动（xp -= 1 无进展）的次生现象——封顶同样
  覆盖（用例选 1e6 保数值可断言，1e9 现象记注释）。
- **#60 prevPos 的取得方式**：an.time 在回绕 tick 已被 fmod 回 [0,totalPP)，
  `time - speed·dt` 为负——须 +totalPP 还原到 wrap 前域（单次回绕常态；
  多重回绕由「speed·dt·fps ≥ period = 全帧覆盖」条件接管）。首跑漏此还原
  被既有用例 ⑤ 抓红（位置区间空 → 帧 0 重发缺失）。**已知边界**：prevPos
  由 (time-delta)·fps 浮点重算而非记录值，极端非整 fps/巨 time 下边界格
  可差 1（旧判据用 curFrame 精确）——打点在恰好整数边界的重发/首发归属
  可能移动一帧，属事件序非确定性的既有浮点语义域（帧映射本身同为浮点）。
- **#17 的 refDist NaN 不入闸**：`ref = refDist > 0 ? refDist : 0` 对 NaN
  自然落 0（比较恒 false），无需显式闸——钉板断言 finite 中段衰减即可；
  maxDist NaN 经除法透传是真缺口，已入闸。
- **game-smoke 首跑误红**：用 `demo/svr-test` 当夹具（菜单 RML 无 btn-start）；
  换回归脚本同款模板夹具（cp Templates/vs-survivor + dotnet build）后绿——
  非本批改动所致，记录备考。
