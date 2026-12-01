// Lemon 编辑器 — EditorApp 编辑动作（场景 IO/资产与动画入口/剪贴板/拖入导入；
// M4.2–M4.6）。批② 2026-09-29 自 EditorApp.cpp 机械拆分：成员函数跨 TU 定义，
// 类定义 App/EditorApp.h 零改动，代码逐行原样。
#include "App/EditorApp.h"

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>

#include "Assets/AssetDatabase.h"
#include "Assets/AnimAsset.h" // M6a 批② T3：smoke-anim clip 编辑链（面板数据面同款）
#include "Components/CoreComponents.h"
#include "Core/Log.h"
#include "Core/FileOps.h" // Utf8ToAcp：SDL drop 路径（UTF-8）过 win fs（ACP）前归一
#include "EditorContext.h"
#include "Localization/Localization.h"
#include "Panels/BuiltInPanels.h"
#include "Ui/UiSubsystem.h" // 批③a（ADR-014）：游戏 UI 层（RmlUi）
#include "Serialization/SceneArchive.h"
#include "imgui_internal.h" // M11：FocusPanel（FindWindowByName / FocusWindow）
#include "stb_image.h"      // M14 批①：新建瓦片集体检解码（实现单源 Engine/Assets/StbImage.cpp）

namespace lemon::editor {

// ---- 场景 IO 动作 ----
void EditorApp::MenuNewScene() {
    if (ctx_.dirty && !ConfirmUnsaved(PendingSceneOp::NewScene)) return;
    ctx_.NewScene();
    LEMON_LOG("新建场景（untitled）");
}

void EditorApp::MenuOpenScene() {
    if (ctx_.dirty && !ConfirmUnsaved(PendingSceneOp::OpenScene)) return;
    pickerMode_ = PickerMode::Open;
    picker_.Open(loc::tr("picker.open_scene"), PickerStartDir(), PickerKind::Open, "",
                 {".scene"});
}

// 场景选择器起始目录：当前场景父目录 → 项目 Scenes/ → 项目根 → CWD（无项目）。
// 新建场景无路径时此前退 CWD（= 启动目录），与打开的项目无关（2026-09-22 反馈）。
// 仍只传存在的目录（体验最准）：对话框对不存在的起始目录会回落项目根 / 主目录（M11 批⑤）。
std::string EditorApp::PickerStartDir() {
    std::error_code ec;
    const std::string cur = std::filesystem::path(ctx_.ScenePath()).parent_path().string();
    if (!cur.empty()) return cur;
    const std::string& root = ctx_.Assets().ProjectRoot();
    if (!root.empty()) {
        if (std::filesystem::is_directory(root + "/Scenes", ec)) return root + "/Scenes";
        return root; // 老项目无 Scenes/：退项目根（勿传不存在目录）
    }
    return std::filesystem::current_path(ec).string();
}

void EditorApp::MenuOpenRecentScene(std::string path) {
    if (ctx_.Playing()) {
        LEMON_WARN("Play 中不能切换场景（先 Stop）");
        return;
    }
    if (path == ctx_.ScenePath()) return; // 已是当前场景：无操作
    if (ctx_.dirty) { // 脏场景：确认后直达路径（模态期间持有）
        pendingScenePath_ = path;
        ConfirmUnsaved(PendingSceneOp::RecentScene);
        return;
    }
    // 批⑫ #74：检查返回值（失败只往 Console 打 WARN——菜单界面看不出成败）
    if (!ctx_.OpenScene(path)) LEMON_WARN("打开最近场景失败：%s", path.c_str());
}

void EditorApp::MenuSaveScene() {
    if (ctx_.ScenePath().empty()) {
        MenuSaveSceneAs();
        return;
    }
    ctx_.SaveScene();
}

void EditorApp::MenuSaveSceneAs() {
    pickerMode_ = PickerMode::Save;
    picker_.Open(loc::tr("picker.save_scene_as"), PickerStartDir(), PickerKind::Save,
                 ctx_.SceneName(), {".scene"});
}

bool EditorApp::ConfirmUnsaved(PendingSceneOp after) {
    if (!ctx_.dirty) return true;
    quitConfirmOpen_ = true; // 复用确认模态（按上下文分流文案与去向）
    confirmContext_ = ConfirmContext::SceneOp;
    pendingSceneOp_ = after; // 保存/丢弃后续做（取消则作废）
    return false;            // 异步：模态按钮里推进（2026-09-21 补齐 M4.2 欠账）
}

// ---------------------------------------------------------------- 资产 ----
void EditorApp::MenuImportAsset(const std::string& destDir) {
    // 无项目守卫：AssetsRoot() = "/Assets"（根_),拷贝必然失败且报错误导（M4.6 实测坑）
    if (ctx_.Assets().ProjectRoot().empty()) {
        LEMON_ERROR("导入失败：未打开项目。文件 → 新建项目... 或 打开项目...（也可 --project <dir> 启动）");
        return;
    }
    pickerMode_ = PickerMode::Import;
    importDestDir_ = destDir; // M11 批③（ADR-024 D2）：落点 = 调用方指定 / 资源面板当前目录
    // 选择的是「源文件」（磁盘任意处）；指定了落点就从落点目录看起
    const std::string& root = ctx_.Assets().ProjectRoot();
    const std::string start =
        !destDir.empty() && std::filesystem::is_directory(root + "/" + destDir)
            ? root + "/" + destDir
            : ctx_.Assets().AssetsRoot();
    picker_.Open(loc::tr("picker.import_asset"), start, PickerKind::Import); // 任意扩展名
}

void EditorApp::MenuNewScript() { newScriptOpen_ = true; }

bool EditorApp::CanNewScript() {
    std::string csproj, dll;
    return !ctx_.Assets().ProjectRoot().empty() && FindGameProject(csproj, dll);
}

// ---- M14 批①：新建瓦片集（图集 → .tileset；命令 assets.new_tileset 三入口同 ID）----
void EditorApp::OpenNewTilesetModal(const std::string& destDir) {
    newTileset_ = NewTilesetDraft{};
    newTileset_.dir = destDir.empty() ? AssetBrowserDir() : destDir;
    newTileset_.open = true;
}

void EditorApp::SetCommandContextDir(std::string dir) { commandCtxDir_ = std::move(dir); }

uint64_t EditorApp::CreateTileset(const std::string& dir, const std::string& name,
                                  uint64_t sheetGuid, int cellW, int cellH, bool recognize,
                                  std::string& err, std::string* warn) {
    using loc::tr;
    using loc::trFmt;
    err.clear();
    if (warn) warn->clear();
    AssetDatabase& db = ctx_.Assets();
    if (ctx_.Playing()) { // 写盘类动作 Edit 态专属（TilePalette 同款守卫）
        err = tr("tilemap.create_disabled_play");
        return 0;
    }
    std::string why;
    if (!assets::ValidateAssetName(name, &why)) { // D7：名字校验单源
        err = trFmt("modal.tileset_err_name_fmt", {why});
        return 0;
    }
    std::string d = dir.empty() ? "Assets" : dir;
    while (d.size() > 1 && d.back() == '/') d.pop_back();
    const std::string rel = d + "/" + name + ".tileset";
    if (const AssetEntry* exist = db.FindByPath(rel); exist && !exist->missing) {
        err = trFmt("modal.tileset_err_exists_fmt", {rel});
        return 0;
    }
    const AssetEntry* sheet = db.FindByGuid(sheetGuid);
    if (!sheet || sheet->missing || sheet->type != AssetType::Sprite) {
        err = tr("modal.tileset_err_no_sheet");
        return 0;
    }
    if (cellW < 1 || cellW > (int)assets::kTilesetMaxCell || cellH < 1 ||
        cellH > (int)assets::kTilesetMaxCell) {
        err = tr("modal.tileset_err_cell");
        return 0;
    }
    int w = 0, h = 0, comp = 0;
    std::unique_ptr<uint8_t, void (*)(void*)> px(
        stbi_load(db.AbsolutePath(*sheet).c_str(), &w, &h, &comp, 4), stbi_image_free);
    if (!px || w <= 0 || h <= 0) {
        err = tr("modal.tileset_err_decode");
        return 0;
    }
    uint32_t cw = 0, ch = 0, cols = 0, rows = 0;
    if (sheet->Sliced()) { // D-①-8：已切片 = 沿用既有网格（忽略入参格宽/格高）
        cw = sheet->cellW;
        ch = sheet->cellH;
        cols = sheet->gridCols;
        rows = sheet->gridRows;
    } else {
        cw = (uint32_t)cellW;
        ch = (uint32_t)cellH;
        if ((uint32_t)w % cw || (uint32_t)h % ch) {
            err = trFmt("modal.tileset_err_divide_fmt",
                        {std::to_string(w), std::to_string(h), std::to_string(cw),
                         std::to_string(ch)});
            return 0;
        }
        cols = (uint32_t)w / cw;
        rows = (uint32_t)h / ch;
    }
    // 条目网格异常（手改 .meta）/ 格数超上限：两种形态都必须拦在写盘前
    if (!cw || cw > assets::kTilesetMaxCell || !ch || ch > assets::kTilesetMaxCell || !cols ||
        !rows) {
        err = tr("modal.tileset_err_slice");
        return 0;
    }
    if ((uint64_t)cols * rows > assets::kTilesetMaxTiles) {
        err = tr("modal.tileset_err_too_many");
        return 0;
    }
    if (!sheet->Sliced()) {
        if (!db.SetGridSlice(*db.FindByGuid(sheetGuid), cw, ch, cols, rows)) {
            err = tr("modal.tileset_err_slice");
            return 0;
        }
        RescanAssets();
        // Rescan 后旧指针失效，按 guid 重取；仍无切片 = 写盘/重读环内部不一致
        sheet = db.FindByGuid(sheetGuid);
        if (!sheet || sheet->missing || !sheet->Sliced()) {
            err = tr("modal.tileset_err_slice");
            return 0;
        }
    }
    assets::TilesetData td;
    td.ok = true;
    td.name = name;
    td.cellW = cw;
    td.cellH = ch;
    td.hasSheet = true;
    td.sheetGuid = sheetGuid;
    td.tiles.assign((size_t)cols * rows, assets::TilesetTile{sheetGuid, false, 0});
    // D-①-4：标准布局识别的第二道关——位置映射之外再做空瓦/满瓦两项体检；
    // 体检不过 = 仍创建（不带地形定义），警告交调色板面板显示
    if (recognize && cols == 4 && rows == 4) {
        const assets::SheetLayoutCheck chk =
            assets::CheckStandardLayout(px.get(), (uint32_t)w, (uint32_t)h, cw, ch, cols, 0);
        if (chk.emptyClear && chk.fullOpaque) {
            td.terrains.push_back(assets::MakeStandardTerrain(1, name, 0, false, cols, 0));
        } else {
            if (warn)
                *warn = trFmt("modal.tileset_warn_check_fmt",
                              {chk.emptyClear ? "0" : "1", chk.fullOpaque ? "0" : "1"});
            LEMON_WARN("新建瓦片集：布局体检未通过（空瓦全透明=%d / 满瓦全不透明=%d）：%s",
                       chk.emptyClear ? 1 : 0, chk.fullOpaque ? 1 : 0, rel.c_str());
        }
    }
    const std::string abs = db.ProjectRoot() + "/" + rel;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(abs).parent_path(), ec);
    if (!WriteFileAtomic(abs, assets::SerializeTilesetJson(td) + "\n")) {
        err = trFmt("modal.tileset_err_write_fmt", {abs});
        return 0;
    }
    RescanAssets();
    // TryCreateSet 口径：落盘成功却查无此档 = 内部不一致，红字留模态（不吞）
    const AssetEntry* ne = db.FindByPath(rel);
    if (!ne || ne->missing) {
        err = trFmt("modal.tileset_err_rescan_missing_fmt", {rel});
        return 0;
    }
    LEMON_LOG("新建瓦片集：%s（图集 %s，%u×%u 格）", rel.c_str(),
              AssetDatabase::GuidToHex(sheetGuid).c_str(), (unsigned)cols, (unsigned)rows);
    OpenTilePaletteEditor(ne->guid);
    return ne->guid;
}

