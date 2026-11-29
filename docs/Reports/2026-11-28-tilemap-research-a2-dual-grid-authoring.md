# TileMapDual（dual-grid 16 瓦）技术简报 —— 之二：作者体验、边界与未取证

> **归档注**：调研日期 2026-11-28 · 执行者 = GLM-5.3-Flash 只读调研子智能体 · 性质 = 一次性快照，产出后不再更新；正文逐字保留，file:line 均指调研当日 TileMapDual 快照（`main` @ `b4dc775`，v5.0.3；快照/只读声明等前言见[之一](./2026-11-28-tilemap-research-a1-dual-grid-mechanism.md)开头）。
> 原始临时路径：`/tmp/lemon-tilemap-research/A-tilemapdual-dual-grid.md`。原文超 ~30KB，按 `docs/README.md` 拆分口径分两档：**本档 = 之二「作者体验、边界与未取证」（§5b、§7、§8、未取证）**；之一 = §1–§6、§9–§10（[算法与实现](./2026-11-28-tilemap-research-a1-dual-grid-mechanism.md)）。
> 章节号沿用原文编号，文内「§N」互引以两分合读为准。五路调研总纲与索引：[2026-11-28-tilemap-authoring-research.md](./2026-11-28-tilemap-authoring-research.md)。

## 5b. 绘制体验（作者视角）【补充指令追加】

### a. 编辑器 UI 清单

插件**没有**加任何 Dock、工具栏或 Custom Tool 面板。`plugin.gd` 全部 UI 贡献为：
- 注册 3 个自定义节点类型（`plugin.gd:11-28`）：`TileMapDual`（TileMapLayer 型，雪花 svg 图标）、`TileMapDualLegacy`、`CursorDual`（Sprite2D 型）——让它们出现在「添加节点」对话框与场景面板。
- `popup(title, message)`：编辑器内警告弹窗（AcceptDialog，`plugin.gd:53-61`），用于材质误用提醒（`tile_map_dual.gd:108-147` 两处调用：直接改 material、开 use_parent_material）。
- 编辑器专属函数注入：`TileMapDual.autotile` / `.popup` 以 static Callable 注入，导出后自动替换为报错桩（`plugin.gd:30-31,38-39`、`tile_map_dual.gd:6-7,40-41`）——一种 GDScript 条件编译的 HACK。
- 检查器暴露 3 个属性：`refresh_time`（编辑器轮询周期，默认 0.02s）、`godot_4_3_compatibility`、`display_material`（`tile_map_dual.gd:11-24`）。
- 与 Godot 内建 **TileSet 底部面板**深度集成：地形/peering bits 直接用 Godot 原生编辑 UI（插件只读写这些数据，不另画界面）。

### b. 作者操作模型

**编辑器内（画地图）**：完全复用 Godot 内建 TileMap 编辑器——铅笔/画线/矩形/油漆桶/橡皮/剪贴板/吸附全都有；作者选中的瓦是图集里的**满瓦 (2,1)**（画地形）或**空瓦 (0,3)**（擦地形，README "You can also sketch with the empty tile in the bottom-left corner"）。世界层实时被 ghost shader 隐身，作者看到的就是显示层的平滑过渡结果，即「画的是逻辑格，看到的是显示格」。**插件不提供**地形下拉选择器、吸管（可用 Godot 内建 pick）、或「世界格/显示格调试叠加」开关（世界层调试可见性靠临时关掉 ghost shader 或看隐身警告，无官方开关）。

**运行时（demo 场景）**：`CursorDual` Sprite2D 跟随鼠标吸附世界格（`cursor_dual.gd:23-27`），按住左键连画 `draw_cell(cell, terrain)`、右键画 terrain 0（擦），数字键 0/1/2 切换当前地形（`cursor_dual.gd:29-41`）。`draw_cell` 用的是**地形代表瓦**（每种 terrain 注册的第一张瓦，方形预设里 terrain1=满瓦、terrain0=空瓦，`terrain_dual.gd:169-183` + square.tres 中仅两处 `terrain = N`）。无画线/矩形/填充/吸管/撤销/修饰键。

### c. 用户可见快捷键与输入映射表

来源：`project.godot:28-56`（定义）+ `cursor_dual.gd:29-41`（消费）。

