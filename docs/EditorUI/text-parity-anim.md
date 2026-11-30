# 文案对照 · anim（anim.* 部分）

> 口径、总计、裁决点与观察项汇总见 [text-parity.md](./text-parity.md)；术语依据见 [unity-terms.md](./unity-terms.md)。单元格约定：`\|` = 竖线，`\n` = 换行，首尾比常规多一个空格 = 文案自带空格。依据里的 K4 拿不准标记已于 2026-11-29 全部裁决归位（见主文件「裁决记录」），不再新增。

> 所属模块：`Editor/Strings/{zh-CN,en}/anim.json`（231 键）。本文件只列 `anim.*` 前缀（动画面板 / 动画集 / 帧事件 / 精灵表取帧）；`animctrl.*` 与 `anim.lint.*` 见 [text-parity-animctrl.md](./text-parity-animctrl.md)。

## anim

> 本段 177 个现有键（`anim.*`；其中 `anim.lint.*` 5 键归 animctrl 表）。

### 保留（183 键）

`anim.name_label`, `anim.fps`, `anim.loop`, `anim.loop.once`, `anim.loop.pingpong`, `anim.status.pingpong`, `anim.status.unsaved`, `anim.play.rewind`, `anim.play.prev`, `anim.play.next`, `anim.play.toggle`, `anim.play.info_fmt`, `anim.frame.add`, `anim.frame.add_empty`, `anim.frame.duplicate`, `anim.frame.duplicate_tooltip`, `anim.frame.delete`, `anim.frame.delete_tooltip`, `anim.frame.ctx_insert_before`, `anim.frame.ctx_insert_after`, `anim.frame.drag_fmt`, `anim.frame.drop_append_hint`, `anim.frame.zoom_out`, `anim.event.row_label`, `anim.event.chip_fmt`, `anim.event.more_fmt`, `anim.event.add_tip_fmt`, `anim.event.ctx_add`, `anim.event.ctx_edit`, `anim.event.modal_new`, `anim.event.modal_edit`, `anim.event.frame`, `anim.event.id`, `anim.event.tip_fmt`, `anim.event.err_frame_fmt`, `anim.event.unreg_fmt`, `anim.event.chip_name_fmt`, `anim.event.tip_item_fmt`, `anim.event.ctx_edit_named_fmt`, `anim.event.name_label`, `anim.event.val_enable`, `anim.event.combo_item_fmt`, `anim.event.new_event`, `anim.event.new_create`, `anim.event.err_bad_name`, `anim.event.err_no_project`, `anim.event.err_table_fmt`, `anim.event.err_write_fmt`, `anim.event.err_load_reject`, `anim.pick.title`, `anim.pick.by_count`, `anim.pick.by_size`, `anim.pick.cols`, `anim.pick.rows`, `anim.pick.cell_w`, `anim.pick.cell_h`, `anim.pick.cell_info_fmt`, `anim.pick.meta_hint`, `anim.pick.all`, `anim.pick.none`, `anim.pick.selected_fmt`, `anim.pick.mode_rect`, `anim.pick.mode_click`, `anim.pick.zoom_hint`, `anim.pick.add_fmt`, `anim.pick.replace_fmt`, `anim.pick.meta_write_failed`, `anim.copypick.title`, `anim.io.quick_assets`, `anim.io.pick_sheet_title`, `anim.io.pick_images_title`, `anim.create.title`, `anim.create.button`, `anim.create.summary_fmt`, `anim.create.no_images`, `anim.create.save_dir_fmt`, `anim.create.err_no_images`, `anim.err.exists_fmt`, `anim.err.exists_on_disk_fmt`, `anim.err.file_missing_fmt`, `anim.err.import_failed_fmt`, `anim.err.not_sprite_fmt`, `anim.err.no_importable`, `anim.err.src_clip_parse_fmt`, `anim.set.name`, `anim.set.search_hint`, `anim.set.ctx_remove`, `anim.set.ctx_delete_file`, `anim.set.row_missing`, `anim.set.row_meta_fmt`, `anim.set.collapse_new`, `anim.set.entry_missing`, `anim.set.dup_name_fmt`, `anim.set.err_empty_name_fmt`, `anim.set.err_seg_entry_missing`, `anim.set.err_src_parse_fmt`, `anim.set.err_src_no_images`, `anim.set.create_title`, `anim.set.src_count_fmt`, `anim.parse_set_failed_fmt`, `anim.parse_clip_failed_fmt`, `anim.hint_pick_or_new`, `anim.hint_open_target`
, `anim.loop.tooltip`, `anim.status.once_clamped`, `anim.save.tooltip`, `anim.save.tooltip_set`, `anim.play.readonly_banner`, `anim.play.drop_hint`, `anim.frame.empty_hint`, `anim.frame.add_from_sheet`, `anim.frame.add_from_files`, `anim.frame.add_from_clip`, `anim.frame.ctx_delete`, `anim.frame.strip_header`, `anim.frame.zoom_in`, `anim.frame.thumb_missing`, `anim.frame.thumb_dangling`, `anim.event.more_tip_fmt`, `anim.event.add`, `anim.event.hint`, `anim.event.err_id_range`, `anim.event.err_dup`, `anim.event.val`, `anim.event.unreg_keep_hint`, `anim.event.hint_named`, `anim.event.err_dup_name`, `anim.pick.img_unavailable`, `anim.pick.mode_tooltip`, `anim.copypick.hint`, `anim.err.load_failed_fmt`, `anim.err.save_bad_fmt`, `anim.err.save_no_frames`, `anim.err.frame_dangling_fmt`, `anim.err.serialize_empty_fmt`, `anim.err.roundtrip_clip`, `anim.err.roundtrip_set`, `anim.err.write_failed_fmt`, `anim.err.saved_hint`, `anim.err.saved_dropped_fmt`, `anim.err.events_dropped_fmt`, `anim.err.name_invalid_fmt`, `anim.err.write_plain_fmt`, `anim.err.write_short`, `anim.err.clip_entry_dangling`, `anim.set.new_anim_tooltip`, `anim.set.rename_tooltip`, `anim.set.duplicate_tooltip`, `anim.set.remove_tooltip`, `anim.set.ctx_rename`, `anim.set.row_dangling_suffix`, `anim.set.row_corrupt`, `anim.set.row_no_frames`, `anim.set.empty`, `anim.set.play_ro_create`, `anim.set.play_ro_rename`, `anim.set.play_ro_duplicate`, `anim.set.adopted_fmt`, `anim.set.err_dup_name_fmt`, `anim.set.err_dangling_fmt`, `anim.set.err_set_name_fmt`, `anim.set.err_saved`, `anim.set.err_rescan_missing_fmt`, `anim.set.err_created_save_fmt`, `anim.set.err_copied_save_fmt`, `anim.set.err_remove_rollback_fmt`, `anim.set.err_delete_kept_fmt`, `anim.set.err_rename_rollback_fmt`, `anim.set.err_rename_diverged_fmt`, `anim.set.err_rename_failed`, `anim.set.err_src_dangling`, `anim.set.dest_fmt`, `anim.set.first_seg_check`, `anim.fix_json_hint`, `anim.save_all_missing`, `anim.save_all_saved`, `anim.set.header`, `anim.set.count_fmt`, `anim.frame.count_fmt`, `anim.frame.strip_shortcuts`, `anim.frame.append_cell`, `anim.empty_title`, `anim.play.shortcut_hint`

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
| `anim.big_window` | 大窗 | Floating | 动画面板大窗 / 停靠切换 | 原型 animation.mjs:286,370；D-⑩ |
| `anim.dock` | 停靠 | Docked | 同上（停靠态） | 原型 animation.mjs:373；D-⑩ |

### 观察项

- `anim.hint_open_target` 等句中的「Assets」指资源面板；裁决点 ⑦（2026-11-29 追认）：目标列 zh 指面板时用「资源面板」、en 保持 Assets panel；该键为保留现状（无目标列），不动。
- 「段 / 集」是 Lemon 动画集资产模型的自有术语（一段 = 一个 .clip，若干段组成一个 .ani），Unity 无对应数据结构，全部保留。
- `anim.frame.add_empty`「空帧（插到选中后）」、`anim.set.ctx_remove`「从集移除（保留动画文件）」的括注是必要限定，保留。
- 「帧事件」是 Lemon 自有概念（在某一帧上触发脚本回调）；Unity 的 Animation Event 中文写法未查到原文，不改称。
