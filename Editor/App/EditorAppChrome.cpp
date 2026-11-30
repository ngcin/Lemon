// Lemon 编辑器 — EditorApp UI 骨架（菜单栏/工具栏/状态栏/布局下拉/快捷键/
// 选择器与模态；M4 §2/§3）。批② 2026-09-29 自 EditorApp.cpp 机械拆分：
// 成员函数跨 TU 定义，类定义 App/EditorApp.h 零改动，代码逐行原样。
#include "App/EditorApp.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>

#include "App/EditorSettings.h"
#include "App/FontStack.h" // 首选项字体探测（M15 批⑭）
#include "App/ImGuiBackend.h"
#include "Assets/AssetDatabase.h"
#include "Assets/ProjectWizard.h"
#include "Localization/Localization.h"
#include "Tooling/Icons.h"
#include "Tooling/Theme.h"
#include "Components/CoreComponents.h"
#include "Core/Log.h"
#include "EditorContext.h"
#include "Platform/Window.h"
#include "Scripting/ScriptHost.h"
#include "imgui.h"
#include "imgui_internal.h" // DockBuilder（docking 分支布局编程 API）+ FindWindowByName
#include "misc/cpp/imgui_stdlib.h" // InputText(std::string*) 重载（Layout 命名等）
#include "Tooling/TestHooks.h"
#include "App/RecentProjects.h"

namespace lemon::editor {

namespace {
// trFmt 实参用的定点数 → 字符串（%.1f/%.0f 语义，替代 std::to_string 的 6 位小数）
std::string Fixed(double v, int decimals) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.*f", decimals, v);
    return buf;
}

// 单行文本尾部省略（UTF-8 安全）：以当前 ImGui 字体绘制，返回实绘宽度。
float TextEllipsized(ImDrawList* dl, ImVec2 pos, ImU32 col, const char* text, float maxW) {
    ImFont* font = ImGui::GetFont();
    const float size = ImGui::GetFontSize();
    std::string s = text;
    if (font->CalcTextSizeA(size, FLT_MAX, 0.0f, s.c_str()).x > maxW) {
        while (!s.empty()) {
            size_t i = s.size() - 1;
            while (i > 0 && ((unsigned char)s[i] & 0xC0) == 0x80) --i;
            s.erase(i);
            if (font->CalcTextSizeA(size, FLT_MAX, 0.0f, (s + "…").c_str()).x <= maxW) break;
        }
        s += "…";
    }
    dl->AddText(font, size, pos, col, s.c_str());
    return font->CalcTextSizeA(size, FLT_MAX, 0.0f, s.c_str()).x;
}
} // namespace

void EditorApp::SetupDefaultLayout() {
    // Unity 式默认布局（§2.1 线框）：左 Hierarchy 20% / 右 Inspector 25% /
    // 中央上 Scene|Game 标签页 / 中央下 Console|Assets 标签页（30% 高）
    ImGuiID dock = ImGui::GetID("LemonDockSpace");
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::DockBuilderRemoveNode(dock);
    ImGui::DockBuilderAddNode(dock, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dock, vp->WorkSize);
    ImGuiID mainId = dock, leftId = 0, rightId = 0, bottomId = 0;
    ImGui::DockBuilderSplitNode(mainId, ImGuiDir_Left, 0.20f, &leftId, &mainId);
    ImGui::DockBuilderSplitNode(mainId, ImGuiDir_Right, 0.25f, &rightId, &mainId);
    ImGui::DockBuilderSplitNode(mainId, ImGuiDir_Down, 0.30f, &bottomId, &mainId);
    ImGui::DockBuilderDockWindow("Hierarchy", leftId);
    ImGui::DockBuilderDockWindow("Inspector", rightId);
    ImGui::DockBuilderDockWindow("Scene", mainId);
    ImGui::DockBuilderDockWindow("Game", mainId);      // 同区域 = 标签页
    // Animation（M6a 批② T3）：按需窗口（OpenByDefault=false），停靠请求照样
    // 预挂——首次打开落位而非随机浮窗（DockBuilder 队列对未建窗口有效）；
    // 实际停靠位 = bottomId（见下方 T3b 注记）
    // Profiler 补进 bottom 区（BUG-3：此前未停靠 → 首启以浮窗随机遮挡
    // Hierarchy）；先于 Console/Assets 停靠 = 不抢当前标签，默认隐藏页
    ImGui::DockBuilderDockWindow("Profiler", bottomId);
    ImGui::DockBuilderDockWindow("Console", bottomId);
    ImGui::DockBuilderDockWindow("Assets", bottomId);  // 同区域 = 标签页
    // T3b：Animation 落底部区（Unity 同款——宽矮窗配横排胶片带；不开在中央区，
    // 否则打开即抢 Scene 标签页 → 视口像素断言/编辑视图被盖）
    ImGui::DockBuilderDockWindow("Animation", bottomId);
    // M9 批④：TilePalette 预挂右栏（Inspector 标签组）——不抢 Scene/Animation
    // 活动标签（AnimController 预挂 bottomId 抢标签的实测教训），浮窗也不遮视口
    ImGui::DockBuilderDockWindow("TilePalette", rightId);
    // M8 批⑨：AnimController 不预挂停靠（Audio Mixer 工具窗同款浮动默认）——
    // 预挂进 bottomId 会与 Animation 抢同一标签组：双击 .controller 把胶片带
    // 压成后台标签（真人编辑流互踩）；smoke-anim 同项目复跑 ini 恢复"活动 =
    // AnimController" → Animation 的 Begin false → 注入链全断（首轮实测）。
    // 表单型工作台对窗形不挑（三表竖排浮动即可），用户停靠一次 ini 记忆。
    ImGui::DockBuilderFinish(dock);
    LEMON_LOG("editor: default layout built");
}

