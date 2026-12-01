// Lemon 编辑器 — Inspector 面板（M4.md §2.2；内核 #6 消费端）
// 反射驱动：ComponentRegistry 字段表 + FieldEditorMeta 特性 → 控件；新增登记组件
// 零编辑器代码出现在此（验收点）。编辑直写组件 + ctx.dirty；
// Undo 属性轨 M4.2 接入（IsItemActivated/Deactivated 拖拽合并）。
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <type_traits>

#include "App/EditorApp.h"
#include "Assets/AssetDatabase.h"
#include "Assets/ControllerAsset.h" // assets::ParseControllerJson（AnimParams 具名化，批⑪ 七轮）
#include "Assets/ProjectWizard.h"   // IsCSharpKeyword（新建脚本校验链，review F29）
#include "Assets/TilesetAsset.h"    // M12 批⑤b：图层页 tileset 值域（越界回落）
#include "Layers/TilemapLayerOps.h" // M12 批⑤b：图层页统计/排序边界
#include "Components/BehaviorComponents.h"
#include "Components/CoreComponents.h"
#include "Components/LightComponents.h"
#include "Components/RenderComponents.h"
#include "Core/Log.h"
#include "ECS/ComponentRegistry.h"
#include "EditorContext.h"
#include "Localization/Localization.h"
#include "Panels/BuiltInPanels.h"
#include "Scripting/ScriptBox.h"
#include "Scripting/ScriptFieldBag.h"  // M8.5 批③：影子值袋读写
#include "Scripting/ScriptFieldMeta.h" // M8.5 批③：manifest 字段描述表
#include "Scripting/ScriptFieldValue.h"
#include "Scripting/ScriptHost.h"      // 批③：Play 态 field_get/set 桥
#include "Tooling/AssetView.h" // M15 批⑨：13px 次级字号 / 空态 / 截断文本
#include "Tooling/Icons.h"     // M15 批⑨：组件头类型图标 / 添加组件加号
#include "Tooling/TestHooks.h"
#include "Tooling/Theme.h"
#include "imgui.h"
#include "misc/cpp/imgui_stdlib.h"

namespace lemon::editor {
namespace {

using ecs::ComponentMeta;
using ecs::FieldEditorMeta;
using ecs::FieldHint;
using ecs::FieldMeta;
using ecs::FieldType;

const ecs::FieldEditorMeta& EdOf(const ComponentMeta& meta, uint16_t i) {
    static const ecs::FieldEditorMeta kNone{};
    return meta.editorMeta ? meta.editorMeta[i] : kNone;
}

bool ProtectedComponent(const char* name) {
    return std::strcmp(name, "Transform2D") == 0 || std::strcmp(name, "Meta") == 0 ||
           std::strcmp(name, "DestroyQueueTag") == 0;
}

// ---- 新建脚本（A 件二轮）路径辅助 ----
/// child 是否位于 parent 内（词法归一后逐组件比较；均须绝对路径）
bool PathWithin(std::filesystem::path child, std::filesystem::path parent) {
    child = child.lexically_normal();
    parent = parent.lexically_normal();
    auto c = child.begin();
    for (auto p = parent.begin(); p != parent.end(); ++c, ++p)
        if (c == child.end() || *c != *p) return false;
    return true;
}

/// 脚本目录 → C# 命名空间（相对 Game 根；段名净化——非法标识符段跳过，根 = 空
/// 即全局命名空间，与既有 GameMain/模板脚本约定一致）
std::string FolderNamespaceOf(const std::filesystem::path& dir,
                              const std::filesystem::path& gameDir) {
    std::error_code ec;
    const std::filesystem::path rel = std::filesystem::relative(dir, gameDir, ec);
    std::string ns;
    if (ec) return ns;
    for (const auto& seg : rel) {
        const std::string s = seg.generic_string();
        if (s == "." || s == "..") continue;
        std::string clean;
        for (char ch : s)
            if (std::isalnum((unsigned char)ch) || ch == '_') clean += ch;
        if (clean.empty() || std::isdigit((unsigned char)clean[0])) continue;
        ns += ns.empty() ? clean : "." + clean;
    }
    return ns;
}

/// 反射显示名映射（i18n 批4 §B）：组件/字段名来自 ComponentRegistry（英文注册名
/// = 序列化键，绝不能动），仅显示层本地化——key = "display.<Comp>" /
/// "display.<Comp>.<field>"（Editor/Strings/<lang>/display.json，中文术语与
/// Unity/Godot 官方简中对齐）。loc::tr 缺 key 返回 key 原文（带 "display." 前缀，
/// 不能直接显示）→ 命中判定：返回串与 key 相同（未命中）则回退原始反射名。
/// 未登记名每个进程只 WARN 一条（tr 内去重），界面仍显示英文原名，天然兜底。
const char* DisplayName(const char* comp, const char* field = nullptr) {
    const std::string key = field ? "display." + std::string(comp) + "." + field
                                  : "display." + std::string(comp);
    const char* t = loc::tr(key.c_str());
    return std::strcmp(t, key.c_str()) == 0 ? (field ? field : comp) : t;
}

/// M15 批⑯：组件分类显示名（「添加组件」弹层组头；键 insp.cat.*，zh/en 同键）。
/// 枚举序即弹层分组序（ComponentRegistry.h）
const char* CategoryLabel(ecs::ComponentCategory c) {
    switch (c) {
        case ecs::ComponentCategory::Core:        return loc::tr("insp.cat.core");
        case ecs::ComponentCategory::Rendering:   return loc::tr("insp.cat.rendering");
        case ecs::ComponentCategory::Animation:   return loc::tr("insp.cat.animation");
        case ecs::ComponentCategory::AiMovement:  return loc::tr("insp.cat.ai_movement");
        case ecs::ComponentCategory::Combat:      return loc::tr("insp.cat.combat");
        case ecs::ComponentCategory::Progression: return loc::tr("insp.cat.progression");
        case ecs::ComponentCategory::LevelFlow:   return loc::tr("insp.cat.level_flow");
        case ecs::ComponentCategory::UiAudio:     return loc::tr("insp.cat.ui_audio");
        case ecs::ComponentCategory::Other:       return loc::tr("insp.cat.other");
        case ecs::ComponentCategory::Count:       break;
    }
    return "";
}

// M15 批⑨：组件头类型图标（无对应组件则回落通用件）
IconKind CompTypeIcon(const char* typeName) {
    if (!std::strcmp(typeName, "Transform2D")) return IconKind::Move;
    if (!std::strcmp(typeName, "SpriteRenderer")) return IconKind::Sprite;
    if (!std::strcmp(typeName, "Light2D")) return IconKind::Sun;
    if (!std::strcmp(typeName, "Animator2D")) return IconKind::AssetController;
    return IconKind::Entity;
}

/// M15 批⑨（D5）：字段标签 = 13px + kTextDim（标签 / 值两级字号）；仍是普通
/// 文本项——调用方的 tooltip / label-scrub / 冒烟矩形照旧取 LastItemData
void FieldLabel(const char* text) {
    av::SecondaryFontScope fs;
    ImGui::PushStyleColor(ImGuiCol_Text, theme::kTextDim);
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
}

/// M15 批⑨（T4）：ASCII 不区分大小写子串（非 ASCII 字节原样比较 = 中文原样搜）；
/// 空 needle = 恒命中
bool AsciiContainsNoCase(const char* hay, const char* needle) {
    if (!needle || !*needle) return true;
    for (const char* p = hay; *p; ++p) {
        const char* a = p;
        const char* b = needle;
        while (*a && *b) {
            const int ca = (unsigned char)*a < 0x80 ? std::tolower((unsigned char)*a)
                                                    : (unsigned char)*a;
            const int cb = (unsigned char)*b < 0x80 ? std::tolower((unsigned char)*b)
                                                    : (unsigned char)*b;
            if (ca != cb) break;
            ++a;
            ++b;
        }
        if (!*b) return true;
    }
    return false;
}

/// Team 下拉名（TeamTable 无名表——M4.4 teams.json 资产化后换真名）。
/// 只返语义名，序号前缀由调用方拼——未命名档位多行同文会撞 ImGui ID
/// （实测：4 个 "?" Selectable 同 ID → "4 visible items with conflicting ID"）。
const char* TeamName(uint32_t t) {
    switch (t) {
        case 0: return "player";
        case 1: return "monsters";
        case 2: return "neutral";
        case 3: return "playerBullets";
        default: return "?";
    }
}

float Clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// ---- label-scrub（M4.7d 回捞砍单候补首位）：拖字段名横向改值（Unity 拖 label 手感）----
// Text 无交互 ID（IsItemActive 恒假）→ 手动跟踪：hover+左键按下接管，按住期间
// 逐帧累计 dx。同一时刻至多一个 label 在拖，全局单份状态即够。
struct LabelScrubState {
    ImGuiID id = 0;     // 拖拽中的字段 label ID（0 = 无）
    float lastX = 0.0f; // 上帧鼠标 X（dx 差分）
    float acc = 0.0f;   // 整数步余数累计（慢拖不丢步）
} scrub_;
bool g_scrubActive = false; // 本帧拖拽进行中（DrawComponent 属性轨 → anyActive）
bool g_scrubEnded = false;  // 本帧拖拽刚结束（→ anyDeactivated 提交属性轨）
// 注：两标志兼作"控件后缀捕获"通道——末控件后还画 Text 后缀的分支（Degree 字段）
// 须在后缀前就地 |= 进来（后缀会把最后项换成恒不 active 的 Text）。

/// 在 label 文本项之后调用（hover 语义跟随上一项）。返回本帧 dx（0 = 未拖）。
float LabelScrubDelta(ImGuiID id) {
    ImGuiIO& io = ImGui::GetIO();
    if (scrub_.id == id) {
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            scrub_.id = 0;
            g_scrubEnded = true;
            return 0.0f;
        }
        const float dx = io.MousePos.x - scrub_.lastX;
        scrub_.lastX = io.MousePos.x;
        g_scrubActive = true;
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        return dx;
    }
    if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        scrub_.id = id;
        scrub_.lastX = io.MousePos.x;
        scrub_.acc = 0.0f;
        g_scrubActive = true;
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        return 0.0f;
    }
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    return 0.0f;
}

/// 浮点 dx → 整数步（余数跨帧累计，慢拖不丢步）
int ScrubSteps(float dx) {
    scrub_.acc += dx;
    const int s = (int)scrub_.acc;
    scrub_.acc -= (float)s;
    return s;
}

/// 整型字段 scrub 落值（钳类型域；返回是否写入）
template <typename T>
bool ScrubInt(float dx, void* p) {
    if (dx == 0.0f) return false;
    const int step = ScrubSteps(dx);
    if (step == 0) return false;
    if constexpr (std::is_unsigned_v<T> && sizeof(T) == 8) { // uint64 不入 int64 域
        uint64_t& cur = *(uint64_t*)p;
        if (step > 0) cur += (uint64_t)step;
        else if ((uint64_t)(-(int64_t)step) <= cur) cur -= (uint64_t)(-(int64_t)step);
        else cur = 0;
    } else {
        int64_t nv = (int64_t)*(T*)p + step;
        if (nv < (int64_t)std::numeric_limits<T>::min())
            nv = (int64_t)std::numeric_limits<T>::min();
        if (nv > (int64_t)std::numeric_limits<T>::max())
            nv = (int64_t)std::numeric_limits<T>::max();
        *(T*)p = (T)nv;
    }
    return true;
}

/// 枚举控件（整数字段 + kFieldEnum）。返回是否写入
bool DrawEnumControl(const FieldMeta& f, const FieldEditorMeta& ed, uint8_t* p) {
    auto read = [&]() -> int64_t {
        switch (f.type) {
            case FieldType::UInt8: return *(uint8_t*)p;
            case FieldType::UInt16: return *(uint16_t*)p;
            case FieldType::UInt32: return *(uint32_t*)p;
            case FieldType::Int32: return *(int32_t*)p;
            default: return -1;
        }
    };
    auto write = [&](uint32_t v) {
        switch (f.type) {
            case FieldType::UInt8: *(uint8_t*)p = (uint8_t)v; break;
            case FieldType::UInt16: *(uint16_t*)p = (uint16_t)v; break;
            case FieldType::UInt32: *(uint32_t*)p = v; break;
            case FieldType::Int32: *(int32_t*)p = (int32_t)v; break;
            default: break;
        }
    };
    const int64_t cur = read();
    const char* label = (uint32_t)cur < ed.enumCount ? ed.enumNames[cur] : "?";
    bool wrote = false;
    if (ImGui::BeginCombo("##v", label)) {
        for (uint32_t i = 0; i < ed.enumCount; ++i)
            if (ImGui::Selectable(ed.enumNames[i], (int64_t)i == cur)) {
                write(i);
                wrote = true;
            }
        // 命中不可提前 return：Begin/EndCombo 必须配对（原 early-return 跳过
        // EndCombo = ImGui ID/弹出栈错乱）
        ImGui::EndCombo();
    }
    return wrote;
}

/// sprite 资产槽（FieldHint::AssetRef + UInt32 spriteId；M4.4 接通）。
/// 值 = AtlasRegistry spriteId；UI 反查资产（guid 名/缩略图）。拖 AssetBrowser
/// sprite 进来 = 设引用；下拉全列；右键清空。最后绘制的控件是 combo →
/// DrawComponent 的 IsItemDeactivated 属性轨照常捕获。
/// sr 非空（SpriteRenderer.spriteId）：赋值同时双写 guid + 置 flags.enabled——
/// 「指定了图片 = 要显示」（也救旧档 flags=0 的禁用实例；2026-09-21：默认禁用 +
/// 提取静默跳过曾使 Add Component 路径完全不显示）。sr = null（M8 批②
/// Light2D.maskSprite）：纯 spriteId 写入（蒙版光无 guid 面，渲染消费归批③）。
bool DrawSpriteSlot(EditorApp& app, uint8_t* p, ecs::SpriteRenderer* sr) {
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    EditorContext& ctx = app.Ctx();
    AssetDatabase& db = ctx.Assets();
    uint32_t& id = *(uint32_t*)p;
    const AssetEntry* entry = db.FindBySpriteId(id);

    // 缩略图（悬空 = 红框占位）
    if (void* thumb = entry && !entry->missing ? app.AssetGpu().Thumbnail(entry->guid) : nullptr) {
        ImGui::Image(thumb, ImVec2(28, 28));
    } else {
        ImGui::PushStyleColor(ImGuiCol_Button, theme::kPlayStop); // 悬空槽红框占位
        ImGui::Button(entry ? "×" : "·", ImVec2(28, 28));
        ImGui::PopStyleColor();
    }
    ImGui::SameLine();

    char label[64];
    if (entry)
        std::snprintf(label, sizeof(label), "%s%s", entry->missing ? "⚠ " : "",
                      entry->FileName().c_str());
    else if (id != 0)
        std::snprintf(label, sizeof(label), "%s",
                      trFmt("insp.sprite_builtin_fmt", {std::to_string(id)}).c_str());
    else
        std::snprintf(label, sizeof(label), "%s", tr("insp.none"));
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##v", label)) {
        for (const auto& e : db.Entries()) {
            if (e.type != AssetType::Sprite) continue;
            // 列表项用 relPath（唯一）：不同子目录同名文件用 FileName 会撞 ImGui ID
            char item[160];
            std::snprintf(item, sizeof(item), "%s%s%s",
                          e.spriteId == id ? "√ " : "", e.missing ? "⚠ " : "",
                          e.relPath.c_str());
            if (ImGui::Selectable(item, e.spriteId == id)) {
                id = e.spriteId;
                if (sr) {
                    sr->spriteGuid = e.guid; // M6a 批⓪ T2：guid/id 双写（guid 真源）
                    sr->flags |= ecs::kSrEnabled;
                }
                ctx.MarkSceneDirty();
            }
        }
        ImGui::EndCombo();
    }
    // 资产拖入（AssetBrowser sprite；kind 0）
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* pay = ImGui::AcceptDragDropPayload("LemonAsset")) {
            AssetDragPayload d{};
            std::memcpy(&d, pay->Data, sizeof(d));
            if (d.kind == 0 && d.spriteId != 0) {
                id = d.spriteId;
                if (sr) {
                    sr->spriteGuid = d.guid; // M6a 批⓪ T2：拖入载荷带 guid（AssetBrowser）
                    sr->flags |= ecs::kSrEnabled;
                }
                ctx.MarkSceneDirty();
            }
        }
        ImGui::EndDragDropTarget();
    }
    if (ImGui::BeginPopupContextItem("slot_ctx")) {
        if (ImGui::MenuItem(tr("insp.clear_ref"))) {
            id = 0;
            if (sr) sr->spriteGuid = 0; // 双清（防残留 guid 在下轮装载复活旧引用）
            ctx.MarkSceneDirty();
        }
        ImGui::EndPopup();
    }
    return false; // 写入已就地完成（combo 尾置 → 属性轨由 Deactivated 捕获）
}

