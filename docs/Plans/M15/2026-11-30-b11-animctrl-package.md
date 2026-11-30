# M15 批⑪ —— 动画状态机 + 构建（打包）面板（按原型重做外观与文案）

Status: **📋 侦察完成 · 待开工**（2026-11-30 只读侦察落账；**必须排在 ⑩b 之后**——两批共用 `Editor/Strings/{zh-CN,en}/anim.json`）——依据 [M15.md](./M15.md) §1 ⑪ · [批⓪ 方案](./2026-11-29-b0-plan-and-schedule.md) §5 ⑪ · [ADR-030](../../ADR/ADR-030-EditorUI-v3-Design-Baseline.md) K8 / D-⑧ / D-⑨ / D-⑪ · [text-parity-animctrl.md](../../EditorUI/text-parity-animctrl.md) · [text-parity-ui.md](../../EditorUI/text-parity-ui.md) package 段 · 原型 [`ondemand.mjs`](../../EditorUI/ondemand.mjs) 状态机段 `:19-407` 与构建段 `:48-563`。执行方式：主会话任务书 + `deepseek-implementer`，独立 worktree。

## 1. 目标与范围

- **动画状态机**（`prototype-animcontroller.svg`）：画布点阵网格 + 右下缩放牌；节点六态（普通 / 选中 / 不可达 dim / Entry 图标 / 终态 warn 内框 / Play 当前态）；Any 节点**虚线框 + `branch` 图标**；边标签加底框、ghost 拖线改虚线；顶栏窄窗（< 520）entry 折行；状态 / 过渡 / 参数三种检查器加图标与小标题。
- **构建面板**（`prototype-package.svg`）：状态条（28 高 `kTitleBg` + 状态图标 + running 时取消键）；「产物形态」小标题 + 两复选框一行；开始按钮整行（`play` 图标 + `kAccentDim`）；前置检查改 **chips**（22 高、绿/红圆点、MISSING 红字、超宽折行）；日志区独立底色 + 边框 + result 行左条与图标；`package.*` 与 `panel.package` 文案按 D-⑧（打包 → 构建）。
- **不做**：状态机画布的结构性交互变更（拖线 / 建边 / 平移缩放的语义不动）；`Engine/` 改动；`package.probe` 显示范围（D-⑨：只显示最后一条，跟引擎现状）；`PackageRunner` 接口扩展（探测仍是日志行前缀解析）。

## 2. T0 预检（HEAD `fa08f16`；2026-11-30 只读侦察）

