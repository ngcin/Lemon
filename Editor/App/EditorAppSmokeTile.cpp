// Lemon 编辑器 — --smoke-tile 编辑器瓦片链冒烟（M9 批④；ADR-021 D6）
// 夹具 = 空目录自播种项目（project.lemon + 4 个 32×32 程序化 PNG：地绿/墙白/
// 透明空瓦/扩展蓝 + paint.tileset（空瓦 = 2）+ 无 tilemap 空场景）；场景打开后经
// TilePalette 面板新建 20×12 图（空瓦铺底），再以真实 ImGui 输入注入走五件：
//   笔刷拖线（ground 行）→ 矩形拖框（wall 区）→ 取色（墙瓦）→ 洪水（空区→墙）
//   → 擦除（地线三格→空瓦）
// 机器断言：五工具图样 / Undo·Redo 场景串逐字节同 / 存→重开逐字节同 /
// Edit vs Play gameRT 逐位同 / ExitPlay 复原逐位同 / tileset.solid 翻转 →
// walkable 翻转。M9 S2 扩段（f81–f87，全走面板 UI 同路径）：添加瓦片（append
// 落盘 + 文件含新 guid + 选中切换）→ 组编辑回写 → 换贴图（tileSpriteIds 同槽）
// → 新瓦 solid 翻转。末帧裁决：smoke-tile: ... => PASS。
// 不设 launch.smoke（独立裁决，不进通用 editor-smoke 面——smoke-tilemap 同款
// 显式豁免纪律）。
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "App/EditorApp.h"
#include "App/ImGuiBackend.h"
#include "Core/Log.h"
#include "ECS/Tilemap.h"
#include "Interaction/ViewportRenderer.h"
#include "Localization/Localization.h"
#include "Renderer/Camera2D.h"
#include "Panels/BuiltInPanels.h"
#include "stb_image_write.h"

