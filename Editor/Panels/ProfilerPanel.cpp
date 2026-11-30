// Lemon 编辑器 — Profiler 面板（M4.md §2.2）
// 数据源与 --stats/F3 同源：SystemPipeline::Profiles + RHI LastFrameTiming +
// ScriptHost::GcAllocated（M4.3 脚本域接入后显示；GC 红字口径 = 每帧托管分配 > 0）。
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

#include "App/EditorApp.h"
#include "ECS/SystemPipeline.h"
#include "EditorContext.h"
#include "Localization/Localization.h"
#include "Panels/BuiltInPanels.h"
#include "Renderer/RHI.h"
#include "Scripting/ScriptHost.h"
#include "Tooling/AssetView.h"
#include "Tooling/TestHooks.h"
#include "Tooling/Theme.h"
#include "imgui.h"

namespace lemon::editor {

void ProfilerPanel::OnGui(EditorApp& app) {
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    if (!BeginPanelWindow(app, Name())) return;
    EditorContext& ctx = app.Ctx();

    // ---- 数据（数据源与语义同前：曲线 / GPU 时间戳 / 系统表 / GC 差分 / 热重载）----
    frameMs_.push_back(1000.0f / std::max(1.0f, ImGui::GetIO().Framerate));
    if (frameMs_.size() > 240) frameMs_.erase(frameMs_.begin());
    float avgMs = 0.0f, maxMs = 0.0f;
    for (float v : frameMs_) {
        avgMs += v;
        maxMs = std::max(maxMs, v);
    }
    if (!frameMs_.empty()) avgMs /= (float)frameMs_.size();
    const rhi::FrameTiming gpu = app.Device().LastFrameTiming();
    const float fps = ImGui::GetIO().Framerate;
    bool hasGc = false;
    int64_t perFrame = 0;
    int reloads = 0, leaks = 0;
    const bool hasHost = ctx.Scripts() != nullptr;
    if (hasHost) {
        // C# GC 纪律（§6 #7）：每帧托管分配 = GcAllocated 差分；> 0 红字（04 §5 热路径零分配）
        const uint64_t gcNow = ctx.Scripts()->GcAllocated();
        if (gcPrev_ != 0) { // 首帧只立基线不显示
            perFrame = gcNow > gcPrev_ ? (int64_t)(gcNow - gcPrev_) : 0;
            hasGc = true;
        }
        gcPrev_ = gcNow;
        // 热重载换装/泄漏常驻显示（§3.7：A 线已知限制对用户可见）
        reloads = ctx.Scripts()->HotReloadCount();
        leaks = ctx.Scripts()->HotReloadLeakCount();
    }

    // ---- 字体对（KPI / 表格两级字号混排）----
    ImFont* fontP = ImGui::GetFont();
    const float sizeP = ImGui::GetFontSize();
    ImFont* fontS = fontP;
    float sizeS = sizeP;
    {
        av::SecondaryFontScope sfs;
        fontS = ImGui::GetFont();
        sizeS = ImGui::GetFontSize();
    }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    auto col = [](const ImVec4& c) { return av::ColorOf(c); };

    // ---- KPI 行（M15 批⑦，ADR-030 D9）：高 42；四格 x 偏移 0 / 182 / 332 / 508 ----
    {
        char fpsBuf[16], gpuBuf[16], gcBuf[24], hrBuf[16];
        std::snprintf(fpsBuf, sizeof(fpsBuf), "%.0f", fps);
        if (showGpu_ && gpu.valid) std::snprintf(gpuBuf, sizeof(gpuBuf), "%.2f", gpu.gpuMs);
        else std::snprintf(gpuBuf, sizeof(gpuBuf), "-"); // 无 GPU 读数时的占位
        if (hasGc) std::snprintf(gcBuf, sizeof(gcBuf), "%lld", (long long)perFrame);
        else std::snprintf(gcBuf, sizeof(gcBuf), "-");
        std::snprintf(hrBuf, sizeof(hrBuf), "%d", reloads);
        const std::string hrUnit =
            trFmt("prof.kpi_not_collected_fmt", {std::to_string(leaks)});
        const ImVec2 k0 = ImGui::GetCursorScreenPos();
        const float kW = ImGui::GetContentRegionAvail().x;
        struct Kpi { float x; const char* label; const char* value; const char* unit; ImVec4 color; };
        const Kpi kpis[] = {
            {0.0f, tr("prof.kpi_fps"), fpsBuf, tr("prof.unit_fps"), theme::kTextBright},
            {182.0f, tr("prof.kpi_gpu"), gpuBuf, tr("prof.unit_ms"), theme::kTextBright},
            {332.0f, tr("prof.kpi_gc"), gcBuf, tr("prof.unit_per_frame"),
             !hasGc ? theme::kTextDim : (perFrame > 0 ? theme::kTextError : theme::kTextOk)},
            {508.0f, tr("prof.kpi_hot_reload"), hrBuf, hrUnit.c_str(),
             leaks > 0 ? theme::kTextError : theme::kTextBright},
        };
        for (const Kpi& k : kpis) {
            const ImVec2 p(k0.x + k.x, k0.y);
            if (k.x > 0.0f) // 格间竖线
                dl->AddLine(ImVec2(p.x - 12.0f, p.y), ImVec2(p.x - 12.0f, p.y + 34.0f),
                            col(ImVec4(theme::kBorder.x, theme::kBorder.y, theme::kBorder.z, 0.6f)));
            dl->AddText(fontS, sizeS, ImVec2(p.x, p.y), col(theme::kTextDim), k.label);
            dl->AddText(fontP, sizeP, ImVec2(p.x, p.y + 16.0f), col(k.color), k.value);
            const float vw = ImGui::CalcTextSize(k.value).x; // 此处当前字体 = 主字号
            dl->AddText(fontS, sizeS, ImVec2(p.x + vw + 6.0f, p.y + 16.0f + (sizeP - sizeS)),
                        col(theme::kTextDim), k.unit);
        }
        ImGui::Dummy(ImVec2(0.0f, 42.0f));
        testhooks::Stash("profiler.kpi", k0, ImVec2(k0.x + kW, k0.y + 42.0f));
        ImGui::Separator();
    }

    // ---- 曲线 + 系统表（D9）：可用宽 ≥ 600 并排，否则上下堆叠 ----
    const float availW = ImGui::GetContentRegionAvail().x;
    const bool sideBySide = availW >= 600.0f;
    const float plotW = sideBySide ? 250.0f : availW, plotH = 92.0f;
    if (frameMs_.size() > 2) {
        char avgBuf[16], maxBuf[16];
        std::snprintf(avgBuf, sizeof(avgBuf), "%.2f", avgMs);
        std::snprintf(maxBuf, sizeof(maxBuf), "%.2f", maxMs);
        const std::string overlay = trFmt("prof.plot_overlay_fmt", {avgBuf, maxBuf});
        ImGui::PushStyleColor(ImGuiCol_PlotLines, theme::kAccent);
        ImGui::PushStyleColor(ImGuiCol_PlotLinesHovered, theme::kAccent);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, theme::kTitleBg);
        ImGui::PlotLines("##frames", frameMs_.data(), (int)frameMs_.size(), 0, overlay.c_str(),
                         0.0f, maxMs * 1.3f + 1.0f, ImVec2(plotW, plotH));
        ImGui::PopStyleColor(3);
        const ImVec2 pmn = ImGui::GetItemRectMin(), pmx = ImGui::GetItemRectMax();
        for (int i = 1; i < 4; ++i) // 1/4 等距横线
            dl->AddLine(ImVec2(pmn.x, pmn.y + plotH * (float)i / 4.0f),
                        ImVec2(pmx.x, pmn.y + plotH * (float)i / 4.0f),
                        col(ImVec4(theme::kBorder.x, theme::kBorder.y, theme::kBorder.z, 0.45f)));
        testhooks::Stash("profiler.plot", pmn, pmx);
    }
    if (sideBySide) ImGui::SameLine(0.0f, 16.0f);

