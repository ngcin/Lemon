// Lemon 编辑器 — 图标目录（M15 批④）：IconKind → 原型 ICONS 键 / SVG 片段 / 机器自检
// 生成表 = Tooling/IconMarkup.gen.h（tools/iconraster/export-icons.mjs 由 ui.mjs 导出）。
#pragma once

#include <string>

#include "Tooling/IconKind.h"

namespace lemon::editor {

/// IconKind → 原型 ICONS 键（ui.mjs）；越界 = nullptr
const char* IconKey(IconKind k);

/// IconKind → SVG 片段（生成表查找）；键缺失 = nullptr
const char* IconMarkup(IconKind k);

/// 机器自检：每枚枚举有键、键在生成表内、全部 markup 在烘焙口径下可渲染且墨迹非空。
/// 失败 = false 且 err 点名首个坏键（单测与启动自检共用口径）。
bool IconCatalogSelfCheck(std::string& err);

} // namespace lemon::editor