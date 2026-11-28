// Lemon M12 批④ — bench-tilemap-layers（多层 chunk 烘焙 / 稳态提取成本）
// headless（无窗口/GPU）：AtlasRegistry 用空纹理注册 + 程序化 sprite，Scene +
// 全填充 TilemapData（每层 w×h 全画，最坏成本），RenderableManager 无剔除。
// 口径（ADR-027 D12）：
//   fill_frames = 4 chunk/帧预算下烘焙全部层所需帧数（首帧起算，收敛帧不计）
//   fill_ms     = 首次铺满的 CPU 总耗时（SceneExtractor::Extract）
//   steady_*    = 收敛后每帧 SceneExtractor::Extract / RenderableManager::Extract
//   visible_chunks / total = 视口外 chunk 跳过的潜在收益面（视口默认 1280×720，
//                  chunk 像素 = cell×16；只报数量，不做剔除）
// 用法：lemon-bench-tilemap-layers [--w 128] [--h 128] [--layers 3] [--frames 300]
//        [--view-w 1280] [--view-h 720]
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "ECS/Scene.h"
#include "ECS/Tilemap.h"
#include "Renderer/Atlas.h"
#include "Renderer/Renderable.h"
#include "Renderer/SceneExtractor.h"

using namespace lemon;
using namespace lemon::ecs;

namespace {

struct Config {
    uint32_t w = 128;
    uint32_t h = 128;
    uint32_t layers = 3;
    uint32_t frames = 300;
    uint32_t viewW = 1280;
    uint32_t viewH = 720;
};

std::unique_ptr<TilemapData> BuildMap(const Config& cfg, uint32_t spriteId) {
    auto tm = std::make_unique<TilemapData>();
    tm->w = cfg.w;
    tm->h = cfg.h;
    tm->cell = 32;
    tm->chunksX = (cfg.w + kTilemapChunk - 1) / kTilemapChunk;
    tm->chunksY = (cfg.h + kTilemapChunk - 1) / kTilemapChunk;
    const size_t cells = (size_t)cfg.w * cfg.h;
    const size_t chunks = (size_t)tm->chunksX * tm->chunksY;
    for (uint32_t i = 0; i < cfg.layers; ++i) {
        TilemapLayer layer;
        layer.id = i + 1;
        layer.name = "L" + std::to_string(i);
        layer.tilesetGuid = 1;
        layer.order = (int16_t)(-32768 + (int)i * 10);
        layer.collision = i == 0; // 只有首层参与碰撞（测量渲染成本，不测 nav）
        layer.enabled = true;
        layer.tiles.assign(cells, 0); // 全画（最坏成本）
        layer.tileSpriteIds = {spriteId};
        layer.tileSolid = {0};
        layer.tileGroups = {0};
        layer.chunkEpoch.assign(chunks, 1);
        layer.resolved = true;
        tm->layers.push_back(std::move(layer));
    }
    tm->walkable.assign(cells, 1);
    tm->collisionActive = cfg.layers > 0;
    tm->resolveEpoch = 1;
    tm->collisionEpoch = 1;
    return tm;
}

double MsSince(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0)
        .count();
}

} // namespace

