# B2 · Godot 瓦片地图/地形插件普查与业界绘制体验调研
> **归档注**：调研日期 2026-11-28 · 执行者 = GLM-5.3-Flash 只读调研子智能体 · 性质 = 一次性快照，产出后不再更新；正文逐字保留，星数等为 2026-11-28 快照值。
> 原始临时路径：`/tmp/lemon-tilemap-research/B2-godot-plugins-and-industry-survey.md`（同目录 json/html 抓取原始件按归档口径不收）。
> 五路调研总纲与索引：[2026-11-28-tilemap-authoring-research.md](./2026-11-28-tilemap-authoring-research.md)。


调研日期：2026-11-28。方法：Godot 资产库 API（`filter=` 参数，`q=` 参数实测无效）+ GitHub REST API（星数、issues）+ 浅克隆只读源码（Better Terrain）+ 官方文档（Tiled 1.12 / Unity 2D Tilemap Extras 3.1 / Godot 4 stable docs）。热度主指标 = GitHub stargazers_count（2026-11-28 取值）；**资产库 API 现已不暴露 download_count 字段**（`/api/asset/<id>` 返回体中无此字段，实测），故下载量列缺失。

按协调者中途调整：TileMapDual 由同事单独深读，本报告只在榜单与矩阵中列出（凭 README 可取证事实）；深读对象仅 Better Terrain 一个。

---

## 1. 普查榜（按 GitHub 星数降序）

排序依据：GitHub API `stargazers_count`，2026-11-28 经 `api.github.com` 在线取值。资产库「下载量」在线不可得（API 无字段）；「资产库」列给出 asset id 与登记的 Godot 版本。星数为快照值，会漂移。

| # | 名称 | 作者 | 链接 | Godot | 星数 | 资产库 | 一句话定位 |
|---|---|---|---|---|---|---|---|
| 1 | SmartShape2D | SirRamEsq | https://github.com/SirRamEsq/SmartShape2D | 4.x | 1762 | —（未在瓦片类目检索命中） | **非瓦片栅格**的 2D 地形工具（路径→带过渡的条带网格），邻类参照 |
| 2 | TileMapDual | pablogila | https://github.com/pablogila/TileMapDual | 4.4 | 1326 | id3877 | 自动双网格（dual-grid）TileMapLayer：47 瓦 → 15 瓦，实时过渡（**同事深读，此处仅列**） |
| 3 | godot-tiled-importer | vnen | https://github.com/vnen/godot-tiled-importer | 3.x | 900 | （老版） | Tiled 地图/瓦集导入器（2023-03 后无推送，属 Godot 3 时代生态件，非绘制工具） |
| 4 | **Better Terrain** | Portponky | https://github.com/Portponky/better-terrain | 4.3（另有 4.1/4.2 分册 id2954） | 752 | id1806 | Godot 4 内置地形系统的替换品：多地形、更强规则、可运行时调用（**本报告深读对象**） |
| 5 | dual-grid-tilemap-system-godot | jess-hammer | https://github.com/jess-hammer/dual-grid-tilemap-system-godot | 4.x (C#) | 631 | — | jess::codes 的双网格原始 C# 实现（TileMapDual README 引为来源之一） |
| 6 | YATI | Kiamo2 | https://github.com/Kiamo2/YATI | 4.3 | 303 | id1772 | 「又一个 Tiled 导入器」Godot 4 版（导入方向，非绘制） |
| 7 | Hexagon TileMapLayer | Zehir | https://github.com/Zehir/godot-hexagon-tile-map-layer | 4.4 | 92 | id3733 | 六边形 TileMapLayer 工具层：立方体坐标系 + A* 寻路 |
| 8 | autotiler | itsjavi | https://github.com/itsjavi/autotiler | —（网页应用，可导 Godot） | 88 | — | 47-blob 瓦集**生成器**应用（从少量底图生成整套 47 瓦模板） |
| 9 | AutoGrid | XLIVE99 | https://github.com/XLIVE99/AutoGrid | 3.x/4.x | 75 | — | GridMap（3D）autotile 系统 |
| 10 | terrain-autotiler / TileBitTools | dandeliondino | https://github.com/dandeliondino/terrain-autotiler · https://github.com/dandeliondino/tile_bit_tools | 4.1 | 68 / 65 | id1757（TileBitTools） | 「高级地形匹配算法 + autotile 模板/terrain bit 标注编辑器」——直指设置成本痛点 |
| 11 | GodotNode2Tile | QJPG | https://github.com/QJPG/GodotNode2Tile | 4.2 | 68 | id2873 | Crocotile 风格的 3D 化瓦片关卡编辑器 |

