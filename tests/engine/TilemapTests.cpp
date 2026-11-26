// Lemon 引擎单测 — TilemapTests — M9 批①：Tilemap 数据面（ADR-021 S2/S3）
// 域（T1 RLE：黄金向量冻结字母表 / 往返不动点 / 坏数据族拒载 / maxVal 值域 /
// 宽容形；T2 数据：维度钳 / Scene 持有替换清空；T3 档案：段 roundtrip / 替换
// 语义 / 坏段拒载 / Staged 承载 / 异步同步孪生）。T4 续接哈希钉板（批文件 §4）。
#include "TestFramework.h"

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "Components/CoreComponents.h"
#include "Components/BehaviorComponents.h"
#include "Assets/AssetTypes.h"
#include "Assets/PlayCaches.h" // 批②：ResolveTilemap
#include "Assets/TilesetAsset.h"
#include "Core/Process.h"
#include "ECS/AutotileRule.h"
#include "ECS/ComponentRegistry.h" // 批⑤：组件登记/hashWhenEmpty 闸
#include "ECS/NavField.h" // 批⑤：流场建场/采样
#include "ECS/Scene.h"
#include "ECS/SceneMembership.h"
#include "ECS/StateHash.h"
#include "ECS/TilemapAutotile.h"
#include "ECS/World.h"
#include "Serialization/SceneArchive.h"
#include "Serialization/TilemapCodec.h"

using namespace lemon::ecs;
using lemon::Vec2; // 批⑤：流场方向断言（lemon::Vec2 别名，ADL 不覆盖类型名）

