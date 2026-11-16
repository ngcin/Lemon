// Lemon 引擎 — OS 用户数据目录解析（M7b 批①；ADR-022 D2，ADR-016 D5 便携口径演进）
// 包形态存档根单源：安装目录不可写（Program Files / .app 包体）与便携式互斥——
// 存档走 OS 用户目录（安装器硬前置）。dev 形态（--project 指定）不经过本文件
//（恒项目内 .lemon/saves，零迁移）；判定归 GameEntry 装配段，此处只做解析。
#pragma once

#include <string>

namespace lemon::platform {

/// 解析结果：ok=false = 目录不可建/不可写（含非法项目名）——调用方红字退出，
/// 不静默回退（D2：安装目录本就不可写，entryScene 红字纪律同源）。
struct UserSaveDir {
    bool ok = false;
    std::string path; // <base>/<name>（尾无斜杠；saves 子目录由调用方拼）
};

/// OS 用户数据目录（win %APPDATA%\<name> / mac ~/Library/Application
/// Support/<name>；v1 无 company 段——name 钉死将来 Auto-Cloud 云档路径）。
/// 优先级：env LEMON_USERDATA_DIR（测试重定向单源——回归/单测防污染真机用户
/// 目录）→ SDL_GetPrefPath（目录不存在自动创建；无需 SDL_Init）。name 净化
///（路径分隔符/Windows 保留字符/控制字符 → '_'；净化后空或全点（'.'/'..'）=
/// 拒收——越层防线）。probe 写入验证可写（失败 ok=false）。
UserSaveDir ResolveUserSaveDir(const std::string& projectName);

} // namespace lemon::platform
