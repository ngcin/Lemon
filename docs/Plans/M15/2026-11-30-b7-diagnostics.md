# M15 批⑦ —— 诊断（控制台级别 chip / 搜索 / Play 分隔 / 空态 + 性能 KPI 行 / 系统表内联条）

Status: **🚧 开工 2026-11-30**——依据 [M15.md](./M15.md) §1 ⑦ · [批⓪ 方案](./2026-11-29-b0-plan-and-schedule.md) §5 ⑦ · [ADR-030](../../ADR/ADR-030-EditorUI-v3-Design-Baseline.md) D8 / D9 / D-⑬（控制台搜索、性能 KPI 行为增量件）· [layout-en-narrow.md](../../EditorUI/layout-en-narrow.md) §2 · [text-parity-ui.md](../../EditorUI/text-parity-ui.md) console / profiler 段 · 原型 [`panels.mjs`](../../EditorUI/panels.mjs) `:687-848`（`levelChip` / `logRow` / `consoleBody` / `kpi` / `profilerBody`）。执行 = 主会话任务书 + `deepseek-implementer`（独立 worktree `build/worktrees/m15-b7`，detached @ `fa08f16` + 图标预置），主会话逐行审核；与 ⑥ / ⑩ 文件不相交、并行。

## 1. 目标与范围

- **控制台（D8）**：工具条单行 = 级别 chip 四枚（全部 / 信息 / 警告 / 错误，带计数）+ 搜索框（仅过滤 + 命中计数 + Enter 跳转 + Esc 清除）+ 右侧三枚图标钮（折叠 / 自动滚动 / 清空）；行 = 级别图标 + 消息（超宽省略号）+ 折叠 ×N 徽标；Play 进入点分隔行；过滤后空态。
- **性能（D9）**：KPI 行四格（帧率 / GPU / 托管分配 / 热重载）；帧时间曲线 250×92 与系统表并排（窄窗上下堆叠）；系统表「最近」列内联条；底部 GC / 热重载状态 + 重置峰值 + GPU 时间戳。
- **不做**：控制台跳转链接（§7 让位 1）；日志时间列 / 来源列（引擎日志行无此数据，K5）；时间轴 / 曲线编辑器；`Engine/` 改动；状态栏改动。

## 2. T0 预检（HEAD `fa08f16`；2026-11-30 主会话实读）

| # | 事实 | 证据 |
|---|---|---|
| 1 | ConsolePanel 全貌：工具条 = 清除钮 + 三枚 `CountedFilter` 复选 + 自动滚动 + 折叠复选（钩子 `console.collapse`）；行 = `TextUnformatted`；折叠分组 ×N；右键复制 | `Panels.cpp:53-160` |
| 2 | 日志行 = `{level, text, seq}`，无时间 / 来源 / 跳转目标；环容量 2048，`seq` 单调递增、`Clear()` 不复位 | `Tooling/EditorLog.h:15-62` |
| 3 | `console.collapse` 钩子被 smoke-ui K 段点击（f147 找矩形 → f148 点击 → f151 断言找到）→ 名称与「可点控件」语义必须保留 | `EditorAppSmoke.cpp:1012`、`:1387-1400` |
| 4 | 引擎无「打开文件到行 / 按路径选中资产」动作，唯一外部打开能力 = `RevealInFileManager`；编译错误以绝对路径纯文本入日志 | `Tooling/Reveal.h:14`；`ProjectWizard.cpp:490-500`；`EditorAppScriptReload.cpp:27` |
| 5 | ProfilerPanel：曲线 `PlotLines`（高 60）+ GPU / CPU 文本行 + 4 列系统表 + GC 两行 + 重置峰值 / GPU 列复选；`showGpu_` 默认 true | `ProfilerPanel.cpp:20-116`；`BuiltInPanels.h:488-497` |
| 6 | 现成控件：`av::BeginBar` / `EndBar`、`av::ToolIconButton`（自带 tooltip + 钩子）、`av::EmptyState`、`av::DrawTextEllipsified`、`av::SecondaryFontScope` | `Tooling/AssetView.h:29-82` |
| 7 | 图标已预置：`IconKind::Warn / Err / Info / Merge`（主会话预置，65 枚） | `Tooling/IconKind.h`；[icon-map.md](../../EditorUI/icon-map.md) |
| 8 | 原型：工具条 y6 h24；chip 宽 = 标签 + 计数 + 26；行高 24；分隔行高 26（圆点 + `▶ 进入 Play` + 延伸线）；KPI 四格 x = 8 / 190 / 340 / 516；曲线 250×92；表头 `tableHead` r3；内联条 `max(6, ratio×72)` h6 accent α.25 | `panels.mjs:688-848` |

