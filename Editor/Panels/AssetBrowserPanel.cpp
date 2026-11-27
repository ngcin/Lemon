// Lemon 编辑器 — AssetBrowser 面板（M4.4 → M11 重设计：ADR-024；规格 = docs/Plans/M11 批⓪ §4）
// 五区：① 导航条（树开关 · 后退 · 前进 · 上级 · 面包屑 · 搜索 · 类型▾ · 网格|列表）
//      ② 目录树（实盘目录枚举——空文件夹可见；单击即跳转）
//      ③ 内容区（共用内容视图 Tooling/AssetView：网格 / 列表 / 搜索结果 / 空状态）
//      表格预览区（选中 .tab 时，操作栏上方的通栏）
//      ④ 操作栏（左状态：N 项 · 已选 M · 体检红字；右：新建▾ · 导入… │ 重命名 · 删除）
// 数据源：AssetDatabase（GUID/.meta/manifest）+ AssetGpuCache 缩略图。
// 选择与键位：一个选择集（资产与文件夹可混选）+ 焦点项，换目录清选。键位由本面板自带
//（HandleKeys）——资源窗口整体 NoNavInputs，ImGui 的方向键条目导航在这里关闭，免两套
// 焦点打架。双击 = 资产主操作（建实体 / 开专用编辑器）；拖出 "LemonAsset" 载荷（面板间
// 约定）；拖到文件夹卡片 / 树节点 = 移动（Rename 通路：.meta 随行 → GUID 不变；按路径
// 引用的类型禁移）；右键 = 主操作 / 重命名（就地，只改文件名）/ 复制 GUID / 删除（文件夹
// 或多选弹确认）。
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>

#include "App/EditorApp.h"
#include "Assets/AnimEventRegistry.h" // kAnimEventTableRelPath（禁移契约路径）
#include "Audio/BakedClip.h" // 批①：tooltip Peek .baked 头
#include "Assets/AssetDatabase.h"
#include "Assets/TableAsset.h"
#include "Core/Log.h"
#include "EditorContext.h"
#include "Interaction/ViewportRenderer.h"
#include "Localization/Localization.h"
#include "Panels/BuiltInPanels.h"
#include "Tooling/AssetView.h"
#include "Tooling/Reveal.h"
#include "Tooling/TestHooks.h"
#include "Tooling/Theme.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "misc/cpp/imgui_stdlib.h"

namespace lemon::editor {
namespace fs = std::filesystem;

// ------------------------------------------------------------------ 布局 ----
struct AssetBrowserPanel::Metrics {
    float k = 1.0f;                 // UI 缩放（16px 字号 = 1）
    float navH = 36, actH = 36;     // 导航条 / 操作栏高
    float thumb = 72, pad = 8;      // 卡片缩略图边长 / 卡内距（卡 = thumb + 2 × pad）
    float pitchX = 96, labelH = 28; // 网格列距（列间恒留 8）/ 标签区高
    float indent = 12;              // 内容区内距
    float glyphType = 36, glyphFolder = 44; // 非精灵卡片：类型 / 文件夹字形边长
};

struct AssetBrowserPanel::Layout {
    Metrics m;
    ImRect outer;             // 面板体（不含标签栏）
    float midY = 0, midH = 0; // ② 树 | ③ 内容区 的顶边与高度
    float tableH = 0;         // 表格预览区高（0 = 不显示）
};
namespace {

constexpr uint8_t kFolderKind = 255; // AssetDragPayload::kind——文件夹（仅资源面板内部消费）

uint8_t KindOf(AssetType t) {
    switch (t) {
        case AssetType::Sprite: return 0;
        case AssetType::Prefab: return 1;
        case AssetType::Script: return 2;
        case AssetType::Clip: return 4;  // M5 批③（3 保留 generic）
        case AssetType::Table: return 5; // M6a 批②（暂无拖拽消费者）
        case AssetType::AnimSet: return 6; // M6a 批② T3c（Inspector AnimGraph 集槽）
        case AssetType::Controller: return 7; // T3d（Inspector AnimGraph 状态机槽）
        case AssetType::Rml: return 8;   // M6b 批③b（暂无拖拽消费者，③c 起 C# 装载）
        case AssetType::Rcss: return 9;  // M6b 批③b（文档 <link> 引用）
        case AssetType::Audio: return 10; // M6c 批①（试听预览；Inspector AudioSource 槽批② 消费）
        default: return 3;
    }
}

IconKind TypeIcon(AssetType t) {
    switch (t) {
        case AssetType::Sprite: return IconKind::AssetSprite;
        case AssetType::Prefab: return IconKind::AssetPrefab;
        case AssetType::Script: return IconKind::AssetScript;
        case AssetType::Clip: return IconKind::AssetClip;
        case AssetType::Table: return IconKind::AssetTable;
        case AssetType::AnimSet: return IconKind::AssetAnimSet;
        case AssetType::Controller: return IconKind::AssetController;
        case AssetType::Rml: return IconKind::AssetRml;
        case AssetType::Rcss: return IconKind::AssetRcss;
        case AssetType::Audio: return IconKind::AssetAudio;
        case AssetType::Font: return IconKind::AssetFont;
        case AssetType::Tileset: return IconKind::AssetTileset;
        default: return IconKind::AssetGeneric;
    }
}

ImVec4 TypeTint(AssetType t) {
    // 批③b UI 文档/样式 = 紫罗兰/品红（既有色板外新调，与 Prefab 蓝区分）
    static const ImVec4 kRmlTint{0.616f, 0.533f, 0.902f, 1.0f};
    static const ImVec4 kRcssTint{0.839f, 0.522f, 0.757f, 1.0f};
    static const ImVec4 kAudioTint{0.361f, 0.804f, 0.769f, 1.0f}; // 青 = 音频（批①）
    switch (t) {
        case AssetType::Prefab: return theme::kAccent;
        case AssetType::Script: return theme::kTextOk;
        case AssetType::Table: return theme::kTextWarn; // 琥珀 = 数据表（M6a 批②）
        case AssetType::AnimSet: return theme::kAccentDim; // 亮蓝灰 = 动画集（T3c）
        case AssetType::Rml: return kRmlTint;
        case AssetType::Rcss: return kRcssTint;
        case AssetType::Audio: return kAudioTint;
        default: return theme::kTextDim;
    }
}

// 类型下拉（ADR-024 D4：11 个小按钮收进下拉，补瓦片集 / 字体）
struct FilterType { AssetType type; const char* key; };
constexpr FilterType kFilterTypes[] = {
    {AssetType::Sprite, "assets.type.sprite"},     {AssetType::Clip, "assets.type.clip"},
    {AssetType::AnimSet, "assets.type.set"},       {AssetType::Prefab, "assets.type.prefab"},
    {AssetType::Table, "assets.type.table"},       {AssetType::Script, "assets.type.script"},
    {AssetType::Controller, "assets.type.controller"},
    {AssetType::Tileset, "assets.type.tileset"},   {AssetType::Rml, "assets.type.rml"},
    {AssetType::Rcss, "assets.type.rcss"},         {AssetType::Audio, "assets.type.audio"},
    {AssetType::Font, "assets.type.font"},
};

/// 类型过滤值（0 = 全部，n+1 = kFilterTypes 下标）→ 文案键
const char* TypeKey(int typeFilter) {
    if (typeFilter <= 0) return "assets.type.all";
    return kFilterTypes[std::min(typeFilter, (int)IM_ARRAYSIZE(kFilterTypes)) - 1].key;
}

/// 类型显示名（列表「类型」列）：下拉里有的取本地化名，其余回落引擎类型名
const char* TypeLabelOf(AssetType t) {
    for (const FilterType& f : kFilterTypes)
        if (f.type == t) return loc::tr(f.key);
    return AssetTypeName(t);
}

std::string_view LastSeg(std::string_view path) {
    const size_t s = path.find_last_of('/');
    return s == std::string_view::npos ? path : path.substr(s + 1);
}
std::string ParentOf(std::string_view path) {
    const size_t s = path.find_last_of('/');
    return s == std::string_view::npos ? std::string() : std::string(path.substr(0, s));
}
/// ASCII 大小写不敏感相等（对齐 macOS / Windows 默认文件系统）
bool EqualCI(std::string_view a, std::string_view b) {
    return a.size() == b.size() && av::ContainsCI(a, b);
}
/// path 在 dir 之下（严格）
bool Under(std::string_view path, std::string_view dir) {
    return dir.size() < path.size() && path.compare(0, dir.size(), dir) == 0 &&
           path[dir.size()] == '/';
}
/// dir 是否有直接子目录（目录表已按路径排序：二分找第一个 "dir/" 开头的项）
bool HasChildDir(const std::vector<std::string>& dirs, const std::string& dir) {
    const std::string prefix = dir + "/";
    const auto it = std::lower_bound(dirs.begin(), dirs.end(), prefix);
    return it != dirs.end() && it->compare(0, prefix.size(), prefix) == 0;
}

/// 按路径引用的资产（ADR-024 D9 禁移清单——M11 实现期钉板）：UI 文档 / 样式的文档名 =
/// 相对路径（RmlUi 热重载对账键）；脚本 = 编译根 Assets/Scripts；另有两张引擎按固定契约
/// 路径读取的表（EditorAppUiBridge.cpp / Engine/Entry/GameEntry.cpp 的 kTabPaths）。
/// 其余类型（精灵 / Prefab / 表 / 瓦片集 / 剪辑 / 集 / 状态机 / 音频 / 字体）走 GUID 引用
bool PathAddressed(const AssetEntry& e) {
    switch (e.type) {
        case AssetType::Rml:
        case AssetType::Rcss:
        case AssetType::Script: return true;
        default: break;
    }
    return EqualCI(e.relPath, "Assets/tables/locale.tab") ||
           EqualCI(e.relPath, std::string_view(assets::kAnimEventTableRelPath));
}

/// 有双击主操作的类型 → 文案键（右键首项 = 同一动作）；无 = nullptr
const char* PrimaryActionKey(AssetType t) {
    switch (t) {
        case AssetType::Sprite: return "assets.primary.sprite";
        case AssetType::Clip: return "assets.primary.clip";
        case AssetType::AnimSet: return "assets.primary.set";
        case AssetType::Table: return "assets.primary.table";
        case AssetType::Controller: return "assets.primary.controller";
        case AssetType::Tileset: return "assets.primary.tileset";
        case AssetType::Rml: return "assets.primary.rml";
        case AssetType::Audio: return "assets.primary.audio";
        default: return nullptr;
    }
}

/// 导航条里的文字链接（面包屑段）：画字 + 可点矩形（NoNav）+ 悬停下划线。位置全由调用方
/// 钉死（不走布局），段间零间距。返回是否点到
bool NavLink(const char* text, float x, float y, float h, ImU32 col, const char* idStr,
             const char* hook) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float tw = ImGui::CalcTextSize(text).x;
    const ImRect bb(ImVec2(x - 4.0f, y), ImVec2(x + tw + 4.0f, y + h));
    if (!ImGui::ItemAdd(bb, ImGui::GetID(idStr), nullptr, ImGuiItemFlags_NoNav)) return false;
    const bool hover = ImGui::IsItemHovered();
    dl->AddText(ImVec2(x, y + (h - ImGui::GetFontSize()) * 0.5f), col, text);
    if (hover)
        dl->AddLine(ImVec2(x, bb.Max.y - 1.0f), ImVec2(x + tw, bb.Max.y - 1.0f), col, 1.0f);
    if (hook) testhooks::Stash(hook, bb.Min, bb.Max);
    return hover && ImGui::IsItemClicked(ImGuiMouseButton_Left);
}

/// 目录在树里的路径（相对根视图）：Assets/ 前缀不占一层——根 = 资源
std::string_view TreePath(const std::string& d) {
    return d.rfind("Assets/", 0) == 0 ? std::string_view(d).substr(7) : std::string_view(d);
}

/// 目录的层级序：按树路径逐段名称自然序（= 内容视图的排序口径），祖先在前
bool DirPathLess(const std::string& a, const std::string& b) {
    const std::string_view ta = TreePath(a), tb = TreePath(b);
    size_t ia = 0, ib = 0;
    for (;;) {
        const size_t ea = ta.find('/', ia), eb = tb.find('/', ib);
        const std::string_view sa(ta.data() + ia,
                                  (ea == std::string_view::npos ? ta.size() : ea) - ia);
        const std::string_view sb(tb.data() + ib,
                                  (eb == std::string_view::npos ? tb.size() : eb) - ib);
        if (sa.empty() || sb.empty()) return !sa.empty() ? false : !sb.empty();
        if (sa != sb) return av::NaturalLess(sa, sb);
        ia = ea == std::string_view::npos ? ta.size() : ea + 1;
        ib = eb == std::string_view::npos ? tb.size() : eb + 1;
    }
}

/// 目录在树里的父目录（"" = 根）：Assets 的直接子目录挂在根下
std::string TreeParent(const std::string& d) {
    const size_t pos = d.rfind('/');
    if (pos == std::string::npos) return std::string();
    const std::string parent = d.substr(0, pos);
    return parent == "Assets" ? std::string() : parent;
}

/// MenuItem / BeginMenu + 测试矩形登记（键 = "menu." + hook）：菜单项是弹层里的瞬时
/// 控件，冒烟驱动只能在下一帧读到矩形——同 NavLink 的登记口径
bool MenuItemHooked(const char* label, bool enabled, const char* hook) {
    const bool hit = ImGui::MenuItem(label, nullptr, false, enabled);
    if (testhooks::Enabled())
        testhooks::Stash(("menu." + std::string(hook)).c_str(), ImGui::GetItemRectMin(),
                         ImGui::GetItemRectMax());
    return hit;
}
bool BeginMenuHooked(const char* label, const char* hook) {
    const bool open = ImGui::BeginMenu(label);
    if (testhooks::Enabled())
        testhooks::Stash(("menu." + std::string(hook)).c_str(), ImGui::GetItemRectMin(),
                         ImGui::GetItemRectMax());
    return open;
}
} // namespace