另有一批**小体量但直指「绘制体验」**的插件（星数低、热度弱，但选题与 Lemon 相关，值得知晓）：EZ Tiles（renevanderark，10★，"Easy Tile Drawing"）、TileSet Clipboard（Patou，6★，瓦集编辑器高级复制粘贴）、Tile Pattern Editor（Quackenhausen，5★，图案保存/加载）、5-Tile Dual-Grid AutoTiler（laffcat，8★，双网格随机化）、Blobsmith Autotile Wirer（leobaray，4★，**预接线**的 47-blob/16 瓦免费素材）、PentaTile（Shilo，2★，"Just paint your tiles. Intuitive Godot autotiling"）、bottled-up-tilemap（Dark-Peace，20★，Godot 3 时代"最全"瓦图插件）、nklbdev/godot-enchanced-tile-map-editor（22★，Godot 3.5）。RPG Maker 资产转换类：newold3/AutotileEditor（34★）、leezh/autotile（30★，支持 RPG Maker autotile 素材）、jumpravs/autotile-converter（17★）——侧面印证「RPG Maker 素材生态」的引力。

> 佐证注：资产库 `filter=tilemap&godot_version=4.4` 仅命中 13 条，`filter=autotile` 命中 3 条——Godot 4 的瓦片绘制增强生态明显比 Godot 3 时代收缩（内置地形集吸收了大部分需求），头部活跃项目集中在**双网格**与**内置地形替换**两条线上。

---

## 2. 深读：Better Terrain（唯一深读对象）

来源：浅克隆 `main`（2026-11-28），`/tmp/lemon-research-plugin-Ckj02e/better-terrain`（只读，未执行任何文件）；README + `BetterTerrain.gd`（1160 行）+ `BetterTerrainData.gd`（598 行）+ `editor/Dock.gd`（948 行）+ `editor/TileView.gd`（899 行）+ `editor/TerrainUndo.gd`（190 行）。许可证 Unlicense。资产库版本 1.1（Godot 4.3，id1806），另有 4.1/4.2 维护分支。

### a. 痛点与核心交互

痛点（README 原文，§Why）：

> "Godot 4 has a terrain system built-in to its tilemap node. This system has some tricky behaviors and is tailored towards a very specific usage of tilemaps... It's also quite slow, and the API is difficult to use at runtime."

即：内置地形集（1）行为怪、为特定用法定制；（2）慢；（3）运行时 API 难用；（4）Godot 3 autotile 被砍后留下功能空白（黑名单、更自由规则）。

核心交互（README §Usage + Dock.gd/TileView.gd 代码取证），**四步画起来**：
1. 装插件启用 → 选中 TileMapLayer 节点出现「Terrains」dock（README L25）；
2. dock 左侧「Add」建地形：名字 + 颜色 + 类型（Match tiles / Match vertices / Category / Decoration）+ 可选图标（README L29-34；`add_terrain()` 签名 `BetterTerrain.gd` L437）；
3. dock 右侧瓦集视图里给每瓦**点选归属地形**（PaintType 工具）并**在瓦的边缘/角上拖拽刷出「该边允许接哪些地形」**（PaintTerrain 工具；`TileView.gd` `for side in range(16)` 按 16 个 peering 位操作，L723）；
4. 回场景画：笔/线/矩形/填桶（README L36-39），右键擦除，Ctrl+点击吸管取地形（`Dock.gd` L705-709），Replace 模式切换「覆盖画/只画空处」（L657），还能选随机化程度（shuffle_random）与对称方式（paint_symmetry）。