void EditorApp::BuildMenuBar() {
    using loc::tr;
    if (!ImGui::BeginMenuBar()) return;
    if (ImGui::BeginMenu(tr("menu.file"))) {
        if (ui::MenuItemIcon(*this, IconKind::AssetScene, tr("menu.new_scene"), nullptr, false,
                             !playing_))
            MenuNewScene();
        if (ui::MenuItemIcon(*this, IconKind::FolderOpen, tr("menu.open_scene"), "Ctrl+O", false,
                             !playing_))
            MenuOpenScene();
        // M4.8-b：最近场景子菜单（文件名 + 当前标记；tooltip 全路径）
        if (ImGui::BeginMenu(tr("menu.recent_scenes"), !ctx_.RecentScenes().empty() && !playing_)) {
            namespace fsr = std::filesystem;
            const std::vector<std::string>& recents = ctx_.RecentScenes();
            for (size_t i = 0; i < recents.size(); ++i) {
                const std::string& p = recents[i];
                ImGui::PushID((int)i); // 索引 ID：档内重复路径曾致同 label ID 冲突
                std::error_code ec;
                const bool usable = fsr::is_regular_file(p, ec); // 文件被删 → 灰显可辨
                const bool cur = p == ctx_.ScenePath();
                const std::string label =
                    fsr::path(p).filename().string() + (cur ? tr("menu.current_suffix") : "");
                if (ImGui::MenuItem(label.c_str(), nullptr, cur, usable && !cur))
                    MenuOpenRecentScene(p); // 按值收，切断对 recents 元素的引用
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", p.c_str());
                ImGui::PopID();
            }
            ImGui::EndMenu();
        }
        ImGui::Separator();
        const std::string saveLabel = loc::trFmt(
            "menu.save_scene_fmt",
            {ctx_.ScenePath().empty() ? std::string_view("")
                                      : std::string_view(tr("menu.save_scene_shortcut"))});
        if (ui::MenuItemIcon(*this, IconKind::Save, saveLabel.c_str(),
                             ctx_.ScenePath().empty() ? nullptr : "Ctrl+S", false, !playing_))
            MenuSaveScene();
        if (ui::MenuItemIcon(*this, IconKind::Save, tr("menu.save_as"), nullptr, false, !playing_))
            MenuSaveSceneAs();
        ImGui::Separator();
        if (ui::MenuItemIcon(*this, IconKind::Add, tr("menu.new_project"), nullptr, false,
                             !ctx_.Playing()))
            MenuNewProject();
        if (ui::MenuItemIcon(*this, IconKind::FolderOpen, tr("menu.open_project"), nullptr, false,
                             !ctx_.Playing()))
            MenuOpenProject();
        if (ImGui::BeginMenu(tr("menu.recent_projects"), !recentProjects_.empty() && !ctx_.Playing())) {
            namespace fsr = std::filesystem;
            for (const std::string& p : recentProjects_) {
                ImGui::PushID(p.c_str());
                std::error_code ec;
                // 可点性 = 根下有 project.lemon（目录被删/手滑改名 → 灰显可辨）
                const bool usable =
                    fsr::is_regular_file(fsr::path(p) / "project.lemon", ec);
                if (ImGui::MenuItem(fsr::path(p).filename().string().c_str(), p.c_str(), false,
                                    usable && !ctx_.dirty)) {
                    if (OpenProjectInSession(p)) LEMON_LOG("已打开最近项目：%s", p.c_str());
                }
                ImGui::PopID();
            }
            ImGui::Separator();
            if (ui::MenuItemIcon(*this, IconKind::Delete, tr("menu.clear_list"))) {
                recentProjects_.clear();
                SaveRecentProjects(recentProjects_);
            }
            ImGui::EndMenu();
        }
        ImGui::Separator();
        // S2 批②：打包入口（Package 按需面板；Play 中禁——与面板启动按钮同门控）
        if (ui::MenuItemIcon(*this, IconKind::Archive, tr("menu.package"), nullptr, false,
                             !ctx_.Playing())) {
            if (PanelRegistry::Entry* pe = panels_.FindEntry("Package")) pe->open = true;
        }
        ImGui::Separator();
        // M15 批⑭：编辑器首选项（字体族 + 全局缩放；v1 重启生效）
        if (ui::MenuItemIcon(*this, IconKind::AssetFont, tr("menu.preferences"), nullptr, false))
            OpenPreferences();
        ImGui::Separator();
        if (ui::MenuItemIcon(*this, IconKind::Close, tr("menu.exit"))) RequestExit();
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu(tr("menu.edit"))) {
        // M4.6 §4-8：接线真实可用性（快捷键 M4.2 起已通；Play 中禁用同快捷键）
        if (ui::MenuItemIcon(*this, IconKind::Undo, tr("menu.undo"), "Ctrl+Z", false,
                             !ctx_.Playing() && ctx_.Undo().CanUndo()))
            ctx_.Undo().Undo();
        if (ui::MenuItemIcon(*this, IconKind::Redo, tr("menu.redo"), "Ctrl+Y", false,
                             !ctx_.Playing() && ctx_.Undo().CanRedo()))
            ctx_.Undo().Redo();
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu(tr("menu.assets"))) {
        if (ui::MenuItemIcon(*this, IconKind::Import, tr("menu.import_file"))) MenuImportAsset();
        if (ui::MenuItemIcon(*this, IconKind::Rotate, tr("menu.rescan_assets"))) RescanAssets();
        if (ui::MenuItemIcon(*this, IconKind::Delete, tr("menu.sweep_orphan_metas")))
            MenuSweepOrphanMetas();
        ImGui::Separator();
        { // 新建脚本（M4.6 §5-4）：模板 .cs → Game/ + 注册行 → 热重载排队
            std::string csproj, dll;
            const bool can =
                !ctx_.Assets().ProjectRoot().empty() && FindGameProject(csproj, dll);
            if (ui::MenuItemIcon(*this, IconKind::AssetScript, tr("menu.new_script"), nullptr,
                                 false, can))
                newScriptOpen_ = true;
            if (!can && ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", tr("menu.new_script_tooltip"));
        }
        ImGui::Separator();
        if (ui::MenuItemIcon(*this, IconKind::Rotate, tr("menu.rebuild_scripts"), nullptr, false,
                             host_ != nullptr))
            MenuRebuildScripts();
        ImGui::Separator();
        ImGui::TextDisabled("%s", loc::trFmt("menu.project_fmt", {ctx_.Assets().ProjectRoot()}).c_str());
        ImGui::TextDisabled("%s", loc::trFmt("menu.assets_stat_fmt", {
            std::to_string((uint32_t)ctx_.Assets().Entries().size()),
            std::to_string(ctx_.Assets().SpriteAssetCount()),
            std::to_string(ctx_.Assets().HealthIssues())}).c_str());
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu(tr("menu.gameobject"))) {
        // C1：创建三入口（+创建/空区右键/本菜单）都进结构轨——此前本菜单与
        // 空区右键漏推快照，创建后 Ctrl+Z 报"栈空"
        if (ui::MenuItemIcon(*this, IconKind::Entity, tr("menu.create_empty"))) {
            const std::string before = ctx_.SnapshotSceneJson();
            ecs::Entity ne = ctx_.CreateEntity("Empty");
            ctx_.Select(ne, false);
            if (!ctx_.Playing()) ctx_.PushStructuralUndo("创建实体", before);
        }
        if (ui::MenuItemIcon(*this, IconKind::Sprite, tr("menu.create_sprite"))) {
            const std::string before = ctx_.SnapshotSceneJson();
            ecs::Entity ne = ctx_.CreateSpriteEntity("Sprite");
            ctx_.Select(ne, false);
            if (!ctx_.Playing()) ctx_.PushStructuralUndo("创建实体", before);
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu(tr("menu.window"))) {
        // 面板标题 = 本地化显示名 + ###稳定 ID（窗口身份/布局持久化/dock 匹配
        // 都锚定 ### 后段，切语言只换显示不改窗口身份）
        for (auto& e : panels_.Entries()) {
            const std::string title = PanelWindowTitle(e.panel->Name());
            ui::MenuItemIcon(*this, IconKind::Count, title.c_str(), nullptr, &e.open);
        }
        ImGui::Separator();
        // M6c 批③：Audio Mixer 按需工具窗（不进面板注册表——05 §3 冻结旁路形态）
        ui::MenuItemIcon(*this, IconKind::AssetAudio, tr("menu.audio_mixer"), nullptr,
                         &audioMixerOpen_);
        ui::MenuItemIcon(*this, IconKind::Count, tr("menu.imgui_demo"), nullptr,
                         &launchCopy_.demoWindow);
        ImGui::Separator();
        // 语言子菜单（i18n）：即时生效（ImGui 每帧重取文案），选择即持久化
        if (ImGui::BeginMenu(tr("menu.language"))) {
            for (const std::string& lang : loc::AvailableLanguages()) {
                if (ImGui::MenuItem(loc::LanguageDisplayName(lang), nullptr,
                                    lang == loc::CurrentLanguage())) {
                    loc::SetLanguage(lang);
                    EditorSettings s = LoadEditorSettings();
                    s.language = lang;
                    SaveEditorSettings(s);
                }
            }
            ImGui::EndMenu();
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu(tr("menu.help"))) {
        ui::MenuItemIcon(*this, IconKind::Count, tr("menu.about"), nullptr, &aboutOpen_);
        ImGui::EndMenu();
    }
    ImGui::EndMenuBar();
}

void EditorApp::BuildToolbar() {
    using loc::tr;
    // M15 批⑤（原型 D2 / ADR-030 S1）：工具栏 38px 三段——
    //   左 = 撤销 / 重做 / 保存（接线既有命令，保存键带场景脏点）
    //   中 = Play/Stop（78×28 带文字）+ Pause + Step，永远屏幕正中
    //   右 = Layout 下拉（150×26）
    // Play 中：中段右侧「Play 中」胶囊 + 左段与中段之间行内 banner.play_mode
    //（P8：不新增横幅行；旧实现 SameLine 接在右对齐 Layout 之后 = 被裁掉）
    const bool playing = ctx_.Playing();
    const float x0 = ImGui::GetCursorPosX();
    const float avail = ImGui::GetContentRegionAvail().x;
    const float top = ImGui::GetCursorPosY();
    // 设计像素 × 用户全局缩放（M15 批⑭）
    const float kRowH = theme::S(28.0f);
    const float kPlayW = theme::S(78.0f);
    const float kLayoutW = theme::S(150.0f);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 base = ImGui::GetWindowPos();
    auto screen = [&](float x, float y) { return ImVec2(base.x + x, base.y + y); };

    auto toolButton = [&](IconKind icon, const char* id, bool enabled, const char* tip) {
        ImGui::BeginDisabled(!enabled);
        const bool clicked = ui::IconButton(*this, icon, id, false,
                                            ImVec2(theme::S(16.0f), theme::S(16.0f)));
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("%s", tip);
        return clicked && enabled;
    };

    // ---- 左段：撤销 / 重做 / 保存 ----
    const float leftY = top + (kRowH - theme::FontPrimaryPx()) * 0.5f;
    ImGui::SetCursorPos(ImVec2(x0, leftY));
    if (toolButton(IconKind::Undo, "##undo", !playing && ctx_.Undo().CanUndo(), tr("menu.undo")))
        ctx_.Undo().Undo();
    ImGui::SameLine(0.0f, theme::S(2.0f));
    if (toolButton(IconKind::Redo, "##redo", !playing && ctx_.Undo().CanRedo(), tr("menu.redo")))
        ctx_.Undo().Redo();
    ImGui::SameLine(0.0f, theme::S(8.0f));
    if (toolButton(IconKind::Save, "##save", !playing, tr("common.save"))) MenuSaveScene();
    if (ctx_.dirty) {
        const ImVec2 s = ImGui::GetItemRectMax();
        dl->AddCircleFilled(ImVec2(s.x - theme::S(2.0f),
                                   s.y - ImGui::GetItemRectSize().y + theme::S(2.0f)),
                            theme::S(3.0f), ImGui::GetColorU32(theme::kTextWarn));
    }
    const float leftEnd = ImGui::GetItemRectMax().x - base.x;

    // ---- 中段：Play/Stop + Pause + Step（水平居中；过窄时贴左段后）----
    const float smallW = ui::IconButtonSize(ImVec2(theme::S(18.0f), theme::S(18.0f))).x;
    const float groupW = kPlayW + theme::S(8.0f) + smallW + theme::S(8.0f) + smallW;
    const float rightStart = x0 + avail - kLayoutW;
    float groupX = x0 + (avail - groupW) * 0.5f;
    groupX = std::max(groupX, leftEnd + theme::S(16.0f));
    if (groupX + groupW > rightStart - theme::S(8.0f))
        groupX = std::max(leftEnd + theme::S(8.0f), rightStart - theme::S(8.0f) - groupW);
    const float groupY = top;
    dl->AddRectFilled(screen(groupX - theme::S(4.0f), groupY - theme::S(2.0f)),
                      screen(groupX + groupW + theme::S(4.0f), groupY + kRowH + theme::S(2.0f)),
                      ImGui::GetColorU32(theme::kTitleBg), theme::S(4.0f));

    ImGui::SetCursorPos(ImVec2(groupX, groupY));
    ImGui::PushStyleColor(ImGuiCol_Button,
                          playing ? theme::kPlayStop : theme::kAccentDim);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                          playing ? theme::kPlayStop : theme::kAccentDim);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,
                          playing ? theme::kPlayStop : theme::kAccentDim);
    const bool playPressed = ImGui::Button("##play", ImVec2(kPlayW, kRowH));
    ImGui::PopStyleColor(3);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", playing ? tr("tool.stop") : tr("tool.play"));
    const ImVec2 prMin = ImGui::GetItemRectMin();
    ui::DrawIconAt(*this, playing ? IconKind::Stop : IconKind::Play,
                   ImVec2(prMin.x + theme::S(18.0f), prMin.y + kRowH * 0.5f), theme::S(16.0f),
                   ImGui::GetColorU32(theme::kTextBright));
    dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(),
                ImVec2(prMin.x + theme::S(32.0f), prMin.y + (kRowH - theme::FontPrimaryPx()) * 0.5f),
                ImGui::GetColorU32(theme::kTextBright),
                playing ? tr("tool.stop_label") : tr("tool.play_label"));
    if (playPressed) {
        if (playing) {
            if (!StopPlay()) LEMON_WARN("Stop 后快照校验失败（编辑场景已按快照重建）");
        } else if (TryEnterPlay()) {
            tabFocusPending_ = 1;
        }
    }

    ImGui::SetCursorPos(ImVec2(groupX + kPlayW + theme::S(8.0f),
                               groupY + (kRowH - theme::CtrlH()) * 0.5f));
    ImGui::BeginDisabled(!playing);
    if (ui::IconButton(*this, IconKind::Pause, "##pause", paused_,
                       ImVec2(theme::S(18.0f), theme::S(18.0f)))) {
        paused_ = !paused_;
        // 2026-10-01 真人验收反馈：编辑器暂停此前只冻 sim、音频照响（"点暂停还有
        // 声"）。现联动 ADR-015 M4 挂起语义（循环/BGM 挂起、Ui 组免疫）；恢复时按
        // 游戏最后 staged 意图回设（游戏自身暂停屏在场则保持挂起，不越权解挂）。
        if (paused_)
            audio_.SetPaused(true);
        else
            audio_.SetPaused(ctx_.ActiveWorld().Audio().pausedStaged());
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("tool.pause"));
    ImGui::SameLine(0.0f, theme::S(8.0f));
    if (ui::IconButton(*this, IconKind::Step, "##step", false,
                       ImVec2(theme::S(18.0f), theme::S(18.0f))))
        singleStep_ = true;
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("tool.step"));
    ImGui::EndDisabled();

    // ---- 右段：Layout 下拉（右对齐；窄窗让位）----
    if (avail > theme::S(560.0f)) {
        ImGui::SetCursorPos(ImVec2(rightStart, top + (kRowH - theme::S(26.0f)) * 0.5f));
        ImGui::PushStyleVar(
            ImGuiStyleVar_FramePadding,
            ImVec2(theme::Pad(), (theme::S(26.0f) - theme::FontPrimaryPx()) * 0.5f));
        BuildLayoutDropdown();
        ImGui::PopStyleVar();
    }

    // ---- Play 态：胶囊 + 行内横幅（P8）----
    if (playing) {
        ImGui::PushFont(nullptr, theme::FontSecondaryPx());
        const float chipH = theme::S(20.0f);
        const float chipY = groupY + (kRowH - chipH) * 0.5f;
        const char* chipLabel = tr("status.play");
        const float chipW = ImGui::CalcTextSize(chipLabel).x + theme::S(18.0f);
        const float chipX = groupX + groupW + theme::S(18.0f);
        if (chipX + chipW < rightStart - theme::S(8.0f)) {
            dl->AddRectFilled(screen(chipX, chipY), screen(chipX + chipW, chipY + chipH),
                              ImGui::GetColorU32(theme::kPopupBg), theme::S(10.0f));
            dl->AddRect(screen(chipX, chipY), screen(chipX + chipW, chipY + chipH),
                        ImGui::GetColorU32(theme::kAccent), theme::S(10.0f));
            dl->AddCircleFilled(screen(chipX + theme::S(9.0f), chipY + chipH * 0.5f),
                                theme::S(3.0f), ImGui::GetColorU32(theme::kAccent));
            dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(),
                        screen(chipX + theme::S(15.0f),
                               chipY + (chipH - ImGui::GetFontSize()) * 0.5f),
                        ImGui::GetColorU32(theme::kTextBright), chipLabel);
        }
        const float bannerX = leftEnd + theme::S(16.0f);
        const float bannerW = groupX - theme::S(16.0f) - bannerX;
        if (bannerW > theme::S(80.0f)) {
            const float bannerY = groupY + (kRowH - ImGui::GetFontSize()) * 0.5f;
            TextEllipsized(dl, screen(bannerX, bannerY), ImGui::GetColorU32(theme::kAccent),
                           tr("banner.play_mode"), bannerW);
        }
        ImGui::PopFont();
    }
}

