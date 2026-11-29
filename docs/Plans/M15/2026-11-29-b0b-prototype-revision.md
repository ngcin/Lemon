# M15 批⓪b —— 原型修订为可实现版 + 文案对照

Status: done 2026-11-29（机器面）——[决策点追认](../../DevLog/2026-11-29-m15-b0-ratify.md)后开工。**⓪b ✅ 机器面收口 2026-11-29**（阶段 1 → 独立评审 → 缺陷修复 → 阶段 2 文案应用 / `--audit --strict` 清零全链完成；经过与验收见 §3，[收口 DevLog](../../DevLog/2026-11-29-m15-b0-closeout.md)；**真人面 = 修订后原型截帧目检，用户窗口**）。引擎代码零入库。

> 输入：[批⓪ 方案](./2026-11-29-b0-plan-and-schedule.md) §10（评审结论）+ §7 追认结果；基线 = `dc9b8c7`（`docs/EditorUI/` 首次入库）。**视觉一概不动**，只处理评审列出的失真与瑕疵；内容与行为跟引擎现状（K5）。

## 1. 范围（文件白名单）

- **A 原型修订**：`docs/EditorUI/ui.mjs` · `panels.mjs` · `animation.mjs` · `build-prototypes.mjs` + 6 张核心 SVG（shell / viewport / hierarchy / inspector / diagnostics / animation）。`ondemand.mjs` 不改，其两张 SVG 只允许令牌色值级差异。
- **B 文案对照（新建）**：`docs/EditorUI/unity-terms.md`（Unity 术语查证）· `text-parity.md`（939 键逐键归类：保留 / 改文案 / 删除 / 新增）· `text-parity.check.mjs`（覆盖检查 + `--audit` 字面量审计）· `icon-map.md`（现有 52 枚 ↔ 原型图标映射）。
- **阶段 2（A 续）**：把 `text-parity.md` 的目标文案（含 [2026-11-29 追认的裁决点 ①–⑨](../../DevLog/2026-11-29-m15-b0b-ratify.md)）应用进 **8 张**原型并登记新键；`--audit --strict` 清零。**`ondemand.mjs` 自阶段 2 起纳入白名单的文案层**（动画状态机 / 构建面板两页的旧文案不换则审计无法清零），视觉不动。新增 en / 窄窗页与规则说明（D-⑫）一项 **2026-11-29 挪到批③ 字体落地后**（数值依赖最终字体度量）。
- **不动**：`Editor/` 任何代码与 `Editor/Strings/`、`docs/` 下其他文档。

## 2. 任务分解

| 路 | 阶段 | 任务 | 出口判据 |
|---|---|---|---|
| A | 1 | 内容跟现状 11 条（Transform / SpriteRenderer `flags` 具名复选框 / Health / 控件类型画全 / 脚本段 / 添加组件 / 层级右键全集与 Play 态 / 视口提示与笔刷态 / 底部页签顺序 / Play 提示去重）+ 评审 P1（Play 提示改蓝 / 令牌补齐与换算修正 / 对比度 / 栅格口径）+ P2 与原型 bug | 基线确定性自检过；生成器退出码 0 且连跑一致；对比度配对 < 4.5 即非零退出；目检覆盖清单；diff 只落白名单 |
| B | 1 | Unity 术语查证（查到原文才写）；939 键逐键归类；14 条重点键处置；校验脚本；图标映射 | `text-parity.check.mjs` exit 0；术语表每条有 URL 或标「未查到」 |
| A | 2 | 应用目标文案（含裁决点 ①–⑨）进 8 张原型；登记新键；建 `text-parity.samples.txt` 白名单（示例数据 / 说明页图注）；审计清零 | check 脚本 exit 0 + `--audit --strict` exit 0；生成器连跑一致；目检 |
| R | 评审（2026-11-29 收窄） | 独立子智能体核实「内容跟引擎现状」必做 1–11 条 + 渲染目检另三张（viewport / diagnostics / animation）+ 复核检查器 ④ 弹层瑕疵 | 缺陷清单（阻塞 / 应修 / 观察）→ 修复 → 主会话复核 |
| 主 | 验收 | 读报告 + 抽检（脚本退出码、diff 范围、关键截图） | 回写本文件 §3 |

## 3. 验收记录

### 3.1 阶段 1 执行（两个独立会话，Start Plan GLM-5.3-Flash；报告为会话最终回复，未落盘）

