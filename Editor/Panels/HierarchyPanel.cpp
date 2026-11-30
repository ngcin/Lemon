// Lemon 编辑器 — Hierarchy 面板（M4.md §2.2）
// 数据源：Scene 实体遍历 + Hierarchy 父子链（ECS/Hierarchy.h 维护）。
// 验收点：拖拽成环被拒（SetParent 引擎侧拒绝 + Console 告警）；Play 中切数据源 M4.3。
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "App/EditorApp.h"
#include "Components/CoreComponents.h"
#include "Components/LightComponents.h" // M15 批⑧：Light2D 行类型图标（ecs::Light2D）
#include "Components/UiComponents.h"
#include "Core/Log.h"
#include "ECS/Hierarchy.h"
#include "ECS/SceneMembership.h" // 批⑩：Play 态场景组分组依据（kSceneFlagDontDestroyOnLoad/句柄）
#include "Components/RenderComponents.h"
#include "Interaction/ViewportRenderer.h"
#include "Layers/TilemapLayerOps.h" // M12 批⑤a：图层建/删/复制/排序/重命名
#include "Scripting/ScriptBox.h"
#include "Tooling/AssetView.h" // M15 批⑧：次级字号 / 截断文本 / 空态 / 行内绘制（M11 共用件）
#include "Tooling/LayerIcons.h" // M12 批⑤a：图层眼睛/锁矢量图标（瓦片面板共用）
#include "Tooling/TestHooks.h"
#include "Tooling/Theme.h"
#include "EditorContext.h"
#include "Localization/Localization.h"
#include "Panels/BuiltInPanels.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "misc/cpp/imgui_stdlib.h"