// ---- Layout 下拉（M4.7d）：命名布局 = imgui.ini 全量快照另存，一键切换 ----
// 切换延迟一帧到 BuildUI 的布局安全点应用（与 forceDefaultLayout_ 同点，
// DockBuilder/LoadIniSettingsFromMemory 均在帧内 dockspace 构建前调用）。
// #78：布局名是自由文本但只准做文件名主干——含路径分隔符/ ".." 即可越出布局
// 目录写/删任意 .ini（与 DiscardAutosave「外部输入不得成为删除原语」同款防线；
// CJK 等其余字符放行）
static bool ValidLayoutName(const std::string& name) {
    if (name.empty() || name == "." || name == "..") return false;
    return name.find('/') == std::string::npos && name.find('\\') == std::string::npos;
}

void EditorApp::BuildLayoutDropdown() {
    using loc::tr;
    const std::vector<std::string> names = ListSavedLayouts();
    const std::string preview =
        activeLayout_.empty() ? tr("layout.default_preview") : activeLayout_;
    ImGui::SetNextItemWidth(theme::S(150.0f));
    if (ImGui::BeginCombo("##layout", preview.c_str())) {
        testhooks::Stash("layout.comboOpen", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
        if (ImGui::Selectable(tr("layout.default"), activeLayout_.empty())) {
            activeLayout_.clear();
            forceDefaultLayout_ = true; // 下帧 SetupDefaultLayout（帧内 DockBuilder 点）
        }
        testhooks::Stash("layout.item.default", ImGui::GetItemRectMin(),
                         ImGui::GetItemRectMax());
        for (const std::string& n : names)
            if (ImGui::Selectable(n.c_str(), n == activeLayout_)) {
                activeLayout_ = n;
                pendingLayout_ = n; // 下帧 LoadLayoutIni
            }
        ImGui::Separator();
        if (ImGui::Selectable(tr("layout.save_current"))) {
            layoutNameBuf_ = activeLayout_;
            layoutSaveOpen_ = true;
        }
        testhooks::Stash("layout.item.save", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
        if (!activeLayout_.empty()) {
            const std::string updateLabel = loc::trFmt("layout.update_fmt", {activeLayout_});
            if (ImGui::Selectable(updateLabel.c_str())) SaveLayoutIni(activeLayout_);
            const std::string deleteLabel = loc::trFmt("layout.delete_fmt", {activeLayout_});
            if (ImGui::Selectable(deleteLabel.c_str())) {
                if (ValidLayoutName(activeLayout_)) { // #78：删除原语同款防线
                    std::error_code ec;
                    std::filesystem::remove(".lemon/editor/layouts/" + activeLayout_ + ".ini", ec);
                    activeLayout_.clear();
                } else {
                    LEMON_WARN("布局名含路径字符，删除被拒：%s", activeLayout_.c_str());
                }
            }
        }
        ImGui::EndCombo();
    } else {
        testhooks::Stash("layout.combo", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", tr("layout.tooltip"));

    // 保存命名模态（OpenPopup 需在组合框外的稳定 ID 栈位调用；popup ID 也走
    // tr——OpenPopup/BeginPopupModal 同帧同 key，切语言不打架）
    const char* savePopupId = tr("layout.save_title");
    if (layoutSaveOpen_) {
        layoutSaveOpen_ = false;
        ImGui::OpenPopup(savePopupId);
    }
    if (ImGui::BeginPopupModal(savePopupId, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted(tr("layout.name_label"));
        ImGui::SameLine();
        ImGui::SetNextItemWidth(180);
        ImGui::InputText("##name", &layoutNameBuf_);
        testhooks::Stash("layout.nameInput", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
        ImGui::BeginDisabled(layoutNameBuf_.empty());
        if (ImGui::Button(tr("common.save"), ImVec2(100, 0)) ||
            (ImGui::IsKeyPressed(ImGuiKey_Enter, false) && !layoutNameBuf_.empty())) {
            if (SaveLayoutIni(layoutNameBuf_)) {
                activeLayout_ = layoutNameBuf_;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndDisabled();
        testhooks::Stash("layout.saveBtn", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
        ImGui::SameLine();
        if (ImGui::Button(tr("common.cancel"), ImVec2(100, 0)) ||
            ImGui::IsKeyPressed(ImGuiKey_Escape, false))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

bool EditorApp::SaveLayoutIni(const std::string& name) {
    if (!ValidLayoutName(name)) {
        LEMON_WARN("布局名含路径字符被拒：%s", name.c_str());
        return false;
    }
    std::error_code ec;
    std::filesystem::create_directories(".lemon/editor/layouts", ec);
    size_t sz = 0;
    const char* ini = ImGui::SaveIniSettingsToMemory(&sz);
    if (!ini || sz == 0) return false;
    std::ofstream f(".lemon/editor/layouts/" + name + ".ini", std::ios::binary);
    if (!f) return false;
    f.write(ini, (std::streamsize)sz);
    LEMON_LOG("布局已保存：%s（%zu B）", name.c_str(), sz);
    return true;
}

bool EditorApp::LoadLayoutIni(const std::string& name) {
    std::ifstream f(".lemon/editor/layouts/" + name + ".ini", std::ios::binary);
    if (!f) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    const std::string ini = ss.str();
    if (ini.empty()) return false;
    ImGui::LoadIniSettingsFromMemory(ini.c_str(), ini.size());
    return true;
}

std::vector<std::string> EditorApp::ListSavedLayouts() const {
    std::vector<std::string> out;
    std::error_code ec;
    for (const auto& it : std::filesystem::directory_iterator(".lemon/editor/layouts", ec)) {
        if (!it.is_regular_file() || it.path().extension() != ".ini") continue;
        out.push_back(it.path().stem().string());
    }
    std::sort(out.begin(), out.end());
    return out;
}

void EditorApp::BuildStatusBar() {
    using loc::tr;
    // M15 批⑤（原型 D10）：状态栏 26px 三段——
    //   左 = 场景名 + 脏点 · 项目名（无项目红字）
    //   中 = 选中 / 实体 / 精灵（status.mid_fmt）
    //   右 = FPS · 分辨率 · 缩放 · 编译 · Play 胶囊（自右向左排）
    int pw = 0, ph = 0;
    window_->GetPixelSize(pw, ph);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    const ImU32 cText = ImGui::GetColorU32(theme::kText);
    const ImU32 cDim = ImGui::GetColorU32(theme::kTextDim);
    const ImU32 cBright = ImGui::GetColorU32(theme::kTextBright);
    const ImU32 cWarn = ImGui::GetColorU32(theme::kTextWarn);
    const ImU32 cError = ImGui::GetColorU32(theme::kTextError);

    // ---- 左段（主字号场景名 + 次级项目名）----
    const std::string scene = ctx_.SceneName();
    const float primaryY = p.y + (theme::StatusH() - theme::FontPrimaryPx()) * 0.5f;
    dl->AddText(ImGui::GetFont(), theme::FontPrimaryPx(), ImVec2(p.x, primaryY), cText,
                scene.c_str());
    float x = p.x + ImGui::CalcTextSize(scene.c_str()).x;
    if (ctx_.dirty) {
        dl->AddCircleFilled(ImVec2(x + theme::S(6.0f), p.y + theme::StatusH() * 0.5f),
                            theme::S(3.0f), ImGui::GetColorU32(theme::kTextWarn));
        x += theme::S(12.0f);
    }
    x += theme::S(8.0f);

    ImGui::PushFont(nullptr, theme::FontSecondaryPx());
    const float secY = p.y + (theme::StatusH() - theme::FontSecondaryPx()) * 0.5f;
    auto sec = [&](const std::string& s, float sx, ImU32 col) {
        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(sx, secY), col, s.c_str());
    };
    sec("·", x, cDim);
    x += theme::S(12.0f);
    const std::string root = ctx_.Assets().ProjectRoot();
    if (root.empty()) {
        const std::string np = tr("status.no_project");
        sec(np, x, cError);
        x += ImGui::CalcTextSize(np.c_str()).x;
    } else {
        const std::string project = std::filesystem::path(root).filename().string();
        sec(project, x, cDim);
        x += ImGui::CalcTextSize(project.c_str()).x;
    }
    const float leftEnd = x;

    // ---- 右段（自右向左；Play 胶囊在最左）----
    struct Seg {
        std::string text;
        ImU32 color;
        bool chip = false;
    };
    std::vector<Seg> segs;
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%d FPS", (int)ImGui::GetIO().Framerate);
    segs.push_back({buf, cDim});
    std::snprintf(buf, sizeof(buf), "%d×%d", pw, ph);
    segs.push_back({buf, cDim});
    segs.push_back({Fixed(ui_->DisplayScale(), 1) + "×", cDim});
    if (compileQueued_)
        segs.push_back({tr("status.compiling"), cWarn});
    else if (lastBuildMs_ >= 0.0)
        segs.push_back({loc::trFmt("status.last_build_fmt", {Fixed(lastBuildMs_, 0)}), cDim});
    if (playing_) segs.push_back({tr("status.play"), cBright, true});

    float rx = p.x + w;
    for (size_t i = 0; i < segs.size(); ++i) {
        const Seg& s = segs[i];
        const float tw = ImGui::CalcTextSize(s.text.c_str()).x;
        if (s.chip) {
            const float cw = tw + theme::S(16.0f), ch = theme::S(17.0f);
            const float cy = p.y + (theme::StatusH() - ch) * 0.5f;
            rx -= cw;
            dl->AddRectFilled(ImVec2(rx, cy), ImVec2(rx + cw, cy + ch),
                              ImGui::GetColorU32(theme::kAccentDim), theme::S(8.5f));
            dl->AddCircleFilled(ImVec2(rx + theme::S(8.0f), cy + ch * 0.5f), theme::S(3.0f),
                                ImGui::GetColorU32(theme::kAccent));
            dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(),
                        ImVec2(rx + theme::S(13.0f), cy + (ch - ImGui::GetFontSize()) * 0.5f),
                        s.color, s.text.c_str());
        } else {
            rx -= tw;
            sec(s.text, rx, s.color);
        }
        if (i + 1 < segs.size()) {
            rx -= theme::S(12.0f);
            sec("·", rx, cDim);
            rx -= theme::S(8.0f);
        }
    }
    const float rightStart = rx;

    // ---- 中段（居中；与左右段相撞时隐藏，窄窗优先保左右）----
    const std::string mid = loc::trFmt(
        "status.mid_fmt", {std::to_string(ctx_.Selection().size()),
                           std::to_string(ctx_.ActiveScene().AliveCount()),
                           std::to_string(ctx_.Assets().SpriteAssetCount())});
    const float midW = ImGui::CalcTextSize(mid.c_str()).x;
    const float midX = p.x + (w - midW) * 0.5f;
    if (midX > leftEnd + theme::S(12.0f) && midX + midW < rightStart - theme::S(12.0f))
        sec(mid, midX, cDim);
    ImGui::PopFont();
}

void EditorApp::BuildNoProjectCard() {
    using loc::tr;
    // 无项目引导（M4.6 §4-1，最小横幅形态——决议 R1）：中央卡两按钮直达
    // 新建/打开；有项目/向导开着不出现。用户不再需要知道 --project 的存在。
    // 可关闭（M4.7 修复：卡悬停区会截走其下 Scene 视口的点击/拖拽——视口中心
    // 恰是实体聚集区；关掉即恢复全程可编辑，会话内不再弹出）。
    if (!ctx_.Assets().ProjectRoot().empty() || wizOpen_ || picker_.IsOpen() ||
        noProjectCardDismissed_)
        return;
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.45f),
                            ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(theme::S(400.0f), 0), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    // 标题显示随语言，窗口身份锚 ##noproject（切语言卡片位置/开关态不丢）
    const std::string title = std::string(tr("card.no_project")) + "##noproject";
    const bool open = ImGui::Begin(
        title.c_str(), nullptr,
        ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
            ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar);
    if (open) {
        ImGui::Dummy(ImVec2(0, 6));
        ImGui::TextUnformatted(tr("card.title"));
        ImGui::SameLine();
        if (ImGui::SmallButton("×##dismiss")) noProjectCardDismissed_ = true;
        ImGui::TextDisabled("%s", tr("card.hint"));
        ImGui::Dummy(ImVec2(0, 8));
        if (ImGui::Button(tr("menu.new_project"), ImVec2(-1, 0))) MenuNewProject();
        if (ImGui::Button(tr("menu.open_project"), ImVec2(-1, 0))) MenuOpenProject();
        ImGui::Dummy(ImVec2(0, 4));
        if (!recentProjects_.empty()) {
            ImGui::TextDisabled("%s", tr("card.recent"));
            namespace fsr = std::filesystem;
            for (const std::string& p : recentProjects_) {
                ImGui::PushID(p.c_str());
                std::error_code ec;
                if (fsr::is_regular_file(fsr::path(p) / "project.lemon", ec) && !ctx_.dirty) {
                    if (ImGui::SmallButton(fsr::path(p).filename().string().c_str())) {
                        if (OpenProjectInSession(p)) LEMON_LOG("已打开最近项目：%s", p.c_str());
                    }
                }
                ImGui::PopID();
            }
        }
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

void EditorApp::BuildShortcuts() {
    // §2.3 键位：输入框聚焦（WantTextInput）时全部屏蔽（IME 冒烟检查项）
    if (ImGui::GetIO().WantTextInput) return;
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
    if (!picker_.IsOpen()) {
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_S) && !playing_) MenuSaveScene();
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_O) && !playing_) MenuOpenScene();
        if (!panelCapturesKeys && ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_D)) {
            // C8：按"选中子树的根"复制（祖先也在选中集内的跳过，同 CopySelection
            // 过滤——此前只取 Primary 单体，选父子链只得根；DuplicateEntity 已
            // 子树化）。根先收集再复制：迭代 Selection() 中调 Select() 会改选择
            // 集容器（追加触发重分配 = 迭代器失效）。结构轨快照同前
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
        // M4.6 §5-1：复制/粘贴（Edit 态专属——Undo 结构轨在 Play 禁用）；Ctrl+D 保留
        if (!ctx_.Playing() && ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_C))
            CopySelection();
        if (!ctx_.Playing() && ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_V))
            PasteClipboard();
        if (!panelCapturesKeys && ImGui::IsKeyPressed(ImGuiKey_Delete, false)) {
            // 结构轨：删除前快照（此前漏推——Del 键删完 Ctrl+Z 无效，与右键
            // "删除 (Del)" 菜单不对称；smoke-ui 真人链路抓到）
            const std::string before = ctx_.SnapshotSceneJson();
            // 先拷贝再迭代：DestroyEntityTree 内部 PruneSelection 会换掉
            // selection_ 底层缓冲（局部 keep 交换后析构），range-for 缓存的
            // begin/end 即失效——多选删除偶发漏删（与 Ctrl+D 路径同型的漏修）
            const std::vector<ecs::Entity> sel = ctx_.Selection();
            bool any = false;
            for (ecs::Entity e : sel) {
                ctx_.DestroyEntityTree(e);
                any = true;
            }
            ctx_.ClearSelection();
            if (any && !ctx_.Playing()) ctx_.PushStructuralUndo("删除实体", before);
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Q)) tool_ = EditTool::Select;
        if (ImGui::IsKeyPressed(ImGuiKey_W)) tool_ = EditTool::Move;
        if (ImGui::IsKeyPressed(ImGuiKey_E)) tool_ = EditTool::Rotate;
        if (ImGui::IsKeyPressed(ImGuiKey_R)) tool_ = EditTool::Scale;
        if (!ctx_.Playing() && !panelCapturesUndo &&
            ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Z)) {
            if (!ctx_.Undo().Undo()) LEMON_LOG("Undo：栈空");
        }
        if (!ctx_.Playing() && !panelCapturesUndo &&
            ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Y))
            ctx_.Undo().Redo();
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_P)) {
            if (ctx_.Playing()) {
                StopPlay();
            } else if (TryEnterPlay()) {
                tabFocusPending_ = 1;
            }
        }
    }
}

