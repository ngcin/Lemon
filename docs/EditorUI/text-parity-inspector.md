# 文案对照 · inspector 与 hierarchy（检查器 · 层级）

> 口径、总计、裁决点与观察项汇总见 [text-parity.md](./text-parity.md)；术语依据见 [unity-terms.md](./unity-terms.md)。单元格约定：`\|` = 竖线，`\n` = 换行，首尾比常规多一个空格 = 文案自带空格。依据里的 K4 拿不准标记已于 2026-11-29 全部裁决归位（见主文件「裁决记录」），不再新增。

> 两个面板的键各在自己的 `## 模块` 段里：[inspector](#inspector) 78 键、[hierarchy](#hierarchy) 43 键。

## inspector

> 78 键：实体头 / Prefab 条 / 脚本段 / 添加组件 / 动画参数 / 图层页。组件标题与字段标签在 [text-parity-display.md](./text-parity-display.md)。

### 保留（59 键）

`insp.internal`, `insp.none`, `insp.sprite_builtin_fmt`, `insp.clear_ref`, `insp.clip_dangling_fmt`, `insp.open_in_anim`, `insp.null_ref`, `insp.select_entity`, `insp.reset_field_tip_fmt`, `insp.no_selection`, `insp.prefab_instance_fmt`, `insp.prefab_source_missing`, `insp.prefab_apply`, `insp.prefab_revert`, `insp.script`, `insp.script_none`, `insp.script_attached`, `insp.script_no_asset`, `insp.script_resolved`, `insp.add_script`, `insp.add_script_tooltip_fmt`, `insp.script_field_default`, `insp.script_asset_none`, `insp.new_script`, `insp.new_script_name_label`, `insp.new_script_loc_label`, `insp.new_script_preview_label`, `insp.new_script_pick_dir`, `insp.new_script_bad_path`, `insp.new_script_create`, `insp.new_script_cancel`, `insp.new_script_bad_name`, `insp.new_script_keyword_name`, `insp.new_script_exists`, `insp.add_component`, `insp.collapse_all`, `insp.expand_all`, `insp.prefab_info_fmt`, `insp.prefab_none`, `insp.prefab_dangling_fmt`, `insp.animparams.badctrl_fmt`, `insp.animparams.fire`, `insp.layer_side_above`, `insp.layer_side_below`, `insp.layer_section`, `insp.layer_position`, `insp.layer_order`, `insp.layer_move_up`, `insp.layer_move_down`, `insp.layer_collision`, `insp.layer_enabled`, `insp.layer_locked`, `insp.layer_locked_note`, `insp.layer_stats_fmt`, `insp.layer_clear`, `insp.layer_delete`, `insp.layer_clear_title`, `insp.layer_clear_body`, `insp.layer_clear_btn`

### 改文案（19 键）

| 键 | 现状 zh | 现状 en | 目标 zh | 目标 en | 依据 |
|---|---|---|---|---|---|
| `insp.clip_none` | (无 clip · M2 纯计时) | (no clip · M2 pure timing) | (无 · 仅计时) | (none · timer only) | K4（评审重点键：去里程碑号 M2） |
| `insp.guid_dangling_fmt` | 悬空 {0} | dangling {0} | 缺失 {0} | missing {0} | T61（「悬空」→「缺失」） |
| `insp.clipset_none` | (无集 · 按名回退当前段所属集) | (no set · falls back to the clip's own set by name) | (无) | (none) | K4（去回退机制括注；无值显示统一为「(无)」，同 insp.none） |
| `insp.controller_none` | (无状态机 · 仅集绑定) | (no state machine · set binding only) | (无) | (none) | K4（去「仅集绑定」括注） |
| `insp.rml_none` | (未挂 .rml · 进 Play 不装载) | (no .rml · not loaded on Play) | (无) | (none) | K4（去「进 Play 不装载」括注） |
| `insp.audio_none` | (无片 · 静默) | (no clip · silent) | (无) | (none) | K4（去黑话「无片」） |
| `insp.play_banner` | ▶ Play 模式：改动随 Stop 丢弃（ADR-011） | ▶ Play mode: edits are discarded on Stop (ADR-011) | ▶ Play 模式：改动随 Stop 丢弃 | ▶ Play mode: changes are discarded on Stop | K4（评审重点键：去 ADR-011）；T35；原型 panels.mjs:194 作「Play 中 · 改动随 Stop 丢弃」 |
| `insp.prefab_break` | 断开 | Break | Unpack | Unpack | T19（Unity zh 手册菜单项保留英文 Unpack）；裁决点 ②（2026-11-29 追认） |
| `insp.script_tooltip` | 脚本类型（C# Behaviours 注册表；热重载 M4.5）\n资产 guid {0}\ntypeId {1}  {2} | Script type (C# Behaviours registry; hot reload M4.5)\nasset guid {0}\ntypeId {1}  {2} | 脚本类型\n资产 guid {0}\ntypeId {1}  {2} | Script type\nasset guid {0}\ntypeId {1}  {2} | K4（评审重点键：去「C# Behaviours 注册表；热重载 M4.5」） |
| `insp.script_unresolved` | 未解析（Play 时按名装配） | unresolved (assembled by name on Play) | 未解析 | unresolved | K4（去「Play 时按名装配」） |
| `insp.no_script_host` | （无脚本宿主：--script <dll> 或项目 Assets/Scripts/） | (no script host: --script <dll> or a project Assets/Scripts/) | （未加载脚本） | (no scripts loaded) | K4（去「脚本宿主：--script <dll>」） |
| `insp.script_field_default_tip` | 未覆盖：使用脚本里字段的初始值（编辑即写入场景） | Not overridden: the field's initializer value applies (edit to write it into the scene) | 使用脚本中的初始值 | Uses the field's initial value from the script | K4（去「编辑即写入场景」） |
| `insp.new_script_prompt` | 输入脚本类名与存储位置（Assets/Scripts/ 内子目录可组织 UI、role 等） | Enter class name and location (subfolders inside Assets/Scripts/ such as UI, role) | 输入类名和位置 | Enter the class name and location | K4（去子目录举例长句） |
| `insp.reset_component` | 重置组件（恢复默认值） | Reset Component (restore defaults) | 重置组件 | Reset Component | K4（去括注）；T33；原型 panels.mjs:350 |
| `insp.animparams.noctrl` | 未绑定状态机——参数名/类型由「动画图」所绑 .controller 定义 | No controller bound — param names/kinds come from the .controller bound in AnimGraph | 未绑定状态机 | No controller bound | K4（去「参数名/类型由…定义」机制说明） |
| `insp.animparams.edit_hint` | 编辑态只读：进 Play 从控制器默认值播种，Play 中在此实时调（trigger = 激发按钮） | Read-only in edit mode: seeded from controller defaults on Play; tune live here during Play (trigger = Fire button) | 编辑态只读；Play 中可修改 | Read-only in edit mode; editable during Play | K4（去「播种」「实时调」） |
| `insp.ysort_tip` | 按 Y 排序：每帧用世界 Y 作图层顺序，屏幕靠下的画在前面；手填的图层顺序不再生效 | Y Sort: order in layer follows world Y every frame — lower on screen draws in front; the manual order no longer applies | 屏幕靠下的精灵绘制在前（图层顺序不再生效） | Sprites lower on screen draw in front (layer order no longer applies) | 裁决调整：保留一句规则，补「图层顺序不再生效」；去「每帧用世界 Y 作图层顺序」（2026-11-29 追认） |
| `insp.layer_info_fmt` | 图层 {0} / {1} · 自上而下第 {2} 层 · order {3} · {4} | Layer {0} / {1} · #{2} from top · order {3} · {4} | 图层 {0} / {1} · 自上而下第 {2} 层 · 顺序 {3} · {4} | Layer {0} / {1} · #{2} from top · order {3} · {4} | K4（去内部字段名 order） |
| `insp.layer_ysort_fmt` | {0} 个精灵按 Y 排序（order = 世界 Y） | {0} sprites sort by Y (order = world Y) | {0} 个精灵按 Y 排序 | {0} sprites sort by Y | K4（去「order = 世界 Y」） |

### 删除（0 键）

| 键 | 现状 zh | 现状 en | 依据 |
|---|---|---|---|
| （无） | | | |

### 新增（13 键）

| 拟用键名 | 目标 zh | 目标 en | 用途（原型元素） | 依据 |
|---|---|---|---|---|
| `insp.multi_sel_fmt` | {0} 个实体 | {0} entities | 检查器多选头标题 | 原型 panels.mjs:278 |
| `insp.multi_primary_fmt` | 编辑主选中：{0} | Editing primary: {0} | 多选头第二行 | 原型 panels.mjs:279 |
| `insp.script_slot_fmt` | 槽 {0} | Slot {0} | 脚本段槽位标签 | 原型 panels.mjs:255 |
| `insp.script_dup_type` | 同类型已添加 | Type already added | 脚本槽同类型重复提示 | 原型 panels.mjs:260；裁决点 ⑤：「挂」→「添加」（2026-11-29 追认） |
| `insp.script_slots_hint_fmt` | {0} 槽 · 同类型唯一 | {0} slots · one per type | 脚本段「添加脚本」行尾提示 | 原型 panels.mjs:266 |
| `insp.empty_title` | 未选中实体 | No Entity Selected | 检查器空态标题 | 原型 panels.mjs:313 |
| `insp.empty_hint` | 在层级或场景视图中点选 | Click one in the Hierarchy or Scene view | 检查器空态提示 | 原型 panels.mjs:313 |
| `insp.empty_shortcuts` | Shift 点选多选 · Ctrl 点选加减 | Shift-click to multi-select · Ctrl-click to toggle | 检查器空态第二行 | 原型 panels.mjs:314 |
| `insp.comp_menu_hint` | 右键组件头 = 重置 / 全部折叠 / 全部展开 | Right-click a component header: Reset / Collapse All / Expand All | 组件区尾部提示行 | 原型 panels.mjs:346 |
| `insp.add_component_search_hint` | 搜索组件… | Search components... | 「添加组件」搜索框占位 | 原型 panels.mjs:356 |
| `insp.add_component_hint` | 双击添加 · Esc 关闭 | Double-click to add · Esc to close | 「添加组件」弹层脚注 | 原型 panels.mjs:371 |
| `insp.prefab_revert_disabled` | Revert 不可用 | Revert unavailable | Prefab 条源资产缺失时的替代文字 | 原型 panels.mjs:305 |
| `insp.prefab_missing_suffix` | （缺失） | (missing) | Prefab 条源资产名后缀（拼接时 en 侧补空格） | 原型 panels.mjs:297 |

### 观察项

- Prefab 三动作：zh「应用 / 还原」与 Unity 中文手册正文一致（T17 / T18），不动；第三动作 en 现状「Break」非 Unity 用词，原型 panels.mjs:303 也写作「Break」，应随本表改「Unpack」。
- 原型 panels.mjs 右端的「Play World」字样（检查器横幅 :195、场景胶囊 :428、性能面板徽标 :694）是编辑器内部术语（编辑世界 / 运行世界的区分），本表不登记为新增键；裁决点 ⑥（2026-11-29 追认）：原型侧全删，⓪b 阶段 2 执行。
- 原型里的 Collider2D / Rigidbody2D / ParticleEmitter2D 是引擎不存在的虚构组件（批⓪ 方案 §10 P0-1），不登记。
- 「挂 / 已挂」是检查器脚本段的既有口语动词；裁决点 ⑤（2026-11-29 追认）目标统一「添加」——「附加」在术语表无落地出处（见 unity-terms T62）；现状列不动。
- 原型「未选中实体 / 在层级或场景视图中点选」为两行空态；现状单键 insp.no_selection 文案无误，两者并存，由批⑨ 择一。

## hierarchy

> 43 键：创建 / 右键菜单 / 分组头 / 图层行菜单 / 新建与删除图层模态。

### 保留（31 键）

> hier.layer_hide / layer_show / layer_lock / layer_unlock：均为图标 tooltip（HierarchyPanel.cpp:954/967、TilePalettePanel.cpp:682/696），括注是行为限定（隐藏持久化、锁定仅本会话——隐藏存盘、锁定不存盘），不是解释性长句，保留（2026-11-29 追认）。

`hier.search_hint`, `hier.create`, `hier.ui_pick_title`, `hier.ui_pick_body`, `hier.ui_pick_empty`, `hier.ctx_create_empty`, `hier.ctx_create_sprite`, `hier.ctx_create_ui_doc`, `hier.group_unassigned`, `hier.scene_header`, `hier.ddol_badge`, `hier.tilemap_group_fmt`, `hier.entities_sep`, `hier.layer_active`, `hier.layer_new`, `hier.layer_show_all`, `hier.layer_unlock_all`, `hier.layer_hide`, `hier.layer_show`, `hier.layer_lock`, `hier.layer_unlock`, `hier.layer_move_above`, `hier.layer_move_below`, `hier.layer_create_title`, `hier.layer_create_name`, `hier.layer_create_tileset`, `hier.layer_create_btn`, `hier.layer_create_failed`, `hier.layer_delete_title`, `hier.layer_delete_body`, `hier.layer_delete_btn`

### 改文案（12 键）

| 键 | 现状 zh | 现状 en | 目标 zh | 目标 en | 依据 |
|---|---|---|---|---|---|
| `hier.create_empty` | 空实体 (Empty) | Empty Entity | 空实体 | Empty Entity | K4（去冗余英文括注；与右键「创建空实体」同义）；T21 |
| `hier.create_sprite` | 精灵 (Sprite) | Sprite Entity | 精灵 | Sprite Entity | K4（去冗余英文括注） |
| `hier.create_ui_doc` | UI 文档 (UI Document) | UI Document | UI 文档 | UI Document | K4（去冗余英文括注）；T60 |
| `hier.rename_f2` | 重命名 (F2) | Rename (F2) | 重命名 | Rename | 裁决点 ③：快捷键由代码走 MenuItem(label, shortcut) 右对齐，不入文案键；落点批⑤ / 批⑩（2026-11-29 追认） |
| `hier.duplicate_ctrl_d` | 复制 (Ctrl+D) | Duplicate (Ctrl+D) | 复制 | Duplicate | 裁决点 ③：快捷键由代码走 MenuItem(label, shortcut) 右对齐，不入文案键；落点批⑤ / 批⑩（2026-11-29 追认） |
| `hier.delete_del` | 删除 (Del) | Delete (Del) | 删除 | Delete | 裁决点 ③：快捷键由代码走 MenuItem(label, shortcut) 右对齐，不入文案键；落点批⑤ / 批⑩（2026-11-29 追认） |
| `hier.detach` | 脱离父级 (Detach) | Detach From Parent | 脱离父级 | Detach From Parent | K4（去括注）；T26（Unity zh / en 均未查到此菜单项）；裁决点 ③（2026-11-29 追认） |
| `hier.make_prefab` | Prefab 化（导出 + 回链） | Make Prefab (export + link back) | 创建 Prefab | Create Prefab | K4（评审重点键：去「化（导出 + 回链）」）；T16；原型 panels.mjs:179 |
| `hier.group_ddol` | DontDestroyOnLoad（跨场幸存） | DontDestroyOnLoad (persists) | DontDestroyOnLoad（跨场景保留） | DontDestroyOnLoad (persists across scenes) | K4（去黑话「幸存」）；原型 panels.mjs:101 作「跨场常驻 · DDOL」 |
| `hier.layer_rename_f2` | 重命名 (F2) | Rename (F2) | 重命名 | Rename | 裁决点 ③：快捷键由代码走 MenuItem(label, shortcut) 右对齐，不入文案键；落点批⑤ / 批⑩（2026-11-29 追认） |
| `hier.layer_duplicate_ctrl_d` | 复制 (Ctrl+D) | Duplicate (Ctrl+D) | 复制 | Duplicate | 裁决点 ③：快捷键由代码走 MenuItem(label, shortcut) 右对齐，不入文案键；落点批⑤ / 批⑩（2026-11-29 追认） |
| `hier.layer_delete_del` | 删除 (Del) | Delete (Del) | 删除 | Delete | 裁决点 ③：快捷键由代码走 MenuItem(label, shortcut) 右对齐，不入文案键；落点批⑤ / 批⑩（2026-11-29 追认） |

### 删除（0 键）

| 键 | 现状 zh | 现状 en | 依据 |
|---|---|---|---|
| （无） | | | |

### 新增（10 键）

| 拟用键名 | 目标 zh | 目标 en | 用途（原型元素） | 依据 |
|---|---|---|---|---|
| `hier.search_result_fmt` | {0} 个匹配 | {0} matches | 搜索结果计数行（「含子级 N 层」为可选后缀） | 原型 panels.mjs:90；build-prototypes.mjs:211；D4 |
| `hier.search_clear_hint` | Esc 清除 | Esc to clear | 搜索态右端提示 | 原型 panels.mjs:91 |
| `hier.empty_title` | 场景为空 | Scene is Empty | 空场景空态标题 | 原型 panels.mjs:95 |
| `hier.empty_hint` | 创建第一个实体，或把 Prefab 拖进场景 | Create the first entity, or drag a Prefab into the scene | 空场景空态提示 | 原型 panels.mjs:95 |
| `hier.empty_action` | 创建实体 | Create Entity | 空场景空态按钮 | 原型 panels.mjs:95 |
| `hier.empty_hint2` | 也可以从资源面板拖入 Prefab | You can also drag a Prefab in from the Assets panel | 空场景空态第二行 | 原型 panels.mjs:96 |
| `hier.shortcut_hints` | F2 重命名 · Del 删除 · Ctrl+D 复制 | F2 rename · Del delete · Ctrl+D duplicate | 面板底部快捷键提示行（可砍） | 原型 panels.mjs:78；D4 / D-⑬ |
| `hier.rename_hint` | 名称不能为空；回车确认 · Esc 取消 | Name cannot be empty · Enter to confirm · Esc to cancel | 就地重命名时底部提示 | 原型 panels.mjs:185 |
| `hier.cross_scene_badge` | 跨场 | Cross-scene | Play 态跨场常驻组徽标 | 原型 panels.mjs:101 |
| `hier.scene_loaded_suffix` | 已装载 | loaded | Play 态已装载场景组头 | 原型 panels.mjs:109 |

### 观察项

- 原型搜索框占位作「搜索层级…」（panels.mjs:84），现状「搜索实体名…」；占位符说明搜的是什么，保留现状。
- 右键菜单的「标签 + 右侧快捷键」形态（原型 panels.mjs:173-182）要求把 `hier.rename_f2`「重命名 (F2)」这类串里的快捷键拆到提示列；涉及 hier.* 6 键与 `anim.frame.ctx_delete`——裁决点 ③（2026-11-29 追认）：快捷键由代码走 MenuItem(label, shortcut) 右对齐，文案键只留标签。
- Play 态「未分组」合成组（批⓪ 方案 ⓪b 补漏画）复用 `hier.group_unassigned`「未分组」，不新增键。
- `hier.layer_create_tileset`「tileset」与 `tilemap.*` 的中英混用一并留给 M14（T59）。
