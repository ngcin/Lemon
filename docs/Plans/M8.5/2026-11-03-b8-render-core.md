# 批⑧ —— 渲染核心与管线（评审中 #9·10·11·12·13 / 低 #42·43·44·45·46）

Status: done ✅（2026-11-03 收口——门禁见 §4，全绿）

> 输入：[全面评审报告](../../Reports/2026-11-03-m85-code-review.md) §三 渲染底层/管线 5 条中危 +
> 5 条低危，[总排期](2026-11-03-m85-review-remediation-schedule.md) 批⑧。
> 主题：设备路径三处对称性补齐（回读 invalidate / 缓存档健壮性 / tmp 掺 pid）+
> 批键粒度契约（血条空洞号闸 / 粒子槽键与批键对齐 / 换页纹理真释放）+
> FunctionRef 生命周期收口（限左值，编译期拒临时）。

## 1. 文件级分解

| # | 条目 | 文件 | 动作 |
|---|---|---|---|
| T1 | 中#9+低#45 | `Engine/Renderer/GameFx.cpp` | 贴图血条分支补 `IsValidSprite` 守卫（空洞号回落白精灵，与 resolve 同口径）；先取 `si` 再建批键（键哈希与字段自洽，白路径显式 0 页） |
| T2 | 中#10 | `Engine/Renderer/Particles.cpp` | 槽匹配键去 spriteId、补 textureAtlas（与批键字段全集同粒度，RenderableManager 同构）；删 `KeySlot::spriteId`；桶序比较器补槽下标 tiebreak（hash 碰撞确定性保险） |
| T3 | 中#11+低#46 | `Engine/Renderer/BitmapFont.h/.cpp` | 增 `bakedTex_` 成员；LoadBaked 同槽换页 = 先读档后释放（WaitIdle+DestroyTexture 再建，读档失败不再拆旧页）；`ClearBaked()` 归零 bakedTex_ 并修正注释（页纹理由装配方 ReleaseGpu 释放——原注释承诺未实现）；槽段注释 2..254 → 2..244 + 保留段 245..251 |
| T4 | 中#12 | `Engine/Renderer/RHI.cpp` | DebugFetchTextureCapture / DebugFetchCapture 各补 `vmaInvalidateAllocation`（WaitIdle 后、host 读前，与写路径 flush 对称——非一致堆陈读防御） |
| T5 | 中#13 | `Engine/Core/FunctionRef.h` + 调用点 | 构造 `requires ... && std::is_lvalue_reference_v<F>`（临时可调用体编译期拒绝，构造即 UAF 不可表达）；`operator()` 补空断言；**全部字面 lambda 调用点改具名局部**（Systems.cpp ParallelFor ×7、SpatialHash.h ForEachNeighbor 包装 ×1、EcsTests Overlap 查询 ×~19——编译器逐个点名，漏不掉） |
| T6 | 低#42 | `Engine/Renderer/RHI.cpp` | LoadPipelineCache：打开失败/tellg≤0 跳过（拒 `resize(SIZE_MAX)` → length_error → terminate）；删死条件 `!ec` |
| T7 | 低#43 | `Engine/Renderer/RHI.cpp` | SavePipelineCache tmp 掺 pid（对齐 FileOps L30 口径；双编辑器同项目并发写防护）+ include Core/Process.h |
| T8 | 低#44 | `Engine/Core/RingQueue.h` | 删 HeadSpan/TailSpan（零调用方 + 自带「回调内 Push 触发 Grow 悬空」坑） |
| T9 | 防回归 | `tests/engine/RendererTests.cpp` | 新 TestGameFxBarSpriteGuard（空洞号回落白精灵 + 键自洽断言）+ TestParticlesSharedSlotOrder（同键共槽、桶内池序钉板） |

## 2. 拍板与边界

- **#10 选「槽粒度对齐批键」**（排期既定，非比较器 tiebreak 单修）：spriteId → atlasIndex
  的函数依赖保槽唯一性；tiebreak 只作 hash 碰撞保险保留。**不改渲染输出语义**——
  同键粒子本就同批，合槽只消除「等价槽 + 非稳定 sort」的次序漂移面。