| # | 事实 | 证据 |
|---|---|---|
| 1 | 画布：节点 160×56 r6；底色 `ImGuiCol_FrameBg`（选中 α1.0 / 否则 0.7），边框选中 `edgeSelCol` 2px / 否则 `Border` 1px；标题 13px×zoom（可达 `Text` / 不可达 `TextDisabled`）；**无节点体悬停底、无网格、无缩放角标** | `AnimControllerPanel.cpp:44-46`、`:1495-1504`、`:968-1554` |
| 2 | Entry = 右上角文字（无图标）；终态 = 内缩 3px 双框 + 左下「T」；Play 当前态 = 外扩 2px `kTextWarn` 3px 框 | `:1505-1519`、`:1521-1524` |
| 3 | 边：**直线**（端点 = 中心连线与节点边界交点）；同向叠边外错 8px、双向各偏 10px；选中 `ButtonActive` / 否则 `TextDisabled`；箭头 11/9×zoom；**标签无底框**；ghost 拖线实线 + 4px 圆点 | `:1056-1130`、`:1447-1471`、`:1416-1417` |
| 4 | Any 节点：`FrameBg` 实线框 + 文字 `animctrl.any.label`；**非虚线、无 branch 图标**；hover 显示四向把手 + tooltip | `:146-171`、`:1533-1546` |
| 5 | 顶栏：名称 / entry Combo / 保存 / 未保存 / 保存消息；**无面包屑**；窄窗无折行规则（画布与检查器按宽 640 切换 58% / 上下堆叠） | `:1622-1658`、`:1680-1719` |
| 6 | 检查器：节点（名称 / 设为入口 / 终态 / 出边列表 / + Edge / 删除状态）、边（求值序 / 目标 / Has Exit Time / 条件行 / + Cond / 删除边）、参数表（`CollapsingHeader`，≤8）；**无 state/transition/sliders 图标、无计数小标题** | `:651-934` |
| 7 | 钩子：`animctrl.insp.node`（节点检查器**标题文字**矩形）、`animctrl.insp.edge`（边检查器头行文字矩形）、`animctrl.canvas`（画布矩形）、`animctrl.begin` / `skip`；Package 侧 `package.start`（开始按钮，无项目时退化为提示文字） | `:731`、`:807`、`:982`、`:1565-1569`；`PackagePanel.cpp:101` |
| 8 | 冒烟钉板：`--smoke-anim` f33–38（无头 API 链：加态 / 存盘回读 / 悬空拒绝 / 布局落位 / 建边撤销重做 / Any 边）、f126–133（把手注入建边会话、Play 只读下画布仍可缩放、`animctrl.begin` 时必须有 `canvas` + `insp.node`）、f138–140（终态黄字链）；`package-panel` 步 = `--project demo/svr-test --smoke-package --frames 420`，断言 `package-smoke: ... => OK` | `EditorAppSmoke.cpp:1802-1980`、`:2395-2479`、`:2564-2606`；`EditorAppSmokePackage.cpp:17-46`；`tools/editor-regression.sh:578-581` |
| 9 | 文案：`animctrl.*` 49 键 + `anim.lint.*` 5 键（**lint 五键由 AnimationPanel 消费**，不归本批代码）；package 15 键 + `panel.package`（panels 模块）；改 32 + 新增 3（状态机）、改 6 + 新增 2（构建） | `text-parity-animctrl.md:19-64`、`text-parity-ui.md:54-72` |
| 10 | 原型差异清单（影响验收）：无点阵网格 / 无缩放牌 / 无节点体悬停 / Any 非虚线且无 branch / Entry 无图标 / 边标签无底框 / 检查器无图标与计数 / Package 无状态条与图标 / 探测是着色文本非 chips / 无「产物形态」标签 / 日志无独立底色 | `ondemand.mjs:131-170`、`:460-547` |

## 3. 设计决定（开工时再分解到行）

- **D1 画布点阵**：32px 点阵（`kBorder` α0.35 小点），随平移缩放绘制；画布底 `kBgDeep`（现状已是窗口底）。
- **D2 缩放牌**：右下 22 高、`kTitleBg` r3、13px `kTextDim`，文本 `{zoom}×`（不新增键，数字自拼）。
- **D3 节点六态**：普通 = `kBgMid` 填充 + `kBorder` 1px + `kText`；选中 = `kAccent` 2px + `kTextBright`；不可达 = 整卡 α0.55 + `kTextDim`；Entry = 右上 `IconKind::…`（ICONS 有 `entry`，`IconKind` 无 → **开工前由主会话预置 `Entry`**）+ 右上 `animctrl.states.entry` `kAccent`；终态 = 内缩 3px `kTextWarn` 框 + 左下 `node.terminal_badge`；Play 当前态 = 外扩 3px `kAccent` 2.5px（现状 `kTextWarn`，改 accent）。hover 仍只有把手（原型同款）。
- **D4 Any 节点**：`kTableHead` 填充 + **虚线** `kBorder`（选中 `kAccent`）+ `IconKind::Branch`（**预置**）+ `animctrl.any.label`。
- **D5 边**：标签加底框（`kCanvas` r3 + `kBorder` 1px + 内距 4/2）；ghost 拖线改虚线（5/4 分段）+ 端点 4px 圆；颜色沿用（选中 `kAccent`，其余 `kTextDim`）。
- **D6 顶栏**：宽 < 520 时 entry Combo 折到第二行；保存键固定右上（66×26）；脏点 3px `kTextWarn`（现状 `anim.status.unsaved` 文字保留或替换——**保留文字**，避免动文案键）。
- **D7 检查器**：节点标题前 `IconKind::State`（预置）+ 16px `kTextBright`；边标题前 `IconKind::Transition`（预置）；参数表头 `sliders` 图标 + `{n}/8` 计数（`params.header` 值不变，计数另拼）；`animctrl.insp.node` / `insp.edge` 钩子**仍登记在标题 item 之后、矩形不变**。
- **D8 构建面板**：状态条 28 高 `kTitleBg` + 状态图标（running `Clock` / done `Check` / fail `Err` / cancelled `Close` / idle `Info`）+ 文字；running 时条右端 60×22 取消键。「产物形态」13px 小标题（新键 `package.forms`）+ 两复选框一行。开始按钮整行 `play` 图标 + `kAccentDim`。前置检查 = chips（`kPopupBg` r3、绿/红圆点 3.5、`package.probe_missing` 红字、超宽折行）。日志区 `kTitleBg` 底 + `kBorder` 1px；result 行 `kTextOk`/`kTextError` α0.12 底 + 3px 左条 + `Check`/`Err` 图标；空态沿用 `package.log_empty`。
- **D9 文案**：状态机改 32 + 新增 3（`animctrl.empty_title` / `canvas.hint_short` / `trans.cond_header`）；构建改 6 + 新增 2（`package.forms` / `package.probe_missing`）+ `panel.package` 打包 → 构建。**`anim.lint.*` 五键的文案改动归本批**（表在 animctrl 表里），但**代码消费在 `AnimationPanel.cpp`**——改值即可，不动代码。

