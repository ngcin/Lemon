# M15 批① —— 设计令牌与字面色归位

Status: **✅ 机器面 2026-11-29（T0 预检 + T0.5 基线 + T1–T5b 全落；l2 47/48——唯一红 nsi-template = makensis 环境；视觉残差并入 M15 统一窗口；已提交 `5814c85` / `a9ddf51` / `5750b28`；r4 评审修订 lint 加固 `9ea2180`）**——依据 [M15.md](./M15.md) §1 ① / §5 ① · [ADR-030](../../ADR/ADR-030-EditorUI-v3-Design-Baseline.md) S1–S4 / S6 / P6（已追认 2026-11-29）· [批⓪ 方案](./2026-11-29-b0-plan-and-schedule.md) §5 ① / §6.3。关键链位置：⓪ ✅ → **①** → ②；本批只动 `Editor/Tooling/`、`Editor/Panels/TilePalettePanel.cpp`、`Editor/Panels/AnimationPanel.cpp`、`docs/EditorUI/` 治理脚本与 `tests/` 一条断言，`Engine/` 零 diff。

## 1. 目标与范围

**目标**（M15.md ① + ADR-030 S3 / P6）：

- `Theme.h` 扩 token；`Theme.cpp` 全量接线（颜色 / 尺寸字面量 → token）。
- TilePalette 14 处 + Animation 1 处字面色归位（等色优先，`:349` / `:795` 两处已登记色差）。
- `FrameBorderSize` 0 → 1；滚动条滑块在 13px 热区内收细到 5px，**轨道透明**（原生 `ScrollbarPadding` + `ScrollbarBg` α=0，P6）。
- 原型治理：`build-prototypes.mjs` 的 `auditTokens` 改从 `Theme.h` 读 5 枚匿名色、纳入 `link` / `ink`，新增 `auditSpacing`（`ui.mjs` S 表 ↔ `Theme.h`）；`ui.mjs` 头注同步。
- 防回归：新增「`Editor/` 字面色字面量只准在 Theme（豁免仅内容锚定哨兵）」ctest 断言 + 夹具自检（r4；并入现有 `imgui-isolation` 条目，ctest 保持 4/4）。

**不做**：字体栈 / 行高 / 字号实际值（批③）；`textDim` 提亮（批③ 回填 `#9EA0A4`）；图标（批④）；面板功能 / 文案改动；新依赖；`Engine/` 改动。

**边界**：`Theme.cpp` 其余匿名透明 / 派生色（`BorderShadow`、`DockingEmptyBg`、`TableBorderLight`、`TableRowBgAlt`、`ModalWindowDimBg`）本批不扩 token——ADR-030 S3 只列举 5 色；它们仍集中在 `Theme.cpp` 单写点。若评审要求全量 token 化，追加 4 枚 + 约 0.25 日（§7 R6）。

## 2. T0 预检（2026-11-29 实读；HEAD `507b7c2`，工作树干净）

