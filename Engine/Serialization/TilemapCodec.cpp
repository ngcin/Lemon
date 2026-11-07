// Lemon 引擎 — Tilemap RLE codec 实现（M9 批① T1；契约见头注）
#include "Serialization/TilemapCodec.h"

namespace lemon::ecs {
namespace {

/// 十进制无符号数：至少一位数字；超 cap 即拒（cap 有界 ⇒ 位数有界，分配炸弹防线）
bool ParseDecimal(std::string_view text, size_t& pos, uint64_t cap, uint64_t& out) {
    if (pos >= text.size() || text[pos] < '0' || text[pos] > '9') return false;
    uint64_t v = 0;
    while (pos < text.size() && text[pos] >= '0' && text[pos] <= '9') {
        v = v * 10 + (uint64_t)(text[pos] - '0');
        if (v > cap) return false;
        ++pos;
    }
    out = v;
    return true;
}

} // namespace

std::string TilemapCodec::Encode(std::span<const uint32_t> tiles) {
    std::string out;
    size_t i = 0;
    while (i < tiles.size()) {
        size_t j = i + 1;
        while (j < tiles.size() && tiles[j] == tiles[i]) ++j;
        if (!out.empty()) out += ';';
        if (j - i > 1) {
            out += std::to_string(j - i);
            out += 'x';
        }
        out += std::to_string(tiles[i]);
        i = j;
    }
    return out;
}

bool TilemapCodec::Decode(std::string_view text, size_t expectedLen, uint32_t maxVal,
                          std::vector<uint32_t>& out) {
    out.clear();
    if (text.empty() || expectedLen == 0) return false;
    auto fail = [&out] {
        out.clear();
        return false;
    };
    out.reserve(expectedLen);
    // 首段数字双语义（次数或单例值）：cap 取两者上界，位数有界
    const uint64_t firstCap =
        (uint64_t)maxVal > expectedLen ? (uint64_t)maxVal : (uint64_t)expectedLen;
    size_t pos = 0;
    while (true) {
        uint64_t first = 0;
        if (!ParseDecimal(text, pos, firstCap, first)) return fail();
        uint64_t count = 1;
        uint64_t value = first;
        if (pos < text.size() && text[pos] == 'x') {
            ++pos;
            count = first;
            if (count == 0 || count > expectedLen - out.size()) return fail();
            if (!ParseDecimal(text, pos, maxVal, value)) return fail();
        } else if (value > maxVal) {
            return fail();
        }
        out.insert(out.end(), (size_t)count, (uint32_t)value);
        if (pos == text.size()) break;
        if (text[pos] != ';') return fail();
        ++pos;
        if (pos == text.size()) return fail(); // 尾分隔符（空跑拒同款）
    }
    if (out.size() != expectedLen) return fail();
    return true;
}

} // namespace lemon::ecs