void EditorApp::FocusPanel(const char* name) {
    if (PanelRegistry::Entry* en = panels_.FindEntry(name)) en->open = true;
    // 窗口名 = 「本地化标题 ###面板名」——FindWindowByName 只取 ### 之后的稳定段
    if (ImGuiWindow* w = ImGui::FindWindowByName(name)) ImGui::FocusWindow(w);
}

void EditorApp::MenuOpenProject() {
    if (ctx_.Playing()) {
        LEMON_WARN("Play 中不能切换项目（先 Stop）");
        return;
    }
    if (ctx_.dirty && !ConfirmUnsaved(PendingSceneOp::OpenProject)) return; // 脏场景确认（同款异步环）
    // 起点目录：已开项目 → 其父目录（同级切换常见）；否则 HOME
    namespace fs = std::filesystem;
    std::error_code ec;
    std::string start;
    const std::string& cur = ctx_.Assets().ProjectRoot();
    if (!cur.empty()) start = fs::path(cur).parent_path().string();
    if (start.empty() || !fs::is_directory(start, ec)) {
        if (const char* home = std::getenv("HOME")) start = home;
        else start = fs::current_path(ec).string();
    }
    pickerMode_ = PickerMode::OpenProject;
    picker_.OpenDir(loc::tr("picker.open_project_title"), start); // M4.6 §4-2：选目录而非 project.lemon
}

