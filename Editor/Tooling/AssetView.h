// Lemon 编辑器 — 共用内容视图（M11 批①，ADR-024 D16）
// 资源面板内容区与文件对话框内容区是同一套：网格 / 列表的布局与命中、工具条控件、
// 截断文本、空状态。条目数据与选择模型见 ItemModel.h（纯逻辑、入单测）；本头只管画。
// 约定：单元级交互（选择、右键、拖放、双击）都在调用方的单元回调里做——回调被调用
// 时 ImGui 的 LastItemData 就是本单元，BeginDragDropSource/Target、
// BeginPopupContextItem 可直接用。
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <unordered_set>

#include "App/EditorApp.h"
#include "Interaction/ViewportRenderer.h"
#include "Tooling/Icons.h"
#include "Tooling/ItemModel.h"
#include "Tooling/TestHooks.h"
#include "Tooling/Theme.h"
#include "imgui.h"
#include "imgui_internal.h"

namespace lemon::editor::av {

// ---- 字号（ADR-024 D13；T1 微验证 2026-11-26 通过：13px 次级信息在真实编辑器可读）----
inline constexpr float kFontSecondary = 13.0f;

/// 次级信息字号的作用域（状态行 / 搜索子路径 / 列表次要列）
struct SecondaryFontScope {
    SecondaryFontScope() { ImGui::PushFont(nullptr, kFontSecondary); }
    ~SecondaryFontScope() { ImGui::PopFont(); }
    SecondaryFontScope(const SecondaryFontScope&) = delete;
    SecondaryFontScope& operator=(const SecondaryFontScope&) = delete;
};

/// 次级文字色：kTextDim 在 13px 下偏淡（T1 实看），取 kTextDim → kText 之间一档
inline ImVec4 SecondaryText() { return ImLerp(theme::kTextDim, theme::kText, 0.30f); }
inline ImU32 SecondaryTextColor() { return ImGui::ColorConvertFloat4ToU32(SecondaryText()); }
/// 禁用态文字 / 图标色（kTextDim 半透明）
inline ImU32 DisabledTextColor() {
    return ImGui::ColorConvertFloat4ToU32(ImVec4(theme::kTextDim.x, theme::kTextDim.y,
                                                 theme::kTextDim.z, 0.55f));
}
inline ImU32 ColorOf(const ImVec4& c) { return ImGui::ColorConvertFloat4ToU32(c); }

// ------------------------------------------------------------------ 文本 ----
/// 单行文本截到 availW 宽（退字符连带退 UTF-8 连续字节，超宽补省略号「…」）。
/// align：0 左对齐 / 0.5 居中 / 1 右对齐，均相对 [x, x + availW]；y = 文字行顶。
/// 返回绘制宽度
float DrawTextEllipsified(ImDrawList* dl, float x, float y, std::string_view text, float availW,
                          ImU32 col, float align = 0.0f);

// -------------------------------------------------------------- 工具条控件 ----
/// 在任意位置画图集图标（中心 + 边长；不走 ImGui 光标）
void DrawIconAt(EditorApp& app, IconKind k, const ImVec2& center, float size, ImU32 col,
                bool flipX = false);

/// 图标钮：透明底（active = kAccentDim），禁用 = 图标半透明、不响应；悬停提示；
/// hook 非空 = 登记冒烟矩形（TestHooks）
bool ToolIconButton(EditorApp& app, IconKind k, const char* id, bool active, bool enabled,
                    const char* tip, const char* hook = nullptr, bool flipX = false,
                    const ImVec2& iconSize = ImVec2(16.0f, 16.0f));

/// 文字钮宽度（右对齐排版先量后摆）：图标位 + 文字 + 下拉箭头 + 内距，不低于 minWidth
float ToolButtonWidth(const char* label, IconKind icon = IconKind::Count, bool caret = false,
                      float minWidth = 0.0f);
/// 文字钮：可选前置图标与后置下拉箭头；禁用灰显；hook 非空 = 登记冒烟矩形。
/// minWidth 非零 = 至少这么宽（文字左对齐）。ID 取自 label——同窗多个文字钮互不撞
bool ToolButton(EditorApp& app, const char* label, bool enabled, const char* hook = nullptr,
                IconKind icon = IconKind::Count, bool caret = false, float minWidth = 0.0f);

/// 竖分隔线（条内 SameLine 布局；高 = 当前控件高 − 10）
void BarSeparator();

/// 工具条行的首尾：定高 barH、内容垂直居中（控件高 = barH − 2 × 边距；边距 36 条 = 5、
/// 更矮的条 = 3）；hairline = 条底画一道 kBorder。Begin 之后按 SameLine 正常摆控件。
/// 条不嵌套
void BeginBar(float barH, bool hairline);
void EndBar();

// ---------------------------------------------------------------- 空状态 ----
/// 内容区居中的两行提示（主行 16px + 次行 13px）。actionLabel 非空 = 第三行可点链接
///（返回是否点到）。本函数吃掉内容区剩余高度——整块成为可命中的空白落点
bool EmptyState(const char* title, const char* hint, const char* actionLabel = nullptr);

// -------------------------------------------------------------- 内容视图 ----
/// 单元命中结果（网格与列表同一套；布局函数算好交给回调）
struct CellState {
    int index = 0;             // 显示序
    const ViewItem* item = nullptr;
    ImRect bb;                 // 单元矩形（网格 = 卡 + 标签区；列表 = 整行通栏）
    bool selected = false;     // 在选择集里
    bool focused = false;      // 焦点项（键盘移动的落点）
    bool hovered = false;      // 鼠标悬停
    bool held = false;         // 鼠标按住
    bool press = false;        // 本帧左键按下
    bool click = false;        // 本帧左键松开且落在本单元（没拖走）
    bool doubleClick = false;  // 本帧按下构成双击
    bool rightPress = false;   // 本帧右键按下
    bool ctrl = false;         // 修饰键（mac：Cmd——后端在事件层把 Cmd 交给 KeyCtrl）
    bool shift = false;
};

/// 单元命中：调用方刚 ItemAdd 完本单元。选择语义见 SelectionModel::Press / ReleaseCollapse
void HitCell(const ImRect& bb, ImGuiID id, CellState& st);

// ------------------------------------------------------------ ID 唯一化 ----
/// 可见条目 ImGui ID 的硬唯一化（2026-11-27 ID 加固）：正常路径 = 完整 64 位 key
/// 哈希；同一视图本帧已提交条目之间若撞 32 位哈希（ImGuiID 只有 32 位，理论存在），
/// 按 index/salt 重哈希兜底直到互异。正常路径与原 ID 逐位一致；兜底只撞车时触发
/// （进程内一次性告警）。注意：只保证本视图可见集内部，不跨窗口/不覆盖其它控件。
struct ItemIdSet {
    std::unordered_set<ImGuiID> used;

