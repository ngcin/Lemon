// Lemon 编辑器 — --smoke-assets 冒烟（ADR-024 批④：资源面板 v2 真人操作链 + 截帧）
// 夹具：smoke-ui 同款空项目（--project <空目录>，SeedSmokeProject 播 Assets/smoke.png）
// + f4 加料（子目录 / 精灵 · UI 文档 · 样式 · 数据表），全程走真实导入管线。
// 注入节拍同 smoke-ui：位置与按键分开帧（ImGui 输入队列节流——同帧「位置变 + 键变」
// 按键推迟一帧）；点击 = 悬停 / 按下 / 松开三帧，位置逐帧重注（不注 = 跳回真实光标）。
// 段（帧号锚定，看门狗 --frames >= 660）：
//   A 标签切换（ImGui FocusWindow，同 smoke-ui）
//   B 停靠分隔条四拖（高 / 紧凑 / 极矮 / 复原——三档密度各截一帧；只记观察值）
//   C 目录树点行 → D 后退 / 前进 / 上级 → E 类型下拉（精灵 / 全部）
//   → F 列表 / 网格切换 → G 点选 · 全选 · Esc 清选 · Home/→ 移焦点（NavId 恒 0）
//   → H 搜索框（Ctrl+F 聚焦 → 打字过滤 → Esc 清空）
//   → I 空白处右键 → 新建 ▸ 文件夹 → 就地改名
//   → J F2 就地重命名（改盘）→ K 资产右键 → 重命名 → Esc 取消
//   → L 删除：单项即时（实体不误删）/ 文件夹弹确认（Esc 取消 → 再删 → 点确认）
//   → M 拖放移动（内容区卡片 → 目录树节点）
//   N 文件对话框 v2（ADR-024 批⑤，f312 起）：打开场景（类型不符灰显 / 类型下拉 / 收藏 /
//     上级·后退 / Ctrl+L 路径栏 / Backspace / 点选 + Enter 真打开）→ 选目录（Esc 取消 /
//     Enter 确认）→ 列表 · 排序 · 筛选 · Esc 分层 · 隐藏文件 · 新建文件夹改名 · 非法路径红字
//     → 另存覆盖确认（真写盘）→ 多选（Ctrl+A + Enter）。选目录 / 导入 / 多选走探针轮次
//    （SmokeAssetsPickerGate：只收结果不走业务），其余走真实菜单动作
// 断言 = 面板冒烟探针 + 盘上事实，不读界面文字。截帧：环境变量
// LEMON_SMOKE_ASSETS_SHOT_DIR=<dir> 时各段标注帧落交换链回读 PNG（纯观察项，
// 不进裁决；缺席 = 不录不取，零成本）。
#include "App/EditorApp.h"
#include "App/EditorAppSmoke.h" // kSmokeSpriteGuid
#include "App/EditorSettings.h" // LoadEditorSettings / EditorSettingsPath（对话框持久化断言）
#include "App/ImGuiBackend.h" // SetInputOverride / SetRightButtonOverride（注入）
#include "Assets/AssetDatabase.h"
#include "Core/Log.h"
#include "Localization/Localization.h"
#include "Panels/BuiltInPanels.h"
#include "Renderer/RHI.h"
#include "Tooling/ItemModel.h"
#include "Tooling/TestHooks.h"

#include "stb_image_write.h"

