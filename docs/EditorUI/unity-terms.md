# Unity 术语查证表（M15 批⓪b 文案对照 · K4）

> 口径（K4）：成熟引擎有对应物的照它（以 Unity 为主，**查证为准、不凭记忆**），都没有才自己取名；不写解释性长句。本表每条都给出 Unity 官方中文手册出处；「未查到」= 抓不到原文，不许编。总口径与裁决点汇总见 [text-parity.md](./text-parity.md)；逐键处置见各 `text-parity-*.md`；图标映射见 [icon-map.md](./icon-map.md)。

> **编号说明**：T01–T61 的编号沿用各对照表已引用的号码（上一路中断稿定下），号码有跳空（未引用的号码不复用、留空）；本轮新查证的条目从 T62 续排。2026-11-28 已查证的四条（State = 状态 / Transition = 过渡 / Has Exit Time、Exit Time 保留英文 / Build = 构建）本轮已重新抓页复核，URL 均可达。

> **已追认的决定**（批⓪ 方案 §7，用户 2026-11-29「按推荐」）：D-⑧「打包」→ zh「构建」/ en「Build」；D-⑪ Entry / Any State 保留现有「entry / 任意」。下表的「决定」列以这两条为准，查到的官方写法登记为备选。

## 状态机与动画

| 术语 | Lemon 现状 zh / en | Unity zh | Unity en | 决定 zh / en | 出处 URL | 备注 |
|---|---|---|---|---|---|---|
| T01 状态 State | 状态 / State | 「这些动作被称为__状态__」（标题「状态机基础」） | State | 状态 / State | docs.unity3d.com/cn/current/Manual/StateMachineBasics.html | 2026-11-28 查证、本轮复核可达 |
| T02 过渡 Transition | 出边 / edge | 「状态过渡」；正文用「过渡」 | Transition | 过渡 / Transition | docs.unity3d.com/cn/current/Manual/StateMachineBasics.html | Lemon 现状「出边」是图论叫法，对照表 T02 统一改「过渡」 |
| T03 Has Exit Time | 段末 / on end | 复选框与正文均保留英文「Has Exit Time」「Exit Time」 | Has Exit Time | Has Exit Time / Has Exit Time | docs.unity3d.com/cn/current/Manual/class-Transition.html | D-⑪ 系查证结论（保留英文）；Lemon en 现状「on end」非 Unity 原文 |
| T05 Entry | entry / Entry | 「进入 (Entry)」；同页「退出 (Exit)」 | Entry | entry / Entry（保留现状） | docs.unity3d.com/cn/current/Manual/StateMachineTransitions.html | D-⑪ 已追认保留现状；「进入 (Entry)」登记为备选，联动 animctrl.node.entry_btn / ctx.set_entry |
| T06 Any State | 任意 / Any | 「任意状态 (Any State) 是一个始终存在的特殊状态。」 | Any State | 任意 / Any State | docs.unity3d.com/cn/current/Manual/class-State.html | D-⑪ zh 保留「任意」；en 改「Any State」已追认（2026-11-29） |
| T07 Parameters | 参数 / Params | 「参数 (Parameters)」 | Parameters | 参数 / Parameters | docs.unity3d.com/cn/current/Manual/AnimationParameters.html | 原句：「可使用动画器 (Animator) 窗口的参数 (Parameters) 部分…」 |
| T08 参数类型 | float / bool / trigger（原样） | 类型名保留英文 Float / Integer / Bool / Trigger，正文未译「触发器」 | Float / Integer / Bool / Trigger | float / bool / trigger（保留原样） | docs.unity3d.com/cn/current/Manual/AnimationParameters.html | Lemon 参数类型同名，不另造中文 |
| T09 Conditions | 条件 / Conditions | 「条件」；正文「一个过渡可以具有单个条件、多个条件或根本没有条件」 | Conditions | 条件 / Conditions | docs.unity3d.com/cn/current/Manual/class-Transition.html | 新增键 animctrl.trans.cond_header 依此 |
| T10 Animator Controller | 动画状态机 / State Machine；Animator2D 组件 zh 现状「动画控制器」 | 「动画控制器 (Animator Controller) 资源」（页面标题） | Animator Controller | 资产名「动画状态机 / Controller」保留；Animator2D 组件标题改类型名（对照表） | docs.unity3d.com/cn/current/Manual/class-AnimatorController.html | Lemon 的 .controller 资产 ≈ Unity Animator Controller；zh 现状「动画控制器」与组件译名撞词，故组件标题改用类型名 |

## Prefab

