// Lemon 引擎 — M8.5 批③（ADR-020）：脚本字段值类型族（kind + 16B POD 变体 + 带
// string 侧车的取值结构）
//
// 从 ScriptHost.h 拆出的理由：ScriptFieldBag / ScriptFieldMeta / 编辑器 Inspector
// 都要用这套类型，而 ScriptHost.h 拖着 CoreCLRHost（hostfxr 头面）——编辑面板与
// 数据面不该为一个 enum 付这个编译代价。
//
// 与 Lemon.SDK/ScriptFields.cs 的 FieldKind / ScriptFieldValueC 逐字节/逐值一致：
// kind 4 + aux 4 + 8B union = 16B（static_assert 钉死）。string 不走 POD 结构：
// 边界上是 get 两段式 / set 裸 UTF-8，进程内是 ScriptFieldValue::str 侧车。
#pragma once

#include <cstdint>
#include <string>

namespace lemon::scripting {

enum class ScriptFieldKind : int32_t {
    None = 0, Bool = 1, Int32 = 2, UInt32 = 3, Float = 4, Double = 5,
    String = 6, Enum = 7, Vec2 = 8, Color = 9, AssetRef = 10,
};

struct ScriptFieldValueC {
    int32_t kind;   // ScriptFieldKind
    uint32_t aux;   // AssetRef = 类别（AssetKind）；其余预留
    union {
        double num;    // Float（精确展宽）/Double；Int 族经 u 精确传递
        float v2[2];   // Vec2
        uint64_t u;    // Bool/Int32/UInt32/Enum/Color/AssetRef(guid)
    };
};
static_assert(sizeof(ScriptFieldValueC) == 16, "ScriptFieldValueC 布局钉（C# Explicit 同构）");

/// 进程内取值（编辑器 Inspector / 袋读写用）：POD 变体 + string 侧车。
/// string kind 只读/写 str；其余 kind 只读/写 pod。
struct ScriptFieldValue {
    ScriptFieldValueC pod{};
    std::string str;

    ScriptFieldKind Kind() const { return (ScriptFieldKind)pod.kind; }
    void SetKind(ScriptFieldKind k) { pod.kind = (int32_t)k; }
};

/// AssetKind 序号 ↔ manifest 串（`[Asset(Kind)]` / assetRef 值对象的 "kind" 字段）
/// 与 C# `AssetKind` 枚举同序（Prefab=0 … Table=8）
const char* AssetKindName(uint8_t kind);
/// 串 → 序号（未知 = 0xFF）
uint8_t AssetKindFromName(const char* name);

/// ---- 值的 JSON 形态编解码（.scene 值形态 / manifest "def" 共用一套口径）----
/// 形态：bool → true/false；int32/uint32/enum → 整数；float/double → 数字；
/// string → JSON 串；vec2 → [x,y]；color → u32（ABGR）；assetRef →
/// {"guid":"<16位hex>","kind":"prefab"}（ADR-020 M4 值形态）。JSON 内部实现只在
/// .cpp（nlohmann 红线）——签名只进字符串。
bool ParseValueJson(const std::string& jsonText, ScriptFieldKind kind, ScriptFieldValue& out);
std::string ValueToJson(ScriptFieldKind kind, const ScriptFieldValue& v);

} // namespace lemon::scripting