namespace {

/// 解码阴例共核：拒载 + out 清空（无 partial 契约）
void ExpectReject(std::string_view text, size_t len, uint32_t maxVal, const char* what) {
    std::vector<uint32_t> out;
    Expect(!TilemapCodec::Decode(text, len, maxVal, out), what);
    Expect(out.empty(), "reject leaves out empty");
}

void TestRleGoldenVectors() {
    // 字母表冻结（ADR-021 S2：十进制 次数x值; 单例省 1x）——期望串漂移即红线
    Expect(TilemapCodec::Encode(std::vector<uint32_t>{0, 0, 0, 1, 2}) == "3x0;1;2",
           "golden: mixed runs");
    Expect(TilemapCodec::Encode(std::vector<uint32_t>{5}) == "5", "golden: singleton");
    Expect(TilemapCodec::Encode(std::vector<uint32_t>{7, 7, 7, 7}) == "4x7",
           "golden: single run");
    Expect(TilemapCodec::Encode(std::vector<uint32_t>{0, 1, 0, 1}) == "0;1;0;1",
           "golden: alternating");
    Expect(TilemapCodec::Encode(std::vector<uint32_t>{}) == "", "golden: empty grid");
    Expect(TilemapCodec::Encode(std::vector<uint32_t>{4294967295u, 4294967295u}) ==
               "2x4294967295",
           "golden: u32 max value");

    // 黄金串回解逐值等值
    std::vector<uint32_t> out;
    Expect(TilemapCodec::Decode("3x0;1;2", 5, UINT32_MAX, out), "golden decode ok");
    Expect(out == std::vector<uint32_t>({0, 0, 0, 1, 2}), "golden decode values");
    Expect(TilemapCodec::Decode("5", 1, UINT32_MAX, out), "singleton decode ok");
    Expect(out == std::vector<uint32_t>({5}), "singleton decode values");
    Expect(TilemapCodec::Decode("2x4294967295", 2, UINT32_MAX, out), "u32 max decode ok");
    Expect(out == std::vector<uint32_t>({4294967295u, 4294967295u}), "u32 max decode values");
}

void TestRleRoundtrip() {
    // 确定性图样（无 RNG——L15 随机纪律）：64 长游程 × 64 段 + 交替尾
    std::vector<uint32_t> grid;
    grid.reserve(4096 + 32);
    for (int i = 0; i < 4096; ++i) grid.push_back((uint32_t)((i / 64) % 3));
    for (int i = 0; i < 32; ++i) grid.push_back((uint32_t)(i % 2));

    const std::string enc = TilemapCodec::Encode(grid);
    std::vector<uint32_t> back;
    Expect(TilemapCodec::Decode(enc, grid.size(), UINT32_MAX, back), "roundtrip decode ok");
    Expect(back == grid, "roundtrip values equal");
    Expect(TilemapCodec::Encode(back) == enc, "roundtrip encode fixed point");

    // 大游程计数（>255，非 u16 域）
    std::vector<uint32_t> big(4096, 9);
    Expect(TilemapCodec::Encode(big) == "4096x9", "big run count encoding");
    Expect(TilemapCodec::Decode("4096x9", 4096, UINT32_MAX, back), "big run decode ok");
    Expect(back == big, "big run values");

    // 同网格异编码等值（D-①d 哈希面 = 状态基的前置钉板）
    std::vector<uint32_t> a, b;
    Expect(TilemapCodec::Decode("1x5", 1, UINT32_MAX, a), "explicit singleton accepted");
    Expect(TilemapCodec::Decode("5", 1, UINT32_MAX, b), "canonical singleton accepted");
    Expect(a == b, "explicit vs canonical decode equal");
    Expect(TilemapCodec::Encode(a) == "5", "canonical form omits 1x");
    Expect(TilemapCodec::Decode("007;0007", 2, UINT32_MAX, a), "leading zeros accepted");
    Expect(a == std::vector<uint32_t>({7, 7}), "leading zeros values");
}

void TestRleRejectFamily() {
    ExpectReject("", 1, UINT32_MAX, "reject: empty text");
    ExpectReject("1", 0, UINT32_MAX, "reject: zero expectedLen");
    ExpectReject("abc", 3, UINT32_MAX, "reject: non-digit");
    ExpectReject("-1", 1, UINT32_MAX, "reject: negative");
    ExpectReject("1;-2", 2, UINT32_MAX, "reject: negative in run");
    ExpectReject("1.5", 1, UINT32_MAX, "reject: dot");
    ExpectReject("1 2", 2, UINT32_MAX, "reject: space");
    ExpectReject("1x", 1, UINT32_MAX, "reject: missing value after x");
    ExpectReject("x5", 1, UINT32_MAX, "reject: missing count before x");
    ExpectReject("2x3x4", 6, UINT32_MAX, "reject: double x");
    ExpectReject("1;;2", 3, UINT32_MAX, "reject: empty run");
    ExpectReject(";1", 1, UINT32_MAX, "reject: leading separator");
    ExpectReject("1;", 1, UINT32_MAX, "reject: trailing separator");
    ExpectReject("0x5", 5, UINT32_MAX, "reject: zero count");
    ExpectReject("1x5;0x3", 6, UINT32_MAX, "reject: zero count second run");
    ExpectReject("3x0;1", 5, UINT32_MAX, "reject: length short");
    ExpectReject("3x0;1;2;3", 4, UINT32_MAX, "reject: length long (early cap)");
    ExpectReject("99999999999999999999x1", 1, UINT32_MAX, "reject: count overflow");
    ExpectReject("1x4294967296", 1, UINT32_MAX, "reject: value over u32");
    ExpectReject("4294967296", 1, UINT32_MAX, "reject: singleton over u32");
    // 计数超剩余即拒（不等展开完——分配炸弹防线）
    ExpectReject("2x0;99999999x1", 4, UINT32_MAX, "reject: count exceeds remaining");
}

void TestRleMaxVal() {
    std::vector<uint32_t> out;
    Expect(!TilemapCodec::Decode("5", 1, 4, out), "maxVal: singleton over");
    Expect(out.empty(), "maxVal: over leaves empty");
    Expect(TilemapCodec::Decode("2x5", 2, 5, out), "maxVal: boundary equal ok");
    Expect(out == std::vector<uint32_t>({5, 5}), "maxVal: boundary values");
    Expect(!TilemapCodec::Decode("1;2;3", 3, 2, out), "maxVal: late run over");
    Expect(out.empty(), "maxVal: late over clears partial");
    Expect(TilemapCodec::Decode("0;0;0", 3, 0, out), "maxVal: zero tiles domain");
    Expect(out == std::vector<uint32_t>({0, 0, 0}), "maxVal: zero domain values");
}

void TestTilemapDims() {
    // 维度钳单源（D-①f：w,h ∈ [1,1024]，cell ∈ [1,256]）
    Expect(TilemapData::ValidDims(1, 1, 1), "dims: minimal ok");
    Expect(TilemapData::ValidDims(1024, 1024, 256), "dims: upper bound ok");
    Expect(TilemapData::ValidDims(40, 24, 32), "dims: TD map ok");
    Expect(!TilemapData::ValidDims(0, 1, 32), "dims: zero w rejected");
    Expect(!TilemapData::ValidDims(1, 0, 32), "dims: zero h rejected");
    Expect(!TilemapData::ValidDims(1, 1, 0), "dims: zero cell rejected");
    Expect(!TilemapData::ValidDims(1025, 1, 32), "dims: w over clamped");
    Expect(!TilemapData::ValidDims(1, 1025, 32), "dims: h over clamped");
    Expect(!TilemapData::ValidDims(1, 1, 257), "dims: cell over clamped");
}

void TestSceneTilemapHolder() {
    Scene s("tilemap-holder");
    Expect(!s.HasTilemap(), "scene: default no tilemap");
    Expect(s.Tilemap() == nullptr, "scene: default getter null");

    auto tm = std::make_unique<TilemapData>();
    tm->w = 4;
    tm->h = 3;
    tm->cell = 32;
    tm->tilesetGuid = 123;
    tm->tiles.assign(12, 7);
    s.SetTilemap(std::move(tm));
    Expect(s.HasTilemap(), "scene: set -> has");
    Expect(s.Tilemap()->w == 4 && s.Tilemap()->tiles.size() == 12, "scene: values land");
    Expect(s.Tilemap()->tilesetGuid == 123, "scene: guid lands");

    // Set = 全量替换（D-①a 替换语义的持有层前置钉板）
    auto tm2 = std::make_unique<TilemapData>();
    tm2->w = 2;
    tm2->h = 2;
    tm2->cell = 16;
    tm2->tiles.assign(4, 0);
    s.SetTilemap(std::move(tm2));
    Expect(s.Tilemap()->w == 2 && s.Tilemap()->tiles.size() == 4, "scene: set replaces");

    s.ClearTilemap();
    Expect(!s.HasTilemap() && s.Tilemap() == nullptr, "scene: clear -> empty state");
}

/// 造含/不含 tilemap 的场景档（Save 产文本——规避手写档格式漂移，MakeSceneText 先例）
std::string MakeTilemapSceneText(const char* name, bool withTilemap) {
    World w;
    Scene& s = w.CreateScene(name);
    Entity e = s.Create();
    s.Emplace<Transform2D>(e, Transform2D{{10.0f, 20.0f}});
    if (withTilemap) {
        auto tm = std::make_unique<TilemapData>();
        tm->w = 4;
        tm->h = 3;
        tm->cell = 32;
        tm->tilesetGuid = 0x0123456789abcdefull;
        tm->tiles = {0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5};
        s.SetTilemap(std::move(tm));
    }
    return SceneArchive::Save(s);
}

/// 手写坏段夹具（结构控制需要，不走 Save）
std::string TilemapSegDoc(const char* segJson) {
    return std::string("{\"schemaVersion\":2,\"name\":\"t\",\"entities\":[],\"tilemap\":") +
           segJson + "}";
}

void TestTilemapArchiveRoundtrip() {
    const std::string text = MakeTilemapSceneText("Arena", true);
    World w;
    Scene& s = w.CreateScene("load");
    Expect(SceneArchive::Load(s, text), "roundtrip: load ok");
    Expect(s.HasTilemap(), "roundtrip: tilemap present");
    Expect(s.Tilemap()->w == 4 && s.Tilemap()->h == 3 && s.Tilemap()->cell == 32,
           "roundtrip: dims land");
    Expect(s.Tilemap()->tilesetGuid == 0x0123456789abcdefull, "roundtrip: guid land");
    Expect(s.Tilemap()->tiles == std::vector<uint32_t>({0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5}),
           "roundtrip: tiles land");
    Expect(SceneArchive::Save(s) == text, "roundtrip: Save->Load->Save byte fixed point");

    // 无网格档：Save 输出无 tilemap 键（旧档逐位不变的结构性保证）
    const std::string bare = MakeTilemapSceneText("Bare", false);
    Expect(bare.find("tilemap") == std::string::npos, "bare doc: no tilemap key");
    Scene& s2 = w.CreateScene("bare");
    Expect(SceneArchive::Load(s2, bare) && !s2.HasTilemap(), "bare doc: loads tilemap-free");
}

void TestTilemapReplaceSemantics() {
    World w;
    Scene& s = w.CreateScene("run");
    Expect(SceneArchive::Load(s, MakeTilemapSceneText("A", true)), "replace: initial load");
    Expect(s.HasTilemap(), "replace: initial has grid");

    // Load 无段档 = 清旧图（D-①a：tilemap 是世界状态，档是其完整定义）
    Expect(SceneArchive::Load(s, MakeTilemapSceneText("B", false)), "replace: load bare");
    Expect(!s.HasTilemap(), "replace: load bare clears old grid");

    // BuildInto 替换（同步换场路径）：有段覆写
    Expect(SceneArchive::BuildInto(s, MakeTilemapSceneText("C", true)), "replace: build into grid");
    Expect(s.HasTilemap() && s.Tilemap()->w == 4, "replace: build into lands grid");
    // BuildInto 无段 = 清空（刻意不对称于 name 的档含才覆写）
    Expect(SceneArchive::BuildInto(s, MakeTilemapSceneText("D", false)), "replace: build into bare");
    Expect(!s.HasTilemap(), "replace: build into bare clears");
}

void TestTilemapBadSeg() {
    World w;
    Scene& s = w.CreateScene("bad");
    const char* good = "{\"w\":2,\"h\":2,\"cell\":32,\"tileset\":\"0123456789abcdef\",\"tiles\":\"4x0\"}";
    Expect(SceneArchive::Load(s, TilemapSegDoc(good)), "badseg: good segment loads");
    Expect(s.HasTilemap() && s.Tilemap()->tiles == std::vector<uint32_t>(4, 0),
           "badseg: good values");

    const char* bad[] = {
        "5",                                            // 非对象
        "{\"h\":2,\"cell\":32,\"tileset\":\"0123456789abcdef\",\"tiles\":\"4x0\"}", // 缺 w
        "{\"w\":\"2\",\"h\":2,\"cell\":32,\"tileset\":\"0123456789abcdef\",\"tiles\":\"4x0\"}", // w 字符串
        "{\"w\":2.5,\"h\":2,\"cell\":32,\"tileset\":\"0123456789abcdef\",\"tiles\":\"4x0\"}", // w 浮点
        "{\"w\":1025,\"h\":2,\"cell\":32,\"tileset\":\"0123456789abcdef\",\"tiles\":\"2050x0\"}", // 维度越钳
        "{\"w\":2,\"h\":2,\"cell\":0,\"tileset\":\"0123456789abcdef\",\"tiles\":\"4x0\"}", // cell 0
        "{\"w\":2,\"h\":2,\"cell\":32,\"tiles\":\"4x0\"}", // 缺 tileset
        "{\"w\":2,\"h\":2,\"cell\":32,\"tileset\":\"zzzzzzzzzzzzzzzz\",\"tiles\":\"4x0\"}", // guid 非 hex
        "{\"w\":2,\"h\":2,\"cell\":32,\"tileset\":\"0123\",\"tiles\":\"4x0\"}", // guid 短串
        "{\"w\":2,\"h\":2,\"cell\":32,\"tileset\":\"0000000000000000\",\"tiles\":\"4x0\"}", // guid 0
        "{\"w\":2,\"h\":2,\"cell\":32,\"tileset\":\"0123456789abcdef\"}", // 缺 tiles
        "{\"w\":2,\"h\":2,\"cell\":32,\"tileset\":\"0123456789abcdef\",\"tiles\":5}", // tiles 非串
        "{\"w\":2,\"h\":2,\"cell\":32,\"tileset\":\"0123456789abcdef\",\"tiles\":\"3x0\"}", // 长度 mismatch
        "{\"w\":2,\"h\":2,\"cell\":32,\"tileset\":\"0123456789abcdef\",\"tiles\":\"abc\"}", // 坏游程
    };
    for (const char* seg : bad) {
        Expect(!SceneArchive::Load(s, TilemapSegDoc(seg)), "badseg: rejected");
        Expect(!s.HasTilemap() || s.Tilemap()->w == 2, "badseg: failed load leaves prior state");
    }
    // ValidateParse 预检同链（换场原子性：坏段清场前响亮取消）
    Expect(SceneArchive::ValidateParse(TilemapSegDoc(good)), "badseg: validate good");
    Expect(!SceneArchive::ValidateParse(TilemapSegDoc(bad[13])), "badseg: validate bad");
    // 告警活性（SetLogSink 捕获先例）：坏段拒载恰一条 tilemap 告警
    int warns = 0;
    auto sink = [](lemon::LogLevel lv, const char* msg, void* ud) {
        if (lv == lemon::LogLevel::Warn && std::strstr(msg, "tilemap") != nullptr)
            ++*static_cast<int*>(ud);
    };
    lemon::SetLogSink(sink, &warns);
    Expect(!SceneArchive::Load(s, TilemapSegDoc(bad[13])), "badseg: warn-case load rejected");
    lemon::SetLogSink(nullptr, nullptr);
    Expect(warns == 1, "badseg: exactly one tilemap warning");
}

void TestTilemapStaged() {
    auto st = StagedSceneBuild::Parse(MakeTilemapSceneText("S", true));
    Expect(st != nullptr && st->HasTilemap(), "staged: parse carries tilemap");
    Expect(st->Tilemap().w == 4 && st->Tilemap().tiles.size() == 12, "staged: values decoded");

    World w;
    Scene& staging = w.CreateScene("staging");
    while (!st->CreateSlots(staging, 4)) {}
    while (!st->DecodeEntities(staging, 4)) {}
    while (!st->ReleaseDocChunk(1)) {}
    // L25 同款：doc 释放后 tilemap 访问器存活（独立持有）
    Expect(st->HasTilemap() && st->Tilemap().tiles.size() == 12,
           "staged: tilemap survives doc release");
    Expect(st->EntityCount() == 1, "staged: ledger fallback after release");

    auto st2 = StagedSceneBuild::Parse(MakeTilemapSceneText("S", false));
    Expect(st2 != nullptr && !st2->HasTilemap(), "staged: bare doc has no tilemap");
    Expect(StagedSceneBuild::Parse(TilemapSegDoc("{\"w\":2}")) == nullptr,
           "staged: bad seg fails parse chain");
}

void TestTilemapStateHash() {
    // 四钉板（批文件 §4）：空态零漂移 / 有则分歧 / 移除复原 / 异编码等值
    World w;
    Scene& s = w.CreateScene("hash");
    Entity e = s.Create();
    s.Emplace<Transform2D>(e, Transform2D{{1.0f, 2.0f}});
    const uint64_t base = ComputeStateHash(s);

    auto tm = std::make_unique<TilemapData>();
    tm->w = 2;
    tm->h = 2;
    tm->cell = 32;
    tm->tilesetGuid = 99;
    tm->tiles = {0, 1, 2, 3};
    s.SetTilemap(std::move(tm));
    const uint64_t withGrid = ComputeStateHash(s);
    Expect(withGrid != base, "hash: tilemap contributes (diverges)");

    s.ClearTilemap();
    Expect(ComputeStateHash(s) == base, "hash: removal restores baseline (empty = zero bytes)");

    // 同网格异 RLE 编码 → 等哈希（D-①d 状态基：哈希面 = 展开 tiles 非串）
    const std::string docA = TilemapSegDoc(
        "{\"w\":2,\"h\":2,\"cell\":32,\"tileset\":\"0123456789abcdef\",\"tiles\":\"0;1;2;3\"}");
    const std::string docB = TilemapSegDoc(
        "{\"w\":2,\"h\":2,\"cell\":32,\"tileset\":\"0123456789abcdef\",\"tiles\":\"1x0;1x1;1x2;1x3\"}");
    World w2;
    Scene& sa = w2.CreateScene("a");
    Scene& sb = w2.CreateScene("b");
    Expect(SceneArchive::Load(sa, docA) && SceneArchive::Load(sb, docB),
           "hash: both encodings load");
    Expect(ComputeStateHash(sa) == ComputeStateHash(sb),
           "hash: same grid different RLE equal");

    // 字段敏感性：tiles 值 / guid / 维度各动一处即分歧
    const uint64_t h0 = ComputeStateHash(sa);
    sa.Tilemap()->tiles[0] = 9;
    Expect(ComputeStateHash(sa) != h0, "hash: tile value sensitive");
    sa.Tilemap()->tiles[0] = 0;
    sa.Tilemap()->tilesetGuid += 1;
    Expect(ComputeStateHash(sa) != h0, "hash: guid sensitive");
    sa.Tilemap()->tilesetGuid -= 1;
    sa.Tilemap()->cell += 1;
    Expect(ComputeStateHash(sa) != h0, "hash: cell sensitive");
}

void TestTilesetParse() {
    using lemon::assets::ParseTilesetJson;
    // 合法夹具（maskToTile = 47 类规则生成的 256 项；值全指向 autotile 组瓦 0）
    std::vector<uint32_t> canonical(lemon::ecs::kAutotileVariantCount, 0);
    const auto table = lemon::ecs::BuildAutotileTable(canonical);
    std::string mask = "[";
    for (size_t i = 0; i < table.size(); ++i) {
        if (i) mask += ",";
        mask += std::to_string(table[i]);
    }
    mask += "]";
    const std::string good =
        "{\"schemaVersion\":1,\"name\":\"ground\",\"cell\":[32,32],"
        "\"tiles\":[{\"sprite\":\"0123456789abcdef\",\"solid\":false,\"group\":1},"
        "{\"sprite\":\"fedcba9876543210\",\"solid\":true,\"group\":1}],"
        "\"autotile\":{\"group\":1,\"maskToTile\":" + mask + "}}";
    const auto d = ParseTilesetJson(good);
    Expect(d.ok && d.error.empty(), "tileset: good parses");
    Expect(d.name == "ground" && d.cellW == 32 && d.cellH == 32, "tileset: name/cell land");
    Expect(d.tiles.size() == 2, "tileset: tiles count");
    Expect(d.tiles[0].spriteGuid == 0x0123456789abcdefull && !d.tiles[0].solid &&
               d.tiles[0].group == 1,
           "tileset: tile0 fields");
    Expect(d.tiles[1].spriteGuid == 0xfedcba9876543210ull && d.tiles[1].solid,
           "tileset: tile1 solid");
    Expect(d.hasAutotile && d.autotileGroup == 1 && d.maskToTile.size() == 256 &&
               d.maskToTile[255] == 0,
           "tileset: autotile table");

    // autotile 可缺 = 纯手动瓦片集；solid/group 缺省默认
    const auto manual = ParseTilesetJson(
        "{\"schemaVersion\":1,\"cell\":[16,16],\"tiles\":[{\"sprite\":\"0123456789abcdef\"}]}");
    Expect(manual.ok && !manual.hasAutotile, "tileset: autotile optional");
    Expect(manual.tiles[0].solid == false && manual.tiles[0].group == 0,
           "tileset: solid/group defaults");
    Expect(!manual.hasEmpty, "tileset: empty absent = no empty tile");
    // 批④：empty 增量键（擦除落点）合法解析
    const auto withEmpty = ParseTilesetJson(
        "{\"schemaVersion\":1,\"cell\":[16,16],\"tiles\":["
        "{\"sprite\":\"0123456789abcdef\"},{\"sprite\":\"fedcba9876543210\"}],"
        "\"empty\":1}");
    Expect(withEmpty.ok && withEmpty.hasEmpty && withEmpty.emptyTile == 1,
           "tileset: empty index parses");
    Expect(!ParseTilesetJson(
                "{\"schemaVersion\":1,\"cell\":[16,16],\"tiles\":["
                "{\"sprite\":\"0123456789abcdef\"}],\"empty\":1}")
                .ok,
           "tileset: empty out of range rejected");
    // 批④：序列化 roundtrip（solid 翻转 / empty 保留 / 表逐项一致）
    const std::string ser = lemon::assets::SerializeTilesetJson(d);
    const auto d2 = ParseTilesetJson(ser);
    Expect(d2.ok && d2.name == d.name && d2.cellW == d.cellW && d2.cellH == d.cellH &&
               d2.tiles.size() == d.tiles.size() &&
               d2.tiles[0].spriteGuid == d.tiles[0].spriteGuid &&
               d2.tiles[1].solid == d.tiles[1].solid &&
               d2.hasAutotile && d2.autotileGroup == d.autotileGroup &&
               d2.maskToTile == d.maskToTile && !d2.hasEmpty,
           "tileset: serialize roundtrip preserves fields");
    auto flipped = d;
    flipped.tiles[0].solid = true;
    flipped.hasEmpty = true;
    flipped.emptyTile = 1;
    const auto d3 = ParseTilesetJson(lemon::assets::SerializeTilesetJson(flipped));
    Expect(d3.ok && d3.tiles[0].solid && d3.hasEmpty && d3.emptyTile == 1,
           "tileset: serialize solid flip + empty roundtrip");
    lemon::assets::TilesetData badSer;
    Expect(lemon::assets::SerializeTilesetJson(badSer).empty(),
           "tileset: serialize refuses !ok data");
    // M9 S2：AppendTile（编辑器「添加瓦片」通道；append-only 契约——场景瓦存
    // tiles 下标，中段插删会整体移位改坏已有地图，故只准尾部追加）
    {
        auto ad = d; // ok 数据副本（2 瓦 + 自动瓦表）
        const size_t before = ad.tiles.size();
        std::string aerr;
        Expect(lemon::assets::AppendTile(ad, {0x1234ULL, true, 7}, &aerr) &&
                   ad.tiles.size() == before + 1 &&
                   ad.tiles.back().spriteGuid == 0x1234ULL && ad.tiles.back().solid &&
                   ad.tiles.back().group == 7 && aerr.empty(),
               "tileset: append adds at tail with fields");
        // 追加后序列化 roundtrip：新瓦字段保真（solid/group 恒写）
        const auto ad2 = ParseTilesetJson(lemon::assets::SerializeTilesetJson(ad));
        Expect(ad2.ok && ad2.tiles.size() == ad.tiles.size() &&
                   ad2.tiles.back().spriteGuid == 0x1234ULL && ad2.tiles.back().solid &&
                   ad2.tiles.back().group == 7,
               "tileset: appended tile serialize roundtrip");
        // guid=0 拒（同解析期 16-hex 非零口径），且数据不动
        std::string gerr;
        auto g0 = ad;
        Expect(!lemon::assets::AppendTile(g0, {0, false, 0}, &gerr) && !gerr.empty() &&
                   g0.tiles.size() == ad.tiles.size(),
               "tileset: append zero guid rejected");
        // !ok 数据拒
        lemon::assets::TilesetData badData;
        std::string berr;
        Expect(!lemon::assets::AppendTile(badData, {0x1234ULL, false, 0}, &berr) &&
                   !berr.empty(),
               "tileset: append on !ok data rejected");
        // 上限 4096 拒（顶满 cap 后下一只拒，且不越 cap）
        lemon::assets::TilesetData full = d;
        full.tiles.resize(lemon::assets::kTilesetMaxTiles, {0x99ULL, false, 0});
        std::string capErr;
        Expect(!lemon::assets::AppendTile(full, {0x88ULL, false, 0}, &capErr) &&
                   !capErr.empty() &&
                   full.tiles.size() == lemon::assets::kTilesetMaxTiles,
               "tileset: append at 4096 cap rejected");
        // err 可为 nullptr（面板已预检的调用路径）
        auto ne = ad;
        Expect(lemon::assets::AppendTile(ne, {0x55ULL, false, 0}, nullptr) &&
                   ne.tiles.size() == ad.tiles.size() + 1,
               "tileset: append tolerates null err");
    }

    // 坏档族（ok=false + error 非空，不抛）
    const char* bad[] = {
        "{",                                            // 坏 JSON
        "5",                                            // 非对象
        "{\"cell\":[32,32],\"tiles\":[{\"sprite\":\"0123456789abcdef\"}]}", // 缺 schemaVersion
        "{\"schemaVersion\":2,\"cell\":[32,32],\"tiles\":[{\"sprite\":\"0123456789abcdef\"}]}", // 版本 >1
        "{\"schemaVersion\":\"1\",\"cell\":[32,32],\"tiles\":[{\"sprite\":\"0123456789abcdef\"}]}", // 版本串
        "{\"schemaVersion\":1,\"name\":5,\"cell\":[32,32],\"tiles\":[{\"sprite\":\"0123456789abcdef\"}]}", // name 非串
        "{\"schemaVersion\":1,\"tiles\":[{\"sprite\":\"0123456789abcdef\"}]}", // 缺 cell
        "{\"schemaVersion\":1,\"cell\":[32],\"tiles\":[{\"sprite\":\"0123456789abcdef\"}]}", // cell 长度
        "{\"schemaVersion\":1,\"cell\":[0,32],\"tiles\":[{\"sprite\":\"0123456789abcdef\"}]}", // cell 0
        "{\"schemaVersion\":1,\"cell\":[257,32],\"tiles\":[{\"sprite\":\"0123456789abcdef\"}]}", // cell 越钳
        "{\"schemaVersion\":1,\"cell\":[32.5,32],\"tiles\":[{\"sprite\":\"0123456789abcdef\"}]}", // cell 浮点
        "{\"schemaVersion\":1,\"cell\":[32,32]}",      // 缺 tiles
        "{\"schemaVersion\":1,\"cell\":[32,32],\"tiles\":[]}", // tiles 空
        "{\"schemaVersion\":1,\"cell\":[32,32],\"tiles\":[5]}", // 条目非对象
        "{\"schemaVersion\":1,\"cell\":[32,32],\"tiles\":[{}]}", // 缺 sprite
        "{\"schemaVersion\":1,\"cell\":[32,32],\"tiles\":[{\"sprite\":\"0123\"}]}", // guid 短串
        "{\"schemaVersion\":1,\"cell\":[32,32],\"tiles\":[{\"sprite\":\"zzzzzzzzzzzzzzzz\"}]}", // guid 非 hex
        "{\"schemaVersion\":1,\"cell\":[32,32],\"tiles\":[{\"sprite\":\"0000000000000000\"}]}", // guid 0
        "{\"schemaVersion\":1,\"cell\":[32,32],\"tiles\":[{\"sprite\":\"0123456789abcdef\",\"solid\":1}]}", // solid 非 bool
        "{\"schemaVersion\":1,\"cell\":[32,32],\"tiles\":[{\"sprite\":\"0123456789abcdef\",\"group\":-1}]}", // group 负
        "{\"schemaVersion\":1,\"cell\":[32,32],\"tiles\":[{\"sprite\":\"0123456789abcdef\"}],\"autotile\":5}", // autotile 非对象
        "{\"schemaVersion\":1,\"cell\":[32,32],\"tiles\":[{\"sprite\":\"0123456789abcdef\"}],\"autotile\":{\"maskToTile\":[]}}", // 缺 group
        "{\"schemaVersion\":1,\"cell\":[32,32],\"tiles\":[{\"sprite\":\"0123456789abcdef\"}],\"autotile\":{\"group\":1}}", // 缺 maskToTile
    };
    for (const char* t : bad) {
        const auto r = ParseTilesetJson(t);
        Expect(!r.ok && !r.error.empty(), "tileset: bad rejected with error");
    }
    // maskToTile 长度/值域族（255/257/越界三夹具）
    std::string m255 = "[";
    for (int i = 0; i < 255; ++i) { if (i) m255 += ","; m255 += "0"; }
    m255 += "]";
    std::string m257 = "[";
    for (int i = 0; i < 257; ++i) { if (i) m257 += ","; m257 += "0"; }
    m257 += "]";
    std::string mOver = "[";
    for (int i = 0; i < 256; ++i) { if (i) mOver += ","; mOver += (i == 0 ? "1" : "0"); }
    mOver += "]"; // tiles 仅 1 项，值 1 越界
    const std::string pre =
        "{\"schemaVersion\":1,\"cell\":[32,32],\"tiles\":[{\"sprite\":\"0123456789abcdef\"}],"
        "\"autotile\":{\"group\":1,\"maskToTile\":";
    Expect(!ParseTilesetJson(pre + m255 + "}}").ok, "tileset: maskToTile 255 rejected");
    Expect(!ParseTilesetJson(pre + m257 + "}}").ok, "tileset: maskToTile 257 rejected");
    Expect(!ParseTilesetJson(pre + mOver + "}}").ok, "tileset: maskToTile value over range");
    // 批③ 语义校验阴例：等价类冲突（mask 2 与 canonical 0 同类却不同值；两瓦均 group 1）
    std::string badTable = "[";
    for (int i = 0; i < 256; ++i) {
        if (i) badTable += ",";
        badTable += (i == 2 ? "1" : "0");
    }
    badTable += "]";
    const std::string twoGroupedTiles =
        "{\"schemaVersion\":1,\"cell\":[32,32],\"tiles\":["
        "{\"sprite\":\"0123456789abcdef\",\"group\":1},"
        "{\"sprite\":\"fedcba9876543210\",\"group\":1}],"
        "\"autotile\":{\"group\":1,\"maskToTile\":" + badTable + "}}";
    const auto badConsistency = ParseTilesetJson(twoGroupedTiles);
    Expect(!badConsistency.ok && badConsistency.error.find("mask 2") != std::string::npos,
           "tileset: inconsistent 47-class table rejected (names mask 2)");
    // 表值指向非 autotile 组瓦（tile1 group 0）→ 拒载
    const std::string wrongGroup =
        "{\"schemaVersion\":1,\"cell\":[32,32],\"tiles\":["
        "{\"sprite\":\"0123456789abcdef\",\"group\":1},"
        "{\"sprite\":\"fedcba9876543210\",\"group\":0}],"
        "\"autotile\":{\"group\":1,\"maskToTile\":" + badTable + "}}";
    const auto badGroup = ParseTilesetJson(wrongGroup);
    Expect(!badGroup.ok && badGroup.error.find("autotile group") != std::string::npos,
           "tileset: maskToTile value outside autotile group rejected");
    // tiles 超 4096
    std::string many = "{\"schemaVersion\":1,\"cell\":[32,32],\"tiles\":[";
    for (int i = 0; i < 4097; ++i) {
        if (i) many += ",";
        many += "{\"sprite\":\"0123456789abcdef\"}";
    }
    many += "]}";
    Expect(!ParseTilesetJson(many).ok, "tileset: tiles > 4096 rejected");
}

void TestTilesetTypeRegistration() {
    using lemon::assets::AssetType;
    using lemon::assets::AssetTypeName;
    using lemon::assets::TypeOf;
    Expect(TypeOf("Assets/ground.tileset") == AssetType::Tileset, "type: .tileset recognized");
    Expect(TypeOf("Assets/GROUND.TILESET") == AssetType::Tileset, "type: case insensitive");
    Expect(TypeOf("Assets/x.png") == AssetType::Sprite, "type: sprite unchanged");
    Expect(TypeOf("Assets/x.unknown") == AssetType::Generic, "type: generic fallback intact");
    Expect(std::string(AssetTypeName(AssetType::Tileset)) == "tileset",
           "type: name string (meta/manifest serialization)");
}

void TestTilemapAsyncSyncTwin() {
    // 异步/同步孪生（TestSceneAsyncReplayFrameContract 同构）：A 异步多帧预备，
    // B 在激活帧同步装载——逐帧哈希全等 + tilemap 等值（T3s 集成位机械证明）
    auto runTwin = [](bool oldHas, bool newHas) {
        const std::string docOld = MakeTilemapSceneText("Old", oldHas);
        const std::string docNew = MakeTilemapSceneText("New", newHas);
        struct Twin {
            World w;
            Scene* s = nullptr;
            uint32_t origin = 0;
        };
        auto setup = [&](Twin& t) {
            t.w.InstallDefaultSystems();
            t.s = &t.w.CreateScene("run");
            t.origin = t.w.CreateSceneRecord("Old", "Scenes/Old.scene");
            SceneArchive::BuildInto(*t.s, docOld);
            StampSceneMembership(*t.s, t.origin);
            t.w.SetActiveScene(t.s);
            t.w.SetActiveSceneHandle(t.origin);
        };
        Twin a, b;
        setup(a);
        setup(b);
        a.w.Switcher().Async().SetBudgetMs(0.0001f);
        const uint32_t op = a.w.Switcher().RequestAsync(
            {.name = "New", .path = "Scenes/New.scene", .jsonText = docNew});
        Expect(op != 0, "twin: async op issued");
        int activatedAt = -1;
        bool hashEq = true;
        for (int f = 1; f <= 200; ++f) {
            a.w.Step(1.0f / 60.0f);
            if (a.w.ActiveSceneHandle() != a.origin && activatedAt < 0) {
                activatedAt = f;
                b.w.Switcher().Request(
                    {.name = "New", .path = "Scenes/New.scene", .jsonText = docNew});
            }
            b.w.Step(1.0f / 60.0f);
            if (ComputeStateHash(*a.s) != ComputeStateHash(*b.s)) hashEq = false;
        }
        Expect(activatedAt > 1, "twin: multi-frame activation observed");
        Expect(hashEq, "twin: per-frame hash streams identical");
        Expect(a.s->HasTilemap() == newHas && b.s->HasTilemap() == newHas,
               "twin: tilemap presence matches doc (replace semantics)");
        if (newHas) {
            Expect(a.s->Tilemap()->tiles == b.s->Tilemap()->tiles,
                   "twin: tilemap values identical (async integrate == sync build)");
            Expect(a.s->Tilemap()->tilesetGuid == b.s->Tilemap()->tilesetGuid,
                   "twin: tileset guid identical");
        }
    };
    runTwin(false, true); // 激活写图
    runTwin(true, false); // 激活清图（D-①a 无段 = 清空）
}

// ---- 批②：派生查询（TileAt/WalkableAt/WalkableWorld/CellCenter）----

void TestTilemapDerivedQueries() {
    TilemapData tm;
    tm.w = 4;
    tm.h = 3;
    tm.cell = 32;
    tm.tiles = {0, 0, 1, 0, 0, 1, 1, 0, 0, 0, 0, 0}; // 1 = 墙
    tm.walkable.resize(12);
    for (size_t i = 0; i < tm.tiles.size(); ++i) tm.walkable[i] = tm.tiles[i] == 0 ? 1 : 0;
    tm.resolved = true;

    Expect(tm.TileAt(2, 0) == 1, "TileAt row-major hit");
    Expect(tm.TileAt(0, 2) == 0, "TileAt last row");
    Expect(tm.TileAt(-1, 0) == UINT32_MAX, "TileAt negative x rejected");
    Expect(tm.TileAt(4, 0) == UINT32_MAX, "TileAt x==w rejected");
    Expect(tm.TileAt(0, 3) == UINT32_MAX, "TileAt y==h rejected");

    Expect(tm.WalkableAt(0, 0), "walkable ground cell");
    Expect(!tm.WalkableAt(2, 0), "solid wall cell");
    Expect(!tm.WalkableAt(-1, 0), "outside grid = blocked (D-②e)");
    Expect(!tm.WalkableAt(4, 2), "outside right edge blocked");
    Expect(!tm.WalkableAt(0, -1), "outside top edge blocked");

    // 世界坐标 floor 换格（Y 向下行 0=顶，D-②f）
    Expect(tm.WalkableWorld(0.0f, 0.0f), "world origin cell (0,0)");
    Expect(tm.WalkableWorld(31.9f, 31.9f), "cell boundary exclusive upper");
    Expect(tm.WalkableWorld(32.0f, 0.0f), "x=32 enters cell (1,0) ground");
    Expect(!tm.WalkableWorld(64.0f, 0.0f), "x=64 enters cell (2,0) wall");
    Expect(!tm.WalkableWorld(-0.1f, 0.0f), "negative world x = outside blocked");
    Expect(!tm.WalkableWorld(128.0f, 95.9f), "x==w*cell outside blocked");
    Expect(!tm.WalkableWorld(127.9f, 96.0f), "y==h*cell outside blocked");
    Expect(tm.WalkableWorld(127.9f, 95.9f), "bottom-right inside cell walkable");

    // 未解析 = 查询全拒（调用方闸 resolved；SDK 桥降级口径在桥层）
    tm.resolved = false;
    Expect(!tm.WalkableAt(0, 0), "unresolved WalkableAt false");
    Expect(!tm.WalkableWorld(0.0f, 0.0f), "unresolved WalkableWorld false (no div-by-zero)");
    tm.resolved = true;

    float cx = 0, cy = 0;
    tm.CellCenter(2, 1, cx, cy);
    Expect(cx == 80.0f && cy == 48.0f, "CellCenter = (x+0.5)*cell anchor");
    tm.CellCenter(0, 0, cx, cy);
    Expect(cx == 16.0f && cy == 16.0f, "CellCenter origin cell");
}

// ---- 批②：ResolveTilemap（fake PlayCacheSource + 临时 .tileset 文件）----

class FakeTilemapSource final : public lemon::assets::PlayCacheSource {
public:
    uint64_t tilesetGuid = 0;
    std::string tilesetAbs;
    std::vector<lemon::assets::IndexedEntry> sprites;
    void Each(lemon::assets::AssetType type,
              const std::function<void(uint64_t, const std::string&, const std::string&)>& fn)
        const override {
        if (type != lemon::assets::AssetType::Tileset || tilesetGuid == 0) return;
        fn(tilesetGuid, "ground.tileset", tilesetAbs);
    }
    const lemon::assets::IndexedEntry* FindSprite(uint64_t guid) const override {
        for (const auto& e : sprites)
            if (e.guid == guid) return &e;
        return nullptr;
    }
    bool HasClip(uint64_t) const override { return false; }
};

void TestTilemapResolve() {
    namespace fs = std::filesystem;
    using lemon::assets::IndexedEntry;
    const fs::path tmp = fs::temp_directory_path() /
                         ("lemon-tilemap-b2-" + std::to_string(lemon::CurrentProcessId()) +
                          ".tileset");
    auto put = [&](const std::string& body) {
        std::ofstream f(tmp, std::ios::trunc);
        f << body;
    };
    // 两瓦：0=地（spriteA 可走）/ 1=墙（spriteB solid）
    const std::string kGood =
        R"({"schemaVersion":1,"name":"g","cell":[32,32],"tiles":[)"
        R"({"sprite":"7e5900000000000a","solid":false,"group":0},)"
        R"({"sprite":"7e5900000000000b","solid":true,"group":0}]})";
    put(kGood);

    FakeTilemapSource src;
    src.tilesetGuid = 0x7e59000000000001ull;
    src.tilesetAbs = tmp.string();
    IndexedEntry sa;
    sa.guid = 0x7e5900000000000aull;
    sa.spriteId = 21;
    IndexedEntry sb;
    sb.guid = 0x7e5900000000000bull;
    sb.spriteId = 22;
    src.sprites = {sa, sb};

    Scene s("resolve");
    auto tm = std::make_unique<TilemapData>();
    tm->w = 4;
    tm->h = 2;
    tm->cell = 32;
    tm->tilesetGuid = src.tilesetGuid;
    tm->tiles = {0, 0, 1, 0, 0, 1, 1, 0};
    TilemapData* raw = tm.get();
    s.SetTilemap(std::move(tm));

    // 无图 no-op（先于解析验证）
    Scene bare("bare");
    const auto st0 = lemon::assets::ResolveTilemap(bare, src);
    Expect(st0.danglingTileset == 0 && st0.danglingSprites == 0 && st0.outOfDomain == 0,
           "resolve: no tilemap = no-op zero stats");

    // 成功路径：walkable 派生 + spriteId 快照 + chunk 代数全置
    const auto st = lemon::assets::ResolveTilemap(s, src);
    Expect(st.danglingTileset == 0 && st.outOfDomain == 0 && st.danglingSprites == 0,
           "resolve: clean stats");
    Expect(raw->resolved, "resolve: resolved flag set");
    Expect(raw->tileSpriteIds.size() == 2 && raw->tileSpriteIds[0] == 21 &&
               raw->tileSpriteIds[1] == 22,
           "resolve: spriteId snapshot per tileset index");
    Expect(raw->walkable.size() == 8 && raw->walkable[0] == 1 && raw->walkable[2] == 0 &&
               raw->walkable[5] == 0 && raw->walkable[7] == 1,
           "resolve: walkable = !solid derived");
    Expect(raw->chunksX == 1 && raw->chunksY == 1 && raw->chunkEpoch.size() == 1 &&
               raw->chunkEpoch[0] == 1 && raw->resolveEpoch == 1,
           "resolve: chunk dims + epoch first resolve");
    Expect(s.TilemapGen() == 1, "resolve: Scene gen bumped by SetTilemap");

    // 幂等重解析：代数递增（消费侧 epoch 差判脏的根据）
    const auto st2 = lemon::assets::ResolveTilemap(s, src);
    Expect(st2.danglingTileset == 0 && raw->resolveEpoch == 2 && raw->chunkEpoch[0] == 2,
           "resolve: re-resolve bumps epoch");
    Expect(s.TilemapGen() == 1, "resolve: re-resolve does not bump Scene gen (no Set)");

    // tileset 查无 → resolved=false + 计数（D-②b）
    src.tilesetGuid = 0; // Each 不再产出
    const auto stMiss = lemon::assets::ResolveTilemap(s, src);
    Expect(stMiss.danglingTileset == 1 && !raw->resolved,
           "resolve: missing tileset -> unresolved + counted");
    src.tilesetGuid = raw->tilesetGuid;

    // 坏 JSON → resolved=false（ParseTilesetJson 拒载链）
    put("{not json");
    const auto stBad = lemon::assets::ResolveTilemap(s, src);
    Expect(stBad.danglingTileset == 1 && !raw->resolved, "resolve: bad tileset json rejected");

    // 值域越界 → 整图拒（ADR S2 第二级，批① D-①b 兑现）
    put(kGood);
    raw->tiles[3] = 2; // >= tiles 数(2)
    const auto stOod = lemon::assets::ResolveTilemap(s, src);
    Expect(stOod.outOfDomain == 1 && !raw->resolved, "resolve: out-of-domain tile rejects map");
    raw->tiles[3] = 0;

    // 个别瓦 sprite 悬空 → resolved=true + 计数（渲染跳过该瓦，碰撞仍依 solid）
    src.sprites = {sa}; // sb 查无
    const auto stDang = lemon::assets::ResolveTilemap(s, src);
    Expect(stDang.danglingSprites == 1 && raw->resolved, "resolve: dangling sprite counted");
    Expect(raw->tileSpriteIds[1] == 0 && raw->walkable[2] == 0,
           "resolve: dangling tile spriteId 0 but solid still derived");
    src.sprites = {sa, sb};

    // 多 chunk 维度（33×17 → 3×2 chunk，ceil 除法）
    raw->w = 33;
    raw->h = 17;
    raw->tiles.assign((size_t)33 * 17, 0);
    const auto stMulti = lemon::assets::ResolveTilemap(s, src);
    Expect(stMulti.danglingTileset == 0 && raw->chunksX == 3 && raw->chunksY == 2 &&
               raw->chunkEpoch.size() == 6,
           "resolve: chunk grid ceil-div (33x17 -> 3x2)");
    bool allSame = true;
    for (uint32_t e : raw->chunkEpoch) allSame = allSame && e == raw->resolveEpoch;
    Expect(allSame, "resolve: all chunk epochs = resolveEpoch");

    std::error_code ec;
    fs::remove(tmp, ec);
}

// ---- 批③：47 类规则 / 落笔重算 / 快照 / 样例资产 ----

namespace {

/// canonical 掩码 → 在 47 升序列表中的下标（=-1 表示不在集合）
int CanonicalIndex(uint8_t mask) {
    const auto& list = AutotileCanonicalMasks();
    const uint8_t canonical = CanonicalAutotileMask(mask);
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i] == canonical) return (int)i;
    return -1;
}

