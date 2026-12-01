// Lemon 编辑器 — --smoke-tile 编辑器瓦片链冒烟（M9 批④；M12 批⑤b 图层 UI 扩）
// 夹具 = 空目录自播种项目（project.lemon + 4 个 32×32 程序化 PNG：地绿/墙白/
// 透明瓦/扩展蓝 + paint.tileset（3 瓦）+ small.tileset（2 瓦，越界回落用）+
// 无 tilemap 空场景）；场景打开后经 TilePalette 面板新建 20×12 图（整图哨兵），
// 再以真实 ImGui 输入注入走五件：
//   笔刷拖线（ground 行）→ 矩形拖框（wall 区）→ 取色（墙瓦）→ 洪水（未画→墙）
//   → 擦除（地线三格→未画）
// 机器断言：五工具图样 / Undo·Redo 场景串逐字节同 / 存→重开逐字节同 /
// Edit vs Play gameRT 逐位同 / ExitPlay 复原逐位同 / tileset.solid 翻转 →
// walkable 翻转；M9 S2 瓦片类型管理（添加/组/换贴/新瓦碰撞）；M12 批⑤b 图层 UI
// 十项（建层 / 活动层笔刷 / 跨层取色 / 拖序跨分隔线（真实输入注入）/ 复制 / 删除 /
// 锁定挡笔刷 / 改 tileset 越界回落 / Play 只读与眼睛丢弃 / 无图隐藏）。
// M14 批① 扩段：整图瓦片集（创建 / 识别 / 调色板列数 / 选格 / 切片解析 / 瓦片集 Undo·Redo）
// 末帧裁决：smoke-tile: ... => PASS。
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
#include "Layers/TilemapLayerOps.h" // M12 批⑤b：跨段/越界断言
#include "Localization/Localization.h"
#include "Renderer/Camera2D.h"
#include "Panels/BuiltInPanels.h"
#include "Tooling/TestHooks.h" // M12 批⑤b：层行/分隔线拖拽注入定位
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
// M12 批⑤a/b：图层 UI 扩段（组可见 → 建层 → 活动层笔刷 → 跨层取色 → 拖序跨线
// → 复制 → 删除 → 锁定挡笔刷 → 越界回落 → Play 只读/眼睛丢弃 → 无图隐藏）
constexpr uint64_t kTfGroupCheck = 96;
constexpr uint64_t kTfCreateLayer = 98, kTfCreateCheck = 100;
constexpr uint64_t kTfLayerBrushTool = 101, kTfLayerBrushBegin = 102, kTfLayerBrushEnd = 104;
constexpr uint64_t kTfLayerBrushCheck = 106;
constexpr uint64_t kTfPickCrossTool = 107, kTfPickCross = 108, kTfPickCrossEnd = 109;
constexpr uint64_t kTfPickCrossCheck = 110;
constexpr uint64_t kTfDragBegin = 112, kTfDragMove1 = 113, kTfDragMove2 = 114;
constexpr uint64_t kTfDragEnd = 115, kTfDragCheck = 117;
constexpr uint64_t kTfDuplicate = 119, kTfDuplicateCheck = 121;
constexpr uint64_t kTfDeleteDup = 123, kTfDeleteCheck = 125;
constexpr uint64_t kTfLock = 127, kTfLockBegin = 129, kTfLockEnd = 131, kTfLockCheck = 133;
constexpr uint64_t kTfOutDomainPrep = 135, kTfOutDomain = 137, kTfOutDomainCheck = 139;
constexpr uint64_t kTfPlay2 = 141, kTfPlay2Attempt = 143, kTfPlay2Eye = 145;
constexpr uint64_t kTfStop2 = 147, kTfStop2Check = 149;
constexpr uint64_t kTfNewScene = 151, kTfHiddenCheck = 153;
// M14 批①：整图瓦片集扩段（创建 → 面板装载/列数/识别 → 选格 → 建图/落笔 → 切片解析
// → solid 翻转 → 瓦片集 Undo·Redo）；裁决帧后移
constexpr uint64_t kTfSheetCreate = 155, kTfSheetCheck = 157;
constexpr uint64_t kTfSheetPick = 159, kTfSheetPickEnd = 160, kTfSheetPickCheck = 161;
constexpr uint64_t kTfSheetPaint = 163, kTfSheetResolve = 164;
constexpr uint64_t kTfSheetSolid = 166, kTfSheetUndo = 167, kTfSheetUndoCheck = 168;
constexpr uint64_t kTfSheetRedo = 169, kTfSheetRedoCheck = 170;
constexpr uint64_t kTfVerdict = 180;