// 三档密度（ADR-024 §4.8 矮面板）：各档都保证「导航条 + 一排完整卡片 + 操作栏」放得下
// ——常规 212px+；紧凑 160px+（本机 957×201 停靠位）；极矮 130px+（默认布局的中下停靠位
// 只有 ~131px，卡片再小一号）；再矮则内容区滚动
AssetBrowserPanel::Metrics AssetBrowserPanel::MetricsFor(float bodyH) {
    Metrics m;
    m.k = ImGui::GetFontSize() / 16.0f;
    const float k = m.k;
    if (bodyH >= 212.0f * k) {
        m.navH = 36 * k, m.actH = 36 * k, m.thumb = 72 * k, m.pad = 8 * k, m.pitchX = 96 * k;
        m.labelH = 28 * k, m.indent = 12 * k, m.glyphType = 36 * k, m.glyphFolder = 44 * k;
    } else if (bodyH >= 160.0f * k) {
        m.navH = 28 * k, m.actH = 28 * k, m.thumb = 60 * k, m.pad = 4 * k, m.pitchX = 76 * k;
        m.labelH = 24 * k, m.indent = 6 * k, m.glyphType = 30 * k, m.glyphFolder = 36 * k;
    } else {
        m.navH = 28 * k, m.actH = 26 * k, m.thumb = 40 * k, m.pad = 4 * k, m.pitchX = 56 * k;
        m.labelH = 22 * k, m.indent = 3 * k, m.glyphType = 26 * k, m.glyphFolder = 28 * k;
    }
    return m;
}