## 4. 文案（zh-CN / en 同批；由主会话脚本从对照表写入，子智能体只改代码）

- 状态机 32 改 + 3 新：[text-parity-animctrl.md](../../EditorUI/text-parity-animctrl.md) `:19-64`（含 `trans.exit_time` → Has Exit Time 两侧保留英文、`any.label` → Any State、`err.gate_fmt` 去「门禁」）。
- 构建 6 改 + 2 新 + `panel.package`：[text-parity-ui.md](../../EditorUI/text-parity-ui.md) `:54-72`。
- 对照表重基线由主会话在集成时做（子智能体不改 docs）。

## 5. 任务分解（开工时定稿）

| 任务 | 文件 | 内容 |
|---|---|---|
| 预置（主会话） | `IconKind.h` / `IconCatalog.cpp` / `EditorTests.cpp` / `icon-map.md` | `Entry` / `Branch` / `State` / `Transition`（ICONS 已有路径） |
| T1 | `AnimControllerPanel.cpp:968-1554` | D1 点阵 / D2 缩放牌 / D3 节点六态 / D4 Any / D5 边 |
| T2 | `AnimControllerPanel.cpp:1622-1719` | D6 顶栏窄窗 |
| T3 | `AnimControllerPanel.cpp:651-934` | D7 检查器图标与计数 |
| T4 | `PackagePanel.cpp:36-148` | D8 状态条 / 表单 / chips / 日志 |
| T5 | — | 验证：构建 · ctest · l0 · l1 `--add anim-chain-smoke,anim-chain-smoke-en,package-panel,package-win-dry` · 截帧 zh / en |
| T6 | — | 落账（主会话）：DevLog / 05-Editor / M15.md / WIP / AGENTS / text-parity 重基线 |

## 6. 风险与让位

- **R1 共用 `anim.json`**：本批必须排在 ⑩b 之后串行；`anim.json` 里 `anim.*` 与 `animctrl.*` 同文件，合并时以本批（含 ⑩ 全部键）为准。
- **R2 冒烟钉板**：`animctrl.insp.node` / `insp.edge` / `canvas` / `begin` / `skip` 与 `package.start` 的钩子名与矩形来源；`--smoke-anim` f126–133 的把手注入与「Play 只读下画布仍可缩放」；`package-panel` 的 `package-smoke => OK`。
- **R3 边标签底框**：标签绘制在 drawlist 上，加底框会盖住边线——先画底框再画文字，且**底框不参与命中**（边命中仍是点到线段距离）。
- **让位**：检查器操作提示三行合并、`params.hint` 长句精简（只改值不删行）、日志区滚动条样式。

## 7. 验收判据（机器面）

- `--smoke-anim` zh / en 全绿（f33–38 API 链、f126–133 注入链、f138–140 终态链）；`package-panel` 与 `package-win-dry` 绿。
- 画布：点阵随平移缩放、缩放牌数值正确、六态可辨、Any 虚线 + 图标、边标签有底框。
- 构建面板：状态条五态、产物形态小标题、chips 折行、日志 result 行左条与图标。
- 门禁：gate l0 9/9；l1 + `--add` 全绿；`Engine/` 零 diff；ctest 4/4；`check_alignment` 全绿；ImGui ID 冲突 0。

## 8. 实测与收口（待填）
