// Lemon 编辑器 — --smoke-tilemap tilemap 竖切冒烟（M9 批②；ADR-021 D1）
// 夹具 = 程序化播种项目（空目录自足，真项目零污染——smoke-audio 同纪律）：
// project.lemon + 2 个 32×32 程序化 PNG（地绿 (60,140,60) / 墙白 (200,200,200)）
// + ground.tileset（墙 solid）+ Scenes/Map.scene（40×24 cell 32 = 6 chunk，边框 +
// 两块内墙；标记实体 = 墙精灵红色调 colorRGBA 0xFF0000FF 在格 (5,5) 中心 (176,176)，
// team 2 = 非战斗静态）。
// 帧链状态机（N≥180，回归 --frames 240）：
//   f60  Edit 装载态 gameRT 捕获 → f61 取回 baseline（archive → ResolveSpriteRefs
//        → ResolveTilemap 全链之后；chunk 预算 6/4 = 2 帧早已铺满）
//   f70  EnterPlayProgrammatic（play 场景 = 快照 Load 重建 → 重解析）
//   f100 Play gameRT 捕获 → f101 取回：与 baseline **逐位同**（同一提取路径机器证）
//        + 三像素断言（地绿/墙白/标记红——地形 tier 8 垫底 + 实体在上层）
//   f120 StopPlay（editScene ← Load 快照 → 重解析）
//   f140 复原 gameRT 捕获 → f141 取回：与 baseline 逐位同（恢复链重解析证）
//   f150 裁决行
// 质量档钉 Low（fxChain 关 = 最简渲染路径；两捕获同链——无灯无 FX 无脚本静态夹具）。
// 读回口 = Viewport().GameRenderTarget() + DebugRecordTextureCapture（smoke-light 同款）。
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "App/EditorApp.h"
#include "Core/Log.h"
#include "ECS/Tilemap.h"
#include "Interaction/ViewportRenderer.h"
#include "Serialization/TilemapCodec.h"
#include "stb_image_write.h"

