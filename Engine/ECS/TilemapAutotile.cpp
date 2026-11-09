// Lemon 引擎 — 自动瓦片落笔重算实现（M9 批③ T2；契约见头注）
#include "ECS/TilemapAutotile.h"

#include <algorithm>

#include "ECS/AutotileRule.h"

namespace lemon::ecs {
namespace {

uint32_t GroupOf(const TilemapData& tm, uint32_t tile) {
    return tile < tm.tileGroups.size() ? tm.tileGroups[tile] : UINT32_MAX;
}

uint8_t WalkableOf(const TilemapData& tm, uint32_t tile) {
    return tile < tm.tileSolid.size() && tm.tileSolid[tile] ? 0 : 1;
}

bool BaseReady(const TilemapData& tm) {
    const size_t n = (size_t)tm.w * tm.h;
    return tm.resolved && n > 0 && tm.tiles.size() == n && tm.walkable.size() == n &&
           tm.chunksX > 0 && tm.chunksY > 0 &&
           tm.chunkEpoch.size() == (size_t)tm.chunksX * tm.chunksY;
}

bool AutotileReady(const TilemapData& tm) {
    return BaseReady(tm) && tm.hasAutotile && tm.maskToTile.size() == 256;
}

/// 单次落笔事务：净变化格去重（≤9）+ 受影响 chunk 去重（≤4），结束时升序 bump
class WriteTxn {
public:
    explicit WriteTxn(TilemapData& tm) : tm_(tm) {}

    void SetTile(size_t idx, uint32_t tile) {
        if (tm_.tiles[idx] == tile) return;
        tm_.tiles[idx] = tile;
        tm_.walkable[idx] = WalkableOf(tm_, tile);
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
        for (int i = 0; i < nChunk_; ++i) tm_.chunkEpoch[chunks_[i]] = ++tm_.resolveEpoch;
        return AutotileUpdate{(uint32_t)nChanged_, (uint32_t)nChunk_};
    }

private:
    uint32_t ChunkOf(size_t idx) const {
        const uint32_t x = (uint32_t)(idx % tm_.w);
        const uint32_t y = (uint32_t)(idx / tm_.w);
        return (y / kTilemapChunk) * tm_.chunksX + (x / kTilemapChunk);
    }

    TilemapData& tm_;
    size_t changed_[9] = {};
    uint32_t chunks_[4] = {};
    int nChanged_ = 0;
    int nChunk_ = 0;
};

void RecomputeCell(TilemapData& tm, WriteTxn& txn, uint32_t x, uint32_t y) {
    const size_t idx = (size_t)y * tm.w + x;
    if (GroupOf(tm, tm.tiles[idx]) != tm.autotileGroup) return;
    txn.SetTile(idx, tm.maskToTile[AutotileNeighborMask(tm, x, y)]);
}

void RecomputeNeighborhood(TilemapData& tm, WriteTxn& txn, uint32_t cx, uint32_t cy,
                           bool skipCenter) {
    const int32_t x0 = std::max<int32_t>(0, (int32_t)cx - 1);
    const int32_t y0 = std::max<int32_t>(0, (int32_t)cy - 1);
    const int32_t x1 = std::min<int32_t>((int32_t)tm.w - 1, (int32_t)cx + 1);
    const int32_t y1 = std::min<int32_t>((int32_t)tm.h - 1, (int32_t)cy + 1);
    for (int32_t y = y0; y <= y1; ++y) {
        for (int32_t x = x0; x <= x1; ++x) {
            if (skipCenter && (uint32_t)x == cx && (uint32_t)y == cy) continue;
            RecomputeCell(tm, txn, (uint32_t)x, (uint32_t)y);
        }
    }
}

} // namespace

uint8_t AutotileNeighborMask(const TilemapData& tm, uint32_t x, uint32_t y) {
    static constexpr int32_t kDx[8] = {0, 1, 1, 1, 0, -1, -1, -1};
    static constexpr int32_t kDy[8] = {-1, -1, 0, 1, 1, 1, 0, -1};
    uint8_t mask = 0;
    for (int i = 0; i < 8; ++i) {
        const int32_t nx = (int32_t)x + kDx[i];
        const int32_t ny = (int32_t)y + kDy[i];
        if (nx < 0 || ny < 0 || (uint32_t)nx >= tm.w || (uint32_t)ny >= tm.h) continue;
        if (GroupOf(tm, tm.tiles[(size_t)ny * tm.w + (uint32_t)nx]) == tm.autotileGroup)
            mask |= (uint8_t)(1u << i);
    }
    return CanonicalAutotileMask(mask);
}

AutotileUpdate AutotileRecompute3x3(TilemapData& tm, uint32_t cx, uint32_t cy) {
    if (!AutotileReady(tm) || cx >= tm.w || cy >= tm.h) return {};
    WriteTxn txn(tm);
    RecomputeNeighborhood(tm, txn, cx, cy, /*skipCenter=*/false);
    return txn.Finish();
}

AutotileUpdate AutotilePaintTile(TilemapData& tm, uint32_t x, uint32_t y, uint32_t tile) {
    if (!BaseReady(tm) || x >= tm.w || y >= tm.h || tile >= tm.tileGroups.size() ||
        tile >= tm.tileSolid.size())
        return {};
    const size_t idx = (size_t)y * tm.w + x;
    const uint32_t oldTile = tm.tiles[idx];
    WriteTxn txn(tm);
    // 先落笔（邻格掩码依赖本格组），本格最终变体由邻域掩码决定；邻格变体同组，
    // 不影响连通性，故顺序无环。净变化对旧值计（种子—重算不应记两次）。
    uint32_t finalTile = tile;
    if (AutotileReady(tm) && GroupOf(tm, tile) == tm.autotileGroup)
        finalTile = tm.maskToTile[AutotileNeighborMask(tm, x, y)];
    tm.tiles[idx] = finalTile;
    tm.walkable[idx] = WalkableOf(tm, finalTile);
    if (finalTile != oldTile) txn.MarkChanged(idx);
    if (AutotileReady(tm)) RecomputeNeighborhood(tm, txn, x, y, /*skipCenter=*/true);
    return txn.Finish();
}

AutotileUpdate AutotilePaintGroup(TilemapData& tm, uint32_t x, uint32_t y) {
    if (!AutotileReady(tm) || x >= tm.w || y >= tm.h) return {};
    return AutotilePaintTile(tm, x, y, tm.maskToTile[255]);
}

} // namespace lemon::ecs
