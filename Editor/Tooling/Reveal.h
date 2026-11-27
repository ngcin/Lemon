// Lemon 编辑器 — 在系统文件管理器中显示（M11 批③，ADR-024 D2 右键菜单项）
// mac：`open -R <路径>`（Finder 选中该项）；Windows：`explorer /select,<路径>`；
// 其余（Linux）：`xdg-open <所在目录>`（无"选中"语义，只打开目录）。
// 走 SDL 3 进程 API（SDL_CreateProcess：argv 直传，不经 shell——路径里的引号 / 元
// 字符无从注入；Windows 侧 CreateProcessW、POSIX 侧 posix_spawn，零新依赖）。
// 子进程即起即弃：后台线程等待并回收句柄，不阻塞 UI、不留僵尸。
#pragma once

#include <string>

namespace lemon::editor {

/// absPath 须已存在（不存在直接返回 false，不起进程）
bool RevealInFileManager(const std::string& absPath);

} // namespace lemon::editor
