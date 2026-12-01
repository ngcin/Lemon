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
#include "ECS/TerrainDerive.h"
#include "ECS/TilemapAutotile.h"
#include "ECS/World.h"
#include "Serialization/SceneArchive.h"
#include "Serialization/TilemapCodec.h"
#include "stb_image.h" // M14 批①：整图瓦片集样例 PNG 解码（实现符号在引擎 StbImage.cpp 单 TU）

using namespace lemon::ecs;
using lemon::Vec2; // 批⑤：流场方向断言（lemon::Vec2 别名，ADL 不覆盖类型名）

namespace {

/// M12 批③ 夹具助手：首层（新测试仍显式建层；旧单层夹具一行收口）
TilemapLayer& L0(TilemapData& tm) { return tm.layers.front(); }
const TilemapLayer& L0(const TilemapData& tm) { return tm.layers.front(); }

TilemapLayer MakeLayer(uint32_t id, const char* name, uint64_t tilesetGuid, int16_t order,
                       bool collision, bool enabled, std::vector<uint32_t> tiles) {
    TilemapLayer layer;
    layer.id = id;
    layer.name = name;
    layer.tilesetGuid = tilesetGuid;
    layer.order = order;
    layer.collision = collision;
    layer.enabled = enabled;
    layer.tiles = std::move(tiles);
    return layer;
}

/// M14 批②a：地形层夹具（terrains 为真值；tiles 恒空，collision 缺省 false）
TilemapLayer MakeTerrainLayer(uint32_t id, const char* name, uint64_t tilesetGuid,
                              int16_t order, bool enabled, std::vector<uint32_t> terrains) {
    TilemapLayer layer;
    layer.id = id;
    layer.name = name;
    layer.tilesetGuid = tilesetGuid;
    layer.kind = TilemapLayerKind::Terrain;
    layer.order = order;
    layer.collision = false;
    layer.enabled = enabled;
    layer.terrains = std::move(terrains);
    return layer;
}

/// 派生夹具：单地形定义（id 1 / level 0 / tiles[i] = i，显示瓦下标 = 四角码）
struct TerrainFixture {
    TilemapData tm;
    TerrainFixture(uint32_t w, uint32_t h, std::vector<uint32_t> terrains) {
        tm.w = w;
        tm.h = h;
        tm.cell = 32;
        tm.layers.push_back(
            MakeTerrainLayer(1, "Terrain", 0, 0, true, std::move(terrains)));
        TilemapLayer& layer = tm.layers.front();
        layer.resolved = true;
        TerrainDefSnapshot def;
        def.id = 1;
        def.level = 0;
        for (uint32_t i = 0; i < 16; ++i) def.tiles[i] = i;
        layer.terrainDefs.push_back(def);
        DeriveTerrainDisplay(tm, layer);
        uint32_t dcx = 0, dcy = 0;
        tm.DisplayChunkCounts(layer, dcx, dcy);
        for (TerrainDisplayLevel& dl : layer.displayLevels)
            dl.chunkEpoch.assign((size_t)dcx * dcy, 1);
    }
    TilemapLayer& Layer() { return tm.layers.front(); }
    uint32_t Tile(int32_t vx, int32_t vy) const {
        return tm.layers.front().displayLevels[0].displayTiles[(size_t)vy * (tm.w + 1) +
                                                               (size_t)vx];
    }
};

} // namespace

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
    tm->layers.push_back(MakeLayer(1, "Ground", 123, -32768, true, true,
                                   std::vector<uint32_t>(12, 7)));
    s.SetTilemap(std::move(tm));
    Expect(s.HasTilemap(), "scene: set -> has");
    Expect(s.Tilemap()->w == 4 && s.Tilemap()->FirstLayer()->tiles.size() == 12,
           "scene: values land");
    Expect(s.Tilemap()->FirstLayer()->tilesetGuid == 123, "scene: guid lands");
    Expect(s.Tilemap()->LayerCount() == 1 && s.Tilemap()->FirstLayer()->id == 1,
           "scene: layer identity lands");

    // Set = 全量替换（D-①a 替换语义的持有层前置钉板）
    auto tm2 = std::make_unique<TilemapData>();
    tm2->w = 2;
    tm2->h = 2;
    tm2->cell = 16;
    tm2->layers.push_back(MakeLayer(1, "Ground", 0, -32768, true, true,
                                    std::vector<uint32_t>(4, 0)));
    s.SetTilemap(std::move(tm2));
    Expect(s.Tilemap()->w == 2 && s.Tilemap()->FirstLayer()->tiles.size() == 4,
           "scene: set replaces");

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
        tm->layers.push_back(MakeLayer(1, "Ground", 0x0123456789abcdefull, -32768, true,
                                       true, {0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5}));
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
    const TilemapLayer& layer = L0(*s.Tilemap());
    Expect(layer.id == 1 && layer.name == "Ground" && layer.order == -32768 &&
               layer.collision && layer.enabled,
           "roundtrip: layer identity/order/flags land");
    Expect(layer.tilesetGuid == 0x0123456789abcdefull, "roundtrip: guid land");
    Expect(layer.tiles == std::vector<uint32_t>({0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5}),
           "roundtrip: tiles land");
    Expect(SceneArchive::Save(s) == text, "roundtrip: Save->Load->Save byte fixed point");

    // 无网格档：Save 输出无 tilemap 键（旧档逐位不变的结构性保证）
    const std::string bare = MakeTilemapSceneText("Bare", false);
    Expect(bare.find("tilemap") == std::string::npos, "bare doc: no tilemap key");
    Scene& s2 = w.CreateScene("bare");
    Expect(SceneArchive::Load(s2, bare) && !s2.HasTilemap(), "bare doc: loads tilemap-free");

    // layers 为空 = 无 tilemap（S2）：Save 不写段
    auto emptyLayers = std::make_unique<TilemapData>();
    emptyLayers->w = 2;
    emptyLayers->h = 2;
    emptyLayers->cell = 16;
    Scene& s3 = w.CreateScene("empty-layers");
    s3.SetTilemap(std::move(emptyLayers));
    Expect(SceneArchive::Save(s3).find("tilemap") == std::string::npos,
           "empty layers: no tilemap key in Save");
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
    Expect(s.HasTilemap() && L0(*s.Tilemap()).tiles == std::vector<uint32_t>(4, 0),
           "badseg: good values (v2 migrated to Ground layer)");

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
    Expect(st->Tilemap().w == 4 && L0(st->Tilemap()).tiles.size() == 12,
           "staged: values decoded");

    World w;
    Scene& staging = w.CreateScene("staging");
    while (!st->CreateSlots(staging, 4)) {}
    while (!st->DecodeEntities(staging, 4)) {}
    while (!st->ReleaseDocChunk(1)) {}
    // L25 同款：doc 释放后 tilemap 访问器存活（独立持有）
    Expect(st->HasTilemap() && L0(st->Tilemap()).tiles.size() == 12,
           "staged: tilemap survives doc release");
    Expect(st->EntityCount() == 1, "staged: ledger fallback after release");

    auto st2 = StagedSceneBuild::Parse(MakeTilemapSceneText("S", false));
    Expect(st2 != nullptr && !st2->HasTilemap(), "staged: bare doc has no tilemap");
    Expect(StagedSceneBuild::Parse(TilemapSegDoc("{\"w\":2}")) == nullptr,
           "staged: bad seg fails parse chain");
}

