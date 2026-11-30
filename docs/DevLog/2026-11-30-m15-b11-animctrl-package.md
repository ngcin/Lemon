# M15 批⑪ 收口 —— 动画状态机 + 构建（打包）面板

- 日期：2026-11-30
- 批文件：[2026-11-30-b11-animctrl-package.md](../Plans/M15/2026-11-30-b11-animctrl-package.md) · 依据 [M15.md](../Plans/M15/M15.md) ⑪ · [ADR-030](../ADR/ADR-030-EditorUI-v3-Design-Baseline.md) K8 / D-⑧ / D-⑨ / D-⑪ · [text-parity-animctrl.md](../EditorUI/text-parity-animctrl.md) · [text-parity-ui.md](../EditorUI/text-parity-ui.md)
- 执行：主会话任务书 + `deepseek-implementer`（独立 worktree，detached @ `fa08f16`），主会话逐行审核。
- 提交：未提交（随 M15 段落合并时一并提交）。

## 1. 结果

| 区 | 结果 |
|---|---|
| 状态机画布 | 32px 点阵（图空间网格、随缩放、< 8px 不画、只画裁剪内）；右下缩放牌（22 高 / 13px / `%.0f%%`）；节点六态（普通 `kBgMid`+1px `kBorder` / 选中 `kAccent` 2px + 亮字 / 不可达整卡 α0.55 + 暗字 / Entry 图标 + 标签 / 终态内框 / Play 当前态外扩 3px `kAccent`）；Any 节点 `kTableHead` 底 + **虚线** + `Branch` 图标；边标签加 `kTitleBg` r3 底框（不参与命中）；ghost 拖线改 5/4 虚线 |
| 顶栏 | 宽 < 520 时 entry 折第二行；保存键固定右上 66×26；脏点保留原文本；只读语义不变 |
| 检查器 | 节点标题前置 `State` 图标、边头行前置 `Transition`、参数表头 `Grid` 图标 + 右端 `{n}/8` 计数；三个钩子 `animctrl.insp.node` / `.insp.edge` / `.canvas` 原位 |
| 构建面板 | 状态条五态（`Clock`/`Check`/`Err`/`Close`/`Info` + 文字 + running 取消 60×22）；「产物形态」13px 小标题 + 两复选框一行；输出目录行 + 右侧 64×24；整行 `kAccentDim` 开始键 + `Play` 图标（无项目时右端 13px warn）；前置检查 **chips**（22 高 / 3.5 圆点 / MISSING 红字 / 6 间距折行）；日志区 `kTitleBg` + 1px `kBorder` + r3、22 行高、result 行 α0.12 底 + 3px 左条 + `Check`/`Err` 图标、stage 行 accent、恒滚尾、空态居中 13px |
| 文案 | `animctrl.*` 31 改 + 3 新、`anim.lint.*` 5 改、`package.*` 6 改 + 2 新、`panel.package` 打包 → 构建——全部由主会话脚本从对照表写入 |
| 行为 | `PackageRunner` 调用 / `Options` 组装 / dryRun 冒烟路径 / 建边拖线 / Play 只读 全未动；`package.start` 钩子语义改为恒登记按钮矩形（D8.7） |

## 2. 关键决策与实现侧修正

- **浮动窗首用尺寸**（任务书未列）：两个面板改为浮动首用时按内容自动定宽会缩到约 204 / 305 px（新窄顶栏 / 新面板布局），画布与日志不可用。加 `ImGuiCond_FirstUseEver` 首用尺寸 1040×680（状态机）与 640×560（构建），与原型主窗一致；用户停靠 / 改尺寸后 ini 记忆优先。
- **输出目录输入框宽度**用 `-(64 + gap)` 而非 `-1`：`-1` 与右侧 64 宽按钮同排几何上不可共存。
- **Any 的「选中」**取自当前选中的 any 边（引擎无 Any 本体选中态）；Entry 图标随缩放，Any 图标固定 16px 与既有 13px 文案对齐。
- **构建面板「按 D-⑨ 只显示最后一条 probe 行」**：chips 由该行 token 生成（不是全部探测项）——遵守 D-⑨「跟引擎现状」。

## 3. 实测与门禁

- 构建 rc=0（零新增警告）；`ctest` 4/4；单测 **36,187**（+4 图标计数）。
- gate **l0 9/9**；gate **l1 PASS=42 FAIL=0**（`--add anim-chain-smoke,anim-chain-smoke-en,package-panel,package-win-dry`）；最终二进制定向复跑三绿。
- 截帧：`/tmp/m15-b11/{anim-zh,anim-en,anim-zh-sel,anim-en-sel,anim-zh-params,anim-zh-term,anim-zh-ring,pkg}.png`。`--smoke-anim` 的末帧（f140）在帧内关闭了状态机窗，故必拍两张不含工作台；用早停诊断帧（127/131/133/140）取到画布 / 检查器 / 终态 / 参数表证据（图为有效证据，冒烟判决因提前截断而 rc=1，与外观无关）。
- 工作树侧 `check_alignment` 曾红（`anim.set.footnote`）：b11 从 HEAD 建树，`AnimationPanel.cpp` 为旧版仍消费该键；主树 ⑩ 已删该行，合并后 715/715 通过。

## 4. 残差（并入 M15 统一人工验证窗口）

1. 不可达节点 α0.55、Play 当前态 accent 环、running 状态条 + 取消键：夹具无对应状态，无截帧证据（代码级确认）。
2. 终态角标字色保留现状 `TextDisabled`（只要求框改 warn）。
3. 原型 `L.ac.exitTime` / `AC_TERMS` 仍作「段末」，与 T03「Has Exit Time 保留英文」不一致——原型侧文案问题，登记不动。
4. 前置检查 chips 只反映最后一条 probe 行（D-⑨）。
