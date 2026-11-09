// Lemon 引擎单测 — TilemapTests — M9 批①：Tilemap 数据面（ADR-021 S2/S3）
// 域（T1 RLE：黄金向量冻结字母表 / 往返不动点 / 坏数据族拒载 / maxVal 值域 /
// 宽容形；T2 数据：维度钳 / Scene 持有替换清空；T3 档案：段 roundtrip / 替换
// 语义 / 坏段拒载 / Staged 承载 / 异步同步孪生）。T4 续接哈希钉板（批文件 §4）。
#include "TestFramework.h"

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "Components/CoreComponents.h"
#include "Assets/AssetTypes.h"
#include "Assets/PlayCaches.h" // 批②：ResolveTilemap
#include "Assets/TilesetAsset.h"
#include "Core/Process.h"
#include "ECS/Scene.h"
#include "ECS/SceneMembership.h"
#include "ECS/StateHash.h"
#include "ECS/Tilemap.h"
#include "ECS/World.h"
#include "Serialization/SceneArchive.h"
#include "Serialization/TilemapCodec.h"

using namespace lemon::ecs;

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
    // 合法夹具（maskToTile 256 项程序化生成）
    std::string mask = "[";
    for (int i = 0; i < 256; ++i) {
        if (i) mask += ",";
        mask += std::to_string(i % 2);
    }
    mask += "]";
    const std::string good =
        "{\"schemaVersion\":1,\"name\":\"ground\",\"cell\":[32,32],"
        "\"tiles\":[{\"sprite\":\"0123456789abcdef\",\"solid\":false,\"group\":1},"
        "{\"sprite\":\"fedcba9876543210\",\"solid\":true,\"group\":0}],"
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
               d.maskToTile[255] == 1,
           "tileset: autotile table");

    // autotile 可缺 = 纯手动瓦片集；solid/group 缺省默认
    const auto manual = ParseTilesetJson(
        "{\"schemaVersion\":1,\"cell\":[16,16],\"tiles\":[{\"sprite\":\"0123456789abcdef\"}]}");
    Expect(manual.ok && !manual.hasAutotile, "tileset: autotile optional");
    Expect(manual.tiles[0].solid == false && manual.tiles[0].group == 0,
           "tileset: solid/group defaults");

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
}