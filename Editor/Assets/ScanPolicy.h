// Lemon 编辑器 — 资产扫描/监视排除策略（批⑭ #69 单源化）
// 消费方：AssetDatabase（Rescan/MigrateLegacyAnimExtensions/SweepOrphanMetas 扫描）、
// FileWatcher（监控轮询）。监控范围 = 索引范围（06 §2.2）：两者同走项目根 + 本排除
// 表——此前 watcher 只盯 Assets/，根级 Prefabs/ 的外部增删改不置脏，DB 与磁盘静默
// 不同步（只剩手动重扫兜底）。
#pragma once

#include <string>

namespace lemon::editor {

/// 任意层级排除：点开头（.lemon/.git 等）与 obj/bin（dotnet 构建噪声，2026-10-14
/// 布局归一后深藏 Assets/Scripts/ 下，任意层排除仍是主防线）
inline bool SkipDirAny(const std::string& name) {
    return name.empty() || name[0] == '.' || name == "obj" || name == "bin";
}

/// 顶层额外排除：Game（旧布局兜底——MigrateLegacyGameDir 迁移失败/未开过的极旧
/// 项目）/Scenes/Data/Builds 整树（场景/数据/出包目录不是资产源）
inline bool SkipDirTop(const std::string& name) {
    return SkipDirAny(name) || name == "Game" || name == "Scenes" ||
           name == "Data" || name == "Builds";
}

} // namespace lemon::editor