namespace lemon::editor {

namespace {
// 帧号（见头注；改帧号同步回归脚本与批文件）
constexpr uint64_t kTfLayout = 2;
constexpr uint64_t kTfBrushTool = 4;
constexpr uint64_t kTfBrushBegin = 5, kTfBrushEnd = 13, kTfBrushCheck = 15;
constexpr uint64_t kTfRectTool = 16, kTfRectBegin = 18, kTfRectEnd = 23, kTfRectCheck = 25;
constexpr uint64_t kTfPickTool = 27, kTfPick = 28, kTfPickCheck = 29;
constexpr uint64_t kTfFloodTool = 30, kTfFlood = 31, kTfFloodEnd = 32, kTfFloodCheck = 33;
constexpr uint64_t kTfEraseTool = 34, kTfEraseBefore = 35, kTfEraseBegin = 36, kTfEraseEnd = 39;
constexpr uint64_t kTfEraseCheck = 41;
constexpr uint64_t kTfUndo = 43, kTfUndoCheck = 44, kTfRedo = 45, kTfRedoCheck = 46;
constexpr uint64_t kTfSave = 48, kTfReopen = 49, kTfReopenCheck = 50;
constexpr uint64_t kTfEditCap = 52, kTfEditFetch = 53;
constexpr uint64_t kTfPlay = 55, kTfPlayCap = 70, kTfPlayFetch = 71;
constexpr uint64_t kTfStop = 73, kTfBackCap = 75, kTfBackFetch = 76;
constexpr uint64_t kTfSolid = 78, kTfSolidCheck = 79;
// M9 S2 扩段（tileset 瓦片类型管理 UI：添加/组/换贴/新瓦碰撞）；裁决帧不动
constexpr uint64_t kTfAdd = 81, kTfGroup = 83, kTfSprite = 85, kTfNewSolid = 87;
constexpr uint64_t kTfVerdict = 95;

constexpr const char* kProjectGuid = "7e6b000000000001";
constexpr const char* kTilesetGuid = "7e6b000000000002";
constexpr const char* kGroundGuid = "7e6b00000000000a";
constexpr const char* kWallGuid = "7e6b00000000000b";
constexpr const char* kEmptyGuid = "7e6b00000000000c";
constexpr const char* kExtraGuid = "7e6b00000000000d";
constexpr uint32_t kMapW = 20, kMapH = 12, kMapCell = 32;
constexpr uint32_t kTileGround = 0, kTileWall = 1, kTileEmpty = 2, kTileNew = 3;
// 像素采样点（格中心）：地线保留格 / 洪水墙区
constexpr float kGroundX = 6.5f * kMapCell, kGroundY = 3.5f * kMapCell;
constexpr float kWallX = 2.5f * kMapCell, kWallY = 1.5f * kMapCell;

inline uint32_t PxAt(const std::vector<uint8_t>& px, uint32_t w, uint32_t x, uint32_t y,
                     int c) {
    return px[((uint64_t)y * w + x) * 4 + (uint32_t)c];
}

bool Near(const std::vector<uint8_t>& px, uint32_t w, uint32_t x, uint32_t y, int r, int g,
          int b) {
    constexpr int kTol = 24;
    return std::abs((int)PxAt(px, w, x, y, 0) - r) <= kTol &&
           std::abs((int)PxAt(px, w, x, y, 1) - g) <= kTol &&
           std::abs((int)PxAt(px, w, x, y, 2) - b) <= kTol;
}

bool CellsAre(const ecs::TilemapData& m, const ecs::TilemapLayer& layer, int x0, int y0,
              int x1, int y1, uint32_t v) {
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
            if (layer.tiles[(size_t)y * m.w + (uint32_t)x] != v) return false;
    return true;
}

uint32_t CountTile(const ecs::TilemapLayer& layer, uint32_t v) {
    uint32_t n = 0;
    for (uint32_t t : layer.tiles) n += t == v ? 1u : 0u;
    return n;
}

Vec2 CellWorld(int x, int y) {
    return Vec2{((float)x + 0.5f) * (float)kMapCell, ((float)y + 0.5f) * (float)kMapCell};
}

} // namespace

bool EditorApp::SeedSmokeTileProject() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path root(launchCopy_.projectDir);
    if (root.empty() || fs::exists(root / "project.lemon", ec)) return true;
    fs::create_directories(root / "Assets", ec);
    fs::create_directories(root / "Scenes", ec);
    {
        std::ofstream f(root / "project.lemon", std::ios::trunc);
        if (!f) {
            LEMON_ERROR("smoke-tile：夹具播种失败（project.lemon 不可写）");
            return false;
        }
        f << "{\"schemaVersion\":1,\"name\":\"smoke-tile\","
             "\"engineVersion\":\"0.6.0-m9\",\"guid\":\""
          << kProjectGuid << "\",\"entryScene\":\"Scenes/Paint.scene\"}\n";
    }
    auto writePng = [&](const char* name, uint8_t r, uint8_t g, uint8_t b, uint8_t a,
                        const char* guid) -> bool {
        std::vector<uint8_t> px((size_t)32 * 32 * 4);
        for (size_t i = 0; i < px.size(); i += 4) {
            px[i] = r;
            px[i + 1] = g;
            px[i + 2] = b;
            px[i + 3] = a;
        }
        const fs::path png = root / "Assets" / name;
        if (!stbi_write_png(png.string().c_str(), 32, 32, 4, px.data(), 32 * 4)) {
            LEMON_ERROR("smoke-tile：夹具播种失败（PNG 写入）：%s", png.string().c_str());
            return false;
        }
        std::ofstream m(png.string() + ".meta", std::ios::trunc);
        m << "{\"guid\":\"" << guid << "\",\"type\":\"sprite\",\"hash\":0,\"importedAt\":0}";
        return (bool)m;
    };
    if (!writePng("ground.png", 60, 140, 60, 255, kGroundGuid)) return false;
    if (!writePng("wall.png", 200, 200, 200, 255, kWallGuid)) return false;
    if (!writePng("empty.png", 0, 0, 0, 0, kEmptyGuid)) return false;
    if (!writePng("extra.png", 70, 110, 200, 255, kExtraGuid)) return false;
    {
        std::ofstream f(root / "Assets" / "paint.tileset", std::ios::trunc);
        f << "{\"schemaVersion\":1,\"name\":\"paint\",\"cell\":[32,32],\"tiles\":["
             "{\"sprite\":\""
          << kGroundGuid
          << "\",\"solid\":false,\"group\":0},"
             "{\"sprite\":\""
          << kWallGuid
          << "\",\"solid\":true,\"group\":0},"
             "{\"sprite\":\""
          << kEmptyGuid << "\",\"solid\":true,\"group\":0}],\"empty\":2}";
    }
    {
        std::ofstream f(root / "Assets" / "paint.tileset.meta", std::ios::trunc);
        f << "{\"guid\":\"" << kTilesetGuid
          << "\",\"type\":\"tileset\",\"hash\":0,\"importedAt\":0}";
    }
    {
        std::ofstream f(root / "Scenes" / "Paint.scene", std::ios::trunc);
        if (!f) {
            LEMON_ERROR("smoke-tile：夹具播种失败（Paint.scene 不可写）");
            return false;
        }
        f << "{\"schemaVersion\":2,\"name\":\"Paint\",\"entities\":[]}";
    }
    LEMON_LOG("smoke-tile：夹具项目已播种 → %s", root.string().c_str());
    return true;
}

