# M15 批⑧ 收口 —— 层级自绘（行渲染层 / 搜索 / 组头 / 层行 / 菜单图标）

- 日期：2026-11-30
- 批文件：[2026-11-30-b8-hierarchy-rows.md](../Plans/M15/2026-11-30-b8-hierarchy-rows.md) · 依据 [M15.md](../Plans/M15/M15.md) ⑧ · [ADR-030](../ADR/ADR-030-EditorUI-v3-Design-Baseline.md) K1 / D-⑦ / P9 / P12
- 执行：主会话任务书 + `deepseek-implementer`（独立 worktree，detached @ `fa08f16`），主会话逐行审核。
- 提交：未提交（随 M15 段落合并时一并提交）。

## 1. 结果

| 项 | 结果 |
|---|---|
| 行距 / 缩进 | 28 → **24**（`ItemSpacing.y = 2`）、21 → **14**（`IndentSpacing`）；`Push` 包住树内全部内容（瓦片组 / 三分支 / 空区右键 / 拖靶），`EndChild` 前 `Pop` |
| 行渲染层 | `TreeNodeEx` 原样保留（ID / flags / 开合 / `LastItemData` 链 / `TreePop` 配对）；其后先铺整行不透明底再自绘 chevron + 类型图标（16px，x = 行左 + 30）+ 名称（x = +44，`DrawTextEllipsified`）；选中 = `kSelectRow` 圆角底 + 主选中 2px `kAccent` 左条；悬停 = `kBgHover`；ImGui 自绘的箭头 / 叶圆点 / 标签被完全覆盖 |
| 类型图标 | Prefab > 脚本 > 精灵 > **Light2D（`Sun`，`kTextWarn`）** > 空实体；Prefab / 精灵 accent |
| 搜索 | 命中段 accent 三段着色（放得下才分，否则整行省略号）；非命中祖先整行变暗；顶部计数行「N 个匹配 / Esc 清除」；Esc（搜索框未编辑时）清空 |
| 组头 / 分隔行 | Play 组头与瓦片地图组头在文字前铺 `kTableHead` 圆角头框（文本与 `Separator` 语义不变，P9）；层行加 2px accent 左条 |
| 菜单 | 5 个弹层 **19 处** `MenuItem` → `ui::MenuItemIcon`（图标 + 快捷键列右对齐 F2 / Ctrl+D / Del）；文件内已无裸 `ImGui::MenuItem(` |
| 空态 / 提示 | 空场景两行空态 + 「创建实体」动作（打开既有创建弹层）；底部 13px 快捷键提示（空态不画） |
| 钩子 | `hier.<tag>` / `hier.layer.*` / `hier.layer_sep` / `hier.tilemap_group` 名称与登记位置全部未变 |

## 2. 关键决策与实现侧修正

- **`kSelectRow` 是 α0.60**：单铺一层盖不住 ImGui 自绘的三角与标签（截图重影）。实现先铺不透明 `kBgDeep` 再叠 `kSelectRow`——因 `ChildBg` 本就是 `kBgDeep`，终色与直接铺 `kSelectRow` 逐像素同值。
- **空态动作的弹层 ID 作用域**（任务书缺陷）：`OpenPopup("create_entity")` 在 `"tree"` 子窗口内执行，ID 以子窗口为种子，与父窗口的 `BeginPopup` 不同 → 弹层永不出现。改为 `ImGui::OpenPopup(ImGui::GetCurrentWindow()->ParentWindow->GetID("create_entity"))`，截图实证（改前打不开 / 改后打开）。
- **树内右键菜单行距随 `ItemSpacing.y = 2` 变紧**（弹层在树子窗口内 Begin）：菜单项纵向节距 24，与主菜单 28 不同——属 D1 的直接效果，登记残差，⑫/⑬ 统一走查时可裁决。
- **搜索计数口径 = 匹配根数**（不是匹配行数）：`mob` 场景显示 1 个匹配（Player，3 个 Mob 子行随父展开）。

## 3. 实测与门禁

- 单测 **36,183**（+2 图标计数）；`ctest` 4/4；`check_alignment` rc=0（`hierarchy.json: 49 keys` / `代码消费键 684/684`）。
- gate **l0 9/9**、**l1 34/34**（`--add smoke-ui,smoke-tile,smoke-tilemap,smoke-ysort,smoke-light,final-acceptance`）；最终二进制复跑受影响重步 5/5 绿。
- 冒烟钉板：smoke-ui `gsel=1 rename=1/1 parent=1/1`；smoke-tile `dragCross=1` / `createLayer=1` / `eyeDiscard=1` 全绿。
- 截帧：`/tmp/m15-b8/{ui-zh,ui-en,ui-filter,ui-menu3,ui-create,ui-expand,player-zoom4}.png`（部分为临时 env 取证的诊断件，代码已回滚，`grep TEMP-DIAG|LEMON_HIER_` = 0）。
- **中途一次 `smoke-ui` `pill=0/1/1` 红**：A/B（HierarchyPanel 退回 HEAD）同红 → 非本批；终局定性见[⑩ 收口 §4](./2026-11-30-m15-b10-animation-panel.md)（纯 HEAD 也复现，注入链既有抖动）。

## 4. 残差（并入 M15 统一人工验证窗口）

1. 树内右键菜单行距 24（主菜单 28）。
2. 搜索计数 = 匹配根数（若要「匹配行数」另改口径）。
3. 让位项：悬停行操作（＋ / ⋯）、编辑态场景根行、改名提示行、拖放指示线样式。
4. 层级行图标尺寸 16px（批④ 用户窗口调校的 0.85×行高 ≈19px 已被本批替换为原型 16px）。