| 操作 | 按键 | 代码位置 |
|---|---|---|
| 画当前地形（按住连画） | 鼠标左键（action `left_click`，button_index=1） | project.godot:28-32；cursor_dual.gd:38-39 |
| 擦除（画背景 0） | 鼠标右键（action `right_click`，button_index=2） | project.godot:33-37；cursor_dual.gd:40-41 |
| 选地形 0（背景） | 数字键 `0`（physical 48，action `quick_action_0`） | project.godot:38-43；cursor_dual.gd:34-36 |
| 选地形 1 | 数字键 `1`（physical 49，action `quick_action_1`） | project.godot:44-49；cursor_dual.gd:29-31 |
| 选地形 2 | 数字键 `2`（physical 50，action `quick_action_2`） | project.godot:50-55；cursor_dual.gd:32-33 |
| 撤销/重做、画线/矩形/油漆桶 | Godot 内建（编辑器） | 非 plugin 代码 |
| 编辑器内刷新 | 无按键：`_process` 每 `refresh_time`(0.02s) 轮询 | tile_map_dual.gd:66-73 |

### d. 自动设置工具

**做了什么**：拖一张 PNG 进 TileMapDual 的 TileSet 后，Godot 弹「Would you like to automatically create tiles in the atlas?」→ 选 Yes 后 `AtlasWatcher._detect_autogen()`（`atlas_watcher.gd:59-69`：比对「图集已建瓦」与「纹理非透明区域」是否恰好一致来确认是 Godot 自动建瓦，防 redo 重复触发见 `atlas_watcher.gd:10,26-34`）→ 上抛 `atlas_autotiled` → `plugin.gd:65-78 autotile()` → `TerrainPreset.write_default_preset()`（`terrain_preset.gd:171-188`）：
1. 建 terrain set 0，模式 **TERRAIN_MODE_MATCH_CORNERS**，加 terrain 0 `"<any>"`（紫罗兰色，`terrain_preset.gd:200-205`）；
2. 加 terrain 1 名为 `"FG -<png文件名>"`（`terrain_preset.gd:228-231`）；
3. 按 'Standard' 预设给 4×4 全部 16 格写 peering bits（索引位循环，见第 3 节摘录）；
4. 设 (0,3) 的 terrain=0、(2,1) 的 terrain=1（`terrain_preset.gd:293-294`）。
全部包在一个可撤销的 `EditorUndoRedoManager` action 里。

**作者要点几下**：加节点 → 新建 TileSet → 拖 PNG → 点一次 Yes。共 **4 步、1 次点击**，之后即可画。

**素材约定识别**：只认**固定 4×4 排列**（'Standard' 序列，方形/等距共用；三角/六角拓扑另有 'Winged'、'Alternating' 旧模板但仅代码可选，`neighborhood_preset()` 默认永远 'Standard'，`terrain_preset.gd:144-162`）。布局不符合时不校验、直接写错位 bits（`_detect_autogen` 只验证「非透明=已建瓦」，不验证排列），需作者在 Godot TileSet 面板手动改 peering bits（README FAQ："If your spritesheet doesn't follow the standard preset layout, you can manually set its terrains"）。多 atlas 各自获得独立 terrain id（`terrain_preset.gd:216-225`），混用要手工对齐（README FAQ "multiple atlases … with a few quirks"）。

### e. 示例工程的可玩编辑能力

全部 `examples/*.tscn` 都是**运行时可画的 demo**（游戏内），不是编辑器工具：CursorDual 左右键 + 数字键（见上表）；`MultipleLayers.tscn` 有两个 CursorDual 分别控制草/滩两层；`Random.tscn` 演示 probability 变体瓦（同规则叶子挂多张瓦按权重随机，`terrain_layer.gd:82-89`，场景内如 `4:0/0/probability = 0.05`）；`Shaders.tscn` 演示显示层材质 + `rotating_light.gd` 旋转灯。**编辑器内的工具**（画线/矩形/油漆桶/undo/peering bits 面板/自动建瓦）全部属于 Godot 原生，插件零自研编辑工具。

### f. 作者强调的「好用之处」与用户好评点

- README「Introducing TileMapDual」："reduces the number of tiles required from 47 to just 15 (yes, fifteen!!)… Only 15 tiles are required for autotiling, instead of 47. The tiles can have perfectly rounded corners. The tiles align to the world grid. All grids are supported: square, hex, isometric..."（README.md:26-34 附近）
- README：对称素材可只画 6 张，用 Wang Tile Set Creator 生成 15 瓦集（README.md:24 附近，引 kleingeist37/godot-wang-converter）。
- 外部佐证（jess::codes 仓库 README，GitHub API 取得）："a maximum of only 16 tiles are required in the tileset (you could cut that number down to 6 if your tiles have symmetry)… each tile only checks 4 neighbours as opposed to 8"；其 README 还把 TileMapDual 列为推荐 GDScript 实现（"this one also supports isometric and hex tiles!"）。
- issue #80「Is project still active?」获回复关闭（社区活跃度关注）；issue #16「TileMapDual v5」（32 条评论）是作者写的设计讨论帖。

