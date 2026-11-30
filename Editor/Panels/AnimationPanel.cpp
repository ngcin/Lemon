// Lemon 编辑器 — Animation 面板（M6a 批② T3/T3b/T3c + 工作台 v3 交互重设计；
// 05 §7 内容编辑器三件套之一）
// v3（用户三轮实测反馈收敛，Godot SpriteFrames 参照——截图 docs/animation/）：
//   主从布局——左列段清单（集名 + [新动作/改名/复制/移除] 工具条 + 搜索 +
//   inline 新建输入：**建段只输入名字**（如 idle），选帧回右区做——旧版大表单
//   把选图塞在下方、与段编辑割离，是主痛点）+ 右区（帧操作/播放工具条 ·
//   大预览 fit≤512 · 胶片带——底部属性行 T3-UX8 退役）。
//   帧操作键盘化：←/→ 移选 · Ctrl+←/→ 换序 · Del 删 · Ctrl+D 复制 · Space 播放
//   （窗口持焦点经 CapturesGlobalKeys 仲裁，EditorApp 跳过实体级同名键——防
//   "删帧顺手删实体"双触发）。拖 Assets 精灵：入胶片带格 = 换图 / 入带尾或
//   预览 = 加帧 / 入 sheet 槽 = 换 sheet。从精灵表对话框 v2 = 全选/清空 +
//   框选(行优先)/点选(按点击序 = Godot As Selected) + Ctrl+滚轮缩放 + 动态
//   按钮文案；v2.1（三图优化点③）右栏「选择」区带已选计数——选择操作处
//   即时反馈；sheet combo 项带缩略图（纯路径列表翻找是旧痛点）。
// .clip 三条生产通道（T3b：文件夹多单图/网格切片/框选建帧）+ 集容器（T3c：
// .ani = 动画集容器，段身份 = 文件 GUID，集=显式成员关系）数据模型
// 不变。LoopMode 三模式（Once/Loop/PingPong）。播放预览 = 编辑器时钟推进（非
// 确定无妨，不进模拟）；暂停态预览跟随选中帧。EnterPlay 快照语义 = 保存后
// 下次 Enter Play 生效；Play 中只读（X 关面板同步 PanelRegistry——Window 菜单
// 可重开）。帧可解析判据与运行时 BuildPlayClipCache 同源。
#define IMGUI_DEFINE_MATH_OPERATORS // ImVec2 ± 运算（须先于一切 imgui.h 包含点）
#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath> // std::pow（Ctrl+滚轮整格乘性缩放）
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <unordered_set>

#include <SDL3/SDL.h> // SDL_GetTicks（滚轮缩放步进节流时钟）

#include "App/EditorApp.h"
#include "App/ImGuiBackend.h" // WheelTicks（滚轮缩放步进节流输入）
#include "Assets/AssetDatabase.h"
#include "Assets/AnimEventRegistry.h" // M8 批⑬：帧事件注册表（下拉/显名/新建）
#include "Assets/TableAsset.h"        // ParseTableJson/TableToJson（注册表建行写表）
#include "Core/Log.h"
#include "Core/FileOps.h" // WriteFileAtomic（注册表建行）
#include "EditorContext.h"
#include "Localization/Localization.h"
#include "Panels/BuiltInPanels.h"
#include "Tooling/AssetView.h" // M15 批⑩：工具条行 / 13px 字号 / 空态（AV 共用件）
#include "Tooling/Icons.h"
#include "Tooling/TestHooks.h"
#include "Tooling/Theme.h"
#include "imgui.h"
#include "misc/cpp/imgui_stdlib.h"

namespace lemon::editor {
namespace {
constexpr float kStripEdgeMin = 40.0f, kStripEdgeMax = 128.0f; // 胶片带缩放域
constexpr float kSegListWidth = 230.0f;   // 左列宽（v3：容纳搜索框）

// M8 批⑬：打点显示字面（注册表面）。已注册 id 显名字；未注册 = 红 badge
//「#N（未命名）」（旧档裸 id 不迁移不重写，显示层兜住 = 渐进采用）。
/// tooltip/副位字面：已注册 = 名字·#id（数字副位）；未注册 = #N（未命名）
std::string AnimEventTipLabel(uint32_t id) {
    using loc::trFmt;
    if (const char* n = assets::AnimEventNameById(id))
        return trFmt("anim.event.tip_item_fmt", {n, std::to_string(id)});
    return trFmt("anim.event.unreg_fmt", {std::to_string(id)});
}

/// 帧引用可解析？（判据与 BuildPlayClipCache 同源——面板拦在保存前）
bool FrameResolvable(const AssetDatabase& db, const assets::ClipFrame& f, const AssetEntry*& out) {
    out = db.FindByGuid(f.sheetGuid);
    if (!out || out->missing || out->type != AssetType::Sprite) return false;
    if (out->Sliced()) return f.cell < out->sliceCount;
    return f.cell == 0 && out->spriteId != 0; // T3b-1：整图引用（一帧一图）
}

// LoopMode 名表（Animator2D.loop 同值域；与 ComponentCatalog kLoopModeNames 对应）
// i18n 批3a：静态 kLoopNames 退役——用点改 tr("anim.loop.once"/"anim.loop"/"anim.loop.pingpong")
// 每帧取名（值域 0..2 不变，Inspector 侧 ComponentCatalog 由各批自迁）。

ImU32 WithAlpha(const ImVec4& c, float a) {
    const ImU32 u = ImGui::GetColorU32(c);
    return (u & 0x00FFFFFFu) | (ImU32)((int)(a * 255.0f) << 24);
}

/// 集内动画文件的落位目录（v3.3 设计修复，用户实测驱动）：集所在目录下的
/// <集文件名去后缀>/ 子文件夹——跨集同名动画（每个角色都有 run/idle 是常态）
/// 不再共用一个文件。旧设计（裸名落集目录）下两个集的 run 撞同一个
/// Assets/run.clip：后保存的覆盖先保存的；删除过的还会经同名复活把两个集
/// 接到同一 guid——"编辑条目丢失（重扫无效）"悬空的来源。集成员关系语义
/// 仍 = .ani 显式引用（T3c 否决"目录=作用域"的决策不变——文件夹只是存放位）。
std::string SetClipDir(const AssetEntry& setEntry) {
    std::string d = setEntry.Dir();
    if (d.empty()) d = "Assets";
    const std::string stem = std::filesystem::path(setEntry.relPath).stem().string();
    return d + "/" + stem;
}
} // namespace

// ---------------------------------------------------------------- 装载 ----

void AnimationPanel::LoadFrom(const AssetDatabase& db, const AssetEntry& e) {
    loadedGuid_ = e.guid;
    loadedHash_ = e.hash;
    previewing_ = false;
    previewFrame_ = 0;
    selFrame_ = -1;
    selSet_.clear();
    dirty_ = false;
    std::ifstream f(db.AbsolutePath(e), std::ios::binary);
    if (f) {
        std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        edit_ = assets::ParseClipJson(text);
    } else {
        edit_ = assets::ClipData{};
        using lemon::editor::loc::trFmt;
        edit_.error = trFmt("anim.err.load_failed_fmt", {e.relPath});
    }
    if (edit_.name.empty()) edit_.name = std::filesystem::path(e.relPath).stem().string();
    fpsI_ = edit_.ok ? std::clamp((int)edit_.fps, 1, 60) : 8;
}

// ---------------------------------------------------------------- 预览 ----

// 切片号/整图 → 页缩略图采样参数（DrawCellImage 与左列行小图共用）。成功时
// tex 非空 + uv 区间 + aspect = 单元高宽比（ch/cw）；失败返回 false（画占位）。
bool CellImageParams(EditorApp& app, const AssetEntry* sheet, uint32_t cell,
                     void*& tex, ImVec2& uv0, ImVec2& uv1, float& aspect) {
    // 切片号 → 页缩略图 UV（行优先换算）；未切片 = 全幅（T3b-1 整图引用）
    const bool sliced = sheet && sheet->Sliced();
    const bool valid = sheet && !sheet->missing && sheet->type == AssetType::Sprite &&
                       (sliced ? cell < sheet->sliceCount : cell == 0);
    tex = valid ? app.AssetGpu().Thumbnail(sheet->guid) : nullptr;
    uint32_t w = 0, h = 0;
    if (!tex || !valid || !app.AssetGpu().PageInfo(sheet->guid, w, h) || !w || !h)
        return false;
    uint32_t cw = w, ch = h;
    if (sliced) {
        const uint32_t cols = sheet->gridCols ? sheet->gridCols : 1;
        const uint32_t rows = sheet->gridRows ? sheet->gridRows : 1;
        cw = sheet->cellW ? sheet->cellW : w / cols;
        ch = sheet->cellH ? sheet->cellH : h / rows;
        const uint32_t cx = cell % cols, cy = cell / cols;
        uv0 = ImVec2((float)(cx * cw) / (float)w, (float)(cy * ch) / (float)h);
        uv1 = ImVec2((float)((cx + 1) * cw) / (float)w, (float)((cy + 1) * ch) / (float)h);
    } else {
        uv0 = ImVec2(0.0f, 0.0f);
        uv1 = ImVec2(1.0f, 1.0f);
    }
    aspect = (float)ch / (float)cw;
    return true;
}

void AnimationPanel::DrawCellImage(EditorApp& app, const AssetEntry* sheet, uint32_t cell,
                                   float edge, const char* idStr) {
    void* tex = nullptr;
    ImVec2 uv0, uv1;
    float aspect = 1.0f;
    const bool ok = CellImageParams(app, sheet, cell, tex, uv0, uv1, aspect);
    if (idStr) {
        // T3-UX9b 交互帧格：InvisibleButton + drawlist 直贴。裸 ImGui::Image 无
        // ID——拖源（重排）永假（无 ID 项需 SourceAllowNullID）、拖靶/右键只认
        // 图矩形（胶片带拖拽三通道自出生即死的根因，用户实测报告）。
        ImGui::InvisibleButton(idStr, ImVec2(edge, edge * aspect));
        const ImVec2 rmin = ImGui::GetItemRectMin(), rmax = ImGui::GetItemRectMax();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        if (ok) {
            dl->AddImage(tex, rmin, rmax, uv0, uv1);
            return;
        }
        const bool valid = sheet && !sheet->missing && sheet->type == AssetType::Sprite &&
                           (sheet->Sliced() ? cell < sheet->sliceCount : cell == 0);
        dl->AddRectFilled(rmin, rmax, ImGui::GetColorU32(theme::kBgMid));
        dl->AddRect(rmin, rmax, ImGui::GetColorU32(theme::kTextDim));
        const char* glyph = valid ? "?" : "×";
        const ImVec2 ts = ImGui::CalcTextSize(glyph);
        dl->AddText(ImVec2((rmin.x + rmax.x - ts.x) * 0.5f, (rmin.y + rmax.y - ts.y) * 0.5f),
                    ImGui::GetColorU32(theme::kTextDim), glyph);
        return;
    }
    if (ok) {
        ImGui::Image(tex, ImVec2(edge, edge * aspect), uv0, uv1);
        return;
    }
    const bool valid = sheet && !sheet->missing && sheet->type == AssetType::Sprite &&
                       (sheet->Sliced() ? cell < sheet->sliceCount : cell == 0);
    ImGui::PushStyleColor(ImGuiCol_Button, theme::kPlayStop);
    ImGui::Button(valid ? "?" : "×", ImVec2(edge, edge));
    ImGui::PopStyleColor();
    if (ImGui::IsItemHovered()) {
        using lemon::editor::loc::tr;
        ImGui::SetTooltip("%s", valid ? tr("anim.frame.thumb_missing")
                                      : tr("anim.frame.thumb_dangling"));
    }
}

// ---------------------------------------------------------------- 保存 ----

bool AnimationPanel::TrySave(EditorApp& app, const AssetEntry& e) {
    // 校验三关：可解析态 / 非空帧表 / 全帧可解析（判据同 BuildPlayClipCache——
    // 运行时对坏 clip 是整条跳过红字，编辑器拦在写盘前保住既有资产可用性）
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    if (!edit_.ok) {
        saveMsg_ = trFmt("anim.err.save_bad_fmt", {edit_.error});
        saveOk_ = false;
        return false;
    }
    if (edit_.frames.empty()) {
        saveMsg_ = tr("anim.err.save_no_frames");
        saveOk_ = false;
        return false;
    }
    for (size_t i = 0; i < edit_.frames.size(); ++i) {
        const AssetEntry* sheet = nullptr;
        if (!FrameResolvable(app.Ctx().Assets(), edit_.frames[i], sheet)) {
            saveMsg_ = trFmt("anim.err.frame_dangling_fmt", {std::to_string(i)});
            saveOk_ = false;
            return false;
        }
    }
    edit_.fps = (float)fpsI_;
    // M7a 批① M22 防御位：外部路径（未来事件编辑面/批量操作）漏清越界事件时，
    // 保存前兜底清——不清则下方 roundtrip 预验必拒，保存链自锁且 UI 无修复入口
    const size_t droppedEvents = assets::SanitizeClipEvents(edit_);
    const std::string json = assets::ClipToJson(edit_);
    const std::string abs = app.Ctx().Assets().AbsolutePath(e);
    if (json.empty()) {
        saveMsg_ = trFmt("anim.err.serialize_empty_fmt", {abs});
        saveOk_ = false;
        return false;
    }
    // 落盘前 roundtrip 预验（review 2026-10-02 #5）：坏 JSON 直接拒写——序列化器
    // 缺陷不再能覆写原档（数据丢失防线；正常路径 Parse(assets::ClipToJson(x)) 恒过）。
    // M8 批⑫：等值面补 events（原只比 name/frames——事件序列化缺陷同属覆写险）
    if (assets::ClipData back = assets::ParseClipJson(json); !back.ok || back.name != edit_.name ||
        back.frames != edit_.frames || back.events != edit_.events) {
        saveMsg_ = tr("anim.err.roundtrip_clip");
        saveOk_ = false;
        return false;
    }
    // 注意：Rescan 会重建 entries_——调用方在 TrySave 后不得再用本引用
    if (!WriteFileAtomic(abs, json + "\n")) {
        saveMsg_ = trFmt("anim.err.write_failed_fmt", {abs});
        saveOk_ = false;
        return false;
    }
    app.RescanAssets();
    dirty_ = false;
    saveOk_ = true;
    saveMsg_ = droppedEvents > 0
                  ? trFmt("anim.err.saved_dropped_fmt", {std::to_string(droppedEvents)})
                  : tr("anim.err.saved_hint");
    return true;
}

bool AnimationPanel::TryCreateClip(EditorApp& app, const assets::ClipData& c, const std::string& dir,
                                   std::string& err) {
    // 新建落盘共用（向导三通道 + 集内建动画）：dir 相对项目根（"Assets" = 根）；
    // 名字校验 + 撞路径拒（DB + 磁盘双查——只查 DB 时磁盘孤儿文件会被 POSIX
    // rename 静默覆盖 = 数据丢失）+ 建父目录（v3.3 集子文件夹落位）+ 原子写 +
    // Rescan 反查 guid → SetTarget（guid 由 .meta 补齐派发）
    AssetDatabase& db = app.Ctx().Assets();
    using lemon::editor::loc::trFmt;
    std::string why; // D7：校验硬化单源（拒引号/控制字符/超长）
    if (!assets::ValidateAssetName(c.name, &why)) {
        err = trFmt("anim.err.name_invalid_fmt", {why});
        return false;
    }
    std::string d = dir.empty() ? "Assets" : dir;
    while (d.size() > 1 && d.back() == '/') d.pop_back();
    const std::string rel = d == "Assets" ? "Assets/" + c.name + ".clip"
                                          : d + "/" + c.name + ".clip";
    // 已删同名不挡重建（墓碑 2026-10-01 退役，06 §2.2——"删了就是删了"）：
    // 写文件 + Rescan = 同名复活——本会话路径命中继承旧 guid；跨会话新号
    //（编辑器删除连 .meta 一起删；外部删文件留下的被引孤儿 .meta 仍可续号）。
    // 旧场景引用随复活重新生效，属预期收益非副作用。
    if (const AssetEntry* exist = db.FindByPath(rel); exist && !exist->missing) {
        err = trFmt("anim.err.exists_fmt", {rel});
        return false;
    }
    const std::string abs = db.ProjectRoot() + "/" + rel;
    std::error_code ecd;
    if (std::filesystem::exists(abs, ecd)) { // 磁盘孤儿（DB 不知情）——拒，防静默覆盖
        err = trFmt("anim.err.exists_on_disk_fmt", {rel});
        return false;
    }
    std::filesystem::create_directories(std::filesystem::path(abs).parent_path(), ecd);
    if (!WriteFileAtomic(abs, assets::ClipToJson(c) + "\n")) {
        err = trFmt("anim.err.write_plain_fmt", {abs});
        return false;
    }
    app.RescanAssets();
    if (const AssetEntry* e = db.FindByPath(rel)) SetTarget(e->guid);
    return true;
}

// ------------------------------------------------------------ 帧操作原语 ----

void AnimationPanel::InsertFrameAfter(int idx, const assets::ClipFrame& f) {
    // v3 插入语义：idx ∈ [0, n-1] = 插到 idx 后；**idx = -1 = 插到最前**
    // （「在之前插入副本」首帧位依赖此）；其他越界（< -1 或 >= n）= 末尾追加
    // → 末尾追加请传 (int)edit_.frames.size()。2026-09-27 帧序事故根因：旧注释
    // 称"-1 = 末尾追加"而实现是头插，多图逐张"追加"经此整表反序（svr-test
    // Monster03 四 clip 实测 014..000）——契约以本注释为准，勿再改回。
    if (idx < -1 || idx >= (int)edit_.frames.size()) idx = (int)edit_.frames.size() - 1;
    edit_.frames.insert(edit_.frames.begin() + idx + 1, f);
    // M8 批⑫：事件随帧序——插入位 p = idx+1，其后的事件后移（副本不携带事件）
    assets::RemapClipEvents(edit_.events, [p = idx + 1](uint32_t fr) -> int64_t {
        return fr >= (uint32_t)p ? (int64_t)fr + 1 : fr;
    });
    selFrame_ = idx + 1;
    selSet_.clear();
    selSet_.push_back(selFrame_);
    selAnchor_ = selFrame_;
    previewFrame_ = selFrame_;
    previewing_ = false;
    dirty_ = true;
    lintDirty_ = true; // F27：帧序操作动 events → lint 聚合重算
    saveMsg_.clear();
}

void AnimationPanel::DuplicateSelectedFrames() {
    // 多选 = 各自插后（升序处理索引稳定）；选中新集 = 各副本位（ord[k]+1+k）
    if (selSet_.empty() && selFrame_ < 0) return;
    std::vector<int> ord = selSet_;
    if (ord.empty()) ord.push_back(selFrame_);
    std::sort(ord.begin(), ord.end());
    for (int k = (int)ord.size() - 1; k >= 0; --k) { // 从尾起插，前段索引不漂移
        const int i = ord[k];
        if (i < 0 || i >= (int)edit_.frames.size()) continue;
        edit_.frames.insert(edit_.frames.begin() + i + 1, edit_.frames[(size_t)i]);
    }
    // M8 批⑫：副本不携带事件；被跨过的原帧事件按前插量后移（new = f + |{o<f}|，
    // 与帧插入同一段旋转数学——见 TestClipEventRemap 的推导样例）
    assets::RemapClipEvents(edit_.events, [&ord](uint32_t fr) -> int64_t {
        size_t below = 0;
        for (int o : ord)
            if (o >= 0 && (uint32_t)o < fr) ++below;
        return (int64_t)fr + (int64_t)below;
    });
    std::vector<int> dup;
    for (size_t k = 0; k < ord.size(); ++k)
        dup.push_back(ord[k] + 1 + (int)k);
    selSet_ = dup;
    selFrame_ = dup.empty() ? -1 : dup.back();
    selAnchor_ = selFrame_;
    previewFrame_ = selFrame_;
    previewing_ = false;
    dirty_ = true;
    lintDirty_ = true; // F27：帧序操作动 events → lint 聚合重算
    saveMsg_.clear();
}

void AnimationPanel::DeleteSelectedFrames() {
    // selSet_ 优先（多选批量），空则删 selFrame_ 单帧；降序删防索引漂移
    std::vector<int> ord = selSet_;
    if (ord.empty() && selFrame_ >= 0) ord.push_back(selFrame_);
    if (ord.empty()) return;
    std::sort(ord.rbegin(), ord.rend());
    const int firstDel = ord.back(); // 最小被删位 = 删后选中回落位
    for (int idx : ord)
        if (idx >= 0 && idx < (int)edit_.frames.size())
            edit_.frames.erase(edit_.frames.begin() + idx);
    // M8 批⑫：事件随帧删——被删帧的事件随删、其余按前缀删除量前缩（remap 后
    // 构造性无越界；原 M7a M22"删帧即清越界 + 提示"退役，Sanitize 只剩
    // TrySave 兜底位与 sheet picker「替换为」路径）
    assets::RemapClipEvents(edit_.events, [&ord](uint32_t fr) -> int64_t {
        size_t below = 0;
        for (int d : ord) {
            if (d < 0) continue;
            if ((uint32_t)d == fr) return -1;
            if ((uint32_t)d < fr) ++below;
        }
        return (int64_t)fr - (int64_t)below;
    });
    saveMsg_.clear(); // 旧消息不滞留（"√ 已保存"挂在 dirty 态上误导）
    selSet_.clear();
    selAnchor_ = -1;
    selFrame_ = edit_.frames.empty() ? -1 : std::min(firstDel, (int)edit_.frames.size() - 1);
    previewFrame_ = std::max(selFrame_, 0);
    previewing_ = false;
    dirty_ = true;
    lintDirty_ = true; // F27：删帧删事件可移除 id 唯一使用 → lint 重算
}

void AnimationPanel::HandleKeys(bool ro) {
    // v3 键盘帧操作。守卫链：只读态 → 左列输入中 → WantTextInput（IME 冒烟
    // 项）→ 弹窗全关 → 本面板持焦点（keysFocused_；EditorApp 据此跳过实体级
    // 同名键，防双触发——见 BuildShortcuts / CapturesGlobalKeys）。
    if (ro) return;
    if (segNewActive_ || segEditIdx_ >= 0) return;
    if (ImGui::GetIO().WantTextInput) return;
    if (wizOpen_ || pickOpen_ || setCreateOpen_ || pickFlow_ != 0 || clipPickOpen_ ||
        evModalOpen_) // M8 批⑫：帧事件模态开着时空格/删帧不得抢键
        return;
    if (!keysFocused_) return;
    const int n = (int)edit_.frames.size();
    if (n == 0) return;
    const bool ctrl = ImGui::GetIO().KeyCtrl;
    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false) && selFrame_ > 0) {
        std::swap(edit_.frames[(size_t)selFrame_ - 1], edit_.frames[(size_t)selFrame_]);
        // M8 批⑫：内容互换 ⇒ 两帧事件位互换（事件跟的是"该时刻的画面"）
        {
            const int a = selFrame_ - 1, b = selFrame_;
            assets::RemapClipEvents(edit_.events, [a, b](uint32_t fr) -> int64_t {
                return fr == (uint32_t)a ? b : (fr == (uint32_t)b ? a : (int64_t)fr);
            });
        }
        --selFrame_;
        selSet_.clear();
        selAnchor_ = selFrame_;
        previewFrame_ = selFrame_;
        dirty_ = true;
        lintDirty_ = true; // F27：换位重排 events → lint 重算
        saveMsg_.clear();
    }
    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_RightArrow, false) && selFrame_ >= 0 &&
        selFrame_ < n - 1) {
        std::swap(edit_.frames[(size_t)selFrame_], edit_.frames[(size_t)selFrame_ + 1]);
        // M8 批⑫：内容互换 ⇒ 两帧事件位互换（同左向换位）
        {
            const int a = selFrame_, b = selFrame_ + 1;
            assets::RemapClipEvents(edit_.events, [a, b](uint32_t fr) -> int64_t {
                return fr == (uint32_t)a ? b : (fr == (uint32_t)b ? a : (int64_t)fr);
            });
        }
        ++selFrame_;
        selSet_.clear();
        selAnchor_ = selFrame_;
        previewFrame_ = selFrame_;
        dirty_ = true;
        lintDirty_ = true; // F27：换位重排 events → lint 重算
        saveMsg_.clear();
    }
    if (!ctrl && ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false)) {
        selFrame_ = selFrame_ <= 0 ? 0 : selFrame_ - 1;
        selSet_.clear();
        selSet_.push_back(selFrame_);
        selAnchor_ = selFrame_;
        previewFrame_ = selFrame_;
        previewing_ = false;
    }
    if (!ctrl && ImGui::IsKeyPressed(ImGuiKey_RightArrow, false)) {
        selFrame_ = selFrame_ < 0 ? 0 : std::min(selFrame_ + 1, n - 1);
        selSet_.clear();
        selSet_.push_back(selFrame_);
        selAnchor_ = selFrame_;
        previewFrame_ = selFrame_;
        previewing_ = false;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Delete, false) ||
        ImGui::IsKeyPressed(ImGuiKey_Backspace, false))
        DeleteSelectedFrames();
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_D)) DuplicateSelectedFrames();
    if (ImGui::IsKeyPressed(ImGuiKey_Space, false)) {
        previewing_ = !previewing_;
        previewT0_ = ImGui::GetTime();
    }
}