/// 47 项哨兵（canonical 升序 → 瓦号 0..46）
std::vector<uint32_t> SentinelTable() {
    std::vector<uint32_t> sentinels(kAutotileVariantCount);
    for (size_t i = 0; i < sentinels.size(); ++i) sentinels[i] = (uint32_t)i;
    return BuildAutotileTable(sentinels);
}

constexpr uint32_t kEmptyTile = 47;

/// 5×5 级别自动瓦夹具：0..46 = group1 变体，47 = group0 空地
TilemapData MakeAutotileMap(uint32_t w, uint32_t h) {
    TilemapData tm;
    tm.w = w;
    tm.h = h;
    tm.cell = 32;
    tm.tiles.assign((size_t)w * h, kEmptyTile);
    tm.walkable.assign((size_t)w * h, 1);
    tm.resolved = true;
    tm.chunksX = (w + kTilemapChunk - 1) / kTilemapChunk;
    tm.chunksY = (h + kTilemapChunk - 1) / kTilemapChunk;
    tm.chunkEpoch.assign((size_t)tm.chunksX * tm.chunksY, 1);
    tm.resolveEpoch = 1;
    tm.tileSolid.assign(kEmptyTile + 1, 0);
    tm.tileGroups.assign(kEmptyTile + 1, 0);
    for (uint32_t i = 0; i < kEmptyTile; ++i) tm.tileGroups[i] = 1;
    tm.hasAutotile = true;
    tm.autotileGroup = 1;
    tm.maskToTile = SentinelTable();
    return tm;
}

} // namespace

