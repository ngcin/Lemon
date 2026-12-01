// Lemon 编辑器 — 命令表与菜单树（ADR-031 D3/D4，M15 批⑮）。
// 菜单与快捷键的单一真源：命令 = 稳定 ID + 文案键 + 图标 + 快捷键 + 分发闸门
// 类别；动作/可用条件等运行时接线在 lemon-editor 侧 EditorCommands.cpp（本头
// ImGui-free，可进 lemon-tests 做结构快照 / 命令表不变量单测）。
// 渲染器只依赖 树 + 命令表——将来系统菜单栏（ADR-031 D9 插槽）只是多一个渲染端。
#pragma once

#include <cstdint>
#include <span>
#include <string>

#include "Tooling/IconKind.h"

namespace lemon::editor::commands {

class EditorApp; // 前置：运行时接线（EditorCommands.cpp）以 EditorApp& 为参

// ---- 快捷键 chord（自有编码，ImGui-free；ToImGuiChord 在 lemon-editor 侧转换）----
// 既有绑定的键全集（ADR-031「不做」：不改任何现有快捷键绑定）。
enum class CmdKey : uint8_t {
    None = 0,
    C, D, O, P, S, V, Y, Z,
    Delete,
};
enum Mods : uint8_t {
    kModNone = 0,
    kModCtrl = 1 << 0, // mac 显示 ⌘（ImGui 后端 ConfigMacOSXBehaviors 交换 Ctrl↔Super）
    kModShift = 1 << 1,
    kModAlt = 1 << 2,
};
struct KeyChord {
    uint8_t mods = kModNone;
    CmdKey key = CmdKey::None;
    bool Empty() const { return key == CmdKey::None; }
    bool operator==(const KeyChord&) const = default;
};

// 全局分发闸门类别（WantTextInput / picker 门是分发器级，不进命令）：
// EntityKeys = 动画工作台持焦点时让位（Ctrl+D/Delete 双触发防线）；UndoKeys = 本地
// 撤销栈面板（AnimController）吃撤销键。语义 = 原 BuildShortcuts 内联仲裁，不变。
enum class KeyGate : uint8_t { None, EntityKeys, UndoKeys };

// 命令元数据。enabled/checked/action 由 EditorCommands.cpp 按 index 等长接线
//（static_assert 结构性保证「有菜单入口的命令都有动作」）。
struct Command {
    const char* id;       // 稳定 ID（单测唯一性断言；层级弹窗/右键经此调同一注册）
    const char* labelKey; // 文案键（zh/en 快照单测展开用）
    IconKind icon;        // Count = 只占图标列不贴图（D-G：本批零新增图标）
    KeyChord chord;       // 空 = 无快捷键（菜单只显示条目）
    KeyGate gate;
    const char* tooltipKey = nullptr; // 禁用态悬停说明（可空；新建脚本 / 新建瓦片集）
};

std::span<const Command> AllCommands();
const Command* FindCommand(const char* id);

// 创建命令消重清单（P2）：「实体」顶层菜单 = 层级「+ 创建」弹窗 = 空区右键，
// 三处渲染/执行同一条目（层级侧经 DrawCommandMenuItem 调同 ID）。
inline constexpr const char* kCreateCommandIds[3] = {
    "entity.create_empty", "entity.create_sprite", "entity.create_ui_doc"};

// D5：快捷键显示串由 chord 生成——macOS "⌘S"/"⌫"（⌘⇧⌥ 序），Windows "Ctrl+S"/"Del"。
// 文案表不再保存快捷键字面量（menu.save_scene_shortcut 随本批退场）。
std::string FormatShortcut(const KeyChord& chord);

// ---- 菜单树（D4：结构是数据，ImGui 仍是唯一渲染器）----
// kinds 全集：命令 / 子菜单 / 分隔线 / 组头标签（窗口菜单核心‖工具分组）/ 开关
//（面板显隐）/ 动态列表（最近场景、最近项目）。单选组（语言）按 D6 迁入首选项
// 模态，不是菜单树节点。
enum class NodeKind : uint8_t { Command, Submenu, Separator, Label, PanelToggle, RecentList };
enum class PanelToggleTarget : uint8_t { RegistryPanel, AudioMixer }; // AudioMixer = 05 §3 冻结旁路形态
enum class RecentListKind : uint8_t { Scenes, Projects };
struct MenuNode {
    NodeKind kind;
    const char* commandId = nullptr;   // Command：命令表 ID
    const char* labelKey = nullptr;    // Submenu/Label/RecentList：文案键；PanelToggle：见 panelName
    const char* panelName = nullptr;   // PanelToggle：注册表名（PanelWindowTitle 显示）
    PanelToggleTarget toggle = PanelToggleTarget::RegistryPanel;
    RecentListKind list = RecentListKind::Scenes;
    const MenuNode* children = nullptr; // Submenu：静态数组（结构常量，零分配）
    int childCount = 0;
};

// 顶层树（7 个 Submenu，D1 顺序固定；结构常量，显示文案每帧经 tr() 取）
std::span<const MenuNode> MenuTree();

} // namespace lemon::editor::commands