// ---------------------------------------------------------------- 胶片带 ----

void AnimationPanel::DrawFilmstrip(EditorApp& app, bool ro, int playFrame) {
    // v3 胶片带：单击选中即预览跟随 · Ctrl 切换/Shift 范围多选 · 拖拽重排 ·
    // 拖 Assets 精灵入格 = 换图 · 右键插入/删除 · 播放帧游标高亮（playFrame
    // >= 0 时）。ro 时整块由调用方 BeginDisabled（播放传输在工具条，仍可用）。
    (void)ro;
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    AssetDatabase& db = app.Ctx().Assets();
    const int n = (int)edit_.frames.size();
    if (n == 0) {
        ImGui::TextDisabled("%s", tr("anim.frame.empty_hint"));
        return;
    }
    // M8 批⑫：每帧事件计数（角标数据面）——O(n+e) 预聚合，循环内零查找
    std::vector<int> evCount((size_t)n, 0);
    for (const auto& e : edit_.events)
        if (e.frame < (uint32_t)n) ++evCount[(size_t)e.frame];
    const float avail = ImGui::GetContentRegionAvail().x;
    const ImGuiStyle& st = ImGui::GetStyle();
    // T3-UX9a：每格真实占宽 = 图宽 + 行距（帧格是 InvisibleButton 直贴，无
    // FramePadding——旧公式多算 2×FramePadding/格 → 列数低估 → 提前换行 +
    // 右侧累计空档，用户截图取证）
    const float step = stripEdge_ + st.ItemSpacing.x;
    const int cols = std::max(1, (int)((avail + st.ItemSpacing.x) / step));
    int col = 0;
    for (int i = 0; i < n; ++i) {
        ImGui::PushID(i);
        if (col++ > 0) ImGui::SameLine();
        ImGui::BeginGroup();
        const AssetEntry* sheet = nullptr;
        const bool ok = FrameResolvable(db, edit_.frames[(size_t)i], sheet);
        const bool selected =
            i == selFrame_ || std::find(selSet_.begin(), selSet_.end(), i) != selSet_.end();
        // M15 批⑩b：帧格底 = kBgDeep 填充 + 1px kBorder 描边 + 圆角 2——填充先铺底
        //（透明像素处透出深底），描边待 AddImage 后压上（不透明帧图会盖住底框线）；
        // 尺寸与 DrawCellImage 的交互格同源
        {
            void* bgTex = nullptr;
            ImVec2 bgUv0, bgUv1;
            float bgAspect = 1.0f;
            CellImageParams(app, ok ? sheet : nullptr, edit_.frames[(size_t)i].cell, bgTex,
                            bgUv0, bgUv1, bgAspect);
            const ImVec2 c0 = ImGui::GetCursorScreenPos();
            const ImVec2 c1(c0.x + stripEdge_, c0.y + stripEdge_ * bgAspect);
            ImGui::GetWindowDrawList()->AddRectFilled(c0, c1,
                                                      ImGui::GetColorU32(theme::kBgDeep), 2.0f);
        }
        DrawCellImage(app, ok ? sheet : nullptr, edit_.frames[(size_t)i].cell, stripEdge_,
                      "##cell"); // T3-UX9b：交互帧格（拖源/拖靶/右键/点击挂得上）
        stripCellItem_ = (unsigned)ImGui::GetItemID(); // 冒烟：帧格必须是有 ID 交互件
        const ImVec2 rmin = ImGui::GetItemRectMin(), rmax = ImGui::GetItemRectMax();
        ImGui::GetWindowDrawList()->AddRect(rmin, rmax, ImGui::GetColorU32(theme::kBorder), 2.0f);
        if (selected) // 选中描边（当前帧 = 亮色加粗，多选 = 暗色细框）
            ImGui::GetWindowDrawList()->AddRect(
                rmin - ImVec2(1, 1), rmax + ImVec2(1, 1),
                ImGui::GetColorU32(i == selFrame_ ? theme::kAccent : theme::kAccentDim),
                0.0f, 0, i == selFrame_ ? 2.5f : 1.5f);
        if (playFrame == i) // 播放帧游标（外圈亮色细框，播放暂停即隐）
            ImGui::GetWindowDrawList()->AddRect(rmin - ImVec2(2.5f, 2.5f),
                                                rmax + ImVec2(2.5f, 2.5f),
                                                ImGui::GetColorU32(theme::kTextBright), 0.0f, 0,
                                                1.5f);
        if (evCount[(size_t)i] > 0) { // M8 批⑫：帧事件角标（右上旗点；多事件外
            // 细环；播放游标扫过提亮 = 命中反馈——判定帧在预览里可见地"炸"）
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const bool hit = playFrame == i;
            const float r = hit ? 5.0f : 3.5f;
            const ImVec2 c(rmax.x - 6.0f, rmin.y + 6.0f);
            dl->AddCircleFilled(c, r,
                                ImGui::GetColorU32(hit ? theme::kTextBright : theme::kTextWarn));
            if (evCount[(size_t)i] > 1)
                dl->AddCircle(c, r + 2.0f, ImGui::GetColorU32(theme::kTextWarn), 12, 1.5f);
        }
        if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
            selFrame_ = i;
            if (ImGui::GetIO().KeyCtrl) { // Ctrl = 多选切换
                auto it = std::find(selSet_.begin(), selSet_.end(), i);
                if (it != selSet_.end())
                    selSet_.erase(it);
                else
                    selSet_.push_back(i);
            } else if (ImGui::GetIO().KeyShift && selAnchor_ >= 0 && selAnchor_ < n) {
                const int lo = std::min(selAnchor_, i), hi = std::max(selAnchor_, i);
                selSet_.assign((size_t)(hi - lo + 1), 0);
                for (int k = lo; k <= hi; ++k) selSet_[(size_t)(k - lo)] = k;
            } else {
                selSet_.clear();
                selSet_.push_back(i);
                selAnchor_ = i;
            }
            previewFrame_ = i; // v3：选中即预览（取代旧"双击跳帧"）
            previewing_ = false;
        }
        // M8 批⑫：事件帧 tooltip——该帧全部打点（chip 同款字面；空帧不出）。
        // ⑬：字面 = 名字·#id（未注册 = #N（未命名）红字面，同 chips）
        if (evCount[(size_t)i] > 0 && ImGui::IsItemHovered()) {
            std::string evs;
            for (const auto& e : edit_.events)
                if (e.frame == (uint32_t)i) {
                    if (!evs.empty()) evs += "  ";
                    evs += AnimEventTipLabel(e.id);
                }
            ImGui::SetTooltip(
                "%s", trFmt("anim.event.tip_fmt", {std::to_string(i), evs}).c_str());
        }
        // 右键帧菜单：插入/删除/帧事件（删除主入口之一——属性行退役后此处在位）
        if (ImGui::BeginPopupContextItem("##framectx")) {
            // M15 批⑩b：菜单行内图标（插入副本 = Duplicate）
            if (ui::MenuItemIcon(app, IconKind::Duplicate, tr("anim.frame.ctx_insert_before")))
                InsertFrameAfter(i - 1, edit_.frames[(size_t)i]);
            if (ui::MenuItemIcon(app, IconKind::Duplicate, tr("anim.frame.ctx_insert_after")))
                InsertFrameAfter(i, edit_.frames[(size_t)i]);
            ImGui::Separator();
            // M15 批⑩：快捷键移出文案，第二参数右对齐显示
            if (ui::MenuItemIcon(app, IconKind::Delete, tr("anim.frame.ctx_delete"), "Del")) {
                selFrame_ = i;
                selSet_.clear();
                selSet_.push_back(i);
                DeleteSelectedFrames();
            }
            // M8 批⑫：帧事件入口——添加预填本帧；编辑打开该帧首个事件（多事件
            // 帧的多点编辑走预览条 chips 行的右键）
            ImGui::Separator();
            if (ImGui::MenuItem(tr("anim.event.ctx_add")))
                OpenEventModal(i, kEventNew);
            if (evCount[(size_t)i] > 0 && ImGui::MenuItem(tr("anim.event.ctx_edit"))) {
                for (size_t k = 0; k < edit_.events.size(); ++k)
                    if (edit_.events[k].frame == (uint32_t)i) {
                        OpenEventModal(-1, k);
                        break;
                    }
            }
            ImGui::EndPopup();
        }
        // 拖拽源（重排）：拖到目标帧前插入
        if (ImGui::BeginDragDropSource()) {
            ImGui::SetDragDropPayload("LemonAnimFrame", &i, sizeof(int));
            ImGui::TextUnformatted(trFmt("anim.frame.drag_fmt", {std::to_string(i)}).c_str());
            ImGui::EndDragDropSource();
        }
        if (ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload* pay = ImGui::AcceptDragDropPayload("LemonAnimFrame")) {
                const int src = *(const int*)pay->Data;
                if (src != i) {
                    const assets::ClipFrame f = edit_.frames[(size_t)src];
                    edit_.frames.erase(edit_.frames.begin() + src);
                    // #36：统一"插到目标帧前"——原 src<i 分支 insert(i) 实为插到
                    // 目标之后（拖到相邻下一帧表现为两帧交换）且选中位按回退算，
                    // 注释/实现/高亮三者矛盾；erase 后目标帧在 i-1，前插 = i-1
                    const int dst = src < i ? i - 1 : i;
                    edit_.frames.insert(edit_.frames.begin() + dst, f);
                    // M8 批⑫：事件随段旋转（与帧同一段旋转：src<i 时 f==src→i-1、
                    // src<f<i→f-1；src>i 时 f==src→i、i≤f<src→f+1）
                    if (src < i)
                        assets::RemapClipEvents(edit_.events,
                                                [src, i](uint32_t fr) -> int64_t {
                                                    if (fr == (uint32_t)src) return i - 1;
                                                    return (fr > (uint32_t)src &&
                                                            fr < (uint32_t)i)
                                                               ? (int64_t)fr - 1
                                                               : fr;
                                                });
                    else
                        assets::RemapClipEvents(edit_.events,
                                                [src, i](uint32_t fr) -> int64_t {
                                                    if (fr == (uint32_t)src) return i;
                                                    return (fr >= (uint32_t)i &&
                                                            fr < (uint32_t)src)
                                                               ? (int64_t)fr + 1
                                                               : fr;
                                                });
                    selFrame_ = dst;
                    selSet_.clear();
                    dirty_ = true;
                    saveMsg_.clear();
                }
            }
            // v3：拖 Assets 精灵入格 = 换图（整图 cell0；切片表用「从精灵表…」）
            if (const ImGuiPayload* pay2 = ImGui::AcceptDragDropPayload("LemonAsset")) {
                AssetDragPayload d{};
                std::memcpy(&d, pay2->Data, sizeof(d));
                if (d.kind == 0) {
                    edit_.frames[(size_t)i] = {d.guid, 0};
                    dirty_ = true;
                    saveMsg_.clear();
                }
            }
            ImGui::EndDragDropTarget();
        }
        { // M15 批⑩b：帧号 13px（选中 = accent，其余 = textDim；两位补零不变）
            av::SecondaryFontScope sfs;
            ImGui::TextColored(selected ? theme::kAccent : theme::kTextDim, "%02d", i);
        }
        ImGui::EndGroup();
        ImGui::PopID();
        if (col >= cols) col = 0;
    }
    // 带尾放置区：拖 Assets 精灵 = 追加帧（v3 主选图通道——免 combo 翻找）
    ImGui::PushID("dropend");
    if (col > 0) ImGui::SameLine();
    ImGui::InvisibleButton("##z", ImVec2(stripEdge_, stripEdge_));
    {
        // M15 批⑩b：追加格 = 虚线框（4 实 / 4 空）+ 居中加号 16px + 「追加」13px
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 bmin = ImGui::GetItemRectMin(), bmax = ImGui::GetItemRectMax();
        if (ImGui::IsItemHovered())
            dl->AddRectFilled(bmin, bmax, WithAlpha(theme::kAccentDim, 0.25f));
        const ImU32 dashCol = ImGui::GetColorU32(theme::kAccentDim);
        constexpr float dash = 4.0f;
        for (float x = bmin.x; x < bmax.x; x += dash * 2.0f) {
            const float x1 = std::min(x + dash, bmax.x);
            dl->AddLine(ImVec2(x, bmin.y), ImVec2(x1, bmin.y), dashCol);
            dl->AddLine(ImVec2(x, bmax.y), ImVec2(x1, bmax.y), dashCol);
        }
        for (float y = bmin.y; y < bmax.y; y += dash * 2.0f) {
            const float y1 = std::min(y + dash, bmax.y);
            dl->AddLine(ImVec2(bmin.x, y), ImVec2(bmin.x, y1), dashCol);
            dl->AddLine(ImVec2(bmax.x, y), ImVec2(bmax.x, y1), dashCol);
        }
        const ImVec2 c((bmin.x + bmax.x) * 0.5f, (bmin.y + bmax.y) * 0.5f);
        ui::DrawIconAt(app, IconKind::Add, ImVec2(c.x, c.y - 8.0f), 16.0f,
                       ImGui::GetColorU32(theme::kTextDim));
        av::SecondaryFontScope sfs;
        const char* appendLabel = tr("anim.frame.append_cell");
        const float tw = ImGui::CalcTextSize(appendLabel).x;
        dl->AddText(ImVec2(c.x - tw * 0.5f, c.y + 2.0f), ImGui::GetColorU32(theme::kTextDim),
                    appendLabel);
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("anim.frame.drop_append_hint"));
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* pay = ImGui::AcceptDragDropPayload("LemonAsset")) {
            AssetDragPayload d{};
            std::memcpy(&d, pay->Data, sizeof(d));
            if (d.kind == 0)
                InsertFrameAfter((int)edit_.frames.size(), {d.guid, 0}); // 末尾追加
            else if (d.kind == 4) AppendClipFrames(app, d.guid); // .clip = 复制帧表
        }
        ImGui::EndDragDropTarget();
    }
    ImGui::PopID();
}

// ------------------------------------------------ 从精灵表加帧（内嵌体）----

// ------------------------------------------- 从精灵表添加帧（v3.1 两段式）----

void AnimationPanel::StartSheetPick(EditorApp& app) {
    // 第一段：文件选择器选精灵图（v3.1 用户实测反馈——原 combo 列全部资产翻找
    // 太麻烦）。起始目录 = 当前帧 sheet 所在目录（无则项目 Assets/）。
    // （T3-UX7：createMode 流 3 随创建向导退役——本通道只剩加帧。）
    pickFlow_ = 1;
    using lemon::editor::loc::tr;
    AssetDatabase& db = app.Ctx().Assets();
    std::string dir = db.ProjectRoot() + "/Assets";
    if (!edit_.frames.empty()) {
        if (const AssetEntry* t = db.FindByGuid(edit_.frames.back().sheetGuid)) {
            std::error_code ec;
            std::filesystem::path p = db.AbsolutePath(*t);
            if (std::filesystem::is_directory(p.parent_path(), ec))
                dir = p.parent_path().string();
        }
    }
    picker_.SetQuickDirs({{tr("anim.io.quick_assets"), db.ProjectRoot() + "/Assets"}});
    picker_.OpenMulti(tr("anim.io.pick_sheet_title"), dir, {".png", ".jpg", ".jpeg", ".bmp"});
}