namespace lemon::editor {
namespace {

// 性能批②探针：LEMON_BENCH_UI_PROBE=1 时累计本面板整帧耗时（静态一次性读 env）
UiPanelProbe g_hierProbe;
const bool g_hierProbeOn = std::getenv("LEMON_BENCH_UI_PROBE") != nullptr;

const char* DisplayName(ecs::Scene& s, ecs::Entity e) {
    static char buf[40];
    const ecs::Meta* m = s.TryGet<ecs::Meta>(e);
    if (m && m->tag[0]) {
        std::snprintf(buf, sizeof(buf), "%s", m->tag);
        return buf;
    }
    std::snprintf(buf, sizeof(buf), "Entity_%llu", (unsigned long long)(e.id & 0xFFFFFFFFull));
    return buf;
}

// C3 手测：搜索忽略大小写（ASCII tolower 后子串匹配；非 ASCII 字节段原样比较，
// 中文等不受影响）。AssetBrowser 过滤器同款语义。
const char* StrIStr(const char* hay, const char* needle) {
    if (!needle[0]) return hay;
    for (const char* h = hay; *h; ++h) {
        const char* a = h;
        const char* b = needle;
        while (*a && *b &&
               std::tolower((unsigned char)*a) == std::tolower((unsigned char)*b)) {
            ++a;
            ++b;
        }
        if (!*b) return h;
    }
    return nullptr;
}

} // namespace

UiPanelProbe HierarchyPanelProbe() { return g_hierProbe; }

void HierarchyPanel::StartRename(ecs::Scene& s, ecs::Entity e) {
    renaming_ = e;
    renameFocus_ = true;
    if (const ecs::Meta* m = s.TryGet<ecs::Meta>(e)) renameBuf_ = m->tag;
    else renameBuf_.clear();
}

void HierarchyPanel::CommitRename(EditorApp& app, ecs::Entity e, bool apply) {
    EditorContext& ctx = app.Ctx();
    if (apply && !renameBuf_.empty()) {
        ecs::Scene& s = ctx.ActiveScene();
        if (ecs::Meta* m = s.TryGet<ecs::Meta>(e)) {
            // tag[24] 截断保护（CopyTag24 = UTF-8 边界对齐——半字符会存档期 316 崩）
            // + 变更才落（避免空操作进 Undo/置脏）
            char next[24] = {};
            ecs::CopyTag24(next, renameBuf_);
            if (std::strcmp(next, m->tag) != 0) {
                const ecs::ComponentMeta* cm = ecs::ComponentRegistry::Instance().Find("Meta");
                std::vector<uint8_t> before =
                    cm ? ctx.SnapshotComponent(e, cm->id) : std::vector<uint8_t>{};
                std::memcpy(m->tag, next, sizeof(next));
                ctx.MarkSceneDirty();
                if (!ctx.Playing() && cm)
                    ctx.PushPropertyUndo("重命名实体", m->guid, cm->id, std::move(before),
                                         ctx.SnapshotComponent(e, cm->id));
            }
        }
    }
    renaming_ = ecs::Entity::Null();
}

void HierarchyPanel::OnGui(EditorApp& app) {
    using lemon::editor::loc::tr;
    const auto probeT0 = std::chrono::steady_clock::now();
    const auto probeAccum = [&]() {
        if (g_hierProbeOn) {
            g_hierProbe.totalMs += std::chrono::duration<double, std::milli>(
                                       std::chrono::steady_clock::now() - probeT0)
                                       .count();
            ++g_hierProbe.frames;
        }
    };
    // 窗口标题本地化；### 后段（=Name()）保窗口身份/停靠/ini 不随语言变
    if (!BeginPanelWindow(app, Name(),
                          ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar)) {
        probeAccum(); // 折叠帧也计（折叠时几乎为零——本身即归因信号）
        return;
    }
    EditorContext& ctx = app.Ctx();
    ecs::Scene& scene = ctx.ActiveScene();
    // 批⑫ #32：场景代数锚（ActiveScene 指针——换场景/进出 Play 即切换）变化时
    // 清 openedOnce_：首见默认展开记录只需在单场景渲染会话内有效，原只增不清
    //（Play 期 spawn 实体 id 逐条入集 = 无界单调增长）
    if (&scene != openedOnceScene_) {
        openedOnce_.clear();
        openedOnceScene_ = &scene;
        renamingLayer_ = 0;
        layerDeletePending_ = 0;
        layerDeleteTarget_ = 0;
    }

    // 重命名态自愈：实体没了（删除/Undo/切场景）→ 静默退出编辑
    if (!renaming_.IsNull() && !scene.Alive(renaming_)) renaming_ = ecs::Entity::Null();
    // M12 批⑤a：图层重命名态自愈（删除/Undo/换场景）
    if (renamingLayer_ != 0) {
        ecs::TilemapData* tm = scene.Tilemap();
        if (!tm || !tm->LayerById(renamingLayer_)) renamingLayer_ = 0;
    }
    // F2：图层选中优先进入图层重命名；否则实体主选中（§4-7）
    if (renaming_.IsNull() && renamingLayer_ == 0 &&
        ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) &&
        ImGui::IsKeyPressed(ImGuiKey_F2, false)) {
        if (ctx.SelectedLayerId() != 0) {
            if (ecs::TilemapData* tm = scene.Tilemap()) StartLayerRename(*tm, ctx.SelectedLayerId());
        } else if (!ctx.Primary().IsNull()) {
            StartRename(scene, ctx.Primary());
        }
    }
    DrawLayerDialogs(app);
    // 图层级快捷键（Del / Ctrl+D）：仅层选中、非 Play、无弹窗/文本输入
    {
        const ImGuiIO& io = ImGui::GetIO();
        const bool popupOpen =
            ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
        if (!ctx.Playing() && !io.WantTextInput && !popupOpen && ctx.SelectedLayerId() != 0 &&
            ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows)) {
            if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_D))
                DuplicateLayerForTest(app, ctx.SelectedLayerId());
            if (ImGui::IsKeyPressed(ImGuiKey_Delete, false))
                RequestLayerDelete(app, ctx.SelectedLayerId());
        }
    }

    // 工具行：搜索 + 创建
    ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x - 118);
    ImGui::InputTextWithHint("##search", tr("hier.search_hint"), &filter_);
    ImGui::PopItemWidth();
    ImGui::SameLine();
    if (ImGui::Button(tr("hier.create"))) ImGui::OpenPopup("create_entity");
    if (ImGui::BeginPopup("create_entity")) {
        // M15 批⑧（D7）：菜单行内图标（真实快捷键由文案键拆出、第二实参右对齐）
        if (ui::MenuItemIcon(app, IconKind::Entity, tr("hier.create_empty"))) {
            const std::string before = ctx.SnapshotSceneJson();
            ecs::Entity ne = ctx.CreateEntity("Empty");
            ctx.Select(ne, false);
            if (!ctx.Playing()) ctx.PushStructuralUndo("创建实体", before);
        }
        if (ui::MenuItemIcon(app, IconKind::Sprite, tr("hier.create_sprite"))) {
            const std::string before = ctx.SnapshotSceneJson();
            ecs::Entity ne = ctx.CreateSpriteEntity("Sprite");
            ctx.Select(ne, false);
            if (!ctx.Playing()) ctx.PushStructuralUndo("创建实体", before);
        }
        if (ui::MenuItemIcon(app, IconKind::AssetRml, tr("hier.create_ui_doc"))) // 批③d 前置 T4
            uiDocPickOpen_ = true; // 先选 .rml 再建实体（取消 = 不建）
        ImGui::EndPopup();
    }

    // 批③d 前置 T4：UI Document 创建弹窗——列项目内 .rml 资产，选中即建实体挂
    // UIDocument（guid 真源）；取消/空列表 = 不建实体（防"空 UI 实体"堆积）。
    // 弹窗 ID = 本地化标题（OpenPopup/BeginPopupModal 同帧同字符串共用）
    const char* uiPickId = tr("hier.ui_pick_title");
    if (uiDocPickOpen_) {
        uiDocPickOpen_ = false;
        ImGui::OpenPopup(uiPickId);
    }
    if (ImGui::BeginPopupModal(uiPickId, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted(tr("hier.ui_pick_body"));
        ImGui::Separator();
        bool any = false;
        for (const auto& en : ctx.Assets().Entries()) {
            if (en.type != AssetType::Rml || en.missing) continue;
            any = true;
            if (ImGui::Selectable(en.relPath.c_str())) {
                const std::string before = ctx.SnapshotSceneJson();
                ecs::Entity ne = ctx.CreateEntity("UIDocument");
                ecs::UIDocument& ud = ctx.ActiveScene().Emplace<ecs::UIDocument>(ne);
                ud.sourceAssetGuid = en.guid;
                ctx.Select(ne, false);
                ctx.MarkSceneDirty();
                if (!ctx.Playing()) ctx.PushStructuralUndo("创建 UI Document", before);
                LEMON_LOG("创建 UIDocument 实体（%s）——进 Play 声明式装载",
                          en.relPath.c_str());
                ImGui::CloseCurrentPopup();
            }
        }
        if (!any)
            ImGui::TextDisabled("%s", tr("hier.ui_pick_empty"));
        ImGui::Separator();
        if (ImGui::Button(tr("common.cancel"))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    ImGui::Separator();
    // 滚动条按需出现（曾挂 AlwaysVerticalScrollbar：空列表也常驻——手测反馈移除）
    ImGui::BeginChild("tree", ImVec2(0, 0), ImGuiChildFlags_None);
    bool listEmpty = false; // M15 批⑧（D8/D9）：空态已画 → 底部快捷键提示不画
    // M15 批⑧（D1）：行距 24（22 行盒 + 2）/ 缩进 14 每级（ADR-030 P12：以 EditorUI 为准）
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,
                        ImVec2(ImGui::GetStyle().ItemSpacing.x, 2.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_IndentSpacing, 14.0f);
    // M15 批⑧（D4）：搜索态计数行（26 高，随列表滚动）：左「N 个匹配」/ 右「Esc 清除」
    if (!filter_.empty()) {
        uint32_t matches = 0;
        scene.Each([&](ecs::Entity e) {
            const ecs::Hierarchy* h = scene.TryGet<ecs::Hierarchy>(e);
            if (h && !h->parent.IsNull() && scene.Alive(h->parent)) return;
            if (PassFilter(scene, e, filter_.c_str()) || SubtreeMatches(scene, e, filter_.c_str()))
                ++matches;
        });
        const ImVec2 p = ImGui::GetCursorScreenPos();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        {
            av::SecondaryFontScope sfs;
            const float w = ImGui::GetContentRegionAvail().x;
            const std::string cnt = loc::trFmt("hier.search_result_fmt", {std::to_string(matches)});
            const char* clr = loc::tr("hier.search_clear_hint");
            const ImU32 c = ImGui::ColorConvertFloat4ToU32(theme::kTextDim);
            dl->AddText(ImVec2(p.x, p.y + 4.0f), c, cnt.c_str());
            dl->AddText(ImVec2(p.x + w - ImGui::CalcTextSize(clr).x, p.y + 4.0f), c, clr);
        }
        ImGui::Dummy(ImVec2(0.0f, 26.0f));
        if (!ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Escape, false))
            filter_.clear(); // Esc 清空（搜索框未在编辑时）
    }

    // M12 批⑤a：树顶「瓦片地图」合成组（有图才出现；搜索态不显示）
    tilemapGroupDrawn_ = false;
    {
        if (TilemapGroupVisibleForTest(scene, filter_.c_str())) {
            DrawTilemapGroup(app);
            tilemapGroupDrawn_ = true;
        }
    }

    if (ctx.Playing() && filter_.empty()) {
        // 批⑩：Play 态场景组显示（编辑态/过滤态路径逐字节不变——R3）
        DrawPlaySceneGroups(app);
    } else if (filter_.empty()) {
        // 性能批②：根一次收集（O(N) TryGet，~0.05ms@万级）。全部为叶（平铺海）且
        // 超阈值 → ImGuiListClipper 只提交可见行——万级全画曾是 ui 段 87% 占比。
        // 带父子结构的场景走原递归（clipper 行号假设每根恰好一行）。
        constexpr size_t kClipThreshold = 256;
        rootCache_.clear();
        bool anyChildren = false;
        scene.Each([&](ecs::Entity e) {
            const ecs::Hierarchy* h = scene.TryGet<ecs::Hierarchy>(e);
            if (h && !h->parent.IsNull() && scene.Alive(h->parent)) return; // 非根
            rootCache_.push_back(e);
            if (h && !h->firstChild.IsNull() && scene.Alive(h->firstChild))
                anyChildren = true;
        });
        if (rootCache_.empty() && !tilemapGroupDrawn_) {
            listEmpty = true; // 供底部提示行判空（T6）
            // M15 批⑧（D8）：空场景两行空态 + 「创建实体」动作（打开既有创建弹层，下一帧生效）
            if (av::EmptyState(loc::tr("hier.empty_title"), loc::tr("hier.empty_hint"),
                               loc::tr("hier.empty_action")))
                // 弹层 ID 归属面板窗口（本处是 "tree" 子窗口，字符串 ID 作用域不同）
                ImGui::OpenPopup(ImGui::GetCurrentWindow()->ParentWindow->GetID("create_entity"));
        } else if (!anyChildren && rootCache_.size() > kClipThreshold) {
            ImGuiListClipper clip;
            clip.Begin((int)rootCache_.size());
            while (clip.Step())
                for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i)
                    DrawNodeRow(app, rootCache_[(size_t)i]);
        } else {
            for (ecs::Entity e : rootCache_) DrawNode(app, e, scene.Has<ecs::Hierarchy>(e));
        }
    } else {
        scene.Each([&](ecs::Entity e) {
            const ecs::Hierarchy* h = scene.TryGet<ecs::Hierarchy>(e);
            if (h && !h->parent.IsNull() && scene.Alive(h->parent)) return; // 非根
            if (PassFilter(scene, e, filter_.c_str()) || SubtreeMatches(scene, e, filter_.c_str()))
                DrawNode(app, e, scene.Has<ecs::Hierarchy>(e));
        });
    }

    // 空区右键 / 拖放摘根。NoOpenOverItems：右键行条目时禁开本菜单——否则与
    // BeginPopupContextItem(node_ctx) 同帧双触发，后开者关掉前者，行右键永远
    // 只见"创建"两项（C5/C6 手测"没有摘根/删除"的真因；无渲染 imgui 最小程序
    // 复现：不带 flag 时 node_ctx=0/hierarchy_bg=1，带 flag 反转）
    if (ImGui::BeginPopupContextWindow("hierarchy_bg", ImGuiPopupFlags_NoOpenOverItems)) {
        // C1：空区创建进 Undo（对齐"+ 创建"弹窗三行快照写法——此前漏推，
        // 创建后 Ctrl+Z 报"栈空"）
        if (ui::MenuItemIcon(app, IconKind::Entity, tr("hier.ctx_create_empty"))) {
            const std::string before = ctx.SnapshotSceneJson();
            ecs::Entity ne = ctx.CreateEntity("Empty");
            ctx.Select(ne, false);
            if (!ctx.Playing()) ctx.PushStructuralUndo("创建实体", before);
        }
        if (ui::MenuItemIcon(app, IconKind::Sprite, tr("hier.ctx_create_sprite"))) {
            const std::string before = ctx.SnapshotSceneJson();
            ecs::Entity ne = ctx.CreateSpriteEntity("Sprite");
            ctx.Select(ne, false);
            if (!ctx.Playing()) ctx.PushStructuralUndo("创建实体", before);
        }
        if (ui::MenuItemIcon(app, IconKind::AssetRml, tr("hier.ctx_create_ui_doc"))) // 批③d 前置 T4（空区右键同 "+ 创建"）
            uiDocPickOpen_ = true;
        ImGui::EndPopup();
    }
    // C2：点空白清选（干净左击 = 非拖拽收尾、不落在任何条目上；与 SceneView
    // 点空白清选同语义）。拖拽位移阈值 3px：行拖挂接的释放不算点击。
    if (ImGui::IsWindowHovered() && !ImGui::IsAnyItemHovered() &&
        ImGui::IsMouseReleased(ImGuiMouseButton_Left) &&
        ImGui::GetIO().MouseDragMaxDistanceSqr[0] < 9.0f)
        ctx.ClearSelection();
    // 空白区显式拖放目标（Dummy 占满剩余区）：窗口级 BeginDragDropTarget 实际
    // 测的是 LastItemData（= 最后一行树节点）——树不满一屏时拖到真空白处无
    // 任何 target，子节点拖不出来（单根场景实抓）。Dummy 以 id=0 提交
    //（ItemAdd(bb, 0)）：HoveredRect 照置 → BeginDragDropTarget 走
    // GetIDFromRectangle 回退命中空白区；HoveredId 只记 id≠0 的 item，
    // 故 IsAnyItemHovered 不受影响（C2 点空白清选 / NoOpenOverItems 空区
    // 右键菜单照旧）。仍放在 C2 之后：防御性顺序，语义零耦合。
    const ImVec2 blank = ImGui::GetContentRegionAvail();
    if (blank.y > 0.0f) {
        ImGui::Dummy(blank);
        if (ImGui::BeginDragDropTarget()) { // 拖到空白 = 摘根
            if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("LemonEntity")) {
                ecs::Entity dropped{};
                std::memcpy(&dropped, p->Data, sizeof(dropped));
                const std::string before = ctx.SnapshotSceneJson();
                if (SceneSetParent(scene, dropped, ecs::Entity::Null())) {
                    ctx.MarkSceneDirty();
                    if (!ctx.Playing()) ctx.PushStructuralUndo("脱离父级", before);
                }
            }
            ImGui::EndDragDropTarget();
        }
    }
    // M15 批⑧（D9）：底部快捷键提示（覆盖在列表下缘；空态不画）
    if (!listEmpty) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImGuiStyle& st = ImGui::GetStyle();
        const ImVec2 wp = ImGui::GetWindowPos();
        const float w = ImGui::GetWindowWidth(), h = ImGui::GetWindowHeight();
        dl->AddLine(ImVec2(wp.x + st.WindowPadding.x, wp.y + h - 24.0f),
                    ImVec2(wp.x + w - st.WindowPadding.x, wp.y + h - 24.0f),
                    ImGui::ColorConvertFloat4ToU32(ImVec4(theme::kBorder.x, theme::kBorder.y,
                                                          theme::kBorder.z, 0.6f)));
        av::SecondaryFontScope sfs;
        dl->AddText(ImVec2(wp.x + st.WindowPadding.x + 4.0f, wp.y + h - 20.0f),
                    ImGui::ColorConvertFloat4ToU32(theme::kTextDim), loc::tr("hier.shortcut_hints"));
    }
    ImGui::PopStyleVar(2);
    ImGui::EndChild();
    EndPanelWindow();
    probeAccum();
}

