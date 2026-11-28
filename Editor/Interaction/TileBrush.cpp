// Lemon 编辑器 — 瓦片笔刷纯逻辑实现（M9 批④ T4；契约见头注；M12 批③ 多层化）
#include "Interaction/TileBrush.h"

#include <algorithm>
#include <cstdlib>
#include <vector>

#include "ECS/TilemapAutotile.h"

namespace lemon::editor {
namespace {

/// 值域：哨兵恒合法（未画）；普通瓦须在 tileset 快照内
bool InDomain(const ecs::TilemapLayer& layer, uint32_t tile) {
    if (tile == ecs::kNoTile) return true;
    return tile < layer.tileGroups.size() && tile < layer.tileSolid.size();
}

} // namespace

bool TilemapPaintReady(const ecs::TilemapData& tm, const ecs::TilemapLayer& layer) {
    const size_t n = (size_t)tm.w * tm.h;
    return layer.resolved && n > 0 && layer.tiles.size() == n && tm.walkable.size() == n &&
           layer.tileGroups.size() == layer.tileSolid.size() && !layer.tileGroups.empty() &&
           tm.chunksX > 0 && tm.chunksY > 0 &&
           layer.chunkEpoch.size() == (size_t)tm.chunksX * tm.chunksY;
}

TilePaintResult PaintCell(ecs::TilemapData& tm, ecs::TilemapLayer& layer, int32_t x,
                          int32_t y, uint32_t tile) {
    if (x < 0 || y < 0 || (uint32_t)x >= tm.w || (uint32_t)y >= tm.h) return {};
    if (!TilemapPaintReady(tm, layer) || !InDomain(layer, tile)) return {};
    const ecs::AutotileUpdate up =
        ecs::AutotilePaintTile(tm, layer, (uint32_t)x, (uint32_t)y, tile);
    return {1, up.changedTiles};
}

TilePaintResult PaintLine(ecs::TilemapData& tm, ecs::TilemapLayer& layer, int32_t x0,
                          int32_t y0, int32_t x1, int32_t y1, uint32_t tile) {
    TilePaintResult out;
    int32_t dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int32_t dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int32_t err = dx + dy;
    int32_t x = x0, y = y0;
    for (;;) {
        const TilePaintResult r = PaintCell(tm, layer, x, y, tile);
        out.writes += r.writes;
        out.changed += r.changed;
        if (x == x1 && y == y1) break;
        const int32_t e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y += sy;
        }
    }
    return out;
}

TilePaintResult PaintRect(ecs::TilemapData& tm, ecs::TilemapLayer& layer, int32_t x0,
                          int32_t y0, int32_t x1, int32_t y1, uint32_t tile) {
    TilePaintResult out;
    if (x0 > x1) std::swap(x0, x1);
    if (y0 > y1) std::swap(y0, y1);
    const int32_t xa = std::max<int32_t>(0, x0);
    const int32_t ya = std::max<int32_t>(0, y0);
    const int32_t xb = std::min<int32_t>((int32_t)tm.w - 1, x1);
    const int32_t yb = std::min<int32_t>((int32_t)tm.h - 1, y1);
    if (xb < xa || yb < ya) return out;
    for (int32_t y = ya; y <= yb; ++y)
        for (int32_t x = xa; x <= xb; ++x) {
            const TilePaintResult r = PaintCell(tm, layer, x, y, tile);
            out.writes += r.writes;
            out.changed += r.changed;
        }
    return out;
}

TilePaintResult FloodFill(ecs::TilemapData& tm, ecs::TilemapLayer& layer, int32_t x,
                          int32_t y, uint32_t tile) {
    TilePaintResult out;
    if (x < 0 || y < 0 || (uint32_t)x >= tm.w || (uint32_t)y >= tm.h) return out;
    if (!TilemapPaintReady(tm, layer) || !InDomain(layer, tile)) return out;
    const size_t n = (size_t)tm.w * tm.h;
    const uint32_t target = layer.tiles[(size_t)y * tm.w + (uint32_t)x];
    if (target == tile) return out;
    std::vector<uint8_t> seen(n, 0);
    std::vector<uint32_t> queue;
    queue.reserve(64);
    const uint32_t start = (uint32_t)y * tm.w + (uint32_t)x;
    seen[start] = 1;
    queue.push_back(start);
    size_t head = 0;
    while (head < queue.size()) {
        const uint32_t idx = queue[head++];
        const uint32_t cx = idx % tm.w, cy = idx / tm.w;
        const TilePaintResult r = PaintCell(tm, layer, (int32_t)cx, (int32_t)cy, tile);
        out.writes += r.writes;
        out.changed += r.changed;
        // 4 邻域（图内 + 未访问 + 仍为目标瓦值）
        static constexpr int32_t kDx[4] = {1, -1, 0, 0};
        static constexpr int32_t kDy[4] = {0, 0, 1, -1};
        for (int k = 0; k < 4; ++k) {
            const int32_t nx = (int32_t)cx + kDx[k];
            const int32_t ny = (int32_t)cy + kDy[k];
            if (nx < 0 || ny < 0 || (uint32_t)nx >= tm.w || (uint32_t)ny >= tm.h) continue;
            const uint32_t ni = (uint32_t)ny * tm.w + (uint32_t)nx;
            if (seen[ni] || layer.tiles[ni] != target) continue;
            seen[ni] = 1;
            queue.push_back(ni);
        }
    }
    return out;
}

