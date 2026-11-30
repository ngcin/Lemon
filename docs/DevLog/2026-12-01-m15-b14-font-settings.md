# M15 批⑭ 编辑器字体 / 字号设置 —— 机器面收口（2026-12-01）

## 1. 范围与决策

- 依据：[批文件](../Plans/M15/2026-12-01-b14-font-settings.md) · [范围拍板](./2026-11-30-m15-b14-font-settings-scope.md) · ADR-030 K2 / S2 / P6。
- 用户 2026-12-01 两次确认：
  - 缩放档位 = **1.0 / 1.25 / 1.5 / 2.0**（范围拍板 ⑭-1 的三档 + 验收矩阵的 2.0 取并集）；
  - 入口形状 = **File 菜单「首选项…」→ 模态对话框**（字体族 + 字号/缩放 + 重启提示）。
- 口径：字体族 = auto（系统栈）或指定 `.ttf`/`.ttc`；字号 = **全局缩放**（字体行高 22/18 × 缩放，控件高/间距/图标同乘），不开放独立 px；v1 启动生效，热切换留 v2。

## 2. 落地

| 面 | 改动 |
|---|---|
| 数据层 | `EditorSettings.appearance{fontPath, uiScale}`；值域四档归一（非法/NaN/负数 → 1.0）；JSON `appearance` 段 + version 2；仍在 `~/.lemon/editor-settings.json`（Windows `%APPDATA%\Lemon\editor-settings.json`；沿用 language / picker 同一文件，不新建 Application Support 路径） |
| 字体装配 | `ImGuiBackend::Init` 读 prefs；用户字体优先（face 0，自带拉丁 → 不 merge SFNS）；失败 WARN + 自动栈（PingFang SC → 系统 CJK → `AddFontDefault`） |
| 缩放 | `RebuildFonts` 字号乘 `uiScale`；`ApplyTheme(uiScale)` 铺 style；`theme::UiScale()` 改为 `uiScale × GetFontSize()/FontPrimaryPx()`（FilePicker / AssetView / AssetBrowser 既有 `ScaleK()` 消费面自动跟随）；shell 令牌访问器 + 自绘字面逐点乘 `theme::S()` |
| 入口 | File → 「首选项…」（`IconKind::AssetFont`）→ 模态：字体行（当前值 / 浏览… / 恢复自动 / 族名样式 / 坏文件红字）、四档 RadioButton、重启提示、保存 / 取消；浏览走编辑器 FilePicker（`.ttf/.ttc`，模态互斥关闭-重开，向导父目录同款） |
| 字号扫尾 | shell（菜单/工具栏/页签/状态栏/Play 胶囊）、PackagePanel（chip/状态条/日志行/按钮）、AnimControllerPanel（图节点/顶栏） |
| 测试 | engine-tests prefs 读写 / 非法值 / `LoadFace` 缺文件与坏字节负例；`--smoke-prefs` 模态可见 + 缩放生效；`--smoke-hidpi` 打印 `scale=` 并按缩放归一断言；回归新增 `prefs smoke` 步 |

## 3. 实测

- 构建：`cmake --build --preset mac` 绿（仅既有 imstb 未用函数警告）。
- 单测：**36,207** checks（36,187 → +20；floor 35,800）。
- ctest 4/4；`check_alignment.py` 全模块对齐、代码消费键 725/725；文案 987 → **998** 键（chrome +11，zh/en 同步）。
- 缩放矩阵（`--smoke-hidpi`，设置档经 `LEMON_EDITOR_SETTINGS_PATH` 注入）：
  - 1.0 → font 22.0px；1.25 → 28.0；1.5 → 34.0；2.0 → 45.0；
  - 四档 × {1×, Retina 2.0} = **8/8 PASS**（`density=2.00 font=.. scale=..` 行留档）。
- 回退链：坏 `fontPath` + 2.0 → WARN 后 PingFang SC 装载，`cjkFont=OK`、`editor-smoke PASS`。
- 自定义字体：`STHeiti Light.ttc` + 1.25 → `使用首选项字体`，size 20/16（factor 1.000），`cjkFont=OK`；冷启动 1.07 s（默认栈 0.77–0.82 s，均 < 2 s）。
- 对话框截帧：`/tmp/m15-b14/prefs-{1.25,2.0,custom}.png`、`prefs-en-1.5.png`（zh/en × 自动/自定义 × 1.25/1.5/2.0）。
- 门禁：l0 **10/10**（新增 prefs 步）；l2 见 §5。

## 4. 已知限制 / 风险

- 用户 `.ttc` 取 face 0（不做族名选择）：如 STHeiti 首 face 为 `Heiti TC Light`，简繁字形可能不是用户预期——v2 可加 face 选择。
- 1600×900 下 150–200% 缩放后，默认停靠宽度里的面板内容变窄（文本截断/滚动），属整界面缩放的固有行为；可拉宽停靠或放大窗口。已写入统一走查 §F F7。
- 字体探测在 UI 线程读文件（PingFang 78 MB 时一次性 ~百毫秒），只发生在打开首选项/选文件之后。
- v1 保存后需重启；对话框内已明示。

## 5. 门禁与后续

- l0：收口树重建后 `tools/gate.sh l0` → PASS=10 FAIL=0（ctest + 8 冒烟 + lint）。首轮 `smoke-assets` 在 l2 重载后抖红（26 s 两试均红）；`--only smoke-assets` 隔离复跑 **1/1 绿**（13.2 s），次轮 l0 全绿——按 09 §9 既有注入抖动位口径处置，非本批引入。
- l2：`tools/gate.sh l2` → **rc=0**：回归 full **51/51**（新增 `prefs smoke`；nsi-template 本轮绿）· bench-survivor **74 fps**（≥65）· bench-lights **172 fps**（≥55）· bench-td-flow multi/single **0.051 / 0.042 ms**（≤2）· 金回放三档 **sim-st 169 s / sim-mt 108 s / script 38 s，mismatches=0**。
- 备注：l2 启动后补了 Windows-only 默认路径分支（`%APPDATA%\Lemon\`）与两处 shell 字面缩放（1.0 下逐值同）；macOS 预处理不编译 Windows 分支，收口后重建 + l0 复跑仍绿。
- 视觉验收：并入 [统一走查清单](../Plans/M15/2026-11-30-walkthrough-m15.md) §F（四档缩放 × 1×/Retina、字体族切换与回退、四要素截帧）。
- 提交：代码 `b65b23a`；文档随本提交。工作树并含 M9 S6 并行改动（`demo/battle-test/`、M9 文档），本批未触碰。