// ================================================================ 主流程 ====
void AssetBrowserPanel::OnGui(EditorApp& app) {
    using lemon::editor::loc::tr;
    keysFocused_ = false; // 先清（Begin 失败 / 窗口不绘制时不吃键——防陈旧 true 卡全局）
    bool winOpen = true;
    // ### 后段钉窗口身份：标题随语言切换，停靠/ini 持久化不漂移。NoNavInputs：键位由本
    // 面板自带（方向键 = 移动焦点项），ImGui 的条目导航在整个资源窗口关闭——否则按方向键
    // 会把导航光标落到导航条的按钮上。检索框 / 就地重命名靠 SetKeyboardFocusHere 聚焦，
    // 不依赖条目导航（实测 navId 恒 0，输入框照常收键）
    const std::string title = std::string(tr("panel.assets")) + "###" + Name();
    // 窗口零内边距：五区通栏贴边（导航条 / 树 / 内容 / 操作栏从面板体边缘起），子窗口自带
    // 内距。不这么做的话按外缘定位的光标会超出 WorkRect——ImGui 判为「用 SetCursorPos
    // 撑大窗口」报错
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    const bool in =
        ImGui::Begin(title.c_str(), &winOpen,
                     ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoNavInputs);
    ImGui::PopStyleVar();
    if (!in) {
        ImGui::End();
        if (!winOpen) app.ClosePanel(Name()); // × 关闭（T3b-8）
        return;
    }
    if (!winOpen) app.ClosePanel(Name());
    AssetDatabase& db = app.Ctx().Assets();

    Layout L;
    // 面板体 = InnerRect：停靠窗口的 Rect() 含顶部标签栏（TitleBarHeight），五区要从标签栏
    // 下方起——按 Rect() 排的话导航条会被标签栏盖住、树/内容子窗口压掉导航条的下半截
    //（面包屑点不中）。InnerRect 不含滚动条；本面板内容不溢出，不会出滚动条
    L.outer = ImGui::GetCurrentWindow()->InnerRect;
    L.m = MetricsFor(L.outer.GetHeight());
    const float k = L.m.k;
    mutated_ = false;
    cellClicked_ = false;
    dropHoverDir_.clear();
    dropState_ = 0;

    RebuildItems(db);

    // ---- 纵向切分：导航条 / 中段（树 | 内容）/ 表格预览区 / 操作栏 ----
    const float freeH = std::max(0.0f, L.outer.GetHeight() - L.m.navH - L.m.actH);
    L.midY = L.outer.Min.y + L.m.navH;
    L.tableH = 0.0f;
    const AssetEntry* tableSel = SoleTable(db);
    if (tableSel && tableSel->missing) tableSel = nullptr;
    if (tableSel) {
        // 行为与尺寸规则不变（按面板高比例化、最少 12 行）；只加一条——预览区最多占中段
        // 可用高的 60%，矮面板里不饿死导航与内容区（大编辑面走「放大编辑」）
        const float pad = ImGui::GetStyle().WindowPadding.y * 2.0f + 4.0f * k;
        const float collapsedH = ImGui::GetFrameHeight() + pad; // 折叠态只留表头行
        if (tableOpen_) {
            const float want = std::clamp(
                freeH * 0.42f, ImGui::GetTextLineHeightWithSpacing() * 12.0f + 60.0f * k + pad,
                520.0f * k);
            L.tableH = std::clamp(want, collapsedH, std::max(collapsedH, freeH * 0.6f));
        } else {
            L.tableH = std::min(collapsedH, freeH);
        }
    }
    L.midH = std::max(1.0f, L.outer.GetHeight() - L.m.navH - L.m.actH - L.tableH);

    DrawNavBar(app, L);

    // ---- ② 树 | 分隔条 | ③ 内容区（通栏贴边：子窗口从面板体左缘起）----
    const float maxTree =
        std::max(120.0f * k, std::min(320.0f * k, L.outer.GetWidth() - 260.0f * k));
    const bool withTree = treeShown_ && L.outer.GetWidth() > 380.0f * k;
    float x = L.outer.Min.x;
    if (withTree) {
        treeW_ = std::clamp(treeW_, 120.0f * k, maxTree);
        DrawTree(app, L, x, treeW_);
        x += treeW_;
        // 分隔条：拖动改树宽
        const float spW = 5.0f * k;
        ImGui::SetCursorScreenPos(ImVec2(x, L.midY));
        ImGui::InvisibleButton("##treeSplit", ImVec2(spW, L.midH), ImGuiButtonFlags_NoNavFocus);
        const bool splitHover = ImGui::IsItemHovered(), splitActive = ImGui::IsItemActive();
        const float lx = x + spW * 0.5f;
        ImGui::GetWindowDrawList()->AddRectFilled(
            ImVec2(lx - 0.5f * k, L.midY), ImVec2(lx + 0.5f * k, L.midY + L.midH),
            av::ColorOf(splitActive ? theme::kAccent : theme::kBorder));
        if (splitHover) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        if (splitActive)
            treeW_ = std::clamp(ImGui::GetIO().MousePos.x - L.outer.Min.x + spW * 0.5f,
                                120.0f * k, maxTree);
        x += spW;
    }
    DrawContent(app, L, x, L.outer.Max.x - x);

    // ---- 表格预览区（内容区下方、操作栏上方的通栏；行为不变）----
    if (L.tableH > 0.0f && tableSel) {
        ImGui::SetCursorScreenPos(ImVec2(L.outer.Min.x, L.midY + L.midH));
        const bool in = ImGui::BeginChild("tableArea", ImVec2(L.outer.GetWidth(), L.tableH),
                                          ImGuiChildFlags_Borders, ImGuiWindowFlags_NoNavInputs);
        if (in) DrawTableArea(app, *tableSel);
        ImGui::EndChild();
    }

    DrawActionBar(app, L);
    HandleKeys(app);

    // ---- 删除确认模态（ADR-024 D10：文件夹 / 多选弹确认，写明数量与后果）----
    const std::string delId = std::string(tr("assets.del.title")) + "###AssetDelete";
    if (deleteOpen_) ImGui::OpenPopup(delId.c_str());
    if (ImGui::BeginPopupModal(delId.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (pendingDelete_.empty()) {
            deleteOpen_ = false;
            ImGui::CloseCurrentPopup();
        } else {
            size_t folders = 0, assetsInSelection = 0; // 悬空引用警示只对「里面有资产」说
            for (const av::ViewItem& it : pendingDelete_) {
                if (!it.isDir) {
                    ++assetsInSelection;
                    continue;
                }
                ++folders;
                assetsInSelection += db.CountUnder(it.path);
            }
            if (pendingDelete_.size() == 1 && folders == 1) {
                const av::ViewItem& f = pendingDelete_[0];
                ImGui::TextUnformatted(
                    (assetsInSelection > 0
                         ? loc::trFmt("assets.del.folder_fmt",
                                      {f.name, std::to_string(assetsInSelection)})
                         : loc::trFmt("assets.del.folder_empty_fmt", {f.name}))
                        .c_str());
            } else {
                ImGui::TextUnformatted(
                    loc::trFmt("assets.del.multi_fmt", {std::to_string(pendingDelete_.size())})
                        .c_str());
            }
            if (assetsInSelection > 0) {
                ImGui::PushStyleColor(ImGuiCol_Text, theme::kTextWarn);
                ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + 420.0f * k);
                ImGui::TextUnformatted(tr("assets.del.warn"));
                ImGui::PopTextWrapPos();
                ImGui::PopStyleColor();
            }
            ImGui::Separator();
            const bool cancel = ImGui::Button(tr("common.cancel"), ImVec2(110.0f * k, 0));
            testhooks::Stash("menu.del.cancel", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
            if (cancel || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
                deleteOpen_ = false;
                pendingDelete_.clear();
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            const bool confirm = ImGui::Button(tr("common.delete"), ImVec2(110.0f * k, 0));
            testhooks::Stash("menu.del.confirm", ImGui::GetItemRectMin(),
                             ImGui::GetItemRectMax());
            if (confirm) {
                DoDelete(app);
                deleteOpen_ = false;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
    }

    // 音频参数模态（M7c 批②）：loop/preload + 听感覆写三件——覆写勾选关 = 继承
    // 全局（Audio Mixer 试验台/内置默认）。提交 = SetAudioImporter（读改写原子）
    // + 主动 Rescan（#8 同款 modified 语义 → 后台重烤）；生效 = 下次进 Play
    //（clip 注册期消费，当前局快照不变——表资产同口径）
    const char* audioId = tr("assets.audio.title"); // OpenPopup/BeginPopupModal 同帧同串
    if (audioFxGuid_) ImGui::OpenPopup(audioId);
    if (ImGui::BeginPopupModal(audioId, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        const AssetEntry* ae = db.FindByGuid(audioFxGuid_);
        if (!ae || ae->missing || ae->type != AssetType::Audio) { // 条目被删/类型漂移
            audioFxGuid_ = 0;
            ImGui::CloseCurrentPopup();
        } else {
            ImGui::TextUnformatted(ae->FileName().c_str());
            ImGui::TextDisabled("%s", tr("assets.audio.loop_hint"));
            ImGui::Separator();
            ImGui::DragFloat(tr("assets.audio.loop_start"), &afxLoopStart_, 0.01f, 0.0f, 600.0f,
                             "%.2f");
            ImGui::DragFloat(tr("assets.audio.loop_end"), &afxLoopEnd_, 0.01f, 0.0f, 600.0f,
                             "%.2f");
            if (afxLoopEnd_ < afxLoopStart_) afxLoopEnd_ = afxLoopStart_;
            ImGui::Checkbox(tr("assets.audio.preload"), &afxPreload_);
            ImGui::Separator();
            ImGui::TextDisabled("%s", tr("assets.audio.fx_header"));
            ImGui::Checkbox(tr("assets.audio.retrigger"), &afxCdOn_);
            if (afxCdOn_) {
                ImGui::Indent();
                ImGui::DragFloat(tr("assets.audio.min_interval"), &afxCd_, 0.001f, 0.0f, 4.0f,
                                 tr("assets.audio.min_interval_fmt"));
                ImGui::Unindent();
            }
            ImGui::Checkbox(tr("assets.audio.voice_cap"), &afxCapOn_);
            if (afxCapOn_) {
                ImGui::Indent();
                ImGui::DragInt(tr("assets.audio.max_voices"), &afxCap_, 1, 1, 64);
                ImGui::Unindent();
            }
            ImGui::Checkbox(tr("assets.audio.pitch_jitter"), &afxJitOn_);
            if (afxJitOn_) {
                ImGui::Indent();
                ImGui::DragFloat(tr("assets.audio.jitter_range"), &afxJit_, 0.001f, 0.0f, 0.25f,
                                 tr("assets.audio.jitter_range_fmt"));
                ImGui::Unindent();
            }
            if (ImGui::Button(tr("common.ok"), ImVec2(120, 0))) {
                audio::ClipFx fx;
                fx.retriggerCdSec = afxCdOn_ ? afxCd_ : -1.0f;
                fx.voiceCap = afxCapOn_ ? afxCap_ : 0;
                fx.pitchJitter = afxJitOn_ ? afxJit_ : -1.0f;
                if (AssetEntry* target = db.FindByGuid(audioFxGuid_)) {
                    if (db.SetAudioImporter(*target, afxLoopStart_, afxLoopEnd_, afxPreload_, fx))
                        app.RescanAssets();
                    else
                        LEMON_WARN("音频参数写入失败（见红字）：%s", target->relPath.c_str());
                }
                audioFxGuid_ = 0;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button(tr("common.cancel"), ImVec2(120, 0)) ||
                ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
                audioFxGuid_ = 0;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
    }

    // 收尾占位项：五区都是按外缘定位摆的，帧末光标停在操作栏底边（= 面板底边）——
    // ImGui 要求 SetCursorPos 之后至少跟一个项把 CursorMaxPos 撑到光标处，否则报
    //「用 SetCursorPos 撑大窗口」
    ImGui::Dummy(ImVec2(0.0f, 0.0f));
    // 键仲裁（上一帧值；EditorApp 快捷键先行一帧）
    keysFocused_ = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
    ImGui::End();

    // 浮动表格编辑器（主面板窗口作用域之外；按需工具窗）
    if (tableWinOpen_) DrawTableEditorWindow(app);
}

// ================================================================ 条目表 ====
void AssetBrowserPanel::RebuildItems(const AssetDatabase& db) {
    if (cacheEpoch_ == db.DataEpoch() && cacheDir_ == currentDir_ && cacheFilter_ == filter_ &&
        cacheType_ == typeFilter_ && cacheSortKey_ == sort_.key &&
        cacheSortAsc_ == sort_.ascending && cacheView_ == view_)
        return;
    cacheEpoch_ = db.DataEpoch(), cacheDir_ = currentDir_, cacheFilter_ = filter_,
    cacheType_ = typeFilter_, cacheSortKey_ = sort_.key, cacheSortAsc_ = sort_.ascending,
    cacheView_ = view_;
    items_.clear();
    const bool searching = !filter_.empty();
    // 条目所在目录（"" = 根视图 → Assets/ 直下）；搜索范围同此，根视图 = 全库
    const std::string scope = currentDir_.empty() ? std::string("Assets") : currentDir_;
    // 相对范围目录的子路径（搜索结果名称下的灰字）：根视图里 Assets/ 前缀不显示，顶层
    // 同级目录（Prefabs/ 等）保留全路径
    const auto subOf = [this, &scope](const std::string& dir) -> std::string {
        if (currentDir_.empty())
            return dir.rfind("Assets/", 0) == 0 ? dir.substr(7) : (dir == "Assets" ? std::string() : dir);
        return dir == scope ? std::string() : dir.substr(scope.size() + 1);
    };

    // ---- 文件夹（恒在前）：普通视图 = 当前目录直下；搜索态 = 范围内名字命中的各级目录 ----
    for (const std::string& d : db.Directories()) {
        if (d.empty() || d == "Assets") continue; // Assets = 根视图本身，其子目录直接挂根下
        av::ViewItem it;
        it.isDir = true, it.key = av::PathKey(d), it.path = d;
        if (searching) {
            if (!currentDir_.empty() && !Under(d, scope)) continue;
            if (!av::ContainsCI(LastSeg(d), filter_)) continue;
            it.name.assign(LastSeg(d));
            it.sub = subOf(ParentOf(d));
        } else if (currentDir_.empty()) {
            // 根视图：Assets/ 直下子目录 + 顶层同级目录（06 §1：Prefabs/ 等）
            const bool underAssets = d.rfind("Assets/", 0) == 0;
            if (underAssets ? d.find('/', 7) != std::string::npos
                            : d.find('/') != std::string::npos)
                continue;
            it.name.assign(underAssets ? d.substr(7) : d);
        } else {
            if (!Under(d, scope) || d.find('/', scope.size() + 1) != std::string::npos) continue;
            it.name.assign(d.substr(scope.size() + 1));
        }
        items_.push_back(std::move(it));
    }

    // ---- 资产：普通视图 = 当前目录直下；搜索态 = 范围内递归（ADR-024 D5）----
    const bool noFilter = typeFilter_ <= 0;
    const AssetType want =
        noFilter ? AssetType::Generic
                 : kFilterTypes[std::min(typeFilter_, (int)IM_ARRAYSIZE(kFilterTypes)) - 1].type;
    const auto passType = [&](const AssetEntry& e) { return noFilter || e.type == want; };
    const auto pushEntry = [&](const AssetEntry& e) {
        av::ViewItem it;
        it.key = e.guid, it.name = e.FileName(), it.path = e.relPath, it.type = e.type;
        if (searching) it.sub = subOf(e.Dir());
        items_.push_back(std::move(it));
    };
    if (searching) {
        for (const AssetEntry& e : db.Entries()) {
            if (e.missing || !passType(e)) continue;
            if (!av::ContainsCI(e.FileName(), filter_)) continue;
            if (!currentDir_.empty() && !Under(e.relPath, scope)) continue;
            pushEntry(e);
        }
    } else {
        for (const AssetEntry* p : db.EntriesInDir(scope))
            if (!p->missing && passType(*p)) pushEntry(*p);
    }
    // 列表的「大小 / 修改时间」两列取盘：只在列表视图、只在本条目表重建时
    if (view_ == View::List) {
        const std::string& root = db.ProjectRoot();
        for (av::ViewItem& it : items_) {
            if (it.isDir) continue;
            std::error_code ec;
            const fs::path abs = fs::path(root) / fs::path(it.path);
            it.size = fs::file_size(abs, ec);
            if (ec) it.size = 0;
            const auto ft = fs::last_write_time(abs, ec);
            if (!ec) it.mtime = av::FileClockToUnix(ft);
        }
    }
    av::SortItems(items_, sort_);
    order_.resize(items_.size());
    for (size_t i = 0; i < items_.size(); ++i) order_[i] = items_[i].key;
    sel_.RetainOnly(order_);
    if (renamingKey_ != 0 && !FindItem(renamingKey_)) CloseRename();
}

const av::ViewItem* AssetBrowserPanel::FindItem(uint64_t key) const {
    for (const av::ViewItem& it : items_)
        if (it.key == key) return &it;
    return nullptr;
}

std::string AssetBrowserPanel::DestDir() const {
    return currentDir_.empty() ? std::string("Assets") : currentDir_;
}

std::string AssetBrowserPanel::DirName(const std::string& dir) const {
    return dir.empty() ? std::string(loc::tr("assets.crumb_root")) : std::string(LastSeg(dir));
}

const AssetEntry* AssetBrowserPanel::SoleTable(const AssetDatabase& db) const {
    if (sel_.Count() != 1) return nullptr;
    const av::ViewItem* it = FindItem(sel_.Sole());
    if (!it || it->isDir) return nullptr;
    const AssetEntry* e = db.FindByGuid(it->key);
    return e && !e->missing && e->type == AssetType::Table ? e : nullptr;
}

void AssetBrowserPanel::SetNotice(std::string text, bool error) {
    notice_ = std::move(text);
    noticeErr_ = error;
    noticeUntil_ = ImGui::GetTime() + (error ? 8.0f : 4.0f);
}

// ================================================================ ① 导航条 ====
void AssetBrowserPanel::DrawNavBar(EditorApp& app, const Layout& L) {
    using lemon::editor::loc::tr;
    const float k = L.m.k;
    const ImRect& outer = L.outer;
    av::BeginBar(L.m.navH, true);
    const float y = ImGui::GetCursorScreenPos().y;
    const float h = ImGui::GetFrameHeight();
    const auto at = [y](float x) { ImGui::SetCursorScreenPos(ImVec2(x, y)); };
    const float fpY = ImGui::GetStyle().FramePadding.y;
    const ImVec2 is(16.0f * k, 16.0f * k);
    const float ib = 24.0f * k; // 图标钮边长（16 图标 + 两侧 4）
    // 图标钮纵向内距：条内控件高 − 16 = 上下各一半（条内 FramePadding.y 是给 16px 文字
    // 钮算的，直接套到图标钮上会比条还高）
    const float fpIcon = std::max(0.0f, (h - is.y) * 0.5f);

    // ---- 左：树开关 · 后退 · 前进 · 上级 ----
    float x = outer.Min.x + 6.0f * k;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f * k, fpIcon));
    at(x);
    if (av::ToolIconButton(app, IconKind::Sidebar, "##treeToggle", treeShown_, true,
                           tr("assets.nav.tree"), "nav.tree", false, is))
        treeShown_ = !treeShown_;
    x += ib + 4.0f * k;
    at(x);
    if (av::ToolIconButton(app, IconKind::Back, "##navBack", false, !back_.empty(),
                           tr("assets.nav.back"), "nav.back", false, is))
        GoBack();
    x += ib + 2.0f * k;
    at(x);
    if (av::ToolIconButton(app, IconKind::Back, "##navFwd", false, !fwd_.empty(),
                           tr("assets.nav.forward"), "nav.forward", true, is))
        GoForward();
    x += ib + 2.0f * k;
    at(x);
    if (av::ToolIconButton(app, IconKind::UpDir, "##navUp", false, !currentDir_.empty(),
                           tr("assets.nav.up"), "nav.up", false, is))
        GoUp();
    ImGui::PopStyleVar();
    const float crumbsX = x + ib + 18.0f * k;

    // ---- 右侧定宽件：网格|列表 · 类型▾ ----
    float r = outer.Max.x - 6.0f * k;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f * k, fpIcon));
    at(r - ib);
    if (av::ToolIconButton(app, IconKind::ListView, "##viewList", view_ == View::List, true,
                           tr("assets.view.list"), "view.list", false, is))
        view_ = View::List;
    r -= ib + 2.0f * k;
    at(r - ib);
    if (av::ToolIconButton(app, IconKind::ViewGrid, "##viewGrid", view_ == View::Grid, true,
                           tr("assets.view.grid"), "view.grid", false, is))
        view_ = View::Grid;
    r -= ib + 8.0f * k;
    ImGui::PopStyleVar();

    const float typeW = 96.0f * k;
    r -= typeW;
    at(r);
    if (typeFilter_ != 0) ImGui::PushStyleColor(ImGuiCol_Button, theme::kAccentDim);
    const bool typeClicked = av::ToolButton(app, tr(TypeKey(typeFilter_)), true, "nav.type",
                                            IconKind::Count, true, typeW);
    if (typeFilter_ != 0) ImGui::PopStyleColor();
    if (typeClicked) ImGui::OpenPopup("type_menu");
    if (ImGui::BeginPopup("type_menu")) {
        const auto item = [this](int value) {
            const char* key = TypeKey(value);
            if (ImGui::MenuItem(tr(key), nullptr, typeFilter_ == value)) {
                typeFilter_ = value;
                scrollToTop_ = true;
            }
            if (testhooks::Enabled()) { // 钩子名 = type.<后缀>（type.all / type.sprite …）
                const std::string hook = std::string("type.") + (key + 12);
                testhooks::Stash(hook.c_str(), ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
            }
        };
        item(0);
        for (int i = 0; i < (int)IM_ARRAYSIZE(kFilterTypes); ++i) item(i + 1);
        ImGui::EndPopup();
    }

    // ---- 面包屑：语义与钩子名沿用现状（crumbAssets / crumbAssets.<rel>）。先量宽：放不下
    //      时中段折叠成「…」（悬停片刻或点击 → 列出被折叠的段）----
    struct Seg { std::string label, rel, target; };
    std::vector<Seg> segs;
    segs.push_back({tr("assets.crumb_root"), std::string(), std::string()});
    if (!currentDir_.empty()) {
        size_t start = 0;
        while (start < currentDir_.size()) {
            const size_t pos = currentDir_.find('/', start);
            const size_t end = pos == std::string::npos ? currentDir_.size() : pos;
            const std::string part = currentDir_.substr(start, end - start);
            const bool rootSeg = start == 0 && part == "Assets"; // 根「资源」= Assets 本身
            start = end + 1;
            if (part.empty() || rootSeg) continue; // 根不单列段；连续/尾随斜杠防御
            const std::string target = currentDir_.substr(0, end); // 真实目录
            segs.push_back({part, target.rfind("Assets/", 0) == 0 ? target.substr(7) : target,
                            target});
        }
    }
    const float sepAdv = 14.0f * k;
    std::vector<float> widths(segs.size());
    float fullW = 0.0f;
    for (size_t i = 0; i < segs.size(); ++i) {
        widths[i] = ImGui::CalcTextSize(segs[i].label.c_str()).x;
        fullW += widths[i] + (i + 1 < segs.size() ? sepAdv : 0.0f);
    }
    const float dotsW = ImGui::CalcTextSize("…").x;
    const bool canCollapse = segs.size() >= 3;
    // 搜索框最窄 96：面包屑可用宽 = 右侧控件左边 − 间距 − 搜索最窄 − 面包屑起点
    const float crumbAvail = r - 8.0f * k - 96.0f * k - crumbsX;
    const bool collapsed = canCollapse && fullW > crumbAvail;

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float textY = y + (h - ImGui::GetFontSize()) * 0.5f;
    const ImU32 linkCol = av::ColorOf(theme::kAccent);
    float cx = crumbsX;
    const auto drawLink = [&](size_t i) {
        const Seg& s = segs[i];
        const std::string id = "crumb." + s.rel;
        const std::string hook =
            s.rel.empty() ? std::string("crumbAssets") : "crumbAssets." + s.rel;
        const bool clicked = NavLink(s.label.c_str(), cx, y, h, linkCol, id.c_str(), hook.c_str());
        cx += widths[i];
        if (clicked) NavigateTo(s.target);
    };
    const auto drawSep = [&]() {
        dl->AddText(ImVec2(cx, textY), av::SecondaryTextColor(), "/");
        cx += sepAdv;
    };
    const auto drawCurrent = [&](size_t i) {
        dl->AddText(ImVec2(cx, textY), av::ColorOf(theme::kTextBright), segs[i].label.c_str());
        cx += widths[i];
    };
    bool openMore = false;
    ImRect moreRect;
    if (collapsed) {
        drawLink(0);
        drawSep();
        moreRect = ImRect(ImVec2(cx - 4.0f * k, y), ImVec2(cx + dotsW + 6.0f * k, y + h));
        const bool ok =
            ImGui::ItemAdd(moreRect, ImGui::GetID("crumb.more"), nullptr, ImGuiItemFlags_NoNav);
        const bool hover = ok && ImGui::IsItemHovered();
        dl->AddText(ImVec2(cx, textY), linkCol, "…");
        if (hover)
            dl->AddLine(ImVec2(cx, moreRect.Max.y - 1.0f), ImVec2(cx + dotsW, moreRect.Max.y - 1.0f),
                        linkCol, 1.0f);
        if (testhooks::Enabled()) testhooks::Stash("crumbAssets.more", moreRect.Min, moreRect.Max);
        openMore = hover && (ImGui::IsItemClicked(ImGuiMouseButton_Left) ||
                             ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal));
        cx += dotsW;
        drawSep();
        drawCurrent(segs.size() - 1);
    } else {
        for (size_t i = 0; i + 1 < segs.size(); ++i) {
            drawLink(i);
            drawSep();
        }
        drawCurrent(segs.size() - 1);
    }
    if (openMore) {
        ImGui::SetNextWindowPos(ImVec2(moreRect.Min.x, moreRect.Max.y), ImGuiCond_Appearing);
        ImGui::OpenPopup("crumb_more");
    }
    if (ImGui::BeginPopup("crumb_more")) {
        for (size_t i = 1; i + 1 < segs.size(); ++i)
            if (ImGui::MenuItem(segs[i].label.c_str())) NavigateTo(segs[i].target);
        ImGui::EndPopup();
    }

    // ---- 搜索（弹性 96–220：面包屑与右侧控件优先，窄面板里先收缩；Ctrl/Cmd+F 聚焦）----
    r -= 8.0f * k; // 与类型下拉留 8px
    const float sw = std::clamp(r - cx - 12.0f * k, 96.0f * k, 220.0f * k);
    r -= sw;
    at(r);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(26.0f * k, fpY));
    if (focusSearchNext_) {
        ImGui::SetKeyboardFocusHere();
        focusSearchNext_ = false;
    }
    ImGui::SetNextItemWidth(sw);
    ImGui::InputTextWithHint("##search", tr("assets.search_hint"), &filter_);
    const bool searchActive = ImGui::IsItemActive();
    ImGui::PopStyleVar();
    const ImVec2 sp = ImGui::GetItemRectMin(), ss = ImGui::GetItemRectSize();
    testhooks::Stash("search", sp, ImVec2(sp.x + ss.x, sp.y + ss.y));
    av::DrawIconAt(app, IconKind::Search, ImVec2(sp.x + 15.0f * k, sp.y + ss.y * 0.5f),
                   16.0f * k, av::SecondaryTextColor());
    if (!filter_.empty()) { // ✕ 清空
        ImGui::SetCursorScreenPos(ImVec2(sp.x + ss.x - 22.0f * k, sp.y + (ss.y - 16.0f * k) * 0.5f));
        const bool clear = ImGui::InvisibleButton(
            "##searchClear", ImVec2(16.0f * k, 16.0f * k), ImGuiButtonFlags_NoNavFocus);
        const ImVec2 cp = ImGui::GetItemRectMin();
        const float c = 4.0f * k;
        const ImVec2 cc(cp.x + 8.0f * k, cp.y + 8.0f * k);
        const ImU32 xCol = av::ColorOf(theme::kText);
        dl->AddLine(ImVec2(cc.x - c, cc.y - c), ImVec2(cc.x + c, cc.y + c), xCol, 1.5f * k);
        dl->AddLine(ImVec2(cc.x + c, cc.y - c), ImVec2(cc.x - c, cc.y + c), xCol, 1.5f * k);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("assets.search_clear"));
        testhooks::Stash("search.clear", cp, ImGui::GetItemRectMax());
        if (clear) filter_.clear();
    }
    // Esc 退出搜索：InputText 自己吃 Esc（还原文本并失焦）——失焦那一帧把搜索词清掉
    // InputText 吃 Esc 的同一帧就失焦——落点是「上一帧在输、本帧已失焦」且本帧按着 Esc
    if (!searchActive && searchWasActive_ && ImGui::IsKeyPressed(ImGuiKey_Escape, false))
        filter_.clear();
    searchWasActive_ = searchActive;
    av::EndBar();
}

// ================================================================ ② 目录树 ====
// 层级语义（ADR-024 §4.2）：树根 = 面包屑根「资源」；Assets 的子目录与顶层同级目录
//（Prefabs/ 等）在根下并列——根视图的原样常驻化，currentDir_ 取值不变。
// 宽度、折叠、展开集会话内保持（跨会话持久化要给 imgui.ini 加自定义段——登记候选）
void AssetBrowserPanel::DrawTree(EditorApp& app, const Layout& L, float x, float w) {
    using lemon::editor::loc::tr;
    const float k = L.m.k;
    const float rowH = 24.0f * k, padV = 6.0f * k;
    const std::vector<std::string>& dirs = app.Ctx().Assets().Directories();

    // ---- 行表：同层按名称自然序（与内容视图同口径——目录表是路径字节序，大小写混排
    //      会乱）；祖先全展开才在列（逐级上溯查展开集）----
    treeRows_.clear();
    treeRows_.push_back({nullptr, tr("assets.crumb_root"), 0, true, true, currentDir_.empty()});
    std::vector<const std::string*> sorted;
    for (const std::string& d : dirs)
        if (!d.empty() && d != "Assets") sorted.push_back(&d); // Assets = 根视图本身，不单列
    std::sort(sorted.begin(), sorted.end(),
              [](const std::string* a, const std::string* b) { return DirPathLess(*a, *b); });
    for (const std::string* dp : sorted) {
        const std::string& d = *dp;
        const bool underAssets = d.rfind("Assets/", 0) == 0;
        const int depth = (int)std::count(d.begin(), d.end(), '/') - (underAssets ? 1 : 0);
        bool parentOpen = true;
        for (std::string p = TreeParent(d); !p.empty(); p = TreeParent(p))
            if (expanded_.count(p) == 0) {
                parentOpen = false;
                break;
            }
        if (!parentOpen) continue;
        const bool hasKids = HasChildDir(dirs, d);
        treeRows_.push_back({dp, LastSeg(d), depth + 1, hasKids,
                             hasKids && expanded_.count(d) != 0, d == currentDir_});
    }

    ImGui::SetCursorScreenPos(ImVec2(x, L.midY));
    if (!ImGui::BeginChild("tree", ImVec2(w, L.midH), ImGuiChildFlags_None,
                           ImGuiWindowFlags_NoNavInputs)) { // 滚动条按需出现（行宽不随它变）
        ImGui::EndChild();
        return;
    }
    ImGuiWindow* win = ImGui::GetCurrentWindow();
    ImDrawList* dl = win->DrawList;
    const float x0 = win->WorkRect.Min.x + 4.0f * k, x1 = win->WorkRect.Max.x - 4.0f * k;
    // 跳转后自动滚到当前目录（取「当前目录或其可见祖先」那一行，居中）
    if (treeScrollToCurrent_) {
        int ri = 0;
        for (int i = (int)treeRows_.size() - 1; i >= 0; --i) {
            const std::string* rd = treeRows_[(size_t)i].dir;
            if (rd && (*rd == currentDir_ || Under(currentDir_, *rd))) {
                ri = i;
                break;
            }
        }
        ImGui::SetScrollY(std::max(0.0f, padV + (float)ri * rowH -
                                             std::max(0.0f, (L.midH - rowH) * 0.5f)));
        treeScrollToCurrent_ = false;
    }
    ImGui::SetCursorPos(ImVec2(0.0f, ImGui::GetScrollY() + padV));
    const float rowY0 = ImGui::GetCursorScreenPos().y;
    const float baseY = win->DC.CursorStartPos.y;
    const ImGuiIO& io = ImGui::GetIO();
    const ImGuiPayload* pay = ImGui::GetDragDropPayload();
    const bool dragging = pay && pay->IsDataType("LemonAsset");
    const ImU32 accent = av::ColorOf(theme::kAccent);
    bool delivered = false;

    ImGuiListClipper clipper;
    clipper.Begin((int)treeRows_.size(), rowH);
    while (clipper.Step()) {
        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd && !delivered; ++i) {
            const AssetTreeRow& n = treeRows_[(size_t)i];
            const std::string dir(n.dir ? *n.dir : "");
            const float ry = rowY0 + (float)i * rowH;
            const ImRect bb(ImVec2(x0, ry), ImVec2(x1, ry + rowH));
            const std::string idStr = n.dir ? "tree." + dir : "tree.<root>";
            const ImGuiID id = ImGui::GetID(idStr.c_str());
            if (!ImGui::ItemAdd(bb, id, nullptr, ImGuiItemFlags_NoNav)) continue;
            if (testhooks::Enabled()) testhooks::Stash(idStr.c_str(), bb.Min, bb.Max);

            // 拖放落点（自带命中：拖动中 ImGui 的 hover 被拖拽源挡住）。根不是落点——根视图
            // = Assets 直下 + 顶层目录，落点有歧义
            bool dropHover = false;
            if (dragging && n.dir && pay->SourceId != id &&
                ImGui::BeginDragDropTargetCustom(bb, id)) {
                dropHover = true;
                dropHoverDir_ = dir;
                dropHoverRect_ = ImRect(ImVec2(bb.Min.x - k, bb.Min.y - k),
                                        ImVec2(bb.Max.x + k, bb.Max.y + k));
                dropState_ = DropStateFor(app, *pay, dir);
                delivered = ImGui::AcceptDragDropPayload("LemonAsset") != nullptr;
                if (delivered) dropKeys_ = DraggedKeys(*pay); // 先取：送达即清载荷
                ImGui::EndDragDropTarget();
                if (delivered) { // 库已改：目录表与行表随即失效，本帧不再画后续行
                    MoveKeysInto(app, dir, dropKeys_);
                    break;
                }
            }
            const bool hover = !dragging && ImGui::IsItemHovered();
            if (dropHover && dropState_ == 1)
                dl->AddRectFilled(bb.Min, bb.Max, av::ColorOf(theme::kAccentDim), 3.0f * k);
            else if (n.current)
                dl->AddRectFilled(bb.Min, bb.Max, av::ColorOf(theme::kSelectRow), 3.0f * k);
            else if (hover)
                dl->AddRectFilled(bb.Min, bb.Max, av::ColorOf(theme::kBgHover), 3.0f * k);
            const float cy = bb.Min.y + rowH * 0.5f;
            const float cx = bb.Min.x + 8.0f * k + (float)n.depth * 14.0f * k;
            const ImRect arrow(ImVec2(cx - 4.0f * k, bb.Min.y), ImVec2(cx + 20.0f * k, bb.Max.y));
            if (n.hasKids)
                av::DrawIconAt(app, n.open ? IconKind::ChevronDown : IconKind::ChevronRight,
                               ImVec2(cx + 8.0f * k, cy), 16.0f * k, av::SecondaryTextColor());
            av::DrawIconAt(app, n.open ? IconKind::FolderOpen : IconKind::Folder,
                           ImVec2(cx + 26.0f * k, cy), 16.0f * k, accent);
            const float tx = cx + 40.0f * k;
            av::DrawTextEllipsified(dl, tx, bb.Min.y + (rowH - ImGui::GetFontSize()) * 0.5f, n.name,
                                    bb.Max.x - tx - 4.0f * k,
                                    av::ColorOf(n.current ? theme::kTextBright : theme::kText));
            // 交互：点箭头只展开 / 折叠；点行即跳转（树是导航，不是选择）
            if (!dragging && ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
                if (n.hasKids && arrow.Contains(io.MousePos)) {
                    if (n.open)
                        expanded_.erase(dir);
                    else if (n.dir)
                        expanded_.insert(dir);
                } else if (n.dir) {
                    NavigateTo(dir);
                }
            }
            if (!dragging && ImGui::BeginPopupContextItem()) { // 弹出层 ID 跟行 ID 走
                if (n.dir)
                    FolderMenu(app, dir);
                else
                    BlankMenu(app);
                ImGui::EndPopup();
            }
        }
        // ItemAdd 会把光标挪到各行的右下角——归位到本段末尾，供下一步做位置→行号换算
        ImGui::SetCursorPosY(clipper.StartPosY - baseY + (float)clipper.DisplayEnd * rowH);
    }
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + padV);
    ImGui::Dummy(ImVec2(1.0f, 1.0f));
    DrawDropHighlight();
    ImGui::EndChild();
}