| # | 事实 | 证据 |
|---|---|---|
| 1 | 现有主题 = 16 色 token + `kRounding`，无字号 / 间距 token | `Editor/Tooling/Theme.h:11-33` |
| 2 | 五枚原型引用匿名色：TitleBg / MenuBarBg / TabSelected / Tab / TableHeaderBg；同值可复用：TitleBgActive = MenuBg、TitleBgCollapsed = TitleBg、TabDimmed / ScrollbarBg = TabOff、TabDimmedSelected = TabOn | `Theme.cpp:31-35`、`:60-64`、`:78` |
| 3 | 样式尺寸字面量：圆角 4 / 4 / 4 / 3、边框 1 / 0、WindowPadding 8、FramePadding (8,4)、ItemSpacing (8,6)、ScrollbarSize 13 | `Theme.cpp:10-22` |
| 4 | `FrameBorderSize` 现为 0；它**不是纯绘制量**：窗口内容裁剪顶线 +1px（带标题栏 / 菜单栏）、菜单栏窗口竖滚动条框架顶 +1px、菜单栏底线 / 浮动窗标题栏下横线、单选圆环、进度条填充内缩、child frame / color button 边框；`InnerRect` / `ScrollMax` 不变 | `imgui.cpp:8553,8559`（InnerClipRect）、`:8569-8570`（ScrollMax 用 InnerRect）、`:989`（滚动条顶）、`:7696`（菜单栏线）、`:7584-7587`（标题栏下横线）；`imgui_widgets.cpp:1412-1415`（单选圆环）、`:1474`（进度条内缩）、`:4788`（child frame）、`:6556-6557`（color button） |
| 5 | ImGui 1.92.9b 支持 `style.ScrollbarPadding`（float，默认 2.0），但 `ScrollbarBg` 仍按 `bb_frame` 整块填充；轨道透明必须把 `ScrollbarBg` 置 α=0，仅设 padding 会得到「13px 深色轨道 + 5px 滑块」 | `imgui.h:2426`、`:1945`；`imgui_widgets.cpp:1051-1053`（padding 只缩 grab）、`:1075-1076`（命中用 bb_frame）、`:1126-1128`（背景填满 bb_frame）；`CHANGELOG.txt:1282` |
| 6 | TilePalette 14 处 `ImVec4` 字面量：339 / 344 / 349 / 355 / 358 / 383 / 387 / 419 / 579 / 723 / 759 / 779 / 795 / 796；文件已含 `Theme.h` | `TilePalettePanel.cpp:20`、`:339-796` |
| 7 | Animation 1 处：缩略图缺失占位灰框；文件已含 `Theme.h`，`theme::` 已在用 | `AnimationPanel.cpp:46`、`:169`、`:1467` |
| 8 | 原型 T 表含 `link`；TitleBg / MenuBg / TabOn / TabOff / TableHead 与 Theme.cpp 同值；`INK` 为独立常量；`S` 尺寸表 8 键 | `docs/EditorUI/ui.mjs:11-22`、`:26` |
| 9 | `auditTokens` 现状：5 枚匿名色由正则从 `Theme.cpp` 的 `ImGuiCol_* = ImVec4(...)` 读取；`link` 未入 tmap（`allowed` 白名单）、`ink` 未审计、`textDim` 在 allowed 待批③ | `docs/EditorUI/build-prototypes.mjs:33-37`、`:58-62`（Theme.cpp 解析）、`:76-79`（5 色映射）、`:80-85`（allowed）、`:88-93`（tmap）、`:102`（link 声明不比对） |
| 10 | 门禁区域：`Theme.*` → `Editor/*` → `ed-all`；`TilePalettePanel.cpp` → `ed-tile`；`AnimationPanel.cpp` → `ed-anim`；`Editor/Strings/*` → `ed-i18n` | `tools/gate.sh:236`、`:212`、`:225`、`:235` |
| 11 | quick 九步 = ctest-4-4 / guid-lint / basic-smoke / smoke-close-clean / smoke-close-dirty / smoke-drag / smoke-ui / smoke-assets / hidpi-smoke；check_alignment 入口在 l1；**批收口必须 l2** | `tools/gate.sh:106`、`:305-306`；批⓪ 方案 §6.3「每批 gate l0 / l1，收口 l2」；AGENTS.md「l2 = ci-daily 全量，批收口必过」 |
| 12 | 截帧可达性（T0.5 实测）：`LEMON_SMOKE_*_SHOT_DIR` 只有 ASSETS / YSORT；smoke-tile 末帧停在 TilePalette 新建表单（tilemap 已删/空），solid 角标不可拍；绿色成功消息「tileset 已写入」可见（`:795` 可拍）；组号测试置 5 后归 0、anim 夹具 4 帧全有效 → 组号 / 缩略图占位不可拍；smoke-assets 末帧停性能页签（滚动条不可拍）；`--screenshot` 只拍末帧 | `EditorAppSmokeTile.cpp:223`、`:370-377`、夹具 JSON `:166-186`；`tools/editor-regression.sh:658-660`、`:317-319`；`EditorApp.cpp:1229`、`:1234`；T0.5 三张 before PNG |
| 13 | 防回归可行：`imgui-isolation` 是独立 ctest 条目（`cmake -P` 脚本），把字面色扫描并入同一脚本可保持 ctest 4/4；字面色扫描会命中的现有非 Theme 字面量 = AssetBrowserPanel 3 枚资产类型 tint；透明哨兵在 Icons.h / AssetView.cpp | `tests/CMakeLists.txt:41-42`、`tests/imgui_isolation.cmake`；`AssetBrowserPanel.cpp:99-103`；`Icons.h:19,42`；`AssetView.cpp:81` |
| 14 | 工作树干净；HEAD = `507b7c2`（docs(m15-b0c)） | `git status --short` / `git log --oneline -3`（2026-11-29） |

**结论**：无阻塞未知项；P6 API 已具备；本批不改布局值，但有 §2 #4 的 1px 几何副作用（冒烟像素断言读交换链，l0 真检查；红时先别归因钩子矩形）。批② 仍按关键链先行。

## 3. 令牌设计

### 3.1 颜色（新增 12 枚；现有 16 色值零改动）