/// prefab 资产槽（FieldHint::PrefabRef；M8.5 批④）。值 = prefab GUID 低 32 位
/// （Spawner.prefabId / Shooter.projectileId 的既有口径，**不变**——口径改动会破
/// .scene 与 EnterPlay 映射）。下拉全列 / AssetBrowser 拖入（kind 1）/ 右键清空。
/// 写入就地完成（combo 尾置 → 属性轨由 Deactivated 捕获，DrawClipSlot 同构）。
bool DrawPrefabSlot(EditorApp& app, uint8_t* p) {
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    EditorContext& ctx = app.Ctx();
    AssetDatabase& db = ctx.Assets();
    uint32_t& id = *(uint32_t*)p;
    const AssetEntry* entry = nullptr;
    for (const AssetEntry& a : db.Entries())
        if (a.type == AssetType::Prefab && !a.missing && (uint32_t)a.guid == id) {
            entry = &a;
            break;
        }

    char label[96];
    if (entry)
        std::snprintf(label, sizeof(label), "%s%s", entry->missing ? "⚠ " : "",
                      entry->relPath.c_str());
    else if (id != 0) {
        char hex[16];
        std::snprintf(hex, sizeof(hex), "%08x", id);
        std::snprintf(label, sizeof(label), "%s",
                      trFmt("insp.prefab_dangling_fmt", {hex}).c_str());
    } else
        std::snprintf(label, sizeof(label), "%s", tr("insp.prefab_none"));
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##prefabv", label)) {
        for (const auto& e : db.Entries()) {
            if (e.type != AssetType::Prefab || e.missing) continue;
            char item[160];
            std::snprintf(item, sizeof(item), "%s%s", (uint32_t)e.guid == id ? "√ " : "",
                          e.relPath.c_str());
            if (ImGui::Selectable(item, (uint32_t)e.guid == id)) {
                id = (uint32_t)e.guid;
                ctx.MarkSceneDirty();
            }
        }
        ImGui::EndCombo();
    }
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* pay = ImGui::AcceptDragDropPayload("LemonAsset")) {
            AssetDragPayload d{};
            std::memcpy(&d, pay->Data, sizeof(d));
            if (d.kind == 1) { // prefab（AssetBrowser KindOf）
                id = (uint32_t)d.guid;
                ctx.MarkSceneDirty();
            }
        }
        ImGui::EndDragDropTarget();
    }
    if (ImGui::BeginPopupContextItem("prefab_ctx")) {
        if (ImGui::MenuItem(tr("insp.clear_ref"))) {
            id = 0;
            ctx.MarkSceneDirty();
        }
        ImGui::EndPopup();
    }
    if (entry && ImGui::IsItemHovered()) {
        char hex[24];
        std::snprintf(hex, sizeof(hex), "%016llx", (unsigned long long)entry->guid);
        ImGui::SetTooltip("%s", trFmt("insp.prefab_info_fmt",
                                      {entry->relPath.c_str(), hex})
                                    .c_str());
    }
    return false; // 写入已就地完成
}

/// clip 资产槽（FieldHint::ClipRef；M5 批③）。值 = .clip 资产 GUID 低 32 位
/// （Animator2D.clipId；映射约定同 prefabId）。下拉全列 / AssetBrowser 拖入（kind 4）/
/// 右键清空。写入就地完成（combo 尾置 → 属性轨由 Deactivated 捕获）。
bool DrawClipSlot(EditorApp& app, uint8_t* p) {
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    EditorContext& ctx = app.Ctx();
    AssetDatabase& db = ctx.Assets();
    uint32_t& id = *(uint32_t*)p;
    const AssetEntry* entry = db.FindClipByLowId(id);

    char label[96];
    if (entry)
        std::snprintf(label, sizeof(label), "%s%s", entry->missing ? "⚠ " : "",
                      entry->relPath.c_str());
    else if (id != 0) {
        char hex[16];
        std::snprintf(hex, sizeof(hex), "%08x", id);
        std::snprintf(label, sizeof(label), "%s",
                      trFmt("insp.clip_dangling_fmt", {hex}).c_str());
    } else
        std::snprintf(label, sizeof(label), "%s", tr("insp.clip_none"));
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##clipv", label)) {
        for (const auto& e : db.Entries()) {
            if (e.type != AssetType::Clip) continue;
            char item[160];
            std::snprintf(item, sizeof(item), "%s%s", (uint32_t)e.guid == id ? "√ " : "",
                          e.relPath.c_str());
            if (ImGui::Selectable(item, (uint32_t)e.guid == id)) {
                id = (uint32_t)e.guid;
                ctx.MarkSceneDirty();
            }
        }
        ImGui::EndCombo();
    }
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* pay = ImGui::AcceptDragDropPayload("LemonAsset")) {
            AssetDragPayload d{};
            std::memcpy(&d, pay->Data, sizeof(d));
            if (d.kind == 4) { // clip（AssetBrowser KindOf）
                id = (uint32_t)d.guid;
                ctx.MarkSceneDirty();
            }
        }
        ImGui::EndDragDropTarget();
    }
    if (ImGui::BeginPopupContextItem("clip_ctx")) {
        if (ImGui::MenuItem(tr("insp.open_in_anim")) && entry)
            app.OpenAnimationEditor(entry->guid); // T3c：归属集解析在 EditorApp 汇聚
        if (ImGui::MenuItem(tr("insp.clear_ref"))) {
            id = 0;
            ctx.MarkSceneDirty();
        }
        ImGui::EndPopup();
    }
    return false;
}

/// GUID 资产槽（FieldHint::AnimSetRef/ControllerRef/RmlRef + UInt64；T3d 批①、
/// 批③d 前置）。值 = 资产 GUID 全量（u64，非 clipId 的低 32 位截断——绑定是配置面）。
/// 下拉全列同类型 / AssetBrowser 拖入（kind 6=集 / 7=controller / 8=rml）/ 右键清空。
/// 写入就地完成（combo 尾置 → 属性轨由 Deactivated 捕获，DrawClipSlot 同款）。
bool DrawGuidSlot(EditorApp& app, uint8_t* p, AssetType type, uint8_t dragKind,
                  const char* noneLabel) {
    using lemon::editor::loc::trFmt;
    EditorContext& ctx = app.Ctx();
    AssetDatabase& db = ctx.Assets();
    uint64_t& guid = *(uint64_t*)p;
    const AssetEntry* entry = guid != 0 ? db.FindByGuid(guid) : nullptr;

    char label[96];
    if (entry)
        std::snprintf(label, sizeof(label), "%s%s", entry->missing ? "⚠ " : "",
                      entry->relPath.c_str());
    else if (guid != 0) {
        char hex[24];
        std::snprintf(hex, sizeof(hex), "%016llx", (unsigned long long)guid);
        std::snprintf(label, sizeof(label), "%s",
                      trFmt("insp.guid_dangling_fmt", {hex}).c_str());
    } else
        std::snprintf(label, sizeof(label), "%s", noneLabel);
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##guidv", label)) {
        for (const auto& e : db.Entries()) {
            if (e.type != type) continue;
            char item[160];
            std::snprintf(item, sizeof(item), "%s%s", e.guid == guid ? "√ " : "",
                          e.relPath.c_str());
            if (ImGui::Selectable(item, e.guid == guid)) {
                guid = e.guid;
                ctx.MarkSceneDirty();
            }
        }
        ImGui::EndCombo();
    }
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* pay = ImGui::AcceptDragDropPayload("LemonAsset")) {
            AssetDragPayload d{};
            std::memcpy(&d, pay->Data, sizeof(d));
            if (d.kind == dragKind && d.guid != 0) {
                guid = d.guid;
                ctx.MarkSceneDirty();
            }
        }
        ImGui::EndDragDropTarget();
    }
    if (ImGui::BeginPopupContextItem("guid_ctx")) {
        if (ImGui::MenuItem(loc::tr("insp.clear_ref"))) {
            guid = 0;
            ctx.MarkSceneDirty();
        }
        ImGui::EndPopup();
    }
    return false;
}

/// 字段字节尺寸（FieldMeta 无 size 位，按 FieldType 定长）
size_t FieldSizeOf(ecs::FieldType t) {
    using ecs::FieldType;
    switch (t) {
        case FieldType::Float:
        case FieldType::Int32:
        case FieldType::UInt32:
        case FieldType::TeamRef: return 4;
        case FieldType::Double:
        case FieldType::UInt64:
        case FieldType::EntityRef:
        case FieldType::Vec2: return 8;
        case FieldType::Int16:
        case FieldType::UInt16: return 2;
        case FieldType::Int8:
        case FieldType::UInt8:
        case FieldType::Bool: return 1;
        case FieldType::Blob24: return 24;
    }
    return 0;
}

// 字段级重置默认值栈缓冲上限（超限组件不提供该按钮；Transform2D = 20B）
constexpr uint32_t kResetBuf = 128;

/// 名称列尾（紧贴值列输入框左缘）的重置图标按钮：ImDrawList 自绘 ↺（字体范围
/// 是中文常用集，箭头区 U+2190-21FF 未编入，用字形会显示 '?'）。悬停浅底衬 +
/// 主题色高亮。不占输入框宽度（图标落在定宽名称列的空隙里）。
bool ResetIconButton(float size) {
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const bool pressed = ImGui::InvisibleButton("##reset", ImVec2(size, size));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const bool hovered = ImGui::IsItemHovered();
    if (hovered)
        dl->AddRectFilled(pos, ImVec2(pos.x + size, pos.y + size),
                          ImGui::GetColorU32(ImGuiCol_ButtonHovered, 0.30f), 3.0f);
    const ImU32 col = hovered ? ImGui::ColorConvertFloat4ToU32(theme::kAccent)
                              : ImGui::GetColorU32(ImGuiCol_Text);
    const ImVec2 c{pos.x + size * 0.5f, pos.y + size * 0.52f};
    const float r = size * 0.32f;
    constexpr float kPi = 3.14159265f;
    const float gap = 0.62f; // 弧口半角（开口朝右）
    dl->PathArcTo(c, r, gap, 2.0f * kPi - gap, 24);
    dl->PathStroke(col, 0, 1.6f);
    // 箭头在弧起点（右下），切向逆时针（屏幕 y 向下 → 视觉朝上偏右）
    const float a0 = gap;
    const ImVec2 tip{c.x + r * std::cos(a0), c.y + r * std::sin(a0)};
    const ImVec2 dir{std::sin(a0), -std::cos(a0)};
    const ImVec2 perp{-dir.y, dir.x};
    dl->AddTriangleFilled(ImVec2{tip.x + dir.x * 2.2f, tip.y + dir.y * 2.2f},
                          ImVec2{tip.x - dir.x * 2.0f + perp.x * 3.2f,
                                 tip.y - dir.y * 2.0f + perp.y * 3.2f},
                          ImVec2{tip.x - dir.x * 2.0f - perp.x * 3.2f,
                                 tip.y - dir.y * 2.0f - perp.y * 3.2f}, col);
    return pressed;
}

