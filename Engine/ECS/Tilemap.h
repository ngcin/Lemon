// Lemon 引擎 — Tilemap 网格数据（M9 批① T2；ADR-021 S3/D3/D5）
// Scene 级落位（避 #L39 第 9 通道触发线）；空态 = Scene 持 nullptr（StateHash
// 零字节，零重录结构性保证）。批② 追加派生缓存（walkable/tileSpriteIds/chunk
// 内容代数——ResolveTilemap 产出，不入档不入哈希）；NavField（批⑤）按 S3
// 目标形追加，不预置（批① D-①c）。
#pragma once

#include <cmath>
#include <cstdint>
#include <vector>

namespace lemon::ecs {

/// 维度钳（批① D-①f：分配炸弹防线；TD 40×24 / ARPG 百格级余量充足）
constexpr uint32_t kTilemapMaxDim = 1024;
constexpr uint32_t kTilemapMaxCell = 256;
/// chunk 边长（tile 数；ADR-021 D1：16×16/chunk 脏重建单元）
constexpr uint32_t kTilemapChunk = 16;

struct TilemapData {
    uint32_t w = 0, h = 0, cell = 0;
    uint64_t tilesetGuid = 0;      // .tileset 资产 GUID（批② ResolveTilemap 解析）
    std::vector<uint32_t> tiles;   // 行主序 w×h；值 = .tileset tiles[] 下标

    // ---- 批② 派生缓存（内容侧；消费侧 chunk 状态住 SceneExtractor，D-②d）----
    bool resolved = false;               // tileset 解析成功 = 渲染/钳制总闸
    uint32_t resolveEpoch = 0;           // 解析代数（每次成功解析 +1）
    std::vector<uint32_t> tileSpriteIds; // tileset 下标 → spriteId 快照（0=悬空不渲染）
    std::vector<uint8_t> walkable;       // w×h 行主序：!solid（D5 碰撞派生）
    uint32_t chunksX = 0, chunksY = 0;   // ceil(w/16)×ceil(h/16)
    std::vector<uint32_t> chunkEpoch;    // 每 chunk 内容代数（解析全置；落笔 bump 脏 chunk）

    // ---- 批③ 自动瓦片快照（派生；ResolveTilemap 填充，不入档不入哈希）----
    std::vector<uint8_t> tileSolid;      // tileset 下标 → solid（重算同步 walkable）
    std::vector<uint32_t> tileGroups;    // tileset 下标 → group（同组邻居 = 连通）
    bool hasAutotile = false;            // tileset 有 autotile 段且解析成功
    uint32_t autotileGroup = 0;          // maskToTile 所属组
    std::vector<uint32_t> maskToTile;    // 256 项：8 位邻居掩码 → tileset 下标

    // ---- 批④ 空瓦快照（tileset.empty 增量键；擦除工具落点）----
    uint32_t emptyTile = UINT32_MAX;     // UINT32_MAX = tileset 未定义空瓦
    bool HasEmptyTile() const { return emptyTile != UINT32_MAX; }

    /// 维度钳单源（装载校验 T3 / 资产校验消费；越界拒载红字归调用方）
    static bool ValidDims(uint32_t w, uint32_t h, uint32_t cell) {
        return w >= 1 && w <= kTilemapMaxDim && h >= 1 && h <= kTilemapMaxDim &&
               cell >= 1 && cell <= kTilemapMaxCell;
    }

    /// 格瓦片号；越界/网格未成形 = UINT32_MAX（SDK 桥映射 -1）
    uint32_t TileAt(int32_t x, int32_t y) const {
        if (x < 0 || y < 0 || (uint32_t)x >= w || (uint32_t)y >= h ||
            tiles.size() != (size_t)w * h)
            return UINT32_MAX;
        return tiles[(size_t)y * w + x];
    }

    /// 格可走性（调用方先判 resolved——Movement/SDK 桥同此；图外 = 阻挡，D-②e）
    bool WalkableAt(int32_t x, int32_t y) const {
        if (!resolved || x < 0 || y < 0 || (uint32_t)x >= w || (uint32_t)y >= h)
            return false;
        return walkable[(size_t)y * w + x] != 0;
    }

    /// 世界坐标可走性（floor 换格；Y 向下行 0=顶，D-②f）
    bool WalkableWorld(float wx, float wy) const {
        if (!resolved) return false; // cell≥1 由 resolved 蕴含（ValidDims 装载钳）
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