| token | 值 | 来源 | 用途 / 消费 |
|---|---|---|---|
| `kTitleBg` | `#161618` | `Theme.cpp:31` | 页签条 / 状态栏 / 菜单条（原型 T） |
| `kMenuBg` | `#212124` | `Theme.cpp:34` | 菜单 / 工具栏；也承接 `TitleBgActive`（同值） |
| `kTabOn` | `#2C2C2F` | `Theme.cpp:62` | 激活页签；也承接 `TabDimmedSelected`（同值） |
| `kTabOff` | `#18191B` | `Theme.cpp:60` | 未激活页签 / `TabDimmed`；**不再承接 ScrollbarBg**（轨道改透明） |
| `kTableHead` | `#242427` | `Theme.cpp:78` | 表头 / 分组行（原型 T） |
| `kLink` | `#6BACEC` | `ui.mjs` `T.link:15` | 选中 / 悬停行上的 accent 链接（批① 登记，⑤⑧⑨ 消费） |
| `kInk` | `#0F1114` | `ui.mjs` `INK:22` | accent 底上的字墨（批① 登记，⑤ 起消费） |
| `kTileIndexText` | `#999999` | `TilePalettePanel.cpp:344` | 瓦片格缺图时的序号文字（等色） |
| `kTileGroupText` | `#8CBFF2` | `TilePalettePanel.cpp:355` | 瓦片组号角标（等色） |
| `kAddCellBorder` | `#738CA6` α0.60 | `TilePalettePanel.cpp:383` | 「+」尾格描边（等色，含 alpha） |
| `kAddCellText` | `#99B3CC` | `TilePalettePanel.cpp:387` | 「+」尾格文字（等色） |
| `kThumbPlaceholderBg` | `#3D3D40` | `AnimationPanel.cpp:1467` | 缩略图缺失占位底（等色） |

> 前 5 枚 = ADR-030 S3 的匿名色收编；`kLink` / `kInk` = S3 明列；后 5 枚 = 面板局部等色归位所需（不新增视觉语义，仅取消字面色）。若评审判 token 膨胀，可退化为最近 token（§5 备注）。

### 3.2 尺寸 / 排版 token（本批接线；布局值不变）

| token | 值 | 来源 / 接线 |
|---|---|---|
| `kMenuH` / `kToolbarH` / `kTabsH` / `kStatusH` | 28 / 38 / 30 / 26 | `ui.mjs` `S:26`；ADR-030 S1；后续批消费（⑤） |
| `kRowH` / `kCtrlH` | 24 / 24 | 同上（⑧⑨ 消费） |
| `kPad` / `kGap` | 8 / 8 | 同上；`kPad` 接 `WindowPadding` 与 `FramePadding.x`，`kGap` 接 `ItemSpacing.x` |
| `kFontPrimary` / `kFontSecondary` | 16 / 13 | 当前值占位；批③ 改按行高定义并回填，其他批不得依赖最终值。**命名注记**：与现有 `av::kFontSecondary`（`AssetView.h:28`）同名不同命名空间，合流前无联动；T1 注释标明 theme 版为全局 token |
| `kWindowRounding` / `kTabRounding` / `kScrollbarRounding` | 4 / 4 / 3 | `Theme.cpp:10-16` |
| `kBorderSize` | 1 | `Theme.cpp:17-18`；批① 把 `FrameBorderSize` 从 0 改 1 |
| `kFramePadY` / `kItemGapY` | 4 / 6 | `Theme.cpp:20-21` |
| `kScrollbarSize` / `kScrollbarInset` | 13 / 4 | `Theme.cpp:22`；P6：`ScrollbarPadding = kScrollbarInset * k` → 13px 热区内 5px 滑块（`IM_TRUNC` 后），热区不变 |
| `kTransparent` | `(0,0,0,0)` | `ImGuiCol_ScrollbarBg`（轨道透明，P6）；透明哨兵语义名 |

## 4. 任务分解（文件级）

### T0 ✅ 批文件 + T0 预检（本文件）

### T0.5 基线截帧（**必须在 T1 前**）

- 先构建当前 HEAD（代码仍零改动），把 `build/mac/Editor/lemon-editor` 拷到 `/tmp/m15-b1-baseline/`（M12 批① 坑②：改完再想比基线只能还原源码重编）。
- 基线截帧（`--screenshot` 末帧整窗；项目目录用 /tmp 空目录自播种）：
  - `--project /tmp/m15-b1-baseline/tile --smoke-tile --frames 200 --validate --no-reopen --screenshot /tmp/m15-b1-baseline/before-tile.png`
  - `--project /tmp/m15-b1-baseline/anim --smoke-anim --frames 141 --no-reopen --screenshot /tmp/m15-b1-baseline/before-anim.png`
  - 可选：`--project /tmp/m15-b1-baseline/assets --smoke --frames 240 --screenshot ...`（滚动条可视面）。
- 出口：三张基线 PNG 落 `/tmp/m15-b1-baseline/`；基线二进制保留。T6 用同一组命令拍 after 图。

### T1 `Editor/Tooling/Theme.h` —— token 扩展