namespace lemon::editor {

namespace {
// 帧号（见头注；改帧号同步回归脚本与批文件）
constexpr uint64_t kTfEditCap = 60, kTfEditFetch = 61;
constexpr uint64_t kTfPlay = 70;
constexpr uint64_t kTfPlayCap = 100, kTfPlayFetch = 101;
constexpr uint64_t kTfStop = 120;
constexpr uint64_t kTfBackCap = 140, kTfBackFetch = 141;
constexpr uint64_t kTfVerdict = 150;

// 夹具常量（guid 段 7e59… 避开 4700/4710/4720/4730 smoke 族）
constexpr const char* kProjectGuid = "7e59000000000001";
constexpr const char* kTilesetGuid = "7e59000000000002";
constexpr const char* kGroundGuid = "7e5900000000000a";
constexpr const char* kWallGuid = "7e5900000000000b";
constexpr uint64_t kWallGuidNum = 9104308121706168331ull;
constexpr uint64_t kMarkerGuid = 7916483720000000010ull;
constexpr uint32_t kMapW = 40, kMapH = 24, kMapCell = 32;
// 断言采样点（世界坐标 = 格中心；地/墙/标记各一——三色互异）。RT 像素换算走
// Viewport().WorldToScreen（HiDPI 密度下 RT ≠ 世界坐标，smoke-light 同款）
constexpr float kGroundX = 80.0f, kGroundY = 80.0f;    // 格 (2,2) 地
constexpr float kWallX = 336.0f, kWallY = 16.0f;       // 格 (10,0) 边框墙
constexpr float kMarkerX = 176.0f, kMarkerY = 176.0f;  // 格 (5,5) 标记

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
} // namespace

bool EditorApp::SeedSmokeTilemapProject() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path root(launchCopy_.projectDir);
    if (root.empty() || fs::exists(root / "project.lemon", ec)) return true;
    fs::create_directories(root / "Assets", ec);
    fs::create_directories(root / "Scenes", ec);
    {
        std::ofstream f(root / "project.lemon", std::ios::trunc);
        if (!f) {
            LEMON_ERROR("smoke-tilemap：夹具播种失败（project.lemon 不可写——磁盘满/"
                        "权限）：%s",
                        root.string().c_str());
            return false;
        }
        f << "{\"schemaVersion\":1,\"name\":\"smoke-tilemap\","
             "\"engineVersion\":\"0.6.0-m9\",\"guid\":\""
          << kProjectGuid << "\",\"entryScene\":\"Scenes/Map.scene\"}\n";
    }
    auto writePng = [&](const char* name, uint8_t r, uint8_t g, uint8_t b,
                        const char* guid) -> bool {
        std::vector<uint8_t> px((size_t)32 * 32 * 4);
        for (size_t i = 0; i < px.size(); i += 4) {
            px[i] = r;
            px[i + 1] = g;
            px[i + 2] = b;
            px[i + 3] = 255;
        }
        const fs::path png = root / "Assets" / name;
        if (!stbi_write_png(png.string().c_str(), 32, 32, 4, px.data(), 32 * 4)) {
            LEMON_ERROR("smoke-tilemap：夹具播种失败（PNG 写入）：%s",
                        png.string().c_str());
            return false;
        }
        std::ofstream m(png.string() + ".meta", std::ios::trunc);
        m << "{\"guid\":\"" << guid << "\",\"type\":\"sprite\",\"hash\":0,\"importedAt\":0}";
        return (bool)m;
    };
    if (!writePng("ground.png", 60, 140, 60, kGroundGuid)) return false;
    if (!writePng("wall.png", 200, 200, 200, kWallGuid)) return false;
    {
        std::ofstream f(root / "Assets" / "ground.tileset", std::ios::trunc);
        f << "{\"schemaVersion\":1,\"name\":\"ground\",\"cell\":[32,32],\"tiles\":["
             "{\"sprite\":\""
          << kGroundGuid
          << "\",\"solid\":false,\"group\":0},"
             "{\"sprite\":\""
          << kWallGuid << "\",\"solid\":true,\"group\":0}]}";
    }
    {
        std::ofstream f(root / "Assets" / "ground.tileset.meta", std::ios::trunc);
        f << "{\"guid\":\"" << kTilesetGuid
          << "\",\"type\":\"tileset\",\"hash\":0,\"importedAt\":0}";
    }
    // 地图：边框 + 两块内墙（确定性图样；RLE 走引擎 codec 单源）
    std::vector<uint32_t> tiles((size_t)kMapW * kMapH, 0);
    auto set = [&](uint32_t x, uint32_t y, uint32_t v) { tiles[(size_t)y * kMapW + x] = v; };
    for (uint32_t x = 0; x < kMapW; ++x) {
        set(x, 0, 1);
        set(x, kMapH - 1, 1);
    }
    for (uint32_t y = 0; y < kMapH; ++y) {
        set(0, y, 1);
        set(kMapW - 1, y, 1);
    }
    for (uint32_t y = 6; y <= 8; ++y)
        for (uint32_t x = 8; x <= 12; ++x) set(x, y, 1);
    for (uint32_t y = 14; y <= 17; ++y)
        for (uint32_t x = 20; x <= 24; ++x) set(x, y, 1);
    const std::string rle = ecs::TilemapCodec::Encode(tiles);
    {
        std::ofstream f(root / "Scenes" / "Map.scene", std::ios::trunc);
        if (!f) {
            LEMON_ERROR("smoke-tilemap：夹具播种失败（Map.scene 不可写）");
            return false;
        }
        f << "{\"schemaVersion\":2,\"name\":\"Map\",\"entities\":["
             "{\"components\":{"
             "\"Meta\":{\"guid\":"
          << kMarkerGuid
          << ",\"layer\":0,\"prefabId\":0,\"tag\":\"Marker\",\"team\":2},"
             "\"Transform2D\":{\"pos\":[176.0,176.0],\"rot\":0.0,\"scale\":[1.0,1.0]},"
             "\"SpriteRenderer\":{\"colorRGBA\":4278190335,\"flags\":4,\"sortOrder\":0,"
             "\"sortingLayer\":0,\"spriteGuid\":"
          << kWallGuidNum
          << ",\"spriteId\":0}}}],"
             "\"tilemap\":{\"w\":"
          << kMapW << ",\"h\":" << kMapH << ",\"cell\":" << kMapCell << ",\"tileset\":\""
          << kTilesetGuid << "\",\"tiles\":\"" << rle << "\"}}";
    }
    LEMON_LOG("smoke-tilemap：夹具项目已播种 → %s", root.string().c_str());
    return true;
}

