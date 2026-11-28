// Lemon 编辑器 — TilePalette 面板（M9 批④；ADR-021 D6）
// 面板职责：选瓦/选工具/资产标志编辑/瓦片类型管理（M9 S2 添加/换贴/组——tiles[]
// 全 UI 化）/新建 tilemap；落笔本体在 SceneView
// （TileBrushState 帧戳 + 左键仲裁）。目标 tileset 恒随场景 tilemap（防混用）；
// Play 中只读。tiles/empty 写入 = SerializeTilesetJson + 原子写 + Rescan +
// ResolveTilemap（资产级，不进场景 Undo——D-④f）。
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "App/EditorApp.h"
#include "Core/FileOps.h"
#include "EditorContext.h"
#include "Localization/Localization.h"
#include "Panels/BuiltInPanels.h"
#include "imgui.h"

namespace lemon::editor {
namespace {

const char* ToolKey(TileTool t) {
    switch (t) {
        case TileTool::Select: return "tilemap.tool_select";
        case TileTool::Brush: return "tilemap.tool_brush";
        case TileTool::Rect: return "tilemap.tool_rect";
        case TileTool::Flood: return "tilemap.tool_flood";
        case TileTool::Eyedropper: return "tilemap.tool_eyedropper";
        case TileTool::Erase: return "tilemap.tool_erase";
    }
    return "tilemap.tool_select";
}

} // namespace

bool TilePalettePanel::EnsureTileset(EditorApp& app) {
    using loc::tr;
    EditorContext& ctx = app.Ctx();
    const AssetDatabase& db = ctx.Assets();
    const ecs::TilemapData* tm = ctx.ActiveScene().Tilemap();
    const ecs::TilemapLayer* layer = tm ? tm->FirstLayer() : nullptr;
    uint64_t guid = layer ? layer->tilesetGuid : targetGuid_;
    if (guid == 0) { // Window 菜单直开：取项目内首个 tileset
        for (const AssetEntry& e : db.Entries())
            if (e.type == AssetType::Tileset && !e.missing) {
                guid = e.guid;
                break;
            }
        if (!tm) targetGuid_ = guid;
    }
    ctx.TileBrush().tilesetGuid = guid;
    if (guid == 0) {
        if (tm) targetGuid_ = 0;
        data_ = assets::TilesetData{};
        data_.error = tr("tilemap.no_tileset");
        loadedGuid_ = loadedHash_ = 0;
        return false;
    }
    const AssetEntry* e = db.FindByGuid(guid);
    if (!e || e->missing || e->type != AssetType::Tileset) {
        data_ = assets::TilesetData{};
        data_.error = tr("tilemap.tileset_missing");
        loadedGuid_ = guid;
        loadedHash_ = 0;
        return false;
    }
    if (loadedGuid_ == e->guid && loadedHash_ == e->hash && data_.ok) return true;
    std::ifstream f(db.AbsolutePath(*e), std::ios::binary);
    if (!f) {
        data_ = assets::TilesetData{};
        data_.error = tr("tilemap.tileset_missing");
        loadedGuid_ = e->guid;
        loadedHash_ = 0;
        return false;
    }
    const std::string text((std::istreambuf_iterator<char>(f)),
                           std::istreambuf_iterator<char>());
    data_ = assets::ParseTilesetJson(text);
    loadedGuid_ = e->guid;
    loadedHash_ = e->hash;
    if (!data_.ok) return false;
    if (data_.hasEmpty && data_.emptyTile >= data_.tiles.size())
        data_.hasEmpty = false; // 防御：解析器已校验
    return true;
}

bool TilePalettePanel::WriteTileset(EditorApp& app, const assets::TilesetData& d,
                                    std::string& err) {
    using loc::tr;
    EditorContext& ctx = app.Ctx();
    const AssetEntry* e = ctx.Assets().FindByGuid(loadedGuid_);
    if (!e || e->missing || e->type != AssetType::Tileset) {
        err = tr("tilemap.tileset_missing");
        return false;
    }
    const std::string json = assets::SerializeTilesetJson(d);
    if (json.empty()) {
        err = tr("tilemap.err_serialize");
        return false;
    }
    if (!WriteFileAtomic(ctx.Assets().AbsolutePath(*e), json + "\n")) {
        err = tr("tilemap.write_failed");
        return false;
    }
    app.RescanAssets(); // DB hash 更新 → 下帧缓存键失效重读
    ctx.ResolveTilemap(ctx.ActiveScene()); // solid/empty 派生（walkable/快照）
    loadedHash_ = 0;
    return true;
}

bool TilePalettePanel::CreateTilemap(EditorApp& app, uint32_t w, uint32_t h, uint32_t cell,
                                     std::string& err) {
    using loc::tr;
    EditorContext& ctx = app.Ctx();
    if (ctx.Playing()) {
        err = tr("tilemap.create_disabled_play");
        return false;
    }
    if (ctx.ActiveScene().HasTilemap()) {
        err = tr("tilemap.exists");
        return false;
    }
    if (!data_.ok) {
        err = tr("tilemap.err_no_tileset");
        return false;
    }
    if (!ecs::TilemapData::ValidDims(w, h, cell)) {
        err = tr("tilemap.err_dims");
        return false;
    }
    const std::string before = ctx.SnapshotSceneJson();
    auto tm = std::make_unique<ecs::TilemapData>();
    tm->w = w;
    tm->h = h;
    tm->cell = cell;
    // M12 批③（ADR-027 D1/D3）：新建图 = 单层 Ground，order −32768（地形垫底）。
    // 空瓦铺底走遗留 empty 键（D-③b：哨兵铺底/擦除恒可用归批⑤ 编辑器面）。
    ecs::TilemapLayer layer;
    layer.id = 1;
    layer.name = "Ground";
    layer.tilesetGuid = loadedGuid_;
    layer.order = -32768;
    layer.collision = true;
    layer.enabled = true;
    layer.tiles.assign((size_t)w * h, data_.hasEmpty ? data_.emptyTile : 0u);
    tm->layers.push_back(std::move(layer));
    tm->nextLayerId = 2;
    ctx.ActiveScene().SetTilemap(std::move(tm));
    ctx.ResolveTilemap(ctx.ActiveScene());
    ctx.PushStructuralUndo("新建 Tilemap", before);
    return true;
}

bool TilePalettePanel::SetTileSolid(EditorApp& app, uint32_t tile, bool solid,
                                    std::string& err) {
    using loc::tr;
    if (app.Ctx().Playing()) {
        err = tr("tilemap.create_disabled_play");
        return false;
    }
    if (!EnsureTileset(app) || !data_.ok || tile >= data_.tiles.size()) {
        err = tr("tilemap.err_no_tileset");
        return false;
    }
    if (data_.tiles[tile].solid == solid) return true;
    assets::TilesetData next = data_;
    next.tiles[tile].solid = solid;
    if (!WriteTileset(app, next, err)) return false;
    data_ = std::move(next);
    return true;
}

bool TilePalettePanel::SetEmptyTile(EditorApp& app, uint32_t tile, bool enable,
                                    std::string& err) {
    using loc::tr;
    if (app.Ctx().Playing()) {
        err = tr("tilemap.create_disabled_play");
        return false;
    }
    if (!EnsureTileset(app) || !data_.ok) {
        err = tr("tilemap.err_no_tileset");
        return false;
    }
    if (enable && tile >= data_.tiles.size()) {
        err = tr("tilemap.err_no_tileset");
        return false;
    }
    // 空瓦必须是组外瓦：自动瓦组瓦设为擦除目标会变成"画自动瓦"（语义自相矛盾）
    if (enable && data_.hasAutotile && data_.tiles[tile].group == data_.autotileGroup) {
        err = tr("tilemap.err_empty_group");
        return false;
    }
    if ((enable && data_.hasEmpty && data_.emptyTile == tile) ||
        (!enable && !data_.hasEmpty))
        return true;
    assets::TilesetData next = data_;
    next.hasEmpty = enable;
    next.emptyTile = enable ? tile : 0;
    if (!WriteTileset(app, next, err)) return false;
    data_ = std::move(next);
    return true;
}

bool TilePalettePanel::AddTile(EditorApp& app, uint64_t spriteGuid, bool solid,
                               uint32_t group, std::string& err) {
    using loc::tr;
    if (app.Ctx().Playing()) {
        err = tr("tilemap.create_disabled_play");
        return false;
    }
    if (!EnsureTileset(app) || !data_.ok) {
        err = tr("tilemap.err_no_tileset");
        return false;
    }
    if (spriteGuid == 0) {
        err = tr("tilemap.err_nosprite");
        return false;
    }
    if (data_.tiles.size() >= assets::kTilesetMaxTiles) {
        err = tr("tilemap.err_add_cap");
        return false;
    }
    assets::TilesetData next = data_;
    if (!assets::AppendTile(next, {spriteGuid, solid, group}, nullptr)) {
        err = tr("tilemap.err_add_cap"); // 助手兜底（理论上预检已拦）
        return false;
    }
    if (!WriteTileset(app, next, err)) return false;
    data_ = std::move(next);
    app.Ctx().TileBrush().selectedTile =
        (uint32_t)(data_.tiles.size() - 1); // 选中新瓦，落笔立即可用
    return true;
}

bool TilePalettePanel::SetTileGroup(EditorApp& app, uint32_t tile, uint32_t group,
                                    std::string& err) {
    using loc::tr;
    if (app.Ctx().Playing()) {
        err = tr("tilemap.create_disabled_play");
        return false;
    }
    if (!EnsureTileset(app) || !data_.ok || tile >= data_.tiles.size()) {
        err = tr("tilemap.err_no_tileset");
        return false;
    }
    if (data_.tiles[tile].group == group) return true;
    // 防线①：自动瓦映射表引用的瓦移出组 → 下轮解析失败（红字只读死档），落盘前拒
    if (data_.hasAutotile && group != data_.autotileGroup &&
        std::find(data_.maskToTile.begin(), data_.maskToTile.end(), tile) !=
            data_.maskToTile.end()) {
        err = tr("tilemap.err_group_autotile");
        return false;
    }
    // 防线②：空瓦（擦除落点）不准移入自动瓦组（SetEmptyTile 同款互斥，防语义自相矛盾）
    if (data_.hasAutotile && data_.hasEmpty && data_.emptyTile == tile &&
        group == data_.autotileGroup) {
        err = tr("tilemap.err_empty_group");
        return false;
    }
    assets::TilesetData next = data_;
    next.tiles[tile].group = group;
    if (!WriteTileset(app, next, err)) return false;
    data_ = std::move(next);
    return true;
}

bool TilePalettePanel::SetTileSprite(EditorApp& app, uint32_t tile, uint64_t spriteGuid,
                                     std::string& err) {
    using loc::tr;
    if (app.Ctx().Playing()) {
        err = tr("tilemap.create_disabled_play");
        return false;
    }
    if (!EnsureTileset(app) || !data_.ok || tile >= data_.tiles.size()) {
        err = tr("tilemap.err_no_tileset");
        return false;
    }
    if (spriteGuid == 0) {
        err = tr("tilemap.err_nosprite");
        return false;
    }
    if (data_.tiles[tile].spriteGuid == spriteGuid) return true;
    assets::TilesetData next = data_;
    next.tiles[tile].spriteGuid = spriteGuid; // 只改 guid，下标不动（场景瓦安全）
    if (!WriteTileset(app, next, err)) return false;
    data_ = std::move(next);
    return true;
}

bool TilePalettePanel::CreateTilemapForTest(EditorApp& app, uint32_t w, uint32_t h,
                                            uint32_t cell) {
    std::string err;
    if (!EnsureTileset(app)) {
        msg_ = data_.error;
        msgOk_ = false;
        return false;
    }
    const bool ok = CreateTilemap(app, w, h, cell, err);
    msg_ = ok ? loc::tr("tilemap.created") : err;
    msgOk_ = ok;
    return ok;
}

bool TilePalettePanel::SetTileSolidForTest(EditorApp& app, uint32_t tile, bool solid) {
    std::string err;
    const bool ok = SetTileSolid(app, tile, solid, err);
    msg_ = ok ? loc::tr("tilemap.saved") : err;
    msgOk_ = ok;
    return ok;
}

bool TilePalettePanel::SetEmptyTileForTest(EditorApp& app, uint32_t tile, bool enable) {
    std::string err;
    const bool ok = SetEmptyTile(app, tile, enable, err);
    msg_ = ok ? loc::tr("tilemap.saved") : err;
    msgOk_ = ok;
    return ok;
}

bool TilePalettePanel::AddTileForTest(EditorApp& app, uint64_t spriteGuid, bool solid,
                                      uint32_t group) {
    std::string err;
    const bool ok = AddTile(app, spriteGuid, solid, group, err);
    msg_ = ok ? loc::tr("tilemap.saved") : err;
    msgOk_ = ok;
    return ok;
}

bool TilePalettePanel::SetTileGroupForTest(EditorApp& app, uint32_t tile, uint32_t group) {
    std::string err;
    const bool ok = SetTileGroup(app, tile, group, err);
    msg_ = ok ? loc::tr("tilemap.saved") : err;
    msgOk_ = ok;
    return ok;
}

bool TilePalettePanel::SetTileSpriteForTest(EditorApp& app, uint32_t tile,
                                            uint64_t spriteGuid) {
    std::string err;
    const bool ok = SetTileSprite(app, tile, spriteGuid, err);
    msg_ = ok ? loc::tr("tilemap.saved") : err;
    msgOk_ = ok;
    return ok;
}

void TilePalettePanel::DrawTileGrid(EditorApp& app) {
    using loc::tr;
    using loc::trFmt;
    EditorContext& ctx = app.Ctx();
    TileBrushState& tb = ctx.TileBrush();
    const bool playing = ctx.Playing();
    if (data_.tiles.empty()) return;
    if (tb.selectedTile >= data_.tiles.size()) tb.selectedTile = 0;

    ImGui::BeginChild("##tilegrid", ImVec2(0, 196), ImGuiChildFlags_Borders);
    const ImGuiStyle& style = ImGui::GetStyle();
    const float edge = 36.0f;
    const float avail = std::max(1.0f, ImGui::GetContentRegionAvail().x);
    const int cols = std::max(1, (int)((avail + style.ItemSpacing.x) /
                                       (edge + style.ItemSpacing.x)));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const AssetDatabase& db = ctx.Assets();
    for (uint32_t i = 0; i < data_.tiles.size(); ++i) {
        ImGui::PushID((int)i);
        ImGui::InvisibleButton("##tile", ImVec2(edge, edge));
        if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) tb.selectedTile = i;
        const ImVec2 mn = ImGui::GetItemRectMin();
        const ImVec2 mx = ImGui::GetItemRectMax();
        const AssetEntry* se = db.FindByGuid(data_.tiles[i].spriteGuid);
        void* tex = (se && !se->missing) ? app.AssetGpu().Thumbnail(se->guid) : nullptr;
        if (tex)
            dl->AddImage(tex, mn, mx);
        else {
            dl->AddRectFilled(mn, mx, ImGui::GetColorU32(ImVec4(0.16f, 0.16f, 0.17f, 1.0f)));
            char idx[16];
            std::snprintf(idx, sizeof(idx), "%u", i);
            const ImVec2 ts = ImGui::CalcTextSize(idx);
            dl->AddText(ImVec2((mn.x + mx.x - ts.x) * 0.5f, (mn.y + mx.y - ts.y) * 0.5f),
                        ImGui::GetColorU32(ImVec4(0.6f, 0.6f, 0.6f, 1.0f)), idx);
        }
        // 角标：空瓦（黄）/碰撞（红）；组 > 0 右下角标组号
        if (data_.hasEmpty && data_.emptyTile == i)
            dl->AddText(ImVec2(mn.x + 2, mn.y + 1),
                        ImGui::GetColorU32(ImVec4(0.95f, 0.80f, 0.35f, 1.0f)),
                        tr("tilemap.empty_badge"));
        if (data_.tiles[i].solid)
            dl->AddText(ImVec2(mx.x - 14, mn.y + 1),
                        ImGui::GetColorU32(ImVec4(0.95f, 0.40f, 0.40f, 1.0f)),
                        tr("tilemap.solid_badge"));
        if (data_.tiles[i].group != 0) {
            char grp[16];
            std::snprintf(grp, sizeof(grp), "g%u", data_.tiles[i].group);
            dl->AddText(ImVec2(mn.x + 2, mx.y - 14),
                        ImGui::GetColorU32(ImVec4(0.55f, 0.75f, 0.95f, 1.0f)), grp);
        }
        if (tb.selectedTile == i)
            dl->AddRect(mn, mx, ImGui::GetColorU32(ImVec4(0.30f, 0.57f, 0.85f, 1.0f)), 0.0f,
                        0, 2.0f);
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s", trFmt("tilemap.tile_fmt",
                                          {std::to_string(i),
                                           std::to_string(data_.tiles[i].group)})
                                       .c_str());
        }
        if (((int)i + 1) % cols != 0 && i + 1 < data_.tiles.size()) ImGui::SameLine();
        ImGui::PopID();
    }
    // 「+」尾格（M9 S2）：追加式添加入口（场景瓦存 tiles 下标 → 只准尾部追加）；
    // 拖 sprite 资产入格 = 快速追加（AnimationPanel 拖放先例），点格 = 表单
    ImGui::PushID("add_tile");
    ImGui::BeginDisabled(playing);
    if ((int)data_.tiles.size() % cols != 0) ImGui::SameLine();
    if (ImGui::InvisibleButton("##add", ImVec2(edge, edge))) {
        addSpriteGuid_ = 0; // 每次打开重置表单
        addSolid_ = false;
        addGroup_ = 0;
        ImGui::OpenPopup("tilemap_add");
    }
    {
        const ImVec2 mn = ImGui::GetItemRectMin();
        const ImVec2 mx = ImGui::GetItemRectMax();
        dl->AddRect(mn, mx, ImGui::GetColorU32(ImVec4(0.45f, 0.55f, 0.65f, 0.6f)), 4.0f, 0,
                    1.5f);
        const ImVec2 ts = ImGui::CalcTextSize("+");
        dl->AddText(ImVec2((mn.x + mx.x - ts.x) * 0.5f, (mn.y + mx.y - ts.y) * 0.5f),
                    ImGui::GetColorU32(ImVec4(0.60f, 0.70f, 0.80f, 1.0f)), "+");
    }
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* pay = ImGui::AcceptDragDropPayload("LemonAsset")) {
            AssetDragPayload d{};
            std::memcpy(&d, pay->Data, sizeof(d));
            if (d.kind == 0 && d.guid != 0) {
                std::string err;
                if (!AddTile(app, d.guid, false, 0, err)) {
                    msg_ = err;
                    msgOk_ = false;
                } else {
                    msg_ = tr("tilemap.saved");
                    msgOk_ = true;
                }
            }
        }
        ImGui::EndDragDropTarget();
    }
    ImGui::EndDisabled();
    DrawAddTileForm(app);
    ImGui::PopID();
    ImGui::EndChild();
}

