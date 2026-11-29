# 瓦片地图创作体验升级 · 调研总纲（M14 批⓪）

> **性质**：一次性调研快照（2026-11-28），产出后不再更新。只读零改动——五路并行（GLM-5.3-Flash 只读调研子智能体执行、总工汇总），未构建、未跑测试、无 git 写操作；详细报告当日归档（见 §2 索引表）。
> **拍板**：五个决策点 D1–D5 用户 2026-11-28 当日拍板「按推荐」（§7）；权威文本 = [ADR-029](../ADR/ADR-029-Dual-Grid-Terrain-Layers-And-Sheet-Tilesets.md)，实施计划 = [M14.md](../Plans/M14/M14.md)，批⓪ = [设计定形与 spike](../Plans/M14/2026-11-28-b0-design-and-spike.md)。

## 1. 起因

用户审 M12 后指出与预期有差距——缺「导入一张图集」的整图瓦片集能力（一张图 + 网格参数就该是瓦片库，而不是一瓦一张 PNG）；随后要求对标 Godot 插件 **TileMapDual**（双网格 dual-grid，16 瓦实现平滑地形过渡）综合升级 tilemap。当日组织五路只读调研：两路对外（TileMapDual 深读、Godot 内置编辑器 + 业界普查），两路对内（编辑器 UX 审计、引擎数据面审计），一路总纲（本文）。

## 2. 详细报告索引表

原文超 ~30KB 的 A、C2 按 `docs/README.md` 拆分口径各拆两份（互链见各档归档注），故五路 = 七档：

| 编号 | 调研对象 | 归档文件 | 一句话结论 |
|---|---|---|---|
| A（之一） | TileMapDual 双网格：算法与实现 | [2026-11-28-tilemap-research-a1-dual-grid-mechanism.md](./2026-11-28-tilemap-research-a1-dual-grid-mechanism.md) | 四角编码 16 例、对角结构上无歧义、增量闭包固定 4 格；「素材索引 = 四角位编码」一张常量表三用（§2–§3、§9–§10） |
| A（之二） | TileMapDual：作者体验、边界与未取证 | [2026-11-28-tilemap-research-a2-dual-grid-authoring.md](./2026-11-28-tilemap-research-a2-dual-grid-authoring.md) | 插件自身零绘制工具、多地形靠手工叠层；「好用」= 拖入 4×4 图集后 4 步 1 次点击自动写好 terrain set 与 16 瓦规则（§5b、§7、§8） |
| B1 | Godot 4 内置瓦片地图编辑器 | [2026-11-28-tilemap-research-b1-godot-builtin-tilemap-editor.md](./2026-11-28-tilemap-research-b1-godot-builtin-tilemap-editor.md) | 六工具 + 修饰键滑出线/矩形 + 选区复制粘贴 + 笔画级撤销的交互全集；地形集三匹配模式与逐瓦手点 peering bits 之苦（§1–§4、§7） |
| B2 | Godot 插件普查与业界绘制体验 | [2026-11-28-tilemap-research-b2-godot-plugins-and-industry-survey.md](./2026-11-28-tilemap-research-b2-godot-plugins-and-industry-survey.md) | 头部工具（Godot/Tiled/Better Terrain/Unity/RPG Maker）公约数 = 作者画语义、系统选瓦；地形集设置成本是采用率分水岭（§1–§5） |
| C1 | Lemon 编辑器瓦片地图 UX 审计 | [2026-11-28-tilemap-research-c1-editor-ux-audit.md](./2026-11-28-tilemap-research-c1-editor-ux-audit.md) | 工具箱比预想全（笔/矩形/填桶/吸管/橡皮/笔画 Undo 已有），缺快捷键、直线工具项、幽灵预览、选区复制粘贴；美术管线离线（§1–§2、§5、§8） |
| C2（之一） | Lemon 引擎数据面与自动瓦机制 | [2026-11-28-tilemap-research-c2a-engine-data-autotile.md](./2026-11-28-tilemap-research-c2a-engine-data-autotile.md) | 47 类规则全链：一层一 autotile 组、maskToTile[256] 只能生成器产出、存档 = 具体瓦下标装载不重算、异组互视为断开（§2–§4） |
| C2（之二） | Lemon 引擎渲染、约束、性能与债务 | [2026-11-28-tilemap-research-c2b-render-constraints-perf.md](./2026-11-28-tilemap-research-c2b-render-constraints-perf.md) | chunk 烘焙位置在烘焙期算死（加常数偏移可行）、StateHash/SDK/格式约束全集、多层成本基线与双网格显示格增量估算（§5–§11） |