细节加分项（代码取证）：线/矩形在**松开鼠标时才提交**并整段入撤销栈（`Dock.gd` L663-696）；笔刷笔画用 `MERGE_ALL` 合并为一个撤销动作并按笔画计数命名（L742）；填桶是限定在 `get_used_rect()` 内的洪水填充（L171-192）；场景预览 overlay 超过 `MAX_CANVAS_RENDER_TILES = 1500` 瓦时降级显示防编辑器卡顿（L9, L608, L629）。

### b. 自动图块算法族与多地形

代码定位（`BetterTerrain.gd`）：
- **MATCH_TILES**（L38, L301-320）：等价于 47-blob / 3×3 minimal 家族的**泛化评分制**。每瓦存一张「peering 位 → 允许相邻的地形索引白名单」；solver 对每个候选瓦打分：匹配的 peering 位 +3，不匹配 -10（Decoration 场景 -2000），取最高分；同分者按权重随机（`_weighted_selection_seeded`，L295-298，`rng.seed = hash(coord)` 保证同一格结果稳定）。评分制而非严格查表 ⇒ **缺瓦时优雅降级**（不会画不出来，只会选次优瓦）。
- **MATCH_VERTICES**（L39, L336-355）：2×2 / wang 式顶点分析。`_probe` 检查该顶点关联的邻格地形，一致则取之，不一致则取「去掉自身后编号最小者」（L323-333）——即顶点归属由地形列表顺序决定。
- **CATEGORY**（L40）：不落瓦的辅助类型，地形可声明「我属于哪些 category、可与哪些 category 相邻」，实现**多地形自定义邻接矩阵**（L437-456；README L33）。
- **DECORATION**（L41）：唯一一个、恒在列表末尾；其瓦视同空格，专用于在其他地形边缘补充装饰（README L34；求解时带 `apply_empty_probability`，权重 < 1 时按概率直接留空，L276-281）。
- **对称性自动展开**（L161-177）：每瓦可声明 MIRROR/FLIP/REFLECT/旋转型/ALL 等 9 种对称（enum L51-61），cache 构建时枚举对称像、验证 peering 在该变换下不变才计入，并把 `probability / symmetry_order` 归一化——美术只画一份，翻转/旋转变体自动参与随机。
- 形状支持：`BetterTerrainData.gd` 按 `ts.tile_shape` 分派 peering 位表，取证到 SQUARE/HALF_OFFSET_SQUARE/ISOMETRIC 专用表（L10-11, L65-73, L481-483），README 提及改形状后出「Clean data」按钮清理不合法 peering（README L44，如改成六边形）。

与 TileMapDual 对比口径：Better Terrain 是**在单网格上、每瓦白名单评分**的「47-blob 泛化」路线，TileMapDual 是**双网格 16 态**路线（15 瓦）。前者表达力上限高（多地形、category 规则），设置成本高；后者素材少（15 瓦、对称可再降到 6 瓦的生成法），表达力受双网格模型限制、多地形靠多图层（TileMapDual README §Multiple terrains）。

### c. 地形集设置成本

- **手动标注内容**：每瓦 1 次归属（点一下）+ 每瓦最多 16 个 peering 位上「允许接哪些地形」的刷选（拖拽）。**没有模板图识别、没有一键接线**。
- **加速器**（代码取证）：瓦集视图内 Ctrl+C/Ctrl+X/Ctrl+V 复制/剪切/粘贴 peering 配置，粘贴是「暂存 → 跟随鼠标 → 点击落位」的 staged paste（`TileView.gd` L620-628, L701-746）；对称性随粘贴一并复制（L733-737）。README 视频列表（4 部教程）亦说明作者认为设置流程需要教学。
- 对照：Godot 4 内置要求在 TileSet 编辑器里逐瓦选地形 ID 再逐位设 peering bits（官方文档见 §3 Godot 节），**连复制粘贴都没有**——这正是 dandeliondino/TileBitTools（65★）存在的理由："A Godot 4 plugin for autotile templates and terrain bit editing"。
- 撤销保护：peering/类型/对称的每次修改都有 restore point（`TerrainUndo.gd` `create_peering_restore_point*` 三个粒度，L61-141）。

### d. 每瓦附加数据