void EditorApp::SmokeTilemapSeed() {
    if (!Launch().smokeTilemap) return;
    // 质量档钉 Low（fxChain 关 = 最简渲染路径；两捕获同链——D-②j）
    Viewport().Quality().SetTier(renderer::QualityTier::Low);
    // 夹具场景真装载（archive → ResolveSpriteRefs → ResolveTilemap 全链）
    const std::string path = launchCopy_.projectDir + "/Scenes/Map.scene";
    if (!ctx_.OpenScene(path)) {
        LEMON_ERROR("smoke-tilemap：夹具场景打开失败：%s", path.c_str());
        tilemap_.seedOk = false;
        return;
    }
    const ecs::TilemapData* tm = ctx_.ActiveScene().Tilemap();
    const ecs::TilemapLayer* layer = tm ? tm->FirstLayer() : nullptr;
    tilemap_.seedOk = tm != nullptr && layer != nullptr && layer->resolved;
    LEMON_LOG("smoke-tilemap：夹具装载 resolved=%d（%ux%u cell %u, chunks %ux%u）",
              tilemap_.seedOk ? 1 : 0, tm ? tm->w : 0, tm ? tm->h : 0, tm ? tm->cell : 0,
              tm ? tm->chunksX : 0, tm ? tm->chunksY : 0);
}

void EditorApp::SmokeTilemapFrame(uint64_t frame) {
    if (!Launch().smokeTilemap) return;
    if (frame == kTfEditCap) {
        tilemap_.capReq = 1;
        tilemap_.capFrame = frame;
    } else if (frame == kTfPlay) {
        if (!EnterPlayProgrammatic()) {
            LEMON_ERROR("smoke-tilemap：进入 Play 失败");
            tilemap_.seedOk = false;
        }
    } else if (frame == kTfPlayCap) {
        tilemap_.capReq = 1;
        tilemap_.capFrame = frame;
    } else if (frame == kTfStop) {
        if (ctx_.Playing() && !StopPlay())
            LEMON_ERROR("smoke-tilemap：Stop 失败（editScene 复原未完成）");
    } else if (frame == kTfBackCap) {
        tilemap_.capReq = 1;
        tilemap_.capFrame = frame;
    } else if (frame == kTfVerdict) {
        LEMON_LOG("smoke-tilemap: seed=%d edit=%d playSame=%d ground=%d wall=%d marker=%d "
                  "backSame=%d",
                  tilemap_.seedOk ? 1 : 0, tilemap_.editOk ? 1 : 0,
                  tilemap_.playSameOk ? 1 : 0, tilemap_.groundOk ? 1 : 0,
                  tilemap_.wallOk ? 1 : 0, tilemap_.markerOk ? 1 : 0,
                  tilemap_.backSameOk ? 1 : 0);
    }
}

void EditorApp::SmokeTilemapCapture(rhi::CommandList& cl, uint64_t frame) {
    // 仅捕获请求所属帧录制（fetch 帧重录 = 取回像素晚一帧——smoke-light 同款）
    if (!Launch().smokeTilemap || tilemap_.capReq == 0 || frame != tilemap_.capFrame) return;
    const rhi::Texture tex = Viewport().GameRenderTarget();
    if (tex.IsValid()) cl.DebugRecordTextureCapture(tex);
}

