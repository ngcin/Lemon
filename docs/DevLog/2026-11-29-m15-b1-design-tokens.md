# M15 批① DevLog —— 设计令牌与字面色归位（机器面收口）

- 日期：2026-11-29
- 状态：**机器面 ✅**（已提交 `5814c85` / `a9ddf51` / `5750b28`；视觉残差并入 M15 统一人工验证窗口）
- 批文件：[2026-11-29-b1-design-tokens.md](../Plans/M15/2026-11-29-b1-design-tokens.md)（r0 开批 → r1 外部评审 12 条订正 → r2 截帧实测收窄 → 本次收批）
- 依据：[M15.md](../Plans/M15/M15.md) ① · [ADR-030](../ADR/ADR-030-EditorUI-v3-Design-Baseline.md) S3 / P6 · [批⓪ 方案](../Plans/M15/2026-11-29-b0-plan-and-schedule.md) §5 ① / §6.3

## 1. 落地面

| 面 | 改动 |
|---|---|
| `Editor/Tooling/Theme.h` | 新增 12 色（5 匿名色收编 + link / ink + 5 面板局部等色）+ `kTransparent` + 语义尺寸 8 项 + 字号占位 2 项 + 样式接线 8 项；现有 16 色值零改动，`textDim` 仍 `#838588`（批③） |
| `Editor/Tooling/Theme.cpp` | 5 匿名色与同值复用接线；尺寸字面量全部改引 token；`FrameBorderSize` 0→1；`ScrollbarPadding = 4*k`；`ScrollbarBg = kTransparent`（轨道透明） |
| `Editor/Panels/TilePalettePanel.cpp` | 14 处字面色归位；`:349` / `:795` 为登记色差归并，其余 12 处 Δ≤1/255 |
| `Editor/Panels/AnimationPanel.cpp` | `:1467` 缩略图占位 → `kThumbPlaceholderBg`（等色） |
| `docs/EditorUI/build-prototypes.mjs` | `auditTokens` 改读 Theme.h（5 匿名色 + link + ink）；新增 `auditSpacing`（S ↔ 尺寸 token）；删除 Theme.cpp 解析 |
| `docs/EditorUI/ui.mjs` | link 头注改为「Theme.h kLink（批① 登记后一致）」 |
| `tests/editor_theme_literals.cmake` | 新增 Editor/ 字面色字面量扫描；由 `tests/imgui_isolation.cmake` include，ctest 保持 4/4 |

## 2. 门禁实测

| 门禁 | 结果 |
|---|---|
| 构建 | `cmake --preset mac && cmake --build --preset mac` 绿（25 个 Editor TU + link） |
| gate l0 | quick **9/9**（ctest 4/4 / guid-lint / basic-smoke / smoke-close ×2 / smoke-drag / smoke-ui（首跑抖动 retry 1）/ smoke-assets / hidpi） |
| gate l1 | full **46/48**：ctest 单点红（4.2s）→ 隔离连跑 3 次 4/4 绿（7.3–7.4s），判抖动；nsi-template = 本机 makensis 3.13 环境红（0.1s）。其余 46 步全绿 |
| gate l2 | full **47/48**：ctest **4/4**（7.7s）；bench-survivor **86fps**（≥65）· bench-lights **198fps**（floor 55）· td-flow **0.035 / 0.041ms**（≤2.0）；**金回放三档 mismatches=0**（sim-st 162s / sim-mt 95s / script 33s）；唯一红 = nsi-template（makensis 环境）→ rc=1 |
| i18n | `check_alignment` 13 文件 × 939 键对齐，代码消费 **687/687** |
| 单测 | **36,101 checks OK**（floor 35,800，持平，未新增 checks） |
| 原型审计 | `node docs/EditorUI/build-prototypes.mjs` rc=0：23 项色审计（22 ✓ + `textDim` 登记 ≈）+ 8 项间距 ✓ + 13 组对比度 ≥4.5（最低 `textDim×bgHover` 4.61）；8 张 SVG 逐字节零 diff |
| 字面色 lint | `ctest -R imgui-isolation` 绿（4/4）；A/B：临时 `Editor/tmp_theme_probe.cpp` 具名 `ImVec4` 声明 → 断言红，删除后复绿 |
| 引擎面 | `Engine/` 零 diff；vtable 零新增；金回放不重录 |

## 3. 截帧与像素差

