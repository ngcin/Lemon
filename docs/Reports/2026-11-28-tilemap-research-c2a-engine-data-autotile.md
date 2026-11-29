# C2 — Lemon 引擎瓦片地图引擎侧现状与约束盘点（只读审计）

> **归档注**：调研日期 2026-11-28 · 执行者 = GLM-5.3-Flash 只读调研子智能体 · 性质 = 一次性快照，产出后不再更新；正文逐字保留，行号为 2026-11-28 工作区实测。
> 原始临时路径：`/tmp/lemon-tilemap-research/C2-lemon-tilemap-engine-data-audit.md`。原文超 ~30KB，按 `docs/README.md` 拆分口径分两档：**本档 = 之一「数据面与自动瓦机制」（§1–§4）**；之二 = §5–§11、未取证（[渲染、约束、性能与债务](./2026-11-28-tilemap-research-c2b-render-constraints-perf.md)）。
> 章节号沿用原文编号，文内「§N」互引以两分合读为准。五路调研总纲与索引：[2026-11-28-tilemap-authoring-research.md](./2026-11-28-tilemap-authoring-research.md)。

日期：2026-11-28。范围：`/Users/ngcin/ZCodeProject/GameEngine/Lemon`（只读，零改动）。所有行号为当前工作区实测。

---

## 1. 数据流全链（文本示意图）

```
[编辑器落笔] ViewportPanels.cpp:303-416（工具态/鼠标格坐标）
   ├─ 画/擦/直线/矩形/填桶 → Editor/Interaction/TileBrush.cpp:29-117
   │     每格经 ecs::AutotilePaintTile（Engine/ECS/TilemapAutotile.cpp:117-138）
   │       → 3×3 邻域重算变体 + RecomputeWalkableAt（Engine/ECS/Tilemap.h:158-178）
   │       → WriteTxn chunkEpoch bump（TilemapAutotile.cpp:28-68）
   ├─ Undo = DiffTiles 净差分 → EditorContext::PushTilemapUndo（Editor/EditorContext.cpp:1245-1261）
   │     → ApplyTileChanges 精确回写（TileBrush.cpp:154-184）
   └─ 结构操作（建层/换 tileset/删层）→ SnapshotSceneJson + PushStructuralUndo
         （EditorContext.cpp:1263-1279，恢复时 ResolveTilemap:1274）

[场景档 v3 layers[]] SceneArchive.cpp:383-405（Save：w/h/cell + 逐层 id/name/tileset/order/collision/enabled/tiles<RLE>）
   Parse：ParseTilemapSeg（SceneArchive.cpp:500-628，结构校验级）；坏段预检响亮拒（:667-671）
   Apply：替换语义——档含段 = 全量替换，无段 = 清空（ApplySceneTilemap :682-698；Load 链 :737）
   v2→v3 迁移：SceneArchive.cpp:796-819（Migrate 逐级 :771-824）

[ResolveTilemap（解析/派生）] Engine/Assets/PlayCaches.cpp:267-361
   ├─ 逐层 tileset 读取 + ParseTilesetJson（:298-315；失败 = 单层降级）
   ├─ 值域二级校验：场景 tiles 值 < tileset.tiles 数，哨兵例外（:316-328）
   ├─ tileset 快照：tileSpriteIds/tileSolid/tileGroups/maskToTile/emptyTile/chunkEpoch（:330-348）
   └─ 整图合并 walkable（tm->RebuildMergedWalkable :354）+ 真变才清 NavField（:355）
   触发点全集：GameEntry.cpp:896（运行时初装）、:1089（运行时换场 afterBuild）；
   EditorContext.cpp:98（开项目）、:244（恢复）、:887（新建图层）、:1022（图层换 tileset）、
   :1067（EnterPlay）、:1154（ExitPlay）、:1274（结构 Undo）；EditorAppScripts.cpp:304（换场）；
   TilePalettePanel.cpp:110,153（tileset 编辑回写）

[渲染] Engine/Renderer/SceneExtractor.cpp:110-202（tilemap chunk 通道；详见 §5）

[碰撞/钳制] Systems.cpp:1088-1131（MovementSystem；terrain=collisionActive → 轴分离滑墙 :1115-1119，
  读 tm->WalkableWorld → WalkableAt → 合并 walkable，Tilemap.h:200-212）

[寻路] Systems.cpp:808-867（NavigationSystem::Tick；详见 §6）

[C# SDK] ScriptHost.cpp:636-671（4 个 native）→ ScriptHost.cpp:673 起 kNativeApi 表尾追加
  （ScriptHost.h:209-219 vtable 61→62）→ NativeApi.cs:86-93 委托 + :539-571 封装
```

