// Lemon 编辑器 — --smoke-tilemap tilemap 竖切冒烟（M9 批②；ADR-021 D1）
// 夹具 = 程序化播种项目（空目录自足，真项目零污染——smoke-audio 同纪律）：
// project.lemon + 4 个 32×32 程序化 PNG（地绿 60,140,60 / 墙白 200,200,200 /
// 装饰蓝 70,110,200 / 顶层橙 230,140,40）+ 地形图集 terrain.png 128×128
//（4×4 格 × 32px，16 格各一纯色：r=40+14c / g=80+10c / b=220−12c）+
// ground.tileset（墙/装饰/顶层 solid）+ terrain.tileset（图集瓦片集：16 瓦连号 +
// 地形定义 id1 level0 tiles[code] = code）+ Scenes/Map.scene（schema v3；40×24
// cell 32 = 6 chunk，四层——ADR-027 D5/D12 + M14 批②a ADR-029 D1/D2/D6）：
//   Ground   id1 order −32768 collision=true  全图绿地 + 边框/两块内墙（白）
//   Decor    id2 order −100  collision=false  (3,3)/(4,4) 蓝瓦（solid=true 但非碰撞层）
//   Top      id3 order 10    collision=true   (4,4) 橙瓦（第三层，压过 Decor）
//   Terrain  id4 order 20    kind=terrain     地形格 x∈[8,11] ∧ y∈[3,6] = 1（显示瓦
//                                             由 Resolve 派生；显示 41×25 → 3×2 chunk）
// 格 (2,2) 绿 / (3,3) 蓝 / (4,4) 橙（三层叠放像素链）/ (10,0) 白墙 / (5,5) 标记红。
// M14 批②b（ADR-029 D11）：tilemap 级 "blocked" 手绘位仅 (20,18) 一格——编辑态
// 合并可走性见 blockedHandWalk；Play 态流场首建后 nav.walkable 同格为 0。
// 地形探针（世界坐标 = 显示格中心 = 地形格点；P2 为半格偏移判别点——旧格心口径下
// 该点属未设格）：P1 (320,160) 显示 (10,5) 码 15 / P2 (248,88) 显示 (8,3) 码 8 /
// P3 (224,64) 显示 (7,2) 空码 → 地面色 / P4 (384,160) 显示 (12,5) 码 5。
// 另播 NavGoal（1,10）+ FlowFollower（30,10）——Play 态真实 NavigationSystem：
//   f71 首建流场（nav.rebuilds=1，合并 walkable 入流：Decor 格可走 / Top 格阻挡）
//   f78 Play gameRT 捕获（三层 chunk 已铺满 + 运行时变更前；与 Edit 基线逐位同）
//   f82 改 Decor 格 → RecomputeWalkableAt=false（碰撞面不变）
//   f100 跨过 ≥15 tick 摊销窗后 nav.rebuilds 仍为 1（改非碰撞层不重建流场）
//   f102 改 Top 格 → RecomputeWalkableAt=true（collisionEpoch bump）
//   f120 下一窗重建完成：nav.rebuilds=2 且 nav.walkable 该格转 0
//   f128 Stop；f145 复原 gameRT 捕获 → f146 取回与 baseline 逐位同；f150 裁决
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
#include "Components/BehaviorComponents.h"
#include "Components/CoreComponents.h"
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
constexpr uint64_t kTfPlayCap = 78, kTfPlayFetch = 79;
constexpr uint64_t kTfDecorEdit = 82, kTfDecorCheck = 100;
constexpr uint64_t kTfTopEdit = 102, kTfTopCheck = 120;
constexpr uint64_t kTfStop = 128;
constexpr uint64_t kTfBackCap = 145, kTfBackFetch = 146;
constexpr uint64_t kTfVerdict = 150;

