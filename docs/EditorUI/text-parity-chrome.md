# 文案对照 · chrome（菜单 · 工具栏 · 状态栏 · 模态 · 向导）

> 口径、总计、裁决点与观察项汇总见 [text-parity.md](./text-parity.md)；术语依据见 [unity-terms.md](./unity-terms.md)。单元格约定：`\|` = 竖线，`\n` = 换行，首尾比常规多一个空格 = 文案自带空格。依据里的 K4 拿不准标记已于 2026-11-29 全部裁决归位（见主文件「裁决记录」），不再新增。

> 所属模块：`Editor/Strings/{zh-CN,en}/chrome.json`。

## chrome

> 119 键：菜单 / 工具栏 / 状态栏 / 布局 / 关于 / 音频混音器 / 孤儿清理 / 各模态与向导 / 崩溃恢复。

### 保留（94 键）

`menu.file`, `menu.edit`, `menu.assets`, `menu.window`, `menu.help`, `menu.language`, `menu.new_scene`, `menu.open_scene`, `menu.recent_scenes`, `menu.current_suffix`, `menu.save_scene_fmt`, `menu.save_scene_shortcut`, `menu.save_as`, `menu.new_project`, `menu.open_project`, `menu.recent_projects`, `menu.clear_list`, `menu.exit`, `menu.undo`, `menu.redo`, `menu.import_file`, `menu.rescan_assets`, `menu.sweep_orphan_metas`, `menu.new_script`, `menu.new_script_tooltip`, `menu.rebuild_scripts`, `menu.project_fmt`, `menu.create_empty`, `menu.create_sprite`, `menu.audio_mixer`, `menu.imgui_demo`, `menu.about`, `tool.select`, `tool.move`, `tool.rotate`, `tool.scale`, `tool.grid`, `tool.snap`, `layout.default_preview`, `layout.default`, `layout.save_current`, `layout.update_fmt`, `layout.delete_fmt`, `layout.save_title`, `layout.name_label`, `status.last_build_fmt`, `card.no_project`, `card.title`, `card.hint`, `card.recent`, `about.title`, `about.line2`, `audio.title`, `audio.ok`, `audio.voices_fmt`, `audio.master`, `audio.stop_all`, `sweep.title`, `sweep.cleaned_fmt`, `sweep.none_kept`, `picker.project_quick`, `modal.unsaved_title`, `modal.unsaved_body_fmt`, `modal.save_exit`, `modal.discard`, `modal.discard_exit`, `modal.script_not_ready_title`, `modal.rebuild_and_play`, `modal.new_project_title`, `wizard.template_label`, `wizard.tpl_blank`, `wizard.tpl_vs`, `wizard.tpl_blank_desc`, `wizard.tpl_vs_desc`, `wizard.tpl_td`, `wizard.uikit`, `wizard.name_label`, `wizard.parent_label`, `wizard.pick_parent_title`, `wizard.create_and_open`, `modal.new_script_title`, `modal.class_name_label`, `modal.create_and_compile`, `picker.open_scene`, `picker.save_scene_as`, `picker.import_asset`, `picker.open_project_title`, `recovery.title`, `recovery.body_fmt`, `recovery.hint`, `recovery.restore`, `recovery.ignore`, `recovery.ignore_delete`, `status.title_no_project`

> recovery.hint：崩溃恢复对话框三选项各自的行为，「丢弃备份」不可逆，是做决定所需的信息，保留（2026-11-29 追认）。

### 改文案（24 键）

