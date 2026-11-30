# 图标映射 · IconKind 65 枚 ↔ 原型 ICONS（M15 批⓪b 定形 · 批④ / 批⑤ 落地、批⑥⑦⑩ 预置 2026-11-30）

> **现状（批⑥⑦⑩ 开工前预置）**：图标源 = `docs/EditorUI/ui.mjs` `ICONS` 表 **84 键**（原 72 + 批④ 补画 12）；启动时自写光栅化器（[`Editor/Tooling/IconRaster.h`](../../Editor/Tooling/IconRaster.h)，批④a 验收）烘 **64px** 单横条覆盖率页；`IconKind` **65 枚**（52 + 图层 3 + 批⑤ 5 枚 + 批⑥⑦⑩ 预置 5 枚）。代码面 = `Editor/Tooling/IconCatalog.cpp` 的 `kKeys`（本表逐行对应）与生成表 `IconMarkup.gen.h`（84 条，regen 命令见文件头）。原 52 枚 32px 程序化形状页已退役（`ViewportRenderer.cpp BuildIconPage` 改写）。
>
> **处置口径**（批④ 已落地）：
> - **重画** = ICONS 有同语义路径，以该路径为源烘焙；
> - **补画** = 原型缺该语义字形，按同风格（16 栅格 / 1.5 描边，D11）补画进 ICONS（批④ 已完成 12 枚）；
> - **并入图集** = 原 LayerIcons 手画眼睛 / 锁改走形状页（批④，3 枚新增 `IconKind`）。
> 「用点」给 1–3 例（file:line）；「形状页」列 = 批⓪b 时点的程序化绘点行号（批④ 起该页已改写为光栅化，行号仅作历史对照）。

## 主表（65 枚）