**A 原型修订**——必做清单 1–21 自报全做：

- **内容跟现状**：Transform 去「像素对齐」；SpriteRenderer 字段序 = `ComponentCatalog.cpp` 声明序，`flags` 拆成 启用 / 翻转 X / 翻转 Y 具名复选 + 「按 Y 排序」独立行（勾选后「图层顺序」灰显）；Health 补 无敌帧 / 无敌窗口；新增「3b · 字段控件类型」9 类真实例子；脚本段补 manifest 字段表 +「新建脚本…」弹层；添加组件列表排除已挂载与受保护组件（引擎现状，`InspectorPanel.cpp:1635-1636`）；层级右键菜单 = `hierarchy.json` 全集四卡片（实体行 / 创建·空区 / 图层行 / 瓦片地图组）；Play 态组序 DDOL → 已装载场景 → 未分组，M12 瓦片地图组与层行三态入图；视口笔刷提示逐字取 `tilemap.paint_hint`、工具胶囊「笔刷」激活态；底部页签序改回引擎停靠序 Profiler → Console → Assets → Animation；Play 提示去重（删场景顶黄条 / 状态胶囊 Play 段 / 游戏视图角标 / 性能面板徽）。
- **评审 P1**：Play 横幅统一蓝（`ui.mjs` `playBanner()`）；`auditTokens` 进生成器（`Theme.h` 16 token + `Theme.cpp` 5 匿名色，21 项中 20 项相等、唯一登记差异 textDim，不过即非零退出）；WCAG 对比度门禁 13 配对全 ≥ 4.5（最低 textDim × bgHover 4.61）；**textDim 二次提亮 #8E9093 → #9EA0A4**；栅格口径改「语义尺寸表 + 偶数栅格」。
- **评审 P2 与原型 bug**：Gizmo 中心 10px 实心 → 8px 空心；控制台漏斗 → `merge`、错误行单一跳转入口、搜索态命中高亮 + 计数；右键菜单统一带图标行；「列表行 · 选中」文字重叠 / 只读态保存按钮 / Player·Turret 双重 prefab 标识 三处 bug 修；过期文字与各页「与当前实现的差异」表更新。

**B 文案对照**：

- 既有 7 个模块对照表已覆盖 13 模块 × 939 键（任务书所列「补齐其余模块」无可做项）：保留 717 / 改 219（明确 173 + 待裁决 46）/ 删 3；新增 64。
- 新建主索引 [`text-parity.md`](../../EditorUI/text-parity.md)（口径 + 统计表 + 索引 + 裁决清单）、[`unity-terms.md`](../../EditorUI/unity-terms.md)（38 行查证表，逐条官方 URL；T26 Detach / T70 Switch Platform 标「未查到」）、[`icon-map.md`](../../EditorUI/icon-map.md)（IconKind 52 枚 = 重画 40 + 补画 12；原型 ICONS 读到 72 键）。
- 16 条重点键全部有处置（任务书写 14，`KEY_KEYS` 实为 16）。
- 修校验脚本 1 处 bug（合计行断言丢首列，`--stats` 输出自身无法回填）。未建 `text-parity.samples.txt`。

### 3.2 主会话抽检（2026-11-29）

| 项 | 结果 |
|---|---|
| `node docs/EditorUI/text-parity.check.mjs` | **rc=0**；939 键恰归一类，重点键 16/16 |
| `node docs/EditorUI/build-prototypes.mjs` | **rc=0**；连跑 3 次 8 张 SVG 哈希一致；令牌审计与对比度表随输出打印 |
| diff 范围 | 改动 12 文件（`ui.mjs` / `panels.mjs` / `animation.mjs` / `build-prototypes.mjs` + 8 张 SVG，+2516 / −1807）+ 新建 11 文件，全在 `docs/EditorUI/`；`ondemand.mjs` 未改，其两张 SVG 色值规范化后差异 0 行（纯令牌级） |
| `--audit --strict` | **rc=1**——含中文组 146 条（以说明页图注 / 示例数据 / 动态拼串 / 图标键名为主）。这是 §1 阶段 2 的出口判据；两路任务书都把审计清零划在范围外（A「本轮不改既有文案」、B「审计清零不归你」），**阶段 2 从未派发** |
| 目检 | Chrome headless 重渲染（`/tmp/m15-verify/shots/`，不进仓库）：检查器 / 层级 / shell 三页全貌 + 六处 1×。A 自报的修复项逐项对得上：flags 具名复选 + 灰显、Play 蓝横幅、场景顶黄条已删、Gizmo 空心、右键菜单四卡片、Play 组序、搜索命中着色、对比度表、令牌「变更 / 新增」徽、「列表行 · 选中」重叠已修；页签序源码核实（`animation.mjs:294-299` ↔ `EditorAppChrome.cpp:72-77`）。无文字重叠 / 越界 / 压线 |