- 在现有 16 色旁新增 §3.1 的 12 色（分组注释：匿名色收编 / 链接与墨色 / 面板局部等色）。
- 新增 §3.2 的尺寸 / 排版 / 透明 token（`inline constexpr float` / `ImVec4`）。
- 不改任何现有 token 的值；`kRounding` 保持 3.0；`textDim` 保持 `#838588`（批③ 再改）。
- 出口：`cmake --build --preset mac` 绿（头文件新增常量不影响 ABI）。

### T2 `Editor/Tooling/Theme.cpp` —— 接线

| 行 | 现值 | 改引 |
|---|---|---|
| `:31` TitleBg | `ImVec4(0.086f,0.087f,0.094f,1)` | `kTitleBg` |
| `:32` TitleBgActive | `ImVec4(0.130f,0.131f,0.141f,1)` | `kMenuBg`（同值，注释注明） |
| `:33` TitleBgCollapsed | `ImVec4(0.086f,...,1)` | `kTitleBg` |
| `:34` MenuBarBg | `ImVec4(0.130f,...,1)` | `kMenuBg` |
| `:35` ScrollbarBg | `ImVec4(0.096f,0.097f,0.105f,1)` | `kTransparent`（**轨道透明，P6**；不再是 kTabOff） |
| `:60` Tab / `:63` TabDimmed | `0.096f...` | `kTabOff` |
| `:62` TabSelected / `:64` TabDimmedSelected | `0.173f...` | `kTabOn` |
| `:78` TableHeaderBg | `ImVec4(0.140f,0.141f,0.151f,1)` | `kTableHead` |

- 尺寸：`WindowRounding` / `ChildRounding` → `kWindowRounding*k`；`TabRounding` → `kTabRounding*k`；`ScrollbarRounding` → `kScrollbarRounding*k`；`WindowBorderSize` 与 `FrameBorderSize` → `kBorderSize*k`（后者 0 → 1）；`WindowPadding` → `kPad*k`；`FramePadding` → `(kPad*k, kFramePadY*k)`；`ItemSpacing` → `(kGap*k, kItemGapY*k)`；`ScrollbarSize` → `kScrollbarSize*k`。
- 新增：`s.ScrollbarPadding = kScrollbarInset * k;`（P6）。`ScrollbarGrab*` 仍用 `kBgMid` / `kBgHover` / `kBgActive`。
- 不动的匿名色：`BorderShadow`、`DockingEmptyBg`、`TableBorderLight`、`TableRowBgAlt`、`ModalWindowDimBg`（§1 边界）。
- 出口：构建绿；启动 Editor 目检一次（边框 1px、滚动条 5px 滑块 + 透明轨道，热区不变）；`--smoke-ui` 不红（样式量不进布局）。

### T3 `Editor/Panels/TilePalettePanel.cpp` —— 14 处字面色归位

- 按 §5 映射表逐行替换；`theme::` 命名空间已可用（文件已含 `Theme.h`）。
- 除 `:349` / `:795` 两处已登记色差外，其余 12 处 Δ≤1/255（视觉等色）；不做任何排版 / 行为改动。
- 出口：构建绿；`--smoke-tile` 绿；基线对照 §5，残差只认 `:349` / `:795`。

### T4 `Editor/Panels/AnimationPanel.cpp` —— 1 处字面色归位

- `:1467` 占位灰框 → `theme::kThumbPlaceholderBg`。
- 出口：构建绿；`anim-chain-smoke` + `anim-chain-smoke-en` 绿（ed-anim 两档）；动画面板左列缺图行 = 等色，截帧不可达（§2 #12），按 hex 等值验收。

### T5 `docs/EditorUI/` —— 原型治理脚本同步

- `build-prototypes.mjs`：
  - 5 枚匿名色改从 `Theme.h` 取（`conv.titleBg = k.TitleBg` 等），`need` 增 `TitleBg / MenuBg / TabOn / TabOff / TableHead`；删除不再使用的 `Theme.cpp` 解析（T2 后正则不再命中这 5 行）。
  - `auditTokens`：`need` 增 `Link / Ink`；`conv.link = k.Link`、`conv.ink = k.Ink`；`tmap` 增 `link: T.link`、`ink: INK`；从 `allowed` 删除 `link`（只留 `textDim` 待批③）；`:102` 的「link 不比对」行改为只列 canvas / grid / page 族；头注同步。
  - 新增 `auditSpacing()`：`S.menu/toolbar/tabs/status/pad/row/ctrl/gap` ↔ `Theme.h` 的 `kMenuH/kToolbarH/kTabsH/kStatusH/kPad/kRowH/kCtrlH/kGap`，任一项不符 → 非零退出；输出逐项 ✓。