| 术语 | Lemon 现状 zh / en | Unity zh | Unity en | 决定 zh / en | 出处 URL | 备注 |
|---|---|---|---|---|---|---|
| T16 创建 Prefab | Prefab 化 / Make Prefab | 「创建预制件」（页面标题）；「预制件」= Prefab | Create Prefab（手册正文无此菜单原文，页名为 Creating Prefabs） | 创建 Prefab / Create Prefab | docs.unity3d.com/cn/current/Manual/CreatingPrefabs.html | Lemon 的 Prefab 资产保留英文名（自有资产模型），不像 Unity 译「预制件」 |
| T17 Apply | 应用 / Apply | 「__应用__覆盖会修改预制件资源」 | Apply | 应用 / Apply | docs.unity3d.com/cn/current/Manual/EditingPrefabViaInstance.html | 与现状一致；Override 下拉里按钮仍作 Apply All 等英文 |
| T18 Revert | 还原 / Revert | 「__还原__覆盖会修改预制件实例」 | Revert | 还原 / Revert | docs.unity3d.com/cn/current/Manual/EditingPrefabViaInstance.html | 与现状一致 |
| T19 Unpack | 断开 / Break | 菜单项保留英文「Unpack Prefab」「Unpack Prefab Completely」；正文动词作「解压缩」 | Unpack Prefab | Unpack / Unpack（裁决点 ②：zh 保留英文，2026-11-29 追认） | docs.unity3d.com/cn/current/Manual/UnpackingPrefabInstances.html | 原句：「右键单击预制件实例并选择 Unpack Prefab 来解压缩预制件实例」 |

## 场景与层级

| 术语 | Lemon 现状 zh / en | Unity zh | Unity en | 决定 zh / en | 出处 URL | 备注 |
|---|---|---|---|---|---|---|
| T21 创建空实体 | 空实体 / Empty Entity | 「创建新的空游戏对象」；另有「Create Empty Parent（创建空父对象）」 | Create Empty | 空实体 / Empty Entity | docs.unity3d.com/cn/current/Manual/Hierarchy.html | 「实体」是 Lemon 引擎术语（K5 内容跟引擎现状），对照表 T21 只对齐 en |
| T26 脱离父级 Detach | 脱离父级 / Detach From Parent | 未查到（Unity 中文手册无此菜单项写法） | 未查到 | 脱离父级 / Detach From Parent | —（未查到） | 不自编；沿用现状 |
| T28 GameObject | 菜单「游戏对象」/ GameObject | 「游戏对象」；菜单原文「游戏对象 (GameObject) > UI 工具包 (UI Toolkit) > …」 | GameObject | 实体 / Entity（menu.gameobject） | docs.unity3d.com/cn/current/Manual/GameObjects.html · docs.unity3d.com/cn/current/Manual/UIE-get-started-with-runtime-ui.html | 裁决点 ④（2026-11-29 追认）：统一「实体」，menu.gameobject 改 zh「实体」/ en「Entity」 |
| T38 New Scene | 新建场景 / New Scene | 「新场景 (New Scene)」；原文「文件 (File) > 新场景 (New Scene)」 | New Scene | 新建场景 / New Scene（保留） | docs.unity3d.com/cn/current/Manual/CreatingScenes.html | 「新建 / 新场景」措辞等价，保留（对照表 T38） |

## 播放与构建

| 术语 | Lemon 现状 zh / en | Unity zh | Unity en | 决定 zh / en | 出处 URL | 备注 |
|---|---|---|---|---|---|---|
| T34 Play / Pause / Step | tool.play zh「Play（进入沙盒）」/ Pause / Step | 按钮名保留英文 Play / Pause / Step；正文「按 Play 按钮可将编辑器切换到播放模式」 | Play / Pause / Step | 工具栏标签 zh「播放 / 停止」（新增键）+ 提示改「进入 / 退出 Play 模式」（对照表） | docs.unity3d.com/cn/current/Manual/Toolbar.html | Unity 按钮不译；Lemon 工具栏新增文字标签（原型 ui.mjs:308-310,320-321） |
| T35 Play mode | Play 模式 / Play mode | 「播放模式」 | Play mode | Play 模式 / Play mode | docs.unity3d.com/cn/current/Manual/Toolbar.html | Unity zh 把「播放模式」用于正文，按钮/模式词仍作 Play mode；Lemon 横幅保留「Play 模式」 |
| T47 Build | 打包 / Package | 「构建」；「构建配置文件以前称为构建设置」（Build Profiles / Build Settings） | Build | 构建 / Build | docs.unity3d.com/cn/current/Manual/BuildSettings.html | D-⑧ 已追认；Switch Platform 的 zh 写法未查到（见 T70） |
| T70 Switch Platform | （无对应项） | 未查到（构建配置文件页未含此按钮原文） | Switch Platform | —（Lemon 单目标平台，无此菜单；仅登记） | —（未查到） | Lemon 构建面板只有一个 Windows 目标，无平台切换入口 |

## 诊断窗口