- **不另造数据模型**：全部复用 Godot `TileData`——碰撞/导航/自定义数据层照用内置 TileSet 编辑器；Better Terrain 只往 `TileData`/`TileSet` 的**自定义 metadata**（键 `_better_terrain`，L22）里存地形归属与 peering 白名单。
- 概率：直接采用 Godot 瓦自带的 `probability` 属性参与加权随机（L164, L174, L276）；动画瓦走 TileSetAtlasSource 原生动画，cache 对 alternative tile 一并收录（L136-138）。z/层级：靠多 TileMapLayer（dock 内置上移/下移/高亮层工具，`Dock.gd` L37-39, L925-942）。

### e. 口碑亮点与代表性抱怨（issues 取证）

亮点（issue #106 原文，作者为用户 roguelike 开发者）：

> "It's really working great and is way more reliable and fastet than default Godot terrains, for sure."（256×256 程序化地图场景）

抱怨/局限（issues 按评论数排序取证）：
- 性能天花板：#106（open）"[Performance] Compute shaders implementation discussion"——「with larger surfaces, BetterTerrain can become quite slow」，希望 GPU 化；solver 是 GDScript CPU 逐格评分。
- 表达力缺口：#127（open）"SUGGESTION: Allow for blacklisting tiles / categories, when defining peer connections, like in Godot 3"——「Godot 3 的 terrain 系统允许黑名单式连接……这个插件 ALMOST perfect，但没有黑名单」。白名单模型的**设置成本**是其直接后果。
- 生态维护事件：#86 "TileMap is deprecated in Godot 4.3"（15 评论，已随 1.x 迁移到 TileMapLayer 收口）；#11 "Terrains don't always save/persist"（16 评论，元数据持久化 bug 史）；#148 Godot 4.7.1 需重启编辑器才能加载。

### f. 局限清单

- 大面积更新慢（GDScript CPU 评分，#106）；场景预览 1500 瓦封顶（性能保护，代码 L9）。
- 每瓦 peering 手标 ⇒ 素材一多设置成本线性涨；无黑名单（#127）。
- 场景内没有选区复制粘贴工具（工具仅笔/线/矩形/填桶 + 瓦集视图内选区，README L36-39）。
- 形状：方形/半偏移/等距有专用 peering 表；六边形走通用路径（README 称支持，#13 系列 issue 持续打磨）。
- 运行时改图需手动两段式（`set_cell(s)` 后必须 `update_terrain_cells(..., and_surrounding_cells)`，README L50-62）——为性能留的控制点，但比 TileMapDual 的「实时自动」多一步心智负担。

---

## 3. 其它产品速览

### Godot 4 内置地形集（对照组基准，官方文档在线取证）
来源：https://docs.godotengine.org/en/stable/tutorials/2d/using_tilesets.html 与 /using_tilemaps.html。
- 模型：terrains 分组为 terrain sets，每集三选一匹配模式 **Match Corners and Sides / Match Corners / Match Sides**，官方明说对应 Godot 3 的 3×3 / 2×2 / 3×3 minimal，且「与 Tiled 类似」。
- 一块地形瓦可声明**多个地形**（支持任意地形间过渡），这是相对 Godot 3 autotile 的核心升级。
- 设置：TileSet 编辑器里逐瓦选 terrain set ID / terrain ID，再逐位设 **Terrain Peering Bits**（-1 表示空）。**无模板识别、无批量刷选**（这正是 Better Terrain / TileBitTools 的生存空间）。
- 画笔：Paint（Shift 画线、Ctrl+Shift 矩形、Ctrl 吸管）、Line / Rectangle / Bucket Fill / Picker 工具齐全；另有 **scattering 随机散布**与 **patterns 图案库**（保存/加载摆好的瓦片组合）；选区支持 Ctrl+C/V 复制粘贴。
- 评价口径：工具箱完备度业界第一梯队，但**地形集标注全手点**，是社区 REPLACEMENT 插件频出的直接原因。

