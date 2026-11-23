// Lemon 编辑器 — 滚轮缩放纯逻辑（Defold editor camera.clj dolly 同构；2026-11-23）
// 无 ImGui/无窗口：lemon-tests 经 lemon-editor-core 链接做回放单测（防回归）。
//
// 量纲（一手源码核对，App/ScrollWheelTap.h 头注同表）：
//   Defold  editor/src/clj/editor/camera.clj  delta = dolly-delta-scale × getDeltaY()
//           每条滚轮事件对目标相机 fov ×= (1 − delta)（zoom ÷= (1 − delta)）
//   JavaFX  mac GlassViewDelegate.m           精密设备 getDeltaY() = scrollingDeltaY × 0.1
//           （非精密整格滚轮 = legacy deltaY，即 ±1 行/格）
// 即同一份物理滚动，Defold 的换算是"像素 × 0.1 × 0.0015"。Lemon 此前把 SDL 透传的
// legacy deltaY 当"格"按 ×1.064/单位累加——单位对不上，一次轻滚即顶到量程端，
// 限速/钳制只改到达快慢不改总量（用户三轮实报"稍微一滚 → 16×"的根因）。
//
// 两条输入路径：
//   * 精密设备（macOS NSEvent 像素）→ PreciseLog：Defold 同公式
//   * 整格滚轮 / 非 mac 平台 / 冒烟注入（SDL 格）→ NotchLog：每格 ×1.064
//     （Defold 对整格滚轮的字面值是 ×1.0015/格——实务上不可用，不照搬）
#pragma once

#include <algorithm>
#include <cmath>

namespace lemon::editor {

struct WheelZoom {
    static constexpr float kMin = 0.25f; // 量程（10-14 二轮手试口径）
    static constexpr float kMax = 16.0f;
    static constexpr float kDollyScale = 0.0015f; // Defold dolly-delta-scale
    static constexpr float kPreciseUnits = 0.1f;  // JavaFX mac Glass：像素 × 0.1
    // 手感增益（2026-11-23 用户实测定标）：Defold 精确标定在本机（Logitech 自由
    // 滚轮，实测一次轻滚 ~1700-2100px）只有 ×1.29-1.37/次——1.5× 实测仍"还有点慢"
    // → 2.0×（一次轻滚 ≈ ×2，与 Defold 手感对齐用户体感）。唯一手感旋钮：嫌快调小
    // （1.0 = Defold 精确值），嫌慢调大。
    static constexpr float kPreciseGain = 2.0f;
    static constexpr float kInertia = 0.04f;      // Defold dolly-inertia（秒）
    static constexpr float kSnap = 0.008f;        // Defold ortho 吸附阈（相对差）
    static constexpr float kNotchFactor = 1.064f; // 整格路径每格倍率

    /// 精密设备一帧像素增量 → log 倍率（Defold 同公式 × 手感增益）。帧内求和与
    /// Defold 逐事件连乘等价；±0.5 log 定义域防御（±3333px/帧才触发，真实设备
    /// 不可达；双称钳——原 std::min 单边写法负向无界会 log1p(>1) NaN）。
    static float PreciseLog(float px) {
        const float d = std::clamp(kDollyScale * kPreciseUnits * px, -0.5f, 0.5f);
        return kPreciseGain * -std::log1p(-d);
    }
    /// 整格路径：SDL 格数 → log 倍率
    static float NotchLog(float notches) { return notches * std::log(kNotchFactor); }
    static float ClampLog(float l) { return std::clamp(l, std::log(kMin), std::log(kMax)); }

    bool active = false; // 有未收敛的请求靶
    float reqLog = 0.0f; // 请求靶 zoom（log 空间）

    /// 追加一段缩放请求（首次建靶以当前 zoom 为基）。量程钳在靶上。
    void Request(float curZoom, float dLog) {
        if (!active) {
            reqLog = ClampLog(std::log(curZoom));
            active = true;
        }
        reqLog = ClampLog(reqLog + dLog);
    }
    /// 作废滑行（起拖 / F 聚焦接管相机——Defold reset-dolly 同语义）
    void Cancel() { active = false; }
    float Target() const { return std::exp(reqLog); }
    /// 一步收敛到靶并清靶（冒烟断言终态 / 直写相机前清残靶）
    float Settle() {
        active = false;
        return std::exp(reqLog);
    }

    /// 趋近一步，返回新 zoom：factor = 1 − exp(−dt/τ)（Defold apply-dolly-interpolation
    /// 同构，log 空间等比）；距靶相对差 < kSnap 即吸附清靶（无渐近长尾）。
    /// hitch 帧 dt 折到 ≤50ms 防单帧大跳。恒不过冲。
    float Step(float curZoom, float dt) {
        if (!active) return curZoom;
        const float logNow = std::log(curZoom);
        const float k = 1.0f - std::exp(-std::min(dt, 0.05f) / kInertia);
        const float next = logNow + (reqLog - logNow) * k;
        if (std::fabs(reqLog - next) < kSnap) return Settle();
        return std::exp(next);
    }
};

} // namespace lemon::editor