void AnimationPanel::HandlePickerResult(EditorApp& app) {
    // 文件选择器结果路由。**本函数可能 ImportFile/RescanAssets——调用后 OnGui
    // 里的条目指针须全部 guid 重查**（调用点安排在 target 解析之前）。
    if (pickFlow_ == 0) return;
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    PickerResult r = picker_.Draw(app);
    if (r.action == PickerAction::None) return;
    const int flow = pickFlow_;
    pickFlow_ = 0;
    if (r.action != PickerAction::Open || r.paths.empty()) return;
    AssetDatabase& db = app.Ctx().Assets();

    // 路径 → sprite 资产：项目内 → FindByPath（未登记 → Rescan 收编——手放进
    // 目录未扫的图）；项目外 → ImportFile 落到集目录/浏览器当前目录。
    const auto resolveSprite = [&](const std::string& abs, const AssetEntry*& out) -> bool {
        out = nullptr;
        std::error_code ec;
        std::filesystem::path p(abs);
        if (!std::filesystem::is_regular_file(p, ec)) {
            saveMsg_ = trFmt("anim.err.file_missing_fmt", {abs});
            saveOk_ = false;
            return false;
        }
        const std::string root = db.ProjectRoot();
        if (abs.rfind(root + "/", 0) == 0) { // 项目内
            const std::string rel = abs.substr(root.size() + 1); // "Assets/..."
            if (const AssetEntry* e = db.FindByPath(rel); e && !e->missing) {
                out = e;
                return true;
            }
            app.RescanAssets(); // 未登记（新拷入的图）——重扫收编
            if (const AssetEntry* e = db.FindByPath(rel); e && !e->missing) {
                out = e;
                return true;
            }
        }
        // 项目外（或收编失败）→ 导入。落点 = 集目录（集模式）/ 浏览器当前目录
        std::string destDir = app.AssetBrowserDir();
        if (setGuid_ != 0)
            if (const AssetEntry* se = db.FindByGuid(setGuid_)) destDir = se->Dir();
        std::string sub = destDir.size() > 7 && destDir.rfind("Assets", 0) == 0
                              ? destDir.substr(7) // "Assets/xx" → "xx"
                              : std::string();
        while (!sub.empty() && (sub.front() == '/')) sub.erase(sub.begin());
        while (!sub.empty() && (sub.back() == '/')) sub.pop_back();
        const std::string relDest = sub.empty() ? p.filename().string() : sub + "/" + p.filename().string();
        out = db.ImportFile(abs, relDest); // 内部 Rescan + FindByPath
        if (!out) {
            saveMsg_ = trFmt("anim.err.import_failed_fmt", {abs});
            saveOk_ = false;
        }
        return out != nullptr;
    };

    if (flow == 1) { // 精灵表单图 → 第二段选帧对话框（流 3 随创建向导退役）
        const AssetEntry* e = nullptr;
        if (!resolveSprite(r.paths.front(), e)) return;
        if (e->type != AssetType::Sprite) {
            saveMsg_ = trFmt("anim.err.not_sprite_fmt", {e->relPath});
            saveOk_ = false;
            return;
        }
        pickGuid_ = e->guid;
        if (e->Sliced()) { // 网格参数就位 = meta 现值（可改——添加时重写）
            pickInput_ = 0;
            pickCols_ = e->gridCols;
            pickRows_ = e->gridRows;
        }
        pickHasRect_ = false;
        pickSelCells_.clear();
        pickCountLast_ = 0; // 参数条计数读上一帧缓存——开窗即 0，不吃上一次会话残值
        pickZoom_ = 1.0f;
        pickOpen_ = true; // 边沿触发：第二段模态（选帧对话框）
        pickPending_ = true;
    } else if (flow == 2) { // 多图整图入帧（按选择顺序 = 显示序文件名升序）
        size_t added = 0;
        for (const std::string& abs : r.paths) {
            const AssetEntry* e = nullptr;
            if (resolveSprite(abs, e) && e->type == AssetType::Sprite) {
                InsertFrameAfter((int)edit_.frames.size(), {e->guid, 0}); // 末尾追加
                ++added;
            }
        }
        if (!added) {
            saveMsg_ = tr("anim.err.no_importable");
            saveOk_ = false;
        }
    }
}

void AnimationPanel::OpenSheetPickForTest(EditorApp& app, uint64_t guid) {
    // 冒烟语义直调（三图优化点③）：复刻 HandlePickerResult 流 1 的第二段就位
    // （跳过文件选择器——第一段已有 pick(click/shift/all) 独立回归位）。此后
    // 全选/清空/取消走真实模态点击（TestHooks 矩形 + hold/release 隔帧注入）。
    const AssetEntry* e = app.Ctx().Assets().FindByGuid(guid);
    if (!e || e->missing || e->type != AssetType::Sprite) return;
    pickFlow_ = 0;
    pickGuid_ = e->guid;
    if (e->Sliced()) { // 与真实流同款：网格参数就位 = meta 现值
        pickInput_ = 0;
        pickCols_ = e->gridCols;
        pickRows_ = e->gridRows;
    }
    pickHasRect_ = false;
    pickSelCells_.clear();
    pickCountLast_ = 0; // 与真实流同款：开窗计数即 0
    pickZoom_ = 1.0f;
    pickOpen_ = true;
    pickPending_ = true;
}