void TestAutotileRule() {
    const auto& list = AutotileCanonicalMasks();
    Expect(list.size() == kAutotileVariantCount, "autotile: 47 canonical masks");
    bool ascending = true;
    uint32_t sum = 0;
    for (size_t i = 0; i < list.size(); ++i) {
        sum += list[i];
        if (i > 0) ascending = ascending && list[i - 1] < list[i];
    }
    Expect(ascending, "autotile: canonical list strictly ascending");
    Expect(sum == 5100, "autotile: canonical sum frozen (5100)");

    // 全 256 掩码：幂等 + 值域 ∈ 47 集 + 原像分布 7×16 / 8×8 / 16×4 / 16×1
    std::array<bool, 256> isCanonical{};
    for (uint8_t m : list) isCanonical[m] = true;
    std::array<uint32_t, 256> preimages{};
    bool idempotent = true;
    bool inSet = true;
    for (uint32_t m = 0; m < 256; ++m) {
        const uint8_t canonical = CanonicalAutotileMask((uint8_t)m);
        idempotent = idempotent && CanonicalAutotileMask(canonical) == canonical;
        inSet = inSet && isCanonical[canonical];
        ++preimages[canonical];
    }
    Expect(idempotent, "autotile: canonicalization idempotent");
    Expect(inSet, "autotile: every mask maps into the 47 set");
    uint32_t buckets[4] = {0, 0, 0, 0}; // 16 / 8 / 4 / 1 原像
    uint32_t total = 0;
    for (uint8_t m : list) {
        total += preimages[m];
        if (preimages[m] == 16) ++buckets[0];
        else if (preimages[m] == 8) ++buckets[1];
        else if (preimages[m] == 4) ++buckets[2];
        else if (preimages[m] == 1) ++buckets[3];
    }
    Expect(total == 256 && buckets[0] == 7 && buckets[1] == 8 && buckets[2] == 16 &&
               buckets[3] == 16,
           "autotile: preimage distribution 7/8/16/16");

    // 已知映射钉板（角落位仅当两邻边均在时保留）
    Expect(CanonicalAutotileMask(0) == 0, "autotile: mask 0 isolated");
    Expect(CanonicalAutotileMask(255) == 255, "autotile: mask 255 fill");
    Expect(CanonicalAutotileMask(kAutotileNE) == 0, "autotile: lone corner cleared");
    Expect(CanonicalAutotileMask(kAutotileN | kAutotileE) == (kAutotileN | kAutotileE),
           "autotile: N+E kept");
    Expect(CanonicalAutotileMask(kAutotileN | kAutotileE | kAutotileNE) ==
               (kAutotileN | kAutotileE | kAutotileNE),
           "autotile: NE kept with N+E");
    Expect(CanonicalAutotileMask(kAutotileN | kAutotileE | kAutotileSE) ==
               (kAutotileN | kAutotileE),
           "autotile: SE cleared without S");

    // 256 表生成：每掩码 → 其等价类的哨兵
    const auto table = SentinelTable();
    Expect(table.size() == 256, "autotile: table 256 entries");
    bool tableOk = true;
    for (uint32_t m = 0; m < 256; ++m)
        tableOk = tableOk && table[m] == (uint32_t)CanonicalIndex((uint8_t)m);
    Expect(tableOk, "autotile: BuildAutotileTable = canonical index per mask");
    Expect(table[0] == 0 && table[255] == kAutotileVariantCount - 1,
           "autotile: table endpoints mask 0/255");
    Expect(BuildAutotileTable(std::vector<uint32_t>(46, 0)).empty(),
           "autotile: 46-entry sentinel list rejected");
    Expect(BuildAutotileTable(std::vector<uint32_t>(48, 0)).empty(),
           "autotile: 48-entry sentinel list rejected");

    // 一致性校验：阳例 / 同类异值阴例 / 长度阴例
    std::string err;
    Expect(ValidateAutotileTable(table, err) && err.empty(),
           "autotile: valid table accepted");
    auto bad = table;
    bad[2] = 46; // mask 2 canonical 0
    Expect(!ValidateAutotileTable(bad, err) && !err.empty(),
           "autotile: inconsistent table rejected");
    Expect(err.find("mask 2") != std::string::npos, "autotile: error names mask 2");
    Expect(!ValidateAutotileTable(std::vector<uint32_t>(255, 0), err),
           "autotile: 255-entry table rejected");
}

