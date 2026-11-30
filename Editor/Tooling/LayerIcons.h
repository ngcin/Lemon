// Lemon 编辑器 — 图层行眼睛/锁（M12 批⑤a/b；M15 批④ 起走图集图标，与其余 UI 同源）
// 颜色由调用方给（启用/停用/锁定/解锁）。
#pragma once

#include "App/EditorApp.h"
#include "Tooling/Icons.h"
#include "imgui.h"

namespace lemon::editor::ui {

inline void DrawEyeIcon(EditorApp& app, ImVec2 c, float r, bool on, ImU32 col) {
    DrawIconAt(app, on ? IconKind::Eye : IconKind::EyeOff, c, r * 2.0f, col);
}

inline void DrawLockIcon(EditorApp& app, ImVec2 c, float r, bool locked, ImU32 col) {
    DrawIconAt(app, locked ? IconKind::Lock : IconKind::LockOpen, c, r * 2.0f, col);
}

} // namespace lemon::editor::ui