void AnimationPanel::DrawSheetPicker(EditorApp& app) {
    // 第二段：选帧对话框 v3.2（Godot Select Frames 式，截图 docs/animation/）。
    // 上下结构（2026-09-28 用户定案：长条精灵表横向是稀缺项，原右参数栏 252px
    // 挤宽）：顶部参数条两行（分割/选择/视图横排，改动即清选区——格变了选集无
    // 意义）+ 图区吃满全宽（网格实时重绘 + InvisibleButton 覆盖捕获——修复"图
    // 上拖动变成拖走整个对话框"）+ 底行动态按钮（左侧空档放 meta 状态提示）。
    // **添加时**才写 .meta：SetGridSlice → Rescan（连号块分配）→ guid 重查。
    // 1×1 且未切片 = 整图引用（不写 meta）。
    // 批⑫ #21：Play 只读守卫（DrawEventModal F8 同款双判——入口侧 AssetBrowser/
    // 工具条已随 ro 禁用，此处防跨 Play 悬置与注入）：「添加」会写 .meta + Rescan
    if (app.Ctx().Playing()) {
        pickOpen_ = false;
        pickPending_ = false;
        return;
    }
    if (!pickOpen_) return;
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    const char* pickTitle = tr("anim.pick.title"); // OpenPopup/BeginPopupModal 同帧同串
    if (pickPending_) {
        ImGui::OpenPopup(pickTitle);
        pickPending_ = false;
    }
    ImGui::SetNextWindowSize(ImVec2(780.0f, 600.0f), ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal(pickTitle, nullptr, ImGuiWindowFlags_NoSavedSettings)) {
        pickOpen_ = false; // 被外力关——复位，下次入口重开（防僵尸开态）
        return;
    }
    AssetDatabase& db = app.Ctx().Assets();
    AssetEntry* sh = db.FindByGuid(pickGuid_); // 可变版：添加时 SetGridSlice
    void* tex = sh ? app.AssetGpu().Thumbnail(sh->guid) : nullptr;
    uint32_t w = 0, h = 0;
    const bool imgOk = sh && !sh->missing && sh->type == AssetType::Sprite && tex &&
                       app.AssetGpu().PageInfo(sh->guid, w, h) && w && h;
    if (!imgOk) {
        ImGui::TextColored(theme::kTextError, "%s", tr("anim.pick.img_unavailable"));
        if (ImGui::Button(tr("common.cancel"))) {
            pickOpen_ = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
        return;
    }

    // 参数 → 网格派生（实时；钳到图片尺寸防 0 尺寸格）
    const auto deriveGrid = [&]() {
        uint32_t cols, rows, cw, ch;
        if (pickInput_ == 0) {
            cols = (uint32_t)std::clamp(pickCols_, 1, (int)w);
            rows = (uint32_t)std::clamp(pickRows_, 1, (int)h);
            cw = w / cols;
            ch = h / rows;
        } else {
            cw = (uint32_t)std::clamp(pickCellW_, 1, (int)w);
            ch = (uint32_t)std::clamp(pickCellH_, 1, (int)h);
            cols = w / cw;
            rows = h / ch;
        }
        return std::make_tuple(cols, rows, cw, ch);
    };
    auto [cols, rows, cw, ch] = deriveGrid();

    // ---- 上：参数条两行横排。上下结构（2026-09-28 用户定案）：长条精灵表横向
    // 是稀缺项，右栏 252px 挤宽 → 参数上移横条、图区吃满全宽 ----
    const float footH = ImGui::GetFrameHeightWithSpacing();
    const float paramH = ImGui::GetFrameHeight() * 2.0f + ImGui::GetStyle().ItemSpacing.y +
                         ImGui::GetStyle().WindowPadding.y * 2.0f + 2.0f;
    ImGui::BeginChild("##pickparams", ImVec2(0.0f, paramH), ImGuiChildFlags_Borders);
    bool changed = false;
    if (ImGui::RadioButton(tr("anim.pick.by_count"), &pickInput_, 0)) changed = true;
    ImGui::SameLine();
    if (ImGui::RadioButton(tr("anim.pick.by_size"), &pickInput_, 1)) changed = true;
    ImGui::SameLine();
    if (pickInput_ == 0) {
        ImGui::SetNextItemWidth(110.0f);
        if (ImGui::DragInt(tr("anim.pick.cols"), &pickCols_, 1.0f, 1, 512)) changed = true;
        ImGui::SameLine();
        ImGui::SetNextItemWidth(110.0f);
        if (ImGui::DragInt(tr("anim.pick.rows"), &pickRows_, 1.0f, 1, 512)) changed = true;
    } else {
        ImGui::SetNextItemWidth(110.0f);
        if (ImGui::DragInt(tr("anim.pick.cell_w"), &pickCellW_, 1.0f, 1, 4096)) changed = true;
        ImGui::SameLine();
        ImGui::SetNextItemWidth(110.0f);
        if (ImGui::DragInt(tr("anim.pick.cell_h"), &pickCellH_, 1.0f, 1, 4096)) changed = true;
    }
    if (changed) {
        pickHasRect_ = false;
        pickSelCells_.clear();
    }
    auto [c2, r2, w2, h2] = deriveGrid();
    ImGui::SameLine();
    ImGui::TextDisabled("%s", trFmt("anim.pick.cell_info_fmt",
                                    {std::to_string(w2), std::to_string(h2), std::to_string(c2),
                                     std::to_string(r2)})
                             .c_str());
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("anim.pick.meta_hint"));
    // 行 2：选择（主操作，Godot 参照常规钮）+ 模式 + 视图
    if (ImGui::Button((std::string(tr("anim.pick.all")) + "##pickall").c_str())) {
        if (pickOrderMode_ == 0) {
            pickHasRect_ = true;
            pickR0_ = pickC0_ = 0;
            pickR1_ = (int)rows - 1;
            pickC1_ = (int)cols - 1;
        } else {
            pickSelCells_.clear();
            pickSelCells_.reserve((size_t)rows * cols);
            for (uint32_t r = 0; r < rows; ++r)
                for (uint32_t c = 0; c < cols; ++c) pickSelCells_.push_back(r * cols + c);
        }
    }
    testhooks::Stash("sheetpick.all", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    ImGui::SameLine();
    if (ImGui::Button((std::string(tr("anim.pick.none")) + "##picknone").c_str())) {
        pickHasRect_ = false;
        pickSelCells_.clear();
    }
    testhooks::Stash("sheetpick.none", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    ImGui::SameLine();
    // 计数画在选择操作处（三图优化点③）；本子窗先于图区画，读上一帧的
    // pickCountLast_（图区子窗末尾更新，探针同值——滞后一帧无感）
    ImGui::TextUnformatted(trFmt("anim.pick.selected_fmt", {std::to_string(pickCountLast_)}).c_str());
    testhooks::Stash("sheetpick.count", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    ImGui::SameLine();
    ImGui::SetNextItemWidth(132.0f);
    // i18n：\0 分隔的 combo 项改运行时拼装（c_str 尾零即列表终止，ImGui 同款协议）
    const std::string orderItems = std::string(tr("anim.pick.mode_rect")) + '\0' +
                                   std::string(tr("anim.pick.mode_click"));
    if (ImGui::Combo("##pickorder", &pickOrderMode_, orderItems.c_str())) {
        pickHasRect_ = false;
        pickSelCells_.clear();
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", tr("anim.pick.mode_tooltip"));
    ImGui::SameLine();
    ImGui::TextDisabled("│");
    ImGui::SameLine();
    if (ImGui::SmallButton("-##pickzoomout")) pickZoom_ = std::max(0.25f, pickZoom_ / 1.25f);
    ImGui::SameLine();
    ImGui::TextDisabled("%d%%", (int)(pickZoom_ * 100.0f));
    ImGui::SameLine();
    if (ImGui::SmallButton("+##pickzoomin")) pickZoom_ = std::min(8.0f, pickZoom_ * 1.25f);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("anim.pick.zoom_hint"));
    ImGui::EndChild();

    // ---- 下：图区（余量全吃；缩放可滚；InvisibleButton 覆盖捕获交互）----
    // Ctrl+滚轮 = 节流器整格步进 ×1.15/格（原 0.1 线性近似消费裸 io.MouseWheel——
    // SDL 连续设备单帧振幅无界，2026-11-23 随 SceneView 同款节流统一）
    ImGui::BeginChild("##pickarea", ImVec2(0.0f, -footH), ImGuiChildFlags_Borders);
    const bool pickGate = ImGui::IsWindowHovered() && ImGui::GetIO().KeyCtrl;
    const int pickSteps = pickWheel_.Step(std::clamp(app.Ui().WheelTicks(), -1, 1), pickGate,
                                          SDL_GetTicks());
    if (pickSteps != 0)
        pickZoom_ = std::clamp(pickZoom_ * std::pow(1.15f, (float)pickSteps), 0.25f, 8.0f);
    const float availW = ImGui::GetContentRegionAvail().x;
    const float availH = ImGui::GetContentRegionAvail().y;
    const float fitW = std::max(availW, 160.0f);
    const float fitH = std::max(availH, 120.0f);
    float dispW = fitW * pickZoom_;
    const float dispH0 = dispW * (float)h / (float)w;
    if (dispH0 > fitH * pickZoom_) dispW = fitH * pickZoom_ * (float)w / (float)h; // 双向 fit
    const float dispH = dispW * (float)h / (float)w;
    const ImVec2 pos = ImGui::GetCursorPos();
    ImGui::Image(tex, ImVec2(dispW, dispH));
    ImGui::SetCursorPos(pos); // 回退同位叠不可见命中层——Image 不拦截拖动，裸图
                             // 上拖 = 移动模态窗口（用户实测框选坏因），按钮层吃住
    ImGui::InvisibleButton("##pickhit", ImVec2(dispW, dispH));
    const ImVec2 pmin = ImGui::GetItemRectMin();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImU32 gridCol = WithAlpha(theme::kTextDim, 0.45f);
    for (uint32_t c = 0; c <= cols; ++c) {
        const float x = pmin.x + dispW * (float)c / (float)cols;
        dl->AddLine(ImVec2(x, pmin.y), ImVec2(x, pmin.y + dispH), gridCol);
    }
    for (uint32_t r = 0; r <= rows; ++r) {
        const float y = pmin.y + dispH * (float)r / (float)rows;
        dl->AddLine(ImVec2(pmin.x, y), ImVec2(pmin.x + dispW, y), gridCol);
    }
    // 鼠标 → 格（图像外钳到边界格）
    const auto cellAt = [&](const ImVec2& m) {
        const int r = std::clamp((int)((m.y - pmin.y) * (float)rows / dispH), 0, (int)rows - 1);
        const int c = std::clamp((int)((m.x - pmin.x) * (float)cols / dispW), 0, (int)cols - 1);
        return std::make_pair(r, c);
    };
    const bool hov = ImGui::IsItemHovered();
    const ImVec2& mouse = ImGui::GetIO().MousePos;
    if (pickOrderMode_ == 0) { // 拖框选
        if (hov && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            pickDrag_ = true;
            pickHasRect_ = true;
            const auto [r0, c0] = cellAt(mouse);
            pickR0_ = pickR1_ = r0;
            pickC0_ = pickC1_ = c0;
        }
        if (pickDrag_) {
            if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                const auto [r1, c1] = cellAt(mouse);
                pickR1_ = r1;
                pickC1_ = c1;
            } else {
                pickDrag_ = false;
            }
        }
    } else if (hov && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) { // 点选序
        const auto [r, c] = cellAt(mouse);
        const uint32_t cell = (uint32_t)r * cols + (uint32_t)c;
        auto it = std::find(pickSelCells_.begin(), pickSelCells_.end(), cell);
        if (it != pickSelCells_.end())
            pickSelCells_.erase(it);
        else
            pickSelCells_.push_back(cell);
    }
    int ra = pickR0_, rb = pickR1_, ca = pickC0_, cb = pickC1_;
    if (ra > rb) std::swap(ra, rb);
    if (ca > cb) std::swap(ca, cb);
    const int cnt = pickOrderMode_ == 0
                        ? (pickHasRect_ ? (rb - ra + 1) * (cb - ca + 1) : 0)
                        : (int)pickSelCells_.size();
    pickCountLast_ = cnt; // 冒烟探针缓存（右栏计数/动态按钮文案用的就是这个值）
    if (pickOrderMode_ == 0 && pickHasRect_) {
        const ImVec2 q0 = pmin + ImVec2(dispW * (float)ca / (float)cols,
                                        dispH * (float)ra / (float)rows);
        const ImVec2 q1 = pmin + ImVec2(dispW * (float)(cb + 1) / (float)cols,
                                        dispH * (float)(rb + 1) / (float)rows);
        dl->AddRectFilled(q0, q1, WithAlpha(theme::kAccent, 0.30f));
        dl->AddRect(q0, q1, ImGui::GetColorU32(theme::kAccent), 0.0f, 0, 2.0f);
    }
    if (pickOrderMode_ == 1) { // 点选高亮 + 序号角标（入帧顺序）
        for (size_t k = 0; k < pickSelCells_.size(); ++k) {
            const uint32_t cell = pickSelCells_[k];
            const float cx = (float)(cell % cols), cy = (float)(cell / cols);
            const ImVec2 q0 = pmin + ImVec2(dispW * cx / (float)cols, dispH * cy / (float)rows);
            const ImVec2 q1 =
                pmin + ImVec2(dispW * (cx + 1) / (float)cols, dispH * (cy + 1) / (float)rows);
            dl->AddRectFilled(q0, q1, WithAlpha(theme::kAccent, 0.30f));
            dl->AddRect(q0, q1, ImGui::GetColorU32(theme::kAccent), 0.0f, 0, 2.0f);
            char no[8];
            std::snprintf(no, sizeof(no), "%zu", k + 1);
            dl->AddText(ImVec2(q0.x + 2.0f, q0.y + 1.0f), ImGui::GetColorU32(theme::kTextBright),
                        no);
        }
    }
    ImGui::EndChild();

    // ---- 底行：取消/产出（计数本体在参数条「选择」处；底行动态按钮文案仍带
    // 计数——按钮即反馈，Godot Add N Frame(s) 同款）----
    const auto buildFrames = [&]() {
        std::vector<assets::ClipFrame> out;
        if (pickOrderMode_ == 0) {
            for (int r = ra; r <= rb; ++r)
                for (int c = ca; c <= cb; ++c)
                    out.push_back({pickGuid_, (uint32_t)(r * (int)cols + c)});
        } else {
            for (uint32_t cell : pickSelCells_) out.push_back({pickGuid_, cell});
        }
        return out;
    };
    // meta 状态提示放底行左侧空档（上下结构批自右栏移来；悬停 cell 信息另有
    // 同文 tooltip）——末行固定高（-footH 预留），SameLine 防提示顶出第二行。
    // 提示按「三钮让位后剩余宽」省略截断（M7c 批④ §4 登记项：en 文案远宽于
    // zh，不截断时「替换为」右溢出模态窗；截断后悬停看全文）
    const float bw = 150.0f;
    const float sp = ImGui::GetStyle().ItemSpacing.x;
    const float rowW = bw * 3.0f + sp * 2.0f;
    const char* hint = tr("anim.pick.meta_hint");
    const float hintMax = ImGui::GetContentRegionAvail().x - rowW - sp;
    std::string shown = hint;
    const bool hintCut = ImGui::CalcTextSize(hint).x > hintMax;
    if (hintCut) {
        // 逐 UTF-8 码点收缩（尾部连续 0b10xxxxxx 为续字节）+ 省略号至塞进剩余宽
        while (!shown.empty() &&
               ImGui::CalcTextSize((shown + "…").c_str()).x > hintMax) {
            size_t end = shown.size() - 1;
            while (end > 0 && (((unsigned char)shown[end]) & 0xC0) == 0x80) --end;
            shown.resize(end);
        }
        shown += "…";
    }
    ImGui::TextDisabled("%s", shown.c_str());
    if (hintCut && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", hint);
    ImGui::SameLine();
    // 底行三钮（取消/添加/替换为）：右对齐按整行宽让位（按两钮算 = 整行右溢出窗）
    const float rightX = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - rowW;
    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), rightX));
    if (ImGui::Button(tr("common.cancel"), ImVec2(bw, 0)) ||
        (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::IsAnyItemActive())) {
        pickOpen_ = false;
        ImGui::CloseCurrentPopup();
    }
    testhooks::Stash("sheetpick.cancel", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    ImGui::SameLine();
    ImGui::BeginDisabled(cnt <= 0);
    const std::string b1 = trFmt("anim.pick.add_fmt", {std::to_string(cnt)});
    const std::string b2 = trFmt("anim.pick.replace_fmt", {std::to_string(cnt)});
    if (ImGui::Button(b1.c_str(), ImVec2(bw, 0))) {
        std::vector<assets::ClipFrame> add = buildFrames();
        // 网格与 meta 不一致（或未切片）且非 1×1 → 写 .meta + Rescan（连号块分
        // 配）→ guid 重查（Rescan 重建 entries_——sh 指针此后失效）
        const bool needMeta =
            cols * rows > 1 && (!sh->Sliced() || sh->gridCols != cols || sh->gridRows != rows ||
                                sh->cellW != cw || sh->cellH != ch);
        if (needMeta) {
            if (!db.SetGridSlice(*sh, cw, ch, cols, rows)) {
                ImGui::EndDisabled();
                ImGui::TextColored(theme::kTextError, "%s", tr("anim.pick.meta_write_failed"));
                ImGui::EndPopup();
                return;
            }
            app.RescanAssets();
        }
        edit_.frames.insert(edit_.frames.end(), add.begin(), add.end());
        dirty_ = true;
        saveMsg_.clear();
        pickOpen_ = false;
        ImGui::CloseCurrentPopup();
    }
    {
        ImGui::SameLine();
        if (ImGui::Button(b2.c_str(), ImVec2(bw, 0))) {
            edit_.frames = buildFrames();
            // M8 批⑫：整表替换 = 旧帧序失效——保守只清必然越界者（等长换皮表
            // 保事件），非等长必清的走黄字告警（SanitizeClipEvents 判据同源）。
            // 消息在尾部统一落（原尾部 clear 改为仅无告警时清）
            size_t droppedEvents = 0;
            std::string droppedMsg;
            if ((droppedEvents = assets::SanitizeClipEvents(edit_)) > 0)
                droppedMsg =
                    trFmt("anim.err.events_dropped_fmt", {std::to_string(droppedEvents)});
            const bool needMeta =
                cols * rows > 1 && (!sh->Sliced() || sh->gridCols != cols ||
                                    sh->gridRows != rows || sh->cellW != cw || sh->cellH != ch);
            if (needMeta) {
                if (!db.SetGridSlice(*sh, cw, ch, cols, rows)) {
                    ImGui::EndDisabled();
                    ImGui::TextColored(theme::kTextError, "%s", tr("anim.pick.meta_write_failed"));
                    ImGui::EndPopup();
                    return;
                }
                app.RescanAssets();
            }
            selFrame_ = -1;
            selSet_.clear();
            selAnchor_ = -1;
            dirty_ = true;
            saveMsg_ = droppedMsg; // 空 = 清（无告警路径零残留）
            saveOk_ = false;       // review：丢弃告警不得沿用上次保存的绿色着色
            pickOpen_ = false;
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::EndDisabled();
    // 越窗锁探针：替换为 = 底行最右钮，与模态窗矩形同帧登记（smoke f80 断言右缘
    // 在窗内——cnt=0 时按钮禁用但照常渲染）
    testhooks::Stash("sheetpick.win", ImGui::GetWindowPos(),
                     ImGui::GetWindowPos() + ImGui::GetWindowSize());
    testhooks::Stash("sheetpick.replace", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    ImGui::EndPopup();
}

void AnimationPanel::AppendClipFrames(EditorApp& app, uint64_t clipGuid) {
    // 读 clip 资产帧表整段追加（从 .clip 复制 / 拖 .clip 资产两入口共用）
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    AssetDatabase& db = app.Ctx().Assets();
    const AssetEntry* ce = db.FindByGuid(clipGuid);
    if (!ce || ce->missing || ce->type != AssetType::Clip) {
        saveMsg_ = tr("anim.err.clip_entry_dangling");
        saveOk_ = false;
        return;
    }
    assets::ClipData cd;
    {
        std::ifstream f(db.AbsolutePath(*ce), std::ios::binary);
        if (f) {
            std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
            cd = assets::ParseClipJson(text);
        }
        if (!cd.ok) {
            saveMsg_ = trFmt("anim.err.src_clip_parse_fmt", {cd.error});
            saveOk_ = false;
            return;
        }
    }
    for (const assets::ClipFrame& fr : cd.frames) edit_.frames.push_back(fr);
    selFrame_ = (int)edit_.frames.size() - 1;
    selSet_.clear();
    selAnchor_ = selFrame_;
    previewFrame_ = std::max(selFrame_, 0);
    dirty_ = true;
    saveMsg_.clear();
}

void AnimationPanel::DrawClipPickModal(EditorApp& app) {
    // 从 .clip 复制帧（v3.1 加帧通道）：列表弹窗（排除当前编辑目标）。边沿触发。
    // 批⑫ #21：Play 只读守卫（同 DrawEventModal——「选择 .clip」改编辑态 + 后续
    // 保存落盘）
    if (app.Ctx().Playing()) {
        clipPickOpen_ = false;
        clipPickPending_ = false;
        return;
    }
    if (!clipPickOpen_) return;
    using lemon::editor::loc::tr;
    const char* pickTitle = tr("anim.copypick.title"); // OpenPopup/BeginPopupModal 同帧同串
    if (clipPickPending_) {
        ImGui::OpenPopup(pickTitle);
        clipPickPending_ = false;
    }
    ImGui::SetNextWindowSize(ImVec2(480.0f, 400.0f), ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal(pickTitle, nullptr, ImGuiWindowFlags_NoSavedSettings)) {
        clipPickOpen_ = false;
        return;
    }
    AssetDatabase& db = app.Ctx().Assets();
    ImGui::TextDisabled("%s", tr("anim.copypick.hint"));
    ImGui::BeginChild("##cliplist", ImVec2(0, -ImGui::GetFrameHeightWithSpacing()),
                      ImGuiChildFlags_Borders);
    for (const auto& e : db.Entries()) {
        if (e.missing || e.type != AssetType::Clip || e.guid == targetGuid_) continue;
        ImGui::PushID(e.relPath.c_str());
        if (ImGui::Selectable(e.relPath.c_str())) {
            AppendClipFrames(app, e.guid);
            clipPickOpen_ = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::PopID();
    }
    ImGui::EndChild();
    if (ImGui::Button(tr("common.cancel")) ||
        (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::IsAnyItemActive())) {
        clipPickOpen_ = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

// ---------------------------------------------------- T3c 动画集工作台 ----
// 目标 = .ani 集容器（Unity AnimatorController 壳 / Godot SpriteFrames 单入口，
// 决策记录见批文件）：集存段引用（一段一 .clip，段身份 = 文件 GUID），左列段清
// 单，段编辑复用上方全部 clip 机制（targetGuid_ 指向当前段）。按名播放作用域 =
// 集成员关系（非目录约定——资源搬家/特殊组织不破语义）。

void AnimationPanel::ResetEditingState() {
    // 2026-09-27 热修②：右键"新建动画集/动画剪辑"弹出面板显示历史内容——面板
    // 对象常驻，setGuid_/targetGuid_ 残留则弹窗背后照渲染上一个集。清后走空态
    // 提示行；创建成功路径由 TryCreateClip(SetTarget)/OpenSet 重新置位。
    setGuid_ = 0;
    setLoadedGuid_ = 0;
    segGuid_ = 0;
    targetGuid_ = 0;
    segRowCache_.clear(); // 行元信息随集走——残留只会指向已删/他集的段
    // M7a 批① M23：inline 改名态随集清——此前 segEditIdx_/segEditBuf_/segFilter_
    // 跨集残留，集 B 的第 N 行命中旧 idx 时预填集 A 的名字，回车即把 B 的 .clip
    // 改名写盘（用户实测串写路径）。
    segEditIdx_ = -1;
    segEditBuf_.clear();
    segFilter_.clear();
    // M25：集面脏标随集清（新集 LoadSetFrom 会重置 setLoadedName_）
    setDirty_ = false;
    // M8 批⑫：帧事件模态随编辑态清（背景弹窗背后不得挂旧事件编辑）
    evModalOpen_ = false;
    evModalPending_ = false;
    evEditIdx_ = kEventNew;
    evErr_.clear();
    // M8 批⑬：内联新建事件态同清
    evNewOpen_ = false;
    evNewFocus_ = false;
    evNameNew_[0] = '\0';
    evNewErr_.clear();
}

void AnimationPanel::StartImageFilePick(EditorApp& app) {
    // T3-UX4 抽取（菜单项与冒烟注入共用）：多选图片 → 整图入帧
    using lemon::editor::loc::tr;
    pickFlow_ = 2;
    AssetDatabase& db = app.Ctx().Assets();
    picker_.SetQuickDirs({{tr("anim.io.quick_assets"), db.ProjectRoot() + "/Assets"}});
    picker_.OpenMulti(tr("anim.io.pick_images_title"), db.ProjectRoot() + "/Assets",
                      {".png", ".jpg", ".jpeg", ".bmp"});
}

void AnimationPanel::StartCreateSet(const std::string& relDir, const std::string& destDir) {
    ResetEditingState(); // 新建 = 从零开始，不带上一个集的显示
    setCreateOpen_ = true;
    setCreatePending_ = true; // 边沿触发（向导同款）
    setCreateDir_ = destDir.empty() ? "Assets" : destDir;
    setCreateSrc_ = relDir.empty() || relDir == "Assets" ? "" : relDir;
    setCreateWithSeg_ = !setCreateSrc_.empty();
    const size_t slash = setCreateDir_.find_last_of('/');
    setCreateName_ = setCreateDir_.empty() || setCreateDir_ == "Assets"
                         ? "player"
                         : setCreateDir_.substr(slash + 1);
    if (setCreateName_.empty()) setCreateName_ = "player";
    setErr_.clear();
}

void AnimationPanel::LoadSetFrom(const AssetDatabase& db, const AssetEntry& e) {
    setLoadedGuid_ = e.guid;
    setLoadedHash_ = e.hash;
    segRowCache_.clear(); // 换集：段行缓存全量重建（键 guid 跨集不撞，纯防陈旧）
    std::ifstream f(db.AbsolutePath(e), std::ios::binary);
    if (f) {
        std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        setEdit_ = assets::ParseAnimSetJson(text);
    } else {
        setEdit_ = assets::AnimSetData{};
        using lemon::editor::loc::trFmt;
        setEdit_.error = trFmt("anim.err.load_failed_fmt", {e.relPath});
    }
    if (setEdit_.name.empty())
        setEdit_.name = std::filesystem::path(e.relPath).stem().string();
    setLoadedName_ = setEdit_.name; // M25：集名改动判基准（Enter/失焦即存的变值探测）
    setMsg_.clear();
    // 保持动画选中：外部改档后引用还在 → 保留；没了 → v3.2 自动选首个动画
    //（双击开集即见帧——旧版回落空提示行，配合窄窗被误读成"没编辑"）
    bool keep = false;
    for (const assets::AnimSetSeg& sg : setEdit_.segments)
        if (sg.clipGuid == segGuid_) keep = true;
    if (!keep) {
        if (!setEdit_.segments.empty()) {
            segGuid_ = setEdit_.segments.front().clipGuid;
            targetGuid_ = segGuid_;
        } else {
            segGuid_ = 0;
            targetGuid_ = 0;
        }
    }
}

bool AnimationPanel::TrySaveSet(EditorApp& app, const AssetEntry& setEntry) {
    // 校验：段名非空集内唯一（运行时对重名取路径序先者——编辑器拦在写盘前）+ 段
    // 引用可解析。Rescan 会重建 entries_——调用方此后不得再用 setEntry 引用。
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    AssetDatabase& db = app.Ctx().Assets();
    if (!setEdit_.ok) {
        setMsg_ = trFmt("anim.err.save_bad_fmt", {setEdit_.error});
        setOk_ = false;
        return false;
    }
    std::unordered_set<std::string> seen;
    for (size_t i = 0; i < setEdit_.segments.size(); ++i) {
        const assets::AnimSetSeg& sg = setEdit_.segments[i];
        if (sg.name.empty()) {
            setMsg_ = trFmt("anim.set.err_empty_name_fmt", {std::to_string(i)});
            setOk_ = false;
            return false;
        }
        if (!seen.insert(sg.name).second) {
            setMsg_ = trFmt("anim.set.err_dup_name_fmt", {sg.name});
            setOk_ = false;
            return false;
        }
        const AssetEntry* c = db.FindByGuid(sg.clipGuid);
        if (!c || c->missing || c->type != AssetType::Clip) {
            setMsg_ = trFmt("anim.set.err_dangling_fmt", {sg.name});
            setOk_ = false;
            return false;
        }
    }
    const std::string json = assets::AnimSetToJson(setEdit_);
    const std::string abs = db.AbsolutePath(setEntry);
    if (json.empty()) {
        setMsg_ = trFmt("anim.err.serialize_empty_fmt", {abs});
        setOk_ = false;
        return false;
    }
    // 落盘前 roundtrip 预验（review 2026-10-02 #5，TrySave 同款防线）
    if (assets::AnimSetData back = assets::ParseAnimSetJson(json); !back.ok || back.segments != setEdit_.segments) {
        setMsg_ = tr("anim.err.roundtrip_set");
        setOk_ = false;
        return false;
    }
    if (!WriteFileAtomic(abs, json + "\n")) {
        setMsg_ = trFmt("anim.err.write_failed_fmt", {abs});
        setOk_ = false;
        return false;
    }
    app.RescanAssets();
    setOk_ = true;
    setDirty_ = false; // M25：集面脏标随保存清除（clip 面 dirty_ 由 TrySave 管）
    setMsg_ = tr("anim.set.err_saved");
    return true;
}

bool AnimationPanel::TryCreateSet(EditorApp& app, const std::string& dir,
                                  const std::string& name, std::vector<assets::AnimSetSeg> segs,
                                  std::string& err) {
    // 新建集落盘（TryCreateClip 同款口径）：名字校验 + 撞路拒 + 已删放行 + 原子
    // 写 + Rescan → OpenSet。
    AssetDatabase& db = app.Ctx().Assets();
    using lemon::editor::loc::trFmt;
    std::string why; // D7：校验硬化单源
    if (!assets::ValidateAssetName(name, &why)) {
        err = trFmt("anim.set.err_set_name_fmt", {why});
        return false;
    }
    std::string d = dir.empty() ? "Assets" : dir;
    while (d.size() > 1 && d.back() == '/') d.pop_back();
    const std::string rel = d == "Assets" ? "Assets/" + name + ".ani" : d + "/" + name + ".ani";
    if (const AssetEntry* exist = db.FindByPath(rel); exist && !exist->missing) {
        err = trFmt("anim.err.exists_fmt", {rel});
        return false;
    }
    assets::AnimSetData sd;
    sd.ok = true;
    sd.name = name;
    sd.segments = std::move(segs);
    const std::string abs = db.ProjectRoot() + "/" + rel;
    if (!WriteFileAtomic(abs, assets::AnimSetToJson(sd) + "\n")) {
        err = trFmt("anim.err.write_plain_fmt", {abs});
        return false;
    }
    app.RescanAssets();
    // 热修③（2026-09-27 用户实测：创建后面板空态无入口）：落盘成功却查无此档
    // = 内部不一致。旧版静默跳过 OpenSet 仍返回 true → 模态正常关闭、setGuid_
    // 未置位 → 面板空态且无任何入口。宁可红字留模态（文件已在盘上，重试会报
    // "已存在"——那本身就是需要人看的异常态）。
    const AssetEntry* ne = db.FindByPath(rel);
    if (!ne || ne->missing) {
        err = trFmt("anim.set.err_rescan_missing_fmt", {rel});
        return false;
    }
    OpenSet(ne->guid);
    return true;
}

const AnimationPanel::SegRowInfo& AnimationPanel::LoadSegRow(EditorApp& app,
                                                             const AssetEntry& clip) {
    // 命中判据 = 段文件内容哈希（Rescan 每次重算）——面板保存/外部改动自动失效，
    // 未变时零 IO（一集几十段 × 每帧，解析开销只在变更帧付一次）
    SegRowInfo& r = segRowCache_[clip.guid];
    if (r.hash != 0 && r.hash == clip.hash) return r;
    r = SegRowInfo{};
    r.hash = clip.hash;
    std::ifstream f(app.Ctx().Assets().AbsolutePath(clip), std::ios::binary);
    if (!f) return r;
    std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (assets::ClipData c = assets::ParseClipJson(text); c.ok) {
        r.ok = true;
        r.frames = (int)c.frames.size();
        r.fps = c.fps > 0.0f ? c.fps : 8.0f;
        if (!c.frames.empty()) r.first = c.frames.front();
    }
    return r;
}

void AnimationPanel::DrawSegRowThumb(EditorApp& app, const AssetEntry* sheet, uint32_t cell,
                                     float posX, float posY, float edge) {
    // drawlist 直染（不走 ImGui::Image）：Image 也是 item，盖在 Selectable 上会抢
    // HoveredId——左列双击改名/右键菜单的 IsItemHovered 判定就断了（胶片带同款
    // 结论：交互件 + 覆盖内容 = 内容必须走 drawlist）
    const ImVec2 pos{posX, posY};
    void* tex = nullptr;
    ImVec2 uv0, uv1;
    float aspect = 1.0f;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (CellImageParams(app, sheet, cell, tex, uv0, uv1, aspect)) {
        // 等比缩进 edge 框（长边贴边、短边居中）——竖长帧不撑破行高
        float w = edge, h = edge * aspect;
        if (h > edge) {
            w = edge / aspect;
            h = edge;
        }
        const ImVec2 c{pos.x + edge * 0.5f, pos.y + edge * 0.5f};
        dl->AddImage(tex, ImVec2(c.x - w * 0.5f, c.y - h * 0.5f),
                     ImVec2(c.x + w * 0.5f, c.y + h * 0.5f), uv0, uv1);
        return;
    }
    // 占位灰框（悬空/坏档/未导入——具体原因在名字后缀与元信息行）
    dl->AddRectFilled(pos, ImVec2(pos.x + edge, pos.y + edge),
                      ImGui::ColorConvertFloat4ToU32(theme::kThumbPlaceholderBg),
                      4.0f);
}

int AnimationPanel::SegRowFramesForTest(size_t idx) const {
    // 缓存由左列绘制侧填充——返回 -1 即"没画过/没解析"，冒烟据此断言左列真的
    // 走到了行渲染（比探针坐标更贴语义：帧数来自 .clip 解析结果）
    if (idx >= setEdit_.segments.size()) return -1;
    const auto it = segRowCache_.find(setEdit_.segments[idx].clipGuid);
    if (it == segRowCache_.end() || it->second.hash == 0) return -1;
    return it->second.frames;
}

void AnimationPanel::DrawLeftColumn(EditorApp& app, float width, float height,
                                    bool sameLineAfter) {
    // v3.2 左列（Godot Animations 列，图标工具条）：集名行（保存 = 右区「保存」
    // 统一落盘）+ 图标行（新建/改名/复制/移除——Delete 图标 = 移除出集，删文件
    // 留右键菜单）+ 搜索 + 动画清单（双击/右键 inline 改名 + 右键菜单）+ 底部
    // inline 新建输入（Enter 建 animation 后保持开 = 连续建）。width/height <0 =
    // 该向填满（宽窗竖列 / 窄窗顶部横条）。内部操作可能 Rescan 重建 entries_——
    // 全程只持 guid，操作后重查。
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    AssetDatabase& db = app.Ctx().Assets();
    const uint64_t setGuid = setGuid_;
    const bool ro = app.Ctx().Playing();
    ImGui::BeginChild("##setlist", ImVec2(width, height), ImGuiChildFlags_Borders);

    // M15 批⑩b：集名小标题（13px，dim）
    {
        av::SecondaryFontScope sfs;
        ImGui::TextColored(theme::kTextDim, "%s", tr("anim.set.header"));
    }

    // 集名（窄输入；动画 = 一段一 .clip，集存引用）。M7a 批① D6：Play 中只读
    //（BeginDisabled 包输入本体）；M25：Enter/失焦且值变 → 立即落盘——集名是
    // 集面唯一"滞留内存"的改动（结构性操作都即时存），即存后无提示丢失窗口
    // 只剩打字中的一瞬（外部重载竞争，登记可接受）。
    {
        // M15 批⑩b：集名行前置 16px 类型图标（垂直居中于控件行；输入框仍 -1 填满右缘）
        const ImVec2 iconPos = ImGui::GetCursorScreenPos();
        constexpr float iconSz = 16.0f;
        ImGui::SetCursorScreenPos(
            ImVec2(iconPos.x, iconPos.y + (ImGui::GetFrameHeight() - iconSz) * 0.5f));
        ui::DrawIcon(app, IconKind::AssetAnimSet, ImVec2(iconSz, iconSz), theme::kTextDim);
        ImGui::SameLine();
        ImGui::SetCursorScreenPos(ImVec2(ImGui::GetCursorScreenPos().x, iconPos.y));
    }
    ImGui::SetNextItemWidth(-1.0f);
    if (ro) ImGui::BeginDisabled();
    const bool setNameEnter = ImGui::InputTextWithHint(
        "##setname", tr("anim.set.name"), &setEdit_.name, ImGuiInputTextFlags_EnterReturnsTrue);
    if (ro) ImGui::EndDisabled();
    if (setEdit_.name != setLoadedName_) setDirty_ = true; // 打字中即置脏
    // 触发判据用「名字相对基准变了」而非 setDirty_——后者也被结构性操作置位，
    // 失焦重触发会替别的失败路径意外重存；名字差值才是本输入的责任面
    if ((setNameEnter || ImGui::IsItemDeactivated()) && setEdit_.name != setLoadedName_) {
        if (AssetEntry* se = db.FindByGuid(setGuid); se && TrySaveSet(app, *se))
            setLoadedName_ = setEdit_.name; // 成功才推进基准（失败保持差值 = 可重试）
    }

    // 图标工具条（作用于当前选中动画；v3.1 文字按钮 → 图标，Godot 同款密度）
    int selIdx = -1;
    for (size_t i = 0; i < setEdit_.segments.size(); ++i)
        if (setEdit_.segments[i].clipGuid == segGuid_) selIdx = (int)i;
    if (ro) ImGui::BeginDisabled();
    if (ui::IconButton(app, IconKind::Add, "##segadd", false)) { // 只输入名字，帧回右区加
        segNewActive_ = true;
        segNewFocus_ = true;
        segNewName_.clear();
        setErr_.clear();
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", tr("anim.set.new_anim_tooltip"));
    ImGui::SameLine();
    if (selIdx < 0) ImGui::BeginDisabled();
    if (ui::IconButton(app, IconKind::Rename, "##segren", false)) {
        segEditIdx_ = selIdx;
        segEditBuf_ = setEdit_.segments[(size_t)selIdx].name;
        segEditFocus_ = true;
        setErr_.clear();
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("anim.set.rename_tooltip"));
    if (selIdx < 0) ImGui::EndDisabled();
    ImGui::SameLine();
    if (selIdx < 0) ImGui::BeginDisabled();
    if (ui::IconButton(app, IconKind::Duplicate, "##segdup", false))
        DuplicateSegment(app, (size_t)selIdx);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("anim.set.duplicate_tooltip"));
    if (selIdx < 0) ImGui::EndDisabled();
    ImGui::SameLine();
    if (selIdx < 0) ImGui::BeginDisabled();
    if (ui::IconButton(app, IconKind::Delete, "##segrem", false))
        RemoveSegmentAt(app, (size_t)selIdx); // M24：失败回滚收口在助手内
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", tr("anim.set.remove_tooltip"));
    if (selIdx < 0) ImGui::EndDisabled();
    if (ro) ImGui::EndDisabled();
    // M15 批⑩b：工具条行右端「N 段」计数（13px，右对齐内容右缘）
    {
        av::SecondaryFontScope sfs;
        const std::string cnt =
            trFmt("anim.set.count_fmt", {std::to_string(setEdit_.segments.size())});
        const float tw = ImGui::CalcTextSize(cnt.c_str()).x;
        ImGui::SameLine();
        const float rowY = ImGui::GetCursorPosY();
        const float right = ImGui::GetWindowContentRegionMax().x;
        ImGui::SetCursorPos(ImVec2(std::max(right - tw, ImGui::GetCursorPosX()), rowY + 3.0f));
        ImGui::TextColored(theme::kTextDim, "%s", cnt.c_str());
    }

    // 搜索（大小写不敏感子串；建段时自动清——新动画要立刻可见）
    const auto nameContains = [](const std::string& hay, const std::string& needle) {
        if (needle.empty()) return true;
        const auto lo = [](unsigned char c) { return (char)std::tolower(c); };
        std::string h = hay, nd = needle;
        std::transform(h.begin(), h.end(), h.begin(), lo);
        std::transform(nd.begin(), nd.end(), nd.begin(), lo);
        return h.find(nd) != std::string::npos;
    };
    {
        // M15 批⑩b：搜索框前置 16px 图标（同集名行；提示文字与 ID 不变）
        const ImVec2 iconPos = ImGui::GetCursorScreenPos();
        constexpr float iconSz = 16.0f;
        ImGui::SetCursorScreenPos(
            ImVec2(iconPos.x, iconPos.y + (ImGui::GetFrameHeight() - iconSz) * 0.5f));
        ui::DrawIcon(app, IconKind::Search, ImVec2(iconSz, iconSz), theme::kTextDim);
        ImGui::SameLine();
        ImGui::SetCursorScreenPos(ImVec2(ImGui::GetCursorScreenPos().x, iconPos.y));
    }
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##segfilter", tr("anim.set.search_hint"), &segFilter_);

    // 段清单（inline 改名行 / Selectable + 右键菜单）
    for (size_t i = 0; i < setEdit_.segments.size(); ++i) {
        const assets::AnimSetSeg& sg = setEdit_.segments[i];
        if (!nameContains(sg.name, segFilter_)) continue;
        ImGui::PushID((int)i);
        const AssetEntry* c = db.FindByGuid(sg.clipGuid);
        const bool dangling = !c || c->missing || c->type != AssetType::Clip;
        const std::string lab =
            sg.name + (dangling ? tr("anim.set.row_dangling_suffix") : "");
        if (segEditIdx_ == (int)i) {
            // inline 改名（Hierarchy 同款：Enter 提交 / Esc 取消；提交校验在
            // CommitSegRename——失败保持输入开改完再 Enter）
            if (segEditFocus_) {
                ImGui::SetKeyboardFocusHere();
                segEditFocus_ = false;
            }
            ImGui::SetNextItemWidth(-14.0f);
            if (ImGui::InputText("##segrename", &segEditBuf_,
                                 ImGuiInputTextFlags_EnterReturnsTrue |
                                     ImGuiInputTextFlags_AutoSelectAll))
                CommitSegRename(app, (int)i);
            if (ImGui::IsItemActive() && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
                segEditIdx_ = -1;
                setErr_.clear();
            }
        } else {
            // 三图优化点①：行 = 首帧小图 + 名 + 帧数/时长元信息（纯名字行要逐个
            // 点开才知道内容——参考 Godot Animations 列带缩略图的可读性）。行交互
            // 归 Selectable（点选/双击改名/右键菜单），内容 drawlist 直染——Image/
            // Text 都是 item，盖上去会抢 HoveredId 断双击与右键。元信息读已存盘
            // 内容：保存触发 Rescan → 内容哈希变 → 下帧自动重读（编辑中未保存的
            // 改动不反映，与 Godot 口径一致）。
            const SegRowInfo* ri = nullptr;
            if (!dangling) ri = &LoadSegRow(app, *c);
            // M15 批⑩b：行几何对齐原型——行 44 / 缩略图 32 / 文字 x = 行左 + 46
            constexpr float rowH = 44.0f;
            constexpr float thumb = 32.0f;
            const bool rowSel = segGuid_ == sg.clipGuid;
            // 底色自绘（盖掉 Selectable 的方角高亮）：Header 三态置透明
            ImGui::PushStyleColor(ImGuiCol_Header, theme::kTransparent);
            ImGui::PushStyleColor(ImGuiCol_HeaderHovered, theme::kTransparent);
            ImGui::PushStyleColor(ImGuiCol_HeaderActive, theme::kTransparent);
            const bool rowClicked =
                ImGui::Selectable("##segrow", rowSel, 0, ImVec2(0.0f, rowH));
            ImGui::PopStyleColor(3);
            if (rowClicked) {
                segGuid_ = sg.clipGuid;
                targetGuid_ = sg.clipGuid; // 右区复用 clip 编辑机制
            }
            const bool rowHovered = ImGui::IsItemHovered();
            if (!ro && rowHovered &&
                ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) { // D6：双击入口守卫
                segEditIdx_ = (int)i; // 双击 = inline 改名
                segEditBuf_ = sg.name;
                segEditFocus_ = true;
                setErr_.clear();
            }
            const ImVec2 p0 = ImGui::GetItemRectMin();
            const ImVec2 p1 = ImGui::GetItemRectMax();
            ImDrawList* dl = ImGui::GetWindowDrawList();
            // M15 批⑩b：行底——选中 = kSelectRow 圆角 3 + 2px kAccent 左条；
            // 未选中悬停 = kBgHover 圆角 3
            if (rowSel) {
                dl->AddRectFilled(p0, p1, ImGui::GetColorU32(theme::kSelectRow), 3.0f);
                dl->AddRectFilled(p0, ImVec2(p0.x + 2.0f, p1.y),
                                  ImGui::GetColorU32(theme::kAccent), 1.0f);
            } else if (rowHovered) {
                dl->AddRectFilled(p0, p1, ImGui::GetColorU32(theme::kBgHover), 3.0f);
            }
            const float textX = p0.x + 46.0f;
            const bool hasFirst = ri && ri->ok && ri->frames > 0;
            DrawSegRowThumb(app, hasFirst ? db.FindByGuid(ri->first.sheetGuid) : nullptr,
                            hasFirst ? ri->first.cell : 0, p0.x + 6.0f,
                            p0.y + (rowH - thumb) * 0.5f, thumb);
            dl->AddText(ImVec2(textX, p0.y + 2.0f), ImGui::GetColorU32(ImGuiCol_Text), lab.c_str());
            std::string meta;
            if (dangling)
                meta = tr("anim.set.row_missing");
            else if (!ri->ok)
                meta = tr("anim.set.row_corrupt");
            else if (ri->frames == 0)
                meta = tr("anim.set.row_no_frames");
            else {
                char secs[16];
                std::snprintf(secs, sizeof(secs), "%.2f", (float)ri->frames / ri->fps);
                meta = trFmt("anim.set.row_meta_fmt", {std::to_string(ri->frames), secs});
            }
            { // M15 批⑩b：元信息 13px（悬空行红字）
                av::SecondaryFontScope sfs;
                dl->AddText(ImVec2(textX, p0.y + 24.0f),
                            ImGui::GetColorU32(dangling ? theme::kTextError : theme::kTextDim),
                            meta.c_str());
            }
            // M15 批⑩b：选中行且集脏 → 行右缘 −10 画 kTextWarn 脏点
            if (rowSel && setDirty_)
                dl->AddCircleFilled(ImVec2(p1.x - 10.0f, p0.y + rowH * 0.5f), 3.0f,
                                    ImGui::GetColorU32(theme::kTextWarn));
            if (ImGui::BeginPopupContextItem("##segctx")) {
                if (ro) ImGui::BeginDisabled();
                // M15 批⑩b：菜单行内图标（从集移除 = 就近的 Close 字形；无 Detach 枚）
                if (ui::MenuItemIcon(app, IconKind::Rename, tr("anim.set.ctx_rename"))) {
                    segEditIdx_ = (int)i;
                    segEditBuf_ = sg.name;
                    segEditFocus_ = true;
                    setErr_.clear();
                }
                if (ui::MenuItemIcon(app, IconKind::Detach, tr("anim.set.ctx_remove")))
                    RemoveSegmentAt(app, i); // M24：失败回滚收口在助手内
                if (ui::MenuItemIcon(app, IconKind::Delete, tr("anim.set.ctx_delete_file")))
                    DeleteSegmentFile(app, i); // M24 重排：先存集后删文件
                if (ro) ImGui::EndDisabled();
                ImGui::EndPopup();
            }
        }
        ImGui::PopID();
    }
    if (setEdit_.segments.empty()) ImGui::TextDisabled("%s", tr("anim.set.empty"));

    // inline 新建输入（底部）：Enter = QuickCreateSegment（成功后输入保持开）
    if (segNewActive_) {
        ImGui::Separator();
        if (segNewFocus_) {
            ImGui::SetKeyboardFocusHere();
            segNewFocus_ = false;
        }
        ImGui::SetNextItemWidth(-30.0f);
        if (ImGui::InputText("##segnew", &segNewName_, ImGuiInputTextFlags_EnterReturnsTrue))
            QuickCreateSegment(app);
        if (ImGui::IsItemActive() && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            segNewActive_ = false;
            setErr_.clear();
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("×##segnewx")) {
            segNewActive_ = false;
            setErr_.clear();
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("anim.set.collapse_new"));
    }
    // 底部状态行按右缘折行（2026-10-12 用户实测：「已存在：Assets/…」在 230px
    // 左列单行渲染，路径后半被子窗口右缘裁掉看不见）——折行后纵向滚动可及全文。
    if (!setErr_.empty() || !setMsg_.empty()) ImGui::PushTextWrapPos(0.0f);
    if (!setErr_.empty())
        ImGui::TextColored(theme::kTextError, "%s", setErr_.c_str());
    else if (!setMsg_.empty())
        ImGui::TextColored(setOk_ ? theme::kTextOk : theme::kTextError, "%s", setMsg_.c_str());
    // M15 批⑩：脚注键退役（文案归用户手册）——无状态时不画占位
    if (!setErr_.empty() || !setMsg_.empty()) ImGui::PopTextWrapPos();
    ImGui::EndChild();
    if (sameLineAfter) ImGui::SameLine(); // 宽窗并排；窄窗堆叠 = 不回行
}

void AnimationPanel::QuickCreateSegment(EditorApp& app) {
    // v3 建段 = 只输入名字：空 .clip 落盘（TryCreateClip 不要求 ≥1 帧——保存侧
    // 才校验）+ 入集 + 选中；输入保持开、名清空 = 连续建段。fps/循环用默认，
    // 在右区工具条随手改（旧版大表单把参数+选图前置 = 割离操作的主痛点）。
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    if (app.Ctx().Playing()) { // D6 commit 双判（＋按钮已随工具条禁用）
        setErr_ = tr("anim.set.play_ro_create");
        segNewActive_ = false;
        return;
    }
    AssetDatabase& db = app.Ctx().Assets();
    std::string name = segNewName_;
    while (!name.empty() && (name.front() == ' ' || name.front() == '\t'))
        name.erase(name.begin());
    while (!name.empty() && (name.back() == ' ' || name.back() == '\t')) name.pop_back();
    std::string why; // D7：校验硬化单源（旧校验只拦空/路径段/..）
    if (!assets::ValidateAssetName(name, &why)) {
        setErr_ = trFmt("anim.err.name_invalid_fmt", {why});
        return;
    }
    for (const assets::AnimSetSeg& sg : setEdit_.segments)
        if (sg.name == name) {
            setErr_ = trFmt("anim.set.dup_name_fmt", {name});
            return;
        }
    const AssetEntry* se = db.FindByGuid(setGuid_);
    if (!se) {
        setErr_ = tr("anim.set.entry_missing");
        return;
    }
    // 「从集移除」后同名重建（2026-10-12 用户实测：垃圾桶图标移除 run 后重建被
    // "已存在"红字拦死——移除保文件，重建却撞自己留下的文件）：目标位已有本集
    // 子文件夹里的合法 .clip 且未被本集引用 → 不新建文件，把既有段重新入集
    //（不覆盖盘上内容，旧帧随引用回来，绿字告知）。其余撞名
    //（非 clip 坏档/极端同名异态）仍走 TryCreateClip 红字拒，防静默覆盖。
    const std::string wantRel = SetClipDir(*se) + "/" + name + ".clip";
    if (const AssetEntry* leftover = db.FindByPath(wantRel);
        leftover && !leftover->missing && leftover->type == AssetType::Clip) {
        bool inSet = false;
        for (const assets::AnimSetSeg& sg : setEdit_.segments)
            if (sg.clipGuid == leftover->guid) inSet = true;
        if (!inSet) {
            const uint64_t adoptGuid = leftover->guid;
            setEdit_.segments.push_back({name, adoptGuid});
            setDirty_ = true;
            if (AssetEntry* se2 = db.FindByGuid(setGuid_); se2 && TrySaveSet(app, *se2)) {
                segGuid_ = adoptGuid;
                SetTarget(adoptGuid);
                selFrame_ = -1; // 重建段选中态口径与新建路径一致
                selSet_.clear();
                selAnchor_ = -1;
                previewFrame_ = 0;
                previewing_ = false;
                segNewName_.clear(); // 输入保持开 = 连续建段（同新建）
                segNewFocus_ = true;
                segFilter_.clear();
                setErr_.clear();
                setMsg_ = trFmt("anim.set.adopted_fmt", {wantRel});
                return;
            }
            // 集保存失败回滚（新建路径同款口径）：文件未动 = 行可无损撤回
            setEdit_.segments.pop_back();
            setErr_ = trFmt("anim.set.err_created_save_fmt",
                            {setMsg_.size() > 1
                                 ? setMsg_.substr(setMsg_.find(' ') + 1)
                                 : std::string(tr("anim.err.write_short"))});
            return;
        }
    }
    assets::ClipData cd;
    cd.ok = true;
    cd.name = name;
    cd.fps = 8.0f;
    cd.loopMode = 1;
    std::string err;
    if (!TryCreateClip(app, cd, SetClipDir(*se), err)) {
        setErr_ = err; // 集文件夹内撞名/写盘失败（跨集同名由子文件夹隔离）
        return;
    }
    // TryCreateClip 已 Rescan + SetTarget(新段)——集条目重查
    const uint64_t newSeg = targetGuid_;
    if (AssetEntry* se2 = db.FindByGuid(setGuid_)) {
        setEdit_.segments.push_back({name, newSeg});
        setDirty_ = true;
        if (TrySaveSet(app, *se2)) {
            segGuid_ = newSeg;
            selFrame_ = -1; // 新段空帧——清旧段选中态
            selSet_.clear();
            selAnchor_ = -1;
            previewFrame_ = 0;
            previewing_ = false;
            segNewName_.clear(); // 输入保持开 = 连续建段
            segNewFocus_ = true;
            segFilter_.clear(); // 新段要立刻可见
            setErr_.clear();
        } else {
            // M24：集保存失败回滚已 push 的段行（.clip 文件保留——它是合法独立
            // 资产，浏览器可删；集档不收 = 下次重载不见，状态一致）
            setEdit_.segments.pop_back();
            setErr_ = trFmt("anim.set.err_created_save_fmt",
                            {setMsg_.size() > 1
                                 ? setMsg_.substr(setMsg_.find(' ') + 1)
                                 : std::string(tr("anim.err.write_short"))});
        }
    } else {
        setErr_ = tr("anim.set.entry_missing");
    }
}

// ---- M7a 批① M24：集面结构性操作收口------------------------------------------
// 此前六处 TrySaveSet 返回值被吞：行已抹/文件已删而 .ani 落盘失败 = 盘上
// 集与编辑态分叉（报告 M24 的"最重路径"= 先删文件后存集，失败即悬空引用）。
// 统一语义：内存先改 → TrySaveSet → 失败回滚内存态 + 红字；不可逆步（删文件）
// 排最后且仅在集保存成功后做。
void AnimationPanel::RemoveSegmentAt(EditorApp& app, size_t i) {
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    AssetDatabase& db = app.Ctx().Assets();
    if (i >= setEdit_.segments.size()) return;
    const uint64_t setGuid = setGuid_;
    const assets::AnimSetSeg removed = setEdit_.segments[i]; // 拷值——erase 后原引用失效
    setEdit_.segments.erase(setEdit_.segments.begin() + (long)i);
    if (segEditIdx_ == (int)i) segEditIdx_ = -1;
    else if (segEditIdx_ > (int)i) --segEditIdx_;
    if (segGuid_ == removed.clipGuid) { // 选中动画已移除 → 右区回落提示行
        segGuid_ = 0;
        targetGuid_ = 0;
    }
    setDirty_ = true; // M25：集面改动置脏（成功保存在 TrySaveSet 内清除）
    AssetEntry* se = db.FindByGuid(setGuid);
    if (se && TrySaveSet(app, *se)) {
        setErr_.clear();
        return;
    }
    // 回滚：文件未动 = 行可无损插回原位。取因只在 TrySaveSet 真跑过时读 setMsg_
    //（se 缺席时它是上一操作的陈旧消息）
    const std::string reason =
        se ? (setMsg_.size() > 1 ? setMsg_.substr(setMsg_.find(' ') + 1)
                                 : std::string(tr("anim.err.write_short")))
           : std::string(tr("anim.set.entry_missing"));
    setEdit_.segments.insert(setEdit_.segments.begin() + (long)i, removed);
    segEditIdx_ = -1; // 索引修回易错，直接收起 inline 改名（保守复位）
    setErr_ = trFmt("anim.set.err_remove_rollback_fmt", {reason});
}

void AnimationPanel::DeleteSegmentFile(EditorApp& app, size_t i) {
    // M24 重排：先从集面移除并存盘（引用面先断），成功后才删文件。旧序 =
    // db.Remove 先删盘上 .clip → TrySaveSet 失败被吞 → .ani 仍列已删 clip
    //（下次重载才以"（悬空）"暴露，且无回滚）。
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    AssetDatabase& db = app.Ctx().Assets();
    if (i >= setEdit_.segments.size()) return;
    const uint64_t setGuid = setGuid_;
    const assets::AnimSetSeg removed = setEdit_.segments[i]; // 拷值（旧代码 erase 后读 sg = UB）
    setEdit_.segments.erase(setEdit_.segments.begin() + (long)i);
    if (segEditIdx_ == (int)i) segEditIdx_ = -1;
    else if (segEditIdx_ > (int)i) --segEditIdx_;
    if (segGuid_ == removed.clipGuid) {
        segGuid_ = 0;
        targetGuid_ = 0;
    }
    setDirty_ = true;
    AssetEntry* se = db.FindByGuid(setGuid);
    if (se && TrySaveSet(app, *se)) {
        // TrySaveSet 内已 Rescan——条目重查后才动不可逆步
        if (AssetEntry* ce = db.FindByGuid(removed.clipGuid)) db.Remove(*ce);
        setErr_.clear();
        return;
    }
    const std::string reason =
        se ? (setMsg_.size() > 1 ? setMsg_.substr(setMsg_.find(' ') + 1)
                                 : std::string(tr("anim.err.write_short")))
           : std::string(tr("anim.set.entry_missing"));
    setEdit_.segments.insert(setEdit_.segments.begin() + (long)i, removed);
    segEditIdx_ = -1;
    setErr_ = trFmt("anim.set.err_delete_kept_fmt", {reason});
}

void AnimationPanel::CommitSegRename(EditorApp& app, int idx) {
    // inline 改名提交：校验（合法/集内唯一）→ db.Rename 段文件 → 集段名同步 →
    // TrySaveSet。失败保持输入开（setErr_ 提示，改完再 Enter）。Rename 原位改 +
    // 排序——此后只用 guid。
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    if (app.Ctx().Playing()) { // D6 commit 双判（入口三处已禁，此处防注入/竞态）
        setErr_ = tr("anim.set.play_ro_rename");
        segEditIdx_ = -1;
        return;
    }
    AssetDatabase& db = app.Ctx().Assets();
    const std::string& name = segEditBuf_;
    std::string why; // D7：校验硬化单源（拒引号/控制字符/超长——旧校验只拦路径段）
    if (!assets::ValidateAssetName(name, &why)) {
        setErr_ = trFmt("anim.err.name_invalid_fmt", {why});
        return;
    }
    if (idx < 0 || idx >= (int)setEdit_.segments.size()) {
        segEditIdx_ = -1;
        return;
    }
    for (size_t k = 0; k < setEdit_.segments.size(); ++k)
        if (k != (size_t)idx && setEdit_.segments[k].name == name) {
            setErr_ = trFmt("anim.set.dup_name_fmt", {name});
            return;
        }
    const uint64_t clipGuid = setEdit_.segments[(size_t)idx].clipGuid;
    if (const AssetEntry* ce = db.FindByGuid(clipGuid)) {
        // v3.3：改名目标 = 集子文件夹（跨集同名隔离；源在旧位置也一并归位）
        const std::string oldRel = ce->relPath; // Rename 会改条目——先存回滚路径
        std::string newRel;
        if (const AssetEntry* se = db.FindByGuid(setGuid_))
            newRel = SetClipDir(*se) + "/" + name + ".clip";
        else {
            const std::string dir = ce->Dir();
            newRel = (dir.empty() ? "Assets" : dir) + "/" + name + ".clip";
        }
        if (AssetEntry* ceMut = db.FindByGuid(clipGuid); db.Rename(*ceMut, newRel)) {
            setDirty_ = true;
            AssetEntry* se = db.FindByGuid(setGuid_);
            if (se && TrySaveSet(app, *se)) {
                setEdit_.segments[(size_t)idx].name = name; // M24：集保存成功才同步段名
                segEditIdx_ = -1;
                setErr_.clear();
                return;
            }
            // 取因只在 TrySaveSet 真跑过时读 setMsg_（se 缺席时它是陈旧消息）
            const std::string reason =
                se ? (setMsg_.size() > 1 ? setMsg_.substr(setMsg_.find(' ') + 1)
                                         : std::string(tr("anim.err.write_short")))
                   : std::string(tr("anim.set.entry_missing"));
            // M24：集保存失败回滚——文件名改回 + 段名未动 + 输入保持开
            if (AssetEntry* ce2 = db.FindByGuid(clipGuid);
                ce2 && db.Rename(*ce2, oldRel)) {
                setErr_ = trFmt("anim.set.err_rename_rollback_fmt", {reason});
            } else {
                setErr_ = trFmt("anim.set.err_rename_diverged_fmt", {newRel});
            }
        } else {
            setErr_ = tr("anim.set.err_rename_failed");
        }
    } else {
        setErr_ = tr("anim.set.err_seg_entry_missing");
    }
}

void AnimationPanel::DuplicateSegment(EditorApp& app, size_t idx) {
    // 复制段：读源 .clip → 撞名后缀 -copy/-2.. 落盘 → 入集 + 选中（相似动作
    // atk/atk2 的量产通道——Godot duplicate 同款）
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    if (app.Ctx().Playing()) { // D6 commit 双判（工具条按钮已随 ro 禁用）
        setErr_ = tr("anim.set.play_ro_duplicate");
        return;
    }
    AssetDatabase& db = app.Ctx().Assets();
    if (idx >= setEdit_.segments.size()) return;
    const assets::AnimSetSeg& src = setEdit_.segments[idx];
    const AssetEntry* ce = db.FindByGuid(src.clipGuid);
    if (!ce || ce->missing || ce->type != AssetType::Clip) {
        setErr_ = tr("anim.set.err_src_dangling");
        return;
    }
    assets::ClipData cd;
    {
        std::ifstream f(db.AbsolutePath(*ce), std::ios::binary);
        if (f) {
            std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
            cd = assets::ParseClipJson(text);
        }
        if (!cd.ok) {
            setErr_ = trFmt("anim.set.err_src_parse_fmt", {cd.error});
            return;
        }
    }
    // 撞名探测：集内段名唯一 + 集子文件夹内不撞路（v3.3 落位；TryCreateClip 同款口径）
    const AssetEntry* se = db.FindByGuid(setGuid_);
    if (!se) {
        setErr_ = tr("anim.set.entry_missing");
        return;
    }
    const std::string clipDir = SetClipDir(*se);
    const auto relOf = [](std::string dir, const std::string& n) {
        if (dir.empty()) dir = "Assets";
        while (dir.size() > 1 && dir.back() == '/') dir.pop_back();
        return dir == "Assets" ? "Assets/" + n + ".clip" : dir + "/" + n + ".clip";
    };
    std::string name = src.name + "-copy";
    for (int n = 2; n < 1000; ++n) {
        bool clash = false;
        for (const assets::AnimSetSeg& sg : setEdit_.segments)
            if (sg.name == name) clash = true;
        if (const AssetEntry* ex = db.FindByPath(relOf(clipDir, name)); ex && !ex->missing)
            clash = true;
        std::error_code ecx;
        if (std::filesystem::exists(db.ProjectRoot() + "/" + relOf(clipDir, name), ecx))
            clash = true; // 磁盘孤儿同拒
        if (!clash) break;
        name = src.name + "-" + std::to_string(n);
    }
    cd.name = name;
    std::string err;
    if (!TryCreateClip(app, cd, clipDir, err)) {
        setErr_ = err;
        return;
    }
    const uint64_t newSeg = targetGuid_;
    if (AssetEntry* se2 = db.FindByGuid(setGuid_)) {
        setEdit_.segments.push_back({name, newSeg});
        setDirty_ = true;
        if (TrySaveSet(app, *se2)) {
            segGuid_ = newSeg;
            segFilter_.clear();
            setErr_.clear();
        } else {
            // M24：集保存失败回滚段行（副本文件保留——合法独立资产，同 QuickCreate）
            setEdit_.segments.pop_back();
            setErr_ = trFmt("anim.set.err_copied_save_fmt",
                            {setMsg_.size() > 1
                                 ? setMsg_.substr(setMsg_.find(' ') + 1)
                                 : std::string(tr("anim.err.write_short"))});
        }
    }
}

void AnimationPanel::DrawSetModals(EditorApp& app) {
    // 新建集模态。**边沿触发**（T3b 修正批：每帧 OpenPopup 破坏弹窗栈序）；
    // Begin 失败 = 复位僵尸开态。Rescan 后条目引用失效——全程只用 guid。
    //（v3：段重命名改左列 inline 输入——弹窗只留新建集。）
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    AssetDatabase& db = app.Ctx().Assets();

    // 批⑫ #21：Play 只读守卫（同 DrawEventModal——「创建」写 .clip + .ani 落盘）
    if (app.Ctx().Playing()) {
        setCreateOpen_ = false;
        setCreatePending_ = false;
        return;
    }

    if (setCreateOpen_) {
        testhooks::Stash("animset.queued", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
        const char* createTitle = tr("anim.set.create_title"); // OpenPopup/BeginPopupModal 同帧同串
        if (setCreatePending_) {
            ImGui::OpenPopup(createTitle);
            setCreatePending_ = false;
        }
        ImGui::SetNextWindowSize(ImVec2(480.0f, 0.0f), ImGuiCond_Appearing);
        if (!ImGui::BeginPopupModal(createTitle, nullptr, ImGuiWindowFlags_NoSavedSettings)) {
            // 外力关 ≠ 弃单（2026-09-27 热修③，用户实测：右键新建动画集开面板同瞬
            // 排队，首开窗口停靠换代把弹窗一帧杀掉 → 空面板无入口）。用户侧关闭
            //（创建/取消/Escape）都先行清 setCreateOpen_，落到这里的失败必是外力
            //——重排队下帧重开，而非复位弃单。
            setCreatePending_ = true;
        } else {
            ImGui::InputText(tr("anim.set.name"), &setCreateName_);
            ImGui::TextDisabled("%s", trFmt("anim.set.dest_fmt", {setCreateDir_}).c_str());
            if (!setCreateSrc_.empty()) {
                size_t n = 0;
                for (const AssetEntry* e : db.EntriesInDir(setCreateSrc_))
                    if (e->type == AssetType::Sprite && !e->missing) ++n;
                ImGui::Checkbox(tr("anim.set.first_seg_check"), &setCreateWithSeg_);
                ImGui::SameLine();
                ImGui::TextDisabled("%s",
                                    trFmt("anim.set.src_count_fmt",
                                          {setCreateSrc_, std::to_string(n)})
                                        .c_str());
            }
            if (!setErr_.empty()) { // 长路径折行（写盘失败带绝对路径，480 宽模态也放不下）
                ImGui::PushTextWrapPos(0.0f);
                ImGui::TextColored(theme::kTextError, "%s", setErr_.c_str());
                ImGui::PopTextWrapPos();
            }
            if (ImGui::Button(tr("anim.create.button"), ImVec2(120, 0))) {
                std::vector<assets::AnimSetSeg> segs;
                bool go = true;
                if (setCreateWithSeg_ && !setCreateSrc_.empty()) {
                    // 首段 = 源目录全部图片按文件名序（一帧一图）；段/文件名 = 目录叶名
                    assets::ClipData cd;
                    cd.ok = true;
                    const size_t slash = setCreateSrc_.find_last_of('/');
                    cd.name =
                        slash == std::string::npos ? setCreateSrc_ : setCreateSrc_.substr(slash + 1);
                    cd.fps = 8.0f;
                    cd.loopMode = 1;
                    for (const AssetEntry* e : db.EntriesInDir(setCreateSrc_))
                        if (e->type == AssetType::Sprite && !e->missing)
                            cd.frames.push_back({e->guid, 0});
                    if (cd.frames.empty()) {
                        setErr_ = tr("anim.set.err_src_no_images");
                        go = false;
                    } else {
                        std::string err;
                        // v3.3：首段落集子文件夹（集尚未落盘——目录按 <落点>/<集名> 推算）
                        const std::string firstDir = setCreateDir_ + "/" + setCreateName_;
                        if (!TryCreateClip(app, cd, firstDir, err)) {
                            setErr_ = err;
                            go = false;
                        } else {
                            segs.push_back({cd.name, targetGuid_}); // SetTarget 已指新段
                        }
                    }
                }
                if (go && TryCreateSet(app, setCreateDir_, setCreateName_, std::move(segs),
                                       setErr_)) {
                    // OpenSet 已置 setGuid_；首段已由 TryCreateClip 选中
                    if (targetGuid_ == 0) segGuid_ = 0;
                    setCreateOpen_ = false;
                    ImGui::CloseCurrentPopup();
                }
            }
            // 热修③注入位：smoke-anim 经 TestHooks 真实点击"创建"走完整模态链
            testhooks::Stash("animset.create", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
            ImGui::SameLine();
            if (ImGui::Button(tr("common.cancel"), ImVec2(80, 0)) ||
                (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::IsAnyItemActive())) {
                setCreateOpen_ = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }
}

// ------------------------------------------------------------ 新建向导 ----

void AnimationPanel::StartCreateFromFolder(const std::string& relDir,
                                           const std::string& destDir) {
    // 唯一创建入口（T3-UX7 向导退役重设计）：文件夹右键 → 极简创建框。
    ResetEditingState(); // 同新建集口径：弹窗背后不残留旧集/旧剪辑
    wizOpen_ = true;
    wizPending_ = true;
    wizDir_ = relDir.empty() || relDir == "Assets" ? "Assets" : relDir;
    const size_t slash = wizDir_.find_last_of('/');
    wizName_ = slash == std::string::npos ? wizDir_ : wizDir_.substr(slash + 1);
    if (wizName_.empty() || wizName_ == "Assets") wizName_ = "new-clip";
    wizSaveDir_ = destDir.empty() ? "Assets" : destDir; // 保存位置 = 浏览器当前目录
    wizErr_.clear();
}

void AnimationPanel::DrawFolderCreate(EditorApp& app) {
    // 极简文件夹创建框（T3-UX7，用户实测"三 tab 向导配置杂乱"驱动重设计）：
    // 单页无 tab——源文件夹右键时上下文已定（换源 = 去浏览器点别的文件夹），
    // 保存位置固定 = 浏览器当前目录（Unity 同款无位置字段，只读行提示——
    // "落点"一词退役），创建后自动进面板可改名/调参。原向导的精灵表/空白
    // 创建通道随之退役：集内 inline 新建段 + 加帧四通道覆盖（先起名后选帧，
    // 顺序更顺）；独立 clip 仅此一入口。wizPending_ = 边沿触发（同新建集）。
    // 批⑫ #21：Play 只读守卫（同 DrawEventModal——「创建」落盘 .clip + Rescan）
    if (app.Ctx().Playing()) {
        wizOpen_ = false;
        wizPending_ = false;
        return;
    }
    if (!wizOpen_) return;
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    const char* wizTitle = tr("anim.create.title"); // OpenPopup/BeginPopupModal 同帧同串
    if (wizPending_) {
        ImGui::OpenPopup(wizTitle);
        wizPending_ = false;
    }
    ImGui::SetNextWindowSize(ImVec2(460.0f, 0.0f), ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal(wizTitle, nullptr,
                                ImGuiWindowFlags_NoSavedSettings |
                                    ImGuiWindowFlags_AlwaysAutoResize)) {
        wizPending_ = true; // 外力关（首开停靠换代杀弹窗）→ 重排队（新建集同口径）
        return;
    }
    std::vector<const AssetEntry*> imgs;
    for (const AssetEntry* e : app.Ctx().Assets().EntriesInDir(
             wizDir_.empty() ? "Assets" : wizDir_))
        if (e->type == AssetType::Sprite && !e->missing) imgs.push_back(e);
    ImGui::TextDisabled("%s", trFmt("anim.create.summary_fmt",
                                    {wizDir_, std::to_string(imgs.size())})
                                  .c_str());
    const float avail = ImGui::GetContentRegionAvail().x;
    const float step = 40.0f + ImGui::GetStyle().ItemSpacing.x;
    const int fcols = std::max(1, (int)(avail / step));
    int fcol = 0;
    for (size_t i = 0; i < imgs.size() && i < 12; ++i) {
        if (fcol++ > 0) ImGui::SameLine();
        DrawCellImage(app, imgs[i], 0, 40.0f);
        if (fcol >= fcols) fcol = 0;
    }
    if (imgs.empty()) ImGui::TextColored(theme::kTextError, "%s", tr("anim.create.no_images"));
    ImGui::TextDisabled("%s", trFmt("anim.create.save_dir_fmt", {wizSaveDir_}).c_str());
    ImGui::InputText(tr("anim.name_label"), &wizName_);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(72);
    ImGui::DragInt((std::string(tr("anim.fps")) + "##wiz").c_str(), &wizFps_, 1.0f, 1, 60);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(110);
    const char* loopNames[] = {tr("anim.loop.once"), tr("anim.loop"), tr("anim.loop.pingpong")};
    ImGui::Combo((std::string(tr("anim.loop")) + "##wiz").c_str(), &wizLoop_, loopNames, 3);
    if (!wizErr_.empty()) { // 红字折行（AlwaysAutoResize 窗口纵向生长可见全文）
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(theme::kTextError, "%s", wizErr_.c_str());
        ImGui::PopTextWrapPos();
    }

    if (ImGui::Button(tr("anim.create.button"), ImVec2(140, 0)) ||
        ImGui::IsKeyPressed(ImGuiKey_Enter, false)) {
        assets::ClipData cd;
        cd.ok = true;
        cd.name = wizName_;
        cd.fps = (float)wizFps_;
        cd.loopMode = wizLoop_;
        if (imgs.empty()) {
            wizErr_ = tr("anim.create.err_no_images");
        } else {
            for (const AssetEntry* e : imgs) cd.frames.push_back({e->guid, 0});
            if (TryCreateClip(app, cd, wizSaveDir_, wizErr_)) {
                wizOpen_ = false;
                ImGui::CloseCurrentPopup();
            }
        }
    }
    testhooks::Stash("clipcreate.ok", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    ImGui::SameLine();
    if (ImGui::Button(tr("common.cancel")) ||
        (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::IsAnyItemActive())) {
        wizOpen_ = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}


// ------------------------------------------------------------ 统一保存 ----

bool AnimationPanel::SaveAll(EditorApp& app) {
    // v3 统一保存：段 TrySave 成功 → 集模式连存集（集名等集面改动也在此落盘
    // ——旧版"保存集/保存"两个按钮分居两处，易漏存一半）。Rescan 重建
    // entries_——全程 guid 重查（TrySave/TrySaveSet 内各自 Rescan）。
    using lemon::editor::loc::tr;
    AssetDatabase& db = app.Ctx().Assets();
    const AssetEntry* t = db.FindByGuid(targetGuid_);
    if (!t || t->missing || t->type != AssetType::Clip) {
        // 悬空主因：动画文件被删（重扫救不回）或被旧版跨集同名覆盖。
        // 左列该动画标「（悬空）」——右键从集移除后重建（v3.3 起重建落集子文件夹，
        // 不再与别的集撞文件）。
        saveMsg_ = tr("anim.save_all_missing");
        saveOk_ = false;
        return false;
    }
    if (!TrySave(app, *t)) return false; // TrySave 内 Rescan——此后重查
    if (setGuid_ != 0) {
        if (AssetEntry* se = db.FindByGuid(setGuid_)) {
            if (!TrySaveSet(app, *se)) {
                saveMsg_ = setMsg_; // 集失败状态也上面板（预览条右缘，旧版只在集头行）
                saveOk_ = setOk_;
                return false;
            }
            saveMsg_ = tr("anim.save_all_saved");
        }
    }
    return true;
}

// ------------------------------------------------------------ 右区三层 ----

void AnimationPanel::DrawFrameToolbar(EditorApp& app, bool ro) {
    // v3.1 工具条：加帧四通道下拉 + 帧操作 | fps / 循环 / 裸 clip 名称 | 保存（集模式 = 段+集连存）
    // M15 批⑩（D3）：单行重排——添加帧▾（主按钮）· 复制帧 · 删除帧 | fps · 循环 ·（名称）… 保存（脏态强调）
    using lemon::editor::loc::tr;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    auto col = [](const ImVec4& c) { return av::ColorOf(c); };
    auto label13 = [](const char* s) { // 13px 行内标签，垂直居中于 26 行
        av::SecondaryFontScope sfs;
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 2.0f);
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%s", s);
    };
    constexpr float saveW = 66.0f, saveH = 24.0f;
    // 保存键：图标 + 文字；dirty && !ro 才亮强调底 / 描边 / 脏点（只读态不亮）；ro 灰显
    auto saveButton = [&]() {
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 1.0f); // 24 高在 26 行内居中
        const ImVec2 sp = ImGui::GetCursorScreenPos();
        const ImVec2 sq(sp.x + saveW, sp.y + saveH);
        ImGui::BeginDisabled(ro);
        if (ImGui::InvisibleButton("##animsave", ImVec2(saveW, saveH))) SaveAll(app);
        ImGui::EndDisabled();
        const bool hover = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
        const bool emphasize = dirty_ && !ro;
        dl->AddRectFilled(sp, sq, col(emphasize ? theme::kAccentDim : theme::kBgMid), 3.0f);
        dl->AddRect(sp, sq, col(emphasize ? theme::kAccent : theme::kBorder), 3.0f);
        ui::DrawIconAt(app, IconKind::Save, ImVec2(sp.x + 16.0f, sp.y + 12.0f), 16.0f,
                       col(ro ? theme::kTextDim : theme::kText));
        dl->AddText(ImVec2(sp.x + 28.0f, sp.y + 1.0f), col(ro ? theme::kTextDim : theme::kText),
                    tr("common.save"));
        if (emphasize)
            dl->AddCircleFilled(ImVec2(sq.x - 6.0f, sp.y + 5.0f), 3.0f, col(theme::kTextWarn));
        testhooks::Stash("anim.save", sp, sq, hover);
        if (hover)
            ImGui::SetTooltip("%s", setGuid_ != 0 ? tr("anim.save.tooltip_set")
                                                  : tr("anim.save.tooltip"));
    };

    const bool wide = ImGui::GetContentRegionAvail().x >= 640.0f; // 够宽才把保存键右对齐
    av::BeginBar(36.0f, true);
    const float barX0 = ImGui::GetCursorPosX();
    const float barRight = barX0 + ImGui::GetContentRegionAvail().x;
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    // 1) 添加帧 ▾（启用时主按钮强调色；弹层名 ##addframe 不变）
    // M15 批⑩：文案自带「+」前缀（对照表保留值）——不再画 Add 图标，避免双加号
    {
        const char* label = tr("anim.frame.add");
        if (!ro) {
            ImGui::PushStyleColor(ImGuiCol_Button, theme::kAccentDim);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, theme::kAccentDim);
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, theme::kAccent);
        }
        const bool open = av::ToolButton(app, label, !ro, "anim.addframe", IconKind::Count, true,
                                         100.0f);
        if (!ro) ImGui::PopStyleColor(3);
        if (open) ImGui::OpenPopup("##addframe");
    }
    if (ImGui::BeginPopup("##addframe")) {
        // M15 批⑩b：菜单行内图标（判断体与内部逻辑逐字不动）
        if (ui::MenuItemIcon(app, IconKind::Add, tr("anim.frame.add_empty"))) {
            assets::ClipFrame nf{};
            if (selFrame_ >= 0 && selFrame_ < (int)edit_.frames.size())
                nf = edit_.frames[(size_t)selFrame_];
            else if (!edit_.frames.empty())
                nf = edit_.frames.back();
            else {
                for (const auto& e : app.Ctx().Assets().Entries()) // 空表起步：首个精灵
                    if (e.type == AssetType::Sprite && !e.missing && e.spriteId != 0) {
                        nf.sheetGuid = e.guid;
                        break;
                    }
            }
            InsertFrameAfter(selFrame_ >= 0 ? selFrame_ : (int)edit_.frames.size(),
                             nf); // 有选中 = 插其后；无选中 = 末尾追加（-1 是头插，勿传）
        }
        if (ui::MenuItemIcon(app, IconKind::AssetSprite, tr("anim.frame.add_from_sheet")))
            StartSheetPick(app);
        if (ui::MenuItemIcon(app, IconKind::Import, tr("anim.frame.add_from_files")))
            StartImageFilePick(app);
        if (ui::MenuItemIcon(app, IconKind::AssetClip, tr("anim.frame.add_from_clip"))) {
            clipPickOpen_ = true;
            clipPickPending_ = true; // 边沿触发
        }
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    if (av::ToolButton(app, tr("anim.frame.duplicate"), !ro, nullptr)) DuplicateSelectedFrames();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("anim.frame.duplicate_tooltip"));
    ImGui::SameLine();
    if (av::ToolButton(app, tr("anim.frame.delete"), !ro, nullptr)) DeleteSelectedFrames();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("anim.frame.delete_tooltip"));
    if (!wide) { // 窄区：保存键紧随帧操作键之后（v3.2 注记：溢出时保命键先活）
        ImGui::SameLine();
        saveButton();
    }
    av::BarSeparator(); // M15 批⑩：helper 已自收尾回条行（原补的 SameLine 已删）
    // 2) fps / 循环 /（裸 clip）名称——随 ro 灰显（语义同前）
    label13(tr("anim.fps"));
    ImGui::SameLine();
    if (ro) ImGui::BeginDisabled();
    ImGui::SetNextItemWidth(50.0f);
    if (ImGui::DragInt("##fps", &fpsI_, 1.0f, 1, 60)) {
        dirty_ = true;
        saveMsg_.clear();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(84.0f);
    const char* loopNames[] = {tr("anim.loop.once"), tr("anim.loop"), tr("anim.loop.pingpong")};
    if (ImGui::Combo("##loop", &edit_.loopMode, loopNames, 3)) {
        dirty_ = true;
        saveMsg_.clear();
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("anim.loop.tooltip"));
    if (setGuid_ == 0) { // 裸 clip：名称就地编辑（集模式名称走左列改名——文件+集双写）
        ImGui::SameLine();
        label13(tr("anim.name_label"));
        ImGui::SameLine();
        ImGui::SetNextItemWidth(80.0f);
        if (ImGui::InputText("##clipname", &edit_.name)) {
            dirty_ = true;
            saveMsg_.clear();
        }
    }
    if (ro) ImGui::EndDisabled();
    if (wide) { // 宽区：保存键右对齐（放不下则顺排）
        const float saveX = barRight - saveW;
        ImGui::SameLine();
        if (saveX >= ImGui::GetCursorPosX() + spacing) ImGui::SetCursorPosX(saveX);
        saveButton();
    }
    av::EndBar();
}

void AnimationPanel::DrawPreview(EditorApp& app, bool ro, int shown) {
    // v3.1 预览条（修"右侧编辑区空白"：预览从大块 child 改为紧凑一行，帧网格
    // 主体化吃剩余空间）：传输图标 + 当前帧图 + 信息两行 + 状态。拖 Assets
    // 图 = 加帧（sprite）/ 复制帧表（.clip）。
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    AssetDatabase& db = app.Ctx().Assets();
    const int n = (int)edit_.frames.size();
    const AssetEntry* sheet = nullptr;
    if (n) FrameResolvable(db, edit_.frames[(size_t)shown], sheet);

    if (ui::IconButton(app, IconKind::Start, "##animrew", false)) {
        previewFrame_ = 0;
        previewing_ = false;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("anim.play.rewind"));
    ImGui::SameLine();
    if (ui::IconButton(app, IconKind::Back, "##animprev", false, ImVec2(18, 18),
                       /*flipX=*/false)) { // M15 批⑩（D4）：左箭头 = 上一帧
        if (n) previewFrame_ = (previewFrame_ + n - 1) % n;
        previewing_ = false;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("anim.play.prev"));
    ImGui::SameLine();
    if (ui::IconButton(app, IconKind::Back, "##animnext", false, ImVec2(18, 18),
                       /*flipX=*/true)) { // 右箭头 = 镜像（与上一帧区分方向）
        if (n) previewFrame_ = (previewFrame_ + 1) % n;
        previewing_ = false;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("anim.play.next"));
    ImGui::SameLine();
    if (ui::IconButton(app, previewing_ ? IconKind::Pause : IconKind::Play, "##animplay",
                       true)) { // M15 批⑩（D4）：播放键恒主按钮（原仅播放中强调）
        previewing_ = !previewing_;
        previewT0_ = ImGui::GetTime();
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("anim.play.toggle"));
    ImGui::SameLine();

    // 当前帧图（高 ≤72、宽 ≤160，等比；空帧 = 占位）
    float aspect = 1.0f;
    uint32_t pw = 0, ph = 0;
    if (sheet && app.AssetGpu().PageInfo(sheet->guid, pw, ph) && pw && ph) {
        uint32_t cwp = pw, chp = ph;
        if (sheet->Sliced()) {
            const uint32_t cols = sheet->gridCols ? sheet->gridCols : 1;
            const uint32_t rows = sheet->gridRows ? sheet->gridRows : 1;
            cwp = sheet->cellW ? sheet->cellW : pw / cols;
            chp = sheet->cellH ? sheet->cellH : ph / rows;
        }
        aspect = (float)cwp / (float)chp;
    }
    const float edge = std::clamp(72.0f * aspect, 28.0f, 160.0f);
    { // M15 批⑩：当前帧图衬底框（外扩 4；图仍按等比绘制其内）
        const ImVec2 bp = ImGui::GetCursorScreenPos();
        ImDrawList* bdl = ImGui::GetWindowDrawList();
        const ImVec2 b0(bp.x - 4.0f, bp.y - 4.0f), b1(bp.x + edge + 4.0f, bp.y + 76.0f);
        bdl->AddRectFilled(b0, b1, av::ColorOf(theme::kTitleBg), 3.0f);
        bdl->AddRect(b0, b1, av::ColorOf(theme::kBorder), 3.0f);
    }
    DrawCellImage(app, sheet, n ? edit_.frames[(size_t)shown].cell : 0, edge,
                  "##pvimg"); // T3-UX9b：交互化——拖入加帧目标挂真实交互件
    if (!ro && ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* pay = ImGui::AcceptDragDropPayload("LemonAsset")) {
            AssetDragPayload d{};
            std::memcpy(&d, pay->Data, sizeof(d));
            if (d.kind == 0)
                InsertFrameAfter((int)edit_.frames.size(), {d.guid, 0}); // sprite = 末尾加帧
            else if (d.kind == 4)
                AppendClipFrames(app, d.guid); // .clip = 复制帧表
        }
        ImGui::EndDragDropTarget();
    }
    if (ImGui::IsItemHovered() && !ro)
        ImGui::SetTooltip("%s", tr("anim.play.drop_hint"));
    ImGui::SameLine();
    char perFrameS[16], totalS[16];
    std::snprintf(perFrameS, sizeof(perFrameS), "%.3f", 1.0f / std::max(fpsI_, 1));
    std::snprintf(totalS, sizeof(totalS), "%.2f", (float)n / std::max(fpsI_, 1));
    ImGui::BeginGroup();
    {
        av::SecondaryFontScope sfs; // M15 批⑩（D4）：信息区 13px 三行
        ImGui::TextDisabled("%s",
                            trFmt("anim.play.info_fmt",
                                  {std::to_string(n ? shown + 1 : 0), std::to_string(n), perFrameS,
                                   totalS})
                                .c_str());
        if (!saveMsg_.empty()) { // 写盘失败类消息带绝对路径——折行防右缘裁掉
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextColored(saveOk_ ? theme::kTextOk : theme::kTextError, "%s",
                               saveMsg_.c_str());
            ImGui::PopTextWrapPos();
        } else if (dirty_) { // 脏态：圆点 + 文字
            const ImVec2 dp = ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(dp.x + 3.0f, dp.y + 9.0f), 3.0f,
                                                        av::ColorOf(theme::kTextWarn));
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 12.0f);
            ImGui::TextColored(theme::kTextWarn, "%s", tr("anim.status.unsaved"));
        } else {
            ImGui::TextDisabled("%s",
                                edit_.loopMode == 2   ? tr("anim.status.pingpong")
                                : edit_.loopMode == 1 ? tr("anim.loop")
                                                      : tr("anim.status.once_clamped"));
        }
        if (ImGui::GetContentRegionAvail().x >= 240.0f) // 放得下才画快捷键提示
            ImGui::TextDisabled("%s", tr("anim.play.shortcut_hint"));
    }
    ImGui::EndGroup();
    DrawEventRow(app, ro); // M8 批⑫：事件 chips 行（预览条下方；空表且 ro 隐）
}

// ------------------------------------------------------------ 帧事件（M8 批⑫）----
// M8 批⑬：显示面接注册表——字面构造 helper 见文件顶（AnimEventLabel/TipLabel）。

void AnimationPanel::DrawEventRow(EditorApp& app, bool ro) {
    // 全部帧事件 chips：点击跳帧选中（导航，ro 同样可用——传输键先例）/ × 删除 / 右键编辑；
    // ＋ 在选中帧打点。流式折行（剩余宽不够即换行——M7c 批⑫ 越窗教训）；超 32 个截断 + "+K…"
    // （tooltip 补全量）。chip 字面 = 帧·名字（未注册 = 帧·#N（未命名）红 tint，tooltip 补 id 副位）。
    // M15 批⑩（D5）：chip 胶囊化（圆角 10 / menuBg 底 / 13px），× 换关闭图标钮。
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    const int n = (int)edit_.frames.size();
    if (edit_.events.empty() && ro) return; // ro 且无事件 = 不占位
    const ImGuiStyle& st = ImGui::GetStyle();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    auto col = [](const ImVec4& c) { return av::ColorOf(c); };
    {
        av::SecondaryFontScope sfs;
        ImGui::TextDisabled("%s", tr("anim.event.row_label"));
    }
    const size_t total = edit_.events.size();
    const size_t cap = std::min<size_t>(total, 32);
    for (size_t k = 0; k < cap; ++k) {
        const auto& e = edit_.events[k];
        const char* regName = lemon::assets::AnimEventNameById(e.id);
        const std::string chip =
            regName ? trFmt("anim.event.chip_name_fmt", {std::to_string(e.frame), regName})
                    : trFmt("anim.event.chip_fmt",
                            {std::to_string(e.frame),
                             trFmt("anim.event.unreg_fmt", {std::to_string(e.id)})});
        const bool hot = (int)e.frame == selFrame_;
        av::SecondaryFontScope sfs; // 量宽与绘制都在 13px 字号下
        // 流式折行：chip + × 放得下当前行才 SameLine，放不下自然落下一行
        const float need = ImGui::CalcTextSize(chip.c_str()).x + st.FramePadding.x * 2.0f +
                           st.ItemSpacing.x * 2.0f + 20.0f /*× 钮*/;
        if (need <= ImGui::GetContentRegionAvail().x) ImGui::SameLine();
        ImGui::PushID((int)k);
        ImVec4 bg = theme::kMenuBg;
        if (hot) bg = theme::kAccent;
        else if (!regName) { // 未注册 = 红 badge（b9 结构 lint 同族告警，不拦）
            bg = theme::kTextError;
            bg.w *= 0.45f;
        }
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 10.0f);
        ImGui::PushStyleColor(ImGuiCol_Button, bg);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, theme::kBgHover);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, theme::kBgActive);
        ImGui::PushStyleColor(ImGuiCol_Text, hot ? theme::kTextBright : theme::kText);
        if (ImGui::SmallButton(chip.c_str())) { // 跳帧选中（选中即预览跟随）
            selFrame_ = (int)e.frame;
            selSet_.assign(1, selFrame_);
            selAnchor_ = selFrame_;
            previewFrame_ = selFrame_;
            previewing_ = false;
        }
        ImGui::PopStyleColor(4);
        ImGui::PopStyleVar();
        if (ImGui::IsItemHovered()) // id 副位（数字灰显——名字优先，id 补检索面）
            ImGui::SetTooltip("%s", AnimEventTipLabel(e.id).c_str());
        // review 2026-11-02 F8：右键菜单与 × 钮同口径 ro 门（原唯独右键裸奔——Play 态可改
        // 内存编辑态/删打点）；F23：行内删除后本帧收手——循环上界 cap 是删除前快照
        bool deletedRow = false;
        if (!ro) { // 右键 = 编辑（多事件帧的多点编辑入口——帧格右键只开该帧首个）
            if (ImGui::BeginPopupContextItem("##evctx")) {
                if (ImGui::MenuItem(regName
                                        ? trFmt("anim.event.ctx_edit_named_fmt", {regName}).c_str()
                                        : tr("anim.event.ctx_edit")))
                    OpenEventModal(-1, k);
                if (ImGui::MenuItem(tr("common.delete"))) {
                    DeleteEventAt(k);
                    deletedRow = true;
                }
                ImGui::EndPopup();
            }
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(ro);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(2.0f, 1.0f)); // 关闭钮宽 20
        if (av::ToolIconButton(app, IconKind::Close, "##evdel", false, true, nullptr)) {
            DeleteEventAt(k);
            deletedRow = true;
        }
        ImGui::PopStyleVar();
        ImGui::EndDisabled();
        ImGui::PopID();
        if (deletedRow) break;
    }
    if (total > cap) { // 截断指示（tooltip 给余量）
        av::SecondaryFontScope sfs;
        const std::string more = trFmt("anim.event.more_fmt", {std::to_string(total - cap)});
        if (ImGui::CalcTextSize(more.c_str()).x + st.ItemSpacing.x <=
            ImGui::GetContentRegionAvail().x)
            ImGui::SameLine();
        ImGui::TextDisabled("%s", more.c_str());
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s",
                              trFmt("anim.event.more_tip_fmt", {std::to_string(total - cap)})
                                  .c_str());
    }
    {
        // ＋ 在选中帧打点（13px 胶囊；非 ro = accent 描边 + accent 字）
        av::SecondaryFontScope sfs;
        const char* label = tr("anim.event.add");
        if (ImGui::CalcTextSize(label).x + st.FramePadding.x * 2.0f + st.ItemSpacing.x <=
            ImGui::GetContentRegionAvail().x)
            ImGui::SameLine();
        ImGui::BeginDisabled(ro || n == 0 || selFrame_ < 0);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 10.0f);
        ImGui::PushStyleColor(ImGuiCol_Button, theme::kPopupBg);
        ImGui::PushStyleColor(ImGuiCol_Text, ro ? theme::kTextDim : theme::kAccent);
        const bool pressed = ImGui::SmallButton(label);
        const ImVec2 ap = ImGui::GetItemRectMin(), aq = ImGui::GetItemRectMax();
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar();
        dl->AddRect(ap, aq, col(ro ? theme::kBorder : theme::kAccent), 10.0f);
        if (pressed) OpenEventModal(selFrame_, kEventNew);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s",
                              trFmt("anim.event.add_tip_fmt", {std::to_string(std::max(selFrame_, 0))})
                                  .c_str());
        ImGui::EndDisabled();
    }
}

