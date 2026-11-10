// Lemon 编辑器 — tower-defense 模板生成器（M9 批⑦ ⑦a）
// 与 VsTemplateGen 的分工：这里**不**用 EditorContext 程序化导出场景，而是把
// SceneArchive 的档形状直接以 nlohmann::json 写出（字段键名逐字对齐组件注册表）。
// 好处 = 零运行时依赖、无 spriteIdBase 耦合、无项目 manifest 状态 → 重生成天然
// 逐字节同源；代价 = 档形状变更需随 SceneArchive 同步（回归 diff 步会当场抓到）。
//
// 本批只交付 ⑦a（可装载、可编译、可 Play 的模板骨架 + 重生成门禁）。
// ⑦b = 摆塔状态机 / 基地伤害 / 胜利条件 / --smoke-td 10 波通关，见
// docs/Plans/M9/2026-11-10-b7-td-template.md §5（引擎侧无到达/胜利闭环信号，
// UiEvent.Wx/Wy 恒 0，需另行设计，不可硬塞）。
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
        w["startTime"] = 2.0f + (float)i * 10.0f; // 间隔 10s > 单波刷怪时长
        w["rampMult"] = 1.0f;
        w["entryCount"] = 1;
        for (int e = 0; e < 4; ++e) {
            const std::string p = "e" + std::to_string(e);
            w[p + "count"] = (e == 0) ? (4 + i) : 0;
            w[p + "interval"] = 0.6f;
            w[p + "prefab"] = (e == 0) ? Low32(kMobPf) : 0u;
            w[p + "range"] = 24.0f;
        }
        waves.push_back(std::move(w));
    }
    return Json{{"capAlive", 60}, {"spawnTeam", 1},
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
    return WriteMeta(assets / "td-gfx.tileset.meta", kTileset, "tileset");
}

bool WritePrefabs(const fs::path& root) {
    const fs::path dir = root / "Prefabs";
    struct Spec { const char* file; uint64_t guid; Json doc; };

    Json mobComps;
    mobComps["Health"] = HealthComp(30.0f);
    mobComps["FlowFollower"] = Json{{"speed", 90.0f}};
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

    // 脚本域入口实体（scripts[] 挂 TdFlow；⑦a 只报 ready，⑦b 补波次/胜负）
    Json flow = Entity(kFlowEnt, "Flow", 0, 0.f, 0.f, Json::object());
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

    if (!WriteText(dir / "GameMain.cs", R"CS(// tower-defense 模板脚本域入口（M9 批⑦ ⑦a）
using Lemon;

public static class GameMain
{
    public static void Configure()
    {
        Lemon.Behaviours.Register<TdFlow>();
    }
}
)CS"))
        return false;

    // ⑦a 最小闭环：脚本域成功装载 + 场景 scripts[] 生效 = 机器可读的 ready 行。
    // ⑦b 在此补：WaveStart 计数 / 怪到基地判定与销毁 / 基地扣血 / 金币经济 /
    // 第 10 波清场 → "[td] 10 waves cleared => OK"。见批文件 §5 阻塞项。
    return WriteText(dir / "TdFlow.cs", R"CS(// tower-defense 流程（M9 批⑦ ⑦a 骨架）
using System;
using Lemon;

public sealed class TdFlow : LemonBehaviour
{
    protected override void Start()
    {
        Console.Error.WriteLine(
            "[td] ready waves=10 map=40x24 tiles=3 towers=6 => OK");
    }
}
)CS");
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

    if (!WriteText(root / "README.md", R"MD(# tower-defense 模板（M9 批⑦ ⑦a）

程序化生成的 40×24 单层 tilemap 塔防骨架：S 形通道（三道竖墙交替门洞）+
固定建造台瓦 + 10 波 WaveDirector + 基地 NavGoal + 6 座预摆塔 + 三塔型 prefab。

- 入口场景 `Scenes/TowerDefense.scene`（无菜单，直接进战斗；UI/图鉴归批⑧）。
- 素材全部程序化 16×16 PNG（D10 hermetic），`.tileset` 三瓦：地面/墙/建造台。
- 脚本域 `Assets/Scripts/`：`GameMain.Configure` 注册 `TdFlow`，⑦a 只打印
  `[td] ready ... => OK`（回归链 grep 这一行 = 档/脚本/资产链全通）。
- 重生成：`lemon-editor --gen-td-template <dir>`，与 `Templates/tower-defense/`
  逐字节同源（回归链 diff -r 步钉板）。

**⑦b 待补**（见 `docs/Plans/M9/2026-11-10-b7-td-template.md` §5）：摆塔状态机、
怪到基地判定与销毁、基地扣血、金币经济、第 10 波胜利条件、`--smoke-td` 无头
自动通关。引擎侧当前没有到达/胜利/金币闭环信号，`UiEvent.Wx/Wy` 恒 0（不可
用来换算点击世界坐标），故 ⑦a 先交付可装载可玩骨架，不硬塞半成品。
)MD"))
        return false;

    std::printf("[gen-td-template] OK -> %s\n", root.c_str());
    return true;
}

} // namespace lemon::editor