| 键 | 现状 zh | 现状 en | 目标 zh | 目标 en | 依据 |
|---|---|---|---|---|---|
| `menu.gameobject` | 游戏对象 | GameObject | 实体 | Entity | 裁决点 ④：统一「实体」（全栈均称实体，Unity DOTS 亦称 Entity；全语言包含该词的现有键仅此 1 个）；T28（2026-11-29 追认） |
| `menu.package` | 打包（Windows）… | Package (Windows)... | 构建… | Build... | T47 / D-⑧（括注「Windows」冗余：构建面板只此一个目标） |
| `menu.assets_stat_fmt` | 资源 {0}（sprite {1}）｜体检红字 {2} | Assets {0} (sprite {1}) \| health issues {2} | 资源 {0}（精灵 {1}）｜问题 {2} | Assets {0} (sprites {1}) \| issues {2} | K4（评审重点键：去内部黑话「体检红字」） |
| `tool.play` | Play（进入沙盒） | Play (enter sandbox) | 进入 Play 模式 | Enter Play mode | K4（去「沙盒」）；T34 / T35 |
| `tool.stop` | Stop（恢复编辑场景） | Stop (restore edit scene) | 退出 Play 模式 | Exit Play mode | K4（去实现说明「恢复编辑场景」）；T34 / T35 |
| `tool.pause` | 暂停/继续（仅 Play 态；音频同步挂起） | Pause/Resume (Play mode only; audio suspends too) | 暂停 / 继续（仅 Play 中） | Pause / Resume (Play mode only) | K4（去「音频同步挂起」实现细节）；T34 |
| `tool.step` | 单步一帧（仅 Play 态；音频保持挂起） | Step one frame (Play mode only; audio stays suspended) | 单步一帧（仅 Play 中） | Step one frame (Play mode only) | K4（去「音频保持挂起」实现细节）；T34 |
| `layout.tooltip` | 命名布局（保存/切换/删除；默认 = 内置七面板） | Named layouts (save/switch/delete; default = built-in seven panels) | 命名布局（保存 / 切换 / 删除） | Named layouts (save / switch / delete) | K4（去「默认 = 内置七面板」） |
| `status.info_fmt` | \| DPI {0}x \| {1}x{2} px \| {3} fps \| 选中 {4} \| 资源 {5} \| 中文渲染正常 | \| DPI {0}x \| {1}x{2} px \| {3} fps \| selected {4} \| assets {5} \| CJK glyphs OK | \| DPI {0}x \| {1}x{2} px \| {3} fps \| 选中 {4} \| 精灵 {5} | \| DPI {0}x \| {1}x{2} px \| {3} fps \| selected {4} \| sprites {5} | K4（评审重点键：去调试文案「中文渲染正常」）；{5} 实参为精灵数，标签「资源」订正为「精灵」 |
| `status.play` | \| ▶ PLAY | \| ▶ PLAY | Play 中 | Playing | 原型 ui.mjs:296,339（工具栏胶囊与状态栏胶囊同文，可复用本键） |
| `status.no_project` | \| 未打开项目（文件 → 新建/打开项目） | \| No project open (File -> New/Open Project) | 未打开项目 | No project open | K4（去操作指引括注；无项目卡片已有指引）；原型 ui.mjs:319 |
| `status.compiling` | \| 编译中…（dotnet build） | \| Compiling... (dotnet build) | 编译中… | Compiling... | K4（去「dotnet build」）；原型 ui.mjs:334 |
| `banner.play_mode` | PLAY MODE — 编辑落 Play World，Stop 即丢；GameView 聚焦时键鼠进游戏 | PLAY MODE — edits land in the Play World and are discarded on Stop; keyboard/mouse go to the game when GameView is focused | PLAY MODE — 改动在 Stop 后丢弃；游戏视图聚焦时键鼠进入游戏 | PLAY MODE — edits are discarded on Stop; keyboard/mouse go to the game when the Game view is focused | K4（去内部术语「Play World」「落」） |
| `about.line1_fmt` | Lemon Editor — M4（ImGui {0} / docking） | Lemon Editor (ImGui {0} / docking) | Lemon Editor（ImGui {0}） | Lemon Editor (ImGui {0}) | K4（评审重点键：去里程碑号 M4） |
| `audio.silent` | 静音模式（无设备/LEMON_AUDIO=off 降级，逻辑声部照常记账） | Silent mode (no device / LEMON_AUDIO=off fallback; logical voices still tracked) | 静音模式（无音频设备或 LEMON_AUDIO=off） | Silent mode (no audio device, or LEMON_AUDIO=off) | K4（去「逻辑声部照常记账」） |
| `audio.shared_hint` | Edit 试听与 Play 共用本引擎 | Edit preview and Play share this engine | 编辑态试听与 Play 共用音频输出 | Edit-mode preview and Play share the audio output | K4（去「共用本引擎」） |
| `audio.retrigger` | 重触发治理（全局默认；per-资源缓议） | Retrigger governance (global defaults; per-asset deferred) | 连播控制（全局默认） | Retrigger (global defaults) | K4（评审重点键：去流程用语「治理」「per-资源缓议」）；该行是两个滑杆的小标题 |
| `audio.cooldown` | 同 clip 节流 | Same-clip cooldown | 同一音效最短间隔 | Same-clip min interval | K4（去「节流」）；与 audio.retrigger 同组 |
| `audio.jitter` | 音高微扰 | Pitch jitter | 音高随机变化 | Pitch jitter | K4（去「微扰」）；T58 Pitch = 音高 |
| `sweep.kept_fmt` | 保留（guid 仍被引用——恢复源文件即可复链，确弃请先清引用）：{0} | Kept (guid still referenced — restore the source file to relink; clear references first if really discarding): {0} | 保留（仍被引用）：{0} | Kept (still referenced): {0} | K4（去「恢复源文件即可复链，确弃请先清引用」） |
| `modal.script_not_ready_body` | Game/ 脚本编译失败，已阻止进入 Play。\n（防止“游戏在跑但脚本没生效”的隐性 bug）\n错误详情见 Console 红字；修复保存后将自动重新编译装配。 | Game/ script compilation failed; entering Play is blocked.\n(Prevents the hidden bug of "game running while scripts are inactive".)\nError details in the Console (red); saving a fix auto-recompiles and reassembles. | 脚本编译失败，无法进入 Play。\n错误详情见控制台。 | Script compilation failed; Play is unavailable.\nSee the Console for details. | K4（评审重点键：去括注解释与「红字 / 装配」） |
| `wizard.tpl_td_desc` | tower-defense：S 形通道 tilemap + 10 波波次 + 三塔型摆塔/经济/胜负\n+ 建造浮标/图鉴收集（玩法见 Manual 16） | tower-defense: S-shaped tilemap corridor + 10 waves + 3 tower types\nwith placement/economy/victory + build pads/codex collection (see Manual 16) | tower-defense：S 形通道 tilemap + 10 波波次 + 三塔型摆塔/经济/胜负\n+ 建造浮标/图鉴收集（玩法见用户手册） | tower-defense: S-shaped tilemap corridor + 10 waves + 3 tower types\nwith placement/economy/victory + build pads/codex collection (see the user manual) | K4（去文档章节号「Manual 16」） |
| `wizard.uikit_note` | blank = 拷入 kit 资产并注册控制器 + Main.scene 挂 Menu/Pause/Hud；vs/TD 模板已内置 | blank = copy kit assets, register controllers, attach Menu/Pause/Hud in Main.scene; vs/TD templates ship them built-in | 仅 blank 模板需要安装；其余模板已内置 | Only needed for the blank template; other templates include it | K4（去实现细节长句） |
| `modal.new_script_body` | 模板 .cs 落 Game/，并在 GameMain.cs 自动注册；\n创建后自动热重载，新类型立即可挂到实体。 | Template .cs goes to Game/ and is auto-registered in GameMain.cs;\nauto hot-reload after creation — new types attachable immediately. | 脚本文件创建到 Game/ 并自动注册；\n创建后即可添加到实体。 | The script file is created under Game/ and registered automatically;\nyou can add it to an entity right away. | K4（去「落 Game/ / GameMain.cs / 热重载」）；裁决点 ⑤：「挂 / attach」→「添加 / add」（2026-11-29 追认） |

