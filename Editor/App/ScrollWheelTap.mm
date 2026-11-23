// Lemon 编辑器 — 进程内系统滚轮事件旁听实现（macOS；缘起与量纲对照见
// ScrollWheelTap.h 头注）。只读：handler 记账后原样返回事件（返回 nil 才会吞事件）。
#import <AppKit/AppKit.h>

#include <cstdlib>

#include "App/ScrollWheelTap.h"
#include "Core/Log.h"

namespace lemon::editor {

static ScrollWheelFrame g_frame;
static bool g_everSeen = false; // 会话级：旁听过真实滚轮 → 消费方权威源切换
static id g_monitor = nil;

void ScrollWheelTapInstall() {
    if (g_monitor != nil) return;
    // [zoomprobe] 临时追踪开关（LEMON_ZOOM_TRACE=1；定位后移除）
    static const bool probe = std::getenv("LEMON_ZOOM_TRACE") != nullptr;
    g_monitor = [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskScrollWheel
                                                      handler:^NSEvent *(NSEvent *ev) {
        if (probe) { // [zoomprobe] 临时：逐事件原始量（含非精密设备，供量纲对照）
            ::lemon::LogMsg(::lemon::LogLevel::Info,
                            "[zoomprobe] ev t=%.3f precise=%d px=%.3f legacy=%.3f phase=%ld "
                            "momentum=%ld",
                            ev.timestamp, (int)ev.hasPreciseScrollingDeltas,
                            ev.scrollingDeltaY, ev.deltaY, (long)ev.phase,
                            (long)ev.momentumPhase);
        }
        if (ev.hasPreciseScrollingDeltas) {
            g_frame.pxY += (float)ev.scrollingDeltaY;
            ++g_frame.events;
        } else {
            g_frame.notchY += (float)ev.scrollingDeltaY; // 整格滚轮 = 行数
            ++g_frame.events;
        }
        g_everSeen = true;
        return ev;
    }];
}

void ScrollWheelTapRemove() {
    if (g_monitor == nil) return;
    [NSEvent removeMonitor:g_monitor];
    g_monitor = nil;
}

ScrollWheelFrame ScrollWheelTapTakeFrame() {
    const ScrollWheelFrame f = g_frame;
    g_frame = ScrollWheelFrame{};
    g_frame.ever = g_everSeen;
    return f;
}

} // namespace lemon::editor
