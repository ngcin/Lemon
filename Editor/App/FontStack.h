// Lemon 编辑器 — 系统字体文件解析（M15 批③，ADR-030 K2）
// 纯 stb_truetype 层：不做任何 ImGui / Vulkan 依赖，只负责「读文件 → 选 face →
// 算行高系数」。字号换算与合并字体装配在 ImGuiBackend（1.92 的 FontSize 语义 =
// 行高；系数公式与 imgui_draw.cpp 的 stbtt 后端同源）。
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace lemon::editor::fontstack {

struct Face {
    std::vector<unsigned char> data; // 整个字体文件（TTC 内多 face 共享）
    int index = 0;                   // TTC face 序号（ImFontConfig::FontNo）
    float lineFactor = 1.0f;         // (ascent − descent) / upem；lineGap 不计（同 ImGui）
    std::string family;
    std::string style;
    std::string path;

    bool Valid() const { return !data.empty(); }
};

/// 读字体文件并选中一个 face。
/// family / style 均空 = 直接用 face 0（TTC 取首个）。否则按 platform 3 的英文名
/// （缺省退中文名）匹配 family（精确）与 style（精确；空 = 不限）；无匹配时
/// face0Fallback=true 退 face 0，否则整文件失败（如 PingFang 误取繁体 face 不如
/// 直接换下一候选）。
/// 失败（读不到 / 无可用 face / stbtt 初始化失败）返回 false。
bool LoadFace(const std::string& path, std::string_view family, std::string_view style,
              bool face0Fallback, Face& out);

} // namespace lemon::editor::fontstack