bool EditorApp::OpenProjectInSession(const std::string& root) {
    // 切项目落地（选择器/最近项目/引导卡共用）：管线 + 新会话场景。
    // Play/脏场景守卫在调用方（菜单入口已拦；此函数为最后一道防线）。
    if (ctx_.Playing()) {
        LEMON_WARN("Play 中不能切换项目（先 Stop）");
        return false;
    }
    if (!OpenProjectPipeline(root)) return false;
    if (ctx_.dirty) LEMON_WARN("切项目：场景有未保存更改，已被丢弃");
    ctx_.NewScene(); // 切项目 = 新会话场景（旧场景引用旧项目资产/脚本）
    return true;
}

void EditorApp::MenuSweepOrphanMetas() {
    // 手动清扫入口（2026-10-01 拍板）：与 Rescan 自动路径同判定（零引用删 / 被引用
    // 留），立即执行并弹报告——给"全部清除"一个人工决断口，但报告面不盲清被引用项。
    orphanSweepResult_ = ctx_.Assets().SweepOrphanMetas();
    orphanSweepReportOpen_ = true;
}

void EditorApp::RescanAssets() {
    AssetDatabase& db = ctx_.Assets();
    db.Rescan();
    // review 2026-10-02 #7：按值取走 + 立即 ConsumeChange——Remove() 预入队的
    // removed 事件此前被 Rescan 首行清空永不可达（GPU 幽灵页回收承诺落空）；
    // 现语义 = 保留至消费，取走即清零防跨重扫重复 Evict/重载
    const AssetDatabase::ChangeSet cs = db.LastChange();
    db.ConsumeChange();
    for (uint64_t g : cs.added)
        if (const AssetEntry* e = db.FindByGuid(g); e && e->type == AssetType::Sprite)
            gpuAssets_.ImportSprite(*e);
    for (uint64_t g : cs.modified)
        if (const AssetEntry* e = db.FindByGuid(g); e && e->type == AssetType::Sprite)
            gpuAssets_.ImportSprite(*e);
    // 批①：音频增量 → 后台烤制（sprite GPU 导入同款钩位；EnterPlay 只兜缺漏）
    for (uint64_t g : cs.added)
        if (const AssetEntry* e = db.FindByGuid(g); e && e->type == AssetType::Audio)
            EnqueueAudioBake(*e);
    for (uint64_t g : cs.modified)
        if (const AssetEntry* e = db.FindByGuid(g); e && e->type == AssetType::Audio)
            EnqueueAudioBake(*e);
    // M7c 批①：字体增量 → 后台烤制（音频同款钩位；装载侧 BakeStale 兜缺漏）
    bool fontChanged = false;
    for (uint64_t g : cs.added)
        if (const AssetEntry* e = db.FindByGuid(g); e && e->type == AssetType::Font) {
            EnqueueFontBake(*e);
            fontChanged = true;
        }
    for (uint64_t g : cs.modified)
        if (const AssetEntry* e = db.FindByGuid(g); e && e->type == AssetType::Font) {
            EnqueueFontBake(*e);
            fontChanged = true;
        }
    if (fontChanged) LoadFxFontPage(); // 当前 fxFont 变更 = 同步兜底烤 + 换页
    for (uint64_t g : cs.removed) gpuAssets_.Evict(g); // 幽灵页（号保留；M6 图集回收）
    // 批③b UI 文档/样式热重载（ADR-014 M2 DocumentReloaded 的编辑器侧半边；
    // C# 重灌数据事件归 ③c）。文档名 = 资产 relPath；.rcss 变更 = 逐文档
    // ReloadStyleSheet（保 DOM/状态 + 清 Factory 样式缓存——按路径缓存的解析
    // 结果不清则样式仍旧档，实测 2026-09-28）
    if (gameUi_ && !cs.Empty()) {
        bool anyRcss = false;
        auto uiHandle = [&](uint64_t g, bool removed) {
            const AssetEntry* e = db.FindByGuid(g);
            if (!e) return;
            if (e->type == AssetType::Rcss) {
                anyRcss = true;
                return;
            }
            if (e->type != AssetType::Rml) return;
            if (removed) {
                // 真人验收②观测位：逐出是否发生一目了然（docs 无此名 = no-op 也留痕）
                if (gameUi_->UnloadDocument(e->relPath.c_str()))
                    LEMON_LOG("UI 文档已卸载（资产删除）：%s", e->relPath.c_str());
            }
            else if (gameUi_->HasDocument(e->relPath.c_str()))
                gameUi_->ReloadDocument(e->relPath.c_str());
        };
        for (uint64_t g : cs.added) uiHandle(g, false);
        for (uint64_t g : cs.modified) uiHandle(g, false);
        for (uint64_t g : cs.removed) uiHandle(g, true);
        if (anyRcss) gameUi_->ReloadStyleSheets();
    }
    // 状态对账（无条件——cs 空也要跑：被裸 Rescan 吞掉事件的墓碑正是靠这拍自愈）
    ReconcileUiDocuments();
    ctx_.RefreshAnimEventRegistry(); // M8 批⑬：anim-events.tab 变更 → 进程级注册表（hash 门）
    RefreshLocaleRegistry(); // M10 批④：locale.tab 变更 → gameUi_ 镜像重喂（hash 门）
    // M8 ⑮d：Play 中动画族资产（.clip/.ani/.controller）磁盘变更 → 横幅标志 +
    // Console info（快照语义保留——当局不生效；非 Play 态变更零提示零成本）。
    // "mtime 新于 EnterPlay" 由 watcher 基线机制天然满足（500ms 轮询比对的是
    // 上拍快照，Play 中取到的脏必发生在本 Play 会话内）。
    if (ctx_.Playing()) {
        for (uint64_t g : cs.modified)
            if (const AssetEntry* e = db.FindByGuid(g);
                e && assets::IsAnimFamily(e->type)) {
                ctx_.SetAnimHotChanged();
                LEMON_LOG("Play 中动画资产已改（退 Play 后下次进 Play 生效）：%s",
                          e->relPath.c_str());
            }
    }
    db.SaveManifest();
    if (!cs.Empty())
        LEMON_LOG("资产重扫：+%zu ~%zu -%zu", cs.added.size(), cs.modified.size(),
                  cs.removed.size());
}

