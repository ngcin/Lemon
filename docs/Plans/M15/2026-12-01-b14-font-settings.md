# M15 批⑭ —— 编辑器字体 / 字号设置（后置追加）

Status: **✅ 机器面 2026-12-01**（T1–T10 全落：appearance prefs / 字体族回退链 / 全局缩放 1.0·1.25·1.5·2.0 / File → 首选项… 模态 + FilePicker / shell 与 Package·AnimController 像素扫尾 / 单测 36,207（+20）/ 矩阵 8/8 / l0 10/10 / l2 51/51 rc=0（金回放三档零重录）；视觉并入统一窗口 §F；[收口 DevLog](../../DevLog/2026-12-01-m15-b14-font-settings.md)；已提交代码 `b65b23a`，文档随本提交）——依据 [M15.md](./M15.md) 批⑭ · [范围拍板](../../DevLog/2026-11-30-m15-b14-font-settings-scope.md) · [ADR-030](../../ADR/ADR-030-EditorUI-v3-Design-Baseline.md) K2 / S2 / P6。范围两项已拍板：**字体族（auto / 指定 `.ttf`/`.ttc`）+ 全局缩放（1.0 / 1.25 / 1.5 / 2.0，四档；2026-12-01 用户确认含 2.0）**；用户级 prefs 持久化；v1 启动生效、热切换留 v2。入口 = File 菜单「首选项…」模态对话框（2026-12-01 用户确认形状）。

## 1. 目标与范围

**目标**：

- **字体族**：自动（PingFang SC + SFNS / 微软雅黑 / 系统 CJK 候选，批③ 现栈）或用户指定 `.ttf`/`.ttc`；指定失败 → 记录告警并回退自动链（`AddFontDefault` 是最后兜底）。
- **全局缩放**：1.0 / 1.25 / 1.5 / 2.0 四档；字体（行高 22/18）× 缩放，控件高 / 间距 / 圆角 / 图标同乘；保持 `FontSize = 行高` 不变量（批③）。
- **持久化**：复用 `~/.lemon/editor-settings.json` 的 `appearance` 段（`fontPath` / `uiScale`）；不进 `project.lemon` / `.lemon/`。
- **入口**：File 菜单底部「首选项…」→ 模态对话框：字体行（当前值 + 浏览… + 恢复自动）+ 缩放四档 + 「重启后生效」提示 + 保存 / 取消。
- **生效方式**：v1 启动生效；对话框保存后提示重启，运行时不重建图集。

**不做**：逐控件字号 / 任意 px；`code_font` 角色；内嵌字体（ADR-030 K2 维持关闭）；运行时热切换（v2）；新增停靠面板。

## 2. T0 预检（2026-12-01 实读）