void EditorApp::SmokeTilemapSample(uint64_t frame) {
    if (!Launch().smokeTilemap) return;
    auto fetch = [&](std::vector<uint8_t>& px, uint32_t& w, uint32_t& h) {
        px.clear();
        return device_->DebugFetchTextureCapture(px, w, h) && !px.empty();
    };
    if (frame == kTfEditFetch && tilemap_.capReq == 1) {
        tilemap_.editOk = fetch(tilemap_.editPx, tilemap_.editW, tilemap_.editH);
        tilemap_.capReq = 0;
        LEMON_LOG("smoke-tilemap: Edit 基线帧 %s (%ux%u)",
                  tilemap_.editOk ? "OK" : "FAIL", tilemap_.editW, tilemap_.editH);
    } else if (frame == kTfPlayFetch && tilemap_.capReq == 1) {
        std::vector<uint8_t> px;
        uint32_t w = 0, h = 0;
        const bool ok = fetch(px, w, h);
        tilemap_.capReq = 0;
        tilemap_.playSameOk = ok && tilemap_.editOk && w == tilemap_.editW &&
                              h == tilemap_.editH && px.size() == tilemap_.editPx.size() &&
                              std::memcmp(px.data(), tilemap_.editPx.data(), px.size()) == 0;
        // 三像素断言（Edit 基线帧；两态逐位同 ⇒ 同时代表 Play 态观感）。世界→RT
        // 像素换算走 WorldToScreen（HiDPI 密度下 RT 尺寸 ≠ 世界坐标）
        if (tilemap_.editOk && tilemap_.editW > 8 && tilemap_.editH > 8) {
            const uint32_t w = tilemap_.editW, h = tilemap_.editH;
            auto probe = [&](float wx, float wy, int r, int g, int b) {
                const Vec2 scr = Viewport().WorldToScreen(Viewport().GameCam(), Vec2{wx, wy},
                                                          w, h);
                const uint32_t px = (uint32_t)std::clamp((int)scr.x, 0, (int)w - 1);
                const uint32_t py = (uint32_t)std::clamp((int)scr.y, 0, (int)h - 1);
                return Near(tilemap_.editPx, w, px, py, r, g, b);
            };
            tilemap_.groundOk = probe(kGroundX, kGroundY, 60, 140, 60);
            tilemap_.wallOk = probe(kWallX, kWallY, 200, 200, 200);
            tilemap_.markerOk = probe(kMarkerX, kMarkerY, 200, 0, 0);
        }
        LEMON_LOG("smoke-tilemap: Play 帧 %s（vs Edit 基线 %s）", ok ? "OK" : "FAIL",
                  tilemap_.playSameOk ? "逐位同" : "有差");
    } else if (frame == kTfBackFetch && tilemap_.capReq == 1) {
        std::vector<uint8_t> px;
        uint32_t w = 0, h = 0;
        const bool ok = fetch(px, w, h);
        tilemap_.capReq = 0;
        tilemap_.backSameOk = ok && tilemap_.editOk && w == tilemap_.editW &&
                              h == tilemap_.editH && px.size() == tilemap_.editPx.size() &&
                              std::memcmp(px.data(), tilemap_.editPx.data(), px.size()) == 0;
        LEMON_LOG("smoke-tilemap: 复原帧 %s（vs Edit 基线 %s）", ok ? "OK" : "FAIL",
                  tilemap_.backSameOk ? "逐位同" : "有差");
    }
}

bool EditorApp::SmokeTilemapVerdict() {
    const bool pass = tilemap_.seedOk && tilemap_.editOk && tilemap_.playSameOk &&
                      tilemap_.groundOk && tilemap_.wallOk && tilemap_.markerOk &&
                      tilemap_.backSameOk;
    std::printf("smoke-tilemap: 夹具装载%s / Edit-vs-Play %s / 地%s 墙%s 标记%s / "
                "ExitPlay 复原%s => %s\n",
                tilemap_.seedOk ? "OK" : "FAIL",
                tilemap_.playSameOk ? "逐位同" : "FAIL",
                tilemap_.groundOk ? "OK" : "FAIL", tilemap_.wallOk ? "OK" : "FAIL",
                tilemap_.markerOk ? "OK" : "FAIL",
                tilemap_.backSameOk ? "逐位同" : "FAIL", pass ? "PASS" : "FAIL");
    return pass;
}

} // namespace lemon::editor