// 批⑩：Play 态场景组渲染（SceneMembership.h「编辑器按位分组显示归批⑩」预留位
// 兑现）。Unity 式分组：DDOL 根置顶合成组（位在根——批⑦ D1 根位式，根无祖先 =
// 位检查即 lineage）→ 已装载档案组按记录序（装载序；isLoaded=false 不显示 =
// 异步 staging 期新档天然隐藏）→ 未指派兜底组（防御显示，运行时装载路径不应
// 出现）。未指派根显示归并活动组（Play 中编辑器新建实体无打标——Unity 心智
// 模型；仅显示面语义，生命周期不变：下次 Single 换场同被清）。组内全叶 >256
// 走 clipper（与编辑态同阈同性质——bench-survivor 万级平铺 Play 态受益者保形）。
void HierarchyPanel::DrawPlaySceneGroups(EditorApp& app) {
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    EditorContext& ctx = app.Ctx();
    ecs::Scene& scene = ctx.ActiveScene();
    ecs::World& world = ctx.ActiveWorld();

    // 根收集与编辑态同判据（父缺失/父亡 = 根）
    rootCache_.clear();
    scene.Each([&](ecs::Entity e) {
        const ecs::Hierarchy* h = scene.TryGet<ecs::Hierarchy>(e);
        if (h && !h->parent.IsNull() && scene.Alive(h->parent)) return; // 非根
        rootCache_.push_back(e);
    });

    const uint32_t recN = world.SceneRecordCount();
    // 句柄 → 记录索引：记录数 = 场景数（个位量级），线性扫即可（发号单调但不
    // 与 vector 索引显式绑定，不偷懒假设 handle == index+1）
    const auto recIndexOf = [&](uint32_t handle) -> int {
        for (uint32_t i = 0; i < recN; ++i)
            if (const ecs::World::SceneRecord* r = world.SceneRecordAt(i);
                r && r->handle == handle)
                return (int)i;
        return -1;
    };
    // review F1（2026-10-09）：仅**已装载**记录入组——句柄指向未装载记录 = 异常
    // 态（Single 清场同帧销毁非 DDOL 实体、staging 实体在独立 registry，合法
    // 流程到不了），真出现时落兜底组可见，不静默隐没
    const auto loadedIdx = [&](uint32_t handle) -> int {
        const int i = recIndexOf(handle);
        if (i < 0) return -1;
        const ecs::World::SceneRecord* r = world.SceneRecordAt((uint32_t)i);
        return r && r->isLoaded ? i : -1;
    };
    const uint32_t activeHandle = world.ActiveSceneHandle();
    const int activeIdx = activeHandle != ecs::kSceneHandleUnassigned
                              ? loadedIdx(activeHandle)
                              : -1;

    std::vector<uint32_t> ddol, unassigned;
    std::vector<std::vector<uint32_t>> groups(recN);
    std::vector<char> groupHasChildren(recN, 0);
    bool ddolHasChildren = false, unassignedHasChildren = false;
    const auto rootHasKids = [&](ecs::Entity e) {
        const ecs::Hierarchy* h = scene.TryGet<ecs::Hierarchy>(e);
        return h && !h->firstChild.IsNull() && scene.Alive(h->firstChild);
    };
    for (uint32_t i = 0; i < rootCache_.size(); ++i) {
        const ecs::Entity e = rootCache_[i];
        const ecs::SceneMembership* m = scene.TryGet<ecs::SceneMembership>(e);
        const bool kids = rootHasKids(e);
        if (m && (m->flags & ecs::kSceneFlagDontDestroyOnLoad)) {
            ddol.push_back(i);
            ddolHasChildren |= kids;
            continue;
        }
        const uint32_t h = m ? m->scene : ecs::kSceneHandleUnassigned;
        int gi = h != ecs::kSceneHandleUnassigned ? loadedIdx(h) : -1;
        if (gi < 0 && h == ecs::kSceneHandleUnassigned) gi = activeIdx; // 无句柄 → 活动组
        if (gi >= 0) {
            groups[(size_t)gi].push_back(i);
            groupHasChildren[(size_t)gi] = groupHasChildren[(size_t)gi] || kids;
        } else {
            unassigned.push_back(i); // 未知/未装载句柄且无活动档案可归并——兜底组
            unassignedHasChildren |= kids;
        }
    }

    constexpr size_t kClipThreshold = 256; // 性②：与编辑态平铺同阈
    const auto drawGroup = [&](const char* label, bool accent,
                               const std::vector<uint32_t>& idx, bool hasChildren) {
        // 组头：活动场 accent 着色，其余微降不透明度（层级弱于实体行）
        ImGui::PushStyleColor(ImGuiCol_Text,
                              accent ? theme::kAccent
                                     : ImVec4(theme::kText.x, theme::kText.y,
                                              theme::kText.z, 0.72f));
        { // M15 批⑧（D5）：组头头框（tableHead 圆角 3）——先铺底再画文字，文本 / 分隔线语义不变（P9）
            const ImVec2 p = ImGui::GetCursorScreenPos();
            const float w = ImGui::GetContentRegionAvail().x;
            const float h = ImGui::CalcTextSize(label).y;
            ImGui::GetWindowDrawList()->AddRectFilled(
                ImVec2(p.x - 4.0f, p.y - 2.0f), ImVec2(p.x + w + 4.0f, p.y + h + 2.0f),
                ImGui::ColorConvertFloat4ToU32(theme::kTableHead), 3.0f);
        }
        ImGui::TextUnformatted(label);
        ImGui::PopStyleColor();
        ImGui::Separator();
        if (idx.empty()) return;
        if (!hasChildren && idx.size() > kClipThreshold) {
            ImGuiListClipper clip;
            clip.Begin((int)idx.size());
            while (clip.Step())
                for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i)
                    DrawNodeRow(app, rootCache_[idx[(size_t)i]]);
        } else {
            for (uint32_t i : idx)
                DrawNode(app, rootCache_[i], scene.Has<ecs::Hierarchy>(rootCache_[i]));
        }
    };

    if (!ddol.empty())
        drawGroup(tr("hier.group_ddol"), false, ddol, ddolHasChildren);
    for (uint32_t i = 0; i < recN; ++i) {
        const ecs::World::SceneRecord* r = world.SceneRecordAt(i);
        if (!r || !r->isLoaded) continue;
        drawGroup(trFmt("hier.scene_header", {r->name, std::to_string(groups[i].size())})
                      .c_str(),
                  r->handle == activeHandle, groups[i], groupHasChildren[i] != 0);
    }
    if (!unassigned.empty())
        drawGroup(tr("hier.group_unassigned"), false, unassigned, unassignedHasChildren);
}