// ================================================================ ③ 内容区 ====
void AssetBrowserPanel::DrawContent(EditorApp& app, const Layout& L, float x, float w) {
    using lemon::editor::loc::tr;
    const Metrics& m = L.m;
    const float k = m.k;
    ImGui::SetCursorScreenPos(ImVec2(x, L.midY));
    // 竖滚动条常驻：列数不随滚动条出现与否跳变（旧网格同款）
    if (!ImGui::BeginChild("content", ImVec2(w, L.midH), ImGuiChildFlags_None,
                           ImGuiWindowFlags_NoNavInputs |
                               ImGuiWindowFlags_AlwaysVerticalScrollbar)) {
        ImGui::EndChild();
        return;
    }
    if (scrollToTop_) { // 换目录 / 改搜索 / 改过滤后回顶
        ImGui::SetScrollY(0.0f);
        scrollToTop_ = false;
    }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const int64_t now = (int64_t)std::time(nullptr);

    // 搜索态信息条（ADR-024 D5）：范围 = 当前目录及子目录
    if (!filter_.empty()) {
        ImGui::SetCursorPosX(m.indent);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 5.0f * k);
        av::SecondaryFontScope fs;
        ImGui::TextColored(
            av::SecondaryText(), "%s",
            loc::trFmt("assets.search.info_fmt",
                       {filter_, std::to_string(items_.size()), DirName(currentDir_)})
                .c_str());
    }

    if (items_.empty()) {
        // 空状态：分清「没有」和「坏了」——空文件夹 / 搜索无结果 / 类型过滤后为空
        std::string title, hint;
        const char* action = nullptr;
        if (!filter_.empty()) {
            title = loc::trFmt("assets.empty.search_fmt", {filter_});
            action = tr("assets.empty.clear_search");
            if (typeFilter_ != 0)
                hint = loc::trFmt("assets.empty.filter_fmt", {tr(TypeKey(typeFilter_))});
        } else if (typeFilter_ != 0) {
            title = loc::trFmt("assets.empty.filter_fmt", {tr(TypeKey(typeFilter_))});
            action = tr("assets.empty.clear_filter");
        } else {
            title = tr("assets.empty.folder");
            hint = tr("assets.empty.folder_hint");
        }
        if (av::EmptyState(title.c_str(), hint.c_str(), action)) {
            if (!filter_.empty())
                filter_.clear();
            else
                typeFilter_ = 0;
        }
    } else if (view_ == View::Grid) {
        av::GridParams gp;
        gp.items = &items_, gp.sel = &sel_, gp.scrollToFocus = scrollToFocus_;
        gp.indent = m.indent, gp.thumb = m.thumb, gp.pad = m.pad, gp.pitchX = m.pitchX,
        gp.labelH = m.labelH;
        const auto thumb = [&app, &m](const av::ViewItem& it, const ImRect& img,
                                      const av::CellState&) -> bool {
            if (it.isDir) {
                av::DrawIconAt(app, IconKind::Folder, img.GetCenter(), m.glyphFolder,
                               av::ColorOf(theme::kAccent));
                return true;
            }
            if (it.type == AssetType::Sprite) {
                // 缩略图口径不动：整图等比居中（2026-10-13 五轮定稿）
                void* tex = app.AssetGpu().Thumbnail(it.key);
                if (!tex) return false;
                uint32_t pw = 0, ph = 0;
                app.AssetGpu().PageInfo(it.key, pw, ph);
                float dw = img.GetWidth(), dh = img.GetHeight();
                if (pw > 0 && ph > 0) {
                    const float s =
                        std::min(img.GetWidth() / (float)pw, img.GetHeight() / (float)ph);
                    dw = (float)pw * s, dh = (float)ph * s;
                }
                const ImVec2 c = img.GetCenter();
                ImGui::GetWindowDrawList()->AddImage(
                    tex, ImVec2(c.x - dw * 0.5f, c.y - dh * 0.5f),
                    ImVec2(c.x + dw * 0.5f, c.y + dh * 0.5f), ImVec2(0, 0), ImVec2(1, 1),
                    IM_COL32(255, 255, 255, 255));
                return true;
            }
            av::DrawIconAt(app, TypeIcon(it.type), img.GetCenter(), m.glyphType,
                           av::ColorOf(TypeTint(it.type)));
            return true;
        };
        const auto cell = [&](const av::CellState& st) -> bool { return OnCell(app, st, m); };
        av::Grid(gp, thumb, cell);
        gridCols_ = gp.cols;
        DrawDropHighlight();
    } else {
        listP_.items = &items_, listP_.sel = &sel_, listP_.sort = &sort_;
        listP_.headers[0] = tr("assets.col.name"), listP_.headers[1] = tr("assets.col.type");
        listP_.headers[2] = tr("assets.col.size"), listP_.headers[3] = tr("assets.col.time");
        listP_.colType = 84.0f * k, listP_.colSize = 88.0f * k, listP_.colTime = 104.0f * k;
        listP_.rowH = 26.0f * k, listP_.headerH = 26.0f * k, listP_.indent = 8.0f * k;
        listP_.scrollToFocus = scrollToFocus_;
        const auto cells = [&now](const av::ViewItem& it) -> av::ListCells {
            av::ListCells c;
            c.type = it.isDir ? loc::tr("assets.type.folder") : TypeLabelOf(it.type);
            c.size = av::FormatSize(it.size);
            c.time = av::FormatTime(it.mtime, now);
            return c;
        };
        const auto icon = [&app, k](const av::ViewItem& it, const ImRect& r) {
            av::DrawIconAt(app, it.isDir ? IconKind::Folder : TypeIcon(it.type), r.GetCenter(),
                           16.0f * k,
                           av::ColorOf(it.isDir ? theme::kAccent : TypeTint(it.type)));
        };
        const auto row = [&](const av::CellState& st) -> bool {
            const bool self = OnCell(app, st, m);
            if (!self && !st.item->sub.empty()) { // 搜索结果：名称后灰字标子路径
                const float nx = st.bb.Min.x + 32.0f * k;
                const float nameW = ImGui::CalcTextSize(st.item->name.c_str()).x;
                const float typeX = listP_.colX[1];
                const float sx = nx + std::min(nameW, std::max(0.0f, typeX - nx - 16.0f * k)) +
                                 8.0f * k;
                if (sx + 12.0f * k < typeX - 16.0f * k) {
                    av::SecondaryFontScope fs;
                    av::DrawTextEllipsified(
                        dl, sx, st.bb.Min.y + (listP_.rowH - av::kFontSecondary * k) * 0.5f - k,
                        st.item->sub, typeX - 16.0f * k - sx, av::SecondaryTextColor());
                }
            }
            return self;
        };
        av::List(listP_, cells, icon, row);
        DrawDropHighlight();
    }
    scrollToFocus_ = false;

    // 点空白 = 清空选择（拖放收尾的那一下不算）
    if (renamingKey_ == 0 && !cellClicked_ && !ImGui::GetCurrentContext()->DragDropActive &&
        ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) &&
        !ImGui::IsMouseDragPastThreshold(ImGuiMouseButton_Left) &&
        ImGui::IsMouseReleased(ImGuiMouseButton_Left))
        sel_.Clear();

    // 空白处右键：新建▾ / 导入文件… / 刷新 / 在文件管理器中显示
    if (ImGui::BeginPopupContextWindow("assets_bg", ImGuiPopupFlags_NoOpenOverItems)) {
        BlankMenu(app);
        ImGui::EndPopup();
    }
    // 拖 Prefab 进空区 = 实例化到编辑相机中心（现状不动；落到文件夹卡片上的由卡片先接）
    if (!mutated_ && ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* pay = ImGui::AcceptDragDropPayload("LemonAsset")) {
            AssetDragPayload d{};
            if (pay->DataSize == (int)sizeof(d)) std::memcpy(&d, pay->Data, sizeof(d));
            if (d.kind == 1) {
                EditorContext& ctx = app.Ctx();
                const std::string before = ctx.SnapshotSceneJson();
                ecs::Entity root =
                    ctx.InstantiatePrefabAsset(d.guid, app.Viewport().SceneCam().center);
                if (!root.IsNull()) {
                    ctx.Select(root, false);
                    if (!ctx.Playing()) ctx.PushStructuralUndo("Prefab 实例化", before);
                }
            }
        }
        ImGui::EndDragDropTarget();
    }
    ImGui::EndChild();
}

