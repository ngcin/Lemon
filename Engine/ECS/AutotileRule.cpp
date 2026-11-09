// Lemon 引擎 — 自动瓦片 47 类规则实现（M9 批③ T1；契约见头注）
#include "ECS/AutotileRule.h"

namespace lemon::ecs {
namespace {

constexpr uint8_t kEdgeMask = kAutotileN | kAutotileE | kAutotileS | kAutotileW;

} // namespace

uint8_t CanonicalAutotileMask(uint8_t mask) {
    const uint8_t edges = mask & kEdgeMask;
    uint8_t out = edges;
    // 角落位仅在相邻两边均连通时保留（否则视觉由边描边主导，状态不可达）
    if ((edges & (kAutotileN | kAutotileE)) == (kAutotileN | kAutotileE))
        out |= mask & kAutotileNE;
    if ((edges & (kAutotileE | kAutotileS)) == (kAutotileE | kAutotileS))
        out |= mask & kAutotileSE;
    if ((edges & (kAutotileS | kAutotileW)) == (kAutotileS | kAutotileW))
        out |= mask & kAutotileSW;
    if ((edges & (kAutotileW | kAutotileN)) == (kAutotileW | kAutotileN))
        out |= mask & kAutotileNW;
    return out;
}

const std::array<uint8_t, kAutotileVariantCount>& AutotileCanonicalMasks() {
    // 冻结常量（升序）；测试钉 47 项 / 和 5100 / 每类原像分布
    static const std::array<uint8_t, kAutotileVariantCount> kMasks = {
        0,   1,   4,   5,   7,   16,  17,  20,  21,  23,  28,  29,
        31,  64,  65,  68,  69,  71,  80,  81,  84,  85,  87,  92,
        93,  95,  112, 113, 116, 117, 119, 124, 125, 127, 193, 197,
        199, 209, 213, 215, 221, 223, 241, 245, 247, 253, 255,
    };
    return kMasks;
}

std::vector<uint32_t> BuildAutotileTable(const std::vector<uint32_t>& canonicalTileOf47) {
    if (canonicalTileOf47.size() != kAutotileVariantCount) return {};
    const auto& canonical = AutotileCanonicalMasks();
    uint32_t tileOfMask[256] = {};
    for (size_t i = 0; i < canonical.size(); ++i)
        tileOfMask[canonical[i]] = canonicalTileOf47[i];
    std::vector<uint32_t> table(256);
    for (uint32_t m = 0; m < 256; ++m)
        table[m] = tileOfMask[CanonicalAutotileMask((uint8_t)m)];
    return table;
}

bool ValidateAutotileTable(const std::vector<uint32_t>& maskToTile, std::string& error) {
    error.clear();
    if (maskToTile.size() != 256) {
        error = "autotile: maskToTile must be 256 entries";
        return false;
    }
    for (uint32_t m = 0; m < 256; ++m) {
        const uint8_t canonical = CanonicalAutotileMask((uint8_t)m);
        if (maskToTile[m] != maskToTile[canonical]) {
            error = "autotile: maskToTile inconsistent at mask " + std::to_string(m) +
                    " (canonical " + std::to_string((int)canonical) + ")";
            return false;
        }
    }
    return true;
}

} // namespace lemon::ecs