| IconKind | 语义 | 形状页 | ICONS 键 | 处置 | 用点 |
|---|---|---|---|---|---|
| Play | 播放 | VR.cpp:108 | `play` | 重画 | EditorAppChrome.cpp:265；AnimationPanel.cpp:2351 |
| Pause | 暂停 | VR.cpp:112 | `pause` | 重画 | EditorAppChrome.cpp:277；原型 ui.mjs:320 |
| Step | 单步 | VR.cpp:117 | `step` | 重画 | EditorAppChrome.cpp:290；AnimationPanel.cpp:2338,2345 |
| Stop | 停止 | VR.cpp:122 | `stop` | 重画 | AnimationPanel.cpp:2332；原型 ui.mjs:319（Play 中变 stop） |
| Move | 移动工具 | VR.cpp:126 | `move` | 重画 | ViewportPanels.cpp:676；原型 compHeader 组件头 panels.mjs:368 |
| Rotate | 旋转工具 | VR.cpp:135 | `rotate` | 重画 | ViewportPanels.cpp:677；原型工具胶囊 panels.mjs:479 |
| Scale | 缩放工具 | VR.cpp:140 | `scale` | 重画 | ViewportPanels.cpp:678；原型工具胶囊 panels.mjs:480 |
| Grid | 网格开关 | VR.cpp:147 | `grid` | 重画 | ViewportPanels.cpp:695；原型工具胶囊 panels.mjs:481、ui.mjs:394 |
| Entity | 空实体行 | VR.cpp:154 | `entity` | 补画（批④ 已入 ICONS） | HierarchyPanel.cpp:494（原型层级行无空实体字形，ENT.group 用 `box`，可参） |
| Sprite | 精灵实体行 | VR.cpp:161 | `image` | 重画 | HierarchyPanel.cpp:493；原型 ENT.sprite panels.mjs:13 |
| Camera | 摄像机 | VR.cpp:165 | `camera` | 重画 | 原型 ENT.camera panels.mjs:15（现状仅形状页绘制，UI 未消费） |
| Script | 脚本实体行 | VR.cpp:170 | `script` | 重画 | HierarchyPanel.cpp:492；原型 ENT.script panels.mjs:19 |
| AssetSprite | .png 资产 | VR.cpp:177 | `image` | 重画 | AssetBrowserPanel.cpp:83；FilePicker.cpp:124 |
| AssetPrefab | .prefab 资产 | VR.cpp:183 | `prefab` | 重画 | HierarchyPanel.cpp:491,513；FilePicker.cpp:115；原型右键菜单 panels.mjs:231 |
| AssetScript | .cs 资产 | VR.cpp:188 | `script` | 重画 | AssetBrowserPanel.cpp:85；FilePicker.cpp:116 |
| AssetGeneric | 通用资产 | VR.cpp:197 | `box` | 重画 | AssetBrowserPanel.cpp:95；FilePicker.cpp:130；原型 ENT.group panels.mjs:11 |
| AssetRml | .rml UI 文档 | VR.cpp:202 | `ui` | 重画 | AssetBrowserPanel.cpp:90；原型 ENT.ui panels.mjs:16 |
| AssetRcss | .rcss 样式表 | VR.cpp:208 | `styleSheet` | 补画（批④ 已入 ICONS） | AssetBrowserPanel.cpp:91；FilePicker.cpp:120（原型无样式表字形） |
| AssetAudio | 音频资产 | VR.cpp:216 | `audio` | 重画 | AssetBrowserPanel.cpp:92；FilePicker.cpp:122；原型 ENT.audio panels.mjs:18 |
| Cursor | 选择工具 | VR.cpp:225 | `cursor` | 重画 | ViewportPanels.cpp:675；原型工具胶囊 panels.mjs:478、:492 |
| Magnet | 拖拽吸附 | VR.cpp:231 | `magnet` | 重画 | ViewportPanels.cpp:700；原型 panels.mjs:482、ui.mjs:395 |
| Add | 加号 | VR.cpp:239 | `plus` | 重画 | AnimationPanel.cpp:1517；AssetBrowserPanel.cpp:1185；原型 button icon 多处（panels.mjs:128,318 等） |
| Duplicate | 复制 | VR.cpp:244 | `copy` | 重画 | AnimationPanel.cpp:1537；原型右键菜单 panels.mjs:228 |
| Delete | 删除 | VR.cpp:249 | `trash` | 重画 | AnimationPanel.cpp:1543；AssetBrowserPanel.cpp:1176；原型 panels.mjs:233、ondemand.mjs:311,336 |
| Rename | 重命名 | VR.cpp:254 | `pencil` | 重画 | AnimationPanel.cpp:1527；AssetBrowserPanel.cpp:1178；原型 panels.mjs:227 |
| Search | 搜索 | VR.cpp:260 | `search` | 重画 | AssetBrowserPanel.cpp:820；FilePicker.cpp:814；原型搜索框 panels.mjs:126,402,674、animation.mjs:99,112 |
| Sidebar | 树开关 | VR.cpp:267 | `sidebar` | 补画（批④ 已入 ICONS） | AssetBrowserPanel.cpp:654（ICONS `tree` 语义相近可参，原型未放置） |
| Back | 后退 | VR.cpp:272 | `chevL` | 重画 | AssetBrowserPanel.cpp:659,664；FilePicker.cpp:652,657（前进 = flipX 镜像，Icons.h 注释） |
| UpDir | 上一级 | VR.cpp:277 | `chevU` | 重画 | AssetBrowserPanel.cpp:669；FilePicker.cpp:662 |
| ChevronRight | 树展开 | VR.cpp:283 | `chevR` | 重画 | AssetBrowserPanel.cpp:953；原型 entityRow 折叠箭头 panels.mjs:65 |
| ChevronDown | 树收起 | VR.cpp:288 | `chevD` | 重画 | AssetBrowserPanel.cpp:953 同行；原型 panels.mjs:65、console iconBtn panels.mjs:663 |
| Folder | 文件夹 | VR.cpp:293 | `folder` | 重画 | AssetBrowserPanel.cpp:955,1051,1097；FilePicker.cpp:381,992,1041 |
| FolderOpen | 打开的文件夹 | VR.cpp:302 | `folderOpen` | 重画 | AssetBrowserPanel.cpp 树行（同上组）；FilePicker.cpp:381 邻位 |
| ViewGrid | 网格视图 | VR.cpp:314 | `grid` | 重画 | AssetBrowserPanel.cpp:684；FilePicker.cpp:755（与 Grid 共用 `grid` 路径，批④ 可同源） |
| ListView | 列表视图 | VR.cpp:321 | `list` | 重画 | AssetBrowserPanel.cpp:679；FilePicker.cpp:750 |
| Star | 收藏 | VR.cpp:328 | `star` | 补画（批④ 已入 ICONS） | FilePicker.cpp:388,674（原型无星标字形） |
| Check | 勾选 | VR.cpp:339 | `check` | 重画 | 现状仅形状页绘制（备用）；原型 checkBtn / 菜单勾 ui.mjs:95 |
| Filter | 筛选 | VR.cpp:344 | `filter` | 重画 | FilePicker.cpp:783；原型 console iconBtn panels.mjs:664 |
| Sort | 排序 | VR.cpp:353 | `sort` | 补画（批④ 已入 ICONS） | FilePicker.cpp:760（原型无排序字形） |
| Home | 主目录 | VR.cpp:362 | `home` | 补画（批④ 已入 ICONS） | FilePicker.cpp:372（原型无 home 字形） |
| Import | 导入 | VR.cpp:370 | `import` | 补画（批④ 已入 ICONS） | AssetBrowserPanel.cpp:1184（原型无导入字形） |
| Trash | 垃圾桶 | VR.cpp:379 | `trash` | 重画 | 同 Delete（`trash` 一形两用：列表操作 + 工具条） |
| FolderAdd | 新建文件夹 | VR.cpp:389 | `folderPlus` | 补画（批④ 已入 ICONS） | FilePicker.cpp:669（原型缺；可 folder+plus 合成或单画） |
| EyeOff | 隐藏 | VR.cpp:400 | `eyeOff` | 重画 | FilePicker.cpp:836；原型 ui.mjs:149（注释即「图层停用 = 斜线」） |
| Clock | 最近 | VR.cpp:407 | `clock` | 重画 | FilePicker.cpp:394；原型 ui.mjs:142 |
| AssetClip | .clip 动画剪辑 | VR.cpp:413 | `clip` | 重画 | AssetBrowserPanel.cpp:86；FilePicker.cpp:117 |
| AssetAnimSet | .ani 动画集 | VR.cpp:422 | `animset` | 重画 | AssetBrowserPanel.cpp:88；FilePicker.cpp:117 邻位；原型 animation.mjs:284,313 |
| AssetController | .controller 状态机 | VR.cpp:429 | `stateMachine` | 补画（批④ 已入 ICONS） | AssetBrowserPanel.cpp:89；FilePicker.cpp:118（原型无资产字形，可参 `state`/`branch`） |
| AssetTable | .tab 表 | VR.cpp:436 | `table` | 补画（批④ 已入 ICONS） | AssetBrowserPanel.cpp:87；FilePicker.cpp:119 |
| AssetTileset | .tileset | VR.cpp:443 | `tileset` | 重画 | AssetBrowserPanel.cpp:93；FilePicker.cpp:119 邻位；原型 ENT.tile panels.mjs:17 |
| AssetFont | 字体 | VR.cpp:456 | `font` | 补画（批④ 已入 ICONS） | AssetBrowserPanel.cpp:93 邻位；FilePicker.cpp:123 |
| AssetScene | .scene | VR.cpp:462 | `assetScene` | 补画（批④ 已入 ICONS） | FilePicker.cpp:115（原型缺场景文件字形） |
| Eye | 图层显示 | —（原 LayerIcons 手画） | `eye` | 并入图集（批④） | HierarchyPanel.cpp:949；TilePalettePanel.cpp:675 |
| Lock | 图层锁定 | —（原 LayerIcons 手画） | `lock` | 并入图集（批④） | HierarchyPanel.cpp:962；TilePalettePanel.cpp:689 |
| LockOpen | 图层解锁 | —（原 LayerIcons 手画） | `lockOpen` | 并入图集（批④） | 同上 |
| Save | 保存 | —（ICONS 已有路径） | `save` | 批⑤ 消费 | `EditorAppChrome.cpp` 工具栏左段 / 文件菜单；ui.mjs:309 |
| Undo | 撤销 | —（ICONS 已有路径） | `undo` | 批⑤ 消费 | `EditorAppChrome.cpp` 工具栏左段 / 编辑菜单；ui.mjs:308 |
| Redo | 重做 | —（ICONS 已有路径） | `redo` | 批⑤ 消费 | `EditorAppChrome.cpp` 工具栏左段 / 编辑菜单；ui.mjs:308 |
| Close | 关闭 / 退出 | —（ICONS 已有路径） | `close` | 批⑤ 消费 | 文件菜单「退出」；页签 × 仍为 ImGui 自绘（P5） |
| Archive | 构建产物 | —（ICONS 已有路径） | `archive` | 批⑤ 消费 | 文件菜单「构建…」（menu.package）；批⑪ 构建面板可复用 |
| Warn | 告警级别 | —（ICONS 已有路径） | `warn` | 批⑦ 消费（预置） | 控制台日志行级别图标；原型 logRow panels.mjs:699 |
| Err | 错误级别 | —（ICONS 已有路径） | `err` | 批⑦ 消费（预置） | 控制台日志行级别图标；原型 panels.mjs:699 |
| Info | 信息级别 | —（ICONS 已有路径） | `info` | 批⑦ 消费（预置） | 控制台日志行级别图标；原型 panels.mjs:699 |
| Merge | 折叠重复 | —（ICONS 已有路径） | `merge` | 批⑦ 消费（预置） | 控制台「折叠」开关（原 `console.collapse` 复选）；原型 console iconBtn panels.mjs:740 |
| Start | 回起点 | —（ICONS 已有路径） | `start` | 批⑩ 消费（预置） | 动画面板传输键「回起点」（原借用 `Stop` 字形）；原型 transport animation.mjs:162-173 |

