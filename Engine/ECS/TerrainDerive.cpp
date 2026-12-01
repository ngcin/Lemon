// Lemon 引擎 — 双网格地形显示瓦派生实现（M14 批②a T2；契约见头注）
#include "ECS/TerrainDerive.h"

#include <algorithm>
#include <utility>
#include <vector>

namespace lemon::ecs {
namespace {

/// 地形 id → 定义下标（按 id 升序下标表 + 二分；D4 禁哈希表 = 遍历序确定性）
struct IdLookup {
    std::vector<std::pair<uint32_t, uint32_t>> byId; // (id, terrainDefs 下标)

    void Build(const std::vector<TerrainDefSnapshot>& defs) {
        byId.resize(defs.size());
        for (size_t i = 0; i < defs.size(); ++i) byId[i] = {defs[i].id, (uint32_t)i};
        std::sort(byId.begin(), byId.end(),
                  [](const std::pair<uint32_t, uint32_t>& a,
                     const std::pair<uint32_t, uint32_t>& b) { return a.first < b.first; });
    }

    /// 定义下标；id = 0 / 查无 = SIZE_MAX
    size_t Find(uint32_t id) const {
        if (id == 0) return SIZE_MAX;
        auto it = std::lower_bound(
            byId.begin(), byId.end(), id,
            [](const std::pair<uint32_t, uint32_t>& e, uint32_t v) { return e.first < v; });
        if (it == byId.end() || it->first != id) return SIZE_MAX;
        return (size_t)it->second;
    }
};

/// 等级钳到 int32 域（cellLevel 预算口径；图外/未设 = −1 低于任何等级）
int32_t LevelClamped(uint32_t level) {
    return level > (uint32_t)INT32_MAX ? INT32_MAX : (int32_t)level;
}

/// 世界格 (x,y) 的地形等级；图外 / 未设 / id 不在定义表 = −1（D1「图外=未设」）
int32_t CellLevelAt(const TilemapData& tm, const TilemapLayer& layer, const IdLookup& lookup,
                    const std::vector<TerrainDefSnapshot>& defs, int32_t x, int32_t y) {
    if (x < 0 || y < 0 || (uint32_t)x >= tm.w || (uint32_t)y >= tm.h) return -1;
    const size_t idx = (size_t)y * tm.w + (uint32_t)x;
    if (idx >= layer.terrains.size()) return -1;
    const size_t di = lookup.Find(layer.terrains[idx]);
    if (di == SIZE_MAX) return -1; // 防御：解析期已证 id ∈ 定义域
    return LevelClamped(defs[di].level);
}

/// 显示格 (vx,vy) 的 code 在等级 L 下的四角掩码（bit 序见头注）
uint32_t CornerCodeAt(const TilemapData& tm, const TilemapLayer& layer,
                      const IdLookup& lookup, const std::vector<TerrainDefSnapshot>& defs,
                      int32_t vx, int32_t vy, int32_t level) {
    uint32_t code = 0;
    if (CellLevelAt(tm, layer, lookup, defs, vx - 1, vy - 1) >= level) code |= 1u;
    if (CellLevelAt(tm, layer, lookup, defs, vx, vy - 1) >= level) code |= 2u;
    if (CellLevelAt(tm, layer, lookup, defs, vx - 1, vy) >= level) code |= 4u;
    if (CellLevelAt(tm, layer, lookup, defs, vx, vy) >= level) code |= 8u;
    return code;
}

} // namespace

const TerrainDefSnapshot* FindTerrainDef(const TilemapLayer& layer, uint32_t id) {
    if (id == 0) return nullptr;
    for (const TerrainDefSnapshot& def : layer.terrainDefs)
        if (def.id == id) return &def;
    return nullptr;
}

void DeriveTerrainDisplay(const TilemapData& tm, TilemapLayer& layer) {
    const size_t dw = (size_t)tm.w + 1;
    const size_t dh = (size_t)tm.h + 1;
    const size_t dn = dw * dh;
    const size_t cellCount = (size_t)tm.w * tm.h;
    const bool gridReady = cellCount > 0 && layer.terrains.size() == cellCount;

    layer.displayLevels.resize(layer.terrainDefs.size());
    if (!gridReady) {
        // 防御：地形格未成形 = 各级全空显示（解析期断言挡在更早；增量/手改档兜底）
        for (uint32_t k = 0; k < layer.displayLevels.size(); ++k) {
            TerrainDisplayLevel& dl = layer.displayLevels[k];
            dl.level = layer.terrainDefs[k].level;
            dl.defIndex = k;
            dl.displayTiles.assign(dn, kNoTile);
        }
        return;
    }

    IdLookup lookup;
    lookup.Build(layer.terrainDefs);
    // 每格等级预算一次（int32；−1 = 图外/未设），显示格四角只读数组
    std::vector<int32_t> cellLevel(cellCount, -1);
    for (size_t i = 0; i < cellCount; ++i) {
        const size_t di = lookup.Find(layer.terrains[i]);
        if (di != SIZE_MAX) cellLevel[i] = LevelClamped(layer.terrainDefs[di].level);
    }
    auto levelAt = [&](int32_t x, int32_t y) -> int32_t {
        if (x < 0 || y < 0 || (uint32_t)x >= tm.w || (uint32_t)y >= tm.h) return -1;
        return cellLevel[(size_t)y * tm.w + (uint32_t)x];
    };

    for (uint32_t k = 0; k < layer.terrainDefs.size(); ++k) {
        const TerrainDefSnapshot& def = layer.terrainDefs[k];
        TerrainDisplayLevel& dl = layer.displayLevels[k];
        dl.level = def.level;
        dl.defIndex = k;
        dl.displayTiles.resize(dn);
        const int32_t level = LevelClamped(def.level);
        for (int32_t vy = 0; vy <= (int32_t)tm.h; ++vy) {
            for (int32_t vx = 0; vx <= (int32_t)tm.w; ++vx) {
                uint32_t code = 0;
                if (levelAt(vx - 1, vy - 1) >= level) code |= 1u;
                if (levelAt(vx, vy - 1) >= level) code |= 2u;
                if (levelAt(vx - 1, vy) >= level) code |= 4u;
                if (levelAt(vx, vy) >= level) code |= 8u;
                dl.displayTiles[(size_t)vy * dw + (size_t)vx] =
                    code == 0 ? kNoTile : def.tiles[code];
            }
        }
    }
}

TerrainDeriveUpdate DeriveTerrainDisplayAt(TilemapData& tm, TilemapLayer& layer, int32_t x,
                                           int32_t y) {
    TerrainDeriveUpdate out;
    const size_t cellCount = (size_t)tm.w * tm.h;
    if (cellCount == 0 || layer.terrains.size() != cellCount) return out;
    if (layer.displayLevels.size() != layer.terrainDefs.size()) return out;
    const size_t dw = (size_t)tm.w + 1;
    const size_t dn = dw * ((size_t)tm.h + 1);
    uint32_t dcx = 0, dcy = 0;
    tm.DisplayChunkCounts(layer, dcx, dcy);
    if (dcx == 0 || dcy == 0) return out;
    const size_t dChunks = (size_t)dcx * dcy;
    for (const TerrainDisplayLevel& dl : layer.displayLevels)
        if (dl.displayTiles.size() != dn || dl.chunkEpoch.size() != dChunks) return out;
    if (x < 0 || y < 0 || (uint32_t)x >= tm.w || (uint32_t)y >= tm.h) return out;

    IdLookup lookup;
    lookup.Build(layer.terrainDefs);
    // 闭包 = 4 显示格；每格只在任一子层真变时计入 changedTiles
    static constexpr int32_t kDx[4] = {0, 1, 0, 1};
    static constexpr int32_t kDy[4] = {0, 0, 1, 1};
    uint32_t chunks_[4] = {};
    int nChunk = 0;
    for (int i = 0; i < 4; ++i) {
        const int32_t vx = x + kDx[i];
        const int32_t vy = y + kDy[i];
        bool cellChanged = false;
        for (uint32_t k = 0; k < layer.displayLevels.size(); ++k) {
            const TerrainDefSnapshot& def = layer.terrainDefs[k];
            const uint32_t code = CornerCodeAt(tm, layer, lookup, layer.terrainDefs, vx, vy,
                                               LevelClamped(def.level));
            const uint32_t val = code == 0 ? kNoTile : def.tiles[code];
            uint32_t& slot = layer.displayLevels[k].displayTiles[(size_t)vy * dw + (size_t)vx];
            if (slot == val) continue;
            slot = val;
            cellChanged = true;
        }
        if (!cellChanged) continue;
        ++out.changedTiles;
        const uint32_t ci = ((uint32_t)vy / kTilemapChunk) * dcx +
                            ((uint32_t)vx / kTilemapChunk);
        bool seen = false;
        for (int j = 0; j < nChunk; ++j)
            if (chunks_[j] == ci) seen = true;
        if (!seen && nChunk < 4) chunks_[nChunk++] = ci;
    }
    std::sort(chunks_, chunks_ + nChunk);
    for (int i = 0; i < nChunk; ++i) {
        for (TerrainDisplayLevel& dl : layer.displayLevels)
            dl.chunkEpoch[chunks_[i]] = ++tm.resolveEpoch;
        ++out.bumpedChunks;
    }
    return out;
}

uint32_t TerrainCornerCode(const TilemapData& tm, const TilemapLayer& layer, int32_t vx,
                           int32_t vy, uint32_t subLayer) {
    if (subLayer >= layer.terrainDefs.size()) return 0;
    if (vx < 0 || vy < 0 || (uint32_t)vx > tm.w || (uint32_t)vy > tm.h) return 0;
    IdLookup lookup;
    lookup.Build(layer.terrainDefs);
    return CornerCodeAt(tm, layer, lookup, layer.terrainDefs, vx, vy,
                        LevelClamped(layer.terrainDefs[subLayer].level));
}

} // namespace lemon::ecs
