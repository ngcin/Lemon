// Lemon 引擎单测 — TilemapTests — M9 批① T1：RLE codec（ADR-021 S2）
// 域（黄金向量冻结字母表 / 往返不动点 / 坏数据族拒载 / maxVal 值域 / 宽容形）。
// T2 起本 TU续接 TilemapData/段/哈希钉板（批文件 §4）。
#include "TestFramework.h"

#include <cstdint>
#include <string>
#include <vector>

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

} // namespace

void RunTilemapTests() {
    TestRleGoldenVectors();
    TestRleRoundtrip();
    TestRleRejectFamily();
    TestRleMaxVal();
}