## 原型有而引擎没有的键（ICONS 84 键中未对应 IconKind 的 22 键；批⑥⑦⑩ 预置后）

批④ 落地相应控件时按需补成 IconKind（用途 = 原型出现位置）：

| 键 | 用途（原型出处） |
|---|---|
| `close` | 页签 / 弹层 × 关闭：animation.mjs:287、ondemand.mjs:69,280,356、panels.mjs:330；D3 页签关闭归批⑤ |
| `save` / `undo` / `redo` | 工具栏左段三键（D2 / 批⑤）：ui.mjs:308-310 |
| `minus` | 动画左列折叠按钮：animation.mjs:202 |
| `sun` | 组件头 / 行图标 Light2D（panels.mjs:378；ENT.light panels.mjs:14）——引擎无 Light 图标，批④⑨ 按需补键 |
| `sliders` | 组件头 / 参数表图标：panels.mjs:385（AnimParams）、ondemand.mjs:345；D-④ Audio Mixer 可复用 |
| `scene` / `game` / `terminal` / `gauge` | 面板页签语义图标：panels.mjs:26（scene）、:379（game，Animator2D 组件头）；terminal / gauge 原型未放置（D3 页签图标归批⑤） |
| `more` | 组件悬停 ⋯（D5）：panels.mjs:73,204；build-prototypes.mjs:244 |
| `expand` / `dock` | 动画面板大窗 / 停靠切换（D-⑩）：animation.mjs:139——引擎无此切换控件，批⑩ 让位、不消费 |
| `jump` | 控制台跳转链接（D8 / 批⑦ 让位：引擎无对应动作，不消费）：原型 icon('jump') 2 处 |
| `brush` | 场景工具胶囊「笔刷」位（K7 / 批⑥ 不做控件、不消费）：ui.mjs:147 |
| `reset` | 字段级重置 ↺（InspectorPanel ResetIconButton 对位）：ui.mjs:148 |
| `detach` | 层级右键「脱离父级」（ui.mjs:153 注释「tree 图标断链版」） |
| `state` / `transition` / `branch` / `entry` | 状态机检查器行 / 画布：ondemand.mjs:140,151,286,302,320、build-prototypes.mjs:706-717 |
| `loop` | 动画循环开关（原型定义存在、未放置；批⑩ 按需；`start` 已随批⑥⑦⑩ 预置成 `Start`） |
| `installer` / `window` | 构建产物形态 NSIS / 独立窗口（原型定义存在、未放置；批⑪ 按需） |
| `dot` | 胶囊圆点 / 状态点（原型定义存在、未放置） |