- `ui.mjs`：头注 `link` 行改「Theme.h `kLink`（批① 登记后一致）」；`textDim` 行保持「批③ 回填」。
- 口径：按 ADR-030 S6（T 表手写 + `auditTokens` 逐项审计）执行；不引入「T 表从 Theme.h 生成」脚本（M15.md §5 ① 的旧表述以 ADR-030 为准，收批时在 DevLog 记一句）。
- 出口：`node docs/EditorUI/build-prototypes.mjs` rc=0；`git status --short docs/EditorUI` 无 SVG 变化（T 表未改值，8 张应逐字节同）。

### T5b `tests/` —— 字面色字面量防回归断言

- 新增 `tests/editor_theme_literals.cmake`，由 `tests/imgui_isolation.cmake` 末尾 `include()`（保持 ctest 4/4）。
- 规则（r4 订正）：扫 `Editor/**/*.{cpp,h,mm}`；`ImVec4` / `ImColor` 的直接初始化、具名声明、`= {…}` 拷贝列表初始化与 `IM_COL32(r, g, b …)` 里，**前三个通道任一以数字字面量开头即 FAIL**（可带 C 风格 cast 前缀）；实参换行并成一条逻辑行再判；行注释与单行块注释先剥掉。豁免只有两条，都按内容锚定、不按文件或行号：
  - 主题定义面 `Editor/Tooling/Theme.h` / `Theme.cpp`（按完整相对路径；同名文件在别的目录照判）；
  - 全透明哨兵 `(0, 0, 0, 0)` 的各种写法（四通道全零；覆盖 `Icons.h:19,42`、`AssetView.cpp:81`）与 `IM_COL32(255, 255, 255, 255)`（`AddImage` 无着色：`FilePicker.cpp:1007`、`AssetBrowserPanel.cpp:1071`）。
  - r0–r3 对 `AssetBrowserPanel.cpp:101-103` 的整文件路径豁免已撤销：3 枚资产类型 tint 收编为 `kAssetRmlTint` / `kAssetRcssTint` / `kAssetAudioTint`（等色），lint 零文件级豁免。
- 不在范围：裸 u32 / 十六进制色（游戏内容色，语法上分不开）、多行块注释。
- 规则不误伤：`ImVec4(theme::..., 0.55f)` 这类 token 派生透明度、`AnimControllerPanel` 的 `ImVec4{变量...}` 矩形、`TestHooks` 的 `ImVec4{变量...}` 均不以数字开头，不命中。
- 自检（r4 新增）：扫描器是函数 `lemon_theme_literals_scan(<root> <out>)`，先扫 `tests/fixtures/theme-literals/`（应命中 / 不得命中 / 路径豁免三类夹具，期望「文件:行号」逐行写死），再扫真实树；扫描器与夹具任一侧漂了即红。
- 出口：`ctest -R imgui-isolation` 绿；r0 的 A/B = 临时插一枚具名声明 → 红；r4 的 A/B = 撤销整文件豁免后先咬住 `AssetBrowserPanel.cpp:101-103`，收编后复绿；另做 7 组变异（去 `ENCODING UTF-8` / 恢复文件名豁免 / 恢复整文件豁免 / 放宽透明 alpha / 不拼续行 / 不扫 `IM_COL32` / 不剥注释），逐个被自检咬住。

### T6 门禁与收批

- 构建：`cmake --preset mac && cmake --build --preset mac`。
- l0：`tools/gate.sh l0`（quick 九步）。
- l1：`tools/gate.sh l1`。改动面 = `Theme.h/.cpp`（ed-all）+ `TilePalettePanel.cpp`（ed-tile）+ `AnimationPanel.cpp`（ed-anim），ed-all 已是超集；预期为 quick + ed-all 全步。
- l2：`tools/gate.sh l2`（`ci-daily.sh` 全量；**批收口必过**）。若 nsi-template 复现本机 makensis 3.13 环境红，按既有 09 §9 口径隔离复跑并登记 DevLog，不记为代码面红（AGENTS 基线 47/48）。
- `python3 Editor/Strings/check_alignment.py` rc=0（本批无字符串改动，预期数字不变）。
- 单测持平：**36,101** checks（本批不加测试；防线 = T5 审计 + T5b lint）。
- `Engine/` 零 diff；vtable 零新增；金回放不重录（Editor-only；l2 会全量跑，预期三档 mismatches=0）。
- 截帧（T0.5 已拍 before，T6 同命令 after）：机器可拍面 = `:795` 绿色成功消息 + 1px 边框 / 菜单线；`:349` solid 角标、组号角标、动画缺图占位、滚动条均不可稳定摆出（§2 #12），按 §5 hex 等值 + 用户窗口验收，不为本批扩夹具。像素 diff 记录：tile 8881 px / anim 16698 px / assets 16195 px（0.6–1.2%），绿字均值 `(87.7,148.4,88.3) → (102.7,153.4,108.0)`。
- 收批落账：本文件 Status 勾销、M15.md ① 行、WIP.md、AGENTS.md 状态、ADR-030 实施注记（实测数字 / 偏差）、DevLog（`YYYY-MM-DD-m15-b1-design-tokens.md`）。
- 提交拆分（已提交，禁混合携带）：`5814c85` (a) token + 字面色归位 + 审计 / lint（零像素差为主，含 `:349` / `:795` 登记色差）· `a9ddf51` (b) `FrameBorderSize` 0→1 · `5750b28` (c) 滚动条细滑块 + 透明轨道。后续冒烟若红，`git bisect` 可直落到对应增量。

