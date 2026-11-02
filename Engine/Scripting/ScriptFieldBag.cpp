// Lemon 引擎 — M8.5 批③：影子值袋的单字段读写（JSON ↔ 变体）
//
// 袋的单一事实源是 JSON 原文（ADR-020 M4）——本文件只做"取一个键 / 写一个键"，
// 未知键原样保留（改名期字段不丢）。JSON 类型只在本 .cpp（nlohmann 红线）。
// 频率 = 编辑器 Inspector 绘制 / Undo 恢复（选中实体级），sim 热路径零涉及。
#include "Scripting/ScriptFieldBag.h"

#include <nlohmann/json.hpp>

namespace lemon::scripting {

namespace {
using Json = nlohmann::json;
}

bool BagGetValue(const ScriptFieldBag* bag, const char* className, const char* field,
                 ScriptFieldKind kind, ScriptFieldValue& out) {
    const ScriptFieldEntry* e = bag ? FindEntry(*bag, className) : nullptr;
    if (!e || e->fieldsJson.empty() || !field) return false;
    Json obj = Json::parse(e->fieldsJson, nullptr, false);
    if (obj.is_discarded() || !obj.is_object()) return false;
    auto it = obj.find(field);
    if (it == obj.end()) return false;
    // 复用值编解码（dump 片段再解——编辑器频率，省一套重复实现）
    return ParseValueJson(it->dump(), kind, out);
}

bool BagSetValue(ScriptFieldBag& bag, const char* className, const char* field,
                 ScriptFieldKind kind, const ScriptFieldValue& v) {
    if (!className || !className[0] || !field || !field[0]) return false;
    const ScriptFieldEntry* cur = FindEntry(bag, className);
    Json obj = Json::object();
    if (cur && !cur->fieldsJson.empty()) {
        obj = Json::parse(cur->fieldsJson, nullptr, false);
        if (obj.is_discarded() || !obj.is_object()) {
            // 坏原文：不静默覆盖（可能是未来版本字段），响亮失败让调用方红字
            return false;
        }
    }
    Json val = Json::parse(ValueToJson(kind, v), nullptr, false);
    if (val.is_discarded()) return false; // 编码器自洽性防线（理论不可达）
    obj[field] = std::move(val);
    return SetFieldsJson(bag, className, obj.dump());
}

} // namespace lemon::scripting