/// 单字段控件（名字列已由调用方进入）。返回 Unchanged/Edited/ResetToDefault
///（ResetToDefault = 重置按钮已直推属性轨 Undo，调用方须失效空闲快照防双入栈）。
/// ID 纪律：所有控件标签恒 "##v"（不显示名字），唯一性靠 PushID(字段名)——
/// 同组件内字段名唯一；组件级再由 DrawComponent PushID(组件名) 兜底跨组件同名字段。
/// （M4.5 修复：曾经无作用域，SpriteRenderer 4 个输入同 ID 撞车 → ImGui 调试检查
/// 标冲突后整组控件失去交互。）
enum class FieldResult { Unchanged, Edited, ResetToDefault };
FieldResult DrawField(EditorApp& app, const ecs::ComponentMeta& meta, ecs::Entity e,
                      uint64_t guid, const FieldMeta& f, const FieldEditorMeta& ed, void* comp) {
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    EditorContext& ctx = app.Ctx();
    uint8_t* p = (uint8_t*)comp + f.offset;
    const char* compName = meta.name;
    // PushID 覆盖整字段（label + 控件共用字段名种子；控件 "##v" 的最终 ID 与
    // 旧版逐字一致 = hash(种子栈+f.name, "##v")）
    ImGui::PushID(f.name);
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    // M15 批⑨（D5）：标签 13px + kTextDim（值列保持主字号）；行高仍由值列控件定
    FieldLabel(DisplayName(compName, f.name)); // 显示名本地化（ID 用 PushID 原名）
    if (ed.tooltip && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", ed.tooltip);
    // label-scrub（M4.7d）：数值字段的名字可拖（hover 下划线 + 双向箭头光标）；
    // dx 由下方数值分支消费，Shift = 浮点 ×0.1 微调。开始/结束沿经
    // g_scrubActive/g_scrubEnded 汇入 DrawComponent 属性轨（拖拽天然合并）。
    // M8 批② 观感支持：Light2D.flags 裸位域行升级为启用复选框（值列同判），
    // 不可拖拽调值
    const bool lightFlagsRow =
        std::strcmp(compName, "Light2D") == 0 && std::strcmp(f.name, "flags") == 0;
    // 灯型动态量程（M8 段后支持）：Light2D.intensity 的合理上限随 type 分叉——
    // Global = 环境亮度（渲染端 ambient = color×intensity 逐通道钳 [0,1]，>1 饱和
    // = 灯"隐形"的作者面陷阱）；Point/Spot/SpriteMask = 叠加亮度可超压（Night 模板
    // Point 2.4 配 Global 0.3）。静态表给 0–16（定位灯口径），Global 行就地收窄 0–1
    const bool lightIntensityRow =
        std::strcmp(compName, "Light2D") == 0 && std::strcmp(f.name, "intensity") == 0;
    float rangeLo = ed.rangeMin, rangeHi = ed.rangeMax;
    if (lightIntensityRow &&
        static_cast<const ecs::Light2D*>(comp)->type == ecs::kLightTypeGlobal) {
        rangeLo = 0.0f;
        rangeHi = 1.0f;
    }
    const bool scrubbable =
        !lightFlagsRow &&
        !ecs::HasHint(ed.hints, FieldHint::Hide) &&
        !ecs::HasHint(ed.hints, FieldHint::AssetRef) &&
        !ecs::HasHint(ed.hints, FieldHint::ClipRef) &&
        !ecs::HasHint(ed.hints, FieldHint::AnimSetRef) &&
        !ecs::HasHint(ed.hints, FieldHint::ControllerRef) &&
        !ecs::HasHint(ed.hints, FieldHint::RmlRef) &&
        !ecs::HasHint(ed.hints, FieldHint::AudioRef) &&
        !ecs::HasHint(ed.hints, FieldHint::PrefabRef) &&
        !ecs::HasHint(ed.hints, FieldHint::Enum) &&
        !ecs::HasHint(ed.hints, FieldHint::ColorHex) &&
        (f.type == FieldType::Float || f.type == FieldType::Double ||
         f.type == FieldType::Int32 || f.type == FieldType::UInt32 ||
         f.type == FieldType::UInt64 || f.type == FieldType::Int16 ||
         f.type == FieldType::UInt16 ||
         ((f.type == FieldType::Int8 || f.type == FieldType::UInt8) &&
          !ecs::HasHint(ed.hints, FieldHint::Bool8)));
    float scrubDx = 0.0f;
    if (scrubbable) {
        const bool hover = ImGui::IsItemHovered();
        // --smoke-ui 定位：登记 label 矩形（键 "组件.字段"，如 Transform2D.rot）+ 悬停态
        if (testhooks::Enabled())
            testhooks::Stash((std::string(compName) + "." + f.name).c_str(),
                             ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), hover);
        const ImGuiID sid = ImGui::GetID("##scrub");
        const bool active = scrub_.id == sid;
        scrubDx = LabelScrubDelta(sid);
        if (active || hover) { // 可拖提示：名字下加主题色下划线
            const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
            ImGui::GetWindowDrawList()->AddRectFilled(
                ImVec2(a.x, b.y - 1.0f), ImVec2(b.x, b.y),
                ImGui::ColorConvertFloat4ToU32(theme::kAccent));
        }
    }
    // 字段级重置（FieldHint::Reset，M4.8）：图标右对齐名称列尾 = 紧贴值列输入框
    // 左缘（Unity/Godot 图标位），值列保持满宽。默认值口径 = constructFn 默认
    // 构造后按 offset 拷字段字节（与组件级重置同源）。Undo 直推属性轨；返回
    // ResetToDefault 由 DrawComponent 失效空闲快照，防交互帧双入栈。
    bool resetDone = false;
    if (ecs::HasHint(ed.hints, ecs::FieldHint::Reset) && meta.constructFn &&
        meta.sizeOf <= kResetBuf && !ecs::HasHint(ed.hints, ecs::FieldHint::Hide) &&
        !ecs::HasHint(ed.hints, ecs::FieldHint::AssetRef) &&
        !ecs::HasHint(ed.hints, ecs::FieldHint::ClipRef) &&
        !ecs::HasHint(ed.hints, ecs::FieldHint::AnimSetRef) &&
        !ecs::HasHint(ed.hints, ecs::FieldHint::ControllerRef) &&
        !ecs::HasHint(ed.hints, ecs::FieldHint::RmlRef) &&
        !ecs::HasHint(ed.hints, ecs::FieldHint::AudioRef) &&
        !ecs::HasHint(ed.hints, ecs::FieldHint::PrefabRef)) {
        const float iconSz = ImGui::GetFrameHeight() - 4.0f;
        ImGui::SameLine();
        // slack 必须在 SameLine 之后取：文本绘制后光标已换行到列首，之前取到的
        // 是整列宽 → 右对齐越出列右缘被单元格裁剪 = 图标不可见（实抓）
        const float slack = ImGui::GetContentRegionAvail().x; // 名称列剩余（自文本尾起）
        if (slack > iconSz + 6.0f) {                          // 名字占满列时不画（防叠字）
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + slack - iconSz);
            if (ResetIconButton(iconSz)) {
                alignas(16) uint8_t def[kResetBuf];
                meta.constructFn(def);
                const std::vector<uint8_t> before = ctx.SnapshotComponent(e, meta.id);
                std::memcpy(p, def + f.offset, FieldSizeOf(f.type));
                ctx.MarkSceneDirty();
                if (!ctx.Playing() && guid)
                    ctx.PushPropertyUndo(
                        ("重置 " + std::string(meta.name) + "." + f.name).c_str(), guid,
                        meta.id, before, ctx.SnapshotComponent(e, meta.id));
                resetDone = true;
            }
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", trFmt("insp.reset_field_tip_fmt", {meta.name, f.name})
                                            .c_str());
        }
    }
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-1);

    bool changed = false;

    if (ecs::HasHint(ed.hints, FieldHint::Hide)) {
        ImGui::TextDisabled("%s", tr("insp.internal"));
    } else if (ecs::HasHint(ed.hints, FieldHint::AssetRef) && f.type == FieldType::UInt32) {
        // AssetRef+UInt32 槽（M8 批② 起两类）：SpriteRenderer.spriteId = guid 双写 +
        // 置 enabled（就地完成 → 属性轨由 Deactivated 捕获）；Light2D.maskSprite =
        // 纯 spriteId（蒙版光无 guid 面，渲染消费归批③）
        if (std::strcmp(meta.name, "Light2D") == 0)
            DrawSpriteSlot(app, p, nullptr);
        else
            DrawSpriteSlot(app, p, static_cast<ecs::SpriteRenderer*>(comp));
    } else if (ecs::HasHint(ed.hints, FieldHint::ClipRef) && f.type == FieldType::UInt32) {
        DrawClipSlot(app, p); // M5 批③：Animator2D.clipId（写入就地完成）
    } else if (ecs::HasHint(ed.hints, FieldHint::AnimSetRef) && f.type == FieldType::UInt64) {
        DrawGuidSlot(app, p, AssetType::AnimSet, 6, tr("insp.clipset_none"));
    } else if (ecs::HasHint(ed.hints, FieldHint::ControllerRef) && f.type == FieldType::UInt64) {
        DrawGuidSlot(app, p, AssetType::Controller, 7, tr("insp.controller_none"));
    } else if (ecs::HasHint(ed.hints, FieldHint::RmlRef) && f.type == FieldType::UInt64) {
        // 批③d 前置：UIDocument.sourceAssetGuid（0 = 未挂，进 Play 不装载该屏）
        DrawGuidSlot(app, p, AssetType::Rml, 8, tr("insp.rml_none"));
    } else if (ecs::HasHint(ed.hints, FieldHint::AudioRef) && f.type == FieldType::UInt64) {
        // M6c 批③：AudioSource.clipGuid（0 = 无片静默；AudioSystem 红字告警面在
        // 悬空 guid ≠ 0 时——无片是有意的合法态）
        DrawGuidSlot(app, p, AssetType::Audio, 10, tr("insp.audio_none"));
    } else if (ecs::HasHint(ed.hints, FieldHint::PrefabRef) && f.type == FieldType::UInt32) {
        // M8.5 批④：Spawner.prefabId / Shooter.projectileId 槽控件化（值仍是 u32
        // 低 32 位口径——改口径会破 .scene 与 EnterPlay 映射，作者面只换控件）
        DrawPrefabSlot(app, p);
    } else if (ecs::HasHint(ed.hints, FieldHint::Enum)) {
        changed = DrawEnumControl(f, ed, p);
        // 切灯型收口（同上动态量程陷阱面）：type→Global 即把越界 intensity 钳回
        // [0,1]（>1 渲染端饱和 = 等于没压暗；旧档遗留值靠本钳在切换时自愈）。
        // 就地写随 type 编辑同一交互帧进属性轨整组件快照（Deactivated 捕获）
        if (changed && std::strcmp(compName, "Light2D") == 0 &&
            std::strcmp(f.name, "type") == 0 &&
            static_cast<const ecs::Light2D*>(comp)->type == ecs::kLightTypeGlobal) {
            ecs::Light2D* lt = static_cast<ecs::Light2D*>(comp);
            lt->intensity = Clampf(lt->intensity, 0.0f, 1.0f);
        }
    } else if (ecs::HasHint(ed.hints, FieldHint::ColorHex) && f.type == FieldType::UInt32) {
        uint32_t c = *(uint32_t*)p;
        float col[4] = {((c >> 0) & 0xFF) / 255.0f, ((c >> 8) & 0xFF) / 255.0f,
                        ((c >> 16) & 0xFF) / 255.0f, ((c >> 24) & 0xFF) / 255.0f};
        if (ImGui::ColorEdit4("##v", col,
                              ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar)) {
            *(uint32_t*)p = (uint32_t)(col[0] * 255) | ((uint32_t)(col[1] * 255) << 8) |
                            ((uint32_t)(col[2] * 255) << 16) | ((uint32_t)(col[3] * 255) << 24);
            changed = true;
        }
    } else if (lightFlagsRow) {
        // 启用开关（bit0 = kLightEnabled）：Bool 复选框同款就地写 + Deactivated
        // 属性轨捕获 Undo；其余位现无定义，位域直改归 C#/存档侧
        uint16_t& fl = *(uint16_t*)p;
        bool on = (fl & ecs::kLightEnabled) != 0;
        if (ImGui::Checkbox("##v", &on)) {
            fl = on ? uint16_t(fl | ecs::kLightEnabled) : uint16_t(fl & ~ecs::kLightEnabled);
            changed = true;
        }
    } else {
        switch (f.type) {
            case FieldType::Float: {
                if (scrubDx != 0.0f) { // label-scrub（度字段走 0.5°/px 档与 DragFloat 对齐）
                    const float k = ImGui::GetIO().KeyShift ? 0.1f : 1.0f;
                    float sv = *(float*)p +
                               scrubDx * k *
                                   (ecs::HasHint(ed.hints, FieldHint::Degree)
                                        ? 0.5f / 57.29577951f : 1.0f);
                    if (ecs::HasHint(ed.hints, FieldHint::Range))
                        sv = Clampf(sv, rangeLo, rangeHi);
                    *(float*)p = sv;
                    changed = true;
                }
                float v = *(float*)p;
                if (ecs::HasHint(ed.hints, FieldHint::Degree)) {
                    float deg = v * 57.29577951f;
                    if (ImGui::DragFloat("##v", &deg, 0.5f)) {
                        *(float*)p = deg / 57.29577951f;
                        changed = true;
                    }
                    // 属性轨捕获点：后面 TextDisabled 后缀会把"最后项"换成 Text
                    //（恒不 active/deactivated）→ 拖拽态须就地汇入 scrub 通道，
                    // 否则度数拖拽全程属性轨失明（快照持续刷新、松手不入 Undo）
                    g_scrubActive |= ImGui::IsItemActive();
                    g_scrubEnded |= ImGui::IsItemDeactivated();
                    ImGui::SameLine();
                    ImGui::TextDisabled("deg");
                } else if (ImGui::DragFloat("##v", &v, 1.0f)) {
                    if (ecs::HasHint(ed.hints, FieldHint::Range))
                        v = Clampf(v, rangeLo, rangeHi);
                    *(float*)p = v;
                    changed = true;
                }
                break;
            }
            case FieldType::Double: {
                if (scrubDx != 0.0f) {
                    *(double*)p += scrubDx * (ImGui::GetIO().KeyShift ? 0.01 : 0.1);
                    changed = true;
                }
                double v = *(double*)p;
                if (ImGui::DragScalar("##v", ImGuiDataType_Double, &v, 0.1, nullptr, nullptr,
                                      "%.3f")) {
                    *(double*)p = v;
                    changed = true;
                }
                break;
            }
            case FieldType::Int32:
                if (ScrubInt<int32_t>(scrubDx, p)) changed = true;
                changed |= ImGui::DragScalar("##v", ImGuiDataType_S32, p, 1);
                break;
            case FieldType::UInt32:
                if (ScrubInt<uint32_t>(scrubDx, p)) changed = true;
                changed |= ImGui::DragScalar("##v", ImGuiDataType_U32, p, 1, nullptr, nullptr, "%u");
                break;
            case FieldType::UInt64:
                if (ScrubInt<uint64_t>(scrubDx, p)) changed = true;
                changed |= ImGui::DragScalar("##v", ImGuiDataType_U64, p, 1, nullptr, nullptr, "%llu");
                break;
            case FieldType::Int16: {
                if (ScrubInt<int16_t>(scrubDx, p)) changed = true;
                int v = *(int16_t*)p;
                if (ImGui::DragInt("##v", &v, 1)) { *(int16_t*)p = (int16_t)v; changed = true; }
                break;
            }
            case FieldType::UInt16: {
                if (ScrubInt<uint16_t>(scrubDx, p)) changed = true;
                int v = *(uint16_t*)p;
                if (ImGui::DragInt("##v", &v, 1, 0, 65535)) { *(uint16_t*)p = (uint16_t)v; changed = true; }
                break;
            }
            case FieldType::Int8:
            case FieldType::UInt8: {
                if (ecs::HasHint(ed.hints, FieldHint::Bool8)) {
                    bool b = *(uint8_t*)p != 0;
                    if (ImGui::Checkbox("##v", &b)) { *(uint8_t*)p = b ? 1 : 0; changed = true; }
                } else {
                    if (f.type == FieldType::Int8 ? ScrubInt<int8_t>(scrubDx, p)
                                                  : ScrubInt<uint8_t>(scrubDx, p))
                        changed = true;
                    int v = *(uint8_t*)p;
                    if (ImGui::DragInt("##v", &v, 1, 0, 255)) { *(uint8_t*)p = (uint8_t)v; changed = true; }
                }
                break;
            }
            case FieldType::Bool: {
                bool b = *(bool*)p;
                if (ImGui::Checkbox("##v", &b)) { *(bool*)p = b; changed = true; }
                break;
            }
            case FieldType::Vec2: {
                float v[2] = {((lemon::Vec2*)p)->x, ((lemon::Vec2*)p)->y};
                if (ImGui::DragFloat2("##v", v, 1.0f)) {
                    ((lemon::Vec2*)p)->x = v[0];
                    ((lemon::Vec2*)p)->y = v[1];
                    changed = true;
                }
                break;
            }
            case FieldType::EntityRef: {
                uint64_t ref = *(uint64_t*)p;
                ImGui::Text("%s%llu", ref ? "" : tr("insp.null_ref"), (unsigned long long)ref);
                if (ref && ImGui::BeginPopupContextItem("ref_ctx")) {
                    if (ImGui::MenuItem(tr("insp.select_entity"))) {
                        ecs::Entity found{};
                        ctx.ActiveScene().Each([&](ecs::Entity en) {
                            if ((en.id & 0xFFFFFFFFull) == (ref & 0xFFFFFFFFull)) found = en;
                        });
                        if (!found.IsNull()) ctx.Select(found, false);
                        else LEMON_WARN("EntityRef 目标不存在（已销毁？）%llu", (unsigned long long)ref);
                    }
                    ImGui::EndPopup();
                }
                break;
            }
            case FieldType::TeamRef: {
                uint32_t t = *(uint32_t*)p;
                char preview[32];
                std::snprintf(preview, sizeof(preview), "%u %s", t, TeamName(t));
                if (ImGui::BeginCombo("##v", preview)) {
                    for (uint32_t i = 0; i < 8; ++i) {
                        char item[32]; // 恒带序号前缀：未命名档位 "?" 多行必须互异（ID 纪律）
                        std::snprintf(item, sizeof(item), "%u %s", i, TeamName(i));
                        if (ImGui::Selectable(item, i == t)) { *(uint32_t*)p = i; changed = true; }
                    }
                    ImGui::EndCombo();
                }
                break;
            }
            case FieldType::Blob24: {
                char buf[25];
                std::memcpy(buf, p, 24);
                buf[24] = 0;
                std::string s(buf);
                if (ImGui::InputText("##v", &s)) {
                    std::memset(p, 0, 24);
                    std::memcpy(p, s.c_str(), std::min<size_t>(s.size(), 23));
                    changed = true;
                }
                break;
            }
        }
    }
    ImGui::PopID();
    if (resetDone) return FieldResult::ResetToDefault;
    if (changed) {
        ctx.MarkSceneDirty();
        return FieldResult::Edited;
    }
    return FieldResult::Unchanged;
}

/// M12 批②（ADR-026 D3 / S2）：精灵渲染器「按 Y 排序」勾选行。不是反射字段——位住
/// flags bit3（已入档入哈希），行画在「排序图层」之后（设计稿总览 §4）。属性轨
/// 捕获同 Light2D.flags 行：复选框就地写 + 控件结束交互提交；Play 态同 Live 写。
/// active/deactivated 经出参汇入 DrawComponent 属性轨
void DrawYSortRow(EditorApp& app, const ecs::ComponentMeta& meta, ecs::SpriteRenderer* sr,
                  bool& anyActive, bool& anyDeactivated) {
    using lemon::editor::loc::tr;
    EditorContext& ctx = app.Ctx();
    ImGui::PushID("ysort");
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    // M15 批⑨（D5）：行标签跟字段列两级字号口径（勾选钩子仍在复选框上）
    FieldLabel(DisplayName(meta.name, "ysort"));
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("insp.ysort_tip"));
    ImGui::TableNextColumn();
    bool on = (sr->flags & ecs::kSrYSort) != 0;
    if (ImGui::Checkbox("##v", &on)) {
        sr->flags = on ? (uint8_t)(sr->flags | ecs::kSrYSort)
                       : (uint8_t)(sr->flags & (uint8_t)~ecs::kSrYSort);
        ctx.MarkSceneDirty();
    }
    // --smoke-ysort 定位：登记复选框矩形（键 "组件.行"）
    testhooks::Stash("SpriteRenderer.ysort", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    ImGui::PopID();
    anyActive |= ImGui::IsItemActive();
    anyDeactivated |= ImGui::IsItemDeactivated();
}