## 5. TilePalette 14 + Animation 1 字面色映射

| 行 | 现字面量 | 目标 token | 说明 |
|---|---|---|---|
| `TilePalettePanel.cpp:339` | `(0.16,0.16,0.17,1)` | `kBgMid` | 2 位小数即 `kBgMid` 舍入形，Δ ≤ 0.002 |
| `:344` | `(0.6,0.6,0.6,1)` | `kTileIndexText` | 等色 `#999999` |
| `:349` | `(0.95,0.40,0.40,1)` | `kTextError` | **登记色差**（Δ 3/14/14 ≈ `#F26666` → `#EF5858`）；碰撞角标，smoke-tile 末帧可拍 |
| `:355` | `(0.55,0.75,0.95,1)` | `kTileGroupText` | 等色 `#8CBFF2` |
| `:358` | `(0.30,0.57,0.85,1)` | `kAccent` | Δ ≤ 0.003 |
| `:383` | `(0.45,0.55,0.65,0.6)` | `kAddCellBorder` | 等色 `#738CA6` α0.60 |
| `:387` | `(0.60,0.70,0.80,1)` | `kAddCellText` | 等色 `#99B3CC` |
| `:419` | `(0.94,0.35,0.35,1)` | `kTextError` | Δ ≤ 1/255 |
| `:579` | `(0.94,0.35,0.35,1)` | `kTextError` | Δ ≤ 1/255 |
| `:723` | `(0.30,0.57,0.85,1)` | `kAccent` | 工具按钮激活底，Δ ≤ 1/255 |
| `:759` | `(0.94,0.78,0.35,1)` | `kTextWarn` | Δ ≤ 1/255 |
| `:779` | `(0.94,0.35,0.35,1)` | `kTextError` | Δ ≤ 1/255 |
| `:795` | `(0.45,0.80,0.45,1)` | `kTextOk` | **登记色差**（Δ ≈ 23/9/30 ≈ `#73CC73` → `#8AD591`）；语义归并，备选 = 新增 `kMsgOk` 等色 token（1 行回退） |
| `:796` | `(0.94,0.35,0.35,1)` | `kTextError` | Δ ≤ 1/255 |
| `AnimationPanel.cpp:1467` | `(0.24,0.24,0.25,1)` | `kThumbPlaceholderBg` | 等色 `#3D3D40`；截帧不可达（§2 #12） |

> 若评审不接受 5 枚面板局部 token：`kTileIndexText` → `kTextDim`（Δ 22/255，批③ 提亮后反而接近原值）、`kTileGroupText` → `kLink`、`kAddCellBorder` / `kAddCellText` → `kTextDim` / `kLink`、`kThumbPlaceholderBg` → `kBgActive`（Δ ≤ 0.021）；代价 = 截帧可见色差 + 语义漂移。

## 6. 出口判据（机器面）

- `Engine/` 零 diff；vtable 零新增；场景 / 资产 schema 不动。
- 构建绿；`gate l0` quick **9/9**；`gate l1` 按区域通过（含 ed-all）；`gate l2` 全量通过（nsi 环境红按既有口径登记）。
- `check_alignment` rc=0；单测 **36,101** 持平；`ctest -R imgui-isolation` 绿（T5b 并入，保持 4/4）。
- `node docs/EditorUI/build-prototypes.mjs` rc=0；`docs/EditorUI/*.svg` 零 diff。
- ImGui ID 冲突 0（冒烟日志）。
- 截帧：T0.5 基线 vs after；机器可拍残差 = §5 `:795` + 1px 边框；`:349` / 组号 / 动画占位 / 滚动条按 hex 等值 + 用户窗口（T0.5 实测不可拍，§2 #12）。
- 冷启动 / Play 进出不作本批判据（无字体 / 图标变更）；批③ ④ 再测。

### 6.1 机器面实测（2026-11-29）

