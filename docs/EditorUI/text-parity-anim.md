# 文案对照 · anim（anim.* 部分）

> 口径、总计、裁决点与观察项汇总见 [text-parity.md](./text-parity.md)；术语依据见 [unity-terms.md](./unity-terms.md)。单元格约定：`\|` = 竖线，`\n` = 换行，首尾比常规多一个空格 = 文案自带空格。依据里的 K4 拿不准标记已于 2026-11-29 全部裁决归位（见主文件「裁决记录」），不再新增。

> 所属模块：`Editor/Strings/{zh-CN,en}/anim.json`（231 键）。本文件只列 `anim.*` 前缀（动画面板 / 动画集 / 帧事件 / 精灵表取帧）；`animctrl.*` 与 `anim.lint.*` 见 [text-parity-animctrl.md](./text-parity-animctrl.md)。

## anim

> 本段 177 个现有键（`anim.*`；其中 `anim.lint.*` 5 键归 animctrl 表）。

### 保留（103 键）

`anim.name_label`, `anim.fps`, `anim.loop`, `anim.loop.once`, `anim.loop.pingpong`, `anim.status.pingpong`, `anim.status.unsaved`, `anim.play.rewind`, `anim.play.prev`, `anim.play.next`, `anim.play.toggle`, `anim.play.info_fmt`, `anim.frame.add`, `anim.frame.add_empty`, `anim.frame.duplicate`, `anim.frame.duplicate_tooltip`, `anim.frame.delete`, `anim.frame.delete_tooltip`, `anim.frame.ctx_insert_before`, `anim.frame.ctx_insert_after`, `anim.frame.drag_fmt`, `anim.frame.drop_append_hint`, `anim.frame.zoom_out`, `anim.event.row_label`, `anim.event.chip_fmt`, `anim.event.more_fmt`, `anim.event.add_tip_fmt`, `anim.event.ctx_add`, `anim.event.ctx_edit`, `anim.event.modal_new`, `anim.event.modal_edit`, `anim.event.frame`, `anim.event.id`, `anim.event.tip_fmt`, `anim.event.err_frame_fmt`, `anim.event.unreg_fmt`, `anim.event.chip_name_fmt`, `anim.event.tip_item_fmt`, `anim.event.ctx_edit_named_fmt`, `anim.event.name_label`, `anim.event.val_enable`, `anim.event.combo_item_fmt`, `anim.event.new_event`, `anim.event.new_create`, `anim.event.err_bad_name`, `anim.event.err_no_project`, `anim.event.err_table_fmt`, `anim.event.err_write_fmt`, `anim.event.err_load_reject`, `anim.pick.title`, `anim.pick.by_count`, `anim.pick.by_size`, `anim.pick.cols`, `anim.pick.rows`, `anim.pick.cell_w`, `anim.pick.cell_h`, `anim.pick.cell_info_fmt`, `anim.pick.meta_hint`, `anim.pick.all`, `anim.pick.none`, `anim.pick.selected_fmt`, `anim.pick.mode_rect`, `anim.pick.mode_click`, `anim.pick.zoom_hint`, `anim.pick.add_fmt`, `anim.pick.replace_fmt`, `anim.pick.meta_write_failed`, `anim.copypick.title`, `anim.io.quick_assets`, `anim.io.pick_sheet_title`, `anim.io.pick_images_title`, `anim.create.title`, `anim.create.button`, `anim.create.summary_fmt`, `anim.create.no_images`, `anim.create.save_dir_fmt`, `anim.create.err_no_images`, `anim.err.exists_fmt`, `anim.err.exists_on_disk_fmt`, `anim.err.file_missing_fmt`, `anim.err.import_failed_fmt`, `anim.err.not_sprite_fmt`, `anim.err.no_importable`, `anim.err.src_clip_parse_fmt`, `anim.set.name`, `anim.set.search_hint`, `anim.set.ctx_remove`, `anim.set.ctx_delete_file`, `anim.set.row_missing`, `anim.set.row_meta_fmt`, `anim.set.collapse_new`, `anim.set.entry_missing`, `anim.set.dup_name_fmt`, `anim.set.err_empty_name_fmt`, `anim.set.err_seg_entry_missing`, `anim.set.err_src_parse_fmt`, `anim.set.err_src_no_images`, `anim.set.create_title`, `anim.set.src_count_fmt`, `anim.parse_set_failed_fmt`, `anim.parse_clip_failed_fmt`, `anim.hint_pick_or_new`, `anim.hint_open_target`