/// M15 批⑨（K6）：SpriteRenderer.flags 裸位域行拆具名复选框——「按 Y 排序」仍单行
/// （DrawYSortRow 原样，钩子不动），本行 = 启用 / 翻转 X / 翻转 Y，同行排布。
/// 位语义逐位不变（kSrEnabled / kSrFlipX / kSrFlipY），写回整字节；三个勾选各自
/// active/deactivated 汇入属性轨（与 DrawYSortRow 同款 Undo 口径）。
void DrawSpriteFlagsRow(EditorApp& app, const ecs::ComponentMeta& meta, ecs::SpriteRenderer* sr,
                        bool& anyActive, bool& anyDeactivated) {
    EditorContext& ctx = app.Ctx();
    ImGui::PushID("sr_flags");
    ImGui::TableNextRow();
    ImGui::TableNextColumn(); // 名称列留空：勾选组贴值列起点（原型 spriteBody 行）
    ImGui::TableNextColumn();
    const ImVec2 cell = ImGui::GetCursorScreenPos();
    uint8_t flags = sr->flags;
    bool changed = false;
    av::SecondaryFontScope fs;
    ImGui::PushStyleColor(ImGuiCol_Text, theme::kTextDim);
    // 三个勾选同行（原型相对序：启用 → 翻转 X → 翻转 Y）；间距按值列可用宽均分
    //（原型 72/162 绝对间距在 25% 停靠宽 + 22px 名称列下会顶出面板——实测裁字）
    const char* names[3] = {DisplayName(meta.name, "enabled"), DisplayName(meta.name, "flipX"),
                            DisplayName(meta.name, "flipY")};
    const float inner = ImGui::GetStyle().ItemInnerSpacing.x;
    const float box = ImGui::GetFrameHeight();
    float w[3];
    for (int i = 0; i < 3; ++i) w[i] = box + inner + ImGui::CalcTextSize(names[i]).x;
    const float avail = ImGui::GetContentRegionAvail().x;
    float spacing = (avail - (w[0] + w[1] + w[2])) * 0.5f;
    spacing = spacing < 2.0f ? 2.0f : (spacing > 24.0f ? 24.0f : spacing);
    float x = cell.x;
    // 启用（bit2）
    bool en = (flags & ecs::kSrEnabled) != 0;
    if (ImGui::Checkbox((std::string(names[0]) + "##v").c_str(), &en)) {
        flags = en ? (uint8_t)(flags | ecs::kSrEnabled)
                   : (uint8_t)(flags & (uint8_t)~ecs::kSrEnabled);
        changed = true;
    }
    testhooks::Stash("SpriteRenderer.enabled", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    anyActive |= ImGui::IsItemActive();
    anyDeactivated |= ImGui::IsItemDeactivated();
    // 翻转 X（bit0）
    x += w[0] + spacing;
    ImGui::SameLine();
    ImGui::SetCursorScreenPos(ImVec2(x, cell.y));
    bool flipX = (flags & ecs::kSrFlipX) != 0;
    if (ImGui::Checkbox((std::string(names[1]) + "##v").c_str(), &flipX)) {
        flags = flipX ? (uint8_t)(flags | ecs::kSrFlipX)
                      : (uint8_t)(flags & (uint8_t)~ecs::kSrFlipX);
        changed = true;
    }
    testhooks::Stash("SpriteRenderer.flipX", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    anyActive |= ImGui::IsItemActive();
    anyDeactivated |= ImGui::IsItemDeactivated();
    // 翻转 Y（bit1）
    x += w[1] + spacing;
    ImGui::SameLine();
    ImGui::SetCursorScreenPos(ImVec2(x, cell.y));
    bool flipY = (flags & ecs::kSrFlipY) != 0;
    if (ImGui::Checkbox((std::string(names[2]) + "##v").c_str(), &flipY)) {
        flags = flipY ? (uint8_t)(flags | ecs::kSrFlipY)
                      : (uint8_t)(flags & (uint8_t)~ecs::kSrFlipY);
        changed = true;
    }
    testhooks::Stash("SpriteRenderer.flipY", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    anyActive |= ImGui::IsItemActive();
    anyDeactivated |= ImGui::IsItemDeactivated();
    ImGui::PopStyleColor();
    ImGui::PopID();
    if (changed) {
        sr->flags = flags;
        ctx.MarkSceneDirty();
    }
}

} // namespace

// ---- M8.5 批③（ADR-020 M6）：脚本字段行 ----
namespace {

/// AssetKind（manifest 串序号，Prefab=0 … Table=7）→ 编辑器资产类型
AssetType TypeOfAssetKind(uint8_t k) {
    switch (k) {
    case 1: return AssetType::Sprite;
    case 2: return AssetType::Clip;
    case 3: return AssetType::AnimSet;
    case 4: return AssetType::Controller;
    case 5: return AssetType::Rml;
    case 6: return AssetType::Audio;
    case 7: return AssetType::Table;
    case 0:
    default: return AssetType::Prefab;
    }
}

/// AssetKind → AssetBrowser 拖拽载荷 kind（0=sprite 1=prefab 4=clip 5=table
/// 6=animset 7=controller 8=rml 10=audio；BuiltInPanels.h AssetDragPayload 约定）
uint8_t DragKindOfAssetKind(uint8_t k) {
    switch (k) {
    case 1: return 0;
    case 2: return 4;
    case 3: return 6;
    case 4: return 7;
    case 5: return 8;
    case 6: return 10;
    case 7: return 5;
    case 0:
    default: return 1;
    }
}

} // namespace

void InspectorPanel::DrawScriptFieldRow(EditorApp& app, ecs::Entity e,
                                        const scripting::ScriptSlot& slot,
                                        const scripting::ScriptFieldDesc& fd) {
    using lemon::editor::loc::tr;
    namespace sc = lemon::scripting;
    EditorContext& ctx = app.Ctx();
    const bool playing = ctx.Playing();
    const char* cls = slot.className;

    // ---- 取值（Play = 活体实例经 field_get；Edit = 影子值袋；都无 = 默认值）----
    sc::ScriptFieldValue v;
    v.SetKind(fd.kind);
    bool stored = false;
    if (playing && ctx.Scripts()) {
        if (fd.kind == sc::ScriptFieldKind::String) {
            const int need =
                ctx.Scripts()->ScriptFieldGetRaw(e.id, cls, fd.name.c_str(), nullptr, 0);
            if (need > 0) {
                std::vector<uint8_t> buf((size_t)need + 1, 0);
                if (ctx.Scripts()->ScriptFieldGetRaw(e.id, cls, fd.name.c_str(), buf.data(),
                                                     (uint32_t)buf.size()) ==
                    (int)sc::ScriptFieldKind::String) {
                    v.str.assign((const char*)buf.data());
                    stored = true;
                }
            }
        } else {
            uint8_t buf[sizeof(sc::ScriptFieldValueC)] = {};
            if (ctx.Scripts()->ScriptFieldGetRaw(e.id, cls, fd.name.c_str(), buf,
                                                 (uint32_t)sizeof buf) == (int)fd.kind) {
                std::memcpy(&v.pod, buf, sizeof(sc::ScriptFieldValueC));
                v.pod.kind = (int32_t)fd.kind;
                stored = true;
            }
        }
    } else if (!playing) {
        const sc::ScriptFieldBag* bag = ctx.ActiveScene().TryGet<sc::ScriptFieldBag>(e);
        stored = sc::BagGetValue(bag, cls, fd.name.c_str(), fd.kind, v);
    }
    if (!stored && fd.hasDefault) { // 未编辑：显示脚本默认值（不写档 = C# 默认生效）
        v = fd.def;
        v.SetKind(fd.kind);
    }

    const ecs::Meta* meta = ctx.ActiveScene().TryGet<ecs::Meta>(e);
    const uint64_t guid = meta ? meta->guid : 0;
    // 前值快照（Undo 原料）：只在 Edit 态有意义；袋 JSON 小，逐行取可接受
    const std::string before = playing ? std::string() : ctx.SnapshotScriptFields(e, cls);

    ImGui::PushID(fd.name.c_str());
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    // M15 批⑨（D5）：脚本字段标签同组件字段 = 13px + kTextDim
    FieldLabel(fd.name.c_str());
    if (!fd.tip.empty() && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", fd.tip.c_str());
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-1);

    bool changed = false;
    switch (fd.kind) {
    case sc::ScriptFieldKind::Bool: {
        bool b = v.pod.u != 0;
        if (ImGui::Checkbox("##v", &b)) {
            v.pod.u = b ? 1 : 0;
            changed = true;
        }
        break;
    }
    case sc::ScriptFieldKind::Int32: {
        int32_t i = (int32_t)(int64_t)v.pod.u;
        if (ImGui::DragInt("##v", (int*)&i, 1.0f)) {
            if (fd.hasRange) i = (int32_t)Clampf((float)i, fd.rangeMin, fd.rangeMax);
            v.pod.u = (uint64_t)(int64_t)i;
            changed = true;
        }
        break;
    }
    case sc::ScriptFieldKind::UInt32: {
        // 批⑫ #65：u32 全量直拖（与组件字段 UInt32 同款 DragScalar）——原经
        // int32 窄化往返，≥2^31 的合法值显示为负、拖 +1 即回绕跳变
        uint32_t u = (uint32_t)v.pod.u;
        if (ImGui::DragScalar("##v", ImGuiDataType_U32, &u, 1.0f, nullptr, nullptr, "%u")) {
            if (fd.hasRange) { // range 在 manifest 是 float（提示性），钳到 u32 域
                const uint32_t lo = (uint32_t)std::max(0.0f, fd.rangeMin);
                const uint32_t hi = (uint32_t)std::max(0.0f, fd.rangeMax);
                if (hi >= lo) u = u < lo ? lo : (u > hi ? hi : u);
            }
            v.pod.u = u;
            changed = true;
        }
        break;
    }
    case sc::ScriptFieldKind::Float: {
        float f = (float)v.pod.num;
        if (ImGui::DragFloat("##v", &f, 1.0f)) {
            if (fd.hasRange) f = Clampf(f, fd.rangeMin, fd.rangeMax);
            v.pod.num = f;
            changed = true;
        }
        break;
    }
    case sc::ScriptFieldKind::Double: {
        double d = v.pod.num;
        if (ImGui::DragScalar("##v", ImGuiDataType_Double, &d, 0.01f)) {
            if (fd.hasRange)
                d = (double)Clampf((float)d, fd.rangeMin, fd.rangeMax);
            v.pod.num = d;
            changed = true;
        }
        break;
    }
    case sc::ScriptFieldKind::String: {
        // 字段名上限 63B 是 manifest 契约；值宽度不封顶——imgui_stdlib 的
        // std::string 直绑（M8.5 review 高④：原 256B 栈缓冲把 ≥256B 值静默截断，
        // 且一改动即把截断值整条写回值袋 = 长字符串内容丢失），同下文
        // "##new_script_name" 的用法
        if (ImGui::InputText("##v", &v.str)) changed = true;
        break;
    }
    case sc::ScriptFieldKind::Enum: {
        int64_t idx = (int64_t)v.pod.u;
        const char* label = (idx >= 0 && idx < (int64_t)fd.enumNames.size())
                                ? fd.enumNames[(size_t)idx].c_str()
                                : "?";
        if (ImGui::BeginCombo("##v", label)) {
            for (size_t i = 0; i < fd.enumNames.size(); ++i)
                if (ImGui::Selectable(fd.enumNames[i].c_str(), (int64_t)i == idx)) {
                    v.pod.u = (uint64_t)i;
                    changed = true;
                }
            ImGui::EndCombo(); // 命中不可提前 return（Begin/End 必须配对）
        }
        break;
    }
    case sc::ScriptFieldKind::Vec2: {
        float xy[2] = {v.pod.v2[0], v.pod.v2[1]};
        if (ImGui::DragFloat2("##v", xy, 1.0f)) {
            v.pod.v2[0] = xy[0];
            v.pod.v2[1] = xy[1];
            changed = true;
        }
        break;
    }
    case sc::ScriptFieldKind::Color: {
        // ABGR 打包与 C++ FieldHint::ColorHex 同口径（组件控件同款解包/回包）
        const uint32_t c = (uint32_t)v.pod.u;
        float col[4] = {((c >> 0) & 0xFF) / 255.0f, ((c >> 8) & 0xFF) / 255.0f,
                        ((c >> 16) & 0xFF) / 255.0f, ((c >> 24) & 0xFF) / 255.0f};
        if (ImGui::ColorEdit4("##v", col,
                              ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar)) {
            v.pod.u = (uint32_t)(col[0] * 255) | ((uint32_t)(col[1] * 255) << 8) |
                      ((uint32_t)(col[2] * 255) << 16) | ((uint32_t)(col[3] * 255) << 24);
            changed = true;
        }
        break;
    }
    case sc::ScriptFieldKind::AssetRef: {
        // 批④ 的选择器族已就位（DrawGuidSlot kind 过滤 + 拖入 + 清空）：此处按
        // manifest 的 assetKind 过滤类别，值 = u64 全量 guid（16-hex）
        uint64_t g = v.pod.u;
        DrawGuidSlot(app, (uint8_t*)&g, TypeOfAssetKind(fd.assetKind),
                     DragKindOfAssetKind(fd.assetKind), tr("insp.script_asset_none"));
        if (g != v.pod.u) {
            v.pod.u = g;
            v.pod.aux = fd.assetKind;
            changed = true;
        }
        break;
    }
    case sc::ScriptFieldKind::None:
    default:
        ImGui::TextDisabled("?");
        break;
    }

    // ---- 写回（Play = field_set；Edit = 袋 + dirty）----
    if (changed) {
        if (playing) {
            if (ctx.Scripts()) {
                if (fd.kind == sc::ScriptFieldKind::String)
                    ctx.Scripts()->ScriptFieldSetRaw(e.id, cls, fd.name.c_str(),
                                                     (const uint8_t*)v.str.c_str(),
                                                     (uint32_t)v.str.size());
                else
                    ctx.Scripts()->ScriptFieldSetRaw(e.id, cls, fd.name.c_str(),
                                                     (const uint8_t*)&v.pod,
                                                     (uint32_t)sizeof(sc::ScriptFieldValueC));
            }
        } else {
            sc::ScriptFieldBag* bag = ctx.ActiveScene().TryGet<sc::ScriptFieldBag>(e);
            if (!bag) bag = &ctx.ActiveScene().Emplace<sc::ScriptFieldBag>(e);
            if (!sc::BagSetValue(*bag, cls, fd.name.c_str(), fd.kind, v))
                LEMON_WARN("脚本字段写入失败（袋槽满/原文损坏）：%s.%s", cls, fd.name.c_str());
            ctx.MarkSceneDirty();
        }
    }

    // ---- Undo（Edit 态）：首个变更帧拍前值，交互结束沿入栈（拖拽天然合并）----
    // 批⑫ #28：配对键 (guid, &fd) 且 guid!=0——&fd 是 manifest 描述符地址（跨实体
    // 同址），单用会把别实体同名字段的编辑错配进旧会话；guid=0（无 Meta）不参与
    //（FindByGuid(0) 会落到错误实体）。行仍在绘制时刷新帧号，OnGui 帧首按帧号
    // 超时清配对（结束沿 IsItemDeactivatedAfterEdit 只在释放后那一帧有效——行
    // 未提交即消失（段折叠/滚出裁剪/切换选中）则永不可达，陈旧配对必须作废）
    if (!playing && guid) {
        const bool tracked = sfUndoField_ == (const void*)&fd && sfUndoGuid_ == guid;
        if (tracked) sfUndoFrame_ = ImGui::GetFrameCount();
        if (changed && !tracked) {
            sfUndoBefore_ = before; // before 取自控件绘制前 = 变更前状态
            sfUndoGuid_ = guid;
            sfUndoField_ = (const void*)&fd;
            sfUndoFrame_ = ImGui::GetFrameCount();
        }
        const bool ended = ImGui::IsItemDeactivatedAfterEdit() ||
                           (changed && !ImGui::IsItemActive());
        if (sfUndoField_ == (const void*)&fd && sfUndoGuid_ == guid && ended) {
            const std::string after = ctx.SnapshotScriptFields(e, cls);
            if (after != sfUndoBefore_)
                ctx.PushScriptFieldUndo("脚本字段", guid, cls, sfUndoBefore_, after);
            sfUndoField_ = nullptr;
        }
    }

    // 未覆盖标记：显示的是脚本默认值（写档后消失）
    if (!stored) {
        ImGui::SameLine();
        ImGui::TextDisabled("(%s)", tr("insp.script_field_default"));
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tr("insp.script_field_default_tip"));
    }
    ImGui::PopID();
}

void InspectorPanel::OnGui(EditorApp& app) {
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    // 窗口标题本地化；### 后段（=Name()）保窗口身份/停靠/ini 不随语言变
    if (!BeginPanelWindow(app, Name())) return;
    EditorContext& ctx = app.Ctx();
    // 批⑫ #28：帧号超时兜底——配对行上一帧没画（段折叠/滚出裁剪/切换选中）即清
    // 配对（结束沿只在释放后那一帧有效，行不画则永不可达；陈旧配对会让后续
    // 编辑按旧 before 错配/静默失 Undo）
    if (sfUndoField_ && ImGui::GetFrameCount() - sfUndoFrame_ > 1) sfUndoField_ = nullptr;
    // Play 横幅（M5 批④ / ADR-011）：显式告知调参改动随 Stop 丢弃——正路 =
    // 编辑态改 → Play 验证（波次表/数值全是编辑态可改的字段）
    if (ctx.Playing()) {
        ImGui::PushStyleColor(ImGuiCol_Text, theme::kTextWarn);
        ImGui::TextUnformatted(tr("insp.play_banner"));
        ImGui::PopStyleColor();
        ImGui::Separator();
    }
    DrawLayerDialogs(app); // M12 批⑤b：清空/删除确认（根窗口模态）
    ctx.PruneSelection();
    // ---- 新建脚本自动挂载（A 件三补）：创建成功 → pending 记实体+类名；热重载
    // 换域出新类型即挂（挂载目标 = 存储句柄，不依赖当前选中；15s 超时兜编译失败，
    // 实体销毁静默放弃）----
    if (!pendingAttachClass_.empty()) {
        ecs::Scene& s = ctx.ActiveScene();
        if (!s.Alive(pendingAttachEntity_) ||
            ImGui::GetTime() > pendingAttachDeadline_) {
            if (s.Alive(pendingAttachEntity_))
                LEMON_WARN("自动挂载 %s 超时（编译失败？）——修复后请从「添加脚本」"
                           "手动挂载",
                           pendingAttachClass_.c_str());
            pendingAttachClass_.clear();
        } else {
            bool found = false;
            for (const std::string& n : ctx.ScriptTypeNames())
                if (n == pendingAttachClass_) {
                    found = true;
                    break;
                }
            if (found) {
                // 同菜单口径：找同名 .cs 资产关联 guid（布局归一后 .cs 进资产库有
                // guid；旧布局 Game/ 兜底时无 = 0，仅类名装配）
                uint64_t guid = 0;
                for (const auto& a : ctx.Assets().Entries()) {
                    if (a.type != AssetType::Script || a.missing) continue;
                    std::string stem = a.FileName();
                    if (size_t dot = stem.find_last_of('.'); dot != std::string::npos)
                        stem.resize(dot);
                    if (stem == pendingAttachClass_) {
                        guid = a.guid;
                        break;
                    }
                }
                const std::string before = ctx.SnapshotSceneJson();
                ctx.AttachScript(pendingAttachEntity_, guid,
                                 pendingAttachClass_.c_str());
                autoExpandScript_ = true; // 挂完展开脚本段
                if (!ctx.Playing()) ctx.PushStructuralUndo("挂脚本", before);
                LEMON_LOG("已自动挂载脚本 %s（热重载后）", pendingAttachClass_.c_str());
                pendingAttachClass_.clear();
            }
        }
    }
    ecs::Entity e = ctx.Primary();
    if (e.IsNull()) {
        // M12 批⑤b：图层选中与实体选中互斥——检查器切「图层页」
        if (ctx.SelectedLayerId() != 0 && ctx.ActiveLayer()) {
            DrawLayerPage(app);
            ImGui::End();
            return;
        }
        // M15 批⑨（D5）：空态两行 + 快捷键第三行（EmptyState 吃掉剩余高度；第三行
        // 按同款留白算式自绘在次行下，外层再给一行 13px 位）
        const ImVec2 ec = ImGui::GetCursorScreenPos();
        const float eavailW = ImGui::GetContentRegionAvail().x;
        const float eavailH = ImGui::GetContentRegionAvail().y;
        av::EmptyState(tr("insp.empty_title"), tr("insp.empty_hint"));
        {
            const float padRaw = (eavailH - 62.0f) * 0.35f;
            const float top = ec.y + (padRaw < 6.0f ? 6.0f : (padRaw > 64.0f ? 64.0f : padRaw));
            const float y = top + ImGui::GetTextLineHeightWithSpacing() +
                            theme::FontSecondaryPx() + ImGui::GetStyle().ItemSpacing.y + 6.0f;
            av::SecondaryFontScope fs;
            const char* shortcuts = tr("insp.empty_shortcuts");
            const float w = ImGui::CalcTextSize(shortcuts).x;
            ImGui::GetWindowDrawList()->AddText(
                ImVec2(ec.x + eavailW * 0.5f - w * 0.5f, y), av::ColorOf(theme::kTextDim),
                shortcuts);
        }
        ImGui::End();
        return;
    }

    // 实体头：名字（Meta.tag 就地编辑）+ id/guid
    if (ecs::Meta* m = ctx.ActiveScene().TryGet<ecs::Meta>(e)) {
        char buf[25];
        std::memcpy(buf, m->tag, 24);
        buf[24] = 0;
        std::string s(buf);
        ImGui::SetNextItemWidth(-1);
        if (ImGui::InputText("##tag", &s)) {
            std::memset(m->tag, 0, 24);
            std::memcpy(m->tag, s.c_str(), std::min<size_t>(s.size(), 23));
            ctx.MarkSceneDirty();
        }
        ImGui::TextDisabled("id %llu  guid %016llx", (unsigned long long)e.id,
                            (unsigned long long)m->guid);

        // Prefab 条带（M15 批⑨ D5）：整行 28 高、kTableHead 圆角底；左 = 类型图标 +
        // 源名（在源 accent / 缺失 error，缺失带后缀）；右 = 三动作右对齐 13px 文字钮
        //（Unpack → Revert → Apply 自右向左）。动作 / Undo / 提前返回语义同旧栏。
        if (m->prefabId) {
            const AssetEntry* pf = ctx.Assets().FindByGuid(m->prefabId);
            const bool srcMissing = !pf || pf->missing;
            const ImVec2 bp = ImGui::GetCursorScreenPos();
            const float bw = ImGui::GetContentRegionAvail().x;
            ImDrawList* dl = ImGui::GetWindowDrawList();
            // 三动作量宽（13px；缺失时 Revert 位换成不可用文本）
            float wApply = 0.0f, wRevert = 0.0f, wBreak = 0.0f;
            {
                av::SecondaryFontScope fs;
                const float pad = 8.0f;
                wApply = ImGui::CalcTextSize(tr("insp.prefab_apply")).x + pad * 2.0f;
                wBreak = ImGui::CalcTextSize(tr("insp.prefab_break")).x + pad * 2.0f;
                wRevert = srcMissing
                              ? ImGui::CalcTextSize(tr("insp.prefab_revert_disabled")).x
                              : ImGui::CalcTextSize(tr("insp.prefab_revert")).x + pad * 2.0f;
            }
            const float rightEdge = bp.x + bw - 8.0f;
            const float gap = 8.0f;
            const float xBreak = rightEdge - wBreak;
            const float xRevert = xBreak - gap - wRevert;
            const float xApply = xRevert - gap - wApply;
            // 条底 + 左起类型图标 / 源名（16 设计 px = 主字号）
            dl->AddRectFilled(bp, ImVec2(bp.x + bw, bp.y + 28.0f),
                              av::ColorOf(theme::kTableHead), 3.0f);
            const ImVec4 srcCol = srcMissing ? theme::kTextError : theme::kAccent;
            ui::DrawIconAt(app, IconKind::AssetPrefab, ImVec2(bp.x + 16.0f, bp.y + 14.0f),
                           16.0f, av::ColorOf(srcCol));
            std::string srcName = pf ? pf->FileName()
                                     : std::string(tr("insp.prefab_source_missing"));
            if (pf && pf->missing) srcName += tr("insp.prefab_missing_suffix");
            av::DrawTextEllipsified(dl, bp.x + 30.0f, bp.y + 3.0f, srcName,
                                    xApply - bp.x - 38.0f, av::ColorOf(srcCol));
            // 三动作（透明底文字钮）；动作在排版后按旧顺序执行
            bool doApply = false, doRevert = false, doBreak = false;
            {
                av::SecondaryFontScope fs;
                ImGui::PushStyleColor(ImGuiCol_Button, theme::kTransparent);
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, theme::kBgHover);
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, theme::kBgActive);
                ImGui::PushStyleColor(ImGuiCol_Text, theme::kText);
                ImGui::PushStyleColor(ImGuiCol_Border, theme::kTransparent); // 文字钮无框
                ImGui::SetCursorScreenPos(ImVec2(xApply, bp.y + 3.0f));
                doApply = ImGui::Button(tr("insp.prefab_apply"), ImVec2(wApply, 22.0f));
                if (srcMissing) {
                    const char* off = tr("insp.prefab_revert_disabled");
                    dl->AddText(ImVec2(xRevert + wRevert - ImGui::CalcTextSize(off).x,
                                       bp.y + 7.5f),
                                av::ColorOf(theme::kTextDim), off);
                } else {
                    ImGui::SetCursorScreenPos(ImVec2(xRevert, bp.y + 3.0f));
                    doRevert = ImGui::Button(tr("insp.prefab_revert"), ImVec2(wRevert, 22.0f));
                }
                ImGui::SetCursorScreenPos(ImVec2(xBreak, bp.y + 3.0f));
                doBreak = ImGui::Button(tr("insp.prefab_break"), ImVec2(wBreak, 22.0f));
                ImGui::PopStyleColor(5);
            }
            ImGui::SetCursorScreenPos(ImVec2(bp.x, bp.y + 28.0f));
            if (doApply) { // 实例写回源（含子树）
                ctx.ApplyPrefabInstance(e);
                ctx.MarkSceneDirty();
            }
            if (doRevert) { // 整体回到源资产态（destroy + 重建）
                const std::string before = ctx.SnapshotSceneJson();
                const bool ok = ctx.RevertPrefabInstance(e);
                if (!ok) LEMON_WARN("Revert 失败（源资产缺失？）");
                else if (!ctx.Playing()) ctx.PushStructuralUndo("Prefab Revert", before);
                // 实体已重建，旧句柄失效 → 本帧不再绘制其余控件
                ImGui::Separator();
                ImGui::End();
                return;
            }
            if (doBreak) { // 断链成普通实体
                const std::string before = ctx.SnapshotSceneJson();
                ctx.BreakPrefabInstance(e);
                if (!ctx.Playing()) ctx.PushStructuralUndo("Prefab Break", before);
            }
            ImGui::Separator();
        }
    }
    ImGui::Separator();

    auto& reg = ecs::ComponentRegistry::Instance();
    for (uint16_t id = 0; id < reg.Count(); ++id) {
        const ComponentMeta& meta = reg.At(id);
        if (!meta.hasFn || !meta.hasFn(ctx.ActiveScene(), e)) continue;
        DrawComponent(app, meta, e);
    }

    // ---- ScriptBox 段（M4.4 装配通路 #7：不入注册表 → 手绘；M6a 批⓪ 列表化，
    // 每槽一 combo + 移除；同类型唯一——已挂类型菜单置灰）----
    scripting::ScriptBox* sb = ctx.ActiveScene().TryGet<scripting::ScriptBox>(e);
    if (sb) {
        // 标题本地化 + ### 后缀保 header ID 不随语言变（展开态不丢）。
        // 默认折叠（2026-10-14 三件套）；全折展请求/挂脚本后自动展开走存储直写
        const std::string scriptHeader = std::string(tr("insp.script")) + "###Script";
        if (setAllOpen_ >= 0)
            ImGui::GetStateStorage()->SetInt(ImGui::GetID(scriptHeader.c_str()), setAllOpen_);
        else if (autoExpandScript_) {
            ImGui::GetStateStorage()->SetInt(ImGui::GetID(scriptHeader.c_str()), 1);
            autoExpandScript_ = false; // 一次性
        }
        // 头部与组件头同 FramePadding（DrawComponent 批⑨ 头部同款 (4,3) = 28 高；
        // 旧 (4,2) = 26 高比组件头矮 2px，2026-12-01 随自绘对齐一并统一）
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4, 3));
        const bool scriptOpen = ImGui::CollapsingHeader(scriptHeader.c_str());
        ImGui::PopStyleVar();
        // 头部自绘（2026-12-01）：对齐组件头（DrawComponent 同款整条覆盖重画）
        // ——CollapsingHeader 只留开合/命中，底 + chevron + 类型图标 + 标题全
        // 自绘（图标 = AssetScript 资产脚本同款字形，与组件头同位 +28 / 16px）。
        // Header 系色半透明（α0.60/0.75/0.85），ImGui 画头时才合上窗口底色，
        // 盖矩形须先合出最终不透明色再盖，防原生三角/标题/边框透出。
        {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImVec2 p0 = ImGui::GetItemRectMin(), p1 = ImGui::GetItemRectMax();
            const bool hov = ImGui::IsItemHovered(), held = ImGui::IsItemActive();
            const ImVec4& hb = ImGui::GetStyle().Colors[held ? ImGuiCol_HeaderActive
                                       : hov ? ImGuiCol_HeaderHovered
                                             : ImGuiCol_Header];
            const ImVec4& wb = ImGui::GetStyle().Colors[ImGuiCol_WindowBg];
            dl->AddRectFilled(
                p0, p1, ImGui::ColorConvertFloat4ToU32(ImVec4(
                            hb.x * hb.w + wb.x * (1.0f - hb.w),
                            hb.y * hb.w + wb.y * (1.0f - hb.w),
                            hb.z * hb.w + wb.z * (1.0f - hb.w), 1.0f)),
                ImGui::GetStyle().FrameRounding);
            ui::DrawIconAt(app, scriptOpen ? IconKind::ChevronDown : IconKind::ChevronRight,
                           ImVec2(p0.x + 8.0f, p0.y + 14.0f), 16.0f,
                           av::ColorOf(theme::kTextDim));
            ui::DrawIconAt(app, IconKind::AssetScript, ImVec2(p0.x + 28.0f, p0.y + 14.0f),
                           16.0f, av::ColorOf(theme::kTextDim));
            av::DrawTextEllipsified(dl, p0.x + 46.0f, p0.y + 3.0f, tr("insp.script"),
                                    (p1.x - 8.0f) - (p0.x + 46.0f),
                                    av::ColorOf(scriptOpen ? theme::kTextBright
                                                           : theme::kText));
        }
        if (scriptOpen) {
            const auto& names = ctx.ScriptTypeNames();
            for (uint32_t i = 0; i < sb->count; ++i) {
                scripting::ScriptSlot& s = sb->slots[i];
                ImGui::PushID((int)i);
                char cur[40];
                std::snprintf(cur, sizeof(cur), "%s%s",
                              s.className[0] ? "" : tr("insp.script_none"), s.className);
                ImGui::SetNextItemWidth(-52);
                if (ImGui::BeginCombo("##script", cur)) {
                    for (const std::string& n : names) {
                        const bool taken = scripting::FindSlot(*sb, n.c_str()) >= 0 &&
                                           n != s.className;
                        char item[72];
                        std::snprintf(item, sizeof(item), "%s%s",
                                      taken ? tr("insp.script_attached") : "", n.c_str());
                        if (!ImGui::Selectable(item, n == s.className,
                                               taken ? ImGuiSelectableFlags_Disabled : 0))
                            continue;
                        // 关联同名 .cs 资产（stem == 类名；找不到 = guid 0 仅类名装配）
                        uint64_t guid = 0;
                        for (const auto& a : ctx.Assets().Entries()) {
                            if (a.type != AssetType::Script || a.missing) continue;
                            std::string stem = a.FileName();
                            if (size_t dot = stem.find_last_of('.'); dot != std::string::npos)
                                stem.resize(dot);
                            if (stem == n) {
                                guid = a.guid;
                                break;
                            }
                        }
                        // #94：换绑入结构轨——ScriptBox 不入 ComponentRegistry（属性轨
                        // 够不到），相邻挂载/移除都有 Undo，同槽换类型不得裸奔
                        const std::string before = ctx.SnapshotSceneJson();
                        ctx.SetSlotScript(e, i, guid, n.c_str());
                        if (!ctx.Playing()) ctx.PushStructuralUndo("换绑脚本", before);
                    }
                    ImGui::EndCombo();
                }
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("%s",
                                      trFmt("insp.script_tooltip",
                                            {s.scriptGuid ? AssetDatabase::GuidToHex(
                                                                s.scriptGuid)
                                                                .c_str()
                                                          : std::string_view(
                                                                tr("insp.script_no_asset")),
                                             std::to_string(s.typeId),
                                             s.typeId >= 0
                                                 ? std::string_view(tr("insp.script_resolved"))
                                                 : std::string_view(
                                                       tr("insp.script_unresolved"))})
                                          .c_str());
                ImGui::SameLine();
                bool slotRemoved = false;
                if (ImGui::SmallButton("×")) {
                    const std::string before = ctx.SnapshotSceneJson();
                    ctx.RemoveScriptSlot(e, i);
                    if (!ctx.Playing()) ctx.PushStructuralUndo("移除脚本", before);
                    slotRemoved = true;
                }
                if (slotRemoved) { // M8.5 review 高③：count 归零时 RemoveScriptSlot 整组件
                    ImGui::PopID(); // 移除（EnTT swap-and-pop 池可能重排）——sb/s 均已失
                    break;          // 效，本帧不再画后续槽与字段表（同 DrawComponent 的
                                   // 「池可能重排，本帧不画，下帧重取」口径）；非末槽删除
                                   // 时 slots[i] 已被 RemoveSlot 前移，同样留待下帧
                }
                // ---- 字段表（M8.5 批③，ADR-020 M6）：manifest 有描述才展开。
                // 值双态 = Edit 影子值袋 / Play field_get-set；控件族与 C++ 组件
                // 同 hint 同控件（Bool/Enum/Color/Range/vec2/string/assetRef）
                if (s.className[0]) {
                    const auto& types = ctx.ScriptFieldTypes();
                    if (const scripting::ScriptTypeDesc* td =
                            scripting::FindTypeDesc(types, s.className);
                        td && !td->fields.empty()) {
                        ImGui::Indent(6.0f);
                        if (ImGui::BeginTable("##script_fields", 2,
                                              ImGuiTableFlags_SizingStretchProp)) {
                            ImGui::TableSetupColumn(
                                "name", ImGuiTableColumnFlags_WidthFixed,
                                ImGui::CalcTextSize("sortingLayer").x + 20);
                            ImGui::TableSetupColumn("value");
                            for (const scripting::ScriptFieldDesc& fd : td->fields)
                                DrawScriptFieldRow(app, e, s, fd);
                            ImGui::EndTable();
                        }
                        ImGui::Unindent(6.0f);
                    }
                }
                ImGui::PopID();
            }
        }
    }
    setAllOpen_ = -1; // 全折展请求已遍历所有头（组件 + 脚本段），本遍历消费

    ImGui::Spacing();
    const bool canAdd = !ctx.ActiveScene().Has<scripting::ScriptBox>(e) ||
                        ctx.ActiveScene().Get<scripting::ScriptBox>(e).count <
                            scripting::kMaxScriptsPerEntity;
    if (!canAdd) ImGui::BeginDisabled();
    if (ImGui::Button(tr("insp.add_script"))) ImGui::OpenPopup("add_script");
    if (!canAdd) ImGui::EndDisabled();
    if (canAdd && ImGui::IsItemHovered())
        ImGui::SetTooltip("%s",
                          trFmt("insp.add_script_tooltip_fmt",
                                {std::to_string(scripting::kMaxScriptsPerEntity)})
                              .c_str());
    if (ImGui::BeginPopup("add_script")) {
        // ---- 新建脚本（2026-10-14 A 件）：模板 .cs 落盘 → watcher 热重载自动编译
        // 换域 → 数秒后类型出现在本菜单。无脚本工程 = 置灰（tooltip 复用宿主缺失）----
        std::string csproj, dll;
        const bool hostReady = app.FindGameProject(csproj, dll);
        if (ImGui::MenuItem(tr("insp.new_script"), nullptr, false, hostReady)) {
            newScriptOpen_ = true;
            newScriptFocus_ = true;
        }
        if (!hostReady && ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tr("insp.no_script_host"));
        ImGui::Separator();
        const auto& names = ctx.ScriptTypeNames();
        if (names.empty()) ImGui::TextDisabled("%s", tr("insp.no_script_host"));
        for (const std::string& n : names) {
            // 同类型唯一：已挂类型置灰（入口闸的 UI 面；AttachScript 内再兜底）
            const scripting::ScriptBox* box =
                ctx.ActiveScene().TryGet<scripting::ScriptBox>(e);
            const bool taken = box && scripting::FindSlot(*box, n.c_str()) >= 0;
            char item[72];
            std::snprintf(item, sizeof(item), "%s%s",
                          taken ? tr("insp.script_attached") : "", n.c_str());
            if (!ImGui::MenuItem(item, nullptr, false, !taken)) continue;
            // 关联同名 .cs 资产（文件 stem == 类名；找不到 = guid 0，仅类名装配）
            uint64_t guid = 0;
            for (const auto& a : ctx.Assets().Entries()) {
                if (a.type != AssetType::Script || a.missing) continue;
                std::string stem = a.FileName();
                if (size_t dot = stem.find_last_of('.'); dot != std::string::npos)
                    stem.resize(dot);
                if (stem == n) {
                    guid = a.guid;
                    break;
                }
            }
            const std::string before = ctx.SnapshotSceneJson();
            ctx.AttachScript(e, guid, n.c_str());
            autoExpandScript_ = true; // 挂完即可配参数（脚本段可能刚建/在折叠态）
            if (!ctx.Playing()) ctx.PushStructuralUndo("挂脚本", before);
        }
        ImGui::EndPopup();
    }
    // ---- 新建脚本对话框（A 件二轮重设计：类名 + 存储路径 + 预览 + 浏览钮）----
    // 目录浏览走面板私有 scriptPicker_（模态不叠加：开 picker 前先关本框，选定/
    // 取消回填后 newScriptReopen_ 重开——向导 WizardDir 同款回路）
    if (PickerResult r = scriptPicker_.Draw(app); r.action != PickerAction::None) {
        if (r.action == PickerAction::Open && !r.path.empty()) {
            namespace fs = std::filesystem;
            std::error_code ec;
            const fs::path root(ctx.Assets().ProjectRoot());
            const fs::path rel = fs::relative(fs::path(r.path), root, ec);
            newScriptLoc_ = ec ? r.path : rel.generic_string(); // 项目外原样存，校验拦
        }
        newScriptReopen_ = true;
    }
    if (newScriptOpen_) {
        newScriptOpen_ = false;
        newScriptName_.clear();
        if (newScriptLoc_.empty()) newScriptLoc_ = "Assets/Scripts";
        ImGui::OpenPopup("###new_script");
    }
    if (newScriptReopen_) {
        newScriptReopen_ = false;
        ImGui::OpenPopup("###new_script");
    }
    if (ImGui::BeginPopupModal((std::string(tr("insp.new_script")) + "###new_script").c_str(),
                               nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        namespace fs = std::filesystem;
        std::string csproj, dll;
        const bool hostReady = app.FindGameProject(csproj, dll);
        const fs::path gameDir = fs::path(csproj).parent_path();
        const fs::path absLoc = fs::path(ctx.Assets().ProjectRoot()) / newScriptLoc_;
        // 校验链：宿主 → 类名（C# 标识符，重名类会炸编译）→ 路径域（脚本工程内，
        // 外侧 .cs 不进 csproj glob 也无 watcher）→ 目标文件重名
        const std::string& name = newScriptName_;
        bool ok = hostReady;
        const char* why = tr("insp.no_script_host");
        if (ok && (name.empty() || name.size() > 48)) {
            ok = false;
            why = tr("insp.new_script_bad_name");
        }
        if (ok) {
            for (size_t i = 0; i < name.size(); ++i) {
                const char c = name[i];
                const bool good = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                                  c == '_' || (i > 0 && c >= '0' && c <= '9');
                if (!good) {
                    ok = false;
                    why = tr("insp.new_script_bad_name");
                    break;
                }
            }
        }
        if (ok && IsCSharpKeyword(name)) { // review F29：关键字类名炸编译 → 伪装挂载超时
            ok = false;
            why = tr("insp.new_script_keyword_name");
        }
        if (ok && !PathWithin(absLoc, gameDir)) {
            ok = false;
            why = tr("insp.new_script_bad_path");
        }
        if (ok) {
            // 注册表身份 = 类型短名（Behaviours.Register 存 t.Name，菜单/场景
            // className 同键）——同名即撞车（不同命名空间同名短名同样歧义）
            for (const std::string& n : ctx.ScriptTypeNames())
                if (n == name) {
                    ok = false;
                    why = tr("insp.new_script_exists");
                    break;
                }
        }
        std::error_code fileEc;
        if (ok && fs::exists(absLoc / (name + ".cs"), fileEc)) {
            ok = false;
            why = tr("insp.new_script_exists");
        }
        // 预览串：项目根相对的最终落盘路径
        char preview[320];
        std::snprintf(preview, sizeof(preview), "%s%s%s.cs",
                      newScriptLoc_.c_str(),
                      (!newScriptLoc_.empty() && newScriptLoc_.back() == '/') ? "" : "/",
                      name.empty() ? "…" : name.c_str());
        ImGui::TextUnformatted(tr("insp.new_script_prompt"));
        ImGui::Spacing();
        // 三行左标签对齐（标签列取最长 + 间距；值列固定宽——AlwaysAutoResize 下
        // 负宽会与内容宽互推）
        float labelW = ImGui::CalcTextSize(tr("insp.new_script_preview_label")).x;
        labelW = ImGui::CalcTextSize(tr("insp.new_script_loc_label")).x > labelW
                     ? ImGui::CalcTextSize(tr("insp.new_script_loc_label")).x
                     : labelW;
        labelW = ImGui::CalcTextSize(tr("insp.new_script_name_label")).x > labelW
                     ? ImGui::CalcTextSize(tr("insp.new_script_name_label")).x
                     : labelW;
        labelW += 12.0f;
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(tr("insp.new_script_name_label"));
        ImGui::SameLine(labelW);
        ImGui::SetNextItemWidth(340.0f);
        if (newScriptFocus_) ImGui::SetKeyboardFocusHere(0);
        const bool entered = ImGui::InputText(
            "##new_script_name", &newScriptName_,
            ImGuiInputTextFlags_EnterReturnsTrue |
                (newScriptFocus_ ? ImGuiInputTextFlags_AutoSelectAll : 0));
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(tr("insp.new_script_loc_label"));
        ImGui::SameLine(labelW);
        ImGui::SetNextItemWidth(304.0f);
        ImGui::InputText("##new_script_loc", &newScriptLoc_);
        ImGui::SameLine();
        if (ImGui::Button("...", ImVec2(32, 0)) && hostReady) {
            std::error_code dirEc;
            const fs::path start = fs::is_directory(absLoc, dirEc) ? absLoc : gameDir;
            scriptPicker_.SetQuickDirs({{"Scripts", gameDir.string()}});
            scriptPicker_.OpenDir(tr("insp.new_script_pick_dir"), start.string());
            ImGui::CloseCurrentPopup(); // 模态不叠加：本框先收，picker 定后重开
        }
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(tr("insp.new_script_preview_label"));
        ImGui::SameLine(labelW);
        ImGui::SetNextItemWidth(340.0f);
        ImGui::InputText("##new_script_preview", preview, sizeof(preview),
                         ImGuiInputTextFlags_ReadOnly);
        newScriptFocus_ = false;
        if (!ok && (!name.empty() || newScriptLoc_ != "Assets/Scripts")) {
            ImGui::PushStyleColor(ImGuiCol_Text, theme::kTextWarn);
            ImGui::TextUnformatted(why);
            ImGui::PopStyleColor();
        }
        // 右下按钮对：取消 | 创建
        const float bwCancel = ImGui::CalcTextSize(tr("insp.new_script_cancel")).x + 24.0f;
        const float bwCreate = ImGui::CalcTextSize(tr("insp.new_script_create")).x + 24.0f;
        const float rightX = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x -
                             bwCancel - bwCreate - 8.0f;
        if (rightX > ImGui::GetCursorPosX()) ImGui::SetCursorPosX(rightX);
        if (ImGui::Button(tr("insp.new_script_cancel"))) ImGui::CloseCurrentPopup();
        ImGui::SameLine();
        ImGui::BeginDisabled(!ok);
        const bool create = ImGui::Button(tr("insp.new_script_create")) || (entered && ok);
        ImGui::EndDisabled();
        if (create && ok && CreateNewScript(app, name, newScriptLoc_)) {
            // 热重载完成后自动挂载到当前实体（Unity「New Script」同款闭环）
            pendingAttachEntity_ = e;
            pendingAttachClass_ = name;
            pendingAttachDeadline_ = ImGui::GetTime() + 15.0;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    ImGui::Spacing();
    // M15 批⑨（D5）：添加组件栏——全区宽 26 高、kBgMid 底、前置加号图标 + 文案。
    // 按钮 ID 仍取原语言包文案（不改既有 ID）；文案由 drawlist 重画以避开居中布局。
    static std::string addCompFilter; // 弹层搜索词（本批不新增面板成员；单实例足够）
    // M15 批⑯：分类组展开态（显式镜像 TreeNode 存储值；每次打开弹层清零 = 默认收起）
    static bool addCompCatOpen[(int)ecs::ComponentCategory::Count] = {};
    ImGui::PushStyleColor(ImGuiCol_Button, theme::kBgMid);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, theme::kBgHover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, theme::kBgActive);
    {
        ImVec4 noText = theme::kText;
        noText.w = 0.0f; // 令牌派生透明：按钮自带文案不画（下由 drawlist 重画）
        ImGui::PushStyleColor(ImGuiCol_Text, noText);
    }
    const bool addClicked = ImGui::Button(tr("insp.add_component"), ImVec2(-1.0f, 26.0f));
    ImGui::PopStyleColor(4);
    if (addClicked) {
        addCompFilter.clear();
        for (bool& o : addCompCatOpen) o = false;
        ImGui::OpenPopup("add_comp");
    }
    {
        const ImVec2 bmin = ImGui::GetItemRectMin(), bmax = ImGui::GetItemRectMax();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ui::DrawIconAt(app, IconKind::Add,
                       ImVec2(bmin.x + 16.0f, (bmin.y + bmax.y) * 0.5f), 16.0f,
                       av::ColorOf(theme::kText));
        dl->AddText(ImVec2(bmin.x + 30.0f, bmin.y + 2.0f), av::ColorOf(theme::kText),
                    tr("insp.add_component"));
    }
    if (ImGui::BeginPopup("add_comp")) {
        ImGui::SetNextItemWidth(280.0f);
        {
            // M15 批⑨：弹层搜索框 13px（ASCII 不区分大小写过滤显示名）
            av::SecondaryFontScope fs;
            ImGui::InputTextWithHint("##add_comp_search", tr("insp.add_component_search_hint"),
                                     &addCompFilter);
        }
        // M15 批⑯：按 ComponentMeta::category 分组折叠——默认收起（每次打开重置，
        // 弹层恒为一屏内的组行）+ 组名 + 右对齐可添加计数；搜索态跨分类平铺
        //（登记序，Unity 同款）。空组（已全部挂载 / 受保护）不显示。
        // 本帧可添加项按登记序收集，分桶视图与平铺视图共用同一过滤
        static std::vector<const ComponentMeta*> addable; // 复用容量：弹层每帧免分配
        addable.clear();
        for (uint16_t id = 0; id < reg.Count(); ++id) {
            const ComponentMeta& meta = reg.At(id);
            if (!meta.emplaceFn || !meta.hasFn) continue;
            if (ProtectedComponent(meta.name)) continue;
            if (meta.hasFn(ctx.ActiveScene(), e)) continue;
            if (!AsciiContainsNoCase(DisplayName(meta.name), addCompFilter.c_str())) continue;
            addable.push_back(&meta);
        }
        const auto drawItem = [&](const ComponentMeta& meta) {
            if (ImGui::MenuItem(DisplayName(meta.name))) {
                const std::string before = ctx.SnapshotSceneJson();
                meta.emplaceFn(ctx.ActiveScene(), e);
                autoExpandCompId_ = (int)meta.id; // 新增自动展开：挂完直接配（Unity 同款）
                ctx.MarkSceneDirty(); // 新登记组件零编辑器代码即出现在此（验收点）
                if (!ctx.Playing())
                    ctx.PushStructuralUndo("添加组件", before);
            }
        };
        if (!addCompFilter.empty()) {
            for (const ComponentMeta* m : addable) drawItem(*m);
        } else {
            constexpr int kCatCount = (int)ecs::ComponentCategory::Count;
            for (int c = 0; c < kCatCount; ++c) {
                int n = 0;
                for (const ComponentMeta* m : addable) n += ((int)m->category == c);
                if (n == 0) continue;
                // 组头：TreeNode 整行可点且不关弹层（弹层内只有 MenuItem / Selectable
                // 点击会关）；SetNextItemOpen(Always) 以显式状态驱动，点击 / 键盘切换经
                // 返回值回写。### 后段固定 ID，不随语言变
                ImGui::SetNextItemOpen(addCompCatOpen[c], ImGuiCond_Always);
                const std::string label =
                    std::string(CategoryLabel((ecs::ComponentCategory)c)) + "###cat_" +
                    std::to_string(c);
                addCompCatOpen[c] =
                    ImGui::TreeNodeEx(label.c_str(), ImGuiTreeNodeFlags_SpanAvailWidth);
                {
                    // 右端可添加计数：13px kTextDim（drawlist 画，不参与行内布局）
                    const ImVec2 hmin = ImGui::GetItemRectMin(), hmax = ImGui::GetItemRectMax();
                    char nbuf[16];
                    std::snprintf(nbuf, sizeof(nbuf), "%d", n);
                    const float fs = theme::FontSecondaryPx();
                    const float tw =
                        ImGui::GetFont()->CalcTextSizeA(fs, FLT_MAX, 0.0f, nbuf).x;
                    ImGui::GetWindowDrawList()->AddText(
                        ImGui::GetFont(), fs,
                        ImVec2(hmax.x - tw - 8.0f, hmin.y + (hmax.y - hmin.y - fs) * 0.5f),
                        av::ColorOf(theme::kTextDim), nbuf);
                }
                if (addCompCatOpen[c]) {
                    for (const ComponentMeta* m : addable)
                        if ((int)m->category == c) drawItem(*m);
                    ImGui::TreePop();
                }
            }
        }
        ImGui::Separator();
        {
            // 脚注 13px kTextDim（弹层操作提示）
            av::SecondaryFontScope fs;
            ImGui::PushStyleColor(ImGuiCol_Text, theme::kTextDim);
            ImGui::TextUnformatted(tr("insp.add_component_hint"));
            ImGui::PopStyleColor();
        }
        ImGui::EndPopup();
    }
    EndPanelWindow();
}

// 新建脚本落盘（2026-10-14 A 件二轮）：模板 .cs 写入 locRel（项目根相对；脚本
// 工程内子目录按需创建，SDK 风格 csproj 递归 glob 免改工程）+ 命名空间随目录推导
//（根 = 全局，与既有 GameMain 约定一致）+ GameMain.Configure 追加 Register 行
//（全限定类型名）。追加点 = 最后一个 Behaviours.Register< 之后——typeId = 注册序
//（跨帧稳定契约），中插会平移既有 typeId。落盘后 scriptWatcher_ 热重载链自动
// 编译换域（约 2s），类型随后出现在「添加脚本」菜单。
bool InspectorPanel::CreateNewScript(EditorApp& app, const std::string& name,
                                     const std::string& locRel) {
    namespace fs = std::filesystem;
    std::string csproj, dll;
    if (!app.FindGameProject(csproj, dll)) {
        LEMON_WARN("新建脚本失败：项目无脚本工程（脚本宿主未装配）");
        return false;
    }
    const fs::path gameDir = fs::path(csproj).parent_path();
    const fs::path dir = fs::path(app.Ctx().Assets().ProjectRoot()) / locRel;
    if (!PathWithin(dir, gameDir)) { // 对话框已拦；此处纵深防御（含手输外逸）
        LEMON_WARN("新建脚本失败：存储位置 %s 不在脚本工程内", locRel.c_str());
        return false;
    }
    std::error_code ec;
    fs::create_directories(dir, ec); // 子目录按需建（UI/Role 等组织形式）
    if (ec) {
        LEMON_WARN("新建脚本失败：无法创建目录 %s（%s）", dir.string().c_str(),
                   ec.message().c_str());
        return false;
    }
    const std::string ns = FolderNamespaceOf(dir, gameDir);
    {
        std::ofstream f(dir / (name + ".cs"), std::ios::trunc);
        if (!f) {
            LEMON_WARN("新建脚本失败：无法写入 %s",
                       (dir / (name + ".cs")).string().c_str());
            return false;
        }
        const char* ind = ns.empty() ? "" : "    ";
        f << "// " << name << " — 编辑器「新建脚本」生成\n"
          << "using Lemon;\n";
        if (!ns.empty()) f << "\nnamespace " << ns << "\n{\n";
        f << ind << "public sealed class " << name << " : LemonBehaviour\n"
          << ind << "{\n"
          << ind << "    protected override void Update()\n"
          << ind << "    {\n"
          << ind << "    }\n"
          << ind << "}\n";
        if (!ns.empty()) f << "}\n";
        f.close();
        if (!f) { // review F29：模板写失败点名文件（否则伪装挂载超时）
            LEMON_ERROR("新建脚本失败：无法写入 %s",
                        (dir / (name + ".cs")).string().c_str());
            return false;
        }
    }
    // GameMain.cs 末尾追加注册（全限定名与向导生成一致，不假设 using）；找不到
    // Register 行 = 手写工程，提示手动注册（脚本文件已建不回滚）
    const fs::path gameMain = gameDir / "GameMain.cs";
    if (std::ifstream in(gameMain); in) {
        std::string src((std::istreambuf_iterator<char>(in)),
                        std::istreambuf_iterator<char>());
        const size_t last = src.rfind("Behaviours.Register<");
        if (last != std::string::npos) {
            const size_t lineStart = src.rfind('\n', last) + 1;
            const size_t lineEnd = src.find('\n', last);
            const size_t nb = src.find_first_not_of(" \t", lineStart);
            const std::string indent =
                nb == std::string::npos ? std::string(8, ' ')
                                        : src.substr(lineStart, nb - lineStart);
            const std::string full = ns.empty() ? name : ns + "." + name;
            const std::string line =
                indent + "Lemon.Behaviours.Register<" + full + ">();\n";
            if (lineEnd == std::string::npos) src += "\n" + line;
            else src.insert(lineEnd + 1, line);
            std::ofstream out(gameMain, std::ios::trunc);
            out << src;
            out.close();
            if (!out) { // review F29：写回失败点名 GameMain.cs（否则伪装挂载超时）
                LEMON_ERROR("GameMain.cs 写回失败——%s 注册行未落盘，请手动注册"
                            "（磁盘满/权限）",
                            name.c_str());
                return false;
            }
        } else {
            LEMON_WARN("GameMain.cs 无 Behaviours.Register 行——请在 Configure 内"
                       "手动注册 %s",
                       name.c_str());
        }
    } else {
        LEMON_WARN("GameMain.cs 不存在——请创建并在 Configure 内注册 %s", name.c_str());
    }
    LEMON_LOG("新建脚本 %s → %s/%s.cs（热重载编译后可在「添加脚本」挂载）",
              name.c_str(), locRel.c_str(), name.c_str());
    return true;
}

/// 批⑪ 七轮：AnimParams 参数黑板按所绑控制器词面具名化（原 param0..7 匿名槽
/// 直出——"作为开发者完全没法理解"实测反馈）。词面 = 同实体 AnimGraph.
/// controllerGuid → .controller 参数表（(guid,hash) 单槽缓存，Rescan 变更失效）；
/// 值面分态：编辑态只读显控制器默认（组件值 FIELD_RT 不落档，进 Play 播种）；
/// Play 态实时读写（v1.1"参数实时调"的最小落地——直写 Play World 组件，图评估
/// 下一 tick 消费；trigger = 激发按钮写 1，命中即清 = Anim.Trigger 同语义）。
/// 不进属性轨/Undo：RT 组件无落盘语义（Stop 即丢）。
void DrawAnimParamsBody(EditorApp& app, ecs::Entity e) {
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    EditorContext& ctx = app.Ctx();
    static assets::ControllerData s_cache;
    static uint64_t s_guid = 0, s_hash = 0;

    const ecs::AnimGraph* ag = ctx.ActiveScene().TryGet<ecs::AnimGraph>(e);
    const AssetEntry* entry =
        ag && ag->controllerGuid != 0 ? ctx.Assets().FindByGuid(ag->controllerGuid) : nullptr;
    if (!entry || entry->missing || entry->type != AssetType::Controller) {
        ImGui::TextDisabled("%s", tr("insp.animparams.noctrl"));
        return;
    }
    if (s_guid != entry->guid || s_hash != entry->hash) {
        std::ifstream f(ctx.Assets().AbsolutePath(*entry), std::ios::binary);
        if (!f) {
            ImGui::TextDisabled("%s", trFmt("insp.animparams.badctrl_fmt", {entry->relPath})
                                           .c_str());
            return;
        }
        std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        s_cache = assets::ParseControllerJson(text);
        s_guid = entry->guid;
        s_hash = entry->hash;
    }
    if (!s_cache.ok) {
        ImGui::TextDisabled("%s", trFmt("insp.animparams.badctrl_fmt", {entry->relPath}).c_str());
        return;
    }
    ecs::AnimParams* pm = ctx.ActiveScene().TryGet<ecs::AnimParams>(e);
    if (!pm) return;
    static const char* kKindNames[] = {"float", "bool", "trigger"};
    if (!ImGui::BeginTable("animparams", 2, ImGuiTableFlags_SizingStretchProp)) return;
    ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthFixed,
                            ImGui::CalcTextSize("sortingLayer").x + 20);
    ImGui::TableSetupColumn("value");
    for (size_t i = 0; i < s_cache.params.size() && i < 8; ++i) {
        const assets::ControllerParamEdit& p = s_cache.params[i];
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        {
            // M15 批⑨（D5）：参数名 + 类型 = 13px kTextDim（与字段标签同口径）
            av::SecondaryFontScope fs;
            ImGui::PushStyleColor(ImGuiCol_Text, theme::kTextDim);
            ImGui::TextUnformatted(p.name.c_str());
            ImGui::SameLine();
            ImGui::TextDisabled(" %s", kKindNames[p.kind <= 2 ? p.kind : 0]);
            ImGui::PopStyleColor();
        }
        ImGui::TableNextColumn();
        ImGui::PushID(p.name.c_str());
        ImGui::SetNextItemWidth(-1);
        if (ctx.Playing()) {
            float& v = pm->v[i];
            if (p.kind == 2) { // trigger：激发按钮（写 1 待发；图命中即清）
                char lbl[96];
                std::snprintf(lbl, sizeof(lbl), "%s%s###fire", v != 0.0f ? "[\xE2\x97\x8F] " : "",
                              tr("insp.animparams.fire"));
                if (ImGui::Button(lbl)) v = 1.0f;
            } else if (p.kind == 1) { // bool
                bool b = v != 0.0f;
                if (ImGui::Checkbox("##b", &b)) v = b ? 1.0f : 0.0f;
            } else {
                ImGui::DragFloat("##v", &v, 0.05f);
            }
        } else {
            ImGui::BeginDisabled(); // 编辑态：只读显默认（值不落档，进 Play 播种）
            float dv = p.def;
            if (p.kind == 1) {
                bool b = dv != 0.0f;
                ImGui::Checkbox("##b", &b);
            } else {
                ImGui::DragFloat("##v", &dv, 0.05f);
            }
            ImGui::EndDisabled();
        }
        ImGui::PopID();
    }
    ImGui::EndTable();
    if (!ctx.Playing())
        ImGui::TextDisabled("%s", tr("insp.animparams.edit_hint"));
}

