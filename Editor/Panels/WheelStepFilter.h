// Lemon 编辑器 — 滚轮步进节流器（SceneView / AnimationPanel / AnimControllerPanel
// 三处缩放共用）。2026-11-23：帧域钳制（每帧 ±2 格）只截单帧洪峰，挡不住触控板/
// 妙控鼠标惯性在 60fps 下的持续 1~2 格/帧（等效 ~120 档/秒，35 档全量程 ~0.3s 打穿
// = 用户实报"稍微一动就放到最大或最小"）——补上时间域限速这一环。
#pragma once

#include <algorithm>
#include <cstdint>

namespace lemon::editor {

/// 滚轮步进节流器：有界队列 + 连发额度 + 最小间隔。
/// 离散滚轮单击 1:1 即时响应（自然滚动节奏 ≥70ms/格，不受限速影响）；
/// 惯性洪峰头部 kZoomBurstSteps 档内仍即时（跟手），之后封顶
/// 1 档 / kZoomStepIntervalMs ≈ 14 档/秒（全量程 ≥2.3s，轻扫不再窜到端点）；
/// 队列有界防松手后长尾漂移，!active 即弃滞留（重进视口不幽灵移档）。
struct WheelStepFilter {
    static constexpr int kBurstSteps = 3;        // 新输入头部即时档数（冒烟注入兼容：f59-61 三帧三档）
    static constexpr int kStepIntervalMs = 70;   // 连发耗尽后的最小移档间隔
    static constexpr int kPendingMax = 4;        // 待消费队列上限（每向）

    int pending_ = 0;     // 待消费格数（含方向）
    int burstLeft_ = 0;   // 连发余额
    uint64_t lastStepMs_ = 0;

    /// ticks = 本帧量化格数（上游 WheelTicks 已按面板口径钳制）；active = 门控
    /// （悬停 ∧ 非文本输入）；nowMs = 毫秒时钟（SDL_GetTicks）。返回本帧应走档数，
    /// 恒 -1/0/+1（一帧最多一档——限速档间人眼已不可分，多档合并无增益）。
    int Step(int ticks, bool active, uint64_t nowMs) {
        if (!active) {
            pending_ = 0;
            burstLeft_ = 0;
            return 0;
        }
        if (ticks != 0) {
            pending_ = std::clamp(pending_ + ticks, -kPendingMax, kPendingMax);
            burstLeft_ = kBurstSteps; // 新输入恢复连发额度
        }
        if (pending_ == 0) return 0;
        if (burstLeft_ <= 0 && nowMs - lastStepMs_ < (uint64_t)kStepIntervalMs) return 0;
        const int dir = pending_ > 0 ? 1 : -1;
        pending_ -= dir;
        lastStepMs_ = nowMs;
        if (burstLeft_ > 0) --burstLeft_;
        return dir;
    }
};

} // namespace lemon::editor