### 改文案（73 键）

| 键 | 现状 zh | 现状 en | 目标 zh | 目标 en | 依据 |
|---|---|---|---|---|---|
| `anim.loop.tooltip` | Once 播完钳末帧 / Loop 回绕 / PingPong 往返（0..n-1..0）\n档面 = 创建默认；实体 Inspector 的 LoopMode = 运行时权威 | Once clamps to the last frame / Loop wraps around / PingPong pings 0..n-1..0\nThe clip value is the creation default; the entity Inspector's LoopMode is the runtime authority | Once：播完停在末帧 / Loop：循环 / PingPong：往返 | Once: holds on the last frame / Loop: repeats / PingPong: back and forth | K4（评审重点键：去第二句机制说明） |
| `anim.status.once_clamped` | 单次（播完钳末帧） | Once (clamps to the last frame) | 单次（停在末帧） | Once (holds on the last frame) | K4（去「钳」） |
| `anim.save.tooltip` | 直写资产文件（Enter Play 后生效；不走场景 undo） | Writes the asset file directly (effective on next Enter Play; not part of scene undo) | 保存到资产文件（下次进入 Play 生效） | Save to the asset file (takes effect on next Play) | K4（去「直写」） |
| `anim.save.tooltip_set` | 直写资产文件（Enter Play 后生效；不走场景 undo）——集模式连存动画+集 | Writes the asset file directly (effective on next Enter Play; not part of scene undo) — set mode saves the clip and the set together | 保存到资产文件（下次进入 Play 生效）；同时保存所在的集 | Save to the asset file (takes effect on next Play); the owning set is saved too | K4（去「直写」） |
| `anim.play.readonly_banner` | Play 进行中：面板只读（当前局用进 Play 时刻快照，改动下一局生效） | Play in progress: this panel is read-only (the running game uses the snapshot taken at Play start; changes apply to the next run) | Play 进行中：面板只读，改动下一局生效 | Play in progress: panel is read-only; changes apply to the next run | K4（去快照说明） |
| `anim.play.drop_hint` | 拖 Assets 精灵图 = 加帧；拖 .anim = 复制其帧表 | Drag an Assets sprite here = add a frame; drag a .anim = copy its frame list | 拖入图片 = 添加帧；拖入 .anim = 复制其帧 | Drag an image here to add frames; drag a .anim to copy its frames | K4（去「帧表」） |
| `anim.frame.empty_hint` | （无帧：「+ 添加帧」四通道，或把 Assets 图/.anim 拖进上方预览） | (No frames: use the "+ Add Frame" channels, or drag an Assets image/.anim into the preview above) | （无帧：点「+ 添加帧」，或把图片 / .anim 拖到上方预览） | (No frames: click "+ Add Frame", or drag images / a .anim into the preview above) | K4（去内部术语「四通道」） |
| `anim.frame.add_from_sheet` | 从精灵表…（选图 → 分割 → 选帧） | From sprite sheet... (pick image → slice → select frames) | 从精灵表… | From sprite sheet... | K4（去括注）；原型 animation.mjs:361 |
| `anim.frame.add_from_files` | 从图片文件…（多选，整图入帧） | From image files... (multi-select; each image becomes a frame) | 从图片文件… | From image files... | K4（去括注）；原型 animation.mjs:362 |
| `anim.frame.add_from_clip` | 从动画剪辑 (.anim) 复制… | Copy from animation clip (.anim)... | 从动画剪辑复制… | Copy from animation clip... | K4（去扩展名括注）；原型 animation.mjs:363 |
| `anim.frame.ctx_delete` | 删除帧 (Del) | Delete Frame (Del) | 删除帧 | Delete Frame | 裁决点 ③：快捷键由代码走 MenuItem(label, shortcut) 右对齐，不入文案键；落点批⑤ / 批⑩（2026-11-29 追认） |
| `anim.frame.strip_header` | 帧列表（单击选中 · Ctrl/Shift+点击多选 · ←/→ 移动选择 · 拖拽重排 · 拖图入格换图/入尾加帧 · Del 删 · Ctrl+D 复制） | Frame list (click to select · Ctrl/Shift+click to multi-select · ←/→ to move the selection · drag to reorder · drop an image on a cell to swap or at the end to append · Del to delete · Ctrl+D to duplicate) | 帧列表 | Frame list | K4（快捷键长串移出）；原型 animation.mjs:204 |
| `anim.frame.zoom_in` | 放大帧缩略图（网格 Ctrl+滚轮） | Enlarge frame thumbnails (Ctrl+wheel over the grid) | 放大帧缩略图（Ctrl+滚轮） | Enlarge frame thumbnails (Ctrl+wheel) | 裁决调整：保留快捷键括注（可操作信息），去「网格」（2026-11-29 追认） |
| `anim.frame.thumb_missing` | 页未导入（缩略图缺失） | Page not imported (thumbnail missing) | 图片未导入（无缩略图） | Image not imported (no thumbnail) | K4（去内部术语「页」） |
| `anim.frame.thumb_dangling` | 帧悬空：sheet 缺失/未切片且 cell≠0/cell 越界 | Dangling frame: sheet missing / unsliced sheet with cell≠0 / cell out of range | 帧缺失：精灵表丢失、未切片或格位越界 | Frame missing: sheet lost, unsliced, or cell out of range | K4（去「悬空 / cell≠0」）；T61 |
| `anim.event.more_tip_fmt` | 还有 {0} 个打点未显示（清单截断） | {0} more marker(s) not shown (list truncated) | 还有 {0} 个事件未显示 | {0} more events not shown | K4（去「打点 / 清单截断」） |
| `anim.event.add` | ＋ 打点 | ＋ Add | ＋ 添加事件 | ＋ Add Event | K4（去「打点」）；原型 animation.mjs:199 仍作「打点」（⓪b 阶段 2 修正） |
| `anim.event.hint` | id 取 0–65535；C# 侧 Subscribe(GameEvent.AnimFrame) 按 (clipId, id) 分发 | id 0–65535; C# Subscribe(GameEvent.AnimFrame) dispatches by (clipId, id) | id 范围 0–65535 | id range: 0–65535 | K4（去 API 用法长句） |
| `anim.event.err_id_range` | × 事件 id 超上限（运行时为 16 位——最大 65535） | × Event id over limit (runtime is 16-bit — max 65535) | × 事件 id 超出范围（最大 65535） | × Event id out of range (max 65535) | K4（去「运行时为 16 位」） |
| `anim.event.err_dup` | × 该帧已有同 id 事件（运行时会双发） | × Same-id event already exists on this frame (runtime would fire twice) | × 该帧已存在同 id 事件 | × An event with this id already exists on this frame | K4（去机制括注） |
| `anim.event.val` | 数值载荷 | Payload value | 数值 | Value | K4（去「载荷」） |
| `anim.event.unreg_keep_hint` | 当前 id 未注册（旧档裸 id 可原样保存；建议改选注册事件） | Current id is not registered (legacy raw id can be saved as-is; picking a registered event is recommended) | 该 id 未注册；建议改选已注册的事件 | This id is not registered; pick a registered event instead | K4（去「旧档裸 id」） |
| `anim.event.hint_named` | 事件名经注册表 Assets/Tables/anim-events.tab 解析（id 自动分配、永不复用）；C# 侧 Anim.OnFrame(实体, 名字, 回调) 同名订阅 | Event names resolve via Assets/Tables/anim-events.tab (ids auto-assigned, never reused); C# subscribes with Anim.OnFrame(entity, name, callback) | 事件在 Assets/Tables/anim-events.tab 中注册（id 自动分配） | Events are registered in Assets/Tables/anim-events.tab (ids are assigned automatically) | K4（去 API 订阅长句） |
| `anim.event.err_dup_name` | × 该名字已注册（id 分配后永不复用——请选用既有事件） | × Name already registered (ids are never reused — pick the existing event) | × 该名字已注册，请选用已有事件 | × This name is already registered; pick the existing event | K4（去机制括注） |
| `anim.pick.img_unavailable` | 图片不可用（页未导入——Assets 重扫后重试） | Image unavailable (page not imported — rescan Assets and retry) | 图片不可用（未导入——在资源面板重扫后重试） | Image unavailable (not imported — rescan Assets and retry) | K4（去「页」） |
| `anim.pick.mode_tooltip` | 框选 = 拖矩形按行优先入帧\n点选 = 逐格点选，按点击顺序入帧（Godot As Selected） | Rect select = drag a rectangle; frames are added row-major\nClick select = click cells one by one; frames are added in click order (Godot "As Selected") | 框选：拖出矩形，按行优先加入帧\n点选：逐格点选，按点击顺序加入帧 | Rect select: drag a rectangle; frames are added row-major\nClick select: click cells; frames are added in click order | K4（去他引擎注记「Godot As Selected」） |
| `anim.copypick.hint` | 选中一条剪辑，其帧表整段追加到当前动画末尾 | Pick a clip; its whole frame list is appended to the end of the current animation | 所选剪辑的帧将追加到当前动画末尾 | The selected clip's frames are appended to the end of the current animation | K4（一句说明） |
| `anim.err.load_failed_fmt` | 读档失败：{0} | Failed to load: {0} | 加载失败：{0} | Failed to load: {0} | K4（去「读档」） |
| `anim.err.save_bad_fmt` | × 坏档不可保存：{0} | × Corrupt data cannot be saved: {0} | × 文件已损坏，无法保存：{0} | × File is corrupt; cannot save: {0} | K4（去「坏档」） |
| `anim.err.save_no_frames` | × 无帧：至少加一帧再保存（空帧 clip 进 Play 会被跳过） | × No frames: add at least one frame before saving (empty clips are skipped in Play) | × 没有帧：至少添加一帧后再保存 | × No frames: add at least one frame before saving | K4（去机制括注） |
| `anim.err.frame_dangling_fmt` | × 帧 {0} 悬空（sheet 缺失/未切片且 cell≠0/cell 越界） | × Frame {0} is dangling (sheet missing / unsliced sheet with cell≠0 / cell out of range) | × 帧 {0} 缺失（精灵表丢失、未切片或格位越界） | × Frame {0} is missing (sheet lost, unsliced, or cell out of range) | K4（去「悬空 / cell≠0」）；T61 |
| `anim.err.serialize_empty_fmt` | × 写盘失败（序列化产物为空）：{0} | × Write failed (empty serialization output): {0} | × 保存失败（文件内容为空）：{0} | × Save failed (empty output): {0} | K4（去「序列化产物」） |
| `anim.err.roundtrip_clip` | × 保存中止：序列化 roundtrip 校验失败（名字含非法字符？） | × Save aborted: serialization roundtrip check failed (illegal characters in the name?) | × 无法保存：名字含非法字符或过长 | × Cannot save: the name has invalid characters or is too long | K4（去「序列化 roundtrip 校验」） |
| `anim.err.roundtrip_set` | × 保存中止：序列化 roundtrip 校验失败（段名含非法字符/过长？） | × Save aborted: serialization roundtrip check failed (segment name illegal/too long?) | × 无法保存：段名含非法字符或过长 | × Cannot save: the segment name has invalid characters or is too long | K4（去「序列化 roundtrip 校验」） |
| `anim.err.write_failed_fmt` | × 写盘失败（磁盘满/权限？）：{0} | × Write failed (disk full/permissions?): {0} | × 保存失败（磁盘已满或无权限？）：{0} | × Save failed (disk full or no permission?): {0} | K4（「写盘」→「保存」） |
| `anim.err.saved_hint` | √ 已保存——Enter Play 后生效（进行中的局用旧快照） | √ Saved — effective on next Enter Play (the running game keeps the old snapshot) | √ 已保存，下次进入 Play 生效 | √ Saved; takes effect on next Play | K4（去快照说明） |
| `anim.err.saved_dropped_fmt` | √ 已保存（顺带移除 {0} 个越界帧事件）——Enter Play 后生效（进行中的局用旧快照） | √ Saved ({0} out-of-range frame event(s) removed along the way) — effective on next Enter Play (the running game keeps the old snapshot) | √ 已保存，并移除 {0} 个越界的帧事件 | √ Saved; {0} out-of-range frame event(s) removed | K4（去快照说明） |
| `anim.err.events_dropped_fmt` | 已移除 {0} 个越界帧事件（帧表变更所致） | Removed {0} out-of-range frame event(s) (frame table changed) | 已移除 {0} 个越界的帧事件 | Removed {0} out-of-range frame event(s) | K4（去「帧表变更所致」） |
| `anim.err.name_invalid_fmt` | 名字非法：{0} | Invalid name: {0} | 名字无效：{0} | Invalid name: {0} | K4（「非法」→「无效」） |
| `anim.err.write_plain_fmt` | 写盘失败：{0} | Write failed: {0} | 保存失败：{0} | Save failed: {0} | K4（「写盘」→「保存」） |
| `anim.err.write_short` | 写盘失败 | write failed | 保存失败 | Save failed | K4（「写盘」→「保存」） |
| `anim.err.clip_entry_dangling` | × 动画剪辑条目悬空 | × Animation clip entry is dangling | × 动画剪辑缺失 | × Animation clip is missing | K4（去「悬空」）；T61 |
| `anim.set.new_anim_tooltip` | 新建动画（输入名字如 idle → Enter；输入保持开，可连续建）\n建后帧在右侧添加（+ 添加帧 / 拖图） | New animation (type a name like idle → Enter; the input stays open so you can create several in a row)\nAdd frames on the right afterwards (+ Add Frame / drag images) | 新建动画：输入名字后按 Enter\n帧在右侧添加 | New animation: type a name and press Enter\nAdd frames on the right | K4（去操作细节长句） |
| `anim.set.rename_tooltip` | 重命名（改名动画文件；GUID 随 .meta 不断） | Rename (renames the animation file; the GUID follows its .meta) | 重命名 | Rename | K4（去机制说明「GUID 随 .meta」） |
| `anim.set.duplicate_tooltip` | 复制动画（读源 .anim → 新文件入集） | Duplicate animation (reads the source .anim → new file added to the set) | 复制动画 | Duplicate animation | K4（去机制说明） |
| `anim.set.remove_tooltip` | 从集移除（保留动画文件）——删除文件走右键菜单 | Remove from set (the animation file is kept) — file deletion is in the context menu | 从集移除（保留动画文件） | Remove from set (keeps the animation file) | K4（去「删除文件走右键菜单」） |
| `anim.set.ctx_rename` | 重命名（改名动画文件） | Rename (renames the animation file) | 重命名 | Rename | K4（去括注）；原型 animation.mjs:354 |
| `anim.set.row_dangling_suffix` | （悬空） |  (dangling) | （缺失） | (missing) | T61（「悬空」→「缺失」） |
| `anim.set.row_corrupt` | 坏档（右区看详情） | Corrupt (see the right pane) | 文件损坏 | Corrupt file | K4（去「坏档 / 右区」） |
| `anim.set.row_no_frames` | 0 帧（右区加帧） | 0 frames (add them on the right) | 0 帧 | 0 frames | K4（去「右区」） |
| `anim.set.empty` | （空集：＋ 新建动画起步） | (Empty set: start with the ＋ new-animation button) | （空集） | (empty set) | K4（去操作括注） |
| `anim.set.play_ro_create` | Play 中不可新建动画（沙盒只读）——退出 Play 后再试 | Cannot create animations during Play (the sandbox is read-only) — exit Play and retry | Play 中不可新建动画 | Cannot create animations during Play | K4（去「沙盒只读」） |
| `anim.set.play_ro_rename` | Play 中不可改名（沙盒只读）——退出 Play 后再试 | Cannot rename during Play (the sandbox is read-only) — exit Play and retry | Play 中不可重命名 | Cannot rename during Play | K4（去「沙盒只读」） |
| `anim.set.play_ro_duplicate` | Play 中不可复制动画（沙盒只读）——退出 Play 后再试 | Cannot duplicate animations during Play (the sandbox is read-only) — exit Play and retry | Play 中不可复制动画 | Cannot duplicate animations during Play | K4（去「沙盒只读」） |
| `anim.set.adopted_fmt` | 同名动画文件仍在盘上（从集移除不删文件），已重新入集：{0} | Same-name animation file is still on disk (remove-from-set keeps the file) — re-linked into the set: {0} | 同名动画文件仍在磁盘上，已重新加入集：{0} | A file with this name still exists on disk; re-added to the set: {0} | K4（去「入集」机制说明） |
| `anim.set.err_dup_name_fmt` | × 重名动画「{0}」（按名解析会歧义） | × Duplicate animation name "{0}" (name-based lookup would be ambiguous) | × 动画重名「{0}」 | × Duplicate animation name "{0}" | K4（去机制括注） |
| `anim.set.err_dangling_fmt` | × 动画「{0}」引用悬空（clip 缺失/非 clip） | × Animation "{0}" has a dangling reference (clip missing / not a clip) | × 动画「{0}」引用缺失（clip 缺失或不是 clip） | × Animation "{0}" has a missing reference (clip missing / not a clip) | T61（「悬空」→「缺失」） |
| `anim.set.err_set_name_fmt` | 集名非法：{0} | Invalid set name: {0} | 集名无效：{0} | Invalid set name: {0} | K4（「非法」→「无效」） |
| `anim.set.err_saved` | √ 集已保存——Enter Play 后生效（按名播放走 Play 时刻快照） | √ Set saved — effective on next Enter Play (play-by-name uses the snapshot taken at Play start) | √ 集已保存，下次进入 Play 生效 | √ Set saved; takes effect on next Play | K4（去快照说明） |
| `anim.set.err_rescan_missing_fmt` | 创建成功但重扫未收录（内部不一致，请报障）：{0} | Created, but the rescan did not pick it up (internal inconsistency — please report): {0} | 已创建，但重扫后未出现在资源面板：{0} | Created, but not found after rescan: {0} | K4（去流程用语「内部不一致，请报障」） |
| `anim.set.err_created_save_fmt` | × 已建动画文件但入集保存失败（{0}）——修因后重试（文件在资产浏览器可见） | × The animation file was created but saving the set failed ({0}) — fix the cause and retry (the file is visible in the Asset Browser) | × 动画文件已创建，但保存集失败（{0}） | × The animation file was created, but saving the set failed ({0}) | K4（去「修因后重试」） |
| `anim.set.err_copied_save_fmt` | × 已写副本文件但入集保存失败（{0}）——修因后重试 | × The copy file was written but saving the set failed ({0}) — fix the cause and retry | × 副本已写入，但保存集失败（{0}） | × The copy was written, but saving the set failed ({0}) | K4（去「修因后重试」） |
| `anim.set.err_remove_rollback_fmt` | × 集保存失败，已还原本次移除（{0}）——修因后重试 | × Saving the set failed; the removal was rolled back ({0}) — fix the cause and retry | × 保存集失败，已撤销本次移除（{0}） | × Saving the set failed; the removal was undone ({0}) | K4（去「修因后重试」） |
| `anim.set.err_delete_kept_fmt` | × 集保存失败，动画文件未删（{0}）——修因后重试 | × Saving the set failed; the animation file was not deleted ({0}) — fix the cause and retry | × 保存集失败，动画文件未删除（{0}） | × Saving the set failed; the animation file was not deleted ({0}) | K4（去「修因后重试」） |
| `anim.set.err_rename_rollback_fmt` | × 集保存失败，文件名已还原（{0}）——修因后再提交 | × Saving the set failed; the file name was restored ({0}) — fix the cause and submit again | × 保存集失败，文件名已还原（{0}） | × Saving the set failed; the file name was restored ({0}) | K4（去「修因后再提交」） |
| `anim.set.err_rename_diverged_fmt` | × 集保存失败且文件名回滚也失败（{0}）——盘上文件名与集段名已分叉，请手动对齐后重试 | × Saving the set failed and rolling the file name back failed too ({0}) — the on-disk file name and the set entry diverged; align them manually and retry | × 保存集失败，文件名未能还原（{0}）；请手动改回后重试 | × Saving the set failed and the file name could not be restored ({0}); rename it back manually and retry | K4（去「回滚 / 分叉」） |
| `anim.set.err_rename_failed` | 重命名失败（目标已存在/IO） | Rename failed (target already exists / IO error) | 重命名失败（目标已存在或 IO 错误） | Rename failed (target already exists / IO error) | K4（「/IO」补全） |
| `anim.set.err_src_dangling` | 源段条目悬空，不可复制 | The source segment is dangling; cannot duplicate | 源段缺失，无法复制 | The source segment is missing; cannot duplicate | T61（「悬空」→「缺失」） |
| `anim.set.dest_fmt` | 落点：{0}/ | Destination: {0}/ | 目标：{0}/ | Destination: {0}/ | 裁决调整：「落点」→「目标」（对齐 en Destination；2026-11-29 追认） |
| `anim.set.first_seg_check` | 并从源目录图片建首段 | Also build the first segment from the source folder's images | 同时用源目录的图片创建首个动画 | Also build the first segment from the source folder's images | K4（「首段」） |
| `anim.fix_json_hint` | 外部修复 JSON 后点 Assets「重扫」或重选目标 | Fix the JSON externally, then use Assets "Rescan" or reselect the target | 在外部修复文件后，点击资源面板的「重扫」或重新选择目标 | After fixing the file externally, click "Rescan" in the Assets panel or reselect the target | K4（去「Assets / JSON」）；原型 ondemand.mjs L.ac.brokenHint 仍作原句 |
| `anim.save_all_missing` | × 动画文件已丢失（重扫无效）：左列该动画会标「悬空」——右键「从集移除」后重新建（新文件落集子文件夹，不再跨集相撞） | × Animation file lost (rescan won't recover it): it shows "dangling" in the left list — right-click "Remove from set", then create it again (the new file goes into the set's own subfolder and no longer clashes across sets) | × 动画文件已丢失：在左列右键「从集移除」后重新创建 | × Animation file lost: right-click "Remove from set" in the left list, then create it again | K4（评审重点键：去「悬空」与落盘路径说明）；T61 |
| `anim.save_all_saved` | √ 段+集已保存——Enter Play 后生效（进行中的局用旧快照） | √ Segment + set saved — effective on next Enter Play (the running game keeps the old snapshot) | √ 已保存，下次进入 Play 生效 | √ Saved; takes effect on next Play | K4（去快照说明） |

