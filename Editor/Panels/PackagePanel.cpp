// Lemon 编辑器 — Package 面板（S2 批②：Windows 打包薄壳；类声明见 BuiltInPanels.h）
// 打包逻辑零下沉：参数收集 → PackageRunner（tools/package-win.sh 文件轮询消费）
// → 流式日志 + RESULT 单一结论行 + 前置 chips。开面板即发一次 dry-run（前置探测
// + 计划行，秒级）——chips 与回归检查同源，无独立探测路径。
// M15 批⑪：按原型重做外观——状态条（五态图标 + running 取消）、产物形态小标题、
// 整行开始按钮（play 图标）、前置检查 chips（折行/缺失红字）、日志区独立底色与
// result 行左条。行为、PackageRunner 调用、Options 组装、dry-run 冒烟路径不动。
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "App/EditorApp.h"
#include "Assets/PackageRunner.h"
#include "Localization/Localization.h"
#include "Panels/BuiltInPanels.h"
#include "Tooling/AssetView.h" // av::SecondaryFontScope（13px 次级文案）
#include "Tooling/Icons.h"     // ui::DrawIconAt / ui::DrawIcon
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

/// probe 串 → chips（M15 批⑪ D8）：按空格分词，括号内空格并入同一 token
///（vm(Windows 11)=OK 是单 token）；OK 绿点、MISSING 红点 + 本地化「缺失」，
/// 其余状态原样中性。超宽按可用宽预量折行（行高 22 + 6 间距）
void DrawProbeChips(const std::string& probe) {
    struct Chip {
        std::string key;   // "=" 左侧（无 "=" 时 = 整 token）
        std::string raw;   // 整 token（中性展示）
        std::string state; // "=" 右侧（无 "=" 为空）
        int tone = 0;      // 0 中性 / 1 OK / 2 MISSING
    };
    std::vector<Chip> chips;
    std::string cur;
    int depth = 0;
    for (size_t i = 0; i <= probe.size(); ++i) {
        const char c = i < probe.size() ? probe[i] : ' ';
        if (c == '(')
            ++depth;
        else if (c == ')' && depth > 0)
            --depth;
        if ((c == ' ' && depth == 0) || i == probe.size()) {
            if (!cur.empty()) {
                Chip ch;
                ch.raw = cur;
                const size_t eq = cur.rfind('=');
                if (eq != std::string::npos) {
                    ch.key = cur.substr(0, eq);
                    ch.state = cur.substr(eq + 1);
                } else {
                    ch.key = cur;
                }
                ch.tone = ch.state == "OK" ? 1 : ch.state == "MISSING" ? 2 : 0;
                chips.push_back(std::move(ch));
                cur.clear();
            }
            continue;
        }
        cur += c;
    }
    if (chips.empty()) return;

    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float avail = ImGui::GetContentRegionAvail().x;
    const float fs = theme::FontSecondaryPx();
    ImFont* font = ImGui::GetFont();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float k = theme::UiScalePref(); // M15 批⑭：设计 px × 用户缩放
    const float kChipH = 22.0f * k;
    const float kPadL = 8.0f * k, kPadR = 10.0f * k, kDotR = 3.5f * k, kRowGap = 6.0f * k;
    float x = origin.x, y = origin.y;
    for (const Chip& ch : chips) {
        const bool ok = ch.tone == 1, missing = ch.tone == 2;
        const ImVec2 keySz = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, ch.key.c_str());
        const std::string stateTxt = missing ? tr("package.probe_missing") : std::string();
        const ImVec2 stSz =
            stateTxt.empty() ? ImVec2(0.0f, 0.0f)
                             : font->CalcTextSizeA(fs, FLT_MAX, 0.0f, stateTxt.c_str());
        // 中性 token 原样展示（含 "=" 右侧）；OK / MISSING 只留键名，缺失态另拼红字
        const std::string label = (ok || missing) ? ch.key : ch.raw;
        const ImVec2 lblSz =
            (ok || missing) ? keySz : font->CalcTextSizeA(fs, FLT_MAX, 0.0f, label.c_str());
        const float cw = kPadL + kDotR * 2.0f + 4.0f * k + lblSz.x +
                         (missing ? 6.0f * k + stSz.x : 0.0f) + kPadR;
        if (x > origin.x && x + cw > origin.x + avail) { // 预量折行
            x = origin.x;
            y += kChipH + kRowGap;
        }
        const ImU32 toneCol = ImGui::GetColorU32(missing ? theme::kTextError
                                            : ok      ? theme::kTextOk
                                                      : theme::kTextDim);
        dl->AddRectFilled(ImVec2(x, y), ImVec2(x + cw, y + kChipH),
                          ImGui::GetColorU32(theme::kPopupBg), 3.0f * k);
        dl->AddRect(ImVec2(x, y), ImVec2(x + cw, y + kChipH),
                    ImGui::GetColorU32(missing ? theme::kTextError : theme::kBorder), 3.0f * k);
        dl->AddCircleFilled(ImVec2(x + kPadL + kDotR, y + kChipH * 0.5f), kDotR, toneCol);
        const float tx = x + kPadL + kDotR * 2.0f + 4.0f * k;
        const float ty = y + (kChipH - fs) * 0.5f;
        dl->AddText(font, fs, ImVec2(tx, ty),
                    ImGui::GetColorU32(ok      ? theme::kText
                                       : missing ? theme::kTextBright
                                                 : theme::kTextDim),
                    label.c_str());
        if (missing)
            dl->AddText(font, fs, ImVec2(tx + lblSz.x + 6.0f * k, ty),
                        ImGui::GetColorU32(theme::kTextError), stateTxt.c_str());
        x += cw + 6.0f * k;
    }
    // 只推进布局高度（chips 是自绘非控件，不参与命中）
    ImGui::Dummy(ImVec2(1.0f, y + kChipH - origin.y));
}

} // namespace

