// Lemon 引擎 — Tilemap 网格数据（M9 批① T2；ADR-021 S3/D3/D5；M12 批③ 多层化；
// M14 批②a 地形层；M14 批②b 阻挡层）
// Scene 级落位（避 #L39 第 9 通道触发线）；空态 = Scene 持 nullptr（StateHash
// 零字节，零重录结构性保证）。ADR-027 D1：TilemapData.layers[] 原位演进——每层
// 独立 tileset / order / collision / enabled / tiles；派生缓存也逐层（sprite /
// solid / group / autotile / chunk 代数），整图一份合并 walkable 与 nav。哨兵
// kNoTile = UINT32_MAX = 未画（可走、不建实例、自动瓦邻居断开）。派生不入档不入哈希。
// M14 批②a（ADR-029 D1–D4）：层种类 kind 二分——Tiles（既有，tiles 真值）与
// Terrain（terrains 地形 id 真值；显示瓦由 TerrainDerive 纯函数派生，半格偏移
// 渲染）。两 kind 的瓦/地形格数组互斥：地形层 tiles 恒空（既有「tiles.size()==n
// 才可用」闸门自动当无瓦数据），普通层 terrains 恒空。
// M14 批②b（ADR-029 D11 / D-②-2）：逐格阻挡层 blocked（来源位平面，一格一字节）
// 叠加式合成进合并 walkable——阻挡只能加、不能解 solid；collisionActive = 任一
// 参与层 ∨ blocked 有位。仅手绘位入档；地形位在两条合并路径派生；运行时经
// SetBlockedRuntime 成批写（同步落地，真变才 bump collisionEpoch）。
#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "Core/Math.h"

namespace lemon::ecs {

/// 维度钳（批① D-①f：分配炸弹防线；TD 40×24 / ARPG 百格级余量充足）
constexpr uint32_t kTilemapMaxDim = 1024;
constexpr uint32_t kTilemapMaxCell = 256;
/// chunk 边长（tile 数；ADR-021 D1：16×16/chunk 脏重建单元）
constexpr uint32_t kTilemapChunk = 16;
/// 未画哨兵（ADR-027 D4）：值 = tileset 下标域外，所有消费面以「≠ kNoTile」为已画判据
constexpr uint32_t kNoTile = UINT32_MAX;
/// 阻挡来源位（M14 批②b；ADR-029 D11；D-②-2 来源位平面）：一格一字节
constexpr uint8_t kBlockHand = 1;    // 手绘（编辑器阻挡笔刷批③b；本批唯一存档位）
constexpr uint8_t kBlockPrefab = 2;  // prefab 脚占地（批③b 接入；本批只预留常量，无写入方）
constexpr uint8_t kBlockRuntime = 4; // 运行时脚本（SDK SetBlocked）
constexpr uint8_t kBlockTerrain = 8; // 地形定义 blocking（resolve / 合并期派生，不入档）
/// 解析安全钳（批③ D-③c，分配炸弹防线，非游戏上限）：层数 / 总格数 / 层名长度
/// （总格数 = layers × w × h；16M 格 = 64MB tiles，远超正常项目）
constexpr uint32_t kTilemapMaxLayers = 1024;
constexpr uint64_t kTilemapMaxLayerCells = 16ull * 1024 * 1024;
constexpr size_t kTilemapMaxLayerName = 63; // UTF-8 字节；SDK 按名桥 64B 栈缓冲

/// 流场派生缓存（M9 批⑤ D-⑤a；ADR-021 D2/S3）——不序列化、不入 StateHash
/// （输入 tilemap + NavGoal/NavBlocker 已入流；重建确定性由孪生单测钉住）。
/// 4 邻域多源 BFS 积分场 + 每格方向；walkable 为建场快照（地形 + NavBlocker
/// 叠加）——采样权重与积分/方向同代，不读实时 walkable（防代差指墙）。
struct NavField {
    uint32_t w = 0, h = 0;             // 建场尺寸（与 TilemapData 不符 = 待重建）
    std::vector<uint8_t> walkable;     // 建场行走性快照（0 = 墙/阻挡；采样权重排除）
    std::vector<uint32_t> integration; // 4 邻 BFS 距离（u32 无饱和；UINT32_MAX = 不可达）
    std::vector<Vec2> dir;             // 每格方向（目标格/不可达 = 零向量）
    uint64_t inputSig = 0;             // 输入签名（NavigationSystem 重建比对）
    uint32_t epoch = 0;                // 重建代数（0 = 未建）
    uint32_t rebuilds = 0;             // 累计重建次数（测试/bench 观测）
    double lastBuildMs = 0.0;          // 最近一次重建耗时（观察项）
    double maxBuildMs = 0.0;           // 重建耗时峰值（≤8ms 观察项，D4）