---

## 2. 现有自动瓦片机制规格（47 类规则）

### 2.1 规则表定义位置

- 8 位邻居掩码位序：bit0 N / bit1 NE / bit2 E / bit3 SE / bit4 S / bit5 SW / bit6 W / bit7 NW（`Engine/ECS/AutotileRule.h:15-24`）。
- 47 = 1(零边)+4(单边)+8(相邻双边)+2(对边)+16(三边)+16(四边)（`AutotileRule.h:26-27`）。
- Canonical 化：角落位仅当相邻两边位均在时保留（NE⇒N&E 等），256 掩码 → 47 等价类（`AutotileRule.cpp:11-24`）。
- 47 个 canonical 掩码是**冻结常量**（升序，和=5100，漂移即测试红；`AutotileRule.cpp:26-35`）。
- `BuildAutotileTable(47项)` → 256 表（`AutotileRule.cpp:37-47`）；`ValidateAutotileTable` 校验同一等价类内取值一致（`AutotileRule.cpp:49-64`）。仓库内该实现唯一（`AutotileRule.h:5`；`tools/gen-autotile-assets.mjs:10-12` 为资产侧镜像）。

### 2.2 输入

- **8 邻域**：`AutotileNeighborMask`（`TilemapAutotile.cpp:93-107`）遍历 8 方向；位=1 的判据是**邻居瓦的 group == 本层 autotileGroup**（`GroupOf`，:11-13；tileGroups 来自 tileset 快照 `PlayCaches.cpp:340-343`）。不是「组内成员数」而是「同组连通」布尔。
- 图外邻居 = 不连通（越界 continue，`TilemapAutotile.cpp:101`）；哨兵 kNoTile 的 group = UINT32_MAX ≠ autotileGroup → 断开（ADR-027 D4/S3）。

### 2.3 输出

- 变体瓦 = `layer.maskToTile[mask]`（256→tileset 下标），即**存档的是具体瓦下标**（见 2.6）。
- 附带输出：每次瓦变同步 `RecomputeWalkableAt`（`TilemapAutotile.cpp:35`）+ chunk 脏代数。

### 2.4 「落笔 3×3 重算」精确流程（AutotilePaintTile，TilemapAutotile.cpp:117-138）

1. 前置闸 `BaseReady`（resolved ∧ 网格/walkable/chunk 代数成形，:15-20）；越界/瓦号越域 = no-op（:119-121）。
2. 先落本格：若落笔瓦属 autotile 组且层 AutotileReady（hasAutotile ∧ maskToTile.size()==256，:22-24），本格最终值 = `maskToTile[AutotileNeighborMask(x,y)]`（此时邻格还是旧值，注释 :125-126 论证顺序无环）；哨兵落笔（擦除）直接写 kNoTile 不进变体（:127-132）。
3. `RecomputeWalkableAt(x,y)`（:133）。
4. `RecomputeNeighborhood(skipCenter=true)`（:135-136）：3×3 内每格若其当前瓦属 autotile 组（:73），按**新邻域掩码**覆写 `maskToTile[mask]`（:74）。
5. `WriteTxn::Finish`：净变化格去重（≤9）+ 受影响 chunk 去重（≤4）升序 bump `chunkEpoch = ++resolveEpoch`（:49-53）。3×3 跨 chunk 最多 4 个，恰好覆盖定长数组（`chunks_[4]`，:65）。
6. `AutotilePaintGroup`（编辑器「自动瓦组落笔」）= `AutotilePaintTile(..., maskToTile[255])`——种子为满瓦（:140-144）。
7. `AutotileRecompute3x3`（:109-115）= 独立重算入口，供外部直写路径纠正（单测 :1463-1469）。

### 2.5 组的语义

- 一个瓦**只能属一个组**：`TilesetTile.group` 是单 uint32（`TilesetAsset.h:26-30`；0 = 不参与自动瓦片）。
- **一个 tileset 只支持一个 autotile 组**：`.tileset` 的 `autotile:{group, maskToTile[256]}` 是单数段（`TilesetAsset.h:5, 41-43`；解析 `TilesetAsset.cpp:71-97`）。多层 = 多 tileset 时每层各自的 autotile 组按层局部（`Tilemap.h:67-69` 快照逐层）。
- **47 瓦如何映射到 47 类：按显式 `maskToTile[256]` 表，不按加入顺序**。解析期强校验：表值必须指向 autotile 组瓦（`TilesetAsset.cpp:86-89`）+ 256 表与 47 类等价类一致（:91-95）。tiles[] 数组序与类别无必然关系（生成器按 canonical 升序铺 0..46 只是样例惯例，`gen-autotile-assets.mjs:147-152,171-176`）。

