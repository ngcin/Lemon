// Lemon 引擎 — Tilemap 网格数据（M9 批① T2；ADR-021 S3/D3/D5）
// Scene 级落位（避 #L39 第 9 通道触发线）；空态 = Scene 持 nullptr（StateHash
// 零字节，零重录结构性保证）。本批 = 网格核五字段；walkable/chunk 缓存（批②）
// 与 NavField（批⑤）按 S3 目标形追加，不预置（批① D-①c）。
#pragma once

#include <cstdint>
#include <vector>

namespace lemon::ecs {

/// 维度钳（批① D-①f：分配炸弹防线；TD 40×24 / ARPG 百格级余量充足）
constexpr uint32_t kTilemapMaxDim = 1024;
constexpr uint32_t kTilemapMaxCell = 256;

struct TilemapData {
    uint32_t w = 0, h = 0, cell = 0;
    uint64_t tilesetGuid = 0;      // .tileset 资产 GUID（guid→spriteId/solid 解析随批②）
    std::vector<uint32_t> tiles;   // 行主序 w×h；值 = .tileset tiles[] 下标

    /// 维度钳单源（装载校验 T3 / 资产校验消费；越界拒载红字归调用方）
    static bool ValidDims(uint32_t w, uint32_t h, uint32_t cell) {
        return w >= 1 && w <= kTilemapMaxDim && h >= 1 && h <= kTilemapMaxDim &&
               cell >= 1 && cell <= kTilemapMaxCell;
    }
};

} // namespace lemon::ecs