int main(int argc, char** argv) {
    Config cfg;
    for (int i = 1; i < argc; ++i) {
        const auto next = [&]() -> const char* { return (i + 1 < argc) ? argv[++i] : ""; };
        if (!std::strcmp(argv[i], "--w")) cfg.w = (uint32_t)std::max(1, std::atoi(next()));
        else if (!std::strcmp(argv[i], "--h"))
            cfg.h = (uint32_t)std::max(1, std::atoi(next()));
        else if (!std::strcmp(argv[i], "--layers"))
            cfg.layers = (uint32_t)std::max(0, std::atoi(next()));
        else if (!std::strcmp(argv[i], "--frames"))
            cfg.frames = (uint32_t)std::max(1, std::atoi(next()));
        else if (!std::strcmp(argv[i], "--view-w"))
            cfg.viewW = (uint32_t)std::max(1, std::atoi(next()));
        else if (!std::strcmp(argv[i], "--view-h"))
            cfg.viewH = (uint32_t)std::max(1, std::atoi(next()));
    }
    cfg.frames = std::max(1u, cfg.frames);
    std::printf("[lemon] bench-tilemap-layers: map=%ux%u layers=%u frames=%u view=%ux%u\n",
                cfg.w, cfg.h, cfg.layers, cfg.frames, cfg.viewW, cfg.viewH);

    // 无窗口图集：空纹理占位 + 16×16 单 sprite（AddSprite 只登记 UV/尺寸）
    renderer::AtlasRegistry atlas;
    atlas.RegisterAtlas(0, rhi::Texture{}, 64, 64);
    const uint32_t spriteId = atlas.AddSprite(0, 0, 0, 16, 16);

    Scene scene("bench-tilemap-layers");
    scene.SetTilemap(BuildMap(cfg, spriteId));
    const TilemapData* tm = scene.Tilemap();

    renderer::RenderableManager rm;
    rm.ClearViewport(); // 全量：无视口剔除（视口外跳过的成本面另报 chunk 比）
    renderer::SceneExtractor ex;

    // ① 首次铺满：4 chunk/帧预算下的收敛帧数与 CPU 总耗时
    uint32_t fillFrames = 0;
    const auto tFill = std::chrono::steady_clock::now();
    for (;;) {
        ex.Extract(scene, atlas, rm);
        if (ex.LastChunkRebuilds() == 0) break;
        ++fillFrames;
        if (fillFrames > 1000000) {
            std::printf("[lemon] bench-tilemap-layers: bake did not converge\n");
            return 1;
        }
    }
    const double fillMs = MsSince(tFill);
    const uint32_t alive = rm.AliveCount();

    // ② 稳态：逐帧提取（场景侧 chunk 扫描）+ RenderableManager 准备/排序
    double extractNs = 0.0, packetsNs = 0.0;
    size_t packets = 0;
    for (uint32_t f = 0; f < cfg.frames; ++f) {
        const auto t0 = std::chrono::steady_clock::now();
        ex.Extract(scene, atlas, rm);
        extractNs += std::chrono::duration<double, std::nano>(
                         std::chrono::steady_clock::now() - t0)
                         .count();
        const auto t1 = std::chrono::steady_clock::now();
        auto pk = rm.Extract(atlas, 1.0f);
        packetsNs += std::chrono::duration<double, std::nano>(
                         std::chrono::steady_clock::now() - t1)
                         .count();
        packets = pk.size();
    }
    const double steadyExtractMs = extractNs / (double)cfg.frames / 1e6;
    const double steadyPacketsMs = packetsNs / (double)cfg.frames / 1e6;

    // ③ 同一负载加视口剔除：可见包数 / 包级耗时（准备段仍扫全部槽位，故不等于
    //    可见比例的省时——这正是「视口外 chunk 跳过」要另做烘焙期的原因）
    rm.SetViewport(Vec2{(float)cfg.w * 0.5f * 32.0f, (float)cfg.h * 0.5f * 32.0f},
                   (float)cfg.viewW * 0.5f, (float)cfg.viewH * 0.5f, 0.0f);
    double viewNs = 0.0;
    size_t visiblePackets = 0;
    for (uint32_t f = 0; f < cfg.frames; ++f) {
        ex.Extract(scene, atlas, rm);
        const auto t0 = std::chrono::steady_clock::now();
        auto pk = rm.Extract(atlas, 1.0f);
        viewNs += std::chrono::duration<double, std::nano>(
                      std::chrono::steady_clock::now() - t0)
                      .count();
        visiblePackets = pk.size();
    }
    const double viewPacketsMs = viewNs / (double)cfg.frames / 1e6;
    rm.ClearViewport();

    // ④ 可见/总 chunk（视口外跳过的潜在收益面；按左上角视口估上界）
    const uint32_t chunkPx = tm->cell * kTilemapChunk;
    const uint32_t visX = std::min(tm->chunksX, (cfg.viewW + chunkPx - 1) / chunkPx + 1);
    const uint32_t visY = std::min(tm->chunksY, (cfg.viewH + chunkPx - 1) / chunkPx + 1);
    const uint32_t totalChunks = tm->chunksX * tm->chunksY * tm->LayerCount();
    const uint32_t visibleChunks = visX * visY * tm->LayerCount();

    std::printf("RESULT tilemap-layers layers=%u map=%ux%u cell=%u chunks=%ux%u "
                "total_chunks=%u fill_frames=%u fill_ms=%.3f alive=%u "
                "steady_extract=%.4fms steady_packets=%.3fms packets=%zu "
                "view_packets=%.3fms visible_packets=%zu visible_chunks=%u/%u\n",
                cfg.layers, cfg.w, cfg.h, tm->cell, tm->chunksX, tm->chunksY,
                totalChunks, fillFrames, fillMs, alive, steadyExtractMs, steadyPacketsMs,
                packets, viewPacketsMs, visiblePackets, visibleChunks, totalChunks);
    return 0;
}
