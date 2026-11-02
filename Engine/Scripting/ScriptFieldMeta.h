// Lemon 引擎 — M8.5 批③（ADR-020 M3 消费端）：manifest 的结构化表
//
// 批① 只把 manifest 当 JSON 原文缓存（C++ 侧零知识）；批③ Inspector 要按字段逐行
// 画控件，必须结构化。解析在 .cpp（nlohmann 红线：JSON 类型不出本头文件），
// 结果由 ScriptHost 缓存（与 manifest 同点位失效）。
//
// 未知 kind / 缺字段 = 跳过该字段（前向兼容：新 SDK 配旧编辑器；反向 = 旧 SDK 无
// "def" 键 → hasDefault=false，Inspector 显示"未设置"）。**静默跳过 = 制造"改了没
// 存上"的暗坑**，调用方须能看见——批③ 面板对跳过项打红字一次。
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Scripting/ScriptFieldValue.h"

namespace lemon::scripting {

/// 单字段描述（manifest 一条）。默认值来自 C# 注册期的临时实例读值（字段初始化
/// 表达式）——"未编辑 = 不写档 = 用脚本默认"与"面板显示脚本默认"同时成立。
struct ScriptFieldDesc {
    std::string name;
    ScriptFieldKind kind = ScriptFieldKind::None;
    bool hasRange = false;
    float rangeMin = 0.0f;
    float rangeMax = 0.0f;
    std::string tip;
    std::vector<std::string> enumNames; // Enum kind（值 = 下标）
    uint8_t assetKind = 0;              // AssetRef 的 [Asset(Kind)]（批④ 生效）
    bool hasDefault = false;            // 旧 SDK（无 "def"）或临时实例构造失败 = false
    ScriptFieldValue def;               // hasDefault 时有效（kind 与字段 kind 一致）
};

struct ScriptTypeDesc {
    std::string className;
    std::vector<ScriptFieldDesc> fields;
};

const ScriptFieldDesc* FindFieldDesc(const ScriptTypeDesc& type, const char* fieldName);
const ScriptTypeDesc* FindTypeDesc(const std::vector<ScriptTypeDesc>& types,
                                   const char* className);

/// manifest JSON → 结构化表。坏 JSON = 空表（调用方按"无字段面"降级）。
std::vector<ScriptTypeDesc> ParseScriptFieldsManifest(const std::string& json);

} // namespace lemon::scripting