### Tiled 1.12（官方文档在线取证：/manual/editing-tile-layers/、/manual/terrain/、/manual/editing-tilesets/）
- **Terrain Sets 三型**：Corner Set（2 地形全套 16 瓦）、Edge Set（16 瓦）、Mixed Set（全套 256 瓦，**47-tile blob 属于其缩减集**）；一个 set 最多 254 个地形；由 0.9 的 terrain 与 1.1 的 Wang tiles 在 1.5 统一而来。
- **Terrain Brush**：画语义自动选瓦并**自动修正邻格**；跨未定义过渡时自动插中间地形（官方示例：dirt→cobblestone 无直连，先插 sand 过渡，「Neat!」）。
- 标注体验：瓦集编辑器里选地形后**在瓦的角/边区域拖拽涂抹**（角集只能涂角、边集只能涂边）；**Patterns 视图**高亮整套组合中尚缺的 pattern——「查缺补漏」是 Tiled 独有的标注辅助。
- 工具矩阵最全：Stamp Brush（Shift 画线、Ctrl+Shift 椭圆、右键现场采集印章）、Random Mode（骰子，按印章出现频次 + 每瓦 probability 加权）、**Terrain Fill Mode**（Stamp/Bucket/Shape Fill 三工具都带，随机但保证邻接正确）、Bucket Fill（Shift 填选区）、Shape Fill（矩形/椭圆，Shift 正形、Alt 居中）、Eraser（Shift 跨层擦）、选择三件套（矩形 / 魔棒 / 同瓦全选，Shift 加选 Ctrl 减选）、印章快捷位 **Ctrl+1..9 存 / 1..9 取**、印章 X/Y 翻转 Z/Shift+Z 旋转。
- 每瓦数据：**Tile Collision Editor**（多形状 + 形状级 custom property，可在地图上叠加显示校对）、**Tile Animation Editor**（拖帧、逐帧时长、实时预览）、每瓦 probability、tile transformation（地形系统内的旋转/翻转变体）。
- 撤销/概率/装饰：概率 0.01 的灌木自动稀疏散布是官方教程案例；概率 0 可让瓦「仅参与约束计算、不被自动选中」——巧思。

### Unity 2D Tilemap + Tilemap Extras（官方文档在线取证：docs.unity3d.com @3.1.3 + 2d-extras README）
- 模型不同：Unity 没有「地形集」，是 **ScriptableTile 规则求值**——Rule Tile 每条规则一个 3×3 邻域（每格 Don't Care / This / Not This），规则有序、从上到下首个命中生效（官方建议最常用规则放最上）。Rule 变换规则：Fixed / Rotated（失败则转 90° 重试）/ Mirror XY——**旋转镜像由规则系统自动尝试**。
- 规则产物三型 Output：Fixed（单 sprite）/ Random（多 sprite + Perlin Noise 因子 + Shuffle 随机变换）/ Animation（多 sprite + MinSpeed/MaxSpeed）。Hex / Isometric 各有专用 RuleTile 子类；Rule Override Tile / Advanced Rule Override Tile 换皮不换规则。
- 画笔（Brush 下拉）：默认 + Line / Random / Group（按 Gap/Limit 拾取成组瓦）/ GameObject / Prefab(+Random)；2d-extras 老仓库另有 TintBrush（逐格着色）/TintBrushSmooth、Coordinate 预览笔刷。**「9-slice 笔刷」未在 Tilemap Extras 官方文档中找到**（未取证；最接近的是 Terrain/Pipeline Tile：按正交+对角邻接自动选 sprite）。
- 每瓦数据：Tile.ColliderType（每瓦碰撞）+ 每层一个 Tilemap 组件（层级天然多层）+ GridInformation（按坐标存键值）+ Animated/Random Tile。
- 撤销/复制：标准编辑器撤销；Palette 选区框选复制。Terrain 类 Tile（Terrain Tile 同为 Rule Tile 家族）画大块时逐格求值出边角——效果近似 9-slice 笔刷但无专用工具。