void AnimationPanel::OpenEventModal(int frame, size_t editIdx) {
    // 入口统一（帧格右键/chips 右键/＋）：编辑态预填事件自身字段，新建预填入口
    // 帧（缺省回落当前选中帧）；边沿触发一次 OpenPopup（同 wiz/pick 族）。
    // ⑬：新建缺省 id = 注册表首项（打点全程不见裸数字；无表回落 1 裸 id 模态）
    if (editIdx < edit_.events.size()) {
        evFrame_ = (int)edit_.events[editIdx].frame;
        evId_ = (int)edit_.events[editIdx].id;
        evVal_ = edit_.events[editIdx].val;        // ⑬c：编辑预填载荷
        evHasVal_ = edit_.events[editIdx].hasVal;
    } else {
        evFrame_ = frame >= 0 ? frame : std::max(selFrame_, 0);
        assets::AnimEventDef first;
        evId_ = assets::AnimEventAt(0, first) ? (int)first.id : 1;
        evVal_ = 0.0f; // ⑬c：新建缺省不带载荷
        evHasVal_ = false;
    }
    evEditIdx_ = editIdx;
    evErr_.clear();
    evNewErr_.clear();
    evModalOpen_ = true;
    evModalPending_ = true;
}

bool AnimationPanel::CommitEvent(uint32_t frame, uint32_t id, size_t idx,
                                 float val, bool hasVal) {
    // 三关：帧界内（DragInt 已钳，双保险）/ id ≤ 65535（运行时 ClipEventDef
    // u16 收窄——超限静默截断是数据损坏面）/ (frame,id) 无完全重复（运行时
    // 线性扫会双发）。过则按 (frame,id) 升序落位（档面约定；stable_sort 对已
    // 序表零重排 = no-edit 往返逐字节不变的根源）。⑬c val/hasVal 随行落位。
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    evErr_.clear();
    if (frame >= edit_.frames.size()) {
        evErr_ = trFmt("anim.event.err_frame_fmt", {std::to_string(edit_.frames.size())});
        return false;
    }
    if (id > 65535u) {
        evErr_ = tr("anim.event.err_id_range");
        return false;
    }
    for (size_t k = 0; k < edit_.events.size(); ++k)
        if (k != idx && edit_.events[k].frame == frame && edit_.events[k].id == id) {
            evErr_ = tr("anim.event.err_dup");
            return false;
        }
    assets::ClipEventEdit def;
    def.frame = frame;
    def.id = id;
    def.val = hasVal ? val : 0.0f; // hasVal=false = 不带载荷（旧档语义）
    def.hasVal = hasVal;
    if (idx < edit_.events.size())
        edit_.events[idx] = def;
    else
        edit_.events.push_back(def);
    std::stable_sort(edit_.events.begin(), edit_.events.end(),
                     [](const assets::ClipEventEdit& a, const assets::ClipEventEdit& b) {
                         return a.frame != b.frame ? a.frame < b.frame : a.id < b.id;
                     });
    dirty_ = true;
    lintDirty_ = true; // 批⑬b：编辑态打点变化 → lint 聚合重算
    saveMsg_.clear();
    return true;
}