## LayerIcons.h 与 Icons.h

- `LayerIcons.h` `DrawEyeIcon` / `DrawLockIcon`：M15 批④ 起并入形状页——函数名与调用形态保留，内部走 `ui::DrawIconAt`（`IconKind::Eye / EyeOff / Lock / LockOpen`），与其余 UI 图标同源。
- `Icons.h`：M15 批④ 兑现「三套封装合一」——`DrawIcon`（ImGui 项）/ `DrawIconAt`（drawlist）/ `IconButton` 与 UV/flip 逻辑同在一处；`av::DrawIconAt` 与 Hierarchy 直取纹理已退役，`IconTex/IconUV` 只经本文件消费。

## 计数

- IconKind **65 枚** = 52 + 3 + 5 + 5：重画 **40**（ICONS 有同语义路径）+ 补画 **12**（Entity、AssetRcss、Sidebar、Star、Sort、Home、Import、FolderAdd、AssetController、AssetTable、AssetFont、AssetScene；批④ 已补进 ICONS）+ 图层 **3**（Eye、Lock、LockOpen；原 LayerIcons 手画）+ 批⑤ 框架 shell **5**（Save、Undo、Redo、Close、Archive；ICONS 已有路径，直接消费）+ 批⑥⑦⑩ 预置 **5**（Warn、Err、Info、Merge、Start；ICONS 已有路径，批⑦ / 批⑩ 消费）。
- ICONS **84 键**（72 + 批④ 补画 12）：对应 IconKind **62 键**（`grid`、`trash`、`image`、`script` 一形多用 → 37 重画键 + 12 补画键 + 3 图层键 + 5 批⑤ 键 + 5 预置键）+ 引擎暂无对应物 **22 键**（上表，原型新增件 / 批⑥⑪ 按需补键）。
- 代码面：`Editor/Tooling/IconCatalog.cpp` `kKeys`（65 项，重复键按枚举序保留）；生成表 84 条（`IconMarkup.gen.h`）；单测 `TestIconPipeline` 逐枚自检。