- T0.5 基线（改码前）：`/tmp/m15-b1-baseline/{before-tile,before-anim,before-assets}.png` + `lemon-editor-head`。
- after 同命令：`/tmp/m15-b1-baseline/{after-tile,after-anim,after-assets}.png`。
- 像素 diff（1600×900 = 1.44M）：
  - tile **8,881 px**（≥16 为 5,951）
  - anim **16,698 px**（≥16 为 11,765）
  - assets **16,195 px**（≥16 为 14,166）
- 成功消息绿字均值 `(87.7,148.4,88.3) → (102.7,153.4,108.0)`，与 `kTextOk #8AD591` 换色吻合。
- 可达性实测：机器可拍 = `:795` 绿字 + 1px 边框 / 菜单线；`:349` solid 角标（末帧瓦片网格已退出）、组号角标、动画缺图占位、滚动条均不可稳定摆出 → 按 hex 等值 + 统一人工窗口验收。
- 冷启动（smoke 日志）：tile 887ms（基线 1279ms）/ anim 784ms（基线 767ms）；无字体 / 图标变更，不作门禁。

## 4. 决策与偏差（均已登记批文件）

- **FrameBorderSize 1px 非纯绘制**：窗口内容裁剪顶线 +1、菜单栏窗竖滚动条框架顶 +1、菜单栏 / 浮动窗标题栏下横线、单选圆环、进度条填充内缩、child frame / color button 边框；`InnerRect` / `ScrollMax` 不变，布局值未动。
- **滚动条**：按 ADR-030 P6 轨道透明；`ScrollbarPadding=4` 经 `IM_TRUNC` 得 13px 热区内 5px 滑块；热区不变。原型 `scrollThumb` 的 3% 白轨道底为设计稿示意，未跟随；观感太裸可一行回退。
- **5 枚面板局部等色 token**：为「零换肤」保留；替代映射（最近 token）已附批文件 §5 注。
- **`:349` / `:795`**：登记色差归并（`#F26666→#EF5858`；`#73CC73→#8AD591`）；`:795` 备选 `kMsgOk`。
- **T 表口径**：ADR-030 S6 = 手写 T 表 + `auditTokens` 审计；不采用 M15.md §5 ① 旧表述「T 表从 Theme.h 生成」。
- **Theme.cpp 剩余匿名色**：`BorderShadow` / `DockingEmptyBg` / `TableBorderLight` / `TableRowBgAlt` / `ModalWindowDimBg` 本批不扩 token（ADR S3 只列 5 色）。
- **lint 白名单**：`Theme.h/.cpp` + 全透明哨兵 + `AssetBrowserPanel.cpp:101-103` 3 枚资产类型 tint（评审清单漏项）。lint 正则覆盖具名 `ImVec4 name(...)` 声明（A/B 抓出的首版缺口已修）。

## 5. 残留 / 后续

- 批① 无独立用户窗口：视觉残差（1px 边框 / 5px 滑块 / 瓦片 solid 角标 / 组号 / 成功绿）并入 M15 批⑬ 统一人工验证窗口；本次按用户「先不开编辑器」未起交互实例。
- 下一批 = ② 冒烟重锚基建（可砍，D-①）；批② 开工待用户令。
- 提交：**已提交** 3 个：`5814c85`（token + 字面色归位 + 审计 / lint）· `a9ddf51`（`FrameBorderSize` 0→1）· `5750b28`（滚动条细滑块 + 透明轨道）；本文档收口另行 docs 提交。
- 并行会话产物（未跟踪、未触碰）：`docs/Plans/M15/2026-11-29-b3a-font-metrics-probe.md`（23:46）与 `tools/fontprobe/`（23:53）在 l2 窗口出现；非本批产物，不 stage、不修改。l1 的 ctest 单点红 / smoke-ui retry 与该并行活动同窗，l2 隔离复跑 ctest 4/4 绿。

## 6. 关联

[批文件](../Plans/M15/2026-11-29-b1-design-tokens.md) · [M15.md](../Plans/M15/M15.md) · [ADR-030](../ADR/ADR-030-EditorUI-v3-Design-Baseline.md) · [Theme.h](../../Editor/Tooling/Theme.h) · [Theme.cpp](../../Editor/Tooling/Theme.cpp) · [TilePalettePanel.cpp](../../Editor/Panels/TilePalettePanel.cpp) · [AnimationPanel.cpp](../../Editor/Panels/AnimationPanel.cpp) · [build-prototypes.mjs](../../docs/EditorUI/build-prototypes.mjs) · [editor_theme_literals.cmake](../../tests/editor_theme_literals.cmake)