| 术语 | Lemon 现状 zh / en | Unity zh | Unity en | 决定 zh / en | 出处 URL | 备注 |
|---|---|---|---|---|---|---|
| T41 Console 清空 | 清除 / Clear | 按钮保留英文「Clear」；功能句「移除从代码中生成的所有消息…」；「Clear On Play」描述「每当进入播放模式时就会自动清空控制台」 | Clear | 清空 / Clear | docs.unity3d.com/cn/current/Manual/Console.html | zh 取「清空」与 Lemon 自身「清空搜索 / 清空图层」一致（对照表 console.clear） |
| T43 Collapse | 折叠 / Collapse | 按钮保留英文「Collapse」；功能句「仅显示重复消息的第一次出现。」 | Collapse | 折叠 / Collapse（保留） | docs.unity3d.com/cn/current/Manual/Console.html | zh 无官方译名可抄，保留现状 |
| T45 Messages / Warnings / Errors | 信息 / 警告 / 错误 | 表内按钮名保留英文，正文功能描述用「消息 / 警告 / 错误」 | Messages / Warnings / Errors | 信息 / Info 保留，「消息」备选，留批⑫ 定 | docs.unity3d.com/cn/current/Manual/Console.html | 原句：「显示控制台中的消息数量。单击可显示或隐藏消息。」 |
| T46 Profiler | 性能分析器 / Profiler | 「性能分析器 (Profiler)」；原句「要打开性能分析器 (Profiler)，请转到窗口 (Window) > 分析 (Analysis) > 性能分析器 (Profiler)」 | Profiler | 性能分析器 / Profiler（保留） | docs.unity3d.com/cn/current/Manual/ProfilerWindow.html | 与现状一致 |

## 检查器与组件标题

| 术语 | Lemon 现状 zh / en | Unity zh | Unity en | 决定 zh / en | 出处 URL | 备注 |
|---|---|---|---|---|---|---|
| T68 组件标题形态规则 | display.* 37 键 zh 现状为中文译名 | Unity 编辑器 UI **不翻译组件标题**（检查器里显示英文组件名）；中文手册正文给中文名，如「精灵渲染器 (Sprite Renderer)」 | 组件标题 = 英文显示名 | 组件标题 zh = C# 类型名原样（裁决点 ①，2026-11-29 追认） | docs.unity3d.com/cn/current/Manual/sprite/renderer/sprite-renderer-reference.html · docs.unity3d.com/cn/current/Manual/class-Cloth.html | 手册页名「精灵渲染器参考」、正文「在检视面板窗口中单击__添加组件 (Add Component)__ 按钮」均证明：UI 不译、手册给译名 |
| T53 Transform | 变换 / Transform2D | 「变换组件」；覆盖比较句「变换 (Transform) 组件」 | Transform | 标题 Transform2D（类型名，对照表）；zh 术语「变换」保留 | docs.unity3d.com/cn/current/Manual/class-Transform.html | Lemon 组件名是 Transform2D，标题用类型名 |
| T54 Position / Rotation / Scale | 位置 / pos，旋转 / rot，缩放 / scale | 「位置」「旋转」「缩放」（属性描述原文） | Position / Rotation / Scale | 位置 / Position，旋转 / Rotation，缩放 / Scale | docs.unity3d.com/cn/current/Manual/class-Transform.html | en 改 Unity 原文（对照表 T54 三行） |
| T55 Sprite Renderer | 精灵渲染器 / SpriteRenderer | 「精灵渲染器 (Sprite Renderer)」；属性「Sorting Layer — 排序图层」；「Order In Layer」未给中文译名；Flip 为单条属性 | Sprite Renderer | 标题 SpriteRenderer（类型名，对照表）；Flip X / Flip Y 按 K6 拆分（Unity 是单条 Flip） | docs.unity3d.com/cn/current/Manual/sprite/renderer/sprite-renderer-reference.html | Order In Layer 无官方译名，保留英文 |
| T57 Light 2D | 2D 光源 / Light2D | 「2D 光源」（URP 2D 光照章节通篇） | Light 2D | 标题 Light2D（类型名，对照表）；zh 术语「2D 光源」与 Unity 一致 | docs.unity3d.com/cn/current/Manual/urp/Lights-2D-intro.html | — |
| T58 Audio Source | 音频源 / AudioSource | 「音频源」；「Pitch」保留英文，描述「由于音频剪辑的减速/加速导致的音高变化量」 | Audio Source | 标题 AudioSource（类型名，对照表）；Pitch = 音高 | docs.unity3d.com/cn/current/Manual/class-AudioSource.html | chrome.audio.jitter「音高随机变化」用词与之一致 |
| T59 Tilemap | tilemap / tileset 中英混用 | 组件名保留英文「Tilemap」；概念用「瓦片地图 / 瓦片」（如「瓦片动画」「Tile Asset（瓦片资源）」） | Tilemap | 本轮不动，留给瓦片面板重做批次 | docs.unity3d.com/cn/2021.1/Manual/class-Tilemap.html | current 版该页路径已改组，本轮以 2021.1 中文页查证（正文结构相同） |
| T60 UI Document | UI 文档 / UI Document | 「UI 文档 (UI Document)」；菜单原文「游戏对象 (GameObject) > UI 工具包 (UI Toolkit) > UI 文档 (UI Document)」 | UI Document | UI 文档 / UI Document | docs.unity3d.com/cn/current/Manual/UIE-get-started-with-runtime-ui.html | 与现状一致 |