// 夹具常量（guid 段 7e59… 避开 4700/4710/4720/4730 smoke 族）
constexpr const char* kProjectGuid = "7e59000000000001";
constexpr const char* kTilesetGuid = "7e59000000000002";
constexpr const char* kGroundGuid = "7e5900000000000a";
constexpr const char* kWallGuid = "7e5900000000000b";
constexpr const char* kDecorGuid = "7e5900000000000c";
constexpr const char* kTopGuid = "7e5900000000000d";
// M14 批②a：地形图集 / 地形层 / 探针（世界坐标 = 显示格中心 = 地形格点）
constexpr const char* kTerrainGuid = "7e5900000000000e";
constexpr const char* kTerrainTilesetGuid = "7e59000000000003";
constexpr uint32_t kTerrainX0 = 8, kTerrainX1 = 11, kTerrainY0 = 3, kTerrainY1 = 6;
constexpr float kTerrainP1X = 320.0f, kTerrainP1Y = 160.0f; // 显示 (10,5) 码 15
constexpr float kTerrainP2X = 248.0f, kTerrainP2Y = 88.0f;   // 显示 (8,3) 码 8
constexpr float kTerrainP3X = 224.0f, kTerrainP3Y = 64.0f;   // 显示 (7,2) 空码 → 地面
constexpr float kTerrainP4X = 384.0f, kTerrainP4Y = 160.0f;  // 显示 (12,5) 码 5
constexpr uint64_t kWallGuidNum = 9104308121706168331ull;
constexpr uint64_t kMarkerGuid = 7916483720000000010ull;
constexpr uint64_t kGoalGuid = 7916483720000000011ull;
constexpr uint64_t kFollowerGuid = 7916483720000000012ull;
constexpr uint32_t kMapW = 40, kMapH = 24, kMapCell = 32;
constexpr uint32_t kTileGround = 0, kTileWall = 1, kTileDecor = 2, kTileTop = 3;
// 断言采样点（世界坐标 = 格中心；三层叠放链 + 墙 + 标记——五色互异）。RT 像素换算
// 走 Viewport().WorldToScreen（HiDPI 密度下 RT ≠ 世界坐标，smoke-light 同款）
constexpr uint32_t kDecorCellX = 3, kDecorCellY = 3;
constexpr uint32_t kTopCellX = 4, kTopCellY = 4;
constexpr float kGroundX = 80.0f, kGroundY = 80.0f;   // 格 (2,2) 地绿
constexpr float kDecorX = 112.0f, kDecorY = 112.0f;   // 格 (3,3) 地 + 装饰蓝
constexpr float kTopX = 144.0f, kTopY = 144.0f;       // 格 (4,4) 地 + 装饰 + 顶层橙
constexpr float kWallX = 336.0f, kWallY = 16.0f;      // 格 (10,0) 边框墙白
constexpr float kMarkerX = 176.0f, kMarkerY = 176.0f; // 格 (5,5) 标记红
// 运行时变更格 (7,4)：先写 Decor（非碰撞），再写 Top（碰撞）
constexpr uint32_t kMutCellX = 7, kMutCellY = 4;
// M14 批②b：手绘阻挡格 (20,18)（不在五探针与 NavGoal/Follower 路径关键格上）
constexpr uint32_t kBlockedCellX = 20, kBlockedCellY = 18;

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

float CellW(uint32_t x) { return ((float)x + 0.5f) * (float)kMapCell; }
float CellH(uint32_t y) { return ((float)y + 0.5f) * (float)kMapCell; }

