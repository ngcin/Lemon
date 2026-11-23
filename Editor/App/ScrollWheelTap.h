// Lemon 编辑器 — 进程内系统滚轮事件旁听（macOS NSEvent；2026-11-23）
// 缘起：SceneView 滚轮缩放三轮参数返工无效（时间域限速 / 降步距 / 靶速率钳都只改
// "到达快慢"，改不了"一次轻滚的总量顶到量程端"）——转而量真实输入，一手事实：
//   * SDL3 3.2.14 mac（SDL_cocoamouse.m Cocoa_HandleMouseWheel）：wheel.y = AppKit
//     legacy [NSEvent deltaY]；精密设备（Logitech MagSpeed/触控板/妙控鼠标）原样透传
//     分数值，真实滚动量 scrollingDeltaY（像素）不出 SDL；
//   * Defold editor（camera.clj :scroll）：delta = 0.0015 × JavaFX getDeltaY()；
//   * JavaFX mac Glass（GlassViewDelegate.m）：精密设备 getDeltaY() =
//     scrollingDeltaY × 0.1。
// 即 Defold 的输入是"像素 × 0.1"，Lemon 经 SDL 拿到的是另一个量纲的值——按"每单位
// ×1.064"标定从单位上即错。本旁听用 +[NSEvent addLocalMonitorForEventsMatchingMask:]
// 逐事件取 scrollingDeltaY，按帧取走（发布点 = ImGuiBackend::BeginFrame，与
// WheelTicks 同拍）。本地监视器 = 进程内、零系统权限；handler 记账后原样返回事件，
// 不夺 SDL 事件流。非 Apple 平台：接口退化为"无数据"（整格滚轮语义，走 SDL 格）。
//
// 权威源纪律（2026-11-23 实机修订）：本会话旁听到过滚轮（ever）后，旁听即唯一
// 权威源——右键拖拽等 AppKit tracking 场景的事件路径会绕过本地监视器（实机抓到：
// 拖拽中 SDL 侧连发 -7/帧 legacy 值、经整格回退放大成 zoom 滑到端点），这些绕过
// 事件不可消费；消费方对"ever ∧ 本帧静默"一律吞掉。
#pragma once

namespace lemon::editor {

/// 一帧内的系统滚轮事件聚合（NSEvent 本地监视器逐事件入账）
struct ScrollWheelFrame {
    float pxY = 0.0f;   // ΣscrollingDeltaY（精密设备像素；符号与 SDL wheel.y 同向）
    float notchY = 0.0f; // ΣscrollingDeltaY（非精密整格滚轮 = 行数）
    int events = 0;      // 本帧事件数（0 = 本帧无滚动；含零增量相位边界事件）
    bool ever = false;   // 本会话旁听到过任何滚轮事件（进程级权威源判定）
};

/// 主线程一次性安装（ImGuiBackend::Init 内调用；重复调用幂等）
void ScrollWheelTapInstall();
/// 注销（ImGuiBackend::Shutdown 内调用）
void ScrollWheelTapRemove();
/// 取走本帧聚合并清零
ScrollWheelFrame ScrollWheelTapTakeFrame();

} // namespace lemon::editor

#ifndef __APPLE__
// 非 Apple：无旁听数据，SceneView 走 SDL 整格路径
namespace lemon::editor {
inline void ScrollWheelTapInstall() {}
inline void ScrollWheelTapRemove() {}
inline ScrollWheelFrame ScrollWheelTapTakeFrame() { return {}; }
} // namespace lemon::editor
#endif