### RPG Maker MZ/MV（**未在线取证**，凭既有知识，fandom wiki 403 拒抓）
- A1：动画水面 autotile（海/深水/瀑布带帧动画）；A2：地面 autotile（草/土等，2×2 过渡 + 整块样式）；A3：建筑 autotile（墙/屋顶，边匹配、无动画）；A4：墙/栅栏类 autotile（边匹配 + 额外造型行）；A5：普通无自动规则的瓦。素材按**固定模板排版**放进对应槽位即被识别——「模板式设置成本」业界最低，代价是表达力锁死在引擎预设规则族内。
- 画笔：3×3 自动画笔（点哪都自动接边）、阴影笔（独立影子层）、矩形/填桶；右键采集。
- 每瓦数据：四方向通行位、台面（counter）位、**层级/优先级**（于角色之上/之下）、地形标签（触发效果用）。
- 生态旁证：Godot 侧 newold3/AutotileEditor（34★）"Convert tilesets, autotiles and autotiles animated from RPG Maker"、leezh/autotile（30★）"Adds support for RPG Maker's Autotile tilesets"——RPG Maker 素材模板格式事实上是资产流通的通用语之一。

### 其它（未在线取证，凭既有知识，一笔带过）
- **GameMaker**：房间编辑器内置 autotile（47-blob 模板为主），画笔实时接边，配套「tile brush」可存图案；无多地形集概念，跨地形过渡需手工模板。
- **Cocos Creator**：内置 Tiled 地图组件为主（导入 .tmx），自带绘制体验弱于 Tiled 本体；多依赖插件或外部 Tiled 工作流。

---

## 4. 横向特性矩阵

图例：✔ 具备（在线取证）；✘ 不具备/未实现；? 未取证或不确定。行内括号为备注。RPG Maker MZ 行整体未在线取证（凭既有知识预填，问号偏多）。

| 特性 →<br>产品 ↓ | 地形笔刷（画语义自动选瓦） | 画线 | 矩形 | 填桶 | 吸管 | 图案/随机笔刷 | 9-slice/3×3 大块边角自动 | 旋转/翻转 | 选区复制粘贴 | 笔画级撤销 | 每瓦碰撞/层级/标签 | 动画瓦 | 地形集一键设置 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| **Godot 4 内置地形集** | ✔ | ✔ | ✔ | ✔ | ✔ | ✔（patterns+scatter） | ✔（画矩形自动边角） | ? | ✔（选区 Ctrl+C/V） | ✔ | ✔（TileData 各层+custom data） | ✔（atlas 动画） | ✘（逐位手点 peering bits） |
| **Better Terrain** | ✔（4 类地形） | ✔ | ✔ | ✔（限 used_rect 内） | ✔（Ctrl+点击） | ✔（加权随机+按坐标种子） | ✔ | ✔（9 种对称自动展开） | ✘（场景层无选区；瓦集视图内可复制粘贴 peering） | ✔（笔画 MERGE_ALL） | ✔（委托 Godot TileData） | ✔（经 Godot） | ✘（逐瓦刷 peering，可复制粘贴加速） |
| **TileMapDual** | ✔（画满瓦/空瓦即实时过渡） | ✔（内置画笔） | ✔（内置画笔） | ✔（内置画笔） | ✔（内置画笔） | ? | ✔（双网格天然圆角过渡） | ? | ✔（内置选区） | ✔（内置撤销） | ◐（README 建议独立 world-tiles 图承载碰撞/寻路；显示瓦与逻辑瓦分表） | ? | ◐（标准 15 瓦模板布局自动识别；非标准布局手动指定地形；不支持 alternative tiles） |
| **Unity Tilemap + Extras** | ✔（以 RuleTile/Terrain Tile 形式，无统一地形选择器） | ✔（Line Brush / Shift） | ?（无矩形笔刷取证） | ?（无填桶笔刷取证） | ?（Palette 吸管未取证） | ✔（Random Brush + 规则 Random Output） | ✔（Rule 逐格求值出边角；专用 9-slice 笔刷未找到） | ✔（规则 Rotated/Mirror + Shuffle） | ✔（Palette 选区） | ✔ | ✔（ColliderType/GridInformation/多层 Tilemap） | ✔（Animated Tile/规则 Animation） | ✘（手编 3×3 规则；模板图未取证） |
| **Tiled 1.12** | ✔（Terrain Brush，自动修邻格+插过渡） | ✔（Shift） | ✔（Shape Fill） | ✔（Bucket + Terrain Fill Mode） | ✔（右键采集印章） | ✔（Random Mode + Tile Stamps 库） | ✔ | ✔（印章 X/Y/Z + tile transformations） | ✔（矩形/魔棒/同瓦选择 + Ctrl+1..9 印章） | ✔ | ✔（碰撞编辑器+custom properties+图层） | ✔（动画编辑器+实时预览） | ✘（逐瓦涂角/边；Patterns 视图查缺辅助） |
| **RPG Maker MZ（未在线取证）** | ✔（A1–A4 模板 autotile） | ? | ✔ | ✔ | ✔（右键采集） | ? | ✔（3×3 画笔） | ? | ? | ✔（历史窗口） | ✔（通行/层级/地形标签） | ✔（A1 水动画） | ✔（固定模板排版即用） |