// ================================================================ ④ 操作栏 ====
void AssetBrowserPanel::DrawActionBar(EditorApp& app, const Layout& L) {
    using lemon::editor::loc::tr;
    const float k = L.m.k;
    const ImRect& outer = L.outer;
    ImGui::SetCursorScreenPos(ImVec2(outer.Min.x, outer.Max.y - L.m.actH));
    av::BeginBar(L.m.actH, false);
    const float y = ImGui::GetCursorScreenPos().y;
    const float h = ImGui::GetFrameHeight();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    // 右对齐：先量宽再摆（新建▾ · 导入… │ 重命名 · 删除）
    const auto button = [&](float right, const char* label, bool enabled, const char* hook,
                            IconKind icon, bool caret) -> float {
        const float w = av::ToolButtonWidth(label, icon, caret);
        ImGui::SetCursorScreenPos(ImVec2(right - w, y));
        if (av::ToolButton(app, label, enabled, hook, icon, caret) && caret)
            ImGui::OpenPopup("act_new");
        return right - w;
    };
    float r = outer.Max.x - 8.0f * k;
    r = button(r, tr("common.delete"), !sel_.Empty(), "act.delete", IconKind::Trash, false) -
        6.0f * k;
    r = button(r, tr("common.rename"), sel_.Count() == 1, "act.rename", IconKind::Rename, false) -
        12.0f * k;
    const float sepX = r - 0.5f * k;
    dl->AddRectFilled(ImVec2(sepX, y + 5.0f * k), ImVec2(sepX + k, y + h - 5.0f * k),
                      ImGui::GetColorU32(ImGuiCol_Separator));
    r -= 12.0f * k;
    r = button(r, tr("assets.act.import"), true, "act.import", IconKind::Import, false) - 6.0f * k;
    const float buttonsLeft = button(r, tr("assets.act.new"), true, "act.new", IconKind::Add, true);
    // 新建▾：文件夹 / 脚本… / 动画集… / 动画状态机…——现状「空白处右键」与「资源」菜单的
    // 集合，落点 = 当前目录。Play 态灰显规则沿用现状（各入口自己判）
    if (ImGui::BeginPopup("act_new")) {
        NewMenu(app, DestDir());
        ImGui::EndPopup();
    }

    // 左：状态行（13px）——N 项 · 已选 M · 体检红字 K；有提示时：失败红字顶替计数、成功
    // 绿字缀在计数后
    const float textY = y + (h - av::kFontSecondary * k) * 0.5f - k;
    float sx = outer.Min.x + 12.0f * k;
    const float sxMax = std::max(sx, buttonsLeft - 12.0f * k);
    const bool noticeOn = !notice_.empty() && ImGui::GetTime() < noticeUntil_;
    av::SecondaryFontScope fs;
    const ImU32 dim = av::SecondaryTextColor();
    if (noticeOn && noticeErr_) {
        av::DrawTextEllipsified(dl, sx, textY, notice_, sxMax - sx, av::ColorOf(theme::kTextError));
    } else {
        const auto seg = [&](const std::string& s, ImU32 col) {
            sx += av::DrawTextEllipsified(dl, sx, textY, s, sxMax - sx, col);
        };
        seg(loc::trFmt("assets.status.items_fmt", {std::to_string(items_.size())}), dim);
        if (!sel_.Empty()) {
            seg(" · ", dim);
            seg(loc::trFmt("assets.status.selected_fmt", {std::to_string(sel_.Count())}), dim);
        }
        const uint32_t health = app.Ctx().Assets().HealthIssues();
        if (health > 0 && sx < sxMax) {
            seg(" · ", dim);
            const std::string hs =
                loc::trFmt("assets.status.health_fmt", {std::to_string(health)});
            const float hw = av::DrawTextEllipsified(dl, sx, textY, hs, sxMax - sx,
                                                     av::ColorOf(theme::kTextWarn));
            const ImRect hb(ImVec2(sx - 2.0f * k, y), ImVec2(sx + hw + 2.0f * k, y + h));
            ImGui::ItemAdd(hb, ImGui::GetID("status.health"), nullptr, ImGuiItemFlags_NoNav);
            if (ImGui::IsItemHovered()) { // 体检红字可点：打开控制台
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                dl->AddLine(ImVec2(sx, hb.Max.y - 2.0f * k), ImVec2(sx + hw, hb.Max.y - 2.0f * k),
                            av::ColorOf(theme::kTextWarn), 1.0f * k);
                if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) app.FocusPanel("Console");
            }
            sx += hw;
        }
        if (noticeOn && sx < sxMax) {
            seg(" · ", dim);
            seg(notice_, av::ColorOf(theme::kTextOk));
        }
    }
    av::EndBar();
}

// ================================================================ 条目交互 ====
// 单元的全部交互集中在此（共用内容视图只管布局与命中）：顺序 = 拖放落点 → 右键 → 拖出 →
// 选择 → 双击 → 悬浮提示。返回 true = 标签区已由本函数自绘（就地重命名的输入框）
bool AssetBrowserPanel::OnCell(EditorApp& app, const av::CellState& st, const Metrics& m) {
    using lemon::editor::loc::tr;
    const av::ViewItem& it = *st.item;
    AssetDatabase& db = app.Ctx().Assets();
    const float k = m.k;
    // 就地重命名：标签位变输入框（输入框持焦点时本格不再吃选择 / 双击）
    if (renamingKey_ == it.key) {
        DrawRenameInput(app, st, m);
        return true;
    }
    if (mutated_) return false; // 本帧已改库：其后的单元只画不交互

    const ImGuiID id = ImGui::GetItemID();
    // ---- 测试矩形：assets.folder.<目录名>（单元 = 卡 + 标签区）/ assets.item.<guid hex> ----
    if (testhooks::Enabled()) {
        if (it.isDir) {
            testhooks::Stash(("assets.folder." + it.name).c_str(), st.bb.Min, st.bb.Max);
        } else {
            char hex[17];
            std::snprintf(hex, sizeof(hex), "%016llx", (unsigned long long)it.key);
            testhooks::Stash((std::string("assets.item.") + hex).c_str(), st.bb.Min, st.bb.Max);
        }
    }
    // ---- 拖放落点（文件夹卡片；自带命中——拖动中 ImGui 的 hover 被拖拽源挡住）----
    const ImGuiPayload* pay = ImGui::GetDragDropPayload();
    if (it.isDir && pay && pay->IsDataType("LemonAsset") && pay->SourceId != id &&
        ImGui::BeginDragDropTargetCustom(st.bb, id)) {
        dropHoverDir_ = it.path;
        const float cardH = m.thumb + m.pad * 2.0f;
        const ImRect card = view_ == View::Grid
                                ? ImRect(st.bb.Min, ImVec2(st.bb.Max.x, st.bb.Min.y + cardH))
                                : st.bb;
        dropHoverRect_ = ImRect(ImVec2(card.Min.x - k, card.Min.y - k),
                                ImVec2(card.Max.x + k, card.Max.y + k));
        dropState_ = DropStateFor(app, *pay, it.path);
        const bool delivered = ImGui::AcceptDragDropPayload("LemonAsset") != nullptr;
        if (delivered) dropKeys_ = DraggedKeys(*pay); // 先取：EndDragDropTarget 送达即清载荷
        ImGui::EndDragDropTarget();
        if (delivered) { // 落下 = 移动选中项（拖的那一项不在选区里 = 只移它）
            MoveKeysInto(app, it.path, dropKeys_);
            return false;
        }
    }

    // ---- 右键：未选中则单选它 → 上下文菜单（系统文件管理器语义）----
    if (st.rightPress && !st.selected) sel_.SelectOnly(it.key);
    // 弹出层 ID 跟条目 ID 走（无参 = LastItemData.ID）——旧的共享 "asset_ctx" 在
    // 菜单打开时会被每张卡各 Begin 一次，菜单项重复提交 → ImGui 可见控件 ID 冲突
    // （2026-11-27 冒烟实测 id=0xf23edba8 帧 234）。
    if (ImGui::BeginPopupContextItem()) {
        if (it.isDir)
            FolderMenu(app, it.path);
        else
            AssetMenu(app, it);
        ImGui::EndPopup();
    }

    // ---- 拖出：资产 = "LemonAsset" 单项载荷（目标按 kind 分派）；文件夹 = kind 255 ----
    if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_None)) {
        AssetDragPayload d{};
        d.guid = it.key;
        if (it.isDir) {
            d.kind = kFolderKind;
        } else {
            d.kind = KindOf(it.type);
            if (const AssetEntry* e = db.FindByGuid(it.key)) d.spriteId = e->spriteId;
        }
        ImGui::SetDragDropPayload("LemonAsset", &d, sizeof(d));
        if (sel_.Count() > 1 && sel_.Has(it.key))
            ImGui::TextUnformatted(
                loc::trFmt("assets.status.selected_fmt", {std::to_string(sel_.Count())}).c_str());
        else
            ImGui::TextUnformatted(it.name.c_str());
        ImGui::EndDragDropSource();
    }

    // ---- 选择：按下即选（随后的拖动搬动整个选择集）；松开收敛（SelectionModel 语义）----
    if (st.press) {
        sel_.Press(it.key, order_, st.ctrl, st.shift);
        cellClicked_ = true;
    }
    if (st.click) {
        sel_.ReleaseCollapse(it.key, st.ctrl, st.shift);
        cellClicked_ = true;
    }
    // ---- 双击 = 主操作（文件夹 = 进入；2026-10-13 口径：单击选中 / 双击进入）----
    if (st.doubleClick) OpenItem(app, it);

    // ---- 悬浮提示：文件夹 / 类型 · guid · 导入状态或双击动作 ----
    if (st.hovered) {
        if (it.isDir) {
            ImGui::SetTooltip("%s", tr("assets.tip.folder"));
        } else {
            std::string tip = it.name + "\n" + AssetTypeName(it.type) + "  guid " +
                              AssetDatabase::GuidToHex(it.key) + "\n";
            if (it.type == AssetType::Sprite) {
                uint32_t w = 0, h = 0;
                tip += app.AssetGpu().PageInfo(it.key, w, h)
                           ? loc::trFmt("assets.tip.imported_fmt",
                                        {std::to_string(w), std::to_string(h)})
                           : std::string(tr("assets.tip.not_imported"));
            } else if (const char* act = PrimaryActionKey(it.type)) {
                tip += loc::trFmt("assets.tip.dbl_fmt", {tr(act)});
            }
            if (it.type == AssetType::Rcss) tip += tr("assets.tip.rcss");
            if (it.type == AssetType::Audio) {
                tip += AudioTip(app, it.key);
                tip += tr("assets.audio.tip_actions");
            }
            if (!it.sub.empty()) tip += "\n" + it.path; // 搜索结果：完整路径
            ImGui::SetTooltip("%s", tip.c_str());
        }
    }
    return false;
}