void PackagePanel::OnGui(EditorApp& app) {
    using lemon::editor::loc::tr;
    PackageRunner& pkg = app.Pkg();
    const bool running = pkg.GetState() == PackageRunner::State::Running;
    const std::string root = app.Ctx().Assets().ProjectRoot();
    // M15 批⑪：浮动构建窗首用尺寸（原型 640×560）；用户停靠/改尺寸后 ini 记忆优先
    // M15 批⑭：尺寸随用户全局缩放
    const float k = theme::UiScalePref();
    ImGui::SetNextWindowSize(ImVec2(640.0f * k, 560.0f * k), ImGuiCond_FirstUseEver);
    if (!BeginPanelWindow(app, Name())) return;

    // 首帧填默认输出目录（切项目后重开面板再评估——outDirFilled_ 失配 root 变更）
    if (!outDirFilled_ && !root.empty()) {
        std::snprintf(outDir_, sizeof(outDir_), "%s/.lemon/pkg", root.c_str());
        outDirFilled_ = true;
    }

    // 运行态（poll + 状态条）——Running 中参数面禁改（单飞语义）
    pkg.Poll();
    {
        // ---- 状态条（M15 批⑪ D8）：28 高 kTitleBg；左起状态图标 + 16px 文字；
        // running 时右端 60×22 取消键（五态：idle/ running / done-ok / done-fail /
        // cancelled）----
        IconKind icon = IconKind::Info;
        const ImVec4* tone = &theme::kTextDim;
        std::string status = tr("package.idle");
        if (running) {
            icon = IconKind::Clock;
            tone = &theme::kTextWarn;
            status = tr("package.running");
        } else if (pkg.GetState() == PackageRunner::State::Done) {
            if (pkg.ExitCode() == 0) {
                icon = IconKind::Check;
                tone = &theme::kTextOk;
                status = tr("package.done_ok");
            } else {
                icon = IconKind::Err;
                tone = &theme::kTextError;
                // M15 批⑫：拼接收口——文案止于「（rc=」/「(rc=」，括号按语言闭合且
                // 不留空格；拼接片段不动语言包（对照表观察项）
                const char* closeBracket =
                    loc::CurrentLanguage() == "en" ? ")" : "）";
                status = std::string(tr("package.done_fail")) +
                         std::to_string(pkg.ExitCode()) + closeBracket;
            }
        } else if (pkg.GetState() == PackageRunner::State::Cancelled) {
            icon = IconKind::Close;
            tone = &theme::kTextWarn;
            status = tr("package.cancelled");
        }
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, theme::kRounding);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f * k, 3.0f * k));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, theme::kTitleBg);
        ImGui::BeginChild("##pkgstatus", ImVec2(0.0f, 28.0f * k), ImGuiChildFlags_None,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        {
            const ImVec2 wp = ImGui::GetWindowPos();
            const ImVec2 ws = ImGui::GetWindowSize();
            const ImU32 col = ImGui::GetColorU32(*tone);
            ui::DrawIconAt(app, icon, ImVec2(wp.x + 16.0f * k, wp.y + 14.0f * k), 16.0f * k, col);
            ImGui::GetWindowDrawList()->AddText(
                ImGui::GetFont(), ImGui::GetFontSize(),
                ImVec2(wp.x + 32.0f * k, wp.y + 3.0f * k), col, status.c_str());
            if (running) {
                ImGui::SetCursorPos(ImVec2(ws.x - 8.0f * k - 60.0f * k, 3.0f * k));
                av::SecondaryFontScope sec; // 13px：60 宽在 en「Cancel」下也放得下
                if (ImGui::Button(tr("package.cancel"), ImVec2(60.0f * k, 22.0f * k)))
                    pkg.Cancel();
            }
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(2);
        ImGui::Spacing();
    }

    // 参数面（运行中禁改；Play 中禁开打包——与 File 菜单入口同门控）
    ImGui::BeginDisabled(running || app.Playing());
    {
        //「产物形态」小标题（13px kTextDim）+ 两复选框同一行
        av::SecondaryFontScope sec;
        ImGui::PushStyleColor(ImGuiCol_Text, theme::kTextDim);
        ImGui::TextUnformatted(tr("package.forms"));
        ImGui::PopStyleColor();
    }
    ImGui::Checkbox(tr("package.form_zip"), &zip_);
    ImGui::SameLine();
    ImGui::Checkbox(tr("package.form_nsi"), &nsi_);
    if (!zip_ && !nsi_) nsi_ = true; // 形态互斥空集守卫：zip 关则 nsi 必开（脚本空 forms = rc2）
    {
        // 输出目录：13px 标签 + 输入框（占满余宽）+ 右侧「选择…」64×24
        av::SecondaryFontScope sec;
        ImGui::AlignTextToFramePadding();
        ImGui::PushStyleColor(ImGuiCol_Text, theme::kTextDim);
        ImGui::TextUnformatted(tr("package.out"));
        ImGui::PopStyleColor();
    }
    ImGui::SameLine();
    const float kPickW = 64.0f * k;
    ImGui::SetNextItemWidth(-(kPickW + ImGui::GetStyle().ItemSpacing.x));
    ImGui::InputText("##pkgout", outDir_, sizeof(outDir_));
    ImGui::SameLine();
    if (ImGui::Button(tr("package.pick_out"), ImVec2(kPickW, 24.0f * k)))
        picker_.OpenDir(tr("package.pick_out_title"), root.empty() ? "." : root);
    if (PickerResult r = picker_.Draw(app); r.action == PickerAction::Open)
        std::snprintf(outDir_, sizeof(outDir_), "%s", r.path.c_str());
    const bool canStart = !root.empty() && (zip_ || nsi_);
    {
        // 整行开始按钮（M15 批⑪ D8）：kAccentDim 底 + play 图标 + 文字居中自绘；
        // 无项目时右端 13px 警示（按钮命中/禁用语义照旧）。按钮文字透明保留原
        // ImGui ID（语言相关的可见 label 即旧 ID），文字/图标走 drawlist
        const char* startLabel = tr("package.start");
        ImGui::PushStyleColor(ImGuiCol_Button, theme::kAccentDim);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                              ImLerp(theme::kAccentDim, theme::kTextBright, 0.08f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,
                              ImLerp(theme::kAccentDim, theme::kBgDeep, 0.25f));
        ImGui::PushStyleColor(ImGuiCol_Text, theme::kTransparent);
        const bool clicked = ImGui::Button(startLabel, ImVec2(-1.0f, 28.0f * k));
        ImGui::PopStyleColor(4);
        const ImVec2 bmin = ImGui::GetItemRectMin(), bmax = ImGui::GetItemRectMax();
        const ImVec2 tsz = ImGui::CalcTextSize(startLabel);
        const float total = 16.0f * k + 8.0f * k + tsz.x;
        const float x0 = (bmin.x + bmax.x - total) * 0.5f;
        const float cy = (bmin.y + bmax.y) * 0.5f;
        ui::DrawIconAt(app, IconKind::Play, ImVec2(x0 + 8.0f * k, cy), 16.0f * k,
                       ImGui::GetColorU32(theme::kTextBright));
        ImGui::GetWindowDrawList()->AddText(ImVec2(x0 + 24.0f * k, cy - tsz.y * 0.5f),
                                            ImGui::GetColorU32(theme::kTextBright), startLabel);
        if (root.empty()) {
            const char* miss = tr("package.proj_missing");
            const float sfs = theme::FontSecondaryPx();
            const ImVec2 msz = ImGui::GetFont()->CalcTextSizeA(sfs, FLT_MAX, 0.0f, miss);
            ImGui::GetWindowDrawList()->AddText(
                ImGui::GetFont(), sfs,
                ImVec2(bmax.x - 8.0f * k - msz.x, bmin.y + (28.0f * k - msz.y) * 0.5f),
                ImGui::GetColorU32(theme::kTextWarn), miss);
        }
        // 钩子：无论有无项目都登记开始按钮矩形（禁用态同样登记）
        testhooks::Stash("package.start", bmin, bmax);
        if (clicked && canStart) {
            PackageRunner::Options opt;
            opt.scriptPath = LEMON_PACKAGE_SCRIPT;
            opt.projectDir = root;
            opt.outDir = outDir_;
            opt.zip = zip_;
            opt.nsi = nsi_;
            pkg.Start(opt);
        }
    }
    ImGui::EndDisabled();

    // 前置 chips（dry-run probe 行；面板打开即发的结果——也是回归检查的事实面）。
    // D-⑨：只显示最后一条 probe 行（引擎现状），不扩显示范围
    std::string probe;
    ParseProbe(pkg.Snapshot(), probe);
    if (!probe.empty()) {
        ImGui::Separator();
        {
            av::SecondaryFontScope sec;
            ImGui::PushStyleColor(ImGuiCol_Text, theme::kTextDim);
            ImGui::TextUnformatted(tr("package.probe"));
            ImGui::PopStyleColor();
        }
        DrawProbeChips(probe);
    }

    // 流式日志（M15 批⑪ D8）：kTitleBg 底 + 1px kBorder + r3；result 行独立底色
    // + 3px 左条 + check/err 图标；恒滚尾（打包看尾部）
    ImGui::Separator();
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 3.0f);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, theme::kTitleBg);
    ImGui::BeginChild("pkglog", ImVec2(0, 0), ImGuiChildFlags_Borders,
                      ImGuiWindowFlags_HorizontalScrollbar);
    const std::vector<PackageRunner::Line> lines = pkg.Snapshot();
    if (lines.empty()) {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const ImVec2 availLog = ImGui::GetContentRegionAvail();
        av::SecondaryFontScope sec;
        const char* empty = tr("package.log_empty");
        const ImVec2 esz = ImGui::CalcTextSize(empty);
        ImGui::GetWindowDrawList()->AddText(
            ImVec2(p.x + (availLog.x - esz.x) * 0.5f, p.y + (availLog.y - esz.y) * 0.5f),
            ImGui::GetColorU32(theme::kTextDim), empty);
    } else {
        const float kRowH = 22.0f * k;
        const float secFs = theme::FontSecondaryPx();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        for (const auto& l : lines) {
            const ImVec2 row = ImGui::GetCursorScreenPos();
            const float rowW = ImGui::GetContentRegionAvail().x;
            const bool result = l.text.rfind("RESULT ", 0) == 0;
            const bool stage =
                l.text.rfind("== ", 0) == 0 || l.text.rfind("package-runner:", 0) == 0;
            if (result) {
                const bool ok = l.text.find("=> OK") != std::string::npos;
                const ImVec4& tone = ok ? theme::kTextOk : theme::kTextError;
                const ImU32 toneCol = ImGui::GetColorU32(tone);
                dl->AddRectFilled(row, ImVec2(row.x + rowW, row.y + kRowH),
                                  ImGui::GetColorU32(
                                      ImVec4(tone.x, tone.y, tone.z, 0.12f)));
                dl->AddRectFilled(row, ImVec2(row.x + 3.0f * k, row.y + kRowH), toneCol);
                ui::DrawIconAt(app, ok ? IconKind::Check : IconKind::Err,
                               ImVec2(row.x + 12.0f * k, row.y + kRowH * 0.5f), 14.0f * k,
                               toneCol);
                ImGui::SetCursorScreenPos(
                    ImVec2(row.x + 24.0f * k, row.y + (kRowH - secFs) * 0.5f));
                av::SecondaryFontScope sec;
                ImGui::PushStyleColor(ImGuiCol_Text, tone);
                ImGui::TextUnformatted(l.text.c_str());
                ImGui::PopStyleColor();
            } else {
                ImGui::SetCursorScreenPos(
                    ImVec2(row.x + 10.0f * k, row.y + (kRowH - secFs) * 0.5f));
                av::SecondaryFontScope sec;
                ImGui::PushStyleColor(ImGuiCol_Text,
                                      stage ? theme::kAccent : theme::kTextDim);
                ImGui::TextUnformatted(l.text.c_str());
                ImGui::PopStyleColor();
            }
            ImGui::SetCursorScreenPos(ImVec2(row.x, row.y + kRowH));
        }
        ImGui::Dummy(ImVec2(1.0f, 1.0f));
        ImGui::SetScrollHereY(1.0f); // 恒滚尾（历史回看 = 滚轮拖动暂态）
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
    EndPanelWindow();
}

} // namespace lemon::editor
