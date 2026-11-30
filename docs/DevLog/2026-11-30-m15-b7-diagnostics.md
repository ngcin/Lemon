# M15 批⑦ 收口 —— 诊断（控制台 chip / 搜索 / Play 分隔 / 空态 + 性能 KPI 与内联条）

- 日期：2026-11-30
- 批文件：[2026-11-30-b7-diagnostics.md](../Plans/M15/2026-11-30-b7-diagnostics.md) · 依据 [M15.md](../Plans/M15/M15.md) ⑦ · [ADR-030](../ADR/ADR-030-EditorUI-v3-Design-Baseline.md) D8 / D9
- 执行：主会话任务书 + `deepseek-implementer`（独立 worktree，detached @ `fa08f16`），主会话逐行审核 + 两轮补充。
- 提交：未提交（随 M15 段落合并时一并提交）。

## 1. 结果

| 项 | 结果 |
|---|---|
| 控制台 | 单行工具条 = 级别 chip ×4（全部 / 信息 / 警告 / 错误，带计数，全部态 accentDim）+ 搜索框（仅过滤 + 命中计数 + Enter 跳转 + Esc 清除）+ 右侧三图标钮（折叠 `Merge` / 自动滚动 / 清空 `Trash`）；日志行 = 级别图标 + 消息（超宽省略号）+ 折叠 ×N 徽标；Play 进入点分隔行；过滤后空态；行离屏剔除（滚动区外只推布局不绘制） |
| 性能 | KPI 行四格（帧率 / GPU / 托管分配 / 热重载，标签 13px + 值 16px + 单位）；帧时间曲线 250×92（1/4 等距横线）+ 系统表并排（窄窗堆叠）；「最近」列内联条（accent α0.25，比例 = 该行 ÷ 全表最大）；底部 GC 状态 + 热重载行 + 重置峰值 + GPU 时间戳 |
| 文案 | `console.clear` 改值（清空）；新增 `console.level_all` / `search_hint` / `play_divider` / `empty_title` / `empty_hint` / `search_info_fmt`；`prof.col_last` / `gc_hot` / `gc_no_host` / `hot_reload_fmt` / `gpu_col` 改值；新增 KPI 四键 + 单位三键 + `prof.kpi_not_collected_fmt`（本批补登）；**`prof.timing_gpu_fmt` / `prof.timing_cpu_fmt` 退役** |
| 纯逻辑 | 新增 `Editor/Panels/ConsoleFilter.h`（`LineVisible` / `CollapseRunEnd`，无 ImGui 依赖）+ 单测 `TestConsoleFilter` 13 条 |
| 钩子 | 新增 `console.search` / `auto_scroll` / `clear` / `chip_{all,info,warn,error}` / `play_divider` / `empty`、`profiler.kpi` / `plot` / `reset_peaks` / `gpu_col`；**`console.collapse` 保留在折叠钮上**（smoke-ui K 段点击） |

## 2. 关键决策

- **控制台「跳转链接」让位（不做）**：引擎日志行只有 `{level, text, seq}`，也没有「打开脚本到行 / 按路径选中资产」的既有动作——接任一动作都是功能面扩张（ADR-030 范围边界 + K5）。`console.jump` 与 ICONS `jump` 不消费，登记相邻 UI 候选待用户窗口裁决。
- **性能面板必须进冒烟可见面**：首版实现后 `ProfilerPanel::OnGui` 在所有冒烟里都在 `BeginPanelWindow` 提前返回（默认底部隐藏页签，smoke-ui 播种还显式关闭它）——新代码一次都没执行过。补：smoke-ui 在 f160 总裁决**之后**重开 Profiler（f161）并 `FocusWindow` 切页签（f163），只切页签、不加断言，不影响 A–L 段既有帧锚。
- **日志行离屏剔除**：行改走 drawlist 直绘后，滚动区外的行不再被 ImGui 的文字裁剪跳过——环里 2048 行长文本会每帧白烤全部字形。`drawRow` / `drawDivider` 取到行矩形后若完全在可视区外，只 `Dummy` 推进不绘制。
- **任务书代码的两处缺陷由实现侧修正并经审核认可**：`if (!ro) BeginDisabled()` 写反（应为 `if (ro)`）；`CalcTextSize(std::string)` 编译错。
- **搜索 = 仅过滤 + 计数**（批⓪ §5 口径），不做命中高亮（避免与 chip / 级别色冲突）。

## 3. 实测与门禁

- 构建：Release 零错误零新增警告；`Engine/`、`tools/`、`BuiltInPanels.h`、`Panel.h` 零 diff。
- 单测：**36,181**（改前 36,168 → +13）；`ctest` 4/4。
- gate **l0 9/9**；gate **l1 34/34**（`--add anim-chain-smoke,anim-chain-smoke-en` 绿）；`check_alignment` rc=0（`690/690`）。
- 截帧：`/tmp/m15-b7/{basic-zh,basic-en,ui-zh,ui-en}.png`——性能面板在末帧可见，逐项核对 KPI 四格 / 曲线 / 系统表内联条 / 底部按钮（zh 与 en 均无越界）。
- 首轮 `ctest` 曾撞 `SceneTests.cpp:930` 的 12ms 计时 sanity（机器 load 高），隔离复跑与全量重跑均绿。

## 4. 残差与移交（并入 M15 统一人工验证窗口）

1. 控制台跳转链接（让位，功能面）。
2. 控制台日志行的 13px 次级字号：行内消息用主字号（与原型一致），**时间列 / 来源列未做**（引擎日志无此数据）。
3. 空态 / Play 分隔行 / ×N 徽标在截帧里未出现（夹具无触发条件：无空过滤、无重复行、末帧不在 Play）——逻辑有纯函数单测与代码审查，观感需人工。
4. 性能面板在真机 4K / Retina 下的 KPI 与表宽适配（hidpi 冒烟只覆盖设计行高与像素密度）。