## 3. 设计决定

- **D1 控制台工具条**：单行，`av::BeginBar(36, true)` … `av::EndBar()`（26 行内：chip 高 24、图标钮 26×24、搜索框高 26）。窄窗降级 = 搜索框先收到下限 120 → 仍不足则隐藏搜索框并清空搜索词（不可见的过滤器不得生效）→ 再不足时右组顺排溢出。登记：Console 单行实际最小可用宽 ≈ 380；对照表登记值 240 是原型口径，批⑫ / ⑬ 复核更新。
- **D2 级别 chip**：`DrawLevelChip(label, count, on, countColor)` = `InvisibleButton`（ID 取 label）+ drawlist：高 24、圆角 3、底 on ? `kAccentDim` : `kBgMid`、宽 = 标签宽 + 计数宽 + 20、内距 10；标签 13px（on ? `kTextBright` : `kTextDim`），计数右对齐 13px countColor（信息 `kTextDim`；警告非零 `kTextWarn`；错误非零 `kTextError`）。`全部` on = 三位全开，点击 = 全开；其余点击翻转该位。钩子 `console.chip_{all,info,warn,error}`。
- **D3 搜索**：前缀 `IconKind::Search` 16px + `InputTextWithHint("##console_search", console.search_hint)`，宽 = 剩余（下限 120；放不下则溢出滚动）；13px；过滤 = 级别掩码 + 大小写不敏感子串（ASCII）；右下角常驻 13px `kTextDim` 计数 `console.search_info_fmt`；Enter = 跳到下一条匹配行（`SetScrollHereY(0.5f)`，本帧暂停自动滚动）；Esc = 清空并失焦；搜索词变化时匹配游标复位。折叠态下过滤作用于组首（与级别过滤同口径）。钩子 `console.search`。
- **D4 右侧三钮**（左 → 右）：折叠 `IconKind::Merge`（`collapse_`，tooltip `console.collapse`，**钩子名保持 `console.collapse`**）/ 自动滚动 `IconKind::ChevronDown`（`autoScroll_`，钩子 `console.auto_scroll`）/ 清空 `IconKind::Trash`（`app.Log().Clear()`，tooltip `console.clear`，钩子 `console.clear`）；统一 `av::ToolIconButton`；右对齐，放不下则顺排。
- **D5 日志行**：高 24；悬停底 `kBgHover` 圆角 3（仅悬停，不新增点击语义）；级别图标 16px 圆心 x = 20（err `kTextError` / warn `kTextWarn` / info `kTextDim`）；消息主字号 x = 36，色 = 既有 `LineColor`；可用宽不足走 `av::DrawTextEllipsified`；折叠 ×N 徽标 = 胶囊高 18 圆角 9 底 `kPopupBg` + 1px `kBorder`，13px `kTextDim`，位于消息右侧 8px（有徽标时消息可用宽先扣除）。不画时间列 / 来源列。
- **D6 Play 分隔行**：`app.Ctx().Playing()` 上升沿记 `playDividerAfterSeq_ = snap.empty() ? 0 : snap.back().seq`（`UINT64_MAX` = 无）；遍历快照时在首条 `seq > 锚` 的行**之前**画（被过滤的行也占位），循环结束仍未画则在末尾补画。样式：高 26、圆点半径 3 `kAccent`（圆心 x = 14）、`▶ ` + `console.play_divider` 13px `kAccent`（x = 24）、自文字末 + 12 到右缘 − 8 的 1px `kBorder` 横线（行竖直中点）。钩子 `console.play_divider`。
- **D7 空态**：可见行为 0 时 `av::EmptyState(console.empty_title, console.empty_hint)`；钩子 `console.empty`。
- **D8 KPI 行**：高 42 + 分隔线；四格 x 偏移 0 / 182 / 332 / 508（放不下则后格顺延裁切，不换行）；每格 = 标签 13px `kTextDim` + 值 16px + 单位 13px `kTextDim`（值后 6px）；格间 1px 竖线 `kBorder` α0.6。值：帧率 `%.0f`（`kTextBright`；`prof.unit_fps`）/ GPU `showGpu_ && gpu.valid ? %.2f : "-"`（`prof.unit_ms`）/ 托管分配 `hasGc ? perFrame : "-"`（无读数 `kTextDim`；0 → `kTextOk`，> 0 → `kTextError`；`prof.unit_per_frame`）/ 热重载 `reloads`（`leaks > 0 ? kTextError : kTextBright`；单位 = `prof.kpi_not_collected_fmt`）。钩子 `profiler.kpi`。
- **D9 曲线 + 系统表**：可用宽 ≥ 600 并排（曲线 250×92 在左、间距 16），否则上下堆叠（曲线宽 = 可用宽）；曲线 `PlotLines` 线色 `kAccent`、底 `kTitleBg`，叠 3 条 1/4 等距横线 `kBorder` α0.45，overlay 沿用 `prof.plot_overlay_fmt`；表头底 `kTableHead`、13px `kTextDim`；行高 24、斑马纹沿用 `TableRowBgAlt`；系统名 / 最近 = 主字号 `kText`，峰值 = `kTextDim`，次数 = 13px `kTextDim`；最近列内联条 = 行竖直中点、高 6、圆角 3、`kAccent` α0.25，长 = `max(6, ratio × 可用)`，ratio = 该行 lastMs ÷ 全表最大 lastMs，可用 = 列宽 − 数值宽 − 8，条在数值左侧。列宽：系统伸缩 / 最近 120 / 峰值 70 / 次数 80。
- **D10 底部**：行 A = 左 GC 状态（13px；无宿主 `prof.gc_no_host` `kTextDim`；有分配 = `prof.gc_per_frame_fmt` + `prof.gc_hot` `kTextError`；零分配 = `prof.gc_zero` `kTextOk`；超宽省略）+ 右侧 `prof.reset_peaks` 按钮（13px、高 22、宽 = 文字 + 16）与 `prof.gpu_col` 复选（13px，切 `showGpu_`）；行 B = `prof.hot_reload_fmt`（13px；`leaks > 0` → `kTextError`，否则 `kTextDim`）。钩子 `profiler.reset_peaks` / `profiler.gpu_col`。
- **D11 去重**：帧率 / GPU 数值已进 KPI 行，原 `prof.timing_gpu_fmt` / `prof.timing_cpu_fmt` 文本行**退役**（双 locale 同步删）；拟用新增键 `prof.gc_ok_fmt` / `prof.hot_summary_fmt` **不采用**（底部沿用既有键，数值已在 KPI）。
- **D12 单测**：纯逻辑抽到 `Editor/Panels/ConsoleFilter.h`（无 ImGui 依赖）：`LineVisible` / `CollapseRunEnd`；`TestConsoleFilter()` 登记在 `tests/engine/EditorTests.cpp` 的 `TestIconPipeline` 之后。