void EditorApp::BuildUI() {
    playing_ = ctx_.Playing(); // 冗余显示态每帧对齐真值（菜单/快捷键/横幅守卫共用；
                               // 失同步曾致 Play 中 Ctrl+S 把 Play 世界存进编辑场景）
    if (tabFocusPending_ != 0) { // Play 进出自动切 Game/Scene 标签页（Unity 心智；F1 手测）
        // 目标窗口未建（冒烟首帧：默认布局在本帧更晚的 DockBuilderGetNode 分支才
        // 建）→ 标志留到下帧再翻，不清零
        const char* want = tabFocusPending_ > 0 ? "Game" : "Scene";
        ImGuiWindow* w = ImGui::FindWindowByName(want);
        if (w && (!w->DockNode || !w->DockNode->TabBar)) w = nullptr; // tab 栏未建同理等
        if (w) {
            ImGui::SetWindowFocus(want);
            // 批③b：FocusWindow 的 dock tab 选择段被上游注释（imgui #2304——
            // "avoid applying focus immediately before the tabbar is visible"），
            // 无头会话里 SetWindowFocus 只改 nav 不翻标签页（真人点击走交互路径
            // 才翻）。此处补上被注释逻辑的等价操作：显式选中目标 tab
            w->DockNode->TabBar->NextSelectedTabId = w->TabId;
            tabFocusPending_ = 0;
        }
    }
    // 性能批②：仅注入会话登记矩形（smoke-ui 全面板；smoke-anim 只为热修③的
    // 新建集模态点击位——登记面 = 面板侧 Stash 调用点，无面板登记则零成本）
    testhooks::SetEnabled(launchCopy_.smokeUi || launchCopy_.smokeAnim ||
                          launchCopy_.smokeAssets || launchCopy_.smokeYsort ||
                          launchCopy_.smokeTile);
    testhooks::ClearAll(); // 注入会话矩形登记每帧重建（防陈旧矩形误导注入）
    BuildShortcuts();

    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    // 菜单 28px（ADR-030 S1）：MenuBarHeight 在 Begin 内按 FramePadding 计算，
    // 文本基线同靠它居中——Push 必须包住 Begin + BuildMenuBar。
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                        ImVec2(theme::Pad(), (theme::MenuH() - theme::FontPrimaryPx()) * 0.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("##LemonEditor", nullptr,
                 ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoTitleBar |
                     ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus |
                     ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_MenuBar |
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar(3);
    BuildMenuBar();
    ImGui::PopStyleVar();

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(theme::Pad(), theme::S(5.0f)));
    if (ImGui::BeginChild("##Toolbar", ImVec2(0.0f, theme::ToolbarH()))) BuildToolbar();
    ImGui::EndChild();
    ImGui::PopStyleVar();

    const float statusBarH = theme::StatusH();
    ImGuiID dock = ImGui::GetID("LemonDockSpace");
    if (forceDefaultLayout_) { // smoke-drag：忽略 ini 漂移，强制默认布局（一次）
        forceDefaultLayout_ = false;
        SetupDefaultLayout();
    }
    if (!pendingLayout_.empty()) { // M4.7d Layout 下拉切换：帧内安全点应用
        if (!LoadLayoutIni(pendingLayout_)) {
            LEMON_WARN("布局加载失败：%s（文件缺失？回到默认）", pendingLayout_.c_str());
            activeLayout_.clear();
        }
        pendingLayout_.clear();
    }
    if (ImGui::DockBuilderGetNode(dock) == nullptr) SetupDefaultLayout();
    // 页签 30px：DockNodeCalcTabBarLayout 在当前 FramePadding 下取
    // FontSize + 2×pad；只包 DockSpace，面板内控件恢复常规内距。
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                        ImVec2(theme::Pad(), (theme::TabsH() - theme::FontPrimaryPx()) * 0.5f));
    ImGui::DockSpace(dock, ImVec2(0.0f, ImGui::GetContentRegionAvail().y - statusBarH),
                     ImGuiDockNodeFlags_None);
    ImGui::PopStyleVar();

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(theme::Pad(), theme::S(2.0f)));
    if (ImGui::BeginChild("##StatusBar", ImVec2(0.0f, statusBarH),
                          ImGuiChildFlags_None,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
        BuildStatusBar();
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::End();

    for (auto& e : panels_.Entries())
        if (e.open) e.panel->OnGui(*this);

    BuildNoProjectCard();
    BuildPickersAndModals();
    DrawAudioMixerWindow(); // M6c 批③：按需工具窗（默认关——零默认布局影响）
    DrawOrphanSweepReportWindow(); // 孤儿 .meta 清扫报告（默认关，随菜单动作开）

    if (launchCopy_.demoWindow) ImGui::ShowDemoWindow(&launchCopy_.demoWindow);
    if (aboutOpen_) {
        const std::string aboutTitle = std::string(loc::tr("about.title")) + "###AboutLemon";
        if (ImGui::Begin(aboutTitle.c_str(), &aboutOpen_, ImGuiWindowFlags_AlwaysAutoResize)) {
            // M15 批⑫：第三行（about.line3）随文案收口删除，键已从语言包移除
            ImGui::Text("%s", loc::trFmt("about.line1_fmt", {IMGUI_VERSION}).c_str());
            ImGui::TextUnformatted(loc::tr("about.line2"));
        }
        ImGui::End();
    }
}

// Audio Mixer 按需工具窗（M6c 批③）：Master/三组音量直写引擎（钳界引擎侧已有），
// voice 计数与静音降级态是观测面（静音模式逻辑记账同有效，批⓪ 口径）。节流/微扰
// = 两轮听感热修（2026-10-01）参数的全局调参台——per-资产覆写缓议（批文件裁定），
// 真实调参需求出现时以微批启。无持久化：设置屏音量档归批④（Settings 档）。
void EditorApp::DrawAudioMixerWindow() {
    using loc::tr;
    if (!audioMixerOpen_) return;
    const std::string title = std::string(tr("audio.title")) + "###AudioMixer";
    if (!ImGui::Begin(title.c_str(), &audioMixerOpen_, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::End();
        return;
    }
    namespace ag = lemon::audio;
    static constexpr const char* kGroupNames[ag::kGroupCount] = {"Bgm", "Sfx", "Ui"};

    // 状态行：设备/降级 + 声部占用（试听与 Play 世界同引擎——单实例单真相）
    if (audio_.silent()) {
        ImGui::PushStyleColor(ImGuiCol_Text, theme::kTextWarn);
        ImGui::TextUnformatted(tr("audio.silent"));
        ImGui::PopStyleColor();
    } else {
        ImGui::TextUnformatted(tr("audio.ok"));
    }
    ImGui::SameLine();
    ImGui::TextDisabled("%s", loc::trFmt("audio.voices_fmt", {
        std::to_string(audio_.ActiveVoiceCount()), std::to_string(ag::kMaxVoices)}).c_str());

    float v = audio_.MasterVolume();
    if (ImGui::SliderFloat(tr("audio.master"), &v, 0.0f, 1.0f, "%.2f")) audio_.SetMasterVolume(v);
    for (int i = 0; i < ag::kGroupCount; ++i) {
        const ag::Group g = static_cast<ag::Group>(i);
        float gv = audio_.GroupVolume(g);
        if (ImGui::SliderFloat(kGroupNames[i], &gv, 0.0f, 1.0f, "%.2f"))
            audio_.SetGroupVolume(g, gv);
    }
    if (ImGui::Button(tr("audio.stop_all"))) audio_.StopAll(); // 试听/残留声部急停（Play 世界同引擎）
    ImGui::SameLine();
    ImGui::TextDisabled("%s", tr("audio.shared_hint"));

    ImGui::Separator();
    ImGui::TextUnformatted(tr("audio.retrigger"));
    float cd = audio_.RetriggerCooldown();
    if (ImGui::SliderFloat(tr("audio.cooldown"), &cd, 0.0f, 0.2f, "%.3fs"))
        audio_.SetRetriggerCooldown(cd);
    float pj = audio_.PitchJitter();
    if (ImGui::SliderFloat(tr("audio.jitter"), &pj, 0.0f, 0.1f, "%.3f")) audio_.SetPitchJitter(pj);
    ImGui::End();
}

// 孤儿 .meta 清扫报告（2026-10-01 拍板，Assets 菜单动作的结果面）：清了什么 /
// 留了什么为什么留。不盲清被引用项——那是"只恢复源文件"场景的复链钩子，
// 引用面判据见 AssetDatabase::SweepOrphanMetas。
void EditorApp::DrawOrphanSweepReportWindow() {
    using loc::tr;
    if (!orphanSweepReportOpen_) return;
    const std::string title = std::string(tr("sweep.title")) + "###OrphanSweep";
    if (!ImGui::Begin(title.c_str(), &orphanSweepReportOpen_,
                      ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::End();
        return;
    }
    ImGui::Text("%s", loc::trFmt("sweep.cleaned_fmt",
        {std::to_string((uint32_t)orphanSweepResult_.cleaned.size())}).c_str());
    for (const std::string& p : orphanSweepResult_.cleaned) ImGui::BulletText("%s", p.c_str());
    ImGui::Separator();
    if (orphanSweepResult_.keptReferenced.empty()) {
        ImGui::TextDisabled("%s", tr("sweep.none_kept"));
    } else {
        ImGui::PushStyleColor(ImGuiCol_Text, theme::kTextWarn);
        ImGui::Text("%s", loc::trFmt("sweep.kept_fmt",
            {std::to_string((uint32_t)orphanSweepResult_.keptReferenced.size())}).c_str());
        ImGui::PopStyleColor();
        for (const std::string& p : orphanSweepResult_.keptReferenced)
            ImGui::BulletText("%s", p.c_str());
    }
    ImGui::Separator();
    if (ImGui::Button(tr("common.close"))) orphanSweepReportOpen_ = false;
    ImGui::End();
}

void EditorApp::BuildPickersAndModals() {
    using loc::tr;
    // 快捷位置（M4.6 §5-7）：当前项目根（打开期间每帧刷新——切项目后随动）；主目录由
    // 文件对话框自带（M11 批⑤：侧栏「快捷位置」首项，文案走字符串表）
    if (picker_.IsOpen()) {
        std::vector<std::pair<std::string, std::string>> qd;
        const std::string& root = ctx_.Assets().ProjectRoot();
        if (!root.empty()) qd.push_back({tr("picker.project_quick"), root});
        picker_.SetQuickDirs(std::move(qd));
    }
    // 文件选择器（打开/另存/导入共用；动作一次性返回）
    if (PickerResult r = picker_.Draw(*this); r.action != PickerAction::None) {
        if (launchCopy_.smokeAssets && SmokeAssetsPickerGate(r)) {
            // --smoke-assets 对话框段的探针轮次：结果已被冒烟收走
        } else if (pickerMode_ == PickerMode::FontFile) {
            // M15 批⑭：字体浏览结果（取消也重开首选项——保留 draft）
            if (r.action != PickerAction::Cancel) {
                prefsDraft_.fontPath = r.path;
                ProbePrefsFont();
            }
            prefsOpen_ = true;
        } else if (r.action == PickerAction::Open || r.action == PickerAction::Save) {
            if (pickerMode_ == PickerMode::Open) {
                if (!ctx_.OpenScene(r.path)) LEMON_WARN("打开失败：%s", r.path.c_str());
            } else if (pickerMode_ == PickerMode::Save) {
                if (ctx_.SaveScene(r.path)) LEMON_LOG("已另存为：%s", r.path.c_str());
            } else if (pickerMode_ == PickerMode::Import) {
                // 复制进资产库 + 登记导入（M4.4）。M11 批③（ADR-024 D2）：落点 = 资源
                // 面板当前目录（或「导入文件到这里…」指定的目录），重名自动编号
                ImportExternalFile(r.path, importDestDir_);
                importDestDir_.clear();
            } else if (pickerMode_ == PickerMode::OpenProject) {
                // M4.6 §4-2：目录选择模式——选项目根目录，校验 project.lemon 在内
                namespace fs = std::filesystem;
                std::error_code ec;
                if (!fs::is_regular_file(fs::path(r.path) / "project.lemon", ec)) {
                    LEMON_WARN("打开项目失败：%s 下没有 project.lemon（应选项目根目录）",
                               r.path.c_str());
                } else {
                    OpenProjectInSession(r.path);
                }
            } else { // WizardDir：向导父目录浏览（M4.6 §4-3；回填后重开向导模态）
                std::snprintf(wizParent_, sizeof(wizParent_), "%s", r.path.c_str());
                wizOpen_ = true;
            }
        }
    }

    // 退出确认（dirty 场景）：保存 / 丢弃 / 取消
    const char* unsavedId = tr("modal.unsaved_title");
    if (quitConfirmOpen_) {
        ImGui::OpenPopup(unsavedId);
        quitConfirmOpen_ = false;
        quitConfirmArmed_ = true;
    }    if (ImGui::BeginPopupModal(unsavedId, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        // SceneOp（打开/新建场景、切项目前的脏确认）与退出分流：前者保存/丢弃后续做
        // 挂起操作（M4.2 欠账——此前按钮硬编码"并退出"，选了就把整个编辑器关了）
        const bool exiting = confirmContext_ == ConfirmContext::Exit;
        ImGui::Text("%s", loc::trFmt("modal.unsaved_body_fmt", {ctx_.SceneName()}).c_str());
        ImGui::Separator();
        auto runPending = [&]() {
            const PendingSceneOp op = pendingSceneOp_;
            pendingSceneOp_ = PendingSceneOp::None;
            confirmContext_ = ConfirmContext::Exit;
            switch (op) { // dirty 已清，各入口直通（选择器/新场景）
                case PendingSceneOp::OpenScene: MenuOpenScene(); break;
                case PendingSceneOp::NewScene: MenuNewScene(); break;
                case PendingSceneOp::OpenProject: MenuOpenProject(); break;
                case PendingSceneOp::RecentScene: // M4.8-b：路径已持有，无需选择器
                    // 批⑫ #74：检查返回值（与 EditorAppChrome 选择器分支同口径）
                    if (!pendingScenePath_.empty() && !ctx_.OpenScene(pendingScenePath_))
                        LEMON_WARN("打开最近场景失败：%s", pendingScenePath_.c_str());
                    pendingScenePath_.clear();
                    break;
                default: break;
            }
        };
        if (ImGui::Button(exiting ? tr("modal.save_exit") : tr("common.save"), ImVec2(140, 0))) {
            if (ctx_.ScenePath().empty()) {
                // 无路径：走另存为；完成后由用户重触发（与退出路径同款简化环）
                ImGui::CloseCurrentPopup();
                quitConfirmArmed_ = false;
                pendingSceneOp_ = PendingSceneOp::None;
                pendingScenePath_.clear();
                confirmContext_ = ConfirmContext::Exit;
                exitRequested_ = false; // 等另存完成由用户再关（简化环）
                MenuSaveSceneAs();
            } else {
                ctx_.SaveScene();
                ImGui::CloseCurrentPopup();
                quitConfirmArmed_ = false;
                if (exiting) forceExit_ = true;
                else runPending();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button(exiting ? tr("modal.discard_exit") : tr("modal.discard"), ImVec2(140, 0))) {
            ctx_.dirty = false; // 丢弃 = 放弃未存改动（盘档不动）
            ImGui::CloseCurrentPopup();
            quitConfirmArmed_ = false;
            if (exiting) forceExit_ = true;
            else runPending();
        }
        ImGui::SameLine();
        if (ImGui::Button(tr("common.cancel"), ImVec2(140, 0))) {
            ImGui::CloseCurrentPopup();
            quitConfirmArmed_ = false;
            pendingSceneOp_ = PendingSceneOp::None;
            pendingScenePath_.clear();
            confirmContext_ = ConfirmContext::Exit;
            exitRequested_ = false;
        }
        ImGui::EndPopup();
    }

    // Play 阻断（2026-09-22）：Game/ 编译失败（宿主未装配）时阻止进 Play——
    // 对齐 Unity/Godot。修错保存 → watcher 自动首装即解除；模态内亦可一键重试。
    const char* playBlockedId = tr("modal.script_not_ready_title");
    if (playBlockedOpen_) {
        ImGui::OpenPopup(playBlockedId);
        playBlockedOpen_ = false;
    }
    if (ImGui::BeginPopupModal(playBlockedId, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted(tr("modal.script_not_ready_body"));
        ImGui::Separator();
        if (ImGui::Button(tr("modal.rebuild_and_play"), ImVec2(210, 0))) {
            ImGui::CloseCurrentPopup();
            if (TryHotReloadScripts("Play 阻断重试")) {
                // review 2026-10-02 #9：统一走 TryEnterPlay——此前直调 ctx_.EnterPlay
                // 漏 MountPlayAudio/WirePlayAudioBackend 双挂点，该路径整段无声
                //（新 World 的 audioSink_ 为 null，C# 音频命令纯记账）
                if (TryEnterPlay())
                    tabFocusPending_ = 1;
            } else if (!host_) {
                playBlockedOpen_ = true; // 仍失败：重开模态（新错误已进 Console）
            }
        }
        ImGui::SameLine();
        if (ImGui::Button(tr("common.cancel"), ImVec2(120, 0))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    // M4.5 新建项目向导（blank/vs-survivor 模板；06 §1 布局 + §7 模板）
    const char* wizId = tr("modal.new_project_title");
    if (wizOpen_) ImGui::OpenPopup(wizId);
    if (ImGui::BeginPopupModal(wizId, &wizOpen_, ImGuiWindowFlags_AlwaysAutoResize)) {
        static int wizTemplate = 0; // 0 blank / 1 vs-survivor / 2 tower-defense（M9 批⑦）
        const char* wizTemplates[] = {tr("wizard.tpl_blank"), tr("wizard.tpl_vs"),
                                      tr("wizard.tpl_td")};
        ImGui::SetNextItemWidth(320);
        ImGui::Combo(tr("wizard.template_label"), &wizTemplate, wizTemplates, 3);
        if (wizTemplate == 0)
            ImGui::TextUnformatted(tr("wizard.tpl_blank_desc"));
        else if (wizTemplate == 1)
            ImGui::TextDisabled("%s", tr("wizard.tpl_vs_desc"));
        else
            ImGui::TextDisabled("%s", tr("wizard.tpl_td_desc"));
        // M10 批③：UiKit 组件库勾选（三分支均可见；blank = 可勾安装——拷 kit 资产 +
        // GameMain 注册 + Main.scene 种子实体；vs/TD = 已随模板内置 → 预勾禁用）
        static bool wizUiKit = false;
        if (wizTemplate == 0) {
            ImGui::Checkbox(tr("wizard.uikit"), &wizUiKit);
            if (wizUiKit) ImGui::TextDisabled("%s", tr("wizard.uikit_note"));
        } else {
            ImGui::BeginDisabled();
            bool tplKitBuiltin = true;
            ImGui::Checkbox(tr("wizard.uikit"), &tplKitBuiltin);
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::TextDisabled("%s", tr("wizard.uikit_note"));
        }
        ImGui::SetNextItemWidth(320);
        ImGui::InputText(tr("wizard.name_label"), wizName_, sizeof(wizName_));
        ImGui::SetNextItemWidth(320);
        ImGui::InputText(tr("wizard.parent_label"), wizParent_, sizeof(wizParent_));
        ImGui::SameLine();
        if (ImGui::Button(tr("common.browse"))) { // M4.6 §4-3：目录选择器（零手敲路径）
            std::error_code ec;
            std::string start =
                wizParent_[0] && std::filesystem::is_directory(wizParent_, ec)
                    ? std::string(wizParent_)
                    : (std::getenv("HOME") ? std::getenv("HOME") : ".");
            pickerMode_ = PickerMode::WizardDir;
            wizOpen_ = false; // 模态不叠加：关向导开选择器，选定即回填重开
            ImGui::CloseCurrentPopup();
            picker_.OpenDir(tr("wizard.pick_parent_title"), start);
        }
        ImGui::Separator();
        ImGui::BeginDisabled(!wizName_[0] || !wizParent_[0]);
        if (ImGui::Button(tr("wizard.create_and_open"), ImVec2(160, 0))) {
            ProjectDesc d;
            d.parentDir = wizParent_;
            d.name = wizName_;
            d.uikit = wizUiKit; // M10 批③：UiKit 勾选随创建（模板分支忽略——已内置）
#ifdef LEMON_SCRIPT_DIR
            d.sdkDir = LEMON_SCRIPT_DIR;
            d.engineVersion = "0.4.0-m4";
            if (wizTemplate == 1) { // M5 批④：模板分支（复制 + 重锚）
                d.templateName = "vs-survivor";
                d.templateDir = std::string(LEMON_TEMPLATE_DIR) + "/vs-survivor";
            } else if (wizTemplate == 2) { // M9 批⑦：TD 模板分支
                d.templateName = "tower-defense";
                d.templateDir = std::string(LEMON_TEMPLATE_DIR) + "/tower-defense";
            }
            if (const std::string root = ProjectWizard::Create(d); !root.empty()) {
                ImGui::CloseCurrentPopup();
                wizOpen_ = false;
                if (OpenProjectPipeline(root)) {
                    // 批⑫ #74：向导路径检查返回值——场景打开失败时不再无条件打印
                    //「已打开」（用户会以为项目就绪）
                    if (ctx_.OpenScene(root + "/Scenes/Main.scene"))
                        LEMON_LOG("新项目已打开：%s（保存场景后即可 Play）", root.c_str());
                    else
                        LEMON_WARN("新项目场景打开失败（重建/移动过 Scenes/Main.scene？）：%s",
                                   root.c_str());
                }
            }
#else
            LEMON_WARN("新建项目需要 LEMON_BUILD_SCRIPTING=ON 构建");
#endif
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(tr("common.cancel"), ImVec2(120, 0))) {
            wizOpen_ = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    // 新建脚本（M4.6 §5-4）：类名 → 模板 .cs 落 Game/ + GameMain 注册行 → 热重载排队
    // → watcher 自动接手（新类型编译后即可挂到实体）
    const char* newScriptId = tr("modal.new_script_title");
    if (newScriptOpen_) ImGui::OpenPopup(newScriptId);
    if (ImGui::BeginPopupModal(newScriptId, &newScriptOpen_, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted(tr("modal.new_script_body"));
        ImGui::SetNextItemWidth(280);
        ImGui::InputText(tr("modal.class_name_label"), newScriptName_, sizeof(newScriptName_));
        ImGui::BeginDisabled(!newScriptName_[0]);
        if (ImGui::Button(tr("modal.create_and_compile"), ImVec2(160, 0))) {
            const std::string gameDir = ScriptProjectDir();
            // review 2026-11-02 F14：短名查重接入（旧通道缺此判 + 注册行前插
            // 平移 typeId，与 Inspector 新流分叉——现两通道同为尾插+查重）
            if (ProjectWizard::AddBehaviourScript(gameDir, newScriptName_,
                                                  ctx_.ScriptTypeNames())) {
                LEMON_LOG("新脚本已建：Assets/Scripts/%s.cs（注册行已插，热重载排队）", newScriptName_);
                ScriptSourceChanged(); // 吸收基线（编译走队列；watcher 不再二次重编）
                QueueScriptRebuild("新建脚本");
                newScriptOpen_ = false;
                ImGui::CloseCurrentPopup();
            } else {
                LEMON_WARN("新建脚本失败：类名非法或 Assets/Scripts/%s.cs 已存在", newScriptName_);
            }
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(tr("common.cancel"), ImVec2(120, 0))) {
            newScriptOpen_ = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    // M15 批⑭：首选项（字体族 + 全局缩放）；浏览请求在模态关闭后开 Picker
    BuildPreferencesModal();
    if (prefsBrowse_) {
        prefsBrowse_ = false;
        pickerMode_ = PickerMode::FontFile;
        picker_.Open(tr("pref.font_pick_title"), FontPickerStartDir().c_str(), PickerKind::Open,
                     "", {".ttf", ".ttc"});
    }

    DrawRecoveryModal();
}

// ---------------------------------------------------------------------------
// 首选项（M15 批⑭ / ADR-030 K2）：字体族 + 全局缩放，用户级 prefs，v1 重启生效。
// 入口 = File 菜单；字体浏览复用编辑器 FilePicker（ADR-024 不用 OS 原生对话框）——
// 模态互斥：关闭本模态 → 选文件 → 返回/取消后重开（向导父目录同款先例）。
void EditorApp::OpenPreferences() {
    const EditorSettings s = LoadEditorSettings();
    prefsDraft_ = PrefsDraft{};
    prefsDraft_.fontPath = s.appearance.fontPath;
    prefsDraft_.uiScale = NormalizeUiScale(s.appearance.uiScale);
    if (!prefsDraft_.fontPath.empty()) ProbePrefsFont();
    prefsModalSeen_ = false;
    prefsOpen_ = true;
}

void EditorApp::ProbePrefsFont() {
    prefsDraft_.fontProbed = !prefsDraft_.fontPath.empty();
    prefsDraft_.fontOk = false;
    prefsDraft_.fontFamily.clear();
    prefsDraft_.fontStyle.clear();
    if (prefsDraft_.fontPath.empty()) return;
    fontstack::Face face;
    if (fontstack::LoadFace(prefsDraft_.fontPath, {}, {}, /*face0Fallback=*/true, face)) {
        prefsDraft_.fontOk = true;
        prefsDraft_.fontFamily = face.family;
        prefsDraft_.fontStyle = face.style;
    }
}

std::string EditorApp::FontPickerStartDir() const {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!prefsDraft_.fontPath.empty()) {
        const fs::path parent = fs::path(prefsDraft_.fontPath).parent_path();
        if (!parent.empty() && fs::is_directory(parent, ec)) return parent.string();
    }
#if defined(__APPLE__)
    if (const char* home = std::getenv("HOME")) {
        const fs::path userFonts = fs::path(home) / "Library" / "Fonts";
        if (fs::is_directory(userFonts, ec)) return userFonts.string();
        return home;
    }
#elif defined(_WIN32)
    if (fs::is_directory("C:\\Windows\\Fonts", ec)) return "C:\\Windows\\Fonts";
#else
    if (fs::is_directory("/usr/share/fonts", ec)) return "/usr/share/fonts";
#endif
    return ".";
}

void EditorApp::BuildPreferencesModal() {
    using loc::tr;
    // 窗口身份钉 ### 后段：切语言只换显示名，OpenPopup/BeginPopupModal 同帧同 key
    const std::string title = std::string(tr("pref.title")) + "###Preferences";
    if (prefsOpen_) {
        prefsOpen_ = false;
        ImGui::OpenPopup(title.c_str());
    }
    if (!ImGui::BeginPopupModal(title.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        return;
    prefsModalSeen_ = true; // --smoke-prefs 断言位

    // ---- 字体族 ----
    ImGui::TextUnformatted(tr("pref.font_label"));
    ImGui::SameLine();
    const std::string fontBase =
        prefsDraft_.fontPath.empty()
            ? std::string()
            : std::filesystem::path(prefsDraft_.fontPath).filename().string();
    if (fontBase.empty()) {
        ImGui::TextDisabled("%s", tr("pref.font_auto"));
    } else {
        ImGui::TextUnformatted(fontBase.c_str());
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", prefsDraft_.fontPath.c_str());
        if (prefsDraft_.fontProbed && !prefsDraft_.fontOk) {
            ImGui::TextColored(theme::kTextError, "%s",
                               loc::trFmt("pref.font_invalid_fmt", {fontBase}).c_str());
        } else if (prefsDraft_.fontOk && !prefsDraft_.fontFamily.empty()) {
            ImGui::SameLine();
            ImGui::TextDisabled("(%s %s)", prefsDraft_.fontFamily.c_str(),
                                prefsDraft_.fontStyle.c_str());
        }
    }
    if (ImGui::Button(tr("pref.font_browse"))) {
        prefsBrowse_ = true; // 模态外开 Picker（本帧关，返回后重开）
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(prefsDraft_.fontPath.empty());
    if (ImGui::Button(tr("pref.font_reset"))) {
        prefsDraft_.fontPath.clear();
        prefsDraft_.fontProbed = false;
        prefsDraft_.fontOk = false;
        prefsDraft_.fontFamily.clear();
        prefsDraft_.fontStyle.clear();
    }
    ImGui::EndDisabled();

    ImGui::Separator();
    // ---- 全局缩放（四档；字体与控件同乘）----
    ImGui::TextUnformatted(tr("pref.scale_label"));
    for (int i = 0; i < kUiScalePresetCount; ++i) {
        const float preset = kUiScalePresets[i];
        char label[16];
        std::snprintf(label, sizeof(label), "%d%%", (int)std::lround(preset * 100.0f));
        if (i > 0) ImGui::SameLine();
        if (ImGui::RadioButton(label, std::fabs(prefsDraft_.uiScale - preset) <= 0.001f))
            prefsDraft_.uiScale = preset;
    }
    ImGui::TextDisabled("%s", tr("pref.scale_hint"));
    ImGui::TextDisabled("%s", tr("pref.restart_hint"));

    ImGui::Separator();
    if (ImGui::Button(tr("common.save"), ImVec2(theme::S(120.0f), 0))) {
        EditorSettings s = LoadEditorSettings();
        s.appearance.fontPath = prefsDraft_.fontPath;
        s.appearance.uiScale = NormalizeUiScale(prefsDraft_.uiScale);
        SaveEditorSettings(s);
        LEMON_LOG("首选项已保存：font=%s scale=%.2f（重启编辑器后生效）",
                  s.appearance.fontPath.empty() ? "auto" : s.appearance.fontPath.c_str(),
                  s.appearance.uiScale);
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button(tr("common.cancel"), ImVec2(theme::S(120.0f), 0)) ||
        ImGui::IsKeyPressed(ImGuiKey_Escape, false))
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

} // namespace lemon::editor
