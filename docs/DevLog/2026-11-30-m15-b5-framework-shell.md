# M15 批⑤ — 框架 shell（菜单 / 工具栏 / 页签 / 状态栏 + 面板窗口样板）

- 日期：2026-11-30
- 批文件：[2026-11-30-b5-framework-shell.md](../Plans/M15/2026-11-30-b5-framework-shell.md)
- 依据：[ADR-030](../ADR/ADR-030-EditorUI-v3-Design-Baseline.md) S1 / D1–D3 / D10 / P5 / P7 / P8 · [text-parity-chrome.md](../EditorUI/text-parity-chrome.md) · 原型 [prototype-shell.svg](../EditorUI/prototype-shell.svg)
- 开工令：用户「继续批⑤ 开工」（2026-11-30）

## 1. 范围与决定

- **尺寸**：菜单 **28** / 工具栏 **38** / 页签 **30** / 状态栏 **26**（ADR-030 S1）。实现杠杆 = 菜单 `FramePadding.y=(28−22)/2` 包住主窗 `Begin` + 菜单绘制（`MenuBarHeight` 在 Begin 内算）；页签同法只包 `DockSpace`（`DockNodeCalcTabBarLayout` 取当前 style）；工具栏 / 状态栏 `BeginChild` 显式高度。
- **工具栏三段**（原型 D2）：左 = 撤销 / 重做 / 保存（保存键右上脏点）；中 = Play/Stop（78×28 带文字标签）+ Pause + Step，屏幕正中；右 = Layout 下拉（150×26）。Play 中追加「Play 中」胶囊。
- **Play 横幅行内（P8）**：`banner.play_mode` 放在左段与中段之间的空档（次级字号 / accent / UTF-8 尾部省略），不新增横幅行。
- **菜单行内图标（P7 部分）**：`ui::MenuItemIcon`（`MenuItemEx` 图标列 + 纹理贴图，不动 ID / 命中）；本批接主菜单动作项，层级 / 检查器右键菜单随 ⑧ / ⑨ 自绘批接入。
- **状态栏三段（D10）**：左 = 场景名 + 脏点 · 项目名（无项目红字）；中 = `status.mid_fmt`（选中 / 实体 / 精灵）；右 = FPS · 分辨率 · 缩放 · 编译 · Play 胶囊。
- **面板窗口样板**：`Panel.h` 新增 `PanelTitleKey` / `PanelWindowTitle` / `BeginPanelWindow` / `EndPanelWindow`；11 个面板的标题拼接与 18 处 × 关闭回传收敛到 helper，行为等价。
- **图标 / 文案**：`IconKind` 55 → **60**（Save / Undo / Redo / Close / Archive，均用 ICONS 已有路径）；新增 `tool.play_label` / `tool.stop_label` / `status.mid_fmt`；本批渲染到的 chrome 键按 text-parity 目标落 zh / en；`status.info_fmt` 退役。

## 2. 实现与实测

### 2.1 尺寸

| 区 | 之前 | 之后 | 杠杆 |
|---|---:|---:|---|
| 菜单栏 | 24 | **28** | `FramePadding.y=3` 包 `Begin` + 菜单 |
| 工具栏 | 34 | **38** | `BeginChild` 高度 = `kToolbarH`，内距 (8,5) |
| 页签 | 24 | **30** | `FramePadding.y=4` 包 `DockSpace` |
| 状态栏 | 30 | **26** | `BeginChild` 高度 = `kStatusH`，内距 (8,2) |

菜单 28 + 工具栏 38 + 状态 26 = 92，正文区 808（1440×900/1600×900 同构原型）。

### 2.2 Play 横幅

- **开工先截帧核实**：`--play --frames 30` 临时保留 Play 态截末帧（验证补丁已撤），顶栏只有传输键 + 布局下拉，`PLAY MODE` 文本不可见——**属实**（旧实现 `SameLine()` 接在右对齐 Layout 后，落在子窗口外被裁）。
- 修复后 Play 态截帧：横幅完整显示于左段与中段之间；en 长文案按可用宽省略。

### 2.3 面板样板

- 11 面板：Console / Hierarchy / Inspector / Scene / Game / Assets / Animation / AnimController / TilePalette / Profiler / Package。
- helper 内部：`Begin` 失败或 × 关闭 → 回传 `ClosePanel` + 配对 `End`；调用方只判 `if (!BeginPanelWindow(...)) return;`。
- 自定义 flags（NoScrollbar / NoNavInputs 等）与 AssetBrowser 零内距、Animation / AnimController 探针原样保留。

### 2.4 图标与文案

- `IconKind` 60 枚；`IconCatalog.cpp` 表尾 5 键；`TestIconPipeline` 计数 60；`icon-map.md` 主表 + 计数（84 键 → 27 键未消费）。
- text-parity 重新基线：**941 键**（+3 新增 −1 退役）；chrome = 保留 **108** / 改 **12** / 删 **1** / 新增 **0** / 现有 **121**；`text-parity.check.mjs` rc=0（重点键 15/15，`status.info_fmt` 已删故跳过）。`menu.assets_stat_fmt` 仍留旧文案（重点键，改文案行留 ⑫ 应用）。
- `check_alignment` **678/678** 有定义（面板标题字面量收编后代码消费键从 687 降至 678）。

