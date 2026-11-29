// Lemon 编辑器 — 共用内容视图实现（布局模板与接口见 AssetView.h）
#include "Tooling/AssetView.h"

#include <cstdio>

#include "imgui_internal.h"

namespace lemon::editor::av {

namespace {
/// 下一个 UTF-8 字符边界（已是边界则前进一个字符）
size_t NextCharBoundary(std::string_view s, size_t i) {
    ++i;
    while (i < s.size() && ((unsigned char)s[i] & 0xC0) == 0x80) ++i;
    return i;
}
} // namespace

float DrawTextEllipsified(ImDrawList* dl, float x, float y, std::string_view text, float availW,
                          ImU32 col, float align) {
    if (text.empty() || availW <= 0.0f) return 0.0f;
    ImFont* font = ImGui::GetFont();
    const float size = ImGui::GetFontSize();
    const char* b = text.data();
    const char* e = b + text.size();
    const ImVec2 ts = font->CalcTextSizeA(size, FLT_MAX, 0.0f, b, e);
    const float drawX = x + (availW - ts.x) * align;
    if (ts.x <= availW) {
        dl->AddText(font, size, ImVec2(drawX, y), col, b, e);
        return ts.x;
    }
    // 超宽：退字符（连带 UTF-8 连续字节）直到「前缀 + …」放得下——对字符数二分
    constexpr std::string_view kEll = "\xE2\x80\xA6"; // …
    const float ellW =
        font->CalcTextSizeA(size, FLT_MAX, 0.0f, kEll.data(), kEll.data() + kEll.size()).x;
    int n = 0;
    for (size_t i = 0; i < text.size(); i = NextCharBoundary(text, i)) ++n;
    int lo = 0, hi = n; // 可行（放得下）的最大前缀字符数
    while (lo < hi) {
        const int mid = (lo + hi + 1) / 2;
        size_t off = 0;
        for (int k = 0; k < mid; ++k) off = NextCharBoundary(text, off);
        const float w = font->CalcTextSizeA(size, FLT_MAX, 0.0f, b, b + off).x;
        if (w + ellW <= availW)
            lo = mid;
        else
            hi = mid - 1;
    }
    size_t cut = 0;
    for (int k = 0; k < lo; ++k) cut = NextCharBoundary(text, cut);
    const float w = font->CalcTextSizeA(size, FLT_MAX, 0.0f, b, b + cut).x;
    dl->AddText(font, size, ImVec2(x, y), col, b, b + cut); // 截断时恒左对齐（省略号紧随其后）
    dl->AddText(font, size, ImVec2(x + w, y), col, kEll.data(), kEll.data() + kEll.size());
    return w + ellW;
}

namespace {
/// UI 缩放（设计 16px 字面 = 1）：条内控件的自绘偏移随主题度量缩放（M15 批③）
float ScaleK() { return theme::UiScale(); }
} // namespace

void DrawIconAt(EditorApp& app, IconKind k, const ImVec2& center, float size, ImU32 col,
                bool flipX) {
    void* tex = app.Viewport().IconTex();
    if (!tex) return;
    float u0, v0, u1, v1;
    app.Viewport().Assets().IconUV(k, u0, v0, u1, v1);
    if (flipX) std::swap(u0, u1);
    const float h = size * 0.5f;
    ImGui::GetWindowDrawList()->AddImage((ImTextureID)tex, ImVec2(center.x - h, center.y - h),
                                         ImVec2(center.x + h, center.y + h), ImVec2(u0, v0),
                                         ImVec2(u1, v1), col);
}

bool ToolIconButton(EditorApp& app, IconKind k, const char* id, bool active, bool enabled,
                    const char* tip, const char* hook, bool flipX, const ImVec2& iconSize) {
    const ImGuiStyle& st = ImGui::GetStyle();
    const ImVec2 size(iconSize.x + st.FramePadding.x * 2.0f,
                      iconSize.y + st.FramePadding.y * 2.0f);
    ImGui::PushStyleColor(ImGuiCol_Button,
                          enabled && active ? theme::kAccentDim : ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, theme::kBgMid);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, theme::kBgActive);
    if (!enabled) ImGui::BeginDisabled(); // 灰显仍在位（不交互）：灰掉 ≠ 消失
    const bool clicked = ImGui::Button(id, size);
    if (!enabled) ImGui::EndDisabled();
    ImGui::PopStyleColor(3);
    const ImVec2 p = ImGui::GetItemRectMin(), s = ImGui::GetItemRectSize();
    DrawIconAt(app, k, ImVec2(p.x + s.x * 0.5f, p.y + s.y * 0.5f), iconSize.x,
               !enabled ? DisabledTextColor()
                        : ColorOf(active ? theme::kTextBright : theme::kText),
               flipX);
    if (tip && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
    if (hook) testhooks::Stash(hook, p, ImVec2(p.x + s.x, p.y + s.y));
    return clicked;
}

float ToolButtonWidth(const char* label, IconKind icon, bool caret, float minWidth) {
    const ImGuiStyle& st = ImGui::GetStyle();
    const float k = ScaleK();
    const float textW = label ? ImGui::CalcTextSize(label).x : 0.0f;
    return std::max(minWidth, st.FramePadding.x * 2.0f + (icon != IconKind::Count ? 22.0f * k : 0.0f) +
                                textW + (caret ? 13.0f * k : 0.0f));
}

bool ToolButton(EditorApp& app, const char* label, bool enabled, const char* hook, IconKind icon,
                bool caret, float minWidth) {
    const ImGuiStyle& st = ImGui::GetStyle();
    const float k = ScaleK();
    const ImVec2 ts = ImGui::CalcTextSize(label);
    const bool hasIcon = icon != IconKind::Count;
    const float iconW = hasIcon ? 22.0f * k : 0.0f;
    const float caretW = caret ? 13.0f * k : 0.0f;
    const ImVec2 size(std::max(minWidth, st.FramePadding.x * 2.0f + iconW + ts.x + caretW), 0.0f);
    ImGui::PushID(label); // 同窗多个文字钮：ID 取自文字（内部控件名恒 ##tool）
    if (!enabled) ImGui::BeginDisabled(); // 灰显仍在位（不交互）：灰掉 ≠ 消失
    const bool clicked = ImGui::Button("##tool", size);
    if (!enabled) ImGui::EndDisabled();
    ImGui::PopID();
    const ImVec2 p = ImGui::GetItemRectMin(), s = ImGui::GetItemRectSize();
    const ImU32 col = enabled ? ColorOf(theme::kText) : DisabledTextColor();
    const float cy = p.y + s.y * 0.5f;
    float x = p.x + st.FramePadding.x;
    if (hasIcon) {
        DrawIconAt(app, icon, ImVec2(x + 8.0f * k, cy), 16.0f * k, col);
        x += iconW;
    }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddText(ImVec2(x, cy - ts.y * 0.5f), col, label);
    x += ts.x;
    if (caret)
        dl->AddTriangleFilled(ImVec2(x + 3.0f * k, cy - 2.0f * k),
                              ImVec2(x + 11.0f * k, cy - 2.0f * k),
                              ImVec2(x + 7.0f * k, cy + 2.5f * k), col);
    if (hook) testhooks::Stash(hook, p, ImVec2(p.x + s.x, p.y + s.y));
    return clicked;
}

void BarSeparator() {
    const float h = ImGui::GetFrameHeight() - 10.0f;
    ImGui::SameLine(0.0f, 0.0f);
    ImGui::Dummy(ImVec2(3.0f, h));
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddRectFilled(
        ImVec2(p.x - 2.5f, p.y + 5.0f), ImVec2(p.x - 1.5f, p.y + 5.0f + h),
        ImGui::GetColorU32(ImGuiCol_Separator));
    ImGui::SameLine(0.0f, 0.0f);
    ImGui::Dummy(ImVec2(3.0f, h));
}

namespace {
float sBarY0 = 0.0f; // 窗口局部坐标
float sBarH = 0.0f;
float sBarX0 = 0.0f; // 行首（窗口局部坐标，不含滚动）
bool sBarHairline = false;
} // namespace

void BeginBar(float barH, bool hairline) {
    const float margin = barH >= 32.0f ? 5.0f : 3.0f;
    const ImGuiStyle& st = ImGui::GetStyle();
    // 控件高 = barH − 2 × 边距 → FramePadding.y = (控件高 − 字高) / 2
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                        ImVec2(st.FramePadding.x, (barH - margin * 2.0f - ImGui::GetFontSize()) * 0.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(st.ItemSpacing.x, 0.0f));
    sBarY0 = ImGui::GetCursorPosY();
    sBarX0 = ImGui::GetCursorPosX() - ImGui::GetCurrentWindow()->Scroll.x;
    sBarH = barH;
    sBarHairline = hairline;
    ImGui::SetCursorPosY(sBarY0 + margin);
}

void EndBar() {
    ImGui::PopStyleVar(2);
    if (sBarHairline) {
        const float y = ImGui::GetCursorStartPos().y + sBarY0 + sBarH - 1.0f;
        const ImRect outer = ImGui::GetCurrentWindow()->Rect();
        ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(outer.Min.x, y),
                                                  ImVec2(outer.Max.x, y + 1.0f),
                                                  ColorOf(theme::kBorder));
    }
    ImGui::SetCursorPos(ImVec2(sBarX0, sBarY0 + sBarH));
}

