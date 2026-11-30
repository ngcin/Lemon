// Lemon 编辑器 — 面板注册中心（编译期注册表唯一登记点；新增面板在此追加）
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>

#include "imgui.h"

#include "App/EditorApp.h"
#include "Core/Log.h"
#include "EditorContext.h"
#include "Localization/Localization.h"
#include "Panels/BuiltInPanels.h"
#include "Panels/ConsoleFilter.h"
#include "Panels/Panel.h"
#include "Tooling/AssetView.h"
#include "Tooling/TestHooks.h"
#include "Tooling/Theme.h"

namespace lemon::editor {

std::string PanelTitleKey(const char* panelName) {
    std::string key = "panel.";
    for (const char* p = panelName; *p; ++p)
        key.push_back(*p >= 'A' && *p <= 'Z' ? static_cast<char>(*p - 'A' + 'a') : *p);
    return key;
}

std::string PanelWindowTitle(const char* panelName) {
    return std::string(loc::tr(PanelTitleKey(panelName).c_str())) + "###" + panelName;
}

bool BeginPanelWindow(EditorApp& app, const char* panelName, ImGuiWindowFlags flags) {
    bool winOpen = true;
    const std::string title = PanelWindowTitle(panelName);
    const bool visible = ImGui::Begin(title.c_str(), &winOpen, flags);
    if (!winOpen) {
        app.ClosePanel(panelName); // × 关闭 / 本帧内关闭 → 注册表开合落 false
        if (visible) ImGui::End();
        return false;
    }
    if (!visible) { // 被停靠页签遮住 / 折叠：Begin 仍要求配对 End
        ImGui::End();
        return false;
    }
    return true;
}

void EndPanelWindow() { ImGui::End(); }

namespace {

// -------------------------------------------------------------- Console ----
// 实装：引擎日志环 + 分级过滤 / 搜索 / 折叠 / 自动滚动（M4.md §2.2；M4.3 补脚本异常源标记）
// M15 批⑦（ADR-030 D8）：工具条单行 = 级别 chip（带计数）+ 搜索 + 折叠 / 自动滚动 / 清空；
// 行 = 级别图标 + 消息（超宽省略号）+ 折叠 ×N 徽标；Play 进入点分隔行；过滤后空态。
class ConsolePanel final : public IEditorPanel {
public:
    const char* Name() const override { return "Console"; }
    void OnGui(EditorApp& app) override {
        using lemon::editor::loc::tr;
        if (!BeginPanelWindow(app, Name())) return;
        std::vector<EditorLogLine> snap = app.Log().Snapshot();
        // 分级计数（chip 原料；环容量级遍历，每帧成本可忽略）
        uint32_t n[3] = {0, 0, 0};
        for (const auto& l : snap) ++n[(int)l.level];
        const uint32_t nInfo = n[(int)LogLevel::Info];
        const uint32_t nWarn = n[(int)LogLevel::Warn], nErr = n[(int)LogLevel::Error];

        // Play 上升沿 → 分隔行锚（seq 单调递增、Clear() 不复位）
        const bool playing = app.Ctx().Playing();
        if (playing && !wasPlaying_) playDividerAfterSeq_ = snap.empty() ? 0 : snap.back().seq;
        wasPlaying_ = playing;
        // 搜索词变化 → 匹配游标复位
        if (prevSearch_ != search_) {
            prevSearch_ = search_;
            jumpTarget_ = -1;
            lastMatchCount_ = 0;
        }
        if (searchJumpReq_) { // Enter：跳到下一条匹配行
            searchJumpReq_ = false;
            if (lastMatchCount_ > 0) jumpTarget_ = (jumpTarget_ + 1) % lastMatchCount_;
        }

        // ---- 工具条（单行；右组 = 折叠 / 自动滚动 / 清空）----
        const float spacing = ImGui::GetStyle().ItemSpacing.x;
        const float rightW = ui::IconButtonSize().x * 3.0f + spacing * 2.0f;
        av::BeginBar(36.0f, true);
        const float barX0 = ImGui::GetCursorPosX();
        const float barRight = barX0 + ImGui::GetContentRegionAvail().x;
        if (DrawLevelChip(tr("console.level_all"), (uint32_t)snap.size(), filter_ == 0b111u,
                          theme::kTextBright, "console.chip_all"))
            filter_ = 0b111u;
        if (DrawLevelChip(tr("console.level_info"), nInfo,
                          (filter_ & (1u << (int)LogLevel::Info)) != 0, theme::kTextDim,
                          "console.chip_info"))
            filter_ ^= 1u << (int)LogLevel::Info;
        if (DrawLevelChip(tr("console.level_warn"), nWarn,
                          (filter_ & (1u << (int)LogLevel::Warn)) != 0,
                          nWarn ? theme::kTextWarn : theme::kTextDim, "console.chip_warn"))
            filter_ ^= 1u << (int)LogLevel::Warn;
        if (DrawLevelChip(tr("console.level_error"), nErr,
                          (filter_ & (1u << (int)LogLevel::Error)) != 0,
                          nErr ? theme::kTextError : theme::kTextDim, "console.chip_error"))
            filter_ ^= 1u << (int)LogLevel::Error;
        // 搜索框：图标 + 输入框，宽 = 剩余（下限 120）；放不下则隐藏并清空搜索词
        const float searchX = ImGui::GetCursorPosX();
        const float searchAvail = barRight - rightW - spacing - searchX;
        const bool searchVisible = searchAvail >= 16.0f + spacing + 120.0f;
        if (!searchVisible) search_[0] = '\0';
        if (searchVisible) {
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 5.0f); // 16px 图标在 26 行内居中
            ui::DrawIcon(app, IconKind::Search, ImVec2(16.0f, 16.0f), theme::kTextDim);
            ImGui::SameLine();
            av::SecondaryFontScope sfs;
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, 4.0f)); // 输入框高 26
            ImGui::SetNextItemWidth(searchAvail - 16.0f - spacing);
            const bool enter = ImGui::InputTextWithHint(
                "##console_search", tr("console.search_hint"), search_, sizeof(search_),
                ImGuiInputTextFlags_EnterReturnsTrue);
            if (enter) searchJumpReq_ = true;
            if (ImGui::IsItemActive() && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
                search_[0] = '\0'; // Esc：清空并失焦
                ImGui::ClearActiveID();
            }
            testhooks::Stash("console.search", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
            ImGui::PopStyleVar();
        }
        // 右侧三钮：右对齐（放不下则顺排）；折叠钮保留钩子名 console.collapse（smoke-ui K 段点击）
        const float rightX = barRight - rightW;
        ImGui::SameLine();
        if (rightX >= ImGui::GetCursorPosX() + spacing) ImGui::SetCursorPosX(rightX);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(5.0f, 4.0f)); // 图标钮 26×24
        if (av::ToolIconButton(app, IconKind::Merge, "##collapse", collapse_, true,
                               tr("console.collapse"), "console.collapse"))
            collapse_ = !collapse_;
        ImGui::SameLine();
        if (av::ToolIconButton(app, IconKind::ChevronDown, "##autoscroll", autoScroll_, true,
                               tr("console.auto_scroll"), "console.auto_scroll"))
            autoScroll_ = !autoScroll_;
        ImGui::SameLine();
        if (av::ToolIconButton(app, IconKind::Trash, "##clear", false, true, tr("console.clear"),
                               "console.clear"))
            app.Log().Clear();
        ImGui::PopStyleVar();
        av::EndBar();

