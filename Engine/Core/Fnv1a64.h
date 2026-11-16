// Lemon 引擎 — FNV-1a 64 单源（M7b 批②；ADR-022 D5）
// 包完整性清单（manifest.pkg.json files[].fnv1a64）写读两侧与单测对拍共用同一
// 实现——与 StateHash/FontBake paramsHash 同族算法、零新依赖。口径 = 意外损坏
// + 非恶意篡改检测（位翻转/截断/坏拷贝），非密码学签名（D11 边界）。
#pragma once

#include <cstddef>
#include <cstdint>

namespace lemon {

/// 流式累加器（分块喂入与整块一次等价——大文件 64KiB 分块哈希零整读）
struct Fnv1a64 {
    uint64_t h = 0xcbf29ce484222325ull; // FNV-1a 64 offset basis

    void Mix(const void* p, size_t n) {
        const uint8_t* b = static_cast<const uint8_t*>(p);
        for (size_t i = 0; i < n; ++i) {
            h ^= b[i];
            h *= 0x100000001b3ull; // FNV prime（64 位）
        }
    }
    uint64_t Value() const { return h; }
};

/// 整块便捷形（小数据：测试向量/短串）
inline uint64_t Fnv1a64Of(const void* p, size_t n) {
    Fnv1a64 f;
    f.Mix(p, n);
    return f.Value();
}

} // namespace lemon