void TestAutotilePaint() {
    // 孤岛 + 相邻格（含中心变体的净变化计数）
    TilemapData tm = MakeAutotileMap(5, 5);
    auto u = AutotilePaintGroup(tm, 2, 2);
    Expect(u.changedTiles == 1 && u.bumpedChunks == 1,
           "paint: island = 1 changed cell / 1 chunk");
    Expect(tm.tiles[2 * 5 + 2] == 0, "paint: island -> canonical mask 0 tile");
    Expect(tm.chunkEpoch[0] == 2 && tm.resolveEpoch == 2, "paint: chunk epoch bumped");
    u = AutotilePaintGroup(tm, 3, 2);
    Expect(tm.tiles[2 * 5 + 2] == (uint32_t)CanonicalIndex(kAutotileE),
           "paint: left cell E-connected");
    Expect(tm.tiles[2 * 5 + 3] == (uint32_t)CanonicalIndex(kAutotileW),
           "paint: new cell W-connected");
    Expect(u.changedTiles == 2 && u.bumpedChunks == 1,
           "paint: second cell = 2 net changes / same chunk");

    // 2×2 块四角外角变体（对角位参与）
    TilemapData q = MakeAutotileMap(4, 4);
    AutotilePaintGroup(q, 1, 1);
    AutotilePaintGroup(q, 2, 1);
    AutotilePaintGroup(q, 1, 2);
    AutotilePaintGroup(q, 2, 2);
    Expect(q.tiles[1 * 4 + 1] == (uint32_t)CanonicalIndex(28),
           "paint: 2x2 NW outer corner mask 28");
    Expect(q.tiles[1 * 4 + 2] == (uint32_t)CanonicalIndex(112),
           "paint: 2x2 NE outer corner mask 112");
    Expect(q.tiles[2 * 4 + 1] == (uint32_t)CanonicalIndex(7),
           "paint: 2x2 SW outer corner mask 7");
    Expect(q.tiles[2 * 4 + 2] == (uint32_t)CanonicalIndex(193),
           "paint: 2x2 SE outer corner mask 193");

    // 图外 = 不连通（地图角单格 → mask 0，而非四边全连通）
    TilemapData edge = MakeAutotileMap(4, 4);
    AutotilePaintGroup(edge, 0, 0);
    Expect(edge.tiles[0] == 0, "paint: map corner treats map edge as disconnected");

    // 擦除：group0 覆盖中心 → 3×3 内 3 格回退（中心 + 两邻）
    TilemapData e = MakeAutotileMap(5, 5);
    AutotilePaintGroup(e, 1, 2);
    AutotilePaintGroup(e, 2, 2);
    AutotilePaintGroup(e, 3, 2);
    Expect(e.tiles[2 * 5 + 2] == (uint32_t)CanonicalIndex(kAutotileE | kAutotileW),
           "paint: line middle E+W");
    u = AutotilePaintTile(e, 2, 2, kEmptyTile);
    Expect(u.changedTiles == 3, "paint: erase center reverts 3 cells");
    Expect(e.tiles[2 * 5 + 2] == kEmptyTile && e.tiles[2 * 5 + 1] == 0 &&
               e.tiles[2 * 5 + 3] == 0,
           "paint: erase isolates both ends");

    // walkable 随变体 solid 同步（孤岛变体 solid / 相邻变体可走）
    TilemapData s = MakeAutotileMap(5, 5);
    s.tileSolid[0] = 1;
    AutotilePaintGroup(s, 2, 2);
    Expect(s.walkable[2 * 5 + 2] == 0, "paint: walkable follows variant solid");
    AutotilePaintGroup(s, 3, 2);
    Expect(s.walkable[2 * 5 + 2] == 1, "paint: walkable restored on variant change");

    // 3×3 块擦中心：9 格净变化 / 跨 4 chunk / 每 chunk 恰 bump 一次
    TilemapData c = MakeAutotileMap(40, 24);
    for (uint32_t y = 14; y <= 16; ++y)
        for (uint32_t x = 14; x <= 16; ++x) AutotilePaintGroup(c, x, y);
    const uint32_t oldResolve = c.resolveEpoch;
    u = AutotilePaintTile(c, 15, 15, kEmptyTile);
    Expect(u.changedTiles == 9, "paint: erase center of 3x3 blob changes 9 cells");
    Expect(u.bumpedChunks == 4, "paint: chunk-boundary blob touches 4 chunks");
    Expect(c.resolveEpoch == oldResolve + 4, "paint: each touched chunk bumps once");
    uint32_t advanced = 0;
    for (uint32_t ep : c.chunkEpoch)
        if (ep > oldResolve) ++advanced;
    Expect(advanced == 4, "paint: exactly 4 chunks advanced past old epoch");

    // 未解析 / 无 autotile 早退；手动瓦仍可落笔
    TilemapData none = MakeAutotileMap(5, 5);
    none.resolved = false;
    Expect(AutotilePaintGroup(none, 2, 2).changedTiles == 0, "paint: unresolved no-op");
    none.resolved = true;
    none.hasAutotile = false;
    Expect(AutotileRecompute3x3(none, 2, 2).changedTiles == 0,
           "paint: no autotile recompute no-op");
    none.tileSolid[0] = 1;
    u = AutotilePaintTile(none, 2, 2, 0);
    Expect(u.changedTiles == 1 && none.walkable[2 * 5 + 2] == 0,
           "paint: manual tile write syncs walkable");
    Expect(AutotilePaintTile(none, 5, 0, kEmptyTile).changedTiles == 0,
           "paint: out-of-bounds no-op");
    Expect(AutotilePaintTile(none, 0, 0, 999).changedTiles == 0,
           "paint: tile index out of range no-op");

    // Recompute3x3 正例：外部直接写瓦（批④ 直写路径）后重算纠正到正确变体
    TilemapData r = MakeAutotileMap(5, 5);
    r.tiles[2 * 5 + 2] = 46; // 满瓦种子，实为孤岛
    const auto ru = AutotileRecompute3x3(r, 2, 2);
    Expect(ru.changedTiles == 1 && r.tiles[2 * 5 + 2] == 0,
           "paint: Recompute3x3 corrects external tile write");
}

