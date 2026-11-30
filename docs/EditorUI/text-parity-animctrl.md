# 文案对照 · anim（animctrl.* 与 anim.lint.* 部分）

> 口径、总计、裁决点与观察项汇总见 [text-parity.md](./text-parity.md)；术语依据见 [unity-terms.md](./unity-terms.md)。单元格约定：`\|` = 竖线，`\n` = 换行，首尾比常规多一个空格 = 文案自带空格。依据里的 K4 拿不准标记已于 2026-11-29 全部裁决归位（见主文件「裁决记录」），不再新增。

> 所属模块：`Editor/Strings/{zh-CN,en}/anim.json`。本文件只列 `animctrl.*`（动画状态机面板）与 `anim.lint.*`（动画事件检查）；其余见 [text-parity-anim.md](./text-parity-anim.md)。

## anim

> 本段 54 个现有键（`animctrl.*` 49 + `anim.lint.*` 5）。

### 保留（57 键）

`animctrl.hint_open_target`, `animctrl.create.open_btn`, `animctrl.create.title`, `animctrl.entry`, `animctrl.params.def_none`, `animctrl.params.add`, `animctrl.states.entry`, `animctrl.node.terminal`, `animctrl.node.terminal_badge`, `animctrl.node.entry_btn`, `animctrl.node.entry_is`, `animctrl.node.delete_btn`, `animctrl.edge.to`, `animctrl.rename.title`, `animctrl.ctx.set_entry`, `animctrl.ctx.delete_state`, `animctrl.ctx.new_state`, `animctrl.canvas.hint_play`, `animctrl.trans.add_cond`, `animctrl.parse_failed_fmt`, `animctrl.err.load_failed_fmt`, `anim.lint.more_fmt`
, `animctrl.ro_banner`, `animctrl.hot_banner`, `animctrl.params.header`, `animctrl.params.hint`, `animctrl.params.full_tooltip`, `animctrl.insp.hint`, `animctrl.node.header`, `animctrl.node.terminal_tooltip`, `animctrl.node.out_header`, `animctrl.edge.order_fmt`, `animctrl.edge.delete_btn`, `animctrl.ctx.terminal`, `animctrl.ctx.new_edge`, `animctrl.ctx.delete_state_last_tip`, `animctrl.any.label`, `animctrl.any.hint`, `animctrl.ctx.delete_any_fmt`, `animctrl.canvas.hint`, `animctrl.canvas.edge_drag_hint`, `animctrl.trans.exit_time`, `animctrl.trans.empty_cond`, `animctrl.trans.add`, `animctrl.trans.need_two`, `animctrl.trans.no_params`, `animctrl.err.save_bad_fmt`, `animctrl.err.gate_fmt`, `animctrl.err.roundtrip`, `animctrl.warn.exit_loop_fmt`
, `anim.lint.title`, `anim.lint.unreg_fmt`, `anim.lint.nosub_fmt`, `anim.lint.dead_fmt`, `animctrl.empty_title`, `animctrl.canvas.hint_short`, `animctrl.trans.cond_header`

### 改文案（0 键）

| 键 | 现状 zh | 现状 en | 目标 zh | 目标 en | 依据 |
|---|---|---|---|---|---|
| （无） | | | | | |
### 删除（0 键）

| 键 | 现状 zh | 现状 en | 依据 |
|---|---|---|---|
| （无） | | | |
### 新增（0 键）

| 拟用键名 | 目标 zh | 目标 en | 用途（原型元素） | 依据 |
|---|---|---|---|---|
| （无） | | | | |
### 观察项

- `animctrl.entry` / `animctrl.states.entry`「entry」与 `animctrl.any.label`「任意」按 D-⑪ 保留。Unity 6 中文手册已查到官方写法「进入 (Entry)」「任意状态 (Any State)」（unity-terms T05 / T06），登记为备选（D-⑪ 保留现状与 en「Any State」均已追认，2026-11-29）。
- `animctrl.node.entry_btn` / `animctrl.ctx.set_entry`「设为入口」里的「入口」是 Lemon 对 Entry 的现有叫法；若 D-⑪ 改采「进入」，这两键须联动。
- 终态 / 求值序 / 设为入口 / 段名：成熟引擎无对应物，沿用现有（K4 后半句）。
- 原型 L.ac.exitTime 仍作「段末」、build-prototypes.mjs AC_TERMS 写「段末（不变）」，与批⓪ 方案 ⑪「Has Exit Time 保留英文」及本表 T03 不一致，属原型文案问题。