## 3. 改变判断的五个事实

每条注明证据所在的详细报告与章节（引用编号见 §2）。

**① TileMapDual 自身零绘制工具。**画线/矩形/填桶/撤销全部复用 Godot 内置编辑器；它对编辑器的唯一贡献是拖入 4×4 图集后自动写好 terrain set 与 16 瓦规则——加节点 → 新建 TileSet → 拖 PNG → 点一次 Yes，共 4 步、1 次点击。它「好用」= 零配置 + 作者画的是地形不是瓦。（证据：A 之一 §5「编辑流」、A 之二 §5b-d「自动设置工具」、A 之二 §7「作者工作流」）

**② 它的多地形 = 手工叠层，无合成。**一种地形一个 TileMapDual 节点手工叠层（README 官方建议）；单层内混合角点按规则 trie 回退为背景；三地形交点无专门解（issue #32/#54/#77）；运行时笔刷只有单格画/擦。（证据：A 之一 §4「多地形」、A 之二 §5b-f/§8 缺口 2）

**③ Lemon 工具箱比预想全。**笔（拖画 Bresenham 防丢格）、矩形、填桶（4 邻域同值）、吸管（跨层取色）、橡皮（哨兵）、笔画级 Undo 已有；缺：瓦片工具快捷键（只有面板按钮）、两点直线工具项、落笔幽灵预览、选区复制粘贴、图案/随机笔刷、旋转翻转。（证据：C1 §2 工具矩阵、§5 SceneView 侧；C2 之二 §11(c)）

**④ 现有 47 类自动瓦作者今天实际用不上。**一层只能一个 autotile 组；256 项 maskToTile 只能生成器产出、无编辑 UI；存档 = 具体瓦下标，装载不重算，换表后已画的边不自动修；异组互相视为断开 → 两地形交界无过渡瓦；由瓦反推地形不可靠。（证据：C2 之一 §2.5/§2.6/§2.8/§3.1；C1 §1 步 5、§3）

**⑤ 业界公约数三家一致（Godot 内置 / Tiled / Better Terrain）。**作者画语义、系统选瓦；笔/线/矩形/填桶/吸管 + 修饰键滑出；笔画级撤销、线与矩形松手整段提交；按坐标哈希的稳定随机；地形集设置成本是采用率分水岭——Godot 内置逐位手点 peering bits 直接催生了 Better Terrain（752★）与 TileBitTools（65★）两个替代品。（证据：B1 §1–§4、§8；B2 §5 Top 10 模式 3/4/5 与建议 2/3）

## 4. 现状诊断（五条）

1. **美术管线离线**：无「新建 .tileset」入口；一瓦一张 PNG（债 G2）；maskToTile 只能脚本生成；tileset 资产编辑不入 Undo。（C1 §1 步 1/步 2/步 5/步 8）
2. **瓦是真值、地形只是隐含**：见事实④；UI 无地形笔与变体预览；引擎入口 `AutotilePaintGroup` 存在但无 UI 调用。（C2 之一 §2.4；C1 §3、§8②）
3. **多地形过渡无解**：见事实④——异组互视为断开，作者唯一绕法是分两层各用一套 tileset 叠放。（C2 之一 §2.8；C1 §3）
4. **工具可用性缺口**：见事实③——快捷键/直线/预览/复制粘贴缺失。（C1 §2、§5）
5. **每瓦数据只有 solid/group**：缺概率权重、标签、动画、层级。（C1 §1 数据模型前提；C2 之一 §4.1；对照 B1 §5 Godot TileData 属性层）

## 5. 业界参照速览

