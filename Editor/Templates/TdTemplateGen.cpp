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
#include "Components/RenderComponents.h" // ecs::kSrEnabled（flags 单源）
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
    // spriteGuid 权威、spriteId 由 SpriteRefs 装载期按 guid 重解析（写 0 即可）。
    // flags 必须 = kSrEnabled：SceneArchive 对 JSON 存在的键字面覆盖（默认构造的
    // 启用位挡不住显式 0）——td-test 2026-11-16 实测 flags:0 = 实体精灵全不渲染
    return Json{{"colorRGBA", 4294967295u}, {"flags", ecs::kSrEnabled},
                {"sortOrder", 0},           {"sortingLayer", 0},
                {"spriteGuid", pngGuid},    {"spriteId", 0}};
}

Json Entity(uint64_t guid, const char* tag, int team, float x, float y,
            Json comps) {
    comps["Meta"] = MetaComp(guid, tag, team);
    comps["Transform2D"] = Tf(x, y);
    return Json{{"components", std::move(comps)}};
}

Json PrefabDoc(Json root) {
    return Json{{"entities", Json::array({std::move(root)})},
                {"name", "prefab"}, {"schemaVersion", 3}};
}

Json HealthComp(float hp) {
    return Json{{"max", hp}, {"cur", hp}, {"iframeWindow", 0.1f}};
}

Json ShooterComp(float interval, float range) {
    return Json{{"projectileId", Low32(kBulletPf)}, {"interval", interval},
                {"range", range}, {"targetTeam", 1}};
}

// ---- 地图：40×24，三道竖墙交替门洞 = S 形长通道；tile2 = 固定建造台 ----

// ⑧ 建造台 12 格单源：BuildTiles 铺瓦与浮标 .pos-* CSS 坐标两消费面对账
// （公式坐标恒不在墙列 x=10/20/30 上，t[i]==0 守卫恒真——语义不变）。
struct PadCell { int x, y; };
std::vector<PadCell> PadCells() {
    std::vector<PadCell> cells;
    for (int k = 0; k < 3; ++k)
        for (int j = 0; j < 4; ++j) {
            const int x = 5 + k * 10 + (j % 2) * 2;
            const int y = 6 + j * 4;
            if (x < kMapW && y < kMapH) cells.push_back({x, y});
        }
    return cells;
}