    bool Empty() const { return integration.empty(); }
};

/// 层种类（M14 批②a；ADR-029 D3）：Tiles = 既有瓦片层；Terrain = 地形层
///（terrains 为真值，显示瓦派生）。入档：地形层写 "kind":"terrain"，普通层不写。
enum class TilemapLayerKind : uint8_t { Tiles = 0, Terrain = 1 };

/// 地形定义快照（M14 批②a；ADR-029 D3/D7）：解析期按 (level 升序, id 升序) 快照。
/// id ≥ 1；tiles[16] = 四角码 → tileset tiles[] 下标（原样拷自 .tileset）。
struct TerrainDefSnapshot {
    uint32_t id = 0;
    uint32_t level = 0;
    bool blocking = false; // 是否阻挡（M14 批②b 消费：kBlockTerrain 派生源；不入档）
    uint32_t tiles[16] = {};
};

/// 地形显示子层（M14 批②a；ADR-029 D2）：下标 k = 子层序（自底向上），对应
/// terrainDefs[k] 的等级。displayTiles = (w+1)×(h+1) 行主序显示格 → tileset 瓦
/// 下标（kNoTile = 无实例）；chunkEpoch = 显示 chunk 代数（尺寸 = DisplayChunkCounts）。
struct TerrainDisplayLevel {
    uint32_t level = 0;    // 快照等级（= terrainDefs[defIndex].level）
    uint32_t defIndex = 0; // terrainDefs 下标
    std::vector<uint32_t> displayTiles;
    std::vector<uint32_t> chunkEpoch;
};

/// 单层（ADR-027 S1）：入档字段 + 逐层派生快照。数组序 = 层级列表序。
struct TilemapLayer {
    // ---- 入档（场景 v3；D7：仅 collision/enabled/tilesetGuid/tiles 入 StateHash）----
    uint32_t id = 0;            // 稳定身份（D2：1 起、只增不复用）
    std::string name;           // 非空、唯一（≤ kTilemapMaxLayerName 字节）
    uint64_t tilesetGuid = 0;   // .tileset 资产 GUID（ResolveTilemap 解析）
    int16_t order = -32768;     // 普通排序值（D3；Ground 保持 −32768，旧档画面不变）
    bool collision = true;      // 参与碰撞（D5）
    bool enabled = true;        // 启用（眼睛；D10：运行时不渲染不碰撞）
    std::vector<uint32_t> tiles; // 行主序 w×h；kNoTile = 未画（普通层；地形层恒空）
    TilemapLayerKind kind = TilemapLayerKind::Tiles; // 入档：地形层写 "kind":"terrain"
    std::vector<uint32_t> terrains; // 入档（地形层）：行主序 w×h 地形 id，0 = 未设置

