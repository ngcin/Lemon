# DevLog — M8.5 评审批⑫ 编辑器面板与主体 + 脚本桥（16 条）

- 日期：2026-11-03
- 事件：[评审修复总排期](../Plans/M8.5/2026-11-03-m85-review-remediation-schedule.md) 批⑫ 收口（机器面）。
  输入 = [全面评审报告](../Reports/2026-11-03-m85-code-review.md) §三 中 #16·19·20·21·28·29·30·32·33·63·64·65·66·67·73·74；
  [批文件](../Plans/M8.5/2026-11-03-b12-editor-panels-script-bridge.md)。

## 修了什么

**脚本桥（Engine/Scripting）**

- #16 `ValueToJson` 包 try/catch（与 `ParseValueJson` 对称）——String 非法 UTF-8 时
  nlohmann 316 异常原会直穿编辑器 UI 回调（CopyTag24 同款前科）；`EncodeValue`
  Float/Double/Vec2 拒非有限（原被 dump() 静默写 "null" → 存档后字段退脚本默认）。
  拒收 = 空串 → `BagSetValue` false 走红字。
- #64 `AssetKindFromName==0xFF` 两处显式拒：`DecodeValue` AssetRef 分支返回 false
  （此前 0xFF 经 `AssetKindName` 越界回退在下次存档时静默变回 "prefab" = 类别往返
  漂移）；`ParseScriptFieldsManifest` assetKind 分支跳过该字段（面板既有红字路径）。
- #63 `ApplyStructural` case 4（op4/C# AddComponent）接线 `AttachBehaviourEx`：实体袋
  有该类条目 → 单发 attach_ex 携带 `FieldsJsonOf`（Awake 前落值，ADR-020 M5「Play 中
  新挂脚本拿序列化字段」承诺收口）；先 `FlushSeg()` 保序（直发必须排在已累积段后）；
  无袋实体仍走批量导出（零扰动）；`AttachBehaviourEx(..., nullptr)` 与旧
  `AttachBehaviour` 逐位等价（批① 契约注），else 分支统一走 Ex 单实现。

**编辑器主体（Editor/App + EditorContext）**

- #19 `InitScriptHostFrom` A 线换装失败不再留孤儿：ctx 指针回填（宿主对象存活 =
  再换装唯一通道），`EditorAppScripts` 调用方检查返回值 + 红字（原无条件打印就绪日志）。
- #20 `TryHotReloadScripts` 换装前摘 ctx 指针（InitScriptHostFrom 同款不变量——
  Profiler 每帧经 ctx.Scripts() 触托管导出）；成功回填 + `RefreshScriptsAfterReload`，
  失败保持摘除；`ScriptHost::HotReloadAssembly` 失败分支清
  behaviourNames_/scriptFieldTypes_/manifest + `userLoaded_=false`（旧 ALC 已卸，
  查询面呈空表 = 域死自洽可视）；`PlayBlockedByScripts` 改按 `host_->IsUserLoaded()`
  判定（原按宿主对象存活 = 域死仍放行 Play 的静默降级口）。
- #73 `EditorApp::Run` 收尾 `host_.reset()` 前摘 ctx 指针（EditorAppScripts 既定顺序）。
- #74 三处 `OpenScene` 返回值检查（最近场景直达 / 确认弹窗挂起路径 / 新项目向导——
  「新项目已打开」挪进成功分支）。

**面板（Editor/Panels）**

- #28 脚本字段 Undo 状态机三洞：配对键改 `(guid, &fd)` 且 guid!=0（&fd 跨实体同址、
  guid=0 会经 FindByGuid(0) 落错实体）；配对行每帧刷新 `sfUndoFrame_`，OnGui 帧首
  超一帧即清（行未绘制时 `IsItemDeactivatedAfterEdit` 结束沿永不可达 = 陈旧配对让
  后续编辑静默失 Undo）；组件属性轨空闲快照同款护栏（`lastFieldActiveFrame_`——
  上一帧还在交互、本帧无 active 也无 deactivated = 结束沿被吞，不把快照刷成改后值）。
- #29 根治：`UndoStack::Record.name` 改 `std::string`（临时串 c_str() 悬垂入栈的
  一类坑整体消除；调用点零改动语义）。
- #30 收口 `EditorContext::MarkSceneDirty()`（= `dirty = !Playing()`，决议 #5 单点）；
  面板侧 28 处 `ctx.dirty = true` 全量改调（Hierarchy 5 / Viewport 2 / Inspector 21）；
  `CancelGizmoDrag` 置位删除（Esc 恢复起点快照 = 零净变更，原置位纯误报）。
  EditorAppFinal.cpp:128 判不改（final 验收测试断言直写，Edit 态）。
- #32 `openedOnce_` 场景代数锚（ActiveScene 指针变化即 clear——换场景/进出 Play；
  原只增不清，Play 期 spawn 实体 id 逐条入集 = 无界单调增长）。
