# 2026-11-03 · M8.5 评审批⑩ —— 音频 + 系统调度与入口 10 条收口

批文件：[2026-11-03-b10-audio-systems-entry.md](../Plans/M8.5/2026-11-03-b10-audio-systems-entry.md)；
输入 = [全面评审报告](../Reports/2026-11-03-m85-code-review.md) 批⑩ 条目（中 #7·17·18 / 低 #56–62）。

## 修复明细

| 条 | 修法 | 证据 |
|---|---|---|
| #18 中 | FadeVoice 慢速路径对 paused 声部短路：`to<=0 && stopWhenDone` → 直接 `v.done=true`（声部本不可闻 = 淡出完成的语义等价）——修前包络因 MixVoices/AdvanceLocked 双双跳过 paused 永不推进：槽位/流式 FILE*+256KiB 环不回收、解暂停把 0.5s 淡出尾巴真实放出（「进暂停菜单停音乐」主路径） | TestAudioLifecycle 增三钉：FadeVoice 受理 + VoiceAlive 立即 false + 解暂停（MixOffline+Advance+Mix）零复活零残留 |
| #17 中 | ComputeSpatial 入口 NaN 闸（`!(d>=0)`/`!(maxDist>=0)` → gain=0/pan=0，SanitizeFx 惯用法）+ PlayLocked 二道闸（NaN volume→0、NaN pan→0；std::clamp 对 NaN 透传，PanGains cos/sin 与母站限幅会把 NaN 放大成整块输出） | TestAudioSpatialMath 增四钉（NaN src.x/src.y/maxDist 静默、NaN refDist 经 ref 钳 0 路径仍有限）+ Lifecycle 增 NaN 起播输出有限钉 |
| #7 中 | XP 升级 while 加单 tick 结算级数封顶 64：「ceil 收敛」只在 k>1 成立，k=1（线性升级 = 正当设计）时循环次数 = xp/xpToNext（1e9 档更因 float ULP 完全不进展 = 真·无限循环 + 每轮一条 LevelUp）；封顶后剩余 xp 下 tick 续结 | TestVerifyStatEffectsAndXp 增三钉：k=1 xp=1e6 恰 64 级/64 事件、余量 999936 精确保留、次 tick 再 64 级 |
| #56 低 | RegisterClip(ClipData&) 头注契约补「调用方保证 pcm ≥ frameCount*channels 样本」（排期拍板：注释；vector 重载有 size 对账，公开面小） | 注释与 vector 重载强校验的区分显式化 |
| #57 低 | LoadBakedClip 分配前先验文件实长（fseek END + ftell，Windows _fseeki64/_ftelli64 对齐 SeekBakedFrame）：32B 假头 payloadBytes=1GiB 原可迫使 1GiB resize+memset 后才 fread 失败 | 代码路径（kMaxBakedPayloadBytes 只钳声称值不查实长的缺口封闭） |
| #58 低 | 删 StreamFeed::underruns 死原子（只写不读、实时线程每混音块一次 RMW 纯开销；观测面唯 streamUnderruns_ 聚合量），留指路注释 | 全仓 grep 仅声明+写入两处（报告核实）；StreamUnderrunFrames 断言面不变 |
| #59 低 | UnregisterClip 花括号独立成行（.clang-format 形态） | 同文件 20+ 函数同款 |
| #60 低 | PingPong 帧事件改按**位置区间**判定：prevPos（wrap 还原 +totalPP 后重算）→ curPos 的 walked 集（≤period 步），帧 g 命中 ⇔ g 或反射像 period-g ∈ walked；**判定门同步扩**（帧折叠同值但位置推进时也进事件段——原 `prev!=cur` 门把同帧跨折返整段吞掉）。折返帧与跨折返中间帧由此纳入；常规速度（delta<1 位置/tick）与旧判据逐位同 | TestAnimEventFrameZeroAndSkip 增 ⑥⑦：⑥ pos3→pos5（prev==cur==f3）折返帧 4 首发 + 帧 3 重经过重发（修前零发射）；⑦ speed2 pos3→pos6 帧 4/3/2 齐发（修前只发 2）；既有 ①–⑤ 全绿（⑤ 折返端点不误重发逐位保持） |
| #61 低 | GameEntry 头注装配序列与代码实况对齐：ScriptHost 移到 Device/Swapchain 之后、程序化页/资产链之前（原头注列在 UiSubsystem 后 = 反序；「设备须先于 ScriptHost」本机坑引注保留在正确位置） | 照注释改代码会破坏顺序纪律的「按文档反踩坑」面消除 |
| #62 低 | usage() 与文件头 CLI 块补 `[--screenshot <png>]`（须配 --frames N；实现 2026-10-12 已有） | 文档与实现一致 |

## 门禁

构建 ✅ / ctest 4/4 ✅（engine-tests **35,242**，批⑨ 基线 35,226 +16 钉板）/
audio-chain ✅ / game-smoke ✅（模板夹具 fps=373.7 => OK）/**金回放三档零重录**
✅（sim-st PASS mismatches=0 / sim-mt PASS mismatches=0 / script PASS）——
#7 封顶与 #60 位置区间的「常规量级零漂移」预判由金档实跑兑现。

## 遗留与边界

- #60 prevPos 为 (time−delta)·fps 浮点重算而非记录值，极端非整 fps/巨 time
  下边界格可差 1（旧判据 curFrame 精确）——属帧映射既有浮点语义域，批文件 §5。
- 金回放读数（avg 5.943ms sim-st）与历史同量级，无性能回退迹象。