    // ---- 派生缓存（逐层；不入档不入哈希）----
    std::vector<TerrainDefSnapshot> terrainDefs;  // 地形层：解析期 (level,id) 序快照
    std::vector<TerrainDisplayLevel> displayLevels; // 地形层：每等级一显示子层
    bool resolved = false;               // 本层 tileset 解析成功 = 渲染/碰撞资格
    std::vector<uint32_t> tileSpriteIds; // tileset 下标 → spriteId 快照（0=悬空不渲染）
    std::vector<uint8_t> tileSolid;      // tileset 下标 → solid
    std::vector<uint32_t> tileGroups;    // tileset 下标 → group（同组邻居 = 连通）
    bool hasAutotile = false;            // tileset 有 autotile 段且解析成功
    uint32_t autotileGroup = 0;          // maskToTile 所属组
    std::vector<uint32_t> maskToTile;    // 256 项：8 位邻居掩码 → tileset 下标
    uint32_t emptyTile = UINT32_MAX;     // 遗留键快照（ADR-027 D4：照读无行为）
    std::vector<uint32_t> chunkEpoch;    // 每 chunk 内容代数（解析全置；落笔 bump）

    bool HasEmptyTile() const { return emptyTile != UINT32_MAX; }
    /// 参与合并碰撞的资格（D5/D6：碰撞 ∧ 启用 ∧ 已解析）
    bool ParticipatesInCollision() const { return collision && enabled && resolved; }
};

/// 地形 id → 定义快照（线性扫描；id 0 / 查无 = nullptr）。实现 TerrainDerive.cpp。
/// 规范声明在 TerrainDerive.h——此处前置声明供下方 inline 合并路径消费（避免
/// TerrainDerive.h ↔ Tilemap.h 头循环；禁哈希表 = 遍历序确定性，D4）。
const TerrainDefSnapshot* FindTerrainDef(const TilemapLayer& layer, uint32_t id);

struct TilemapData {
    uint32_t w = 0, h = 0, cell = 0;
    std::vector<TilemapLayer> layers; // ADR-027 D1：数组序 = 层级列表序（自上而下）
    uint32_t nextLayerId = 1;         // D2：只增不复用
    /// 阻挡来源位（M14 批②b；ADR-029 D11）：w×h 一格一字节；按需分配；空 ⇔ 无任何
    /// 阻挡（存档缺省不写、哈希零字节）。「全零 → 释放」只在整图重建与成批写两处归一。
    std::vector<uint8_t> blocked;

    // ---- 合并派生（整图一份；D5/D7 不入档）----
    std::vector<uint8_t> walkable; // w×h 行主序：所有参与碰撞层的 AND（哨兵/无层 = 可走）
    bool collisionActive = false;  // 至少一个「参与碰撞 ∧ 启用 ∧ 已解析」层
    uint32_t collisionEpoch = 0;   // 合并碰撞面代数（NavSignature 输入；真变才 bump）
    uint32_t resolveEpoch = 0;     // 内容/解析代数（chunk 脏判；落笔/重解析单调 +1）
    uint32_t chunksX = 0, chunksY = 0; // ceil(w/16)×ceil(h/16)（逐层共享）
    NavField nav;

    /// 维度钳单源（装载校验 T3 / 资产校验消费；越界拒载红字归调用方）
    static bool ValidDims(uint32_t w, uint32_t h, uint32_t cell) {
        return w >= 1 && w <= kTilemapMaxDim && h >= 1 && h <= kTilemapMaxDim &&
               cell >= 1 && cell <= kTilemapMaxCell;
    }

    uint32_t LayerCount() const { return (uint32_t)layers.size(); }
    bool HasResolvedLayer() const {
        for (const TilemapLayer& l : layers)
            if (l.resolved) return true;
        return false;
    }
    bool HasTile() const { return !layers.empty(); }