// 音频烤制状态（tooltip 第三行）。review 2026-10-02 #25：悬停期不每帧 Peek（fopen/fread +
// 头坏时每帧重复红字）——guid+源hash+.baked mtime 三键缓存，仅变更时重读一次
//（.baked mtime 变 = 后台烤制完成，悬停中也会刷新）
std::string AssetBrowserPanel::AudioTip(EditorApp& app, uint64_t guid) {
    using lemon::editor::loc::tr;
    const AssetEntry* e = app.Ctx().Assets().FindByGuid(guid);
    if (!e) return std::string();
    char hex[17];
    std::snprintf(hex, sizeof(hex), "%016llx", (unsigned long long)e->guid);
    const std::string baked =
        app.Ctx().Assets().ProjectRoot() + "/.lemon/baked/audio/" + hex + ".baked";
    std::error_code ec;
    const int64_t bakedWrite =
        std::filesystem::exists(baked, ec)
            ? int64_t(std::filesystem::last_write_time(baked, ec).time_since_epoch().count())
            : -1;
    if (e->guid != audioTipGuid_ || e->hash != audioTipHash_ || bakedWrite != audioTipBakedWrite_) {
        audioTipGuid_ = e->guid, audioTipHash_ = e->hash, audioTipBakedWrite_ = bakedWrite;
        audio::BakedClipInfo bi;
        if (bakedWrite >= 0 && audio::PeekBakedClip(baked.c_str(), bi)) {
            char ch[8], sec[24]; // 实参先格式化（整数 to_string 口径、浮点 %.1f）
            std::snprintf(ch, sizeof(ch), "%u", bi.channels);
            std::snprintf(sec, sizeof(sec), "%.1f", float(bi.frameCount) / audio::kMixSampleRate);
            audioTipText_ = "\n" + loc::trFmt("assets.audio.baked_fmt", {ch, sec});
        } else {
            audioTipText_ = std::string("\n") + tr("assets.audio.not_baked");
        }
    }
    return audioTipText_;
}

// ------------------------------------------------------------ 就地重命名 ----
// 标签位原位变输入框：只含文件名；Enter 提交 · Esc 取消 · 点别处提交（改过才提交）。
// 首帧预选主名（扩展名不在选区里——改的是名字，类型不动）；文件夹整名预选
void AssetBrowserPanel::DrawRenameInput(EditorApp& app, const av::CellState& st,
                                        const Metrics& m) {
    const float k = m.k;
    const bool grid = view_ == View::Grid;
    const float ih = std::min(24.0f * k, grid ? m.labelH : listP_.rowH);
    ImRect ir;
    if (grid) {
        const float iw = m.pitchX - 6.0f * k;
        const float cx = (st.bb.Min.x + st.bb.Max.x) * 0.5f;
        const float top = st.bb.Min.y + m.thumb + m.pad * 2.0f;
        ir = ImRect(ImVec2(cx - iw * 0.5f, top + (m.labelH - ih) * 0.5f),
                    ImVec2(cx + iw * 0.5f, top + (m.labelH + ih) * 0.5f));
    } else {
        const float nameX = st.bb.Min.x + 32.0f * k;
        const float typeX = listP_.colX[1] > 0.0f ? listP_.colX[1] : st.bb.Max.x - 300.0f * k;
        const float right =
            std::max(nameX + 60.0f * k, std::min(typeX - 4.0f * k, nameX + 280.0f * k));
        ir = ImRect(ImVec2(nameX - 4.0f * k, st.bb.Min.y + (listP_.rowH - ih) * 0.5f),
                    ImVec2(right, st.bb.Min.y + (listP_.rowH + ih) * 0.5f));
    }
    ImGui::SetCursorScreenPos(ir.Min);
    ImGui::SetNextItemWidth(ir.GetWidth());
    if (renameRefocus_) { // 校验失败后把键盘焦点收回输入框
        ImGui::SetKeyboardFocusHere();
        renameRefocus_ = false;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                        ImVec2(6.0f * k, std::max(0.0f, (ih - ImGui::GetFontSize()) * 0.5f)));
    const bool enter = ImGui::InputText("##rename", &renameBuf_,
                                        ImGuiInputTextFlags_EnterReturnsTrue |
                                            ImGuiInputTextFlags_AutoSelectAll);
    testhooks::Stash("assets.renameInput", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    ImGui::PopStyleVar();
    const bool active = ImGui::IsItemActive();
    if (active && renameJustStarted_) {
        std::string_view stem, ext;
        av::SplitExt(renameBuf_, stem, ext);
        ImGui::GetCurrentContext()->InputTextState.SetSelection(
            0, st.item->isDir ? (int)renameBuf_.size() : (int)stem.size());
        renameJustStarted_ = false;
    }
    const bool edited = ImGui::IsItemDeactivatedAfterEdit();
    if (enter || (ImGui::IsItemDeactivated() && !active)) {
        if (enter || edited)
            CommitRename(app);
        else
            CloseRename(); // 没改过 / Esc：取消
        if (renamingKey_ == 0) return; // 输入框已撤：不再画描边
    }
    // 描边（主题 FrameBorderSize = 0，输入框自身无框）：进行中蓝、校验失败红
    const bool bad = !renameErr_.empty();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRect(ImVec2(ir.Min.x - k, ir.Min.y - k), ImVec2(ir.Max.x + k, ir.Max.y + k),
                av::ColorOf(bad ? theme::kTextError : theme::kAccent), 4.0f * k, 0, k);
    if (bad) { // 就地红字：画在前景层（盖住下一行卡片；状态行同步提示）
        av::SecondaryFontScope fs;
        const float w = ImGui::CalcTextSize(renameErr_.c_str()).x + 12.0f * k;
        const float rightEdge = ImGui::GetWindowPos().x + ImGui::GetWindowWidth() - w;
        const float bx = std::max(ImGui::GetWindowPos().x,
                                  std::min(ir.GetCenter().x - w * 0.5f, rightEdge));
        const ImRect bg(ImVec2(bx, ir.Max.y + 3.0f * k), ImVec2(bx + w, ir.Max.y + 21.0f * k));
        ImDrawList* fg = ImGui::GetForegroundDrawList();
        fg->AddRectFilled(bg.Min, bg.Max, ImGui::GetColorU32(ImGuiCol_PopupBg), 3.0f * k);
        fg->AddRect(bg.Min, bg.Max, av::ColorOf(theme::kTextError), 3.0f * k);
        fg->AddText(ImVec2(bg.Min.x + 6.0f * k, bg.Min.y + 2.0f * k),
                    av::ColorOf(theme::kTextError), renameErr_.c_str());
    }
}

// ------------------------------------------------------------ 拖放移动 ----
std::vector<uint64_t> AssetBrowserPanel::DraggedKeys(const ImGuiPayload& pay) const {
    AssetDragPayload d{};
    if (pay.DataSize == (int)sizeof(d)) std::memcpy(&d, pay.Data, sizeof(d));
    if (d.kind != kFolderKind && sel_.Has(d.guid)) return sel_.SelectedInOrder(order_);
    return {d.guid};
}

/// 落点预览状态：1 可放 / 2 全在同目录（无操作）/ 3 禁移或重名；同时备好提示文案
int AssetBrowserPanel::DropStateFor(EditorApp& app, const ImGuiPayload& pay,
                                    const std::string& target) {
    using lemon::editor::loc::tr;
    AssetDatabase& db = app.Ctx().Assets();
    int state = 1;
    size_t movable = 0;
    for (uint64_t key : DraggedKeys(pay)) {
        const av::ViewItem* it = FindItem(key);
        if (!it) continue;
        std::error_code ec;
        if (it->isDir) {
            if (it->path == target || ParentOf(it->path) == target) continue;
            const std::string abs = db.ProjectRoot() + "/" + target + "/" + it->name;
            if (AssetDatabase::IsLayoutRoot(it->path) || FolderHasPathAddressed(db, it->path) ||
                target == it->path || Under(target, it->path) || fs::exists(abs, ec))
                state = 3;
            else
                ++movable;
        } else {
            const AssetEntry* e = db.FindByGuid(key);
            if (!e || e->missing || e->Dir() == target) continue;
            const std::string abs = db.ProjectRoot() + "/" + target + "/" + e->FileName();
            if (PathAddressed(*e) || fs::exists(abs, ec))
                state = 3;
            else
                ++movable;
        }
    }
    if (state == 3)
        dropMsg_ = tr("assets.move.forbidden");
    else if (movable == 0)
        state = 2, dropMsg_.clear();
    else
        dropMsg_ =
            loc::trFmt("assets.move.tooltip_fmt", {std::to_string(movable), DirName(target)});
    return state;
}

/// 文件夹里有按路径引用的资产 → 整个文件夹禁移
bool AssetBrowserPanel::FolderHasPathAddressed(const AssetDatabase& db,
                                               const std::string& dir) const {
    for (const AssetEntry& e : db.Entries())
        if (!e.missing && Under(e.relPath, dir) && PathAddressed(e)) return true;
    return false;
}

void AssetBrowserPanel::DrawDropHighlight() {
    if (dropState_ == 0 || dropHoverDir_.empty()) return;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float k = ImGui::GetFontSize() / 16.0f;
    const ImRect& r = dropHoverRect_;
    const ImU32 col = av::ColorOf(dropState_ == 1   ? theme::kAccent
                                  : dropState_ == 3 ? theme::kTextError
                                                    : theme::kBorder);
    dl->AddRect(r.Min, r.Max, col, 5.0f * k, 0, 2.0f * k);
    if (dropState_ == 3) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_NotAllowed);
        ImGui::SetTooltip("%s", dropMsg_.c_str());
    } else if (dropState_ == 1) {
        ImGui::SetTooltip("%s", dropMsg_.c_str()); // 「移动 N 项 → X」
    }
}

// 拖到文件夹 = 移动（ADR-024 D9）：逐项走 AssetDatabase::Rename（.meta 随行、GUID 不变），
// 文件夹走 MoveFolder。先全量校验——要么全动、要么不动并给出第一条原因
bool AssetBrowserPanel::MoveKeysInto(EditorApp& app, const std::string& targetDir,
                                     const std::vector<uint64_t>& keys) {
    using lemon::editor::loc::tr;
    AssetDatabase& db = app.Ctx().Assets();
    mutated_ = true;
    struct Job {
        bool isDir = false;
        std::string path;
        uint64_t guid = 0;
    };
    std::vector<Job> jobs;
    std::string err;
    for (uint64_t key : keys) {
        const av::ViewItem* it = FindItem(key);
        if (!it) continue;
        std::error_code ec;
        if (it->isDir) {
            if (it->path == targetDir || ParentOf(it->path) == targetDir) continue;
            const std::string abs = db.ProjectRoot() + "/" + targetDir + "/" + it->name;
            if (AssetDatabase::IsLayoutRoot(it->path) || FolderHasPathAddressed(db, it->path)) {
                err = tr("assets.move.folder_forbidden");
                break;
            }
            if (targetDir == it->path || Under(targetDir, it->path)) {
                err = tr("assets.move.into_self");
                break;
            }
            if (fs::exists(abs, ec)) { // 目标已有同名：拒绝（不覆盖）
                err = loc::trFmt("assets.move.clash_fmt", {it->name});
                break;
            }
            jobs.push_back({true, it->path, 0});
        } else {
            const AssetEntry* e = db.FindByGuid(key);
            if (!e || e->missing || e->Dir() == targetDir) continue;
            const std::string abs = db.ProjectRoot() + "/" + targetDir + "/" + e->FileName();
            if (PathAddressed(*e)) {
                err = tr("assets.move.forbidden");
                break;
            }
            if (fs::exists(abs, ec)) {
                err = loc::trFmt("assets.move.clash_fmt", {e->FileName()});
                break;
            }
            jobs.push_back({false, e->relPath, key});
        }
    }
    if (!err.empty()) {
        SetNotice(err, true);
        return false;
    }
    if (jobs.empty()) return true;
    size_t moved = 0;
    std::vector<std::pair<uint64_t, uint64_t>> remap; // 文件夹旧键 → 新键
    for (const Job& j : jobs) {
        if (j.isDir) {
            std::string nd;
            if (db.MoveFolder(j.path, targetDir, &nd)) {
                ++moved;
                RemapDir(j.path, nd);
                remap.emplace_back(av::PathKey(j.path), av::PathKey(nd));
            }
        } else if (AssetEntry* e = db.FindByGuid(j.guid)) {
            if (db.Rename(*e, targetDir + "/" + std::string(LastSeg(j.path)))) ++moved;
        }
    }
    if (moved == 0) {
        SetNotice(tr("assets.move.failed"), true);
        return false;
    }
    if (!remap.empty()) { // 选区与焦点跟着文件夹走
        const std::vector<uint64_t> sel = sel_.SelectedInOrder(order_);
        const uint64_t focus = sel_.Focus();
        sel_.Clear();
        for (uint64_t key : sel) {
            for (const auto& rm : remap)
                if (key == rm.first) key = rm.second;
            sel_.Press(key, order_, true, false); // toggle = 追加（不动已有项）
        }
        for (const auto& rm : remap)
            if (focus == rm.first) sel_.SetFocus(rm.second);
    }
    SetNotice(loc::trFmt("assets.move.done_fmt", {std::to_string(moved), DirName(targetDir)}),
              false);
    app.RescanAssets();
    return true;
}

void AssetBrowserPanel::RemapDir(const std::string& from, const std::string& to) {
    if (from == to) return;
    const auto fix = [&from, &to](std::string& s) {
        if (s == from)
            s = to;
        else if (Under(s, from))
            s = to + s.substr(from.size());
    };
    fix(currentDir_);
    for (std::string& s : back_) fix(s);
    for (std::string& s : fwd_) fix(s);
    std::vector<std::string> moved;
    for (auto it = expanded_.begin(); it != expanded_.end();) {
        if (*it == from || Under(*it, from)) {
            moved.push_back(*it);
            it = expanded_.erase(it);
        } else {
            ++it;
        }
    }
    for (std::string& s : moved) {
        fix(s);
        expanded_.insert(std::move(s));
    }
}

