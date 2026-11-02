# 批③ —— Inspector 编辑面：脚本字段表 + Undo 轨 + Play 调参

Status: done ✅（2026-11-02 机器面收口——门禁见 §5；真人观感随 M8 走查窗口）

> 主题：ADR-020 M6 的编辑器落地——脚本槽下展开字段表（值穿梭 + 与 C++ 组件同 hint
> 同控件）+ 字段轨 Undo（袋 JSON 前后快照）+ Play 态 get/set 调参 + i18n。数据源 =
> 批① 的 manifest（本批补 C++ 结构化解析）+ 批② 的影子值袋 + 批① 的 field_get/set。
>
> 用户口径：M8 真人走查后移（2026-11-02），M8.5 代码批连跑。

## 1. 文件级分解（完工勾销）

| # | 文件 | 动作 | 状态 |
|---|---|---|---|
| T1 | `Engine/Scripting/ScriptFieldValue.h`（新） | 值类型族从 ScriptHost.h 拆出（`ScriptFieldKind`/`ScriptFieldValueC` + 进程内 `ScriptFieldValue`（POD + string 侧车）+ AssetKind 串表 + 值 JSON 编解码声明）——Inspector/数据面共用，免拖 CoreCLR 头 | ✅ |
| T2 | `Engine/Scripting/ScriptFieldMeta.h/.cpp`（新） | manifest → 结构化描述表（name/kind/range/tip/enum/assetKind/def；未知 kind 跳过）；值的 JSON 编解码实现（nlohmann 只在此 .cpp） | ✅ |
| T3 | `Engine/Scripting/ScriptFieldBag.h/.cpp` | 袋单字段读写 `BagGetValue`/`BagSetValue`（kind 驱动、未知键原样保留、类型不符 = 未命中）；实现进新 .cpp | ✅ |
| T4 | `Engine/Scripting/ScriptHost.h/.cpp` | `ScriptFieldTypes()` 惰性解析缓存（与 manifest 同点位失效：装载/换装两处） | ✅ |
| T5 | `Editor/Panels/InspectorPanel.cpp` | `DrawScriptFieldRow`：Edit = 袋 / Play = field_get-set；控件族同 hint 同控件（Bool/Int32/UInt32/Float/Double/String/Enum/Vec2/Color ABGR/AssetRef GUID 槽）；未覆盖标记 "(默认)"；脚本槽下字段表（2 列，列宽同组件表） | ✅ |
| T6 | `Editor/EditorContext.h/.cpp` | `ScriptFieldTypes()` 转发 / `SnapshotScriptFields` / `RestoreScriptFields` / `PushScriptFieldUndo`（袋 JSON 前后快照，比结构轨轻——不存整场景；Play 中禁用） | ✅ |
| T7 | i18n | 三键双语：`insp.script_field_default` / `insp.script_field_default_tip` / `insp.script_asset_none` | ✅ |
| T8 | `tests/engine/EcsTests.cpp` | `TestScriptFieldMetaAndBagValues`：manifest 解析（全 kind/range/enum/tip/assetKind/def/未知 kind 跳过）+ 袋值读写（float/string CJK/vec2/color/bool/assetRef、类型不符未命中、未知键保留、未编辑字段保持缺键） | ✅ |
| T9 | `tests/engine/EditorTests.cpp` | `TestEditorScriptFieldUndo`：袋 JSON 快照 → Undo 回"未编辑"（空袋组件移除）→ Redo 复原 → 二次编辑 Undo 回上一显式值 → 存档/读回等值 | ✅ |

## 2. 设计取舍（实现期定形）

- **控件族"同 hint 同控件"**：C++ 组件侧 Range = Drag + 夹取（不是 Slider），Enum =
  Combo（值 = 名表下标），Color = ColorEdit4 + ABGR 打包，Bool = Checkbox，Vec2 =
  DragFloat2，string = InputText，AssetRef = `DrawGuidSlot`（按 manifest assetKind
  过滤类别 + 拖入 + 清空）。脚本字段行逐条对齐，作者面零心智差。
- **未覆盖显示**：字段未编辑（袋无键）时显示脚本默认值不可知 → 控件以 kind 零值为起点
  + 灰字 "(默认)" 后缀（tooltip 说明"编辑即写入场景"）。**不谎报默认值**：ADR-020
  M3 的 manifest 无默认值字段，C++ 无法知道 C# 字段初始化值。
- **Undo 轨**：袋条目 JSON 前后快照（`before` 在控件绘制前取 = 变更前状态；首个变更帧
  拍一次、交互结束沿入栈 = 拖拽天然合并）。比结构轨（整场景 JSON）轻两个数量级——
  字段拖拽是高频交互。
- **Play 态**：值走 `ScriptFieldGetRaw/SetRaw`（域线程投递，编辑器帧间低频）；Play 中
  Undo 禁用照旧（§2.4）。

## 3. 试过并否掉的方案（重要，防后人重走）

**manifest 携带默认值（`"def"` 键）**：曾实现 SDK 侧注册期 `Activator.CreateInstance(t)`
读字段初始化值 → manifest 加 `"def"` → C++ 显示真实默认值。**实测炸掉 script-tests**
（`single receipt after re-attach`）：`SubProbeBehaviour` 的**构造函数里 Subscribe**，
注册期探测实例凭空注册了一条全局订阅 → 双份回执。**结论：注册期构造用户类型不安全**
（ctor 副作用不可枚举：订阅/静态计数/Instantiate/资源加载），已回退 SDK 侧改动。
C++ 侧仍保留 `"def"` 解析（前向兼容：未来若 SDK 换 Source Generator 等安全来源提供
默认值，编辑器零改动即可显示）；当前 SDK 不发该键 ⇒ `hasDefault=false`。

## 4. 不在本批（防蔓延）

- AssetRef 类型本体（`Lemon.AssetRef`）+ SDK GUID 重载 → 批④（本批 assetRef 字段的
  选择器已按 manifest assetKind 接线，值 = u64 全量 guid）。
- 热重载自动保值（`__f:` 前缀）→ 批⑤。
- 字段名 i18n / 字段分组（Unity Header/Group）→ 无此需求，不入 v1。

## 5. 门禁与实测（2026-11-02）

- 构建零警告 ✅；engine-tests **35,120**（+15）/ script-tests **1,992**（持平）/ ctest **4/4** ✅。
- 回归 full **26/26 PASS**（bench-survivor **fps=77** ≥ 76.5——同日机器空载窗口，批② 的
  A/B 环境噪声判定在此得到反证）✅。
- **金回放三档 mismatches=0 零重录** ✅（m8b5 sim st/mt + m8b1 script 双线程）——本批只动
  编辑器面 + 数据面读取，sim 热路径零涉及。
- 真人观感项（随 M8 走查窗口一并走）：脚本字段表的观感/控件手感、Play 态调参、Undo
  合并手感、assetRef 选择器（批④ 落地后）。机器面已证 = 数据层单测 + 字段轨 Undo 单测 +
  全量回归（含 ImGui ID 零错自检）。