    const TilemapLayer* FirstLayer() const {
        return layers.empty() ? nullptr : &layers.front();
    }
    TilemapLayer* FirstLayer() { return layers.empty() ? nullptr : &layers.front(); }
    /// 首个地形层（M14 批②a；SDK GetTerrain 的 layerId 0 = 本层）
    const TilemapLayer* FirstTerrainLayer() const {
        for (const TilemapLayer& l : layers)
            if (l.kind == TilemapLayerKind::Terrain) return &l;
        return nullptr;
    }
    TilemapLayer* FirstTerrainLayer() {
        for (TilemapLayer& l : layers)
            if (l.kind == TilemapLayerKind::Terrain) return &l;
        return nullptr;
    }
    /// 已解析地形层的显示子层总数（渲染平面数 / 冒烟探针）
    uint32_t TerrainPlaneCount() const {
        uint32_t n = 0;
        for (const TilemapLayer& l : layers)
            if (l.kind == TilemapLayerKind::Terrain && l.resolved)
                n += (uint32_t)l.displayLevels.size();
        return n;
    }
    /// 地形层显示 chunk 网格（M14 批②a；ADR-029 D6）：ceil((w+1)/16)×ceil((h+1)/16)
    void DisplayChunkCounts(const TilemapLayer&, uint32_t& cx, uint32_t& cy) const {
        // 签名按任务书（层参数保留给未来按层尺寸；当前共用整图 w/h）
        cx = (w + 1 + kTilemapChunk - 1) / kTilemapChunk;
        cy = (h + 1 + kTilemapChunk - 1) / kTilemapChunk;
    }
    const TilemapLayer* LayerById(uint32_t id) const {
        for (const TilemapLayer& l : layers)
            if (l.id == id) return &l;
        return nullptr;
    }
    TilemapLayer* LayerById(uint32_t id) {
        for (TilemapLayer& l : layers)
            if (l.id == id) return &l;
        return nullptr;
    }
    const TilemapLayer* LayerByName(const char* name) const {
        if (!name) return nullptr;
        for (const TilemapLayer& l : layers)
            if (l.name == name) return &l;
        return nullptr;
    }
    /// 发号（D2）：1 起、只增不复用；耗尽（理论不可达，层数钳远低）返回 0
    uint32_t NewLayerId() {
        if (nextLayerId == 0 || nextLayerId == UINT32_MAX) return 0;
        return nextLayerId++;
    }

    /// 单格地形阻挡判定（M14 批②b；ADR-029 D11）：参与碰撞地形层该格地形定义的
    /// blocking。纯读（地形位写入归两条合并路径），供 MergedAt / 单格重算共用。
    bool TerrainBlockedAt(size_t idx) const {
        const size_t n = (size_t)w * h;
        if (idx >= n) return false;
        for (const TilemapLayer& l : layers) {
            if (l.kind != TilemapLayerKind::Terrain || !l.ParticipatesInCollision() ||
                l.terrains.size() != n)
                continue;
            const uint32_t id = l.terrains[idx];
            if (id == 0) continue;
            const TerrainDefSnapshot* def = FindTerrainDef(l, id);
            if (def && def->blocking) return true;
        }
        return false;
    }

    /// 单格合并可走值（含地形位判定；供 RecomputeWalkableAt / SetBlockedRuntime 共用，
    /// 防两份逻辑漂移）：任一参与层 solid 或 blocked 位任一生效 = 0。
    uint8_t MergedAt(size_t idx) const {
        if (idx >= (size_t)w * h) return 1;
        if (TerrainBlockedAt(idx)) return 0;
        const size_t n = (size_t)w * h;
        for (const TilemapLayer& l : layers) {
            if (!l.ParticipatesInCollision() || l.kind != TilemapLayerKind::Tiles) continue;
            if (l.tiles.size() != n) continue; // 防御手改档；解析期已验
            const uint32_t t = l.tiles[idx];
            if (t == kNoTile) continue;
            if (t < l.tileSolid.size() && l.tileSolid[t]) return 0;
        }
        return idx < blocked.size() && blocked[idx] != 0 ? 0 : 1;
    }

