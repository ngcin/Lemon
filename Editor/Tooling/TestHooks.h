// Lemon 编辑器 — 测试矩形登记（--smoke-ui 真人会话注入回归的定位通道）
// 面板在 OnGui 里把可点控件屏幕矩形登记进来（每帧覆盖）；驱动读最新值注入鼠标。
// 零行为零断言：生产路径只是多一次 map 赋值；键用 "面板.控件" 命名。
// 批② 起登记项带 hovered（登记帧 ImGui::IsItemHovered() 读数）——驱动侧命中
// 断言 = 位置帧生效证明（帧 N 位置注入 → 帧 N BuildUI 登记 → 帧 N+1 驱动可读）。
#pragma once

#include <string>
#include <unordered_map>

#include "imgui.h"

namespace lemon::editor::testhooks {

/// key → 控件矩形（屏幕点 min/max）+ 登记帧悬停态。每帧由 UI 侧登记。
struct HookRect {
    ImVec4 rect;      // min.x, min.y, max.x, max.y
    bool hovered = false;
};
inline std::unordered_map<std::string, HookRect>& Rects() {
    static std::unordered_map<std::string, HookRect> m;
    return m;
}

/// 登记开关（性能批②）：仅 --smoke-ui 会话开。万级 Hierarchy 每行一次
/// string 拼接 + map 落位曾占 ui 段大头——生产/压测路径整段跳过。
/// 写读都在编辑器主线程（BuildUI 帧首设、面板 OnGui 读），无跨线程问题。
inline bool& EnabledRef() {
    static bool on = false;
    return on;
}
inline bool Enabled() { return EnabledRef(); }
inline void SetEnabled(bool on) { EnabledRef() = on; }

inline void Stash(const char* key, ImVec2 mn, ImVec2 mx, bool hovered = false) {
    if (!Enabled()) return; // 关闭时零成本（不建 string、不碰 map）
    Rects()[key] = HookRect{ImVec4{mn.x, mn.y, mx.x, mx.y}, hovered};
}

/// 驱动侧取矩形；false = 本帧未登记（控件没画/没滚动到）
inline bool Find(const char* key, ImVec2& mn, ImVec2& mx) {
    const auto it = Rects().find(key);
    if (it == Rects().end()) return false;
    mn = ImVec2{it->second.rect.x, it->second.rect.y};
    mx = ImVec2{it->second.rect.z, it->second.rect.w};
    return true;
}

/// 驱动侧命中读：上一登记帧该控件是否被悬停（--smoke-ui 批② 命中断言通道）
inline bool Hovered(const char* key) {
    const auto it = Rects().find(key);
    return it != Rects().end() && it->second.hovered;
}

/// 每帧 UI 构建前清空（防隐藏控件的陈旧矩形误导注入）
inline void ClearAll() {
    if (!Enabled() && Rects().empty()) return;
    Rects().clear();
}

} // namespace lemon::editor::testhooks
