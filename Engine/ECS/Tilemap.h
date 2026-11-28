// Lemon 引擎 — Tilemap 网格数据（M9 批① T2；ADR-021 S3/D3/D5；M12 批③ 多层化）
// Scene 级落位（避 #L39 第 9 通道触发线）；空态 = Scene 持 nullptr（StateHash
// 零字节，零重录结构性保证）。ADR-027 D1：TilemapData.layers[] 原位演进——每层
// 独立 tileset / order / collision / enabled / tiles；派生缓存也逐层（sprite /
// solid / group / autotile / chunk 代数），整图一份合并 walkable 与 nav。哨兵
// kNoTile = UINT32_MAX = 未画（可走、不建实例、自动瓦邻居断开）。派生不入档不入哈希。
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

/// 单层（ADR-027 S1）：入档字段 + 逐层派生快照。数组序 = 层级列表序。
struct TilemapLayer {
    // ---- 入档（场景 v3；D7：仅 collision/enabled/tilesetGuid/tiles 入 StateHash）----
    uint32_t id = 0;            // 稳定身份（D2：1 起、只增不复用）
    std::string name;           // 非空、唯一（≤ kTilemapMaxLayerName 字节）
    uint64_t tilesetGuid = 0;   // .tileset 资产 GUID（ResolveTilemap 解析）
    int16_t order = -32768;     // 普通排序值（D3；Ground 保持 −32768，旧档画面不变）
    bool collision = true;      // 参与碰撞（D5）
    bool enabled = true;        // 启用（眼睛；D10：运行时不渲染不碰撞）
    std::vector<uint32_t> tiles; // 行主序 w×h；kNoTile = 未画

    // ---- 派生缓存（逐层；不入档不入哈希）----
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

struct TilemapData {
    uint32_t w = 0, h = 0, cell = 0;
    std::vector<TilemapLayer> layers; // ADR-027 D1：数组序 = 层级列表序（自上而下）
    uint32_t nextLayerId = 1;         // D2：只增不复用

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

    /// 整图合并 walkable 重建（D5）。返回 true = 合并碰撞面变化（collisionEpoch
    /// 已 bump）；false = 逐字节同。无碰撞层 → 全可走 + collisionActive=false。
    bool RebuildMergedWalkable() {
        const size_t n = (size_t)w * h;
        std::vector<uint8_t> merged(n, 1);
        bool active = false;
        for (const TilemapLayer& l : layers) {
            if (!l.ParticipatesInCollision()) continue;
            active = true;
            if (l.tiles.size() != n) continue; // 防御手改档；解析期已验
            for (size_t i = 0; i < n; ++i) {
                const uint32_t t = l.tiles[i];
                if (t == kNoTile) continue;
                if (t < l.tileSolid.size() && l.tileSolid[t]) merged[i] = 0;
            }
        }
        const bool changed = active != collisionActive || merged != walkable;
        if (changed) {
            walkable = std::move(merged);
            collisionActive = active;
            ++collisionEpoch;
        }
        return changed;
    }

    /// 单格合并重算（落笔/自动瓦 3×3/Undo 精确回写后调用）。返回 true = 该格
    /// walkable 变化（collisionEpoch 已 bump）。越界/网格未成形 = false。
    bool RecomputeWalkableAt(int32_t x, int32_t y) {
        const size_t n = (size_t)w * h;
        if (x < 0 || y < 0 || (uint32_t)x >= w || (uint32_t)y >= h) return false;
        if (walkable.size() != n) return false;
        const size_t idx = (size_t)y * w + (uint32_t)x;
        uint8_t v = 1;
        for (const TilemapLayer& l : layers) {
            if (!l.ParticipatesInCollision()) continue;
            if (l.tiles.size() != n) continue;
            const uint32_t t = l.tiles[idx];
            if (t == kNoTile) continue;
            if (t < l.tileSolid.size() && l.tileSolid[t]) {
                v = 0;
                break;
            }
        }
        if (walkable[idx] == v) return false;
        walkable[idx] = v;
        ++collisionEpoch;
        return true;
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
};

} // namespace lemon::ecs