### 2.6 场景档存什么

**具体瓦下标（tileset tiles[] 下标，uint32，RLE 文本）**。规则/地形标识不入场景档——`maskToTile` 只存在于 `.tileset` 资产。装载不重算：`ResolveTilemap` 只做快照，不调 AutotileRecompute3x3；档里的变体瓦照原样进渲染/哈希（手改档出现「不合邻域的变体」不会被纠正，直到下一次附近落笔/显式 Recompute3x3）。

### 2.7 重算触发点全集

| 触发点 | 入口 | 是否重算 |
|---|---|---|
| 画/擦单格（笔刷/擦除/直线/矩形/洪水的每一格） | `TileBrush::PaintCell` → `AutotilePaintTile`（TileBrush.cpp:29-36） | 是（含 3×3） |
| 笔画 Undo/Redo 回写 | `ApplyTileChanges`（TileBrush.cpp:154-184） | **否**——精确回写不走 3×3 收敛，保证逐位还原（TileBrush.h:5-6 头注） |
| 粘贴 | **无粘贴工具**（grep clipboard/粘贴 零命中） | — |
| 运行时 | 无 setTile（ADR-021 Non-goals/ADR-027 D13；SDK 面只读，§7） | — |
| 装载/重解析 | `ResolveTilemap` | 否（只建快照） |
| 场景换场/EnterPlay/ExitPlay/结构 Undo | 走全量 ResolveTilemap，tiles 原样保留 | 否 |

### 2.8 两组合法相邻时怎么处理

一层只有一个 autotile 组。非本组瓦（包括另一组的瓦、group 0、哨兵、图外）对掩码一律 = 断开（`TilemapAutotile.cpp:73, 102-104`）→ 双方各自选「该侧无边」的边缘变体。没有跨组过渡瓦概念；单测钉板：擦除中心后两邻回退为 mask 0 孤岛（`TilemapTests.cpp:1396-1407`）。

### 2.9 单元测试清单（Tests/engine/TilemapTests.cpp）

| 测试 | 行 | 断言要点 |
|---|---|---|
| TestAutotileRule | 1279-1356 | 47 canonical / 严格升序 / 和=5100；全 256 掩码幂等+入集+原像分布 7×16/8×8/16×4/16×1；已知映射钉板（孤角清除、N+E 保留、SE 无 S 清除）；BuildAutotileTable 46/48 项拒；ValidateAutotileTable 同类异值阴例报 "mask 2" |
| TestAutotilePaint | 1358-1470 | 孤岛 1 变 1 chunk；第二格 2 净变；2×2 四角外角变体掩码 28/112/7/193；图角=断开；擦除中心 3 格回退；walkable 随变体 solid 同步；3×3 擦中心 9 净变跨 4 chunk 且每 chunk 恰 bump 一次；未解析/无 autotile/越界/越域 no-op；哨兵=未画+可走+断开邻格；Recompute3x3 纠正直写 |
| TestTilemapResolveAutotileSnapshot | 1472-1556 | 解析建 tileGroups/tileSolid/hasAutotile/maskToTile/emptyTile 快照；落笔消费快照跑通；重解析换无 autotile 表清快照；坏 JSON 清快照 |
| TestAutotileSampleAsset | 1558-1598 | `Samples/Assets/autotile-ground/` 解析过 47 类校验；48 瓦（47 变体+空瓦）；47 变体同 group 1；empty=47 且 solid+group0；样例表 == BuildAutotileTable(identity)（表序防锈）；48 PNG/meta 在场 |
| TestTilesetParse（autotile 部分） | 456-463, 603, 611 | maskToTile 256 项/值域；autotile 可缺省；表与 47 类不一致拒载（"names mask 2"）；表值不在 autotile 组拒载 |

### 2.10 生成器与模板样例