    ItemIdSet() { used.reserve(64); }

    /// 条目主键（资产 = 完整 guid；文件夹/对话框 = PathKey）；key 0 退回显示序
    ImGuiID Make(ImGuiWindow* window, const ViewItem& it, int index) {
        const ImGuiID raw = it.key != 0
                                ? window->GetID((const void*)(uintptr_t)it.key)
                                : window->GetID(index);
        return Dedupe(window, raw, it.key, index);
    }

    /// 已算好的 ID（列表表头等）：同样参与本帧可见集去重
    ImGuiID MakeRaw(ImGuiWindow* window, ImGuiID raw, int index) {
        return Dedupe(window, raw, raw, index);
    }

private:
    ImGuiID Dedupe(ImGuiWindow* window, ImGuiID raw, uint64_t key, int index) {
        if (used.insert(raw).second) return raw;
        static bool warned = false;
        if (!warned) {
            warned = true;
            std::fprintf(stderr,
                         "[lemon][warn] av: ImGuiID 32-bit hash collision（key=%016llx "
                         "index=%d）——按 index 兜底（可见集内硬唯一）\n",
                         (unsigned long long)key, index);
        }
        for (uint64_t salt = 1; salt <= 64; ++salt) {
            const uint64_t mix = key ^ (0x9E3779B97F4A7C15ull * salt) ^
                                 ((uint64_t)(uint32_t)index << 32);
            const ImGuiID id = window->GetID((const void*)(uintptr_t)mix);
            if (used.insert(id).second) return id;
        }
        for (int k = 0; k < 4096; ++k) {
            const uint64_t mix =
                0xA5A5A5A5A5A5A5A5ull ^ ((uint64_t)(uint32_t)index << 20) ^ (uint64_t)k;
            const ImGuiID id = window->GetID((const void*)(uintptr_t)mix);
            if (used.insert(id).second) return id;
        }
        return raw; // 理论不可达（2^32 空间内已试 >4k 个）
    }
};

/// 填充 CellState 的选中 / 焦点位 + 命中
inline void SetupCell(const ViewItem& it, int index, const ImRect& bb, ImGuiID id,
                      const SelectionModel* sel, CellState& st) {
    st.index = index;
    st.item = &it;
    st.bb = bb;
    st.selected = sel && it.key != 0 && sel->Has(it.key);
    st.focused = sel && it.key != 0 && sel->Focus() == it.key;
    HitCell(bb, id, st);
}

struct GridParams {
    const std::vector<ViewItem>* items = nullptr;
    const SelectionModel* sel = nullptr;
    float indent = 12.0f;       // 内容区内距
    float thumb = 72.0f;        // 缩略图边长
    float pad = 8.0f;           // 卡片内距（卡 = thumb + 2 × pad）
    float pitchX = 96.0f;       // 列距
    float labelH = 28.0f;       // 标签区高（名称一行；任一条目带 sub 时自动再 +18）
    // 瓦片式（文件对话框，原型 ④）：标签画在卡内底端，卡 = 整格——选中 = 主题蓝 18% 叠底 +
    // 2px 描边（恒画）。卡高 = pad + imgH + pad + labelH；imgH = 0 = 方形。
    // 默认（资源面板）：方卡 + 卡下标签，选中 = kAccentDim 底、仅焦点项描边
    bool tile = false;
    float imgH = 0.0f;
    bool scrollToFocus = false; // 本帧把焦点单元滚进视野（键盘移动后置位一帧）
    int cols = 0;               // 回填：实际列数（键盘网格移动用）
};

/// 网格视图。thumb = 把缩略图 / 类型字形画进 img 矩形（返回 false = 画不出 → 占位「?」）；
/// cell = 单元交互（返回 true = 标签区已由回调自绘，如就地重命名的输入框）
template <class FThumb, class FCell>
void Grid(GridParams& p, FThumb&& thumb, FCell&& cell) {
    const int total = p.items ? (int)p.items->size() : 0;
    p.cols = 0;
    const float avail = ImGui::GetContentRegionAvail().x;
    if (total == 0 || !p.items) {
        // 占满剩余高度：空白区成为可命中的落点（右键菜单 / 拖入 / 点空白清选）
        ImGui::Dummy(ImVec2(std::max(1.0f, avail), 1.0f));
        return;
    }
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    if (window->SkipItems) return;
    ImDrawList* dl = window->DrawList;
    ItemIdSet ids; // 本帧可见集 ID 硬唯一化（先撞车才兜底）

    const float cellW = p.thumb + p.pad * 2.0f;
    const int cols = std::max(1, (int)((avail - p.indent * 2.0f + (p.pitchX - cellW)) / p.pitchX));
    p.cols = cols;
    bool anySub = false;
    for (const ViewItem& it : *p.items)
        if (!it.sub.empty()) {
            anySub = true;
            break;
        }
    const float cellH = p.tile ? p.pad * 2.0f + (p.imgH > 0.0f ? p.imgH : p.thumb) + p.labelH
                               : cellW + p.labelH + (anySub ? 18.0f : 0.0f);
    const int rows = (total + cols - 1) / cols;
    // 屏幕坐标（含滚动）与窗口局部坐标（SetCursorPos 用）只差 CursorStartPos
    const ImVec2 base = window->DC.CursorStartPos;
    const ImVec2 origin(window->DC.CursorPos.x + p.indent, window->DC.CursorPos.y + p.indent);
    const float cardH = p.tile ? cellH : cellW;
    const float imgH = p.tile ? (p.imgH > 0.0f ? p.imgH : p.thumb) : cellW - p.pad * 2.0f;

    ImGui::SetCursorPos(ImVec2(origin.x - base.x, origin.y - base.y));
    ImGuiListClipper clipper;
    clipper.Begin(rows, cellH);
    while (clipper.Step()) {
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
            for (int col = 0; col < cols; ++col) {
                const int i = row * cols + col;
                if (i >= total) break;
                const ViewItem& it = (*p.items)[(size_t)i];
                const ImVec2 pos(origin.x + (float)col * p.pitchX, origin.y + (float)row * cellH);
                const ImRect bb(pos, ImVec2(pos.x + cellW, pos.y + cellH));
                // ID = 完整 64 位键；同帧可见集内撞 32 位哈希时按 index 兜底（ItemIdSet）
                const ImGuiID id = ids.Make(window, it, i);
                ImGui::ItemAdd(bb, id, nullptr, ImGuiItemFlags_NoNav);

                CellState st;
                SetupCell(it, i, bb, id, p.sel, st);
                if (p.scrollToFocus && st.focused) ImGui::SetScrollHereY(0.35f);

                // 卡片底 + 缩略图
                const ImRect card(bb.Min, ImVec2(bb.Max.x, bb.Min.y + cardH));
                if (p.tile) {
                    // 未选中 = 半透明底（透出窗口底色，同原型 #29292C@50%）；alpha 只能在颜色里
                    // ——AddRectFilled 的第 5 个参数是绘制标志
                    const ImVec4 base = st.selected ? theme::kBgMid
                                        : st.hovered ? theme::kBgHover
                                                     : ImVec4(theme::kBgMid.x, theme::kBgMid.y,
                                                              theme::kBgMid.z, 0.5f);
                    dl->AddRectFilled(card.Min, card.Max, ColorOf(base), 4.0f);
                    if (st.selected)
                        dl->AddRectFilled(
                            card.Min, card.Max,
                            ColorOf(ImVec4(theme::kAccent.x, theme::kAccent.y, theme::kAccent.z,
                                           0.18f)),
                            4.0f);
                } else {
                    dl->AddRectFilled(card.Min, card.Max,
                                      ColorOf(st.selected   ? theme::kAccentDim
                                          : st.hovered     ? theme::kBgHover
                                                           : theme::kBgMid),
                                      4.0f);
                }
                const ImRect img(ImVec2(card.Min.x + p.pad, card.Min.y + p.pad),
                                 ImVec2(card.Max.x - p.pad, card.Min.y + p.pad + imgH));
                if (!thumb(it, img, st)) { // 画不出：占位「?」
                    const float qs = ImGui::GetFontSize();
                    const ImVec2 ts = ImGui::CalcTextSize("?");
                    dl->AddText(ImVec2(img.Min.x + (img.GetWidth() - ts.x) * 0.5f,
                                       img.Min.y + (img.GetHeight() - qs) * 0.5f),
                                DisabledTextColor(), "?");
                }

                // 单元交互（此后 LastItemData 仍是本单元）
                const bool labelDrawn = cell(st);

                // 名称（居中；可用宽 = 列距，略宽于卡）+ 搜索子路径
                if (!labelDrawn) {
                    const float availW = p.pitchX - 4.0f;
                    const float lx = card.GetCenter().x - availW * 0.5f;
                    // 瓦片式：名称在卡内底端的名字带里垂直居中；面板式：卡下 5px 起
                    const float labelY = p.tile
                                             ? img.Max.y + p.pad + (p.labelH - p.pad -
                                                                    ImGui::GetFontSize()) * 0.5f
                                             : card.Max.y + 5.0f;
                    DrawTextEllipsified(dl, lx, labelY, it.name, availW,
                                        ColorOf(st.selected ? theme::kTextBright : theme::kText),
                                        0.5f);
                    if (!p.tile && anySub && !it.sub.empty()) {
                        SecondaryFontScope fs;
                        DrawTextEllipsified(dl, lx, card.Max.y + 23.0f, it.sub, availW,
                                            SecondaryTextColor(), 0.5f);
                    }
                }
                // 焦点描边最后画（盖住回调里的拖放高亮）；瓦片式选中即描边（2px）
                if (st.selected && (st.focused || p.tile))
                    dl->AddRect(ImVec2(card.Min.x - 1.0f, card.Min.y - 1.0f),
                                ImVec2(card.Max.x + 1.0f, card.Max.y + 1.0f),
                                ColorOf(theme::kAccent), 5.0f, 0, p.tile ? 2.0f : 1.5f);
            }
        }
        // ItemAdd 会把光标挪到各单元右下角——归位到本段末尾，供下一步做位置→行号换算
        ImGui::SetCursorPosY(clipper.StartPosY - base.y + (float)clipper.DisplayEnd * cellH);
    }
    // 尾部内距（滚到底时最后一行不贴边）
    ImGui::SetCursorPos(ImVec2(origin.x - p.indent - base.x, ImGui::GetCursorPosY() + p.indent));
    ImGui::Dummy(ImVec2(1.0f, 1.0f));
}