### 删除（1 键）

| 键 | 现状 zh | 现状 en | 依据 |
|---|---|---|---|
| `anim.set.footnote` | 动画 = 一段一 .clip；运行时按所在集解析名称 | One animation = one .clip; at runtime names resolve within the owning set | 裁决：整条为机制说明，归用户手册动画章（2026-11-29 追认） |

### 新增（9 键）

| 拟用键名 | 目标 zh | 目标 en | 用途（原型元素） | 依据 |
|---|---|---|---|---|
| `anim.set.header` | 动画集 | Animation Set | 左列顶部小标题 | 原型 animation.mjs:92 |
| `anim.set.count_fmt` | {0} 段 | {0} clips | 左列动画计数（紧凑态「{0} 段 · 滚动查看更多」可由本键加后缀拼出） | 原型 animation.mjs:98,111 |
| `anim.frame.count_fmt` | {0} 帧 | {0} frames | 帧列表头右端计数 | 原型 animation.mjs:206 |
| `anim.frame.strip_shortcuts` | 拖拽重排 · Del 删 · Ctrl+D 复制 | Drag to reorder · Del to delete · Ctrl+D to duplicate | 帧列表头快捷键短提示（可砍） | 原型 animation.mjs:205；D-⑬ |
| `anim.frame.append_cell` | 追加 | Append | 胶片带尾部虚线拖放格 | 原型 animation.mjs:235 |
| `anim.big_window` | 大窗 | Floating | 动画面板大窗 / 停靠切换 | 原型 animation.mjs:286,370；D-⑩ |
| `anim.dock` | 停靠 | Docked | 同上（停靠态） | 原型 animation.mjs:373；D-⑩ |
| `anim.empty_title` | 打开动画 | Open Animation | 未打开动画时空态标题 | 原型 animation.mjs:314 |
| `anim.play.shortcut_hint` | Space 播放/暂停 · 拖入图片 = 加帧 | Space to play/pause · drop images to add frames | 预览区下方提示行 | 原型 animation.mjs:180 |

### 观察项

- `anim.hint_open_target` 等句中的「Assets」指资源面板；裁决点 ⑦（2026-11-29 追认）：目标列 zh 指面板时用「资源面板」、en 保持 Assets panel；该键为保留现状（无目标列），不动。
- 「段 / 集」是 Lemon 动画集资产模型的自有术语（一段 = 一个 .clip，若干段组成一个 .ani），Unity 无对应数据结构，全部保留。
- `anim.frame.add_empty`「空帧（插到选中后）」、`anim.set.ctx_remove`「从集移除（保留动画文件）」的括注是必要限定，保留。
- 「帧事件」是 Lemon 自有概念（在某一帧上触发脚本回调）；Unity 的 Animation Event 中文写法未查到原文，不改称。