#include "imgui_internal.h" // FindWindowByName / DockNode（标签切换与停靠几何）

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace lemon::editor {
namespace {

namespace fs = std::filesystem;

// ---- 帧号表 ----
enum {
    kFSeed = 4,    // 加料 + RescanAssets
    kFFocus = 6,   // A：切 Assets 标签
    kFTab = 10,    // A 判定 + 截帧 01（默认停靠位）
    kFSplit = 13,  // B：分隔条四拖起点（每拖 11 帧 + 2 帧余量 = 13 帧一拍；
                   //    第 n 拖 f=kFSplit+13n，量高 / 截帧在其后第 12 帧）
    kFChain = 74,  // C–M 交互链起点
    kFDrag = 287,  // M：卡片 → 树节点拖放
    kFVerdict = 304,
    kFPicker = 312, // N：文件对话框段起点
};

struct AssetsSmoke {
    // 注入
    Vec2 pt{0, 0};             // 当前指针位（逐帧重注）
    bool injected = false;     // 本帧步骤已注入（帧末兜底不再重注）
    Vec2 park{100.0f, 450.0f}; // 空闲 / 截帧时的停针位（层级面板空白处）
    Vec2 dragFrom{0, 0};       // 分隔条拖拽起点（每拖首帧取样）
    std::string shotDir;       // LEMON_SMOKE_ASSETS_SHOT_DIR（空 = 不截帧）
    std::string shotName;      // 上一帧截帧名（本帧取回落盘）
    std::string textBuf;       // 动态文本注入的稳定缓冲（SetTextOverride 只存指针）
    // 判定原料
    size_t rootCount = 0;
    int entityCount = 0, focusHome = -1;
    ImGuiID navBefore = 0;
    // 断言位
    bool tabOk = false, treeOk = false, backOk = false, fwdOk = false, upOk = false;
    bool typeOk = false, typeAllOk = false, listOk = false, gridOk = false;
    bool selOk = false, allOk = false, escOk = false, keyOk = false;
    bool searchOk = false, searchClearOk = false;
    bool bgMenuOk = false, newFolderOk = false, newOk = false;
    bool renameStartOk = false, renameOk = false, assetMenuOk = false, renameMenuOk = false;
    bool renameCancelOk = false;
    bool delOneOk = false, delModalOk = false, delCancelOk = false, delFolderOk = false;
    bool moveOk = false;
    // 观察值：面板体高（默认 / 高 / 紧凑 / 极矮 / 复原）
    float body[5] = {0, 0, 0, 0, 0};
    // 对话框段断言位（N）
    bool pkOpenOk = false, pkGreyOk = false, pkTypeMenuOk = false, pkTypeAllOk = false,
         pkAllFileOk = false, pkTypeBackOk = false, pkFavOk = false, pkRecentOk = false,
         pkBackOk = false, pkPathOk = false, pkBsOk = false, pkFavNavOk = false,
         pkSelectOk = false, pkEnterOpenOk = false;
    bool pkEscOk = false, pkEnterOk = false;
    bool pkViewOk = false, pkSortOk = false, pkFilterOk = false, pkEscLayerOk = false,
         pkHiddenOk = false, pkNewFolderOk = false, pkRenameOk = false, pkPathBadOk = false,
         pkEsc2Ok = false;
    bool pkSaveOpenOk = false, pkOwWarnOk = false, pkOwEscOk = false, pkOwWarn2Ok = false,
         pkOwOk = false, pkOwWarn3Ok = false, pkOwCancelOk = false, pkEsc3Ok = false;
    bool owCancelOpenOk = false; // 覆盖确认点「取消」后对话框还开着
    bool pkMultiSelOk = false, pkMultiOk = false;
};
AssetsSmoke g_as;

// 对话框段的探针轮次（选目录 / 导入 / 多选在 EditorApp 侧没有业务分支）：结果只收不走业务
struct PickerProbe {
    bool on = false;
    PickerAction action = PickerAction::None;
    std::string path; // 单路径（选目录 / 单选）；多选 = paths
    std::vector<std::string> paths;
};
PickerProbe g_pp;

// 资产卡片登记键：assets.item.<guid hex>（缺省 = 夹具 smoke.png 的固定 guid）
std::string ItemKey(uint64_t guid = kSmokeSpriteGuid) {
    return "assets.item." + AssetDatabase::GuidToHex(guid);
}

// 三帧点击表：f 悬停 / f+1 按下 / f+2 松开。键 = 测试矩形登记名
struct Click {
    int f;
    std::string key;
};
// 首次调用即定型（条目键都是启动期常量：夹具 guid / 默认新建文件夹名）
const std::vector<Click>& Clicks() {
    static const std::vector<Click> c = {
        {74, "tree.Assets/sub"},          {80, "nav.back"},   {86, "nav.forward"},
        {92, "nav.up"},                   {98, "nav.type"},   {104, "type.sprite"},
        {111, "nav.type"},                {115, "type.all"},  {122, "view.list"},
        {129, "view.grid"},               {136, ItemKey()},   {181, "menu.new"},
        {186, "menu.new_folder"},         {205, ItemKey()},   {232, "menu.rename"},
        {251, "assets.folder.smoke_folder"}, {271, "menu.del.confirm"}, {279, "tree.Assets/Art"},
        // N：文件对话框（三帧点击同节拍）
        {318, "picker.cell3"},  {326, "picker.type"},      {332, "picker.type.1"},
        {340, "picker.cell3"},  {348, "picker.type"},      {352, "picker.type.0"},
        {360, "picker.star"},   {368, "picker.up"},        {376, "picker.back"},
        {404, "picker.fav.0"},  {412, "picker.tile0"},     {462, "picker.list"},
        {472, "picker.sort"},   {476, "picker.sort.size"}, {482, "picker.filter"},
        {500, "picker.hidden"}, {508, "picker.grid"},      {512, "picker.newfolder"},
        {580, "picker.overwrite"}, {600, "picker.overwrite.cancel"},
    };
    return c;
}

struct Chord {
    int f, mods, key;
};
constexpr Chord kChords[] = {
    {144, (int)ImGuiMod_Ctrl, ImGuiKey_A}, {148, 0, ImGuiKey_Escape},
    {152, 0, ImGuiKey_Home},               {154, 0, ImGuiKey_RightArrow},
    {158, (int)ImGuiMod_Ctrl, ImGuiKey_F}, {168, 0, ImGuiKey_Escape},
    {199, 0, ImGuiKey_Enter},              {210, 0, ImGuiKey_F2},
    {219, 0, ImGuiKey_Enter},              {240, 0, ImGuiKey_Escape},
    {246, 0, ImGuiKey_Delete},             {257, 0, ImGuiKey_Delete},
    {262, 0, ImGuiKey_Escape},             {268, 0, ImGuiKey_Delete},
    // N：Ctrl+L 路径栏 / Enter 主按钮 / Backspace 上级 / Esc 逐层退出
    {384, (int)ImGuiMod_Ctrl, ImGuiKey_L}, {392, 0, ImGuiKey_Enter},
    {398, 0, ImGuiKey_Backspace},          {420, 0, ImGuiKey_Enter},
    {436, 0, ImGuiKey_Escape},             {448, 0, ImGuiKey_Enter},
    {494, 0, ImGuiKey_Escape},             {524, 0, ImGuiKey_Enter},
    {530, (int)ImGuiMod_Ctrl, ImGuiKey_L}, {538, 0, ImGuiKey_Enter},
    {546, 0, ImGuiKey_Escape},             {560, 0, ImGuiKey_Enter},
    {568, 0, ImGuiKey_Escape},             {574, 0, ImGuiKey_Enter},
    {594, 0, ImGuiKey_Enter},              {608, 0, ImGuiKey_Escape},
    {624, (int)ImGuiMod_Ctrl, ImGuiKey_A}, {630, 0, ImGuiKey_Enter},
};
struct Text {
    int f;
    const char* utf8;
};
// 文本 = 焦点落位后第 3 帧起（输入框激活当帧丢字符：is_active 在激活前取样）
constexpr Text kTexts[] = {{161, "hero"},        {195, "smoke_folder"}, {215, "smoke_renamed"},
                           {486, "Level"},       {520, "smoke_dir"},    {534, "/nonexistent/lemon-smoke-path"}};
// 右键（悬停 / 按下 / 松开）：174 = 内容区空白处，225 = 资产卡片
constexpr int kRightClicks[] = {174, 225};

// 截帧表（捕获帧；取回 + 落盘在下一帧）
struct Shot {
    int f;
    const char* name;
};
constexpr Shot kShots[] = {
    {10, "01-root-default"},    {25, "02-tall"},            {38, "03-compact"},
    {51, "04-tiny"},            {78, "06-tree-sub"},        {102, "07-type-menu"},
    {127, "08-list"},           {142, "09-selected"},       {165, "10-search"},
    {179, "11-blank-menu"},     {193, "12-new-folder"},     {230, "13-asset-menu"},
    {249, "14-after-delete"},   {260, "15-delete-confirm"}, {301, "16-after-move"},
    {316, "17-picker-open-scene"}, {330, "18-picker-type-menu"}, {434, "19-picker-dir-mode"},
    {470, "20-picker-list"},    {492, "21-picker-filter"},  {556, "22-picker-save"},
    {566, "23-picker-overwrite"}, {622, "24-picker-multi"},
};
const char* ShotName(int f) {
    for (const Shot& s : kShots)
        if (s.f == f) return s.name;
    return nullptr;
}

bool Exists(const fs::path& p) {
    std::error_code ec;
    return fs::exists(p, ec);
}
bool IsRegular(const fs::path& p) {
    std::error_code ec;
    return fs::is_regular_file(p, ec);
}
bool IsDir(const fs::path& p) {
    std::error_code ec;
    return fs::is_directory(p, ec);
}
bool Contains(const std::vector<std::string>& v, const std::string& s) {
    return std::find(v.begin(), v.end(), s) != v.end();
}
/// 路径比较：先比字面，再比盘上同一性（/tmp ↔ /private/tmp 这类符号链接）
bool SamePath(const std::string& a, const fs::path& b) {
    std::error_code ec;
    if (fs::path(a).lexically_normal() == b.lexically_normal()) return true;
    return fs::exists(fs::path(a), ec) && fs::equivalent(fs::path(a), b, ec);
}
std::string ReadFile(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
bool AnyPopup() {
    return ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
}
Vec2 Mix(const Vec2& a, const Vec2& b, float t) {
    return Vec2{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
}

} // namespace

// ---- glue 相位（BuildUI 前）：注入 + 判定 ----
void EditorApp::SmokeAssetsFrame(uint64_t frame) {
    if (!launchCopy_.smokeAssets) return;
    if (frame == 2) {
        forceDefaultLayout_ = true; // 注入不吃 ini 漂移账（同 smoke-ui / smoke-drag）
        if (const char* dir = std::getenv("LEMON_SMOKE_ASSETS_SHOT_DIR")) g_as.shotDir = dir;
        return;
    }
    if (frame == kFSeed) {
        // 夹具加料：子目录各一精灵 + UI 文档 / 样式 + 数据表（最小合法体——导入器按
        // 类型走真实路径，不制造红字）
        std::error_code ec;
        const fs::path dir = fs::path(launchCopy_.projectDir) / "Assets";
        for (const char* d : {"sub", "Art", "UI", "tables"}) fs::create_directories(dir / d, ec);
        for (const char* f : {"sub/other.png", "Art/hero.png", "Art/tiles.png"})
            fs::copy_file(dir / "smoke.png", dir / f, fs::copy_options::overwrite_existing, ec);
        {
            std::ofstream f(dir / "UI" / "menu.rml");
            f << "<rml>\n<head><title>menu</title></head>\n<body/>\n</rml>\n";
        }
        {
            std::ofstream f(dir / "UI" / "theme.rcss");
            f << "/* smoke-assets 夹具样式 */\nbody { font-size: 16dp; }\n";
        }
        {
            std::ofstream f(dir / "tables" / "items.tab");
            f << "{\n  \"name\": \"items\",\n  \"rows\": [[\"id\", \"cost\"], [\"a\", \"1\"]]\n}\n";
        }
        // 防线①（ADR-024 追记）：低 32 位同值并排——twin.clip 与 smoke.png 低 32 位同为
        // 0x10e9f2c8、完整 guid 不同（异类型：同域低 32 位体检不会红）。两张卡同屏，
        // 后续注入悬停 smoke.png 的帧即让「低 32 位 ID」冲突现形；末段 g_imguiErrorCount
        // 清零 = 本防线断言（旧卡片 PushID((int)guid) 形态必红）。
        {
            std::ofstream f(dir / "twin.clip");
            f << "{\n  \"schemaVersion\": 1,\n  \"name\": \"twin\",\n  \"fps\": 8,\n"
                 "  \"loop\": true,\n  \"frames\": [{\"sheet\": \""
              << AssetDatabase::GuidToHex(kSmokeSpriteGuid) << "\", \"cell\": 0}]\n}\n";
        }
        {
            std::ofstream f(dir / "twin.clip.meta");
            f << "{\n  \"guid\": \"aaaabbbb10e9f2c8\",\n  \"type\": \"clip\",\n"
                 "  \"hash\": 0,\n  \"importedAt\": 0\n}\n";
        }
        RescanAssets();
        // 对话框段夹具（项目根下、Assets 之外——不进资产库，不动面板段计数）：非场景文本 +
        // 隐藏文件（真场景在对话框段开头存，见 case 312）
        const fs::path scenes = fs::path(launchCopy_.projectDir) / "Scenes";
        fs::create_directories(scenes / "Sub", ec);
        fs::create_directories(fs::path(launchCopy_.projectDir) / "Builds", ec);
        {
            std::ofstream f(scenes / "notes.txt");
            f << "not a scene\n";
        }
        {
            std::ofstream f(scenes / ".hidden.txt");
            f << "hidden\n";
        }
        return;
    }
    if (frame == kFFocus) { // A：切 Assets 标签（非活动标签的面板体不绘制）
        if (ImGuiWindow* w = ImGui::FindWindowByName("Assets")) ImGui::FocusWindow(w);
    }
    if (!assetPanel_) return;
    AssetBrowserPanel& panel = *assetPanel_;
    const fs::path proj = fs::path(launchCopy_.projectDir);
    const fs::path assets = proj / "Assets";
    const fs::path scenes = proj / "Scenes", builds = proj / "Builds";
    const fs::path assetsSub = assets / "sub";
    const auto center = [](const std::string& key) -> Vec2 {
        ImVec2 mn, mx;
        if (!key.empty() && testhooks::Find(key.c_str(), mn, mx))
            return Vec2{(mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f};
        return Vec2{-1.0e9f, -1.0e9f};
    };
    const auto move = [&](const Vec2& p) {
        g_as.pt = p;
        ui_->SetInputOverride(p.x, p.y, -1);
        g_as.injected = true;
    };
    const auto down = [&]() {
        ui_->SetInputOverride(g_as.pt.x, g_as.pt.y, 1);
        g_as.injected = true;
    };
    const auto up = [&]() {
        ui_->SetInputOverride(g_as.pt.x, g_as.pt.y, 0);
        g_as.injected = true;
    };
    // 按下 → 7 帧匀速 → 目标处停 1 帧 → 松开（smoke-ui 拖拽同款节拍：过短 DnD 不激活）
    const auto drag = [&](int f0, const Vec2& from, const Vec2& to, bool reread) {
        const int step = (int)frame - f0;
        if (step < 0 || step > 10) return;
        if (step == 0)
            move(from);
        else if (step == 1)
            down();
        else if (step <= 8)
            move(Mix(from, to, (float)(step - 1) / 7.0f));
        else if (step == 9)
            move(reread ? center("tree.Assets/sub") : to); // 拖拽启动会挪目标：松手前重读
        else
            up();
    };

    g_as.injected = false;
    if (frame >= kFSplit && frame <= kFSplit + 3 * 13 + 10 &&
        (frame - kFSplit) % 13 <= 10) {
        // B：停靠分隔条四拖（上 300 → 下 345 → 下 70 → 上 115 = 复原）。分隔条 = 底部
        ImGuiWindow* w = ImGui::FindWindowByName("Assets");
        if (w && w->DockNode && w->DockNode->HostWindow) {
            const int nth = (int)((frame - kFSplit) / 13);
            static const float kDy[4] = {-300.0f, 345.0f, 70.0f, -115.0f};
            // 分隔条 = 本节点顶边上沿（节点矩形含标签栏：顶边即与中央区的分界）
            if ((frame - kFSplit) % 13 == 0) // 起点只在本拖首帧取样：分隔条跟着指针走，
                g_as.dragFrom = {w->Rect().GetCenter().x, w->DockNode->Pos.y - 1.0f}; // 逐帧重取 = 追着自己跑
            const Vec2 start = g_as.dragFrom;
            drag(kFSplit + nth * 13, start, Vec2{start.x, start.y + kDy[nth]}, false);
        }
    } else {
        for (const Click& c : Clicks())
            if (frame >= (uint64_t)c.f && frame <= (uint64_t)c.f + 2) {
                const int step = (int)(frame - (uint64_t)c.f);
                if (step == 0)
                    move(center(c.key));
                else if (step == 1)
                    down();
                else
                    up();
            }
        for (const Chord& c : kChords)
            if ((int)frame == c.f) ui_->SetKeyChordOverride(c.mods, c.key);
        for (const Text& t : kTexts)
            if ((int)frame == t.f) ui_->SetTextOverride(t.utf8);
        for (const int rf : kRightClicks)
            if (frame >= (uint64_t)rf && frame <= (uint64_t)rf + 2) {
                const int step = (int)(frame - (uint64_t)rf);
                if (step == 0) {
                    if (rf == 225) {
                        move(center(ItemKey()));
                    } else { // 空白处 = 内容区右下角内侧（避开常驻滚动条）
                        ImGuiWindow* content = nullptr;
                        ImGuiWindow* aw = ImGui::FindWindowByName("Assets");
                        for (ImGuiWindow* c : ImGui::GetCurrentContext()->Windows)
                            if (aw && c->ParentWindowInBeginStack == aw && c->WasActive &&
                                std::strstr(c->Name, "/content_"))
                                content = c;
                        if (content)
                            move(Vec2{content->Rect().Max.x - ImGui::GetStyle().ScrollbarSize -
                                          40.0f,
                                      content->Rect().Max.y - 14.0f});
                        else
                            move(g_as.park);
                    }
                } else {
                    ui_->SetInputOverride(g_as.pt.x, g_as.pt.y, -1);
                    ui_->SetRightButtonOverride(step == 1 ? 1 : 0);
                    g_as.injected = true;
                }
            }
        // M：内容区卡片 → 目录树节点（目标树行 f278 起、源卡片键就绪后才开始）
        if (frame >= kFDrag && frame <= kFDrag + 10) {
            std::string heroKey;
            if (const AssetEntry* e = ctx_.Assets().FindByPath("Assets/Art/hero.png");
                e && !e->missing)
                heroKey = ItemKey(e->guid);
            const Vec2 from = center(heroKey);
            if (from.x > -1.0e8f && center("tree.Assets/sub").x > -1.0e8f)
                drag(kFDrag, from, center("tree.Assets/sub"), true);
        }
        switch ((int)frame) {
            case 10: // 面板体在绘（加料后条目齐）∧ 标签可见
            case 25: case 38: case 51: case 64: {
                ImGuiWindow* w = ImGui::FindWindowByName("Assets");
                g_as.body[((int)frame - 10) / 13] = w ? w->InnerRect.GetHeight() : 0.0f;
                if (frame == 10) g_as.tabOk = w && w->DockTabIsVisible && panel.ItemsForTest().size() >= 6;
                break;
            }
            case 74:
                g_as.rootCount = panel.ItemsForTest().size();
                g_as.entityCount = (int)ctx_.ActiveScene().AliveCount();
                break;
            case 78: g_as.treeOk = panel.CurrentDir() == "Assets/sub"; break;
            case 84:
                g_as.backOk = panel.CurrentDir().empty() && panel.CanGoForwardForTest();
                break;
            case 90:
                g_as.fwdOk = panel.CurrentDir() == "Assets/sub" && panel.CanGoBackForTest();
                break;
            case 96: g_as.upOk = panel.CurrentDir().empty(); break;
            case 109: { // 类型过滤：只剩精灵，文件夹仍在列
                bool only = true;
                for (const av::ViewItem& it : panel.ItemsForTest())
                    if (!it.isDir && it.type != AssetType::Sprite) only = false;
                g_as.typeOk =
                    panel.TypeFilterForTest() == 1 && only && !panel.ItemsForTest().empty();
                break;
            }
            case 120:
                g_as.typeAllOk = panel.TypeFilterForTest() == 0 &&
                                 panel.ItemsForTest().size() == g_as.rootCount;
                break;
            case 127: g_as.listOk = panel.ListViewForTest(); break;
            case 134: g_as.gridOk = !panel.ListViewForTest(); break;
            case 142: // 单击只选中、不创建实体（双击才是主操作）
                g_as.selOk = panel.SelCountForTest() == 1 &&
                             (int)ctx_.ActiveScene().AliveCount() == g_as.entityCount;
                break;
            case 146: g_as.allOk = panel.SelCountForTest() == panel.ItemsForTest().size(); break;
            case 150: g_as.escOk = panel.SelCountForTest() == 0; break;
            case 152: g_as.navBefore = panel.NavIdForTest(); break; // Home 帧（取样在按键前）
            case 154: g_as.focusHome = panel.FocusIndexForTest(); break;
            case 156: // 焦点项首 → 右移一格；ImGui 条目导航没动（NavId 不变）
                g_as.keyOk = panel.NavIdForTest() == g_as.navBefore && g_as.focusHome == 0 &&
                             panel.FocusIndexForTest() ==
                                 std::min(1, (int)panel.ItemsForTest().size() - 1);
                break;
            case 165: { // 搜索：范围 = 当前目录及子目录，名称含「hero」只此一件
                const auto& items = panel.ItemsForTest();
                g_as.searchOk =
                    panel.CurrentDir().empty() && items.size() == 1 && items[0].name == "hero.png";
                break;
            }
            case 172: g_as.searchClearOk = panel.ItemsForTest().size() == g_as.rootCount; break;
            case 179: g_as.bgMenuOk = AnyPopup(); break;
            case 193:
                g_as.newFolderOk = IsDir(assets / loc::tr("assets.new_folder_name")) &&
                                   panel.RenameActiveForTest();
                break;
            case 203:
                g_as.newOk = IsDir(assets / "smoke_folder") &&
                             !Exists(assets / loc::tr("assets.new_folder_name")) &&
                             !panel.RenameActiveForTest();
                break;
            case 213: g_as.renameStartOk = panel.RenameActiveForTest(); break;
            case 223:
                g_as.renameOk = IsRegular(assets / "smoke_renamed.png") &&
                                !Exists(assets / "smoke.png") && !panel.RenameActiveForTest();
                break;
            case 230: g_as.assetMenuOk = AnyPopup(); break;
            case 238: g_as.renameMenuOk = panel.RenameActiveForTest(); break;
            case 244:
                g_as.renameCancelOk =
                    !panel.RenameActiveForTest() && IsRegular(assets / "smoke_renamed.png");
                break;
            case 249: // 单项即时删除；焦点在资源面板 = 场景实体不被 Delete 误伤
                g_as.delOneOk = !Exists(assets / "smoke_renamed.png") &&
                                !panel.DeleteConfirmForTest() &&
                                !ctx_.Assets().FindByPath("Assets/smoke_renamed.png") &&
                                (int)ctx_.ActiveScene().AliveCount() == g_as.entityCount;
                break;
            case 260: g_as.delModalOk = panel.DeleteConfirmForTest(); break;
            case 266:
                g_as.delCancelOk = !panel.DeleteConfirmForTest() && IsDir(assets / "smoke_folder");
                break;
            case 277:
                g_as.delFolderOk =
                    !panel.DeleteConfirmForTest() && !IsDir(assets / "smoke_folder");
                break;
            case 301: // 移动 = 同 guid 换路径（引用不丢）
                g_as.moveOk = IsRegular(assets / "sub" / "hero.png") &&
                              !Exists(assets / "Art" / "hero.png") &&
                              ctx_.Assets().FindByPath("Assets/sub/hero.png") != nullptr;
                break;
            // ================= N：文件对话框 v2（ADR-024 批⑤）=================
            case 312: { // 真场景夹具（空场景走真实序列化；面板段删掉的精灵仍被播种场景引用，
                       // 带着它开 / 存会报悬空引用）→ 打开场景（真实菜单动作）：起始目录 =
                       // 当前场景父目录
                ctx_.NewScene();
                ctx_.SaveScene((scenes / "Level1.scene").string());
                ctx_.SaveScene((scenes / "Level2.scene").string());
                ctx_.dirty = false;
                MenuOpenScene();
                break;
            }
            case 316: // 四项：Sub · Level1 · Level2 · notes（隐藏文件不在列）
                g_as.pkOpenOk = picker_.IsOpenForTest() && picker_.DirForTest() == scenes.string() &&
                                picker_.ItemsForTest().size() == 4;
                break;
            case 324: // 类型不符（notes.txt）：点了不回填文件名、对话框不关
                g_as.pkGreyOk = picker_.IsOpenForTest() && picker_.FileNameForTest().empty();
                break;
            case 330: { // 类型下拉开着：两项（该类型 / 所有文件）
                ImVec2 mn, mx;
                g_as.pkTypeMenuOk = testhooks::Find("picker.type.0", mn, mx) &&
                                    testhooks::Find("picker.type.1", mn, mx);
                break;
            }
            case 338: // 「所有文件」不隐藏，照常 4 项
                g_as.pkTypeAllOk = picker_.TypeFilterForTest() == 1 &&
                                   picker_.ItemsForTest().size() == 4;
                break;
            case 346: // 「所有文件」下 notes.txt 可选 = 回填文件名
                g_as.pkAllFileOk = picker_.FileNameForTest() == "notes.txt";
                break;
            case 358: g_as.pkTypeBackOk = picker_.TypeFilterForTest() == 0; break;
            case 366: { // 收藏当前目录：写进设置档（冒烟改道的临时文件，不是用户真设置）
                const EditorSettings es = LoadEditorSettings();
                g_as.pkFavOk = Contains(es.picker.favorites, scenes.string()) &&
                               EditorSettingsPath().find("lemon-smoke-editor-settings") !=
                                   std::string::npos;
                break;
            }
            case 374: // 上级 = 项目根，进「最近」
                g_as.pkRecentOk = picker_.DirForTest() == proj.string() &&
                                  !picker_.RecentForTest().empty() &&
                                  picker_.RecentForTest().front() == proj.string();
                break;
            case 382: // 后退 = 回 Scenes；「最近」最新一条 = Scenes
                g_as.pkBackOk = picker_.DirForTest() == scenes.string() &&
                                picker_.RecentForTest().front() == scenes.string();
                break;
            case 388: // 路径栏（Ctrl+L 已聚焦）：缓冲要活到 BeginFrame 消费
                g_as.textBuf = builds.string();
                ui_->SetTextOverride(g_as.textBuf.c_str());
                break;
            case 396: g_as.pkPathOk = picker_.DirForTest() == builds.string() &&
                                      !picker_.PathBadForTest(); break; // 回车直达
            case 402: g_as.pkBsOk = picker_.DirForTest() == proj.string(); break; // Backspace = 上级
            case 410: // 侧栏「收藏」条目 = 跳转
                g_as.pkFavNavOk = picker_.DirForTest() == scenes.string();
                break;
            case 418: g_as.pkSelectOk = picker_.FileNameForTest() == "Level1.scene"; break;
            case 424: // Enter = 主按钮 → ctx.OpenScene（EditorApp 选择器分支，真打开）
                g_as.pkEnterOpenOk =
                    !picker_.IsOpenForTest() && SamePath(ctx_.ScenePath(), scenes / "Level1.scene");
                break;
            // ---- 选目录模式：Esc 取消 / Enter 确认（探针轮次）----
            case 430:
                g_pp.on = true;
                picker_.OpenDir(loc::tr("picker.open_project_title"), proj.string());
                break;
            case 440:
                g_as.pkEscOk = !picker_.IsOpenForTest() && g_pp.action == PickerAction::Cancel &&
                               g_pp.paths.empty();
                break;
            case 442:
                g_pp.on = true;
                picker_.OpenDir(loc::tr("picker.open_project_title"), proj.string());
                break;
            case 452: // Enter = 「选择此目录」= 返回当前目录
                g_as.pkEnterOk = !picker_.IsOpenForTest() && g_pp.action == PickerAction::Open &&
                                 !g_pp.path.empty() && SamePath(g_pp.path, proj);
                break;
            // ---- 列表 · 排序 · 筛选 · Esc 分层 · 隐藏文件 · 新建文件夹 · 非法路径 ----
            case 456: // 导入（任意类型；探针轮次——真导入会把文件拷进资产库）
                g_pp.on = true;
                picker_.Open(loc::tr("picker.import_asset"), scenes.string(), PickerKind::Import);
                break;
            case 468: { // 列表视图：会话态 + 设置档同步
                const EditorSettings es = LoadEditorSettings();
                g_as.pkViewOk = picker_.ListViewForTest() && es.picker.listView;
                break;
            }
            case 480: { // 按大小降序（目录恒在前）；排序键持久化
                const EditorSettings es = LoadEditorSettings();
                const auto& items = picker_.ItemsForTest();
                bool desc = true;
                for (size_t i = 1; i < items.size(); ++i)
                    if (!items[i - 1].isDir && !items[i].isDir && items[i - 1].size < items[i].size)
                        desc = false;
                g_as.pkSortOk = es.picker.sort == "size" && desc && items.size() == 4;
                break;
            }
            case 490: g_as.pkFilterOk = picker_.ItemsForTest().size() == 2; break; // 名称筛选
            case 498: // 筛选框里的 Esc = 清筛选词，对话框不关（分层退出）
                g_as.pkEscLayerOk = picker_.IsOpenForTest() && picker_.ItemsForTest().size() == 4;
                break;
            case 506: g_as.pkHiddenOk = picker_.ItemsForTest().size() == 5; break; // .hidden.txt 进列
            case 518: { // 新建文件夹：本地化缺省名 + 就地重命名框
                ImVec2 mn, mx;
                g_as.pkNewFolderOk = IsDir(scenes / loc::tr("fp.new_folder_name")) &&
                                     testhooks::Find("picker.renameInput", mn, mx);
                break;
            }
            case 528: // 回车提交改名
                g_as.pkRenameOk = IsDir(scenes / "smoke_dir") &&
                                  !Exists(scenes / loc::tr("fp.new_folder_name"));
                break;
            case 542: // 不存在的路径：红字、留在框里、对话框不关、目录不变
                g_as.pkPathBadOk = picker_.PathBadForTest() && picker_.IsOpenForTest() &&
                                   picker_.DirForTest() == scenes.string();
                break;
            case 550: // 路径框里的 Esc = 取消对话框（文本框不算一层）
                g_as.pkEsc2Ok = !picker_.IsOpenForTest() && g_pp.action == PickerAction::Cancel;
                break;
            // ---- 另存覆盖确认（真实菜单动作 + 真写盘）----
            case 552: { // 盘上换成哨兵：「覆盖保存」后内容必须变回真场景
                std::ofstream f(scenes / "Level1.scene", std::ios::trunc);
                f << "SENTINEL";
                MenuSaveSceneAs();
                break;
            }
            case 556: { // 预填文件名 = 当前场景名；起始目录 = 其父目录
                ImVec2 mn, mx;
                g_as.pkSaveOpenOk = picker_.IsOpenForTest() && SamePath(picker_.DirForTest(), scenes) &&
                                    picker_.FileNameForTest() == "Level1.scene" &&
                                    testhooks::Find("picker.name", mn, mx);
                break;
            }
            case 564: // 第一次「保存」不落盘：底部条变警示行
                g_as.pkOwWarnOk = picker_.OverwriteForTest() && picker_.IsOpenForTest() &&
                                  ReadFile(scenes / "Level1.scene") == "SENTINEL";
                break;
            case 572: // Esc = 退出覆盖确认（名字还在，对话框不关）
                g_as.pkOwEscOk = !picker_.OverwriteForTest() && picker_.IsOpenForTest();
                break;
            case 578: g_as.pkOwWarn2Ok = picker_.OverwriteForTest(); break;
            case 586: // 「覆盖保存」→ ctx.SaveScene 真写盘
                g_as.pkOwOk = !picker_.IsOpenForTest() &&
                              ReadFile(scenes / "Level1.scene") != "SENTINEL" &&
                              IsRegular(scenes / "Level1.scene");
                break;
            case 588: MenuSaveSceneAs(); break;
            case 598: g_as.pkOwWarn3Ok = picker_.OverwriteForTest(); break;
            case 606: g_as.owCancelOpenOk = picker_.IsOpenForTest(); break; // 覆盖确认上的「取消」
            case 612: // 「取消」= 回到编辑（对话框还开着）；随后的 Esc 才关对话框
                g_as.pkOwCancelOk = g_as.pkOwWarn3Ok && g_as.owCancelOpenOk &&
                                    ReadFile(scenes / "Level1.scene") != "SENTINEL";
                g_as.pkEsc3Ok = !picker_.IsOpenForTest();
                break;
            // ---- 多选图片（探针）：Ctrl+A 全选可选文件 + Enter 确认 ----
            case 618:
                g_pp.on = true;
                picker_.OpenMulti(loc::tr("anim.io.pick_images_title"), assetsSub.string(),
                                  {".png", ".jpg", ".jpeg", ".bmp"});
                break;
            case 628:
                g_as.pkMultiSelOk = picker_.MultiSelCountForTest() == 2; // hero.png + other.png
                break;
            case 634: { // 按显示序返回（此刻排序键 = 大小 → 只比集合）
                const bool hero = Contains(g_pp.paths, (assetsSub / "hero.png").string()),
                           other = Contains(g_pp.paths, (assetsSub / "other.png").string());
                g_as.pkMultiOk = !picker_.IsOpenForTest() && g_pp.action == PickerAction::Open &&
                                 g_pp.paths.size() == 2 && hero && other;
                break;
            }
            default: break;
        }
    }
    // 停针：本帧没有步骤注入指针 = 回空闲位（截帧不带悬停高亮 / 提示气泡）
    if (!g_as.injected) move(g_as.park);
    if (std::getenv("LEMON_SMOKE_ASSETS_DEBUG") && frame >= kFPicker) { // 排障：对话框段逐帧态
        ImGuiIO& io = ImGui::GetIO();
        std::printf("[pk dbg] f=%u open=%d dir='%s' items=%zu name='%s' type=%d list=%d bad=%d "
                    "ow=%d sel=%zu activeId=%llx textIn=%d path='%s'\n",
                    (unsigned)frame, picker_.IsOpenForTest() ? 1 : 0,
                    picker_.DirForTest().c_str(), picker_.ItemsForTest().size(),
                    picker_.FileNameForTest().c_str(), picker_.TypeFilterForTest(),
                    picker_.ListViewForTest() ? 1 : 0, picker_.PathBadForTest() ? 1 : 0,
                    picker_.OverwriteForTest() ? 1 : 0, picker_.MultiSelCountForTest(),
                    (unsigned long long)ImGui::GetCurrentContext()->ActiveId, io.WantTextInput ? 1 : 0,
                    picker_.PathBufForTest().c_str());
    }
    if (std::getenv("LEMON_SMOKE_ASSETS_DEBUG")) { // 排障：逐帧面板态 + 焦点 / 输入态
        ImGuiContext& g = *ImGui::GetCurrentContext();
        ImGuiIO& io = ImGui::GetIO();
        std::printf("[smoke-assets dbg] f=%u dir='%s' sel=%zu items=%zu focusIdx=%d navId=%llx "
                    "activeId=%llx dnd=%d textIn=%d navWin='%s' mouse=(%.0f,%.0f) down=%d\n",
                    (unsigned)frame, panel.CurrentDir().c_str(), panel.SelCountForTest(),
                    panel.ItemsForTest().size(), panel.FocusIndexForTest(),
                    (unsigned long long)g.NavId, (unsigned long long)g.ActiveId,
                    g.DragDropActive ? 1 : 0, io.WantTextInput ? 1 : 0, g.NavWindow ? g.NavWindow->Name : "(null)",
                    io.MousePos.x, io.MousePos.y, io.MouseDown[0] ? 1 : 0);
    }
}

// ---- 渲染段：截帧表命中的帧录交换链（取回在下一帧 Sample）----
void EditorApp::SmokeAssetsCapture(rhi::CommandList& cl, uint64_t frame) {
    if (g_as.shotDir.empty() || !ShotName((int)frame)) return;
    cl.DebugRecordCapture();
}

// ---- present 后：取回上一帧截帧 + 落盘（纯观察项：失败只记日志）----
void EditorApp::SmokeAssetsSample(uint64_t frame) {
    if (g_as.shotDir.empty()) return;
    const char* name = ShotName((int)frame - 1);
    if (!name) return;
    std::vector<uint8_t> px;
    uint32_t w = 0, h = 0;
    if (!device_->DebugFetchCapture(px, w, h) || px.empty()) {
        LEMON_WARN("smoke-assets: 截帧 %s 回读失败", name);
        return;
    }
    std::error_code ec;
    fs::create_directories(g_as.shotDir, ec);
    const std::string path = g_as.shotDir + "/" + name + ".png";
    if (stbi_write_png(path.c_str(), (int)w, (int)h, 4, px.data(), (int)w * 4))
        LEMON_LOG("smoke-assets: 截帧 %s（%ux%u）", path.c_str(), w, h);
}

bool EditorApp::SmokeAssetsPickerGate(const PickerResult& r) {
    if (!g_pp.on) return false;
    g_pp.on = false;
    g_pp.action = r.action;
    g_pp.path = r.path;
    g_pp.paths = r.paths;
    return true;
}

bool EditorApp::SmokeAssetsVerdict() {
    const int body0 = (int)g_as.body[0], body1 = (int)g_as.body[1], body2 = (int)g_as.body[2],
              body3 = (int)g_as.body[3], body4 = (int)g_as.body[4];
    // 防线①：twin.clip 与 smoke.png 低 32 位同值并排——任一见 ID 冲突即红
    const bool idOk = g_imguiErrorCount == 0;
    const bool all = g_as.tabOk && g_as.treeOk && g_as.backOk && g_as.fwdOk && g_as.upOk &&
                     g_as.typeOk && g_as.typeAllOk && g_as.listOk && g_as.gridOk &&
                     g_as.selOk && g_as.allOk && g_as.escOk && g_as.keyOk && g_as.searchOk &&
                     g_as.searchClearOk && g_as.bgMenuOk && g_as.newFolderOk && g_as.newOk &&
                     g_as.renameStartOk && g_as.renameOk && g_as.assetMenuOk &&
                     g_as.renameMenuOk && g_as.renameCancelOk && g_as.delOneOk &&
                     g_as.delModalOk && g_as.delCancelOk && g_as.delFolderOk && g_as.moveOk &&
                     idOk;
    std::printf("[lemon] smoke-assets: tab=%d tree=%d back=%d fwd=%d up=%d type=%d/%d "
                "view=%d/%d sel=%d/%d/%d key=%d search=%d/%d menu=%d/%d new=%d/%d "
                "rename=%d/%d/%d/%d del=%d/%d/%d/%d move=%d id=%d body=%d/%d/%d/%d/%d => %s\n",
                g_as.tabOk, g_as.treeOk, g_as.backOk, g_as.fwdOk, g_as.upOk, g_as.typeOk,
                g_as.typeAllOk, g_as.listOk, g_as.gridOk, g_as.selOk, g_as.allOk, g_as.escOk,
                g_as.keyOk, g_as.searchOk, g_as.searchClearOk, g_as.bgMenuOk,
                g_as.assetMenuOk, g_as.newFolderOk, g_as.newOk, g_as.renameStartOk,
                g_as.renameOk, g_as.renameMenuOk, g_as.renameCancelOk, g_as.delOneOk,
                g_as.delModalOk, g_as.delCancelOk, g_as.delFolderOk, g_as.moveOk, idOk, body0,
                body1, body2, body3, body4, all ? "OK" : "FAIL");
    // ---- 对话框段：通过数 + 失败项名（逐位打印太长）----
    const std::pair<const char*, bool> pk[] = {
        {"open", g_as.pkOpenOk},         {"grey", g_as.pkGreyOk},
        {"typeMenu", g_as.pkTypeMenuOk}, {"typeAll", g_as.pkTypeAllOk},
        {"allFile", g_as.pkAllFileOk},   {"typeBack", g_as.pkTypeBackOk},
        {"fav", g_as.pkFavOk},           {"recent", g_as.pkRecentOk},
        {"back", g_as.pkBackOk},         {"path", g_as.pkPathOk},
        {"backspace", g_as.pkBsOk},      {"favNav", g_as.pkFavNavOk},
        {"select", g_as.pkSelectOk},     {"enterOpen", g_as.pkEnterOpenOk},
        {"esc", g_as.pkEscOk},           {"enter", g_as.pkEnterOk},
        {"view", g_as.pkViewOk},         {"sort", g_as.pkSortOk},
        {"filter", g_as.pkFilterOk},     {"escLayer", g_as.pkEscLayerOk},
        {"hidden", g_as.pkHiddenOk},     {"newFolder", g_as.pkNewFolderOk},
        {"rename", g_as.pkRenameOk},     {"pathBad", g_as.pkPathBadOk},
        {"esc2", g_as.pkEsc2Ok},         {"saveOpen", g_as.pkSaveOpenOk},
        {"owWarn", g_as.pkOwWarnOk},     {"owEsc", g_as.pkOwEscOk},
        {"owWarn2", g_as.pkOwWarn2Ok},   {"overwrite", g_as.pkOwOk},
        {"owWarn3", g_as.pkOwWarn3Ok},   {"owCancel", g_as.pkOwCancelOk},
        {"esc3", g_as.pkEsc3Ok},         {"multiSel", g_as.pkMultiSelOk},
        {"multi", g_as.pkMultiOk},
    };
    int pkPass = 0;
    std::string pkFail;
    for (const auto& [name, ok] : pk) {
        if (ok)
            ++pkPass;
        else
            pkFail += std::string(pkFail.empty() ? "" : ",") + name;
    }
    const bool pickerOk = pkPass == (int)(sizeof(pk) / sizeof(pk[0]));
    std::printf("[lemon] smoke-assets picker: %d/%d%s%s => %s\n", pkPass,
                (int)(sizeof(pk) / sizeof(pk[0])), pkFail.empty() ? "" : " fail=", pkFail.c_str(),
                pickerOk ? "OK" : "FAIL");
    return all && pickerOk;
}

} // namespace lemon::editor