void InspectorPanel::DrawComponent(EditorApp& app, const ComponentMeta& meta, ecs::Entity e) {
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    EditorContext& ctx = app.Ctx();
    void* comp = meta.getFn ? meta.getFn(ctx.ActiveScene(), e) : nullptr;
    if (!comp && meta.readFn) comp = const_cast<void*>(meta.readFn(ctx.ActiveScene(), e));
    if (!comp) return; // 空 tag 组件无数据体

    // 属性轨（§3.5）：空闲帧缓存组件字节快照；任一控件结束交互（拖拽天然合并）
    // → 提交 before/after。guid 定位 Undo 找回。
    bool anyActive = false, anyDeactivated = false;
    const uint64_t guid = [&] {
        const ecs::Meta* m = ctx.ActiveScene().TryGet<ecs::Meta>(e);
        return m ? m->guid : 0;
    }();

    bool open = true;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4, 2));
    // 组件级 ID 作用域：字段表/控件 ID = 窗口/组件/字段——跨组件同名字段不撞
    // （Inspector ID 唯一性的外层保证；内层 = DrawField 的 PushID(f.name)）
    ImGui::PushID(meta.name);
    // 组件头显示名本地化；### 后段（=注册名）保 header ID 不随语言变（展开态
    // 与 PushID 作用域均按原名 hash，行为与旧版逐位一致）
    const std::string header = std::string(DisplayName(meta.name)) + "###" + meta.name;
    // 默认折叠（2026-10-14 三件套）：仅 Transform2D 默认展开（高频首行），其余
    // 默认折叠省纵向空间；折叠态按组件类型由 ImGui storage 粘滞（DefaultOpen 仅
    // 在无存储态时生效——本会话内手动折/展过的类型跨实体选择保持）
    const ImGuiTreeNodeFlags headerFlags =
        std::strcmp(meta.name, "Transform2D") == 0 ? ImGuiTreeNodeFlags_DefaultOpen : 0;
    // 全折展请求 / 新增组件自动展开：直写 header 存储（压过既有折叠记忆）
    if (setAllOpen_ >= 0)
        ImGui::GetStateStorage()->SetInt(ImGui::GetID(header.c_str()), setAllOpen_);
    if ((int)meta.id == autoExpandCompId_) {
        ImGui::GetStateStorage()->SetInt(ImGui::GetID(header.c_str()), 1);
        autoExpandCompId_ = -1; // 一次性
    }
    // M15 批⑨（D5）：组件头 28 高（原型 compHeader hh=28）；只在此调用前后
    // 临时改 FramePadding，字段表控件仍按外层 (4,2) 画
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4, 3));
    // 头底走本批条带 token（覆盖 ImGui 自带 Header 蓝调；× 按钮区随同一底色）；
    // 边框转透明（原型 compHeader 无框线，只剩悬停 kTableHead 底）
    ImGui::PushStyleColor(ImGuiCol_Header, theme::kBgDeep);
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, theme::kTableHead);
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, theme::kTableHead);
    ImGui::PushStyleColor(ImGuiCol_Border, theme::kTransparent);
    const bool expanded = ImGui::CollapsingHeader(header.c_str(), &open, headerFlags);
    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar();
    // M15 批⑨（D5）：组件头自绘——CollapsingHeader 仍管开合 / 命中 / 关闭 ×；
    // 画完覆盖 ImGui 的三角与标题，重画 chevron + 类型图标 + 名称（右端留 28px 给 ×）
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 p0 = ImGui::GetItemRectMin(), p1 = ImGui::GetItemRectMax();
        const bool hov = ImGui::IsItemHovered();
        const float right = p1.x - 28.0f;
        dl->AddRectFilled(p0, ImVec2(right, p0.y + 28.0f),
                          av::ColorOf(hov ? theme::kTableHead : theme::kBgDeep), 3.0f);
        ui::DrawIconAt(app, expanded ? IconKind::ChevronDown : IconKind::ChevronRight,
                       ImVec2(p0.x + 8.0f, p0.y + 14.0f), 16.0f,
                       av::ColorOf(theme::kTextDim));
        ui::DrawIconAt(app, CompTypeIcon(meta.name), ImVec2(p0.x + 28.0f, p0.y + 14.0f),
                       16.0f, av::ColorOf(theme::kTextDim));
        av::DrawTextEllipsified(dl, p0.x + 46.0f, p0.y + 3.0f, DisplayName(meta.name),
                                right - p0.x - 52.0f,
                                av::ColorOf(expanded ? theme::kTextBright : theme::kText));
    }
    // M4.8-a 组件级重置：右键组件头 → removeFn+emplaceFn 恢复默认值（Unity
    // Reset Component 同语义）。Meta 除外（guid = 身份，重置会断场景引用）；
    // Transform2D 可重置 = 归零（Unity 同）。弹窗 ID 在 PushID(meta.name)
    // 作用域内 = 每组件唯一（node_ctx 共享 ID 教训）。
    // 2026-10-14：菜单改绑在 if(expanded) 之外——折叠态头也需要重置/全折展入口
    // （原实现菜单在展开体内 = 折叠头右键无菜单的潜伏不可达，默认折叠后成主路径）
    if (ImGui::BeginPopupContextItem("comp_reset_ctx")) {
        const bool canReset = std::strcmp(meta.name, "Meta") != 0 &&
                              meta.removeFn && meta.emplaceFn && !ctx.Playing();
        if (ImGui::MenuItem(tr("insp.reset_component"), nullptr, false, canReset)) {
            const std::vector<uint8_t> before = ctx.SnapshotComponent(e, meta.id);
            meta.removeFn(ctx.ActiveScene(), e);
            meta.emplaceFn(ctx.ActiveScene(), e);
            ctx.MarkSceneDirty();
            if (guid && meta.sizeOf > 0)
                ctx.PushPropertyUndo("重置组件", guid, meta.id, before,
                                     ctx.SnapshotComponent(e, meta.id));
            idleSnaps_.erase(guid ^ ((uint64_t)meta.id << 48)); // 空闲快照失效
            LEMON_LOG("重置组件 %s（实体 %llu）", meta.name,
                      (unsigned long long)e.id);
        }
        ImGui::Separator();
        if (ImGui::MenuItem(tr("insp.collapse_all"))) setAllOpen_ = 0;
        if (ImGui::MenuItem(tr("insp.expand_all"))) setAllOpen_ = 1;
        ImGui::EndPopup();
        ImGui::PopStyleVar();
        ImGui::PopID();
        return; // 池可能重排：comp 指针已失效，本帧不画字段表（下帧重取）
    }
    if (expanded) {
        if (std::strcmp(meta.name, "AnimParams") == 0) {
            // 批⑪ 七轮：参数黑板按控制器词面具名化（替换 param0..7 匿名槽直出）
            DrawAnimParamsBody(app, e);
        } else if (meta.fieldCount > 0 && ImGui::BeginTable("fields", 2, ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthFixed,
                                    ImGui::CalcTextSize("sortingLayer").x + 20);
            ImGui::TableSetupColumn("value");
            // M12 批②（ADR-026 D3）：精灵渲染器的「按 Y 排序」行（非反射字段）紧跟
            // 「排序图层」之后；勾选后手填 order 不再生效 → 「图层顺序」行灰显
            auto* sprite = std::strcmp(meta.name, "SpriteRenderer") == 0
                               ? static_cast<ecs::SpriteRenderer*>(comp)
                               : nullptr;
            for (uint16_t i = 0; i < meta.fieldCount; ++i) {
                const FieldMeta& f = meta.fields[i];
                const FieldEditorMeta& ed = EdOf(meta, i);
                // M15 批⑨（K6）：flags 裸位域行退役——具名复选框行在「按 Y 排序」
                // 之后绘制（sortingLayer 分支），位语义与写回见 DrawSpriteFlagsRow
                if (sprite && std::strcmp(f.name, "flags") == 0) continue;
                const bool ySortGray =
                    sprite && std::strcmp(f.name, "sortOrder") == 0 &&
                    (sprite->flags & ecs::kSrYSort) != 0;
                if (f.flags & ecs::kFieldRuntime) { // 运行时字段：只读灰显
                    ImGui::BeginDisabled();
                    DrawField(app, meta, e, guid, f, ed, comp); // 禁用态控件 changed 恒 false，不会置 dirty
                    ImGui::EndDisabled();
                } else if (ySortGray) {
                    ImGui::BeginDisabled(); // 按 Y 排序生效中：手填 order 无意义
                    DrawField(app, meta, e, guid, f, ed, comp);
                    ImGui::EndDisabled();
                    // --smoke-ysort：该行本帧走了灰显路径（键在 = 灰显）
                    testhooks::Stash("SpriteRenderer.sortOrder.gray", ImGui::GetItemRectMin(),
                                     ImGui::GetItemRectMax());
                } else if (DrawField(app, meta, e, guid, f, ed, comp) ==
                           FieldResult::ResetToDefault) {
                    // 重置已直推属性轨；失效空闲快照防按钮 Deactivated 双入栈
                    idleSnaps_.erase(guid ^ ((uint64_t)meta.id << 48));
                }
                anyActive |= ImGui::IsItemActive();
                anyDeactivated |= ImGui::IsItemDeactivated();
                if (sprite && std::strcmp(f.name, "sortingLayer") == 0) {
                    DrawYSortRow(app, meta, sprite, anyActive, anyDeactivated);
                    DrawSpriteFlagsRow(app, meta, sprite, anyActive, anyDeactivated); // K6 具名位
                }
            }
            // label-scrub 汇入属性轨（M4.7d）：进行中 = active（冻结空闲快照刷新），
            // 结束帧 = deactivated（提交 before/after，与控件拖拽同合并语义）。
            // 读毕即清——拖拽中字段所在组件本帧消化，不泄漏到后续组件。
            anyActive |= g_scrubActive;
            anyDeactivated |= g_scrubEnded;
            g_scrubActive = g_scrubEnded = false;
            ImGui::EndTable();
            // 勾选态说明（设计稿总览 §4：表下一行灰字）；未勾不画——存量场景的
            // 检查器与改前逐像素同
            if (sprite && (sprite->flags & ecs::kSrYSort)) {
                ImGui::PushTextWrapPos(0.0f);
                ImGui::TextDisabled("%s", tr("insp.ysort_tip"));
                ImGui::PopTextWrapPos();
            }
        }
        DrawArraySeg(app, meta, comp, anyActive, anyDeactivated);
        // M8.5 批④：Spawner.prefabId / Shooter.projectileId 已由 FieldHint::PrefabRef
        // 槽控件（DrawPrefabSlot：下拉/拖入/清空 + relPath 反查 + hex tooltip）接管，
        // 原"只读反查"文本块退役——作者面不再需要手填 GUID 低 32 位。
        // 属性轨提交：交互结束帧 = before(空闲缓存) vs after(现状)；空闲帧刷新缓存。
        // 顺序纪律：提交判定必须在前——ImGui 释放帧 IsItemActive 已翻 false 而
        // IsItemDeactivated 为 true，若先判 !anyActive 会把空闲缓存刷成改后值，
        // 提交分支永远走不到（M4.2 潜伏：Inspector 控件编辑从不进 Undo，仅
        // Gizmo 直推路径可用；M4.7d 修）。
        if (!ctx.Playing() && guid && meta.sizeOf > 0) {
            const uint64_t key = guid ^ ((uint64_t)meta.id << 48);
            if (anyDeactivated) {
                auto it = idleSnaps_.find(key);
                if (it != idleSnaps_.end()) {
                    const std::vector<uint8_t> after = ctx.SnapshotComponent(e, meta.id);
                    if (after != it->second) // 空交互（点了没改值）不入栈
                        ctx.PushPropertyUndo(meta.name, guid, meta.id, it->second, after);
                    idleSnaps_.erase(it);
                }
            } else if (!anyActive) {
                // 批⑫ #28：错过 deactivated 的护栏（脚本字段轨同款）——上一帧仍在
                // 交互、本帧既无 active 也无 deactivated = 结束沿被吞（交互尾帧该
                // 组件段被折叠/滚出裁剪）。此帧不得把空闲快照刷成改后值（否则该次
                // 编辑永不出现在 Undo）；快照保持改前值，与后续编辑合并为一条
                if (ImGui::GetFrameCount() - lastFieldActiveFrame_ > 1) {
                    if (idleSnaps_.size() > 64) idleSnaps_.clear(); // 换实体/长会话护栏
                    idleSnaps_[key] = ctx.SnapshotComponent(e, meta.id);
                }
            }
            if (anyActive) lastFieldActiveFrame_ = ImGui::GetFrameCount();
        }
    }
    ImGui::PopStyleVar();
    ImGui::PopID();
    if (!open && !ProtectedComponent(meta.name) && meta.removeFn) {
        const std::string before = ctx.SnapshotSceneJson();
        meta.removeFn(ctx.ActiveScene(), e);
        ctx.MarkSceneDirty();
        LEMON_LOG("移除组件 %s（实体 %llu）", meta.name, (unsigned long long)e.id);
        if (!ctx.Playing() && guid) ctx.PushStructuralUndo("移除组件", before);
    }
}