    /// 整图合并 walkable 重建（D5）。返回 true = 合并碰撞面变化（collisionEpoch
    /// 已 bump）；false = 逐字节同。无碰撞层 → 全可走 + collisionActive=false。
    /// M14 批②b：地形位先整图重算（无来源 = 同格清零），再按 blocked 清 merged；
    /// collisionActive = 任一参与层 ∨ blocked 有位；末尾归一全零平面。
    bool RebuildMergedWalkable() {
        const size_t n = (size_t)w * h;
        if (!blocked.empty() && blocked.size() != n) blocked.clear(); // 防御：形状异常 = 丢弃
        bool terrainSource = false;
        for (const TilemapLayer& l : layers)
            if (l.kind == TilemapLayerKind::Terrain && l.ParticipatesInCollision() &&
                l.terrains.size() == n) {
                terrainSource = true;
                break;
            }
        if (terrainSource && blocked.size() != n) blocked.assign(n, 0);
        if (!blocked.empty()) {
            for (size_t i = 0; i < n; ++i) {
                if (terrainSource && TerrainBlockedAt(i))
                    blocked[i] |= kBlockTerrain;
                else
                    blocked[i] &= (uint8_t)~kBlockTerrain;
            }
        }
        std::vector<uint8_t> merged(n, 1);
        bool active = false;
        for (const TilemapLayer& l : layers) {
            if (!l.ParticipatesInCollision()) continue;
            active = true;
            if (l.kind != TilemapLayerKind::Tiles) continue; // 地形层 solid 走 blocked 位
            if (l.tiles.size() != n) continue; // 防御手改档；解析期已验
            for (size_t i = 0; i < n; ++i) {
                const uint32_t t = l.tiles[i];
                if (t == kNoTile) continue;
                if (t < l.tileSolid.size() && l.tileSolid[t]) merged[i] = 0;
            }
        }
        bool blockedAny = false;
        if (!blocked.empty()) {
            for (size_t i = 0; i < n; ++i) {
                if (blocked[i] == 0) continue;
                merged[i] = 0;
                blockedAny = true;
            }
        }
        const bool newActive = active || blockedAny;
        const bool changed = newActive != collisionActive || merged != walkable;
        if (changed) {
            walkable = std::move(merged);
            collisionActive = newActive;
            ++collisionEpoch;
        }
        // 末尾归一：blocked 非空但无任何位 → 释放（空 ⇔ 无阻挡）
        if (!blocked.empty() && !blockedAny) blocked.clear();
        return changed;
    }

    /// 单格合并重算（落笔/自动瓦 3×3/Undo 精确回写后调用）。返回 true = 该格
    /// walkable 变化（collisionEpoch 已 bump）。越界/网格未成形 = false。
    /// M14 批②b：该格地形位先重算；不做整图归一（编辑器笔刷热路径，禁 O(n)）。
    bool RecomputeWalkableAt(int32_t x, int32_t y) {
        const size_t n = (size_t)w * h;
        if (x < 0 || y < 0 || (uint32_t)x >= w || (uint32_t)y >= h) return false;
        if (walkable.size() != n) return false;
        const size_t idx = (size_t)y * w + (uint32_t)x;
        const bool terrainBlocked = TerrainBlockedAt(idx);
        if (terrainBlocked && blocked.size() != n) blocked.assign(n, 0);
        if (blocked.size() == n) {
            if (terrainBlocked)
                blocked[idx] |= kBlockTerrain;
            else
                blocked[idx] &= (uint8_t)~kBlockTerrain;
        }
        const uint8_t v = MergedAt(idx);
        if (walkable[idx] == v) return false;
        walkable[idx] = v;
        ++collisionEpoch;
        return true;
    }

