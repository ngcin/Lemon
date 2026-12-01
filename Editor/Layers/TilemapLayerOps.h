// Lemon 编辑器 — 图层操作纯逻辑（M12 批⑤a；ADR-027 D2/D3/D10/D11）
// 无 ImGui/无窗口（editor-core）：新建/复制/删除/重命名/拖序/越界回落/清空。
// 数组序 = 层级列表序（自上而下 = 叠放序）；线上段（order ≥ 0）在前、线下段在后。
// 任何数组序变化后按 D3 全量重算 order：线上 32767−i，线下自下而上 −32768+j。
// 本模块只改数据；解析/合并派生/结构轨快照由调用方（EditorContext/面板）负责。
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "ECS/Tilemap.h"

namespace lemon::ecs {
class Scene; // CountYSorted 形参（完整定义在 ECS/Scene.h，实现文件包含）
}

namespace lemon::editor::layers {

/// 层下标；SIZE_MAX = 无此 id
size_t IndexOf(const ecs::TilemapData& tm, uint32_t layerId);

/// 线上段长度（数组前导 order ≥ 0 的层数）；线下段 = 其余
size_t AboveCount(const ecs::TilemapData& tm);

/// 层是否位于实体之上（order ≥ 0）
bool IsAbove(const ecs::TilemapLayer& layer);

/// 已画格数（≠ kNoTile）
uint32_t CountPainted(const ecs::TilemapLayer& layer);

/// 场景内按 Y 排序的精灵数（kSrEnabled ∧ kSrYSort 同勾才计；视图与提取精灵段
/// SceneExtractor::Extract 一致——未启用的精灵不参与排序）。图层页信息行消费
///（M12 批⑥ 设计稿 3.3）
uint32_t CountYSorted(ecs::Scene& scene);

/// 按 D3 重算全表 order；aboveCount 须 ≤ layers.size()
void RebuildOrders(ecs::TilemapData& tm, size_t aboveCount);

/// UTF-8 安全截断（≤ maxBytes，不切多字节字符）
std::string TruncateUtf8(const std::string& text, size_t maxBytes);

/// 名字合法性：非空、≤ kTilemapMaxLayerName 字节、除 exceptId 外不重名
bool NameValid(const ecs::TilemapData& tm, const std::string& name, uint32_t exceptId);

/// 自动唯一名：base 可用则原样；否则 base 2 / base 3 …
std::string UniqueName(const ecs::TilemapData& tm, const std::string& base);

/// 新建层：插入线下段顶部（紧贴实体），整层哨兵，id 发号；名字非法/重复 = nullptr。
/// 返回指针在下次数组变更前有效；调用方随后应 ResolveTilemap。
ecs::TilemapLayer* CreateLayer(ecs::TilemapData& tm, const std::string& name,
                               uint64_t tilesetGuid);

/// 复制层：插到源层上方同段；新 id、名字自动唯一、tiles 与派生快照随拷贝
ecs::TilemapLayer* DuplicateLayer(ecs::TilemapData& tm, uint32_t srcId);

/// 删除层：按数组序移除并重算 order
bool DeleteLayer(ecs::TilemapData& tm, uint32_t layerId);

/// 重命名：非法（空/超长/重名）= false
bool RenameLayer(ecs::TilemapData& tm, uint32_t layerId, const std::string& name);

/// 拖序：插到 beforeId 之前（beforeId = 0 → 数组尾），沿用目标段（targetAbove）。
/// 目标段决定跨分隔线换段；同位置无变化 = false。
bool MoveLayerBefore(ecs::TilemapData& tm, uint32_t layerId, uint32_t beforeId,
                     bool targetAbove);

/// 移到实体之上/之下段的贴实体端（上 = 线上段尾，下 = 线下段头）
bool MoveLayerToSide(ecs::TilemapData& tm, uint32_t layerId, bool above);

/// 段内上移/下移（delta = ±1；越界钳制为 false）
bool MoveLayerWithinSegment(ecs::TilemapData& tm, uint32_t layerId, int delta);

/// 改 tileset：越出 tileCount 的已画格回落哨兵；返回回落格数
///（tileCount = 0 表示未知——不回落）。调用方随后 ResolveTilemap。
uint32_t SetLayerTileset(ecs::TilemapData& tm, uint32_t layerId, uint64_t tilesetGuid,
                         size_t tileCount);

/// 清空层：整层哨兵 + 受影响 chunk 代数 bump + 合并碰撞面重导；返回清掉的已画格数。
/// M14 批②a：地形层按 kind 走 terrains 全 0 + 全量重派生 + 各级显示 chunk 全 bump
uint32_t ClearLayer(ecs::TilemapData& tm, uint32_t layerId);

} // namespace lemon::editor::layers
