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
    out.ok = true;
    return out;
}

} // namespace lemon::assets