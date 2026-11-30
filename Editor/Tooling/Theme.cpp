// Lemon 编辑器 — 主题铺设（M4.7a；token 见 Theme.h）
#include "Tooling/Theme.h"

namespace lemon::editor::theme {

void ApplyTheme(float uiScale) {
    ImGui::StyleColorsDark(); // 基线（未显式覆盖项沿用），下方整体重铺关键面
    ImGuiStyle& s = ImGui::GetStyle();
    // M15 批⑭：k = 用户全局缩放（DPI 由 1.92 自动栅格，不入乘）
    const float k = uiScale > 0.0f ? uiScale : 1.0f;
    s.WindowRounding = kWindowRounding * k;
    s.ChildRounding = kWindowRounding * k;
    s.FrameRounding = kRounding * k;
    s.GrabRounding = kRounding * k;
    s.PopupRounding = kRounding * k;
    s.TabRounding = kTabRounding * k;
    s.ScrollbarRounding = kScrollbarRounding * k;
    s.WindowBorderSize = kBorderSize * k;
    s.FrameBorderSize = kBorderSize * k;
    s.WindowPadding = ImVec2(kPad * k, kPad * k);
    // 控件高拉回 kCtrlH：行高（1.92 字号，批③ 实测）之外各占一半；字体缺失回退时同样成立
    const float framePadY = (kCtrlH * k - FontPrimaryPx()) * 0.5f;
    s.FramePadding = ImVec2(kPad * k, framePadY > 0.0f ? framePadY : 0.0f);
    s.ItemSpacing = ImVec2(kGap * k, kItemGapY * k);
    s.ScrollbarSize = kScrollbarSize * k;
    s.ScrollbarPadding = kScrollbarInset * k; // P6：13px 热区内 5px 滑块

    ImVec4* c = s.Colors;
    // 背景三层：深（窗口）→ 中（控件）→ hover/active 渐亮；弹层同深色微透
    c[ImGuiCol_WindowBg] = kBgDeep;
    c[ImGuiCol_ChildBg] = kBgDeep;
    c[ImGuiCol_PopupBg] = kPopupBg;
    c[ImGuiCol_Border] = kBorder;
    c[ImGuiCol_BorderShadow] = kTransparent;
    c[ImGuiCol_TitleBg] = kTitleBg;
    c[ImGuiCol_TitleBgActive] = kMenuBg; // 与菜单栏同值（#212124）
    c[ImGuiCol_TitleBgCollapsed] = kTitleBg;
    c[ImGuiCol_MenuBarBg] = kMenuBg;
    c[ImGuiCol_ScrollbarBg] = kTransparent; // P6：轨道透明，只画 5px 滑块
    c[ImGuiCol_ScrollbarGrab] = kBgMid;
    c[ImGuiCol_ScrollbarGrabHovered] = kBgHover;
    c[ImGuiCol_ScrollbarGrabActive] = kBgActive;
    // 控件
    c[ImGuiCol_FrameBg] = kBgMid;
    c[ImGuiCol_FrameBgHovered] = kBgHover;
    c[ImGuiCol_FrameBgActive] = kBgActive;
    c[ImGuiCol_Button] = kBgMid;
    c[ImGuiCol_ButtonHovered] = kBgHover;
    c[ImGuiCol_ButtonActive] = kBgActive;
    // 列表选中行/可点行（Hierarchy/菜单项）——主强调的暗化形
    c[ImGuiCol_Header] = kSelectRow;
    c[ImGuiCol_HeaderHovered] = ImVec4(kSelectRow.x * 1.15f, kSelectRow.y * 1.15f,
                                       kSelectRow.z * 1.15f, 0.75f);
    c[ImGuiCol_HeaderActive] = ImVec4(kSelectRow.x * 1.25f, kSelectRow.y * 1.25f,
                                      kSelectRow.z * 1.25f, 0.85f);
    // 勾选/滑块/分隔
    c[ImGuiCol_CheckMark] = kAccent;
    c[ImGuiCol_SliderGrab] = kAccentDim;
    c[ImGuiCol_SliderGrabActive] = kAccent;
    c[ImGuiCol_Separator] = kBorder;
    c[ImGuiCol_SeparatorHovered] = kBgActive;
    c[ImGuiCol_SeparatorActive] = kAccent;
    // Tab（面板页签）：选中页签亮一档，激活线走主强调
    c[ImGuiCol_Tab] = kTabOff;
    c[ImGuiCol_TabHovered] = kBgHover;
    c[ImGuiCol_TabSelected] = kTabOn;
    c[ImGuiCol_TabDimmed] = kTabOff;
    c[ImGuiCol_TabDimmedSelected] = kTabOn;
    // Dock（预览/目标高亮走主强调）
    c[ImGuiCol_DockingPreview] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.35f);
    c[ImGuiCol_DockingEmptyBg] = ImVec4(0.075f, 0.076f, 0.082f, 1.0f);
    c[ImGuiCol_ResizeGrip] = ImVec4(kBgMid.x, kBgMid.y, kBgMid.z, 0.40f);
    c[ImGuiCol_ResizeGripHovered] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.60f);
    c[ImGuiCol_ResizeGripActive] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.80f);
    // 文本
    c[ImGuiCol_Text] = kText;
    c[ImGuiCol_TextDisabled] = kTextDim;
    c[ImGuiCol_TextSelectedBg] = ImVec4(kSelectRow.x, kSelectRow.y, kSelectRow.z, 0.80f);
    c[ImGuiCol_DragDropTarget] = kAccent;
    c[ImGuiCol_NavCursor] = kAccent;
    // 表头（Inspector 组件标题等）
    c[ImGuiCol_TableHeaderBg] = kTableHead;
    c[ImGuiCol_TableBorderStrong] = kBorder;
    c[ImGuiCol_TableBorderLight] = ImVec4(0.180f, 0.181f, 0.193f, 1.0f);
    c[ImGuiCol_TableRowBg] = kTransparent;
    c[ImGuiCol_TableRowBgAlt] = ImVec4(1.0f, 1.0f, 1.0f, 0.030f);
    // 模态遮罩（关闭确认等）：中性暗化而非旧黄调
    c[ImGuiCol_ModalWindowDimBg] = ImVec4(0.04f, 0.04f, 0.05f, 0.60f);
}

} // namespace lemon::editor::theme