Vec2 EditorApp::SmokeTilePoint(Vec2 world) {
    Camera2D& cam = viewport_->SceneCam();
    const uint32_t rtW = scenePanel_->LastRtW(), rtH = scenePanel_->LastRtH();
    const Vec2 s = viewport_->WorldToScreen(cam, world, rtW, rtH);
    const float vpW = scenePanel_->LastVpW(), vpH = scenePanel_->LastVpH();
    return Vec2{scenePanel_->LastVpX() + s.x * vpW / (float)std::max(1u, rtW),
                scenePanel_->LastVpY() + s.y * vpH / (float)std::max(1u, rtH)};
}

void EditorApp::SmokeTileSeed() {
    if (!Launch().smokeTile) return;
    Viewport().Quality().SetTier(renderer::QualityTier::Low);
    const std::string path = launchCopy_.projectDir + "/Scenes/Paint.scene";
    if (!ctx_.OpenScene(path)) {
        LEMON_ERROR("smoke-tile：夹具场景打开失败：%s", path.c_str());
        tile_.seedOk = false;
        return;
    }
    OpenTilePaletteEditor(lemon::assets::HexToGuid(kTilesetGuid));
    if (!tilePalettePanel_ || !tilePalettePanel_->CreateTilemapForTest(*this, kMapW, kMapH,
                                                                      kMapCell)) {
        LEMON_ERROR("smoke-tile：TilePalette 新建 tilemap 失败");
        tile_.seedOk = false;
        return;
    }
    ecs::TilemapData* tm = ctx_.ActiveScene().Tilemap();
    ecs::TilemapLayer* layer = tm ? tm->FirstLayer() : nullptr;
    tile_.seedOk = tm && layer && layer->resolved && layer->HasEmptyTile() &&
                   layer->emptyTile == kTileEmpty;
    Viewport().SceneCam().center = Vec2{kMapW * kMapCell * 0.5f, kMapH * kMapCell * 0.5f};
    Viewport().SceneCam().zoom = 1.0f;
    Viewport().SceneCam().halfHeight = 360.0f;
    LEMON_LOG("smoke-tile：夹具装载 resolved=%d（%ux%u, empty=%d）", tile_.seedOk ? 1 : 0,
              tm ? tm->w : 0, tm ? tm->h : 0,
              layer && layer->HasEmptyTile() ? (int)layer->emptyTile : -1);
}

