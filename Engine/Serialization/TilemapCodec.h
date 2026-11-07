// Lemon 引擎 — Tilemap RLE codec（M9 批① T1；ADR-021 S2 字母表定形）
// 格式 = 十进制文本 `次数x值;次数x值;…`，单例省 `1x`（{0,0,0,1,2} → "3x0;1;2"）。
// 06 §3 草案的 yami base64 风格不取——diff 友好优先（ADR-021 修订注记）。
// 解码宽容面：显式 `1xV` 与前导零接受（非规范形，编码端永不产出）；
// 拒载面 = 空串/非法字符/零次数/溢出/展开长度 ≠ expectedLen/值 > maxVal/尾分隔符。
// 纯函数无日志——拒载红字归调用方（SceneArchive 装载链，批① T3）。
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace lemon::ecs {

struct TilemapCodec {
    /// 编码（空网格 → 空串；网格维度钳 w,h≥1 保证档面永不空，见批① D-①f）
    static std::string Encode(std::span<const uint32_t> tiles);

    /// 解码到 out（成功 = out.size() == expectedLen；失败 = out 清空，无 partial）。
    /// expectedLen = w×h（调用方维度钳后传入）；maxVal = 值域上界（档装载期传
    /// UINT32_MAX 做结构校验，< tileset.tiles 数的语义校验随批② 解析期，D-①b）。
    /// 空串恒拒（expectedLen 0 同拒——网格至少一格）。
    static bool Decode(std::string_view text, size_t expectedLen, uint32_t maxVal,
                       std::vector<uint32_t>& out);
};

} // namespace lemon::ecs