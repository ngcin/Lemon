# 文案对照 · inspector 与 hierarchy（检查器 · 层级）

> 口径、总计、裁决点与观察项汇总见 [text-parity.md](./text-parity.md)；术语依据见 [unity-terms.md](./unity-terms.md)。单元格约定：`\|` = 竖线，`\n` = 换行，首尾比常规多一个空格 = 文案自带空格。依据里的 K4 拿不准标记已于 2026-11-29 全部裁决归位（见主文件「裁决记录」），不再新增。

> 两个面板的键各在自己的 `## 模块` 段里：[inspector](#inspector) 78 键、[hierarchy](#hierarchy) 43 键。

## inspector

> 100 键：实体头 / Prefab 条 / 脚本段 / 添加组件（含分组名）/ 动画参数 / 图层页。组件标题与字段标签在 [text-parity-display.md](./text-parity-display.md)。

### 保留（100 键）

`insp.internal`, `insp.none`, `insp.sprite_builtin_fmt`, `insp.clear_ref`, `insp.clip_dangling_fmt`, `insp.open_in_anim`, `insp.null_ref`, `insp.select_entity`, `insp.reset_field_tip_fmt`, `insp.no_selection`, `insp.prefab_instance_fmt`, `insp.prefab_source_missing`, `insp.prefab_apply`, `insp.prefab_revert`, `insp.script`, `insp.script_none`, `insp.script_attached`, `insp.script_no_asset`, `insp.script_resolved`, `insp.add_script`, `insp.add_script_tooltip_fmt`, `insp.script_field_default`, `insp.script_asset_none`, `insp.new_script`, `insp.new_script_name_label`, `insp.new_script_loc_label`, `insp.new_script_preview_label`, `insp.new_script_pick_dir`, `insp.new_script_bad_path`, `insp.new_script_create`, `insp.new_script_cancel`, `insp.new_script_bad_name`, `insp.new_script_keyword_name`, `insp.new_script_exists`, `insp.add_component`, `insp.collapse_all`, `insp.expand_all`, `insp.prefab_info_fmt`, `insp.prefab_none`, `insp.prefab_dangling_fmt`, `insp.animparams.badctrl_fmt`, `insp.animparams.fire`, `insp.layer_side_above`, `insp.layer_side_below`, `insp.layer_section`, `insp.layer_position`, `insp.layer_order`, `insp.layer_move_up`, `insp.layer_move_down`, `insp.layer_collision`, `insp.layer_enabled`, `insp.layer_locked`, `insp.layer_locked_note`, `insp.layer_stats_fmt`, `insp.layer_clear`, `insp.layer_delete`, `insp.layer_clear_title`, `insp.layer_clear_body`, `insp.layer_clear_btn`
, `insp.clip_none`, `insp.guid_dangling_fmt`, `insp.clipset_none`, `insp.controller_none`, `insp.rml_none`, `insp.audio_none`, `insp.play_banner`, `insp.prefab_break`, `insp.script_tooltip`, `insp.script_unresolved`, `insp.no_script_host`, `insp.script_field_default_tip`, `insp.new_script_prompt`, `insp.reset_component`, `insp.animparams.noctrl`, `insp.animparams.edit_hint`, `insp.ysort_tip`, `insp.layer_info_fmt`, `insp.layer_ysort_fmt`, `insp.multi_sel_fmt`, `insp.multi_primary_fmt`, `insp.script_slot_fmt`, `insp.script_dup_type`, `insp.script_slots_hint_fmt`, `insp.empty_title`, `insp.empty_hint`, `insp.empty_shortcuts`, `insp.comp_menu_hint`, `insp.add_component_search_hint`, `insp.add_component_hint`, `insp.prefab_revert_disabled`, `insp.prefab_missing_suffix`
, `insp.cat.core`, `insp.cat.rendering`, `insp.cat.animation`, `insp.cat.ai_movement`, `insp.cat.combat`, `insp.cat.progression`, `insp.cat.level_flow`, `insp.cat.ui_audio`, `insp.cat.other`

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

- Prefab 三动作：zh「应用 / 还原」与 Unity 中文手册正文一致（T17 / T18），不动；第三动作 en 现状「Break」非 Unity 用词，原型 panels.mjs:303 也写作「Break」，应随本表改「Unpack」。
- 原型 panels.mjs 右端的「Play World」字样（检查器横幅 :195、场景胶囊 :428、性能面板徽标 :694）是编辑器内部术语（编辑世界 / 运行世界的区分），本表不登记为新增键；裁决点 ⑥（2026-11-29 追认）：原型侧全删，⓪b 阶段 2 执行。
- 原型里的 Collider2D / Rigidbody2D / ParticleEmitter2D 是引擎不存在的虚构组件（批⓪ 方案 §10 P0-1），不登记。
- 「挂 / 已挂」是检查器脚本段的既有口语动词；裁决点 ⑤（2026-11-29 追认）目标统一「添加」——「附加」在术语表无落地出处（见 unity-terms T62）；现状列不动。
- 原型「未选中实体 / 在层级或场景视图中点选」为两行空态；现状单键 insp.no_selection 文案无误，两者并存，由批⑨ 择一。

## hierarchy

> 49 键：创建 / 右键菜单 / 分组头 / 图层行菜单 / 新建与删除图层模态。

### 保留（49 键）

> hier.layer_hide / layer_show / layer_lock / layer_unlock：均为图标 tooltip（HierarchyPanel.cpp:954/967、TilePalettePanel.cpp:682/696），括注是行为限定（隐藏持久化、锁定仅本会话——隐藏存盘、锁定不存盘），不是解释性长句，保留（2026-11-29 追认）。

`hier.search_hint`, `hier.create`, `hier.ui_pick_title`, `hier.ui_pick_body`, `hier.ui_pick_empty`, `hier.ctx_create_empty`, `hier.ctx_create_sprite`, `hier.ctx_create_ui_doc`, `hier.group_unassigned`, `hier.scene_header`, `hier.ddol_badge`, `hier.tilemap_group_fmt`, `hier.entities_sep`, `hier.layer_active`, `hier.layer_new`, `hier.layer_show_all`, `hier.layer_unlock_all`, `hier.layer_hide`, `hier.layer_show`, `hier.layer_lock`, `hier.layer_unlock`, `hier.layer_move_above`, `hier.layer_move_below`, `hier.layer_create_title`, `hier.layer_create_name`, `hier.layer_create_tileset`, `hier.layer_create_btn`, `hier.layer_create_failed`, `hier.layer_delete_title`, `hier.layer_delete_body`, `hier.layer_delete_btn`
, `hier.create_empty`, `hier.create_sprite`, `hier.create_ui_doc`, `hier.rename_f2`, `hier.duplicate_ctrl_d`, `hier.delete_del`, `hier.detach`, `hier.make_prefab`, `hier.group_ddol`, `hier.layer_rename_f2`, `hier.layer_duplicate_ctrl_d`, `hier.layer_delete_del`, `hier.search_result_fmt`, `hier.search_clear_hint`, `hier.empty_title`, `hier.empty_hint`, `hier.empty_action`, `hier.shortcut_hints`

### 改文案（0 键）

| 键 | 现状 zh | 现状 en | 目标 zh | 目标 en | 依据 |
|---|---|---|---|---|---|
| （无） | | | | | |
### 删除（0 键）

| 键 | 现状 zh | 现状 en | 依据 |
|---|---|---|---|
| （无） | | | |
### 新增（4 键）

| 拟用键名 | 目标 zh | 目标 en | 用途（原型元素） | 依据 |
|---|---|---|---|---|
| `hier.empty_hint2` | 也可以从资源面板拖入 Prefab | You can also drag a Prefab in from the Assets panel | 空场景空态第二行 | 原型 panels.mjs:96 |
| `hier.rename_hint` | 名称不能为空；回车确认 · Esc 取消 | Name cannot be empty · Enter to confirm · Esc to cancel | 就地重命名时底部提示 | 原型 panels.mjs:185 |
| `hier.cross_scene_badge` | 跨场 | Cross-scene | Play 态跨场常驻组徽标 | 原型 panels.mjs:101 |
| `hier.scene_loaded_suffix` | 已装载 | loaded | Play 态已装载场景组头 | 原型 panels.mjs:109 |

### 观察项

- 原型搜索框占位作「搜索层级…」（panels.mjs:84），现状「搜索实体名…」；占位符说明搜的是什么，保留现状。
- 右键菜单的「标签 + 右侧快捷键」形态（原型 panels.mjs:173-182）要求把 `hier.rename_f2`「重命名 (F2)」这类串里的快捷键拆到提示列；涉及 hier.* 6 键与 `anim.frame.ctx_delete`——裁决点 ③（2026-11-29 追认）：快捷键由代码走 MenuItem(label, shortcut) 右对齐，文案键只留标签。
- Play 态「未分组」合成组（批⓪ 方案 ⓪b 补漏画）复用 `hier.group_unassigned`「未分组」，不新增键。
- `hier.layer_create_tileset`「tileset」与 `tilemap.*` 的中英混用一并留给 M14（T59）。