void TilePalettePanel::DrawTileDetails(EditorApp& app, bool playing) {
    using loc::tr;
    using loc::trFmt;
    EditorContext& ctx = app.Ctx();
    TileBrushState& tb = ctx.TileBrush();
    if (!data_.ok || data_.tiles.empty()) {
        if (!data_.error.empty())
            ImGui::TextColored(ImVec4(0.94f, 0.35f, 0.35f, 1.0f), "%s", data_.error.c_str());
        return;
    }
    if (tb.selectedTile >= data_.tiles.size()) tb.selectedTile = 0;
    const uint32_t sel = tb.selectedTile;
    ImGui::Separator();
    ImGui::TextUnformatted(trFmt("tilemap.tile_fmt",
                                 {std::to_string(sel),
                                  std::to_string(data_.tiles[sel].group)})
                               .c_str());
    ImGui::BeginDisabled(playing);
    // 贴图槽（M9 S2 换贴图）：28×28 缩略图 + 下拉 + 拖入；只改 guid 不动下标。
    // 落盘延迟到 EndCombo 之后（WriteTileset→Rescan 会在遍历 Entries() 中途重排容器）
    {
        const AssetDatabase& db = ctx.Assets();
        const AssetEntry* se = db.FindByGuid(data_.tiles[sel].spriteGuid);
        if (void* thumb =
                (se && !se->missing) ? app.AssetGpu().Thumbnail(se->guid) : nullptr)
            ImGui::Image(thumb, ImVec2(28, 28));
        else
            ImGui::Button("×", ImVec2(28, 28)); // 悬空引用红占位
        ImGui::SameLine();
        char label[160];
        std::snprintf(label, sizeof(label), "%s%s",
                      (se && se->missing) ? "⚠ " : "",
                      se ? se->FileName().c_str() : tr("tilemap.err_nosprite"));
        uint64_t pendingGuid = 0;
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##tile_sprite", label)) {
            for (const auto& e : db.Entries()) {
                if (e.type != AssetType::Sprite) continue;
                // 列表项用 relPath（唯一）：不同子目录同名文件用 FileName 撞 ImGui ID
                char item[192];
                std::snprintf(item, sizeof(item), "%s%s%s",
                              e.guid == data_.tiles[sel].spriteGuid ? "√ " : "",
                              e.missing ? "⚠ " : "", e.relPath.c_str());
                if (ImGui::Selectable(item, e.guid == data_.tiles[sel].spriteGuid))
                    pendingGuid = e.guid;
            }
            ImGui::EndCombo();
        }
        if (pendingGuid != 0) {
            std::string err;
            if (!SetTileSprite(app, sel, pendingGuid, err)) {
                msg_ = err;
                msgOk_ = false;
            } else {
                msg_ = tr("tilemap.saved");
                msgOk_ = true;
            }
        }
        if (ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload* pay = ImGui::AcceptDragDropPayload("LemonAsset")) {
                AssetDragPayload d{};
                std::memcpy(&d, pay->Data, sizeof(d));
                if (d.kind == 0 && d.guid != 0) {
                    std::string err;
                    if (!SetTileSprite(app, sel, d.guid, err)) {
                        msg_ = err;
                        msgOk_ = false;
                    } else {
                        msg_ = tr("tilemap.saved");
                        msgOk_ = true;
                    }
                }
            }
            ImGui::EndDragDropTarget();
        }
    }
    bool solid = data_.tiles[sel].solid;
    if (ImGui::Checkbox(tr("tilemap.solid"), &solid)) {
        std::string err;
        if (!SetTileSolid(app, sel, solid, err)) {
            msg_ = err;
            msgOk_ = false;
        } else {
            msg_ = tr("tilemap.saved");
            msgOk_ = true;
        }
    }
    // 组（M9 S2）：0 = 不参与自动瓦片；自动瓦表引用瓦/空瓦入组两防线在 SetTileGroup
    int group = (int)data_.tiles[sel].group;
    if (ImGui::DragInt(tr("tilemap.group"), &group, 0.2f, 0, 1 << 20)) {
        if (group < 0) group = 0;
        std::string err;
        if (!SetTileGroup(app, sel, (uint32_t)group, err)) {
            msg_ = err;
            msgOk_ = false;
        } else {
            msg_ = tr("tilemap.saved");
            msgOk_ = true;
        }
    }
    const bool isEmpty = data_.hasEmpty && data_.emptyTile == sel;
    ImGui::BeginDisabled(isEmpty);
    if (ImGui::Button(tr("tilemap.set_empty"))) {
        std::string err;
        if (!SetEmptyTile(app, sel, true, err)) {
            msg_ = err;
            msgOk_ = false;
        } else {
            msg_ = tr("tilemap.saved");
            msgOk_ = true;
        }
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!data_.hasEmpty);
    if (ImGui::Button(tr("tilemap.clear_empty"))) {
        std::string err;
        if (!SetEmptyTile(app, sel, false, err)) {
            msg_ = err;
            msgOk_ = false;
        } else {
            msg_ = tr("tilemap.saved");
            msgOk_ = true;
        }
    }
    ImGui::EndDisabled();
    ImGui::EndDisabled();
    if (data_.hasEmpty)
        ImGui::TextDisabled("%s", trFmt("tilemap.empty_fmt",
                                        {std::to_string(data_.emptyTile)})
                                     .c_str());
    else
        ImGui::TextDisabled("%s", tr("tilemap.empty_none"));
}