        ImGui::BeginChild("lines", ImVec2(0, 0), ImGuiChildFlags_None,
                          ImGuiWindowFlags_HorizontalScrollbar);
        const float winTop = ImGui::GetWindowPos().y;                  // 离屏剔除用的可见区上下沿
        const float winBot = winTop + ImGui::GetWindowHeight();
        const float rowW = std::max(1.0f, ImGui::GetContentRegionAvail().x); // 可见内容宽
        ImDrawList* dl = ImGui::GetWindowDrawList();
        auto col = [](const ImVec4& c) { return av::ColorOf(c); };
        auto levelIcon = [](LogLevel lv) {
            return lv == LogLevel::Error   ? IconKind::Err
                   : lv == LogLevel::Warn ? IconKind::Warn
                                          : IconKind::Info;
        };
        auto iconColor = [](LogLevel lv) -> const ImVec4& {
            return lv == LogLevel::Error   ? theme::kTextError
                   : lv == LogLevel::Warn  ? theme::kTextWarn
                                           : theme::kTextDim;
        };
        // Play 分隔行：圆点 + 「▶ 进入 Play」+ 延伸线，高 26
        auto drawDivider = [&]() {
            const ImVec2 p = ImGui::GetCursorScreenPos();
            if (p.y + 26.0f < winTop || p.y > winBot) { // 离屏：只推进布局不绘制
                ImGui::Dummy(ImVec2(0.0f, 26.0f));
                return;
            }
            av::SecondaryFontScope sfs;
            const std::string label = std::string("▶ ") + tr("console.play_divider");
            dl->AddCircleFilled(ImVec2(p.x + 14.0f, p.y + 13.0f), 3.0f, col(theme::kAccent));
            dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(p.x + 24.0f, p.y + 4.0f),
                        col(theme::kAccent), label.c_str());
            const float lx = p.x + 24.0f + ImGui::CalcTextSize(label.c_str()).x + 12.0f;
            dl->AddLine(ImVec2(lx, p.y + 13.0f), ImVec2(p.x + rowW - 8.0f, p.y + 13.0f),
                        col(theme::kBorder));
            ImGui::Dummy(ImVec2(0.0f, 26.0f));
            testhooks::Stash("console.play_divider", p, ImVec2(p.x + rowW, p.y + 26.0f));
        };
        // 日志行：悬停底 + 级别图标 + 消息（省略号）+ 折叠 ×N 徽标，高 24；不新增点击语义
        auto drawRow = [&](const EditorLogLine& l, uint32_t repeat) {
            const ImVec2 p = ImGui::GetCursorScreenPos();
            if (p.y + 24.0f < winTop || p.y > winBot) { // 离屏：只推进布局不绘制
                ImGui::Dummy(ImVec2(0.0f, 24.0f));
                return;
            }
            if (ImGui::IsWindowHovered() &&
                ImGui::IsMouseHoveringRect(p, ImVec2(p.x + rowW, p.y + 24.0f)))
                dl->AddRectFilled(p, ImVec2(p.x + rowW, p.y + 24.0f), col(theme::kBgHover), 3.0f);
            ui::DrawIconAt(app, levelIcon(l.level), ImVec2(p.x + 20.0f, p.y + 12.0f), 16.0f,
                           col(iconColor(l.level)));
            char badge[24] = "";
            float badgeW = 0.0f;
            if (repeat > 1) {
                av::SecondaryFontScope sfs;
                std::snprintf(badge, sizeof(badge), "×%u", repeat);
                badgeW = ImGui::CalcTextSize(badge).x + 14.0f;
            }
            const float avail = std::max(
                0.0f, rowW - 36.0f - 8.0f - (badgeW > 0.0f ? badgeW + 8.0f : 0.0f));
            const float mw = av::DrawTextEllipsified(dl, p.x + 36.0f, p.y + 1.0f, l.text, avail,
                                                     col(LineColor(l.level)));
            if (badgeW > 0.0f) {
                av::SecondaryFontScope sfs;
                const ImVec2 b0(p.x + 36.0f + mw + 8.0f, p.y + 3.0f);
                const ImVec2 b1(b0.x + badgeW, b0.y + 18.0f);
                dl->AddRectFilled(b0, b1, col(theme::kPopupBg), 9.0f);
                dl->AddRect(b0, b1, col(theme::kBorder), 9.0f);
                dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(b0.x + 7.0f, b0.y),
                            col(theme::kTextDim), badge);
            }
            ImGui::Dummy(ImVec2(0.0f, 24.0f));
        };
        // 可见行收尾：Enter 跳转落点 → 滚到该行并暂停本帧自动滚动
        const bool searching = search_[0] != '\0';
        const bool hasDivider = playDividerAfterSeq_ != kNoDividerSeq;
        bool dividerDrawn = false, jumpDone = false;
        size_t visible = 0;
        int matches = 0;
        auto afterRow = [&]() {
            if (searching) {
                if (!jumpDone && matches == jumpTarget_) {
                    ImGui::SetScrollHereY(0.5f);
                    autoScrollHold_ = true;
                    jumpDone = true;
                }
                ++matches;
            }
            ++visible;
        };
        if (!collapse_) {
            for (const auto& l : snap) {
                if (hasDivider && !dividerDrawn && l.seq > playDividerAfterSeq_) {
                    drawDivider();
                    dividerDrawn = true;
                }
                if (!console::LineVisible(l, filter_, search_)) continue;
                drawRow(l, 1);
                afterRow();
            }
        } else {
            // 折叠：流内连续同文同级并组（Unity Collapse 语义）——过滤只作用于组首（整组同级，等效全组）
            for (size_t i = 0; i < snap.size();) {
                if (hasDivider && !dividerDrawn && snap[i].seq > playDividerAfterSeq_) {
                    drawDivider();
                    dividerDrawn = true;
                }
                const size_t j = console::CollapseRunEnd(snap, i);
                if (console::LineVisible(snap[i], filter_, search_)) {
                    drawRow(snap[i], (uint32_t)(j - i + 1));
                    afterRow();
                }
                i = j + 1;
            }
        }
        if (hasDivider && !dividerDrawn) drawDivider();
        lastMatchCount_ = matches;
        if (visible == 0) { // 过滤后空态
            av::EmptyState(tr("console.empty_title"), tr("console.empty_hint"));
            testhooks::Stash("console.empty", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
        }
        if (autoScroll_ && !autoScrollHold_ &&
            ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 4.0f)
            ImGui::SetScrollHereY(1.0f);
        autoScrollHold_ = false;
        // 右键复制（J 段手测建议）：无行选择机制，"按当前过滤复制全部"覆盖贴
        // 报错/贴日志主场景；"最近一条"取最后一条可见行
        if (ImGui::BeginPopupContextWindow("console_ctx")) {
            if (ImGui::MenuItem(tr("console.copy_all"))) {
                std::string all;
                for (const auto& l : snap)
                    if (filter_ & (1u << (int)l.level)) {
                        if (!all.empty()) all += '\n';
                        all += l.text;
                    }
                ImGui::SetClipboardText(all.c_str());
            }
            if (ImGui::MenuItem(tr("console.copy_last"))) {
                for (auto it = snap.rbegin(); it != snap.rend(); ++it)
                    if (filter_ & (1u << (int)it->level)) {
                        ImGui::SetClipboardText(it->text.c_str());
                        break;
                    }
            }
            ImGui::EndPopup();
        }
        if (searching) { // 右下角常驻：匹配计数与按键提示（drawlist，不随滚动）
            av::SecondaryFontScope sfs;
            const std::string hint =
                loc::trFmt("console.search_info_fmt", {std::to_string(lastMatchCount_)});
            const float tw = ImGui::CalcTextSize(hint.c_str()).x, fs = ImGui::GetFontSize();
            const ImVec2 wmin = ImGui::GetWindowPos();
            const float sb = ImGui::GetScrollMaxY() > 0.0f ? ImGui::GetStyle().ScrollbarSize : 0.0f;
            dl->AddText(ImGui::GetFont(), fs,
                        ImVec2(wmin.x + ImGui::GetWindowWidth() - sb - 8.0f - tw,
                               wmin.y + ImGui::GetWindowHeight() - 8.0f - fs),
                        col(theme::kTextDim), hint.c_str());
        }
        ImGui::EndChild();
        EndPanelWindow();
    }