// ------------------------------------------------------------ 主操作 / 菜单 ----
void AssetBrowserPanel::OpenItem(EditorApp& app, const av::ViewItem& it) {
    EditorContext& ctx = app.Ctx();
    if (it.isDir) { // 进入（从搜索结果进文件夹 = 同时退出搜索，看的就是它）
        filter_.clear();
        NavigateTo(it.path);
        return;
    }
    switch (it.type) {
        case AssetType::Sprite: { // 建实体（与拖入 SceneView 同一通路）
            const std::string before = ctx.SnapshotSceneJson();
            ecs::Entity ne = ctx.CreateSpriteEntityFromAsset(it.name.c_str(), it.key,
                                                             app.Viewport().SceneCam().center);
            if (!ne.IsNull()) {
                ctx.Select(ne, false);
                if (!ctx.Playing()) ctx.PushStructuralUndo("资产建实体", before);
            }
            break;
        }
        case AssetType::Table: // 浮动放大编辑器（T1 反馈批：内嵌区可操作面不足）
            tableWinOpen_ = true, tableWinGuid_ = it.key;
            break;
        case AssetType::Clip:
        case AssetType::AnimSet: // Animation 面板（M6a 批② T3/T3c）：.clip 归属集解析 → 集工作台
            app.OpenAnimationEditor(it.key);
            break;
        case AssetType::Controller: // AnimController 状态机工作台（M8 批⑨）
            app.OpenAnimControllerEditor(it.key);
            break;
        case AssetType::Tileset: // TilePalette 瓦片面板（M9 批④）
            app.OpenTilePaletteEditor(it.key);
            break;
        case AssetType::Rml: // 装载到游戏 UI（文档热重载对账键 = relPath）
            app.LoadUiDocument(it.key);
            break;
        case AssetType::Audio: // 试听 / 停止切换（Edit 态也可响）
            app.TogglePreviewAudio(it.key);
            break;
        default:
            break;
    }
}

// 资产右键：主操作（= 双击，只对恰好一个且有双击动作的类型）/ 重命名 / 复制 GUID /
// 在文件管理器中显示 /〔音频参数…〕/ — / 删除
void AssetBrowserPanel::AssetMenu(EditorApp& app, const av::ViewItem& it) {
    using lemon::editor::loc::tr;
    const av::ViewItem* single = sel_.Count() == 1 ? FindItem(sel_.Sole()) : nullptr;
    if (single && !single->isDir) {
        if (const char* act = PrimaryActionKey(single->type))
            if (MenuItemHooked(tr(act), true, "primary")) OpenItem(app, *single);
    }
    ImGui::Separator();
    if (MenuItemHooked(tr("common.rename"), sel_.Count() == 1, "rename"))
        StartRename(app, sel_.Sole());
    if (single && !single->isDir && ImGui::MenuItem(tr("assets.ctx.copy_guid")))
        ImGui::SetClipboardText(AssetDatabase::GuidToHex(single->key).c_str());
    if (ImGui::MenuItem(tr("assets.ctx.show_in_manager")))
        RevealInFileManager(app.Ctx().Assets().ProjectRoot() + "/" + it.path);
    if (single && !single->isDir && single->type == AssetType::Audio &&
        ImGui::MenuItem(tr("assets.ctx.audio_params"))) { // M7c 批②
        if (const AssetEntry* e = app.Ctx().Assets().FindByGuid(single->key)) {
            audioFxGuid_ = e->guid;
            afxLoopStart_ = e->audioLoopStart, afxLoopEnd_ = e->audioLoopEnd;
            afxPreload_ = e->audioPreload;
            afxCdOn_ = e->audioRetriggerCd >= 0.0f;
            afxCd_ = afxCdOn_ ? e->audioRetriggerCd : 0.045f;
            afxCapOn_ = e->audioVoiceCap > 0;
            afxCap_ = afxCapOn_ ? e->audioVoiceCap : 4;
            afxJitOn_ = e->audioPitchJitter >= 0.0f;
            afxJit_ = afxJitOn_ ? e->audioPitchJitter : 0.02f;
        }
    }
    ImGui::Separator();
    if (MenuItemHooked(tr("common.delete"), !sel_.Empty(), "delete")) RequestDelete(app);
}

// 文件夹右键（卡片 / 树节点）：打开 / 新建▾ / 导入文件到这里… / — / 重命名 / 删除 /
// — / 从此文件夹创建动画… / 在文件管理器中显示。布局根（Assets / Prefabs）不可改名删除
void AssetBrowserPanel::FolderMenu(EditorApp& app, const std::string& dir) {
    using lemon::editor::loc::tr;
    const bool locked = AssetDatabase::IsLayoutRoot(dir);
    if (MenuItemHooked(tr("assets.ctx.open"), true, "open")) NavigateTo(dir);
    if (BeginMenuHooked(tr("assets.act.new"), "new")) {
        NewMenu(app, dir);
        ImGui::EndMenu();
    }
    if (ImGui::MenuItem(tr("assets.ctx.import_here"))) app.MenuImportAsset(dir);
    ImGui::Separator();
    if (MenuItemHooked(tr("common.rename"), !locked, "rename"))
        StartRename(app, av::PathKey(dir), dir.c_str());
    if (MenuItemHooked(tr("common.delete"), !locked, "delete")) {
        // 树节点可能不在当前内容视图里：待删清单自带条目副本，不经选区
        CloseRename();
        pendingDelete_.clear();
        av::ViewItem f;
        f.isDir = true, f.key = av::PathKey(dir), f.path = dir, f.name.assign(LastSeg(dir));
        pendingDelete_.push_back(std::move(f));
        deleteOpen_ = true;
    }
    ImGui::Separator();
    // 批⑫ #21：Play 中灰显（创建写盘——面板侧 DrawFolderCreate 有双判）
    if (ImGui::MenuItem(tr("assets.ctx.create_anim_from_folder"), nullptr, false,
                        !app.Ctx().Playing()))
        app.OpenAnimationCreateFromFolder(dir);
    if (ImGui::MenuItem(tr("assets.ctx.show_in_manager")))
        RevealInFileManager(app.Ctx().Assets().ProjectRoot() + "/" + dir);
}

// 「新建 ▾」：文件夹 / 脚本… / — / 动画集… / 动画状态机…——现状「空白处右键」与「资源」
// 菜单的集合，落点 = destDir。Play 态灰显规则沿用现状（各入口自己判）
void AssetBrowserPanel::NewMenu(EditorApp& app, const std::string& destDir) {
    using lemon::editor::loc::tr;
    if (MenuItemHooked(tr("assets.ctx.new_folder"), true, "new_folder")) NewFolder(app, destDir);
    if (ImGui::MenuItem(tr("menu.new_script"), nullptr, false, app.CanNewScript()))
        app.MenuNewScript();
    ImGui::Separator();
    if (ImGui::MenuItem(tr("assets.ctx.new_anim_set"), nullptr, false, !app.Ctx().Playing()))
        app.OpenAnimationCreateSet(destDir);
    // 新建动画状态机（.controller——状态机库是全项目共享，落点默认 Assets/Controllers；
    // 此处仍跟随浏览器目录，作者自选）
    if (ImGui::MenuItem(tr("assets.ctx.new_controller"))) app.OpenAnimControllerCreate(destDir);
}

// 空白处右键：新建▾ / 导入文件… / — / 刷新（「重扫」撤出导航条后的保留入口，D3）/
// 在文件管理器中显示
void AssetBrowserPanel::BlankMenu(EditorApp& app) {
    using lemon::editor::loc::tr;
    if (BeginMenuHooked(tr("assets.act.new"), "new")) {
        NewMenu(app, DestDir());
        ImGui::EndMenu();
    }
    if (MenuItemHooked(tr("menu.import_file"), true, "import")) app.MenuImportAsset();
    ImGui::Separator();
    if (MenuItemHooked(tr("assets.ctx.refresh"), true, "refresh")) app.RescanAssets();
    if (MenuItemHooked(tr("assets.ctx.show_in_manager"), true, "show"))
        RevealInFileManager(app.Ctx().Assets().ProjectRoot() + "/" + DestDir());
}

// 新建文件夹：同目录重名自动编号；建好即选中并进入就地重命名（系统文件管理器同款）
void AssetBrowserPanel::NewFolder(EditorApp& app, const std::string& parentDir) {
    using lemon::editor::loc::tr;
    AssetDatabase& db = app.Ctx().Assets();
    const std::string made = db.NewFolder(parentDir, tr("assets.new_folder_name"));
    if (made.empty()) {
        LEMON_WARN("新建文件夹失败：%s", parentDir.c_str());
        SetNotice(tr("assets.new_folder_failed"), true);
        return;
    }
    RebuildItems(db);
    const uint64_t key = av::PathKey(made);
    sel_.Clear();
    sel_.SelectOnly(key), sel_.SetFocus(key);
    StartRename(app, key);
}

// ------------------------------------------------------------ 就地重命名 ----
void AssetBrowserPanel::StartRename(EditorApp& app, uint64_t key, const char* dirHint) {
    using lemon::editor::loc::tr;
    if (key == 0) return;
    AssetDatabase& db = app.Ctx().Assets();
    if (!FindItem(key)) {
        // 树节点不在当前内容视图里（折叠的上级下 / 别的目录）：先回到它的上级目录——
        // 就地重命名只认当前视图里的条目
        if (!dirHint) return;
        const std::string parent = ParentOf(dirHint);
        const std::string target = parent == "Assets" ? std::string() : parent;
        if (target != currentDir_) {
            NavigateTo(target);
            RebuildItems(db);
        }
        if (!FindItem(key)) return;
    }
    const av::ViewItem* it = FindItem(key);
    if (it->isDir && AssetDatabase::IsLayoutRoot(it->path)) {
        SetNotice(tr("assets.folder.locked"), true);
        return;
    }
    sel_.Clear();
    sel_.SelectOnly(key), sel_.SetFocus(key);
    renamingKey_ = key;
    renameBuf_ = it->name;
    renameErr_.clear();
    renameJustStarted_ = true, renameRefocus_ = true; // 新框要主动抢键盘焦点（窗口 NoNavInputs）
}

void AssetBrowserPanel::CloseRename() {
    renamingKey_ = 0;
    renameErr_.clear();
    renameRefocus_ = false;
}

// 提交：非空 · 无路径分隔符与 Windows 非法字符 · 非保留名 · 不以点或空格结尾 · 同目录无
// 同名（仅改大小写放行）。失败不关框：就地红字 + 状态行红字。只动文件名——旧模态预填
// 整条相对路径、提示写「相对 Assets/」实际按项目根解析的陷阱（批⓪ §2 #6）由此根治
void AssetBrowserPanel::CommitRename(EditorApp& app) {
    using lemon::editor::loc::tr;
    AssetDatabase& db = app.Ctx().Assets();
    const av::ViewItem* it = FindItem(renamingKey_);
    if (!it) {
        CloseRename();
        return;
    }
    const std::string name = renameBuf_;
    std::string err;
    switch (av::CheckFileName(name)) {
        case av::FileNameIssue::Empty: err = tr("assets.rename.empty"); break;
        case av::FileNameIssue::IllegalChar: err = tr("assets.rename.illegal"); break;
        case av::FileNameIssue::Reserved:
            err = loc::trFmt("assets.rename.reserved_fmt", {name});
            break;
        case av::FileNameIssue::TrailingDotOrSpace: err = tr("assets.rename.trailing"); break;
        case av::FileNameIssue::Ok: break;
    }
    if (err.empty() && !EqualCI(name, it->name)) {
        const std::string parent = ParentOf(it->path);
        for (const av::ViewItem& o : items_) // 视图里的同目录条目（文件夹与资产混排）
            if (o.key != it->key && ParentOf(o.path) == parent && EqualCI(o.name, name)) {
                err = tr("assets.rename.exists");
                break;
            }
        if (err.empty()) { // 视图外的同名（类型过滤 / 搜索态没列出）：问盘
            std::error_code ec;
            if (fs::exists(fs::path(db.ProjectRoot()) / fs::path(parent) / fs::path(name), ec))
                err = tr("assets.rename.exists");
        }
    }
    if (err.empty() && name != it->name) {
        bool ok;
        if (it->isDir) {
            std::string nd;
            ok = db.RenameFolder(it->path, name, &nd);
            if (ok) { // 目录改名：导航状态与选区跟着新路径走
                RemapDir(it->path, nd);
                const uint64_t nk = av::PathKey(nd);
                sel_.Clear();
                sel_.SelectOnly(nk), sel_.SetFocus(nk);
                treeScrollToCurrent_ = true;
            }
        } else {
            AssetEntry* e = db.FindByGuid(it->key);
            ok = e && !e->missing && db.Rename(*e, ParentOf(it->path) + "/" + name);
        }
        if (!ok) err = tr("assets.rename.failed");
    }
    if (!err.empty()) {
        renameErr_ = err;
        SetNotice(err, true);
        renameRefocus_ = true; // 把键盘焦点收回输入框
        return;
    }
    CloseRename();
}

// ------------------------------------------------------------ 删除 ----
// D10：单个资产维持即时删除（现状）；文件夹或多选弹确认
void AssetBrowserPanel::RequestDelete(EditorApp& app) {
    pendingDelete_.clear();
    for (uint64_t key : sel_.SelectedInOrder(order_))
        if (const av::ViewItem* it = FindItem(key)) pendingDelete_.push_back(*it);
    if (pendingDelete_.empty()) return;
    size_t folders = 0;
    for (const av::ViewItem& it : pendingDelete_)
        if (it.isDir) ++folders;
    if (pendingDelete_.size() == 1 && folders == 0) {
        DoDelete(app);
        return;
    }
    CloseRename();
    deleteOpen_ = true;
}

void AssetBrowserPanel::DoDelete(EditorApp& app) {
    using lemon::editor::loc::tr;
    AssetDatabase& db = app.Ctx().Assets();
    size_t n = 0;
    for (const av::ViewItem& it : pendingDelete_) {
        if (AssetDatabase::IsLayoutRoot(it.path)) continue; // 布局根不可删
        if (it.isDir) {
            std::error_code ec;
            const bool gone =
                db.RemoveFolder(it.path) > 0 ||
                !fs::exists(fs::path(db.ProjectRoot()) / fs::path(it.path), ec);
            if (gone) ++n;
        } else if (AssetEntry* e = db.FindByGuid(it.key)) {
            if (!e->missing && db.Remove(*e)) ++n;
        }
    }
    pendingDelete_.clear();
    sel_.Clear();
    CloseRename();
    app.RescanAssets(); // 立即出表 + 推 removed 事件（GPU 缩略图等消费者同帧收口）
    SetNotice(loc::trFmt("assets.del.done_fmt", {std::to_string(n)}), n == 0);
}