    // 系统表（与 --stats 同一数据源；执行序 = 注册序）。#91：BeginTable 失败不得早退跳过 End()
    if (ImGui::BeginTable("sys", 4,
                          ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders |
                              ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn(tr("prof.col_system"));
        ImGui::TableSetupColumn(tr("prof.col_last"), ImGuiTableColumnFlags_WidthFixed, 120.0f);
        ImGui::TableSetupColumn(tr("prof.col_max"), ImGuiTableColumnFlags_WidthFixed, 70.0f);
        ImGui::TableSetupColumn(tr("prof.col_runs"), ImGuiTableColumnFlags_WidthFixed, 80.0f);
        ImGui::PushStyleColor(ImGuiCol_Header, theme::kTableHead);
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, theme::kTableHead);
        ImGui::PushStyleColor(ImGuiCol_HeaderActive, theme::kBgActive);
        {
            av::SecondaryFontScope sfs;
            ImGui::TableHeadersRow(); // 表头 13px
        }
        ImGui::PopStyleColor(3);
        float maxLast = 0.0f; // 全表最大 lastMs = 内联条比例基准
        for (const ecs::SystemProfile& p : ctx.ActiveWorld().Pipeline().Profiles())
            if (p.runs != 0) maxLast = std::max(maxLast, p.lastMs);
        // ActiveWorld：Play 中 = Play World（真正在 Step 的世界），否则 = 编辑世界
        // （BUG-2：读 World() 恒为不 Step 的编辑世界，Play 时系统表恒空）
        for (const ecs::SystemProfile& p : ctx.ActiveWorld().Pipeline().Profiles()) {
            if (p.runs == 0) continue;
            ImGui::TableNextRow(ImGuiTableRowFlags_None, 24.0f);
            ImGui::TableNextColumn(); // 系统名（超宽省略号）
            {
                const ImVec2 c0 = ImGui::GetCursorScreenPos();
                av::DrawTextEllipsified(dl, c0.x, c0.y + 1.0f, p.name,
                                        ImGui::GetContentRegionAvail().x, col(theme::kText));
                ImGui::Dummy(ImVec2(0.0f, 22.0f));
            }
            ImGui::TableNextColumn(); // 最近：内联条 + 右对齐数值
            {
                char buf[32];
                std::snprintf(buf, sizeof(buf), "%.3f", p.lastMs);
                const ImVec2 c0 = ImGui::GetCursorScreenPos();
                const float cellW = ImGui::GetContentRegionAvail().x;
                const float tw = ImGui::CalcTextSize(buf).x;
                const float barAvail = std::max(6.0f, cellW - tw - 8.0f);
                const float ratio = maxLast > 0.0f ? p.lastMs / maxLast : 0.0f;
                const float barW = std::max(6.0f, ratio * barAvail);
                const float cy = c0.y + 11.0f;
                dl->AddRectFilled(ImVec2(c0.x + barAvail - barW, cy - 3.0f),
                                  ImVec2(c0.x + barAvail, cy + 3.0f),
                                  col(ImVec4(theme::kAccent.x, theme::kAccent.y, theme::kAccent.z,
                                             0.25f)), 3.0f);
                ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (cellW - tw));
                ImGui::TextUnformatted(buf);
            }
            ImGui::TableNextColumn();
            ImGui::TextDisabled("%.3f", p.maxMs);
            ImGui::TableNextColumn();
            {
                av::SecondaryFontScope sfs;
                ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.0f); // 13px 行在 24 行内居中
                ImGui::TextDisabled("%llu", (unsigned long long)p.runs);
            }
        }
        ImGui::EndTable();
    }

    // ---- 底部（D10）：行 A = 左 GC 状态 / 右 重置峰值 + GPU 时间戳；行 B = 热重载 ----
    {
        const char* resetLabel = tr("prof.reset_peaks");
        const char* gpuLabel = tr("prof.gpu_col");
        float resetW = 0.0f, gpuW = 0.0f;
        {
            av::SecondaryFontScope sfs;
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 2.0f));
            resetW = ImGui::CalcTextSize(resetLabel).x + 16.0f;
            gpuW = ImGui::CalcTextSize(gpuLabel).x + ImGui::GetFrameHeight() +
                   ImGui::GetStyle().ItemSpacing.x;
            ImGui::PopStyleVar();
        }
        const float spacing = ImGui::GetStyle().ItemSpacing.x;
        const float rightW = resetW + spacing + gpuW;
        const float lineX0 = ImGui::GetCursorPosX();
        const float lineRight = lineX0 + ImGui::GetContentRegionAvail().x;
        const float leftW = std::max(0.0f, lineRight - rightW - spacing - lineX0);
        const ImVec2 a0 = ImGui::GetCursorScreenPos();
        { // GC 状态（左，drawlist + 省略号；语义同原实现）
            std::string text;
            ImVec4 color = theme::kTextDim;
            if (!hasHost) text = tr("prof.gc_no_host");
            else if (perFrame > 0) {
                color = theme::kTextError;
                text = trFmt("prof.gc_per_frame_fmt", {std::to_string((long long)perFrame)}) +
                       tr("prof.gc_hot");
            } else {
                color = theme::kTextOk;
                text = tr("prof.gc_zero");
            }
            av::SecondaryFontScope sfs;
            av::DrawTextEllipsified(dl, a0.x, a0.y + 3.0f, text, leftW, col(color));
        }
        ImGui::Dummy(ImVec2(leftW, 24.0f));
        ImGui::SameLine();
        {
            av::SecondaryFontScope sfs;
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 2.0f)); // 控件高 22
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 1.0f);
            if (ImGui::Button(resetLabel)) ctx.ActiveWorld().Pipeline().ResetProfiles();
            testhooks::Stash("profiler.reset_peaks", ImGui::GetItemRectMin(),
                             ImGui::GetItemRectMax());
            ImGui::SameLine();
            ImGui::Checkbox(gpuLabel, &showGpu_);
            testhooks::Stash("profiler.gpu_col", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
            ImGui::PopStyleVar();
        }
        if (hasHost) { // 热重载（常驻）
            av::SecondaryFontScope sfs;
            const std::string text =
                trFmt("prof.hot_reload_fmt", {std::to_string(reloads), std::to_string(leaks),
                                              std::to_string(leaks * 100)});
            const ImVec2 p = ImGui::GetCursorScreenPos();
            av::DrawTextEllipsified(dl, p.x, p.y, text, ImGui::GetContentRegionAvail().x,
                                    col(leaks > 0 ? theme::kTextError : theme::kTextDim));
            ImGui::Dummy(ImVec2(0.0f, ImGui::GetFontSize()));
        }
    }
    EndPanelWindow();
}

} // namespace lemon::editor