## 4. 文案（zh-CN / en 同批；键面 = [text-parity-ui.md](../../EditorUI/text-parity-ui.md)）

**console.json**

| 键 | 动作 | zh | en |
|---|---|---|---|
| `console.clear` | 改值 | 清空 | Clear |
| `console.level_all` | 新增 | 全部 | All |
| `console.search_hint` | 新增 | 搜索日志… | Search logs... |
| `console.play_divider` | 新增 | 进入 Play | Enter Play |
| `console.empty_title` | 新增 | 当前过滤下没有日志 | No logs match the current filters |
| `console.empty_hint` | 新增 | 调整级别筛选或搜索关键字 | Adjust the level filters or search text |
| `console.search_info_fmt` | 新增 | {0} 个匹配 · Enter 跳转 · Esc 清除 | {0} matches · Enter to jump · Esc to clear |
| `console.jump` | 不采用 | — | —（§7 让位 1） |

**profiler.json**

| 键 | 动作 | zh | en |
|---|---|---|---|
| `prof.col_last` | 改值 | 最近 | last（不变） |
| `prof.gc_hot` | 改值 | ⚠ 有 GC 分配（目标为零）（前导两个空格） | ⚠ GC allocation (should be zero)（前导两个空格） |
| `prof.gc_no_host` | 改值 | GC：未加载脚本 | GC: no scripts loaded |
| `prof.hot_reload_fmt` | 改值 | 热重载：{0} 次｜未回收 {1} 次（约 {2} KB） | Hot reloads: {0} \| not collected: {1} (about {2} KB) |
| `prof.gpu_col` | 改值 | GPU 时间戳 | GPU timestamps |
| `prof.kpi_fps` | 新增 | 帧率 | FPS |
| `prof.kpi_gpu` | 新增 | GPU | GPU |
| `prof.kpi_gc` | 新增 | 托管分配 | Managed alloc |
| `prof.kpi_hot_reload` | 新增 | 热重载 | Hot reloads |
| `prof.unit_fps` | 新增 | FPS | FPS |
| `prof.unit_ms` | 新增 | ms | ms |
| `prof.unit_per_frame` | 新增 | B/帧 | B/frame |
| `prof.kpi_not_collected_fmt` | 新增（本批补登） | 次 · 未回收 {0} | · {0} not collected |
| `prof.timing_gpu_fmt` / `prof.timing_cpu_fmt` | 退役 | — | —（D11） |
| `prof.gc_ok_fmt` / `prof.hot_summary_fmt` | 不采用 | — | —（D11） |