uint32_t PickTile(const ecs::TilemapData& tm, const ecs::TilemapLayer& layer, int32_t x,
                  int32_t y) {
    if (x < 0 || y < 0 || (uint32_t)x >= tm.w || (uint32_t)y >= tm.h ||
        layer.tiles.size() != (size_t)tm.w * tm.h)
        return ecs::kNoTile;
    return layer.tiles[(size_t)y * tm.w + (uint32_t)x];
}

uint32_t PickTileAcrossLayers(const ecs::TilemapData& tm, int32_t x, int32_t y,
                              uint32_t* hitLayerId) {
    if (hitLayerId) *hitLayerId = 0;
    if (x < 0 || y < 0 || (uint32_t)x >= tm.w || (uint32_t)y >= tm.h) return ecs::kNoTile;
    const size_t idx = (size_t)y * tm.w + (uint32_t)x;
    const size_t n = (size_t)tm.w * tm.h;
    for (const ecs::TilemapLayer& layer : tm.layers) {
        if (!layer.enabled || !layer.resolved || layer.tiles.size() != n) continue;
        const uint32_t t = layer.tiles[idx];
        if (t == ecs::kNoTile) continue;
        if (hitLayerId) *hitLayerId = layer.id;
        return t;
    }
    return ecs::kNoTile;
}

std::vector<TileCellChange> DiffTiles(const std::vector<uint32_t>& before,
                                      const ecs::TilemapLayer& layer) {
    std::vector<TileCellChange> out;
    if (before.size() != layer.tiles.size()) return out;
    for (size_t i = 0; i < before.size(); ++i) {
        if (before[i] == layer.tiles[i]) continue;
        out.push_back({(uint32_t)i, before[i], layer.tiles[i]});
    }
    return out;
}

uint32_t ApplyTileChanges(ecs::TilemapData& tm, ecs::TilemapLayer& layer,
                          const std::vector<TileCellChange>& changes, bool undo) {
    const size_t n = (size_t)tm.w * tm.h;
    if (n == 0 || layer.tiles.size() != n || tm.walkable.size() != n) return 0;
    uint32_t applied = 0;
    std::vector<uint32_t> chunks;
    chunks.reserve(changes.size() / 4 + 1);
    const bool chunked = tm.chunksX > 0 && tm.chunksY > 0 &&
                         layer.chunkEpoch.size() == (size_t)tm.chunksX * tm.chunksY;
    for (const TileCellChange& c : changes) {
        if (c.idx >= n) continue;
        const uint32_t value = undo ? c.before : c.after;
        if (layer.tiles[c.idx] == value) continue;
        layer.tiles[c.idx] = value;
        // 合并 walkable 由当前所有碰撞层 + 各层最新 solid 快照重导（solid 编辑后
        // Undo 仍以最新 solid 为准；非碰撞层落笔不影响碰撞面）
        tm.RecomputeWalkableAt((int32_t)(c.idx % tm.w), (int32_t)(c.idx / tm.w));
        ++applied;
        if (chunked) {
            const uint32_t x = c.idx % tm.w, y = c.idx / tm.w;
            chunks.push_back((y / ecs::kTilemapChunk) * tm.chunksX +
                             (x / ecs::kTilemapChunk));
        }
    }
    if (chunked && !chunks.empty()) {
        std::sort(chunks.begin(), chunks.end());
        chunks.erase(std::unique(chunks.begin(), chunks.end()), chunks.end());
        for (uint32_t ci : chunks) layer.chunkEpoch[ci] = ++tm.resolveEpoch;
    }
    return applied;
}

} // namespace lemon::editor