// 地形图集纯色（码 c → 可区分色；与 terrain.png 播种同源，探针按码取色）
int TerrainR(uint32_t c) { return 40 + 14 * (int)c; }
int TerrainG(uint32_t c) { return 80 + 10 * (int)c; }
int TerrainB(uint32_t c) { return 220 - 12 * (int)c; }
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
    if (!writePng("decor.png", 70, 110, 200, kDecorGuid)) return false;
    if (!writePng("top.png", 230, 140, 40, kTopGuid)) return false;
    // M14 批②a：地形图集 128×128（4×4 格 × 32px，16 格各一纯色；.meta 带
    // importer.slice = grid 形状照抄 Samples/Assets/sheet-grass/*.png.meta）
    auto writeSheetPng = [&](const char* name, const char* guid) -> bool {
        constexpr uint32_t kSize = 128, kCell = 32;
        std::vector<uint8_t> px((size_t)kSize * kSize * 4);
        for (uint32_t c = 0; c < 16; ++c) {
            const uint32_t q = c % 4, r = c / 4;
            for (uint32_t y = 0; y < kCell; ++y)
                for (uint32_t x = 0; x < kCell; ++x) {
                    const size_t o =
                        (((size_t)r * kCell + y) * kSize + (size_t)q * kCell + x) * 4;
                    px[o] = (uint8_t)TerrainR(c);
                    px[o + 1] = (uint8_t)TerrainG(c);
                    px[o + 2] = (uint8_t)TerrainB(c);
                    px[o + 3] = 255;
                }
        }
        const fs::path png = root / "Assets" / name;
        if (!stbi_write_png(png.string().c_str(), (int)kSize, (int)kSize, 4, px.data(),
                            (int)kSize * 4)) {
            LEMON_ERROR("smoke-tilemap：夹具播种失败（地形图集 PNG 写入）：%s",
                        png.string().c_str());
            return false;
        }
        std::ofstream m(png.string() + ".meta", std::ios::trunc);
        m << "{\"guid\":\"" << guid << "\",\"type\":\"sprite\",\"hash\":0,\"importedAt\":0,"
             "\"importer\":{\"slice\":\"grid\",\"cell\":[32,32],\"frames\":[4,4]}}";
        return (bool)m;
    };
    if (!writeSheetPng("terrain.png", kTerrainGuid)) return false;
    {
        // 图集瓦片集：16 瓦全指图集自身 GUID（瓦 i ≡ 图集第 i 格），地形定义
        // id 1 / level 0 / tiles[code] = code（瓦下标 = 四角码）
        std::ofstream f(root / "Assets" / "terrain.tileset", std::ios::trunc);
        f << "{\"schemaVersion\":1,\"name\":\"terrain\",\"cell\":[32,32],"
             "\"sheet\":{\"sprite\":\""
          << kTerrainGuid << "\"},\"tiles\":[";
        for (int i = 0; i < 16; ++i) {
            if (i) f << ",";
            f << "{\"sprite\":\"" << kTerrainGuid << "\",\"solid\":false,\"group\":0}";
        }
        f << "],\"terrains\":[{\"id\":1,\"name\":\"grass\",\"level\":0,"
             "\"blocking\":false,\"tiles\":[0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15]}]}";
    }
    {
        std::ofstream f(root / "Assets" / "terrain.tileset.meta", std::ios::trunc);
        f << "{\"guid\":\"" << kTerrainTilesetGuid
          << "\",\"type\":\"tileset\",\"hash\":0,\"importedAt\":0}";
    }
    {
        std::ofstream f(root / "Assets" / "ground.tileset", std::ios::trunc);
        f << "{\"schemaVersion\":1,\"name\":\"ground\",\"cell\":[32,32],\"tiles\":["
             "{\"sprite\":\""
          << kGroundGuid
          << "\",\"solid\":false,\"group\":0},"
             "{\"sprite\":\""
          << kWallGuid
          << "\",\"solid\":true,\"group\":0},"
             "{\"sprite\":\""
          << kDecorGuid
          << "\",\"solid\":true,\"group\":0},"
             "{\"sprite\":\""
          << kTopGuid << "\",\"solid\":true,\"group\":0}]}";
    }
    {
        std::ofstream f(root / "Assets" / "ground.tileset.meta", std::ios::trunc);
        f << "{\"guid\":\"" << kTilesetGuid
          << "\",\"type\":\"tileset\",\"hash\":0,\"importedAt\":0}";
    }
    // Ground：边框 + 两块内墙；Decor/Top：kNoTile 铺底，只在指定格落瓦
    std::vector<uint32_t> ground((size_t)kMapW * kMapH, kTileGround);
    auto set = [&](std::vector<uint32_t>& tiles, uint32_t x, uint32_t y, uint32_t v) {
        tiles[(size_t)y * kMapW + x] = v;
    };
    for (uint32_t x = 0; x < kMapW; ++x) {
        set(ground, x, 0, kTileWall);
        set(ground, x, kMapH - 1, kTileWall);
    }
    for (uint32_t y = 0; y < kMapH; ++y) {
        set(ground, 0, y, kTileWall);
        set(ground, kMapW - 1, y, kTileWall);
    }
    for (uint32_t y = 6; y <= 8; ++y)
        for (uint32_t x = 8; x <= 12; ++x) set(ground, x, y, kTileWall);
    for (uint32_t y = 14; y <= 17; ++y)
        for (uint32_t x = 20; x <= 24; ++x) set(ground, x, y, kTileWall);

    std::vector<uint32_t> decor((size_t)kMapW * kMapH, ecs::kNoTile);
    set(decor, 3, 3, kTileDecor);
    set(decor, 4, 4, kTileDecor);
    std::vector<uint32_t> top((size_t)kMapW * kMapH, ecs::kNoTile);
    set(top, 4, 4, kTileTop);
    // M14 批②a：地形层真值（x∈[8,11] ∧ y∈[3,6] = 1，其余 0 = 未设置）
    std::vector<uint32_t> terrains((size_t)kMapW * kMapH, 0);
    for (uint32_t y = kTerrainY0; y <= kTerrainY1; ++y)
        for (uint32_t x = kTerrainX0; x <= kTerrainX1; ++x) set(terrains, x, y, 1);
    // M14 批②b：手绘阻挡位仅 (20,18) 一格（u32 RLE 0/1 窄化，maxVal=1）
    std::vector<uint32_t> blocked((size_t)kMapW * kMapH, 0);
    blocked[(size_t)kBlockedCellY * kMapW + kBlockedCellX] = 1;

    const std::string rleGround = ecs::TilemapCodec::Encode(ground);
    const std::string rleDecor = ecs::TilemapCodec::Encode(decor);
    const std::string rleTop = ecs::TilemapCodec::Encode(top);
    const std::string rleTerrains = ecs::TilemapCodec::Encode(terrains);
    const std::string rleBlocked = ecs::TilemapCodec::Encode(blocked);
    {
        std::ofstream f(root / "Scenes" / "Map.scene", std::ios::trunc);
        if (!f) {
            LEMON_ERROR("smoke-tilemap：夹具播种失败（Map.scene 不可写）");
            return false;
        }
        f << "{\"schemaVersion\":3,\"name\":\"Map\",\"entities\":["
             "{\"components\":{"
             "\"Meta\":{\"guid\":"
          << kMarkerGuid
          << ",\"layer\":0,\"prefabId\":0,\"tag\":\"Marker\",\"team\":2},"
             "\"Transform2D\":{\"pos\":[176.0,176.0],\"rot\":0.0,\"scale\":[1.0,1.0]},"
             "\"SpriteRenderer\":{\"colorRGBA\":4278190335,\"flags\":4,\"sortOrder\":0,"
             "\"sortingLayer\":0,\"spriteGuid\":"
          << kWallGuidNum
          << ",\"spriteId\":0}}},"
             "{\"components\":{"
             "\"Meta\":{\"guid\":"
          << kGoalGuid
          << ",\"layer\":0,\"prefabId\":0,\"tag\":\"NavGoal\",\"team\":2},"
             "\"Transform2D\":{\"pos\":["
          << CellW(1) << "," << CellH(10)
          << "],\"rot\":0.0,\"scale\":[1.0,1.0]},\"NavGoal\":{}}},"
             "{\"components\":{"
             "\"Meta\":{\"guid\":"
          << kFollowerGuid
          << ",\"layer\":0,\"prefabId\":0,\"tag\":\"Follower\",\"team\":2},"
             "\"Transform2D\":{\"pos\":["
          << CellW(30) << "," << CellH(10)
          << "],\"rot\":0.0,\"scale\":[1.0,1.0]},"
             "\"Velocity\":{\"v\":[0.0,0.0]},\"FlowFollower\":{\"speed\":60.0}}}],"
             "\"tilemap\":{\"w\":"
          << kMapW << ",\"h\":" << kMapH << ",\"cell\":" << kMapCell << ",\"layers\":["
          << "{\"id\":1,\"name\":\"Ground\",\"tileset\":\"" << kTilesetGuid
          << "\",\"order\":-32768,\"collision\":true,\"enabled\":true,\"tiles\":\""
          << rleGround << "\"},"
          << "{\"id\":2,\"name\":\"Decor\",\"tileset\":\"" << kTilesetGuid
          << "\",\"order\":-100,\"collision\":false,\"enabled\":true,\"tiles\":\""
          << rleDecor << "\"},"
          << "{\"id\":3,\"name\":\"Top\",\"tileset\":\"" << kTilesetGuid
          << "\",\"order\":10,\"collision\":true,\"enabled\":true,\"tiles\":\"" << rleTop
          << "\"},"
          << "{\"id\":4,\"name\":\"Terrain\",\"kind\":\"terrain\",\"tileset\":\""
          << kTerrainTilesetGuid
          << "\",\"order\":20,\"collision\":false,\"enabled\":true,\"terrains\":\""
          << rleTerrains
          << "\"}],\"blocked\":\"" << rleBlocked << "\"}}";
    }
    LEMON_LOG("smoke-tilemap：夹具项目已播种（v3 四层 + 地形图集）→ %s",
              root.string().c_str());
    return true;
}

