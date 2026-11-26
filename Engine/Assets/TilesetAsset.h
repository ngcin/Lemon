// Lemon 引擎 — .tileset 瓦片集资产解析（M9 批① T5；ADR-021 S1）
// 纯文本逻辑，零 ImGui/GPU 依赖（可单测）；nlohmann 只进 .cpp（TableAsset 先例）。
// 形状：{schemaVersion:1, name, cell:[w,h],
//        tiles:[{sprite:<16位hex guid>, solid, group}],
//        empty:<tiles 下标>, autotile:{group, maskToTile[256]}}
//（autotile/empty 均可缺 = 纯手动瓦片集/无空瓦；empty 为批④ 增量键——擦除工具
// 落点，缺省 = UINT32_MAX 语义）。
// 校验族（坏档拒载，error 供 Console 红字/测试断言）：schemaVersion 恰 1 /
// cell ∈ [1,256]² / tiles 非空 ≤4096 / sprite 恰 16 位 hex 非零 / solid bool /
// group 无符号 / empty 值域 < tiles 数 / maskToTile 恰 256 项且值域 < tiles 数 /
// 表值与 47 类等价类规则一致且指向 autotile 组瓦（批③，ADR-021 S1）。
// 场景 tiles 值域 < tiles 数的第二级校验随批② 解析期（批① D-①b 分级）。
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace lemon::assets {

inline constexpr uint32_t kTilesetMaxTiles = 4096;
// 与 ecs::kTilemapMaxCell 同值（域独立常量——Assets 层级在 ECS 之下，不反向包含）
inline constexpr uint32_t kTilesetMaxCell = 256;

struct TilesetTile {
    uint64_t spriteGuid = 0;
    bool solid = false;
    uint32_t group = 0;   // 0 = 不参与自动瓦片；同组邻居 = 连通
};

/// 解析产物（TableData ok/error 先例）；maskToTile 仅 hasAutotile 时有效
struct TilesetData {
    bool ok = false;
    std::string error;
    std::string name;
    uint32_t cellW = 0, cellH = 0;
    std::vector<TilesetTile> tiles;   // 下标 = 场景 RLE 瓦片号
    bool hasEmpty = false;            // 批④：空瓦（擦除工具落点）
    uint32_t emptyTile = 0;           // 仅 hasEmpty 时有效
    bool hasAutotile = false;
    uint32_t autotileGroup = 0;
    std::vector<uint32_t> maskToTile; // 256 项：8 位邻居掩码 → tiles 下标
};

/// .tileset JSON 文本 → 校验+解析。坏 JSON/形状/值域 = ok=false + error（不抛）。
TilesetData ParseTilesetJson(std::string_view text);

/// TilesetData → 规范化 JSON（批④：碰撞/空瓦编辑回写；only ok 数据，否则空串）。
/// 输出键序固定（schemaVersion/name/cell/tiles/empty/autotile），solid/group 恒写，
/// 解析器可逐项回读（roundtrip 单测钉板）。手写未知扩展键会被丢弃（schema 严格）。
std::string SerializeTilesetJson(const TilesetData& d);

/// 追加瓦片到 tiles[] 尾部（M9 S2：编辑器「添加瓦片」通道）。append-only 契约：
/// 场景 tilemap 存 tiles[] 下标，中段插入/删除会整体移位、静默改坏已有地图——
/// 故只准追加，不提供删除/插入（删除归后续批，须先做跨场景引用扫描）。
/// 校验：spriteGuid 非零（同解析期 16-hex 非零口径）/ 上限 kTilesetMaxTiles。
/// 失败置 *err（非空时）并不改数据；成功后 d.ok 不变（仅 ok 数据可追加）。
bool AppendTile(TilesetData& d, const TilesetTile& t, std::string* err);

} // namespace lemon::assets