void EditorApp::OpenTilePaletteEditor(uint64_t guid) {
    // M9 批④：.tileset → TilePalette（Animation/AnimController 同款通道）
    if (PanelRegistry::Entry* en = panels_.FindEntry("TilePalette")) {
        auto* panel = static_cast<TilePalettePanel*>(en->panel);
        en->open = true;
        panel->SetTarget(guid);
        if (!ctx_.ActiveScene().HasTilemap()) ctx_.TileBrush().tilesetGuid = guid;
    }
}

void EditorApp::OpenAnimationEditor(uint64_t guid) {
    // M6a 批② T3：首个"资产 → 专用编辑面板"通道（05 §5 先例）。按名取注册表
    // 条目（AnimationPanel 是按需窗口：open 置位 + 设目标；装载惰性在面板 OnGui）
    // T3c 集归并：双击 .clip 时若已属某 .ani 集 → 开集工作台并选中该段（工作台
    // 是统一入口）；.ani 直接开集。集数量小 + 双击频度低 → 现场解析可接受。
    if (PanelRegistry::Entry* en = panels_.FindEntry("Animation")) {
        auto* panel = static_cast<AnimationPanel*>(en->panel);
        en->open = true;
        AssetDatabase& db = ctx_.Assets();
        if (const AssetEntry* e = db.FindByGuid(guid);
            e && !e->missing && e->type == AssetType::Clip) {
            for (const AssetEntry& s : db.Entries()) {
                if (s.type != AssetType::AnimSet || s.missing) continue;
                std::ifstream f(db.AbsolutePath(s), std::ios::binary);
                if (!f) continue;
                std::string text(
                    (std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
                const assets::AnimSetData set = assets::ParseAnimSetJson(text);
                bool member = false;
                for (const assets::AnimSetSeg& sg : set.segments)
                    if (sg.clipGuid == guid) member = true;
                if (member) {
                    panel->OpenSet(s.guid);
                    panel->SelectSegment(guid);
                    return;
                }
            }
        }
        // .ani 集容器：直接开集（2026-09-27 修复——此前误走 SetTarget 只设
        // targetGuid_，而面板集模式由 setGuid_ 驱动、剪辑模式要求 target 是 Clip：
        // 指向集资产的 targetGuid_ 两头不满足 → 空态文案；面板保留上次归并装载的
        // 集 = "显示历史内容"。曾在注释里宣称的"面板侧 OpenSet 语义"从未实现）
        if (const AssetEntry* se = db.FindByGuid(guid);
            se && !se->missing && se->type == AssetType::AnimSet) {
            panel->OpenSet(guid);
            panel->SelectSegment(0); // 装载后左列选首段（空集 = 清选）
            return;
        }
        // 裸 clip（T3-UX7 断路修复）：必须先清集态——SetTarget 只设 targetGuid_，
        // 而 OnGui 集模式优先（setGuid_ 非 0 时无视 targetGuid_）。曾因此：面板
        // 开着集时双击独立 clip"没反应"（集吃掉渲染）——真人实测报告。
        panel->OpenSet(0);
        panel->SetTarget(guid);
    }
}

void EditorApp::OpenAnimationCreateFromFolder(const std::string& relDir) {
    // M6a 批② T3b-5：文件夹右键入口——开向导文件夹页；落点跟随浏览器当前目录
    if (PanelRegistry::Entry* en = panels_.FindEntry("Animation")) {
        en->open = true;
        static_cast<AnimationPanel*>(en->panel)->StartCreateFromFolder(relDir,
                                                                       AssetBrowserDir());
    }
}

void EditorApp::OpenAnimationCreateSet(const std::string& relDir) {
    // M6a 批② T3c：空白区右键"新建动画集…"——开新建集弹窗（源目录随行，弹窗
    // 内可勾"并从源目录图片建首段"）；落点跟随浏览器当前目录。
    // （T3-UX7：文件夹右键的集入口已删——集都从 Animations 下建，用户实测定论）
    if (PanelRegistry::Entry* en = panels_.FindEntry("Animation")) {
        en->open = true;
        static_cast<AnimationPanel*>(en->panel)->StartCreateSet(relDir, AssetBrowserDir());
    }
}

void EditorApp::OpenAnimControllerEditor(uint64_t guid) {
    // M8 批⑨：.controller 双击 → 状态机工作台（Animation 通道同款——open 置位 +
    // 设目标）；EnsureLoaded 急切装载 = 窗口落位即有编辑态（无集归并形态：
    // controller 是独立资产）
    if (PanelRegistry::Entry* en = panels_.FindEntry("AnimController")) {
        en->open = true;
        AnimControllerPanel* panel = static_cast<AnimControllerPanel*>(en->panel);
        panel->SetTarget(guid);
        panel->EnsureLoaded(*this);
    }
}

void EditorApp::OpenAnimControllerCreate(const std::string& relDir) {
    // M8 批⑨：空白区右键"新建动画状态机…"——开面板空态新建表单；落点跟随
    // 浏览器当前目录（空 = ADR-013 D3 约定的 Assets/Controllers）
    if (PanelRegistry::Entry* en = panels_.FindEntry("AnimController")) {
        en->open = true;
        static_cast<AnimControllerPanel*>(en->panel)->StartCreate(relDir);
    }
}

void EditorApp::ClosePanel(const char* name) {
    if (PanelRegistry::Entry* en = panels_.FindEntry(name)) en->open = false;
}

const char* EditorApp::AssetBrowserDir() const {
    // ""（根）归一 "Assets"；assetPanel_ 未装配（极早期/无项目会话）兜底根
    static const char* kRoot = "Assets";
    if (!assetPanel_) return kRoot;
    const std::string& d = assetPanel_->CurrentDir();
    return (d.empty() || d == "Assets") ? kRoot : d.c_str();
}

// ------------------------------------------------ 项目/脚本管线（M4.5）----
// ---- M4.6b 日常编辑效率（§5）----
void EditorApp::CopySelection() {
    // §5-1：拷贝"选中子树的根"（祖先也在选中集内的跳过——整树由祖先携带）。
    // 树 JSON 经 SceneArchive（父子结构/组件全量；guid 由粘贴侧换新）
    entityClip_.clear();
    entityClipRootPos_.clear();
    ecs::Scene& s = ctx_.ActiveScene();
    for (ecs::Entity e : ctx_.Selection()) {
        if (e.IsNull() || !s.Alive(e)) continue;
        bool ancestorSelected = false;
        for (ecs::Entity a = e;;) {
            const ecs::Hierarchy* h = s.TryGet<ecs::Hierarchy>(a);
            if (!h || h->parent.IsNull() || !s.Alive(h->parent)) break;
            a = h->parent;
            if (ctx_.IsSelected(a)) {
                ancestorSelected = true;
                break;
            }
        }
        if (ancestorSelected) continue;
        entityClip_.push_back(ecs::SceneArchive::SaveEntityTree(s, e));
        Vec2 pos{0, 0};
        if (const ecs::Transform2D* t = s.TryGet<ecs::Transform2D>(e)) pos = t->pos;
        entityClipRootPos_.push_back(pos);
    }
    if (!entityClip_.empty())
        LEMON_LOG("已复制 %zu 个实体（子树结构随行，Ctrl+V 粘贴）", entityClip_.size());
}

void EditorApp::PasteClipboard() {
    if (entityClip_.empty() || ctx_.Playing()) return;
    const std::string before = ctx_.SnapshotSceneJson();
    ecs::Scene& s = ctx_.ActiveScene();
    bool any = false;
    for (size_t i = 0; i < entityClip_.size(); ++i) {
        ecs::Entity root = ecs::SceneArchive::LoadEntityTree(s, entityClip_[i]);
        if (root.IsNull()) continue;
        // 相对偏移：根整体 +24/+24（连续粘贴不与原件叠死；子树相对位置随序列化保留）
        if (s.Has<ecs::Transform2D>(root))
            s.Get<ecs::Transform2D>(root).pos = entityClipRootPos_[i] + Vec2{24.0f, 24.0f};
        ctx_.Select(root, any); // 粘贴根全进选择集（末位 = 主选中）
        any = true;
    }
    if (any) {
        ctx_.PushStructuralUndo("粘贴实体", before);
        LEMON_LOG("已粘贴 %zu 个实体（偏移 +24,+24）", entityClip_.size());
    }
}

const AssetEntry* EditorApp::ImportExternalFile(const std::string& absPath,
                                               const std::string& destDir) {
    // §5-3：OS 拖入窗口的文件 / 菜单导入选中的源文件 → 资产库。M11 批③（ADR-024
    // D2）合并两条入口：此前菜单导入恒落 Assets 根且同名静默覆盖，系统拖入才落
    // 浏览器当前目录并自动编号——现统一为「落当前目录（或调用方指定目录）+ 重名
    // 自动加序号」。
    namespace fs = std::filesystem;
    // SDL drop 路径是 UTF-8 契约；win 侧 fs::path(窄串) 按 ACP 解——中文文件名不
    // 归一会被误判"非文件"跳过（W6 2026-10-06 真机实抓，07 §3.5 ②）
    const std::string nativePath = Utf8ToAcp(absPath);
    std::error_code ec;
    if (!fs::is_regular_file(nativePath, ec)) {
        LEMON_WARN("导入跳过（非文件）：%s", absPath.c_str());
        return nullptr;
    }
    if (ctx_.Assets().ProjectRoot().empty()) {
        LEMON_ERROR("导入失败：未打开项目。文件 → 新建项目... 或 打开项目...");
        return nullptr;
    }
    // 落点：显式 destDir 优先，否则资源面板当前目录（面板不可见 = 根）；
    // Assets 之外的目录（Prefabs/ 等根级）归 Assets 根（ImportFile 的落点恒在资产目录）
    static const std::string kNoDir;
    const std::string& d =
        !destDir.empty() ? destDir : (assetPanel_ ? assetPanel_->CurrentDir() : kNoDir);
    std::string subDir; // ImportFile 的 relDest 相对 Assets/（"" = 根）
    if (d.rfind("Assets/", 0) == 0) subDir = d.substr(7);
    if (!subDir.empty() && subDir.back() != '/') subDir += '/';
    // 重名不覆盖：自动加序号（同名文件静默覆盖旧资产太危险）
    const std::string stem = fs::path(nativePath).stem().string();
    const std::string ext = fs::path(nativePath).extension().string();
    std::string relDest = subDir + stem + ext;
    for (int i = 2; ctx_.Assets().FindByPath("Assets/" + relDest); ++i)
        relDest = subDir + stem + " " + std::to_string(i) + ext;
    if (const AssetEntry* e = ctx_.Assets().ImportFile(nativePath, relDest)) {
        if (e->type == AssetType::Sprite) gpuAssets_.ImportSprite(*e);
        LEMON_LOG("已导入：%s（guid %016llx）", e->relPath.c_str(), (unsigned long long)e->guid);
        return e;
    }
    return nullptr;
}

} // namespace lemon::editor