void AnimationPanel::DeleteEventAt(size_t idx) {
    if (idx >= edit_.events.size()) return;
    edit_.events.erase(edit_.events.begin() + idx);
    dirty_ = true;
    lintDirty_ = true; // 批⑬b：同上
    saveMsg_.clear();
}

namespace {
/// 注册表按名取 id——条目扫描（AnimEventAt）。**不经 AnimEventIdByName 桥**：
/// 桥查询 = C# 订阅者声明面（批⑬b lint ② 数据源），编辑器侧调用会污染
/// 订阅者面（重名拒/建行自证/建行即选中三处 + 冒烟钩子同改，模态下拉本就
/// 走条目数据面）。
uint32_t RegistryIdOf(const std::string& name) {
    for (size_t i = 0; i < assets::AnimEventCount(); ++i)
        if (assets::AnimEventDef d; assets::AnimEventAt(i, d) && d.name == name)
            return d.id;
    return 0;
}
} // namespace

// ---- 反向 lint 三件（M8 批⑬b）：项目级聚合黄字条 ------------------------------
void AnimationPanel::RecomputeEventLint(EditorApp& app, bool force) {
    // 聚合面 = 全部 .clip events[].id（磁盘）+ 当前编辑态（未保存打点即见 lint
    // ——编辑目标跳盘读改用 edit_，免双份）。缓存戳 = 注册表变更门 ^ DB 条目
    // 签名（guid/hash——Rescan/保存必变）；编辑脏标由 CommitEvent/DeleteEventAt
    // 置位。坏档 clip 跳过（另有红字归口），id 0（无事件语义）引擎侧已滤。
    EditorContext& ctx = app.Ctx();
    const AssetDatabase& db = ctx.Assets();
    uint64_t stamp = ctx.AnimEventTableStamp();
    for (const AssetEntry& e : db.Entries())
        stamp ^= e.guid * 0x9E3779B97F4A7C15ull ^ e.hash;
    if (!force && !lintDirty_ && stamp == lintStamp_) return;
    lintStamp_ = stamp;
    lintDirty_ = false;
    const uint64_t editGuid = edit_.ok ? loadedGuid_ : 0; // 编辑目标（0 = 未装载）
    std::vector<assets::AnimEventUsage> used;
    for (const AssetEntry& e : db.Entries()) {
        if (e.type != AssetType::Clip || e.missing) continue;
        std::string name = std::filesystem::path(e.relPath).filename().string();
        if (e.guid == editGuid) {
            for (const assets::ClipEventEdit& ev : edit_.events)
                used.push_back({name, ev.id});
            continue;
        }
        std::ifstream f(db.AbsolutePath(e), std::ios::binary);
        if (!f) continue;
        std::string text((std::istreambuf_iterator<char>(f)),
                         std::istreambuf_iterator<char>());
        assets::ClipData cd = assets::ParseClipJson(text);
        if (!cd.ok) continue;
        for (const assets::ClipEventEdit& ev : cd.events)
            used.push_back({name, ev.id});
    }
    lintItems_ = assets::AnimEventLint(used);
}

