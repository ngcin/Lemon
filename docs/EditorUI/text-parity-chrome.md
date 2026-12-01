# 文案对照 · chrome（菜单 · 工具栏 · 状态栏 · 模态 · 向导）

> 口径、总计、裁决点与观察项汇总见 [text-parity.md](./text-parity.md)；术语依据见 [unity-terms.md](./unity-terms.md)。单元格约定：`\|` = 竖线，`\n` = 换行，首尾比常规多一个空格 = 文案自带空格。依据里的 K4 拿不准标记已于 2026-11-29 全部裁决归位（见主文件「裁决记录」），不再新增。

> 所属模块：`Editor/Strings/{zh-CN,en}/chrome.json`。

## chrome

> 120 + 25 键（M14 批① 2026-12-01 并入 25）：菜单 / 工具栏 / 状态栏 / 布局 / 关于 / 音频混音器 / 孤儿清理 / 各模态与向导 / 崩溃恢复 / 新建瓦片集。

### 保留（120 + 25 键：M14 批① 2026-12-01 并入 25）
, `menu.gameobject`, `menu.package`, `tool.play`, `tool.stop`, `tool.pause`, `tool.step`, `layout.tooltip`, `status.play`, `status.no_project`, `status.compiling`, `banner.play_mode`, `tool.play_label`, `tool.stop_label`, `status.mid_fmt`
`menu.file`, `menu.edit`, `menu.assets`, `menu.window`, `menu.help`, `menu.language`, `menu.new_scene`, `menu.open_scene`, `menu.recent_scenes`, `menu.current_suffix`, `menu.save_scene_fmt`, `menu.save_scene_shortcut`, `menu.save_as`, `menu.new_project`, `menu.open_project`, `menu.recent_projects`, `menu.clear_list`, `menu.exit`, `menu.undo`, `menu.redo`, `menu.import_file`, `menu.rescan_assets`, `menu.sweep_orphan_metas`, `menu.new_script`, `menu.new_script_tooltip`, `menu.rebuild_scripts`, `menu.project_fmt`, `menu.create_empty`, `menu.create_sprite`, `menu.audio_mixer`, `menu.imgui_demo`, `menu.about`, `tool.select`, `tool.move`, `tool.rotate`, `tool.scale`, `tool.grid`, `tool.snap`, `layout.default_preview`, `layout.default`, `layout.save_current`, `layout.update_fmt`, `layout.delete_fmt`, `layout.save_title`, `layout.name_label`, `status.last_build_fmt`, `card.no_project`, `card.title`, `card.hint`, `card.recent`, `about.title`, `about.line2`, `audio.title`, `audio.ok`, `audio.voices_fmt`, `audio.master`, `audio.stop_all`, `sweep.title`, `sweep.cleaned_fmt`, `sweep.none_kept`, `picker.project_quick`, `modal.unsaved_title`, `modal.unsaved_body_fmt`, `modal.save_exit`, `modal.discard`, `modal.discard_exit`, `modal.script_not_ready_title`, `modal.rebuild_and_play`, `modal.new_project_title`, `wizard.template_label`, `wizard.tpl_blank`, `wizard.tpl_vs`, `wizard.tpl_blank_desc`, `wizard.tpl_vs_desc`, `wizard.tpl_td`, `wizard.uikit`, `wizard.name_label`, `wizard.parent_label`, `wizard.pick_parent_title`, `wizard.create_and_open`, `modal.new_script_title`, `modal.class_name_label`, `modal.create_and_compile`, `picker.open_scene`, `picker.save_scene_as`, `picker.import_asset`, `picker.open_project_title`, `recovery.title`, `recovery.body_fmt`, `recovery.hint`, `recovery.restore`, `recovery.ignore`, `recovery.ignore_delete`, `status.title_no_project`
, `menu.assets_stat_fmt`, `about.line1_fmt`, `audio.silent`, `audio.shared_hint`, `audio.retrigger`, `audio.cooldown`, `audio.jitter`, `sweep.kept_fmt`, `modal.script_not_ready_body`, `wizard.tpl_td_desc`, `wizard.uikit_note`, `modal.new_script_body`
, `menu.new_tileset`, `menu.new_tileset_tooltip`, `modal.new_tileset_title`, `modal.tileset_body`, `modal.tileset_name`, `modal.tileset_sheet`, `modal.tileset_pick_sheet`, `modal.tileset_cell_w`, `modal.tileset_cell_h`, `modal.tileset_grid_fmt`, `modal.tileset_cell_locked`, `modal.tileset_recognize`, `modal.tileset_recognize_hint`, `modal.create`, `modal.tileset_err_name_fmt`, `modal.tileset_err_exists_fmt`, `modal.tileset_err_no_sheet`, `modal.tileset_err_cell`, `modal.tileset_err_decode`, `modal.tileset_err_divide_fmt`, `modal.tileset_err_too_many`, `modal.tileset_err_slice`, `modal.tileset_err_write_fmt`, `modal.tileset_err_rescan_missing_fmt`, `modal.tileset_warn_check_fmt`（M14 批① 2026-12-01 并入 25 键：命令 assets.new_tileset 的文案 / 提示 + 新建瓦片集模态；术语按「瓦片集 / 图集 / 格」）

> recovery.hint：崩溃恢复对话框三选项各自的行为，「丢弃备份」不可逆，是做决定所需的信息，保留（2026-11-29 追认）。

### 改文案（0 键）

| 键 | 现状 zh | 现状 en | 目标 zh | 目标 en | 依据 |
|---|---|---|---|---|---|
| （无） | | | | | |
### 删除（0 键）

| 键 | 现状 zh | 现状 en | 依据 |
|---|---|---|---|
| （无） | | | |
### 新增（0 键）

批⓪b 拟定的 3 键（`tool.play_label` / `tool.stop_label` / `status.mid_fmt`）已随 M15 批⑤ 落地并转入「保留」；后续新增键按模块表登记。

### 观察项

- `status.last_build_fmt`「上次编译 {0}ms」保留（M15 批⑤ 已去前导 `| `）：原型 ui.mjs:332 把同一数据写成「构建 {0}s」，与 D-⑧「构建 = Build（打包）」撞词，属原型文案问题，建议原型侧改回「编译」。
- 状态栏各段的分隔符与排列由批⑤ 落地（三段：左场景/项目、中计数、右 FPS/分辨率/缩放/编译/Play，分隔用 `·`），本表只管文字。
- 菜单名原照 Unity（T28）；裁决点 ④（2026-11-29 追认）：统一「实体」，`menu.gameobject` 改 zh「实体」/ en「Entity」。
- `menu.imgui_demo`「Dear ImGui Demo」是 Window 菜单里的开发调试入口（`EditorAppChrome.cpp:215`，未按构建类型隐藏）；文案本身不改，是否只在调试构建显示属功能面，不在本表范围。
- T38：Unity 中文手册作「新场景 (New Scene)」，Lemon「新建场景」措辞等价，保留。
- 工具栏左段撤销 / 重做 / 保存（原型 D2）为纯图标键，悬停提示复用 `menu.undo` / `menu.redo` / `common.save`，不新增键。
