# 文案对照 · anim（animctrl.* 与 anim.lint.* 部分）

> 口径、总计、裁决点与观察项汇总见 [text-parity.md](./text-parity.md)；术语依据见 [unity-terms.md](./unity-terms.md)。单元格约定：`\|` = 竖线，`\n` = 换行，首尾比常规多一个空格 = 文案自带空格。依据里的 K4 拿不准标记已于 2026-11-29 全部裁决归位（见主文件「裁决记录」），不再新增。

> 所属模块：`Editor/Strings/{zh-CN,en}/anim.json`。本文件只列 `animctrl.*`（动画状态机面板）与 `anim.lint.*`（动画事件检查）；其余见 [text-parity-anim.md](./text-parity-anim.md)。

## anim

> 本段 54 个现有键（`animctrl.*` 49 + `anim.lint.*` 5）。

### 保留（22 键）

`animctrl.hint_open_target`, `animctrl.create.open_btn`, `animctrl.create.title`, `animctrl.entry`, `animctrl.params.def_none`, `animctrl.params.add`, `animctrl.states.entry`, `animctrl.node.terminal`, `animctrl.node.terminal_badge`, `animctrl.node.entry_btn`, `animctrl.node.entry_is`, `animctrl.node.delete_btn`, `animctrl.edge.to`, `animctrl.rename.title`, `animctrl.ctx.set_entry`, `animctrl.ctx.delete_state`, `animctrl.ctx.new_state`, `animctrl.canvas.hint_play`, `animctrl.trans.add_cond`, `animctrl.parse_failed_fmt`, `animctrl.err.load_failed_fmt`, `anim.lint.more_fmt`

### 改文案（32 键）