**抽检发现（不阻塞，归 R 评审或阶段 2 顺手修）**

1. 检查器页 ④ 脚本段：「添加脚本」弹层向上展开，底边切在下方「添加脚本…」按钮文字中间（露出半截字）；同图字段表被弹层遮住，「（默认）/ 已覆盖」标记的全貌只在 3b 可见。
2. A 的截图证据 `/tmp/m15-b0b/` 已不在盘上——本轮目检是重新渲染，不是复核 A 的原截图。
3. headless 渲染坑：加 `--disable-gpu` 会出全白图且 rc=0；须带独立 `--user-data-dir`、窗口尺寸取 SVG 根元素的 `width/height`。

### 3.3 遗留与待裁决

- **A 自报取舍**：textDim 二次提亮（视觉变更；`Theme.h` 仍 #838588，归批③ 回填）；Health 用两行双列排（引擎为纵向单列）；Play 组头去图标（引擎为纯文本 + 分隔线，否则「DontDestroyOnLoad（跨场幸存）」放不下）；菜单图标为设计稿新增（引擎 ImGui 菜单无图标）；`auditTokens` 依赖 `Editor/Tooling/Theme.h/.cpp` 在仓库内。
- **A 自报文案遗留**（阶段 2 输入）：搜索框提示「搜索层级…」↔ `hier.search_hint`「搜索实体名…」；检查器横幅「Play 中 · 改动随 Stop 丢弃」↔ `insp.play_banner`；状态胶囊「x −128 y 64」↔ `vp.status_fmt`。
- **B 列出需主会话裁决 ①–⑨**（详见 [`text-parity.md`](../../EditorUI/text-parity.md)）：组件标题形态（`SpriteRenderer` / `Sprite Renderer` / zh 译名）、Prefab 第三动作 zh（「解压缩」vs 保留 `Unpack`）、右键菜单「标签 + 快捷键」形态、「游戏对象」vs「实体」、「挂」vs「附加」、「Play World」字样、zh 里「Assets」称呼、「检查器」vs「检视面板」、「Ui / UI」大小写。
- **46 条「改（待裁决）」**键：逐条依据在各模块对照表。
- **未做**：阶段 2（§1）、R 独立评审（§2）。

### 3.4 执行记录
- 2026-11-29 02:27：A（原型修订）、B（文案对照）两路以 `general-purpose` 并行启动。
- 02:55：用户决定 A 路切到 GLM-5.3-Flash（省额度），B 路不动。A 停止时已完成基线确定性验证（原样重生成后 8 张 SVG 与 HEAD 逐字节一致）与对比度探测，并留下 `ui.mjs` 半成品（+45/−16：令牌修正 / `INK` / `playBanner()` / 8 枚新图标 / 状态栏分隔点修复 / `numField` 禁用态）。
- 02:58：A 以 `flash-implementer` 重发，任务书明确沿用 `ui.mjs` 半成品；令牌审计与对比度表（`build-prototypes.mjs`）由 Flash 补。
- **03:00 快照（会话额度告急，用户要求总结；两路仍在后台运行，产物都在盘上）**：
  - B 已落盘 7 个模块对照表 `text-parity-{anim,animctrl,assets,chrome,display,inspector,ui}.md`（合计约 106KB）+ `text-parity.check.mjs`（27KB）；`text-parity.md` 主索引、`unity-terms.md`、`icon-map.md` 及其余模块未见落盘。**未验收**。
  - A（Flash）已重生成 8 张 SVG（`ui.mjs` 令牌变更引起的色值差异）；`ui.mjs` 之外的源文件（`panels.mjs` / `animation.mjs` / `build-prototypes.mjs`）尚未见改动，即必做清单 1–18、21 大多未落。**未验收**。
  - 冷启动接续点：先核对两路是否已结束（`git status --short docs/EditorUI`），读它们的产物与报告；未完成的部分按下表续发任务书，然后走阶段 2 → 独立评审 → 主会话抽检。