bool HierarchyPanel::PassFilter(ecs::Scene& s, ecs::Entity e, const char* filter) {
    if (!filter[0]) return true;
    const ecs::Meta* m = s.TryGet<ecs::Meta>(e);
    return m && StrIStr(m->tag, filter) != nullptr; // C3：忽略大小写
}

bool HierarchyPanel::SubtreeMatches(ecs::Scene& s, ecs::Entity e, const char* filter) {
    // #35：递归全子树（原只看直接子节点——A→B→C→D 搜 D 名时 SubtreeMatches(A)
    // 只验 B，根被过滤掉后匹配实体永不可见）。深度帽 64 防坏档环链（SubtreeSizeOf
    // 同款），命中即短路。
    if (!filter[0]) return true;
    return SubtreeMatchesRec(s, e, filter, 0);
}

bool HierarchyPanel::SubtreeMatchesRec(ecs::Scene& s, ecs::Entity e, const char* filter,
                                       int depth) {
    if (depth > 64) return false; // 环链防线（正常树高远低于此）
    const ecs::Hierarchy* h = s.TryGet<ecs::Hierarchy>(e);
    if (!h) return false;
    for (ecs::Entity c = h->firstChild; !c.IsNull() && s.Alive(c);) {
        if (PassFilter(s, c, filter)) return true;
        if (SubtreeMatchesRec(s, c, filter, depth + 1)) return true;
        const ecs::Hierarchy* ch = s.TryGet<ecs::Hierarchy>(c);
        c = ch && !ch->next.IsNull() ? ch->next : ecs::Entity::Null();
    }
    return false;
}