注：「9-slice/3×3 大块边角自动」指画一个大矩形/大块区域时，四角/边缘自动换成对应过渡瓦。TileMapDual 行打分基于其 README 可取证事实（标准模板布局自动识别、alternative tiles 不支持、碰撞建议分表），其余标 ?。

---

## 5. 「最受欢迎的绘制体验模式」Top 10 与五条建议

### Top 10 模式（每条一句话 + 证据）

1. **作者画语义、系统选瓦**——地形笔刷是所有头部工具的共同核心（Tiled Terrain Brush /manual/terrain/；Godot terrains /using_tilesets.html；Better Terrain dock；Unity Rule Tile 逐格求值；RPG Maker autotile）。
2. **评分制 solver 优于严格查表**：候选打分（匹配 +3 / 不匹配 -10）+ 同分加权随机，缺瓦时优雅降级而不是画不出来——Better Terrain `BetterTerrain.gd` L301-320 的做法。
3. **标注体验 = 拖刷位域 + 复制粘贴 + 缺口可视化**：Tiled 在角/边上直接涂色、Patterns 视图高亮缺失组合（/manual/terrain/）；Better Terrain peering 刷选 + Ctrl+C/V（TileView.gd L657-666）；TileMapDual 干脆规定标准 15 瓦模板布局让「识别」替代「标注」（README Basic usage）。设置成本是采用率的分水岭。
4. **工具箱六件套**：笔 / 线 / 矩形 / 填桶 / 吸管 / 右键擦除，线与矩形可用修饰键从笔刷直接滑出——Godot（Shift 线、Ctrl+Shift 矩形、Ctrl 吸管，/using_tilemaps.html）、Tiled（Stamp + Shift）、Better Terrain（Dock.gd L717-721）三家完全一致。
5. **笔画级撤销 + 大操作整段提交**：一笔 = 一个撤销单元，线/矩形在松开鼠标时整体入栈，填桶只快照受影响区及其外扩一圈——Better Terrain `TerrainUndo.gd`（widen/restore point，L9-53）+ `Dock.gd` L742（MERGE_ALL）。
6. **随机化是一等公民且要稳定**：骰子随机笔刷（Tiled Random Mode）、散布（Godot scattering）、规则级 Random Output（Unity）、按坐标哈希做种子让同一格刷新后不跳变（Better Terrain `hash(coord)` 种子，L295-298）。
7. **对称/旋转变体自动展开**：美术只画一份，镜像/旋转变体由系统生成并参与随机，概率自动归一化——Better Terrain SymmetryType（enum L51-61 + 展开逻辑 L161-177）；Unity 规则 Rotated/Mirror 重试；Tiled tile transformations。
8. **低概率装饰自动稀疏化**：每瓦 probability 权重参与自动选择，0.01 灌木 vs 1.0 草地、0 = 只参与约束不被选中——Tiled 官方教程案例（/manual/terrain/ §Probability）；Better Terrain decoration 的 empty-probability（L276-281）。
9. **图案/印章库把「好构图」变成可复用资产**：选区即印章，Ctrl+1..9 热存热取（Tiled Managing Tile Stamps）；图案库保存/加载摆好的组合（Godot patterns）；Unity Palette 选区复制。这是超越单瓦效率的「构图级」效率模式。
10. **编辑器与运行时共用同一套地形 API**：程序化生成与人工绘制走同一条「set 语义 → update 求解」通路——Better Terrain `set_cells` + `update_terrain_cells`（README L50-62，dock 本身即用该 API 实现）；Godot terrains 同理；Unity RuleTile 运行时求值。procgen 友好度直接决定插件能否进游戏工作流。

