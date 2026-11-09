// Lemon 引擎 — 自动瓦片 47 类规则（M9 批③ T1；ADR-021 S1 / 批文件 D-③a）
// 8 位邻居掩码：bit0 N / bit1 NE / bit2 E / bit3 SE / bit4 S / bit5 SW / bit6 W /
// bit7 NW；位=1 表示该邻居与当前格同组（连通）。角落位仅当相邻两边位均在时有效
// （NE⇒N&E、SE⇒E&S、SW⇒S&W、NW⇒W&N）——256 掩码据此压缩为 47 等价类。
// 纯逻辑零 ECS/GPU/ImGui 依赖；256 表的生成与校验是本仓库唯一实现（批文件 D-③f）。
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace lemon::ecs {

enum AutotileBit : uint8_t {
    kAutotileN = 1u << 0,
    kAutotileNE = 1u << 1,
    kAutotileE = 1u << 2,
    kAutotileSE = 1u << 3,
    kAutotileS = 1u << 4,
    kAutotileSW = 1u << 5,
    kAutotileW = 1u << 6,
    kAutotileNW = 1u << 7,
};

/// 47 = 1(零边) + 4(单边) + 8(相邻双边) + 2(对边) + 16(三边) + 16(四边)
constexpr size_t kAutotileVariantCount = 47;

/// 256 掩码 → 等价类代表掩码（幂等；清除相邻边缺失的角落位）
uint8_t CanonicalAutotileMask(uint8_t mask);

/// 47 个 canonical 掩码（升序，冻结常量——漂移即测试红）
const std::array<uint8_t, kAutotileVariantCount>& AutotileCanonicalMasks();

/// 47 项（与 AutotileCanonicalMasks 同序：canonical 升序）→ 256 表；size≠47 返回空
std::vector<uint32_t> BuildAutotileTable(const std::vector<uint32_t>& canonicalTileOf47);

/// 256 表与 47 类规则一致性校验（同一等价类内取值必须相同）；失败写 error
bool ValidateAutotileTable(const std::vector<uint32_t>& maskToTile, std::string& error);

} // namespace lemon::ecs