bool HierarchyPanel::DrawNodeRow(EditorApp& app, ecs::Entity e) {
    using lemon::editor::loc::tr;
    EditorContext& ctx = app.Ctx();
    ecs::Scene& scene = ctx.ActiveScene();

    const ecs::Hierarchy* h = scene.TryGet<ecs::Hierarchy>(e);
    ecs::Entity first = h && !h->firstChild.IsNull() && scene.Alive(h->firstChild)
                            ? h->firstChild
                            : ecs::Entity::Null();
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow |
                               ImGuiTreeNodeFlags_OpenOnDoubleClick |
                               ImGuiTreeNodeFlags_SpanAvailWidth;
    if (first.IsNull()) flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    if (ctx.IsSelected(e)) flags |= ImGuiTreeNodeFlags_Selected;
    if (!first.IsNull() && openedOnce_.insert(e.id).second)
        flags |= ImGuiTreeNodeFlags_DefaultOpen; // 首见节点默认展开

    // M4.7b 行前类型图标：Prefab 实例 > 带脚本 > 精灵 > Light2D > 空实体（M15 批⑧ 前插光照）
    const ecs::Meta* meta = scene.TryGet<ecs::Meta>(e);
    const IconKind icon = meta && meta->prefabId                  ? IconKind::AssetPrefab
                          : scene.Has<scripting::ScriptBox>(e)    ? IconKind::Script
                          : scene.Has<ecs::SpriteRenderer>(e)     ? IconKind::Sprite
                          : scene.Has<ecs::Light2D>(e)            ? IconKind::Sun
                                                                  : IconKind::Entity;
    const bool nodeOpen =
        ImGui::TreeNodeEx((void*)(uintptr_t)e.id, flags, "     %s", DisplayName(scene, e));
    // --smoke-ui 定位：行矩形（键 "hier.<tag>"；未命名实体不登记）
    if (testhooks::Enabled() && meta && meta->tag[0])
        testhooks::Stash((std::string("hier.") + meta->tag).c_str(), ImGui::GetItemRectMin(),
                         ImGui::GetItemRectMax(), ImGui::IsItemHovered());
    // ---- M15 批⑧（D2）：行渲染层——整行底色盖掉 ImGui 自绘的箭头 / 叶圆点 / 标签，再自绘。
    //      全部只走 drawlist：TreeNodeEx 之后不得提交任何 item（选中 / 双击改名 / 拖源 / 拖靶 /
    //      右键全依赖 LastItemData = 本行）----
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImGuiStyle& st = ImGui::GetStyle();
        const ImVec2 rowMin = ImGui::GetItemRectMin();
        const ImVec2 winPos = ImGui::GetWindowPos();
        const bool rowHover = ImGui::IsItemHovered();
        const bool rowSel = ctx.IsSelected(e);
        const bool searching = !filter_.empty();
        const bool searchHit = !searching || PassFilter(scene, e, filter_.c_str());
        const ecs::SceneMembership* sm = scene.TryGet<ecs::SceneMembership>(e);
        const bool hasBadge = sm && (sm->flags & ecs::kSceneFlagDontDestroyOnLoad);
        auto col = [](const ImVec4& c) { return ImGui::ColorConvertFloat4ToU32(c); };
        // 整行底色（含缩进左侧 4px、圆角 3、24 高）；主选中另加 2px accent 左条
        const float rowL = winPos.x + st.WindowPadding.x - 4.0f;
        const float rowR = winPos.x + ImGui::GetWindowWidth() - st.WindowPadding.x + 4.0f;
        const ImVec2 b0(rowL, rowMin.y - 1.0f), b1(rowR, rowMin.y + 23.0f);
        // 选中底 kSelectRow 半透明（α0.60）：先铺不透明 kBgDeep 再叠，防原生箭头/标签透出（
        // 终色与面板底直接叠同值——ChildBg = kBgDeep）
        if (rowSel) dl->AddRectFilled(b0, b1, col(theme::kBgDeep), 3.0f);
        dl->AddRectFilled(b0, b1,
                          col(rowSel   ? theme::kSelectRow
                              : rowHover ? theme::kBgHover
                                         : theme::kBgDeep),
                          3.0f);
        if (rowSel && ctx.Primary() == e)
            dl->AddRectFilled(ImVec2(b0.x, b0.y), ImVec2(b0.x + 2.0f, b1.y), col(theme::kAccent),
                              1.0f);
        // chevron（有子才画；叶子留空 = 原型同款）
        if (!first.IsNull())
            ui::DrawIconAt(app, nodeOpen ? IconKind::ChevronDown : IconKind::ChevronRight,
                           ImVec2(rowMin.x + 12.0f, rowMin.y + 11.0f), 16.0f,
                           col(rowSel ? theme::kTextBright : theme::kTextDim));
        // 类型图标（16px；Prefab / 精灵 accent、Light 警示黄、其余正文；搜索态非命中变暗）
        const ImVec4 iconCol = !searchHit ? theme::kTextDim
                               : icon == IconKind::Sun ? theme::kTextWarn
                               : (icon == IconKind::AssetPrefab || icon == IconKind::Sprite)
                                     ? theme::kAccent
                                     : theme::kText;
        ui::DrawIconAt(app, icon, ImVec2(rowMin.x + 30.0f, rowMin.y + 11.0f), 16.0f, col(iconCol));
        // 名称（主字号）：搜索命中段 accent / 非命中祖先变暗 / 选中亮字；超宽省略号
        const char* name = DisplayName(scene, e);
        const float nameX = rowMin.x + 44.0f;
        const float avail = std::max(0.0f, rowR - 8.0f - nameX - (hasBadge ? 44.0f : 0.0f));
        const ImU32 nameCol = col(!searchHit ? theme::kTextDim
                                 : rowSel   ? theme::kTextBright
                                            : theme::kText);
        int mi = -1;
        if (searching && searchHit) { // 首个 ASCII 不区分大小写命中位置
            for (const char* p = name; *p && mi < 0; ++p) {
                const char* a = p;
                const char* b = filter_.c_str();
                while (*a && *b) {
                    const int ca = (unsigned char)*a < 0x80 ? std::tolower((unsigned char)*a)
                                                            : (unsigned char)*a;
                    const int cb = (unsigned char)*b < 0x80 ? std::tolower((unsigned char)*b)
                                                            : (unsigned char)*b;
                    if (ca != cb) break;
                    ++a;
                    ++b;
                }
                if (!*b) mi = (int)(p - name);
            }
        }
        if (mi >= 0 && ImGui::CalcTextSize(name).x <= avail) { // 命中段三段着色（放得下才分）
            const std::string pre(name, (size_t)mi);
            const std::string hit(name + mi, filter_.size());
            const std::string post(name + mi + filter_.size());
            float x = nameX;
            dl->AddText(ImVec2(x, rowMin.y), nameCol, pre.c_str());
            x += ImGui::CalcTextSize(pre.c_str()).x;
            dl->AddText(ImVec2(x, rowMin.y), col(theme::kAccent), hit.c_str());
            x += ImGui::CalcTextSize(hit.c_str()).x;
            dl->AddText(ImVec2(x, rowMin.y), nameCol, post.c_str());
        } else {
            av::DrawTextEllipsified(dl, nameX, rowMin.y, name, avail, nameCol);
        }
    }
    // 批⑩：DDOL 徽标——membership 位在根（批⑦ D1 根位式），行尾右对齐小徽
    //（DDOL 组头已置顶归组，行徽 = 逐行可视确认；过滤态平铺同样生效）
    if (const ecs::SceneMembership* sm = scene.TryGet<ecs::SceneMembership>(e);
        sm && (sm->flags & ecs::kSceneFlagDontDestroyOnLoad)) {
        const char* tag = tr("hier.ddol_badge");
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 p0 = ImGui::GetItemRectMin(), p1 = ImGui::GetItemRectMax();
        const ImVec2 ts = ImGui::CalcTextSize(tag);
        const float padX = ImGui::GetStyle().FramePadding.x;
        const float lh = ImGui::GetTextLineHeight();
        const float cy = (p0.y + p1.y) * 0.5f;
        const float bw = ts.x + padX, bh = lh * 0.95f;
        dl->AddRectFilled(
            ImVec2(p1.x - padX - bw, cy - bh * 0.5f), ImVec2(p1.x - padX, cy + bh * 0.5f),
            ImGui::ColorConvertFloat4ToU32(ImVec4(theme::kAccent.x, theme::kAccent.y,
                                                  theme::kAccent.z, 0.22f)),
            3.0f);
        dl->AddText(ImVec2(p1.x - padX - bw + padX * 0.5f, cy - lh * 0.5f),
                    ImGui::ColorConvertFloat4ToU32(theme::kAccent), tag);
    }
    if (ImGui::IsItemHovered() && ImGui::IsMouseReleased(ImGuiMouseButton_Left))
        ctx.Select(e, ImGui::GetIO().KeyCtrl); // Ctrl 点选 = 增删选；主选中 = 末位
    // 叶子节点双击 = 重命名（§4-7；父节点双击已被 展开/收起 占用——其用 F2/右键）
    if (first.IsNull() && ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0))
        StartRename(scene, e);
    // 重命名行（节点下一行内联输入：Enter 提交 / ESC 取消 / 点别处 = 提交）
    if (!renaming_.IsNull() && e == renaming_) {
        if (renameFocus_) {
            ImGui::SetKeyboardFocusHere();
            renameFocus_ = false;
        }
        ImGui::SetNextItemWidth(-1);
        const bool committed = ImGui::InputText(
            "##rename", &renameBuf_, ImGuiInputTextFlags_EnterReturnsTrue |
                                        ImGuiInputTextFlags_AutoSelectAll);
        if (ImGui::IsItemActive() && ImGui::IsKeyPressed(ImGuiKey_Escape, false))
            CommitRename(app, e, false);
        else if (committed || ImGui::IsItemDeactivated())
            CommitRename(app, e, true);
    }
    if (ImGui::BeginDragDropSource()) {
        ImGui::SetDragDropPayload("LemonEntity", &e, sizeof(e));
        ImGui::TextUnformatted(DisplayName(scene, e));
        ImGui::EndDragDropSource();
    }
    static const bool dbg_dnd = std::getenv("LEMON_SMOKE_UI_DEBUG") != nullptr;
    if (dbg_dnd && (GImGui->DragDropActive ||
                    (GImGui->FrameCount >= 90 && GImGui->FrameCount <= 97))) {
        ImGuiContext& g = *GImGui;
        const ImRect& rb = g.LastItemData.Rect;
        std::printf(
            "[dnd] f=%u row=%llx tag='%s' hovRect=%d skip=%d rect=(%.0f,%.0f)-(%.0f,%.0f) "
            "mouse=(%.0f,%.0f) hovWin='%s' hovUnder='%s' prev=%llx cur=%llx own=%d "
            "srcId=%llx lastId=%llx rootEq=%d dtype='%s' dfc=%d ren=%d scroll=%.0f\n",
            g.FrameCount, (unsigned long long)(e.id & 0xFFFFFFFF),
            meta && meta->tag[0] ? meta->tag : "?",
            (g.LastItemData.StatusFlags & ImGuiItemStatusFlags_HoveredRect) ? 1 : 0,
            g.CurrentWindow->SkipItems ? 1 : 0,
            rb.Min.x, rb.Min.y, rb.Max.x, rb.Max.y,
            g.IO.MousePos.x, g.IO.MousePos.y,
            g.HoveredWindow ? g.HoveredWindow->Name : "-",
            g.HoveredWindowUnderMovingWindow ? g.HoveredWindowUnderMovingWindow->Name : "-",
            (unsigned long long)g.DragDropAcceptIdPrev,
            (unsigned long long)g.DragDropAcceptIdCurr,
            g.IO.MouseDownOwned[0] ? 1 : 0,
            (unsigned long long)g.DragDropPayload.SourceId,
            (unsigned long long)g.LastItemData.ID,
            g.HoveredWindowUnderMovingWindow &&
                    g.CurrentWindow->RootWindowDockTree ==
                        g.HoveredWindowUnderMovingWindow->RootWindowDockTree
                ? 1 : 0,
            g.DragDropPayload.DataType,
            g.DragDropPayload.DataFrameCount,
            renaming_ == e ? 1 : 0,
            g.CurrentWindow->Scroll.y);
    }
    if (ImGui::BeginDragDropTarget()) { // 拖到我身上 = 挂为我的子（成环被引擎拒绝）
        if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("LemonEntity")) {
            ecs::Entity dropped{};
            std::memcpy(&dropped, p->Data, sizeof(dropped));
            const std::string before = ctx.SnapshotSceneJson();
            if (std::getenv("LEMON_SMOKE_UI_DEBUG"))
                std::printf("[smoke-ui dbg] drop: dropped=%llx onto=%llx\n",
                            (unsigned long long)(dropped.id & 0xFFFFFFFF),
                            (unsigned long long)(e.id & 0xFFFFFFFF));
            if (SceneSetParent(scene, dropped, e)) {
                ctx.MarkSceneDirty();
                if (!ctx.Playing()) ctx.PushStructuralUndo("挂接父子", before);
            }
        }
        ImGui::EndDragDropTarget();
    }
    // 弹窗 ID 按节点隔离：node_ctx 曾全节点共享一个 ID——NoOpenOverItems 修复
    // 让菜单首次真正可见时暴露：每个节点的调用点都向同一弹窗提交内容 → 菜单
    // 按实体数整份重复 + 同名条目 conflicting ID 报错框（Inspector 字段级/
    // AssetBrowser DrawItem 同样靠 PushID 保唯一，本面板此前漏）
    ImGui::PushID((const void*)(uintptr_t)e.id);
    if (ImGui::BeginPopupContextItem("node_ctx")) {
        using lemon::editor::loc::tr;
        ctx.Select(e, false);
        if (ui::MenuItemIcon(app, IconKind::Rename, tr("hier.rename_f2"), "F2"))
            StartRename(scene, e);
        if (ui::MenuItemIcon(app, IconKind::Duplicate, tr("hier.duplicate_ctrl_d"),
                             "Ctrl+D")) {
            // C1 同类：右键"复制"此前漏推结构轨（Ctrl+D 键路有——不对称）
            const std::string before = ctx.SnapshotSceneJson();
            ecs::Entity copy = ctx.DuplicateEntity(e);
            if (!copy.IsNull()) {
                ctx.Select(copy, false);
                if (!ctx.Playing()) ctx.PushStructuralUndo("复制实体", before);
            }
        }
        if (ui::MenuItemIcon(app, IconKind::Detach, tr("hier.detach"))) {
            const std::string before = ctx.SnapshotSceneJson();
            if (SceneDetach(scene, e)) {
                ctx.MarkSceneDirty();
                if (!ctx.Playing()) ctx.PushStructuralUndo("脱离父级", before);
            }
        }
        ImGui::Separator();
        if (ui::MenuItemIcon(app, IconKind::AssetPrefab, tr("hier.make_prefab"), nullptr,
                             false, !ctx.Playing())) {
            const std::string before = ctx.SnapshotSceneJson();
            if (ctx.MakePrefabFrom(e)) ctx.PushStructuralUndo("Prefab 化", before);
        }
        ImGui::Separator();
        if (ui::MenuItemIcon(app, IconKind::Delete, tr("hier.delete_del"), "Del")) {
            const std::string before = ctx.SnapshotSceneJson();
            ctx.DestroyEntityTree(e);
            if (!ctx.Playing()) ctx.PushStructuralUndo("删除实体", before);
        }
        ImGui::EndPopup();
    }
    ImGui::PopID();

    return nodeOpen;
}