void TestTilemapStateHash() {
    // 四钉板（批文件 §4）：空态零漂移 / 有则分歧 / 移除复原 / 异编码等值；
    // M12 批③ D7：layerCount + 逐层 collision/enabled/tileset/tiles 敏感，
    // name/order/id 不敏感。
    World w;
    Scene& s = w.CreateScene("hash");
    Entity e = s.Create();
    s.Emplace<Transform2D>(e, Transform2D{{1.0f, 2.0f}});
    const uint64_t base = ComputeStateHash(s);

    auto tm = std::make_unique<TilemapData>();
    tm->w = 2;
    tm->h = 2;
    tm->cell = 32;
    tm->layers.push_back(MakeLayer(1, "Ground", 99, -32768, true, true, {0, 1, 2, 3}));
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

    // 字段敏感性（D7）：tiles 值 / guid / 维度 / collision / enabled / layerCount
    const uint64_t h0 = ComputeStateHash(sa);
    TilemapLayer& la = L0(*sa.Tilemap());
    la.tiles[0] = 9;
    Expect(ComputeStateHash(sa) != h0, "hash: tile value sensitive");
    la.tiles[0] = 0;
    la.tilesetGuid += 1;
    Expect(ComputeStateHash(sa) != h0, "hash: guid sensitive");
    la.tilesetGuid -= 1;
    sa.Tilemap()->cell += 1;
    Expect(ComputeStateHash(sa) != h0, "hash: cell sensitive");
    sa.Tilemap()->cell -= 1;
    la.collision = false;
    Expect(ComputeStateHash(sa) != h0, "hash: collision flag sensitive");
    la.collision = true;
    la.enabled = false;
    Expect(ComputeStateHash(sa) != h0, "hash: enabled flag sensitive");
    la.enabled = true;
    // 复制后再 push（引用 la 指向 layers[0]，直接 push_back(la) 在扩容时会读已失效引用）
    TilemapLayer layerCopy = la;
    sa.Tilemap()->layers.push_back(std::move(layerCopy)); // 同 tiles 第二层 → layerCount/字节流变
    Expect(ComputeStateHash(sa) != h0, "hash: layer count sensitive");
    sa.Tilemap()->layers.pop_back();

    // name / order / id 不入哈希（D7）。注意：push_back 可能扩容，旧 `la` 引用
    // 已失效——重新取首层引用再改。
    TilemapLayer& la2 = L0(*sa.Tilemap());
    la2.name = "Renamed";
    la2.order = 12;
    la2.id = 77;
    Expect(ComputeStateHash(sa) == h0, "hash: name/order/id excluded (D7)");
    la2.name = "Ground";
    la2.order = -32768;
    la2.id = 1;

    // 多层数组序入流（同层内容换序 → 字节序变）
    World w3;
    Scene& sc = w3.CreateScene("order");
    auto tm2 = std::make_unique<TilemapData>();
    tm2->w = 1;
    tm2->h = 1;
    tm2->cell = 16;
    tm2->layers.push_back(MakeLayer(1, "A", 11, 0, false, true, {1}));
    tm2->layers.push_back(MakeLayer(2, "B", 22, 0, false, true, {2}));
    sc.SetTilemap(std::move(tm2));
    const uint64_t ab = ComputeStateHash(sc);
    std::swap(sc.Tilemap()->layers[0], sc.Tilemap()->layers[1]);
    Expect(ComputeStateHash(sc) != ab, "hash: array order feeds the byte stream (D7)");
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

void TestTilesetSheetParse() {
    using lemon::assets::ParseTilesetJson;
    using lemon::assets::SerializeTilesetJson;
    using lemon::assets::TilesetData;
    // M14 批①：整图瓦片集 + 地形定义正例（批文件 §2.1 形状）；16 瓦全指图集
    std::string tiles16 = "[";
    for (int i = 0; i < 16; ++i) {
        if (i) tiles16 += ",";
        tiles16 += R"({"sprite":"7e5900000000000a","solid":false,"group":0})";
    }
    tiles16 += "]";
    const std::string good =
        "{\"schemaVersion\":1,\"name\":\"grass\",\"cell\":[16,16],"
        "\"sheet\":{\"sprite\":\"7e5900000000000a\"},\"tiles\":" + tiles16 +
        ",\"terrains\":[{\"id\":1,\"name\":\"grass\",\"level\":2,\"blocking\":false,"
        "\"tiles\":[12,15,8,9,0,11,14,7,13,4,1,10,3,2,5,6]}]}";
    const auto d = ParseTilesetJson(good);
    Expect(d.ok && d.error.empty(), "tileset sheet: good parses");
    Expect(d.hasSheet && d.sheetGuid == 0x7e5900000000000aull,
           "tileset sheet: sheet lands");
    Expect(d.terrains.size() == 1 && d.terrains[0].id == 1 &&
               d.terrains[0].name == "grass" && d.terrains[0].level == 2 &&
               !d.terrains[0].blocking && d.terrains[0].tiles[15] == 6,
           "tileset sheet: terrain fields");
    Expect(d.terrains[0].tiles == std::array<uint32_t, 16>{12, 15, 8, 9, 0, 11, 14, 7,
                                                           13, 4, 1, 10, 3, 2, 5, 6},
           "tileset sheet: terrain standard layout table");

    // 校验族：!ok + error 与批文件文案逐字一致（1 瓦夹具足够走各分支）
    const std::string kCodes16 = "[0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0]";
    const std::string kHead =
        R"({"schemaVersion":1,"cell":[16,16],"sheet":{"sprite":"7e5900000000000a"},)"
        R"("tiles":[{"sprite":"7e5900000000000a"}],"terrains":)";
    const auto expectErr = [&](const std::string& text, const char* want, const char* what) {
        const auto r = ParseTilesetJson(text);
        Expect(!r.ok && r.error == want, what);
    };
    expectErr(R"({"schemaVersion":1,"cell":[16,16],"sheet":5,)"
              R"("tiles":[{"sprite":"7e5900000000000a"}]})",
              "tileset: sheet not object", "tileset sheet: sheet not object rejected");
    expectErr(R"({"schemaVersion":1,"cell":[16,16],"sheet":{"sprite":"zzzzzzzzzzzzzzzz"},)"
              R"("tiles":[{"sprite":"7e5900000000000a"}]})",
              "tileset: sheet sprite invalid (16-hex)",
              "tileset sheet: sheet sprite non-hex rejected");
    expectErr(R"({"schemaVersion":1,"cell":[16,16],"sheet":{"sprite":"7e5900000000000a"},)"
              R"("tiles":[{"sprite":"7e5900000000000b"}]})",
              "tileset: sheet/tiles sprite mismatch",
              "tileset sheet: tile sprite differs from sheet rejected");
    expectErr(R"({"schemaVersion":1,"cell":[16,16],"sheet":{"sprite":"7e5900000000000a"},)"
              R"("tiles":[{"sprite":"7e5900000000000a"}],"terrains":5})",
              "tileset: terrains not array", "tileset sheet: terrains non-array rejected");
    expectErr(kHead + "[5]}", "tileset: terrain entry not object",
              "tileset sheet: terrain entry non-object rejected");
    expectErr(kHead + R"([{"id":"1","name":"g","tiles":)" + kCodes16 + "}]}",
              "tileset: terrain id not unsigned", "tileset sheet: terrain id non-unsigned rejected");
    expectErr(kHead + R"([{"id":0,"name":"g","tiles":)" + kCodes16 + "}]}",
              "tileset: terrain id must be >= 1", "tileset sheet: terrain id 0 rejected");
    expectErr(kHead + R"([{"id":1,"name":"a","tiles":)" + kCodes16 +
                  R"(},{"id":1,"name":"b","tiles":)" + kCodes16 + "}]}",
              "tileset: terrain id duplicate", "tileset sheet: duplicate terrain id rejected");
    // M14 批②a（D-②-4）：同等级重复拒载（同 level 子层序无定义）
    expectErr(kHead + R"([{"id":1,"name":"a","level":0,"tiles":)" + kCodes16 +
                  R"(},{"id":2,"name":"b","level":0,"tiles":)" + kCodes16 + "}]}",
              "tileset: terrain level duplicate",
              "tileset sheet: duplicate terrain level rejected");
    expectErr(kHead + R"([{"id":1,"tiles":)" + kCodes16 + "}]}",
              "tileset: terrain name not string", "tileset sheet: missing name rejected");
    expectErr(kHead + R"([{"id":1,"name":"g","level":-1,"tiles":)" + kCodes16 + "}]}",
              "tileset: terrain level not unsigned", "tileset sheet: negative level rejected");
    expectErr(kHead + R"([{"id":1,"name":"g","blocking":1,"tiles":)" + kCodes16 + "}]}",
              "tileset: terrain blocking not bool", "tileset sheet: numeric blocking rejected");
    expectErr(kHead + R"([{"id":1,"name":"g","tiles":[0,0,0,0,0,0,0,0,0,0,0,0,0,0,0]}])" + "}",
              "tileset: terrain tiles must be 16 entries",
              "tileset sheet: 15-entry terrain tiles rejected");
    expectErr(kHead + R"([{"id":1,"name":"g","tiles":[-1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0]}])" +
                  "}",
              "tileset: terrain tile not unsigned",
              "tileset sheet: negative terrain tile rejected");
    expectErr(kHead + R"([{"id":1,"name":"g","tiles":[16,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0]}])" +
                  "}",
              "tileset: terrain tile out of tiles range",
              "tileset sheet: terrain tile out of range rejected");

    // roundtrip：解析 → 序列化 → 再解析，逐字段相等
    const std::string ser = SerializeTilesetJson(d);
    Expect(ser.find("\"sheet\"") != std::string::npos &&
               ser.find("\"terrains\"") != std::string::npos,
           "tileset sheet: serialize emits sheet/terrains");
    const auto rt = ParseTilesetJson(ser);
    Expect(rt.ok && rt.hasSheet && rt.sheetGuid == d.sheetGuid &&
               rt.tiles.size() == d.tiles.size(),
           "tileset sheet: roundtrip head fields");
    Expect(rt.terrains.size() == 1 && rt.terrains[0].id == d.terrains[0].id &&
               rt.terrains[0].name == d.terrains[0].name &&
               rt.terrains[0].level == d.terrains[0].level &&
               rt.terrains[0].blocking == d.terrains[0].blocking &&
               rt.terrains[0].tiles == d.terrains[0].tiles,
           "tileset sheet: roundtrip terrain");
    // 缺省不写键：非图集瓦片集序列化不含 sheet / terrains
    const auto plain = ParseTilesetJson(
        R"({"schemaVersion":1,"cell":[16,16],"tiles":[{"sprite":"0123456789abcdef"},)"
        R"({"sprite":"fedcba9876543210","solid":true}]})");
    const std::string plainSer = SerializeTilesetJson(plain);
    Expect(plain.ok && plainSer.find("\"sheet\"") == std::string::npos &&
               plainSer.find("\"terrains\"") == std::string::npos,
           "tileset sheet: absent keys not serialized");
    // AppendTile：图集瓦片集只接受图集自身 GUID
    TilesetData ad = d;
    const size_t before = ad.tiles.size();
    std::string aerr;
    Expect(!lemon::assets::AppendTile(ad, {0x7e5900000000000bull, false, 0}, &aerr) &&
               aerr == "tileset: sheet/tiles sprite mismatch" && ad.tiles.size() == before,
           "tileset sheet: append foreign sprite rejected");
    std::string aerr2;
    Expect(lemon::assets::AppendTile(ad, {0x7e5900000000000aull, true, 0}, &aerr2) &&
               ad.tiles.size() == before + 1,
           "tileset sheet: append sheet sprite accepted");
}

void TestStandardLayoutMapping() {
    using lemon::assets::StandardLayoutCell;
    using lemon::assets::StandardLayoutRC;
    // 批文件 §3.2：码 → (行,列) 表；4×4 整图格号 = 行×4 + 列
    const std::array<uint32_t, 16> kTable{12, 15, 8, 9, 0, 11, 14, 7,
                                         13, 4, 1, 10, 3, 2, 5, 6};
    bool cellsOk = true;
    for (uint32_t c = 0; c < 16; ++c)
        cellsOk = cellsOk && StandardLayoutCell(c, 4, 0) == kTable[c];
    Expect(cellsOk, "standard layout: cell table (4x4 base 0)");
    uint32_t row = 0, col = 0;
    StandardLayoutRC(0, row, col);
    Expect(row == 3 && col == 0, "standard layout: code 0 = empty tile (3,0)");
    StandardLayoutRC(15, row, col);
    Expect(row == 1 && col == 2,
           "standard layout: code 15 = full tile (x=2,y=1 -> row 1,col 2)");
    StandardLayoutRC(4, row, col);
    Expect(row == 0 && col == 0, "standard layout: code 4 = (0,0)");
    StandardLayoutRC(7, row, col);
    Expect(row == 1 && col == 3, "standard layout: code 7 = (1,3)");
    // 公式 + 逆映射唯一（16 个 (行,列) 两两不同且落在 4×4 内）
    bool formulaOk = true;
    bool rangeOk = true;
    std::set<std::pair<uint32_t, uint32_t>> seen;
    for (uint32_t c = 0; c < 16; ++c) {
        StandardLayoutRC(c, row, col);
        formulaOk = formulaOk && StandardLayoutCell(c, 8, 5) == 5 + row * 8 + col;
        rangeOk = rangeOk && row < 4 && col < 4;
        seen.insert({row, col});
    }
    Expect(formulaOk, "standard layout: cell = base + row*cols + col");
    Expect(seen.size() == 16 && rangeOk,
           "standard layout: inverse mapping unique within 4x4");
}

void TestStandardTerrainHelpers() {
    using lemon::assets::CheckStandardLayout;
    using lemon::assets::MakeStandardTerrain;
    using lemon::assets::SheetLayoutCheck;
    using lemon::assets::StandardLayoutCell;
    using lemon::assets::StandardLayoutRC;
    using lemon::assets::TilesetTerrain;
    // M14 批① 批文件 §3.10：标准布局地形定义 + D-①-4 两项体检（位置映射之外的图形关）
    const TilesetTerrain tr = MakeStandardTerrain(1, "grass", 2, true, 4, 0);
    Expect(tr.id == 1, "standard terrain: id");
    Expect(tr.name == "grass", "standard terrain: name");
    Expect(tr.level == 2, "standard terrain: level");
    Expect(tr.blocking, "standard terrain: blocking");
    Expect(tr.tiles == std::array<uint32_t, 16>{12, 15, 8, 9, 0, 11, 14, 7,
                                                 13, 4, 1, 10, 3, 2, 5, 6},
           "standard terrain: tiles = standard layout table");
    // base/cols 随参数走：16 项逐项 = base + row*cols + col
    const TilesetTerrain wide = MakeStandardTerrain(1, "g", 0, false, 8, 5);
    for (uint32_t c = 0; c < 16; ++c) {
        uint32_t row = 0, col = 0;
        StandardLayoutRC(c, row, col);
        Expect(wide.tiles[c] == 5 + row * 8 + col,
               (std::string("standard terrain: wide tile ") + std::to_string(c)).c_str());
    }

    // 64×64 RGBA：16×16 格全 alpha=128 → 两项都不成立（逐像素严格判等，不做容差）
    constexpr uint32_t kW = 64, kH = 64, kCw = 16, kCh = 16;
    std::vector<uint8_t> px((size_t)kW * kH * 4, 128);
    auto fillCell = [&](uint32_t code, uint8_t alpha) {
        const uint32_t cell = StandardLayoutCell(code, 4, 0);
        const uint32_t x0 = (cell % 4) * kCw, y0 = (cell / 4) * kCh;
        for (uint32_t y = y0; y < y0 + kCh; ++y)
            for (uint32_t x = x0; x < x0 + kCw; ++x) px[((size_t)y * kW + x) * 4 + 3] = alpha;
    };
    SheetLayoutCheck chk = CheckStandardLayout(px.data(), kW, kH, kCw, kCh, 4, 0);
    Expect(!chk.emptyClear, "layout check: half-alpha empty tile fails emptyClear");
    Expect(!chk.fullOpaque, "layout check: half-alpha full tile fails fullOpaque");
    // 码 0 格（StandardLayoutCell(0,4,0) = 12 → x∈[0,16), y∈[48,64)）全透明
    fillCell(0, 0);
    chk = CheckStandardLayout(px.data(), kW, kH, kCw, kCh, 4, 0);
    Expect(chk.emptyClear, "layout check: transparent empty tile passes");
    Expect(!chk.fullOpaque, "layout check: empty-clear alone is not full");
    // 码 15 格（= 6 → x∈[32,48), y∈[16,32)）全不透明 → 两项都过
    fillCell(15, 255);
    chk = CheckStandardLayout(px.data(), kW, kH, kCw, kCh, 4, 0);
    Expect(chk.emptyClear && chk.fullOpaque, "layout check: empty + full pass together");
    // 码 0 格中心一个 alpha=1 像素 → 空瓦不再全透明
    {
        const uint32_t cell = StandardLayoutCell(0, 4, 0);
        const uint32_t ex = (cell % 4) * kCw + kCw / 2;
        const uint32_t ey = (cell / 4) * kCh + kCh / 2;
        px[((size_t)ey * kW + ex) * 4 + 3] = 1;
    }
    chk = CheckStandardLayout(px.data(), kW, kH, kCw, kCh, 4, 0);
    Expect(!chk.emptyClear, "layout check: single alpha=1 pixel fails emptyClear");
    // 空指针 / 零尺寸 = 对应项 false（不崩）
    chk = CheckStandardLayout(nullptr, kW, kH, kCw, kCh, 4, 0);
    Expect(!chk.emptyClear, "layout check: null rgba emptyClear false");
    Expect(!chk.fullOpaque, "layout check: null rgba fullOpaque false");
    chk = CheckStandardLayout(px.data(), 0, kH, kCw, kCh, 4, 0);
    Expect(!chk.emptyClear, "layout check: zero width emptyClear false");
    Expect(!chk.fullOpaque, "layout check: zero width fullOpaque false");
    chk = CheckStandardLayout(px.data(), kW, 0, kCw, kCh, 4, 0);
    Expect(!chk.emptyClear, "layout check: zero height emptyClear false");
    Expect(!chk.fullOpaque, "layout check: zero height fullOpaque false");
    // 块越界（cols=4, base=13：块行 3+3=6 ≥ 图 4 行）→ 两项 false
    chk = CheckStandardLayout(px.data(), kW, kH, kCw, kCh, 4, 13);
    Expect(!chk.emptyClear, "layout check: block out of bounds emptyClear false");
    Expect(!chk.fullOpaque, "layout check: block out of bounds fullOpaque false");
    // cols/base 随参数走：128×64 图（8 列）、base=0，按公式重算两格位置再验
    constexpr uint32_t kWide = 128;
    std::vector<uint8_t> wpx((size_t)kWide * kH * 4, 0);
    auto fillCell8 = [&](uint32_t code, uint8_t alpha) {
        const uint32_t cell = StandardLayoutCell(code, 8, 0);
        const uint32_t x0 = (cell % 8) * kCw, y0 = (cell / 8) * kCh;
        for (uint32_t y = y0; y < y0 + kCh; ++y)
            for (uint32_t x = x0; x < x0 + kCw; ++x)
                wpx[((size_t)y * kWide + x) * 4 + 3] = alpha;
    };
    fillCell8(0, 0);
    fillCell8(15, 255);
    chk = CheckStandardLayout(wpx.data(), kWide, kH, kCw, kCh, 8, 0);
    Expect(chk.emptyClear, "layout check: 8-col sheet empty tile follows cols/base");
    Expect(chk.fullOpaque, "layout check: 8-col sheet full tile follows cols/base");
}

void TestSheetGrassSampleAsset() {
    // M14 批① D-①-7：样例生成器 tools/gen-sheet-tileset.mjs 的产物防锈——
    // 解析 + 规范形钉板（生成器输出 == C++ 序列化器输出）+ 图集切片声明 +
    // 16px 格标准布局两项体检 + 圆角像素钉板
    namespace fs = std::filesystem;
    const fs::path dir = fs::path(LEMON_SOURCE_DIR) / "Samples/Assets/sheet-grass";
    std::ifstream f(dir / "sheet-grass.tileset");
    Expect((bool)f, "sample sheet: sheet-grass.tileset present");
    if (!f) return;
    const std::string text((std::istreambuf_iterator<char>(f)),
                           std::istreambuf_iterator<char>());
    const uint64_t sheet = lemon::assets::HexToGuid("5ee7a1c4d2e30001");
    const auto d = lemon::assets::ParseTilesetJson(text);
    Expect(d.ok, "sample sheet: parses");
    Expect(d.hasSheet && d.sheetGuid == sheet, "sample sheet: sheet guid lands");
    Expect(d.cellW == 16 && d.cellH == 16, "sample sheet: cell 16x16");
    Expect(d.tiles.size() == 16, "sample sheet: 16 tiles");
    bool allSheet = true;
    for (const auto& t : d.tiles) allSheet = allSheet && t.spriteGuid == sheet;
    Expect(allSheet, "sample sheet: every tile points at the sheet sprite");
    Expect(d.terrains.size() == 1 && d.terrains[0].id == 1 &&
               d.terrains[0].name == "grass" && d.terrains[0].level == 0 &&
               !d.terrains[0].blocking,
           "sample sheet: terrain head fields");
    Expect(d.terrains[0].tiles == std::array<uint32_t, 16>{12, 15, 8, 9, 0, 11, 14, 7,
                                                           13, 4, 1, 10, 3, 2, 5, 6},
           "sample sheet: terrain standard layout table");
    // 规范形钉板：生成器输出 == SerializeTilesetJson + "\n"（编辑器回写零漂移）
    Expect(lemon::assets::SerializeTilesetJson(d) + "\n" == text,
           "sample sheet: canonical form == SerializeTilesetJson + newline");
    // 图集 .meta importer 段：网格切片声明（CreateTileset 沿既有网格路径）
    std::ifstream mf(dir / "sheet-grass.png.meta");
    const std::string meta((std::istreambuf_iterator<char>(mf)),
                           std::istreambuf_iterator<char>());
    Expect(meta.find("\"slice\"") != std::string::npos &&
               meta.find("\"grid\"") != std::string::npos &&
               meta.find("\"frames\"") != std::string::npos,
           "sample sheet: png meta declares grid slice frames");
    // 64×64 / 16px 格：标准布局两项体检（空瓦全透明、满瓦全不透明）
    int w = 0, h = 0, comp = 0;
    uint8_t* px = stbi_load((dir / "sheet-grass.png").string().c_str(), &w, &h, &comp, 4);
    Expect(px && w == 64 && h == 64, "sample sheet: png decodes 64x64");
    if (px) {
        const auto chk = lemon::assets::CheckStandardLayout(px, 64, 64, 16, 16, 4, 0);
        Expect(chk.emptyClear && chk.fullOpaque, "sample sheet: standard layout check passes");
        // 圆角钉板：码 8 瓦（标准布局 (行 3, 列 1) → 格 13，x∈[16,32) y∈[48,64)）
        // 左上角 = 圆外透明；右下内侧 = 圆内不透明。码 15 瓦（格 6）整格不透明
        const auto alphaAt = [&](uint32_t x, uint32_t y) {
            return px[((size_t)y * 64 + x) * 4 + 3];
        };
        const uint32_t cell8 = lemon::assets::StandardLayoutCell(8, 4, 0);
        const uint32_t x8 = (cell8 % 4) * 16, y8 = (cell8 / 4) * 16;
        Expect(alphaAt(x8, y8) == 0, "sample sheet: code 8 tile top-left outside rounded corner");
        Expect(alphaAt(x8 + 14, y8 + 14) == 255,
               "sample sheet: code 8 tile inner corner inside rounded corner");
        const uint32_t cell15 = lemon::assets::StandardLayoutCell(15, 4, 0);
        const uint32_t x15 = (cell15 % 4) * 16, y15 = (cell15 / 4) * 16;
        bool fullOpaque = true;
        for (uint32_t y = y15; y < y15 + 16 && fullOpaque; ++y)
            for (uint32_t x = x15; x < x15 + 16; ++x)
                if (alphaAt(x, y) != 255) {
                    fullOpaque = false;
                    break;
                }
        Expect(fullOpaque, "sample sheet: code 15 tile fully opaque");
        stbi_image_free(px);
    }
    Expect(fs::exists(fs::path(LEMON_SOURCE_DIR) / "tools/gen-sheet-tileset.mjs"),
           "sample sheet: generator present");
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
            Expect(L0(*a.s->Tilemap()).tiles == L0(*b.s->Tilemap()).tiles,
                   "twin: tilemap values identical (async integrate == sync build)");
            Expect(L0(*a.s->Tilemap()).tilesetGuid == L0(*b.s->Tilemap()).tilesetGuid,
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
    tm.layers.push_back(MakeLayer(1, "Ground", 0, -32768, true, true,
                                  {0, 0, 1, 0, 0, 1, 1, 0, 0, 0, 0, 0})); // 1 = 墙
    L0(tm).resolved = true;
    L0(tm).tileSolid = {1, 1}; // 测试直接置合并面（本用例不跑 Resolve）
    tm.walkable.assign(12, 1);
    for (size_t i = 0; i < L0(tm).tiles.size(); ++i)
        tm.walkable[i] = L0(tm).tiles[i] == 0 ? 1 : 0;
    tm.collisionActive = true;

    Expect(tm.TileAt(2, 0) == 1, "TileAt row-major hit");
    Expect(tm.TileAt(0, 2) == 0, "TileAt last row");
    Expect(tm.TileAt(-1, 0) == kNoTile, "TileAt negative x rejected");
    Expect(tm.TileAt(4, 0) == kNoTile, "TileAt x==w rejected");
    Expect(tm.TileAt(0, 3) == kNoTile, "TileAt y==h rejected");
    Expect(tm.TileAt(2, 0, 1) == 1 && tm.TileAt(2, 0, 0) == 1,
           "TileAt by layer id / layerId 0 = first");
    Expect(tm.TileAt(2, 0, 99) == kNoTile, "TileAt unknown layer = kNoTile");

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

    // 无已解析层 = 查询全拒（调用方闸 HasResolvedLayer；SDK 桥降级口径在桥层）
    L0(tm).resolved = false;
    Expect(!tm.HasResolvedLayer(), "has-resolved: layer unresolved");
    Expect(!tm.WalkableAt(0, 0), "unresolved WalkableAt false");
    Expect(!tm.WalkableWorld(0.0f, 0.0f), "unresolved WalkableWorld false (no div-by-zero)");
    L0(tm).resolved = true;

    // 无碰撞层（全装饰）= 真空可走（D6 钳制旁路口径）
    L0(tm).collision = false;
    tm.collisionActive = false;
    tm.walkable.assign(12, 1);
    Expect(tm.WalkableAt(2, 0), "no collision layer = all walkable (D6)");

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
    // 多层降级夹具：额外 tileset 条目（guid → abs path；可指向缺失/坏档）
    std::vector<std::pair<uint64_t, std::string>> aux;
    std::vector<lemon::assets::IndexedEntry> sprites;
    void Each(lemon::assets::AssetType type,
              const std::function<void(uint64_t, const std::string&, const std::string&)>& fn)
        const override {
        if (type != lemon::assets::AssetType::Tileset) return;
        if (tilesetGuid != 0) fn(tilesetGuid, "ground.tileset", tilesetAbs);
        for (const auto& [guid, path] : aux) fn(guid, "aux.tileset", path);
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
    tm->layers.push_back(MakeLayer(1, "Ground", src.tilesetGuid, -32768, true, true,
                                   {0, 0, 1, 0, 0, 1, 1, 0}));
    TilemapData* raw = tm.get();
    TilemapLayer& layer = L0(*raw);
    s.SetTilemap(std::move(tm));

    // 无图 no-op（先于解析验证）
    Scene bare("bare");
    const auto st0 = lemon::assets::ResolveTilemap(bare, src);
    Expect(st0.danglingTileset == 0 && st0.danglingSprites == 0 && st0.outOfDomain == 0,
           "resolve: no tilemap = no-op zero stats");

    // 成功路径：合并 walkable 派生 + spriteId 快照 + chunk 代数全置
    const auto st = lemon::assets::ResolveTilemap(s, src);
    Expect(st.danglingTileset == 0 && st.outOfDomain == 0 && st.danglingSprites == 0,
           "resolve: clean stats");
    Expect(layer.resolved, "resolve: layer resolved flag set");
    Expect(layer.tileSpriteIds.size() == 2 && layer.tileSpriteIds[0] == 21 &&
               layer.tileSpriteIds[1] == 22,
           "resolve: spriteId snapshot per tileset index");
    Expect(raw->walkable.size() == 8 && raw->walkable[0] == 1 && raw->walkable[2] == 0 &&
               raw->walkable[5] == 0 && raw->walkable[7] == 1,
           "resolve: merged walkable = !solid derived");
    Expect(raw->collisionActive, "resolve: collision active with one collision layer");
    Expect(raw->chunksX == 1 && raw->chunksY == 1 && layer.chunkEpoch.size() == 1 &&
               layer.chunkEpoch[0] == 1 && raw->resolveEpoch == 1,
           "resolve: chunk dims + epoch first resolve");
    Expect(s.TilemapGen() == 1, "resolve: Scene gen bumped by SetTilemap");

    // 幂等重解析：代数递增（消费侧 epoch 差判脏的根据）；碰撞面逐字节同 → 不 bump
    const uint32_t collisionEpoch0 = raw->collisionEpoch;
    const auto st2 = lemon::assets::ResolveTilemap(s, src);
    Expect(st2.danglingTileset == 0 && raw->resolveEpoch == 2 && layer.chunkEpoch[0] == 2,
           "resolve: re-resolve bumps epoch");
    Expect(raw->collisionEpoch == collisionEpoch0,
           "resolve: identical collision surface does not bump collisionEpoch");
    Expect(s.TilemapGen() == 1, "resolve: re-resolve does not bump Scene gen (no Set)");

    // tileset 查无 → 该层 unresolved + 计数（D-②b / D6 单层降级）
    src.tilesetGuid = 0; // Each 不再产出
    const auto stMiss = lemon::assets::ResolveTilemap(s, src);
    Expect(stMiss.danglingTileset == 1 && !layer.resolved && !raw->HasResolvedLayer(),
           "resolve: missing tileset -> layer unresolved + counted");
    Expect(!raw->collisionActive, "resolve: no resolved collision layer = clamp bypass");
    src.tilesetGuid = layer.tilesetGuid;

    // 坏 JSON → 该层 unresolved（ParseTilesetJson 拒载链）
    put("{not json");
    const auto stBad = lemon::assets::ResolveTilemap(s, src);
    Expect(stBad.danglingTileset == 1 && !layer.resolved,
           "resolve: bad tileset json rejected");

    // 值域越界 → 该层拒载（ADR S2 第二级，批① D-①b 兑现）
    put(kGood);
    layer.tiles[3] = 2; // >= tiles 数(2)
    const auto stOod = lemon::assets::ResolveTilemap(s, src);
    Expect(stOod.outOfDomain == 1 && !layer.resolved,
           "resolve: out-of-domain tile rejects that layer");
    layer.tiles[3] = 0;

    // 个别瓦 sprite 悬空 → 层 resolved=true + 计数（渲染跳过该瓦，碰撞仍依 solid）
    src.sprites = {sa}; // sb 查无
    const auto stDang = lemon::assets::ResolveTilemap(s, src);
    Expect(stDang.danglingSprites == 1 && layer.resolved,
           "resolve: dangling sprite counted");
    Expect(layer.tileSpriteIds[1] == 0 && raw->walkable[2] == 0,
           "resolve: dangling tile spriteId 0 but solid still derived");
    src.sprites = {sa, sb};

    // 多 chunk 维度（33×17 → 3×2 chunk，ceil 除法）
    raw->w = 33;
    raw->h = 17;
    layer.tiles.assign((size_t)33 * 17, 0);
    const auto stMulti = lemon::assets::ResolveTilemap(s, src);
    Expect(stMulti.danglingTileset == 0 && raw->chunksX == 3 && raw->chunksY == 2 &&
               layer.chunkEpoch.size() == 6,
           "resolve: chunk grid ceil-div (33x17 -> 3x2)");
    bool allSame = true;
    for (uint32_t e : layer.chunkEpoch) allSame = allSame && e == raw->resolveEpoch;
    Expect(allSame, "resolve: all chunk epochs = resolveEpoch");

    std::error_code ec;
    fs::remove(tmp, ec);
}

// M14 批①：图集瓦片集解析期（瓦 i ≡ 图集第 i 格 → sliceBase + i；越界 = 悬空降级）
void TestTilemapResolveSheet() {
    namespace fs = std::filesystem;
    using lemon::assets::IndexedEntry;
    const uint64_t kSheetGuid = 0x7e5900000000000aull;
    const uint64_t kTilesetGuid = 0x7e59000000000001ull;
    const fs::path tmp = fs::temp_directory_path() /
                         ("lemon-tilemap-b1s-" + std::to_string(lemon::CurrentProcessId()) +
                          ".tileset");
    auto putSheet = [&](size_t tileCount) {
        std::string body =
            "{\"schemaVersion\":1,\"name\":\"s\",\"cell\":[16,16],"
            "\"sheet\":{\"sprite\":\"7e5900000000000a\"},\"tiles\":[";
        for (size_t i = 0; i < tileCount; ++i) {
            if (i) body += ",";
            body += "{\"sprite\":\"7e5900000000000a\"}";
        }
        body += "]}";
        std::ofstream f(tmp, std::ios::trunc);
        f << body;
    };
    IndexedEntry sheet;
    sheet.guid = kSheetGuid;
    sheet.cellW = 16;
    sheet.cellH = 16;
    sheet.gridCols = 4;
    sheet.gridRows = 4;
    sheet.sliceBase = 100;
    sheet.sliceCount = 16;
    sheet.spriteId = 50;
    auto buildLayer = [&](Scene& s) {
        auto tm = std::make_unique<TilemapData>();
        tm->w = 4;
        tm->h = 2;
        tm->cell = 16;
        tm->layers.push_back(MakeLayer(1, "Ground", kTilesetGuid, -32768, true, true,
                                       std::vector<uint32_t>(8, 0)));
        s.SetTilemap(std::move(tm));
    };
    FakeTilemapSource src;
    src.tilesetGuid = kTilesetGuid;
    src.tilesetAbs = tmp.string();

    // A：16 瓦全在切片内 → sliceBase + i 连号
    putSheet(16);
    src.sprites = {sheet};
    Scene sa("sheet-a");
    buildLayer(sa);
    const auto stA = lemon::assets::ResolveTilemap(sa, src);
    TilemapLayer& la = L0(*sa.Tilemap());
    bool idsA = la.tileSpriteIds.size() == 16;
    for (size_t i = 0; idsA && i < 16; ++i) idsA = la.tileSpriteIds[i] == 100 + i;
    Expect(stA.danglingSprites == 0 && la.resolved,
           "resolve sheet: clean sheet layer resolved");
    Expect(idsA, "resolve sheet: tile i -> sliceBase + i");
    Expect(la.tileSolid.size() == 16, "resolve sheet: solid snapshot sized by tiles");

    // B：20 瓦 > sliceCount 16 → 第 16..19 瓦悬空，层仍 resolved
    putSheet(20);
    Scene sb("sheet-b");
    buildLayer(sb);
    const auto stB = lemon::assets::ResolveTilemap(sb, src);
    TilemapLayer& lb = L0(*sb.Tilemap());
    bool tailZero = lb.tileSpriteIds.size() == 20;
    for (size_t i = 16; tailZero && i < 20; ++i) tailZero = lb.tileSpriteIds[i] == 0;
    Expect(stB.danglingSprites == 4 && lb.resolved && lb.tileSpriteIds[15] == 115 &&
               tailZero,
           "resolve sheet: i >= sliceCount dangles but layer resolved");

    // C：图集条目缺失 → 全部悬空，层仍 resolved
    putSheet(16);
    src.sprites.clear();
    Scene sc("sheet-c");
    buildLayer(sc);
    const auto stC = lemon::assets::ResolveTilemap(sc, src);
    TilemapLayer& lc = L0(*sc.Tilemap());
    bool allZeroC = lc.tileSpriteIds.size() == 16;
    for (size_t i = 0; allZeroC && i < 16; ++i) allZeroC = lc.tileSpriteIds[i] == 0;
    Expect(stC.danglingSprites == 16 && lc.resolved && allZeroC,
           "resolve sheet: missing sheet = all dangling, layer resolved");

    // D：cell 不等（手改档）→ 只 WARN 不拒载，切片号照旧
    IndexedEntry mism = sheet;
    mism.cellW = 8;
    mism.cellH = 8;
    src.sprites = {mism};
    Scene sd("sheet-d");
    buildLayer(sd);
    const auto stD = lemon::assets::ResolveTilemap(sd, src);
    TilemapLayer& ld = L0(*sd.Tilemap());
    Expect(stD.danglingSprites == 0 && ld.resolved && ld.tileSpriteIds[3] == 103,
           "resolve sheet: cell mismatch warns only (slices unchanged)");

    // E：图集未切片（sliceCount 0）→ 全部悬空，不做「cell 0 = 整图」特判
    IndexedEntry unsliced = sheet;
    unsliced.sliceBase = 0;
    unsliced.sliceCount = 0;
    src.sprites = {unsliced};
    Scene se("sheet-e");
    buildLayer(se);
    const auto stE = lemon::assets::ResolveTilemap(se, src);
    TilemapLayer& le = L0(*se.Tilemap());
    bool allZeroE = le.tileSpriteIds.size() == 16;
    for (size_t i = 0; allZeroE && i < 16; ++i) allZeroE = le.tileSpriteIds[i] == 0;
    Expect(stE.danglingSprites == 16 && le.resolved && allZeroE,
           "resolve sheet: unsliced sheet = all dangling (no whole-image fallback)");

    std::error_code ec;
    fs::remove(tmp, ec);
}

// ---- M12 批③：场景 v3 迁移 / 逐层降级 / 合并真值表 / 哨兵 / 安全钳 ----

std::string V3LayerJson(uint32_t id, const char* name, const char* guid, int order,
                        bool collision, bool enabled, const std::string& rle) {
    return std::string("{\"id\":") + std::to_string(id) + ",\"name\":\"" + name +
           "\",\"tileset\":\"" + guid + "\",\"order\":" + std::to_string(order) +
           ",\"collision\":" + (collision ? "true" : "false") +
           ",\"enabled\":" + (enabled ? "true" : "false") + ",\"tiles\":\"" + rle + "\"}";
}

std::string V3Doc(const std::string& layersJson, uint32_t w = 2, uint32_t h = 2,
                  uint32_t cell = 32) {
    return std::string("{\"schemaVersion\":3,\"name\":\"v3\",\"entities\":[],"
                       "\"tilemap\":{\"w\":") +
           std::to_string(w) + ",\"h\":" + std::to_string(h) +
           ",\"cell\":" + std::to_string(cell) + ",\"layers\":" + layersJson + "}}";
}

void TestTilemapSceneV3Migration() {
    // v2 单层平铺段 → v3 layers[0]（Ground / order −32768 / collision+enabled）
    const std::string v2 =
        R"({"schemaVersion":2,"name":"old","entities":[],"tilemap":{"w":2,"h":2,"cell":32,"tileset":"0123456789abcdef","tiles":"0;1;0;1"}})";
    World w;
    Scene& s = w.CreateScene("v2");
    Expect(SceneArchive::Load(s, v2), "v2->v3: load ok");
    Expect(s.HasTilemap() && s.Tilemap()->LayerCount() == 1, "v2->v3: one Ground layer");
    const TilemapLayer& layer = L0(*s.Tilemap());
    Expect(layer.id == 1 && layer.name == "Ground" && layer.order == -32768 &&
               layer.collision && layer.enabled && layer.tilesetGuid == 0x0123456789abcdefull,
           "v2->v3: layer identity/order/flags/tileset");
    Expect(layer.tiles == std::vector<uint32_t>({0, 1, 0, 1}), "v2->v3: tiles preserved");
    const std::string saved = SceneArchive::Save(s);
    Expect(saved.find("\"schemaVersion\":3") != std::string::npos &&
               saved.find("\"layers\"") != std::string::npos &&
               saved.find("\"name\":\"Ground\"") != std::string::npos,
           "v2->v3: Save emits v3 layers");
    Expect(SceneArchive::Load(s, saved) && L0(*s.Tilemap()).tiles ==
                                                 std::vector<uint32_t>({0, 1, 0, 1}),
           "v3: resave roundtrip");

    // 逐级迁移（不再跳级）：v1 → v2（scripts）→ v3（layers）
    std::string text =
        R"({"schemaVersion":1,"name":"ancient","entities":[{"components":{},"script":{"class":"X","guid":0}}],"tilemap":{"w":2,"h":1,"cell":16,"tileset":"0123456789abcdef","tiles":"2x0"}})";
    Expect(SceneArchive::Migrate(text, 1), "v1->v2: migrate ok");
    Expect(text.find("\"schemaVersion\":2") != std::string::npos &&
               text.find("\"scripts\"") != std::string::npos &&
               text.find("\"layers\"") == std::string::npos,
           "v1->v2: per-leg version + scripts, tilemap untouched");
    Expect(SceneArchive::Migrate(text, 2), "v2->v3: migrate ok");
    Expect(text.find("\"schemaVersion\":3") != std::string::npos &&
               text.find("\"layers\"") != std::string::npos,
           "v2->v3: per-leg version + layers");
    Scene& s2 = w.CreateScene("v1");
    Expect(SceneArchive::Load(s2, text), "v1->v3: full chain loads");
    Expect(s2.HasTilemap() && L0(*s2.Tilemap()).tiles == std::vector<uint32_t>({0, 0}) &&
               s2.AliveCount() == 1,
           "v1->v3: tilemap + entity land");

    // layers 为空 = 无 tilemap
    Scene& s3 = w.CreateScene("empty");
    Expect(SceneArchive::Load(s3, V3Doc("[]")), "v3: empty layers loads");
    Expect(!s3.HasTilemap(), "v3: empty layers = no tilemap");

    // 迁移后解析等价：同一 tileset 下 v2 档与 v3 原生档的 tiles / spriteId 快照 /
    // 合并 walkable / collisionActive 逐位同（画面与碰撞等价的机器面）
    namespace fs = std::filesystem;
    const fs::path tmp = fs::temp_directory_path() /
                         ("lemon-tilemap-b3m-" + std::to_string(lemon::CurrentProcessId()) +
                          ".tileset");
    {
        std::ofstream f(tmp, std::ios::trunc);
        f << R"({"schemaVersion":1,"name":"g","cell":[32,32],"tiles":[)"
             R"({"sprite":"0123456789abcdef","solid":false,"group":0},)"
             R"({"sprite":"fedcba9876543210","solid":true,"group":0}]})";
    }
    FakeTilemapSource src;
    src.tilesetGuid = 0x0123456789abcdefull;
    src.tilesetAbs = tmp.string();
    lemon::assets::IndexedEntry sp0;
    sp0.guid = 0x0123456789abcdefull;
    sp0.spriteId = 31;
    lemon::assets::IndexedEntry sp1;
    sp1.guid = 0xfedcba9876543210ull;
    sp1.spriteId = 32;
    src.sprites = {sp0, sp1};
    const std::string v2Doc = R"({"schemaVersion":2,"name":"eq","entities":[],"tilemap":{"w":2,"h":2,"cell":32,"tileset":"0123456789abcdef","tiles":"0;1;0;1"}})";
    const std::string v3Layer =
        V3LayerJson(1, "Ground", "0123456789abcdef", -32768, true, true, "0;1;0;1");
    Scene& mv2 = w.CreateScene("eq-v2");
    Scene& mv3 = w.CreateScene("eq-v3");
    Expect(SceneArchive::Load(mv2, v2Doc) && SceneArchive::Load(mv3, V3Doc("[" + v3Layer + "]")),
           "migration: both docs load");
    const auto r2 = lemon::assets::ResolveTilemap(mv2, src);
    const auto r3 = lemon::assets::ResolveTilemap(mv3, src);
    Expect(r2.danglingTileset == 0 && r3.danglingTileset == 0 && r2.outOfDomain == 0 &&
               r3.outOfDomain == 0,
           "migration: both resolve cleanly");
    Expect(L0(*mv2.Tilemap()).tiles == L0(*mv3.Tilemap()).tiles &&
               L0(*mv2.Tilemap()).tileSpriteIds == L0(*mv3.Tilemap()).tileSpriteIds,
           "migration: tiles + sprite snapshot equivalent");
    Expect(mv2.Tilemap()->walkable == mv3.Tilemap()->walkable &&
               mv2.Tilemap()->collisionActive == mv3.Tilemap()->collisionActive,
           "migration: merged walkable + collision active equivalent");
    std::error_code ec;
    fs::remove(tmp, ec);
}

void TestTilemapLayerResolveDegrade() {
    namespace fs = std::filesystem;
    using lemon::assets::IndexedEntry;
    const fs::path tmp = fs::temp_directory_path() /
                         ("lemon-tilemap-b3d-" + std::to_string(lemon::CurrentProcessId()) +
                          ".tileset");
    const std::string good =
        R"({"schemaVersion":1,"name":"g","cell":[32,32],"tiles":[)"
        R"({"sprite":"7e5900000000000a","solid":false,"group":0},)"
        R"({"sprite":"7e5900000000000b","solid":true,"group":0}]})";
    {
        std::ofstream f(tmp, std::ios::trunc);
        f << good;
    }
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

    Scene s("degrade");
    auto tm = std::make_unique<TilemapData>();
    tm->w = 2;
    tm->h = 2;
    tm->cell = 32;
    // Ground（好 tileset，碰撞）+ Deco（坏 tileset guid，碰撞）
    tm->layers.push_back(
        MakeLayer(1, "Ground", src.tilesetGuid, -32768, true, true, {0, 0, 0, 0}));
    tm->layers.push_back(
        MakeLayer(2, "Deco", 0x7e59000000000099ull, 10, true, true, {0, 0, 0, 0}));
    TilemapData* raw = tm.get();
    s.SetTilemap(std::move(tm));

    int warnDeco = 0;
    auto sink = [](lemon::LogLevel lv, const char* msg, void* ud) {
        if (lv == lemon::LogLevel::Warn && std::strstr(msg, "Deco") != nullptr)
            ++*static_cast<int*>(ud);
    };
    lemon::SetLogSink(sink, &warnDeco);
    const auto st = lemon::assets::ResolveTilemap(s, src);
    lemon::SetLogSink(nullptr, nullptr);
    Expect(st.danglingTileset == 1 && raw->layers[0].resolved &&
               !raw->layers[1].resolved,
           "degrade: only the broken layer degrades");
    Expect(warnDeco >= 1, "degrade: warning names the layer");
    Expect(raw->collisionActive && raw->walkable == std::vector<uint8_t>({1, 1, 1, 1}),
           "degrade: surviving collision layer still merges");
    Expect(raw->HasResolvedLayer(), "degrade: at least one resolved layer (Info gate)");

    // 越域只拒该层：Deco 指向同一好 tileset，但瓦号 5 越域
    raw->layers[1].tilesetGuid = src.tilesetGuid;
    raw->layers[1].tiles[3] = 5;
    const auto st2 = lemon::assets::ResolveTilemap(s, src);
    Expect(st2.outOfDomain == 1 && raw->layers[0].resolved && !raw->layers[1].resolved,
           "degrade: out-of-domain rejects only that layer");

    // 碰撞层全缺 → 全可走 + 钳制旁路（D6）
    raw->layers[0].tilesetGuid = 0x7e59000000000098ull;
    raw->layers[1].tiles[3] = 0;
    raw->layers[1].tilesetGuid = 0x7e59000000000098ull;
    const auto st3 = lemon::assets::ResolveTilemap(s, src);
    Expect(st3.danglingTileset == 2 && !raw->HasResolvedLayer() && !raw->collisionActive,
           "degrade: no resolved layer -> no collision");
    Expect(raw->WalkableAt(0, 0) == false, "degrade: no resolved map queries reject");
    // 全装饰层（碰撞关）仍算已解析：Info=true / 全可走
    raw->layers[0].tilesetGuid = src.tilesetGuid;
    raw->layers[0].collision = false;
    raw->layers[1].tilesetGuid = src.tilesetGuid;
    raw->layers[1].collision = false;
    const auto st4 = lemon::assets::ResolveTilemap(s, src);
    Expect(st4.danglingTileset == 0 && raw->HasResolvedLayer() && !raw->collisionActive,
           "degrade: decorative-only map resolves but no collision");
    Expect(raw->WalkableAt(0, 0) && raw->WalkableAt(1, 1), "degrade: decorative = all walkable");

    std::error_code ec;
    fs::remove(tmp, ec);
}

void TestTilemapMergedWalkable() {
    // 真值表：collision / enabled / resolved / 哨兵 四维（D5/D6）
    TilemapData tm;
    tm.w = 4;
    tm.h = 1;
    tm.cell = 16;
    auto add = [&](uint32_t id, bool collision, bool enabled, bool resolved,
                   std::vector<uint32_t> tiles, std::vector<uint8_t> solid) {
        TilemapLayer l = MakeLayer(id, ("L" + std::to_string(id)).c_str(), 1, 0, collision,
                                   enabled, std::move(tiles));
        l.resolved = resolved;
        l.tileSolid = std::move(solid);
        tm.layers.push_back(std::move(l));
    };
    add(1, true, true, true, {0, 1, 0, 0}, {0, 1});        // cell1 solid
    add(2, true, true, true, {0, 0, 1, 0}, {0, 1});        // cell2 solid
    add(3, true, false, true, {0, 0, 0, 1}, {0, 1});       // disabled → ignored
    add(4, false, true, true, {1, 1, 1, 1}, {0, 1});       // non-collision → ignored
    const bool changed = tm.RebuildMergedWalkable();
    Expect(changed && tm.collisionActive && tm.collisionEpoch == 1,
           "merge: first build sets active + epoch");
    Expect(tm.walkable == std::vector<uint8_t>({1, 0, 0, 1}),
           "merge: AND of enabled collision layers (disabled/non-collision ignored)");

    // 同内容再算 = 逐字节同，不 bump（D5 流场重建门）
    const uint32_t e0 = tm.collisionEpoch;
    Expect(!tm.RebuildMergedWalkable() && tm.collisionEpoch == e0,
           "merge: identical rebuild does not bump collisionEpoch");

    // 哨兵格恒可走（即便该层别处 solid）
    tm.layers[0].tiles[1] = kNoTile;
    Expect(tm.RebuildMergedWalkable() && tm.walkable[1] == 1,
           "merge: sentinel cell is walkable (D4)");

    // 全碰撞层关闭 → collisionActive=false + 全可走
    tm.layers[0].enabled = false;
    tm.layers[1].enabled = false;
    Expect(tm.RebuildMergedWalkable() && !tm.collisionActive &&
               tm.walkable == std::vector<uint8_t>({1, 1, 1, 1}),
           "merge: no enabled collision layer = clamp bypass");

    // 单格重算（落笔路径）：真变才 bump + 多碰撞层叠加
    tm.layers[0].enabled = true;
    tm.layers[1].enabled = true;
    tm.RebuildMergedWalkable();
    const uint32_t e1 = tm.collisionEpoch;
    Expect(!tm.RecomputeWalkableAt(3, 0) && tm.collisionEpoch == e1,
           "merge: cell recompute no-op when value unchanged");
    tm.layers[0].tiles[3] = 1; // layer0 solid → cell3 blocked
    Expect(tm.RecomputeWalkableAt(3, 0) && tm.walkable[3] == 0 &&
               tm.collisionEpoch == e1 + 1,
           "merge: cell recompute applies layer solidity");
    tm.layers[0].tiles[3] = 0; // 取消 → 回可走
    Expect(tm.RecomputeWalkableAt(3, 0) && tm.walkable[3] == 1 &&
               tm.collisionEpoch == e1 + 2,
           "merge: cell recompute restores walkable");
}

void TestTilemapSentinel() {
    const std::string guid = "0123456789abcdef";
    const std::string layer =
        V3LayerJson(1, "Ground", guid.c_str(), -32768, true, true, "4294967295;0;4294967295;1");
    World w;
    Scene& s = w.CreateScene("sentinel");
    Expect(SceneArchive::Load(s, V3Doc("[" + layer + "]")), "sentinel: v3 doc loads");
    const TilemapLayer& l = L0(*s.Tilemap());
    Expect(l.tiles[0] == kNoTile && l.tiles[1] == 0 && l.tiles[2] == kNoTile &&
               l.tiles[3] == 1,
           "sentinel: RLE roundtrip preserves kNoTile");
    const std::string saved = SceneArchive::Save(s);
    Expect(saved.find("4294967295") != std::string::npos, "sentinel: Save encodes sentinel");

    // 解析期：哨兵跳过值域校验；合并 walkable 可走
    namespace fs = std::filesystem;
    const fs::path tmp = fs::temp_directory_path() /
                         ("lemon-tilemap-b3s-" + std::to_string(lemon::CurrentProcessId()) +
                          ".tileset");
    {
        std::ofstream f(tmp, std::ios::trunc);
        f << R"({"schemaVersion":1,"name":"g","cell":[32,32],"tiles":[)"
             R"({"sprite":"0123456789abcdef","solid":true,"group":0},)"
             R"({"sprite":"fedcba9876543210","solid":true,"group":0}]})";
    }
    FakeTilemapSource src;
    src.tilesetGuid = 0x0123456789abcdefull;
    src.tilesetAbs = tmp.string();
    lemon::assets::IndexedEntry sp;
    sp.guid = 0x0123456789abcdefull;
    sp.spriteId = 21;
    lemon::assets::IndexedEntry sp2;
    sp2.guid = 0xfedcba9876543210ull;
    sp2.spriteId = 22;
    src.sprites = {sp, sp2};
    const auto st = lemon::assets::ResolveTilemap(s, src);
    Expect(st.outOfDomain == 0 && l.resolved, "sentinel: resolver skips sentinel");
    Expect(s.Tilemap()->walkable == std::vector<uint8_t>({1, 0, 1, 0}),
           "sentinel: unwritten cells walkable, drawn solid cells blocked");
    Expect(s.Tilemap()->TileAt(0, 0) == kNoTile && s.Tilemap()->TileAt(0, 0, 1) == kNoTile,
           "sentinel: TileAt returns kNoTile");
    std::error_code ec;
    fs::remove(tmp, ec);
}

void TestTilemapLayerLimits() {
    // 安全钳（D-③c）：层名 >63 / id 重复 / name 重复 / order 越 int16 / 层数 / 总格数
    const std::string longName(64, 'a');
    const std::string guid = "0123456789abcdef";
    World w;
    Scene& s = w.CreateScene("limits");
    auto reject = [&](const std::string& layers, const char* what) {
        Expect(!SceneArchive::Load(s, V3Doc(layers)), what);
    };
    reject("[" + V3LayerJson(1, longName.c_str(), guid.c_str(), 0, true, true, "4x0") + "]",
           "limits: layer name > 63 bytes rejected");
    reject("[" + V3LayerJson(0, "A", guid.c_str(), 0, true, true, "4x0") + "]",
           "limits: layer id 0 rejected");
    reject("[" + V3LayerJson(1, "A", guid.c_str(), 0, true, true, "4x0") + "," +
               V3LayerJson(1, "B", guid.c_str(), 1, true, true, "4x0") + "]",
           "limits: duplicate layer id rejected");
    reject("[" + V3LayerJson(1, "A", guid.c_str(), 0, true, true, "4x0") + "," +
               V3LayerJson(2, "A", guid.c_str(), 1, true, true, "4x0") + "]",
           "limits: duplicate layer name rejected");
    reject("[" + V3LayerJson(1, "A", guid.c_str(), 32768, true, true, "4x0") + "]",
           "limits: order > int16 rejected");
    std::string many = "[";
    for (uint32_t i = 0; i < kTilemapMaxLayers + 1; ++i) {
        if (i) many += ",";
        many += V3LayerJson(i + 1, ("L" + std::to_string(i)).c_str(), guid.c_str(), 0,
                            true, true, "4x0");
    }
    many += "]";
    reject(many, "limits: too many layers rejected");
    // 17 × 1024×1024 = 17.8M 格 > 16M
    const uint32_t bigW = 1024, bigH = 1024;
    std::string big = "[";
    for (uint32_t i = 0; i < 17; ++i) {
        if (i) big += ",";
        const std::string rle = std::to_string((uint64_t)bigW * bigH) + "x0";
        big += V3LayerJson(i + 1, ("L" + std::to_string(i)).c_str(), guid.c_str(), 0, true,
                           true, rle);
    }
    big += "]";
    Expect(!SceneArchive::Load(s, V3Doc(big, bigW, bigH)),
           "limits: total layer cells clamp rejected");
}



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
    tm.layers.push_back(MakeLayer(1, "Ground", 0, -32768, true, true,
                                  std::vector<uint32_t>((size_t)w * h, kEmptyTile)));
    TilemapLayer& layer = L0(tm);
    // 合并 walkable 手动置全可走（本夹具只考察落笔同步；初始空瓦 solid 的派生面
    // 由 Resolve 测试覆盖）
    tm.walkable.assign((size_t)w * h, 1);
    tm.collisionActive = true;
    layer.resolved = true;
    tm.chunksX = (w + kTilemapChunk - 1) / kTilemapChunk;
    tm.chunksY = (h + kTilemapChunk - 1) / kTilemapChunk;
    layer.chunkEpoch.assign((size_t)tm.chunksX * tm.chunksY, 1);
    tm.resolveEpoch = 1;
    layer.tileSolid.assign(kEmptyTile + 1, 0);
    layer.tileGroups.assign(kEmptyTile + 1, 0);
    for (uint32_t i = 0; i < kEmptyTile; ++i) layer.tileGroups[i] = 1;
    layer.hasAutotile = true;
    layer.autotileGroup = 1;
    layer.maskToTile = SentinelTable();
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
    TilemapLayer& tl = L0(tm);
    auto u = AutotilePaintGroup(tm, tl, 2, 2);
    Expect(u.changedTiles == 1 && u.bumpedChunks == 1,
           "paint: island = 1 changed cell / 1 chunk");
    Expect(tl.tiles[2 * 5 + 2] == 0, "paint: island -> canonical mask 0 tile");
    Expect(tl.chunkEpoch[0] == 2 && tm.resolveEpoch == 2, "paint: chunk epoch bumped");
    u = AutotilePaintGroup(tm, tl, 3, 2);
    Expect(tl.tiles[2 * 5 + 2] == (uint32_t)CanonicalIndex(kAutotileE),
           "paint: left cell E-connected");
    Expect(tl.tiles[2 * 5 + 3] == (uint32_t)CanonicalIndex(kAutotileW),
           "paint: new cell W-connected");
    Expect(u.changedTiles == 2 && u.bumpedChunks == 1,
           "paint: second cell = 2 net changes / same chunk");

    // 2×2 块四角外角变体（对角位参与）
    TilemapData q = MakeAutotileMap(4, 4);
    AutotilePaintGroup(q, L0(q), 1, 1);
    AutotilePaintGroup(q, L0(q), 2, 1);
    AutotilePaintGroup(q, L0(q), 1, 2);
    AutotilePaintGroup(q, L0(q), 2, 2);
    Expect(L0(q).tiles[1 * 4 + 1] == (uint32_t)CanonicalIndex(28),
           "paint: 2x2 NW outer corner mask 28");
    Expect(L0(q).tiles[1 * 4 + 2] == (uint32_t)CanonicalIndex(112),
           "paint: 2x2 NE outer corner mask 112");
    Expect(L0(q).tiles[2 * 4 + 1] == (uint32_t)CanonicalIndex(7),
           "paint: 2x2 SW outer corner mask 7");
    Expect(L0(q).tiles[2 * 4 + 2] == (uint32_t)CanonicalIndex(193),
           "paint: 2x2 SE outer corner mask 193");

    // 图外 = 不连通（地图角单格 → mask 0，而非四边全连通）
    TilemapData edge = MakeAutotileMap(4, 4);
    AutotilePaintGroup(edge, L0(edge), 0, 0);
    Expect(L0(edge).tiles[0] == 0, "paint: map corner treats map edge as disconnected");

    // 擦除：group0 覆盖中心 → 3×3 内 3 格回退（中心 + 两邻）
    TilemapData e = MakeAutotileMap(5, 5);
    TilemapLayer& el = L0(e);
    AutotilePaintGroup(e, el, 1, 2);
    AutotilePaintGroup(e, el, 2, 2);
    AutotilePaintGroup(e, el, 3, 2);
    Expect(el.tiles[2 * 5 + 2] == (uint32_t)CanonicalIndex(kAutotileE | kAutotileW),
           "paint: line middle E+W");
    u = AutotilePaintTile(e, el, 2, 2, kEmptyTile);
    Expect(u.changedTiles == 3, "paint: erase center reverts 3 cells");
    Expect(el.tiles[2 * 5 + 2] == kEmptyTile && el.tiles[2 * 5 + 1] == 0 &&
               el.tiles[2 * 5 + 3] == 0,
           "paint: erase isolates both ends");

    // walkable 随变体 solid 同步（孤岛变体 solid / 相邻变体可走）
    TilemapData s = MakeAutotileMap(5, 5);
    TilemapLayer& sl = L0(s);
    sl.tileSolid[0] = 1;
    AutotilePaintGroup(s, sl, 2, 2);
    Expect(s.walkable[2 * 5 + 2] == 0, "paint: walkable follows variant solid");
    AutotilePaintGroup(s, sl, 3, 2);
    Expect(s.walkable[2 * 5 + 2] == 1, "paint: walkable restored on variant change");

    // 3×3 块擦中心：9 格净变化 / 跨 4 chunk / 每 chunk 恰 bump 一次
    TilemapData c = MakeAutotileMap(40, 24);
    TilemapLayer& cl = L0(c);
    for (uint32_t y = 14; y <= 16; ++y)
        for (uint32_t x = 14; x <= 16; ++x) AutotilePaintGroup(c, cl, x, y);
    const uint32_t oldResolve = c.resolveEpoch;
    u = AutotilePaintTile(c, cl, 15, 15, kEmptyTile);
    Expect(u.changedTiles == 9, "paint: erase center of 3x3 blob changes 9 cells");
    Expect(u.bumpedChunks == 4, "paint: chunk-boundary blob touches 4 chunks");
    Expect(c.resolveEpoch == oldResolve + 4, "paint: each touched chunk bumps once");
    uint32_t advanced = 0;
    for (uint32_t ep : cl.chunkEpoch)
        if (ep > oldResolve) ++advanced;
    Expect(advanced == 4, "paint: exactly 4 chunks advanced past old epoch");

    // 未解析 / 无 autotile 早退；手动瓦仍可落笔
    TilemapData none = MakeAutotileMap(5, 5);
    TilemapLayer& nl = L0(none);
    nl.resolved = false;
    Expect(AutotilePaintGroup(none, nl, 2, 2).changedTiles == 0, "paint: unresolved no-op");
    nl.resolved = true;
    nl.hasAutotile = false;
    Expect(AutotileRecompute3x3(none, nl, 2, 2).changedTiles == 0,
           "paint: no autotile recompute no-op");
    nl.tileSolid[0] = 1;
    u = AutotilePaintTile(none, nl, 2, 2, 0);
    Expect(u.changedTiles == 1 && none.walkable[2 * 5 + 2] == 0,
           "paint: manual tile write syncs walkable");
    Expect(AutotilePaintTile(none, nl, 5, 0, kEmptyTile).changedTiles == 0,
           "paint: out-of-bounds no-op");
    Expect(AutotilePaintTile(none, nl, 0, 0, 999).changedTiles == 0,
           "paint: tile index out of range no-op");

    // 哨兵落笔：可走 + 3×3 邻格断开（ADR-027 D4；批⑤ 擦除落点）
    TilemapData z = MakeAutotileMap(5, 5);
    TilemapLayer& zl = L0(z);
    AutotilePaintGroup(z, zl, 1, 2);
    AutotilePaintGroup(z, zl, 2, 2);
    AutotilePaintGroup(z, zl, 3, 2);
    u = AutotilePaintTile(z, zl, 2, 2, kNoTile);
    Expect(zl.tiles[2 * 5 + 2] == kNoTile && z.walkable[2 * 5 + 2] == 1,
           "paint: sentinel = unwritten + walkable");
    Expect(zl.tiles[2 * 5 + 1] == 0 && zl.tiles[2 * 5 + 3] == 0,
           "paint: sentinel disconnects autotile neighbours");

    // Recompute3x3 正例：外部直接写瓦（批④ 直写路径）后重算纠正到正确变体
    TilemapData r = MakeAutotileMap(5, 5);
    TilemapLayer& rl = L0(r);
    rl.tiles[2 * 5 + 2] = 46; // 满瓦种子，实为孤岛
    const auto ru = AutotileRecompute3x3(r, rl, 2, 2);
    Expect(ru.changedTiles == 1 && rl.tiles[2 * 5 + 2] == 0,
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
    tm->layers.push_back(MakeLayer(1, "Ground", src.tilesetGuid, -32768, true, true,
                                   {1, 0, 0, 0})); // (0,0) 先落 tile1 → 落笔后变 tile0
    TilemapData* raw = tm.get();
    TilemapLayer& layer = L0(*raw);
    s.SetTilemap(std::move(tm));

    const auto st = lemon::assets::ResolveTilemap(s, src);
    Expect(st.danglingTileset == 0 && layer.resolved, "resolve3: autotile tileset resolves");
    Expect(layer.tileGroups.size() == 2 && layer.tileGroups[0] == 1 &&
               layer.tileGroups[1] == 1,
           "resolve3: tileGroups snapshot");
    Expect(layer.tileSolid.size() == 2 && layer.tileSolid[0] == 0 && layer.tileSolid[1] == 1,
           "resolve3: tileSolid snapshot");
    Expect(layer.hasAutotile && layer.autotileGroup == 1 && layer.maskToTile.size() == 256,
           "resolve3: autotile snapshot");
    Expect(layer.HasEmptyTile() && layer.emptyTile == 1, "resolve3: empty tile snapshot");
    // 解析后落笔可跑通（快照接线实证）
    const auto u = AutotilePaintGroup(*raw, layer, 0, 0);
    Expect(u.changedTiles == 1 && layer.tiles[0] == 0,
           "resolve3: paint consumes resolve snapshot");

    // 重解析换无 autotile 表 → 快照清空（不留旧表）
    {
        std::ofstream f(tmp, std::ios::trunc);
        f << "{\"schemaVersion\":1,\"cell\":[32,32],\"tiles\":["
             "{\"sprite\":\"0123456789abcdef\",\"group\":0}]}";
    }
    layer.tiles.assign(4, 0);
    const auto st2 = lemon::assets::ResolveTilemap(s, src);
    Expect(st2.danglingTileset == 0 && layer.resolved && !layer.hasAutotile &&
               layer.maskToTile.empty() && !layer.HasEmptyTile(),
           "resolve3: re-resolve without autotile clears snapshot");

    // 失败路径清空新快照（坏 JSON）
    {
        std::ofstream f(tmp, std::ios::trunc);
        f << "{bad";
    }
    const auto st3 = lemon::assets::ResolveTilemap(s, src);
    Expect(st3.danglingTileset == 1 && !layer.resolved && layer.tileGroups.empty() &&
               layer.tileSolid.empty() && layer.maskToTile.empty() &&
               layer.emptyTile == UINT32_MAX,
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
        tm.layers.push_back(MakeLayer(1, "Ground", 0, -32768, true, true,
                                      std::vector<uint32_t>((size_t)w * h, 0)));
        L0(tm).resolved = true;
        tm.walkable.assign((size_t)w * h, 1);
        tm.collisionActive = true;
        tm.resolveEpoch = 1;
        tm.collisionEpoch = 1;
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
    tm->layers.push_back(MakeLayer(1, "Ground", 0, -32768, true, true,
                                   std::vector<uint32_t>((size_t)w * h, 0)));
    L0(*tm).resolved = true;
    tm->walkable.assign((size_t)w * h, 1);
    tm->collisionActive = true;
    tm->resolveEpoch = 1;
    tm->collisionEpoch = 1;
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
    ++tm->collisionEpoch;
    for (int f = 0; f < 15 && tm->nav.rebuilds == before; ++f) world.Step(1.0f / 60.0f);
    Expect(tm->nav.rebuilds == before + 1, "nav: terrain epoch change triggers rebuild");
}

// M12 批④（ADR-027 D5）：流场只认合并碰撞面——改非碰撞层不重建，改碰撞层才重建。
void TestNavLayerCollisionGate() {
    World world(WorldDesc{9, 1});
    world.InstallDefaultSystems();
    Scene& s = world.CreateScene("nav-layer-gate");
    world.SetActiveScene(&s);

    auto map = std::make_unique<TilemapData>();
    map->w = 8;
    map->h = 8;
    map->cell = 32;
    TilemapLayer ground = MakeLayer(1, "Ground", 1, -32768, true, true,
                                    std::vector<uint32_t>(64, 0));
    ground.tileSolid = {0, 1};
    ground.tileGroups = {0, 0};
    ground.chunkEpoch.assign(1, 1);
    ground.resolved = true;
    TilemapLayer decor = MakeLayer(2, "Decor", 1, 0, false, true,
                                   std::vector<uint32_t>(64, 0));
    decor.tileSolid = {0, 1};
    decor.tileGroups = {0, 0};
    decor.chunkEpoch.assign(1, 1);
    decor.resolved = true;
    map->layers.push_back(std::move(ground));
    map->layers.push_back(std::move(decor));
    map->chunksX = 1;
    map->chunksY = 1;
    map->resolveEpoch = 1;
    Expect(map->RebuildMergedWalkable() && map->collisionActive &&
               map->collisionEpoch == 1,
           "nav-gate: initial merged surface");
    TilemapData* tm = map.get();
    s.SetTilemap(std::move(map));

    Entity goal = s.Create();
    s.Emplace<Transform2D>(goal, Transform2D{{16, 16}});
    s.Emplace<NavGoal>(goal);
    Entity fol = s.Create();
    s.Emplace<Transform2D>(fol, Transform2D{{224, 224}});
    s.Emplace<Velocity>(fol);
    s.Emplace<FlowFollower>(fol, FlowFollower{80.0f});
    for (int f = 0; f < 3; ++f) world.Step(1.0f / 60.0f);
    Expect(tm->nav.rebuilds == 1, "nav-gate: first build on tick 1");
    const uint32_t base = tm->nav.rebuilds;
    const uint32_t epoch0 = tm->collisionEpoch;

    // 非碰撞层落 solid 瓦：合并 walkable 不变（epoch 不 bump）→ 跨过摊销窗零重建
    const uint32_t cell = 2 * 8 + 3; // (3,2)
    tm->layers[1].tiles[cell] = 1;
    Expect(!tm->RecomputeWalkableAt(3, 2),
           "nav-gate: non-collision layer change leaves merged surface");
    Expect(tm->collisionEpoch == epoch0 && tm->walkable[cell] == 1,
           "nav-gate: non-collision solid tile stays walkable");
    for (int f = 0; f < 60; ++f) world.Step(1.0f / 60.0f);
    Expect(tm->nav.rebuilds == base,
           "nav-gate: non-collision layer change does not rebuild nav field");

    // 碰撞层同格落 solid 瓦：合并碰撞面真变 → epoch bump → 下一窗重建 + 快照同步
    tm->layers[0].tiles[cell] = 1;
    Expect(tm->RecomputeWalkableAt(3, 2),
           "nav-gate: collision layer change moves merged surface");
    Expect(tm->collisionEpoch == epoch0 + 1 && tm->walkable[cell] == 0,
           "nav-gate: collision solid tile blocks merged cell");
    for (int f = 0; f < 15 && tm->nav.rebuilds == base; ++f) world.Step(1.0f / 60.0f);
    Expect(tm->nav.rebuilds == base + 1,
           "nav-gate: collision layer change rebuilds nav next window");
    Expect(tm->nav.walkable.size() == 64 && tm->nav.walkable[cell] == 0,
           "nav-gate: rebuilt field snapshot follows merged surface");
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
    L0(*tm).tiles.assign(36, 0);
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

// ==== M14 批②a：地形层（ADR-029 D1–D4；期望值按 TerrainDerive.h 公式手算）====

void TestTerrainDeriveCases() {
    // 公式：code = Σ [角等级 ≥ L] << i；c0=(vx−1,vy−1) c1=(vx,vy−1)
    // c2=(vx−1,vy) c3=(vx,vy)；code 0 = kNoTile；夹具 tiles[i] = i（瓦号 = 码）。
    // 单格 (2,2)：仅 c3 命中 → 显示 (2,2)=8；c2 → (3,2)=4；c1 → (2,3)=2；
    // c0 → (3,3)=1；其余显示格四角全空。
    {
        std::vector<uint32_t> grid(25, 0);
        grid[2 * 5 + 2] = 1;
        TerrainFixture f(5, 5, grid);
        Expect(f.Tile(2, 2) == 8, "terrain cases: single cell display(2,2) code 8");
        Expect(f.Tile(3, 2) == 4, "terrain cases: single cell display(3,2) code 4");
        Expect(f.Tile(2, 3) == 2, "terrain cases: single cell display(2,3) code 2");
        Expect(f.Tile(3, 3) == 1, "terrain cases: single cell display(3,3) code 1");
        Expect(f.Tile(0, 0) == kNoTile && f.Tile(2, 0) == kNoTile &&
                   f.Tile(4, 4) == kNoTile,
               "terrain cases: single cell unset display cells empty");
        uint32_t nonEmpty = 0;
        for (uint32_t t : f.Layer().displayLevels[0].displayTiles)
            nonEmpty += t != kNoTile ? 1u : 0u;
        Expect(nonEmpty == 4,
               "terrain cases: single cell = four non-empty display cells");
    }
    // 一行 y=2（x 0..4）：显示 (2,2) 角 (1,1)(2,1) 空 + (1,2)(2,2) 满 → 12；
    // 左端 (0,2) 仅 c3 → 8；右端 (5,2) 仅 c2 → 4；下邻 (2,3) 上两角满 → 3；
    // 上邻 (2,1) 四角全空 = kNoTile。
    {
        std::vector<uint32_t> grid(25, 0);
        for (uint32_t x = 0; x < 5; ++x) grid[2 * 5 + x] = 1;
        TerrainFixture f(5, 5, grid);
        Expect(f.Tile(2, 2) == 12, "terrain cases: row display(2,2) code 12");
        Expect(f.Tile(0, 2) == 8, "terrain cases: row left edge code 8");
        Expect(f.Tile(5, 2) == 4, "terrain cases: row right edge code 4");
        Expect(f.Tile(2, 1) == kNoTile, "terrain cases: row upper neighbour empty");
        Expect(f.Tile(2, 3) == 3, "terrain cases: row lower neighbour code 3");
        uint32_t nonEmpty = 0;
        for (uint32_t t : f.Layer().displayLevels[0].displayTiles)
            nonEmpty += t != kNoTile ? 1u : 0u;
        Expect(nonEmpty == 12, "terrain cases: row = 12 non-empty display cells");
    }
    // 2×2 块 (2..3,2..3)：内部格点 (3,3) 四角全满 → 15；外角 (4,4) 仅 c0 → 1；
    // (2,2) 仅 c3 → 8；(2,3) c1+c3 → 10；(3,2) c2+c3 → 12。
    {
        std::vector<uint32_t> grid(25, 0);
        for (uint32_t y = 2; y <= 3; ++y)
            for (uint32_t x = 2; x <= 3; ++x) grid[y * 5 + x] = 1;
        TerrainFixture f(5, 5, grid);
        Expect(f.Tile(3, 3) == 15, "terrain cases: 2x2 block interior code 15");
        Expect(f.Tile(2, 2) == 8, "terrain cases: 2x2 block top-left code 8");
        Expect(f.Tile(4, 4) == 1, "terrain cases: 2x2 block bottom-right code 1");
        Expect(f.Tile(2, 3) == 10, "terrain cases: 2x2 block left edge code 10");
        Expect(f.Tile(3, 2) == 12, "terrain cases: 2x2 block top edge code 12");
        uint32_t nonEmpty = 0;
        for (uint32_t t : f.Layer().displayLevels[0].displayTiles)
            nonEmpty += t != kNoTile ? 1u : 0u;
        Expect(nonEmpty == 9, "terrain cases: 2x2 block = 9 non-empty display cells");
    }
    // 棋盘（(x+y) 偶 = 地形）：对角两例 code 6 / 9 同时出现。
    {
        std::vector<uint32_t> grid(25, 0);
        for (uint32_t y = 0; y < 5; ++y)
            for (uint32_t x = 0; x < 5; ++x) grid[y * 5 + x] = ((x + y) % 2 == 0) ? 1 : 0;
        TerrainFixture f(5, 5, grid);
        Expect(f.Tile(2, 2) == 9, "terrain cases: checkerboard diagonal code 9");
        Expect(f.Tile(2, 1) == 6, "terrain cases: checkerboard diagonal code 6");
    }
    // 内角四例（全 1 底、挖掉显示格 (2,2) 的单个角）→ 15 去对应 bit：
    // 清 (2,2)=c3 → 7；清 (2,1)=c1 → 13；清 (1,2)=c2 → 11；清 (1,1)=c0 → 14。
    {
        const uint32_t kClearX[4] = {2, 2, 1, 1};
        const uint32_t kClearY[4] = {2, 1, 2, 1};
        const uint32_t kWant[4] = {7, 13, 11, 14};
        const char* kWhat[4] = {
            "terrain cases: carved BR corner code 7",
            "terrain cases: carved TR corner code 13",
            "terrain cases: carved BL corner code 11",
            "terrain cases: carved TL corner code 14",
        };
        for (int c = 0; c < 4; ++c) {
            std::vector<uint32_t> grid(25, 1);
            grid[kClearY[c] * 5 + kClearX[c]] = 0;
            TerrainFixture f(5, 5, grid);
            Expect(f.Tile(2, 2) == kWant[c], kWhat[c]);
        }
    }
    // 竖排两格 (2,2)(2,3)：显示 (3,3) 命中 c0+c2 → 5（补齐 16 例最后一码）。
    {
        std::vector<uint32_t> grid(25, 0);
        grid[2 * 5 + 2] = 1;
        grid[3 * 5 + 2] = 1;
        TerrainFixture f(5, 5, grid);
        Expect(f.Tile(3, 3) == 5, "terrain cases: vertical pair left edge code 5");
    }
}

void TestTerrainDeriveLevels() {
    // 定义序 (level 升序, id 升序)：water(1,0) / dirt(2,1) / grass(3,2)；
    // 5×5 全草，中央 (2,2) 泥土，(1,1) 水；夹具 tiles[i] = i。
    TilemapData tm;
    tm.w = 5;
    tm.h = 5;
    tm.cell = 32;
    std::vector<uint32_t> grid(25, 3);
    grid[2 * 5 + 2] = 2;
    grid[1 * 5 + 1] = 1;
    tm.layers.push_back(MakeTerrainLayer(1, "Terrain", 0, 0, true, grid));
    TilemapLayer& layer = tm.layers.front();
    layer.resolved = true;
    auto addDef = [&layer](uint32_t id, uint32_t level) {
        TerrainDefSnapshot def;
        def.id = id;
        def.level = level;
        for (uint32_t i = 0; i < 16; ++i) def.tiles[i] = i;
        layer.terrainDefs.push_back(def);
    };
    addDef(1, 0); // water
    addDef(2, 1); // dirt
    addDef(3, 2); // grass
    DeriveTerrainDisplay(tm, layer);
    uint32_t dcx = 0, dcy = 0;
    tm.DisplayChunkCounts(layer, dcx, dcy);
    for (TerrainDisplayLevel& dl : layer.displayLevels)
        dl.chunkEpoch.assign((size_t)dcx * dcy, 1);
    Expect(layer.displayLevels.size() == 3, "terrain levels: one display level per def");
    auto tileAt = [&](int32_t vx, int32_t vy, uint32_t k) {
        return layer.displayLevels[k].displayTiles[(size_t)vy * 6 + (size_t)vx];
    };
    // 显示 (1,1)：角 (0,0)(1,0)(0,1) 草（等级 2）、(1,1) 水（等级 0）。
    // L0（water）四角全 ≥0 → 15；L1（dirt）草三角 ≥1、水 <1 → 0b0111 = 7；
    // L2（grass）仅草三角 ≥2 → 0b0111 = 7。
    Expect(TerrainCornerCode(tm, layer, 1, 1, 0) == 15,
           "terrain levels: display(1,1) L0 corner code 15");
    Expect(TerrainCornerCode(tm, layer, 1, 1, 1) == 7,
           "terrain levels: display(1,1) L1 corner code 7");
    Expect(TerrainCornerCode(tm, layer, 1, 1, 2) == 7,
           "terrain levels: display(1,1) L2 corner code 7");
    Expect(tileAt(1, 1, 0) == 15 && tileAt(1, 1, 1) == 7 && tileAt(1, 1, 2) == 7,
           "terrain levels: display(1,1) tables match corner codes");
    // 显示 (2,2)：角 (1,1) 水（0）、(2,1) 草（2）、(1,2) 草（2）、(2,2) 泥土（1）。
    // L0 全 ≥0 → 15；L1 仅水 <1 → 0b1110 = 14；L2 仅两草 ≥2 → 0b0110 = 6。
    Expect(TerrainCornerCode(tm, layer, 2, 2, 0) == 15,
           "terrain levels: display(2,2) L0 corner code 15");
    Expect(TerrainCornerCode(tm, layer, 2, 2, 1) == 14,
           "terrain levels: display(2,2) L1 corner code 14");
    Expect(TerrainCornerCode(tm, layer, 2, 2, 2) == 6,
           "terrain levels: display(2,2) L2 corner code 6");
    Expect(tileAt(2, 2, 0) == 15 && tileAt(2, 2, 1) == 14 && tileAt(2, 2, 2) == 6,
           "terrain levels: display(2,2) tables match corner codes");
}

void TestTerrainIncrementalClosure() {
    TilemapData tm;
    tm.w = 20;
    tm.h = 20;
    tm.cell = 16;
    tm.layers.push_back(MakeTerrainLayer(1, "Terrain", 0, 0, true,
                                         std::vector<uint32_t>(400, 0)));
    TilemapLayer& layer = tm.layers.front();
    layer.resolved = true;
    TerrainDefSnapshot def;
    def.id = 1;
    def.level = 0;
    for (uint32_t i = 0; i < 16; ++i) def.tiles[i] = i;
    layer.terrainDefs.push_back(def);
    DeriveTerrainDisplay(tm, layer);
    uint32_t dcx = 0, dcy = 0;
    tm.DisplayChunkCounts(layer, dcx, dcy);
    Expect(dcx == 2 && dcy == 2, "terrain incremental: 20x20 display grid = 2x2 chunks");
    for (TerrainDisplayLevel& dl : layer.displayLevels)
        dl.chunkEpoch.assign((size_t)dcx * dcy, 7);
    tm.resolveEpoch = 7; // 增量 bump 从 7 起（快照代数口径）

    // 改 (3,3)：闭包 = 显示 (3,3)(4,3)(3,4)(4,4) 全在 chunk 0 → 4 格真变 / 1 chunk
    layer.terrains[3 * 20 + 3] = 1;
    const TerrainDeriveUpdate up1 = DeriveTerrainDisplayAt(tm, layer, 3, 3);
    Expect(up1.changedTiles == 4, "terrain incremental: closure changes 4 display tiles");
    Expect(up1.bumpedChunks == 1, "terrain incremental: one chunk bumped");
    Expect(layer.displayLevels[0].chunkEpoch[0] == 8,
           "terrain incremental: touched chunk epoch bumped");
    Expect(layer.displayLevels[0].chunkEpoch[1] == 7 &&
               layer.displayLevels[0].chunkEpoch[2] == 7 &&
               layer.displayLevels[0].chunkEpoch[3] == 7,
           "terrain incremental: untouched chunk epochs unchanged");
    {
        TilemapData full = tm;
        DeriveTerrainDisplay(full, full.layers.front());
        Expect(full.layers.front().displayLevels[0].displayTiles ==
                   layer.displayLevels[0].displayTiles,
               "terrain incremental: result equals full re-derive (cell 3,3)");
    }

    // 改 (15,15)：闭包 4 显示格跨 4 chunk → 4 chunk 全部 bump（去重后计数）
    layer.terrains[15 * 20 + 15] = 1;
    const TerrainDeriveUpdate up2 = DeriveTerrainDisplayAt(tm, layer, 15, 15);
    Expect(up2.changedTiles == 4, "terrain incremental: boundary closure changes 4 tiles");
    Expect(up2.bumpedChunks == 4, "terrain incremental: four chunks bumped at boundary");
    {
        TilemapData full = tm;
        DeriveTerrainDisplay(full, full.layers.front());
        Expect(full.layers.front().displayLevels[0].displayTiles ==
                   layer.displayLevels[0].displayTiles,
               "terrain incremental: result equals full re-derive (cell 15,15)");
    }

    // 未全量建好 = 早退零更新（不改数据）
    TilemapLayer raw = layer;
    raw.displayLevels.clear();
    const TerrainDeriveUpdate none = DeriveTerrainDisplayAt(tm, raw, 5, 5);
    Expect(none.changedTiles == 0 && none.bumpedChunks == 0 && raw.displayLevels.empty(),
           "terrain incremental: not fully derived = no-op");
}

void TestTerrainBorder() {
    // 4×3 → 显示 5×4（20 格）→ ceil(5/16)×ceil(4/16) = 1×1 chunk；全图地形
    {
        std::vector<uint32_t> grid(12, 1);
        TerrainFixture f(4, 3, grid);
        Expect(f.Layer().displayLevels[0].displayTiles.size() == 20,
               "terrain border: 4x3 display grid = 5x4");
        uint32_t dcx = 0, dcy = 0;
        f.tm.DisplayChunkCounts(f.Layer(), dcx, dcy);
        Expect(dcx == 1 && dcy == 1 &&
                   f.Layer().displayLevels[0].chunkEpoch.size() == 1,
               "terrain border: display chunks = 1x1");
        // 图外角 = 未设：左上 (0,0) 仅 c3 → 8；右上 (4,0) 仅 c2 → 4；
        // 左下 (0,3) 仅 c1 → 2；右下 (4,3) 仅 c0 → 1；
        // 上边 (2,0) c2+c3 → 12；下边 (2,3) c0+c1 → 3；左边 (0,2) c1+c3 → 10。
        Expect(f.Tile(0, 0) == 8, "terrain border: top-left corner code 8");
        Expect(f.Tile(4, 0) == 4, "terrain border: top-right corner code 4");
        Expect(f.Tile(0, 3) == 2, "terrain border: bottom-left corner code 2");
        Expect(f.Tile(4, 3) == 1, "terrain border: bottom-right corner code 1");
        Expect(f.Tile(2, 0) == 12, "terrain border: top edge code 12");
        Expect(f.Tile(2, 3) == 3, "terrain border: bottom edge code 3");
        Expect(f.Tile(0, 2) == 10, "terrain border: left edge code 10");
    }
    // 20×20 → 显示 21×21 → 2×2 chunk
    {
        TerrainFixture f(20, 20, std::vector<uint32_t>(400, 1));
        Expect(f.Layer().displayLevels[0].displayTiles.size() == 441,
               "terrain border: 20x20 display grid = 21x21");
        uint32_t dcx = 0, dcy = 0;
        f.tm.DisplayChunkCounts(f.Layer(), dcx, dcy);
        Expect(dcx == 2 && dcy == 2 &&
                   f.Layer().displayLevels[0].chunkEpoch.size() == 4,
               "terrain border: 20x20 display chunks = 2x2");
    }
}

void TestTerrainDeterminism() {
    auto build = []() {
        auto tm = std::make_unique<TilemapData>();
        tm->w = 6;
        tm->h = 6;
        tm->cell = 16;
        std::vector<uint32_t> grid(36, 0);
        for (uint32_t i = 0; i < 36; i += 5) grid[i] = 2;
        tm->layers.push_back(MakeTerrainLayer(1, "Terrain", 9, 0, true, grid));
        TilemapLayer& layer = tm->layers.front();
        layer.resolved = true;
        TerrainDefSnapshot def;
        def.id = 2;
        def.level = 0;
        for (uint32_t i = 0; i < 16; ++i) def.tiles[i] = i;
        layer.terrainDefs.push_back(def);
        DeriveTerrainDisplay(*tm, layer);
        return tm;
    };
    auto a = build();
    auto b = build();
    Expect(a->layers.front().displayLevels[0].displayTiles ==
               b->layers.front().displayLevels[0].displayTiles,
           "terrain determinism: independent derives byte-identical");
    World w;
    Scene& sa = w.CreateScene("terrain-det-a");
    Scene& sb = w.CreateScene("terrain-det-b");
    sa.SetTilemap(std::move(a));
    sb.SetTilemap(std::move(b));
    Expect(ComputeStateHash(sa) == ComputeStateHash(sb),
           "terrain determinism: twin scenes hash-equal");
}

void TestTerrainArchiveRoundtrip() {
    auto doc = [](const char* seg) {
        return std::string(
                   "{\"schemaVersion\":3,\"name\":\"t\",\"entities\":[],\"tilemap\":") +
               seg + "}";
    };
    const std::string withTerrain = doc(
        "{\"w\":2,\"h\":2,\"cell\":16,\"layers\":["
        "{\"id\":1,\"name\":\"Ground\",\"tileset\":\"0123456789abcdef\","
        "\"order\":-32768,\"collision\":true,\"enabled\":true,\"tiles\":\"4x0\"},"
        "{\"id\":2,\"name\":\"Terrain\",\"kind\":\"terrain\","
        "\"tileset\":\"0123456789abcdef\",\"order\":20,\"collision\":false,"
        "\"enabled\":true,\"terrains\":\"0;1;0;1\"}]}");
    World w;
    Scene& s = w.CreateScene("terrain-archive");
    Expect(SceneArchive::Load(s, withTerrain), "terrain archive: mixed doc loads");
    Expect(s.HasTilemap() && s.Tilemap()->LayerCount() == 2,
           "terrain archive: both layers land");
    const TilemapLayer& l0 = s.Tilemap()->layers[0];
    const TilemapLayer& l1 = s.Tilemap()->layers[1];
    Expect(l0.kind == TilemapLayerKind::Tiles && l0.terrains.empty() &&
               l0.tiles.size() == 4,
           "terrain archive: tiles layer keeps tiles-only shape");
    Expect(l1.kind == TilemapLayerKind::Terrain && l1.tiles.empty() &&
               l1.terrains == std::vector<uint32_t>({0, 1, 0, 1}),
           "terrain archive: terrain layer keeps terrains-only shape");
    Expect(l1.order == 20 && !l1.collision && l1.enabled && l1.id == 2,
           "terrain archive: terrain layer other fields land");
    const std::string saved = SceneArchive::Save(s);
    Expect(saved.find("\"kind\":\"terrain\"") != std::string::npos &&
               saved.find("\"terrains\":") != std::string::npos,
           "terrain archive: save emits kind + terrains");
    Scene& s2 = w.CreateScene("terrain-archive-reload");
    Expect(SceneArchive::Load(s2, saved), "terrain archive: saved doc reloads");
    Expect(s2.Tilemap()->layers[1].kind == TilemapLayerKind::Terrain &&
               s2.Tilemap()->layers[1].terrains == std::vector<uint32_t>({0, 1, 0, 1}),
           "terrain archive: roundtrip preserves terrain layer");

    // 普通层-only 档：输出不含 kind / terrains 子串（键集逐字不变）
    auto plainTm = std::make_unique<TilemapData>();
    plainTm->w = 2;
    plainTm->h = 2;
    plainTm->cell = 16;
    plainTm->layers.push_back(MakeLayer(1, "Ground", 0x0123456789abcdefull, -32768, true,
                                        true, {0, 1, 2, 3}));
    Scene& sp = w.CreateScene("terrain-plain");
    sp.SetTilemap(std::move(plainTm));
    const std::string plainSaved = SceneArchive::Save(sp);
    Expect(plainSaved.find("\"kind\"") == std::string::npos &&
               plainSaved.find("\"terrains\"") == std::string::npos,
           "terrain archive: plain-only save has no kind/terrains keys");

    // kind 缺省 = Tiles
    Scene& s3 = w.CreateScene("terrain-no-kind");
    Expect(SceneArchive::Load(
               s3, doc("{\"w\":1,\"h\":1,\"cell\":16,\"layers\":[{\"id\":1,"
                       "\"name\":\"G\",\"tileset\":\"0123456789abcdef\",\"order\":0,"
                       "\"collision\":false,\"enabled\":true,\"tiles\":\"1x0\"}]}")),
           "terrain archive: kind-absent doc loads");
    Expect(s3.Tilemap()->layers[0].kind == TilemapLayerKind::Tiles,
           "terrain archive: kind absent = Tiles");

    // 拒载族：地形层带 tiles / 普通层带 terrains / kind 非法 / 地形层缺 terrains
    Scene& bad = w.CreateScene("terrain-bad");
    const char* kBad[] = {
        "{\"w\":1,\"h\":1,\"cell\":16,\"layers\":[{\"id\":1,\"name\":\"T\","
        "\"kind\":\"terrain\",\"tileset\":\"0123456789abcdef\",\"order\":0,"
        "\"collision\":false,\"enabled\":true,\"terrains\":\"1x0\",\"tiles\":\"1x0\"}]}",
        "{\"w\":1,\"h\":1,\"cell\":16,\"layers\":[{\"id\":1,\"name\":\"G\","
        "\"tileset\":\"0123456789abcdef\",\"order\":0,\"collision\":false,"
        "\"enabled\":true,\"tiles\":\"1x0\",\"terrains\":\"1x0\"}]}",
        "{\"w\":1,\"h\":1,\"cell\":16,\"layers\":[{\"id\":1,\"name\":\"G\","
        "\"kind\":\"foo\",\"tileset\":\"0123456789abcdef\",\"order\":0,"
        "\"collision\":false,\"enabled\":true,\"tiles\":\"1x0\"}]}",
        "{\"w\":1,\"h\":1,\"cell\":16,\"layers\":[{\"id\":1,\"name\":\"T\","
        "\"kind\":\"terrain\",\"tileset\":\"0123456789abcdef\",\"order\":0,"
        "\"collision\":false,\"enabled\":true}]}",
    };
    for (const char* seg : kBad)
        Expect(!SceneArchive::Load(bad, doc(seg)), "terrain archive: mixed-shape doc rejected");
    Expect(!SceneArchive::ValidateParse(doc(kBad[2])),
           "terrain archive: invalid kind rejected by preflight too");
}

void TestTerrainStateHash() {
    // 普通层-only 2×2 夹具（1 层 / guid 99 / tiles 0..3）——改动前实测常量，
    // 地形实现落地后必须逐位不变（普通层零新增哈希字节）
    constexpr uint64_t kPlainHash = 14996094174539115153ull; // 改动前实测常量
    World w;
    Scene& s = w.CreateScene("terrain-hash");
    auto tm = std::make_unique<TilemapData>();
    tm->w = 2;
    tm->h = 2;
    tm->cell = 32;
    tm->layers.push_back(MakeLayer(1, "Ground", 99, -32768, true, true, {0, 1, 2, 3}));
    s.SetTilemap(std::move(tm));
    const uint64_t plain = ComputeStateHash(s);
    Expect(plain == kPlainHash, "terrain hash: plain-layer fixture unchanged (pre-M14 b2)");

    TilemapLayer terrain;
    terrain.id = 2;
    terrain.name = "Terrain";
    terrain.kind = TilemapLayerKind::Terrain;
    terrain.tilesetGuid = 100;
    terrain.terrains = {0, 0, 0, 0};
    s.Tilemap()->layers.push_back(terrain);
    const uint64_t withTerrain = ComputeStateHash(s);
    Expect(withTerrain != plain, "terrain hash: terrain layer contributes");
    s.Tilemap()->layers.back().terrains[2] = 1;
    Expect(ComputeStateHash(s) != withTerrain, "terrain hash: terrain cell sensitive");
    s.Tilemap()->layers.pop_back();
    Expect(ComputeStateHash(s) == plain, "terrain hash: removing terrain restores plain");
    Scene& bare = w.CreateScene("terrain-hash-bare");
    const uint64_t bareHash = ComputeStateHash(bare);
    s.ClearTilemap();
    Expect(ComputeStateHash(s) == bareHash,
           "terrain hash: removing tilemap restores empty-scene baseline");
}

void TestTerrainResolve() {
    namespace fs = std::filesystem;
    using lemon::assets::IndexedEntry;
    const fs::path tmp = fs::temp_directory_path() /
                         ("lemon-terrain-b2-" +
                          std::to_string(lemon::CurrentProcessId()) + ".tileset");
    // 定义故意乱序声明（id 3 level 2 / id 1 level 0 / id 2 level 1）——解析快照
    // 必须按 (level 升序, id 升序) 重排
    {
        std::ofstream f(tmp, std::ios::trunc);
        f << R"({"schemaVersion":1,"name":"t","cell":[16,16],"tiles":[)"
             R"({"sprite":"7e5900000000000a"},{"sprite":"7e5900000000000b"},)"
             R"({"sprite":"7e5900000000000c"},{"sprite":"7e5900000000000d"}],)"
             R"("terrains":[)"
             R"({"id":3,"name":"grass","level":2,"tiles":[0,1,2,3,0,1,2,3,0,1,2,3,0,1,2,3]},)"
             R"({"id":1,"name":"water","level":0,"tiles":[3,2,1,0,3,2,1,0,3,2,1,0,3,2,1,0]},)"
             R"({"id":2,"name":"dirt","level":1,"tiles":[1,1,2,2,1,1,2,2,1,1,2,2,1,1,2,2]}]})";
    }
    FakeTilemapSource src;
    src.tilesetGuid = 0x7e59000000000001ull;
    src.tilesetAbs = tmp.string();
    IndexedEntry sa;
    sa.guid = 0x7e5900000000000aull;
    sa.spriteId = 41;
    IndexedEntry sb;
    sb.guid = 0x7e5900000000000bull;
    sb.spriteId = 42;
    IndexedEntry sc;
    sc.guid = 0x7e5900000000000cull;
    sc.spriteId = 43;
    IndexedEntry sd;
    sd.guid = 0x7e5900000000000dull;
    sd.spriteId = 44;
    src.sprites = {sa, sb, sc, sd};

    Scene s("terrain-resolve");
    auto tm = std::make_unique<TilemapData>();
    tm->w = 3;
    tm->h = 2;
    tm->cell = 16;
    tm->layers.push_back(
        MakeTerrainLayer(1, "Terrain", src.tilesetGuid, 20, true, {0, 1, 2, 0, 3, 0}));
    TilemapData* raw = tm.get();
    s.SetTilemap(std::move(tm));
    TilemapLayer& layer = raw->layers.front();

    const auto st = lemon::assets::ResolveTilemap(s, src);
    Expect(st.danglingTileset == 0 && st.outOfDomain == 0 && st.danglingSprites == 0,
           "terrain resolve: clean stats");
    Expect(layer.resolved && layer.tiles.empty(), "terrain resolve: layer resolved, tiles empty");
    Expect(layer.terrainDefs.size() == 3 && layer.terrainDefs[0].id == 1 &&
               layer.terrainDefs[1].id == 2 && layer.terrainDefs[2].id == 3,
           "terrain resolve: defs snapshot sorted by (level,id)");
    Expect(layer.terrainDefs[0].level == 0 && layer.terrainDefs[1].level == 1 &&
               layer.terrainDefs[2].level == 2,
           "terrain resolve: def levels ascend");
    Expect(layer.terrainDefs[0].tiles[0] == 3 && layer.terrainDefs[2].tiles[15] == 3,
           "terrain resolve: def tiles copied verbatim");
    Expect(!layer.terrainDefs[0].blocking && !layer.terrainDefs[1].blocking &&
               !layer.terrainDefs[2].blocking,
           "terrain resolve: blocking snapshot (all false fixture)");
    Expect(layer.displayLevels.size() == 3 && layer.displayLevels[0].level == 0 &&
               layer.displayLevels[1].level == 1 && layer.displayLevels[2].level == 2,
           "terrain resolve: one display level per def");
    Expect(layer.displayLevels[0].displayTiles.size() == 12 &&
               layer.displayLevels[0].chunkEpoch.size() == 1,
           "terrain resolve: display grid (w+1)x(h+1) + display chunk epoch");
    Expect(layer.tileSpriteIds == std::vector<uint32_t>({41, 42, 43, 44}),
           "terrain resolve: sprite snapshot shared with tiles layers");

    // 地形 id 越定义域（9 不在 {1,2,3}）→ 该层拒载 + 计数
    layer.terrains[0] = 9;
    const auto stOod = lemon::assets::ResolveTilemap(s, src);
    Expect(stOod.outOfDomain == 1 && !layer.resolved && layer.displayLevels.empty() &&
               layer.terrainDefs.empty(),
           "terrain resolve: out-of-domain id rejects layer + clears derivation");
    layer.terrains[0] = 0;

    std::error_code ec;
    fs::remove(tmp, ec);
}

} // namespace

// ---- M14 批②b（ADR-029 D11 / D-②-2）：阻挡来源位平面 ----

namespace {

void TestBlockedArchive() {
    // 4×4 普通层图：blocked[5]=kBlockHand → Save 含 "blocked"；Parse 回同；清掉后
    // Save 不含 "blocked"；手写档解码值 2 → 拒（maxVal=1）；全零档 → blocked 保持空
    World w;
    Scene& s = w.CreateScene("blocked-archive");
    auto tm = std::make_unique<TilemapData>();
    tm->w = 4;
    tm->h = 4;
    tm->cell = 16;
    tm->layers.push_back(MakeLayer(1, "Ground", 0x0123456789abcdefull, -32768, true, true,
                                   std::vector<uint32_t>(16, 0)));
    tm->blocked.assign(16, 0);
    tm->blocked[5] = kBlockHand;
    s.SetTilemap(std::move(tm));
    const std::string saved = SceneArchive::Save(s);
    Expect(saved.find("\"blocked\"") != std::string::npos,
           "blocked archive: hand bit writes key");

    World w2;
    Scene& s2 = w2.CreateScene("blocked-load");
    Expect(SceneArchive::Load(s2, saved), "blocked archive: loads");
    Expect(s2.Tilemap() && s2.Tilemap()->blocked.size() == 16 &&
               s2.Tilemap()->blocked[5] == kBlockHand,
           "blocked archive: hand bit roundtrips (only hand source)");
    Expect(SceneArchive::Save(s2) == saved, "blocked archive: Save fixed point");

    // 清掉手绘位 → 不写键（运行时 / 地形位不入档）
    s.Tilemap()->blocked[5] = 0;
    Expect(SceneArchive::Save(s).find("\"blocked\"") == std::string::npos,
           "blocked archive: no hand bit = key absent");

    // 手写档：值 2 越 maxVal=1 → 拒载
    auto doc = [](const std::string& blockedRle) {
        return std::string("{\"schemaVersion\":3,\"name\":\"b\",\"entities\":[],"
                           "\"tilemap\":{\"w\":2,\"h\":2,\"cell\":16,\"layers\":[") +
               V3LayerJson(1, "Ground", "0123456789abcdef", 0, true, true, "4x0") +
               "],\"blocked\":\"" + blockedRle + "\"}}";
    };
    Scene& bad = w.CreateScene("blocked-bad");
    Expect(!SceneArchive::Load(bad, doc("2;0;0;0")),
           "blocked archive: value > 1 rejected (maxVal=1)");
    Expect(!SceneArchive::ValidateParse(doc("2;0;0;0")),
           "blocked archive: invalid value rejected by preflight too");

    // 全零档 → 保持空（不分配）
    Scene& zero = w.CreateScene("blocked-zero");
    Expect(SceneArchive::Load(zero, doc("4x0")), "blocked archive: all-zero key loads");
    Expect(zero.Tilemap() && zero.Tilemap()->blocked.empty(),
           "blocked archive: all-zero decodes to empty plane");
}

void TestBlockedMerge() {
    // 4×4，Ground 碰撞 ∧ 已解析且瓦 0 非 solid（全可走）
    TilemapData tm;
    tm.w = 4;
    tm.h = 4;
    tm.cell = 16;
    TilemapLayer ground =
        MakeLayer(1, "Ground", 1, -32768, true, true, std::vector<uint32_t>(16, 0));
    ground.resolved = true;
    ground.tileSolid = {0};
    tm.layers.push_back(std::move(ground));
    Expect(tm.RebuildMergedWalkable() && tm.collisionActive && tm.collisionEpoch == 1,
           "blocked merge: baseline rebuild");
    const uint32_t e0 = tm.collisionEpoch;
    tm.blocked.assign(16, 0);
    tm.blocked[5] = kBlockHand;
    Expect(tm.RebuildMergedWalkable() && tm.walkable[5] == 0 && tm.collisionEpoch == e0 + 1,
           "blocked merge: hand bit blocks cell + bumps epoch");
    Expect(!tm.RebuildMergedWalkable() && tm.collisionEpoch == e0 + 1,
           "blocked merge: identical rebuild does not bump");
    tm.blocked[5] = 0;
    Expect(tm.RebuildMergedWalkable() && tm.walkable[5] == 1 && tm.collisionEpoch == e0 + 2,
           "blocked merge: clearing hand bit unblocks + bumps");
    Expect(tm.blocked.empty(), "blocked merge: all-zero plane released");

    // 无参与层（collision=false）+ 手绘位 → collisionActive==true；清位重建 → false
    TilemapData tm2;
    tm2.w = 4;
    tm2.h = 4;
    tm2.cell = 16;
    TilemapLayer decor =
        MakeLayer(1, "Decor", 1, 0, false, true, std::vector<uint32_t>(16, 0));
    decor.resolved = true;
    tm2.layers.push_back(std::move(decor));
    tm2.blocked.assign(16, 0);
    tm2.blocked[5] = kBlockHand;
    Expect(tm2.RebuildMergedWalkable() && tm2.collisionActive && tm2.walkable[5] == 0,
           "blocked merge: hand bit alone activates collision");
    tm2.blocked[5] = 0;
    Expect(tm2.RebuildMergedWalkable() && !tm2.collisionActive && tm2.walkable[5] == 1,
           "blocked merge: clearing last bit deactivates + releases");
    Expect(tm2.blocked.empty(), "blocked merge: no-source plane released");
}

void TestBlockedPlanesIndependent() {
    TilemapData tm;
    tm.w = 4;
    tm.h = 4;
    tm.cell = 16;
    TilemapLayer ground =
        MakeLayer(1, "Ground", 1, -32768, true, true, std::vector<uint32_t>(16, 0));
    ground.resolved = true;
    ground.tileSolid = {0};
    tm.layers.push_back(std::move(ground));
    tm.RebuildMergedWalkable();
    tm.blocked.assign(16, 0);
    tm.blocked[5] = kBlockHand;
    tm.RebuildMergedWalkable();
    const uint32_t e0 = tm.collisionEpoch;

    const uint32_t cell5[1] = {5};
    Expect(tm.SetBlockedRuntime(cell5, 1, true) == 0 && tm.collisionEpoch == e0,
           "blocked planes: runtime set on hand-blocked cell = 0, no bump");
    Expect(tm.blocked[5] == (kBlockHand | kBlockRuntime),
           "blocked planes: sources combine bitwise");
    Expect(tm.SetBlockedRuntime(cell5, 1, false) == 0 && tm.walkable[5] == 0 &&
               tm.blocked[5] == kBlockHand && tm.collisionEpoch == e0,
           "blocked planes: runtime clear keeps hand block (walkable unchanged)");
    tm.blocked[5] = 0;
    Expect(tm.RebuildMergedWalkable() && tm.blocked.empty() && tm.walkable[5] == 1,
           "blocked planes: hand clear releases plane");
}

void TestBlockedTerrainBit() {
    // 4×4 地形层（参与碰撞）：(2,2) 地形 2 = blocking；其余地形 1 = 非阻挡
    TilemapData tm;
    tm.w = 4;
    tm.h = 4;
    tm.cell = 16;
    TilemapLayer terrain;
    terrain.id = 1;
    terrain.name = "Terrain";
    terrain.kind = TilemapLayerKind::Terrain;
    terrain.collision = true;
    terrain.enabled = true;
    terrain.terrains.assign(16, 1);
    terrain.terrains[2 * 4 + 2] = 2;
    TerrainDefSnapshot d1;
    d1.id = 1;
    d1.level = 0;
    d1.blocking = false;
    TerrainDefSnapshot d2;
    d2.id = 2;
    d2.level = 1;
    d2.blocking = true;
    terrain.terrainDefs = {d1, d2};
    terrain.resolved = true;
    tm.layers.push_back(std::move(terrain));

    Expect(tm.RebuildMergedWalkable(), "blocked terrain: first rebuild changes");
    Expect(tm.collisionActive && (tm.blocked[10] & kBlockTerrain) && tm.walkable[10] == 0,
           "blocked terrain: blocking def sets terrain bit + blocks cell");
    Expect(tm.walkable[0] == 1 && !(tm.blocked[0] & kBlockTerrain),
           "blocked terrain: non-blocking def stays walkable");

    // 层不参与碰撞 → 地形位清、可走
    tm.layers[0].collision = false;
    Expect(tm.RebuildMergedWalkable(), "blocked terrain: collision off changes");
    Expect(!tm.collisionActive && tm.blocked.empty() && tm.walkable[10] == 1,
           "blocked terrain: non-participating layer clears bit (plane released)");

    // 恢复参与 + 地形改非阻挡：单格重算与全量重建逐格同
    tm.layers[0].collision = true;
    tm.layers[0].terrains[10] = 1;
    tm.RecomputeWalkableAt(2, 2);
    std::vector<uint8_t> snapshot = tm.walkable;
    tm.RebuildMergedWalkable();
    Expect(snapshot == tm.walkable, "blocked terrain: cell recompute == full rebuild");

    // 改回阻挡地形：单格重算置位 / 阻挡，仍与全量重建逐格同
    tm.layers[0].terrains[10] = 2;
    Expect(tm.RecomputeWalkableAt(2, 2) && tm.walkable[10] == 0 &&
               (tm.blocked[10] & kBlockTerrain),
           "blocked terrain: blocking recompute sets terrain bit + blocks");
    snapshot = tm.walkable;
    tm.RebuildMergedWalkable();
    Expect(snapshot == tm.walkable, "blocked terrain: blocking recompute == full rebuild");
}

void TestBlockedHash() {
    World w;
    Scene& s = w.CreateScene("blocked-hash");
    auto tm = std::make_unique<TilemapData>();
    tm->w = 2;
    tm->h = 2;
    tm->cell = 32;
    tm->layers.push_back(MakeLayer(1, "Ground", 99, -32768, true, true, {0, 1, 2, 3}));
    s.SetTilemap(std::move(tm));
    // 基线：blocked 空 → 零字节（既有哈希流逐位不变）
    const uint64_t h0 = ComputeStateHash(s);
    s.Tilemap()->blocked.assign(4, 0);
    s.Tilemap()->blocked[1] = kBlockHand;
    Expect(ComputeStateHash(s) != h0, "blocked hash: any bit changes hash");
    // 清位重建 → 平面释放 → 回到基线
    s.Tilemap()->blocked[1] = 0;
    s.Tilemap()->RebuildMergedWalkable();
    Expect(s.Tilemap()->blocked.empty() && ComputeStateHash(s) == h0,
           "blocked hash: cleared + released restores baseline (zero bytes)");
}

void TestBlockedRuntimeWrite() {
    auto make = [](World& w, const char* name) -> Scene& {
        Scene& s = w.CreateScene(name);
        auto tm = std::make_unique<TilemapData>();
        tm->w = 4;
        tm->h = 4;
        tm->cell = 16;
        TilemapLayer ground =
            MakeLayer(1, "Ground", 1, -32768, true, true, std::vector<uint32_t>(16, 0));
        ground.resolved = true;
        ground.tileSolid = {0};
        tm->layers.push_back(std::move(ground));
        tm->RebuildMergedWalkable();
        s.SetTilemap(std::move(tm));
        return s;
    };
    World w;
    Scene& s = make(w, "blocked-runtime");
    TilemapData* tm = s.Tilemap();
    const uint32_t e0 = tm->collisionEpoch;
    const uint32_t cells3[3] = {0, 1, 2};
    Expect(tm->SetBlockedRuntime(cells3, 3, true) == 3 && tm->collisionEpoch == e0 + 1,
           "blocked runtime: batch of 3 returns 3 + epoch +1 exactly");
    Expect(tm->walkable[0] == 0 && tm->walkable[1] == 0 && tm->walkable[2] == 0 &&
               (tm->blocked[0] & kBlockRuntime) && (tm->blocked[1] & kBlockRuntime) &&
               (tm->blocked[2] & kBlockRuntime),
           "blocked runtime: cells blocked with runtime source bit");
    Expect(tm->walkable[3] == 1, "blocked runtime: untouched cell stays walkable");

    // 越界下标逐个跳过：{0, 99} → 只动 0
    const uint32_t e1 = tm->collisionEpoch;
    const uint32_t cellsOob[2] = {0, 99};
    Expect(tm->SetBlockedRuntime(cellsOob, 2, false) == 1 && tm->walkable[0] == 1 &&
               tm->walkable[1] == 0 && !(tm->blocked[0] & kBlockRuntime),
           "blocked runtime: out-of-range index skipped (only 0 touched)");
    Expect(tm->collisionEpoch == e1 + 1, "blocked runtime: one bump per batch");

    // 守卫：nullptr / count 0 → 0 不动状态
    const uint32_t e2 = tm->collisionEpoch;
    Expect(tm->SetBlockedRuntime(nullptr, 3, true) == 0 &&
               tm->SetBlockedRuntime(cells3, 0, true) == 0 && tm->collisionEpoch == e2,
           "blocked runtime: nullptr/count 0 = no-op");

    // 清完 → 平面释放
    const uint32_t cellsRest[2] = {1, 2};
    Expect(tm->SetBlockedRuntime(cellsRest, 2, false) == 2 && tm->blocked.empty(),
           "blocked runtime: clearing all runtime bits releases plane");

    // 孪生两世界同序列写入 → 每步 ComputeStateHash 同
    World wa, wb;
    Scene& sa = make(wa, "twin-a");
    Scene& sb = make(wb, "twin-b");
    auto both = [&](const uint32_t* cells, uint32_t n, bool set) {
        Expect(sa.Tilemap()->SetBlockedRuntime(cells, n, set) ==
                   sb.Tilemap()->SetBlockedRuntime(cells, n, set),
               "blocked runtime twin: same return");
        Expect(ComputeStateHash(sa) == ComputeStateHash(sb),
               "blocked runtime twin: identical hash after write");
    };
    const uint32_t s1[3] = {0, 5, 10};
    const uint32_t s2[2] = {5, 11};
    const uint32_t s3[1] = {15};
    both(s1, 3, true);
    both(s2, 2, false);
    both(s3, 1, true);
    both(s1, 3, false);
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
    TestTilesetSheetParse();
    TestStandardLayoutMapping();
    TestStandardTerrainHelpers();
    TestSheetGrassSampleAsset();
    TestTilesetTypeRegistration();
    TestTilemapAsyncSyncTwin();
    TestTilemapDerivedQueries();
    TestTilemapResolve();
    TestTilemapResolveSheet();
    TestTerrainDeriveCases();
    TestTerrainDeriveLevels();
    TestTerrainIncrementalClosure();
    TestTerrainBorder();
    TestTerrainDeterminism();
    TestTerrainArchiveRoundtrip();
    TestTerrainStateHash();
    TestTerrainResolve();
    TestBlockedArchive();
    TestBlockedMerge();
    TestBlockedPlanesIndependent();
    TestBlockedTerrainBit();
    TestBlockedHash();
    TestBlockedRuntimeWrite();
    TestTilemapSceneV3Migration();
    TestTilemapLayerResolveDegrade();
    TestTilemapMergedWalkable();
    TestTilemapSentinel();
    TestTilemapLayerLimits();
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
    TestNavLayerCollisionGate(); // M12 批④：改非碰撞层不重建流场 / 改碰撞层重建
    TestNavSystemEarlyExitAndHash();
    TestNavFieldNotHashed();
    TestNavTwinWorldLockstep();
    TestNavComponentsAndHashGate();
    TestNavComponentsArchive();
}