- **03:01 用户下令停止两路（额度告急）。停止时盘上状态**：
  - A：`ui.mjs` 半成品 + 8 张 SVG 已重生成（仅令牌色值差异，生成器可运行 rc=0）；`panels.mjs` / `animation.mjs` / `build-prototypes.mjs` 未改。必做清单里只有状态栏分隔点（19 的一部分）与新图标落了地。
  - B：7 个模块对照表 + `text-parity.check.mjs`；主索引 `text-parity.md`、`unity-terms.md`、`icon-map.md` 与其余模块未写，校验脚本当前报 1 项未通过（缺 `text-parity.md` 统计表）。
  - 两路均未交报告。**接续**：按 §2 任务表重发——A = 必做清单 1–18、21 + 令牌审计与对比度表（沿用 `ui.mjs` 半成品）；B = 主索引 / 其余模块 / 术语查证表 / 图标映射。两路的任务书要点见本文件 §1–§2 与批⓪ 方案 §10。
- **03:1x 改用 Start Plan 的 GLM-5.3-Flash 接续**（用户要求；注意此前 `flash-implementer` 用的是个人 Coding Plan 的 Flash，不是 Start Plan）：
  - 新建代理类型 `GameEngine/.zcode/agents/flash-start.md`（`model: account:bigmodel-start-plan/GLM-5.3-Flash`，带联网工具）。代理类型在会话启动时加载——**当前会话不生效，新会话起可用**。
  - 当下改以两个**独立会话**（同上模型）接续，任务书同上：A「M15 批⓪b 原型修订 A（Start Plan Flash）」= `sess_502a9314-1252-48a3-9207-51ed213e9bc4`；B「M15 批⓪b 文案对照 B（Start Plan Flash）」= `sess_7ea5d97c-73ae-492b-bf32-20036b0ddaf1`。它们不是主会话的子智能体——完成后不会通知主会话，产物落盘后由主会话（或新会话）读其报告做验收。
- **03:29 / 03:46 B、A 两个独立会话先后结束**，均以会话最终回复交报告（未落盘）；报告要点入 §3.1。
- **主会话验收（§3.2）**：阶段 1 机器面抽检过。阶段 2 与 R 独立评审未派发——处置待用户裁决后接续 ⓪c。
- **用户裁决（同日，[追认](../../DevLog/2026-11-29-m15-b0b-ratify.md)）**：续做、评审收窄——阶段 2 = 应用目标文案进 8 张原型 + `--audit --strict` 清零，en / 窄窗规则页挪到批③ 字体落地后；独立评审收窄为「内容跟引擎现状」必做 1–11 条 + 另三张原型（viewport / diagnostics / animation）目检 + 检查器 ④ 弹层瑕疵复核；文案裁决点 ①–⑨ + 46 条待裁决键按推荐追认（⑤⑧ 两处订正 B 路原判）。随即并行派出：独立评审（只读）‖ 对照表归位（校验脚本把门）。
- **对照表归位 ✅ 同日**：`text-parity.check.mjs` rc=0——939 键 = 保留 714 / 改 221 / 删 4 / 新增 64，「待裁决 0 条」；主会话复核通过（残留 grep + 五行抽检），顺手订正三处旧账（anim 表散文计数 196→177、animctrl 表 35→54、`anim.event.add` 悬空指称）。详见[追认 DevLog §3](../../DevLog/2026-11-29-m15-b0b-ratify.md)。
- **独立评审 ✅ 同日（评审子智能体会话内交付，未落盘；评审一度撞所在账户 5 小时用量上限，收窄后续跑完成）**：
  - 必做 1–11：8 属实 / 2 部分属实（#4 控件类型、#7 菜单全集）/ 0 不属实；每条带引擎 file:line 证据。灰显探针 = 灰显已生效（SVG fill `#9EA0A4` vs 常态 `#D7DADD`）。检查器 ④ 半截字确认，根因 = 底部条覆盖（非弹层），最小修法 = `TH 500→532`。
  - 缺陷清单：**阻塞 6**（B1 实体引用画成下拉，引擎为只读 + 右键「选中该实体」/ B2 3b 漏 6 类控件 / B3 层级菜单卡缺空区右键三键 / B4 引擎工具栏 Play 横幅 `banner.play_mode` 未画未登记 / B5 检查器横幅自拟「Play World」/ B6 性能底部自拟「GC 达标」≠ `prof.gc_zero`）+ **应修 4**（O1 视口 3 行要点越页缘 / O2 工具胶囊宽度公式回归 / O3 = ④ 半截字 / O4 诊断 2× 链接溢出）+ 观察 10（含基线既有 5 处）。
  - **主会话裁决**：B1–B6 全修不豁免（B5 = 追认 ⑥ 的直接落实；其余 = K5「内容跟引擎现状」）；O1–O4 修；W3 / W4 / W7 / W10 顺手修；W1 补差异表句；W5 / W6 / W8 / W9 只登记不修（W6 = 基线既有，不属本批）。评审指出的四处取舍登记缺口（Health 双列、样本裁剪、Play 组头、场景①）随修复批补记差异表。修复批随即派发，出口 = 生成器 rc=0 连跑一致 + 定向重渲染 + 八页右缘复扫。
