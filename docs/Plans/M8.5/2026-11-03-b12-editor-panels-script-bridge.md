# M8.5 评审批⑫ 编辑器面板与主体 + 脚本桥（16 条）

Status: closed（2026-11-03 机器面收口；条目号 =
[评审报告](../../Reports/2026-11-03-m85-code-review.md) §三 编号；排期见
[总排期](./2026-11-03-m85-review-remediation-schedule.md) 批⑫ 节）

> 范围：中 #16·19·20·21·28·29·30·32·33 / 低 #63·64·65·66·67·73·74。
> 门禁：构建 / ctest / 回归 full（smoke-drag·ui·anim-chain·script-chain 重点面）。
> [DevLog](../../DevLog/2026-11-03-m85-b12-editor-panels-script-bridge.md)。

## 逐条清单（全部勾销）

| # | 条目 | 落法 | 状态 |
|---|---|---|---|
| 16 | ValueToJson 无异常护栏 + 非有限静默 null | try/catch 对称 + EncodeValue 拒非有限（nullptr → 空串走红字）+ EcsTests 钉板 ×6 | ✅ |
| 19 | InitScriptHostFrom A 线失败留孤儿 + 调用方不看返回值 | 失败回填 ctx 指针（宿主存活供再换装）+ 调用方红字 | ✅ |
| 20 | TryHotReloadScripts 前后不维护 ctx 宿主指针；ScriptHost 失败路径缓存不清 | 换装前摘/成败分腔回填 + HotReloadAssembly 失败清表 userLoaded_=false + PlayBlocked 按 IsUserLoaded | ✅ |
| 21 | Animation 四模态无 Play 守卫 + AssetBrowser 两菜单无门 | 四模态首行 Playing() 收起 + 两菜单 !Playing() 启用条件；**anim-chain 冒烟时序重排**（四链改 Edit 态驱动 + 新增 guard 回归位，见 DevLog） | ✅ |
| 28 | 脚本字段 Undo 三洞（&fd 配对 / guid=0 / 结束沿永不到来） | 配对键 (guid,&fd) 且 guid!=0 + sfUndoFrame_ 帧号超时清 + 组件轨空闲快照 lastFieldActiveFrame_ 同款护栏 | ✅ |
| 29 | PushPropertyUndo 临时串悬垂 | 根治：UndoStack::Record.name 改 std::string | ✅ |
| 30 | 面板 Play 可达 ctx.dirty=true 族 | 收口 MarkSceneDirty()；面板侧 28 处全量改调（Hierarchy 5/Viewport 2/Inspector 21）；CancelGizmoDrag 置位删除；EditorAppFinal:128 判不改（final 验收断言直写，Edit 态） | ✅ |
| 32 | openedOnce_ 只增不清 | ActiveScene 指针代数锚变化即 clear | ✅ |
| 33 | AssetBrowser 每帧双全扫 + 网格无 clipper | AssetDatabase dataEpoch_ 世代缓存（Rescan/Rename/Remove 自增，返回 const&）+ 条目网格 >256 ImGuiListClipper（绝对格位换算） | ✅ |
| 63 | AttachBehaviourEx 无调用方（ADR-020 M5 缺口） | ApplyStructural case 4 带袋字段单发 attach_ex（先 FlushSeg 保序）；无袋仍批量；script-tests 钉板（TestOp4AttachFields） | ✅ |
| 64 | AssetKindFromName==0xFF 静默往返改写 | DecodeValue 拒收 + manifest 跳字段；EcsTests 钉板 ×4 | ✅ |
| 65 | UInt32 行 DragInt 窄化 | DragScalar(U32) + range 手动钳 | ✅ |
| 66 | AssetDragPayload.kind 注释漏 6–10 | 注释补全 0–10 与 KindOf 对齐 | ✅ |
| 67 | keysFocused_ 缺 && !ro | 补（F26 同款） | ✅ |
| 73 | Run 收尾 host_.reset() 前不摘 ctx 指针 | 前置 ctx_.SetScriptHost(nullptr) | ✅ |
| 74 | 三处 OpenScene 返回值被吞 | 三处检查；向导「已打开」挪进成功分支 | ✅ |

## 验收记录（2026-11-03）

- 构建 ✅ 零警告 / ctest 4/4：engine-tests **35,252**（+10）· script-tests **2,046**
  （+3）· pkg-pe-selftest OK。
- 回归 full **29/29**：首跑 26/29（anim-chain ×2 红 = #21 守卫 vs 冒烟旧 Play 态
  契约，见 DevLog「anim-chain 冒烟时序重排」节——重排后复跑全绿）；
  bench-survivor 83 ≥ 76.5；金回放/压测步全过。
- anim-chain 判词新增 `guard` 位（Play 态选帧对话框次帧收起）——#21 的机器钉板。
- 真人面：#28 Undo 手感 / #19·20 宿主失装配红字路径 / #33 大项目网格流畅度——
  归 M8.5 段末真人走查窗（与既有待办合并，不单独设期）。