- **#11 ClearBaked 不做真释放**：唯一调用方 ProceduralAtlas::ReleaseGpu 已在调用前
  取回句柄 WaitIdle+DestroyTexture（换项目路径无漏）；漏的是**同槽换页**路径——
  本批在该路径补真释放，ClearBaked 改注释 + 归零句柄（防止二次销毁）。
  LoadBaked 顺带重排「先读档后拆旧页」：读档失败旧页继续可用（原实现先注销后读，
  失败 = 字体凭空消失）。
- **#13 调用点波及超排期预估**：排期按报告记 ParallelFor 8 处；实查字面 lambda
  调用点 = Systems.cpp ×7 + SpatialHash.h ×1 + EcsTests ×~19（报告只点名前两类，
  Overlap 查询同样走 FunctionRef 参数）。全部机械改具名局部，编译器逐一验证，
  无静默漏改面。**报告「当前树内无触发者」结论不变**（字面 lambda 直传的临时
  存活期覆盖整个调用表达式，本就安全——本条是关掉「构造即悬垂」的可达性）。
- **#12 macOS/MoltenVK 上 host-visible 恒一致**（实测不可见差异）——一致性堆上
  `vmaInvalidateAllocation` 内部直通零成本，Windows dGPU 非一致 BAR 才生效；
  与 L2 写路径 flush 同前提对称。

## 3. 防回归检查

| 检查 | 覆盖 |
|---|---|
| TestGameFxBarSpriteGuard（新） | #9：BarEx 空洞号 bg/fg → 产包全落白精灵路径（spriteId==white、键页=0、无 0xFFFFFFFF）；#45：白/贴图两形态键 hash 与 MakeBatchKey(页,…) 逐位相等 |
| TestParticlesSharedSlotOrder（新） | #10：同图集两子纹理交替发射 6 粒 → 单桶连续（switches==0）+ 桶内序 = 池序（spriteId 交错 + sortKey 低 24 位 = 池下标） |
| TestParticles / TestParticlesKeyOverflow（既有） | #10 不动键表上限语义：33 组合溢出软丢弃原样绿 |
| TestBatchKey / TestBitmapFont*（既有） | 键构造与字体寻址面回归 |
| fx·rhi·game·light smokes | 设备路径（回读 invalidate / 缓存档 / 换页释放）实际跑 |

## 4. 门禁（2026-11-03 实跑）

- 构建：`cmake --build --preset mac` ✅（零告警拦截；FunctionRef 限左值首跑由
  编译器点名全部违规调用点，逐一转换后绿）
- ctest：4/4 ✅——engine-tests **35,201 checks OK**（基线 35,171 +30：两个新
  钉板）、script-tests / imgui-isolation / pkg-pe-selftest 全绿
- smokes：game-smoke ✅（fps=202.9，RESULT => OK）/ light-smoke ✅（fps=158.1
  三档全过）/ fx-smoke ✅（fps=220.2，关链逐位同）/ 编辑器 smoke-light ✅
  （PASS；管线缓存 81,193B 装载+落盘走新 #42/#43 路径，无 `.tmp.<pid>` 残档）
- 净改动：引擎 6 文件 + 测试 3 文件 + 本批文档；行为面变化两处（均收紧非破坏）：
  ① 贴图血条空洞号回落白精灵（原为越界读）；② LoadBaked 读档失败不再拆旧页
  （原为先注销后读、失败 = 字体消失）

## 5. 偏差记账

- **#13 调用点 36 处（排期记 8 处）**：报告只点名 ParallelFor 字面 lambda；实查
  OverlapCircle/OverlapBox（Systems.cpp ×6、EcsTests ×19）、SpatialHash
  PointQuery ×1、ForEachNeighbor 包装 ×1、CoreTests ParallelFor ×2 同样走
  FunctionRef 参数。全部机械转换（具名局部 + 调用行尾接收），编译器完备验证。
- **#11 无 headless 钉板**：换页释放需活设备（WaitIdle+DestroyTexture），单测
  无设备面；以代码对齐 ViewportRenderer::ReleaseGpu 既有先例 + 编辑器 smoke
  （字体页装载路径实跑）作证。读档失败不拆旧页的行为变化无既有测试覆盖面
  （LoadBaked 失败分支），登记为已知边界。