- l0 quick **9/9**；l1 full **46/48**（ctest 单点红 → 隔离 3 次 4/4 绿判抖动；nsi = makensis 环境红）；l2 full **47/48**（仅 nsi；ctest 4/4；bench-survivor 86fps / lights 198fps / td-flow 0.035·0.041ms；金回放三档 mismatches=0）。
- check_alignment **687/687**；单测 **36,101**（floor 35,800）；原型审计 rc=0 / SVG 零 diff；字面色 lint ctest 4/4 + A/B 咬合；`Engine/` 零 diff。
- 截帧：T0.5 before vs after；像素 diff tile **8,881** / anim **16,698** / assets **16,195** px；绿字均值 `(87.7,148.4,88.3)→(102.7,153.4,108.0)`。
- 详情：[DevLog](../../DevLog/2026-11-29-m15-b1-design-tokens.md)。

## 7. 风险 / 待定项

| # | 风险 / 待定 | 处置 |
|---|---|---|
| R1 | Theme.h/.cpp 属全局样式面，l1 归类 ed-all、l2 全量，回归耗时接近 full | 预期内；串行跑，跑前 `pgrep -fl "lemon-editor|lemon-game"` 复核；并行会话窗口避开 |
| R2 | `FrameBorderSize` 1px 非纯绘制：内容裁剪顶线 +1、菜单栏 / 标题栏横线、菜单栏窗滚动条顶 +1、单选圆环、进度条内缩、child frame / color button 边框 | 按 ADR-030 S3 执行；截帧确认；不可接受则回退 `kBorderSize=0` 并记 ADR 修订注记 |
| R3 | `ScrollbarPadding` + 透明轨道改变滚动条视觉 | 热区不变（源码已核）；quick / hidpi-smoke 覆盖；4px 内缩 → 5px 滑块，若过细改 `kScrollbarInset=3.5`（6px）。原型 `scrollThumb` 画了 3% 白轨道底，但 ADR-030 P6 明确「轨道透明」——按 ADR 执行；若实看太裸，回退为 3% 白底（一行） |
| R4 | `:349` / `:795` 色差可见 | 均已登记；T0.5 实测 `:795` 可拍（绿字均值变化吻合 kTextOk），`:349` 不可拍（末帧无瓦片网格）→ hex 等值 + 用户窗口；`:795` 备选 `kMsgOk` 等色 token |
| R5 | 5 枚面板局部 token 超出 ADR S3 列举 | 等色归位所需；替代映射见 §5 注；评审可改判 |
| R6 | Theme.cpp 剩余匿名色未 token 化 | 本批边界；若要求全量，追加 4 枚 + 0.25 日 |
| R7 | T5 生成器改动导致 SVG 重写 | 预期零 diff；若出现 diff，停止收批并核对 T 值是否被误改 |
| R8 | T2 后 5 枚匿名色不再以 `ImVec4` 出现在 Theme.cpp，旧审计正则失配 | T5 同批改从 `Theme.h` 取；先改 T5 再跑生成器，红则停止 |
| R9 | T5b 白名单漏项（评审只列 3 枚透明哨兵） | 实核多出 AssetBrowserPanel 3 枚资产类型 tint；r0–r3 路径豁免并登记；**r4 关闭**：收编为 `kAssetRmlTint` / `kAssetRcssTint` / `kAssetAudioTint`，整文件豁免撤销（零文件级豁免） |
| R10 | `:349` / 组号角标 / 动画缺图占位 / 滚动条无稳定截帧 | T0.5 实测收窄：hex 等值 + 用户窗口；不为本批扩夹具 |

## 8. 关联

[M15.md](./M15.md) · [批⓪ 方案](./2026-11-29-b0-plan-and-schedule.md) · [ADR-030](../../ADR/ADR-030-EditorUI-v3-Design-Baseline.md) · [原型 ui.mjs](../../EditorUI/ui.mjs) · [生成器](../../EditorUI/build-prototypes.mjs) · [Theme.h](../../../Editor/Tooling/Theme.h) · [Theme.cpp](../../../Editor/Tooling/Theme.cpp) · [TilePalettePanel.cpp](../../../Editor/Panels/TilePalettePanel.cpp) · [AnimationPanel.cpp](../../../Editor/Panels/AnimationPanel.cpp) · [AssetBrowserPanel.cpp](../../../Editor/Panels/AssetBrowserPanel.cpp) · [imgui_isolation.cmake](../../../tests/imgui_isolation.cmake) · [09-Testing](../../EngineDesign/09-Testing.md) §8 · [WIP](../../../WIP.md)

## 9. 修订记录