| # | 事实 | 证据 |
|---|---|---|
| 1 | 菜单壳在 `BuildMenuBar()`（File/Edit/Assets/Entity/Window/Help）；模态现成模式 = flag + 稳定栈位 `OpenPopup` + `BeginPopupModal`（保存命名 / 未保存确认 / Play 阻断 / 向导 / 新建脚本） | `Editor/App/EditorAppChrome.cpp:101-266`、`:468-500`、`:1008-1200` |
| 2 | 用户级 prefs 已存在：`EditorSettings{language, picker}` → `$HOME/.lemon/editor-settings.json`；路径优先级 = 进程覆盖 → `LEMON_EDITOR_SETTINGS_PATH` → 默认；损坏静默回默认；冒烟族启动改道临时文件 | `Editor/App/EditorSettings.h`、`.cpp:10-75`；`EditorApp.cpp:171-190` |
| 3 | 字体加载 = `LoadPrimaryFont`（mac PingFang SC Regular → 候选表 / win msyh → simhei）+ `LoadLatinFont`（SFNS merge）；`RebuildFonts` 用 `round(em × lineFactor)`；`ApplyScale` 只记账 DPI，style 铺设计值 | `Editor/App/ImGuiBackend.cpp:32-125`、`:190-260` |
| 4 | 运行时字号度量 = `theme::g_fontPrimaryPx/g_fontSecondaryPx` + `SetFontMetrics`；`UiScale() = GetFontSize()/g_fontPrimaryPx`（设计 16px = 1）；`FramePadding.y` 由 `kCtrlH` 与行高推导 | `Editor/Tooling/Theme.h:71-90`；`Theme.cpp:16-22` |
| 5 | 字面色已集中，但自绘 shell 仍有设计像素字面（工具栏 28/78/150/16/18/20/26、状态栏 26/6/3、菜单/页签 28/30/8、工具栏内距 5/2）；面板侧 FilePicker / AssetView / AssetBrowser 已按 `theme::UiScale()` 缩放，PackagePanel / AnimControllerPanel 有 22/26/28/56 等固定值 | `EditorAppChrome.cpp:280-410`、`:540-630`、`:810-860`；`FilePicker.cpp:36-59`；`AssetBrowserPanel.cpp:262`；`PackagePanel.cpp:83-86,314`；`AnimControllerPanel.cpp:47-50,1747` |
| 6 | `--smoke-hidpi` 断言 `LegacySize == FontPrimaryPx()` 且 `[16, 24]`；上界需随缩放预乘，否则 2.0 误红 | `Editor/App/EditorAppSmoke.cpp:2793-2850` |
| 7 | 编辑器内 FilePicker 是模态（`BeginPopupModal`），ADR-024 明确不用 OS 原生对话框；向导「浏览父目录」先关自身模态、Picker 返回后重开（现成先例） | `Editor/Tooling/FilePicker.cpp:578-607`；`EditorAppChrome.cpp:1002-1005,1105` |
| 8 | 单测可链接 `lemon-editor-core`（ImGui-free）；`EditorSettings.cpp` / `FontStack.cpp` 目前编在 `lemon-editor`，需下沉 core 才可入测；`FontStack` 仅依赖 imstb_truetype（ImGui vendored 单头） | `Editor/CMakeLists.txt:20-40,80-120`；`tests/CMakeLists.txt:1-25` |
| 9 | 字符串表 = `Editor/Strings/{zh-CN,en}/chrome.json`；对齐/代码消费键检查 = `Editor/Strings/check_alignment.py`；当前全量 987 键 | `Editor/Strings/chrome.json`；`check_alignment.py` |
| 10 | 回归分级门禁 `tools/gate.sh`（l0/l1/l2）；smoke 回归步骤集中在 `tools/editor-regression.sh`；`--smoke-hidpi` 步不设 `LEMON_NO_HIGHDPI` | `AGENTS.md` 流程约定；`tools/editor-regression.sh:306-308` |

## 3. 设计决定

- **D1 prefs 单文件**：`EditorSettings` 增 `AppearanceSettings{std::string fontPath; float uiScale=1.0f}`；JSON `appearance: {fontPath, uiScale}`；`fontPath` 空 = 自动；`uiScale` 非四档值 → 1.0（加载侧归一，不信任外部值）。版本号 1→2（加载忽略版本）。默认路径：mac/Linux `$HOME/.lemon/editor-settings.json`，Windows `%APPDATA%\Lemon\editor-settings.json`（原生环境无 HOME 的兜底）。
- **D2 字体解析顺序**：`fontPath` 非空先 `LoadFace(path, {}, {}, face0Fallback=true)`；成功即主源（拉丁 merge 仍按平台规则）；失败 → WARN + 自动链。指定 `.ttc` 取 face 0（不做族名选择，v1 简化）。
- **D3 缩放实现**：`theme::g_uiScale`（`SetUiScale/UiScalePref`）；`UiScale()` 改为 `g_uiScale × GetFontSize()/FontPrimaryPx()`——面板既有 `ScaleK()` 消费面自动放大；`RebuildFonts` 的 `primaryPx/secondaryPx` 乘 `g_uiScale`；`ApplyTheme` 的尺寸参数改传 `g_uiScale`（DPI 由 1.92 自动栅格，不入 style 乘法）。
- **D4 shell 令牌**：`Theme.h` 增缩放访问器 `MenuH()/ToolbarH()/TabsH()/StatusH()/Pad()/Gap()`；shell 自绘字面逐点乘 `theme::UiScalePref()`（含工具栏三段、Play 胶囊、状态栏圆点）；面板固定行高（PackagePanel / AnimControllerPanel）同乘。
- **D5 对话框**：File 菜单「首选项…」→ `prefsOpen_` 稳定栈位模态；字体「浏览…」关闭本模态 → `PickerMode::FontFile`（FilePicker，`.ttf/.ttc` 过滤）→ 返回/取消后重开模态（向导先例）；保存 = Load→改→Save，v1 只提示重启。
- **D6 回退链单测**：`LoadFace` 负例（不存在 / 垃圾字节）单测；prefs 非法值单测；正例回退 = `--smoke` 注入坏 `fontPath` 的设置文件，断言 `cjkFont=OK`。
- **D7 冒烟矩阵**：`--smoke-hidpi` 读 `theme::UiScalePref()` 打印并断言 `LegacySize/pref` 落在设计区间；设置文件经 `LEMON_EDITOR_SETTINGS_PATH` 显式注入（冒烟改道让位于显式环境变量——只在临时文件上跑）。矩阵 = 4 档 × 1×/Retina。