struct ListParams {
    const std::vector<ViewItem>* items = nullptr;
    const SelectionModel* sel = nullptr;
    SortState* sort = nullptr;       // 可空 = 表头不可点
    const char* headers[4] = {"Name", "Type", "Size", "Modified"}; // 本地化由调用方传入
    float colType = 84.0f, colSize = 88.0f, colTime = 104.0f;
    float rowH = 26.0f, headerH = 26.0f, indent = 8.0f;
    bool scrollToFocus = false;
    float colX[4] = {0, 0, 0, 0};    // 回填：名称 / 类型 / 大小 / 时间各列左边 x（屏幕坐标）
};

/// 列表各行的次级列文本（只对可见行生成——每帧最多几十行）
struct ListCells {
    std::string type, size, time;
};

/// 列表视图：钉住的表头（点名称 / 大小 / 修改时间排序）+ 整行单元。
/// cells = 次级列文本；icon = 名称前的 16px 字形（画进 r）；
/// row = 单元交互（返回 true = 名称列已自绘，如就地重命名的输入框）
template <class FCells, class FIcon, class FRow>
void List(ListParams& p, FCells&& cells, FIcon&& icon, FRow&& row) {
    const int total = p.items ? (int)p.items->size() : 0;
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    if (window->SkipItems) return;
    ImDrawList* dl = window->DrawList;
    ItemIdSet ids; // 本帧可见集 ID 硬唯一化（行 + 表头共用）
    const ImVec2 base = window->DC.CursorStartPos;

    // 列位置：内容区（不含滚动条）内、左右各留 indent
    const float x0 = window->WorkRect.Min.x + p.indent;
    const float x3 = window->WorkRect.Max.x - p.indent;
    const float xT = x3 - p.colTime, xS = xT - p.colSize, xY = xS - p.colType;
    p.colX[0] = x0;
    p.colX[1] = xY;
    p.colX[2] = xS;
    p.colX[3] = xT;
    const float hx[4] = {x0 + 32.0f, xY, xS, xT}; // 列文字起点（名称列让出图标位）
    const float aw[4] = {(xY - 16.0f) - hx[0], p.colType - 8.0f, p.colSize - 8.0f,
                         p.colTime - 8.0f};
    // 表头钉在内容区顶端（屏幕坐标）；行在其下滚动
    const ImRect hdr(ImVec2(x0, window->WorkRect.Min.y),
                     ImVec2(x3, window->WorkRect.Min.y + p.headerH));

    // ---- 行 ----
    // 行区起点 = 表头之下（窗口局部坐标：滚动量 + 表头高——CursorStartPos 已含滚动）
    const float availW = x3 - x0;
    if (total == 0 || !p.items) {
        ImGui::SetCursorPos(ImVec2(p.indent, window->Scroll.y + p.headerH));
        ImGui::Dummy(ImVec2(std::max(1.0f, availW), 1.0f));
    } else {
        ImGui::SetCursorPos(ImVec2(p.indent, window->Scroll.y + p.headerH + p.indent));
        ImGuiListClipper clipper;
        clipper.Begin(total, p.rowH);
        const float rowY0 = clipper.StartPosY;
        while (clipper.Step()) {
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                const ViewItem& it = (*p.items)[(size_t)i];
                // 命中矩形 = 行与「表头以下可视区」的交集（从表头底下滚出来的行不可点）
                const float y1 = rowY0 + (float)i * p.rowH, y2 = y1 + p.rowH;
                const float hy1 = std::max(y1, hdr.Max.y);
                const float hy2 = std::min(y2, window->WorkRect.Max.y);
                if (hy2 - hy1 < 1.0f) continue;
                const ImRect bb(ImVec2(x0, y1), ImVec2(x3, y2));
                const ImRect hit(ImVec2(x0, hy1), ImVec2(x3, hy2));
                // 同网格：完整 64 位键 + 同帧可见集撞车兜底（ItemIdSet）
                const ImGuiID id = ids.Make(window, it, i);
                ImGui::ItemAdd(hit, id, nullptr, ImGuiItemFlags_NoNav);
                CellState st;
                SetupCell(it, i, hit, id, p.sel, st);
                st.bb = bb; // 命中用交集，绘制带整行
                if (p.scrollToFocus && st.focused) ImGui::SetScrollHereY(0.35f);

                dl->AddRectFilled(bb.Min, bb.Max,
                                  ColorOf(st.selected ? theme::kSelectRow
                                             : st.hovered ? theme::kBgHover
                                                          : theme::kBgDeep),
                                  3.0f);
                const float cy = bb.Min.y + p.rowH * 0.5f;
                const float ty = bb.Min.y + (p.rowH - ImGui::GetFontSize()) * 0.5f;
                icon(it, ImRect(ImVec2(x0, cy - 8.0f), ImVec2(x0 + 16.0f, cy + 8.0f)));
                if (!row(st)) {
                    const float nx = x0 + 32.0f;
                    DrawTextEllipsified(
                        dl, nx, ty, it.name, (xY - 16.0f) - nx,
                        ColorOf(st.selected ? theme::kTextBright : theme::kText));
                }
                {
                    const ListCells c = cells(it);
                    SecondaryFontScope fs;
                    const float sy = bb.Min.y + (p.rowH - kFontSecondary) * 0.5f - 1.0f;
                    const ImU32 dim = SecondaryTextColor();
                    DrawTextEllipsified(dl, hx[1], sy, c.type, aw[1], dim, 0.0f);
                    DrawTextEllipsified(dl, hx[2], sy, c.size, aw[2], dim, 1.0f);
                    DrawTextEllipsified(dl, hx[3], sy, c.time, aw[3], dim, 1.0f);
                }
                if (st.selected && st.focused)
                    dl->AddRect(bb.Min, bb.Max, ColorOf(theme::kAccent), 3.0f, 0, 1.0f);
            }
            ImGui::SetCursorPosY(clipper.StartPosY - base.y +
                                 (float)clipper.DisplayEnd * p.rowH);
        }
        // 尾部：让最后一行能完整滚到表头之下
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + p.headerH);
        ImGui::Dummy(ImVec2(1.0f, 1.0f));
    }

    // ---- 表头最后画（盖住从下面滚出来的行）----
    dl->AddRectFilled(hdr.Min, hdr.Max, ImGui::GetColorU32(ImGuiCol_TableHeaderBg), 3.0f);
    const SortKey keys[4] = {SortKey::Name, SortKey::Name, SortKey::Size, SortKey::Modified};
    for (int c = 0; c < 4; ++c) {
        const ImRect hb(ImVec2(hx[c] - 4.0f, hdr.Min.y), ImVec2(hx[c] + aw[c], hdr.Max.y));
        const ImGuiID id = ids.MakeRaw(window, window->GetID(c + 100000), 100000 + c);
        ImGui::ItemAdd(hb, id, nullptr, ImGuiItemFlags_NoNav);
        const bool hover = c != 1 && ImGui::IsItemHovered();
        const bool active = p.sort && c != 1 && p.sort->key == keys[c];
        if (hover)
            dl->AddRectFilled(hb.Min, hb.Max, ImGui::GetColorU32(ImGuiCol_HeaderHovered), 3.0f);
        const float ty = hdr.Min.y + (p.headerH - kFontSecondary) * 0.5f - 1.0f;
        {
            SecondaryFontScope fs;
            DrawTextEllipsified(dl, hx[c], ty, p.headers[c], aw[c] - (active ? 14.0f : 0.0f),
                                ColorOf(theme::kText));
        }
        if (active) { // 排序箭头：升序向上、降序向下
            const float cxy = hdr.Min.y + p.headerH * 0.5f;
            const float ax = hx[c] + aw[c] - 9.0f;
            const float dir = p.sort->ascending ? -1.0f : 1.0f;
            dl->AddTriangleFilled(ImVec2(ax - 4.0f, cxy - 2.5f * dir),
                                  ImVec2(ax + 4.0f, cxy - 2.5f * dir),
                                  ImVec2(ax, cxy + 2.5f * dir), ColorOf(theme::kText));
        }
        if (p.sort && hover && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            p.sort->ClickHeader(keys[c]);
    }
}

} // namespace lemon::editor::av