另注：双网格（15 瓦、对称可缩到 6 瓦、圆角天然正确）是当前 Godot 社区热度最高的**素材侧减负**模式（TileMapDual 1326★、jess::codes 631★，README 引 Oskar Stålberg），与第 2/3 条是「算法减负 vs 素材减负」两条互补路线——同事深读报告展开，此处只列模式。

### 若只能对一个从零设计的瓦片编辑器提 5 条建议

1. **语义层与瓦片层彻底分离**：作者永远只画「地形名」，由评分制 solver（带概率加权、同分随机、缺瓦降级）选具体瓦；地形间过渡表（多地形集/类别）做成数据而非代码。证据：模式 1/2 的全行业收敛。
2. **把地形集标注成本做成「秒级」**：支持按边/角拖刷标注 + 瓦间复制粘贴 + 标准模板图自动识别（三选一或叠加）+ 缺口视图提示还缺哪些组合。证据：模式 3；Godot 内置的反例（逐位手点）直接催生了 Better Terrain（752★）与 TileBitTools（65★）两个替代品。
3. **工具箱与撤销对齐行业公约数**：笔/线/矩形/填桶/吸管/右键擦除 + 修饰键滑出线/矩形 + 笔画级撤销（线/矩形松手整段提交、填桶只快照受影响区外扩一圈）。证据：模式 4/5 三家一致。
4. **随机、对称、装饰三种「变化」内建**：每瓦概率权重、按坐标种子稳定随机、镜像/旋转变体自动展开、低概率装饰瓦自动稀疏散布。证据：模式 6/7/8。
5. **每瓦附加数据（碰撞/动画/标签/自定义数据）内聚在瓦集编辑器一处，且编辑与运行时共用同一数据与 API**：分层（z）用多图层而不是每瓦 z 值；程序化生成走与画笔相同的「写语义 → 求解」函数。证据：模式 10 + Tiled 碰撞/动画编辑器、Godot TileData 各层、RPG Maker 通行/层级/地形标签。

---

## 未取证 / 存疑（凭记忆或推断，逐项列出）

1. **RPG Maker MZ/MV 一节全部内容**（A1–A5 语义、3×3 画笔、阴影笔、通行/层级/地形标签）：fandom wiki 403、官方手册未取得，整节凭既有知识写成，矩阵中该行多个 ?。
2. **GameMaker / Cocos Creator 两段**：完全凭既有知识，未在线取证。
3. **Unity「9-slice 笔刷」**：未在 Tilemap Extras 官方文档/2d-extras README 中找到对应物；疑为任务简报中的提法与实际产品有出入（最接近概念是 Terrain/Pipeline Tile 的逐格求值）。矩阵按「未找到专用笔刷」处理。
4. **矩阵中全部 ？ 单元格**：Godot 内置画笔的旋转/翻转快捷键、TileMapDual 的随机行为与动画瓦支持、Unity 矩形/填桶/吸管笔刷、RPG Maker 多项——均未逐项取证。
5. **资产库下载量**：官方 API 已无该字段（实测 `/api/asset/<id>` 响应），网页端为客户端渲染无直连接口——「资产库热度」只能以「登记存在 + 版本新近度」间接反映，榜单排序完全依据 GitHub 星数。
6. **SmartShape2D / AutoGrid / itsjavi/autotiler 的 Godot 版本支持范围**：未逐一打开其文档核实，榜单中该列留空或写「4.x」仅凭仓库印象，属弱取证。
7. **Better Terrain 六边形支持成熟度**：README 声称支持、`BetterTerrainData.gd` 取证到方形/半偏移/等距专用表，六边形走通用路径但未跑过其实际行为——「成熟度」判断存疑。
8. **星数为单日快照**（2026-11-28），且 GitHub 未登录限流下个别仓库取值顺序有 sleep 1s 间隔，不存在追星失真，但数字本身会随时间漂移。