void TestTilemapResolveAutotileSnapshot() {
    namespace fs = std::filesystem;
    using lemon::assets::IndexedEntry;
    const fs::path tmp = fs::temp_directory_path() /
                         ("lemon-tilemap-b3-" + std::to_string(lemon::CurrentProcessId()) +
                          ".tileset");
    std::string mask = "[";
    for (int i = 0; i < 256; ++i) {
        if (i) mask += ",";
        mask += "0"; // 47 类全指向 tile0
    }
    mask += "]";
    const std::string bodyWithAutotile =
        "{\"schemaVersion\":1,\"cell\":[32,32],\"tiles\":["
        "{\"sprite\":\"0123456789abcdef\",\"solid\":false,\"group\":1},"
        "{\"sprite\":\"fedcba9876543210\",\"solid\":true,\"group\":1}],"
        "\"empty\":1,"
        "\"autotile\":{\"group\":1,\"maskToTile\":" + mask + "}}";
    {
        std::ofstream f(tmp, std::ios::trunc);
        f << bodyWithAutotile;
    }
    FakeTilemapSource src;
    src.tilesetGuid = 0x7e59000000000001ull;
    src.tilesetAbs = tmp.string();
    IndexedEntry sa;
    sa.guid = 0x0123456789abcdefull;
    sa.spriteId = 21;
    IndexedEntry sb;
    sb.guid = 0xfedcba9876543210ull;
    sb.spriteId = 22;
    src.sprites = {sa, sb};

    Scene s("b3");
    auto tm = std::make_unique<TilemapData>();
    tm->w = 2;
    tm->h = 2;
    tm->cell = 32;
    tm->tilesetGuid = src.tilesetGuid;
    tm->tiles = {1, 0, 0, 0}; // (0,0) 先落 tile1 → 落笔后变 tile0 可判净变化
    TilemapData* raw = tm.get();
    s.SetTilemap(std::move(tm));

    const auto st = lemon::assets::ResolveTilemap(s, src);
    Expect(st.danglingTileset == 0 && raw->resolved, "resolve3: autotile tileset resolves");
    Expect(raw->tileGroups.size() == 2 && raw->tileGroups[0] == 1 && raw->tileGroups[1] == 1,
           "resolve3: tileGroups snapshot");
    Expect(raw->tileSolid.size() == 2 && raw->tileSolid[0] == 0 && raw->tileSolid[1] == 1,
           "resolve3: tileSolid snapshot");
    Expect(raw->hasAutotile && raw->autotileGroup == 1 && raw->maskToTile.size() == 256,
           "resolve3: autotile snapshot");
    Expect(raw->HasEmptyTile() && raw->emptyTile == 1, "resolve3: empty tile snapshot");
    // 解析后落笔可跑通（快照接线实证）
    const auto u = AutotilePaintGroup(*raw, 0, 0);
    Expect(u.changedTiles == 1 && raw->tiles[0] == 0,
           "resolve3: paint consumes resolve snapshot");

    // 重解析换无 autotile 表 → 快照清空（不留旧表）
    {
        std::ofstream f(tmp, std::ios::trunc);
        f << "{\"schemaVersion\":1,\"cell\":[32,32],\"tiles\":["
             "{\"sprite\":\"0123456789abcdef\",\"group\":0}]}";
    }
    raw->tiles.assign(4, 0);
    const auto st2 = lemon::assets::ResolveTilemap(s, src);
    Expect(st2.danglingTileset == 0 && raw->resolved && !raw->hasAutotile &&
               raw->maskToTile.empty() && !raw->HasEmptyTile(),
           "resolve3: re-resolve without autotile clears snapshot");

    // 失败路径清空新快照（坏 JSON）
    {
        std::ofstream f(tmp, std::ios::trunc);
        f << "{bad";
    }
    const auto st3 = lemon::assets::ResolveTilemap(s, src);
    Expect(st3.danglingTileset == 1 && !raw->resolved && raw->tileGroups.empty() &&
               raw->tileSolid.empty() && raw->maskToTile.empty() &&
               raw->emptyTile == UINT32_MAX,
           "resolve3: failure clears derived snapshots");

    std::error_code ec;
    fs::remove(tmp, ec);
}

void TestAutotileSampleAsset() {
    namespace fs = std::filesystem;
    const fs::path dir = fs::path(LEMON_SOURCE_DIR) / "Samples/Assets/autotile-ground";
    std::ifstream f(dir / "autotile-ground.tileset");
    Expect((bool)f, "sample: autotile-ground.tileset present");
    if (!f) return;
    const std::string text((std::istreambuf_iterator<char>(f)),
                           std::istreambuf_iterator<char>());
    const auto d = lemon::assets::ParseTilesetJson(text);
    Expect(d.ok, "sample: parses under 47-class validation");
    Expect(d.tiles.size() == 48, "sample: 47 variants + empty tile");
    Expect(d.hasAutotile && d.autotileGroup == 1 && d.maskToTile.size() == 256,
           "sample: autotile table present");
    bool allGroup = true;
    for (size_t i = 0; i < 47; ++i) allGroup = allGroup && d.tiles[i].group == 1;
    Expect(allGroup, "sample: 47 variant tiles in autotile group");
    Expect(d.hasEmpty && d.emptyTile == 47, "sample: empty tile index 47");
    Expect(d.tiles[47].solid && d.tiles[47].group == 0,
           "sample: empty tile solid + group 0");
    // 表序防锈：样例表必须等于引擎规则对 canonical 升序哨兵的生成结果
    std::vector<uint32_t> identity(lemon::ecs::kAutotileVariantCount);
    for (size_t i = 0; i < identity.size(); ++i) identity[i] = (uint32_t)i;
    Expect(d.maskToTile == lemon::ecs::BuildAutotileTable(identity),
           "sample: table matches engine 47-class rule (canonical index order)");
    std::set<uint64_t> spriteGuids;
    for (const auto& t : d.tiles) spriteGuids.insert(t.spriteGuid);
    Expect(spriteGuids.size() == 48, "sample: 48 distinct tile sprite GUIDs");
    uint32_t png = 0, meta = 0;
    for (uint32_t i = 0; i < 47; ++i) {
        char name[16];
        std::snprintf(name, sizeof(name), "v%02u.png", i);
        if (fs::exists(dir / name)) ++png;
        if (fs::exists(dir / (std::string(name) + ".meta"))) ++meta;
    }
    if (fs::exists(dir / "empty.png")) ++png;
    if (fs::exists(dir / "empty.png.meta")) ++meta;
    Expect(png == 48 && meta == 48, "sample: 47 variant + empty png/meta present");
    Expect(fs::exists(dir / "README.md"), "sample: README present");
    Expect(fs::exists(fs::path(LEMON_SOURCE_DIR) / "tools/gen-autotile-assets.mjs"),
           "sample: generator present");
}

// ---- 批⑤：流场（NavField BFS/采样/摊销/孪生/早退）----