constexpr const char* kProjectGuid = "7e6b000000000001";
constexpr const char* kTilesetGuid = "7e6b000000000002";
constexpr const char* kSmallTilesetGuid = "7e6b000000000003"; // 批⑤b：越界回落（2 瓦）
constexpr const char* kGroundGuid = "7e6b00000000000a";
constexpr const char* kWallGuid = "7e6b00000000000b";
constexpr const char* kEmptyGuid = "7e6b00000000000c";
constexpr const char* kExtraGuid = "7e6b00000000000d";
constexpr const char* kSheet4Guid = "7e6b00000000000e"; // M14 批①：整图瓦片集夹具（4×4）
constexpr uint32_t kMapW = 20, kMapH = 12, kMapCell = 32;
constexpr uint32_t kTileGround = 0, kTileWall = 1, kTileNew = 3;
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

/// M14 批①：读项目内文件原文（瓦片集资产轨前后对照；读不到 = 空串）
std::string ReadProjectFile(const std::string& projectDir, const char* rel) {
    std::ifstream f(projectDir + "/" + rel, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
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
    // M14 批①：整图瓦片集夹具 64×64（4×4 格 × 16px，逐格纯色；格 12 = 标准布局
    // 空瓦位 alpha 0——识别体检的 emptyClear 关）。.meta 不带 importer 段 = 未切片，
    // 让 CreateTileset 走 SetGridSlice 路径
    auto writeSheetPng = [&](const char* name, const char* guid) -> bool {
        constexpr uint32_t kSize = 64, kCell = 16;
        std::vector<uint8_t> px((size_t)kSize * kSize * 4);
        for (uint32_t c = 0; c < 16; ++c) {
            const uint32_t q = c % 4, r = c / 4;
            const uint8_t a = c == 12 ? 0 : 255;
            for (uint32_t y = 0; y < kCell; ++y)
                for (uint32_t x = 0; x < kCell; ++x) {
                    const size_t o =
                        (((size_t)r * kCell + y) * kSize + (size_t)q * kCell + x) * 4;
                    px[o] = (uint8_t)(40 + 13 * c);
                    px[o + 1] = (uint8_t)(90 + 7 * c);
                    px[o + 2] = (uint8_t)(160 + 5 * c);
                    px[o + 3] = a;
                }
        }
        const fs::path png = root / "Assets" / name;
        if (!stbi_write_png(png.string().c_str(), (int)kSize, (int)kSize, 4, px.data(),
                            (int)kSize * 4)) {
            LEMON_ERROR("smoke-tile：夹具播种失败（PNG 写入）：%s", png.string().c_str());
            return false;
        }
        std::ofstream m(png.string() + ".meta", std::ios::trunc);
        m << "{\"guid\":\"" << guid << "\",\"type\":\"sprite\",\"hash\":0,\"importedAt\":0}";
        return (bool)m;
    };
    if (!writeSheetPng("sheet4.png", kSheet4Guid)) return false;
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
    // M12 批⑤b：小 tileset（2 瓦）——检查器图层页改 tileset 的越界回落夹具
    {
        std::ofstream f(root / "Assets" / "small.tileset", std::ios::trunc);
        f << "{\"schemaVersion\":1,\"name\":\"small\",\"cell\":[32,32],\"tiles\":["
             "{\"sprite\":\""
          << kGroundGuid
          << "\",\"solid\":false,\"group\":0},"
             "{\"sprite\":\""
          << kWallGuid << "\",\"solid\":true,\"group\":0}]}";
    }
    {
        std::ofstream f(root / "Assets" / "small.tileset.meta", std::ios::trunc);
        f << "{\"guid\":\"" << kSmallTilesetGuid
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
    tile_.groundLayerId = layer ? layer->id : 0;
    // M12 批⑤a（ADR-027 D4）：新建图整图哨兵（未画），不再依赖 tileset.empty
    tile_.seedOk = tm && layer && layer->resolved && tm->layers.size() == 1 &&
                   layer->name == "Ground" &&
                   CountTile(*layer, ecs::kNoTile) == kMapW * kMapH;
    Viewport().SceneCam().center = Vec2{kMapW * kMapCell * 0.5f, kMapH * kMapCell * 0.5f};
    Viewport().SceneCam().zoom = 1.0f;
    Viewport().SceneCam().halfHeight = 360.0f;
    LEMON_LOG("smoke-tile：夹具装载 resolved=%d（%ux%u, layers=%zu, 未画=%u）",
              tile_.seedOk ? 1 : 0, tm ? tm->w : 0, tm ? tm->h : 0,
              tm ? tm->layers.size() : 0,
              layer ? CountTile(*layer, ecs::kNoTile) : 0);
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
                        layer->tiles[3 * kMapW + 1] == ecs::kNoTile &&
                        layer->tiles[2 * kMapW + 2] == ecs::kNoTile;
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
                       layer->tiles[1 * kMapW + 10] == ecs::kNoTile;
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
        // 240 = 8 地 + 20 墙 + 212 未画；未画区全部转墙 → 墙 232 / 地 8 / 未画 0
        tile_.floodOk = layer && CountTile(*layer, kTileWall) == 232 &&
                        CountTile(*layer, kTileGround) == 8 &&
                        CountTile(*layer, ecs::kNoTile) == 0;
    } else if (frame == kTfEraseTool) {
        tb.tool = TileTool::Erase;
    } else if (frame == kTfEraseBefore) {
        tile_.jsonBeforeErase = ctx_.SnapshotSceneJson();
    } else if (frame >= kTfEraseBegin && frame <= kTfEraseEnd) {
        const int cx = std::min(4, 2 + (int)(frame - kTfEraseBegin));
        const int button = frame == kTfEraseBegin ? 1 : (frame == kTfEraseEnd ? 0 : -1);
        inject(CellWorld(cx, 3), button);
    } else if (frame == kTfEraseCheck) {
        tile_.eraseOk = tm && layer && CellsAre(*tm, *layer, 2, 3, 4, 3, ecs::kNoTile) &&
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
    } else if (frame == kTfGroupCheck) {
        tile_.groupShownOk = hierarchyPanel_ && hierarchyPanel_->TilemapGroupDrawnForTest();
    } else if (frame == kTfCreateLayer) {
        if (!hierarchyPanel_ || !hierarchyPanel_->CreateLayerForTest(*this, "Decor"))
            LEMON_ERROR("smoke-tile：建层失败");
    } else if (frame == kTfCreateCheck) {
        ecs::TilemapData* m = ctx_.ActiveScene().Tilemap();
        tile_.decorLayerId = ctx_.SelectedLayerId();
        ecs::TilemapLayer* d = m ? m->LayerById(tile_.decorLayerId) : nullptr;
        ecs::TilemapLayer* g = m ? m->LayerById(tile_.groundLayerId) : nullptr;
        tile_.createLayerOk =
            m && m->LayerCount() == 2 && d && g && d->resolved && d->name == "Decor" &&
            d->order == -32767 && g->order == -32768 &&
            m->layers[0].id == tile_.decorLayerId &&
            CountTile(*d, ecs::kNoTile) == kMapW * kMapH;
    } else if (frame == kTfLayerBrushTool) {
        tb.tool = TileTool::Brush;
        tb.selectedTile = kTileGround;
    } else if (frame >= kTfLayerBrushBegin && frame <= kTfLayerBrushEnd) {
        const int button = frame == kTfLayerBrushBegin ? 1 : (frame == kTfLayerBrushEnd ? 0 : -1);
        inject(CellWorld(10, 8), button);
    } else if (frame == kTfLayerBrushCheck) {
        ecs::TilemapData* m = ctx_.ActiveScene().Tilemap();
        ecs::TilemapLayer* d = m ? m->LayerById(tile_.decorLayerId) : nullptr;
        ecs::TilemapLayer* g = m ? m->LayerById(tile_.groundLayerId) : nullptr;
        tile_.activeBrushOk = d && g && d->tiles[8 * kMapW + 10] == kTileGround &&
                              g->tiles[8 * kMapW + 10] != kTileGround;
    } else if (frame == kTfPickCrossTool) {
        ctx_.SelectLayer(tile_.groundLayerId);
        tb.tool = TileTool::Eyedropper;
    } else if (frame == kTfPickCross) {
        inject(CellWorld(10, 8), 1);
    } else if (frame == kTfPickCrossEnd) {
        inject(CellWorld(10, 8), 0);
    } else if (frame == kTfPickCrossCheck) {
        tile_.pickCrossOk = ctx_.SelectedLayerId() == tile_.decorLayerId &&
                            tb.selectedTile == kTileGround;
    } else if (frame == kTfDragBegin) {
        ImVec2 mn{}, mx{};
        const std::string key = "hier.layer." + std::to_string(tile_.decorLayerId);
        if (testhooks::Find(key.c_str(), mn, mx))
            ui_->SetInputOverride((mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f, 1);
        else
            LEMON_ERROR("smoke-tile：拖序定位失败（%s）", key.c_str());
    } else if (frame == kTfDragMove1) {
        ImVec2 mn{}, mx{};
        const std::string key = "hier.layer." + std::to_string(tile_.decorLayerId);
        if (testhooks::Find(key.c_str(), mn, mx))
            ui_->SetInputOverride((mn.x + mx.x) * 0.5f, mn.y - 8.0f, -1);
    } else if (frame == kTfDragMove2 || frame == kTfDragEnd) {
        ImVec2 mn{}, mx{};
        if (testhooks::Find("hier.layer_sep", mn, mx))
            ui_->SetInputOverride((mn.x + mx.x) * 0.5f, mn.y + (mx.y - mn.y) * 0.25f,
                                  frame == kTfDragEnd ? 0 : -1);
    } else if (frame == kTfDragCheck) {
        ecs::TilemapData* m = ctx_.ActiveScene().Tilemap();
        ecs::TilemapLayer* d = m ? m->LayerById(tile_.decorLayerId) : nullptr;
        ecs::TilemapLayer* g = m ? m->LayerById(tile_.groundLayerId) : nullptr;
        tile_.dragCrossOk = m && m->LayerCount() == 2 && layers::AboveCount(*m) == 1 &&
                            m->layers[0].id == tile_.decorLayerId &&
                            m->layers[1].id == tile_.groundLayerId && d && g &&
                            d->order == 32767 && g->order == -32768;
    } else if (frame == kTfDuplicate) {
        if (!hierarchyPanel_ ||
            !hierarchyPanel_->DuplicateLayerForTest(*this, tile_.decorLayerId))
            LEMON_ERROR("smoke-tile：复制层失败");
        tile_.dupLayerId = ctx_.SelectedLayerId();
    } else if (frame == kTfDuplicateCheck) {
        ecs::TilemapData* m = ctx_.ActiveScene().Tilemap();
        ecs::TilemapLayer* dup = m ? m->LayerById(tile_.dupLayerId) : nullptr;
        ecs::TilemapLayer* d = m ? m->LayerById(tile_.decorLayerId) : nullptr;
        tile_.duplicateOk = m && m->LayerCount() == 3 && dup && d &&
                            dup->name == "Decor 2" && dup->tiles == d->tiles &&
                            m->layers[0].id == tile_.dupLayerId && dup->order == 32767;
    } else if (frame == kTfDeleteDup) {
        if (!hierarchyPanel_ ||
            !hierarchyPanel_->DeleteLayerForTest(*this, tile_.dupLayerId))
            LEMON_ERROR("smoke-tile：删除层失败");
    } else if (frame == kTfDeleteCheck) {
        ecs::TilemapData* m = ctx_.ActiveScene().Tilemap();
        ecs::TilemapLayer* d = m ? m->LayerById(tile_.decorLayerId) : nullptr;
        ecs::TilemapLayer* g = m ? m->LayerById(tile_.groundLayerId) : nullptr;
        tile_.deleteLayerOk =
            m && m->LayerCount() == 2 && !m->LayerById(tile_.dupLayerId) &&
            ctx_.SelectedLayerId() == tile_.decorLayerId && d && g &&
            d->order == 32767 && g->order == -32768;
    } else if (frame == kTfLock) {
        ctx_.SelectLayer(tile_.groundLayerId);
        tb.tool = TileTool::Brush;
        tb.selectedTile = kTileGround;
        ctx_.SetLayerLocked(tile_.groundLayerId, true);
        ecs::TilemapData* m = ctx_.ActiveScene().Tilemap();
        ecs::TilemapLayer* g = m ? m->LayerById(tile_.groundLayerId) : nullptr;
        tile_.lockCellBefore = g ? g->tiles[8 * kMapW + 5] : ecs::kNoTile;
        tile_.lockBlockOk = tilePalettePanel_ && tilePalettePanel_->PaintBlockedForTest(*this);
    } else if (frame >= kTfLockBegin && frame <= kTfLockEnd) {
        const int button = frame == kTfLockBegin ? 1 : (frame == kTfLockEnd ? 0 : -1);
        inject(CellWorld(5, 8), button);
    } else if (frame == kTfLockCheck) {
        ecs::TilemapData* m = ctx_.ActiveScene().Tilemap();
        ecs::TilemapLayer* g = m ? m->LayerById(tile_.groundLayerId) : nullptr;
        tile_.lockBlockOk = tile_.lockBlockOk && g &&
                            g->tiles[8 * kMapW + 5] == tile_.lockCellBefore;
        ctx_.SetLayerLocked(tile_.groundLayerId, false);
    } else if (frame == kTfOutDomainPrep) {
        ctx_.SelectLayer(tile_.groundLayerId);
        tb.tool = TileTool::Select;
        ecs::TilemapData* m = ctx_.ActiveScene().Tilemap();
        ecs::TilemapLayer* g = m ? m->LayerById(tile_.groundLayerId) : nullptr;
        if (m && g) PaintCell(*m, *g, 5, 8, kTileNew); // 新瓦越界回落夹具
    } else if (frame == kTfOutDomain) {
        const uint64_t small = lemon::assets::HexToGuid(kSmallTilesetGuid);
        ctx_.SetTilemapLayerTileset(tile_.groundLayerId, small, 2);
    } else if (frame == kTfOutDomainCheck) {
        ecs::TilemapData* m = ctx_.ActiveScene().Tilemap();
        ecs::TilemapLayer* g = m ? m->LayerById(tile_.groundLayerId) : nullptr;
        const uint64_t small = lemon::assets::HexToGuid(kSmallTilesetGuid);
        tile_.outOfDomainOk =
            g && g->tilesetGuid == small && g->resolved &&
            g->tiles[8 * kMapW + 5] == ecs::kNoTile &&
            g->tiles[9 * kMapW + 5] == kTileWall && g->tileSolid.size() == 2;
    } else if (frame == kTfPlay2) {
        if (!EnterPlayProgrammatic()) {
            LEMON_ERROR("smoke-tile：二次进入 Play 失败");
            tile_.playReadonlyOk = false;
        }
    } else if (frame == kTfPlay2Attempt) {
        ecs::TilemapData* m = ctx_.ActiveScene().Tilemap();
        ecs::TilemapLayer* d = m ? m->LayerById(tile_.decorLayerId) : nullptr;
        ecs::TilemapLayer* g = m ? m->LayerById(tile_.groundLayerId) : nullptr;
        if (m && d && g) {
            const std::string name = d->name;
            const int16_t order = d->order;
            const bool rename = hierarchyPanel_->RenameLayerForTest(*this, d->id, "Nope");
            const bool del = hierarchyPanel_->DeleteLayerForTest(*this, g->id);
            const bool move = hierarchyPanel_->MoveLayerToSideForTest(*this, g->id, true);
            tile_.playReadonlyOk = ctx_.Playing() && !rename && !del && !move &&
                                   m->LayerCount() == 2 && d->name == name &&
                                   d->order == order;
        }
    } else if (frame == kTfPlay2Eye) {
        const bool off = ctx_.SetTilemapLayerEnabled(tile_.decorLayerId, false);
        ecs::TilemapData* m = ctx_.ActiveScene().Tilemap();
        ecs::TilemapLayer* d = m ? m->LayerById(tile_.decorLayerId) : nullptr;
        tile_.eyeDiscardOk = off && d && !d->enabled;
    } else if (frame == kTfStop2) {
        if (ctx_.Playing() && !StopPlay()) LEMON_ERROR("smoke-tile：二次 Stop 失败");
    } else if (frame == kTfStop2Check) {
        ecs::TilemapData* m = ctx_.ActiveScene().Tilemap();
        ecs::TilemapLayer* d = m ? m->LayerById(tile_.decorLayerId) : nullptr;
        tile_.eyeDiscardOk = tile_.eyeDiscardOk && !ctx_.Playing() && d && d->enabled;
    } else if (frame == kTfNewScene) {
        ctx_.NewScene();
    } else if (frame == kTfHiddenCheck) {
        tile_.noMapHiddenOk = !ctx_.ActiveScene().HasTilemap() && hierarchyPanel_ &&
                              !hierarchyPanel_->TilemapGroupVisibleForTest(
                                  ctx_.ActiveScene(), "");
    } else if (frame == kTfSheetCreate) {
        // M14 批①：整图瓦片集创建（未切片图集 → SetGridSlice 网格 + 标准布局识别）
        std::string err, warn;
        const uint64_t g = CreateTileset("Assets", "sheet4",
                                         lemon::assets::HexToGuid(kSheet4Guid), 16, 16, true,
                                         err, &warn);
        tile_.sheetTilesetGuid = g;
        const std::string ts = ReadProjectFile(launchCopy_.projectDir, "Assets/sheet4.tileset");
        const std::string meta =
            ReadProjectFile(launchCopy_.projectDir, "Assets/sheet4.png.meta");
        tile_.sheetCreateOk = g != 0 && warn.empty() &&
                              ts.find("\"sheet\"") != std::string::npos &&
                              ts.find("\"terrains\"") != std::string::npos &&
                              meta.find("\"slice\"") != std::string::npos &&
                              meta.find("\"frames\"") != std::string::npos;
        if (!tile_.sheetCreateOk) LEMON_ERROR("smoke-tile：新建瓦片集失败：%s", err.c_str());
        // 代码事实：调色板格只在场景已有 tilemap 时绘制（无图 = 建图表单），故建图
        // 提前到本帧（原 kTfSheetPaint 的建图步）——157 列数 / 159 选格才能走真实 UI
        if (!tilePalettePanel_ ||
            !tilePalettePanel_->CreateTilemapForTest(*this, kMapW, kMapH, 16))
            LEMON_ERROR("smoke-tile：整图瓦片集新建 tilemap 失败");
    } else if (frame == kTfSheetCheck) {
        // 面板已按 target 装载两帧：列数随图集（4×4）+ 标准布局自动识别
        tile_.paletteColsOk =
            tilePalettePanel_ && tilePalettePanel_->LoadedGuidForTest() == tile_.sheetTilesetGuid &&
            tilePalettePanel_->PaletteColsForTest() == 4;
        static constexpr uint32_t kStandard[16] = {12, 15, 8, 9, 0, 11, 14, 7,
                                                   13, 4, 1, 10, 3, 2, 5, 6};
        if (tilePalettePanel_) {
            const auto& terrains = tilePalettePanel_->TerrainsForTest();
            tile_.recognizeOk =
                terrains.size() == 1 &&
                std::equal(terrains[0].tiles.begin(), terrains[0].tiles.end(), kStandard);
        }
    } else if (frame == kTfSheetPick) {
        ImVec2 mn{}, mx{};
        if (testhooks::Find("tile.cell.5", mn, mx))
            ui_->SetInputOverride((mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f, 1);
        else
            LEMON_ERROR("smoke-tile：调色板格 5 定位失败");
    } else if (frame == kTfSheetPickEnd) {
        ImVec2 mn{}, mx{};
        if (testhooks::Find("tile.cell.5", mn, mx))
            ui_->SetInputOverride((mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f, 0);
    } else if (frame == kTfSheetPickCheck) {
        tile_.pickCellOk = tb.selectedTile == 5;
    } else if (frame == kTfSheetPaint) {
        // 建图已前移到 kTfSheetCreate（调色板格需已有 tilemap）；本帧只落笔
        ecs::TilemapData* m = ctx_.ActiveScene().Tilemap();
        ecs::TilemapLayer* l = m ? m->FirstLayer() : nullptr;
        if (m && l) PaintCell(*m, *l, 3, 3, 5);
    } else if (frame == kTfSheetResolve) {
        // 切片解析：图集条目 16 格 + 层 tileSpriteIds[5] = 切片连号（非 0）
        const lemon::editor::AssetEntry* se =
            ctx_.Assets().FindByGuid(lemon::assets::HexToGuid(kSheet4Guid));
        ecs::TilemapData* m = ctx_.ActiveScene().Tilemap();
        ecs::TilemapLayer* l = m ? m->FirstLayer() : nullptr;
        tile_.sheetResolveOk = se && se->Sliced() && se->sliceCount == 16 && l &&
                               l->resolved && l->tileSpriteIds.size() == 16 &&
                               l->tileSpriteIds[5] == se->SliceSpriteId(5) &&
                               l->tileSpriteIds[5] != 0 && l->tiles[3 * kMapW + 3] == 5;
    } else if (frame == kTfSheetSolid) {
        // 瓦片集资产轨：solid 翻转落盘 + 新文本含 "solid": true
        tile_.sheetTextBefore = ReadProjectFile(launchCopy_.projectDir, "Assets/sheet4.tileset");
        const bool ok =
            tilePalettePanel_ && tilePalettePanel_->SetTileSolidForTest(*this, 5, true);
        tile_.sheetTextAfter = ReadProjectFile(launchCopy_.projectDir, "Assets/sheet4.tileset");
        tile_.tilesetUndoOk = ok && tile_.sheetTextBefore != tile_.sheetTextAfter &&
                              tile_.sheetTextAfter.find("\"solid\": true") != std::string::npos;
    } else if (frame == kTfSheetUndo) {
        if (!ctx_.Undo().Undo()) LEMON_ERROR("smoke-tile：瓦片集 Undo 栈空");
    } else if (frame == kTfSheetUndoCheck) {
        tile_.tilesetUndoOk =
            tile_.tilesetUndoOk &&
            ReadProjectFile(launchCopy_.projectDir, "Assets/sheet4.tileset") ==
                tile_.sheetTextBefore;
    } else if (frame == kTfSheetRedo) {
        if (!ctx_.Undo().Redo()) LEMON_ERROR("smoke-tile：瓦片集 Redo 失败");
    } else if (frame == kTfSheetRedoCheck) {
        tile_.tilesetRedoOk =
            ReadProjectFile(launchCopy_.projectDir, "Assets/sheet4.tileset") ==
            tile_.sheetTextAfter;
    } else if (frame == kTfVerdict) {
        LEMON_LOG("smoke-tile: seed=%d brush=%d rect=%d pick=%d flood=%d erase=%d "
                  "undo=%d redo=%d saveReopen=%d edit=%d ground=%d wall=%d playSame=%d "
                  "backSame=%d solid=%d add=%d group=%d sprite=%d newSolid=%d "
                  "groupShown=%d noMapHidden=%d createLayer=%d activeBrush=%d pickCross=%d "
                  "dragCross=%d duplicate=%d deleteLayer=%d lockBlock=%d outOfDomain=%d "
                  "playReadonly=%d eyeDiscard=%d"
                  " sheetCreate=%d paletteCols=%d pickCell=%d sheetResolve=%d recognize=%d"
                  " tilesetUndo=%d tilesetRedo=%d",
                  tile_.seedOk ? 1 : 0, tile_.brushOk ? 1 : 0, tile_.rectOk ? 1 : 0,
                  tile_.pickOk ? 1 : 0, tile_.floodOk ? 1 : 0, tile_.eraseOk ? 1 : 0,
                  tile_.undoOk ? 1 : 0, tile_.redoOk ? 1 : 0, tile_.saveReopenOk ? 1 : 0,
                  tile_.editOk ? 1 : 0, tile_.groundOk ? 1 : 0, tile_.wallOk ? 1 : 0,
                  tile_.playSameOk ? 1 : 0, tile_.backSameOk ? 1 : 0,
                  tile_.solidOk ? 1 : 0, tile_.addOk ? 1 : 0, tile_.groupOk ? 1 : 0,
                  tile_.spriteOk ? 1 : 0, tile_.newSolidOk ? 1 : 0,
                  tile_.groupShownOk ? 1 : 0, tile_.noMapHiddenOk ? 1 : 0,
                  tile_.createLayerOk ? 1 : 0, tile_.activeBrushOk ? 1 : 0,
                  tile_.pickCrossOk ? 1 : 0, tile_.dragCrossOk ? 1 : 0,
                  tile_.duplicateOk ? 1 : 0, tile_.deleteLayerOk ? 1 : 0,
                  tile_.lockBlockOk ? 1 : 0, tile_.outOfDomainOk ? 1 : 0,
                  tile_.playReadonlyOk ? 1 : 0, tile_.eyeDiscardOk ? 1 : 0,
                  tile_.sheetCreateOk ? 1 : 0, tile_.paletteColsOk ? 1 : 0,
                  tile_.pickCellOk ? 1 : 0, tile_.sheetResolveOk ? 1 : 0,
                  tile_.recognizeOk ? 1 : 0, tile_.tilesetUndoOk ? 1 : 0,
                  tile_.tilesetRedoOk ? 1 : 0);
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
                      tile_.addOk && tile_.groupOk && tile_.spriteOk && tile_.newSolidOk &&
                      tile_.groupShownOk && tile_.noMapHiddenOk && tile_.createLayerOk &&
                      tile_.activeBrushOk && tile_.pickCrossOk && tile_.dragCrossOk &&
                      tile_.duplicateOk && tile_.deleteLayerOk && tile_.lockBlockOk &&
                      tile_.outOfDomainOk && tile_.playReadonlyOk && tile_.eyeDiscardOk &&
                      tile_.sheetCreateOk && tile_.paletteColsOk && tile_.pickCellOk &&
                      tile_.sheetResolveOk && tile_.recognizeOk && tile_.tilesetUndoOk &&
                      tile_.tilesetRedoOk;
    std::printf("smoke-tile: 夹具%s / 笔刷%s 矩形%s 取色%s 洪水%s 擦除%s / "
                "Undo%s Redo%s 存读%s / Edit%s 地%s 墙%s / Play%s 复原%s / 碰撞%s / "
                "添加%s 组%s 换贴%s 新瓦碰撞%s / 组显示%s 无图隐藏%s 建层%s 活动层笔刷%s / "
                "跨层取色%s 拖序跨线%s 复制%s 删除%s 锁定挡笔刷%s 越界回落%s / "
                "Play只读%s 眼睛丢弃%s"
                " / 图集创建%s 列数%s 选格%s 切片解析%s 识别%s 瓦片集Undo%s Redo%s => %s\n",
                tile_.seedOk ? "OK" : "FAIL", tile_.brushOk ? "OK" : "FAIL",
                tile_.rectOk ? "OK" : "FAIL", tile_.pickOk ? "OK" : "FAIL",
                tile_.floodOk ? "OK" : "FAIL", tile_.eraseOk ? "OK" : "FAIL",
                tile_.undoOk ? "逐字节同" : "FAIL", tile_.redoOk ? "逐字节同" : "FAIL",
                tile_.saveReopenOk ? "逐字节同" : "FAIL", tile_.editOk ? "OK" : "FAIL",
                tile_.groundOk ? "OK" : "FAIL", tile_.wallOk ? "OK" : "FAIL",
                tile_.playSameOk ? "逐位同" : "FAIL", tile_.backSameOk ? "逐位同" : "FAIL",
                tile_.solidOk ? "OK" : "FAIL", tile_.addOk ? "OK" : "FAIL",
                tile_.groupOk ? "OK" : "FAIL", tile_.spriteOk ? "OK" : "FAIL",
                tile_.newSolidOk ? "OK" : "FAIL", tile_.groupShownOk ? "OK" : "FAIL",
                tile_.noMapHiddenOk ? "OK" : "FAIL", tile_.createLayerOk ? "OK" : "FAIL",
                tile_.activeBrushOk ? "OK" : "FAIL", tile_.pickCrossOk ? "OK" : "FAIL",
                tile_.dragCrossOk ? "OK" : "FAIL", tile_.duplicateOk ? "OK" : "FAIL",
                tile_.deleteLayerOk ? "OK" : "FAIL", tile_.lockBlockOk ? "OK" : "FAIL",
                tile_.outOfDomainOk ? "OK" : "FAIL", tile_.playReadonlyOk ? "OK" : "FAIL",
                tile_.eyeDiscardOk ? "OK" : "FAIL", tile_.sheetCreateOk ? "OK" : "FAIL",
                tile_.paletteColsOk ? "OK" : "FAIL", tile_.pickCellOk ? "OK" : "FAIL",
                tile_.sheetResolveOk ? "OK" : "FAIL", tile_.recognizeOk ? "OK" : "FAIL",
                tile_.tilesetUndoOk ? "逐字节同" : "FAIL",
                tile_.tilesetRedoOk ? "逐字节同" : "FAIL", pass ? "PASS" : "FAIL");
    return pass;
}

} // namespace lemon::editor
