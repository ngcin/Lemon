// Lemon 编辑器 — 切片格缩略图采样参数（M14 批① 自 AnimationPanel 提炼共享：动画面板
// 帧格 / 瓦片调色板按格显示共用）。成功时 tex 非空 + uv 区间 + aspect = 单元高宽比
//（ch/cw）；失败返回 false（画占位）。
#pragma once

#include <cstdint>

#include "imgui.h"

namespace lemon::editor {
class EditorApp;
struct AssetEntry;
namespace ui {
bool CellImageParams(EditorApp& app, const AssetEntry* sheet, uint32_t cell, void*& tex,
                     ImVec2& uv0, ImVec2& uv1, float& aspect);
} // namespace ui
} // namespace lemon::editor
