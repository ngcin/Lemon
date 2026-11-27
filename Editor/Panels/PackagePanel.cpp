// Lemon 编辑器 — Package 面板（S2 批②：Windows 打包薄壳；类声明见 BuiltInPanels.h）
// 打包逻辑零下沉：参数收集 → PackageRunner（tools/package-win.sh 文件轮询消费）
// → 流式日志 + RESULT 单一结论行 + 前置 chips。开面板即发一次 dry-run（前置探测
// + 计划行，秒级）——chips 与门禁同源，无独立探测路径。
#include <cstdio>
#include <cstring>

#include "App/EditorApp.h"
#include "Assets/PackageRunner.h"
#include "Localization/Localization.h"
#include "Panels/BuiltInPanels.h"
#include "Tooling/TestHooks.h"
#include "Tooling/Theme.h"
#include "imgui.h"

#ifndef LEMON_PACKAGE_SCRIPT
#define LEMON_PACKAGE_SCRIPT "tools/package-win.sh" // CMake 注入（缺省兜底 = cwd 相对）
#endif

namespace lemon::editor {
namespace {

using lemon::editor::loc::tr;

/// probe 行 → chips（"probe: prlctl=OK vm(...)=OK packager=OK makensis=MISSING"）
/// 解析即事实展示：OK = 绿，MISSING = 红；vm 值含括号须全 token 读取
void ParseProbe(const std::vector<PackageRunner::Line>& lines,
                std::string& probeOut) {
    probeOut.clear();
    for (const auto& l : lines)
        if (l.text.rfind("probe: ", 0) == 0) probeOut = l.text.substr(7);
}

} // namespace

void PackagePanel::OnGui(EditorApp& app) {
    PackageRunner& pkg = app.Pkg();
    const bool running = pkg.GetState() == PackageRunner::State::Running;
    const std::string root = app.Ctx().Assets().ProjectRoot();
    bool winOpen = true;
    const std::string title = std::string(tr("panel.package")) + "###" + Name();
    if (!ImGui::Begin(title.c_str(), &winOpen, ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        if (!winOpen) app.ClosePanel(Name());
        return;
    }
    if (!winOpen) {
        app.ClosePanel(Name());
        ImGui::End();
        return;
    }

    // 首帧填默认输出目录（切项目后重开面板再评估——outDirFilled_ 失配 root 变更）
    if (!outDirFilled_ && !root.empty()) {
        std::snprintf(outDir_, sizeof(outDir_), "%s/.lemon/pkg", root.c_str());
        outDirFilled_ = true;
    }

    // 运行态（poll + 状态行）——Running 中参数面禁改（单飞语义）
    pkg.Poll();
    if (running) {
        ImGui::TextColored(theme::kTextWarn, "%s", tr("package.running"));
        ImGui::SameLine();
        if (ImGui::Button(tr("package.cancel"))) pkg.Cancel();
    } else {
        switch (pkg.GetState()) {
            case PackageRunner::State::Done:
                if (pkg.ExitCode() == 0)
                    ImGui::TextColored(theme::kTextOk, "%s", tr("package.done_ok"));
                else
                    ImGui::TextColored(theme::kTextError, "%s %d",
                                       tr("package.done_fail"), pkg.ExitCode());
                break;
            case PackageRunner::State::Cancelled:
                ImGui::TextColored(theme::kTextWarn, "%s", tr("package.cancelled"));
                break;
            default:
                ImGui::TextColored(theme::kTextDim, "%s", tr("package.idle"));
                break;
        }
    }
    ImGui::Separator();

    // 参数面（运行中禁改；Play 中禁开打包——与 File 菜单入口同门控）
    ImGui::BeginDisabled(running || app.Playing());
    ImGui::Checkbox(tr("package.form_zip"), &zip_);
    bool nsiUsable = zip_; // 形态互斥空集守卫：zip 关则 nsi 必开（脚本空 forms = rc2）
    ImGui::Checkbox(tr("package.form_nsi"), &nsi_);
    if (!zip_ && !nsi_) nsi_ = true;
    (void)nsiUsable;
    ImGui::InputText(tr("package.out"), outDir_, sizeof(outDir_));
    ImGui::SameLine();
    if (ImGui::Button(tr("package.pick_out")))
        picker_.OpenDir(tr("package.pick_out_title"), root.empty() ? "." : root);
    if (PickerResult r = picker_.Draw(app); r.action == PickerAction::Open)
        std::snprintf(outDir_, sizeof(outDir_), "%s", r.path.c_str());
    const bool canStart = !root.empty() && (zip_ || nsi_);
    if (ImGui::Button(tr("package.start"), ImVec2(0, 0)) && canStart) {
        PackageRunner::Options opt;
        opt.scriptPath = LEMON_PACKAGE_SCRIPT;
        opt.projectDir = root;
        opt.outDir = outDir_;
        opt.zip = zip_;
        opt.nsi = nsi_;
        pkg.Start(opt);
    }
    if (root.empty()) {
        ImGui::SameLine();
        ImGui::TextColored(theme::kTextWarn, "%s", tr("package.proj_missing"));
    }
    ImGui::EndDisabled();
    testhooks::Stash("package.start", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());

    // 前置 chips（dry-run probe 行；面板打开即发的结果——也是门禁事实面）
    std::string probe;
    ParseProbe(pkg.Snapshot(), probe);
    if (!probe.empty()) {
        ImGui::Separator();
        ImGui::TextUnformatted(tr("package.probe"));
        // 逐 token 着色（key=OK 绿 / MISSING 红 / 其余灰；std::string 分词——
        // strtok_r 为 POSIX 专属，win 全目标构建实抓 C3861，批⑤ 坑⑥ 同族）
        size_t start = 0;
        while (start < probe.size()) {
            size_t end = probe.find(' ', start);
            if (end == std::string::npos) end = probe.size();
            if (end > start) {
                const std::string tok = probe.substr(start, end - start);
                const bool okTok = tok.find("=OK") != std::string::npos;
                const bool badTok = tok.find("=MISSING") != std::string::npos;
                ImGui::SameLine();
                ImGui::TextColored(badTok ? theme::kTextError
                                          : okTok ? theme::kTextOk : theme::kTextDim,
                                   "%s", tok.c_str());
            }
            start = end + 1;
        }
    }

    // 流式日志（RESULT 行高亮；自动滚动 = 恒开——打包看尾部）
    ImGui::Separator();
    ImGui::BeginChild("pkglog", ImVec2(0, 0), ImGuiChildFlags_None,
                      ImGuiWindowFlags_HorizontalScrollbar);
    const std::vector<PackageRunner::Line> lines = pkg.Snapshot();
    for (const auto& l : lines) {
        if (l.text.rfind("RESULT ", 0) == 0) {
            const bool ok = l.text.find("=> OK") != std::string::npos;
            ImGui::TextColored(ok ? theme::kTextOk : theme::kTextError, "%s",
                               l.text.c_str());
        } else if (l.text.rfind("== ", 0) == 0 || l.text.rfind("package-runner:", 0) == 0) {
            ImGui::TextColored(theme::kAccent, "%s", l.text.c_str());
        } else {
            ImGui::TextColored(theme::kTextDim, "%s", l.text.c_str());
        }
    }
    if (lines.empty()) ImGui::TextColored(theme::kTextDim, "%s", tr("package.log_empty"));
    ImGui::SetScrollHereY(1.0f); // 恒滚尾（打包看尾部；历史回看 = 滚轮拖动暂态）
    ImGui::EndChild();
    ImGui::End();
}

} // namespace lemon::editor