- #33 `AssetDatabase::Directories/EntriesInDir` 按 `dataEpoch_` 世代缓存
  （Rescan/Rename/Remove 自增；返回改 const 引用——原每帧全扫 + vector 分配）；
  AssetBrowser 条目网格 >256 走 `ImGuiListClipper`（Hierarchy 同阈同性质；文件夹段
  内联流式，clipper 行号按文件夹占位后的绝对格位换算 = 与原路径逐位同构）。
- #21 Animation 四模态（文件夹创建/新建集/选帧/从 .clip 复制）首行 `Playing()`
  收起（DrawEventModal F8 同款双判）+ AssetBrowser 两菜单项 `!Playing()` 启用门。
- #65 脚本字段 UInt32 行改 `DragScalar(U32)`（原 DragInt 窄化往返：≥2^31 显示为负、
  拖 +1 回绕跳变；组件字段 :755 同款，range 手动钳 u32 域）。
- #66 `AssetDragPayload.kind` 注释补全 0–10（与 KindOf 单一出处对齐）。
- #67 `AnimationPanel::keysFocused_` 补 `&& !Playing()`（AnimControllerPanel F26
  同款——Play 中面板不消费键却让全局 Del/Ctrl+D 让位 = 快捷键死区）。

## 防回归钉板

- 单测 +10（EcsTests `TestScriptFieldEncodeGuards`）：非法 UTF-8 不抛 + 袋原文不损 /
  NaN·inf·vec2 拒编拒写 / 未知 assetKind 值侧拒收 + 合法往返保真 / manifest 侧跳字段。
  engine-tests **35,252**（基线 35,242）。
- script-tests +3（`TestOp4AttachFields`）：op4 有袋 = Awake 见档内 Speed=123（attach_ex
  字段落值）；无袋 = C# 默认 7.5（批量路径零扰动）。script-tests **2,046**（基线 2,043）。
- anim-chain 冒烟新增 **guard 位**（#21 守卫回归）：Play 态开选帧对话框次帧必须收起；
  四条创建模态链时序重排为 Edit 态驱动（详见下节）。
- 其余条目（#19·20·28·30·32·33·65·67 面板行为面）靠 smoke 族复验（见下）+ 评审走查。

## 门禁

- 构建 ✅（零警告）/ ctest：engine-tests 35,252 OK / script-tests 2,046 OK /
  pkg-pe-selftest OK。
- 回归 full 29/29：首跑 26/29 → anim-chain 两步红（见下）→ 冒烟时序重排后复跑
  全绿（smoke-drag·ui·anim-chain×2·script-chain 等重点面全过；bench-survivor
  83 ≥ 76.5）。

## anim-chain 冒烟时序重排（#21 的连带改造，非可选）

- **现象**：#21 四模态 Play 守卫落地后，anim-chain（zh/en）两步各两跑确定性红——
  失败面恰为 flow/sheet/folder/dblclip 四条模态链（隔离复跑同败，非 09 §9 抖动族）。
- **根因**：`--smoke-anim` 隐含 `playTest=true`（EditorEntry.cpp:80），会话从 f0 起
  就在 Play；四条创建模态链（f40 建集 / f70 选帧 / f108 极简创建 / f117 前的
  dblclip）历史上都在 Play 态驱动落盘——这正是评审 #21 判定的契约打穿（"Play 中
  只读（快照语义）"），冒烟钉的是旧行为。
- **重排**（EditorAppSmoke.cpp）：f40 退 Play + 模态重新排队（种子期排队的模态在
  f0 就被守卫永久收起）→ f40-45 建集链 Edit 态 → f46 重进 Play（Play 窗口②：
  切段链 f60→**f49** 前移，hit 2帧@12fps 回切 ~10 tick 在 f68 出窗前完成 back
  锁存）→ f47/48 新增 **#21 守卫回归位**（Play 态语义开选帧对话框 → 下一帧必须
  收起，guard=YES 进判词）→ f68 退 Play → f70-118 选帧/多图/极简创建/dblclip 链
  Edit 态 → f119 StopPlay 条件化（重复 Stop 误报红字）→ f130/133 B2 段与 f134+
  注册表链照旧。
- **误报甄别**（隔离复跑的教训）：同目录二跑的 reg(create=NO) 是脏目录重名伪影
  （CreateAnimEvent 重名拒 + retry 两次取优本就依赖首跑净目录），pick(click) 在净
  目录单跑全 YES = 已知注入抖动族（WIP 2026-11-02 登记），均非本批回归。

## 教训

- `AssetKind`（SDK 值侧 kNames 序：animset=3 audio=6）与 AssetBrowser 拖拽 `kind`
  （KindOf：animset=6 audio=10）是两套序——写测试断言时想当然用了拖拽序，首跑红；
  对照 `AssetKindName` 的 kNames 数组即明。这正是 #66 注释漂移要修的认知坑。
- 冒烟会话的 Play 面貌由 CLI 旗标组合决定（smokeAnim 隐含 playTest）——改"Play
  只读"契约族时，先查冒烟的 Play 窗口再动手；旧断言可能正钉着要修掉的旧行为。