void EditorApp::SmokeTileFrame(uint64_t frame) {
    if (!Launch().smokeTile) return;
    TileBrushState& tb = ctx_.TileBrush();
    ecs::TilemapData* tm = ctx_.ActiveScene().Tilemap();
    ecs::TilemapLayer* layer = tm ? tm->FirstLayer() : nullptr;
    auto inject = [&](Vec2 world, int button) {
        const Vec2 p = SmokeTilePoint(world);
        ui_->SetInputOverride(p.x, p.y, button);
    };
    if (frame == kTfLayout) {
        forceDefaultLayout_ = true;
        noProjectCardDismissed_ = true;
    } else if (frame == kTfBrushTool) {
        tb.tool = TileTool::Brush;
        tb.selectedTile = kTileGround;
    } else if (frame >= kTfBrushBegin && frame <= kTfBrushEnd) {
        // f5 按下 cell2；f6..f12 逐格拖到 cell9（held）；f13 松开
        const int cx = std::min(9, 2 + (int)(frame - kTfBrushBegin));
        const int button = frame == kTfBrushBegin ? 1 : (frame == kTfBrushEnd ? 0 : -1);
        inject(CellWorld(cx, 3), button);
    } else if (frame == kTfBrushCheck) {
        tile_.brushOk = tm && layer && CellsAre(*tm, *layer, 2, 3, 9, 3, kTileGround) &&
                        layer->tiles[3 * kMapW + 1] == kTileEmpty &&
                        layer->tiles[2 * kMapW + 2] == kTileEmpty;
    } else if (frame == kTfRectTool) {
        tb.tool = TileTool::Rect;
        tb.selectedTile = kTileWall;
    } else if (frame >= kTfRectBegin && frame <= kTfRectEnd) {
        static constexpr int kPath[6][2] = {{11, 1}, {12, 2}, {13, 3},
                                            {14, 4}, {15, 4}, {15, 4}};
        const int idx = std::min(5, (int)(frame - kTfRectBegin));
        const int button = frame == kTfRectBegin ? 1 : (frame == kTfRectEnd ? 0 : -1);
        inject(CellWorld(kPath[idx][0], kPath[idx][1]), button);
    } else if (frame == kTfRectCheck) {
        tile_.rectOk = tm && layer && CellsAre(*tm, *layer, 11, 1, 15, 4, kTileWall) &&
                       layer->tiles[1 * kMapW + 10] == kTileEmpty;
    } else if (frame == kTfPickTool) {
        tb.tool = TileTool::Eyedropper;
    } else if (frame == kTfPick) {
        inject(CellWorld(11, 1), 1);
    } else if (frame == kTfPickCheck) {
        inject(CellWorld(11, 1), 0);
        tile_.pickOk = tb.selectedTile == kTileWall;
    } else if (frame == kTfFloodTool) {
        tb.tool = TileTool::Flood;
    } else if (frame == kTfFlood) {
        inject(CellWorld(0, 0), 1);
    } else if (frame == kTfFloodEnd) {
        inject(CellWorld(0, 0), 0);
    } else if (frame == kTfFloodCheck) {
        // 240 = 8 地 + 20 墙 + 212 空；空区全部转墙 → 墙 232 / 地 8 / 空 0
        tile_.floodOk = layer && CountTile(*layer, kTileWall) == 232 &&
                        CountTile(*layer, kTileGround) == 8 &&
                        CountTile(*layer, kTileEmpty) == 0;
    } else if (frame == kTfEraseTool) {
        tb.tool = TileTool::Erase;
    } else if (frame == kTfEraseBefore) {
        tile_.jsonBeforeErase = ctx_.SnapshotSceneJson();
    } else if (frame >= kTfEraseBegin && frame <= kTfEraseEnd) {
        const int cx = std::min(4, 2 + (int)(frame - kTfEraseBegin));
        const int button = frame == kTfEraseBegin ? 1 : (frame == kTfEraseEnd ? 0 : -1);
        inject(CellWorld(cx, 3), button);
    } else if (frame == kTfEraseCheck) {
        tile_.eraseOk = tm && layer && CellsAre(*tm, *layer, 2, 3, 4, 3, kTileEmpty) &&
                        layer->tiles[3 * kMapW + 5] == kTileGround;
        tile_.jsonAfterErase = ctx_.SnapshotSceneJson();
    } else if (frame == kTfUndo) {
        if (!ctx_.Undo().Undo()) LEMON_ERROR("smoke-tile：Undo 栈空（擦除笔画未入栈）");
    } else if (frame == kTfUndoCheck) {
        tile_.undoOk = ctx_.SnapshotSceneJson() == tile_.jsonBeforeErase;
    } else if (frame == kTfRedo) {
        if (!ctx_.Undo().Redo()) LEMON_ERROR("smoke-tile：Redo 失败");
    } else if (frame == kTfRedoCheck) {
        tile_.redoOk = ctx_.SnapshotSceneJson() == tile_.jsonAfterErase;
    } else if (frame == kTfSave) {
        tile_.jsonAfterSave = ctx_.SnapshotSceneJson();
        if (!ctx_.SaveScene()) LEMON_ERROR("smoke-tile：SaveScene 失败");
    } else if (frame == kTfReopen) {
        const std::string path = launchCopy_.projectDir + "/Scenes/Paint.scene";
        if (!ctx_.OpenScene(path)) LEMON_ERROR("smoke-tile：重开场景失败");
    } else if (frame == kTfReopenCheck) {
        tile_.saveReopenOk = ctx_.SnapshotSceneJson() == tile_.jsonAfterSave;
    } else if (frame == kTfEditCap) {
        tile_.capReq = 1;
        tile_.capFrame = frame;
    } else if (frame == kTfPlay) {
        if (!EnterPlayProgrammatic()) {
            LEMON_ERROR("smoke-tile：进入 Play 失败");
            tile_.seedOk = false;
        }
    } else if (frame == kTfPlayCap) {
        tile_.capReq = 1;
        tile_.capFrame = frame;
    } else if (frame == kTfStop) {
        if (ctx_.Playing() && !StopPlay())
            LEMON_ERROR("smoke-tile：Stop 失败（editScene 复原未完成）");
    } else if (frame == kTfBackCap) {
        tile_.capReq = 1;
        tile_.capFrame = frame;
    } else if (frame == kTfSolid) {
        ecs::TilemapData* m = ctx_.ActiveScene().Tilemap();
        ecs::TilemapLayer* l = m ? m->FirstLayer() : nullptr;
        const int wallCell = 1 * (int)kMapW + 2; // 洪水墙区 (2,1)
        const bool before = m && m->walkable[(size_t)wallCell] == 0;
        const bool off = tilePalettePanel_ && tilePalettePanel_->SetTileSolidForTest(*this, kTileWall, false);
        const bool offOk = off && m && l && l->tileSolid[kTileWall] == 0 &&
                           m->walkable[(size_t)wallCell] == 1;
        const bool on = tilePalettePanel_ && tilePalettePanel_->SetTileSolidForTest(*this, kTileWall, true);
        const bool onOk = on && m && l && l->tileSolid[kTileWall] == 1 &&
                          m->walkable[(size_t)wallCell] == 0;
        tile_.solidOk = before && offOk && onOk;
    } else if (frame == kTfSolidCheck) {
        // 断言已在 kTfSolid 帧完成（写盘 + Rescan + Resolve 同步路径）
    } else if (frame == kTfAdd) {
        // M9 S2：添加瓦片（append-only）——面板 UI 同路径：写盘 + Rescan + Resolve
        const uint64_t extra = lemon::assets::HexToGuid(kExtraGuid);
        const bool added =
            tilePalettePanel_ && tilePalettePanel_->AddTileForTest(*this, extra, false, 0);
        std::ifstream f(launchCopy_.projectDir + "/Assets/paint.tileset");
        const std::string text((std::istreambuf_iterator<char>(f)),
                               std::istreambuf_iterator<char>());
        tile_.addOk = added && tm && layer && layer->tileSolid.size() == 4 &&
                      tb.selectedTile == kTileNew &&
                      text.find(kExtraGuid) != std::string::npos;
    } else if (frame == kTfGroup) {
        // M9 S2：组编辑回写（tileGroups 快照随 Resolve 同步）
        const bool set5 =
            tilePalettePanel_ && tilePalettePanel_->SetTileGroupForTest(*this, kTileNew, 5);
        const bool ok5 = set5 && layer && layer->tileGroups[kTileNew] == 5;
        const bool set0 =
            tilePalettePanel_ && tilePalettePanel_->SetTileGroupForTest(*this, kTileNew, 0);
        tile_.groupOk = ok5 && set0 && layer && layer->tileGroups[kTileNew] == 0;
    } else if (frame == kTfSprite) {
        // M9 S2：换贴图（只改 guid 不动下标；tileSpriteIds 与 ground 同槽）
        const uint64_t ground = lemon::assets::HexToGuid(kGroundGuid);
        const bool swapped = tilePalettePanel_ &&
                             tilePalettePanel_->SetTileSpriteForTest(*this, kTileNew, ground);
        tile_.spriteOk = swapped && layer && layer->tileSpriteIds[kTileNew] != 0 &&
                         layer->tileSpriteIds[kTileNew] == layer->tileSpriteIds[kTileGround];
    } else if (frame == kTfNewSolid) {
        // M9 S2：新瓦 solid 翻转（同 kTfSolid 同步路径）
        const bool on =
            tilePalettePanel_ && tilePalettePanel_->SetTileSolidForTest(*this, kTileNew, true);
        const bool onOk = on && layer && layer->tileSolid[kTileNew] == 1;
        const bool off =
            tilePalettePanel_ && tilePalettePanel_->SetTileSolidForTest(*this, kTileNew, false);
        tile_.newSolidOk = onOk && off && layer && layer->tileSolid[kTileNew] == 0;
    } else if (frame == kTfVerdict) {
        LEMON_LOG("smoke-tile: seed=%d brush=%d rect=%d pick=%d flood=%d erase=%d "
                  "undo=%d redo=%d saveReopen=%d edit=%d ground=%d wall=%d playSame=%d "
                  "backSame=%d solid=%d add=%d group=%d sprite=%d newSolid=%d",
                  tile_.seedOk ? 1 : 0, tile_.brushOk ? 1 : 0, tile_.rectOk ? 1 : 0,
                  tile_.pickOk ? 1 : 0, tile_.floodOk ? 1 : 0, tile_.eraseOk ? 1 : 0,
                  tile_.undoOk ? 1 : 0, tile_.redoOk ? 1 : 0, tile_.saveReopenOk ? 1 : 0,
                  tile_.editOk ? 1 : 0, tile_.groundOk ? 1 : 0, tile_.wallOk ? 1 : 0,
                  tile_.playSameOk ? 1 : 0, tile_.backSameOk ? 1 : 0,
                  tile_.solidOk ? 1 : 0, tile_.addOk ? 1 : 0, tile_.groupOk ? 1 : 0,
                  tile_.spriteOk ? 1 : 0, tile_.newSolidOk ? 1 : 0);
    }
}

