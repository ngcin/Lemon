// Lemon 引擎 — .tileset 瓦片集资产解析（M9 批① T5；ADR-021 S1）
// 纯文本逻辑，零 ImGui/GPU 依赖（可单测）；nlohmann 只进 .cpp（TableAsset 先例）。
// 形状：{schemaVersion:1, name, cell:[w,h], sheet:{sprite},
//        tiles:[{sprite:<16位hex guid>, solid, group}],
//        empty:<tiles 下标>, autotile:{group, maskToTile[256]},
//        terrains:[{id, name, level, blocking, tiles[16]}]}
//（autotile/empty 均可缺 = 纯手动瓦片集/无空瓦；empty 为批④ 增量键——擦除工具
// 落点，缺省 = UINT32_MAX 语义；sheet/terrains 为 M14 批① 增量键——整图瓦片集 /
// 地形定义，均可缺 = 旧行为）。
// 校验族（坏档拒载，error 供 Console 红字/测试断言）：schemaVersion 恰 1 /
// cell ∈ [1,256]² / tiles 非空 ≤4096 / sprite 恰 16 位 hex 非零 / solid bool /
// group 无符号 / empty 值域 < tiles 数 / maskToTile 恰 256 项且值域 < tiles 数 /
// 表值与 47 类等价类规则一致且指向 autotile 组瓦（批③，ADR-021 S1）/
// sheet sprite 恰 16 位 hex 非零 / sheet 与 tiles sprite 一致 /
// terrain id ≥ 1 且集内唯一 / terrain level 集内唯一（M14 批②a）/ terrain tiles
// 恰 16 项且值域 < tiles 数（M14 批①）。
// 场景 tiles 值域 < tiles 数的第二级校验随批② 解析期（批① D-①b 分级）。
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace lemon::assets {

inline constexpr uint32_t kTilesetMaxTiles = 4096;
// 与 ecs::kTilemapMaxCell 同值（域独立常量——Assets 层级在 ECS 之下，不反向包含）
inline constexpr uint32_t kTilesetMaxCell = 256;
inline constexpr uint32_t kTilesetTerrainCodes = 16; // 地形定义 tiles[] 长度 = 四角编码数

struct TilesetTile {
    uint64_t spriteGuid = 0;
    bool solid = false;
    uint32_t group = 0;   // 0 = 不参与自动瓦片；同组邻居 = 连通
};

/// M14 批①：地形定义（ADR-029 D7）。tiles 下标 = 四角编码（bit0 左上 / bit1 右上 /
/// bit2 左下 / bit3 右下），值 = tiles[] 下标。id ≥ 1 且集内唯一（0 保留 = 未设置，
/// 供批② 地形层缺省值）；level = 地形栈等级（无符号）；blocking 缺省 false（D5）。
struct TilesetTerrain {
    uint32_t id = 0;
    std::string name;
    uint32_t level = 0;
    bool blocking = false;
    std::array<uint32_t, kTilesetTerrainCodes> tiles{};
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
    bool hasSheet = false;            // M14 批①：整图瓦片集（ADR-029 D7）
    uint64_t sheetGuid = 0;           // 仅 hasSheet 时有效；瓦 i ≡ 图集第 i 格
    std::vector<TilesetTerrain> terrains; // 可为空
};

/// .tileset JSON 文本 → 校验+解析。坏 JSON/形状/值域 = ok=false + error（不抛）。
TilesetData ParseTilesetJson(std::string_view text);

/// TilesetData → 规范化 JSON（批④：碰撞/空瓦编辑回写；only ok 数据，否则空串）。
/// 输出键序固定（schemaVersion/name/cell/tiles/empty/autotile/sheet/terrains，
/// 后两者缺省不写），solid/group 恒写，解析器可逐项回读（roundtrip 单测钉板）。
/// 手写未知扩展键会被丢弃（schema 严格）。
std::string SerializeTilesetJson(const TilesetData& d);

/// 追加瓦片到 tiles[] 尾部（M9 S2：编辑器「添加瓦片」通道）。append-only 契约：
/// 场景 tilemap 存 tiles[] 下标，中段插入/删除会整体移位、静默改坏已有地图——
/// 故只准追加，不提供删除/插入（删除归后续批，须先做跨场景引用扫描）。
/// 校验：spriteGuid 非零（同解析期 16-hex 非零口径）/ 上限 kTilesetMaxTiles。
/// 失败置 *err（非空时）并不改数据；成功后 d.ok 不变（仅 ok 数据可追加）。
bool AppendTile(TilesetData& d, const TilesetTile& t, std::string* err);

/// M14 批①：标准 16 瓦布局（TileMapDual 'Standard'）码 → (行, 列)。code ≥ 16 的行为
/// 未定义（调用方保证 0..15）。
void StandardLayoutRC(uint32_t code, uint32_t& row, uint32_t& col);
/// 标准布局码 → 格号 = base + 行 × cols + 列（base = 4×4 块左上格；整图 4×4 时 base=0）。
uint32_t StandardLayoutCell(uint32_t code, uint32_t cols, uint32_t base);

/// M14 批①：按标准 16 瓦布局生成地形定义——tiles[code] = StandardLayoutCell(code, cols, base)。
TilesetTerrain MakeStandardTerrain(uint32_t id, const std::string& name, uint32_t level,
                                   bool blocking, uint32_t cols, uint32_t base);

/// D-①-4 两项体检结果（标准布局识别的第二道关，位置映射之外）。
struct SheetLayoutCheck {
    bool emptyClear = false; // 码 0（空瓦）格全透明（每像素 alpha == 0）
    bool fullOpaque = false; // 码 15（满瓦）格全不透明（每像素 alpha == 255）
};
/// rgba = 图集整图 RGBA8 行优先（w×h）；cw/ch = 格尺寸；cols = 图集列数；base = 4×4 块
/// 左上格。格越出图面 / 空指针 / 零尺寸 = 对应项 false（逐像素严格判等，不做容差）。
SheetLayoutCheck CheckStandardLayout(const uint8_t* rgba, uint32_t w, uint32_t h, uint32_t cw,
                                     uint32_t ch, uint32_t cols, uint32_t base);

} // namespace lemon::assets