void HierarchyPanel::DrawNode(EditorApp& app, ecs::Entity e, bool /*hasHierarchy*/) {
    // 行体内自行 TryGet<Hierarchy>（拆分后本参数仅保留调用点签名不变）
    EditorContext& ctx = app.Ctx();
    ecs::Scene& scene = ctx.ActiveScene();

    // TreePop 配对依据 = TreeNodeEx 提交时"有孩子"，不能事后重查：行内拖放会
    // 当场改父子（摘走独子 → 已 push 却不 pop；拖入叶子 → 未 push 却 pop），
    // 两者都触发 ImGui "Missing TreePop()" 栈断言（missingTresPop.scene 实抓）
    const ecs::Hierarchy* h0 = scene.TryGet<ecs::Hierarchy>(e);
    const bool hadChildren =
        h0 && !h0->firstChild.IsNull() && scene.Alive(h0->firstChild);

    const bool nodeOpen = DrawNodeRow(app, e);
    const ecs::Hierarchy* h = scene.TryGet<ecs::Hierarchy>(e);
    const ecs::Entity first = h && !h->firstChild.IsNull() && scene.Alive(h->firstChild)
                                  ? h->firstChild
                                  : ecs::Entity::Null();
    if (nodeOpen && hadChildren) {
        for (ecs::Entity c = first; !c.IsNull();) {
            const ecs::Hierarchy* ch = scene.TryGet<ecs::Hierarchy>(c);
            ecs::Entity next = ch && !ch->next.IsNull() && scene.Alive(ch->next) ? ch->next
                                                                                 : ecs::Entity::Null();
            if (PassFilter(scene, c, filter_.c_str()) ||
                SubtreeMatches(scene, c, filter_.c_str()))
                DrawNode(app, c, true);
            c = next;
        }
        ImGui::TreePop();
    }
}

// ============================================================ 图层 UI（批⑤a）====
// 树顶「瓦片地图」合成组：组头（计数 + 新建）→ 线上层行 → 「实体」分隔线 →
// 线下层行。数组序 = 叠放序；拖行 = 插到目标行之前并沿用目标段；拖到分隔线
// 上半 = 实体之上、下半 = 实体之下。结构操作全部走 SnapshotSceneJson +
// PushStructuralUndo（Play 中禁用）；眼睛/锁行内切换不换段。

namespace {
struct LayerDragPayload {
    uint32_t id = 0;
};
constexpr const char* kLayerPayload = "LemonLayer";
} // namespace

bool HierarchyPanel::TilemapGroupVisibleForTest(const ecs::Scene& scene, const char* filter) {
    if (filter && *filter) return false; // 搜索态不显示组
    const ecs::TilemapData* tm = scene.Tilemap();
    return tm && !tm->layers.empty();
}

void HierarchyPanel::StartLayerRename(ecs::TilemapData& tm, uint32_t layerId) {
    ecs::TilemapLayer* l = tm.LayerById(layerId);
    if (!l) return;
    renaming_ = ecs::Entity::Null(); // 与实体重命名互斥
    renamingLayer_ = layerId;
    layerRenameFocus_ = true;
    layerRenameBuf_ = l->name;
}

void HierarchyPanel::CommitLayerRename(EditorApp& app, bool apply) {
    EditorContext& ctx = app.Ctx();
    ecs::TilemapData* tm = ctx.ActiveScene().Tilemap();
    const uint32_t id = renamingLayer_;
    renamingLayer_ = 0;
    if (!apply || !tm || id == 0) return;
    ecs::TilemapLayer* l = tm->LayerById(id);
    if (!l || l->name == layerRenameBuf_) return;
    if (!ctx.RenameTilemapLayer(id, layerRenameBuf_))
        LEMON_WARN("图层重命名失败：名字为空/重复/超长（%s）", layerRenameBuf_.c_str());
}

bool HierarchyPanel::CreateLayerInternal(EditorApp& app, const std::string& name,
                                         uint64_t tilesetGuid) {
    EditorContext& ctx = app.Ctx();
    if (ctx.Playing()) return false;
    ecs::TilemapData* tm = ctx.ActiveScene().Tilemap();
    if (!tm) return false;
    if (!layers::NameValid(*tm, name, 0)) {
        LEMON_WARN("新建图层失败：名字为空/重复/超长（%s）", name.c_str());
        return false;
    }
    return ctx.CreateTilemapLayer(name, tilesetGuid);
}

bool HierarchyPanel::DeleteLayerNow(EditorApp& app, uint32_t layerId) {
    EditorContext& ctx = app.Ctx();
    if (!ctx.DeleteTilemapLayer(layerId)) return false;
    if (renamingLayer_ == layerId) renamingLayer_ = 0;
    return true;
}

void HierarchyPanel::RequestLayerDelete(EditorApp& app, uint32_t layerId) {
    EditorContext& ctx = app.Ctx();
    if (ctx.Playing()) return;
    ecs::TilemapData* tm = ctx.ActiveScene().Tilemap();
    ecs::TilemapLayer* l = tm ? tm->LayerById(layerId) : nullptr;
    if (!l) return;
    if (layers::CountPainted(*l) > 0) {
        layerDeletePending_ = layerId; // 下一帧根窗口弹确认（报格数）
        return;
    }
    DeleteLayerNow(app, layerId);
}

void HierarchyPanel::ToggleLayerEnabled(EditorApp& app, uint32_t layerId) {
    EditorContext& ctx = app.Ctx();
    ecs::TilemapData* tm = ctx.ActiveScene().Tilemap();
    ecs::TilemapLayer* l = tm ? tm->LayerById(layerId) : nullptr;
    if (!l) return;
    ctx.SetTilemapLayerEnabled(layerId, !l->enabled);
}

bool HierarchyPanel::CreateLayerForTest(EditorApp& app, const std::string& name) {
    const ecs::TilemapLayer* active = app.Ctx().ActiveLayer();
    return CreateLayerInternal(app, name, active ? active->tilesetGuid : 0);
}

bool HierarchyPanel::DuplicateLayerForTest(EditorApp& app, uint32_t layerId) {
    return app.Ctx().DuplicateTilemapLayer(layerId);
}

bool HierarchyPanel::DeleteLayerForTest(EditorApp& app, uint32_t layerId) {
    return DeleteLayerNow(app, layerId); // 与确认弹窗「删除」同一落点
}

bool HierarchyPanel::RenameLayerForTest(EditorApp& app, uint32_t layerId,
                                        const std::string& name) {
    return app.Ctx().RenameTilemapLayer(layerId, name);
}

bool HierarchyPanel::MoveLayerToSideForTest(EditorApp& app, uint32_t layerId, bool above) {
    return app.Ctx().MoveTilemapLayerToSide(layerId, above);
}

void HierarchyPanel::ApplyLayerAction(EditorApp& app, const LayerRowAction& action) {
    EditorContext& ctx = app.Ctx();
    if (ctx.Playing()) return;
    ecs::TilemapData* tm = ctx.ActiveScene().Tilemap();
    if (!tm) return;
    switch (action.kind) {
        case LayerRowAction::Duplicate:
            DuplicateLayerForTest(app, action.layerId);
            break;
        case LayerRowAction::Delete:
            DeleteLayerNow(app, action.layerId);
            break;
        case LayerRowAction::MoveBefore:
            ctx.MoveTilemapLayerBefore(action.layerId, action.beforeId, action.above);
            break;
        case LayerRowAction::MoveToSide:
            ctx.MoveTilemapLayerToSide(action.layerId, action.above);
            break;
        case LayerRowAction::None:
            break;
    }
}

HierarchyPanel::LayerRowAction HierarchyPanel::DrawLayerSeparator(EditorApp& app) {
    using lemon::editor::loc::tr;
    LayerRowAction action;
    EditorContext& ctx = app.Ctx();
    ImGui::Spacing();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = std::max(1.0f, ImGui::GetContentRegionAvail().x);
    const float h = ImGui::GetTextLineHeight() + 6.0f;
    ImGui::InvisibleButton("##layer_sep", ImVec2(w, h));
    const ImVec2 p1{p.x + w, p.y + h};
    testhooks::Stash("hier.layer_sep", p, p1);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const char* label = tr("hier.entities_sep");
    const ImVec2 ts = ImGui::CalcTextSize(label);
    const float cy = p.y + h * 0.5f;
    const float cx = p.x + w * 0.5f;
    const ImU32 lineCol = ImGui::ColorConvertFloat4ToU32(
        ImVec4(theme::kTextDim.x, theme::kTextDim.y, theme::kTextDim.z, 0.42f));
    dl->AddLine(ImVec2(p.x + 4.0f, cy), ImVec2(cx - ts.x * 0.5f - 6.0f, cy), lineCol);
    dl->AddLine(ImVec2(cx + ts.x * 0.5f + 6.0f, cy), ImVec2(p1.x - 4.0f, cy), lineCol);
    dl->AddText(ImVec2(cx - ts.x * 0.5f, cy - ts.y * 0.5f),
                ImGui::ColorConvertFloat4ToU32(theme::kTextDim), label);
    if (!ctx.Playing() && ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* pay = ImGui::AcceptDragDropPayload(kLayerPayload)) {
            LayerDragPayload drag{};
            std::memcpy(&drag, pay->Data, sizeof(drag));
            action.kind = LayerRowAction::MoveToSide;
            action.layerId = drag.id;
            action.above = ImGui::GetIO().MousePos.y < cy; // 上半 = 实体之上
        }
        ImGui::EndDragDropTarget();
    }
    return action;
}