- `tools/gen-autotile-assets.mjs`：规则镜像单源（:37-52 与引擎逐行同构）；产出 `Samples/Assets/autotile-ground/`——47 张 32×32 变体 PNG（guid 段 6a47…，深绿填充+描边+内角缺口程序化绘制 :104-139）+ 48 号透明空瓦（solid=true，:157-165）+ `autotile-ground.tileset`（47 变体 group 1 + maskToTile 256 表 :167-178）+ README；`--check` 逐字节幂等校验（:204-232）。实测文件在场，tileset 解析形状与 §2.5 一致。
- `Editor/Templates/TdTemplateGen.cpp`：TD 模板 tileset = **3 瓦（地面/墙/建造台），不启用 autotile**（:197-208）；场景段 = v3 单层 Ground（:498-510）。
- `demo/td-test/Assets/td-autotile.tileset`（实测内容）：48 瓦、`empty:47`、autotile.group=1；47 个变体瓦 group 1、**唯一 solid 瓦 = 47 号空瓦**（ADR-027 背景 2 的「新图全是墙」来源，随哨兵落地已改为遗留键）；`maskToTile` 覆盖 47 个不同瓦但**多对一**（如 [0]=0、[2]=0 同指瓦 0）。

---

## 3. 关键结论题

### 3.1 能否由已存的具体瓦反推地形格（瓦→组→地形 id）？

**只能得到一位布尔，不能得到可靠的地形 id。** 逐层拆解：

- 瓦→组：可行。`layer.tileGroups[t]`（或重解析 .tileset）。但这只是「同组连通」标志，不是地形 id。
- 组→地形 id：**一层只有一个 autotile 组**（§2.5），47 个变体全部属于**同一种地形**的 47 个显示形态。所以「瓦→组」只能得出「该格属于/不属于该层唯一自动瓦地形」这一个 bit。多种地形在现有模型里只能靠**多层**（每层一个 tileset 一个 autotile 组）表达。
- 瓦→邻域掩码反推：**不可靠**。maskToTile 本质多对一（256 掩码 → 47 瓦；td-autotile 与 identity 样例表均有同瓦多掩码，§2.10），逆映射只能给候选掩码集合，无从挑选。
- **歧义情形清单**：
  1. **手画的非自动瓦**（group ≠ autotileGroup，含 group 0）：无地形语义；且它们与哨兵一样对邻域=断开，反推时无法区分「另一种地形」「装饰」「未画」。
  2. **哨兵格**：kNoTile = 未画；双网格语义里它该映射为「无地形」还是「地形 0」没有现有依据。
  3. **两套规则混用**：组号是 tileset 局部的（tileset A 的 group 1 与 tileset B 的 group 1 无语义关系），跨层/跨 tileset 反推地形必须逐层带 tileset 上下文；同一层内 autotile 组瓦与非组瓦混排时非组瓦地形未知。
  4. **陈旧/手改变体**：装载不重算（§2.6），档中变体可能不符合当前邻域——不过这只影响「反推邻域」，不影响「反推组」；对本题影响有限但说明瓦不是可信的地形真值。
- **结论**：双网格若需要每格地形 id 真值，**不能从现有瓦档反推**，必须新增显式地形数据（或以「画/擦动作」为迁移源重建，属设计题不展开）。

### 3.2 若新增显式「地形格」真值（每格存地形 id），逐项约束与风险（不设计）

| 面 | 约束 / 风险 |
|---|---|
| 场景档 | 新键需定形状：layers[] 内新键（增量键可免升版，`empty` 键先例 ADR-021 S1 修订注记）或新段/升 v4（迁移链 +1 级 case）。**双真值问题**：tiles 与 terrain 并存时编辑工具必须定义谁归谁派生（或迁移期一次性物化），否则两份数据可静默分叉。RLE codec 可复用（值域改为地形数上限需与 Decode maxVal 语义核对，TilemapCodec.h:21-26） |
| 迁移 | v3→v4 逐级 case（SceneArchive.cpp:771-824 逐级纪律）；**两处硬编码段同步**先例：`tools/packager/main.cpp:638-646` 与 `TdTemplateGen.cpp:498-510`（ADR-027 D8 原文） |
| StateHash | 现哈希面 = w/h/cell/layerCount + 逐层 collision/enabled/tilesetGuid/tiles 原始字节（StateHash.cpp:84-102）。地形若影响行为（碰撞/变体/寻路）必须入哈希 → **含 tilemap 的金档全部重录**；空态零字节的结构性保证要保持（Tilemap.h:2-3 头注）。派生显示瓦**不入哈希**（同 walkable/NavField 先例 Tilemap.h:33-34） |
| 金回放 | StateHash 变化 = 三档金回放重录（基线 293s，AGENTS.md）。显示瓦若只在装载期派生且不进哈希/档案，回放零影响；但派生必须确定性（§8） |
| SDK | `tilemapGetTile` 语义是瓦号（ScriptHost.h:216-217）。地形查询若要暴露 = 新槽（62→63；拆表线 72 余 10，ADR-027 D9）。运行时改图 API 仍是 Non-goal（ADR-027 D13）——地形/瓦的运行时写入口不能顺手加 |
| 碰撞/寻路 | walkable 现在读 `tiles + tileSolid`（Tilemap.h:141-144）。地形真值下 solid 挂瓦还是挂地形必须二选一并保持 `RecomputeWalkableAt` / `collisionEpoch`（NavSignature 输入，NavField.h:31-35）语义——碰撞面「真变才 bump」是流场重建门控的根基 |

