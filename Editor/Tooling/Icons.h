// Lemon 编辑器 — UI 图标统一出口（M4.7b → M15 批④：三套封装合一）
// 源 = 图标形状页（ViewportRenderer BuildIconPage：原型 SVG 路径 64px 烘培）；白形状经 tint
// 染主题色。 绘制端只走本文件：ImGui 项 = DrawIcon / IconButton；drawlist = DrawIconAt。
#pragma once

#include <utility>

#include "App/EditorApp.h"
#include "Interaction/ViewportRenderer.h"
#include "Tooling/Theme.h"
#include "imgui.h"
#include "imgui_internal.h" // MenuItemEx / ImGuiWindow::DC.MenuColumns（批⑤ 菜单行内图标）

namespace lemon::editor::ui {

/// 图标页纹理与 uv（flipX 交换 u；返回 null = 纹理未注册 / 设备丢失）
inline void* IconUV(EditorApp& app, IconKind k, bool flipX, float& u0, float& v0, float& u1,
                    float& v1) {
    void* tex = app.Viewport().IconTex();
    if (!tex) return nullptr;
    app.Viewport().Assets().IconUV(k, u0, v0, u1, v1);
    if (flipX) std::swap(u0, u1);
    return tex;
}

/// 当前光标处绘制图标（行前缀/列表项用；不产生交互区）
inline void DrawIcon(EditorApp& app, IconKind k, const ImVec2& size, const ImVec4& tint) {
    float u0, v0, u1, v1;
    void* tex = IconUV(app, k, false, u0, v0, u1, v1);
    if (!tex) return;
    ImGui::ImageWithBg(tex, size, ImVec2(u0, v0), ImVec2(u1, v1), ImVec4(0.0f, 0.0f, 0.0f, 0.0f),
                       tint);
}

/// 在任意位置画图标（中心 + 边长；drawlist 版，不走 ImGui 光标）
inline void DrawIconAt(EditorApp& app, IconKind k, const ImVec2& center, float size, ImU32 col,
                       bool flipX = false) {
    float u0, v0, u1, v1;
    void* tex = IconUV(app, k, flipX, u0, v0, u1, v1);
    if (!tex) return;
    const float h = size * 0.5f;
    ImGui::GetWindowDrawList()->AddImage((ImTextureID)tex, ImVec2(center.x - h, center.y - h),
                                         ImVec2(center.x + h, center.y + h), ImVec2(u0, v0),
                                         ImVec2(u1, v1), col);
}

/// IconButton 的显式尺寸（排布方按它精算：工具栏居中 / Scene 工具胶囊宽度）。
/// 与 FramePadding 无关——IconButton 自带固定尺寸。
inline ImVec2 IconButtonSize(const ImVec2& iconSize = ImVec2(18, 18)) {
    return ImVec2(iconSize.x + 8, iconSize.y + 6);
}

/// 图标按钮：透明底（active = 主题蓝强调底），图标叠于按钮上；flipX = 水平
/// 镜像（上一帧/下一帧共用同形 glyph 的方向性图标）
inline bool IconButton(EditorApp& app, IconKind k, const char* id, bool active,
                       const ImVec2& iconSize = ImVec2(18, 18), bool flipX = false) {
    float u0, v0, u1, v1;
    void* tex = IconUV(app, k, flipX, u0, v0, u1, v1);
    if (!tex) return ImGui::Button(id);
    ImGui::PushStyleColor(ImGuiCol_Button,
                          active ? theme::kAccentDim : ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, active ? theme::kAccentDim : theme::kBgMid);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, theme::kBgActive);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4, 3));
    const bool clicked = ImGui::Button(id, IconButtonSize(iconSize));
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);
    const ImVec2 p = ImGui::GetItemRectMin(), s = ImGui::GetItemRectSize();
    ImGui::GetWindowDrawList()->AddImage(
        (ImTextureID)tex, ImVec2(p.x + (s.x - iconSize.x) * 0.5f, p.y + (s.y - iconSize.y) * 0.5f),
        ImVec2(p.x + (s.x + iconSize.x) * 0.5f, p.y + (s.y + iconSize.y) * 0.5f), ImVec2(u0, v0),
        ImVec2(u1, v1), ImGui::ColorConvertFloat4ToU32(active ? theme::kTextBright : theme::kText));
    return clicked;
}

/// 菜单行内图标（M15 批⑤，ADR-030 P7）：`MenuItemEx` 预留图标列（4 空格宽），
/// 返回后按 `MenuColumns.OffsetIcon` 贴纹理——ID / 命中 / 快捷键 / 勾选态全部沿用
/// `MenuItemEx`。`IconKind::Count` = 只预留列不贴（同一菜单内标签列对齐）。
inline bool MenuItemIcon(EditorApp& app, IconKind k, const char* label,
                         const char* shortcut = nullptr, bool selected = false,
                         bool enabled = true) {
    const bool pressed = ImGui::MenuItemEx(label, "    ", shortcut, selected, enabled);
    if (k == IconKind::Count) return pressed;
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    const ImVec2 p = ImGui::GetItemRectMin();
    const ImVec2 s = ImGui::GetItemRectSize();
    const float sz = theme::FontPrimaryPx() * (16.0f / 22.0f); // 16 设计 px（主行高 22）
    const float x = p.x + (float)window->DC.MenuColumns.OffsetIcon;
    const float y = p.y + (s.y - sz) * 0.5f;
    DrawIconAt(app, k, ImVec2(x + sz * 0.5f, y + sz * 0.5f), sz,
               ImGui::GetColorU32(enabled ? theme::kText : theme::kTextDim));
    return pressed;
}

inline bool MenuItemIcon(EditorApp& app, IconKind k, const char* label,
                         const char* shortcut, bool* p_selected, bool enabled = true) {
    const bool pressed = MenuItemIcon(app, k, label, shortcut,
                                      p_selected != nullptr && *p_selected, enabled);
    if (pressed && p_selected != nullptr) *p_selected = !*p_selected;
    return pressed;
}

} // namespace lemon::editor::ui