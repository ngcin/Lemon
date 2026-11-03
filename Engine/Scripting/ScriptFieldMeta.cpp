// Lemon 引擎 — M8.5 批③：manifest 结构化解析 + 值的 JSON 形态编解码
//
// JSON 类型只在本 .cpp 出现（nlohmann 红线：头文件零泄漏）——对外只进字符串。
// 解析是编辑器频率（manifest 一次性拉取后缓存），不进任何热路径。
#include "Scripting/ScriptFieldMeta.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include <nlohmann/json.hpp>

namespace lemon::scripting {

namespace {

using Json = nlohmann::json;

ScriptFieldKind KindFromStr(const std::string& s) {
    if (s == "bool") return ScriptFieldKind::Bool;
    if (s == "int32") return ScriptFieldKind::Int32;
    if (s == "uint32") return ScriptFieldKind::UInt32;
    if (s == "float") return ScriptFieldKind::Float;
    if (s == "double") return ScriptFieldKind::Double;
    if (s == "string") return ScriptFieldKind::String;
    if (s == "enum") return ScriptFieldKind::Enum;
    if (s == "vec2") return ScriptFieldKind::Vec2;
    if (s == "color") return ScriptFieldKind::Color;
    if (s == "assetRef") return ScriptFieldKind::AssetRef;
    return ScriptFieldKind::None;
}

/// assetRef 的 guid 串 → u64（恰 16 位 hex，#88 同款校验；非法 = 0）
uint64_t GuidFromHex(const std::string& hex) {
    if (hex.size() != 16) return 0;
    uint64_t v = 0;
    for (char c : hex) {
        uint32_t d;
        if (c >= '0' && c <= '9') d = (uint32_t)(c - '0');
        else if (c >= 'a' && c <= 'f') d = (uint32_t)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') d = (uint32_t)(c - 'A' + 10);
        else return 0;
        v = (v << 4) | d;
    }
    return v;
}

std::string GuidToHex(uint64_t g) {
    char buf[24];
    std::snprintf(buf, sizeof buf, "%016llx", (unsigned long long)g);
    return std::string(buf);
}

/// JSON 值 → 变体（按字段声明 kind 解释；类型不符 = false，调用方按"无值"处理）
bool DecodeValue(const Json& v, ScriptFieldKind kind, ScriptFieldValue& out) {
    out = ScriptFieldValue{};
    out.pod.kind = (int32_t)kind;
    switch (kind) {
    case ScriptFieldKind::Bool:
        if (!v.is_boolean()) return false;
        out.pod.u = v.get<bool>() ? 1 : 0;
        return true;
    case ScriptFieldKind::Int32:
        if (!v.is_number_integer()) return false;
        out.pod.u = (uint64_t)(int64_t)v.get<int32_t>();
        return true;
    case ScriptFieldKind::UInt32:
        if (!v.is_number_integer() && !v.is_number_unsigned()) return false;
        out.pod.u = (uint64_t)v.get<uint32_t>();
        return true;
    case ScriptFieldKind::Float:
        if (!v.is_number()) return false;
        out.pod.num = (double)v.get<float>();
        return true;
    case ScriptFieldKind::Double:
        if (!v.is_number()) return false;
        out.pod.num = v.get<double>();
        return true;
    case ScriptFieldKind::String:
        if (!v.is_string()) return false;
        out.str = v.get<std::string>();
        return true;
    case ScriptFieldKind::Enum:
        if (!v.is_number_integer()) return false;
        out.pod.u = (uint64_t)v.get<int64_t>();
        return true;
    case ScriptFieldKind::Vec2:
        if (!v.is_array() || v.size() != 2 || !v[0].is_number() || !v[1].is_number())
            return false;
        out.pod.v2[0] = v[0].get<float>();
        out.pod.v2[1] = v[1].get<float>();
        return true;
    case ScriptFieldKind::Color:
        if (!v.is_number_integer() && !v.is_number_unsigned()) return false;
        out.pod.u = (uint64_t)v.get<uint32_t>();
        return true;
    case ScriptFieldKind::AssetRef: {
        if (!v.is_object()) return false;
        auto g = v.find("guid");
        if (g == v.end() || !g->is_string()) return false;
        out.pod.u = GuidFromHex(g->get<std::string>());
        auto k = v.find("kind");
        if (k != v.end() && k->is_string()) {
            // 批⑫ #64：未知类别显式拒——0xFF 曾被 EncodeValue 的越界回退在下次
            // 存档时静默改写回 "prefab"（类别在存/取往返中漂移）；拒收走调用方
            // 既有红字路径（BagSetValue false / ParseValueJson false）
            const uint8_t ak = AssetKindFromName(k->get<std::string>().c_str());
            if (ak == 0xFF) return false;
            out.pod.aux = (uint32_t)ak;
        }
        return true;
    }
    case ScriptFieldKind::None:
    default:
        return false;
    }
}

Json EncodeValue(ScriptFieldKind kind, const ScriptFieldValue& v) {
    switch (kind) {
    case ScriptFieldKind::Bool: return v.pod.u != 0;
    case ScriptFieldKind::Int32: return (int32_t)(int64_t)v.pod.u;
    case ScriptFieldKind::UInt32: return (uint32_t)v.pod.u;
    // 批⑫ #16：非有限值显式拒（nullptr → ValueToJson 空串）——dump() 会把
    // NaN/inf 静默写成 "null"，存档后字段退回脚本默认值（暗坑）；拒收让调用方
    // 响亮红字。Inspector 的 DragFloat 可键入 nan/inf，此处是编码侧唯一闸
    case ScriptFieldKind::Float:
        if (!std::isfinite(v.pod.num)) return nullptr;
        return (float)v.pod.num;
    case ScriptFieldKind::Double:
        if (!std::isfinite(v.pod.num)) return nullptr;
        return v.pod.num;
    case ScriptFieldKind::String: return v.str;
    case ScriptFieldKind::Enum: return (int64_t)v.pod.u;
    case ScriptFieldKind::Vec2:
        if (!(std::isfinite(v.pod.v2[0]) && std::isfinite(v.pod.v2[1])))
            return nullptr;
        return Json::array({v.pod.v2[0], v.pod.v2[1]});
    case ScriptFieldKind::Color: return (uint32_t)v.pod.u;
    case ScriptFieldKind::AssetRef: {
        Json o = Json::object();
        o["guid"] = GuidToHex(v.pod.u);
        o["kind"] = AssetKindName((uint8_t)v.pod.aux);
        return o;
    }
    case ScriptFieldKind::None:
    default: return nullptr;
    }
}

} // namespace

const char* AssetKindName(uint8_t kind) {
    // 与 C# Lemon.AssetKind 同序（Prefab=0 … Table=8）
    static const char* kNames[] = {"prefab", "sprite", "clip",     "animset", "controller",
                                   "rml",    "audio",  "table"};
    return kind < (uint8_t)(sizeof(kNames) / sizeof(kNames[0])) ? kNames[kind] : "prefab";
}

uint8_t AssetKindFromName(const char* name) {
    if (!name) return 0xFF;
    for (uint8_t i = 0; i < 8; ++i)
        if (std::strcmp(name, AssetKindName(i)) == 0) return i;
    return 0xFF;
}

bool ParseValueJson(const std::string& jsonText, ScriptFieldKind kind, ScriptFieldValue& out) {
    Json v = Json::parse(jsonText, nullptr, false);
    if (v.is_discarded()) return false;
    try {
        return DecodeValue(v, kind, out);
    } catch (const Json::exception&) {
        return false;
    }
}

std::string ValueToJson(ScriptFieldKind kind, const ScriptFieldValue& v) {
    // 批⑫ #16：与 ParseValueJson 对称的异常护栏——String 含非法 UTF-8 时 dump()
    // 抛 nlohmann 316（ImGui InputText 不校验字节），异常逃进编辑器 UI 回调即崩
    //（CopyTag24 同款前科）；is_null() = EncodeValue 拒收（非有限/未知 kind），
    // 空串返回让 BagSetValue 走 false 红字，不静默存 "null"（存档后字段退默认）
    try {
        Json j = EncodeValue(kind, v);
        if (j.is_null()) return std::string();
        return j.dump();
    } catch (const Json::exception&) {
        return std::string();
    }
}

const ScriptFieldDesc* FindFieldDesc(const ScriptTypeDesc& type, const char* fieldName) {
    if (!fieldName) return nullptr;
    for (const ScriptFieldDesc& f : type.fields)
        if (f.name == fieldName) return &f;
    return nullptr;
}

const ScriptTypeDesc* FindTypeDesc(const std::vector<ScriptTypeDesc>& types,
                                   const char* className) {
    if (!className) return nullptr;
    for (const ScriptTypeDesc& t : types)
        if (t.className == className) return &t;
    return nullptr;
}

std::vector<ScriptTypeDesc> ParseScriptFieldsManifest(const std::string& json) {
    std::vector<ScriptTypeDesc> out;
    Json doc = Json::parse(json, nullptr, false);
    if (doc.is_discarded() || !doc.is_object()) return out;
    auto tit = doc.find("types");
    if (tit == doc.end() || !tit->is_array()) return out;
    for (const Json& t : *tit) {
        if (!t.is_object()) continue;
        ScriptTypeDesc td;
        auto nit = t.find("name");
        if (nit == t.end() || !nit->is_string()) continue;
        td.className = nit->get<std::string>();
        if (td.className.empty()) continue;
        auto fit = t.find("fields");
        if (fit != t.end() && fit->is_array()) {
            for (const Json& fj : *fit) {
                if (!fj.is_object()) continue;
                ScriptFieldDesc d;
                auto fname = fj.find("name");
                auto fkind = fj.find("kind");
                if (fname == fj.end() || !fname->is_string()) continue;
                if (fkind == fj.end() || !fkind->is_string()) continue;
                d.name = fname->get<std::string>();
                d.kind = KindFromStr(fkind->get<std::string>());
                if (d.name.empty() || d.kind == ScriptFieldKind::None) continue;
                try {
                    if (auto r = fj.find("range");
                        r != fj.end() && r->is_array() && r->size() == 2 && (*r)[0].is_number() &&
                        (*r)[1].is_number()) {
                        d.hasRange = true;
                        d.rangeMin = (*r)[0].get<float>();
                        d.rangeMax = (*r)[1].get<float>();
                    }
                    if (auto tip = fj.find("tip"); tip != fj.end() && tip->is_string())
                        d.tip = tip->get<std::string>();
                    if (auto en = fj.find("enum"); en != fj.end() && en->is_array())
                        for (const Json& n : *en)
                            if (n.is_string()) d.enumNames.push_back(n.get<std::string>());
                    if (auto ak = fj.find("assetKind"); ak != fj.end() && ak->is_string()) {
                        // 批⑫ #64：未知类别跳过该字段（面板既有红字路径）——0xFF
                        // 流入 Inspector 会成为资产槽过滤类别，且编码往返把它改写
                        // 回 "prefab"（类别静默漂移）
                        if ((d.assetKind = AssetKindFromName(ak->get<std::string>().c_str())) ==
                            0xFF)
                            continue;
                    }
                    // "def"（批③ SDK 扩展）：缺键 = 旧 SDK，面板显示"未设置"
                    if (auto df = fj.find("def"); df != fj.end() && !df->is_null())
                        d.hasDefault = DecodeValue(*df, d.kind, d.def);
                } catch (const Json::exception&) {
                    // 单字段坏数据：保留已解出的部分（kind/name），可选面缺失
                }
                td.fields.push_back(std::move(d));
            }
        }
        out.push_back(std::move(td));
    }
    return out;
}

} // namespace lemon::scripting