void EditorApp::SmokeTileCapture(rhi::CommandList& cl, uint64_t frame) {
    if (!Launch().smokeTile || tile_.capReq == 0 || frame != tile_.capFrame) return;
    const rhi::Texture tex = Viewport().GameRenderTarget();
    if (tex.IsValid()) cl.DebugRecordTextureCapture(tex);
}

void EditorApp::SmokeTileSample(uint64_t frame) {
    if (!Launch().smokeTile) return;
    auto fetch = [&](std::vector<uint8_t>& px, uint32_t& w, uint32_t& h) {
        px.clear();
        return device_->DebugFetchTextureCapture(px, w, h) && !px.empty();
    };
    if (frame == kTfEditFetch && tile_.capReq == 1) {
        tile_.editOk = fetch(tile_.editPx, tile_.editW, tile_.editH);
        tile_.capReq = 0;
        if (tile_.editOk && tile_.editW > 8 && tile_.editH > 8) {
            const uint32_t w = tile_.editW, h = tile_.editH;
            auto probe = [&](float wx, float wy, int r, int g, int b) {
                const Vec2 scr = Viewport().WorldToScreen(Viewport().GameCam(),
                                                          Vec2{wx, wy}, w, h);
                const uint32_t px = (uint32_t)std::clamp((int)scr.x, 0, (int)w - 1);
                const uint32_t py = (uint32_t)std::clamp((int)scr.y, 0, (int)h - 1);
                return Near(tile_.editPx, w, px, py, r, g, b);
            };
            tile_.groundOk = probe(kGroundX, kGroundY, 60, 140, 60);
            tile_.wallOk = probe(kWallX, kWallY, 200, 200, 200);
        }
        LEMON_LOG("smoke-tile: Edit 基线帧 %s（地 %s / 墙 %s）", tile_.editOk ? "OK" : "FAIL",
                  tile_.groundOk ? "OK" : "FAIL", tile_.wallOk ? "OK" : "FAIL");
    } else if (frame == kTfPlayFetch && tile_.capReq == 1) {
        std::vector<uint8_t> px;
        uint32_t w = 0, h = 0;
        const bool ok = fetch(px, w, h);
        tile_.capReq = 0;
        tile_.playSameOk = ok && tile_.editOk && w == tile_.editW && h == tile_.editH &&
                           px.size() == tile_.editPx.size() &&
                           std::memcmp(px.data(), tile_.editPx.data(), px.size()) == 0;
        LEMON_LOG("smoke-tile: Play 帧 %s（vs Edit %s）", ok ? "OK" : "FAIL",
                  tile_.playSameOk ? "逐位同" : "有差");
    } else if (frame == kTfBackFetch && tile_.capReq == 1) {
        std::vector<uint8_t> px;
        uint32_t w = 0, h = 0;
        const bool ok = fetch(px, w, h);
        tile_.capReq = 0;
        tile_.backSameOk = ok && tile_.editOk && w == tile_.editW && h == tile_.editH &&
                           px.size() == tile_.editPx.size() &&
                           std::memcmp(px.data(), tile_.editPx.data(), px.size()) == 0;
        LEMON_LOG("smoke-tile: 复原帧 %s（vs Edit %s）", ok ? "OK" : "FAIL",
                  tile_.backSameOk ? "逐位同" : "有差");
    }
}