void AnimationPanel::DrawEventLint(EditorApp& app) {
    RecomputeEventLint(app, /*force=*/false);
    if (lintItems_.empty()) return;
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    ImGui::TextColored(theme::kTextWarn, "%s", tr("anim.lint.title"));
    const size_t kMaxShow = 5;
    for (size_t i = 0; i < lintItems_.size() && i <= kMaxShow; ++i) {
        if (i == kMaxShow) { // 折叠尾行（越窗教训：流式不硬塞）
            ImGui::TextDisabled("%s", trFmt("anim.lint.more_fmt",
                                            {std::to_string(lintItems_.size() - kMaxShow)})
                                      .c_str());
            break;
        }
        const assets::AnimEventLintItem& it = lintItems_[i];
        const char* key = it.kind == 1     ? "anim.lint.unreg_fmt"
                          : it.kind == 2   ? "anim.lint.nosub_fmt"
                                           : "anim.lint.dead_fmt";
        const std::string arg0 = it.kind == 1 ? it.clip : it.name;
        const std::string line =
            trFmt(key, {arg0, std::to_string(it.id)});
        if (it.kind == 3) // info 级：灰显区分（死订阅不丢功能，优先级低）
            ImGui::TextDisabled("  %s", line.c_str());
        else
            ImGui::TextColored(theme::kTextWarn, "  %s", line.c_str());
    }
}

