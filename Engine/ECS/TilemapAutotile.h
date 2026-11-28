// Lemon 引擎 — 自动瓦片落笔重算（M9 批③ T2；ADR-021 S1 / 批文件 D-③b–d；
// M12 批③ 多层化：逐层落笔，合并 walkable 同步）
// 依赖 TilemapLayer 的派生快照（tileSolid/tileGroups/hasAutotile/autotileGroup/
// maskToTile，ResolveTilemap 填充）。图外邻居 = 不连通（D-③b，与 D-②e 碰撞口径
// 同向）；哨兵 = 未画 = 不连通且可走（ADR-027 D4/S3）。无图/未解析/无 autotile =
// 早退零成本——既有场景零调用，金回放零漂移。
#pragma once

#include <cstdint>

#include "ECS/Tilemap.h"

namespace lemon::ecs {

struct AutotileUpdate {
    uint32_t changedTiles = 0;  // 瓦值净变化的格数（3×3 内去重）
    uint32_t bumpedChunks = 0;  // 代数变化的 chunk 数（唯一，升序 bump）
};

/// 格 (x,y) 的 8 邻域 canonical 掩码（图外/异组/哨兵 = 不连通；调用方保证 x/y 在图内）
uint8_t AutotileNeighborMask(const TilemapData& tm, const TilemapLayer& layer, uint32_t x,
                             uint32_t y);

/// 重算 (cx,cy) 的 3×3（仅 autotile 组格）；更新 layer.tiles/chunkEpoch + 合并 walkable
AutotileUpdate AutotileRecompute3x3(TilemapData& tm, TilemapLayer& layer, uint32_t cx,
                                    uint32_t cy);

/// 落笔一瓦（任意组或哨兵）→ 合并 walkable 同步 → 3×3 重算；越界/未解析/瓦号越域 =
/// no-op
AutotileUpdate AutotilePaintTile(TilemapData& tm, TilemapLayer& layer, uint32_t x,
                                 uint32_t y, uint32_t tile);

/// 自动瓦组落笔（种子 = maskToTile[255] 满瓦，随后 3×3 得出孤岛/边缘变体）
AutotileUpdate AutotilePaintGroup(TilemapData& tm, TilemapLayer& layer, uint32_t x,
                                  uint32_t y);

} // namespace lemon::ecs
