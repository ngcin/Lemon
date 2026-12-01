// Lemon 引擎 — FitViewport 实现（M13 批①；契约见 ViewportFit.h）
#include "Renderer/ViewportFit.h"

#include <algorithm>
#include <cmath>

namespace lemon::renderer {
namespace {

constexpr uint32_t kMinRectPx = 8;

uint32_t ClampRectSize(uint32_t v, uint32_t swap) {
    if (swap <= kMinRectPx) return swap; // 极小窗：矩形 = 交换链本身（下限不越界）
    return std::clamp(v, kMinRectPx, swap);
}

} // namespace

ViewportFit FitViewport(uint32_t swapW, uint32_t swapH, uint32_t designW, uint32_t designH,
                        StretchMode mode) {
    ViewportFit out;
    out.w = swapW;
    out.h = swapH;
    const float swapAspect =
        (swapW > 0 && swapH > 0) ? (float)swapW / (float)swapH : 1.0f;
    const float designAspect =
        (designW > 0 && designH > 0) ? (float)designW / (float)designH : swapAspect;
    out.cameraAspect = (mode == StretchMode::Expand) ? swapAspect : designAspect;
    if (mode != StretchMode::Keep || designW == 0 || designH == 0 || swapW == 0 || swapH == 0)
        return out; // expand/fill/退化参数 = 全幅
    const float scale = std::min((float)swapW / (float)designW, (float)swapH / (float)designH);
    out.w = ClampRectSize((uint32_t)std::lround((float)designW * scale), swapW);
    out.h = ClampRectSize((uint32_t)std::lround((float)designH * scale), swapH);
    out.x = (swapW - out.w) / 2;
    out.y = (swapH - out.h) / 2;
    return out;
}

} // namespace lemon::renderer
