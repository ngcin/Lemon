// Lemon 引擎 — .tileset 解析实现（M9 批① T5；契约见头注）
// nlohmann/json 只进本 .cpp（TableAsset 同款口径）。
#include "Assets/TilesetAsset.h"

#include <nlohmann/json.hpp>

#include "Assets/AssetTypes.h"
#include "ECS/AutotileRule.h"

namespace lemon::assets {
namespace {

using Json = nlohmann::json;

bool ReadU32(const Json& j, uint32_t& v) {
    if (!j.is_number_unsigned()) return false;
    const uint64_t n = j.get<uint64_t>();
    if (n > UINT32_MAX) return false;
    v = (uint32_t)n;
    return true;
}

} // namespace

TilesetData ParseTilesetJson(std::string_view text) {
    TilesetData out;
    auto fail = [&out](const char* msg) {
        out.ok = false;
        out.error = msg;
        return out;
    };
    const Json doc = Json::parse(text, nullptr, false);
    if (doc.is_discarded() || !doc.is_object()) return fail("tileset: invalid json");
    if (!doc.contains("schemaVersion") || !doc.at("schemaVersion").is_number_unsigned() ||
        doc.at("schemaVersion").get<uint64_t>() != 1)
        return fail("tileset: schemaVersion must be 1");
    if (doc.contains("name")) {
        if (!doc.at("name").is_string()) return fail("tileset: name not string");
        out.name = doc.at("name").get<std::string>();
    }
    if (!doc.contains("cell") || !doc.at("cell").is_array() || doc.at("cell").size() != 2)
        return fail("tileset: cell must be [w,h]");
    if (!ReadU32(doc.at("cell")[0], out.cellW) || !ReadU32(doc.at("cell")[1], out.cellH) ||
        out.cellW < 1 || out.cellW > kTilesetMaxCell || out.cellH < 1 ||
        out.cellH > kTilesetMaxCell)
        return fail("tileset: cell out of [1,256]");
    // M14 批①：整图瓦片集声明（ADR-029 D7）——网格参数真源在图集 .meta，本档只记
    // 引用；瓦 i ≡ 图集第 i 格（行优先），故 tiles[] 必须全指图集自身 GUID
    if (doc.contains("sheet")) {
        const Json& s = doc.at("sheet");
        if (!s.is_object()) return fail("tileset: sheet not object");
        if (!s.contains("sprite") || !s.at("sprite").is_string())
            return fail("tileset: sheet sprite invalid (16-hex)");
        out.sheetGuid = HexToGuid(s.at("sprite").get<std::string>());
        if (out.sheetGuid == 0) return fail("tileset: sheet sprite invalid (16-hex)");
        out.hasSheet = true;
    }
    if (!doc.contains("tiles") || !doc.at("tiles").is_array() || doc.at("tiles").empty())
        return fail("tileset: tiles missing/empty");
    if (doc.at("tiles").size() > kTilesetMaxTiles) return fail("tileset: tiles > 4096");
    for (const Json& t : doc.at("tiles")) {
        if (!t.is_object()) return fail("tileset: tile entry not object");
        TilesetTile tile;
        if (!t.contains("sprite") || !t.at("sprite").is_string())
            return fail("tileset: tile sprite guid missing/not string");
        tile.spriteGuid = HexToGuid(t.at("sprite").get<std::string>());
        if (tile.spriteGuid == 0) return fail("tileset: tile sprite guid invalid (16-hex)");
        if (t.contains("solid")) {
            if (!t.at("solid").is_boolean()) return fail("tileset: solid not bool");
            tile.solid = t.at("solid").get<bool>();
        }
        if (t.contains("group") && !ReadU32(t.at("group"), tile.group))
            return fail("tileset: group not unsigned");
        out.tiles.push_back(tile);
    }
    // M14 批①：图集瓦片集瓦 i ≡ 图集第 i 格；任一瓦引用别的图 = 档不自洽
    if (out.hasSheet) {
        for (const TilesetTile& t : out.tiles)
            if (t.spriteGuid != out.sheetGuid)
                return fail("tileset: sheet/tiles sprite mismatch");
    }
    // 批④ 空瓦（擦除落点）：可选；有则必须落在 tiles 值域内
    if (doc.contains("empty")) {
        if (!ReadU32(doc.at("empty"), out.emptyTile) || out.emptyTile >= out.tiles.size())
            return fail("tileset: empty out of tiles range");
        out.hasEmpty = true;
    }
    if (doc.contains("autotile")) {
        const Json& a = doc.at("autotile");
        if (!a.is_object()) return fail("tileset: autotile not object");
        if (!a.contains("group") || !ReadU32(a.at("group"), out.autotileGroup))
            return fail("tileset: autotile group missing/not unsigned");
        if (!a.contains("maskToTile") || !a.at("maskToTile").is_array() ||
            a.at("maskToTile").size() != 256)
            return fail("tileset: maskToTile must be 256 entries");
        for (const Json& m : a.at("maskToTile")) {
            uint32_t v = 0;
            if (!ReadU32(m, v) || v >= out.tiles.size())
                return fail("tileset: maskToTile value out of tiles range");
            out.maskToTile.push_back(v);
        }
        // 批③ 语义校验：表值必须指向 autotile 组瓦；256 表须与 47 类等价类规则一致
        for (uint32_t idx : out.maskToTile) {
            if (out.tiles[idx].group != out.autotileGroup)
                return fail("tileset: maskToTile value not in autotile group");
        }
        std::string tableError;
        if (!ecs::ValidateAutotileTable(out.maskToTile, tableError)) {
            out.ok = false;
            out.error = tableError;
            return out;
        }
        out.hasAutotile = true;
    }
    // M14 批①：地形定义（ADR-029 D7）——id ≥ 1 且集内唯一（0 保留 = 未设置）；
    // tiles 恰 16 项（下标 = 四角编码），值域 = 本档 tiles[]
    if (doc.contains("terrains")) {
        if (!doc.at("terrains").is_array()) return fail("tileset: terrains not array");
        for (const Json& jt : doc.at("terrains")) {
            if (!jt.is_object()) return fail("tileset: terrain entry not object");
            TilesetTerrain tr;
            if (!jt.contains("id") || !ReadU32(jt.at("id"), tr.id))
                return fail("tileset: terrain id not unsigned");
            if (tr.id == 0) return fail("tileset: terrain id must be >= 1");
            for (const TilesetTerrain& prev : out.terrains)
                if (prev.id == tr.id) return fail("tileset: terrain id duplicate");
            if (!jt.contains("name") || !jt.at("name").is_string())
                return fail("tileset: terrain name not string");
            tr.name = jt.at("name").get<std::string>();
            if (jt.contains("level") && !ReadU32(jt.at("level"), tr.level))
                return fail("tileset: terrain level not unsigned");
            // M14 批②a（ADR-029 D2，D-②-4）：等级集内唯一——同等级子层序无定义
            for (const TilesetTerrain& prev : out.terrains)
                if (prev.level == tr.level) return fail("tileset: terrain level duplicate");
            if (jt.contains("blocking")) {
                if (!jt.at("blocking").is_boolean())
                    return fail("tileset: terrain blocking not bool");
                tr.blocking = jt.at("blocking").get<bool>();
            }
            if (!jt.contains("tiles") || !jt.at("tiles").is_array() ||
                jt.at("tiles").size() != kTilesetTerrainCodes)
                return fail("tileset: terrain tiles must be 16 entries");
            for (uint32_t i = 0; i < kTilesetTerrainCodes; ++i) {
                if (!ReadU32(jt.at("tiles")[i], tr.tiles[i]))
                    return fail("tileset: terrain tile not unsigned");
                if (tr.tiles[i] >= out.tiles.size())
                    return fail("tileset: terrain tile out of tiles range");
            }
            out.terrains.push_back(std::move(tr));
        }
    }
    out.ok = true;
    return out;
}

std::string SerializeTilesetJson(const TilesetData& d) {
    if (!d.ok) return {};
    Json doc;
    doc["schemaVersion"] = 1;
    if (!d.name.empty()) doc["name"] = d.name;
    doc["cell"] = Json::array({d.cellW, d.cellH});
    Json tiles = Json::array();
    for (const TilesetTile& t : d.tiles) {
        Json tile;
        tile["sprite"] = GuidToHex(t.spriteGuid);
        tile["solid"] = t.solid;
        tile["group"] = t.group;
        tiles.push_back(std::move(tile));
    }
    doc["tiles"] = std::move(tiles);
    if (d.hasEmpty) doc["empty"] = d.emptyTile;
    if (d.hasAutotile) {
        Json a;
        a["group"] = d.autotileGroup;
        a["maskToTile"] = d.maskToTile;
        doc["autotile"] = std::move(a);
    }
    // M14 批①：增量键缺省不写（旧档回写形态不变）
    if (d.hasSheet) {
        Json s;
        s["sprite"] = GuidToHex(d.sheetGuid);
        doc["sheet"] = std::move(s);
    }
    if (!d.terrains.empty()) {
        Json ts = Json::array();
        for (const TilesetTerrain& tr : d.terrains) {
            Json t;
            t["id"] = tr.id;
            t["name"] = tr.name;
            t["level"] = tr.level;
            t["blocking"] = tr.blocking;
            t["tiles"] = tr.tiles;
            ts.push_back(std::move(t));
        }
        doc["terrains"] = std::move(ts);
    }
    return doc.dump(2);
}

bool AppendTile(TilesetData& d, const TilesetTile& t, std::string* err) {
    auto fail = [err](const char* msg) {
        if (err) *err = msg;
        return false;
    };
    if (!d.ok) return fail("tileset: append on !ok data");
    if (t.spriteGuid == 0) return fail("tileset: tile sprite guid invalid (16-hex)");
    // M14 批①：图集瓦片集瓦 i ≡ 第 i 格，追加瓦只能是图集自身 GUID
    if (d.hasSheet && t.spriteGuid != d.sheetGuid)
        return fail("tileset: sheet/tiles sprite mismatch");
    if (d.tiles.size() >= kTilesetMaxTiles) return fail("tileset: tiles > 4096");
    d.tiles.push_back(t);
    // 上限内 group/solid 任意合法；maskToTile 值域只增不减，追加不可能越域
    return true;
}

void StandardLayoutRC(uint32_t code, uint32_t& row, uint32_t& col) {
    // TileMapDual 'Standard'（ADR-029 D7）：坐标 (x=列, y=行)，空瓦 (0,3)、满瓦 (2,1)；
    // 下标 = 四角编码
    static constexpr uint32_t kRC[kTilesetTerrainCodes][2] = {
        {3, 0}, {3, 3}, {2, 0}, {2, 1}, {0, 0}, {2, 3}, {3, 2}, {1, 3},
        {3, 1}, {1, 0}, {0, 1}, {2, 2}, {0, 3}, {0, 2}, {1, 1}, {1, 2},
    };
    row = kRC[code][0];
    col = kRC[code][1];
}

uint32_t StandardLayoutCell(uint32_t code, uint32_t cols, uint32_t base) {
    uint32_t row = 0, col = 0;
    StandardLayoutRC(code, row, col);
    return base + row * cols + col;
}

TilesetTerrain MakeStandardTerrain(uint32_t id, const std::string& name, uint32_t level,
                                   bool blocking, uint32_t cols, uint32_t base) {
    TilesetTerrain t;
    t.id = id;
    t.name = name;
    t.level = level;
    t.blocking = blocking;
    for (uint32_t code = 0; code < kTilesetTerrainCodes; ++code)
        t.tiles[code] = StandardLayoutCell(code, cols, base);
    return t;
}

SheetLayoutCheck CheckStandardLayout(const uint8_t* rgba, uint32_t w, uint32_t h, uint32_t cw,
                                     uint32_t ch, uint32_t cols, uint32_t base) {
    SheetLayoutCheck out;
    if (!rgba || !w || !h || !cw || !ch || !cols) return out;
    // 单码体检：格像素矩形左上按 StandardLayoutCell 反解（列/行），逐像素严格判等
    const auto cellOk = [&](uint32_t code, uint8_t want) {
        const uint32_t cell = StandardLayoutCell(code, cols, base);
        const uint64_t x0 = (uint64_t)(cell % cols) * cw;
        const uint64_t y0 = (uint64_t)(cell / cols) * ch;
        if (x0 + cw > w || y0 + ch > h) return false;
        for (uint64_t y = y0; y < y0 + ch; ++y)
            for (uint64_t x = x0; x < x0 + cw; ++x)
                if (rgba[(y * w + x) * 4 + 3] != want) return false;
        return true;
    };
    out.emptyClear = cellOk(0, 0);
    out.fullOpaque = cellOk(kTilesetTerrainCodes - 1, 255);
    return out;
}

} // namespace lemon::assets