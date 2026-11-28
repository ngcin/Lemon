// Lemon 引擎 — 自动瓦片落笔重算实现（M9 批③ T2；契约见头注；M12 批③ 多层化）
#include "ECS/TilemapAutotile.h"

#include <algorithm>

#include "ECS/AutotileRule.h"

namespace lemon::ecs {
namespace {

uint32_t GroupOf(const TilemapLayer& layer, uint32_t tile) {
    return tile < layer.tileGroups.size() ? layer.tileGroups[tile] : UINT32_MAX;
}

bool BaseReady(const TilemapData& tm, const TilemapLayer& layer) {
    const size_t n = (size_t)tm.w * tm.h;
    return layer.resolved && n > 0 && layer.tiles.size() == n && tm.walkable.size() == n &&
           tm.chunksX > 0 && tm.chunksY > 0 &&
           layer.chunkEpoch.size() == (size_t)tm.chunksX * tm.chunksY;
}

bool AutotileReady(const TilemapData& tm, const TilemapLayer& layer) {
    return BaseReady(tm, layer) && layer.hasAutotile && layer.maskToTile.size() == 256;
}

/// 单次落笔事务：净变化格去重（≤9）+ 受影响 chunk 去重（≤4），结束时升序 bump；
/// 每次瓦改变同步合并 walkable（哨兵/非碰撞层由 RecomputeWalkableAt 统一判）。
class WriteTxn {
public:
    WriteTxn(TilemapData& tm, TilemapLayer& layer) : tm_(tm), layer_(layer) {}

    void SetTile(size_t idx, uint32_t tile) {
        if (layer_.tiles[idx] == tile) return;
        layer_.tiles[idx] = tile;
        tm_.RecomputeWalkableAt((int32_t)(idx % tm_.w), (int32_t)(idx / tm_.w));
        MarkChanged(idx);
    }

    void MarkChanged(size_t idx) {
        for (int i = 0; i < nChanged_; ++i)
            if (changed_[i] == idx) return;
        if (nChanged_ < 9) changed_[nChanged_++] = idx;
        const uint32_t ci = ChunkOf(idx);
        for (int i = 0; i < nChunk_; ++i)
            if (chunks_[i] == ci) return;
        if (nChunk_ < 4) chunks_[nChunk_++] = ci;
    }

    AutotileUpdate Finish() {
        std::sort(chunks_, chunks_ + nChunk_);
        for (int i = 0; i < nChunk_; ++i) layer_.chunkEpoch[chunks_[i]] = ++tm_.resolveEpoch;
        return AutotileUpdate{(uint32_t)nChanged_, (uint32_t)nChunk_};
    }

private:
    uint32_t ChunkOf(size_t idx) const {
        const uint32_t x = (uint32_t)(idx % tm_.w);
        const uint32_t y = (uint32_t)(idx / tm_.w);
        return (y / kTilemapChunk) * tm_.chunksX + (x / kTilemapChunk);
    }

    TilemapData& tm_;
    TilemapLayer& layer_;
    size_t changed_[9] = {};
    uint32_t chunks_[4] = {};
    int nChanged_ = 0;
    int nChunk_ = 0;
};

void RecomputeCell(TilemapData& tm, TilemapLayer& layer, WriteTxn& txn, uint32_t x,
                   uint32_t y) {
    const size_t idx = (size_t)y * tm.w + x;
    if (GroupOf(layer, layer.tiles[idx]) != layer.autotileGroup) return;
    txn.SetTile(idx, layer.maskToTile[AutotileNeighborMask(tm, layer, x, y)]);
}

void RecomputeNeighborhood(TilemapData& tm, TilemapLayer& layer, WriteTxn& txn, uint32_t cx,
                           uint32_t cy, bool skipCenter) {
    const int32_t x0 = std::max<int32_t>(0, (int32_t)cx - 1);
    const int32_t y0 = std::max<int32_t>(0, (int32_t)cy - 1);
    const int32_t x1 = std::min<int32_t>((int32_t)tm.w - 1, (int32_t)cx + 1);
    const int32_t y1 = std::min<int32_t>((int32_t)tm.h - 1, (int32_t)cy + 1);
    for (int32_t y = y0; y <= y1; ++y) {
        for (int32_t x = x0; x <= x1; ++x) {
            if (skipCenter && (uint32_t)x == cx && (uint32_t)y == cy) continue;
            RecomputeCell(tm, layer, txn, (uint32_t)x, (uint32_t)y);
        }
    }
}

} // namespace

uint8_t AutotileNeighborMask(const TilemapData& tm, const TilemapLayer& layer, uint32_t x,
                             uint32_t y) {
    static constexpr int32_t kDx[8] = {0, 1, 1, 1, 0, -1, -1, -1};
    static constexpr int32_t kDy[8] = {-1, -1, 0, 1, 1, 1, 0, -1};
    uint8_t mask = 0;
    for (int i = 0; i < 8; ++i) {
        const int32_t nx = (int32_t)x + kDx[i];
        const int32_t ny = (int32_t)y + kDy[i];
        if (nx < 0 || ny < 0 || (uint32_t)nx >= tm.w || (uint32_t)ny >= tm.h) continue;
        if (GroupOf(layer, layer.tiles[(size_t)ny * tm.w + (uint32_t)nx]) ==
            layer.autotileGroup)
            mask |= (uint8_t)(1u << i);
    }
    return CanonicalAutotileMask(mask);
}

AutotileUpdate AutotileRecompute3x3(TilemapData& tm, TilemapLayer& layer, uint32_t cx,
                                    uint32_t cy) {
    if (!AutotileReady(tm, layer) || cx >= tm.w || cy >= tm.h) return {};
    WriteTxn txn(tm, layer);
    RecomputeNeighborhood(tm, layer, txn, cx, cy, /*skipCenter=*/false);
    return txn.Finish();
}

AutotileUpdate AutotilePaintTile(TilemapData& tm, TilemapLayer& layer, uint32_t x,
                                 uint32_t y, uint32_t tile) {
    if (!BaseReady(tm, layer) || x >= tm.w || y >= tm.h) return {};
    if (tile != kNoTile && (tile >= layer.tileGroups.size() || tile >= layer.tileSolid.size()))
        return {};
    const size_t idx = (size_t)y * tm.w + x;
    const uint32_t oldTile = layer.tiles[idx];
    WriteTxn txn(tm, layer);
    // 先落笔（邻格掩码依赖本格组），本格最终变体由邻域掩码决定；邻格变体同组，
    // 不影响连通性，故顺序无环。净变化对旧值计（种子—重算不应记两次）。
    // 哨兵 = 未画：直接落笔，不进自动瓦变体（D4）。
    uint32_t finalTile = tile;
    if (tile != kNoTile && AutotileReady(tm, layer) &&
        GroupOf(layer, tile) == layer.autotileGroup)
        finalTile = layer.maskToTile[AutotileNeighborMask(tm, layer, x, y)];
    layer.tiles[idx] = finalTile;
    tm.RecomputeWalkableAt((int32_t)x, (int32_t)y);
    if (finalTile != oldTile) txn.MarkChanged(idx);
    if (AutotileReady(tm, layer))
        RecomputeNeighborhood(tm, layer, txn, x, y, /*skipCenter=*/true);
    return txn.Finish();
}

AutotileUpdate AutotilePaintGroup(TilemapData& tm, TilemapLayer& layer, uint32_t x,
                                  uint32_t y) {
    if (!AutotileReady(tm, layer) || x >= tm.w || y >= tm.h) return {};
    return AutotilePaintTile(tm, layer, x, y, layer.maskToTile[255]);
}

} // namespace lemon::ecs
