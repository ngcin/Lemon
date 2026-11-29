# 文案对照 · assets 与 filepicker（M11 定稿模块）

> 口径、总计、裁决点与观察项汇总见 [text-parity.md](./text-parity.md)；术语依据见 [unity-terms.md](./unity-terms.md)。单元格约定：`\|` = 竖线，`\n` = 换行，首尾比常规多一个空格 = 文案自带空格。依据里的 K4 拿不准标记已于 2026-11-29 全部裁决归位（见主文件「裁决记录」），不再新增。

> 两个 M11 定稿模块，默认全保留：[assets](#assets) 111 键、[filepicker](#filepicker) 42 键。

## assets

> 111 键。M11 定稿（ADR-024），原型 D12 明确不重做 → 默认全保留。

### 保留（110 键）

`assets.crumb_root`, `assets.search_hint`, `assets.ctx.create_anim_from_folder`, `assets.ctx.new_anim_set`, `assets.ctx.copy_guid`, `assets.ctx.audio_params`, `assets.tip.imported_fmt`, `assets.tip.not_imported`, `assets.tip.rcss`, `assets.table.view_header`, `assets.table.enlarge`, `assets.table.editor_title_fmt`, `assets.table.parse_error_fmt`, `assets.table.summary_fmt`, `assets.table.playing_hint`, `assets.table.rejected_fmt`, `assets.table.write_fail_fmt`, `assets.audio.title`, `assets.audio.loop_hint`, `assets.audio.loop_start`, `assets.audio.loop_end`, `assets.audio.preload`, `assets.audio.fx_header`, `assets.audio.retrigger`, `assets.audio.min_interval`, `assets.audio.min_interval_fmt`, `assets.audio.voice_cap`, `assets.audio.max_voices`, `assets.audio.pitch_jitter`, `assets.audio.jitter_range`, `assets.audio.jitter_range_fmt`, `assets.audio.baked_fmt`, `assets.audio.not_baked`, `assets.audio.tip_actions`, `assets.ctx.new_controller`, `assets.nav.tree`, `assets.nav.back`, `assets.nav.forward`, `assets.nav.up`, `assets.search_clear`, `assets.type_label`, `assets.type.all`, `assets.type.sprite`, `assets.type.clip`, `assets.type.set`, `assets.type.prefab`, `assets.type.table`, `assets.type.script`, `assets.type.controller`, `assets.type.tileset`, `assets.type.rml`, `assets.type.rcss`, `assets.type.audio`, `assets.type.font`, `assets.type.folder`, `assets.view.grid`, `assets.view.list`, `assets.col.name`, `assets.col.type`, `assets.col.size`, `assets.col.time`, `assets.search.info_fmt`, `assets.empty.folder`, `assets.empty.folder_hint`, `assets.empty.search_fmt`, `assets.empty.clear_search`, `assets.empty.filter_fmt`, `assets.empty.clear_filter`, `assets.act.new`, `assets.new_folder_name`, `assets.act.import`, `assets.status.items_fmt`, `assets.status.selected_fmt`, `assets.ctx.open`, `assets.ctx.new_folder`, `assets.ctx.import_here`, `assets.ctx.refresh`, `assets.ctx.show_in_manager`, `assets.primary.sprite`, `assets.primary.clip`, `assets.primary.set`, `assets.primary.table`, `assets.primary.controller`, `assets.primary.tileset`, `assets.primary.rml`, `assets.primary.audio`, `assets.tip.folder`, `assets.tip.dbl_fmt`, `assets.del.title`, `assets.del.folder_fmt`, `assets.del.folder_empty_fmt`, `assets.del.multi_fmt`, `assets.del.warn`, `assets.del.done_fmt`, `assets.rename.empty`, `assets.rename.illegal`, `assets.rename.reserved_fmt`, `assets.rename.trailing`, `assets.rename.exists`, `assets.rename.failed`, `assets.move.tooltip_fmt`, `assets.move.forbidden`, `assets.move.folder_forbidden`, `assets.move.clash_fmt`, `assets.move.failed`, `assets.move.done_fmt`, `assets.move.into_self`, `assets.folder.locked`, `assets.import.done_fmt`, `assets.new_folder_failed`

### 改文案（1 键）

| 键 | 现状 zh | 现状 en | 目标 zh | 目标 en | 依据 |
|---|---|---|---|---|---|
| `assets.status.health_fmt` | 体检红字 {0} | {0} health issues | {0} 个问题 | {0} issues | K4（评审重点键：去内部黑话「体检红字」）——assets 模块属 M11 定稿、默认全保留，本键因是重点键作唯一例外 |

### 删除（0 键）

| 键 | 现状 zh | 现状 en | 依据 |
|---|---|---|---|
| （无） | | | |

### 新增（0 键）

| 拟用键名 | 目标 zh | 目标 en | 用途（原型元素） | 依据 |
|---|---|---|---|---|
| （无） | | | | |

### 观察项

- assets 模块（M11 定稿，原型 D12 不重做）除上面的重点键外全部保留。以下几条与 K4 有张力，只记录、不进改文案：
- `assets.audio.retrigger`「限制连播间隔（同一音效快速连发时听起来只响一次）」、`assets.audio.voice_cap`、`assets.audio.preload`、`assets.audio.pitch_jitter` 是带解释的复选框标签（括注解释效果）；`assets.audio.baked_fmt`「已烤」、`assets.audio.not_baked`「未烤…现烤」是内部黑话。
- `assets.table.summary_fmt`、`assets.tip.rcss`、`assets.tip.folder`、`assets.tip_actions` 把操作说明拼进了提示串（M11 冒烟锚点可能在用，重排前先核）。
- `assets.ctx.audio_params` zh「音频参数…」/ `assets.audio.title` zh「音频参数」：Unity Audio Source 的设置页无对应名，保留。
- 死键：`assets.type_label`、`assets.import.done_fmt` 源码零引用（check_alignment 的消费扫描口径）；M11 定稿模块不删，留给 M11 债表。

## filepicker

> 42 键。M11 定稿，默认全保留。

### 保留（42 键）

`fp.back`, `fp.forward`, `fp.up`, `fp.path`, `fp.path_tooltip`, `fp.path_missing`, `fp.refresh`, `fp.star`, `fp.new_folder`, `fp.new_folder_name`, `fp.places`, `fp.files`, `fp.quick`, `fp.home`, `fp.favorites`, `fp.recent`, `fp.unfavorite`, `fp.unrecent`, `fp.show_hidden`, `fp.filter`, `fp.filter_hint`, `fp.sort`, `fp.sort.name`, `fp.sort.modified`, `fp.sort.size`, `fp.view_list`, `fp.view_thumbs`, `fp.file_name`, `fp.current_dir`, `fp.type.scene`, `fp.type.image`, `fp.type.all`, `fp.mismatch`, `fp.select_this_dir`, `fp.open`, `fp.save`, `fp.import`, `fp.overwrite`, `fp.overwrite_fmt`, `fp.selected_fmt`, `fp.empty`, `fp.empty_filter_fmt`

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

- filepicker 模块（M11 定稿）全部保留。与 K4 有张力处只记录：`fp.show_hidden` zh「隐藏文件」是「显示隐藏文件」开关，中文易读成动词短语（en 为 Hidden files）；`fp.path_tooltip`、`fp.selected_fmt` 把操作说明拼进了提示串。
- 死键：`fp.path_missing` 源码零引用；M11 定稿模块不删，留给 M11 债表。