| 键 | 现状 zh | 现状 en | 目标 zh | 目标 en | 依据 |
|---|---|---|---|---|---|
| `animctrl.ro_banner` | Play 进行中：面板只读（当前局用进 Play 时刻快照，改动下一局生效） | Play in progress: panel is read-only (the running game uses the snapshot taken at Enter Play; changes apply next run) | Play 进行中：面板只读，改动下一局生效 | Play in progress: panel is read-only; changes apply to the next run | K4（去快照说明）；原型 L.ac.playBanner |
| `animctrl.hot_banner` | Play 中检测到动画资产已在磁盘上被修改（controller/clip/ani）——当局不生效，退 Play 后再进 Play 生效 | Animation assets were modified on disk during Play (controller/clip/ani) — not applied to the running game; exit Play and re-enter to pick them up | Play 中动画资产被修改，退出 Play 后重新进入才生效 | Animation assets changed on disk during Play; exit Play and re-enter to apply | K4（去扩展名清单与「当局」）；原型 L.ac.hotBanner |
| `animctrl.params.header` | 参数（黑板 ≤8） | Params (blackboard, max 8) | 参数 | Parameters | K4（去内部术语「黑板」）；T07；原型 L.ac.params（计数 3/8 另画） |
| `animctrl.params.hint` | float 带默认值 / bool / trigger——图评估读当 tick 脚本写入值 | float with default / bool / trigger — graph evaluation reads values written by scripts this tick | float / bool / trigger | float with default / bool / trigger — graph evaluation reads values written by scripts this tick | K4（去「图评估读当 tick 脚本写入值」）；T08；原型 L.ac.paramHint |
| `animctrl.params.full_tooltip` | 上限 8 个（AnimParams 黑板槽位，ADR-013 D4） | Limit of 8 (AnimParams blackboard slots, ADR-013 D4) | 最多 8 个参数 | Up to 8 parameters | K4（评审重点键：去「黑板槽位，ADR-013 D4」） |
| `animctrl.insp.hint` | 点选节点 = 编辑状态（名称/入口/出边）；点选边 = 编辑条件与求值序；空白处 = 参数表 | Click a node to edit the state (name / entry / out-edges); click an edge to edit conditions and evaluation order; empty space shows the params table | 点选状态 → 名称与过渡 · 点选过渡 → 条件与求值序 · 点空白 → 参数表 | Select a state → name and transitions · select a transition → conditions and order · click empty space → parameters | K4（精简）；T01 / T02；原型 L.ac.inspHint（三行） |
| `animctrl.node.header` | 节点 | Node | 状态 | State | T01 状态 |
| `animctrl.node.terminal_tooltip` | 终态 = any（全局中断）出边在该状态不命中（受击/死亡类边打不进）；显式出边照常求值（复活流自决） | Terminal = any (global-interrupt) out-edges do not fire in this state (hit/death style edges cannot break in); explicit out-edges still evaluate (revive flows are up to you) | 终态下「任意」的过渡不会触发；该状态自己的过渡照常生效 | In a terminal state, transitions from Any State do not fire; its own transitions still work | K4（去「受击/死亡类边打不进」「复活流自决」）；T02 |
| `animctrl.node.out_header` | 出边（点选行编辑条件） | Out-edges (click a row to edit conditions) | 过渡 | Transitions | T02 过渡；原型 L.ac.transitions（计数与「点选行编辑条件」另画） |
| `animctrl.edge.order_fmt` | 求值序 {0}/{1}（自「来源」起，首条命中即切） | Evaluation order {0}/{1} (first match from the source wins) | 求值序 {0}/{1} | Order {0}/{1} | K4（去括注说明）；原型 L.ac.order |
| `animctrl.edge.delete_btn` | 删除边 | Delete Edge | 删除过渡 | Delete Transition | T02 过渡；原型 L.ac.deleteEdge |
| `animctrl.ctx.terminal` | 终态（any 边不命中） | Terminal (any edges won't fire) | 终态（任意过渡不触发） | Terminal (Any State transitions don't fire) | T02 / T06；原型 L.ac.ctxTerminal |
| `animctrl.ctx.new_edge` | 新建出边 | New out-edge | 新建过渡 | New Transition | T02 过渡；原型 L.ac.ctxNewEdge |
| `animctrl.ctx.delete_state_last_tip` | 最后一个状态不可删除——控制器至少保留一个状态才能保存 | The last remaining state cannot be deleted — a controller requires at least one state to save | 至少保留一个状态 | At least one state must remain | K4（去「才能保存」） |
| `animctrl.any.label` | 任意 | Any | 任意 | Any State | T06 en 取 Unity 原文（zh 按 D-⑪ 保留「任意」）；en 改「Any State」（2026-11-29 追认） |
| `animctrl.any.hint` | 任意状态来源——连出的边适用于所有状态（先于状态出边求值；受击/死亡等全局中断）。节点可拖动（位置随档保存）；右键「删除」= 清空全部全局边 | Any-state source — edges from it apply to every state (evaluated before state edges; global interrupts such as hit/death). The node is draggable (position saved with the asset); right-click 'Delete' clears all global edges | 从「任意」连出的过渡对所有状态生效 | Transitions from Any State apply to every state | K4（去求值顺序与拖动说明）；T02 |
| `animctrl.ctx.delete_any_fmt` | 删除任意节点（清空 {0} 条全局边） | Delete Any node (clears {0} global edges) | 删除任意节点（清空 {0} 条全局过渡） | Delete Any node (clears {0} global transitions) | T02 过渡；原型 L.ac.ctxDeleteAny |
| `animctrl.canvas.hint` | 中键拖动平移 · 滚轮缩放 · F 适配视图 · 拖节点移位 · 拖边缘圆点连线 · 从「任意」连出 = 全局中断 · 双击节点改名 · Del 删选中 · 右键菜单（空格+左键 = 平移） | Middle-drag to pan · wheel to zoom · F to fit · drag nodes to move · drag an edge dot to connect · drag from Any = global interrupt · double-click a node to rename · Del deletes selection · right-click for menu (Space+LMB = pan) | 中键拖动平移 · 滚轮缩放 · F 适配视图 · 右键菜单 | Middle-drag to pan · wheel to zoom · F to fit · right-click for menu | K4（九项操作长串精简为四项）；原型 L.ac.canvasHint |
| `animctrl.canvas.edge_drag_hint` | 松开 = 落到目标节点 · 点目标 = 连接 · Esc/空处 = 取消 | Release to drop on a node · click a node to connect · Esc / empty space cancels | 拖到目标状态松开 · Esc 取消 | Drop on a target state · Esc to cancel | K4（精简）；原型 L.ac.dragHint |
| `animctrl.trans.exit_time` | 段末 | on end | Has Exit Time | Has Exit Time | T03（两侧保留英文；en 现状「on end」非 Unity 原文） |
| `animctrl.trans.empty_cond` | 无条件且非段末 = 无条件即切——补条件或勾「段末」 | No condition and not on-end = switches unconditionally — add a condition or check "on end" | 没有条件且未勾选 Has Exit Time 时会立即过渡 | Without conditions or Has Exit Time, the transition fires immediately | T03；K4 |
| `animctrl.trans.add` | + 出边 | + Edge | + 过渡 | + Transition | T02 过渡；原型 L.ac.addTransition |
| `animctrl.trans.need_two` | 至少两个状态才能连边 | Need at least two states to add an edge | 至少需要两个状态才能添加过渡 | Need at least two states to add a transition | T02 过渡 |
| `animctrl.trans.no_params` | （无参数——先在参数表建参数） | (no params — create one in the params table first) | （无参数） | (no parameters) | K4（去「先在参数表建参数」） |
| `animctrl.err.save_bad_fmt` | × 保存拒绝（当前档不可解析）：{0} | × Save rejected (current file unparseable): {0} | × 无法保存（文件无法解析）：{0} | × Cannot save (file unparseable): {0} | K4（去「保存拒绝 / 当前档」） |
| `animctrl.err.gate_fmt` | × 保存门禁：{0} | × Save gate: {0} | × 无法保存：{0} | × Cannot save: {0} | K4（去流程用语「门禁」） |
| `animctrl.err.roundtrip` | × 保存拒绝：roundtrip 预验不符（序列化器异常——原档未动） | × Save rejected: roundtrip pre-verify mismatch (serializer defect — original file untouched) | × 无法保存：内部校验失败（文件未改动） | × Cannot save: internal verification failed (file left untouched) | K4（去「roundtrip 预验 / 序列化器异常」） |
| `animctrl.warn.exit_loop_fmt` | {0} 的段末（exitTime）出边：集「{1}」绑定的 clip 为 {2} 模式——段末边沿永不触发（该 clip 改单次，或改用条件过渡） | Out-edge "on end" from {0}: set "{1}" binds a clip in {2} mode — the end-of-clip edge never fires (set that clip to Once, or use a condition transition) | {0} 的 Has Exit Time 过渡不会触发：集「{1}」绑定的 clip 为 {2} 模式（改为单次，或改用条件过渡） | The Has Exit Time transition from {0} never fires: set "{1}" binds a clip in {2} mode (set it to Once, or use a condition) | T03；K4（去「段末（exitTime）出边」）；原型 L.ac.warnExitLoop 仍作原句 |
| `anim.lint.title` | ⚠ 动画事件 lint（项目级） | ⚠ Anim event lint (project-wide) | ⚠ 动画事件检查（项目级） | ⚠ Animation event check (project-wide) | K4（「lint」按内部术语处理，zh 改「检查」） |
| `anim.lint.unreg_fmt` | {0} 打点 #{1} 未注册（anim-events.tab 无此行） | {0} keyframe event #{1} not registered (no row in anim-events.tab) | {0} 的帧事件 #{1} 未注册 | Frame event #{1} in {0} is not registered | K4（去「打点」与表文件名） |
| `anim.lint.nosub_fmt` | 注册事件「{0}」#{1} 无订阅者（Define/OnFrame 未声明——上次 Play 装载面） | Registered event "{0}" #{1} has no subscriber (no Define/OnFrame — as of last Play load) | 事件「{0}」#{1} 没有订阅者 | Event "{0}" #{1} has no subscriber | K4（去「Define/OnFrame 未声明——上次 Play 装载面」） |
| `anim.lint.dead_fmt` | 订阅「{0}」#{1} 全项目无打点（死订阅） | Subscription "{0}" #{1} has no keyframe event project-wide (dead subscription) | 订阅「{0}」#{1} 没有对应的帧事件 | Subscription "{0}" #{1} has no frame event | K4（去「全项目无打点（死订阅）」） |

