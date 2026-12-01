// Lemon 编辑器 — 命令表运行时（ADR-031 D3，M15 批⑮）。
// 「查表 → 查可用 → 执行」：表 = App/CommandTable.cpp 纯数据（28+1 条命令与
// 菜单树）；可用/勾选/动作在本文件以 EditorApp 成员函数三态 switch 单源接线
//（跨 TU 定义，声明在 EditorApp.h——本仓成员函数跨 TU 模式，EditorAppChrome 同款）。
// WantTextInput / picker 门 / CapturesGlobalKeys·CapturesUndoKeys 仲裁保留为
// 分发前闸门，语义与原 BuildShortcuts 内联分支逐条等价（验收 3：注入链不变）。
#include "App/EditorApp.h"

#include <cstring>
#include <utility>

#include "Components/CoreComponents.h"
#include "Components/UiComponents.h" // ecs::UIDocument（UIDocument 创建模态）
#include "Core/Log.h"
#include "ECS/Hierarchy.h" // ecs::Hierarchy（DuplicateSelection 子树根过滤）
#include "Localization/Localization.h"
#include "Tooling/Icons.h"
#include "imgui.h"

namespace lemon::editor {

namespace {

// KeyChord（自有编码）→ ImGuiKeyChord。macOS 上 ImGuiMod_Ctrl 经后端
// ConfigMacOSXBehaviors 在事件层与 ⌘ 互换——分发口径与原 BuildShortcuts 逐位同。
ImGuiKeyChord ToImGuiChord(const commands::KeyChord& c) {
    ImGuiKeyChord chord = 0;
    if (c.mods & commands::kModCtrl) chord |= ImGuiMod_Ctrl;
    if (c.mods & commands::kModShift) chord |= ImGuiMod_Shift;
    if (c.mods & commands::kModAlt) chord |= ImGuiMod_Alt;
    switch (c.key) {
        case commands::CmdKey::C: chord |= ImGuiKey_C; break;
        case commands::CmdKey::D: chord |= ImGuiKey_D; break;
        case commands::CmdKey::O: chord |= ImGuiKey_O; break;
        case commands::CmdKey::P: chord |= ImGuiKey_P; break;
        case commands::CmdKey::S: chord |= ImGuiKey_S; break;
        case commands::CmdKey::V: chord |= ImGuiKey_V; break;
        case commands::CmdKey::Y: chord |= ImGuiKey_Y; break;
        case commands::CmdKey::Z: chord |= ImGuiKey_Z; break;
        case commands::CmdKey::Delete: chord |= ImGuiKey_Delete; break;
        case commands::CmdKey::None: break;
    }
    return chord;
}

bool SameId(const commands::Command& c, const char* id) { return std::strcmp(c.id, id) == 0; }

} // namespace

// ---- 分发（原 BuildShortcuts 命令段替身；Q/W/E/R 工具键无菜单入口，不进表，
// 留守 BuildShortcuts 原位）----
void EditorApp::DispatchCommandShortcuts() {
    // 原 BuildShortcuts 的 picker 全局门（原样：开选择器时实体/场景命令全部让位）
    if (picker_.IsOpen()) return;
    // 键仲裁（动画工作台 v3）：持有焦点的面板声明捕获时，实体级 Delete/Ctrl+D
    // 跳过——这两键在 Animation 面板内是帧操作，双触发会顺手删掉场景选中实体；
    // 批⑩b 追加撤销位：持本地撤销栈的面板（AnimController）吃 Ctrl+Z/Y
    bool panelCapturesKeys = false;
    bool panelCapturesUndo = false;
    for (auto& e : panels_.Entries())
        if (e.open) {
            if (e.panel->CapturesGlobalKeys()) panelCapturesKeys = true;
            if (e.panel->CapturesUndoKeys()) panelCapturesUndo = true;
            if (panelCapturesKeys && panelCapturesUndo) break;
        }
    for (const commands::Command& c : commands::AllCommands()) {
        if (c.chord.Empty()) continue; // 无快捷键的命令只有菜单入口
        if (c.gate == commands::KeyGate::EntityKeys && panelCapturesKeys) continue;
        if (c.gate == commands::KeyGate::UndoKeys && panelCapturesUndo) continue;
        // 无修饰键的 chord 沿用原 IsKeyPressed 口径（忽略修饰键）——smoke 注入链
        // 的 Ctrl+Delete（原 IsKeyPressed 语义）逐位不变（验收 3）；带修饰键走
        // IsKeyChordPressed（mods 须精确匹配，与原 IsKeyChordPressed 分支同）
        const ImGuiKeyChord chord = ToImGuiChord(c.chord);
        const bool pressed = (c.chord.mods == commands::kModNone)
                                 ? ImGui::IsKeyPressed((ImGuiKey)(chord & ~ImGuiMod_Mask_), false)
                                 : ImGui::IsKeyChordPressed(chord);
        if (!pressed) continue;
        if (!CommandEnabled(c)) continue;
        CommandExecute(c);
    }
}

// ---- 可用条件（原守卫逐一还原；ADR-031 风险节「Play 态禁用面」对账表）----
bool EditorApp::CommandEnabled(const commands::Command& c) {
    // 文件：场景 IO 原 !playing_；项目 IO / 构建原 !ctx_.Playing()（同真值）
    if (SameId(c, "file.new_scene") || SameId(c, "file.open_scene") ||
        SameId(c, "file.save_scene") || SameId(c, "file.save_as"))
        return !Playing();
    if (SameId(c, "file.new_project") || SameId(c, "file.open_project"))
        return !ctx_.Playing();
    // 编辑：撤销/重做原 M4.6 §4-8 接线；复制/粘贴 Edit 态专属（Play 禁用，
    // 原 Ctrl+C/V 守卫）；复制实体/删除原快捷键无 Play 守卫（Play 中合法）
    if (SameId(c, "edit.undo"))
        return !ctx_.Playing() && ctx_.Undo().CanUndo();
    if (SameId(c, "edit.redo"))
        return !ctx_.Playing() && ctx_.Undo().CanRedo();
    if (SameId(c, "edit.copy") || SameId(c, "edit.paste"))
        return !ctx_.Playing();
    // Play 组：Pause/Step 仅 Play 中可用（与工具栏 BeginDisabled 同门）
    if (SameId(c, "edit.pause") || SameId(c, "edit.step"))
        return ctx_.Playing();
    // 资源：新建脚本可用性抽公共问句（原内联探测，CanNewScript 2026-10-14 提公共）
    if (SameId(c, "assets.new_script")) return CanNewScript();
    // M14 批①：新建瓦片集 = 工程已开且非 Play（与资产型创建动作同门）
    if (SameId(c, "assets.new_tileset"))
        return !ctx_.Playing() && !ctx_.Assets().ProjectRoot().empty();
    // 项目：重建脚本原 host_ != nullptr；项目设置置灰（D10：另立批，依赖 M13 批①）
    if (SameId(c, "project.rebuild_scripts")) return ScriptHostReady();
    if (SameId(c, "project.settings")) return false;
    return true; // 其余常可用（导入/重扫/清扫/创建三件/关于/首选项/退出/Play）
}

bool EditorApp::CommandChecked(const commands::Command& c) {
    // Play 为切换命令，Play 态显示勾选（Unity Edit 菜单同款，D2 注）；关于窗沿用
    // 原 bool* 勾选形态
    if (SameId(c, "edit.play")) return ctx_.Playing();
    if (SameId(c, "help.about")) return aboutOpen_;
    return false;
}

void EditorApp::CommandExecute(const commands::Command& c) {
    if (SameId(c, "file.new_scene")) return MenuNewScene();
    if (SameId(c, "file.open_scene")) return MenuOpenScene();
    if (SameId(c, "file.save_scene")) return MenuSaveScene();
    if (SameId(c, "file.save_as")) return MenuSaveSceneAs();
    if (SameId(c, "file.new_project")) return MenuNewProject();
    if (SameId(c, "file.open_project")) return MenuOpenProject();
    if (SameId(c, "file.preferences")) return OpenPreferences();
    if (SameId(c, "file.exit")) return RequestExit();
    if (SameId(c, "edit.undo")) {
        if (!ctx_.Undo().Undo()) LEMON_LOG("Undo：栈空");
        return;
    }
    if (SameId(c, "edit.redo")) {
        ctx_.Undo().Redo();
        return;
    }
    if (SameId(c, "edit.copy")) return CopySelection();
    if (SameId(c, "edit.paste")) return PasteClipboard();
    if (SameId(c, "edit.duplicate")) return DuplicateSelection();
    if (SameId(c, "edit.delete")) return DeleteSelection();
    if (SameId(c, "edit.play")) return TogglePlay();
    if (SameId(c, "edit.pause")) return TogglePause();
    if (SameId(c, "edit.step")) return RequestSingleStep();
    if (SameId(c, "assets.import")) return MenuImportAsset();
    if (SameId(c, "assets.rescan")) return RescanAssets();
    if (SameId(c, "assets.sweep_orphans")) return MenuSweepOrphanMetas();
    if (SameId(c, "assets.new_script")) return MenuNewScript();
    if (SameId(c, "assets.new_tileset")) { // 落点 = SetCommandContextDir 预设的上下文目录（取走即清）
        std::string dir = std::move(commandCtxDir_);
        commandCtxDir_.clear();
        return OpenNewTilesetModal(dir);
    }
    if (SameId(c, "entity.create_empty")) return CommandCreateEmpty();
    if (SameId(c, "entity.create_sprite")) return CommandCreateSprite();
    if (SameId(c, "entity.create_ui_doc")) return OpenUiDocPick();
    if (SameId(c, "project.rebuild_scripts")) return MenuRebuildScripts();
    if (SameId(c, "project.build")) return OpenBuildPanel();
    if (SameId(c, "project.settings"))
        return; // 置灰（CommandEnabled 恒 false）——动作随项目设置专批（D10）
    if (SameId(c, "help.about")) return ToggleAboutWindow();
    LEMON_ASSERT(false, "命令 %s 无动作接线（kCommands 与本函数须同步）", c.id);
}

// ---- 菜单行渲染（图标列 / 文案 / 快捷键列 D5 / 灰显 / 勾选）+ 命中执行 ----
void EditorApp::DrawCommandMenuItem(const commands::Command& c) {
    const std::string shortcut = commands::FormatShortcut(c.chord);
    const bool enabled = CommandEnabled(c);
    if (ui::MenuItemIcon(*this, c.icon, loc::tr(c.labelKey),
                         shortcut.empty() ? nullptr : shortcut.c_str(),
                         CommandChecked(c), enabled))
        CommandExecute(c);
    if (!enabled && c.tooltipKey && ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", loc::tr(c.tooltipKey)); // 禁用态悬停说明（新建脚本等）
}

void EditorApp::DrawCommandMenuItemById(const char* id) {
    if (const commands::Command* c = commands::FindCommand(id)) DrawCommandMenuItem(*c);
    else LEMON_ASSERT(false, "未知命令 ID：%s", id);
}

// ---- 动作成员落点（原内联体跨 TU 搬家，逐位保语义）----

// Ctrl+P / 编辑菜单 / 工具栏 Play 同源。Stop 失败的快照重建沿工具栏告警口径
//（原快捷键分支不告警——统一后仅多一条日志，行为不变）
void EditorApp::TogglePlay() {
    if (ctx_.Playing()) {
        if (!StopPlay()) LEMON_WARN("Stop 后快照校验失败（编辑场景已按快照重建）");
    } else if (TryEnterPlay()) {
        tabFocusPending_ = 1;
    }
}

// Pause 工具栏键原体上移（2026-10-01 真人验收反馈：暂停此前只冻 sim、音频照响。
// 现联动 ADR-015 M4 挂起语义——循环/BGM 挂起、Ui 组免疫；恢复时按游戏最后
// staged 意图回设，不越权解挂）
void EditorApp::TogglePause() {
    paused_ = !paused_;
    if (paused_)
        audio_.SetPaused(true);
    else
        audio_.SetPaused(ctx_.ActiveWorld().Audio().pausedStaged());
}

void EditorApp::RequestSingleStep() { singleStep_ = true; }

void EditorApp::OpenBuildPanel() {
    // D2：「构建…」只打开 Package 面板（package-win.sh 的 build/fixture/pkg/NSIS
    // 是一条链，不单独触发）；FocusPanel = 打开（若关着）并聚焦
    FocusPanel("Package");
}

void EditorApp::ToggleAboutWindow() { aboutOpen_ = !aboutOpen_; }

void EditorApp::OpenUiDocPick() { uiDocPickOpen_ = true; }

// 创建两件（C1：三入口都进结构轨——层级弹窗/右键同款快照写法）
void EditorApp::CommandCreateEmpty() {
    const std::string before = ctx_.SnapshotSceneJson();
    ecs::Entity ne = ctx_.CreateEntity("Empty");
    ctx_.Select(ne, false);
    if (!ctx_.Playing()) ctx_.PushStructuralUndo("创建实体", before);
}

void EditorApp::CommandCreateSprite() {
    const std::string before = ctx_.SnapshotSceneJson();
    ecs::Entity ne = ctx_.CreateSpriteEntity("Sprite");
    ctx_.Select(ne, false);
    if (!ctx_.Playing()) ctx_.PushStructuralUndo("创建实体", before);
}

// Ctrl+D 原体搬家（C8：按"选中子树的根"复制——祖先也在选中集内的跳过，同
// CopySelection 过滤；根先收集再复制：迭代 Selection() 中调 Select() 会改选择
// 集容器；结构轨快照同前）
void EditorApp::DuplicateSelection() {
    const std::string before = ctx_.SnapshotSceneJson();
    ecs::Scene& s = ctx_.ActiveScene();
    std::vector<ecs::Entity> roots;
    for (ecs::Entity e : ctx_.Selection()) {
        if (e.IsNull() || !s.Alive(e)) continue;
        bool ancestorSelected = false;
        for (ecs::Entity a = e;;) {
            const ecs::Hierarchy* h = s.TryGet<ecs::Hierarchy>(a);
            if (!h || h->parent.IsNull() || !s.Alive(h->parent)) break;
            a = h->parent;
            if (ctx_.IsSelected(a)) {
                ancestorSelected = true;
                break;
            }
        }
        if (!ancestorSelected) roots.push_back(e);
    }
    bool any = false;
    for (ecs::Entity e : roots) {
        ecs::Entity copy = ctx_.DuplicateEntity(e);
        if (!copy.IsNull()) {
            ctx_.Select(copy, any);
            any = true;
        }
    }
    if (any && !ctx_.Playing()) ctx_.PushStructuralUndo("复制实体", before);
}

// Delete 原体搬家（结构轨：删除前快照；先拷贝再迭代——DestroyEntityTree 内部
// PruneSelection 会换掉 selection_ 底层缓冲，range-for 缓存的 begin/end 即失效）
void EditorApp::DeleteSelection() {
    const std::string before = ctx_.SnapshotSceneJson();
    const std::vector<ecs::Entity> sel = ctx_.Selection();
    bool any = false;
    for (ecs::Entity e : sel) {
        ctx_.DestroyEntityTree(e);
        any = true;
    }
    ctx_.ClearSelection();
    if (any && !ctx_.Playing()) ctx_.PushStructuralUndo("删除实体", before);
}

} // namespace lemon::editor