### 删除（1 键）

| 键 | 现状 zh | 现状 en | 依据 |
|---|---|---|---|
| `about.line3` | 规划：docs/Plans/M4/M4.md | Plans: docs/Plans/M4/M4.md | K4（评审重点键）：开发计划文档路径外露，无用户向替代内容，整行移除（代码 `EditorAppChrome.cpp:704` 一并删） |

### 新增（3 键）

| 拟用键名 | 目标 zh | 目标 en | 用途（原型元素） | 依据 |
|---|---|---|---|---|
| `tool.play_label` | 播放 | Play | 工具栏 Play 键文字标签（图标右侧） | 原型 ui.mjs:292；T34 |
| `tool.stop_label` | 停止 | Stop | 工具栏 Stop 键文字标签 | 原型 ui.mjs:292；T34 |
| `status.mid_fmt` | 选中 {0}  ·  实体 {1}  ·  精灵 {2} | selected {0}  ·  entities {1}  ·  sprites {2} | 状态栏中段计数 | 原型 ui.mjs:346；D10 |

### 观察项

- `status.last_build_fmt`「| 上次编译 {0}ms」保留：原型 ui.mjs:332 把同一数据写成「构建 {0}s」，与 D-⑧「构建 = Build（打包）」撞词，属原型文案问题，建议原型侧改回「编译」。
- 状态栏各段的分隔符「|」与排列由批⑤ 重排决定，本表只管文字。
- 菜单名原照 Unity（T28）；裁决点 ④（2026-11-29 追认）：统一「实体」，`menu.gameobject` 改 zh「实体」/ en「Entity」。
- `menu.imgui_demo`「Dear ImGui Demo」是 Window 菜单里的开发调试入口（`EditorAppChrome.cpp:215`，未按构建类型隐藏）；文案本身不改，是否只在调试构建显示属功能面，不在本表范围。
- T38：Unity 中文手册作「新场景 (New Scene)」，Lemon「新建场景」措辞等价，保留。
- 工具栏左段撤销 / 重做 / 保存（原型 D2）为纯图标键，悬停提示复用 `menu.undo` / `menu.redo` / `common.save`，不新增键。
