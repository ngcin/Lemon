# 文案对照 · panels · package · profiler · common · viewport · console

> 口径、总计、裁决点与观察项汇总见 [text-parity.md](./text-parity.md)；术语依据见 [unity-terms.md](./unity-terms.md)。单元格约定：`\|` = 竖线，`\n` = 换行，首尾比常规多一个空格 = 文案自带空格。依据里的 K4 拿不准标记已于 2026-11-29 全部裁决归位（见主文件「裁决记录」），不再新增。

> 六个小模块各在自己的 `## 模块` 段里：[panels](#panels) 60 键、[package](#package) 15 键、[profiler](#profiler) 14 键、[common](#common) 9 键、[viewport](#viewport) 9 键、[console](#console) 8 键。

## panels

> 60 键：11 个面板页签名 + 瓦片面板（`tilemap.*`）。

### 保留（56 键）

`panel.hierarchy`, `panel.inspector`, `panel.scene`, `panel.game`, `panel.assets`, `panel.console`, `panel.animation`, `panel.profiler`, `panel.animcontroller`, `panel.tilepalette`, `tilemap.readonly`, `tilemap.no_tileset`, `tilemap.tileset_missing`, `tilemap.tileset`, `tilemap.tool_select`, `tilemap.tool_brush`, `tilemap.tool_rect`, `tilemap.tool_flood`, `tilemap.tool_eyedropper`, `tilemap.tool_erase`, `tilemap.pick_hint`, `tilemap.tile_fmt`, `tilemap.solid`, `tilemap.group`, `tilemap.solid_badge`, `tilemap.create_title`, `tilemap.width`, `tilemap.height`, `tilemap.cell`, `tilemap.create`, `tilemap.create_hint`, `tilemap.created`, `tilemap.saved`, `tilemap.write_failed`, `tilemap.err_serialize`, `tilemap.err_no_tileset`, `tilemap.err_empty_group`, `tilemap.err_dims`, `tilemap.create_disabled_play`, `tilemap.exists`, `tilemap.add_title`, `tilemap.add_btn`, `tilemap.pick_sprite`, `tilemap.err_nosprite`, `tilemap.err_add_cap`, `tilemap.err_group_autotile`, `tilemap.show_flow`, `tilemap.map_layers_fmt`, `tilemap.active_tileset_fmt`, `tilemap.layer`, `tilemap.no_layer`, `tilemap.layer_locked_suffix`, `tilemap.layer_disabled_suffix`, `tilemap.paint_to_fmt`
, `tilemap.paint_hint`
, `panel.package`

### 改文案（4 键）

| 键 | 现状 zh | 现状 en | 目标 zh | 目标 en | 依据 |
|---|---|---|---|---|---|
| `tilemap.flow_hint` | 场景有 NavGoal 时按流场绘制（编辑态为预览场，Play 态为系统场） | Draws when a NavGoal exists (preview in Edit mode, live field in Play) | 场景中存在 NavGoal 时显示 | Shown when the scene has a NavGoal | K4（去「预览场 / 系统场」） |
| `tilemap.layer_locked_hint` | 图层已锁定——绘制类工具禁用（仅本会话） | Layer is locked — paint tools disabled (session lock) | 图层已锁定，绘制工具不可用 | Layer is locked; paint tools are unavailable | 裁决调整：保留原因「绘制工具不可用」，去「（仅本会话）」（会话语义在锁定按钮 tooltip 已有）（2026-11-29 追认） |
| `tilemap.layer_disabled_hint` | 图层已停用——绘制类工具禁用 | Layer is hidden — paint tools disabled | 图层已停用，绘制工具不可用 | Layer is disabled; paint tools are unavailable | 裁决调整：保留原因「绘制工具不可用」，去「（仅本会话）」（会话语义在锁定按钮 tooltip 已有）；en hidden 改 disabled（2026-11-29 追认） |
| `tilemap.layer_unresolved_fmt` | 图层「{0}」未解析：tileset 缺失或坏档（仅该层降级） | Layer "{0}" unresolved: tileset missing or bad (only this layer is degraded) | 图层「{0}」不可用：tileset 缺失或损坏 | Layer "{0}" unavailable: tileset missing or corrupt | K4（去「未解析 / 坏档（仅该层降级）」） |

### 删除（0 键）

| 键 | 现状 zh | 现状 en | 依据 |
|---|---|---|---|
| （无） | | | |
### 新增（0 键）

| 拟用键名 | 目标 zh | 目标 en | 用途（原型元素） | 依据 |
|---|---|---|---|---|
| （无） | | | | |
### 观察项

- 面板页签名全部保留：层级 / 检查器 / 场景 / 游戏 / 资源 / 控制台 / 动画 / 性能分析器 / 动画状态机 / 瓦片面板。「检查器」与 Unity 中文手册的「检视面板 (Inspector)」不同——裁决点 ⑧（2026-11-29 追认）保留「检查器」，登记为有意偏离手册译名；「性能分析器」与 Unity 一致（T46）。
- TilePalette 无专门原型，按 D-④ 令牌跟随；`tilemap.*` 里 Tilemap / tilemap / 瓦片地图、tileset / 瓦片集 中英混用（T59：Unity 中文手册未译 Tilemap），统一留给 M14 批①③ 重做瓦片面板时处理，本表不动。
- 原型场景笔刷态提示条「笔刷 3×3 · 左键绘制 · 右键擦除 · Shift 直线」（panels.mjs:493）含不存在的「右键擦除 / Shift 直线」，K7 已定文字为「左键绘制 · 右键平移」，即上面的 tilemap.paint_hint 目标；前缀「笔刷 N×N」属动态信息，若保留需另立键。

## package

> 17 键：构建面板（原「打包」）。

### 保留（17 键）

`package.form_zip`, `package.form_nsi`, `package.out`, `package.pick_out`, `package.pick_out_title`, `package.cancel`, `package.idle`, `package.done_fail`, `package.proj_missing`
, `package.start`, `package.running`, `package.done_ok`, `package.cancelled`, `package.probe`, `package.log_empty`, `package.forms`, `package.probe_missing`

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

- 原型 L.pkg.state.fail「失败（rc=1）」与现状同义；`package.done_fail`「失败（rc=」是拼接片段，不动。
- D-⑨：前置探测只显示最后一条（跟现状），原型列全部的画法要改回；`package.probe` 文字不受影响。
- 构建面板的流式日志行（原型 PKG_LOG 样本）是编排脚本的原始输出，不是界面文案，不进语言包。

## profiler

> 20 键：性能分析器。

### 保留（20 键）

`prof.plot_overlay_fmt`, `prof.col_system`, `prof.col_max`, `prof.col_runs`, `prof.gc_per_frame_fmt`, `prof.gc_zero`, `prof.reset_peaks`
, `prof.col_last`, `prof.gc_hot`, `prof.gc_no_host`, `prof.hot_reload_fmt`, `prof.gpu_col`, `prof.kpi_fps`, `prof.kpi_gpu`, `prof.kpi_gc`, `prof.kpi_hot_reload`, `prof.unit_fps`, `prof.unit_ms`, `prof.unit_per_frame`
, `prof.kpi_not_collected_fmt`

### 改文案（0 键）

| 键 | 现状 zh | 现状 en | 目标 zh | 目标 en | 依据 |
|---|---|---|---|---|---|
| （无） | | | | | |
### 删除（0 键）

| 键 | 现状 zh | 现状 en | 依据 |
|---|---|---|---|
| （无） | | | |
### 新增（2 键）

| 拟用键名 | 目标 zh | 目标 en | 用途（原型元素） | 依据 |
|---|---|---|---|---|
| `prof.gc_ok_fmt` | GC {0} B/帧 · 达标 | GC {0} B/frame · OK | 底部 GC 状态行 | 原型 panels.mjs:741 |
| `prof.hot_summary_fmt` | 热重载 {0} · 未回收 {1} | Hot reloads {0} · not collected {1} | 底部热重载摘要行（原型作「泄漏」，与 prof.hot_reload_fmt 统一为「未回收」） | 原型 panels.mjs:742 |

### 观察项

- 原型 KPI 行「次 · 泄漏 0」「热重载 3 · 泄漏 0」用「泄漏」，现状 prof.hot_reload_fmt 用「旧域未回收」；目标统一为「未回收」（与代码变量 leaks 的含义是否一致，请批⑦ 复核）。
- 原型曲线标题「帧时间 16.1 ms · 峰值 22.4 ms」对应现状 prof.plot_overlay_fmt「平均 {0}ms  最大 {1}ms」，复用现状键。
- 与状态栏重复的 GC / 热重载数据去重是批⑦ 的呈现事项，不新增键。

## common

> 9 键：通用按钮名。

### 保留（8 键）

`common.save`, `common.cancel`, `common.close`, `common.ok`, `common.browse`, `common.delete`, `common.rename`, `common.duplicate`

### 改文案（0 键）

| 键 | 现状 zh | 现状 en | 目标 zh | 目标 en | 依据 |
|---|---|---|---|---|---|
| （无） | | | | | |

### 删除（1 键）

| 键 | 现状 zh | 现状 en | 依据 |
|---|---|---|---|
| `common.confirm` | 确认 | Confirm | 死键：`common.confirm` 在 Editor/ 源码零引用（tr / trFmt 字面量与全文检索均无） |

### 新增（0 键）

| 拟用键名 | 目标 zh | 目标 en | 用途（原型元素） | 依据 |
|---|---|---|---|---|
| （无） | | | | |

### 观察项

- `common.duplicate`「复制」同为源码零引用，但批⑧ 层级右键若采用「标签 + 右侧快捷键」形态，「复制」标签可直接复用本键，暂留。

## viewport

> 13 键：场景 / 游戏视图的悬浮提示。

### 保留（13 键）

`vp.aspect_free`, `vp.aspect_tooltip`, `vp.ui_preview`, `vp.status_fmt`, `vp.offscreen_hint`, `vp.click_to_focus`
, `vp.ui_preview_tooltip`, `vp.input_routed`, `vp.scale_label`, `vp.play_canvas_hint`, `vp.playing_chip`, `vp.ui_preview_chip`, `vp.world_label`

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

- 原型场景状态胶囊把 vp.status_fmt 拆成「缩放 / x y / 可见」三段并把比例写成「缩放 1.00」；现状单键「缩放 {0}x  中心 ({1}, {2})  可见 {3}」保留，拆段属批⑥ 呈现。
- 「Ui」与「UI」大小写并存——裁决点 ⑨（2026-11-29 追认）：目标文案统一「UI」；`UiKit` 等专名与代码标识符不动（现状列的「Ui」保持原文不动）。
- 原型 Ui 预览里的示例游戏界面（暂停 / 继续 / 设置 / 退出到主菜单）是运行时游戏 UI 样本，不是编辑器文案。

## console

> 14 键：控制台。

### 保留（14 键）

`console.level_info`, `console.level_warn`, `console.level_error`, `console.auto_scroll`, `console.collapse`, `console.copy_all`, `console.copy_last`
, `console.clear`, `console.level_all`, `console.search_hint`, `console.play_divider`, `console.empty_title`, `console.empty_hint`, `console.search_info_fmt`

### 改文案（0 键）

| 键 | 现状 zh | 现状 en | 目标 zh | 目标 en | 依据 |
|---|---|---|---|---|---|
| （无） | | | | | |
### 删除（0 键）

| 键 | 现状 zh | 现状 en | 依据 |
|---|---|---|---|
| （无） | | | |
### 新增（1 键）

| 拟用键名 | 目标 zh | 目标 en | 用途（原型元素） | 依据 |
|---|---|---|---|---|
| `console.jump` | 跳转 | Jump | 日志行跳转入口文字 | 原型 panels.mjs:638 |

### 观察项

- `console.level_info`「信息」：Unity 中文手册把三档过滤器写作 Messages / Warnings / Errors，正文作「消息 / 警告 / 错误」（T45）。「信息」→「日志」或「消息」留批⑫ 定。
- `console.collapse`「折叠」：Unity 标签 Collapse 保留英文、说明为「仅显示重复消息的第一次出现」（T43），zh 无官方译名可抄，保留。
- 原型日志行的消息文本（资源扫描完成…、NullReferenceException…）与来源列「脚本」是样本数据，不是界面文案。