bool EmptyState(const char* title, const char* hint, const char* actionLabel) {
    const ImVec2 c = ImGui::GetCursorScreenPos();
    const float availW = ImGui::GetContentRegionAvail().x;
    const float availH = ImGui::GetContentRegionAvail().y;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float cx = c.x + availW * 0.5f;
    // 顶部留白随可用高度伸缩（矮面板里不把提示顶出可视区）
    float y = c.y + std::clamp((availH - 62.0f) * 0.35f, 6.0f, 64.0f);
    {
        const float w = ImGui::CalcTextSize(title).x;
        dl->AddText(ImVec2(cx - w * 0.5f, y), ColorOf(theme::kText), title);
        y += ImGui::GetTextLineHeightWithSpacing();
    }
    {
        SecondaryFontScope fs;
        const float w = ImGui::CalcTextSize(hint).x;
        dl->AddText(ImVec2(cx - w * 0.5f, y), SecondaryTextColor(), hint);
        y += theme::FontSecondaryPx() + ImGui::GetStyle().ItemSpacing.y + 6.0f;
    }
    bool clicked = false;
    if (actionLabel) {
        SecondaryFontScope fs;
        const ImVec2 ts = ImGui::CalcTextSize(actionLabel);
        const ImRect bb(ImVec2(cx - ts.x * 0.5f - 10.0f, y),
                        ImVec2(cx + ts.x * 0.5f + 10.0f, y + ts.y + 6.0f));
        ImGui::ItemAdd(bb, ImGui::GetID("empty_action"), nullptr, ImGuiItemFlags_NoNav);
        const bool hover = ImGui::IsItemHovered();
        if (hover)
            dl->AddRectFilled(bb.Min, bb.Max, ColorOf(theme::kBgHover), 3.0f);
        dl->AddText(ImVec2(bb.Min.x + 10.0f, bb.Min.y + 3.0f), ColorOf(theme::kAccent),
                    actionLabel);
        if (hover && ImGui::IsMouseReleased(ImGuiMouseButton_Left) &&
            ImGui::IsMouseDragPastThreshold(0) == false)
            clicked = true;
    }
    // 占满剩余高度：整块成为可命中的空白落点（右键菜单 / 拖入 / 点空白清选）
    ImGui::SetCursorScreenPos(c);
    ImGui::Dummy(ImVec2(std::max(1.0f, availW), std::max(1.0f, availH)));
    return clicked;
}

void HitCell(const ImRect& bb, ImGuiID id, CellState& st) {
    static bool sDragLastFrame_ = false; // 上一帧有拖放进行（同帧内各单元共享）
    bool hovered = false, held = false;
    const bool released = ImGui::ButtonBehavior(
        bb, id, &hovered, &held, ImGuiButtonFlags_PressedOnClickRelease | ImGuiButtonFlags_NoNavFocus);
    const ImGuiIO& io = ImGui::GetIO();
    // 拖放进行中 / 刚结束的那一帧：松开鼠标是「放下」不是「点击」（否则拖动起手的那格
    // 会被重新单选，覆盖掉随后的移动结果）
    ImGuiContext& g = *ImGui::GetCurrentContext();
    const bool dragging = g.DragDropActive || sDragLastFrame_;
    sDragLastFrame_ = g.DragDropActive;
    st.hovered = hovered;
    st.held = held;
    st.click = released && !dragging;
    st.press = hovered && !dragging && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    st.doubleClick = hovered && !dragging && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
    st.rightPress = hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right);
    st.ctrl = io.KeyCtrl;
    st.shift = io.KeyShift;
}

} // namespace lemon::editor::av