    /// 运行时阻挡成批写（M14 批②b；ADR-029 D11 / D-②-8）：cells = 行主序格下标，
    /// set = 置 / 清 kBlockRuntime（手绘 / prefab / 地形位独立，不受影响）。同步
    /// 落地（写后同帧 WalkableAt 即见新值）；返回 walkable 真变格数；任一格真变
    /// 或 collisionActive 变化 → collisionEpoch 恰 +1；写后无位 → blocked 释放。
    /// 守卫：cells 空 / count 0 / 网格未成形 / walkable 未合并 → 0 不动状态；
    /// 越界下标逐个跳过。
    uint32_t SetBlockedRuntime(const uint32_t* cells, uint32_t count, bool set) {
        const size_t n = (size_t)w * h;
        if (!cells || count == 0 || n == 0) return 0;
        if (walkable.size() != n) return 0;
        if (!blocked.empty() && blocked.size() != n) return 0;
        if (set && blocked.empty()) blocked.assign(n, 0);
        if (!set && blocked.empty()) return 0; // 无位可清（active/walkable 皆不可能变）
        uint32_t changed = 0;
        for (uint32_t k = 0; k < count; ++k) {
            const uint32_t i = cells[k];
            if ((size_t)i >= n) continue; // 越界下标跳过
            const bool has = (blocked[i] & kBlockRuntime) != 0;
            if (has == set) continue; // 同值跳过
            if (set)
                blocked[i] |= kBlockRuntime;
            else
                blocked[i] &= (uint8_t)~kBlockRuntime;
            const uint8_t v = MergedAt(i);
            if (walkable[i] != v) {
                walkable[i] = v;
                ++changed;
            }
        }
        bool blockedAny = false;
        for (uint8_t b : blocked)
            if (b) {
                blockedAny = true;
                break;
            }
        if (!blockedAny) blocked.clear(); // 写后无位 → 释放
        bool anyLayer = false;
        for (const TilemapLayer& l : layers)
            if (l.ParticipatesInCollision()) {
                anyLayer = true;
                break;
            }
        const bool newActive = anyLayer || !blocked.empty();
        if (changed > 0 || newActive != collisionActive) {
            collisionActive = newActive;
            ++collisionEpoch;
        }
        return changed;
    }

    /// 格瓦片号（数组首层；无层/越界/网格未成形 = kNoTile）
    uint32_t TileAt(int32_t x, int32_t y) const {
        const TilemapLayer* l = FirstLayer();
        if (!l || x < 0 || y < 0 || (uint32_t)x >= w || (uint32_t)y >= h ||
            l->tiles.size() != (size_t)w * h)
            return kNoTile;
        return l->tiles[(size_t)y * w + x];
    }

    /// 按稳定 layerId 取格瓦片号（0 = 数组首层；无此层/越界/未画 = kNoTile）。
    /// 解析态由 SDK 桥判（本函数是纯数据查询）。
    uint32_t TileAt(int32_t x, int32_t y, uint32_t layerId) const {
        const TilemapLayer* l = layerId == 0 ? FirstLayer() : LayerById(layerId);
        if (!l || x < 0 || y < 0 || (uint32_t)x >= w || (uint32_t)y >= h ||
            l->tiles.size() != (size_t)w * h)
            return kNoTile;
        return l->tiles[(size_t)y * w + x];
    }

    /// 格可走性（调用方先判 resolved——Movement/SDK 桥同此；图外 = 阻挡，D-②e）
    bool WalkableAt(int32_t x, int32_t y) const {
        if (!HasResolvedLayer() || x < 0 || y < 0 || (uint32_t)x >= w || (uint32_t)y >= h)
            return false;
        if (walkable.size() != (size_t)w * h) return true; // 未合并（防御）= 真空可走
        return walkable[(size_t)y * w + x] != 0;
    }

    /// 世界坐标可走性（floor 换格；Y 向下行 0=顶，D-②f）
    bool WalkableWorld(float wx, float wy) const {
        if (!HasResolvedLayer()) return false; // cell≥1 由 resolved 蕴含（ValidDims 装载钳）
        return WalkableAt((int32_t)std::floor(wx / (float)cell),
                          (int32_t)std::floor(wy / (float)cell));
    }

    /// 格中心世界坐标（渲染 quad 锚点/SDK CellToWorld 同口径，D-②f）
    void CellCenter(int32_t x, int32_t y, float& wx, float& wy) const {
        wx = ((float)x + 0.5f) * (float)cell;
        wy = ((float)y + 0.5f) * (float)cell;
    }

    /// 地形显示格中心（M14 批②a；ADR-029 D6 半格偏移）：显示格以地形格点为中心
    /// = CellCenter − 半格。CellCenter 一个字节不动（SDK CellToWorld / hover 口径）。
    void DisplayCellCenter(int32_t vx, int32_t vy, float& wx, float& wy) const {
        wx = (float)vx * (float)cell;
        wy = (float)vy * (float)cell;
    }
};

} // namespace lemon::ecs
