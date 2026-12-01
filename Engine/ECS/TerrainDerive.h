// Lemon 引擎 — 双网格地形显示瓦派生（M14 批②a T2；ADR-029 D1/D2/D4；
// 双网格 spike §2 第 2–5 条原样落地）
// 真值 = 每格地形 id（TilemapLayer.terrains，0 = 未设置）；显示格 (vx,vy)
// vx∈[0,W]、vy∈[0,H] 以地形格点为中心（渲染半格偏移见 DisplayCellCenter）。
// 四角（ADR-029 D1）：bit0 = (vx−1,vy−1) 左上、bit1 = (vx,vy−1) 右上、
// bit2 = (vx−1,vy) 左下、bit3 = (vx,vy) 右下；等级 L 的位 = 该角地形等级 ≥ L
//（图外 / 未设 = −1，低于任何等级）。code == 0 = 空掩码 → 该显示格不建实例
//（kNoTile）；否则显示瓦 = 地形定义 tiles[code]（地形定义快照按 (level,id) 序）。
// 纯函数口径（D4）：整数运算、数组序遍历、id 查表 = 按 id 排序下标表 + 二分，
// 无哈希表 / 环境 / 时钟 / 线程依赖——孪生派生逐字节同（确定性单测钉板）。
#pragma once

#include <cstdint>

#include "ECS/Tilemap.h"

namespace lemon::ecs {

/// 地形 id → 定义快照（M14 批②b；ADR-029 D11 共享助手）：线性扫描，id 0 / 查无 =
/// nullptr；禁哈希表（遍历序确定性，D4）。合并路径（Tilemap.h inline）与解析期共用。
/// Tilemap.h 内有同签名前置声明（inline 合并路径消费，避免头循环）——单一定义在
/// TerrainDerive.cpp。
const TerrainDefSnapshot* FindTerrainDef(const TilemapLayer& layer, uint32_t id);

/// 全量重建各级 displayTiles（分配/重分配到 (w+1)×(h+1)）。不动 chunkEpoch
/// （调用方 assign(resolveEpoch)——解析期口径）；displayLevels 尺寸对齐 terrainDefs。
void DeriveTerrainDisplay(const TilemapData& tm, TilemapLayer& layer);

struct TerrainDeriveUpdate {
    uint32_t changedTiles = 0;  // 显示瓦值净变化的显示格数（≤4，闭包去重）
    uint32_t bumpedChunks = 0;  // 代数变化的显示 chunk 数（唯一，升序 bump）
};

/// 增量闭包（ADR-029 D1：改世界格 (x,y) 只影响显示格 (x,y)(x+1,y)(x,y+1)(x+1,y+1)）。
/// 要求 displayLevels 已由全量派生建好（未建 = 返回 {0,0}，不半途改数据）；
/// 触及显示 chunk 的各级 chunkEpoch = ++tm.resolveEpoch（chunk 去重、升序）。
/// 返回计数供批③ Undo / 诊断消费（形状对齐 TilemapAutotile.h 的 AutotileUpdate）。
TerrainDeriveUpdate DeriveTerrainDisplayAt(TilemapData& tm, TilemapLayer& layer, int32_t x,
                                           int32_t y);

/// 显示格 (vx,vy) 在子层 subLayer 的四角码（0..15）。越界显示格 / 子层越域 = 0
/// （测试 / 冒烟探针用；与派生内部同源计算）。
uint32_t TerrainCornerCode(const TilemapData& tm, const TilemapLayer& layer, int32_t vx,
                           int32_t vy, uint32_t subLayer);

} // namespace lemon::ecs
