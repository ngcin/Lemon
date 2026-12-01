// Lemon 编辑器 — 图层操作纯逻辑实现（M12 批⑤a；ADR-027 D2/D3/D10/D11）
#include "Layers/TilemapLayerOps.h"

#include <algorithm>

#include "Components/CoreComponents.h" // Transform2D（视图与提取精灵段一致）
#include "Components/RenderComponents.h"
#include "ECS/Scene.h"
#include "ECS/TerrainDerive.h" // M14 批②a：地形层清空后全量重派生

namespace lemon::editor::layers {

size_t IndexOf(const ecs::TilemapData& tm, uint32_t layerId) {
    if (layerId == 0) return SIZE_MAX;
    for (size_t i = 0; i < tm.layers.size(); ++i)
        if (tm.layers[i].id == layerId) return i;
    return SIZE_MAX;
}

size_t AboveCount(const ecs::TilemapData& tm) {
    size_t n = 0;
    while (n < tm.layers.size() && tm.layers[n].order >= 0) ++n;
    return n;
}

bool IsAbove(const ecs::TilemapLayer& layer) { return layer.order >= 0; }

uint32_t CountPainted(const ecs::TilemapLayer& layer) {
    uint32_t n = 0;
    for (uint32_t t : layer.tiles) n += t != ecs::kNoTile ? 1u : 0u;
    return n;
}

uint32_t CountYSorted(ecs::Scene& scene) {
    // 口径与 SceneExtractor::Extract 精灵段一致：同视图（Transform2D ∧
    // SpriteRenderer），kSrEnabled 勾选才参与排序——未启用/未勾 Y 排序的不计
    uint32_t n = 0;
    for (auto [ent, tf, sr] : scene.View<ecs::Transform2D, ecs::SpriteRenderer>().each()) {
        (void)ent;
        (void)tf;
        n += (sr.flags & ecs::kSrEnabled) && (sr.flags & ecs::kSrYSort) ? 1u : 0u;
    }
    return n;
}

void RebuildOrders(ecs::TilemapData& tm, size_t aboveCount) {
    const size_t n = tm.layers.size();
    aboveCount = std::min(aboveCount, n);
    for (size_t i = 0; i < aboveCount; ++i)
        tm.layers[i].order = (int16_t)(32767 - (int)i);
    const size_t below = n - aboveCount;
    for (size_t j = 0; j < below; ++j)
        tm.layers[aboveCount + j].order = (int16_t)(-32768 + (int)(below - 1 - j));
}

std::string TruncateUtf8(const std::string& text, size_t maxBytes) {
    if (text.size() <= maxBytes) return text;
    size_t n = maxBytes;
    while (n > 0 && ((unsigned char)text[n] & 0xC0) == 0x80) --n; // 落在续字节 → 回退到字符头
    return text.substr(0, n);
}

bool NameValid(const ecs::TilemapData& tm, const std::string& name, uint32_t exceptId) {
    if (name.empty() || name.size() > ecs::kTilemapMaxLayerName) return false;
    for (const ecs::TilemapLayer& l : tm.layers)
        if (l.id != exceptId && l.name == name) return false;
    return true;
}

std::string UniqueName(const ecs::TilemapData& tm, const std::string& base) {
    const std::string stem =
        TruncateUtf8(base.empty() ? std::string("Layer") : base,
                     ecs::kTilemapMaxLayerName);
    if (NameValid(tm, stem, 0)) return stem;
    for (uint32_t k = 2;; ++k) {
        const std::string suffix = " " + std::to_string(k);
        const std::string candidate =
            TruncateUtf8(stem, ecs::kTilemapMaxLayerName - suffix.size()) + suffix;
        if (NameValid(tm, candidate, 0)) return candidate;
    }
}

ecs::TilemapLayer* CreateLayer(ecs::TilemapData& tm, const std::string& name,
                               uint64_t tilesetGuid) {
    if (!NameValid(tm, name, 0)) return nullptr;
    const uint32_t id = tm.NewLayerId();
    if (id == 0) return nullptr;
    const size_t above = AboveCount(tm);
    ecs::TilemapLayer layer;
    layer.id = id;
    layer.name = name;
    layer.tilesetGuid = tilesetGuid;
    layer.collision = true;
    layer.enabled = true;
    layer.tiles.assign((size_t)tm.w * tm.h, ecs::kNoTile);
    tm.layers.insert(tm.layers.begin() + (std::ptrdiff_t)above, std::move(layer));
    RebuildOrders(tm, above);
    return &tm.layers[above];
}

ecs::TilemapLayer* DuplicateLayer(ecs::TilemapData& tm, uint32_t srcId) {
    const size_t src = IndexOf(tm, srcId);
    if (src == SIZE_MAX) return nullptr;
    const uint32_t id = tm.NewLayerId();
    if (id == 0) return nullptr;
    const size_t above = AboveCount(tm);
    const bool srcAbove = src < above;
    ecs::TilemapLayer copy = tm.layers[src];
    copy.id = id;
    copy.name = UniqueName(tm, tm.layers[src].name);
    tm.layers.insert(tm.layers.begin() + (std::ptrdiff_t)src, std::move(copy));
    RebuildOrders(tm, above + (srcAbove ? 1u : 0u));
    return &tm.layers[src];
}

bool DeleteLayer(ecs::TilemapData& tm, uint32_t layerId) {
    const size_t idx = IndexOf(tm, layerId);
    if (idx == SIZE_MAX) return false;
    const size_t above = AboveCount(tm);
    tm.layers.erase(tm.layers.begin() + (std::ptrdiff_t)idx);
    RebuildOrders(tm, above - (idx < above ? 1u : 0u));
    return true;
}

bool RenameLayer(ecs::TilemapData& tm, uint32_t layerId, const std::string& name) {
    ecs::TilemapLayer* l = tm.LayerById(layerId);
    if (!l || !NameValid(tm, name, layerId)) return false;
    l->name = name;
    return true;
}

bool MoveLayerBefore(ecs::TilemapData& tm, uint32_t layerId, uint32_t beforeId,
                     bool targetAbove) {
    const size_t src = IndexOf(tm, layerId);
    if (src == SIZE_MAX) return false;
    size_t dst = beforeId == 0 ? tm.layers.size() : IndexOf(tm, beforeId);
    if (dst == SIZE_MAX || dst == src) return false;
    const size_t sep = AboveCount(tm);
    const bool srcAbove = src < sep;
    if (src < dst) --dst;
    const size_t baseAbove = sep - (srcAbove ? 1u : 0u);
    if (targetAbove)
        dst = std::min(dst, baseAbove);
    else
        dst = std::max(dst, baseAbove);
    const size_t newAbove = baseAbove + (targetAbove ? 1u : 0u);
    if (src == dst && newAbove == sep) return false; // 原位
    ecs::TilemapLayer moving = std::move(tm.layers[src]);
    tm.layers.erase(tm.layers.begin() + (std::ptrdiff_t)src);
    tm.layers.insert(tm.layers.begin() + (std::ptrdiff_t)dst, std::move(moving));
    RebuildOrders(tm, newAbove);
    return true;
}

bool MoveLayerToSide(ecs::TilemapData& tm, uint32_t layerId, bool above) {
    const size_t src = IndexOf(tm, layerId);
    if (src == SIZE_MAX) return false;
    const size_t sep = AboveCount(tm);
    const bool srcAbove = src < sep;
    const size_t baseAbove = sep - (srcAbove ? 1u : 0u);
    const size_t dst = baseAbove;
    const size_t newAbove = baseAbove + (above ? 1u : 0u);
    if (src == dst && newAbove == sep) return false; // 已在该段贴实体位
    ecs::TilemapLayer moving = std::move(tm.layers[src]);
    tm.layers.erase(tm.layers.begin() + (std::ptrdiff_t)src);
    tm.layers.insert(tm.layers.begin() + (std::ptrdiff_t)dst, std::move(moving));
    RebuildOrders(tm, newAbove);
    return true;
}

bool MoveLayerWithinSegment(ecs::TilemapData& tm, uint32_t layerId, int delta) {
    const size_t src = IndexOf(tm, layerId);
    if (src == SIZE_MAX || delta == 0) return false;
    const size_t sep = AboveCount(tm);
    const bool srcAbove = src < sep;
    const size_t start = srcAbove ? 0 : sep;
    const size_t end = srcAbove ? sep : tm.layers.size();
    const long target = (long)src + delta;
    if (target < (long)start || target >= (long)end) return false;
    ecs::TilemapLayer moving = std::move(tm.layers[src]);
    tm.layers.erase(tm.layers.begin() + (std::ptrdiff_t)src);
    tm.layers.insert(tm.layers.begin() + (std::ptrdiff_t)target, std::move(moving));
    RebuildOrders(tm, sep);
    return true;
}

uint32_t SetLayerTileset(ecs::TilemapData& tm, uint32_t layerId, uint64_t tilesetGuid,
                         size_t tileCount) {
    ecs::TilemapLayer* l = tm.LayerById(layerId);
    if (!l) return 0;
    l->tilesetGuid = tilesetGuid;
    uint32_t changed = 0;
    if (tileCount == 0) return 0;
    for (uint32_t& t : l->tiles) {
        if (t == ecs::kNoTile || t < tileCount) continue;
        t = ecs::kNoTile;
        ++changed;
    }
    return changed;
}

uint32_t ClearLayer(ecs::TilemapData& tm, uint32_t layerId) {
    ecs::TilemapLayer* l = tm.LayerById(layerId);
    if (!l) return 0;
    // M14 批②a（ADR-029 D3）：地形层清 terrains（全 0 = 未设置）+ 全量重派生
    //（显示瓦全变 kNoTile）+ 各级显示 chunk 全 bump；普通层路径逐字不变
    if (l->kind == ecs::TilemapLayerKind::Terrain) {
        uint32_t painted = 0;
        for (uint32_t id : l->terrains) painted += id != 0 ? 1u : 0u;
        if (painted == 0) return 0;
        std::fill(l->terrains.begin(), l->terrains.end(), 0);
        ecs::DeriveTerrainDisplay(tm, *l);
        for (ecs::TerrainDisplayLevel& dl : l->displayLevels)
            for (uint32_t& e : dl.chunkEpoch) e = ++tm.resolveEpoch;
        tm.RebuildMergedWalkable();
        return painted;
    }
    const uint32_t painted = CountPainted(*l);
    if (painted == 0) return 0;
    std::fill(l->tiles.begin(), l->tiles.end(), ecs::kNoTile);
    if (tm.chunksX > 0 && tm.chunksY > 0 &&
        l->chunkEpoch.size() == (size_t)tm.chunksX * tm.chunksY) {
        for (uint32_t& e : l->chunkEpoch) e = ++tm.resolveEpoch;
    }
    tm.RebuildMergedWalkable();
    return painted;
}

} // namespace lemon::editor::layers