bool EditorApp::SmokeTileVerdict() {
    const bool pass = tile_.seedOk && tile_.brushOk && tile_.rectOk && tile_.pickOk &&
                      tile_.floodOk && tile_.eraseOk && tile_.undoOk && tile_.redoOk &&
                      tile_.saveReopenOk && tile_.editOk && tile_.groundOk && tile_.wallOk &&
                      tile_.playSameOk && tile_.backSameOk && tile_.solidOk &&
                      tile_.addOk && tile_.groupOk && tile_.spriteOk && tile_.newSolidOk;
    std::printf("smoke-tile: 夹具%s / 笔刷%s 矩形%s 取色%s 洪水%s 擦除%s / "
                "Undo%s Redo%s 存读%s / Edit%s 地%s 墙%s / Play%s 复原%s / 碰撞%s / "
                "添加%s 组%s 换贴%s 新瓦碰撞%s => %s\n",
                tile_.seedOk ? "OK" : "FAIL", tile_.brushOk ? "OK" : "FAIL",
                tile_.rectOk ? "OK" : "FAIL", tile_.pickOk ? "OK" : "FAIL",
                tile_.floodOk ? "OK" : "FAIL", tile_.eraseOk ? "OK" : "FAIL",
                tile_.undoOk ? "逐字节同" : "FAIL", tile_.redoOk ? "逐字节同" : "FAIL",
                tile_.saveReopenOk ? "逐字节同" : "FAIL", tile_.editOk ? "OK" : "FAIL",
                tile_.groundOk ? "OK" : "FAIL", tile_.wallOk ? "OK" : "FAIL",
                tile_.playSameOk ? "逐位同" : "FAIL", tile_.backSameOk ? "逐位同" : "FAIL",
                tile_.solidOk ? "OK" : "FAIL", tile_.addOk ? "OK" : "FAIL",
                tile_.groupOk ? "OK" : "FAIL", tile_.spriteOk ? "OK" : "FAIL",
                tile_.newSolidOk ? "OK" : "FAIL", pass ? "PASS" : "FAIL");
    return pass;
}

} // namespace lemon::editor
