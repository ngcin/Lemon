// Lemon 编辑器 — 编辑器级设置持久化（默认 `$HOME/.lemon/editor-settings.json`，
// Windows `%APPDATA%\Lemon\editor-settings.json`；recent.json 同款口径：
// 损坏 = 静默回默认，不阻断启动）。语言项由 i18n 菜单读写；
// picker 段由 FilePicker 读写（M11 批⑤，ADR-024 D15）；appearance 段由首选项对话框
// 写、ImGuiBackend 启动读（M15 批⑭：字体族 + 全局缩放，v1 重启生效）。
// 路径优先级：进程内覆盖（SetEditorSettingsPathOverride，冒烟族启动即改道临时文件）
// → 环境变量 LEMON_EDITOR_SETTINGS_PATH → 默认路径（Windows `%APPDATA%\Lemon\`；
// macOS / Linux `$HOME/.lemon/`）。回归不得写用户真设置。
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace lemon::editor {

/// 文件对话框持久化段（全部 FilePicker 实例共享一份）
struct PickerSettings {
    std::vector<std::string> favorites; // 收藏目录（绝对路径，去重保序）
    std::vector<std::string> recent;    // 最近访问目录（新 → 旧，最多 10）
    bool listView = false;              // 内容视图：false = 网格 / true = 列表
    std::string sort = "name";          // name | modified | size
};

/// 外观偏好（M15 批⑭ / ADR-030 K2）：fontPath 空 = 自动系统字体栈；
/// uiScale 只接受四档（1.0 / 1.25 / 1.5 / 2.0），加载侧归一，不信任外部值。
struct AppearanceSettings {
    std::string fontPath;
    float uiScale = 1.0f;
};

inline constexpr float kUiScalePresets[] = {1.0f, 1.25f, 1.5f, 2.0f};
inline constexpr int kUiScalePresetCount = 4;

/// 四档之一（±0.001）；首选项对话框与加载侧同口径
bool ValidUiScale(float v);
/// 合法值原样返回，其余（含 NaN / 负数 / 任意 px 口径）回 1.0
float NormalizeUiScale(float v);

struct EditorSettings {
    std::string language = "zh-CN";
    PickerSettings picker;
    AppearanceSettings appearance;
};

/// 进程内改道设置文件（空 = 不覆盖）。冒烟族用：对话框会把收藏 / 最近 / 视图 / 排序
/// 写盘，既不能写用户真设置，也不能读它（用户存的排序键会改选择器显示序）
void SetEditorSettingsPathOverride(std::string path);

/// 设置文件路径（空 = 无 HOME，不可用）
std::string EditorSettingsPath();

EditorSettings LoadEditorSettings();
void SaveEditorSettings(const EditorSettings& s);

} // namespace lemon::editor