private:
    static constexpr uint64_t kNoDividerSeq = UINT64_MAX; // 无 Play 分隔行锚

    static ImVec4 LineColor(LogLevel lv) {
        return lv == LogLevel::Error ? theme::kTextError
               : lv == LogLevel::Warn ? theme::kTextWarn
                                      : theme::kText;
    }

    /// 级别 chip（M15 批⑦）：高 24 圆角 3；on = accentDim 底 / 亮字，off = bgMid 底 / 次级灰字；
    /// 右端计数按 countColor。画完停在同行（已 SameLine）。返回是否被点击
    bool DrawLevelChip(const char* label, uint32_t count, bool on, const ImVec4& countColor,
                       const char* hook) {
        av::SecondaryFontScope sfs;
        char cnt[16];
        std::snprintf(cnt, sizeof(cnt), "%u", count);
        const float lw = ImGui::CalcTextSize(label).x, cw = ImGui::CalcTextSize(cnt).x;
        const float w = lw + cw + 20.0f;
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 1.0f); // 24 高在 26 行内居中
        ImGui::PushID(label);
        const bool clicked = ImGui::InvisibleButton("##chip", ImVec2(w, 24.0f));
        ImGui::PopID();
        const ImVec2 p = ImGui::GetItemRectMin(), q = ImGui::GetItemRectMax();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(p, q, av::ColorOf(on ? theme::kAccentDim : theme::kBgMid), 3.0f);
        ImFont* font = ImGui::GetFont();
        const float fs = ImGui::GetFontSize();
        dl->AddText(font, fs, ImVec2(p.x + 10.0f, p.y + 3.0f),
                    av::ColorOf(on ? theme::kTextBright : theme::kTextDim), label);
        dl->AddText(font, fs, ImVec2(q.x - 10.0f - cw, p.y + 3.0f), av::ColorOf(countColor), cnt);
        testhooks::Stash(hook, p, q);
        ImGui::SameLine();
        return clicked;
    }

    uint32_t filter_ = 0b111;
    bool autoScroll_ = true;
    bool collapse_ = true;
    // M15 批⑦
    char search_[256] = {};
    std::string prevSearch_;
    bool wasPlaying_ = false;
    uint64_t playDividerAfterSeq_ = kNoDividerSeq;
    bool searchJumpReq_ = false;
    int jumpTarget_ = -1;
    int lastMatchCount_ = 0;
    bool autoScrollHold_ = false;
};

} // namespace