void EditorApp::SmokeTilemapSeed() {
    if (!Launch().smokeTilemap) return;
    // 质量档钉 Low（fxChain 关 = 最简渲染路径；两捕获同链——D-②j）
    Viewport().Quality().SetTier(renderer::QualityTier::Low);
    // 夹具场景真装载（archive v3 → ResolveSpriteRefs → ResolveTilemap 全链）
    const std::string path = launchCopy_.projectDir + "/Scenes/Map.scene";
    if (!ctx_.OpenScene(path)) {
        LEMON_ERROR("smoke-tilemap：夹具场景打开失败：%s", path.c_str());
        tilemap_.seedOk = false;
        return;
    }
    const ecs::TilemapData* tm = ctx_.ActiveScene().Tilemap();
    bool layersOk = tm && tm->LayerCount() == 4;
    if (layersOk)
        for (const ecs::TilemapLayer& l : tm->layers) layersOk = layersOk && l.resolved;
    // 合并可走性（D5）：Decor 瓦 solid 但非碰撞 → 可走；Top 瓦 solid ∧ 碰撞 → 阻挡；
    // 边框墙阻挡 / 空地可走；collisionActive = 至少一个参与碰撞层
    const bool mergeOk =
        tm && tm->collisionActive && tm->WalkableWorld(kDecorX, kDecorY) &&
        !tm->WalkableWorld(kTopX, kTopY) && !tm->WalkableWorld(kWallX, kWallY) &&
        tm->WalkableWorld(kGroundX, kGroundY);
    // M14 批②a：地形派生四期望（显示 41×25；索引 vy·41+vx）+ 平面数（预算收敛在
    // 采集帧并检——见 terrainDerived 的 f78 收口）
    bool terrainOk = false;
    if (tm) {
        const ecs::TilemapLayer* terrain = tm->FirstTerrainLayer();
        if (terrain && terrain->resolved && terrain->displayLevels.size() == 1 &&
            terrain->displayLevels[0].displayTiles.size() ==
                (size_t)(kMapW + 1) * (kMapH + 1)) {
            const std::vector<uint32_t>& dt = terrain->displayLevels[0].displayTiles;
            auto tile = [&](uint32_t vx, uint32_t vy) -> uint32_t {
                return dt[(size_t)vy * (kMapW + 1) + vx];
            };
            terrainOk = tile(10, 5) == 15 && tile(8, 3) == 8 &&
                        tile(7, 2) == ecs::kNoTile && tile(12, 5) == 5 &&
                        tm->TerrainPlaneCount() == 1;
        }
    }
    tilemap_.terrainDerived = terrainOk;
    // M14 批②b：编辑态手绘阻挡位（存档解出）∧ 合并 walkable 该格为 0 ∧ 碰撞面在场
    const size_t blockedIdx = (size_t)kBlockedCellY * kMapW + kBlockedCellX;
    tilemap_.blockedHandWalk =
        tm && tm->blocked.size() == (size_t)kMapW * kMapH &&
        (tm->blocked[blockedIdx] & ecs::kBlockHand) &&
        !tm->WalkableAt((int32_t)kBlockedCellX, (int32_t)kBlockedCellY) &&
        tm->collisionActive;
    tilemap_.seedOk = tm != nullptr && layersOk && mergeOk && tm->FirstLayer()->resolved;
    LEMON_LOG("smoke-tilemap：夹具装载 seed=%d（%ux%u cell %u, layers %u, chunks %ux%u, "
              "merged=%d, terrain=%d, blockedHand=%d）",
              tilemap_.seedOk ? 1 : 0, tm ? tm->w : 0, tm ? tm->h : 0, tm ? tm->cell : 0,
              tm ? tm->LayerCount() : 0, tm ? tm->chunksX : 0, tm ? tm->chunksY : 0,
              mergeOk ? 1 : 0, terrainOk ? 1 : 0, tilemap_.blockedHandWalk ? 1 : 0);
}