// M5 批②：可编辑数组段（WaveDirector 波次表的作者路径；StatusEffects/Inventory
// 调试编辑同受益）。元素级无 FieldEditorMeta（ArraySegMeta 不带编辑器元数据）——
// 控件按 FieldType 裸派发，Range/Enum/prefab 反查等精细化归 M6 波次表编辑器。
// 控件 active/deactivated 汇入 DrawComponent 属性轨（M4.7d 顺序纪律：调用方提交
// 判定在本调用之后，Undo 快照为组件级字节——seg 字节天然覆盖）。定长标量数组
// （Equipment.relicIds，elemFields=nullptr）维持只读。
void InspectorPanel::DrawArraySeg(EditorApp& app, const ComponentMeta& meta, void* comp,
                                  bool& anyActive, bool& anyDeactivated) {
    if (!meta.arraySeg) return;
    EditorContext& ctx = app.Ctx();
    const ecs::ArraySegMeta& seg = *meta.arraySeg;
    uint8_t count = seg.countOffset == 0xFFFF
                        ? (uint8_t)seg.maxCount
                        : *(const uint8_t*)((const uint8_t*)comp + seg.countOffset);
    ImGui::TextDisabled("%s[%u]", DisplayName(seg.comp, seg.field), count);
    if (!ImGui::BeginTable(seg.field, seg.elemFieldCount ? seg.elemFieldCount : 1,
                           ImGuiTableFlags_SizingStretchProp))
        return;
    for (uint8_t i = 0; i < count && i < seg.maxCount; ++i) {
        ImGui::TableNextRow();
        ImGui::PushID(i);
        uint8_t* elem = (uint8_t*)comp + seg.offset + (size_t)i * seg.elemSize;
        if (seg.elemFields) {
            for (uint16_t f = 0; f < seg.elemFieldCount; ++f) {
                ImGui::TableNextColumn();
                const FieldMeta& ef = seg.elemFields[f];
                ImGui::PushID(ef.name);
                uint8_t* p = elem + ef.offset;
                bool changed = false;
                switch (ef.type) {
                    case FieldType::Float:
                        changed = ImGui::DragFloat("##v", (float*)p, 0.05f, 0.0f, 0.0f,
                                                   "%.3f"); // Ctrl+点击可键入（ImGui 惯例）
                        break;
                    case FieldType::Int32:
                        changed = ImGui::InputScalar("##v", ImGuiDataType_S32, p);
                        break;
                    case FieldType::UInt32:
                        changed = ImGui::InputScalar("##v", ImGuiDataType_U32, p);
                        break;
                    case FieldType::UInt16:
                        changed = ImGui::InputScalar("##v", ImGuiDataType_U16, p);
                        break;
                    case FieldType::UInt8:
                        changed = ImGui::InputScalar("##v", ImGuiDataType_U8, p);
                        break;
                    case FieldType::Bool:
                        changed = ImGui::Checkbox("##v", (bool*)p);
                        break;
                    default:
                        ImGui::TextUnformatted("?"); // Vec2/Double 等暂只读（现无 seg 用到）
                        break;
                }
                if (changed) ctx.MarkSceneDirty();
                anyActive |= ImGui::IsItemActive();
                anyDeactivated |= ImGui::IsItemDeactivated();
                ImGui::PopID();
            }
        } else {
            ImGui::TableNextColumn();
            ImGui::Text("%u", *(const uint32_t*)elem); // 定长标量数组：只读
        }
        ImGui::PopID();
    }
    ImGui::EndTable();
}

