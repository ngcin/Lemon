// Lemon 引擎 — AnimAsset 实现（M6a 批② T3 / M7a 批② 下沉；见 AnimAsset.h 契约注记）
#include "Assets/AnimAsset.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>

#include "Assets/AssetTypes.h"
#include "nlohmann/json.hpp"

namespace lemon::assets {

namespace {
ClipData Fail(const char* what, size_t frame) {
    ClipData out;
    char buf[160];
    std::snprintf(buf, sizeof(buf), "%s（帧 %zu）", what, frame);
    out.error = buf;
    return out;
}
} // namespace

ClipData ParseClipJson(std::string_view text) {
    ClipData out;
    const nlohmann::json doc =
        nlohmann::json::parse(text, nullptr, false); // 不抛（discarded = 坏档）
    if (doc.is_discarded() || !doc.is_object())
        return Fail("clip 解析失败：非 JSON 对象", 0);
    if (!doc.contains("frames") || !doc.at("frames").is_array())
        return Fail("clip 解析失败：缺 frames[] 数组", 0);
    if (!doc.contains("fps") || !doc.at("fps").is_number())
        return Fail("clip 解析失败：缺 fps 数值", 0);
    if (doc.contains("name") && doc.at("name").is_string())
        out.name = doc.at("name").get<std::string>();
    out.fps = doc.at("fps").get<float>();
    // #48（F20 同口径）：非有限 fps 解析期拒——nlohmann 浮点扫描不查 ERANGE
    //（"1e999" 得 inf），序列化点 (long long) 转换对 inf 是 UB
    if (!std::isfinite(out.fps))
        return Fail("clip 解析失败：fps 非有限（inf/NaN）", 0);
    // T3b-2：loopMode 可选字段优先；缺省从 legacy "loop" bool 派生（缺 loop = true）
    if (doc.contains("loopMode") && doc.at("loopMode").is_number_integer()) {
        const int64_t m = doc.at("loopMode").get<int64_t>();
        out.loopMode = m >= 0 && m <= 2 ? (int)m : 1; // 越界防御 = Loop
    } else {
        // legacy "loop" 需类型预检（review 2026-10-02 #30）：手写/外部工具常见的
        // "loop": 1 直接 get<bool>() 会抛 nlohmann type_error 穿透调用链（调用点
        // 均 bare 调用无 try/catch）= std::terminate——本函数契约"坏档不炸调用方"
        if (doc.contains("loop") && !doc.at("loop").is_boolean())
            return Fail("clip 解析失败：loop 非布尔（手写档请用 true/false）", 0);
        out.loopMode = !doc.contains("loop") || doc.at("loop").get<bool>() ? 1 : 0;
    }
    for (const nlohmann::json& fr : doc.at("frames")) {
        const size_t idx = out.frames.size();
        if (!fr.is_object() || !fr.contains("sheet") || !fr.contains("cell"))
            return Fail("帧缺 sheet/cell 字段", idx);
        if (!fr.at("sheet").is_string() || !fr.at("cell").is_number())
            return Fail("帧 sheet/cell 类型不对", idx);
        const std::string hex = fr.at("sheet").get<std::string>();
        const uint64_t guid = HexToGuid(hex.c_str());
        if (guid == 0) return Fail("sheet 非 16 位 hex GUID", idx);
        const nlohmann::json& cell = fr.at("cell");
        if (cell.is_number_unsigned()) {
            out.frames.push_back({guid, cell.get<uint32_t>()});
        } else if (cell.is_number_integer() && cell.get<int64_t>() >= 0) {
            out.frames.push_back({guid, (uint32_t)cell.get<int64_t>()});
        } else {
            return Fail("cell 负数/超界", idx);
        }
    }
    // T3d 批③：帧事件表（可选；帧号越帧表 = 解析期拒绝——打点必须落在实帧上）
    if (doc.contains("events")) {
        if (!doc.at("events").is_array()) return Fail("events 非数组", out.frames.size());
        for (const nlohmann::json& ev : doc.at("events")) {
            const size_t idx = out.events.size();
            if (!ev.is_object() || !ev.contains("frame") || !ev.at("frame").is_number())
                return Fail("事件缺 frame 数值", idx);
            const nlohmann::json& fr = ev.at("frame");
            uint32_t frame;
            if (fr.is_number_unsigned())
                frame = fr.get<uint32_t>();
            else if (fr.is_number_integer() && fr.get<int64_t>() >= 0)
                frame = (uint32_t)fr.get<int64_t>();
            else
                return Fail("事件 frame 负数/超界", idx);
            if (frame >= out.frames.size()) return Fail("事件帧号越帧表", idx);
            uint32_t id = 0;
            if (ev.contains("id")) {
                if (!ev.at("id").is_number()) return Fail("事件 id 非数值", idx);
                const nlohmann::json& j = ev.at("id");
                if (j.is_number_unsigned())
                    id = j.get<uint32_t>();
                else if (j.is_number_integer() && j.get<int64_t>() >= 0)
                    id = (uint32_t)j.get<int64_t>();
                else
                    return Fail("事件 id 负数/超界", idx);
                // #47：id 是 u16 线上格式（ClipEventDef.id uint16_t，1..65535、
                // 0 保留）——超域解析期硬拒（与帧号越帧表同款），否则 PlayCaches
                // 窄化静默截断（70000→4464）与编辑器 lint 口径互相矛盾
                if (id > 65535)
                    return Fail("事件 id 超 16 位域（1..65535）", idx);
            }
            ClipEventEdit def; // ⑬c：val 可选数值载荷（hasVal 区分未写与写了 0）
            def.frame = frame;
            def.id = id;
            if (ev.contains("val")) {
                if (!ev.at("val").is_number()) return Fail("事件 val 非数值", idx);
                def.val = ev.at("val").get<float>();
                if (!std::isfinite(def.val))
                    return Fail("事件 val 非有限（inf/NaN）", idx); // #48 同 fps
                def.hasVal = true;
            }
            out.events.push_back(def);
        }
    }
    out.ok = true;
    return out;
}

std::string ClipToJson(const ClipData& c) {
    if (!c.ok) return {};
    // 非整值 = to_chars 最短往返（review F25：原 %.1f 对 0.15/8.333 类值保存-重载
    // 静默漂移 + 严格 == 预验拒保存；短值仍短——7.5→"7.5"），整值省小数（8 不写 8.0）
    char fpsBuf[40];
    if (c.fps == (float)(long long)c.fps)
        std::snprintf(fpsBuf, sizeof(fpsBuf), "%lld", (long long)c.fps);
    else {
        const auto r = std::to_chars(fpsBuf, fpsBuf + sizeof(fpsBuf), c.fps);
        *r.ptr = '\0';
    }
    // 名字字段必须经 JsonEscape（review 2026-10-02 #5）——名字含引号/反斜杠时
    // 原样拼接写出非法 JSON，TrySave 覆写原档即数据丢失
    std::string out = "{\n  \"schemaVersion\": 1,\n  \"name\": ";
    out += JsonEscape(c.name);
    out += ",\n  \"fps\": ";
    out += fpsBuf;
    out += ",\n  \"loop\": ";
    out += c.loopMode != 0 ? "true" : "false";
    if (c.loopMode == 2) out += ",\n  \"loopMode\": 2"; // T3b-2：仅 PingPong 落盘
    out += ",\n  \"frames\": [";
    // 帧行 = Samples/yami 既有 .anim 同款多行对象（规范格式：面板保存后旧档 diff
    // 只见被改字段；生成器单行档一旦经面板保存也归一到本格式）
    for (size_t i = 0; i < c.frames.size(); ++i) {
        char fr[112];
        std::snprintf(fr, sizeof(fr),
                      "%s\n    {\n      \"sheet\": \"%s\",\n      \"cell\": %u\n    }",
                      i ? "," : "", GuidToHex(c.frames[i].sheetGuid).c_str(),
                      c.frames[i].cell);
        out += fr;
    }
    out += c.frames.empty() ? "]" : "\n  ]";
    // T3d 批③：帧事件表（仅非空时追加——旧档 no-edit 往返逐字节不变）
    if (!c.events.empty()) {
        out += ",\n  \"events\": [";
        for (size_t i = 0; i < c.events.size(); ++i) {
            // ⑬c：val 仅 hasVal 时落盘（旧档 no-edit 往返逐字节不变；格式与
            // fps 同款——整值省小数、非整值 to_chars 最短往返（F25））
            char valBuf[40];
            if (c.events[i].hasVal) {
                const float v = c.events[i].val;
                if (v == (float)(long long)v)
                    std::snprintf(valBuf, sizeof valBuf, "%lld",
                                  (long long)v);
                else {
                    const auto r = std::to_chars(valBuf, valBuf + sizeof(valBuf), v);
                    *r.ptr = '\0';
                }
            }
            char ev[128];
            if (c.events[i].id != 0)
                std::snprintf(ev, sizeof(ev), "%s\n    { \"frame\": %u, \"id\": %u%s%s }",
                              i ? "," : "", c.events[i].frame, c.events[i].id,
                              c.events[i].hasVal ? ", \"val\": " : "",
                              c.events[i].hasVal ? valBuf : "");
            else
                std::snprintf(ev, sizeof(ev), "%s\n    { \"frame\": %u%s%s }",
                              i ? "," : "", c.events[i].frame,
                              c.events[i].hasVal ? ", \"val\": " : "",
                              c.events[i].hasVal ? valBuf : "");
            out += ev;
        }
        out += "\n  ]";
    }
    out += "\n}";
    return out;
}

// ---- T3c 动画集（.ani）----------------------------------------------------------

namespace {
AnimSetData FailSet(const char* what, size_t seg) {
    AnimSetData out;
    char buf[160];
    std::snprintf(buf, sizeof(buf), "%s（段 %zu）", what, seg);
    out.error = buf;
    return out;
}
} // namespace

AnimSetData ParseAnimSetJson(std::string_view text) {
    AnimSetData out;
    const nlohmann::json doc = nlohmann::json::parse(text, nullptr, false);
    if (doc.is_discarded() || !doc.is_object())
        return FailSet("animset 解析失败：非 JSON 对象", 0);
    if (!doc.contains("segments") || !doc.at("segments").is_array())
        return FailSet("animset 解析失败：缺 segments[] 数组", 0);
    if (doc.contains("name") && doc.at("name").is_string())
        out.name = doc.at("name").get<std::string>();
    for (const nlohmann::json& sg : doc.at("segments")) {
        const size_t idx = out.segments.size();
        if (!sg.is_object() || !sg.contains("name") || !sg.contains("clip"))
            return FailSet("段缺 name/clip 字段", idx);
        if (!sg.at("name").is_string() || !sg.at("clip").is_string())
            return FailSet("段 name/clip 类型不对", idx);
        out.segments.push_back({sg.at("name").get<std::string>(),
                                HexToGuid(sg.at("clip").get<std::string>().c_str())});
        if (out.segments.back().name.empty())
            return FailSet("段 name 为空", idx);
        if (out.segments.back().clipGuid == 0)
            return FailSet("clip 非 16 位 hex GUID", idx);
    }
    out.ok = true;
    return out;
}

std::string AnimSetToJson(const AnimSetData& s) {
    if (!s.ok) return {};
    std::string out = "{\n  \"schemaVersion\": 1,\n  \"name\": ";
    out += JsonEscape(s.name);
    out += ",\n  \"segments\": [";
    // 定长 char[128] snprintf 换直接拼接（review 2026-10-02 #5）：段名 >约 63 字符
    // 被静默截断——下次解析名不符/长度失真；名字同时走 JsonEscape
    for (size_t i = 0; i < s.segments.size(); ++i) {
        out += i ? ",\n    {\n      \"name\": " : "\n    {\n      \"name\": ";
        out += JsonEscape(s.segments[i].name);
        out += ",\n      \"clip\": \"";
        out += GuidToHex(s.segments[i].clipGuid);
        out += "\"\n    }";
    }
    out += s.segments.empty() ? "]\n}" : "\n  ]\n}";
    return out;
}

std::string JsonEscape(std::string_view s) {
    // 转义规则单源：nlohmann dump（RFC 8259；ensure_ascii=false——中文原样可读）。
    // 输出含首尾引号，直接作为 JSON 字符串字面量嵌入
    return nlohmann::json(s).dump();
}

bool ValidateAssetName(std::string_view n, std::string* why) {
    // M7a 批① D7 残余：改名/建段四处入口的校验硬化单源。此前各处只拒
    // 空/`/`/`\`/`..`——`"` 与控制字符靠 JsonEscape 兜底（写侧已不毁档），但
    // 名字同时是文件名母体与集内按名解析键，放行怪字符只会把问题推迟到
    // 运行时；>64B 先拦（文件系统 255B 上限太晚、集内名字过长无收益）。
    const auto reject = [&](const char* reason) {
        if (why) *why = reason;
        return false;
    };
    if (n.empty()) return reject("名字为空");
    if (n.find('/') != std::string_view::npos) return reject("名字含 /");
    if (n.find('\\') != std::string_view::npos) return reject("名字含 \\");
    if (n.find("..") != std::string_view::npos) return reject("名字含 ..");
    if (n.find('"') != std::string_view::npos) return reject("名字含引号 \"");
    for (char c : n)
        if ((unsigned char)c < 0x20) return reject("名字含控制字符");
    if (n.size() > 64) return reject("名字超过 64 字节（中文约 21 字）");
    return true;
}

size_t SanitizeClipEvents(ClipData& c) {
    // M7a 批① M22：删帧后帧事件越界清理（批⑫/⑬ 起事件有胶片带打点 + 编辑
    // 模态入口，但删帧级联仍走本兜底）。越界事件若不清，TrySave 的 roundtrip
    // 预验必拒（Parse 对 frame≥frames.size() 硬拒）→ 保存链自锁。
    const size_t before = c.events.size();
    c.events.erase(std::remove_if(c.events.begin(), c.events.end(),
                                  [&](const ClipEventEdit& e) {
                                      return e.frame >= c.frames.size();
                                  }),
                   c.events.end());
    return before - c.events.size();
}

} // namespace lemon::assets