void EditorApp::SmokeTilemapFrame(uint64_t frame) {
    if (!Launch().smokeTilemap) return;
    if (frame == kTfEditCap) {
        // M14 批②a：地形子层 +6 chunk → 全图 24 chunk / 4 每帧 = 6 帧；采集前必须
        // 收敛（不满足 = 后移采集帧，回归 --frames 240 内有余量）
        tilemap_.terrainBudgetEdit = Viewport().LastTilemapChunkRebuilds() == 0;
        tilemap_.capReq = 1;
        tilemap_.capFrame = frame;
    } else if (frame == kTfPlay) {
        if (!EnterPlayProgrammatic()) {
            LEMON_ERROR("smoke-tilemap：进入 Play 失败");
            tilemap_.seedOk = false;
        }
    } else if (frame == kTfPlayCap) {
        // Play 运行时断言（首建流场已在 f71 tick；捕获先于运行时变更——f82/f102）
        ecs::Scene& scene = ctx_.ActiveScene();
        ecs::TilemapData* tm = scene.Tilemap();
        const uint32_t idx = kMutCellY * kMapW + kMutCellX;
        bool followerMoving = false;
        scene.Each([&](ecs::Entity e) {
            if (scene.TryGet<ecs::FlowFollower>(e)) {
                const ecs::Velocity* v = scene.TryGet<ecs::Velocity>(e);
                if (v && (v->v.x != 0.0f || v->v.y != 0.0f)) followerMoving = true;
            }
        });
        tilemap_.layerOk =
            tm && tm->LayerCount() == 4 && tm->collisionActive &&
            tm->WalkableWorld(kDecorX, kDecorY) && !tm->WalkableWorld(kTopX, kTopY) &&
            !tm->WalkableWorld(kWallX, kWallY) && tm->WalkableWorld(kGroundX, kGroundY);
        // M14 批②a：Play 态采集前预算收敛（24 chunk / 4 = 6 帧，f70 → f78 有余量）；
        // terrainDerived = 派生四期望 ∧ resolved ∧ 平面数 ∧ 两态预算收敛
        tilemap_.terrainDerived =
            tilemap_.terrainDerived && tilemap_.terrainBudgetEdit &&
            Viewport().LastTilemapChunkRebuilds() == 0;
        tilemap_.navFlowOk =
            tm && !tm->nav.Empty() && tm->nav.rebuilds >= 1 && followerMoving &&
            tm->nav.walkable.size() == (size_t)kMapW * kMapH &&
            tm->nav.walkable[(size_t)kDecorCellY * kMapW + kDecorCellX] == 1 &&
            tm->nav.walkable[idx] == 1 &&
            tm->nav.walkable[(size_t)kTopCellY * kMapW + kTopCellX] == 0;
        tilemap_.navBaseRebuilds = tm ? tm->nav.rebuilds : 0;
        tilemap_.capReq = 1;
        tilemap_.capFrame = frame;
    } else if (frame == kTfDecorEdit) {
        // 改非碰撞层：合并碰撞面不变（RecomputeWalkableAt=false，epoch 不 bump）
        ecs::TilemapData* tm = ctx_.ActiveScene().Tilemap();
        if (tm && tm->LayerCount() == 4) {
            const uint32_t idx = kMutCellY * kMapW + kMutCellX;
            const uint32_t epoch0 = tm->collisionEpoch;
            tm->layers[1].tiles[idx] = kTileDecor;
            const bool changed = tm->RecomputeWalkableAt((int32_t)kMutCellX,
                                                         (int32_t)kMutCellY);
            tilemap_.decorEpochStable = !changed && tm->collisionEpoch == epoch0 &&
                                        tm->walkable[idx] == 1;
        }
    } else if (frame == kTfDecorCheck) {
        // 首建 tick = f71；本帧 tick 30，已跨过 15 tick 摊销窗——签名未变则零重建
        ecs::TilemapData* tm = ctx_.ActiveScene().Tilemap();
        tilemap_.decorNoRebuildOk =
            tilemap_.decorEpochStable && tm && tm->nav.rebuilds == tilemap_.navBaseRebuilds;
        // M14 批②b：Play 态手绘阻挡位存活 + 首建流场快照同格为 0（f71 首建之后取）
        const size_t blockedIdx = (size_t)kBlockedCellY * kMapW + kBlockedCellX;
        tilemap_.blockedPlayMerge =
            tm && tm->blocked.size() == (size_t)kMapW * kMapH &&
            (tm->blocked[blockedIdx] & ecs::kBlockHand) &&
            !tm->WalkableAt((int32_t)kBlockedCellX, (int32_t)kBlockedCellY) &&
            tm->nav.walkable.size() > blockedIdx && tm->nav.walkable[blockedIdx] == 0 &&
            tm->nav.rebuilds >= 1;
    } else if (frame == kTfTopEdit) {
        // 改碰撞层：真变 → epoch bump，下一窗重建
        ecs::TilemapData* tm = ctx_.ActiveScene().Tilemap();
        if (tm && tm->LayerCount() == 4) {
            const uint32_t idx = kMutCellY * kMapW + kMutCellX;
            tm->layers[2].tiles[idx] = kTileTop;
            const bool changed = tm->RecomputeWalkableAt((int32_t)kMutCellX,
                                                         (int32_t)kMutCellY);
            tilemap_.collisionEpochBumped = changed && tm->walkable[idx] == 0;
        }
    } else if (frame == kTfTopCheck) {
        // epoch 变更后下一窗已重建：rebuilds +1 且流场 walkable 快照同步转 0
        ecs::TilemapData* tm = ctx_.ActiveScene().Tilemap();
        const uint32_t idx = kMutCellY * kMapW + kMutCellX;
        tilemap_.collisionRebuildOk =
            tilemap_.collisionEpochBumped && tm &&
            tm->nav.rebuilds == tilemap_.navBaseRebuilds + 1 &&
            tm->nav.walkable.size() > idx && tm->nav.walkable[idx] == 0;
    } else if (frame == kTfStop) {
        if (ctx_.Playing() && !StopPlay())
            LEMON_ERROR("smoke-tilemap：Stop 失败（editScene 复原未完成）");
    } else if (frame == kTfBackCap) {
        tilemap_.capReq = 1;
        tilemap_.capFrame = frame;
    } else if (frame == kTfVerdict) {
        LEMON_LOG("smoke-tilemap: seed=%d edit=%d playSame=%d ground=%d decor=%d top=%d "
                  "wall=%d marker=%d layer=%d navFlow=%d decorNoRebuild=%d "
                  "collisionRebuild=%d backSame=%d terrainDerived=%d terrainPixels=%d "
                  "blockedHand=%d blockedPlay=%d",
                  tilemap_.seedOk ? 1 : 0, tilemap_.editOk ? 1 : 0,
                  tilemap_.playSameOk ? 1 : 0, tilemap_.groundOk ? 1 : 0,
                  tilemap_.decorOk ? 1 : 0, tilemap_.topOk ? 1 : 0,
                  tilemap_.wallOk ? 1 : 0, tilemap_.markerOk ? 1 : 0,
                  tilemap_.layerOk ? 1 : 0, tilemap_.navFlowOk ? 1 : 0,
                  tilemap_.decorNoRebuildOk ? 1 : 0,
                  tilemap_.collisionRebuildOk ? 1 : 0, tilemap_.backSameOk ? 1 : 0,
                  tilemap_.terrainDerived ? 1 : 0, tilemap_.terrainPixels ? 1 : 0,
                  tilemap_.blockedHandWalk ? 1 : 0, tilemap_.blockedPlayMerge ? 1 : 0);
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
        LEMON_LOG("smoke-tilemap: Edit 基线帧 %s (%ux%u)", tilemap_.editOk ? "OK" : "FAIL",
                  tilemap_.editW, tilemap_.editH);
    } else if (frame == kTfPlayFetch && tilemap_.capReq == 1) {
        std::vector<uint8_t> px;
        uint32_t w = 0, h = 0;
        const bool ok = fetch(px, w, h);
        tilemap_.capReq = 0;
        tilemap_.playSameOk = ok && tilemap_.editOk && w == tilemap_.editW &&
                              h == tilemap_.editH && px.size() == tilemap_.editPx.size() &&
                              std::memcmp(px.data(), tilemap_.editPx.data(), px.size()) == 0;
        // 像素断言（Edit 基线帧；两态逐位同 ⇒ 同时代表 Play 态观感）。世界→RT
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
            tilemap_.decorOk = probe(kDecorX, kDecorY, 70, 110, 200);
            tilemap_.topOk = probe(kTopX, kTopY, 230, 140, 40);
            tilemap_.wallOk = probe(kWallX, kWallY, 200, 200, 200);
            tilemap_.markerOk = probe(kMarkerX, kMarkerY, 200, 0, 0);
            // M14 批②a：地形五点屏幕坐标先落日志（确认都在渲染目标内；P3 = 空码
            // 缺省地面色的对照点）。探针世界坐标 = 显示格中心 = 地形格点。
            auto logPoint = [&](const char* name, float wx, float wy) {
                const Vec2 scr = Viewport().WorldToScreen(Viewport().GameCam(),
                                                          Vec2{wx, wy}, w, h);
                LEMON_LOG("smoke-tilemap: %s 世界(%.0f,%.0f) → 屏幕(%.1f,%.1f)（RT %ux%u）",
                          name, wx, wy, scr.x, scr.y, w, h);
            };
            logPoint("P1 码15", kTerrainP1X, kTerrainP1Y);
            logPoint("P2 码8", kTerrainP2X, kTerrainP2Y);
            logPoint("P3 地面", kTerrainP3X, kTerrainP3Y);
            logPoint("P4 码5", kTerrainP4X, kTerrainP4Y);
            // P2 = 半格偏移判别点：显示格 (8,3) 左上象限在旧格心口径下属未设格
            tilemap_.terrainPixels =
                probe(kTerrainP1X, kTerrainP1Y, TerrainR(15), TerrainG(15),
                      TerrainB(15)) &&
                probe(kTerrainP2X, kTerrainP2Y, TerrainR(8), TerrainG(8),
                      TerrainB(8)) &&
                probe(kTerrainP3X, kTerrainP3Y, 60, 140, 60) &&
                probe(kTerrainP4X, kTerrainP4Y, TerrainR(5), TerrainG(5),
                      TerrainB(5));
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
                      tilemap_.groundOk && tilemap_.decorOk && tilemap_.topOk &&
                      tilemap_.wallOk && tilemap_.markerOk && tilemap_.layerOk &&
                      tilemap_.navFlowOk && tilemap_.decorNoRebuildOk &&
                      tilemap_.collisionRebuildOk && tilemap_.backSameOk &&
                      tilemap_.terrainDerived && tilemap_.terrainPixels &&
                      tilemap_.blockedHandWalk && tilemap_.blockedPlayMerge;
    std::printf("smoke-tilemap: 夹具装载%s / Edit-vs-Play %s / 地%s 装饰%s 顶层%s 墙%s "
                "标记%s / 四层%s 流场%s / 非碰撞层改%s 碰撞层改%s / ExitPlay 复原%s / "
                "地形派生%s 地形像素%s / 阻挡手绘%s 阻挡流场%s => %s\n",
                tilemap_.seedOk ? "OK" : "FAIL",
                tilemap_.playSameOk ? "逐位同" : "FAIL", tilemap_.groundOk ? "OK" : "FAIL",
                tilemap_.decorOk ? "OK" : "FAIL", tilemap_.topOk ? "OK" : "FAIL",
                tilemap_.wallOk ? "OK" : "FAIL", tilemap_.markerOk ? "OK" : "FAIL",
                tilemap_.layerOk ? "OK" : "FAIL", tilemap_.navFlowOk ? "OK" : "FAIL",
                tilemap_.decorNoRebuildOk ? "不重建" : "FAIL",
                tilemap_.collisionRebuildOk ? "重建" : "FAIL",
                tilemap_.backSameOk ? "逐位同" : "FAIL",
                tilemap_.terrainDerived ? "OK" : "FAIL",
                tilemap_.terrainPixels ? "OK" : "FAIL",
                tilemap_.blockedHandWalk ? "OK" : "FAIL",
                tilemap_.blockedPlayMerge ? "OK" : "FAIL", pass ? "PASS" : "FAIL");
    return pass;
}

} // namespace lemon::editor