## Lemon 自有概念（Unity 无对应物，K4 后半句自取名）

| 术语 | Lemon 现状 zh / en | Unity zh | Unity en | 决定 zh / en | 出处 URL | 备注 |
|---|---|---|---|---|---|---|
| T61 悬空 dangling | 悬空 / dangling | 未查到（Unity 无此 UI 用词） | — | 缺失 / missing | —（未查到） | 动画集 / 引用行统一改「缺失」（对照表 T61 标记行），en 用 missing |
| T07a 段 / 集（动画集模型） | 段 / 集 | 未查到（Unity 动画无此数据结构） | — | 保留现状 | —（未查到） | 「一段 = 一个 .clip，若干段组成一个 .ani」，见 text-parity-anim.md 观察项 |

## 本轮新查证（T62+）

| 术语 | Lemon 现状 zh / en | Unity zh | Unity en | 决定 zh / en | 出处 URL | 备注 |
|---|---|---|---|---|---|---|
| T62 Add Component | 添加组件 / Add Component | 「添加组件 (Add Component)」 | Add Component | 添加组件 / Add Component | docs.unity3d.com/cn/current/Manual/class-Cloth.html | 原句：「在检视面板窗口中单击__添加组件 (Add Component)__ 按钮」 |
| T63 Save Scene | 保存 / Save | 「保存场景」（快捷键管理器列出，Ctrl/Cmd+S） | Save Scene | 保存 / Save（common.save 保留） | docs.unity3d.com/cn/current/Manual/ShortcutsManager.html | 菜单语境是「保存场景」；通用按钮仍作「保存」 |
| T64 Layout | 命名布局 / Layout | 「布局 (Layout)」；原文「可从[布局 (Layout)] 下拉菜单中更改视图的排列」 | Layout | 布局 / Layout | docs.unity3d.com/cn/current/Manual/Toolbar.html | 与现状一致 |
| T65 Inspector | 检查器 / Inspector | 「检视面板（窗口）」（多页正文） | Inspector window | 检查器 / Inspector（保留） | docs.unity3d.com/cn/current/Manual/writing-shader-display-types.html | Lemon 保留「检查器」——与 T67「层级」同口径，有意偏离手册译名（2026-11-29 追认） |
| T66 Project 窗口 | 资源面板 / Assets | 「项目 (Project) 窗口」（如「拖入项目 (Project) 窗口」） | Project window | 资源面板 / Assets panel（保留；zh 指面板时用「资源面板」，裁决点 ⑦，2026-11-29 追认） | docs.unity3d.com/cn/current/Manual/CreatingPrefabs.html | Unity 的资源浏览窗口叫 Project window，无独立「Assets 面板」 |
| T67 Hierarchy 窗口 | 层级 / Hierarchy | 「Hierarchy 窗口」（不译） | Hierarchy window | 层级 / Hierarchy（保留） | docs.unity3d.com/cn/current/Manual/Hierarchy.html | 原句：「Hierarchy 窗口显示场景中的每个游戏对象」 |
| T33 Reset | 重置组件 / Reset Component | 「重置」（预设管理器：「点击组件的『更多项目』按钮 (⋮) 并选择__重置__」） | Reset | 重置组件 / Reset Component（保留） | docs.unity3d.com/cn/current/Manual/class-PresetManager.html | Unity 上下文菜单动词即「重置」，与现状一致 |

## 裁决点结论（2026-11-29 用户按推荐追认）

- **① 组件标题形态**（T68）：zh / en 均为 C# 类型名原样（`SpriteRenderer` / `Transform2D`）；display 37 键已按此写定。
- **② Prefab 第三动作 zh**（T19）：zh 与 en 同取英文「Unpack」——Unity zh 手册菜单项实际保留英文。
- **④** T28：统一「实体」，`menu.gameobject` zh「实体」/ en「Entity」。
- **⑤** T62 语境：「附加」无落地出处；T62 原句只有「添加组件 (Add Component)」→ 定「添加」。
- **⑦** T66：zh 指资源面板时用「资源面板」，en 保持 Assets panel。
- **⑧** T65：保留「检查器」，有意偏离手册译名「检视面板」。
