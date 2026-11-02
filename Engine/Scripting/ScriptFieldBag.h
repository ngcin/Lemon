// Lemon 引擎 — M8.5 批②（ADR-020 M4）：编辑态脚本字段影子值袋
//
// 为什么需要它：C# 活体实例只存在于 Play 世界（EnterPlay 按 className 装配，
// ExitPlay 整世界丢弃），**编辑态没有任何 C# 实例**——编辑态的"脚本字段值"只能
// 住在 C++ 侧，这就是本组件（协议基石 D3）。
//
// 与 ScriptBox 同款判定：**不入 ComponentRegistry**——桥/编辑器态的旁路数据入
// 注册表会进 StateHash 与注册表驱动序列化，破坏回放与 .scene 语义（ScriptBox.h
// 头注原决策）。序列化由 SceneArchive 手写段照护（scripts[].fields）。
//
// 存储形态 = fields JSON **对象原文**（单一事实源是 JSON 本身）：当前代码不认识
// 的字段（改名期/未来版本/未来 kind）原文保留在档里，改名回来即复活。lemon-game
// 纯穿透（不需要解析）；编辑器按需解析（批③ Inspector 消费时才建解析缓存——
// 本批零解析消费者，不预建第二事实源）。
//
// 键 = (实体, className)：同类型唯一不变量（04 §3.2）下无歧义；槽序只影响展示。
#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <utility>

#include "Scripting/ScriptBox.h"        // kMaxScriptsPerEntity（槽上限同源）
#include "Scripting/ScriptFieldValue.h" // 批③：值类型族（Inspector 读写面）

namespace lemon::scripting {

/// 单类字段袋条目：className（与 ScriptSlot 同宽 24B 持久键）+ fields JSON 原文。
/// 空 fieldsJson = 无字段（等价"全默认"，不写档键）——SetFieldsJson 收到空串即
/// 删条目，维持"无键 = 全默认"的单一口径。
struct ScriptFieldEntry {
    char className[24] = {};
    std::string fieldsJson;
};

/// 每实体字段袋（普通组件；槽数上限与 ScriptBox 同源——多出的脚本槽本就挂不上）
struct ScriptFieldBag {
    uint8_t count = 0;
    uint8_t _pad[3] = {};
    ScriptFieldEntry entries[kMaxScriptsPerEntity];
};

/// 按 className 找条目下标（-1 = 无）
inline int FindEntryIndex(const ScriptFieldBag& bag, const char* className) {
    if (!className || !className[0]) return -1;
    for (uint32_t i = 0; i < bag.count; ++i)
        if (std::strcmp(bag.entries[i].className, className) == 0) return (int)i;
    return -1;
}

inline ScriptFieldEntry* FindEntry(ScriptFieldBag& bag, const char* className) {
    const int i = FindEntryIndex(bag, className);
    return i < 0 ? nullptr : &bag.entries[i];
}

inline const ScriptFieldEntry* FindEntry(const ScriptFieldBag& bag, const char* className) {
    const int i = FindEntryIndex(bag, className);
    return i < 0 ? nullptr : &bag.entries[i];
}

/// 袋内该类字段 JSON 原文（**nullptr = 无字段**——装载侧 attach_ex 的 null 语义
/// 直接对应，调用方无需判空串）。bag 可为 nullptr（实体无袋）。
inline const char* FieldsJsonOf(const ScriptFieldBag* bag, const char* className) {
    if (!bag) return nullptr;
    const ScriptFieldEntry* e = FindEntry(*bag, className);
    return (e && !e->fieldsJson.empty()) ? e->fieldsJson.c_str() : nullptr;
}

/// 写/删条目（json 为空 = 删条目）。返回 false = 槽满（静默丢弃会制造"改了没存
/// 上"的暗坑，调用方须可见）。
inline bool SetFieldsJson(ScriptFieldBag& bag, const char* className, std::string json) {
    if (!className || !className[0]) return false;
    const int idx = FindEntryIndex(bag, className);
    if (json.empty()) {
        if (idx < 0) return true; // 本就无字段：no-op
        for (uint32_t i = (uint32_t)idx; i + 1 < bag.count; ++i)
            bag.entries[i] = std::move(bag.entries[i + 1]);
        bag.entries[bag.count - 1] = ScriptFieldEntry{};
        --bag.count;
        return true;
    }
    if (idx >= 0) {
        bag.entries[idx].fieldsJson = std::move(json);
        return true;
    }
    if (bag.count >= kMaxScriptsPerEntity) return false;
    ScriptFieldEntry& e = bag.entries[bag.count++];
    std::memset(e.className, 0, sizeof(e.className));
    size_t n = std::strlen(className);
    if (n > 23) n = 23; // 末字节保 \0（AppendSlot 同款）
    std::memcpy(e.className, className, n);
    e.fieldsJson = std::move(json);
    return true;
}

/// 删条目（删脚本槽时同步——防"删了脚本值还在，同名再挂即复活旧值"）
inline void RemoveEntry(ScriptFieldBag& bag, const char* className) {
    SetFieldsJson(bag, className, std::string());
}

// ---- M8.5 批③：单字段读写（Inspector 消费面；实现 = ScriptFieldBag.cpp）----
/// 读袋内字段值（kind 由 manifest 提供）。条目缺失 / 字段缺失 / 类型不符 = false
/// ——调用方回落 manifest 的 "def"（"未编辑 = 用脚本默认"语义）。
bool BagGetValue(const ScriptFieldBag* bag, const char* className, const char* field,
                 ScriptFieldKind kind, ScriptFieldValue& out);
/// 写袋内字段值（条目缺失自动建，未知键原样保留——改名期字段不丢）。false = 槽满/
/// 坏 JSON（调用方须可见：写失败 = 用户改了没存上）。
bool BagSetValue(ScriptFieldBag& bag, const char* className, const char* field,
                 ScriptFieldKind kind, const ScriptFieldValue& v);

} // namespace lemon::scripting
