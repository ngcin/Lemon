// Lemon 编辑器 — 编辑器设置持久化实现（接口见 EditorSettings.h）。
#include "App/EditorSettings.h"

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>

#include <nlohmann/json.hpp>

namespace lemon::editor {

bool ValidUiScale(float v) {
    if (!std::isfinite(v)) return false;
    for (int i = 0; i < kUiScalePresetCount; ++i)
        if (std::fabs(v - kUiScalePresets[i]) <= 0.001f) return true;
    return false;
}

float NormalizeUiScale(float v) { return ValidUiScale(v) ? v : 1.0f; }

namespace {
std::string& OverridePath() {
    static std::string s;
    return s;
}
std::string SettingsPath() {
    if (!OverridePath().empty()) return OverridePath();
    if (const char* o = std::getenv("LEMON_EDITOR_SETTINGS_PATH")) return o;
#if defined(_WIN32)
    // M15 批⑭：Windows 原生环境通常无 HOME；按平台惯例落 %APPDATA%\Lemon
    if (const char* appdata = std::getenv("APPDATA"))
        return std::string(appdata) + "\\Lemon\\editor-settings.json";
#endif
    const char* home = std::getenv("HOME");
    return home ? std::string(home) + "/.lemon/editor-settings.json" : std::string();
}
} // namespace

void SetEditorSettingsPathOverride(std::string path) { OverridePath() = std::move(path); }

std::string EditorSettingsPath() { return SettingsPath(); }

EditorSettings LoadEditorSettings() {
    EditorSettings s;
    const std::string p = SettingsPath();
    if (p.empty()) return s;
    std::ifstream f(p, std::ios::binary);
    if (!f) return s;
    const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    const nlohmann::json doc = nlohmann::json::parse(text, nullptr, false);
    if (doc.is_discarded()) return s;
    if (doc.contains("language") && doc.at("language").is_string())
        s.language = doc.at("language").get<std::string>();
    if (doc.contains("picker") && doc.at("picker").is_object()) {
        const nlohmann::json& p = doc.at("picker");
        auto readList = [&p](const char* key, std::vector<std::string>& out) {
            out.clear();
            if (p.contains(key) && p.at(key).is_array())
                for (const nlohmann::json& v : p.at(key))
                    if (v.is_string()) out.push_back(v.get<std::string>());
        };
        readList("favorites", s.picker.favorites);
        readList("recent", s.picker.recent);
        if (p.contains("listView") && p.at("listView").is_boolean())
            s.picker.listView = p.at("listView").get<bool>();
        if (p.contains("sort") && p.at("sort").is_string()) {
            const std::string k = p.at("sort").get<std::string>();
            if (k == "name" || k == "modified" || k == "size") s.picker.sort = k;
        }
    }
    // M15 批⑭：appearance 段（缺失 / 类型不符 = 保持默认；uiScale 归一四档）
    if (doc.contains("appearance") && doc.at("appearance").is_object()) {
        const nlohmann::json& a = doc.at("appearance");
        if (a.contains("fontPath") && a.at("fontPath").is_string())
            s.appearance.fontPath = a.at("fontPath").get<std::string>();
        if (a.contains("uiScale") && a.at("uiScale").is_number())
            s.appearance.uiScale = NormalizeUiScale(a.at("uiScale").get<float>());
    }
    return s;
}

void SaveEditorSettings(const EditorSettings& s) {
    const std::string p = SettingsPath();
    if (p.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(p).parent_path(), ec);
    nlohmann::json doc;
    doc["version"] = 2; // M15 批⑭：+ appearance；加载侧不校验版本
    doc["language"] = s.language;
    nlohmann::json picker;
    picker["favorites"] = s.picker.favorites;
    picker["recent"] = s.picker.recent;
    picker["listView"] = s.picker.listView;
    picker["sort"] = s.picker.sort;
    doc["picker"] = picker;
    nlohmann::json appearance;
    appearance["fontPath"] = s.appearance.fontPath;
    appearance["uiScale"] = s.appearance.uiScale;
    doc["appearance"] = appearance;
    std::ofstream of(p, std::ios::binary | std::ios::trunc);
    of << doc.dump(2);
}

} // namespace lemon::editor
