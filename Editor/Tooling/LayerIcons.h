// Lemon 编辑器 — 图层行眼睛/锁矢量图标（M12 批⑤a/b；层级行与瓦片面板共用）
// 免字体字形依赖；颜色由调用方给（启用/停用/锁定/解锁）。
#pragma once

#include "imgui.h"

namespace lemon::editor::ui {

inline void DrawEyeIcon(ImDrawList* dl, ImVec2 c, float r, bool on, ImU32 col) {
    const float rr = r * 0.8f;
    dl->AddCircle(c, rr, col, 14, 1.3f);
    if (on)
        dl->AddCircleFilled(c, rr * 0.32f, col, 8);
    else
        dl->AddLine(ImVec2(c.x - rr, c.y + rr), ImVec2(c.x + rr, c.y - rr), col, 1.3f);
}

inline void DrawLockIcon(ImDrawList* dl, ImVec2 c, float r, bool locked, ImU32 col) {
    const float bw = r * 1.1f, bh = r * 0.9f;
    dl->AddRectFilled(ImVec2(c.x - bw * 0.5f, c.y - r * 0.05f),
                      ImVec2(c.x + bw * 0.5f, c.y - r * 0.05f + bh), col, 2.0f);
    const float sr = r * 0.45f;
    if (locked)
        dl->PathArcTo(ImVec2(c.x, c.y - r * 0.1f), sr, 3.14159f, 6.28318f, 10);
    else
        dl->PathArcTo(ImVec2(c.x + r * 0.25f, c.y - r * 0.1f), sr, 3.14159f, 4.71239f, 7);
    dl->PathStroke(col, 0, 1.3f);
}

} // namespace lemon::editor::ui