- **r0 2026-11-29**：开批初稿（T0 12 条 + T1–T6 分解）。
- **r1 2026-11-29**：外部评审 12 条逐条回源码核对，**全部成立**，订正并入正文：
  1. T6 补 `gate l2`（批收口必过；批⓪ §6.3 / AGENTS）。
  2. T2 补 `ScrollbarBg = kTransparent`（`ScrollbarEx` 用 `bb_frame` 填充背景，仅 padding 会留 13px 深轨道）。
  3. T5 补「5 枚匿名色审计源改从 Theme.h 取」（T2 后 Theme.cpp 正则失配），并纳入 `link` / `ink`；`:102` 与头注同步。
  4. §5 `:349` 改登记为 `kTextError` 色差归并；T3 / §6 的「零像素差（除 :795）」相应改为「除 :349 / :795」。
  5. 新增 T0.5 基线截帧（改码前唯一时机；M12 批① 坑②）。
  6. 新增 T5b 字面色字面量 lint（并入 imgui-isolation，保持 ctest 4/4）。
  7. T6 补 ADR-030 实施注记、AGENTS 状态同步。
  8. T6 补提交拆分（token+归位 / 1px 边框 / 滚动条）。
  9. §2 结论与 R2 补 `FrameBorderSize` 1px 几何副作用；另补评审未列的两处：child frame、color button。
  10. `kAddCellBorder` 笔误 `#738FA6` → `#738CA6`。
  11. 记 `theme::kFontSecondary` 与 `av::kFontSecondary` 同名不同命名空间。
  12. T4 出口补 `anim-chain-smoke-en`（ed-anim 两档）。
  - 评审未覆盖、本轮补核：T5b 白名单多出 AssetBrowserPanel 3 枚资产类型 tint；`FrameBorderSize` 另影响 child frame / color button；原型 `scrollThumb` 的 3% 白轨道底与 ADR-030 P6「轨道透明」不一致——按 ADR 执行并登记（R3）。
- **r2 2026-11-29（T0.5 实测）**：smoke-tile 末帧停在 TilePalette 新建表单，`:349` solid 角标与组号不可拍；`:795` 绿色成功消息可拍；anim 占位、滚动条不可拍。截帧判据再收窄（机器只认 `:795` + 1px 边框），其余 hex 等值 + 用户窗口；像素 diff / 绿字均值记 T6。
- **r3 2026-11-29（机器面收口）**：l0 9/9 / l1 46/48（ctest 抖动 + nsi 环境）/ l2 47/48（仅 nsi）；单测 36,101 / check_alignment 687/687 / 审计 rc=0 / lint 4/4 / `Engine/` 零 diff；视觉残差并入统一窗口；提交待令。
- **r4 2026-11-30（评审修订：lint 加固）**：批① 提交后评审。代码面（token 值、15 处映射、三提交终态）独立复核无缺陷；缺陷集中在 T5b 这条新防线，逐条探针实测成立并修复（修复提交哈希见 Status）：
  1. `file(STRINGS)` 缺 `ENCODING UTF-8`：默认 ASCII 模式把非 ASCII 字节当分隔符，行号系统性错位（`AnimationPanel.cpp` 3034 行被拆成 4528 元素、`InspectorPanel.cpp` 2316 → 3338），违规文本在中文处截断 → 加上后与物理行数一致。
  2. 违规经 `list(APPEND)` 回收：行内 `;` 被当列表分隔符，一条违规拆成多个 Error 块、行尾注释成孤儿条目 → 改为命中即报 `路径:行号`。
  3. 透明豁免不查 alpha（`ImVec4(0,0,0,0.6f)`、`ImVec4(0,0,0,alpha)` 放行）→ 四通道全零才算哨兵。
  4. 只认「单行、四通道、首通道数字」的 `ImVec4(`（探针 22 例：真命中 3 / 漏检 16 / 误报 1）→ 并入实参续行、三参、科学计数法、`ImColor`、`IM_COL32`、`= {…}`，前三个通道任一数字即命中；注释里的代码不再误报。
  5. `AssetBrowserPanel.cpp` 整文件豁免 → 3 枚 tint 收编为 token（R9 关闭）。
  6. A/B 只测一个具名声明正例 → 扫描器函数化 + 夹具自检（期望逐行写死）+ 7 组变异验证。
  - 顺带订正：`Theme.h` 两处过期注释（「批① 仅 FrameBorderSize 0→1」、kPad / kGap 已接线）、`build-prototypes.mjs:8` 头注、ADR-030 补批① 实施注记。
  - 明确推迟：`build-prototypes.mjs:255` SVG 内嵌文案（改即动 SVG 字节，随下次原型修订）；`FilePicker.cpp:37` 本地 `kRowH`（批⑤ / ⑧ / ⑨ 消费 token 时合并）；两个 `style(editor)` 提交类型不追溯（不改历史）。
  - 给统一人工窗口补两条观察项（非缺陷）：滚动条滑块仍为 `kBgMid` 压 `kBgDeep`（≈1.16:1），原型 `scrollThumb` 是 textDim 45% 透明度（叠底 ≈2.3:1）+ 3% 白轨道、宽 4——R3 只登记了轨道差，R3 的「实看太裸」回退触发应重点看滑块亮度；`:795` 成功绿是 `5814c85` 里唯一截帧可见的色差，等色 `kMsgOk` 备选仍在。