- **Godot 4 内置编辑器**（B1 §1–§4、§7；B2 §3 Godot 段）：六工具齐全（S/D/L/R/B/P/E 快捷键），Paint 上 Shift 画线、Ctrl+Shift 画矩形、Ctrl 吸管、右键擦除；多瓦 stamp 选区允许不连续，线/矩形/桶填对图案重复排列；随机瓦 + probability 权重 + scattering 散布。地形集三匹配模式（Match Corners and Sides / Corners / Sides，对应 Godot 3 的 3×3 / 2×2 / 3×3 minimal）；Connect/Path 两档绘制语义。最痛 = peering bits 逐瓦手点（官方自认 "quickly becomes tedious"），可视化涂刷也只是缓解。
- **Tiled 1.12**（B2 §3 Tiled 段）：terrain set 三型（Corner 16 瓦 / Edge 16 瓦 / Mixed 256 瓦，47-blob 属其缩减集）；Terrain Brush 画语义自动选瓦并**自动修正邻格**，跨未定义过渡自动插中间地形；Terrain Fill Mode 三工具全带；印章 Ctrl+1..9 热存热取；碰撞/动画编辑器 + 每瓦 probability（0 = 只参与约束不被选中）。
- **Better Terrain**（B2 §2）：Godot 4 内置地形的替换品（752★，Unlicense）；评分制 solver（匹配 +3 / 不匹配 −10，同分按坐标哈希加权随机）→ 缺瓦优雅降级；多地形/category 邻接矩阵、9 种对称自动展开；代价 = 每瓦 16 个 peering 位手刷白名单（可复制粘贴加速，无模板识别），大面积 GDScript CPU 评分慢（issue #106）、无黑名单（issue #127）。
- **TileMapDual**（A 全文；B2 §1 榜单 1326★）：双网格 16 瓦（对称可 6 瓦），47 → 15 的素材侧减负；圆角天然正确、对角无歧义、逻辑格干净；代价 = 显示层半格偏移 + 两层心智；多地形靠手工叠层（事实②）；MIT。
- **Unity Rule Tile**（B2 §3 Unity 段）：无地形集概念，ScriptableTile 规则求值——每规则一个 3×3 邻域（Don't Care / This / Not This）、有序首中；失败按 Fixed/Rotated/Mirror 自动重试；Output 三型（Fixed / Random+Perlin / Animation）；Brush 下拉 Line/Random/Group 等；每瓦 ColliderType + GridInformation + 多层 Tilemap。
- **RPG Maker MZ/MV**（B2 §3 RPG Maker 段；**凭记忆、未在线取证**，wiki 403）：A1–A5 五类槽位素材按固定模板排版即被识别——「模板式设置成本」业界最低，代价是表达力锁死在预设规则族；3×3 自动画笔、右键采集；每瓦四方向通行位 + 层级 + 地形标签。Godot 侧 RPG Maker 素材转换插件群（34★/30★）旁证其素材生态引力。

## 6. 升级总纲（四层）

| 层 | 内容 | 依据 |
|---|---|---|
| **资产层 = 整图导入、拖入即用** | 一张图 + 网格参数即瓦片库（勾销债 G2）；补「新建瓦片集」入口；识别标准 16 瓦布局自动建地形定义；瓦片集编辑进 Undo | 事实①③④；C1 §1 步 1/步 8、§8① |
| **地形层 = 画地形不画瓦** | 新增「地形层」：每格存地形 id；显示瓦不入档，烘焙时按四角查表派生；改一格只重算 4 个显示格（现为 3×3 = 9 格） | 事实①②④；A 之一 §3/§5；C2 之一 §2.4、之二 §5 |
| **工具层 = 对齐公约数** | 地形面板选地形直接画；快捷键；Shift 画线、Ctrl+Shift 画矩形、Ctrl 吸管；落笔前预览过渡；选区复制粘贴；两点直线 | 事实③⑤；B1 §1、§8；B2 §5 模式 4 |
| **运行时 = 结构不动** | 碰撞留在世界格、按地形是否阻挡；半格偏移只是烘焙期常数；旧档零漂移；SDK 增一个地形查询槽 | C2 之二 §5/§6/§7；C2 之一 §3.2 |