struct NavTestMap {
    TilemapData tm;
    explicit NavTestMap(uint32_t w, uint32_t h, uint32_t cell = 32) {
        tm.w = w;
        tm.h = h;
        tm.cell = cell;
        tm.tiles.assign((size_t)w * h, 0);
        tm.walkable.assign((size_t)w * h, 1);
        tm.resolved = true;
        tm.resolveEpoch = 1;
    }
    uint32_t Idx(uint32_t x, uint32_t y) const { return y * tm.w + x; }
    void Wall(uint32_t x, uint32_t y) { tm.walkable[Idx(x, y)] = 0; }
    void Build(std::vector<uint32_t> goals, std::vector<uint32_t> blockers = {}) {
        std::sort(goals.begin(), goals.end());
        std::sort(blockers.begin(), blockers.end());
        NavInputs in;
        in.goals = std::move(goals);
        in.blockers = std::move(blockers);
        BuildNavField(tm, in, NavSignature(tm, in));
    }
};

TilemapData* InstallNavMap(Scene& s, uint32_t w, uint32_t h, uint32_t cell = 32) {
    auto tm = std::make_unique<TilemapData>();
    tm->w = w;
    tm->h = h;
    tm->cell = cell;
    tm->tiles.assign((size_t)w * h, 0);
    tm->walkable.assign((size_t)w * h, 1);
    tm->resolved = true;
    tm->resolveEpoch = 1;
    TilemapData* raw = tm.get();
    s.SetTilemap(std::move(tm));
    return raw;
}

void TestNavFieldBfs() {
    // 7×5：墙列 x=3（y=2 留门洞）+ (0,0) 孤立可走口袋（(1,0)/(0,1) 墙）
    NavTestMap m(7, 5);
    for (uint32_t y = 0; y < 5; ++y)
        if (y != 2) m.Wall(3, y);
    m.Wall(1, 0);
    m.Wall(0, 1);
    m.Build({m.Idx(6, 2)});
    const NavField& f = m.tm.nav;
    Expect(f.w == 7 && f.h == 5 && !f.Empty(), "nav: build dims");
    Expect(f.epoch == 1 && f.rebuilds == 1 && f.inputSig != 0, "nav: epoch/rebuild/sig stamped");
    Expect(f.integration[m.Idx(6, 2)] == 0 && f.dir[m.Idx(6, 2)] == Vec2::Zero(),
           "nav: goal dist 0 + zero dir");
    Expect(f.integration[m.Idx(5, 2)] == 1, "nav: dist 1 west of goal");
    Expect(f.integration[m.Idx(4, 2)] == 2 && f.integration[m.Idx(3, 2)] == 3,
           "nav: gap corridor distances");
    Expect(f.integration[m.Idx(2, 2)] == 4 && f.integration[m.Idx(0, 2)] == 6,
           "nav: distances through the gap");
    Expect(f.integration[m.Idx(0, 0)] == UINT32_MAX && f.dir[m.Idx(0, 0)] == Vec2::Zero(),
           "nav: isolated walkable pocket = unreachable + zero dir");
    Expect(f.integration[m.Idx(3, 0)] == UINT32_MAX, "nav: wall cell unreachable");
    Expect(f.dir[m.Idx(2, 2)] == Vec2{1, 0} && f.dir[m.Idx(3, 2)] == Vec2{1, 0},
           "nav: dir points to lower integration (east toward goal)");

    // 平局固定邻域序 N/E/S/W：goal(0,0) 下 (1,1) 的 N/E 两邻 dist 1 → 取 N
    NavTestMap t(3, 3);
    t.Build({t.Idx(0, 0)});
    Expect(t.tm.nav.integration[t.Idx(1, 0)] == 1 &&
               t.tm.nav.integration[t.Idx(0, 1)] == 1,
           "nav: tie fixture neighbors dist 1");
    Expect(t.tm.nav.dir[t.Idx(1, 1)] == Vec2{0, -1},
           "nav: tie broken by fixed N/E/S/W order");
}

void TestNavFieldMultiGoalAndSolidGoal() {
    // 7×3：目标 A = (1,0) 落 solid 格（基地可占不可走），目标 B = (6,2)
    NavTestMap m(7, 3);
    m.Wall(1, 0);
    m.Build({m.Idx(1, 0), m.Idx(6, 2)});
    const NavField& f = m.tm.nav;
    Expect(f.integration[m.Idx(1, 0)] == 0, "nav: solid goal still seeded dist 0");
    Expect(f.integration[m.Idx(0, 0)] == 1 && f.dir[m.Idx(0, 0)] == Vec2{1, 0},
           "nav: walkable neighbor points into solid goal");
    Expect(f.integration[m.Idx(4, 2)] == 2, "nav: multi-goal nearest source");
    Expect(SampleNavField(f, 32.0f, Vec2{16.0f, 16.0f}) == Vec2{1, 0},
           "nav: sampling near solid goal keeps direction");

    // NavBlocker 优先：目标格被阻挡 = 不产场
    NavTestMap b(5, 3);
    b.Build({b.Idx(2, 1)}, {b.Idx(2, 1)});
    Expect(b.tm.nav.integration[b.Idx(2, 1)] == UINT32_MAX &&
               b.tm.nav.dir[b.Idx(1, 1)] == Vec2::Zero(),
           "nav: blocked goal yields no field");
}

void TestNavFieldBlockerReroute() {
    NavTestMap m(5, 3);
    m.Build({m.Idx(4, 1)}, {m.Idx(2, 1)});
    const NavField& f = m.tm.nav;
    Expect(f.walkable[m.Idx(2, 1)] == 0, "nav: blocker excluded from walkable snapshot");
    Expect(f.integration[m.Idx(2, 1)] == UINT32_MAX, "nav: blocked cell unreachable");
    Expect(f.integration[m.Idx(3, 1)] == 1, "nav: cell in front of goal");
    Expect(f.integration[m.Idx(0, 1)] == 6, "nav: blocked corridor reroutes around");
    Expect(f.dir[m.Idx(0, 1)] == Vec2{0, -1},
           "nav: reroute direction tie N/E/S/W picks north");

    // 签名与格集序无关（乱序 + 重复 → 同签名；集合变化 → 不同签名）。
    // review 2026-11-10（M9-b5-R4）：原 a、b 字面完全相同 = 恒真断言，未测到注释
    // 宣称的性质；NavSignature 自身也不排序，性质全靠调用方纪律。现两侧补齐。
    NavInputs a;
    a.goals = {m.Idx(4, 1), m.Idx(0, 2)}; // 升序（正常路径零分配）
    a.blockers = {m.Idx(2, 1)};
    NavInputs b;
    b.goals = {m.Idx(0, 2), m.Idx(4, 1), m.Idx(4, 1)}; // 同集、乱序 + 重复
    b.blockers = {m.Idx(2, 1), m.Idx(2, 1)};
    Expect(NavSignature(m.tm, a) == NavSignature(m.tm, b),
           "nav: signature independent of order and duplicates");
    b.goals.push_back(m.Idx(0, 0));
    Expect(NavSignature(m.tm, a) != NavSignature(m.tm, b), "nav: signature tracks goals");
}

void TestNavFieldUnorderedInputs() {
    // review 2026-11-10（M9-b5-R4）：公开建场 API 直接接乱序/重复输入，不得
    // 依赖 GatherNavInputs 的排序纪律（BlockedContains 走 binary_search）。
    NavTestMap m(7, 3);
    const uint32_t goal = m.Idx(6, 1);
    const uint32_t blockerA = m.Idx(3, 1);
    const uint32_t blockerB = m.Idx(2, 1);
    NavInputs in;
    in.goals = {goal, goal};                      // 重复目标
    in.blockers = {blockerA, blockerB, blockerA}; // 乱序 + 重复
    NavField f;
    BuildNavField(m.tm, in, 12345, f);
    Expect(f.walkable[blockerA] == 0 && f.walkable[blockerB] == 0,
           "nav: unordered/duplicate blockers still applied");
    Expect(f.integration[goal] == 0 && f.integration[m.Idx(5, 1)] == 1,
           "nav: duplicate goal seeds once and field expands");
    Expect(f.inputSig == 12345, "nav: preview field stamps caller sig");

    // 乱序 blockers 必须仍能命中「阻挡目标」语义（修前 binary_search 漏判 → 产场）
    NavInputs blockedGoal;
    blockedGoal.goals = {blockerA};
    blockedGoal.blockers = {blockerA, m.Idx(0, 0), blockerB}; // 降序/乱序
    NavField f2;
    BuildNavField(m.tm, blockedGoal, 999, f2);
    Expect(f2.integration[blockerA] == UINT32_MAX,
           "nav: unordered blocker list suppresses blocked goal");
}

void TestNavFieldLongPathNoSaturation() {
    // review 2026-11-10（M9-b5-R3）：u16 在 65534 饱和后，饱和区四邻积分相同
    // → dir 全零 → 远处单位停住。600×256 蛇形迷宫路径 ≈ 599×128 = 76672。
    constexpr uint32_t kW = 600, kH = 256;
    NavTestMap m(kW, kH);
    for (uint32_t y = 1; y < kH; y += 2) {
        const uint32_t gate = ((y / 2) % 2 == 0) ? kW - 1 : 0;
        for (uint32_t x = 0; x < kW; ++x)
            if (x != gate) m.Wall(x, y);
    }
    m.Build({m.Idx(0, 0)});
    const NavField& f = m.tm.nav;
    uint32_t beyond = 0, beyondWithDir = 0, maxDist = 0;
    for (size_t i = 0; i < f.integration.size(); ++i) {
        if (f.integration[i] == UINT32_MAX) continue;
        if (f.integration[i] > maxDist) maxDist = f.integration[i];
        if (f.integration[i] <= 65534) continue;
        ++beyond;
        if (!(f.dir[i] == Vec2::Zero())) ++beyondWithDir;
    }
    Expect(maxDist > 65534, "nav: snake maze path exceeds old u16 saturation ceiling");
    Expect(beyond > 0 && beyond == beyondWithDir,
           "nav: every post-65534 cell keeps a direction (u32 no saturation)");
}

void TestNavFieldSample() {
    NavTestMap m(4, 1);
    m.Build({m.Idx(3, 0)});
    const NavField& f = m.tm.nav;
    const float cell = 32.0f;
    Expect(SampleNavField(f, cell, Vec2{0.5f * cell, 0.5f * cell}) == Vec2{1, 0},
           "sample: cell center = cell dir");
    Expect(SampleNavField(f, cell, Vec2{1.0f * cell, 0.5f * cell}) == Vec2{1, 0},
           "sample: boundary blend of same-dir cells");

    // 墙格权重排除（D-⑤c：双线性合成不得指穿墙）——手工场：A 可走 dir 左、
    // W 墙带陈旧 dir 右；边界点 50/50 采样只应得左。删掉 walkable 判即得零/右。
    NavField wf;
    wf.w = 2;
    wf.h = 1;
    wf.walkable = {1, 0};
    wf.integration = {5, 3};
    wf.dir = {Vec2{-1, 0}, Vec2{1, 0}};
    Expect(SampleNavField(wf, cell, Vec2{1.0f * cell, 0.5f * cell}) == Vec2{-1, 0},
           "sample: wall cell weight excluded (no through-wall vector)");

    NavField allWall;
    allWall.w = 2;
    allWall.h = 2;
    allWall.walkable.assign(4, 0);
    allWall.integration.assign(4, 3);
    allWall.dir.assign(4, Vec2{1, 0});
    Expect(SampleNavField(allWall, cell, Vec2{cell, cell}) == Vec2::Zero(),
           "sample: all four excluded = zero");
    Expect(SampleNavField(f, cell, Vec2{-cell, -cell}) == Vec2::Zero(),
           "sample: outside grid = zero");
}