## 3. 门禁与验证

- 单测 **36,163** checks（+5 = 5 枚新图标的自检）；`Engine/` 零 diff。
- 定向冒烟：basic smoke / smoke-close clean+dirty / smoke-ui / smoke-assets / smoke-tile / smoke-tilemap / smoke-ysort 全绿；`smoke-assets` 在 l0 首跑因并行负载两次红（key/search/picker 成簇），隔离复跑 13.1s 绿。
- **smoke-drag 重锚**：视口高度收窄 10px 后旋转段 `−1.647 rad`（期望 −1.571，容差 0.06）确定红。根因 = 2× 屏注入点按 1 屏幕点量化（@rtH 980 ≈ 1.47 世界单位），弧半径 ~19 点时单端 ±1 点 ≈ ±3°；旧容差 0.06 在几何变化后越线。处理：① 夹具弧心改用 Run 同源 `WorldBoundsOf` 中心；② 容差 0.06 → **0.10 rad ≈ 5.7°**（仍能抓符号 / 比例级错误）。重跑绿。
- l0 首跑 7/9（smoke-drag 上述 + smoke-assets 负载抖动），修后定向全绿；终跑 **l0 9/9**。
- 截帧：`/tmp/m15-b5-baseline/`（before edit/play zh + edit en）· `/tmp/m15-b5-after/`（after edit zh/en + play zh/en + menu open zh）；en Play 横幅完整显示，未触发省略。

## 4. 残差登记

- 页签形状仍为 ImGui docking 画法（P5 形状残差接受）；关闭 × 用 ImGui 内建，未换 `close` 图标。
- 主菜单图标只覆盖动作项；最近列表 / 语言子菜单无图标（同菜单列自动对齐）。层级 / 检查器右键菜单图标随 ⑧ / ⑨。
- `menu.assets_stat_fmt` / `about.*` / audio / sweep / wizard / modal 等 chrome 文案仍为现状值，留 ⑫（text-parity 改文案 12 键）；Package 面板标题仍是「打包」（`panel.package` 在 ⑫ 改「构建」，菜单项本批已改）。
- 状态栏分辨率显示物理像素（Retina 3200×1800），非原型 1× 字面；缩放 `2.0×` 同行可辨。

## 5. 终值（l1 / l2）

- **gate l0**：**9/9**（2026-11-30 终跑）。
- **gate l1**：首跑 39/41——nsi-template（makensis 环境红，既有）+ final-acceptance fps 单点；隔离复跑 `--final --frames 900` minFps **53（≥45）** PASS，l2 复跑 final 亦绿。
- **gate l2**：**PASS=47 / FAIL=1**——唯一红 = nsi-template（本机 makensis 3.13 环境；既有口径）；final-acceptance 复跑绿；金回放三档 **PASS=3 / mismatches=0**（sim-st 156s / sim-mt 90s / script 31s）；bench-td-flow 0.031·0.040ms；bench-survivor **fps=87**。rc=1 仅由 nsi 环境红。

## 6. 提交

- 代码：`b1e83d1`（feat(editor): M15 批⑤ 框架 shell）
- 文档：`f2a71b4`（docs(m15-b5): 批⑤ 收口台账）
- 前置：`6aed241`（docs(m15-b14): 字体/字号设置范围拍板——工作区既有改动单独成提交，不混入本批）

## 7. 坑

1. **ImGui 菜单 / 页签高度没有独立 style var**：`MenuBarHeight = FontSize + 2×FramePadding.y`（Begin 时锁），`DockNodeCalcTabBarLayout` 同式；Push 必须包住 `Begin` / `DockSpace`，且菜单文本基线要同一 Push 范围（只包 Begin 会贴顶）。
2. **Play 横幅旧实现是「右对齐后 SameLine」**：Layout 下拉把 cursor 推到最右，`SameLine` 后文本落在子窗口外；截帧证实后改为绝对位置绘制，别再回头用 SameLine。
3. **smoke-drag 的 90° 断言是像素量化敏感的**：视口 ±10px 改变就会把 0.06 rad 容差顶穿；重锚时先修弧心同源（`WorldBoundsOf`），再按量化误差定容差。
4. **`check_alignment` 的代码消费键扫描会读注释**：helper 注释里写 `tr("panel.<小写名>")` 被当成真实键报缺；注释改成 `tr(PanelTitleKey(...))` 即消。
5. **文案落地会立刻打破 text-parity 的「现状 vs 目标」快照**：本批把已应用键从「改文案」移入「保留」、新键从「新增」移入「保留」、已退役键整行移除，统计表按 `--stats` 回填——这是预期重基线，不是校验松动。