普通层（存瓦下标）继续用于手摆装饰；现有 47 类自动瓦冻结（不删、不扩展、不投入 UI）。

## 7. 拍板结果（D1–D5，2026-11-28）

| 决策点 | 决策 | 推荐 | 备选 | 结论 |
|---|---|---|---|---|
| D1 | 地形主干 | 双网格 16 瓦为地形主干；47 类自动瓦冻结 | 继续沿 47 类 blob 路线扩展多地形过渡 | **按推荐（2026-11-28）** |
| D2 | 多地形 | 地形栈：地形 id 格为真值，按等级排序，第 0 级满铺、上级透明底叠加，显示瓦按级派生 | 一种地形一层手工叠层（TileMapDual 现做法） | **按推荐（2026-11-28）** |
| D3 | 真值入档 | 地形 id 入场景档：新增「地形层」种类，layers[] 增量键、不升场景 schema 版本，旧档逐位零漂移 | 升 schema 版本（迁移链 +1 级）；以瓦为真值反推（C2 之一 §3.1 论证不可靠，否决） | **按推荐（2026-11-28）** |
| D4 | 开工方式 | 先做双网格 spike 截帧，用户确认观感后才开后续批 | 跳过 spike 直接开工 | **按推荐（2026-11-28）** |
| D5 | 首批工具 | 地形笔 + 快捷键/修饰键 + 过渡预览 + 选区复制粘贴；图案/随机笔刷、变体权重、动画瓦、每瓦标签进候选池（触发制） | 首批把图案/随机笔刷等一并做掉 | **按推荐（2026-11-28）** |

权威文本见 [ADR-029](../ADR/ADR-029-Dual-Grid-Terrain-Layers-And-Sheet-Tilesets.md) D1–D10。

## 8. 风险

- **观感**：直边贴格线（视觉区域 = 逻辑格）、凸角切斜角——16px 瓦切 8px；孤立单格呈菱形（50% 面积）或圆（约 78.5%）。整体适合有机地形、不适合硬边直角建筑。D4 spike（三风格 × 草-土-水）交用户确认（走查清单 N1–N7）。
- **素材**：需 16 瓦标准布局；手头 yami CC0 瓦片集不是该布局。起步可用 TileMapDual 仓库 MIT 模板图（A 之一 §1 assets/）+ 程序化样例（ADR-021 D10 hermetic 先例）。
- **手势**：右键已被平移占用（`ViewportPanels` 现约定），擦除手势须另定（批④）。
- **SDK 余量**：加地形查询槽后 vtable 63，距拆表线（72）剩 9；ADR-021 修订注记曾因同量级余量挂起 Lemon.Nav，加槽决策一贯从紧（C2 之二 §7）。

## 9. 未取证汇总（五报告逐条合并 + 两条顺手发现）

### A（[之二 §未取证](./2026-11-28-tilemap-research-a2-dual-grid-authoring.md)）

1. Oskar Stålberg 2022 推文串原文未取得（x.com 不可达，仅 README 引用与二手转述）。
2. DG Dilettante 视频/仓库未尝试成功（YouTube 不可达）。
3. jess::codes 博文正文连接超时；已用其 GitHub 仓库 README 替代取证。
4. 「(W+1)×(H+1) 显示范围」是传播路径推得的几何结论，代码中无显式数据结构（显示层为稀疏存储）。
5. 「孤立单格 = 菱形」系 16 瓦查表推论，未运行插件截图验证。
6. `_update_cells` 是否编辑器/运行时都被调用，系代码注释 + 官方文档的组合结论。
7. 多 atlas 混用同一 terrain id 的 quirk 清单未逐条验证。
8. 矩形瓦片支持：Godot 无该 tile_shape 枚举，插件未声称支持。
9. 多地形套数计算（C(N,2) 等）为基于插件机制的推算，插件未提供公式。

### B1（[§未取证](./2026-11-28-tilemap-research-b1-godot-builtin-tilemap-editor.md)）

