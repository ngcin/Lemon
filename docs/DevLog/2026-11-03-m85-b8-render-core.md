# 2026-11-03 · M8.5 评审批⑧ —— 渲染核心与管线 10 条收口

批文件：[2026-11-03-b8-render-core.md](../Plans/M8.5/2026-11-03-b8-render-core.md)；
输入 = [全面评审报告](../Reports/2026-11-03-m85-code-review.md) 批⑧ 条目（中 #9·10·11·12·13 / 低 #42–46）。

## 修复明细

| 条 | 修法 | 证据 |
|---|---|---|
| #9 中 | GameFx 贴图血条分支补 `IsValidSprite` 守卫：空洞号（退役资产）回落白精灵染色，与 resolve 同口径 | 新钉板 TestGameFxBarSpriteGuard：空洞号 bg/fg 产包全落 white/0 号页，无 0xFFFFFFFF |
| #10 中 | Particles 槽匹配键去 spriteId、补 textureAtlas（= 批键字段全集，RenderableManager 同构）；桶序比较器补槽下标 tiebreak（hash 碰撞确定性保险） | 新钉板 TestParticlesSharedSlotOrder：A/B 交替发射 6 粒 → 单桶连续 + 桶内序 = 池序（修复前两「相等」槽次序非稳定 sort 漂移） |
| #11 中 | BitmapFont 增 `bakedTex_`；LoadBaked 同槽换页 = WaitIdle+DestroyTexture 真释放（原为只注销登记净漏一张/次）；顺带重排「先读档后拆旧页」——读档失败旧页继续可用 | 代码对齐 ViewportRenderer::ReleaseGpu 先例；编辑器 smoke 字体页装载路径实跑（无 headless 设备面，登记边界） |
| #12 中 | DebugFetchTextureCapture / DebugFetchCapture 各补 `vmaInvalidateAllocation`（WaitIdle 后、host 读前）——与写路径 vmaFlushAllocation 对称，非一致堆（Windows dGPU BAR）陈读防御；一致堆零成本 | 全仓 grep 原零命中；smoke 截屏/直渲路径实跑 |
| #13 中 | FunctionRef 构造 `requires … && std::is_lvalue_reference_v<F>`（临时可调用体编译期拒绝——「构造即悬垂」不可表达）+ `operator()` 空断言；**36 处**字面 lambda 调用点改具名局部（Systems.cpp ×13 / EcsTests ×19 / CoreTests ×2 / SpatialHash ×2） | 首跑编译器点名全部违规处逐一转换后全绿；报告「当前树内无触发者」结论不变（本条关可达性） |
| #42 低 | LoadPipelineCache：流打开失败/tellg≤0 跳过（原 tellg=-1 → resize(SIZE_MAX) → length_error → terminate，违 Engine 禁异常纪律）；删死条件 `!ec` | smoke-light 实跑：缓存档 81,193B 装载+落盘正常 |
| #43 低 | SavePipelineCache tmp 掺 pid（`.tmp.<pid>`，对齐 FileOps L30 口径——双开编辑器并发写防护）+ include Core/Process.h | 落盘后无残档（find 实查） |
| #44 低 | 删 RingQueue::HeadSpan/TailSpan（零调用方 + 自带「span 有效期 Push 触发 Grow 悬空」坑），留指路注释 | 全仓 grep 仅定义处 + 历史注释 |
| #45 低 | GameFx 先取 sprite 几何再建批键（键哈希与字段自洽；原 0 页建键后改写 textureAtlas 不重算 hash） | TestGameFxBarSpriteGuard：白/贴图两形态键 hash 与 MakeBatchKey(页,…) 逐位相等 |
| #46 低 | BitmapFont.h 槽段注释改「资产段 2..244 + 顶部保留段 245..251」 | 对齐 Atlas.h kAtlasSlotCeiling=245 实况 |

## 门禁

构建 ✅ / ctest 4/4 ✅（engine-tests **35,201**，基线 35,171 +30）/ game·light·fx
smoke ✅（fps 202.9 / 158.1 / 220.2）/ 编辑器 smoke-light ✅。金回放未触碰
（本批零模拟/事件语义改动——粒子桶序合槽不改变绘制输出：同键本就同批）。

## 遗留与边界

- #11 换页释放无 headless 钉板（需活设备）；LoadBaked 读档失败分支无既有测试面。
- #13 排期预估 8 处调用点，实际 36 处（报告漏数 OverlapCircle 族）——偏差已记批文件 §5。
- bench-survivor 门禁重锚（76.5）仍为用户拍板项，与本批无关（本批未触碰热路径：
  Nearest 查询/Extract 逐粒开销不变，GetSprite 查表 O(1)）。