---

## 4. 格式与限制（常量与上限全集）

### 4.1 .tileset（Engine/Assets/TilesetAsset.h/.cpp）

| 常量 | 值 | 处 |
|---|---|---|
| kTilesetMaxTiles | 4096 | TilesetAsset.h:22（解析 :49；AppendTile :134） |
| kTilesetMaxCell | 256（与 ecs::kTilemapMaxCell 同值，域独立） | TilesetAsset.h:24（解析 :44-46） |
| schemaVersion | 恒 1 | TilesetAsset.cpp:34-36 |
| tiles[] 元素 | {sprite: 16 位 hex 非零 guid, solid?: bool, group?: uint} | TilesetAsset.cpp:50-64 |
| empty（遗留键） | 可选 < tiles 数；照读无行为（ADR-027 D4） | TilesetAsset.cpp:66-70 |
| autotile | {group, maskToTile 恰 256 项、值域 < tiles 数、全指 autotile 组瓦、47 类一致} | TilesetAsset.cpp:71-97 |
| append-only 契约原文 | 「场景 tilemap 存 tiles[] 下标，中段插入/删除会整体移位、静默改坏已有地图——故只准追加，不提供删除/插入（删除归后续批，须先做跨场景引用扫描）」 | TilesetAsset.h:54-59 |

### 4.2 场景 tilemap 段（场景 schemaVersion 3）

- 维度钳：w,h ∈ [1,1024]（kTilemapMaxDim，Tilemap.h:21）；cell ∈ [1,256]（:22）；装载期 `ValidDims`（Tilemap.h:92-95）+ 解析期（SceneArchive.cpp:528-535）。
- 层数钳：kTilemapMaxLayers=1024（Tilemap.h:29；SceneArchive.cpp:540-544）；总格数钳 kTilemapMaxLayerCells = 16M（= layers×w×h，Tilemap.h:30；SceneArchive.cpp:545-549）——注释明示是**解析安全钳非游戏上限**（分配炸弹防线）。
- 层字段：id（非 0、互异、1 起）、name（非空、唯一、≤63 UTF-8 字节）、tileset（16 位 hex 非零）、order（int16）、collision/enabled（bool）、tiles（RLE 字符串，展开长度 == w×h）（SceneArchive.cpp:559-623）。
- nextLayerId = max(id)+1 只增不复用（SceneArchive.cpp:624-625）。
- **tiles 编码（RLE）**：十进制文本 `次数x值;次数x值;…`，单例省 `1x`；解码宽容显式 `1xV`/前导零；拒载面 = 空串/非法字符/零次数/溢出/展开长度≠expectedLen/值>maxVal/尾分隔符（TilemapCodec.h:1-6；实现 TilemapCodec.cpp:22-84）。装载期 maxVal=UINT32_MAX 只做结构校验；`< tileset.tiles 数` 语义校验在 ResolveTilemap 二级（PlayCaches.cpp:316-328）。
- **场景档 tilemap 段序列化原文示例**（形状冻结，ADR-027 S2；实际生成器文本取自 TdTemplateGen.cpp:498-510）：
```json
"tilemap": { "w": 40, "h": 24, "cell": 32,
  "layers": [ { "id": 1, "name": "Ground", "tileset": "<16位hex guid>",
                "order": -32768, "collision": true, "enabled": true,
                "tiles": "<RLE: 次数x值;…>" } ] }
```
- 替换语义：档含段 = 全量替换，无段 = 清空；layers 空 = 无 tilemap（SceneArchive.cpp:682-698 注释）。


---

> 本档完。之二（§5 渲染、§6 碰撞/寻路、§7 SDK 面、§8 确定性与兼容、§9 性能事实、§10 债务登记、§11 约束清单、未取证 / 存疑）见 [2026-11-28-tilemap-research-c2b-render-constraints-perf.md](./2026-11-28-tilemap-research-c2b-render-constraints-perf.md)。