std::vector<std::unique_ptr<IEditorPanel>> CreateAllPanels() {
    std::vector<std::unique_ptr<IEditorPanel>> out;
    out.push_back(std::make_unique<HierarchyPanel>());
    out.push_back(std::make_unique<InspectorPanel>());
    out.push_back(std::make_unique<SceneViewPanel>());
    out.push_back(std::make_unique<GameViewPanel>());
    out.push_back(std::make_unique<AssetBrowserPanel>());
    out.push_back(std::make_unique<ConsolePanel>());
    out.push_back(std::make_unique<ProfilerPanel>());
    // M6a 批② T3：Animation（05 §3 冻结的既列解冻件，唯一一件；OpenByDefault
    // = false——按需窗口，双击 .clip 资产 / Window 菜单进入）
    out.push_back(std::make_unique<AnimationPanel>());
    // M8 批⑨：AnimController（.controller 状态机工作台——Animation 同款按需窗，
    // 双击 .controller / 浏览器右键新建进入；不占默认布局位）
    out.push_back(std::make_unique<AnimControllerPanel>());
    // M9 批④：TilePalette（.tileset 作者面；05 §2 冻结名单解冻第二件——
    // AnimationEditor 先例。按需窗：双击 .tileset / Window 菜单进入）
    out.push_back(std::make_unique<TilePalettePanel>());
    // S2 批②：Package（Windows 打包薄壳——VM 农场编排链；按需窗：File →
    // 打包 / Window 菜单进入。OpenByDefault=false 不占默认布局）
    out.push_back(std::make_unique<PackagePanel>());
    return out;
}

} // namespace lemon::editor