### g. 按代码事实的评价

**最值得照搬的 5 点**：
1. **「素材索引=四角位编码」一体化**：16 瓦的图集位置就是 4bit 码查表（`terrain_preset.gd:286-291` 的 `i&1 / i>>=1`），素材布局、peering 数据、运行时查表由同一张常量表驱动，零漂移、可自动配置。
2. **「拖入即用」的零配置体验**：检测自动建瓦 → 自动写 terrain set + 16 瓦 bits，作者 1 次点击完成传统要几小时的 terrain 配置（`atlas_watcher.gd:59-69` + `terrain_preset.gd:171-294`）。
3. **规则 trie + 回退**：任意地形 id、缺分支自动降级为背景、叶子挂带权变体列表并按格子哈希做确定性随机（`terrain_layer.gd:66-89`）——比 256 项扁平表省内存且天然支持变体。
4. **精确增量更新**：引擎回调给精确坐标（Godot 4.4 `_update_cells` 虚方法，`tile_map_dual.gd:174-176`），每格只重算 4 个显示格并去重（`display_layer.gd:76-84`）；TileCache.xor 兜底旧版本（`tile_cache.gd:60-68`）。
5. **逻辑/渲染关注点分离**：世界格隐身、显示格只读派生、`draw_cell/get_cell` 逻辑 API 面向「地形 id」而非「瓦片坐标」（`tile_map_dual.gd:82-97`）——游戏逻辑永远面对 W×H 干净网格。

**最明显的缺口 3 点**：
1. **运行时笔刷裸奔**：CursorDual 只有单格画/擦，无画线/矩形/填充/吸管/撤销/笔刷预览（cursor_dual.gd 全文 41 行）；`set_cells_terrain_connect` 类批量 API 不兼容（issue #55）。
2. **多地形靠手工叠层**：≥3 地形无单层方案，透明叠层有对角不衔接等视觉债（issue #32/#54/#77，README 只给一句 "multiple layers" 建议）；无自动分层/自动合成工具。
3. **时序与导出脆弱**：显示层初始化依赖 first-frame 时序，场景实例化/切场景/导出后不显示的 bug 反复出现（issues #33/#56/#10/#82/#76/#53/#35/#59）；编辑器靠 0.02s 轮询 HACK（`tile_map_dual.gd:11,66-73`）而非纯事件驱动。

---

## 7. 作者工作流（从图集到能画）

1. 装插件：拷 `addons/TileMapDual`，Project Settings → Plugins 启用（README Installation）。
2. 场景里加 `TileMapDual` 节点（自定义类型，带雪花图标）。
3. 新建 TileSet 资源，选 tile_shape / tile_size（决定 GridShape，`display.gd:90-102`）。
4. 把 16 瓦 PNG 拖进 TileSet 面板，对「自动创建瓦片」点 **Yes**。
5. 【自动】`AtlasWatcher` 检测到自动建瓦 → `TerrainPreset.write_default_preset` 一键写完 terrain set（MATCH_CORNERS）+ 两个 terrain + 16 瓦 peering bits + bg/fg 标记（可整体撤销）。
6. 编辑器内用 Godot 内建瓦片工具，选**满瓦 (2,1)** 画、**空瓦 (0,3)** 擦；显示层实时更新。
7. 运行时逻辑用 `draw_cell()/get_cell()`，demo 场景可挂 `CursorDual` 鼠标笔刷。
8. 多地形：每种地形重复 2-7 得到多个 TileMapDual，按绘制顺序堆叠。

**脚本自动完成**：建瓦后的全部 terrain 配置（第 5 步）、显示层创建/偏移/属性同步、瓦片选择与更新。**素材布局约定**：方形/等距 = 4×4 固定序列（第 3.3 节表，空瓦必在左下 (0,3)、满瓦必在 (2,1)）；三角/六角 = 4×4 内 8+8（上/下三角各占两行，`terrain_preset.gd:47-139`，六角素材文件名自带规格如 `64x48tri 64x64hex`）；对称素材可只画 6 张用外部工具（Wang Tile Set Creator）扩成 15 张（README References）。

---

## 8. 能力边界与已知问题