HierarchyPanel::LayerRowAction HierarchyPanel::DrawLayerRow(EditorApp& app,
                                                            ecs::TilemapLayer& layer,
                                                            size_t index) {
    using lemon::editor::loc::tr;
    LayerRowAction action;
    (void)index;
    EditorContext& ctx = app.Ctx();
    ecs::TilemapData* tm = ctx.ActiveScene().Tilemap();
    if (!tm) return action;
    const bool playing = ctx.Playing();
    const bool active = ctx.ActiveLayerId() == layer.id;
    const bool selected = ctx.SelectedLayerId() == layer.id;
    ImGui::PushID((int)layer.id);
    const ImGuiStyle& st = ImGui::GetStyle();
    const float iconW = ImGui::GetTextLineHeight() + 2.0f;
    const float iconsW = iconW * 2.0f + st.ItemSpacing.x;
    const float avail = std::max(96.0f, ImGui::GetContentRegionAvail().x);
    const float badgeW = active ? ImGui::CalcTextSize(tr("hier.layer_active")).x + 8.0f : 0.0f;
    const float nameW =
        std::max(48.0f, avail - iconsW - badgeW - st.ItemSpacing.x * 2.0f);
    const ImVec2 rowPos = ImGui::GetCursorScreenPos();
    if (ImGui::Selectable("##layer_row", selected, ImGuiSelectableFlags_AllowDoubleClick,
                          ImVec2(nameW, 0.0f))) {
        ctx.SelectLayer(layer.id);
        if (!playing && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
            StartLayerRename(*tm, layer.id);
    }
    const float rowH = ImGui::GetItemRectSize().y;
    testhooks::Stash((std::string("hier.layer.") + std::to_string(layer.id)).c_str(), rowPos,
                     ImVec2(rowPos.x + avail, rowPos.y + rowH));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    // M15 批⑧（D6）：选中层行左侧 4px / 2px accent 竖条（底由 Selectable 画 kSelectRow）
    if (selected)
        dl->AddRectFilled(ImVec2(rowPos.x - 4.0f, rowPos.y),
                          ImVec2(rowPos.x - 2.0f, rowPos.y + rowH),
                          ImGui::ColorConvertFloat4ToU32(theme::kAccent), 1.0f);
    const float textX = rowPos.x + st.FramePadding.x + 16.0f;
    const float textY = rowPos.y + (rowH - ImGui::GetTextLineHeight()) * 0.5f;
    const ImU32 textCol = ImGui::ColorConvertFloat4ToU32(
        layer.enabled ? theme::kText
                      : ImVec4(theme::kText.x, theme::kText.y, theme::kText.z, 0.55f));
    dl->PushClipRect(ImVec2(textX, rowPos.y), ImVec2(rowPos.x + nameW - 2.0f, rowPos.y + rowH),
                     true);
    dl->AddText(ImVec2(textX, textY), textCol, layer.name.c_str());
    dl->PopClipRect();
    if (active) {
        const char* badge = tr("hier.layer_active");
        const ImVec2 ts = ImGui::CalcTextSize(badge);
        const float bx = rowPos.x + nameW - badgeW + 2.0f;
        const float by = rowPos.y + (rowH - ts.y) * 0.5f;
        dl->AddRectFilled(ImVec2(bx - 3.0f, by - 1.0f), ImVec2(bx + ts.x + 3.0f, by + ts.y + 1.0f),
                          ImGui::ColorConvertFloat4ToU32(ImVec4(theme::kAccent.x, theme::kAccent.y,
                                                               theme::kAccent.z, 0.22f)),
                          3.0f);
        dl->AddText(ImVec2(bx, by), ImGui::ColorConvertFloat4ToU32(theme::kAccent), badge);
    }
    if (!playing && ImGui::BeginDragDropSource()) {
        LayerDragPayload drag{layer.id};
        ImGui::SetDragDropPayload(kLayerPayload, &drag, sizeof(drag));
        ImGui::TextUnformatted(layer.name.c_str());
        ImGui::EndDragDropSource();
    }
    if (!playing && ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* pay = ImGui::AcceptDragDropPayload(kLayerPayload)) {
            LayerDragPayload drag{};
            std::memcpy(&drag, pay->Data, sizeof(drag));
            if (drag.id != layer.id) {
                action.kind = LayerRowAction::MoveBefore;
                action.layerId = drag.id;
                action.beforeId = layer.id;
                action.above = layers::IsAbove(layer);
            }
        }
        ImGui::EndDragDropTarget();
    }
    if (!playing && ImGui::BeginPopupContextItem("layer_ctx")) {
        if (ctx.SelectedLayerId() != layer.id) ctx.SelectLayer(layer.id);
        // M15 批⑧（D7）：菜单行内图标 + 快捷键第二实参（enabled 语义照旧）
        if (ui::MenuItemIcon(app, IconKind::Rename, tr("hier.layer_rename_f2"), "F2"))
            StartLayerRename(*tm, layer.id);
        if (ui::MenuItemIcon(app, IconKind::Duplicate, tr("hier.layer_duplicate_ctrl_d"),
                             "Ctrl+D")) {
            action.kind = LayerRowAction::Duplicate;
            action.layerId = layer.id;
        }
        const bool above = layers::IsAbove(layer);
        if (ui::MenuItemIcon(app, IconKind::UpDir, tr("hier.layer_move_above"), nullptr, false,
                             !above)) {
            action.kind = LayerRowAction::MoveToSide;
            action.layerId = layer.id;
            action.above = true;
        }
        if (ui::MenuItemIcon(app, IconKind::ChevronDown, tr("hier.layer_move_below"), nullptr,
                             false, above)) {
            action.kind = LayerRowAction::MoveToSide;
            action.layerId = layer.id;
            action.above = false;
        }
        ImGui::Separator();
        if (ui::MenuItemIcon(app, IconKind::Delete, tr("hier.layer_delete_del"), "Del")) {
            if (layers::CountPainted(layer) > 0)
                layerDeletePending_ = layer.id; // 下一帧确认（报格数）
            else {
                action.kind = LayerRowAction::Delete;
                action.layerId = layer.id;
            }
        }
        ImGui::EndPopup();
    }
    // 行尾图标（眼睛 / 锁）——先画图标再画内联重命名，保证下一行从正确 Y 起
    const float iconsX = rowPos.x + avail - iconsW;
    ImGui::SetCursorScreenPos(ImVec2(iconsX, rowPos.y));
    const bool eyeClicked = ImGui::InvisibleButton("##eye", ImVec2(iconW, rowH));
    {
        const ImVec2 mn = ImGui::GetItemRectMin(), mx = ImGui::GetItemRectMax();
        ui::DrawEyeIcon(app, ImVec2((mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f), iconW * 0.5f,
                        layer.enabled,
                        ImGui::ColorConvertFloat4ToU32(layer.enabled ? theme::kText
                                                                     : theme::kTextDim));
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", tr(layer.enabled ? "hier.layer_hide" : "hier.layer_show"));
    const uint32_t layerIdForToggle = layer.id;
    if (eyeClicked) ToggleLayerEnabled(app, layerIdForToggle);
    const bool locked = ctx.LayerLocked(layer.id);
    ImGui::SetCursorScreenPos(ImVec2(iconsX + iconW + st.ItemSpacing.x, rowPos.y));
    const bool lockClicked = ImGui::InvisibleButton("##lock", ImVec2(iconW, rowH));
    {
        const ImVec2 mn = ImGui::GetItemRectMin(), mx = ImGui::GetItemRectMax();
        ui::DrawLockIcon(app, ImVec2((mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f), iconW * 0.5f,
                         locked,
                         ImGui::ColorConvertFloat4ToU32(locked ? theme::kTextWarn : theme::kTextDim));
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", tr(locked ? "hier.layer_unlock" : "hier.layer_lock"));
    if (lockClicked) ctx.SetLayerLocked(layer.id, !locked);
    if (!playing && renamingLayer_ == layer.id) {
        if (layerRenameFocus_) {
            ImGui::SetKeyboardFocusHere();
            layerRenameFocus_ = false;
        }
        ImGui::SetNextItemWidth(-1.0f);
        const bool committed = ImGui::InputText(
            "##layer_rename", &layerRenameBuf_,
            ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
        if (ImGui::IsItemActive() && ImGui::IsKeyPressed(ImGuiKey_Escape, false))
            CommitLayerRename(app, false);
        else if (committed || ImGui::IsItemDeactivated())
            CommitLayerRename(app, true);
    }
    ImGui::PopID();
    return action;
}

void HierarchyPanel::DrawTilemapGroup(EditorApp& app) {
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    EditorContext& ctx = app.Ctx();
    ecs::TilemapData* tm = ctx.ActiveScene().Tilemap();
    if (!tm || tm->layers.empty()) return;
    const bool playing = ctx.Playing();
    ImGui::PushID("tilemap_layers");
    const std::string label =
        trFmt("hier.tilemap_group_fmt", {std::to_string(tm->LayerCount())});
    { // M15 批⑧（D5）：组头头框（tableHead 圆角 3）；hier.tilemap_group 钩子与矩形来源不变
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float w = ImGui::GetContentRegionAvail().x;
        const float h = ImGui::CalcTextSize(label.c_str()).y;
        ImGui::GetWindowDrawList()->AddRectFilled(
            ImVec2(p.x - 4.0f, p.y - 2.0f), ImVec2(p.x + w + 4.0f, p.y + h + 2.0f),
            ImGui::ColorConvertFloat4ToU32(theme::kTableHead), 3.0f);
    }
    const bool open = ImGui::TreeNodeEx(
        "##tilemap_group", ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth,
        "  %s", label.c_str());
    testhooks::Stash("hier.tilemap_group", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    if (ImGui::BeginPopupContextItem("group_ctx")) {
        // M15 批⑧（D7）：菜单行内图标（enabled 语义照旧）
        if (ui::MenuItemIcon(app, IconKind::Add, tr("hier.layer_new"), nullptr, false, !playing))
            layerCreateOpen_ = true, layerCreateFocus_ = true;
        bool anyHidden = false, anyLocked = false;
        for (const ecs::TilemapLayer& l : tm->layers) {
            anyHidden |= !l.enabled;
            anyLocked |= ctx.LayerLocked(l.id);
        }
        if (ui::MenuItemIcon(app, IconKind::Eye, tr("hier.layer_show_all"), nullptr, false,
                             anyHidden)) {
            const std::string before = playing ? std::string() : ctx.SnapshotSceneJson();
            for (ecs::TilemapLayer& l : tm->layers) l.enabled = true;
            tm->RebuildMergedWalkable();
            ctx.MarkSceneDirty();
            if (!playing) ctx.PushStructuralUndo("显示全部图层", before);
        }
        if (ui::MenuItemIcon(app, IconKind::LockOpen, tr("hier.layer_unlock_all"), nullptr, false,
                             anyLocked)) {
            for (const ecs::TilemapLayer& l : tm->layers) ctx.SetLayerLocked(l.id, false);
        }
        ImGui::EndPopup();
    }
    ImGui::SameLine(ImGui::GetContentRegionMax().x - 26.0f);
    ImGui::BeginDisabled(playing);
    const bool plusClicked = ImGui::SmallButton("+");
    ImGui::EndDisabled();
    if (plusClicked && !playing) {
        layerCreateOpen_ = true;
        layerCreateFocus_ = true;
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", tr("hier.layer_new"));
    if (open) {
        const size_t above = layers::AboveCount(*tm);
        LayerRowAction action;
        for (size_t i = 0; i < above && i < tm->layers.size(); ++i) {
            const LayerRowAction a = DrawLayerRow(app, tm->layers[i], i);
            if (a.kind != LayerRowAction::None) action = a;
        }
        const LayerRowAction sep = DrawLayerSeparator(app);
        if (sep.kind != LayerRowAction::None) action = sep;
        for (size_t i = above; i < tm->layers.size(); ++i) {
            const LayerRowAction a = DrawLayerRow(app, tm->layers[i], i);
            if (a.kind != LayerRowAction::None) action = a;
        }
        // 末尾空白 = 移到线下段末（拖出组底的落点）
        const ImVec2 ep = ImGui::GetCursorScreenPos();
        const float ew = std::max(1.0f, ImGui::GetContentRegionAvail().x);
        ImGui::InvisibleButton("##layer_end", ImVec2(ew, 10.0f));
        if (!playing && ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload* pay = ImGui::AcceptDragDropPayload(kLayerPayload)) {
                LayerDragPayload drag{};
                std::memcpy(&drag, pay->Data, sizeof(drag));
                action.kind = LayerRowAction::MoveBefore;
                action.layerId = drag.id;
                action.beforeId = 0;
                action.above = false;
            }
            ImGui::EndDragDropTarget();
        }
        (void)ep;
        ApplyLayerAction(app, action);
        ImGui::TreePop();
    }
    ImGui::PopID();
    ImGui::Spacing();
}

void HierarchyPanel::DrawLayerDialogs(EditorApp& app) {
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    EditorContext& ctx = app.Ctx();
    ecs::TilemapData* tm = ctx.ActiveScene().Tilemap();
    if (!tm) {
        layerCreateOpen_ = false;
        layerDeletePending_ = 0;
        layerDeleteTarget_ = 0;
        return;
    }
    const char* createId = tr("hier.layer_create_title");
    if (layerCreateOpen_) {
        layerCreateOpen_ = false;
        const std::string base = layers::UniqueName(*tm, "Layer");
        std::snprintf(layerCreateName_, sizeof(layerCreateName_), "%s", base.c_str());
        const ecs::TilemapLayer* active = ctx.ActiveLayer();
        layerCreateTileset_ = active ? active->tilesetGuid : 0;
        layerCreateErr_.clear();
        layerCreateFocus_ = true;
        ImGui::OpenPopup(createId);
    }
    if (ImGui::BeginPopupModal(createId, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted(tr("hier.layer_create_name"));
        if (layerCreateFocus_) {
            ImGui::SetKeyboardFocusHere();
            layerCreateFocus_ = false;
        }
        ImGui::SetNextItemWidth(260.0f);
        ImGui::InputText("##layer_name", layerCreateName_, sizeof(layerCreateName_));
        ImGui::TextUnformatted(tr("hier.layer_create_tileset"));
        const AssetDatabase& db = ctx.Assets();
        const AssetEntry* cur =
            layerCreateTileset_ ? db.FindByGuid(layerCreateTileset_) : nullptr;
        const std::string preview =
            (cur && !cur->missing) ? cur->FileName() : tr("tilemap.no_tileset");
        ImGui::SetNextItemWidth(260.0f);
        if (ImGui::BeginCombo("##layer_tileset", preview.c_str())) {
            for (const AssetEntry& e : db.Entries()) {
                if (e.type != AssetType::Tileset || e.missing) continue;
                if (ImGui::Selectable(e.relPath.c_str(), e.guid == layerCreateTileset_))
                    layerCreateTileset_ = e.guid;
            }
            ImGui::EndCombo();
        }
        if (!layerCreateErr_.empty())
            ImGui::TextColored(theme::kTextError, "%s", layerCreateErr_.c_str());
        bool hasTileset = false;
        for (const AssetEntry& e : db.Entries())
            if (e.type == AssetType::Tileset && !e.missing) hasTileset = true;
        const bool canCreate = hasTileset && layerCreateName_[0] != '\0';
        ImGui::BeginDisabled(!canCreate);
        if (ImGui::Button(tr("hier.layer_create_btn"))) {
            if (CreateLayerInternal(app, layerCreateName_, layerCreateTileset_)) {
                ImGui::CloseCurrentPopup();
            } else {
                layerCreateErr_ = tr("hier.layer_create_failed");
            }
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(tr("common.cancel"))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    const char* deleteId = tr("hier.layer_delete_title");
    if (layerDeletePending_ != 0) {
        layerDeleteTarget_ = layerDeletePending_;
        layerDeletePending_ = 0;
        ImGui::OpenPopup(deleteId);
    }
    if (ImGui::BeginPopupModal(deleteId, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ecs::TilemapLayer* l = tm->LayerById(layerDeleteTarget_);
        if (!l) {
            layerDeleteTarget_ = 0;
            ImGui::CloseCurrentPopup();
        } else {
            const uint32_t painted = layers::CountPainted(*l);
            ImGui::TextUnformatted(trFmt("hier.layer_delete_body",
                                         {l->name, std::to_string(painted)})
                                       .c_str());
            ImGui::PushStyleColor(ImGuiCol_Button,
                                  ImVec4(theme::kTextError.x, theme::kTextError.y,
                                         theme::kTextError.z, 1.0f));
            if (ImGui::Button(tr("hier.layer_delete_btn"))) {
                DeleteLayerNow(app, layerDeleteTarget_);
                layerDeleteTarget_ = 0;
                ImGui::CloseCurrentPopup();
            }
            ImGui::PopStyleColor();
            ImGui::SameLine();
            if (ImGui::Button(tr("common.cancel"))) {
                layerDeleteTarget_ = 0;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
    }
}

} // namespace lemon::editor