## 4. 任务分解

| 任务 | 文件 | 内容 |
|---|---|---|
| T1 | `Editor/App/EditorSettings.h/.cpp` | D1 数据 + 归一 + JSON 读写；`EditorSettings.cpp` 下沉 `lemon-editor-core` |
| T2 | `Editor/App/FontStack.h/.cpp`、`Editor/CMakeLists.txt` | 字体探测/回退策略；`FontStack.cpp` 下沉 core（imstb_truetype 头路径） |
| T3 | `Editor/Tooling/Theme.h/.cpp` | D3 缩放状态 + `UiScale()` 重定义 + D4 访问器；`ApplyTheme` 参数语义改用户缩放 |
| T4 | `Editor/App/ImGuiBackend.cpp/.h` | D2 首选项字体装配；`RebuildFonts` 乘缩放；`ApplyScale` 传缩放铺 style；启动日志 |
| T5 | `Editor/App/EditorApp.h/.cpp`、`EditorAppChrome.cpp` | D5 入口 + 模态 + FilePicker 接线 + 字号浏览/探测/保存 |
| T6 | `EditorAppChrome.cpp`、`PackagePanel.cpp`、`AnimControllerPanel.cpp` 等 | D4 像素字面扫尾（shell + 面板固定行高） |
| T7 | `Editor/Strings/{zh-CN,en}/chrome.json` | 新键（menu.preferences / pref.*）；`check_alignment.py` rc=0 |
| T8 | `Editor/App/EditorAppSmoke.cpp`、`tools/editor-regression.sh`、`EditorApp.cpp` | D7 断言/注入口；矩阵跑数 |
| T9 | `tests/engine/EditorTests.cpp` | prefs 读写 / 非法值 / `LoadFace` 负例单测 |
| T10 | 文档/门禁 | 批文件 Status / M15.md ⑭ 行 / DevLog / WIP / AGENTS 指针；l0 / l1 / l2；冷启动 |

## 5. 验收（机器面）——实测 2026-12-01

- 单测新增 ✓：prefs roundtrip / 非法 uiScale（0.9 / NaN / 负数）/ 非字符串 fontPath / `LoadFace` 缺文件与坏字节负例；**36,207** checks（+20）。
- 回退链 ✓：坏 `fontPath` + 2.0 → WARN 后 PingFang SC，`cjkFont=OK`、`editor-smoke PASS`。
- scale 矩阵 ✓：{1.0, 1.25, 1.5, 2.0} × {`LEMON_NO_HIGHDPI=1`, 默认 Retina} **8/8 PASS**（font 22 / 28 / 34 / 45 px，`scale=` 行同打）；冷启动 0.77–1.07 s。
- 对话框 ✓：`--smoke-prefs`（f5 同入口打开）模态可见 + 缩放生效，裁帧四张（zh 1.25/2.0/自定义、en 1.5）；浏览 / 恢复自动 / 保存 / 取消四路径人工窗口复验（§F）。
- `check_alignment.py` rc=0（全模块对齐 / 代码消费键 725/725）；`Engine/` 零 diff；ctest 4/4。
- 门禁：l0 **10/10**（新增 `prefs smoke`）；l1/l2 结果见 [收口 DevLog](../../DevLog/2026-12-01-m15-b14-font-settings.md)。
- 截帧四要素：随统一走查窗口 §F F7 目检留档。