void TestNavSystemRebuildAmortized() {
    World world(WorldDesc{7, 1});
    world.InstallDefaultSystems();
    Scene& s = world.CreateScene("nav-rebuild");
    world.SetActiveScene(&s);
    TilemapData* tm = InstallNavMap(s, 8, 8);

    Entity goal = s.Create();
    s.Emplace<Transform2D>(goal, Transform2D{{16, 16}});
    s.Emplace<NavGoal>(goal);
    Entity fol = s.Create();
    s.Emplace<Transform2D>(fol, Transform2D{{64, 64}});
    s.Emplace<Velocity>(fol);
    s.Emplace<FlowFollower>(fol, FlowFollower{100.0f});

    for (uint32_t f = 0; f < 60; ++f) {
        s.Get<Transform2D>(goal).pos = Vec2{(float)(16 + (int)(f % 4) * 32), 16.0f};
        world.Step(1.0f / 60.0f);
    }
    // 首建 tick 1 + 变更窗（15 tick）→ 1/16/31/46 = 恰 4 次
    Expect(tm->nav.rebuilds == 4, "nav: amortized rebuild = 4 over 60 ticks (<=4/s)");
    Expect(!tm->nav.Empty() && !tm->nav.dir.empty() && tm->nav.inputSig != 0,
           "nav: field built");
    Expect(LengthSq(s.Get<Velocity>(fol).v) > 0.0f, "nav: follower sampled into Velocity");

    // 静止目标：消化完结余变更后零重建
    for (int f = 0; f < 15; ++f) world.Step(1.0f / 60.0f);
    const uint32_t before = tm->nav.rebuilds;
    for (int f = 0; f < 60; ++f) world.Step(1.0f / 60.0f);
    Expect(tm->nav.rebuilds == before, "nav: static inputs = zero rebuilds");
    Expect(tm->nav.maxBuildMs > 0.0, "nav: rebuild timing recorded");

    // 地形代数变更（落笔/重解析同口径）→ 下一窗重建
    ++tm->resolveEpoch;
    for (int f = 0; f < 15 && tm->nav.rebuilds == before; ++f) world.Step(1.0f / 60.0f);
    Expect(tm->nav.rebuilds == before + 1, "nav: terrain epoch change triggers rebuild");
}

void TestNavSystemEarlyExitAndHash() {
    // A) 无 tilemap：follower+goal 在场也零写（既有场景逐位不变）
    {
        World world(WorldDesc{1, 1});
        world.InstallDefaultSystems();
        Scene& s = world.CreateScene("nav-none");
        world.SetActiveScene(&s);
        Entity e = s.Create();
        s.Emplace<Transform2D>(e, Transform2D{{5, 5}});
        s.Emplace<Velocity>(e);
        s.Emplace<FlowFollower>(e, FlowFollower{50.0f});
        Entity g = s.Create();
        s.Emplace<Transform2D>(g, Transform2D{{10, 10}});
        s.Emplace<NavGoal>(g);
        const uint64_t h0 = ComputeStateHash(s);
        for (int i = 0; i < 10; ++i) world.Step(1.0f / 60.0f);
        Expect(ComputeStateHash(s) == h0, "nav: no tilemap early exit = zero drift");
    }
    // B) 有图无 follower：不建场（早退在收集输入之前）
    {
        World world(WorldDesc{2, 1});
        world.InstallDefaultSystems();
        Scene& s = world.CreateScene("nav-idle");
        world.SetActiveScene(&s);
        TilemapData* tm = InstallNavMap(s, 8, 8);
        Entity g = s.Create();
        s.Emplace<Transform2D>(g, Transform2D{{16, 16}});
        s.Emplace<NavGoal>(g);
        const uint64_t h0 = ComputeStateHash(s);
        for (int i = 0; i < 10; ++i) world.Step(1.0f / 60.0f);
        Expect(tm->nav.Empty(), "nav: no follower = no field build");
        Expect(ComputeStateHash(s) == h0, "nav: no follower = zero drift");
    }
}

// C) 的载体：TilemapData 独立不挂 Scene 时哈希由 Scene 决定；这里用最小场景验证
void TestNavFieldNotHashed() {
    World world(WorldDesc{3, 1});
    Scene& s = world.CreateScene("nav-hash-src");
    TilemapData* tm = InstallNavMap(s, 6, 6);
    tm->tiles.assign(36, 0);
    const uint64_t h0 = ComputeStateHash(s);
    NavTestMap m(6, 6);
    m.Build({m.Idx(5, 5)});
    Expect(ComputeStateHash(s) == h0, "nav: external build never touches scene hash");
    // 场景内建场同样不入哈希
    s.SetTilemap(std::make_unique<TilemapData>(m.tm));
    const uint64_t h1 = ComputeStateHash(s);
    BuildNavField(*s.Tilemap(), NavInputs{{s.Tilemap()->w * 5 + 5}, {}}, 77);
    Expect(ComputeStateHash(s) == h1, "nav: scene nav field not hashed");
}

void TestNavTwinWorldLockstep() {
    const auto run = [](int threads, std::vector<uint64_t>& hashes) {
        World world(WorldDesc{11, threads});
        world.InstallDefaultSystems();
        Scene& s = world.CreateScene("nav-twin");
        world.SetActiveScene(&s);
        TilemapData* tm = InstallNavMap(s, 16, 16);
        for (uint32_t y = 0; y < 16; ++y)
            if (y != 8) tm->walkable[y * 16 + 5] = 0; // 竖墙 + 中门
        for (uint32_t y = 2; y < 14; y += 4) tm->walkable[y * 16 + 10] = 0; // 柱阵

        Entity goal = s.Create();
        s.Emplace<Transform2D>(goal, Transform2D{{48, 48}});
        s.Emplace<NavGoal>(goal);
        for (uint32_t i = 0; i < 32; ++i) {
            Entity e = s.Create();
            s.Emplace<Transform2D>(e, Transform2D{{32.0f + (float)(i % 8) * 48.0f,
                                                   32.0f + (float)(i / 8) * 64.0f}});
            s.Emplace<Velocity>(e);
            s.Emplace<FlowFollower>(e, FlowFollower{80.0f + (float)i});
        }
        hashes.reserve(240);
        for (uint32_t f = 0; f < 240; ++f) {
            s.Get<Transform2D>(goal).pos =
                Vec2{(float)(48 + (int)((f / 10) % 2) * 96), 48.0f};
            world.Step(1.0f / 60.0f);
            hashes.push_back(ComputeStateHash(s));
        }
    };
    std::vector<uint64_t> single, multi;
    run(1, single);
    run(4, multi);
    Expect(single.size() == 240 && multi.size() == 240, "nav-twin: frame count");
    Expect(single == multi,
           "nav-twin: threads 1 vs 4 lockstep (rebuild + sampling determinism)");
}

void TestNavComponentsAndHashGate() {
    RegisterAllComponents();
    auto& reg = ComponentRegistry::Instance();
    const ComponentMeta* ff = reg.Find("FlowFollower");
    const ComponentMeta* ng = reg.Find("NavGoal");
    const ComponentMeta* nb = reg.Find("NavBlocker");
    Expect(ff && ff->id == 34 && ff->sizeOf == 4 && ff->fieldCount == 1,
           "nav-comp: FlowFollower id 34 / 4B / speed");
    Expect(ng && ng->id == 35 && ng->sizeOf == 1 && ng->fieldCount == 0,
           "nav-comp: NavGoal id 35 tag");
    Expect(nb && nb->id == 36 && nb->sizeOf == 1 && nb->fieldCount == 0,
           "nav-comp: NavBlocker id 36 tag");
    Expect(!ng->hashWhenEmpty && !nb->hashWhenEmpty && ff->hashWhenEmpty == false,
           "nav-comp: new components hash only when present");
    Expect(reg.Find("Transform2D")->hashWhenEmpty,
           "nav-comp: existing components keep unconditional name hash");

    World w;
    Scene& s = w.CreateScene("nav-hash-gate");
    Entity e = s.Create();
    s.Emplace<Transform2D>(e, Transform2D{{1, 2}});
    const uint64_t h0 = ComputeStateHash(s);
    s.Emplace<NavGoal>(e);
    const uint64_t h1 = ComputeStateHash(s);
    Expect(h1 != h0, "nav-comp: tag presence contributes to hash");
    s.Remove<NavGoal>(e);
    Expect(ComputeStateHash(s) == h0,
           "nav-comp: empty nav pools restore exact hash stream (zero re-record)");
}

void TestNavComponentsArchive() {
    World w;
    Scene& s = w.CreateScene("nav-archive");
    Entity e = s.Create();
    s.Emplace<Transform2D>(e, Transform2D{{32, 32}});
    s.Emplace<FlowFollower>(e, FlowFollower{42.0f});
    s.Emplace<NavGoal>(e);
    s.Emplace<NavBlocker>(e);
    const std::string json = SceneArchive::Save(s);
    Expect(json.find("\"FlowFollower\"") != std::string::npos &&
               json.find("\"NavGoal\"") != std::string::npos &&
               json.find("\"NavBlocker\"") != std::string::npos,
           "nav-archive: tags serialized by name");
    Scene s2("nav-load");
    Expect(SceneArchive::Load(s2, json), "nav-archive: load ok");
    uint32_t hits = 0;
    s2.Each([&](Entity le) {
        if (const FlowFollower* ff = s2.TryGet<FlowFollower>(le)) {
            ++hits;
            Expect(ff->speed == 42.0f, "nav-archive: speed roundtrip");
            Expect(s2.Has<NavGoal>(le) && s2.Has<NavBlocker>(le),
                   "nav-archive: tags roundtrip");
        }
    });
    Expect(hits == 1, "nav-archive: one follower after roundtrip");
}

} // namespace

void RunTilemapTests() {
    TestRleGoldenVectors();
    TestRleRoundtrip();
    TestRleRejectFamily();
    TestRleMaxVal();
    TestTilemapDims();
    TestSceneTilemapHolder();
    TestTilemapArchiveRoundtrip();
    TestTilemapReplaceSemantics();
    TestTilemapBadSeg();
    TestTilemapStaged();
    TestTilemapStateHash();
    TestTilesetParse();
    TestTilesetTypeRegistration();
    TestTilemapAsyncSyncTwin();
    TestTilemapDerivedQueries();
    TestTilemapResolve();
    TestAutotileRule();
    TestAutotilePaint();
    TestTilemapResolveAutotileSnapshot();
    TestAutotileSampleAsset();
    TestNavFieldBfs();
    TestNavFieldMultiGoalAndSolidGoal();
    TestNavFieldBlockerReroute();
    TestNavFieldUnorderedInputs();      // review 2026-11-10 R4
    TestNavFieldLongPathNoSaturation(); // review 2026-11-10 R3
    TestNavFieldSample();
    TestNavSystemRebuildAmortized();
    TestNavSystemEarlyExitAndHash();
    TestNavFieldNotHashed();
    TestNavTwinWorldLockstep();
    TestNavComponentsAndHashGate();
    TestNavComponentsArchive();
}