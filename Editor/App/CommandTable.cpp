// Lemon 编辑器 — 命令表与菜单树数据（ADR-031 D1–D5，M15 批⑮）。
// 本文件是纯数据：D2 目标结构逐项在此编码，结构快照单测（验收 1）与之比对；
// 运行时接线（enabled/checked/action）在 Editor/App/EditorCommands.cpp。
#include "App/CommandTable.h"

#include <cstring>
#include <iterator>

namespace lemon::editor::commands {

// ---- 命令表（index 与 EditorCommands.cpp 的 kRuntime 等长接线）----
// clang-format off
static constexpr Command kCommands[] = {
    // 文件（D2 行 1；保存/打开等既有绑定原样，D5 起显示串由 chord 生成）
    {"file.new_scene",    "menu.new_scene",    IconKind::AssetScene, {},                        KeyGate::None},
    {"file.open_scene",   "menu.open_scene",   IconKind::FolderOpen, {kModCtrl, CmdKey::O},     KeyGate::None},
    {"file.save_scene",   "menu.save_scene",   IconKind::Save,       {kModCtrl, CmdKey::S},     KeyGate::None},
    {"file.save_as",      "menu.save_as",      IconKind::Save,       {},                        KeyGate::None},
    {"file.new_project",  "menu.new_project",  IconKind::Add,        {},                        KeyGate::None},
    {"file.open_project", "menu.open_project", IconKind::FolderOpen, {},                        KeyGate::None},
    {"file.preferences",  "menu.preferences",  IconKind::AssetFont,  {},                        KeyGate::None},
    {"file.exit",         "menu.exit",         IconKind::Close,      {},                        KeyGate::None},
    // 编辑（D2 行 2：撤销/重做 ‖ 复制/粘贴/复制实体/删除 ‖ Play/Pause/Step——
    // P3/P4 三类此前只挂快捷键或只有工具栏，全部补菜单入口）
    {"edit.undo",      "menu.undo",      IconKind::Undo,      {kModCtrl, CmdKey::Z},      KeyGate::UndoKeys},
    {"edit.redo",      "menu.redo",      IconKind::Redo,      {kModCtrl, CmdKey::Y},      KeyGate::UndoKeys},
    {"edit.copy",      "menu.copy",      IconKind::Count,     {kModCtrl, CmdKey::C},      KeyGate::None},
    {"edit.paste",     "menu.paste",     IconKind::Count,     {kModCtrl, CmdKey::V},      KeyGate::None},
    {"edit.duplicate", "menu.duplicate", IconKind::Duplicate, {kModCtrl, CmdKey::D},      KeyGate::EntityKeys},
    {"edit.delete",    "menu.delete",    IconKind::Delete,    {kModNone, CmdKey::Delete}, KeyGate::EntityKeys},
    {"edit.play",      "menu.play",      IconKind::Play,      {kModCtrl, CmdKey::P},      KeyGate::None},
    {"edit.pause",     "menu.pause",     IconKind::Pause,     {},                         KeyGate::None},
    {"edit.step",      "menu.step",      IconKind::Step,      {},                         KeyGate::None},
    // 资源（D2 行 3：状态灰字退场 D7、重新编译脚本搬项目）
    {"assets.import",        "menu.import_file",        IconKind::Import,      {}, KeyGate::None},
    {"assets.rescan",        "menu.rescan_assets",      IconKind::Rotate,      {}, KeyGate::None},
    {"assets.sweep_orphans", "menu.sweep_orphan_metas", IconKind::Delete,      {}, KeyGate::None},
    {"assets.new_script",    "menu.new_script",         IconKind::AssetScript, {}, KeyGate::None,
     "menu.new_script_tooltip"},
    {"assets.new_tileset",   "menu.new_tileset",        IconKind::AssetSprite, {}, KeyGate::None,
     "menu.new_tileset_tooltip"},
    // 实体（D2 行 4：补「创建 UI Document…」——P2 消重三处同源）
    {"entity.create_empty",  "menu.create_empty",  IconKind::Entity,   {}, KeyGate::None},
    {"entity.create_sprite", "menu.create_sprite", IconKind::Sprite,   {}, KeyGate::None},
    {"entity.create_ui_doc", "menu.create_ui_doc", IconKind::AssetRml, {}, KeyGate::None},
    // 项目（D1 新顶层；构建只开 Package 面板，不拆构建段；项目设置置灰待专批 D10）
    {"project.rebuild_scripts", "menu.rebuild_scripts",  IconKind::Rotate, {}, KeyGate::None},
    {"project.build",           "menu.package",          IconKind::Archive, {}, KeyGate::None},
    {"project.settings",        "menu.project_settings", IconKind::Count,  {}, KeyGate::None},
    // 帮助
    {"help.about", "menu.about", IconKind::Count, {}, KeyGate::None},
};
// clang-format on

static_assert(std::size(kCommands) == 29,
              "接线表（EditorCommands.cpp kRuntime）须同长——加命令两侧同步");

std::span<const Command> AllCommands() { return kCommands; }

const Command* FindCommand(const char* id) {
    for (const Command& c : kCommands)
        if (std::strcmp(c.id, id) == 0) return &c;
    return nullptr; // 未知 ID：调用侧经 LEMON_ASSERT 拦（本 TU 无日志依赖可测）
}

// 创建命令清单落在命令表内（P2 消重的机器面锚点：单测断言三 ID ∈ 表 ∧ ∈ 实体子树）

// ---- D5：快捷键显示串（macOS ⌘⇧⌥ / Windows Ctrl+Shift+Alt；Delete mac ⌫ / win Del）----
namespace {
const char* KeyLetter(CmdKey k) {
    switch (k) {
        case CmdKey::C: return "C";
        case CmdKey::D: return "D";
        case CmdKey::O: return "O";
        case CmdKey::P: return "P";
        case CmdKey::S: return "S";
        case CmdKey::V: return "V";
        case CmdKey::Y: return "Y";
        case CmdKey::Z: return "Z";
        default: return "";
    }
}
} // namespace

std::string FormatShortcut(const KeyChord& chord) {
    if (chord.Empty()) return {};
#if defined(__APPLE__)
    if (chord.key == CmdKey::Delete) return "⌫";
    std::string s;
    if (chord.mods & kModShift) s += "⇧";
    if (chord.mods & kModCtrl) s += "⌘"; // ImGui mac 后端把 Ctrl 交换到 ⌘（事件层）
    if (chord.mods & kModAlt) s += "⌥";
    s += KeyLetter(chord.key);
    return s;
#else
    std::string s;
    if (chord.mods & kModCtrl) s += "Ctrl+";
    if (chord.mods & kModShift) s += "Shift+";
    if (chord.mods & kModAlt) s += "Alt+";
    if (chord.key == CmdKey::Delete) return s + "Del";
    s += KeyLetter(chord.key);
    return s;
#endif
}

// ---- 菜单树（D1 七顶层顺序固定；D2 条目逐项；结构常量零分配）----
namespace {

constexpr MenuNode kFileMenu[] = {
    {NodeKind::Command, "file.new_scene"},
    {NodeKind::Command, "file.open_scene"},
    {NodeKind::RecentList, nullptr, "menu.recent_scenes", nullptr,
     PanelToggleTarget::RegistryPanel, RecentListKind::Scenes},
    {NodeKind::Separator},
    {NodeKind::Command, "file.save_scene"},
    {NodeKind::Command, "file.save_as"},
    {NodeKind::Separator},
    {NodeKind::Command, "file.new_project"},
    {NodeKind::Command, "file.open_project"},
    {NodeKind::RecentList, nullptr, "menu.recent_projects", nullptr,
     PanelToggleTarget::RegistryPanel, RecentListKind::Projects},
    {NodeKind::Separator},
    {NodeKind::Command, "file.preferences"},
    {NodeKind::Separator},
    {NodeKind::Command, "file.exit"},
};
constexpr MenuNode kEditMenu[] = {
    {NodeKind::Command, "edit.undo"},
    {NodeKind::Command, "edit.redo"},
    {NodeKind::Separator},
    {NodeKind::Command, "edit.copy"},
    {NodeKind::Command, "edit.paste"},
    {NodeKind::Command, "edit.duplicate"},
    {NodeKind::Command, "edit.delete"},
    {NodeKind::Separator},
    {NodeKind::Command, "edit.play"},
    {NodeKind::Command, "edit.pause"},
    {NodeKind::Command, "edit.step"},
};
constexpr MenuNode kAssetsMenu[] = {
    {NodeKind::Command, "assets.import"},
    {NodeKind::Command, "assets.rescan"},
    {NodeKind::Command, "assets.sweep_orphans"},
    {NodeKind::Separator},
    {NodeKind::Command, "assets.new_script"},
    {NodeKind::Command, "assets.new_tileset"},
};
constexpr MenuNode kEntityMenu[] = {
    {NodeKind::Command, "entity.create_empty"},
    {NodeKind::Command, "entity.create_sprite"},
    {NodeKind::Command, "entity.create_ui_doc"},
};
constexpr MenuNode kProjectMenu[] = {
    {NodeKind::Command, "project.rebuild_scripts"},
    {NodeKind::Command, "project.build"},
    {NodeKind::Separator},
    {NodeKind::Command, "project.settings"}, // D10：本批置灰，动作另立批
};
// 窗口（开工追补：核心 6 含控制台——ADR-031 D2 表格追补见批文件/收口 DevLog；
// 工具组序 = 动画/动画状态机/瓦片调色板/音频混音器/性能分析/构建，由注册表
// 「组」属性 + AudioMixer 注入位驱动，渲染器不手写顺序）
constexpr MenuNode kWindowMenu[] = {
    {NodeKind::Label, nullptr, "menu.window_core"},
    {NodeKind::PanelToggle, nullptr, nullptr, "Hierarchy"},
    {NodeKind::PanelToggle, nullptr, nullptr, "Scene"},
    {NodeKind::PanelToggle, nullptr, nullptr, "Game"},
    {NodeKind::PanelToggle, nullptr, nullptr, "Inspector"},
    {NodeKind::PanelToggle, nullptr, nullptr, "Assets"},
    {NodeKind::PanelToggle, nullptr, nullptr, "Console"},
    {NodeKind::Separator},
    {NodeKind::Label, nullptr, "menu.window_tools"},
    {NodeKind::PanelToggle, nullptr, nullptr, "Animation"},
    {NodeKind::PanelToggle, nullptr, nullptr, "AnimController"},
    {NodeKind::PanelToggle, nullptr, nullptr, "TilePalette"},
    {NodeKind::PanelToggle, nullptr, "menu.audio_mixer", nullptr,
     PanelToggleTarget::AudioMixer},
    {NodeKind::PanelToggle, nullptr, nullptr, "Profiler"},
    {NodeKind::PanelToggle, nullptr, nullptr, "Package"},
};
constexpr MenuNode kHelpMenu[] = {
    {NodeKind::Command, "help.about"},
};

#define LEMON_SUBMENU(key, arr) \
    {NodeKind::Submenu, nullptr, key, nullptr, PanelToggleTarget::RegistryPanel, \
     RecentListKind::Scenes, arr, (int)std::size(arr)}
constexpr MenuNode kTopMenus[] = {
    LEMON_SUBMENU("menu.file", kFileMenu),
    LEMON_SUBMENU("menu.edit", kEditMenu),
    LEMON_SUBMENU("menu.assets", kAssetsMenu),
    LEMON_SUBMENU("menu.gameobject", kEntityMenu), // 显示名「实体」（ADR-030 裁决④）
    LEMON_SUBMENU("menu.project", kProjectMenu),
    LEMON_SUBMENU("menu.window", kWindowMenu),
    LEMON_SUBMENU("menu.help", kHelpMenu),
};
#undef LEMON_SUBMENU

} // namespace

std::span<const MenuNode> MenuTree() { return kTopMenus; }

} // namespace lemon::editor::commands
