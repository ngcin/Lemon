// Lemon 引擎 — Play 世界三缓存构建（M7a 批④；M5 批③ / M6a 批② T2·T3c·T3d 随迁）
// 自 EditorContext::{BuildPlayClipCache,BuildPlayControllerCache,BuildPlayTableCache}
// 下沉（搬家非复制，日志字符串逐字节保留）：进 Play/运行时启动期把 .clip/.ani/
// .controller/.tab 资产解析进 World 三通道（Clips/Controllers/Tables），键 = 资产
// GUID 低 32 位（clipId/prefabId 同款映射约定，03 §69 组件 schema 恒 u32）。
// 装载时刻快照语义（Play 中改档不生效）；坏档红字跳过不炸 Play。编辑器
// （AssetDatabase 源）与独立运行时（AssetIndex 源）共用——杜绝双实现漂移。
#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include "Assets/AssetIndex.h" // IndexedEntry（AssetEntry 的运行时子集视图）
#include "Assets/AssetTypes.h"

namespace lemon::ecs {
class World;
class Scene; // M9 批②：ResolveTilemap
}

namespace lemon::assets {

/// 三缓存构建的资产只读源（SpriteRefSource 同款纪律：编辑器 AssetDatabase /
/// 运行时 AssetIndex 双实现）。Each 只迭代健康资产（missing 归适配器过滤）。
class PlayCacheSource {
public:
    virtual ~PlayCacheSource() = default;
    /// 按 type 迭代（Entries() relPath 升序）；回调 (guid, relPath, absPath)
    virtual void Each(AssetType type,
                      const std::function<void(uint64_t guid, const std::string& relPath,
                                               const std::string& absPath)>& fn) const = 0;
    /// guid → sprite 条目（clip 帧解析判源；查无/非 sprite/missing = nullptr。
    /// 返回指针有效期 = 至下次调用（编辑器适配器为 scratch 单槽））
    virtual const IndexedEntry* FindSprite(uint64_t guid) const = 0;
    /// guid → 健康 clip 资产在场（animset 段悬空检查）
    virtual bool HasClip(uint64_t guid) const = 0;
};

/// clip 表 + 动画集（.clip → ClipTable 帧映射 + .ani 集按名索引）。
/// EditorContext::BuildPlayClipCache 同源。
void BuildClipCache(ecs::World& world, const PlayCacheSource& src);

/// 状态机表（.controller → ControllerTable，字符串形态编译为下标形态）。
/// EditorContext::BuildPlayControllerCache 同源。
void BuildControllerCache(ecs::World& world, const PlayCacheSource& src);

/// 配置表（.tab → TableStore 全字符串格）。EditorContext::BuildPlayTableCache 同源。
void BuildTableCache(ecs::World& world, const PlayCacheSource& src);

/// tilemap 解析统计（M9 批②；M12 批③ 逐层化——计数按层累计；聚合告警归调用方，
/// SpriteRefStats 同款纪律）
struct TilemapResolveStats {
    uint32_t danglingTileset = 0;  // 层 tileset 查无/不可读/坏档 → 该层 resolved=false
    uint32_t outOfDomain = 0;      // 层内 tiles 越 tileset 值域 → 该层拒载（ADR S2 第二级）
    uint32_t danglingSprites = 0;  // 个别瓦 sprite 悬空 → 该层 resolved=true，该瓦不渲染
};

/// tilemap 逐层 tileset 解析 + 合并 walkable/chunk 派生（M9 批②；M12 批③ 多层，
/// ADR-027 D1/D5/D6；M14 批②a 地形层，ADR-029 D3/D4）。无 tilemap = no-op 零统计。
/// 失败分级：层级失败 = 该层 resolved=false（不渲染不碰撞 + 红字带层名）；瓦级
/// sprite 悬空 = 该层 resolved true + 计数（渲染跳过该瓦，碰撞仍依 solid）。
/// 地形层（kind == Terrain）：tileset 查找 / spriteId 快照与普通层共用；地形 id 越
/// terrains 定义域 = 该层拒载（outOfDomain 计数）；成功则 terrainDefs 按 (level,id)
/// 序快照 + displayLevels 全量派生（各级显示 chunk 代数 = resolveEpoch）。地形层
/// tiles 恒空 → 合并碰撞 / 笔刷 / 提取器既有「tiles.size()==n」闸门天然跳过。
/// 合并 walkable 只算「碰撞 ∧ 启用 ∧ 已解析」层；无此类层 = 全可走 + 钳制旁路。
/// 幂等：重解析 bump resolveEpoch + 各层 chunkEpoch / 显示 chunkEpoch 全置；仅当
/// 合并碰撞面真变时 bump collisionEpoch 并清 nav。
/// 接线点 = 一切 SceneArchive 全量装载之后（编辑器 OpenScene/EnterPlay/ExitPlay/
/// Recovery/结构Undo/换场 afterBuild；运行时初装/afterBuild——派生缓存不入档，
/// 快照重建必须重解析）。
TilemapResolveStats ResolveTilemap(ecs::Scene& scene, const PlayCacheSource& src);

} // namespace lemon::assets