// ------------------------------------------------------------ 图层页（批⑤b）----
void InspectorPanel::DrawLayerPage(EditorApp& app) {
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    EditorContext& ctx = app.Ctx();
    ecs::TilemapData* tm = ctx.ActiveScene().Tilemap();
    const uint32_t id = ctx.SelectedLayerId();
    ecs::TilemapLayer* layer = tm ? tm->LayerById(id) : nullptr;
    if (!layer) {
        ImGui::TextDisabled("%s", tr("insp.no_selection"));
        return;
    }
    const bool playing = ctx.Playing();
    const size_t idx = layers::IndexOf(*tm, id);
    const size_t count = tm->LayerCount();
    const bool above = layers::IsAbove(*layer);
    const uint32_t painted = layers::CountPainted(*layer);
    const uint32_t total = tm->w * tm->h;
    const int pct = total ? (int)((uint64_t)painted * 100u / total) : 0;

    // 名称（与层级行同一数据源；提交时才落盘 + 结构轨）
    if (layerNameId_ != id) {
        layerNameId_ = id;
        layerNameBuf_ = layer->name;
    } else if (!ImGui::IsAnyItemActive() && layerNameBuf_ != layer->name) {
        layerNameBuf_ = layer->name; // 层级改名/Undo 等外部改动同步（输入中不覆盖）
    }
    ImGui::BeginDisabled(playing);
    ImGui::SetNextItemWidth(-1.0f);
    const bool nameCommitted = ImGui::InputText(
        "##layer_name", &layerNameBuf_,
        ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
    if (!playing && (nameCommitted || ImGui::IsItemDeactivatedAfterEdit()) &&
        layerNameBuf_ != layer->name) {
        if (!ctx.RenameTilemapLayer(id, layerNameBuf_)) {
            LEMON_WARN("图层重命名失败：名字为空/重复/超长（%s）", layerNameBuf_.c_str());
            layerNameBuf_ = layer->name;
        }
    }
    ImGui::EndDisabled();
    ImGui::PushStyleColor(ImGuiCol_Text, theme::kTextDim);
    ImGui::TextWrapped(
        "%s", trFmt("insp.layer_info_fmt",
                    {std::to_string((unsigned long)idx + 1), std::to_string(count),
                     std::to_string((unsigned long)idx + 1), std::to_string((int)layer->order),
                     tr(above ? "insp.layer_side_above" : "insp.layer_side_below")})
                  .c_str());
    // 设计稿 3.3（M12 批⑥）：场景有按 Y 排序的精灵时补一行口径说明；0 不画——
    // 无按 Y 排序精灵的场景检查器逐像素同
    if (const uint32_t ysorted = layers::CountYSorted(ctx.ActiveScene()); ysorted > 0)
        ImGui::TextWrapped("%s",
                           trFmt("insp.layer_ysort_fmt", {std::to_string(ysorted)}).c_str());
    ImGui::PopStyleColor();
    if (!layer->resolved)
        ImGui::TextColored(theme::kTextError, "%s",
                           trFmt("tilemap.layer_unresolved_fmt", {layer->name}).c_str());

    ImGui::Separator();
    if (ImGui::CollapsingHeader(tr("insp.layer_section"),
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        const auto fieldLabel = [](const char* text) {
            ImGui::TextUnformatted(text);
            ImGui::SameLine(128.0f);
        };

        // 位置：实体之上 / 之下（贴实体端）
        fieldLabel(tr("insp.layer_position"));
        ImGui::BeginDisabled(playing);
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::BeginCombo("##layer_side",
                              tr(above ? "insp.layer_side_above" : "insp.layer_side_below"))) {
            if (ImGui::Selectable(tr("insp.layer_side_above"), above))
                ctx.MoveTilemapLayerToSide(id, true);
            if (ImGui::Selectable(tr("insp.layer_side_below"), !above))
                ctx.MoveTilemapLayerToSide(id, false);
            ImGui::EndCombo();
        }
        ImGui::EndDisabled();

        // 顺序：段内上移 / 下移
        const size_t sep = layers::AboveCount(*tm);
        const bool canUp = above ? idx > 0 : idx > sep;
        const bool canDown = above ? idx + 1 < sep : idx + 1 < tm->layers.size();
        fieldLabel(tr("insp.layer_order"));
        ImGui::BeginDisabled(playing || !canUp);
        if (ImGui::Button(tr("insp.layer_move_up"))) ctx.MoveTilemapLayerWithin(id, -1);
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(playing || !canDown);
        if (ImGui::Button(tr("insp.layer_move_down"))) ctx.MoveTilemapLayerWithin(id, 1);
        ImGui::EndDisabled();

        // tileset：换 tileset 越界格回落未画并报数（R5）
        fieldLabel(tr("tilemap.tileset"));
        const AssetDatabase& db = ctx.Assets();
        const AssetEntry* cur = db.FindByGuid(layer->tilesetGuid);
        const std::string preview =
            cur ? cur->FileName()
                : (layer->tilesetGuid ? AssetDatabase::GuidToHex(layer->tilesetGuid)
                                      : tr("tilemap.no_tileset"));
        const auto applyTileset = [&](uint64_t guid) {
            if (guid == 0 || guid == layer->tilesetGuid) return;
            size_t tileCount = 0;
            if (const AssetEntry* te = db.FindByGuid(guid); te && !te->missing) {
                std::ifstream f(db.AbsolutePath(*te), std::ios::binary);
                if (f) {
                    const std::string text((std::istreambuf_iterator<char>(f)),
                                           std::istreambuf_iterator<char>());
                    const assets::TilesetData d = assets::ParseTilesetJson(text);
                    if (d.ok) tileCount = d.tiles.size();
                }
            }
            ctx.SetTilemapLayerTileset(id, guid, tileCount);
        };
        uint64_t picked = 0;
        ImGui::BeginDisabled(playing);
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::BeginCombo("##layer_tileset", preview.c_str())) {
            for (const AssetEntry& en : db.Entries()) {
                if (en.type != AssetType::Tileset || en.missing) continue;
                if (ImGui::Selectable(en.relPath.c_str(), en.guid == layer->tilesetGuid))
                    picked = en.guid;
            }
            ImGui::EndCombo();
        }
        if (ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload* pay = ImGui::AcceptDragDropPayload("LemonAsset")) {
                AssetDragPayload d{};
                std::memcpy(&d, pay->Data, sizeof(d));
                if (d.kind == 3) // generic：再核类型（瓦片集拖入）
                    if (const AssetEntry* te = db.FindByGuid(d.guid);
                        te && te->type == AssetType::Tileset && !te->missing)
                        picked = te->guid;
            }
            ImGui::EndDragDropTarget();
        }
        ImGui::EndDisabled();
        if (picked != 0) applyTileset(picked);

        // 参与碰撞 / 启用 / 锁定
        bool collision = layer->collision;
        fieldLabel(tr("insp.layer_collision"));
        ImGui::BeginDisabled(playing);
        if (ImGui::Checkbox("##layer_collision", &collision))
            ctx.SetTilemapLayerCollision(id, collision);
        ImGui::EndDisabled();
        bool enabled = layer->enabled;
        fieldLabel(tr("insp.layer_enabled"));
        if (ImGui::Checkbox("##layer_enabled", &enabled))
            ctx.SetTilemapLayerEnabled(id, enabled);
        bool locked = ctx.LayerLocked(id);
        fieldLabel(tr("insp.layer_locked"));
        if (ImGui::Checkbox("##layer_locked", &locked)) ctx.SetLayerLocked(id, locked);
        ImGui::TextDisabled("%s", tr("insp.layer_locked_note"));

        // 统计 + 清空 / 删除
        ImGui::Separator();
        ImGui::TextDisabled("%s", trFmt("insp.layer_stats_fmt",
                                        {std::to_string(painted), std::to_string(total),
                                         std::to_string(pct)})
                                     .c_str());
        ImGui::BeginDisabled(playing || painted == 0);
        if (ImGui::Button(tr("insp.layer_clear"))) {
            layerActionPending_ = id;
            layerActionClear_ = true;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(playing);
        ImGui::PushStyleColor(ImGuiCol_Button, theme::kTextError);
        if (ImGui::Button(tr("insp.layer_delete"))) {
            if (painted == 0) {
                ctx.DeleteTilemapLayer(id);
            } else {
                layerActionPending_ = id;
                layerActionClear_ = false;
            }
        }
        ImGui::PopStyleColor();
        ImGui::EndDisabled();
    }
}