> 对照表重基线（已应用键迁「保留」、退役键入「删除」、新键登记、统计回填）由主会话在集成时做——子智能体不改 docs（批⑤ DevLog 教训 5）。

## 5. 任务分解

| 任务 | 文件 | 内容 |
|---|---|---|
| T1 | `Editor/Strings/{zh-CN,en}/console.json`、`profiler.json` | §4 表 |
| T2 | `Editor/Panels/ConsoleFilter.h`（新）、`tests/engine/EditorTests.cpp` | D12：纯逻辑 + `TestConsoleFilter` |
| T3 | `Editor/Panels/Panels.cpp:53-160` | D1–D7 ConsolePanel |
| T4 | `Editor/Panels/ProfilerPanel.cpp:20-116` | D8–D11 |
| T5 | — | 验证：构建 · gate l0 · l1 `--add anim-chain-smoke,anim-chain-smoke-en` · 截帧 zh / en |
| T6 | — | 落账（主会话）：DevLog / M15.md / WIP / AGENTS / text-parity 重基线 |

## 6. 验收判据

- **控制台**：单行工具条（窄则横向滚动）；四 chip 计数与既有 `n[3]` 一致；搜索过滤 / 计数 / Enter / Esc 生效；Play 进入后出现分隔行；清空后空态两行居中；`console.collapse` 钩子仍可被 smoke-ui K 段点击。
- **性能**：KPI 四格数值 = 既有数据源；内联条随 lastMs 比例；窄窗堆叠；`showGpu_` 切换生效。
- **门禁**：gate l0 9/9；l1 + `--add anim-chain-smoke,anim-chain-smoke-en` 全绿（编译错误长行不破坏布局）；单测增加（`TestConsoleFilter`）；`Engine/` 零 diff；ctest 4/4（含 imgui-isolation 字面色 lint）；`check_alignment` 全绿；ImGui ID 冲突 0。
- **截帧**：`/tmp/m15-b7/{ui-zh,ui-en}.png`（`--screenshot` 末帧）。

## 7. 风险与让位

- **让位 1（不做）：控制台跳转链接**。引擎日志行无跳转目标，也无「打开到行 / 按路径选中资产」的既有动作——接入任一动作都是功能面扩张（ADR-030 范围边界「不做新功能」；K5 内容跟引擎现状）。`console.jump` 与 ICONS `jump` 不消费；登记相邻 UI 候选，待用户窗口裁决。
- **让位 2**：搜索 = 仅过滤 + 计数（不做命中高亮；批⓪ §5 口径）。
- **R1** `console.collapse` 钩子名 / 可点击性是 smoke-ui 钉板。
- **R2** 行绘制全走 drawlist + `Dummy` 推进，行不新增 `Selectable`（避免引入选择语义与 ID 冲突）。
- **R3** 折叠分组逻辑原样迁移（同级别同文本连续并组）。
- **砍单顺序**（ADR-030）：搜索 → KPI 行；**不砍**：chip、Play 分隔、空态、内联条。

## 8. 实测与收口（待填）

- 构建 / 门禁 / 单测 / 截帧 / 残差登记。
