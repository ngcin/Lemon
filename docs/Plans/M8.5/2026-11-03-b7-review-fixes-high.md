# 批⑦ —— M8.5 全面代码评审·高危修复批（6/6）

Status: done ✅（2026-11-03 机器面收口——门禁见 §4；中低危 97 条另批）

> 主题：[M8.5 全面代码评审报告](../../Reports/2026-11-03-m85-code-review.md)（103 条确认，
> 复核属实 100 + 部分属实 3）中的 6 条高危当日修复。用户拍板范围 = 先修高危一批收口。
> 编号沿用报告 §三 的 1–6 号（rhi-core-0 / systems-entry-0 / editor-inspector-0·1 /
> template-samples-0 / tests-engine-core-0）。

## 1. 修复明细

| # | 位置 | 修复 | 形态 |
|---|---|---|---|
| 高① | `Engine/Renderer/RHI.cpp` DestroyTexture | lossPending 入口早退：探明丢失未恢复期间整个纹理集随设备重建销毁，槽位兜底（DummyView→CreateTexture）会在已丢失设备上 VK_CHECK abort——与 ImmediateSubmit/UploadTextures 的 M3 早退口径对齐 | 入口 `if (m->lossPending) return;` + 注释 |
| 高② | `Engine/Systems/Systems.cpp` Grid::Nearest | 坏 range 防御（与 #19 坏坐标同款「坏数据只丢功能」口径）：非有限/非正 range 直接无目标返回（原实现环搜两终止条件恒假 → r 无限递增挂死整帧）；大有限 range 钳到网格 bbox 对角线（超 bbox 无候选可命中，语义等价且环路有界）。**对角线在 Build 期一次算好存 `Grid::diag`**——热路径只一次比较（首版把 sqrt 放进每查询路径，万级追击者 bench 实测拉低 ~5% fps，当日修正） | 入口守卫 + `diag` 成员（Systems.h）+ Build 期预算 |
| 高③ | `Editor/Panels/InspectorPanel.cpp` 脚本槽循环 | 点「×」删除脚本槽后收手：count 归零时 RemoveScriptSlot 整组件移除（EnTT swap-and-pop 池可能重排），原实现继续解引用旧 `sb/s` 画字段表 = UAF/画错实体；非末槽删除时 slots[i] 已前移，同样留待下帧。PopID 先平衡再 break（ImGui ID 栈不泄漏） | `slotRemoved` 旗标 + 带注释的 break |
| 高④ | `Editor/Panels/InspectorPanel.cpp` String 字段行 | 256B 定长栈缓冲（snprintf 截断 + 一改动即把截断值写回值袋 = 长字符串内容丢失，注释还写着「不封顶」）→ imgui_stdlib 的 `std::string` 直绑（文件已 include，同 `##new_script_name` 用法），值宽度真正不封顶 | `ImGui::InputText("##v", &v.str)` |
| 高⑤ | GameFlow.cs Start 热重载重跑（模板 + demo + 生成器三源） | 热重载原位重挂只续跑：`hotResumed` 实例标记（OnHotReloadIn 首行置位），Start 见标即早退——原实现重挂必重跑 Start（AttachEx 置 StartPending），无条件 `Time.Scale=0; St=Menu` 把 OnHotReloadIn 刚恢复的流程态打回主菜单并冻结世界。引擎侧音量 OnHotReloadIn 末尾已回设，早退路径无需补做。**改了 `Templates/vs-survivor/.../GameFlow.cs` + 同形修复其派生 `demo/svr-test/.../GameFlow.cs` + 生成器真源 `Editor/Templates/VsTemplateGen.cpp` raw string**（WIP 坑：只改模板盘上文件会被再生成覆盖） | `hotResumed` 字段 + Start 早退 + In 置位 ×3 源 |
| 高⑥ | `tests/engine/EcsTests.cpp` TestSimulationEndToEnd | 对已持 Health 的 player 二次 `Emplace<Health>`（违反 entt 同实体同组件单例契约：Debug assert abort / Release packed 双份污染组件池）→ 改赋值 `s.Get<Health>(player) = ...`，并补池无重复不变量断言 | 赋值 + view 规模 == 3 钉板 |

## 2. 防回归机器检查（事故结案铁律）

| 修复 | 防线 |
|---|---|
| 高② | 新增 `TestTargetBoardBadRangeDefense`（EcsTests.cpp，紧邻 #19 的 BadCoordDefense 同形制）：100 正常点建格（≥kMinList=64 走环搜路径）× {inf / NaN / 0 / 1e30f / 正常 500} 五态断言（inf/NaN/0 → 无目标即返；1e30 → 钳位后近者照常命中；500 → 行为不变）。挂死形态由 ctest 超时兜底 |
| 高⑥ | 同处新增 Health view 规模 == 带组件实体数（3）钉板——二次 emplace 类回归会直接翻倍翻红 |
| 高⑤ | 既有回归面覆盖：`template-chain smoke`（GameFlow 全流程态迁移）+ `final acceptance`（hot-reload + statebag 段）当日全绿 |
| 高①③④ | 无可无头化单测面（设备丢失/UAF-窗口/ImGui 事件路径）；机器检查 = 回归 full 27/28（smoke-drag/ui/template/uirml-hot-reload 等编辑器与模板链全绿）+ 本文件记录静态语义。补专门防线留中危批统一评估（报告 §三 对应条目各带测试建议） |

## 3. 拍板与边界

- **demo/svr-test 同形修复**：报告高危⑤ 只列模板，但 demo GameFlow 与模板逐行同构（用户活跃工作项目），同根因同修，不另立批。
- **bench-survivor 门禁缺口非本批回归（A/B 实证）**：本批首版曾把钳位 sqrt 放进热路径（72 vs HEAD 76 fps，两读数），修正为 Build 期预算后做 3×3 对照——**本批 69/72/73 vs HEAD 68/71/73，分布重合，无回归**。但 **HEAD 本身今天只跑 68–73 < 门禁 76.5**（基线登记 2026-10-12 为 90+），属既有缺口（环境热态漂移或近三周提交），**待用户拍板**：重锚门禁（同 批⑤/批⑥ 先例）或排一轮漂移排查。本批不改门禁数字。
- **墙钟噪声观察（3 次，均复跑绿）**：engine-tests 内 `staged frames respect budget`（12ms 天花板，测试自带「对 CI/机器噪声敏感」注记）当日三度偶发红（脚本内 1 + 直跑 2），全部即时复跑绿且与本批改动路径无交集，按 09 §9 噪声族登记不改码。

## 4. 门禁（2026-11-03）

- `cmake --build --preset mac` ✅ 零错误（仅既有链接器重复库告警）
- `ctest` 4/4 ✅（独立 5 轮 + 回归内 1 轮；1 轮墙钟噪声复跑绿）
- 单测 checks **35,171**（基线 35,165 + 本批 +6：坏 range 防御 ×5 + Health 池钉板 ×1）
- 回归 full **27/28** ✅——唯一红 = bench-survivor 门禁（fps 69 < 76.5，§3 A/B 证非本批回归、HEAD 同水平）；功能面 28 步含 template-chain / script-chain / final acceptance(hot-reload+statebag) / smoke-drag·ui / game·scene·light·fx smoke 全绿
- script-tests 2,028 维持 ✅