void InspectorPanel::DrawLayerDialogs(EditorApp& app) {
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    EditorContext& ctx = app.Ctx();
    ecs::TilemapData* tm = ctx.ActiveScene().Tilemap();
    const char* clearId = tr("insp.layer_clear_title");
    const char* delId = tr("hier.layer_delete_title");
    if (layerActionPending_ != 0 && layerDialogTarget_ != layerActionPending_ &&
        tm && tm->LayerById(layerActionPending_)) {
        layerDialogTarget_ = layerActionPending_;
        ImGui::OpenPopup(layerActionClear_ ? clearId : delId);
    }
    if (layerDialogTarget_ != 0 && (!tm || !tm->LayerById(layerDialogTarget_))) {
        layerDialogTarget_ = 0;
        layerActionPending_ = 0;
    }
    if (ImGui::BeginPopupModal(clearId, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ecs::TilemapLayer* l = tm ? tm->LayerById(layerDialogTarget_) : nullptr;
        if (!l) {
            layerDialogTarget_ = 0;
            layerActionPending_ = 0;
            ImGui::CloseCurrentPopup();
        } else {
            const uint32_t painted = layers::CountPainted(*l);
            ImGui::TextUnformatted(
                trFmt("insp.layer_clear_body", {l->name, std::to_string(painted)}).c_str());
            ImGui::PushStyleColor(ImGuiCol_Button, theme::kTextError);
            if (ImGui::Button(tr("insp.layer_clear_btn"))) {
                ctx.ClearTilemapLayer(layerDialogTarget_);
                layerDialogTarget_ = 0;
                layerActionPending_ = 0;
                ImGui::CloseCurrentPopup();
            }
            ImGui::PopStyleColor();
            ImGui::SameLine();
            if (ImGui::Button(tr("common.cancel"))) {
                layerDialogTarget_ = 0;
                layerActionPending_ = 0;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopupModal(delId, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ecs::TilemapLayer* l = tm ? tm->LayerById(layerDialogTarget_) : nullptr;
        if (!l) {
            layerDialogTarget_ = 0;
            layerActionPending_ = 0;
            ImGui::CloseCurrentPopup();
        } else {
            const uint32_t painted = layers::CountPainted(*l);
            ImGui::TextUnformatted(
                trFmt("hier.layer_delete_body", {l->name, std::to_string(painted)}).c_str());
            ImGui::PushStyleColor(ImGuiCol_Button, theme::kTextError);
            if (ImGui::Button(tr("hier.layer_delete_btn"))) {
                ctx.DeleteTilemapLayer(layerDialogTarget_);
                layerDialogTarget_ = 0;
                layerActionPending_ = 0;
                ImGui::CloseCurrentPopup();
            }
            ImGui::PopStyleColor();
            ImGui::SameLine();
            if (ImGui::Button(tr("common.cancel"))) {
                layerDialogTarget_ = 0;
                layerActionPending_ = 0;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
    }
}

} // namespace lemon::editor