**issues 高频抱怨**（共 78 条 issue+PR，截至快照；摘 8 条代表性）：
1. #68 "collision shapes create extra unwanted collision bounds when they are placed with a small gap" — 显示层碰撞体在缝隙/半格偏移处产生多余边界（对 Lemon 直接相关）。
2. #82 "Tile Map Sprites have a chance of not Drawing when loaded via a Packaged Scene"（+ #33 实例化不更新、#56 change_scene_to_file 不建显示层、#10 切场景后图集不可见）— 初始化时序类 bug 群。
3. #76 "TileMapDual not showing up on exported builds"（+ #53 Windows 导出、#35/#59 Web 导出）— 导出环境失效群。
4. #45 "When randomly clicking tiles to draw, some tiles cannot be drawn… add a prompt or default" — 选中无 terrain 的瓦时静默失败（对应 `tile_cache.gd:47-55` 会回滚非法瓦），UX 无提示。
5. #55 "Function set_cells_terrain_connect doesn't work, only set_cell" — 原生地形批量 API 不兼容。
6. #61 "y sort seems broken"（+ #48、#37）— Y-sort 排序与显示层组合易错。
7. #32 "Automatically composite tiles"（19 条讨论）— 请求多层自动合成，说明多层方案是公认痛点。
8. #34/#11 "DirectionalLight2D seems to be incompatible / Strange artifacts when using directional lighting" — ghost 材质链与光照的兼容问题。

**非正方形瓦/等距**：支持**等距**（ISO GridShape 一层 4 角，`display.gd:28-33`；示例 Isometric.tscn + `docs/reference_tileset_isometric.svg` 手绘模板 + TileCropper 工具）与**六角**（v5 新增，2 层 3 角；示例 Hexagonal.tscn、AllShapes.tscn 含 Hex Hori/Vert 节点）。半偏移方形（HALF_OFF_SQUARE，即三角网格）也支持。矩形瓦片不在 Godot tile_shape 枚举内，未取证。legacy 版仅 square/iso（README）。

**孤立单格形态**：世界格单格设为地形 1 时，它周围的 4 个显示瓦分别命中 code 1/2/4/8（四角只有一个 1），拼起来是**围绕该世界格中心的菱形**（旋转 45° 的正方形，四条边中点与世界格边中点重合）。此为 3.3 节表的直接推论（代码无特判，纯查表结果）。

**半格偏移的副作用**：
- 显示瓦中心对准世界格**角点**，像素对齐、瓦对齐逻辑均要按世界格算（拾取吸附世界格，`cursor_dual.gd:26`）。
- 碰撞放显示层则物理体半格错位 + 缝隙边界（#68）；逻辑/显示两套图集的方案由此而来。
- Y-sort 需要把 Display 容器与角色放入同一排序环境，易出层级 bug（#61/#48/#37）。
- 地图外圈显示瓦依赖越界探测，纯空区域虽自动擦除，但显示网格的有效包围盒比世界大 1 格。


---

## 未取证 / 存疑

1. **Oskar Stålberg 2022 推文串原文**：x.com 在本网络不可达，仅有 README 引用的链接与二手转述（README.md References 节、jess README）。
2. **DG Dilettante 的视频与仓库**：未尝试成功（YouTube 不可达；任务书注明可跳过）。
3. **jess::codes 博文正文**（jess.codes/blog）：连接超时；已用其 GitHub 仓库 README 替代取证。
4. **「(W+1)×(H+1) 显示范围」的边界细节**：显示瓦活跃范围多一圈是从 `display_layer.gd:79-84` 传播路径推得的几何结论，代码中没有显式的 (W+1)×(H+1) 数据结构（显示层就是普通 TileMapLayer 稀疏存储）——属于「代码事实 + 推导」，非直接数据结构。
5. **孤立单格 = 菱形**：是从 16 瓦查表严格推出的运行结果（代码无特判），未运行插件截图验证。
6. **`_update_cells` 是否在编辑器与运行时都会被 Godot 调用**：虚方法存在性与语义取自官方文档（"Called when this TileMapLayer's cells need an internal update"），但「编辑器画格必经此路径」是从代码注释（`tile_map_dual.gd:173`）+ 文档推断的组合结论；Godot 4.4 以下走轮询 + xor 兜底。
7. **多 atlas 混用同一 terrain id 的具体表现**：README 只说 "with a few quirks"，未逐条验证 quirk 清单。
8. **矩形瓦片支持**：Godot 无 TILE_SHAPE_RECTANGLE，故无从谈起；插件未声称支持。
9. **4b/套数计算的假设**：第 4 节的 C(N,2) 等计算是基于插件「每 atlas 一对过渡」机制的推算，插件本身未提供任何多地形套数公式。