1. 「3×3 minimal = 47、2×2 = 16」在所抓全部 RST 中无此数字（文档只说模式对应 Godot 3 的 2×2/3×3/3×3 minimal）。
2. 地形绘制「Fill」模式在 4.4-stable 源码与文档中均不存在（枚举仅 CONNECT/PATH/PATTERN）。
3. 绘制视口的平移（空格/中键）属通用 2D 编辑器行为，瓦片文档未记载。
4. 物理体创建的确切时机未写明。
5. 类文档取 master、编辑器源码取 4.4-stable，存在小版本错位。
6. Godot 4 无独立 TerrainSet 类（经 classes 目录 grep 确认为空——此条为确认事实）。
7. 编辑器「清除整层」按钮、图层右键菜单具体项未逐项取证。

### B2（[§未取证](./2026-11-28-tilemap-research-b2-godot-plugins-and-industry-survey.md)）

1. RPG Maker MZ/MV 一节全部内容凭既有知识（fandom wiki 403、官方手册未取得）。
2. GameMaker / Cocos Creator 两段完全凭既有知识。
3. Unity「9-slice 笔刷」未在官方文档找到（疑为提法与实际产品有出入）。
4. 特性矩阵中全部 ？ 单元格未逐项取证。
5. Godot 资产库下载量字段已从 API 移除（实测），热度只能以星数间接反映。
6. SmartShape2D / AutoGrid / itsjavi/autotiler 的版本支持范围为弱取证。
7. Better Terrain 六边形支持成熟度存疑（README 声称、未跑实际行为）。
8. 星数为 2026-11-28 单日快照，会随时间漂移。

### C1（[§未取证](./2026-11-28-tilemap-research-c1-editor-ux-audit.md)）

1. 未运行任何构建/测试/编辑器；smoke 断言要点全部来自代码实读与批文件。
2. 任务简报提到的 `docs/Manual/04-*.md` 与 tilemap 无命中；手册章 = `15-tilemap.md`（所指具体文件未核实）。
3. `AGENTS.md`「待用户」段超长单页，摘录可能不全。
4. `kInstFlipX/Y` 为渲染包级能力；精灵组件层 flip 字段未核实（瓦片路径确认无翻转）。
5. 05-Editor 设计表「自动瓦片变体预览」是被明确裁掉还是仅未排期，无明文。
6. `AssetGpuCache::Thumbnail` 具体尺寸未读实现（≤160px 口径出自 ThumbCache.h）。
7. M9 走查是否已有 acceptance DevLog 未逐文件查证（按文件名推断未执行）。

### C2（[之二 §未取证](./2026-11-28-tilemap-research-c2b-render-constraints-perf.md)）

1. G3「精灵键表 64 槽」未直接开 Renderable.h 验证（引自 M9 q2 批文件与 ADR-027 背景）。
2. `kRebuildIntervalTicks` 常量数值未读定义处（文档口径 ≤4 次/秒 @60Hz 与之相符）。
3. 双网格显示层「独立数据结构」路线的 Scene 挂载点/失效键扩展未评估（属设计题）。
4. LAT1 打包态下 47 变体瓦的实际装箱页号/`IsValidSprite` 行为未跑打包验证。
5. 前人所给部分行号有偏移，已按实际工作区修正（PlayCaches :267-361、StateHash :89-102 等）。

### 顺手发现（调研中撞见，登记待处置）

1. **`docs/Manual/15-tilemap.md:66` 仍写「瓦详情可改 …与设为空瓦」，但该 UI 入口已随 M12 ⑤a D-⑤a-6 移除**（同文件 ：131 已是新口径，两处自相矛盾）——Manual 15 重写已排入 M14 批⑥。（C1 §6）
2. **M9 真人走查 A1–A11（[2026-11-13-walkthrough-m9.md](../Plans/M9/2026-11-13-walkthrough-m9.md)）至今未执行**（清单状态仍为待用户窗口）——本批基线走查（[走查清单 B 段](../Plans/M14/2026-11-28-walkthrough-m14-b0.md)）将其一并纳入。（C1 §6）