/// 「+」尾格 popup 表单（M9 S2）：精灵下拉 + 拖入 + solid + group；
/// 表单态（addSpriteGuid_/addSolid_/addGroup_）在点「+」时重置
void TilePalettePanel::DrawAddTileForm(EditorApp& app) {
    using loc::tr;
    if (!ImGui::BeginPopup("tilemap_add")) return;
    const AssetDatabase& db = app.Ctx().Assets();
    ImGui::TextUnformatted(tr("tilemap.add_title"));
    ImGui::Separator();
    // 精灵槽（InspectorPanel::DrawSpriteSlot 同款交互：缩略图 + 下拉 + 拖入）
    const AssetEntry* se = addSpriteGuid_ ? db.FindByGuid(addSpriteGuid_) : nullptr;
    if (void* tex = (se && !se->missing) ? app.AssetGpu().Thumbnail(se->guid) : nullptr)
        ImGui::Image(tex, ImVec2(28, 28));
    else
        ImGui::Button("·", ImVec2(28, 28)); // 未选择占位
    ImGui::SameLine();
    char label[160];
    std::snprintf(label, sizeof(label), "%s%s", (se && se->missing) ? "⚠ " : "",
                  se ? se->FileName().c_str() : tr("tilemap.pick_sprite"));
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##add_sprite", label)) {
        for (const auto& e : db.Entries()) {
            if (e.type != AssetType::Sprite) continue;
            char item[192];
            std::snprintf(item, sizeof(item), "%s%s%s",
                          e.guid == addSpriteGuid_ ? "√ " : "", e.missing ? "⚠ " : "",
                          e.relPath.c_str());
            if (ImGui::Selectable(item, e.guid == addSpriteGuid_)) addSpriteGuid_ = e.guid;
        }
        ImGui::EndCombo();
    }
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* pay = ImGui::AcceptDragDropPayload("LemonAsset")) {
            AssetDragPayload d{};
            std::memcpy(&d, pay->Data, sizeof(d));
            if (d.kind == 0 && d.guid != 0) addSpriteGuid_ = d.guid;
        }
        ImGui::EndDragDropTarget();
    }
    ImGui::Checkbox(tr("tilemap.solid"), &addSolid_);
    ImGui::DragInt(tr("tilemap.group"), &addGroup_, 0.2f, 0, 1 << 20);
    if (addGroup_ < 0) addGroup_ = 0;
    ImGui::BeginDisabled(addSpriteGuid_ == 0);
    if (ImGui::Button(tr("tilemap.add_btn"))) {
        std::string err;
        if (!AddTile(app, addSpriteGuid_, addSolid_, (uint32_t)addGroup_, err)) {
            msg_ = err;
            msgOk_ = false;
        } else {
            msg_ = tr("tilemap.saved");
            msgOk_ = true;
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::EndDisabled();
    ImGui::EndPopup();
}

void TilePalettePanel::DrawCreateForm(EditorApp& app, bool playing) {
    using loc::tr;
    EditorContext& ctx = app.Ctx();
    const AssetDatabase& db = ctx.Assets();
    ImGui::Separator();
    ImGui::TextDisabled("%s", tr("tilemap.create_title"));
    if (!data_.ok) {
        ImGui::TextColored(ImVec4(0.94f, 0.35f, 0.35f, 1.0f), "%s",
                           data_.error.empty() ? tr("tilemap.no_tileset") : data_.error.c_str());
    }
    // tileset 下拉（无图时可选；有图后目标恒随场景，不再提供）
    std::vector<const AssetEntry*> sets;
    for (const AssetEntry& e : db.Entries())
        if (e.type == AssetType::Tileset && !e.missing) sets.push_back(&e);
    if (sets.empty()) {
        ImGui::TextDisabled("%s", tr("tilemap.no_tileset"));
        return;
    }
    const AssetEntry* cur = db.FindByGuid(loadedGuid_);
    const std::string preview = cur ? cur->FileName() : tr("tilemap.no_tileset");
    ImGui::SetNextItemWidth(220.0f);
    if (ImGui::BeginCombo(tr("tilemap.tileset"), preview.c_str())) {
        for (const AssetEntry* e : sets) {
            const bool selected = e->guid == loadedGuid_;
            if (ImGui::Selectable(e->FileName().c_str(), selected)) {
                targetGuid_ = e->guid;
                loadedGuid_ = loadedHash_ = 0;
                EnsureTileset(app);
            }
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    if (data_.ok && cellSyncGuid_ != loadedGuid_) {
        newCell_ = (int)data_.cellW;
        cellSyncGuid_ = loadedGuid_;
    }
    ImGui::SetNextItemWidth(110.0f);
    ImGui::DragInt(tr("tilemap.width"), &newW_, 1.0f, 1, (int)ecs::kTilemapMaxDim);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(110.0f);
    ImGui::DragInt(tr("tilemap.height"), &newH_, 1.0f, 1, (int)ecs::kTilemapMaxDim);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(110.0f);
    ImGui::DragInt(tr("tilemap.cell"), &newCell_, 1.0f, 1, (int)ecs::kTilemapMaxCell);
    ImGui::BeginDisabled(playing || !data_.ok);
    if (ImGui::Button(tr("tilemap.create"))) {
        std::string err;
        if (!CreateTilemap(app, (uint32_t)newW_, (uint32_t)newH_, (uint32_t)newCell_, err)) {
            msg_ = err;
            msgOk_ = false;
        } else {
            msg_ = tr("tilemap.created");
            msgOk_ = true;
            ctx.TileBrush().tool = TileTool::Select;
        }
    }
    ImGui::EndDisabled();
    ImGui::TextDisabled("%s", tr("tilemap.create_hint"));
}

void TilePalettePanel::OnGui(EditorApp& app) {
    using loc::tr;
    using loc::trFmt;
    bool winOpen = true;
    const std::string title = std::string(tr("panel.tilepalette")) + "###" + Name();
    if (!ImGui::Begin(title.c_str(), &winOpen, ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        if (!winOpen) app.ClosePanel(Name());
        return;
    }
    if (!winOpen) app.ClosePanel(Name());
    EditorContext& ctx = app.Ctx();
    TileBrushState& tb = ctx.TileBrush();
    tb.paletteFrame = ImGui::GetFrameCount(); // SceneView 可见性帧戳（D-④c）
    const bool playing = ctx.Playing();
    ecs::TilemapData* tm = ctx.ActiveScene().Tilemap();
    EnsureTileset(app);

    if (playing)
        ImGui::TextColored(ImVec4(0.94f, 0.78f, 0.35f, 1.0f), "%s", tr("tilemap.readonly"));
    if (tm) {
        const ecs::TilemapLayer* layer = tm->FirstLayer();
        const uint64_t tsGuid = layer ? layer->tilesetGuid : 0;
        const AssetEntry* ts = ctx.Assets().FindByGuid(tsGuid);
        const std::string tsName = ts ? ts->FileName() : AssetDatabase::GuidToHex(tsGuid);
        ImGui::TextUnformatted(trFmt("tilemap.map_fmt",
                                     {std::to_string(tm->w), std::to_string(tm->h),
                                      std::to_string(tm->cell), tsName})
                                   .c_str());
        if (layer && !layer->resolved)
            ImGui::TextColored(ImVec4(0.94f, 0.35f, 0.35f, 1.0f), "%s",
                               tr("tilemap.unresolved"));
        ImGui::Separator();
        if (layer && layer->resolved) {
            // 工具条
            for (int i = 0; i <= (int)TileTool::Erase; ++i) {
                const TileTool tool = (TileTool)i;
                const bool active = tb.tool == tool;
                const bool eraseBlocked = tool == TileTool::Erase && !layer->HasEmptyTile();
                ImGui::BeginDisabled(playing || eraseBlocked);
                if (active)
                    ImGui::PushStyleColor(ImGuiCol_Button,
                                          ImVec4(0.30f, 0.57f, 0.85f, 1.0f));
                if (ImGui::Button(tr(ToolKey(tool)))) tb.tool = tool;
                if (active) ImGui::PopStyleColor();
                ImGui::EndDisabled();
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("%s", eraseBlocked ? tr("tilemap.tool_erase_no_empty")
                                                         : tr(ToolKey(tool)));
                if (tool != TileTool::Erase) ImGui::SameLine();
            }
            ImGui::TextDisabled("%s", tb.tool == TileTool::Eyedropper
                                          ? tr("tilemap.pick_hint")
                                          : tr("tilemap.paint_hint"));
            DrawTileGrid(app);
            DrawTileDetails(app, playing);
            // M9 批⑤（批④ 挂起项点亮）：流场箭头 overlay 开关（SceneView 绘制）
            ImGui::Separator();
            ImGui::Checkbox(tr("tilemap.show_flow"), &tb.showFlow);
            if (tb.showFlow) ImGui::TextDisabled("%s", tr("tilemap.flow_hint"));
        }
    } else {
        DrawCreateForm(app, playing);
    }
    if (!msg_.empty())
        ImGui::TextColored(msgOk_ ? ImVec4(0.45f, 0.80f, 0.45f, 1.0f)
                                  : ImVec4(0.94f, 0.35f, 0.35f, 1.0f),
                           "%s", msg_.c_str());
    ImGui::End();
}

} // namespace lemon::editor
