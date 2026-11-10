// Lemon 编辑器 — tower-defense 模板生成器（M9 批⑦ ⑦a）
// 与 VsTemplateGen 的分工：这里**不**用 EditorContext 程序化导出场景，而是把
// SceneArchive 的档形状直接以 nlohmann::json 写出（字段键名逐字对齐组件注册表）。
// 好处 = 零运行时依赖、无 spriteIdBase 耦合、无项目 manifest 状态 → 重生成天然
// 逐字节同源；代价 = 档形状变更需随 SceneArchive 同步（回归 diff 步会当场抓到）。
//
// ⑦a（2026-11-10）= 模板骨架 + 重生成门禁；⑦b = 摆塔状态机 / 到达判定 / 金币
// 经济 / 胜负闭环（引擎侧无到达/胜利/金币信号——TdFlow.cs 与两个批量系统补齐，
// UiEvent.Wx/Wy 恒 0 → 摆塔走格子按钮 + KeyStr 格号，见批文件 §3.3/§5）。
#include "Templates/TdTemplateGen.h"

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>
#include "stb_image_write.h"

#include "Assets/AssetDatabase.h"
#include "Serialization/TilemapCodec.h"

namespace lemon::editor {
namespace {

namespace fs = std::filesystem;
using Json = nlohmann::json;
using namespace td_template;

std::string Hex(uint64_t g) { return AssetDatabase::GuidToHex(g); }
uint32_t Low32(uint64_t g) { return (uint32_t)g; }

/// float → C# 字面量（"10.0f"）：常量注入用，保 C# 侧可读且与 C++ 值逐位同源
std::string Flu(float v) {
    char b[32];
    std::snprintf(b, sizeof b, "%.1ff", v);
    return b;
}

bool WriteText(const fs::path& p, const std::string& s) {
    std::ofstream f(p, std::ios::trunc | std::ios::binary);
    if (!f) {
        std::fprintf(stderr, "[gen-td-template] write failed: %s\n", p.c_str());
        return false;
    }
    f << s;
    return f.good();
}

bool WriteMeta(const fs::path& p, uint64_t guid, const char* type) {
    return WriteText(p, "{\n  \"guid\": \"" + Hex(guid) +
                            "\",\n  \"type\": \"" + type +
                            "\",\n  \"hash\": 0,\n  \"importedAt\": 0\n}\n");
}

/// 16×16 纯色 + 深色描边（程序化素材，D10 hermetic；与 WriteProceduralAssets 同款）
bool WritePng(const fs::path& p, uint8_t r, uint8_t g, uint8_t b) {
    std::vector<uint8_t> px(16 * 16 * 4);
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x) {
            uint8_t* q = &px[((size_t)y * 16 + x) * 4];
            const bool edge = x == 0 || y == 0 || x == 15 || y == 15;
            q[0] = edge ? (uint8_t)(r / 2) : r;
            q[1] = edge ? (uint8_t)(g / 2) : g;
            q[2] = edge ? (uint8_t)(b / 2) : b;
            q[3] = 255;
        }
    if (!stbi_write_png(p.string().c_str(), 16, 16, 4, px.data(), 16 * 4)) {
        std::fprintf(stderr, "[gen-td-template] png failed: %s\n", p.c_str());
        return false;
    }
    return true;
}

Json MetaComp(uint64_t guid, const char* tag, int team) {
    return Json{{"guid", guid}, {"layer", 0}, {"prefabId", 0},
                {"tag", tag},  {"team", team}};
}

Json Tf(float x, float y) {
    return Json{{"pos", Json::array({x, y})},
                {"rot", 0.0f},
                {"scale", Json::array({1.0f, 1.0f})}};
}

Json Sprite(uint64_t pngGuid) {
    // spriteGuid 权威、spriteId 由 SpriteRefs 装载期按 guid 重解析（写 0 即可）
    return Json{{"colorRGBA", 4294967295u}, {"flags", 0}, {"sortOrder", 0},
                {"sortingLayer", 0},        {"spriteGuid", pngGuid}, {"spriteId", 0}};
}

Json Entity(uint64_t guid, const char* tag, int team, float x, float y,
            Json comps) {
    comps["Meta"] = MetaComp(guid, tag, team);
    comps["Transform2D"] = Tf(x, y);
    return Json{{"components", std::move(comps)}};
}

Json PrefabDoc(Json root) {
    return Json{{"entities", Json::array({std::move(root)})},
                {"name", "prefab"}, {"schemaVersion", 2}};
}

Json HealthComp(float hp) {
    return Json{{"max", hp}, {"cur", hp}, {"iframeWindow", 0.1f}};
}

Json ShooterComp(float interval, float range) {
    return Json{{"projectileId", Low32(kBulletPf)}, {"interval", interval},
                {"range", range}, {"targetTeam", 1}};
}

// ---- 地图：40×24，三道竖墙交替门洞 = S 形长通道；tile2 = 固定建造台 ----
std::vector<uint32_t> BuildTiles() {
    std::vector<uint32_t> t((size_t)kMapW * kMapH, 0);
    const int gateY[3] = {4, 19, 4};
    for (int k = 0; k < 3; ++k) {
        const int x = 10 + k * 10;
        for (int y = 0; y < kMapH; ++y)
            if (y != gateY[k]) t[(size_t)y * kMapW + x] = 1; // solid wall
    }
    for (int k = 0; k < 3; ++k)
        for (int j = 0; j < 4; ++j) {
            const int x = 5 + k * 10 + (j % 2) * 2;
            const int y = 6 + j * 4;
            const size_t i = (size_t)y * kMapW + x;
            if (x < kMapW && y < kMapH && t[i] == 0) t[i] = 2; // build pad
        }
    return t;
}

Json WaveDirectorComp() {
    Json waves = Json::array();
    for (int i = 0; i < kWaveCount; ++i) {
        Json w;
        // ⑦b：间隔 6s > 单波最长刷怪 13×0.35=4.55s（后波不得覆盖前波未刷完条目）；
        // 10 波在 t=56s 起完，最后一波怪最迟 ~90s 被塔/基地光环清掉 → 6000 帧足够。
        w["startTime"] = 2.0f + (float)i * 6.0f;
        w["rampMult"] = 1.0f;
        w["entryCount"] = 1;
        for (int e = 0; e < 4; ++e) {
            const std::string p = "e" + std::to_string(e);
            w[p + "count"] = (e == 0) ? (4 + i) : 0;
            w[p + "interval"] = 0.35f;
            w[p + "prefab"] = (e == 0) ? Low32(kMobPf) : 0u;
            w[p + "range"] = 24.0f;
        }
        waves.push_back(std::move(w));
    }
    // capAlive=0 = 不限存活（⑦b：即便漏网怪暂时堆在基地，也不卡住后续刷怪）
    return Json{{"capAlive", 0}, {"spawnTeam", 1},
                {"waveCount", kWaveCount}, {"waves", std::move(waves)}};
}

Json TowerDoc(uint64_t png, float interval, float range) {
    Json comps;
    comps["Shooter"] = ShooterComp(interval, range);
    comps["SpriteRenderer"] = Sprite(png);
    return PrefabDoc(Entity(kPrefabRootEnt, "Tower", 0, 0.f, 0.f, std::move(comps)));
}

bool WriteAssets(const fs::path& root) {
    const fs::path assets = root / "Assets";
    struct PngSpec { const char* file; uint64_t guid; uint8_t r, g, b; };
    const PngSpec pngs[] = {
        {"ground.png", kGroundPng, 72, 96, 72},
        {"wall.png", kWallPng, 96, 80, 64},
        {"pad.png", kPadPng, 120, 110, 80},
        {"mob.png", kMobPng, 220, 80, 80},
        {"bullet.png", kBulletPng, 255, 220, 90},
        {"tower-arrow.png", kTowerArrowPng, 90, 190, 255},
        {"tower-cannon.png", kTowerCannonPng, 255, 150, 70},
        {"tower-slow.png", kTowerSlowPng, 170, 130, 255},
    };
    for (const PngSpec& s : pngs) {
        if (!WritePng(assets / s.file, s.r, s.g, s.b)) return false;
        if (!WriteMeta(assets / (std::string(s.file) + ".meta"), s.guid, "sprite"))
            return false;
    }

    // 极简 tileset：3 瓦（地面/墙/建造台），不启用 autotile（批⑦ 地图程序化铺）
    Json ts;
    ts["schemaVersion"] = 1;
    ts["name"] = "td-gfx";
    ts["cell"] = Json::array({kCellPx, kCellPx});
    ts["tiles"] = Json::array({
        Json{{"sprite", Hex(kGroundPng)}, {"solid", false}, {"group", 0}},
        Json{{"sprite", Hex(kWallPng)}, {"solid", true}, {"group", 0}},
        Json{{"sprite", Hex(kPadPng)}, {"solid", false}, {"group", 0}},
    });
    if (!WriteText(assets / "td-gfx.tileset", ts.dump(2) + "\n")) return false;
    if (!WriteMeta(assets / "td-gfx.tileset.meta", kTileset, "tileset")) return false;

    // ---- UI（⑦b：建造栏 = 格子按钮网格（批文件 §3.3 定案——KeyStr 携带格号，
    // 绕开恒 0 的 UiEvent.Wx/Wy）；胜负屏最小形态（正式横幅/图鉴归批⑧））----
    const fs::path ui = assets / "UI";
    std::error_code ecUi;
    fs::create_directories(ui, ecUi);
    if (ecUi) return false;

    // 建造栏：顶栏（波次/金币/漏怪 + 三塔型选择按钮）+ 底栏建造台按钮容器
    //（SetItems 克隆填充；data-event="build" + 条目 key "gx,gy" = C# 落塔寻址）
    if (!WriteText(ui / "td-build.rml",
                   "<rml>\n<head><title>td-build</title>\n"
                   "<link type=\"text/rcss\" rel=\"stylesheet\" href=\"theme.rcss\"/>\n"
                   "</head>\n<body>\n"
                   "<div id=\"td-top\" class=\"td-top\">\n"
                   "  <span id=\"td-wave\" class=\"td-stat\">波 0/10</span>\n"
                   "  <span id=\"td-gold\" class=\"td-stat\">金币 " +
                       std::to_string(kGold0) + "</span>\n"
                   "  <span id=\"td-leaks\" class=\"td-stat\">漏怪 0</span>\n"
                   "  <button id=\"btn-arrow\" class=\"btn-td\" data-event=\"pick\">箭塔 " +
                       std::to_string(kCostArrow) + "</button>\n"
                   "  <button id=\"btn-cannon\" class=\"btn-td\" data-event=\"pick\">炮塔 " +
                       std::to_string(kCostCannon) + "</button>\n"
                   "  <button id=\"btn-slow\" class=\"btn-td\" data-event=\"pick\">缓塔 " +
                       std::to_string(kCostSlow) + "</button>\n"
                   "</div>\n"
                   "<div id=\"pads\" class=\"td-pads\" data-template=\"padbtn\">\n"
                   "  <ui-template data-name=\"padbtn\">\n"
                   "    <button class=\"pad-btn\" data-event=\"build\">" +
                       std::string("<span data-field=\"label\"/></button>\n") +
                   "  </ui-template>\n"
                   "</div>\n</body>\n</rml>\n"))
        return false;

    // 胜利/失败屏：scrim + 面板 + 标题 + 统计行（td-line 由 C# SetText 回填）
    const char* const kEndShell =
        "<rml>\n<head><title>%s</title>\n"
        "<link type=\"text/rcss\" rel=\"stylesheet\" href=\"theme.rcss\"/>\n"
        "</head>\n<body>\n<div class=\"scrim\">\n  <div class=\"panel\">\n"
        "    <div class=\"title\">%s</div>\n"
        "    <div id=\"td-line\" class=\"line\">-</div>\n"
        "  </div>\n</div>\n</body>\n</rml>\n";
    {
        char buf[512];
        std::snprintf(buf, sizeof buf, kEndShell, "td-victory", "胜利！10 波全清");
        if (!WriteText(ui / "td-victory.rml", buf)) return false;
        std::snprintf(buf, sizeof buf, kEndShell, "td-defeat", "基地陷落");
        if (!WriteText(ui / "td-defeat.rml", buf)) return false;
    }

    // 最小皮（vs-survivor theme 同源裁剪：token 区 + 顶栏/按钮组件）
    if (!WriteText(ui / "theme.rcss", R"RCSS(/* theme.rcss — TD 模板最小皮（M9 批⑦ ⑦b）
 * vs-survivor theme.rcss 同源裁剪：token 区 + 顶栏/按钮组件；正式建造栏/波次
 * 横幅归批⑧。字号/间距全 dp（720dp 设计基准，ratio = 画布高/720）。 */
body {
    --c-bg: #141a22;
    --c-panel: #22303fdd;
    --c-border: #5a7a9a;
    --c-text: #e8e8e8;
    --c-dim: #9aa3ad;
    --c-accent: #ffcc44;
    --c-good: #60e0a0;
    --c-scrim: #000000a0;
    --fs-huge: 40dp;
    --fs-title: 26dp;
    --fs-body: 18dp;
    --fs-hint: 14dp;
    --sp-1: 4dp;
    --sp-2: 8dp;
    --sp-3: 16dp;
    font-family: Noto Sans SC;
    color: var(--c-text);
    position: relative; /* body = 定位包含块（scrim 百分比包含块坑，vs 教训） */
    width: 100%;
    height: 720dp;
}
.scrim { /* 全屏模态暗罩 + flex 居中（胜负屏） */
    position: absolute;
    display: flex;
    align-items: center;
    justify-content: center;
    left: 0; top: 0;
    width: 100%; height: 100%;
    background: var(--c-scrim);
}
.panel { display: block; background: var(--c-panel); border: 2dp var(--c-border);
         padding: var(--sp-3); }
.title { display: block; font-size: var(--fs-title); color: var(--c-accent);
         text-align: center; margin: var(--sp-1) 0 var(--sp-2) 0; }
.line  { display: block; font-size: var(--fs-body); color: var(--c-text);
         text-align: center; margin-top: var(--sp-2); }
/* 顶栏：波次/金币/漏怪 + 三塔型选择（.sel = 当前选中） */
.td-top { position: absolute; display: flex; align-items: center;
          left: 0; top: 0; width: 100%; height: 44dp;
          background: var(--c-panel); border-bottom: 2dp var(--c-border); }
.td-stat { display: block; font-size: var(--fs-body); margin: 0 var(--sp-2); }
.btn-td { display: block; width: 96dp; height: 32dp; margin: 0 var(--sp-1);
          background: var(--c-panel); border: 2dp var(--c-border);
          color: var(--c-text); font-size: var(--fs-hint); text-align: center; }
.btn-td:hover  { border-color: var(--c-accent); }
.btn-td:active { border-color: var(--c-accent); background: #35507add; }
.btn-td.sel { border-color: var(--c-good); color: var(--c-good); }
/* 建造台按钮列（底栏横排；格号入条目 key，非空间地图——批⑧ 再图形化） */
.td-pads { position: absolute; display: flex; align-items: center;
           left: 0; bottom: 0; width: 100%; height: 52dp;
           background: var(--c-panel); border-top: 2dp var(--c-border); }
.pad-btn { display: block; width: 52dp; height: 36dp; margin: 0 var(--sp-1);
           background: var(--c-panel); border: 2dp var(--c-border);
           color: var(--c-text); font-size: var(--fs-hint); text-align: center; }
.pad-btn:hover  { border-color: var(--c-accent); }
.pad-btn:active { border-color: var(--c-accent); background: #35507add; }
)RCSS"))
        return false;

    if (!WriteMeta(ui / "td-build.rml.meta", kBuildRml, "rml") ||
        !WriteMeta(ui / "td-victory.rml.meta", kVictoryRml, "rml") ||
        !WriteMeta(ui / "td-defeat.rml.meta", kDefeatRml, "rml") ||
        !WriteMeta(ui / "theme.rcss.meta", kThemeRcss, "rcss"))
        return false;
    return true;
}

bool WritePrefabs(const fs::path& root) {
    const fs::path dir = root / "Prefabs";
    struct Spec { const char* file; uint64_t guid; Json doc; };

    Json mobComps;
    mobComps["Health"] = HealthComp(30.0f);
    mobComps["FlowFollower"] = Json{{"speed", 160.0f}}; // ⑦b：S 形路径 ≈5.3k px → ~33s
    mobComps["Velocity"] = Json{{"v", Json::array({0.0f, 0.0f})}};
    mobComps["SpriteRenderer"] = Sprite(kMobPng);

    Json bulletComps;
    bulletComps["Projectile"] =
        Json{{"speed", 420.0f}, {"lifetime", 1.5f}, {"damage", 20.0f},
             {"pierce", 0}, {"homing", 0}, {"hitRadius", 12.0f},
             {"knockback", 0.0f}};
    bulletComps["Velocity"] = Json{{"v", Json::array({0.0f, 0.0f})}};
    bulletComps["SpriteRenderer"] = Sprite(kBulletPng);

    const Spec specs[] = {
        {"Mob.prefab", kMobPf,
         PrefabDoc(Entity(kPrefabRootEnt + 1, "Mob", 1, 0.f, 0.f, std::move(mobComps)))},
        {"Bullet.prefab", kBulletPf,
         PrefabDoc(Entity(kPrefabRootEnt + 2, "Bullet", 0, 0.f, 0.f, std::move(bulletComps)))},
        {"TowerArrow.prefab", kTowerArrowPf, TowerDoc(kTowerArrowPng, 0.35f, 210.0f)},
        {"TowerCannon.prefab", kTowerCannonPf, TowerDoc(kTowerCannonPng, 0.65f, 250.0f)},
        {"TowerSlow.prefab", kTowerSlowPf, TowerDoc(kTowerSlowPng, 0.45f, 190.0f)},
    };
    for (const Spec& s : specs) {
        if (!WriteText(dir / s.file, s.doc.dump(2) + "\n")) return false;
        if (!WriteMeta(dir / (std::string(s.file) + ".meta"), s.guid, "prefab"))
            return false;
    }
    return true;
}

bool WriteScene(const fs::path& root) {
    const float c = (float)kCellPx;
    Json entities = Json::array();

    // 导演：出生点在左上开阔区 (2,2)，spawn range 24 → 不会落进墙格
    entities.push_back(Entity(kDirectorEnt, "Director", 0, 2.5f * c, 2.5f * c,
                              Json{{"WaveDirector", WaveDirectorComp()}}));

    // 基地：右下 (37,21)，NavGoal = 流场多源 BFS 目标
    Json baseComps;
    baseComps["NavGoal"] = Json::object();
    baseComps["Health"] = HealthComp(100.0f);
    entities.push_back(
        Entity(kBaseEnt, "Base", 0, 37.5f * c, 21.5f * c, std::move(baseComps)));

    // ⑦b：基地防御光环 = 补引擎缺失的「怪走到基地」闭环。Hazard(team=0) 按
    // HostileMask 只打 team=1 的怪（HitboxSystem.cpp:1084-1125），怪进入 radius
    // 一 tick 即死并被销毁 → 不会堆在基地旁把 capAlive 卡死；基地自身 team=0
    // 不受伤。这是零引擎改动的到达/清场机制。
    Json hazardComps;
    hazardComps["Hazard"] = Json{{"dps", 200.0f}, {"tickInterval", 0.2f},
                                 {"radius", 64.0f}};
    entities.push_back(Entity(kBaseEnt + 0x10, "BaseGuard", 0,
                              37.5f * c, 21.5f * c, std::move(hazardComps)));

    // ⑦a 预摆 6 塔（三塔型各 2），保证模板开箱即有火力；⑦b 再接摆塔状态机
    struct Tower { float gx, gy; uint64_t png; float interval, range; };
    const Tower towers[] = {
        {8.5f, 4.5f, kTowerArrowPng, 0.35f, 210.0f},
        {12.5f, 19.5f, kTowerCannonPng, 0.65f, 250.0f},
        {18.5f, 4.5f, kTowerSlowPng, 0.45f, 190.0f},
        {22.5f, 19.5f, kTowerArrowPng, 0.35f, 210.0f},
        {28.5f, 4.5f, kTowerCannonPng, 0.65f, 250.0f},
        {32.5f, 19.5f, kTowerSlowPng, 0.45f, 190.0f},
    };
    for (size_t i = 0; i < 6; ++i) {
        Json comps;
        comps["Shooter"] = ShooterComp(towers[i].interval, towers[i].range);
        comps["SpriteRenderer"] = Sprite(towers[i].png);
        entities.push_back(Entity(kTower0Ent + i, "Tower", 0,
                                  towers[i].gx * c, towers[i].gy * c,
                                  std::move(comps)));
    }

    // 脚本域入口实体（scripts[] 挂 TdFlow）。Inventory.gold = 经济真源镜像
    //（C# 字段单点记账、LateUpdate 写回——同帧多杀读改写互踩的已知坑规避）。
    Json flow = Entity(kFlowEnt, "Flow", 0, 0.f, 0.f,
                       Json{{"Inventory", Json{{"gold", kGold0}, {"count", 0}}}});
    flow["scripts"] = Json::array({Json{{"class", "TdFlow"}, {"guid", 0}}});
    entities.push_back(std::move(flow));

    Json doc;
    doc["name"] = "TowerDefense";
    doc["schemaVersion"] = 2;
    doc["entities"] = std::move(entities);
    doc["tilemap"] = Json{{"w", kMapW}, {"h", kMapH}, {"cell", kCellPx},
                          {"tileset", Hex(kTileset)},
                          {"tiles", ecs::TilemapCodec::Encode(BuildTiles())}};
    return WriteText(root / "Scenes" / "TowerDefense.scene", doc.dump(2) + "\n");
}

bool WriteScripts(const fs::path& root) {
    const fs::path dir = root / "Assets" / "Scripts";
    // HintPath 用相对路径（csproj 所在目录上溯 4 级 = 仓库根），跨机器可移植；
    // 绝对路径会让「重生成逐字节同源」随机器漂移。
    if (!WriteText(dir / "Game.csproj", R"XML(<Project Sdk="Microsoft.NET.Sdk">
  <!-- Lemon tower-defense 模板（M9 批⑦ ⑦a）；创建期由 ProjectWizard 重锚 -->
  <PropertyGroup>
    <TargetFramework>net10.0</TargetFramework>
    <AllowUnsafeBlocks>true</AllowUnsafeBlocks>
    <Nullable>enable</Nullable>
    <AssemblyName>Game</AssemblyName>
    <RootNamespace>Game</RootNamespace>
    <GenerateRuntimeConfigurationFiles>false</GenerateRuntimeConfigurationFiles>
  </PropertyGroup>
  <ItemGroup>
    <Reference Include="Lemon.SDK">
      <HintPath>../../../../build/mac/Scripting/dotnet/Lemon.SDK.dll</HintPath>
    </Reference>
  </ItemGroup>
</Project>
)XML"))
        return false;

    if (!WriteText(dir / "GameMain.cs", R"CS(// tower-defense 模板脚本域入口（M9 批⑦）
using Lemon;

public static class GameMain
{
    public static void Configure()
    {
        Lemon.Behaviours.Register<TdFlow>();
        Lemon.Scripting.Register(new TdBaseScan()); // 注册序 = 帧执行序：基地先就位
        Lemon.Scripting.Register(new TdMobScan());
    }
}
)CS"))
        return false;

    // TdFlow = ⑦b 全部玩法闭环（批文件 §3.3/§5）：
    //   * 摆塔输入 = 建造台格子按钮（UI.SetItems + KeyStr 格号，绕开恒 0 的 Wx/Wy）；
    //   * 到达判定 = TdMobScan 批量系统量怪-基距离（半径 > BaseGuard hazard 64 →
    //     引擎光环零发威，仅脚本缺席时兜底）+ 扣基地 + 销毁；
    //   * 金币 = Death 事件（FlowFollower 过滤——弹体寿终不入账）+ 摆塔扣费；
    //   * 胜负 = 10 波全清且场上无怪 = 胜；基地 Health<=0 = 败。
    // 常量区由生成器注入（与场景 JSON / 头文件常量单源，smoke 守恒断言对账）。
    std::string cs = std::string(R"CS(// tower-defense 流程（M9 批⑦ ⑦b：摆塔/经济/胜负）
using System;
using System.Collections.Generic;
using Lemon;
using Lemon.Interop;

// —— 玩法常量（生成器单源注入；TdFlow 与两个扫描系统共用）——
internal static class TdConst
{
    internal const uint Gold0 = )CS") +
                     std::to_string(kGold0) + "u;\n" +
        "    internal const uint Bounty = " + std::to_string(kMobBounty) + "u;\n" +
        "    internal const uint CostArrow = " + std::to_string(kCostArrow) +
        "u;\n" +
        "    internal const uint CostCannon = " + std::to_string(kCostCannon) +
        "u;\n" +
        "    internal const uint CostFrost = " + std::to_string(kCostSlow) +
        "u;\n" +
        "    internal const float LeakDamage = " + Flu(kLeakDamage) + ";\n" +
        "    internal const float ArriveRadius = " + Flu(kArriveRadius) +
        ";\n" +
        "    internal const int Waves = " + std::to_string(kWaveCount) +
        ";\n\n" + R"CS(    internal const string BuildDoc = "Assets/UI/td-build.rml";
    internal const string VictoryDoc = "Assets/UI/td-victory.rml";
    internal const string DefeatDoc = "Assets/UI/td-defeat.rml";
}

// 扫描系统共享态（TdFlow.Start 复位——跨局/热重载后从零）
internal static class TdState
{
    internal static GameObject BaseGo;    // NavGoal 实体（首 tick 缓存；模板恰 1 个）
    internal static float BaseX, BaseY;   // 基地世界坐标（TdMobScan 到达判定用）
    internal static int Alive;            // 当帧 FlowFollower 存量（TdFlow.Update 消费后复位）
    internal static int Leaks;            // 漏怪计数
    internal static bool BaseDown;        // 基地 Health<=0 已见（失败判据）
    internal static void Reset()
    {
        BaseGo = default; BaseX = BaseY = 0f;
        Alive = 0; Leaks = 0; BaseDown = false;
    }
}

// 基地发现 + 破防检查（注册序在前 → 同帧先于 TdMobScan 就位）
internal sealed class TdBaseScan : IForEachSystem
{
    public string Name => "td-base-scan";
    public Query Query => Query.With<NavGoal, Transform2D>();
    public unsafe void ForEach(ref readonly Chunk chunk)
    {
        var tf = chunk.Span<Transform2D>();
        for (int i = 0; i < chunk.Length; i++) {
            if (TdState.BaseGo.Entity.Id == 0) {
                TdState.BaseGo = GameObject.From(chunk.Entities[i]);
                var p = tf[i].Pos;
                TdState.BaseX = p.X;
                TdState.BaseY = p.Y;
            }
            if (chunk.Entities[i].Id == TdState.BaseGo.Entity.Id &&
                TdState.BaseGo.TryGetComponent<Health>(out var hp) && hp.Cur <= 0f)
                TdState.BaseDown = true;
        }
    }
}

// 到达判定：入半径 = 漏怪（扣基地 + 销毁 + 计数）。销毁走 SceneOps 帧首应用——
// ForEach 内零结构操作（D5 池重分配护栏），血扣写 = Native 直写（无池变更）。
internal sealed class TdMobScan : IForEachSystem
{
    public string Name => "td-mob-scan";
    public Query Query => Query.With<FlowFollower, Transform2D>();
    public unsafe void ForEach(ref readonly Chunk chunk)
    {
        var tf = chunk.Span<Transform2D>();
        float r2 = TdConst.ArriveRadius * TdConst.ArriveRadius;
        for (int i = 0; i < chunk.Length; i++) {
            TdState.Alive++;
            if (TdState.BaseGo.Entity.Id == 0) continue;
            var p = tf[i].Pos;
            float dx = p.X - TdState.BaseX, dy = p.Y - TdState.BaseY;
            if (dx * dx + dy * dy >= r2) continue;
            TdState.Leaks++;
            if (TdState.BaseGo.TryGetComponent<Health>(out var hp)) {
                hp.Cur -= TdConst.LeakDamage;
                TdState.BaseGo.SetComponent(hp);
            }
            GameObject.From(chunk.Entities[i]).Destroy();
        }
    }
}

public sealed class TdFlow : LemonBehaviour
{
    static readonly Dictionary<string, AssetRef> TowerOf = new() {
        { "arrow", new AssetRef(0x)CS" +
                     Hex(kTowerArrowPf) + "ul) },\n" +
        "        { \"cannon\", new AssetRef(0x" + Hex(kTowerCannonPf) + "ul) },\n" +
        "        { \"slow\", new AssetRef(0x" + Hex(kTowerSlowPf) + "ul) },\n" +
        "    };\n" +
        "    static readonly Dictionary<string, uint> CostOf = new() {\n" +
        "        { \"arrow\", TdConst.CostArrow },\n" +
        "        { \"cannon\", TdConst.CostCannon },\n" +
        "        { \"slow\", TdConst.CostFrost },\n" +
        "    };\n\n" + std::string(R"CS(
    // —— 运行态 ——
    uint gold, earned, spent;
    int wavesStarted;
    bool ended;
    string sel = "arrow";
    readonly HashSet<string> built = new();
    readonly List<string> pads = new(); // "gx,gy"（Start 扫 tile==2 建造台瓦）

    protected override void Start()
    {
        TdState.Reset();
        if (gameObject.TryGetComponent<Inventory>(out var inv)) gold = inv.Gold;
        for (int y = 0; y < Tilemap.Height; y++)
            for (int x = 0; x < Tilemap.Width; x++)
                if (Tilemap.GetTile(x, y) == 2) pads.Add(x + "," + y);
        UI.Events.Subscribe(OnUi);
        Subscribe(GameEvent.WaveStart, OnWaveStart);
        Subscribe(GameEvent.Death, OnDeath);
        UI.Show(TdConst.BuildDoc);
        RefreshPads();
        RefreshSel();
        RefreshHud();
        UI.Apply();
        Console.Error.WriteLine(
            "[td] ready waves=10 map=40x24 tiles=3 towers=6 => OK");
    }

    protected override void OnDestroy() => UI.Events.Unsubscribe(OnUi);

    void OnWaveStart(GameEventMsg m)
    {
        int n = (int)m.P0 + 1; // payload[0] = 波序号（0 起）
        if (n > wavesStarted) wavesStarted = n;
    }

    void OnDeath(GameEventMsg m)
    {
        if (ended) return;
        // 只给怪发赏金：弹体寿终也发 Death（src 无 FlowFollower）——过滤；
        // 漏怪销毁（SceneOps）不发 Death，天然不入账。
        if (!GameObject.From(m.Src).TryGetComponent<FlowFollower>(out _)) return;
        gold += TdConst.Bounty;
        earned += TdConst.Bounty;
    }

    protected override void Update()
    {
        if (ended) return;
        int alive = TdState.Alive; // 上帧末存量（批量系统本帧未跑）
        TdState.Alive = 0;         // 本帧累计窗复位（TdMobScan ForEach 累加）
        if (TdState.BaseDown) { End(false); return; }
        if (wavesStarted >= TdConst.Waves && alive == 0) { End(true); return; }
        RefreshHud();
    }

    protected override void LateUpdate()
    {
        // 金币单点写回：同帧多杀的读改写互踩（Native.Write 落地时序）由 C# 字段
        // 记账规避；Inventory.gold = 引擎侧可读镜像（smoke 守恒断言读它）。
        if (gameObject.TryGetComponent<Inventory>(out var inv)) {
            inv.Gold = gold;
            gameObject.SetComponent(inv);
        }
        UI.Apply();
    }

    // —— 摆塔输入（批文件 §3.3：格子按钮 + KeyStr 格号）——
    void OnUi(UiEvent e)
    {
        if (e.Kind != (byte)UiEventKind.Click || ended) return;
        if (e.EvStr == "pick") {
            if (e.KeyStr == "btn-arrow") sel = "arrow";
            else if (e.KeyStr == "btn-cannon") sel = "cannon";
            else if (e.KeyStr == "btn-slow") sel = "slow";
            else return;
            RefreshSel();
            UI.Apply();
        } else if (e.EvStr == "build") {
            string key = e.KeyStr; // "pads/gx,gy"
            int slash = key.IndexOf('/');
            if (slash < 0) return;
            string cell = key.Substring(slash + 1);
            if (built.Contains(cell) || !pads.Contains(cell)) return;
            uint cost = CostOf[sel];
            if (gold < cost) return; // 金币不足：静默拒绝（HUD 金币行即反馈）
            int comma = cell.IndexOf(',');
            Tilemap.CellToWorld(int.Parse(cell.Substring(0, comma)),
                                int.Parse(cell.Substring(comma + 1)),
                                out float wx, out float wy);
            var tower = Instantiate.Prefab(TowerOf[sel], new Vec2(wx, wy));
            if (tower.Entity.Id == 0) return; // prefab 解析失败：不扣费
            gold -= cost;
            spent += cost;
            built.Add(cell);
            RefreshPads();
            RefreshHud();
            UI.Apply();
        }
    }

    void End(bool win)
    {
        ended = true;
        string doc = win ? TdConst.VictoryDoc : TdConst.DefeatDoc;
        UI.Hide(TdConst.BuildDoc);
        UI.Show(doc);
        UI.SetText(doc, "td-line",
                   "波次 " + wavesStarted + "/" + TdConst.Waves +
                       "  金币 " + gold + "  漏怪 " + TdState.Leaks);
        UI.Apply();
        Console.Error.WriteLine(win
            ? "[td] 10 waves cleared => OK"
            : "[td] base destroyed after wave " + wavesStarted +
                  " (leaks " + TdState.Leaks + ")");
    }

    void RefreshPads()
    {
        var items = new List<UiItem>(pads.Count);
        foreach (string p in pads)
            items.Add(new UiItem {
                Key = p,
                Fields = { { "label", built.Contains(p) ? "塔" : p } },
            });
        UI.SetItems(TdConst.BuildDoc, "pads", "padbtn", items);
    }

    void RefreshSel()
    {
        UI.SetClass(TdConst.BuildDoc, "btn-arrow", "sel", sel == "arrow");
        UI.SetClass(TdConst.BuildDoc, "btn-cannon", "sel", sel == "cannon");
        UI.SetClass(TdConst.BuildDoc, "btn-slow", "sel", sel == "slow");
    }

    void RefreshHud()
    {
        UI.SetText(TdConst.BuildDoc, "td-wave",
                   "波 " + Math.Min(wavesStarted, TdConst.Waves) + "/" + TdConst.Waves);
        UI.SetText(TdConst.BuildDoc, "td-gold", "金币 " + gold);
        UI.SetText(TdConst.BuildDoc, "td-leaks", "漏怪 " + TdState.Leaks);
    }
}
)CS");
    return WriteText(dir / "TdFlow.cs", cs);
}

} // namespace

bool GenerateTdTemplate(const std::string& outRoot) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path root = fs::absolute(outRoot, ec);
    if (ec) return false;

    if (fs::exists(root, ec)) {
        // 防误删：只允许「空目录」（mktemp -d 预建的回归临时目录）或
        // 「看起来是 lemon 工程」的目录整目录重建；其余一律拒绝。
        const bool empty = fs::is_empty(root, ec);
        const bool lemonProject =
            fs::is_regular_file(root / "project.lemon", ec) &&
            fs::is_directory(root / "Assets" / "Scripts", ec);
        if (!empty && !lemonProject) {
            std::fprintf(stderr,
                         "[gen-td-template] refuse to remove non-project dir: %s\n",
                         root.c_str());
            return false;
        }
        fs::remove_all(root, ec);
        if (ec) return false;
    }
    for (const char* d : {"Assets", "Assets/Scripts", "Prefabs", "Scenes"})
        fs::create_directories(root / d, ec);
    if (ec) return false;

    if (!WriteAssets(root) || !WritePrefabs(root) || !WriteScene(root) ||
        !WriteScripts(root))
        return false;

    if (!WriteText(root / "project.lemon",
                   "{\n  \"schemaVersion\": 1,\n  \"name\": \"tower-defense\",\n"
                   "  \"engineVersion\": \"0.5.0-m9\",\n"
                   "  \"guid\": \"tpl-placeholder\",\n"
                   "  \"entryScene\": \"Scenes/TowerDefense.scene\"\n}\n"))
        return false;

    if (!WriteText(root / "README.md", R"MD(# tower-defense 模板（M9 批⑦）

程序化生成的 40×24 单层 tilemap 塔防：S 形通道（三道竖墙交替门洞）+ 固定建造
台瓦 + 10 波 WaveDirector + 基地 NavGoal + 6 座预摆塔 + 三塔型 prefab + 摆塔/
经济/胜负闭环（⑦b）。

- 入口场景 `Scenes/TowerDefense.scene`（无菜单，直接进战斗；UI 打磨/图鉴归批⑧）。
- 玩法：漏怪扣基地血（基地破 = 败）；塔击杀得金币；底栏建造台按钮选格摆塔
  （三塔型：箭塔 )MD" + std::to_string(kCostArrow) + " / 炮塔 " +
                       std::to_string(kCostCannon) + " / 缓塔 " +
                       std::to_string(kCostSlow) +
                       R"MD(）；第 10 波清空 = 胜。
- 素材全部程序化 16×16 PNG（D10 hermetic），`.tileset` 三瓦：地面/墙/建造台。
- 脚本域 `Assets/Scripts/`：`TdFlow`（流程/摆塔/经济）+ `TdBaseScan`/`TdMobScan`
  批量系统（基地发现/到达判定——引擎侧无到达信号，脚本补齐，见批文件 §5）。
- 机器面：进 Play 打 `[td] ready ... => OK`；10 波全清打 `[td] 10 waves cleared
  => OK`；`--smoke-td` 无头自动摆塔通关进回归链。
- 重生成：`lemon-editor --gen-td-template <dir>`，与 `Templates/tower-defense/`
  逐字节同源（回归链 diff -r 步钉板）。
)MD"))
        return false;

    std::printf("[gen-td-template] OK -> %s\n", root.c_str());
    return true;
}

} // namespace lemon::editor
