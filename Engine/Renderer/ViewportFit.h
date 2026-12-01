// Lemon 引擎 — 项目视口适配（M13 批①；ADR-028 D2/D3/S2）
// 纯数学：设计分辨率 × 交换链 → letterbox 矩形 + 相机宽高比。无平台/渲染依赖，单测直测。
#pragma once

#include <cstdint>

namespace lemon::renderer {

/// 适配模式（project.lemon viewport.stretch；缺省 = Keep）
enum class StretchMode : uint8_t { Keep, Expand, Fill };

/// 项目级视口配置（缺省整块 = 旧行为：窗口 1280×720、相机半高 360、宽高比随交换链）
struct ViewportSettings {
    bool hasViewport = false;
    uint32_t width = 0;   // 设计宽（世界/UI 单位，64–16384）
    uint32_t height = 0;  // 设计高（同上）
    StretchMode stretch = StretchMode::Keep;
};

struct ViewportFit {
    uint32_t x = 0, y = 0;  // 交换链像素坐标（keep 居中；其余 0）
    uint32_t w = 0, h = 0;  // 有效画布尺寸（keep = 设计×scale；其余 = 交换链）
    float cameraAspect = 16.0f / 9.0f; // keep/fill = designW/designH；expand = swapW/swapH
};

/// keep：scale = min(swapW/designW, swapH/designH)，矩形 round(design×scale) 居中，
/// 尺寸钳 [8, swap]（与既有 RT 过小折叠口径一致）；expand/fill：矩形 = 全交换链。
ViewportFit FitViewport(uint32_t swapW, uint32_t swapH, uint32_t designW, uint32_t designH,
                        StretchMode mode);

} // namespace lemon::renderer