// ------------------------------------------------------------ 导航 ----
void AssetBrowserPanel::NavigateTo(const std::string& dir) {
    if (dir == currentDir_) return;
    back_.push_back(currentDir_); // ""（根）也在历史里
    if (back_.size() > 64) back_.erase(back_.begin());
    fwd_.clear();
    SetDir(dir);
}

void AssetBrowserPanel::SetDir(const std::string& dir) {
    if (dir == currentDir_) return;
    currentDir_ = dir;
    sel_.Clear(); // 换目录清选（ADR-024 D6：操作栏的「已选 N / 删除」不指向看不见的项）
    CloseRename();
    scrollToTop_ = true;
    treeScrollToCurrent_ = true;
    for (std::string a = ParentOf(dir); !a.empty() && a != "Assets"; a = ParentOf(a))
        expanded_.insert(a); // 跳转后自动展开祖先
}

void AssetBrowserPanel::GoBack() {
    if (back_.empty()) return;
    fwd_.push_back(currentDir_);
    const std::string to = back_.back();
    back_.pop_back();
    SetDir(to);
}

void AssetBrowserPanel::GoForward() {
    if (fwd_.empty()) return;
    back_.push_back(currentDir_);
    const std::string to = fwd_.back();
    fwd_.pop_back();
    SetDir(to);
}

void AssetBrowserPanel::GoUp() {
    if (currentDir_.empty()) return;
    const std::string parent = ParentOf(currentDir_);
    NavigateTo(parent == "Assets" ? std::string() : parent);
}

// ------------------------------------------------------------ 键盘 ----
// 资源窗口为焦点窗口时（ADR-024 §4.7）：输入框聚焦 / 有弹层 / 拖放进行中全部让位
void AssetBrowserPanel::HandleKeys(EditorApp& app) {
    ImGuiIO& io = ImGui::GetIO();
    if (ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel))
        return;
    if (io.WantTextInput || ImGui::GetCurrentContext()->DragDropActive) return;
    if (!ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) return;
    const bool hasItems = !order_.empty();
    const bool shift = io.KeyShift;
    if (hasItems) {
        int dx = 0, dy = 0;
        if (view_ == View::Grid) {
            if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false)) dx = -1;
            if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, false)) dx = 1;
            if (ImGui::IsKeyPressed(ImGuiKey_UpArrow, false)) dy = -1;
            if (ImGui::IsKeyPressed(ImGuiKey_DownArrow, false)) dy = 1;
            if ((dx != 0 || dy != 0) && gridCols_ > 0)
                sel_.MoveGrid(dx, dy, gridCols_, order_, shift);
        } else {
            if (ImGui::IsKeyPressed(ImGuiKey_UpArrow, false)) dy = -1;
            if (ImGui::IsKeyPressed(ImGuiKey_DownArrow, false)) dy = 1;
            if (dy != 0) sel_.MoveLinear(dy, order_, shift);
        }
        if (dx != 0 || dy != 0) scrollToFocus_ = true;
        // Home / End：有焦点项 = 冲到头 / 尾；无焦点项 = 落在首 / 末项（MoveLinear 的
        // 「无焦点按行进方向对侧进入」对这两个键是反的）
        if (ImGui::IsKeyPressed(ImGuiKey_Home, false)) {
            sel_.MoveLinear(sel_.Focus() == 0 ? 1 : -(int)order_.size(), order_, shift);
            scrollToFocus_ = true;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_End, false)) {
            sel_.MoveLinear(sel_.Focus() == 0 ? -1 : (int)order_.size(), order_, shift);
            scrollToFocus_ = true;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
            ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false)) {
            if (const av::ViewItem* f = FindItem(sel_.Focus())) OpenItem(app, *f);
        }
        if (ImGui::IsKeyPressed(ImGuiKey_F2, false))
            StartRename(app, sel_.Count() == 1 ? sel_.Sole() : sel_.Focus());
    }
    bool del = ImGui::IsKeyPressed(ImGuiKey_Delete, false);
#ifdef __APPLE__
    del = del || ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Backspace); // mac：Cmd+Backspace
#endif
    if (del) {
        if (!sel_.Empty()) RequestDelete(app);
        return;
    }
    if (hasItems && ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_A)) {
        sel_.SelectAll(order_);
        if (sel_.Focus() == 0) sel_.SetFocus(order_.front());
    }
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_F)) focusSearchNext_ = true;
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_I)) app.MenuImportAsset();
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_N))
        NewFolder(app, DestDir());
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_LeftBracket)) GoBack();
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_RightBracket)) GoForward();
    if (ImGui::IsKeyPressed(ImGuiKey_Backspace, false)) GoUp();
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) { // 退出搜索 → 清空选择
        if (!filter_.empty())
            filter_.clear();
        else
            sel_.Clear();
    }
}

// ------------------------------------------------------------ 冒烟探针 ----
int AssetBrowserPanel::FocusIndexForTest() const {
    const uint64_t f = sel_.Focus();
    if (f == 0) return -1;
    for (size_t i = 0; i < order_.size(); ++i)
        if (order_[i] == f) return (int)i;
    return -1;
}

ImGuiID AssetBrowserPanel::NavIdForTest() const { return ImGui::GetCurrentContext()->NavId; }

// ================================================================ 表格区 ====
void AssetBrowserPanel::RenderTableGrid(EditorApp& app, const AssetEntry& e) {
    using lemon::editor::loc::tr;
    // 内嵌区/浮动窗共用的表格渲染（M6a 批② T1）。缓存按 guid+hash 键（两处
    // 同时显示不同表时交替重读，小文件可接受）；写回 = WriteFileAtomic + 主动
    // Rescan（FileWatcher 防抖已修 F-15，同帧主动扫描去重）；EnterPlay 快照语义
    // ——改动下次 Enter Play 生效（提示行交代）。
    if (tableGuid_ != e.guid || tableHash_ != e.hash) {
        tableGuid_ = e.guid;
        tableHash_ = e.hash;
        editRow_ = editCol_ = -1;
        std::ifstream f(app.Ctx().Assets().AbsolutePath(e), std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        table_ = assets::ParseTableJson(text);
    }
    if (!table_.ok) {
        ImGui::TextColored(theme::kTextError, "%s",
                           loc::trFmt("assets.table.parse_error_fmt", {table_.error}).c_str());
        return;
    }

    const int rows = (int)table_.rows.size();
    const int cols = (int)table_.Cols();
    ImGui::TextDisabled("%s", loc::trFmt("assets.table.summary_fmt",
                                         {e.FileName(), std::to_string(rows),
                                          std::to_string(cols)})
                                .c_str());
    if (app.Ctx().Playing())
        ImGui::TextDisabled("%s", tr("assets.table.playing_hint"));
    if (!tableError_.empty())
        ImGui::TextColored(theme::kTextError, "%s", tableError_.c_str());
    // #38：红字持久到下次提交成功（tryCommit 成功分支才 clear）——原渲染后当帧
    // clear，16ms 后消失，用户无从得知失败原因（错误路径等于不可见）

    // ScrollX + SizingFixedFit：列宽 = 内容宽，超窗横向滚动（T1 反馈批——19 列
    // 表在内嵌区/窄窗横向不可达）；行号列 + ScrollFreeze(1,1) 双向钉住（宽表
    // 横滚时行号/列头恒可见）。
    // 反馈批②（2026-09-26 用户五点）：
    //   #3 行高——CellPadding.y 加厚（行随内容+padding 长高，整格天然可点）；
    //   #4 表头固定——外高恒占余量（-2px 防缘溢出），滚动恒归表格内部；表格
    //       一旦高过所在窗口，滚动升格为窗口级、冻结失效（列头随窗滚走的根因）；
    //   #1/#2/#5 Excel 语义——整格热区（Selectable SpanAvailWidth）双击进入编辑；
    //       Enter 或点别处（失焦）= 保存退出；Esc = 弃改。
    const ImGuiTableFlags flags =
        ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg |
        ImGuiTableFlags_Borders | ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingFixedFit;
    const float gridH = std::max(ImGui::GetContentRegionAvail().y - 2.0f,
                                 ImGui::GetTextLineHeightWithSpacing() * 2.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding,
                        ImVec2(6.0f, ImGui::GetStyle().CellPadding.y * 2.5f));
    if (!ImGui::BeginTable("cells", cols + 1, flags, ImVec2(0.0f, gridH))) {
        ImGui::PopStyleVar();
        return;
    }
    ImGui::TableSetupScrollFreeze(1, 1); // 行号列 + 列头行钉住
    ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed,
                            ImGui::GetTextLineHeight() * 2.4f);
    for (int c = 0; c < cols; ++c)
        ImGui::TableSetupColumn(table_.rows[0][c].c_str());
    ImGui::TableHeadersRow();

    // 编辑提交即写盘 + Rescan → entries_ 重建，本帧不得再触碰 e（选中条目下帧
    // 按 guid 重找）。committed 置位后跳出双循环。提交失败（超限/写盘）也退出
    // 编辑态：红字已交代原因，重双击再改（半激活无焦点的僵尸编辑态更绕）。
    bool committed = false;
    std::string* editCell = nullptr;
    if (editRow_ >= 1 && editRow_ < rows && editCol_ >= 0 && editCol_ < cols)
        editCell = &table_.rows[editRow_][editCol_];
    auto tryCommit = [&]() {
        const std::string prev = *editCell;
        *editCell = editBuf_;
        assets::TableData chk = assets::NormalizeTable(table_.rows); // 单格长度上限在此裁决
        if (!chk.ok) {
            *editCell = prev;
            tableError_ = loc::trFmt("assets.table.rejected_fmt", {chk.error});
        } else {
            const std::filesystem::path p(app.Ctx().Assets().AbsolutePath(e));
            const std::string json = assets::TableToJson(p.stem().string(), chk.rows);
            if (!json.empty() && WriteFileAtomic(p.string(), json + "\n")) {
                tableError_.clear();
                app.RescanAssets();
                tableGuid_ = 0; // 缓存失效：下帧按新 hash 重读
                committed = true;
            } else {
                *editCell = prev;
                tableError_ = loc::trFmt("assets.table.write_fail_fmt", {p.string()});
            }
        }
        editRow_ = editCol_ = -1;
    };
    for (int r = 1; r < rows && !committed; ++r) {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0); // 行号列（数据行自 1 起）
        ImGui::TextDisabled("%d", r);
        for (int c = 0; c < cols && !committed; ++c) {
            ImGui::TableSetColumnIndex(c + 1);
            std::string& cell = table_.rows[r][c];
            ImGui::PushID(r * (int)assets::kTableMaxCols + c);
            if (editRow_ == r && editCol_ == c) {
                if (editJustStarted_) { // 首帧抢焦点（IME 中文输入前提）
                    ImGui::SetKeyboardFocusHere();
                    editJustStarted_ = false;
                }
                const bool done = ImGui::InputText(
                    "##cell", &editBuf_,
                    ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
                if (done || ImGui::IsItemDeactivated())
                    tryCommit(); // Enter / 点别处失焦 = 保存（Excel 语义）
                else if (ImGui::IsKeyPressed(ImGuiKey_Escape, false))
                    editRow_ = editCol_ = -1; // Esc = 弃改
            } else {
                // 整格热区：文字项只盖文本宽，宽列空白处双击无响应（反馈 #1 根因）
                ImGui::Selectable(cell.c_str(), false, ImGuiSelectableFlags_SpanAvailWidth);
                if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                    editRow_ = r;
                    editCol_ = c;
                    editBuf_ = cell;
                    editJustStarted_ = true;
                }
            }
            ImGui::PopID();
        }
    }
    ImGui::EndTable();
    ImGui::PopStyleVar();
}

void AssetBrowserPanel::DrawTableArea(EditorApp& app, const AssetEntry& e) {
    using lemon::editor::loc::tr;
    // .tab 内嵌表格区（M6a 批② T1 / ADR-012 D1）：快速预览 + 单格微调。可操作
    // 面不足时「放大编辑」/双击资产开浮动窗（不加新面板，05 §3 面板集冻结不破）。
    if (!ImGui::CollapsingHeader(tr("assets.table.view_header"),
                                 ImGuiTreeNodeFlags_DefaultOpen)) {
        tableOpen_ = false;
        return;
    }
    tableOpen_ = true;
    ImGui::SameLine();
    if (ImGui::SmallButton(tr("assets.table.enlarge"))) {
        tableWinOpen_ = true;
        tableWinGuid_ = e.guid;
    }
    testhooks::Stash("assets.table", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    RenderTableGrid(app, e);
}

void AssetBrowserPanel::DrawTableEditorWindow(EditorApp& app) {
    using lemon::editor::loc::tr;
    // 浮动放大编辑器（T1 反馈批）：双击 .tab /「放大编辑」打开。按需工具窗
    //（不进面板注册表/DockBuilder）；NoSavedSettings = 不落 imgui.ini（冒烟
    // ini 漂移面不扩）。标题 ### 钉 ID——切换目标表窗口不重建。
    AssetDatabase& db = app.Ctx().Assets();
    const AssetEntry* e = db.FindByGuid(tableWinGuid_);
    if (!e || e->missing || e->type != AssetType::Table) {
        tableWinOpen_ = false; // 资产被删/重导入异常 → 自动关窗
        return;
    }
    ImGui::SetNextWindowSize(ImVec2(1040.0f, 560.0f), ImGuiCond_Appearing);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing,
                            ImVec2(0.5f, 0.5f));
    const std::string title =
        loc::trFmt("assets.table.editor_title_fmt", {e->FileName()}) + "###TableEditor";
    if (!ImGui::Begin(title.c_str(), &tableWinOpen_, ImGuiWindowFlags_NoSavedSettings |
                                                        ImGuiWindowFlags_NoScrollbar)) {
        ImGui::End();
        return;
    }
    // Esc 关窗（无编辑进行时；编辑中的 Esc 归 InputText 弃改路径）
    if (editRow_ < 0 && ImGui::IsKeyPressed(ImGuiKey_Escape, false) &&
        ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows))
        tableWinOpen_ = false;
    testhooks::Stash("assets.tableWin", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    RenderTableGrid(app, *e);
    ImGui::End();
}

} // namespace lemon::editor