const std::vector<assets::AnimEventLintItem>& AnimationPanel::RefreshEventLintForTest(
    EditorApp& app) {
    RecomputeEventLint(app, /*force=*/true);
    return lintItems_;
}

bool AnimationPanel::CreateAnimEvent(EditorApp& app, const std::string& name,
                                     std::string& err) {
    // M8 批⑬「新建事件」唯一写路径（模态内联输入/冒烟钩子共用）：
    //   名检（引擎单源）→ 重名拒（id 分配后永不复用——重名 = 既已存在）→
    //   既有表追加行 / 缺表建表（目录跟随项目既有 tables/ 拼写，Linux 防双目录）
    //   → TableToJson 原子写 → Rescan（尾部 RefreshAnimEventRegistry 注入）。
    // 成功自证 = 进程级注册表解析吃到新行（表写成功但装载拒 = 返 false 交底）。
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    // review 2026-11-02 F8：Play 只读双判（模态入口已随 ro 收起，此处防注入/
    // 竞态——Play 中写盘 anim-events.tab 会撞装载冻结门，得到与事实相反的
    // 「装载拒」红字）
    if (app.Ctx().Playing()) return false;
    err.clear();
    if (!assets::ValidAnimEventName(name)) {
        err = tr("anim.event.err_bad_name");
        return false;
    }
    if (RegistryIdOf(name) != 0) {
        err = tr("anim.event.err_dup_name");
        return false;
    }
    AssetDatabase& db = app.Ctx().Assets();
    if (db.ProjectRoot().empty()) {
        err = tr("anim.event.err_no_project");
        return false;
    }
    std::vector<std::vector<std::string>> rows = {{"name", "id", "payload", "desc"}};
    std::string abs;
    if (const AssetEntry* e = db.FindByPathFold(assets::kAnimEventTableRelPath);
        e && !e->missing) {
        abs = db.AbsolutePath(*e);
        std::ifstream f(abs, std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(f)),
                         std::istreambuf_iterator<char>());
        const assets::TableData t = assets::ParseTableJson(text);
        if (!t.ok || t.Cols() < 4 || t.rows[0][0] != "name" || t.rows[0][1] != "id" ||
            t.rows[0][2] != "payload" || t.rows[0][3] != "desc") {
            err = trFmt("anim.event.err_table_fmt",
                        {t.ok ? assets::kAnimEventTableRelPath : t.error});
            return false; // 坏表/异 schema 不静默覆写（作者数据优先）
        }
        rows = t.rows;
    } else {
        // 建表目录：既有 tables/ 条目的拼写优先（大小写跟随项目现状）
        std::string dir = "Assets/Tables";
        for (const AssetEntry& x : db.Entries()) {
            if (x.relPath.size() > 13 && !x.missing) {
                bool hit = true;
                for (size_t c = 0; c < 13 && hit; ++c) {
                    const char a = (char)std::tolower((unsigned char)x.relPath[c]);
                    hit = a == "assets/tables/"[c];
                }
                if (hit) {
                    dir = x.relPath.substr(0, 12);
                    break;
                }
            }
        }
        abs = db.ProjectRoot() + "/" + dir + "/anim-events.tab";
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::path(abs).parent_path(), ec);
    }
    char idBuf[16];
    std::snprintf(idBuf, sizeof idBuf, "%u", assets::AnimEventNextId());
    rows.push_back({name, idBuf, "-", ""});
    const std::string json = assets::TableToJson("anim-events", rows);
    if (json.empty() || !WriteFileAtomic(abs, json + "\n")) {
        err = trFmt("anim.event.err_write_fmt", {abs});
        return false;
    }
    app.RescanAssets(); // 内含注册表注入（hash 门）——调用后面板侧条目须 guid 重查
    if (RegistryIdOf(name) == 0) {
        err = tr("anim.event.err_load_reject");
        return false; // 写盘成功但装载拒（表内冲突行等）——交底不静默
    }
    return true;
}

void AnimationPanel::DrawEventModal(EditorApp& app) {
    if (!evModalOpen_) return;
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    // review 2026-11-02 F8：Play 只读双判（入口三处——chips 右键/×钮/＋——已随
    // ro 禁用，此处防跨 Play 悬置与注入）：模态开着进 Play → 直接收起
    if (app.Ctx().Playing()) {
        evModalOpen_ = false;
        return;
    }
    // review：编辑目标被外部路径删掉（面板内不可达——模态吃输入；冒烟钩子可
    // 达）时陈旧下标降级为新建——CommitEvent 对越界 idx 走 push_back，语义
    // 恰合；标题/按钮随降级。
    const bool isNew =
        evEditIdx_ == kEventNew || evEditIdx_ >= edit_.events.size();
    const char* title = tr(isNew ? "anim.event.modal_new" : "anim.event.modal_edit");
    if (evModalPending_) { // OpenPopup/BeginPopupModal 同帧同串（pick 先例）
        ImGui::OpenPopup(title);
        evModalPending_ = false;
    }
    const int n = (int)edit_.frames.size();
    if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_NoSavedSettings)) {
        evModalOpen_ = false; // 被外力关——复位，下次入口重开
        return;
    }
    ImGui::DragInt(tr("anim.event.frame"), &evFrame_, 0.05f, 0, std::max(n - 1, 0));
    // ⑬ 事件面：注册表在场 = 下拉选名（id 隐含）；缺表 = 裸 id 模式（ADR-012
    // 缺表保底——旧项目照常打点，hint 交代建表通道）。未注册当前 id 置顶项
    // （旧档裸 id 事件可原样保存 = 兼容面；红字面提示）。
    const size_t regCount = assets::AnimEventCount();
    const bool curUnreg =
        regCount > 0 && assets::AnimEventNameById((uint32_t)evId_) == nullptr;
    if (regCount > 0) {
        std::vector<uint32_t> ids;
        std::vector<std::string> labels;
        if (curUnreg) {
            ids.push_back((uint32_t)evId_);
            labels.push_back(trFmt("anim.event.unreg_fmt", {std::to_string(evId_)}));
        }
        for (size_t i = 0; i < regCount; ++i) {
            assets::AnimEventDef d;
            if (!assets::AnimEventAt(i, d)) break;
            ids.push_back(d.id);
            labels.push_back(trFmt("anim.event.combo_item_fmt",
                                   {d.name, std::to_string(d.id)}));
        }
        int sel = -1;
        for (size_t i = 0; i < ids.size(); ++i)
            if ((int)ids[i] == evId_) {
                sel = (int)i;
                break;
            }
        if (sel < 0) { // 陈旧 id（注册表刚变）→ 首项兜底
            sel = 0;
            evId_ = (int)ids[0];
        }
        if (ImGui::BeginCombo(tr("anim.event.name_label"), labels[(size_t)sel].c_str())) {
            for (int i = 0; i < (int)ids.size(); ++i) {
                const bool isUnregItem = curUnreg && i == 0;
                if (isUnregItem) ImGui::PushStyleColor(ImGuiCol_Text,
                                                       ImGui::GetColorU32(theme::kTextError));
                if (ImGui::Selectable(labels[(size_t)i].c_str(), i == sel))
                    evId_ = (int)ids[(size_t)i];
                if (isUnregItem) ImGui::PopStyleColor();
            }
            ImGui::EndCombo();
        }
        if (curUnreg)
            ImGui::TextColored(theme::kTextError, "%s", tr("anim.event.unreg_keep_hint"));
        ImGui::TextDisabled("%s", tr("anim.event.hint_named"));
    } else {
        ImGui::DragInt(tr("anim.event.id"), &evId_, 0.1f, 0, 65535);
        ImGui::TextDisabled("%s", tr("anim.event.hint"));
    }
    // ⑬c：可选数值载荷（float:force 类打点——运行时 AnimFrame payload[1] →
    // C# OnFrame 带 msg 版 m.P1）。复选开才落盘（hasVal 区分未写与写了 0）
    ImGui::Checkbox(tr("anim.event.val_enable"), &evHasVal_);
    ImGui::BeginDisabled(!evHasVal_);
    ImGui::SetNextItemWidth(160.0f);
    ImGui::DragFloat(tr("anim.event.val"), &evVal_, 0.05f, -1e6f, 1e6f, "%.2f");
    ImGui::EndDisabled();
    // 内联「新建事件…」（两模式共用——缺表项目从这里零门槛建表采用命名事件）
    if (ImGui::SmallButton(tr("anim.event.new_event"))) {
        evNewOpen_ = true;
        evNameNew_[0] = '\0';
        evNewErr_.clear();
        evNewFocus_ = true; // 下一拍 InputText 前聚焦（同帧无输入件可指）
    }
    if (evNewOpen_) {
        if (evNewFocus_) {
            ImGui::SetKeyboardFocusHere(); // 紧随其后的 InputText
            evNewFocus_ = false;
        }
        ImGui::SetNextItemWidth(180.0f);
        const bool enter = ImGui::InputText("##evnewname", evNameNew_, sizeof evNameNew_,
                                            ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        if (enter || ImGui::SmallButton(tr("anim.event.new_create"))) {
            std::string err;
            if (CreateAnimEvent(app, evNameNew_, err)) {
                evId_ = (int)RegistryIdOf(evNameNew_); // 建行即选中（条目面，不过桥）
                evNewOpen_ = false; // 下拉下一帧显新名
                evNameNew_[0] = '\0';
                evNewErr_.clear();
            } else
                evNewErr_ = err;
        }
        ImGui::SameLine();
        if (ImGui::SmallButton(tr("common.cancel"))) evNewOpen_ = false;
        if (!evNewErr_.empty())
            ImGui::TextColored(theme::kTextError, "%s", evNewErr_.c_str());
    }
    if (!evErr_.empty()) ImGui::TextColored(theme::kTextError, "%s", evErr_.c_str());
    ImGui::BeginDisabled(n == 0);
    // CommitEvent 拒（重复/越界）时模态保持开 + 红字（&& 短路天然成立）
    if (ImGui::Button(tr("common.ok")) &&
        CommitEvent((uint32_t)std::clamp(evFrame_, 0, std::max(n - 1, 0)),
                    (uint32_t)std::clamp(evId_, 0, 65535), evEditIdx_,
                    evVal_, evHasVal_)) {
        evModalOpen_ = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (!isNew && evEditIdx_ < edit_.events.size()) {
        if (ImGui::Button(tr("common.delete"))) {
            DeleteEventAt(evEditIdx_);
            evModalOpen_ = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
    }
    if (ImGui::Button(tr("common.cancel"))) {
        evModalOpen_ = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void AnimationPanel::DrawRightArea(EditorApp& app, bool ro) {
    // v3.2 右区（宿主 = ##right child）：ro 横幅 → 工具条 → 预览条 → 帧网格
    // （属性行 T3-UX8 退役）。时钟推进在内（shown 供预览与播放游标共用）。
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    if (ro) { // M15 批⑩：Play 只读横幅改蓝色（M4.7 D3：Play 走蓝；原型 playBanner 高 30）
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 p0 = ImGui::GetCursorScreenPos();
        const float w = ImGui::GetContentRegionAvail().x;
        const ImVec2 p1(p0.x + w, p0.y + 30.0f);
        dl->AddRectFilled(p0, p1,
                          av::ColorOf(ImVec4(theme::kAccentDim.x, theme::kAccentDim.y,
                                              theme::kAccentDim.z, 0.55f)), 3.0f);
        dl->AddCircleFilled(ImVec2(p0.x + 12.0f, p0.y + 15.0f), 3.0f, av::ColorOf(theme::kAccent));
        {
            av::SecondaryFontScope sfs;
            dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(p0.x + 24.0f, p0.y + 6.0f),
                        av::ColorOf(theme::kTextBright), tr("anim.play.readonly_banner"));
        }
        ImGui::Dummy(ImVec2(0.0f, 30.0f));
        testhooks::Stash("anim.banner", p0, p1);
    }

    DrawFrameToolbar(app, ro);

    // 播放时钟推进（纯预览，不进模拟/回放；PingPong 映射与 AnimatorSystem 同源）
    const int n = (int)edit_.frames.size();
    int shown = previewFrame_;
    if (previewing_ && n > 0) {
        const uint64_t idx = (uint64_t)((ImGui::GetTime() - previewT0_) * (double)fpsI_);
        if (edit_.loopMode == 2 && n > 1) { // PingPong
            const uint64_t period = 2 * (uint64_t)(n - 1);
            const uint64_t pos = idx % period;
            shown = (int)(pos < (uint64_t)n ? pos : period - pos);
        } else if (edit_.loopMode == 1) {
            shown = (int)(idx % (uint64_t)n);
        } else {
            shown = (int)std::min(idx, (uint64_t)(n - 1));
        }
        previewFrame_ = shown;
    }
    shown = n ? std::clamp(shown, 0, n - 1) : 0;
    DrawPreview(app, ro, shown);

    // 帧网格（主体，flex 高度 = 剩余全取——属性行已退役，底部不再预留一行）
    // 帧列表头（M15 批⑩ D6）：缩放钮 · 标题 · 快捷键短提示（放不下不画）· 右对齐帧数
    if (ImGui::SmallButton("-##zoomout")) stripEdge_ = std::max(kStripEdgeMin, stripEdge_ - 8.0f);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("anim.frame.zoom_out"));
    ImGui::SameLine();
    if (ImGui::SmallButton("+##zoomin")) stripEdge_ = std::min(kStripEdgeMax, stripEdge_ + 8.0f);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("anim.frame.zoom_in"));
    {
        av::SecondaryFontScope sfs;
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%s", tr("anim.frame.strip_header"));
        const char* hint = tr("anim.frame.strip_shortcuts");
        const std::string count = trFmt("anim.frame.count_fmt", {std::to_string(n)});
        const float hintW = ImGui::CalcTextSize(hint).x,
                    countW = ImGui::CalcTextSize(count.c_str()).x;
        const float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
        const float sp = ImGui::GetStyle().ItemSpacing.x;
        const float hintX = right - countW - sp - hintW;
        // 局部坐标比（GetItemRectMax 是屏幕坐标——直接比会误判"放不下"）
        const float labelRight = ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x;
        if (hintX >= labelRight + sp) {
            ImGui::SameLine();
            ImGui::SetCursorPosX(hintX);
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("%s", hint);
        }
        ImGui::SameLine();
        ImGui::SetCursorPosX(right - countW);
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%s", count.c_str());
    }
    ImGui::BeginChild("strip", ImVec2(0, 0), ImGuiChildFlags_Borders);
    // Ctrl+滚轮调格：节流器整格步进 ±6px/格（裸 io.MouseWheel 振幅无界，同上统一）
    const bool stripGate = ImGui::IsWindowHovered() && ImGui::GetIO().KeyCtrl;
    const int stripSteps = stripWheel_.Step(std::clamp(app.Ui().WheelTicks(), -1, 1),
                                            stripGate, SDL_GetTicks());
    if (stripSteps != 0)
        stripEdge_ =
            std::clamp(stripEdge_ + stripSteps * 6.0f, kStripEdgeMin, kStripEdgeMax);
    if (ro) ImGui::BeginDisabled();
    DrawFilmstrip(app, ro, previewing_ ? shown : -1);
    if (ro) ImGui::EndDisabled();
    ImGui::EndChild();
}

void AnimationPanel::OnGui(EditorApp& app) {
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    keysFocused_ = false; // 先清（Begin 失败/窗口不绘制时不吃键——防陈旧 true 卡全局）
    // i18n 批3a：标题显示名走 tr；### 后段 = 窗口身份（停靠/ini 持久化不随语言变）
    if (!BeginPanelWindow(app, Name(), ImGuiWindowFlags_NoCollapse)) {
        testhooks::Stash("animpanel.skip", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
        return;
    }
    testhooks::Stash("animpanel.begin", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    // 批⑫ #67：Play 态不声明键捕获（AnimControllerPanel F26 同款）——HandleKeys
    // 在 ro 态直接早退，若仍按焦点声明，Play 中本面板持焦点时全局 Del/Ctrl+D
    // 让位却无人消费 = 快捷键死区（ro 即 ctx.Playing()，此处早于 ctx 声明直取）
    keysFocused_ =
        ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) && !app.Ctx().Playing();

    EditorContext& ctx = app.Ctx();
    AssetDatabase& db = ctx.Assets();
    const bool ro = ctx.Playing(); // 快照语义：进行中的局不吃改档 → 面板只读

    // ---- 模态层（v3.1：目标行已删——切换/打开资产走 AssetBrowser 双击，创建
    // 走浏览器右键；面板 = 纯编辑器）。HandlePickerResult 可能 ImportFile/
    // RescanAssets——此后 OnGui 条目一律 guid 重查，无陈旧指针 ----
    DrawFolderCreate(app);
    DrawSheetPicker(app);
    DrawSetModals(app);
    DrawClipPickModal(app);
    DrawEventModal(app); // M8 批⑫：帧事件编辑模态（边沿触发；⑬ 下拉+新建事件）
    HandlePickerResult(app);
    DrawEventLint(app); // M8 批⑬b：反向 lint 三件（项目级聚合，含未保存编辑态）

    const AssetEntry* target = db.FindByGuid(targetGuid_);
    const AssetEntry* setEntry = db.FindByGuid(setGuid_);
    if (setEntry && (setEntry->missing || setEntry->type != AssetType::AnimSet))
        setEntry = nullptr;
    if (setGuid_ != 0 && !setEntry) {
        setGuid_ = 0; // 集被删 → 回传统模式
        setLoadedGuid_ = 0;
    }

    // ---- 窄窗自适应（v3.2，修"右侧空白不可编辑"）：可用宽 ≥480 = 左右并排
    // （列宽 = min(230, 30% 可用宽)）；更窄 = 上下堆叠（列变顶部 38% 横条）。
    // 右区一律进 ##right child——内容超宽出滚动条而非裁切丢失 ----
    const float availW = ImGui::GetContentRegionAvail().x;
    const bool wide = availW >= 480.0f;
    if (setEntry) {
        if (setLoadedGuid_ != setGuid_ || setLoadedHash_ != setEntry->hash)
            LoadSetFrom(db, *setEntry);
        if (!setEdit_.ok) {
            ImGui::TextColored(theme::kTextError, "%s",
                              trFmt("anim.parse_set_failed_fmt", {setEdit_.error}).c_str());
            ImGui::TextDisabled("%s", tr("anim.fix_json_hint"));
            ImGui::End();
            return;
        }
        if (wide)
            DrawLeftColumn(app, std::min(kSegListWidth, availW * 0.30f), 0.0f,
                           /*sameLineAfter=*/true);
        else
            DrawLeftColumn(app, 0.0f, ImGui::GetContentRegionAvail().y * 0.38f,
                           /*sameLineAfter=*/false);
        setEntry = db.FindByGuid(setGuid_); // 左列操作可能 Rescan——重查
        target = db.FindByGuid(segGuid_);   // 右区编辑目标 = 选中动画
    } else {
        target = db.FindByGuid(targetGuid_); // 传统模式（T3b 原路径）
    }

    if (!target || target->missing || target->type != AssetType::Clip) {
        // M15 批⑩（D7）：无目标空态——标题 + 提示两行居中
        av::EmptyState(tr("anim.empty_title"), setEntry ? tr("anim.hint_pick_or_new")
                                                       : tr("anim.hint_open_target"));
        testhooks::Stash("anim.empty", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
        ImGui::End();
        return;
    }
    if (loadedGuid_ != target->guid || loadedHash_ != target->hash) LoadFrom(db, *target);

    if (!edit_.ok) {
        ImGui::TextColored(theme::kTextError, "%s",
                           trFmt("anim.parse_clip_failed_fmt", {edit_.error}).c_str());
        ImGui::TextDisabled("%s", tr("anim.fix_json_hint"));
        ImGui::End();
        return;
    }

    HandleKeys(ro);
    ImGui::BeginChild("##right", ImVec2(0, 0), ImGuiChildFlags_None);
    DrawRightArea(app, ro);
    ImGui::EndChild();
    EndPanelWindow();
}

} // namespace lemon::editor