### 删除（0 键）

| 键 | 现状 zh | 现状 en | 依据 |
|---|---|---|---|
| （无） | | | |

### 新增（3 键）

| 拟用键名 | 目标 zh | 目标 en | 用途（原型元素） | 依据 |
|---|---|---|---|---|
| `animctrl.empty_title` | 未打开状态机 | No Controller Open | 状态机未打开时空态标题 | 原型 ondemand.mjs L.ac.emptyTitle |
| `animctrl.canvas.hint_short` | 中键平移 · 滚轮缩放 · F 适配 | Middle-drag pan · wheel zoom · F to fit | 窄画布（宽 < 440）短提示 | 原型 ondemand.mjs L.ac.canvasHintShort |
| `animctrl.trans.cond_header` | 条件 | Conditions | 过渡检查器「条件」小标题（右侧计数另画） | 原型 ondemand.mjs L.ac.conditions、:331；T09 |

### 观察项

- `animctrl.entry` / `animctrl.states.entry`「entry」与 `animctrl.any.label`「任意」按 D-⑪ 保留。Unity 6 中文手册已查到官方写法「进入 (Entry)」「任意状态 (Any State)」（unity-terms T05 / T06），登记为备选（D-⑪ 保留现状与 en「Any State」均已追认，2026-11-29）。
- `animctrl.node.entry_btn` / `animctrl.ctx.set_entry`「设为入口」里的「入口」是 Lemon 对 Entry 的现有叫法；若 D-⑪ 改采「进入」，这两键须联动。
- 终态 / 求值序 / 设为入口 / 段名：成熟引擎无对应物，沿用现有（K4 后半句）。
- 原型 L.ac.exitTime 仍作「段末」、build-prototypes.mjs AC_TERMS 写「段末（不变）」，与批⓪ 方案 ⑪「Has Exit Time 保留英文」及本表 T03 不一致，属原型文案问题。
