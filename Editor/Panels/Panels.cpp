// Lemon 编辑器 — 面板注册中心（编译期注册表唯一登记点；新增面板在此追加）
#include <cstdio>
#include <memory>
#include <string>

#include "imgui.h"

#include "App/EditorApp.h"
#include "Core/Log.h"
#include "EditorContext.h"
#include "Localization/Localization.h"
#include "Panels/BuiltInPanels.h"
#include "Panels/Panel.h"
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
// 实装：引擎日志环 + 分级过滤/清空/自动滚动（M4.md §2.2；M4.3 补脚本异常源标记）
// M4.7a：徽标计数常显（Info/Warn/Error 行数随过滤勾标注出，非零警示级着色）
class ConsolePanel final : public IEditorPanel {
public:
    const char* Name() const override { return "Console"; }
    void OnGui(EditorApp& app) override {
        using lemon::editor::loc::tr;
        if (!BeginPanelWindow(app, Name())) return;
        std::vector<EditorLogLine> snap = app.Log().Snapshot();
        // 分级计数（徽标原料；环容量级遍历，每帧成本可忽略）
        uint32_t n[3] = {0, 0, 0};
        for (const auto& l : snap) ++n[(int)l.level];
        const uint32_t nWarn = n[(int)LogLevel::Warn], nErr = n[(int)LogLevel::Error];

        if (ImGui::Button(tr("console.clear"))) app.Log().Clear();
        ImGui::SameLine();
        CountedFilter(tr("console.level_info"), (int)LogLevel::Info, n[(int)LogLevel::Info],
                      theme::kTextDim);
        ImGui::SameLine();
        CountedFilter(tr("console.level_warn"), (int)LogLevel::Warn, nWarn,
                      nWarn ? theme::kTextWarn : theme::kTextDim);
        ImGui::SameLine();
        CountedFilter(tr("console.level_error"), (int)LogLevel::Error, nErr,
                      nErr ? theme::kTextError : theme::kTextDim);
        ImGui::SameLine();
        ImGui::Checkbox(tr("console.auto_scroll"), &autoScroll_);
        ImGui::SameLine();
        ImGui::Checkbox(tr("console.collapse"), &collapse_); // M4.7d：连续重复行折叠 ×N
        testhooks::Stash("console.collapse", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
        ImGui::Separator();

        ImGui::BeginChild("lines", ImVec2(0, 0), ImGuiChildFlags_None,
                          ImGuiWindowFlags_HorizontalScrollbar);
        if (!collapse_) {
            for (const auto& l : snap) {
                if (!(filter_ & (1u << (int)l.level))) continue;
                const ImVec4 c = LineColor(l.level);
                ImGui::PushStyleColor(ImGuiCol_Text, c);
                ImGui::TextUnformatted(l.text.c_str());
                ImGui::PopStyleColor();
            }
        } else {
            // 折叠：流内连续同文同级并组（Unity Collapse 语义）——刷怪/重复告警
            // 类噪音一行 + ×N 徽标；过滤只作用于组首（整组同级，等效全组）
            for (size_t i = 0; i < snap.size(); ++i) {
                size_t j = i;
                while (j + 1 < snap.size() && snap[j + 1].level == snap[i].level &&
                       snap[j + 1].text == snap[i].text)
                    ++j;
                const uint32_t n = (uint32_t)(j - i + 1);
                if (filter_ & (1u << (int)snap[i].level)) {
                    ImGui::PushStyleColor(ImGuiCol_Text, LineColor(snap[i].level));
                    ImGui::TextUnformatted(snap[i].text.c_str());
                    ImGui::PopStyleColor();
                    if (n > 1) {
                        ImGui::SameLine();
                        ImGui::TextDisabled("×%u", n);
                    }
                }
                i = j;
            }
        }
        if (autoScroll_ && ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 4.0f)
            ImGui::SetScrollHereY(1.0f);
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
        ImGui::EndChild();
        EndPanelWindow();
    }

private:
    static ImVec4 LineColor(LogLevel lv) {
        return lv == LogLevel::Error ? theme::kTextError
               : lv == LogLevel::Warn ? theme::kTextWarn
                                      : theme::kText;
    }

    /// 勾选 + 徽标计数（"Warn 12"；非零警示级着色，零/Info 走次级灰）
    void CountedFilter(const char* label, int levelIdx, uint32_t count,
                       const ImVec4& countColor) {
        char buf[40];
        std::snprintf(buf, sizeof(buf), "%s %u", label, count);
        ImGui::PushStyleColor(ImGuiCol_Text, countColor);
        ImGui::CheckboxFlags(buf, &filter_, 1u << levelIdx);
        ImGui::PopStyleColor();
    }

    uint32_t filter_ = 0b111;
    bool autoScroll_ = true;
    bool collapse_ = true;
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