- **修复批 ✅ 同日（17 项，实现型子智能体执行、主会话验收过）**：B1–B6 / O1–O4 / W1·W3·W4·W7·W10 + 取舍登记补缺全落——B2 六行全部用真实注册字段（`Chase.targetTeam` / `Meta.tag` / `Patrol.a` / `IncrementalState.rate` / `Transform2D.rot` ED_DEG / `Transform2D.pos` Reset 钮）、B3 空区三键逐字 `hier.ctx_create_*`、B4 补 `banner.play_mode` 蓝横幅 + 差异登记、B6 改 `prof.gc_zero` 逐字。验证：`text-parity.check.mjs` rc=0、生成器连跑逐字节一致、右缘复扫 7/8 张零条（shell「5」徽 +6px = 基线既有）、主会话抽检截图全过（Play 蓝横幅 / 菜单卡两组 / 3b 六行 / ④ 半截字 / 工具胶囊）。两处执行注记：B4 引擎原绘法 = 工具栏行内 accent 文本，原型按设计稿画成独立蓝横幅（差异表已登记，实现批再敲定）；B2 出处实为 `Engine/Components/ComponentCatalog.cpp`（任务书笔误，无影响）。**遗留 → 阶段 2**：原型里的现状文案（如菜单栏「游戏对象」）按裁决目标替换。
- **阶段 2 ✅ 同日（文案应用子智能体执行、主会话终验过）**：CHG 221 = 应用 25（脚本 20 / 手工 5）+ fmt 重算样例 2 + 已是目标形态 18 + 未画 130 + 跳过 45（display 37 组件标题已画类型名 = 裁决 ① 目标形态 + 注释列 5）+ no-op 1；DEL 4（`anim.set.footnote` 已删）；ADD 64 = 一致 55 / 改 3 / 未画 6（设计演进所致）。裁决 ②–⑨ 落地逐条确认。**`--audit --strict` rc=0**（对不上 0 / 0；白名单 [text-parity.samples.txt](../../EditorUI/text-parity.samples.txt) 173 条 = 示例数据 / 说明页图注 / 键名）；check rc=0；右缘复扫零新增；引擎零改动。执行注记：批量替换曾同位双替换损坏 4 处、子智能体自抓自修后全门禁复跑过（台账以修复后为准）；三处未登记空态文案按 K4 对齐引擎保留键（采纳）；「构建」→「编译」（D-⑧ 撞词消解）。**主会话终验补刀**：prefabBand 名义 8px 间距被 Chrome 实渲染吃掉（`tw()` 低估 ~8px）→ Revert / Unpack 贴死；端锚加宽到名义 16px（`panels.mjs` 一处）+ 3× 截图确认。**移交**：`package.done_fail` 语言包值疑似截断「失败（rc=」（zh / en 同）→ 批⑫；注释层 / 图注旧措辞 → 批⑫；en / 窄窗规则页 → 批③。全门禁终值与移交明细见[收口 DevLog](../../DevLog/2026-11-29-m15-b0-closeout.md)。

## 4. 关联

[批⓪ 方案](./2026-11-29-b0-plan-and-schedule.md) · [M15.md](./M15.md) · [追认 DevLog](../../DevLog/2026-11-29-m15-b0-ratify.md) · 原型 [docs/EditorUI/](../../EditorUI/)
