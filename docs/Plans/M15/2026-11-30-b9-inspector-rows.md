# M15 批⑨ —— 检查器自绘（组件头 / 字段两级字号 / flags 具名复选框 / 添加组件栏 / 空态 / Prefab 带）

Status: **✅ 机器面 2026-11-30（⑨a）**——依据 [M15.md](./M15.md) ⑨ · [ADR-030](../../ADR/ADR-030-EditorUI-v3-Design-Baseline.md) D5 / K4 / K6 · [text-parity-inspector.md](../../EditorUI/text-parity-inspector.md) · [text-parity-display.md](../../EditorUI/text-parity-display.md) · 原型 [`panels.mjs`](../../EditorUI/panels.mjs) `:246-472`。执行 = 主会话任务书 + `deepseek-implementer`（独立 worktree，detached @ `fa08f16`），主会话逐行审核。收口记录 = [DevLog](../../DevLog/2026-11-30-m15-b9-inspector.md)。**本批只做 ⑨a**；脚本段（ScriptBox）重绘与「添加组件栏固定到面板底部」留 ⑨b / 后续。

## 1. 目标与范围

- 字段标签 **13px `kTextDim`**（C++ 组件表 / 脚本字段表 / AnimParams / YSort 四处统一；行高、列宽、表格结构、`<comp>.<field>` 钩子不动）。
- 组件头自绘（`CollapsingHeader` 保留开合 / 命中 / 右键 / 关闭 ×；覆盖重画 chevron + 类型图标 + 类型名，28 高）。
- **`SpriteRenderer.flags` 拆四个具名复选框**（K6：启用 / 翻转 X / 翻转 Y / 按 Y 排序，位语义与 Undo 逐位一致，裸整数行隐藏）。
- 添加组件栏加图标 + 弹层搜索 + 脚注；空态三行；Prefab 带条状 + 三动作右对齐。

## 2. T0 预检（HEAD `fa08f16`；只读侦察）

| # | 事实 |
|---|---|
| 1 | 检查器**没有 `insp.*` 钩子**；冒烟钉的是 `Transform2D.rot`（动态 `<comp>.<field>` 标签矩形 + hovered）、`SpriteRenderer.ysort`（勾选矩形）、`SpriteRenderer.sortOrder.gray`（灰显分支矩存在） |
| 2 | 字段仍是两列表格，标签默认 16px / `ImGuiCol_Text`；列宽 = `CalcTextSize("sortingLayer").x + 20` |
| 3 | 三处 `CollapsingHeader`（脚本头 / 组件头 / 图层页）；组件头带 `&open` 关闭 ×、右键 `comp_reset_ctx`；无悬停 ⋯ |
| 4 | `flags` 是普通 `UInt8`，走 `DragInt(0..255)`；唯一具名勾选是「按 Y 排序」（`kSrYSort`，`DrawYSortRow`）；「图层顺序」在 ysort 开启时灰显 |
| 5 | 添加组件 = 内容末尾全区宽按钮 + 弹出菜单（排除受保护 / 已挂载 / 无 emplace），不常驻底部、无搜索 |
| 6 | 选区只有 `Primary()`（多选时显示最后选中）；空态单行 `insp.no_selection`；Prefab 带为三枚 `Button` + 文本 |
| 7 | `display.json` 200 键（37 组件标题 + 163 字段）；en 标题已是类型名，zh 为译名——裁决① 要求 zh 也取类型名 |

## 3. 设计决定（已落地）

- **D1 标签**：统一小工具 `FieldLabel()`（`av::SecondaryFontScope` + `kTextDim`）；`DrawField` / `DrawScriptFieldRow` / `DrawAnimParamsBody` / `DrawYSortRow` 四处接入。
- **D2 组件头**：`FramePadding(4,3)` 调 28 高 → `CollapsingHeader` → 覆盖重画（右端留 28px 给 ×；压 `ImGuiCol_Header*/Border` 令牌，否则 × 带仍是 ImGui 蓝底）；类型图标映射 Transform2D→`Move` / SpriteRenderer→`Sprite` / Light2D→`Sun` / Animator2D→`AssetController` / 其余 `Entity`。
- **D3 flags**：字段循环跳过 `flags`；`DrawYSortRow` 之后加「启用 / 翻转 X / 翻转 Y」三勾选（同行、按值列可用宽均分——原型绝对 x 在 25% 停靠宽下会被裁）；读整字节→改位→写回，置脏 + 字段 Undo 照 `DrawYSortRow`；钩子 `SpriteRenderer.enabled/flipX/flipY`。
- **D4 添加组件栏**：全区宽 26 高 + `Add` 图标（文字用透明色令牌由 drawlist 重画，保持原 ImGui ID）；弹层搜索（`insp.add_component_search_hint`，ASCII 不区分大小写）+ 脚注；排除规则原样；**仍在内容末尾随滚动**。
- **D5 空态**：`av::EmptyState(insp.empty_title, insp.empty_hint)` + 第三行 `insp.empty_shortcuts`。
- **D6 Prefab 带**：28 高 `kTableHead` 圆角条 + 图标 + 源名（缺失后缀 / `insp.prefab_revert_disabled`）；三动作右对齐 13px（Unpack → Revert → Apply）；行为 / Undo / 提前 `End()` 返回逐字保留。

## 4. 文案

`inspector.json` 32 键（19 改 + 13 新增）+ `display.json` 44 键（40 改 + 3 新增 + 删 `display.SpriteRenderer.flags`）——由主会话脚本从对照表写入；37 个组件标题 zh 改为类型名原样（K4 裁决①）。对照表重基线已在集成时完成。

## 5. 验收判据（机器面，已过）

- 单测 **36,183**；`ctest` 4/4；`check_alignment` 684/684（当批）。
- gate **l0 9/9** · **l1 34/34**（`--add smoke-ui,smoke-ysort,smoke-tile,smoke-light,final-acceptance`；smoke-ysort `勾选行OK 灰显OK UndoOK`）。
- 截帧 zh / en + Prefab 带 / 缺失态 / 空态取证；场景序列化零漂移（未改数据面）。

## 6. 残差与让位

1. 组件头悬停底 `kTableHead`（静态末帧拍不到悬停）；添加组件弹层无截帧（冒烟不打开它）。
2. 添加组件栏未固定到面板底部（随内容滚动）。
3. 脚本段重绘、数组段 / 属性轨外观、组件头悬停 ⋯、折叠内联摘要 → ⑨b / 后续。
4. `insp.prefab_instance_fmt` 失去唯一消费点（键仍在语言包），待 ⑫ 裁决删键或换用途。