std::vector<uint32_t> BuildTiles() {
    std::vector<uint32_t> t((size_t)kMapW * kMapH, 0);
    const int gateY[3] = {4, 19, 4};
    for (int k = 0; k < 3; ++k) {
        const int x = 10 + k * 10;
        for (int y = 0; y < kMapH; ++y)
            if (y != gateY[k]) t[(size_t)y * kMapW + x] = 1; // solid wall
    }
    for (const PadCell& p : PadCells()) t[(size_t)p.y * kMapW + p.x] = 2; // build pad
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
        {"medal.png", kMedalPng, 255, 210, 60}, // ⑧ 图鉴通关徽记（UI 专用）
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

    // 建造栏（⑧ 图示化重制）：全画布浮标层（pos-* 由 PadCells 生成器算坐标，
    // 16:9 契约 dp=world——批文件 D-a/D-b）+ 顶栏（HUD + 三塔型容器化选择 +
    // 图鉴按钮）+ 波次横幅元素。图标全走 SetItems img 字段（M6b ③c 已验证
    // 路径，静态 guid: img 无模板先例不引入）；点击路径不变（pads/<gx,gy>）。
    if (!WriteText(ui / "td-build.rml",
                   "<rml>\n<head><title>td-build</title>\n"
                   "<link type=\"text/rcss\" rel=\"stylesheet\" href=\"uikit.rcss\"/>\n"
                   "<link type=\"text/rcss\" rel=\"stylesheet\" href=\"theme.rcss\"/>\n"
                   "</head>\n<body>\n"
                   "<div id=\"td-stage\" class=\"td-stage\" data-template=\"padbtn\">\n"
                   "  <ui-template data-name=\"padbtn\">\n"
                   "    <button class=\"pad-btn pos-{{cell}} {{state}}\" "
                   "data-event=\"build\"><img data-field=\"icon\"/>"
                   "<span data-field=\"label\"/></button>\n"
                   "  </ui-template>\n"
                   "</div>\n"
                   "<div id=\"td-top\" class=\"td-top\">\n"
                   "  <span id=\"td-wave\" class=\"td-stat\">波 0/" +
                       std::to_string(kWaveCount) + "</span>\n"
                   "  <span id=\"td-gold\" class=\"td-stat\">金币 " +
                       std::to_string(kGold0) + "</span>\n"
                   "  <span id=\"td-leaks\" class=\"td-stat\">漏怪 0</span>\n"
                   "  <div id=\"towers\" class=\"td-towers\" data-template=\"towerbtn\">\n"
                   "    <ui-template data-name=\"towerbtn\">\n"
                   "      <button class=\"btn-td {{sel}}\" data-event=\"pick\">"
                   "<img data-field=\"icon\"/><span data-field=\"label\"/></button>\n"
                   "    </ui-template>\n"
                   "  </div>\n"
                   "  <button id=\"btn-codex\" class=\"btn-td\" data-event=\"codex\">"
                   "{{tr:td.codex.open}}</button>\n"
                   "</div>\n"
                   "<div id=\"td-banner\" class=\"banner\">-</div>\n"
                   "</body>\n</rml>\n"))
        return false;

    // 图鉴屏（⑧）：目录 kCodexCatalog 条（3 塔型 + mob + medal）+ env 压测合成行
    //（LEMON_TD_CODEX_STRESS——08 随迁判据 500 条真 DOM 场，默认 unset 零开销）。
    // lock class 占位 = 收集状态置灰；img 字段 = 图标；行块由 C# RefillCodex 灌。
    if (!WriteText(ui / "td-codex.rml",
                   "<rml>\n<head><title>td-codex</title>\n"
                   "<link type=\"text/rcss\" rel=\"stylesheet\" href=\"uikit.rcss\"/>\n"
                   "<link type=\"text/rcss\" rel=\"stylesheet\" href=\"theme.rcss\"/>\n"
                   "</head>\n<body>\n<div class=\"scrim\">\n"
                   "  <div class=\"panel codex\">\n"
                   "    <div class=\"title\">{{tr:td.codex.title}}</div>\n"
                   "    <div id=\"codex-sum\" class=\"line\">收集 0/" +
                       std::to_string(kCodexCatalog) + "</div>\n"
                   "    <div id=\"codex-list\" class=\"codex-list\" "
                   "data-template=\"codexrow\">\n"
                   "      <ui-template data-name=\"codexrow\">\n"
                   "        <div class=\"crow {{lock}}\"><img data-field=\"icon\"/>"
                   "<span data-field=\"name\"/><span class=\"cnt\" "
                   "data-field=\"count\"/></div>\n"
                   "      </ui-template>\n"
                   "    </div>\n"
                   "    <button id=\"btn-codex-close\" class=\"btn-td\" "
                   "data-event=\"codex-close\">{{tr:td.codex.close}}</button>\n"
                   "  </div>\n"
                   "</div>\n</body>\n</rml>\n"))
        return false;

    // 胜利/失败屏：scrim + 面板 + 标题 + 统计行（td-line 由 C# SetText 回填）
    const char* const kEndShell =
        "<rml>\n<head><title>%s</title>\n"
        "<link type=\"text/rcss\" rel=\"stylesheet\" href=\"uikit.rcss\"/>\n"
                   "<link type=\"text/rcss\" rel=\"stylesheet\" href=\"theme.rcss\"/>\n"
        "</head>\n<body>\n<div class=\"scrim\">\n  <div class=\"panel\">\n"
        "    <div class=\"title\">%s</div>\n"
        "    <div id=\"td-line\" class=\"line\">-</div>\n"
        "  </div>\n</div>\n</body>\n</rml>\n";
    {
        char buf[512];
        std::snprintf(buf, sizeof buf, kEndShell, "td-victory",
                      "{{tr:td.victory.title}}");
        if (!WriteText(ui / "td-victory.rml", buf)) return false;
        std::snprintf(buf, sizeof buf, kEndShell, "td-defeat",
                      "{{tr:td.defeat.title}}");
        if (!WriteText(ui / "td-defeat.rml", buf)) return false;
    }

    // 最小皮（M10 批③换用 UiKit：token 区 + 通用组件单源迁 uikit.rcss——
    // 本文件降为 TD 专属 overlay：.line + 顶栏/浮标/横幅/图鉴，全 var() 引
    // uikit token；⑧ 底栏格号按钮退役，浮标层/横幅/图鉴接位）。层序 = 浮标 z1 <
    // 顶栏 z2 < 横幅 z3（D-h：全画布浮标层不得吞顶栏点击）。
    std::string css = std::string(R"RCSS(/* theme.rcss — TD 专属 overlay（M10 批③：token 单源迁 uikit.rcss）
 * 本文件只留 TD 专属类（.line/td-*/pad-btn/banner/codex），零 token 定义零裸值
 *（全 var() 引 uikit.rcss token 区——换肤 = 改 uikit.rcss）；.scrim/.panel/.title
 * 由 uikit.rcss 提供。文档引用顺序：uikit.rcss 在前，本文件在后。浮标坐标按
 * 16:9 契约 dp=world（批⑧ 批文件 D-a/D-b，pos-* 由生成器从 PadCells 发射）。
 * 下方 .pos-* 追加段 = 浮标位次（48dp marker：left/top = 格心 − 24dp）。 */
.line  { display: block; font-size: var(--fs-body); color: var(--c-text);
         text-align: center; margin-top: var(--sp-2); }
/* 顶栏：波次/金币/漏怪 + 三塔型容器化选择（{{sel}} = 当前选中）+ 图鉴按钮 */
.td-top { position: absolute; display: flex; align-items: center;
          left: 0; top: 0; width: 100%; height: 44dp;
          background: var(--c-panel); border-bottom: 2dp var(--c-border);
          z-index: 2; }
.td-stat { display: block; font-size: var(--fs-body); margin: 0 var(--sp-2); }
.td-towers { display: flex; align-items: center; }
.btn-td { display: flex; align-items: center; justify-content: center;
          width: 96dp; height: 32dp; margin: 0 var(--sp-1);
          background: var(--c-panel); border: 2dp var(--c-border);
          color: var(--c-text); font-size: var(--fs-hint); text-align: center; }
.btn-td img { width: 16dp; height: 16dp; margin-right: var(--sp-1); }
.btn-td:hover  { border-color: var(--c-accent); }
.btn-td:active { border-color: var(--c-accent); background: #35507add; }
.btn-td.sel { border-color: var(--c-good); color: var(--c-good); }
/* 建造台浮标层（全画布 z1；按钮绝对定位叠在地图建造台上——条目 key 仍是
 * "gx,gy"，点击路径与 ⑦b 完全一致） */
.td-stage { position: absolute; left: 0; top: 0; width: 100%; height: 100%;
            z-index: 1; overflow: hidden; }
.pad-btn { position: absolute; display: flex; align-items: center;
           justify-content: center; width: 48dp; height: 48dp;
           background: var(--c-panel); border: 2dp var(--c-border); }
.pad-btn img { width: 24dp; height: 24dp; }
.pad-btn.free   { border-color: var(--c-accent); }
.pad-btn.built  { border-color: var(--c-good); }
.pad-btn:hover  { border-color: var(--c-good); }
.pad-btn.free span   { color: var(--c-accent); font-size: var(--fs-body); }
/* 波次横幅（D-g：class 显隐 + 120 帧自隐；静态元素零新文档） */
.banner { position: absolute; display: none; left: 0; top: 56dp; width: 100%;
          text-align: center; font-size: var(--fs-huge); color: var(--c-accent);
          z-index: 3; }
.banner.show { display: block; }
/* 图鉴屏（D-d/D-f：目录行 + env 压测合成行；滚动列表） */
.codex { width: 460dp; }
.codex-list { display: block; height: 400dp; overflow-y: auto;
              margin-top: var(--sp-2); }
.crow { display: flex; align-items: center; height: 40dp; }
.crow img { width: 24dp; height: 24dp; margin-right: var(--sp-2); }
.crow span { display: block; font-size: var(--fs-body); }
.crow .cnt { margin-left: auto; color: var(--c-good); }
.crow.locked   { color: var(--c-dim); }
.crow.unlocked { color: var(--c-text); }
)RCSS");
    char rule[96];
    for (const PadCell& p : PadCells()) {
        std::snprintf(rule, sizeof rule, ".pos-c%d-%d { left: %ddp; top: %ddp; }\n",
                      p.x, p.y, p.x * kCellPx - 8, p.y * kCellPx - 8);
        css += rule;
    }
    if (!WriteText(ui / "theme.rcss", css))
        return false;

    if (!WriteMeta(ui / "td-build.rml.meta", kBuildRml, "rml") ||
        !WriteMeta(ui / "td-victory.rml.meta", kVictoryRml, "rml") ||
        !WriteMeta(ui / "td-defeat.rml.meta", kDefeatRml, "rml") ||
        !WriteMeta(ui / "td-codex.rml.meta", kCodexRml, "rml") ||
        !WriteMeta(ui / "theme.rcss.meta", kThemeRcss, "rcss"))
        return false;
    // M10 批③：UiKit token 单源拷入（TD overlay 的 var() 依赖；.meta 随行 =
    // kit guid——与 Shared/UiKit 真源一致；缺件 = 红字断生成，不产出缺件模板）
    {
        const fs::path kit = fs::path(LEMON_TEMPLATE_DIR) / "Shared" / "UiKit";
        std::error_code e2;
        fs::copy(kit / "uikit.rcss", ui / "uikit.rcss",
                 fs::copy_options::overwrite_existing, e2);
        fs::copy(kit / "uikit.rcss.meta", ui / "uikit.rcss.meta",
                 fs::copy_options::overwrite_existing, e2);
        if (e2 || !fs::is_regular_file(ui / "uikit.rcss", e2)) {
            std::fprintf(stderr, "[gen-td-template] UiKit source missing: %s\n",
                         kit.string().c_str());
            return false;
        }
    }
    // M10 批④：locale 表（{{tr:}} 列约定 key,text_zh,text_en——引擎单源校验；
    // zh 行 = 现役文本逐字（胜利标题波数与 kWaveCount 单源）。动态值面（波/金币/
    // 漏怪三 span/横幅/统计行）不入表——C# SetText 驱动，见批文件 D-5）
    {
        Json loc;
        loc["schemaVersion"] = 1;
        loc["name"] = "locale";
        const std::string victory =
            "胜利！" + std::to_string(kWaveCount) + " 波全清";
        loc["rows"] = Json::array({
            Json::array({"key", "text_zh", "text_en"}),
            Json::array({"td.codex.open", "图鉴", "Codex"}),
            Json::array({"td.codex.title", "图鉴", "Codex"}),
            Json::array({"td.codex.close", "关闭", "Close"}),
            Json::array({"td.defeat.title", "基地陷落", "Base Destroyed"}),
            Json::array({"td.victory.title", victory,
                         "Victory! All waves cleared"}),
        });
        std::error_code e3;
        fs::create_directories(assets / "tables", e3); // 小写 = vs 既有 tracked 约定
        if (e3) return false;
        if (!WriteText(assets / "tables" / "locale.tab", loc.dump(2) + "\n"))
            return false;
        if (!WriteMeta(assets / "tables" / "locale.tab.meta", kLocaleTab, "table"))
            return false;
    }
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
    doc["schemaVersion"] = 3;
    doc["entities"] = std::move(entities);
    // M12 批③（ADR-027 S2）：场景 v3 tilemap = layers[]；同内容单层 Ground，
    // order −32768（旧 v2 档迁移后同形——重生成逐字节同源判据仍成立）。
    doc["tilemap"] = Json{
        {"w", kMapW}, {"h", kMapH}, {"cell", kCellPx},
        {"layers", Json::array({Json{{"id", 1},
                                     {"name", "Ground"},
                                     {"tileset", Hex(kTileset)},
                                     {"order", -32768},
                                     {"collision", true},
                                     {"enabled", true},
                                     {"tiles", ecs::TilemapCodec::Encode(BuildTiles())}}})}};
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
        "    internal const int Waves = " + std::to_string(kWaveCount) + ";\n" +
        "    internal const int CodexCatalog = " + std::to_string(kCodexCatalog) +
        ";\n" +
        "    internal const int CodexStress = " + std::to_string(kCodexStressRows) +
        ";\n" +
        "    internal const int CollectedTypes = " + std::to_string(kCollectedTypes) +
        ";\n" +
        "    internal const int BannerFrames = " + std::to_string(kBannerFrames) +
        ";\n\n" + R"CS(    internal const string BuildDoc = "Assets/UI/td-build.rml";
    internal const string VictoryDoc = "Assets/UI/td-victory.rml";
    internal const string DefeatDoc = "Assets/UI/td-defeat.rml";
    internal const string CodexDoc = "Assets/UI/td-codex.rml";
    internal const string ColKey = ")CS" + kTdColKey + "\";\n" +
        "    internal const string PngPad = \"" + Hex(kPadPng) + "\";\n" +
        "    internal const string PngMob = \"" + Hex(kMobPng) + "\";\n" +
        "    internal const string PngArrow = \"" + Hex(kTowerArrowPng) + "\";\n" +
        "    internal const string PngCannon = \"" + Hex(kTowerCannonPng) + "\";\n" +
        "    internal const string PngSlow = \"" + Hex(kTowerSlowPng) + "\";\n" +
        "    internal const string PngMedal = \"" + Hex(kMedalPng) + "\";\n" +
        "}\n\n" + R"CS(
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
    // ⑧ 图鉴目录（id → [png, 名]）：3 塔型 + mob + medal（= TdConst.CodexCatalog
    // 对账；png = 生成器注入的 16hex，SetItems img 字段 → "guid:" 协议）。
    static readonly string[][] Catalog = {
        new[] { "tower-arrow", TdConst.PngArrow, "箭塔" },
        new[] { "tower-cannon", TdConst.PngCannon, "炮塔" },
        new[] { "tower-slow", TdConst.PngSlow, "缓塔" },
        new[] { "mob", TdConst.PngMob, "怪" },
        new[] { "medal", TdConst.PngMedal, "通关徽记" },
    };

    // —— 运行态 ——
    uint gold, earned, spent;
    int wavesStarted;
    bool ended;
    string sel = "arrow";
    readonly Dictionary<string, string> built = new(); // cell → 塔型（⑧ 浮标图标）
    readonly List<string> pads = new(); // "gx,gy"（Start 扫 tile==2 建造台瓦）
    readonly Dictionary<string, int[]> col = new(); // ⑧ 收集态 id → [state, count]
    int bannerHideAt = -1;                          // ⑧ 横幅自隐帧窗

    protected override void Start()
    {
        TdState.Reset();
        if (gameObject.TryGetComponent<Inventory>(out var inv)) gold = inv.Gold;
        for (int y = 0; y < Tilemap.Height; y++)
            for (int x = 0; x < Tilemap.Width; x++)
                if (Tilemap.GetTile(x, y) == 2) pads.Add(x + "," + y);
        LoadCol();
        UI.Events.Subscribe(OnUi);
        Subscribe(GameEvent.WaveStart, OnWaveStart);
        Subscribe(GameEvent.Death, OnDeath);
        UI.Show(TdConst.BuildDoc);
        RefreshPads();
        RefreshTowers();
        RefreshHud();
        UI.Apply();
        Console.Error.WriteLine(
            "[td] ready waves=10 map=40x24 tiles=3 towers=6 => OK");
    }

    protected override void OnDestroy() => UI.Events.Unsubscribe(OnUi);

    // ⑧ 收集回读（D-e）：Start 读 Meta col.*（跨局 = 编辑器 ExitPlay 落盘 →
    // EnterPlay 载入的磁盘往返）+ RtUi 镜像单点写（回读快照语义——本局后续
    // 击杀不回写镜像，smoke 第二局读到的恒 = 上一局终态对账值）。
    void LoadCol()
    {
        foreach (string[] e in Catalog) {
            string s = Save.GetString("col." + e[0] + ".state", Save.Chan.Meta);
            if (s == null) continue;
            string c = Save.GetString("col." + e[0] + ".count", Save.Chan.Meta);
            col[e[0]] = new int[2] { int.Parse(s), c != null ? int.Parse(c) : 0 };
        }
        int types = ColTypes(), kills = 0, towers = 0, medal = 0;
        if (col.TryGetValue("mob", out var mv)) kills = mv[1];
        foreach (string id in new[] { "tower-arrow", "tower-cannon", "tower-slow" })
            if (col.TryGetValue(id, out var tv) && tv[0] > 0) towers++;
        if (col.TryGetValue("medal", out var dv) && dv[0] > 0) medal = 1;
        Ui.Set(TdConst.ColKey, "m" + kills + " t" + towers + " v" + medal,
               (float)types);
    }

    // ⑧ 收集写通（06 §10 键约定）：逐事件写 state/count，End 收官 Flush。
    void ColBump(string id)
    {
        if (!col.TryGetValue(id, out var v)) v = new int[2];
        v[0] = 1;
        v[1]++;
        col[id] = v;
        Save.SetString("col." + id + ".state", "1", Save.Chan.Meta);
        Save.SetString("col." + id + ".count", v[1].ToString(), Save.Chan.Meta);
    }

    int ColTypes()
    {
        int n = 0;
        foreach (var kv in col) if (kv.Value[0] > 0) n++;
        return n;
    }

    void OnWaveStart(GameEventMsg m)
    {
        int n = (int)m.P0 + 1; // payload[0] = 波序号（0 起）
        if (n > wavesStarted) wavesStarted = n;
        // ⑧ 波次横幅（D-g）：逐波异值天然过去重；BannerFrames 帧自隐（Update 计窗）
        UI.SetText(TdConst.BuildDoc, "td-banner", "第 " + n + " 波来袭");
        UI.SetClass(TdConst.BuildDoc, "td-banner", "show", true);
        bannerHideAt = Time.FrameCount + TdConst.BannerFrames;
    }

    void OnDeath(GameEventMsg m)
    {
        if (ended) return;
        // 只给怪发赏金：弹体寿终也发 Death（src 无 FlowFollower）——过滤；
        // 漏怪销毁（SceneOps）不发 Death，天然不入账。
        if (!GameObject.From(m.Src).TryGetComponent<FlowFollower>(out _)) return;
        gold += TdConst.Bounty;
        earned += TdConst.Bounty;
        ColBump("mob"); // ⑧ 图鉴收集
    }

    protected override void Update()
    {
        if (ended) return;
        int alive = TdState.Alive; // 上帧末存量（批量系统本帧未跑）
        TdState.Alive = 0;         // 本帧累计窗复位（TdMobScan ForEach 累加）
        if (bannerHideAt >= 0 && Time.FrameCount >= bannerHideAt) {
            UI.SetClass(TdConst.BuildDoc, "td-banner", "show", false);
            bannerHideAt = -1;
        }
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

    // —— 输入（⑦b 摆塔 + ⑧ 选塔容器化/图鉴开关）——
    void OnUi(UiEvent e)
    {
        if (e.Kind != (byte)UiEventKind.Click || ended) return;
        if (e.EvStr == "pick") {
            string k = e.KeyStr; // "towers/<塔型>"（⑧ 容器化选择）
            int slash = k.IndexOf('/');
            if (slash < 0) return;
            string t = k.Substring(slash + 1);
            if (t != "arrow" && t != "cannon" && t != "slow") return;
            sel = t;
            RefreshTowers();
            UI.Apply();
        } else if (e.EvStr == "build") {
            string key = e.KeyStr; // "pads/gx,gy"——浮标重制后点击路径不变（D-a）
            int slash = key.IndexOf('/');
            if (slash < 0) return;
            string cell = key.Substring(slash + 1);
            if (built.ContainsKey(cell) || !pads.Contains(cell)) return;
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
            built[cell] = sel;
            ColBump("tower-" + sel); // ⑧ 图鉴收集（建成即解锁）
            RefreshPads();
            RefreshHud();
            UI.Apply();
        } else if (e.EvStr == "codex") { // ⑧ 图鉴（modal 覆盖局内屏）
            UI.Show(TdConst.CodexDoc, modal: true);
            RefillCodex();
            UI.Apply();
        } else if (e.EvStr == "codex-close") {
            UI.Hide(TdConst.CodexDoc);
            UI.Apply();
        }
    }

    void End(bool win)
    {
        ended = true;
        if (win) ColBump("medal"); // ⑧ 通关徽记（先于 Flush——跨局回读含徽记）
        Save.Flush();              // ⑧ ExitPlay 兜底落盘外的双保险（幂等，全档）
        string doc = win ? TdConst.VictoryDoc : TdConst.DefeatDoc;
        UI.Hide(TdConst.BuildDoc);
        UI.Show(doc);
        UI.SetText(doc, "td-line",
                   "波次 " + wavesStarted + "/" + TdConst.Waves +
                       "  金币 " + gold + "  漏怪 " + TdState.Leaks +
                       "  收集 " + ColTypes() + "/" + TdConst.CodexCatalog);
        UI.Apply();
        Console.Error.WriteLine(win
            ? "[td] 10 waves cleared => OK"
            : "[td] base destroyed after wave " + wavesStarted +
                  " (leaks " + TdState.Leaks + ")");
    }

    // ⑧ 浮标（D-a）：容器 = td-stage（全画布层）；条目 key = "gx,gy"（点击寻址
    // 不变）；cell/state class 占位 = 生成器 .pos-* 位次 + 建成态；icon = 空台
    // pad / 已建成塔型图。
    void RefreshPads()
    {
        var items = new List<UiItem>(pads.Count);
        foreach (string p in pads) {
            bool has = built.TryGetValue(p, out string tw);
            items.Add(new UiItem {
                Key = p,
                Fields = {
                    { "cell", "c" + p.Replace(',', '-') },
                    { "state", has ? "built" : "free" },
                    { "icon", has ? PngOf(tw) : TdConst.PngPad },
                    { "label", has ? "" : "+" },
                },
            });
        }
        UI.SetItems(TdConst.BuildDoc, "td-stage", "padbtn", items);
    }

    string PngOf(string t) => t switch {
        "arrow" => TdConst.PngArrow,
        "cannon" => TdConst.PngCannon,
        _ => TdConst.PngSlow,
    };

    // ⑧ 选塔容器化（D-c）：3 行 icon/label/sel class 占位；点击 KeyStr =
    // "towers/<塔型>"；SetItems 全量替换 = sel 态切换随重灌（无 SetClass 缓存面）。
    void RefreshTowers()
    {
        var items = new List<UiItem>(3) {
            new UiItem { Key = "arrow",
                Fields = { { "icon", TdConst.PngArrow },
                    { "label", "箭塔 " + TdConst.CostArrow },
                    { "sel", sel == "arrow" ? "sel" : "" } } },
            new UiItem { Key = "cannon",
                Fields = { { "icon", TdConst.PngCannon },
                    { "label", "炮塔 " + TdConst.CostCannon },
                    { "sel", sel == "cannon" ? "sel" : "" } } },
            new UiItem { Key = "slow",
                Fields = { { "icon", TdConst.PngSlow },
                    { "label", "缓塔 " + TdConst.CostFrost },
                    { "sel", sel == "slow" ? "sel" : "" } } },
        };
        UI.SetItems(TdConst.BuildDoc, "towers", "towerbtn", items);
    }

    // ⑧ 图鉴重灌（D-d/D-f）：目录 + env 压测合成行（LEMON_TD_CODEX_STRESS =
    // 回归专属钩子，默认 unset 零开销；行数与生成器 kCodexStressRows 对账）。
    // 500 条一次 SetItems 全量入列——arena 实耗（<64KiB 硬闸）与帧耗（≤3ms
    // 实测）的机器面载体；超限 = 通道 -1 整批丢弃 → 行数上不去 = 结构性红。
    void RefillCodex()
    {
        int stress = 0;
        string? env = Environment.GetEnvironmentVariable("LEMON_TD_CODEX_STRESS");
        if (env != null && (!int.TryParse(env, out stress) || stress < 0))
            stress = 0;
        var sw = System.Diagnostics.Stopwatch.StartNew();
        var items = new List<UiItem>(TdConst.CodexCatalog + stress);
        foreach (string[] e in Catalog) {
            bool got = col.TryGetValue(e[0], out var v) && v[0] > 0;
            items.Add(new UiItem {
                Key = e[0],
                Fields = {
                    { "icon", e[1] },
                    { "name", got ? e[2] : "？？？" },
                    { "count", got ? "×" + v[1] : "未收集" },
                    { "lock", got ? "unlocked" : "locked" },
                },
            });
        }
        for (int i = 0; i < stress; i++)
            items.Add(new UiItem {
                Key = "stress-" + i,
                Fields = {
                    { "icon", TdConst.PngMob },
                    { "name", "压测条目 " + i },
                    { "count", "×" + i },
                    { "lock", "unlocked" },
                },
            });
        UI.SetItems(TdConst.CodexDoc, "codex-list", "codexrow", items);
        UI.SetText(TdConst.CodexDoc, "codex-sum",
                   "收集 " + ColTypes() + "/" + TdConst.CodexCatalog);
        UI.Apply();
        sw.Stop();
        if (stress > 0)
            Console.Error.WriteLine("[td] codex rows=" + items.Count +
                " enc_us=" +
                (sw.Elapsed.TotalMilliseconds * 1000.0).ToString("F0") + " => OK");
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
                   "  \"entryScene\": \"Scenes/TowerDefense.scene\",\n"
                   "  \"viewport\": { \"width\": 1280, \"height\": 720, \"stretch\": \"keep\" }\n}\n"))
        return false;

    if (!WriteText(root / "README.md",
                   R"MD(# tower-defense 模板（M9 批⑦/⑧）

程序化生成的 40×24 单层 tilemap 塔防：S 形通道（三道竖墙交替门洞）+ 固定建造
台瓦 + 10 波 WaveDirector + 基地 NavGoal + 6 座预摆塔 + 三塔型 prefab + 摆塔/
经济/胜负闭环（⑦b）+ 建造栏浮标/波次横幅/图鉴收集（⑧）。

- 入口场景 `Scenes/TowerDefense.scene`（无菜单，直接进战斗）。
- 玩法：漏怪扣基地血（基地破 = 败）；塔击杀得金币；地图浮标（建造台上的 48dp
  按钮）选格摆塔，顶栏三塔型按钮切换（三塔型：箭塔 )MD" +
                       std::to_string(kCostArrow) + " / 炮塔 " +
                       std::to_string(kCostCannon) + " / 缓塔 " +
                       std::to_string(kCostSlow) +
                       R"MD(）；第 10 波清空 = 胜。浮标坐标按 **16:9 视口** 契约
  （UI dp = world px，`halfHeight=360` 固定相机）；非 16:9 视口下视口外建造台
  的浮标不可及（投影仍正确，X 随 aspect 平移）。
- 图鉴（⑧）：顶栏「图鉴」按钮开模态屏；目录 = 3 塔型 + 怪 + 通关徽记，建成/
  击杀/通关即解锁并计数；收集落 `Save.Chan.Meta`（`col.<id>.state/count`，
  06 §10 键约定），跨局回读（ExitPlay 落盘 → 下一局 Start 载入）。
- 回归压测钩子（⑧）：env `LEMON_TD_CODEX_STRESS=500` = 图鉴重灌追加 500 条
  合成行（08 随迁判据「500 条 ADR-008 预算内」真 DOM 场；arena 64KiB/帧上限，
  超限整批丢弃 = 行数上不去即红；目录 5 + 合成 500 = 505 行）。unset 时图鉴
  恒 5 条目录，零开销。
- 素材全部程序化 16×16 PNG（D10 hermetic），`.tileset` 三瓦：地面/墙/建造台。
- 脚本域 `Assets/Scripts/`：`TdFlow`（流程/摆塔/经济/图鉴）+ `TdBaseScan`/
  `TdMobScan` 批量系统（基地发现/到达判定——引擎侧无到达信号，脚本补齐）。
- 机器面：进 Play 打 `[td] ready ... => OK`；10 波全清打 `[td] 10 waves cleared
  => OK`；压测局图鉴另打 `[td] codex rows=505 enc_us=... => OK`；`--smoke-td`
  无头自动摆塔通关 + 图鉴/回读/横幅断言进回归链。
- 重生成：`lemon-editor --gen-td-template <dir>`，与 `Templates/tower-defense/`
  逐字节同源（回归链 diff -r 步钉板）。
)MD"))
        return false;

    std::printf("[gen-td-template] OK -> %s\n", root.c_str());
    return true;
}

} // namespace lemon::editor
