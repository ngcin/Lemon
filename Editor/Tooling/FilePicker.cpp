// Lemon 编辑器 — 文件对话框 v2 实现（五区结构见 FilePicker.h；原型
// docs/AssetBrowser/prototype-file-dialog.svg，规格 M11 b0 计划 §5 / ADR-024 D14–D15）。
// 键盘：Enter = 主按钮 · Esc = 逐层退出（子弹层 → 筛选框 / 就地重命名 → 覆盖确认 →
// 对话框）· Ctrl/Cmd+L = 聚焦路径栏 · Backspace = 上级 · 多选 Ctrl/Cmd+A = 全选。
#include "Tooling/FilePicker.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <ctime>

#include "App/EditorApp.h"
#include "App/EditorSettings.h"
#include "Core/Log.h"
#include "Interaction/ViewportRenderer.h"
#include "Localization/Localization.h"
#include "Tooling/AssetView.h"
#include "Tooling/TestHooks.h"
#include "Tooling/ThumbCache.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "misc/cpp/imgui_stdlib.h"

namespace lemon::editor {
namespace fs = std::filesystem;
namespace {

// ---- 几何（原型尺寸；k = UI 缩放，16px 字号 = 1）----
constexpr float kDefW = 880.0f, kDefH = 560.0f; // 默认窗口（随主窗口钳制）
constexpr float kMinW = 680.0f, kMinH = 440.0f; // 最小窗口
constexpr float kNavH = 40.0f;                  // ① 导航条
constexpr float kToolH = 30.0f;                 // ② 工具条
constexpr float kSideW = 176.0f;                // ③ 侧栏
constexpr float kFootH = 76.0f;                 // ⑤ 底部条（两行）
constexpr float kCtlH = 28.0f;                  // 底部条控件高
constexpr float kRowH = 24.0f;                  // 侧栏行高（段题同高）
constexpr float kListRowH = 26.0f;              // 列表行高
constexpr float kTileThumb = 108.0f;            // 瓦片：图区宽（卡 = 120）
constexpr float kTilePad = 6.0f;                // 瓦片内距
constexpr float kTileImgH = 72.0f;              // 瓦片：图区高
constexpr float kTileLabelH = 38.0f;            // 瓦片：名字带高（含底内距）→ 卡高 122
constexpr float kTilePitch = 128.0f;            // 瓦片列距
constexpr size_t kMaxRecent = 10;

/// 会话级共享（全部 FilePicker 实例一份）：持久化偏好 + 两个会话内开关 + 项目根
struct Shared {
    bool loaded = false;
    PickerSettings prefs;
    bool showHidden = false; // 显示隐藏文件：只在会话内保持
    bool filterOn = false;   // 名称筛选开关（漏斗）
    std::string projectRoot;
};
Shared& S() {
    static Shared s;
    return s;
}

/// UI 缩放（设计 16px 字面 = 1；M15 批③ 合流到主题度量）
float ScaleK() { return theme::UiScale(); }

bool Exists(const fs::path& p) {
    std::error_code ec;
    return fs::exists(p, ec);
}
bool IsDir(const fs::path& p) {
    std::error_code ec;
    return fs::is_directory(p, ec);
}
bool IsRegular(const fs::path& p) {
    std::error_code ec;
    return fs::is_regular_file(p, ec);
}

/// 路径的规范化文本（去尾斜杠——带尾斜杠时 fs::path 比较与字符串比较都会出现
/// 「同一目录两个键」）
std::string Normalize(const fs::path& p) {
    std::string s = p.string();
    while (s.size() > 1 && s.back() == '/') s.pop_back();
    return s;
}

/// 目录的比较键：解析符号链接后的规范路径（/tmp 与 /private/tmp 是同一目录）。收藏 /
/// 最近 / 当前目录高亮都按它比；显示与返回值仍用原样路径（不把 /private 前缀甩给用户）
std::string DirKey(const fs::path& dir) {
    std::error_code ec;
    const fs::path c = fs::canonical(dir, ec);
    return ec ? Normalize(dir) : Normalize(c);
}

/// 小写扩展名（含点；无扩展名 / 点开头的隐藏文件 = 空串）
std::string LowerExt(std::string_view name) {
    const size_t dot = name.rfind('.');
    std::string ext;
    if (dot != std::string_view::npos && dot > 0 && name.find('/', dot) == std::string_view::npos)
        ext = std::string(name.substr(dot));
    for (char& c : ext) c = (char)std::tolower((unsigned char)c);
    return ext;
}
bool ContainsExt(const std::vector<std::string>& exts, const std::string& ext) {
    return std::find(exts.begin(), exts.end(), ext) != exts.end();
}
bool IsImageExt(const std::string& ext) {
    static const std::vector<std::string> kImg{".png", ".jpg", ".jpeg", ".bmp", ".gif", ".webp"};
    return ContainsExt(kImg, ext);
}

std::string Basename(const std::string& path) {
    const size_t s = path.find_last_of('/');
    return s == std::string::npos || s + 1 == path.size() ? path : path.substr(s + 1);
}

/// 文件类型字形（按扩展名；图集见 Interaction/ViewportRenderer.cpp）
IconKind FileIcon(const std::string& ext) {
    static const std::pair<const char*, IconKind> kMap[] = {
        {".scene", IconKind::AssetScene},     {".prefab", IconKind::AssetPrefab},
        {".cs", IconKind::AssetScript},       {".csproj", IconKind::AssetScript},
        {".clip", IconKind::AssetClip},       {".ani", IconKind::AssetAnimSet},
        {".animset", IconKind::AssetAnimSet}, {".controller", IconKind::AssetController},
        {".tab", IconKind::AssetTable},       {".tileset", IconKind::AssetTileset},
        {".rml", IconKind::AssetRml},         {".rcss", IconKind::AssetRcss},
        {".wav", IconKind::AssetAudio},       {".ogg", IconKind::AssetAudio},
        {".mp3", IconKind::AssetAudio},       {".flac", IconKind::AssetAudio},
        {".ttf", IconKind::AssetFont},        {".otf", IconKind::AssetFont},
        {".png", IconKind::AssetSprite},      {".jpg", IconKind::AssetSprite},
        {".jpeg", IconKind::AssetSprite},     {".bmp", IconKind::AssetSprite},
        {".gif", IconKind::AssetSprite},      {".webp", IconKind::AssetSprite},
    };
    for (const auto& [e, k] : kMap)
        if (e == ext) return k;
    return IconKind::AssetGeneric;
}

const char* SortKeyName(av::SortKey key) {
    return key == av::SortKey::Modified ? "modified" : key == av::SortKey::Size ? "size" : "name";
}

/// MenuItem + 测试矩形登记（弹层里的瞬时控件：冒烟在下一帧读矩形）
bool MenuItemHooked(const char* label, bool selected, const char* hook) {
    const bool hit = ImGui::MenuItem(label, nullptr, selected);
    if (testhooks::Enabled())
        testhooks::Stash(hook, ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    return hit;
}

/// 文字 / 次级文字的行内竖直居中位置（y = 控件顶）
float TextY(float ctlH, float font) { return (ctlH - font) * 0.5f; }

/// 侧栏宽（窗口很窄时让位给内容区）
float SidebarWidth(const ImRect& outer) {
    const float k = ScaleK();
    return std::max(0.0f, std::min(kSideW * k, outer.GetWidth() - 320.0f * k));
}
} // namespace

// ------------------------------------------------------------ 会话共享 / 持久化 ----
void FilePicker::SetProjectRoot(std::string root) { S().projectRoot = std::move(root); }

void FilePicker::EnsurePrefs() {
    Shared& s = S();
    if (s.loaded) return;
    s.loaded = true;
    s.prefs = LoadEditorSettings().picker;
    if (s.prefs.recent.size() > kMaxRecent) s.prefs.recent.resize(kMaxRecent);
}

void FilePicker::SavePrefs() {
    // 语言等其余段按盘上现状保留——只换 picker 段（语言菜单写的是同一份文件）
    EditorSettings es = LoadEditorSettings();
    es.picker = S().prefs;
    SaveEditorSettings(es);
}

// -------------------------------------------------------------------------- 打开 ----
void FilePicker::Begin(Mode mode, const char* title, const std::string& defaultDir,
                       const std::string& defaultName, std::vector<std::string> typeExts) {
    EnsurePrefs();
    Shared& s = S();
    mode_ = mode;
    title_ = title ? title : "";
    static const char* kIds[] = {"OpenFile", "SaveFile", "ImportFile", "SelectFolder",
                                 "SelectFiles"};
    popupName_ = title_ + "###lemon.filepicker." + kIds[(int)mode]; // 本地化名 ### 英文 ID
    fileName_ = defaultName;
    typeExts_ = std::move(typeExts);
    for (std::string& e : typeExts_)
        for (char& c : e) c = (char)std::tolower((unsigned char)c);
    requireExt_ = mode_ == Mode::Save && !typeExts_.empty() ? typeExts_.front() : "";
    typeIdx_ = 0;
    overwrite_ = false;
    confirmRequested_ = false;
    subPopupPrev_ = subPopupNow_ = false;
    renameKey_ = renameCommitKey_ = 0;
    renameFocus_ = false;
    focusPath_ = focusFilter_ = false;
    filter_.clear(); // 筛选词不跨次携带（漏斗开关是会话级的，词不是）
    sort_.key = s.prefs.sort == "modified" ? av::SortKey::Modified
                : s.prefs.sort == "size"   ? av::SortKey::Size
                                           : av::SortKey::Name;
    sort_.ascending = sort_.key == av::SortKey::Name; // 各键惯用初始方向

    // 起始目录：给定目录 → 项目根 → 主目录 → 当前目录（原回落 CWD = 启动目录，与项目无关）
    std::error_code ec;
    fs::path start(defaultDir);
    if (!IsDir(start)) start = fs::path(s.projectRoot);
    if (!IsDir(start)) {
        if (const char* home = std::getenv("HOME")) start = fs::path(home);
    }
    if (!IsDir(start)) start = fs::current_path(ec);
    hist_.clear();
    histIdx_ = 0;
    pathWasActive_ = false;
    pathRefocus_ = false;
    filterWasActive_ = false;
    SetDir(start);
    hist_.push_back(dirText_); // 历史起点（不算「最近」）
    RebuildSideRows();
    open_ = true;
    opening_ = true;
    firstFrame_ = true;
}

void FilePicker::Open(const char* title, const std::string& defaultDir, PickerKind kind,
                      const std::string& defaultName, std::vector<std::string> typeExts) {
    const Mode mode = kind == PickerKind::Save     ? Mode::Save
                      : kind == PickerKind::Import ? Mode::Import
                                                   : Mode::Open;
    Begin(mode, title, defaultDir, defaultName, std::move(typeExts));
}

void FilePicker::OpenDir(const char* title, const std::string& defaultDir) {
    Begin(Mode::Dir, title, defaultDir, "", {});
}

void FilePicker::OpenMulti(const char* title, const std::string& defaultDir,
                           std::vector<std::string> filterExts) {
    Begin(Mode::Multi, title, defaultDir, "", std::move(filterExts));
}

// -------------------------------------------------------------------- 目录与条目 ----
void FilePicker::SetDir(const fs::path& dir) {
    dir_ = dir;
    dirText_ = Normalize(dir);
    dirKey_ = DirKey(dir_);
    sel_.Clear();
    renameKey_ = 0;
    // 路径框在编辑中：等它失焦再同步（活动态改串会被输入框自己的缓冲盖回）
    if (!pathWasActive_) {
        pathBuf_ = dirText_;
        pathBad_ = false;
    }
    Refresh();
    scrollToTop_ = true;
}

void FilePicker::NavigateTo(const fs::path& dir) {
    const std::string target = Normalize(dir);
    if (target == dirText_) return;
    hist_.resize(histIdx_ + 1); // 新分支：截掉前进栈
    hist_.push_back(target);
    histIdx_ = hist_.size() - 1;
    SetDir(fs::path(target));
    RecordRecent(dirText_, dirKey_);
}

void FilePicker::GoBack() {
    if (histIdx_ == 0) return;
    --histIdx_;
    SetDir(fs::path(hist_[histIdx_]));
    RecordRecent(dirText_, dirKey_);
}

void FilePicker::GoForward() {
    if (histIdx_ + 1 >= hist_.size()) return;
    ++histIdx_;
    SetDir(fs::path(hist_[histIdx_]));
    RecordRecent(dirText_, dirKey_);
}

void FilePicker::GoUp() {
    const fs::path parent = dir_.parent_path();
    if (!parent.empty() && Normalize(parent) != dirText_) NavigateTo(parent);
}

void FilePicker::RecordRecent(const std::string& display, const std::string& key) {
    auto& r = S().prefs.recent;
    for (auto it = r.begin(); it != r.end();)
        it = DirKey(fs::path(*it)) == key ? r.erase(it) : ++it; // 同一目录换拼法 = 同一条
    r.insert(r.begin(), display);
    if (r.size() > kMaxRecent) r.resize(kMaxRecent);
    SavePrefs();
    RebuildSideRows();
}

bool FilePicker::TypeMatched(const av::ViewItem& it) const {
    if (it.isDir) return true;
    return typeIdx_ != 0 || typeExts_.empty() || ContainsExt(typeExts_, LowerExt(it.name));
}

bool FilePicker::CanSelect(const av::ViewItem& it) const {
    if (!TypeMatched(it)) return false;
    return !it.isDir || mode_ != Mode::Multi; // 多选模式目录不可选（跨目录累选无意义）
}

void FilePicker::Refresh() {
    items_.clear();
    std::error_code ec;
    for (fs::directory_iterator it(dir_, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().string();
        if (name.empty() || name == "." || name == "..") continue;
        if (name[0] == '.' && !S().showHidden) continue; // 隐藏文件：会话内开关
        std::error_code typeEc;
        const bool isDir = it->is_directory(typeEc);
        if (typeEc) continue;
        if (!isDir && mode_ == Mode::Dir) continue; // 目录模式只列目录
        av::ViewItem v;
        v.name = name;
        v.path = Normalize(it->path());
        v.key = av::PathKey(v.path);
        v.isDir = isDir;
        if (!isDir) {
            std::error_code sizeEc, timeEc;
            v.size = it->file_size(sizeEc);
            if (sizeEc) v.size = 0;
            const auto ft = it->last_write_time(timeEc);
            v.mtime = timeEc ? 0 : av::FileClockToUnix(ft);
        }
        items_.push_back(std::move(v));
    }
    av::SortItems(items_, sort_);
    RebuildView();
}

void FilePicker::RebuildView() {
    view_.clear();
    viewPick_.clear();
    order_.clear();
    pickOrder_.clear();
    for (const av::ViewItem& it : items_) {
        // 名称筛选 = 隐藏；类型不符 = 灰显不可选（ADR-024 D15）
        if (!filter_.empty() && !av::ContainsCI(it.name, filter_)) continue;
        view_.push_back(it);
        order_.push_back(it.key);
        const bool pick = !it.isDir && TypeMatched(it);
        viewPick_.push_back(pick ? (int)pickOrder_.size() : -1);
        if (pick) pickOrder_.push_back(it.key);
    }
    sel_.RetainOnly(mode_ == Mode::Multi ? pickOrder_ : order_);
    nameDirty_ = true;
}

void FilePicker::RebuildSideRows() {
    sideRows_.clear();
    Shared& s = S();
    int placeN = 0, favN = 0, recentN = 0;
    const auto row = [&](int kind, IconKind icon, const char* label, std::string path) {
        std::string hook;
        if (kind == 1) hook = "picker.place." + std::to_string(placeN++);
        if (kind == 2) hook = "picker.fav." + std::to_string(favN++);
        if (kind == 3) hook = "picker.recent." + std::to_string(recentN++);
        sideRows_.push_back({kind, (int)icon, label, path, DirKey(fs::path(path)), std::move(hook)});
    };
    // 段题回插到段首；段内没有行就不出段题（空 收藏/最近 不画空段）
    const auto header = [&](size_t at, const char* title) {
        sideRows_.insert(sideRows_.begin() + (long)at,
                         SideRow{0, (int)IconKind::Count, title, "", "", ""});
    };
    const size_t quick0 = sideRows_.size();
    std::vector<std::string> seen;
    if (const char* home = std::getenv("HOME")) { // 主目录自带（原硬编码 "Home"）
        const std::string h = Normalize(fs::path(home));
        if (IsDir(fs::path(h))) {
            row(1, IconKind::Home, loc::tr("fp.home"), h);
            seen.push_back(h);
        }
    }
    for (const auto& [label, path] : quickDirs_) {
        const std::string p = Normalize(fs::path(path));
        if (label.empty() || p.empty() || !IsDir(fs::path(p))) continue;
        if (ContainsExt(seen, p)) continue; // 去重（与主目录重复的不单列）
        seen.push_back(p);
        row(1, IconKind::Folder, label.c_str(), p);
    }
    if (sideRows_.size() > quick0) header(quick0, loc::tr("fp.quick"));
    const size_t fav0 = sideRows_.size();
    favKeys_.clear();
    for (const std::string& p : s.prefs.favorites)
        if (IsDir(fs::path(p))) {
            row(2, IconKind::Star, Basename(p).c_str(), p);
            favKeys_.push_back(sideRows_.back().key);
        }
    if (sideRows_.size() > fav0) header(fav0, loc::tr("fp.favorites"));
    const size_t recent0 = sideRows_.size();
    for (const std::string& p : s.prefs.recent)
        if (IsDir(fs::path(p))) row(3, IconKind::Clock, Basename(p).c_str(), p);
    if (sideRows_.size() > recent0) header(recent0, loc::tr("fp.recent"));
}

void FilePicker::ToggleFavorite() {
    auto& f = S().prefs.favorites;
    const bool starred = ContainsExt(favKeys_, dirKey_);
    for (auto it = f.begin(); it != f.end();)
        it = starred && DirKey(fs::path(*it)) == dirKey_ ? f.erase(it) : ++it;
    if (!starred) f.push_back(dirText_);
    SavePrefs();
    RebuildSideRows();
}

void FilePicker::NewFolder() {
    // 本地化缺省名（原硬编码 "NewFolder"）；重名自动编号；建好即就地重命名
    std::vector<std::string> names;
    names.reserve(items_.size());
    for (const av::ViewItem& it : items_) names.push_back(it.name);
    const std::string name = av::UniqueName(loc::tr("fp.new_folder_name"), names, false);
    std::error_code ec;
    if (!fs::create_directory(dir_ / name, ec) || ec) {
        LEMON_WARN("新建文件夹失败：%s", ec.message().c_str());
        return;
    }
    Refresh();
    renameKey_ = av::PathKey(Normalize(dir_ / name));
    renameBuf_ = name;
    // 新目录不在名称筛选结果里 = 筛选词挡住了它：清筛选，输入框才有落位
    bool shown = false;
    for (const av::ViewItem& it : view_) shown = shown || it.key == renameKey_;
    if (!shown) {
        filter_.clear();
        RebuildView();
    }
    sel_.SelectOnly(renameKey_);
    renameFocus_ = true;
    ImGui::ClearActiveID(); // 文件名框让位：新输入框要抢键盘焦点
}

void FilePicker::ApplyPendingRename() {
    if (renameCommitKey_ == 0) return;
    const uint64_t oldKey = renameCommitKey_;
    const std::string want = renameCommitName_;
    renameCommitKey_ = 0;
    renameCommitName_.clear();
    std::string oldName;
    for (const av::ViewItem& it : items_)
        if (it.key == oldKey) oldName = it.name;
    if (oldName.empty()) return;
    uint64_t key = oldKey;
    // 非法名 / 同名已存在 / 盘上失败 = 保持原名（缺省名合法且唯一）
    std::error_code ec;
    if (want != oldName && av::CheckFileName(want) == av::FileNameIssue::Ok &&
        !Exists(dir_ / want)) {
        fs::rename(dir_ / oldName, dir_ / want, ec);
        if (ec)
            LEMON_WARN("重命名文件夹失败：%s", ec.message().c_str());
        else
            key = av::PathKey(Normalize(dir_ / want));
    }
    Refresh();
    sel_.SelectOnly(key);
}

void FilePicker::CommitPathInput() {
    // 绝对路径回车直达（现状语义）：目录 = 进入；文件 = 进其父目录并选中回填；不存在 = 红字
    const fs::path p(pathBuf_);
    if (!pathBuf_.empty() && IsDir(p)) {
        NavigateTo(p); // 回车即导航：路径框失焦（同浏览器地址栏）
        ImGui::ClearActiveID();
    } else if (!pathBuf_.empty() && IsRegular(p)) {
        NavigateTo(p.parent_path());
        ImGui::ClearActiveID();
        sel_.SelectOnly(av::PathKey(Normalize(p)));
        fileName_ = p.filename().string();
        nameDirty_ = true;
    } else {
        pathBad_ = true; // 留在框里接着改
    }
}

void FilePicker::SetTypeFilter(int idx) {
    if (typeIdx_ == idx) return;
    typeIdx_ = idx;
    overwrite_ = false;
    Refresh(); // 可选性变了 → 选择集对账（RebuildView 内顺带重算文件名状态）
}

void FilePicker::SetSortKey(av::SortKey key) {
    sort_.key = key;
    sort_.ascending = key == av::SortKey::Name; // 各键惯用初始方向（同 ClickHeader）
    av::SortItems(items_, sort_);
    RebuildView();
    scrollToTop_ = true;
    S().prefs.sort = SortKeyName(key);
    SavePrefs();
}

void FilePicker::SetListView(bool list) {
    if (S().prefs.listView == list) return;
    S().prefs.listView = list;
    SavePrefs();
}

void FilePicker::UpdateNameState() {
    if (!nameDirty_) return;
    nameDirty_ = false;
    nameExists_ = false;
    if (fileName_.empty() || !IsRegular(dir_ / fileName_)) return;
    // 类型须在当前下拉范围内（「所有文件」= 不限）
    if (!typeExts_.empty() && typeIdx_ == 0 && !ContainsExt(typeExts_, LowerExt(fileName_)))
        return;
    // 该文件须在显示序里（被名称筛选藏起来的不能靠回车打开）
    const uint64_t key = av::PathKey(Normalize(dir_ / fileName_));
    nameExists_ = std::find(order_.begin(), order_.end(), key) != order_.end();
}

// ---------------------------------------------------------------------------- 确认 ----
bool FilePicker::NameAllowed() const {
    if (fileName_.empty() || av::CheckFileName(fileName_) != av::FileNameIssue::Ok) return false;
    return mode_ == Mode::Save ? true : nameExists_; // 打开 / 导入：须是盘上已存在、可选的文件
}

/// 另存目标名（缺后缀自动补；类型比较不分大小写）
std::string FilePicker::SaveTargetName() const {
    std::string name = fileName_;
    if (!requireExt_.empty() && LowerExt(name) != requireExt_) name += requireExt_;
    return name;
}

bool FilePicker::TryConfirm(PickerResult& out) {
    UpdateNameState();
    if (!open_) return false;
    if (mode_ == Mode::Dir) {
        out = Finish(PickerAction::Open, dirText_, {});
        return true;
    }
    if (mode_ == Mode::Multi) {
        // 按显示序归一（Ctrl 逐张点选的点击序 ≠ 直觉的帧序）
        std::vector<std::string> paths;
        for (uint64_t key : sel_.SelectedInOrder(pickOrder_))
            for (const av::ViewItem& it : view_)
                if (it.key == key) {
                    paths.push_back(it.path);
                    break;
                }
        if (paths.empty()) return false;
        const std::string first = paths.front();
        out = Finish(PickerAction::Open, first, std::move(paths));
        return true;
    }
    if (!NameAllowed()) return false;
    const std::string name = SaveTargetName();
    const fs::path target = dir_ / name;
    if (mode_ == Mode::Save && !overwrite_ && Exists(target)) {
        overwrite_ = true; // 第一次点「保存」不落盘：底部条变警示行，点「覆盖保存」才确认
        return false;
    }
    out = Finish(mode_ == Mode::Save ? PickerAction::Save : PickerAction::Open, Normalize(target),
                 {});
    return true;
}

PickerResult FilePicker::Finish(PickerAction action, std::string path,
                                std::vector<std::string> paths) {
    open_ = false;
    return {action, std::move(path), std::move(paths)};
}

// ---- 冒烟探针 ----
bool FilePicker::ListViewForTest() const { return S().prefs.listView; }
std::vector<std::string> FilePicker::FavoritesForTest() const { return S().prefs.favorites; }
std::vector<std::string> FilePicker::RecentForTest() const { return S().prefs.recent; }

void FilePicker::ApplyMultiClickForTest(size_t idx, bool ctrl, bool shift) {
    if (mode_ != Mode::Multi || idx >= pickOrder_.size()) return;
    // 系统式三态（Finder/Explorer 同款）：单击 = 清余选己（记锚）；Ctrl = 加/移单项
    //（记锚）；Shift = 锚点到此处范围连选（替换；锚不动——连续 Shift = 换端连选）
    sel_.Press(pickOrder_[idx], pickOrder_, ctrl, shift);
}

// ------------------------------------------------------------------------------ 绘制 ----
PickerResult FilePicker::Draw(EditorApp& app) {
    if (!open_) return {};
    EnsurePrefs();
    if (sideDirty_) { // 快捷位置变了（通常晚 Begin 一帧到达）：帧首补建（不在遍历中途）
        sideDirty_ = false;
        RebuildSideRows();
    }
    if (opening_) {
        ImGui::OpenPopup(popupName_.c_str());
        opening_ = false;
    }
    thumbcache::Tick(); // 缩略图逐帧解码预算（未初始化 = 空转）
    // 窗口：默认 880×560（随主窗口钳制）、最小 680×440、可缩放；尺寸会话内记忆。NoNavInputs：
    // Enter / Esc 归对话框自己（HandleKeys）——ImGui 的条目导航会在按 Enter 时触发上一个
    // 点过的按钮；文本框靠 SetKeyboardFocusHere 聚焦，不依赖条目导航
    const float k = ScaleK();
    const ImVec2 vp = ImGui::GetMainViewport()->WorkSize;
    const ImVec2 def(std::min(kDefW * k, vp.x - 24.0f * k), std::min(kDefH * k, vp.y - 24.0f * k));
    ImGui::SetNextWindowSize(def, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(
        ImVec2(std::min(kMinW * k, def.x), std::min(kMinH * k, def.y)), ImVec2(FLT_MAX, FLT_MAX));
    PickerResult out;
    // 窗口零内边距：五区通栏贴边（子窗口自带内距）
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    const bool in = ImGui::BeginPopupModal(popupName_.c_str(), &open_, ImGuiWindowFlags_NoNavInputs);
    ImGui::PopStyleVar();
    if (!in) {
        if (!open_) return Finish(PickerAction::Cancel, "", {}); // 右上角 × = 取消（恰好一次）
        return out;
    }
    testhooks::Stash("picker.win", ImGui::GetCurrentWindow()->InnerRect.Min,
                     ImGui::GetCurrentWindow()->InnerRect.Max);
    escEaten_ = false;
    subPopupNow_ = false;
    cellClicked_ = false;

    DrawNavBar(app);  // ①
    DrawToolBar(app); // ②
    DrawSidebar(app); // ③
    DrawContent(app); // ④（内画与侧栏的分隔线）
    DrawFooter(app);  // ⑤

    HandleKeys(out);

    if (renameCommitKey_ != 0) ApplyPendingRename(); // 就地重命名提交（条目重刷在遍历之后）
    subPopupPrev_ = subPopupNow_;
    firstFrame_ = false;
    if (confirmRequested_ && open_) TryConfirm(out);
    confirmRequested_ = false;
    if (!open_) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    return out;
}

// ============================================================ ① 导航条（高 40）====
void FilePicker::DrawNavBar(EditorApp& app) {
    using lemon::editor::loc::tr;
    const float k = ScaleK();
    const ImRect outer = ImGui::GetCurrentWindow()->InnerRect;
    av::BeginBar(kNavH * k, true);
    const float y = ImGui::GetCursorScreenPos().y;
    const float h = ImGui::GetFrameHeight();
    const ImVec2 is(16.0f * k, 16.0f * k);
    const float ib = 24.0f * k; // 图标钮边长（16 图标 + 两侧 4）
    // 图标钮纵向内距 = 条内控件高 − 16，上下各半（同资源面板导航条）
    const float fpIcon = std::max(0.0f, (h - is.y) * 0.5f);
    const auto at = [y](float x) { ImGui::SetCursorScreenPos(ImVec2(x, y)); };
    const bool canUp = Normalize(dir_.parent_path()) != dirText_;
    const bool starred = ContainsExt(favKeys_, dirKey_);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    // ---- 左：后退 · 前进 · 上级 ----
    float x = outer.Min.x + 8.0f * k;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f * k, fpIcon));
    at(x);
    if (av::ToolIconButton(app, IconKind::Back, "##navBack", false, histIdx_ > 0, tr("fp.back"),
                           "picker.back"))
        GoBack();
    x += ib + 2.0f * k;
    at(x);
    if (av::ToolIconButton(app, IconKind::Back, "##navFwd", false, histIdx_ + 1 < hist_.size(),
                           tr("fp.forward"), "picker.forward", true))
        GoForward();
    x += ib + 2.0f * k;
    at(x);
    if (av::ToolIconButton(app, IconKind::UpDir, "##navUp", false, canUp, tr("fp.up"),
                           "picker.up"))
        GoUp();

    // ---- 右侧定宽件：刷新 · 收藏当前目录 · 新建文件夹 ----
    float r = outer.Max.x - 8.0f * k;
    at(r - ib);
    if (av::ToolIconButton(app, IconKind::FolderAdd, "##newFolder", false, true,
                           tr("fp.new_folder"), "picker.newfolder"))
        NewFolder();
    r -= ib + 2.0f * k;
    at(r - ib);
    if (av::ToolIconButton(app, IconKind::Star, "##star", starred, true, tr("fp.star"),
                           "picker.star"))
        ToggleFavorite();
    r -= ib + 2.0f * k;
    at(r - ib);
    if (av::ToolIconButton(app, IconKind::Rotate, "##refresh", false, true, tr("fp.refresh"),
                           "picker.refresh")) {
        Refresh();
        RebuildSideRows();
    }
    ImGui::PopStyleVar();
    r -= ib + 8.0f * k; // 路径栏右缘

    // ---- 「路径：」+ 路径栏（弹性）：回车直达；不存在 = 红字，失焦还原 ----
    x += ib + 10.0f * k;
    dl->AddText(ImVec2(x, y + TextY(h, ImGui::GetFontSize())), av::SecondaryTextColor(),
                tr("fp.path"));
    x += ImGui::CalcTextSize(tr("fp.path")).x + 8.0f * k;
    at(x);
    ImGui::SetNextItemWidth(std::max(60.0f * k, r - x));
    if (focusPath_) { // Ctrl/Cmd+L
        ImGui::SetKeyboardFocusHere();
        focusPath_ = false;
    }
    if (pathBad_) ImGui::PushStyleColor(ImGuiCol_Text, theme::kTextError);
    const bool enter = ImGui::InputTextWithHint("##path", "", &pathBuf_,
                                                ImGuiInputTextFlags_EnterReturnsTrue |
                                                    ImGuiInputTextFlags_AutoSelectAll);
    const bool pathActive = ImGui::IsItemActive();
    const bool edited = ImGui::IsItemEdited();
    testhooks::Stash("picker.path", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    if (pathBad_) ImGui::PopStyleColor();
    if (edited) // 边输边校验：目录或已存在的文件 = 合法
        pathBad_ = !pathBuf_.empty() && !Exists(fs::path(pathBuf_));
    if (enter) CommitPathInput();
    const bool badEnter = enter && pathBad_;
    // 失焦还原为当前目录。回车了非法路径 = 留在框里接着改（红字 + 重新聚焦）：焦点请求到
    // 输入框真正激活隔一帧（SetKeyboardFocusHere 下一帧才生效），那一帧不算失焦
    if (badEnter) {
        focusPath_ = true;
        pathRefocus_ = true;
    } else if (pathActive) {
        pathRefocus_ = false;
    }
    const bool left = pathWasActive_ && !pathActive && !badEnter && !pathRefocus_;
    if (left) {
        pathBuf_ = dirText_;
        pathBad_ = false;
    }
    pathWasActive_ = pathActive || badEnter || pathRefocus_;
    if (ImGui::IsItemHovered() && !pathActive) ImGui::SetTooltip("%s", tr("fp.path_tooltip"));
    av::EndBar();
}

// ============================================================ ② 工具条（高 30）====
// 左「位置：」= 侧栏栏题；右「目录与文件：」+ 显示隐藏文件 · 筛选 · 排序 · 网格|列表
void FilePicker::DrawToolBar(EditorApp& app) {
    using lemon::editor::loc::tr;
    const float k = ScaleK();
    Shared& s = S();
    const ImRect outer = ImGui::GetCurrentWindow()->InnerRect;
    const float sideW = SidebarWidth(outer);
    av::BeginBar(kToolH * k, true);
    const float y = ImGui::GetCursorScreenPos().y;
    const float h = ImGui::GetFrameHeight();
    const float fpY = ImGui::GetStyle().FramePadding.y; // 文字控件的内距（条内算好的）
    const ImVec2 is(16.0f * k, 16.0f * k);
    const float ib = 24.0f * k;
    const float fpIcon = std::max(0.0f, (h - is.y) * 0.5f);
    const auto at = [y](float x) { ImGui::SetCursorScreenPos(ImVec2(x, y)); };
    ImDrawList* dl = ImGui::GetWindowDrawList();

    // ---- 右侧：网格 | 列表 · 排序 · 筛选 ----
    float r = outer.Max.x - 8.0f * k;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f * k, fpIcon));
    at(r - ib);
    if (av::ToolIconButton(app, IconKind::ListView, "##viewList", s.prefs.listView, true,
                           tr("fp.view_list"), "picker.list"))
        SetListView(true);
    r -= ib + 2.0f * k;
    at(r - ib);
    if (av::ToolIconButton(app, IconKind::ViewGrid, "##viewGrid", !s.prefs.listView, true,
                           tr("fp.view_thumbs"), "picker.grid"))
        SetListView(false);
    r -= ib + 2.0f * k;
    at(r - ib);
    if (av::ToolIconButton(app, IconKind::Sort, "##sort", false, true, tr("fp.sort"),
                           "picker.sort")) {
        // 排序菜单钉在排序钮正下方（默认开在鼠标位）
        const ImVec2 mn = ImGui::GetItemRectMin(), mx = ImGui::GetItemRectMax();
        ImGui::SetNextWindowPos(ImVec2(mn.x, mx.y + 2.0f * k), ImGuiCond_Appearing);
        ImGui::OpenPopup("picker_sort");
    }
    if (ImGui::BeginPopup("picker_sort")) {
        subPopupNow_ = true;
        struct Entry {
            av::SortKey key;
            const char* label, *hook;
        };
        const Entry entries[3] = {
            {av::SortKey::Name, tr("fp.sort.name"), "picker.sort.name"},
            {av::SortKey::Modified, tr("fp.sort.modified"), "picker.sort.modified"},
            {av::SortKey::Size, tr("fp.sort.size"), "picker.sort.size"}};
        for (const Entry& e : entries)
            if (MenuItemHooked(e.label, sort_.key == e.key, e.hook)) SetSortKey(e.key);
        ImGui::EndPopup();
    }
    r -= ib + 2.0f * k;
    at(r - ib);
    if (av::ToolIconButton(app, IconKind::Filter, "##filter", s.filterOn, true, tr("fp.filter"),
                           "picker.filter")) {
        s.filterOn = !s.filterOn; // 漏斗开关：开了展开输入框；关 = 连词一起清
        if (s.filterOn)
            focusFilter_ = true;
        else if (!filter_.empty()) {
            filter_.clear();
            RebuildView();
        }
    }
    r -= ib + 4.0f * k;
    ImGui::PopStyleVar();

    // ---- 筛选输入框（开着才画；弹性 120–200）：回车 = 离开输入框，Esc = 清空 ----
    if (s.filterOn) {
        const float fw = std::clamp(outer.GetWidth() * 0.22f, 120.0f * k, 200.0f * k);
        r -= fw;
        at(r);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(26.0f * k, fpY));
        if (focusFilter_) {
            ImGui::SetKeyboardFocusHere();
            focusFilter_ = false;
        }
        ImGui::SetNextItemWidth(fw);
        const bool fEnter = ImGui::InputTextWithHint("##nameFilter", tr("fp.filter_hint"), &filter_,
                                                     ImGuiInputTextFlags_EnterReturnsTrue);
        const bool fActive = ImGui::IsItemActive();
        const bool fEdited = ImGui::IsItemEdited();
        ImGui::PopStyleVar();
        const ImVec2 fp = ImGui::GetItemRectMin(), fsz = ImGui::GetItemRectSize();
        testhooks::Stash("picker.filterinput", fp, ImVec2(fp.x + fsz.x, fp.y + fsz.y));
        ui::DrawIconAt(app, IconKind::Search, ImVec2(fp.x + 14.0f * k, fp.y + fsz.y * 0.5f),
                       16.0f * k, av::SecondaryTextColor());
        // 输入框里的 Esc：ImGui 在 NewFrame 里就清掉 ActiveId（本帧 IsItemActive 恒假），
        // 所以看「上一帧在输」；这一下不落到对话框（还原并失焦是 ImGui 做的，词由这里清）
        const bool fEsc = filterWasActive_ && ImGui::IsKeyPressed(ImGuiKey_Escape, false);
        if (fEsc) {
            filter_.clear();
            escEaten_ = true;
        }
        filterWasActive_ = fActive;
        if (fEdited || fEsc) {
            RebuildView();
            scrollToTop_ = true;
        }
        if (fEnter) ImGui::ClearActiveID();
        r -= 4.0f * k;
    }

    // ---- 显示隐藏文件（会话内开关；开 = 强调底；眼睛图标，文案在悬停提示）----
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f * k, fpIcon));
    r -= ib;
    at(r - ib);
    if (av::ToolIconButton(app, IconKind::EyeOff, "##hidden", s.showHidden, true,
                           tr("fp.show_hidden"), "picker.hidden")) {
        s.showHidden = !s.showHidden;
        Refresh();
    }
    ImGui::PopStyleVar();
    r -= 8.0f * k;

    // ---- 栏题（13px 次级字）：左 = 侧栏「位置：」；右 = 内容区「目录与文件：」----
    {
        av::SecondaryFontScope fontScope;
        const float capY = y + TextY(h, theme::FontSecondaryPx() * k) - 1.0f;
        av::DrawTextEllipsified(dl, outer.Min.x + 10.0f * k, capY, tr("fp.places"),
                                sideW - 14.0f * k, av::SecondaryTextColor());
        const float capX = outer.Min.x + sideW + 10.0f * k;
        av::DrawTextEllipsified(dl, capX, capY, tr("fp.files"), r - capX,
                                av::SecondaryTextColor(), 1.0f);
    }
    av::EndBar();
}

// ============================================================ ③ 侧栏（宽 176）====
// 三段：快捷位置（主目录 / 项目等）· 收藏 · 最近（≤ 10）。条目点 = 跳转；
// 收藏 / 最近右键 = 取消收藏 / 从最近移除
void FilePicker::DrawSidebar(EditorApp& app) {
    using lemon::editor::loc::tr;
    const float k = ScaleK();
    const ImRect outer = ImGui::GetCurrentWindow()->InnerRect;
    const float sideW = SidebarWidth(outer);
    const float bodyY = outer.Min.y + (kNavH + kToolH) * k;
    const float bodyH = std::max(1.0f, outer.Max.y - kFootH * k - bodyY);
    if (sideW < 40.0f * k) return;
    ImGui::SetCursorScreenPos(ImVec2(outer.Min.x, bodyY));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    const bool in = ImGui::BeginChild("side", ImVec2(sideW, bodyH), ImGuiChildFlags_None,
                                      ImGuiWindowFlags_NoNavInputs);
    if (in) {
        ImGuiWindow* win = ImGui::GetCurrentWindow();
        ImDrawList* dl = win->DrawList;
        const float rowH = kRowH * k, padV = 6.0f * k;
        const float font = ImGui::GetFontSize();
        const float x0 = win->WorkRect.Min.x, x1 = win->WorkRect.Max.x;
        ImGui::SetCursorPos(ImVec2(0.0f, ImGui::GetScrollY() + padV));
        const float rowY0 = ImGui::GetCursorScreenPos().y;
        const float baseY = win->DC.CursorStartPos.y;
        ImGuiListClipper clipper;
        clipper.Begin((int)sideRows_.size(), rowH);
        while (clipper.Step()) {
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                const SideRow& r = sideRows_[(size_t)i];
                const float ry = rowY0 + (float)i * rowH;
                if (r.kind == 0) { // 段题 + 段间分隔线
                    if (i > 0)
                        dl->AddRectFilled(ImVec2(x0, ry), ImVec2(x1, ry + k),
                                          av::ColorOf(theme::kBorder));
                    av::SecondaryFontScope fontScope;
                    av::DrawTextEllipsified(dl, x0 + 10.0f * k,
                                            ry + TextY(rowH, theme::FontSecondaryPx() * k) - 1.0f,
                                            r.label, x1 - x0 - 20.0f * k,
                                            av::SecondaryTextColor());
                    continue;
                }
                const ImRect bb(ImVec2(x0 + 4.0f * k, ry), ImVec2(x1 - 4.0f * k, ry + rowH));
                const std::string idStr = "side." + std::to_string(i);
                if (!ImGui::ItemAdd(bb, ImGui::GetID(idStr.c_str()), nullptr, ImGuiItemFlags_NoNav))
                    continue;
                testhooks::Stash(r.hook.c_str(), bb.Min, bb.Max);
                const bool current = r.key == dirKey_;
                const bool hover = ImGui::IsItemHovered();
                if (current)
                    dl->AddRectFilled(bb.Min, bb.Max, av::ColorOf(theme::kSelectRow), 3.0f * k);
                else if (hover)
                    dl->AddRectFilled(bb.Min, bb.Max, av::ColorOf(theme::kBgHover), 3.0f * k);
                const float cy = bb.Min.y + rowH * 0.5f;
                const ImU32 iconCol = r.kind == 2   ? av::ColorOf(theme::kTextWarn)
                                      : r.kind == 3 ? av::SecondaryTextColor()
                                                    : av::ColorOf(theme::kAccent);
                ui::DrawIconAt(app, (IconKind)r.icon, ImVec2(bb.Min.x + 18.0f * k, cy),
                               16.0f * k, iconCol);
                const float tx = bb.Min.x + 28.0f * k;
                av::DrawTextEllipsified(
                    dl, tx, bb.Min.y + TextY(rowH, font), r.label, bb.Max.x - tx - 4.0f * k,
                    av::ColorOf(current ? theme::kTextBright : theme::kText));
                if (hover) ImGui::SetTooltip("%s", r.path.c_str());
                if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) NavigateTo(fs::path(r.path));
                if (r.kind >= 2 && ImGui::BeginPopupContextItem()) { // 弹出层 ID 跟行 ID 走
                    subPopupNow_ = true;
                    const bool fav = r.kind == 2;
                    if (MenuItemHooked(tr(fav ? "fp.unfavorite" : "fp.unrecent"), false,
                                       fav ? "picker.unfavorite" : "picker.unrecent")) {
                        auto& list = fav ? S().prefs.favorites : S().prefs.recent;
                        list.erase(std::remove(list.begin(), list.end(), r.path), list.end());
                        SavePrefs();
                        RebuildSideRows();
                    }
                    ImGui::EndPopup();
                }
            }
            // ItemAdd 会把光标挪到各行右下角——归位到本段末尾（位置 → 行号换算依赖它）
            ImGui::SetCursorPosY(clipper.StartPosY - baseY + (float)clipper.DisplayEnd * rowH);
        }
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + padV);
        ImGui::Dummy(ImVec2(1.0f, 1.0f));
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
}

// ============================================================ ④ 内容区 ====
// 与资源面板共用网格 / 列表：瓦片式网格（标签在卡内、选中 = 主题蓝 18% + 2px 描边）或
// 列表（名称 / 大小 / 修改时间）。类型不符 = 灰显不可选；双击目录进入、双击文件确认
void FilePicker::DrawContent(EditorApp& app) {
    using lemon::editor::loc::tr;
    const float k = ScaleK();
    const ImRect outer = ImGui::GetCurrentWindow()->InnerRect;
    const float sideW = SidebarWidth(outer);
    const float bodyY = outer.Min.y + (kNavH + kToolH) * k;
    const float bodyH = std::max(1.0f, outer.Max.y - kFootH * k - bodyY);
    // 侧栏 | 内容 分隔线
    ImGui::GetWindowDrawList()->AddRectFilled(
        ImVec2(outer.Min.x + sideW, bodyY), ImVec2(outer.Min.x + sideW + k, bodyY + bodyH),
        av::ColorOf(theme::kBorder));
    ImGui::SetCursorScreenPos(ImVec2(outer.Min.x + sideW, bodyY));
    // 竖滚动条常驻：列数不随滚动条出现与否跳变
    if (!ImGui::BeginChild("content", ImVec2(outer.Max.x - outer.Min.x - sideW, bodyH),
                           ImGuiChildFlags_None,
                           ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_AlwaysVerticalScrollbar)) {
        ImGui::EndChild();
        return;
    }
    if (scrollToTop_) { // 换目录 / 改筛选 / 改排序后回顶
        ImGui::SetScrollY(0.0f);
        scrollToTop_ = false;
    }
    const int64_t now = (int64_t)std::time(nullptr);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (view_.empty()) {
        // 空状态：分清「文件夹是空的」和「筛选词挡住了全部」
        const std::string title = filter_.empty()
                                      ? std::string(tr("fp.empty"))
                                      : loc::trFmt("fp.empty_filter_fmt", {filter_});
        av::EmptyState(title.c_str(), "");
    } else if (!S().prefs.listView) {
        av::GridParams gp;
        gp.items = &view_;
        gp.sel = &sel_;
        gp.indent = 12.0f * k;
        gp.thumb = kTileThumb * k;
        gp.pad = kTilePad * k;
        gp.pitchX = kTilePitch * k;
        gp.labelH = kTileLabelH * k;
        gp.tile = true;
        gp.imgH = kTileImgH * k;
        const auto thumb = [this, &app, k, dl](const av::ViewItem& it, const ImRect& img,
                                               const av::CellState& st) -> bool {
            if (it.isDir) { // 文件夹字形直接落在瓦片上（不出图区底板）
                ui::DrawIconAt(app, IconKind::Folder, img.GetCenter(), 44.0f * k,
                               av::ColorOf(theme::kAccent));
                return true;
            }
            dl->AddRectFilled(img.Min, img.Max, av::ColorOf(theme::kBgMid), 4.0f * k); // 图区底板
            const std::string ext = LowerExt(it.name);
            const bool dim = viewPick_[(size_t)st.index] < 0;
            if (IsImageExt(ext)) {
                int w = 0, h = 0;
                if (void* tex = thumbcache::Get(it.path, &w, &h); tex && w > 0 && h > 0) {
                    // 缩略图口径不动（2026-10-13 定稿）：整图等比居中
                    const float sc = std::min(img.GetWidth() / (float)w, img.GetHeight() / (float)h);
                    const ImVec2 c = img.GetCenter();
                    dl->AddImage((ImTextureID)tex, ImVec2(c.x - w * sc * 0.5f, c.y - h * sc * 0.5f),
                                 ImVec2(c.x + w * sc * 0.5f, c.y + h * sc * 0.5f), ImVec2(0, 0),
                                 ImVec2(1, 1), IM_COL32(255, 255, 255, 255));
                }
                return true; // 未解码 = 空图区占位，逐帧预算回填
            }
            ui::DrawIconAt(app, FileIcon(ext), img.GetCenter(), 36.0f * k,
                           dim ? av::DisabledTextColor() : av::ColorOf(theme::kAccent));
            return true;
        };
        const auto cell = [this](const av::CellState& st) { return OnCell(st); };
        av::Grid(gp, thumb, cell);
    } else {
        av::ListParams lp;
        lp.items = &view_;
        lp.sel = &sel_;
        lp.sort = &sort_;
        lp.headers[0] = tr("fp.sort.name");
        lp.headers[1] = "";
        lp.headers[2] = tr("fp.sort.size");
        lp.headers[3] = tr("fp.sort.modified");
        lp.colType = 0.0f; // 无类型列（名称 / 大小 / 修改时间）
        lp.colSize = 88.0f * k;
        lp.colTime = 104.0f * k;
        lp.rowH = kListRowH * k;
        lp.headerH = kListRowH * k;
        lp.indent = 8.0f * k;
        const av::SortState before = sort_;
        const auto cells = [&now](const av::ViewItem& it) {
            av::ListCells c;
            c.size = it.isDir ? "" : av::FormatSize(it.size);
            c.time = it.mtime > 0 ? av::FormatTime(it.mtime, now) : "";
            return c;
        };
        const auto icon = [this, &app, k](const av::ViewItem& it, const ImRect& r) {
            const bool dim = !it.isDir && !TypeMatched(it);
            ui::DrawIconAt(app, it.isDir ? IconKind::Folder : FileIcon(LowerExt(it.name)),
                           r.GetCenter(), 16.0f * k,
                           dim ? av::DisabledTextColor() : av::ColorOf(theme::kAccent));
        };
        const auto row = [this](const av::CellState& st) { return OnCell(st); };
        av::List(lp, cells, icon, row);
        for (int c = 0; c < 4; ++c) listColX_[c] = lp.colX[c];
        if (sort_.key != before.key || sort_.ascending != before.ascending) { // 点了表头
            av::SortItems(items_, sort_);
            RebuildView();
            scrollToTop_ = true;
            S().prefs.sort = SortKeyName(sort_.key); // 排序键持久化（方向不持久）
            SavePrefs();
        }
    }
    // 点空白：文本框失焦 + 清选（NoNavInputs 窗口里 ImGui 不会因点空白清 ActiveId）
    if (!cellClicked_ && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) &&
        !ImGui::IsMouseDragPastThreshold(ImGuiMouseButton_Left) &&
        ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
        ImGui::ClearActiveID();
        sel_.Clear();
    }
    ImGui::EndChild();
}

// ------------------------------------------------------------ 单元交互 ----
/// 单元名称的位置：瓦片 = 卡内底端的名字带；列表 = 名称列
bool FilePicker::LabelRect(const av::CellState& st, float& x, float& y, float& w) const {
    const float k = ScaleK();
    const float font = ImGui::GetFontSize();
    if (S().prefs.listView) {
        x = st.bb.Min.x + 32.0f * k;
        y = st.bb.Min.y + TextY(kListRowH * k, font);
        w = (listColX_[1] - 16.0f * k) - x;
        return w > 8.0f;
    }
    w = kTilePitch * k - 4.0f * k; // 可用宽 = 列距，略宽于卡（同资源面板）
    x = (st.bb.Min.x + st.bb.Max.x) * 0.5f - w * 0.5f;
    y = st.bb.Min.y + (kTilePad + kTileImgH + kTilePad) * k +
        TextY((kTileLabelH - kTilePad) * k, font);
    return true;
}

/// 网格 / 列表的单元回调。返回 true = 名称位已由本函数自绘（就地重命名框 / 灰显条目）
bool FilePicker::OnCell(const av::CellState& st) {
    using lemon::editor::loc::tr;
    const av::ViewItem& it = *st.item;
    if (it.key == renameKey_) {
        DrawRenameInput(st);
        return true;
    }
    if (!open_) return true; // 本帧前面的单元已确认 / 导航：条目表即将失效，不再交互
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const int pick = viewPick_[(size_t)st.index];
    // 冒烟矩形：picker.cell<i> = 显示序第 i 格（含目录与灰显项）
    testhooks::Stash(("picker.cell" + std::to_string(st.index)).c_str(), st.bb.Min, st.bb.Max);
    // 冒烟矩形：picker.tile<idx> = 第 idx 个可选文件（目录与类型不符项不计——沿用旧版条目序）
    if (pick >= 0) {
        const std::string hook = "picker.tile" + std::to_string(pick);
        testhooks::Stash(hook.c_str(), st.bb.Min, st.bb.Max);
    }
    // ---- 类型不符：灰显不可选（悬停说明原因）----
    if (!TypeMatched(it)) {
        if (st.hovered)
            ImGui::SetTooltip("%s\n%s", it.name.c_str(), tr("fp.mismatch"));
        float x, y, w;
        if (LabelRect(st, x, y, w))
            av::DrawTextEllipsified(dl, x, y, it.name, w, av::DisabledTextColor(),
                                    S().prefs.listView ? 0.0f : 0.5f);
        return true;
    }
    // ---- 选择：按下即选（同资源面板）；多选 = 系统式三态；多选模式目录不可选 ----
    //（按下帧与松开帧都要记「点在单元上」——松开帧若不记，内容区的点空白清选会误清）
    if (st.press) cellClicked_ = true;
    if (st.press && CanSelect(it)) {
        const bool multi = mode_ == Mode::Multi;
        sel_.Press(it.key, multi ? pickOrder_ : order_, multi && st.ctrl, multi && st.shift);
        if (!it.isDir && !multi && mode_ != Mode::Dir) { // 单选 = 回填文件名
            fileName_ = it.name;
            nameDirty_ = true;
            overwrite_ = false;
        }
    }
    if (st.click) { // 多选集里的一项、没拖动 → 松开收敛为单选
        cellClicked_ = true;
        if (mode_ == Mode::Multi) sel_.ReleaseCollapse(it.key, st.ctrl, st.shift);
    }
    // ---- 双击 = 主操作：目录进入；文件确认 ----
    if (st.doubleClick) {
        if (it.isDir) {
            NavigateTo(fs::path(it.path));
            return true; // 条目表已重建：st.item 等引用随即失效
        }
        if (mode_ == Mode::Dir) return false;
        fileName_ = it.name;
        nameDirty_ = true;
        RequestConfirm();
        return true;
    }
    // ---- 悬浮提示：全名 · 大小 · 修改时间 ----
    if (st.hovered && !it.isDir) {
        std::string tip = it.name;
        if (it.size > 0 || it.mtime > 0) {
            tip += "\n";
            tip += av::FormatSize(it.size);
            if (it.mtime > 0)
                tip += std::string(tip.back() == '\n' ? "" : " · ") +
                       av::FormatTime(it.mtime, (int64_t)std::time(nullptr));
        }
        ImGui::SetTooltip("%s", tip.c_str());
    }
    return false;
}

// 新建文件夹的就地重命名：名称位原位变输入框。Enter / 点别处 = 提交（帧末）；Esc = 取消
//（输入框自己还原并失焦）。非法名 / 同名 = 保持缺省名（它合法且唯一）
void FilePicker::DrawRenameInput(const av::CellState& st) {
    const float k = ScaleK();
    float x, y, w;
    if (!LabelRect(st, x, y, w)) {
        renameKey_ = 0;
        return;
    }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float font = ImGui::GetFontSize();
    ImGui::SetCursorScreenPos(ImVec2(x - 4.0f * k, y - 3.0f * k));
    ImGui::SetNextItemWidth(w + 8.0f * k);
    if (renameFocus_) {
        ImGui::SetKeyboardFocusHere();
        renameFocus_ = false;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f * k, 3.0f * k));
    const bool enter = ImGui::InputText("##folderRename", &renameBuf_,
                                        ImGuiInputTextFlags_EnterReturnsTrue |
                                            ImGuiInputTextFlags_AutoSelectAll);
    ImGui::PopStyleVar();
    const bool left = ImGui::IsItemDeactivated(); // 本帧离开输入框（Esc / 点别处）
    testhooks::Stash("picker.renameInput", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    if (left && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) escEaten_ = true;
    if (enter || left) { // 提交延到帧末：改名要重刷条目，不能在网格遍历中途做
        renameCommitKey_ = st.item->key;
        renameCommitName_ = renameBuf_;
        renameKey_ = 0;
        return;
    }
    // 进行中描边（主题 FrameBorderSize = 0，输入框自身无框）
    dl->AddRect(ImVec2(x - 5.0f * k, y - 4.0f * k), ImVec2(x + w + 5.0f * k, y + font + 4.0f * k),
                av::ColorOf(theme::kAccent), 3.0f * k, 0, k);
}

/// 类型下拉的条目文案：0 = 指定类型（场景 / 图片 / 通配扩展名），1 = 所有文件
std::string FilePicker::TypeLabel(int idx) const {
    if (idx != 0) return loc::tr("fp.type.all");
    if (ContainsExt(typeExts_, ".scene")) return loc::tr("fp.type.scene");
    for (const std::string& e : typeExts_)
        if (IsImageExt(e)) return loc::tr("fp.type.image");
    std::string label; // 其余类型：通配符并列（"*.prefab *.tileset"）
    for (const std::string& e : typeExts_) {
        if (!label.empty()) label += ' ';
        label += '*';
        label += e;
    }
    return label;
}

// ============================================================ ⑤ 底部条（高 76，两行）====
// 第一行：文件名（或 已选 N 项 / 当前目录）· 类型下拉；第二行：取消 + 主按钮。
// 另存覆盖态：名字框保留并描警示色，第二行左侧警示文字，按钮换成 取消 / 覆盖保存
void FilePicker::DrawFooter(EditorApp& app) {
    using lemon::editor::loc::tr;
    const float k = ScaleK();
    const ImRect outer = ImGui::GetCurrentWindow()->InnerRect;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float font = ImGui::GetFontSize();
    const float font13 = theme::FontSecondaryPx() * k;
    const float ctlH = kCtlH * k;
    const float fpY = TextY(ctlH, font);
    const float x0 = outer.Min.x + 12.0f * k, x1 = outer.Max.x - 12.0f * k;
    const float top = outer.Max.y - kFootH * k;
    const float y1 = top + 10.0f * k;      // 第一行
    const float y2 = y1 + ctlH + 8.0f * k; // 第二行
    dl->AddRectFilled(ImVec2(outer.Min.x, top), ImVec2(outer.Max.x, top + k),
                      av::ColorOf(theme::kBorder));

    // ---- 第一行右：类型下拉（定宽 200）----
    float rightEdge = x1;
    if (!typeExts_.empty()) {
        const float tw = 200.0f * k;
        rightEdge = x1 - tw;
        const std::string label = TypeLabel(typeIdx_);
        ImGui::SetCursorScreenPos(ImVec2(rightEdge, y1));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f * k, fpY));
        if (av::ToolButton(app, label.c_str(), true, "picker.type", IconKind::Count, true, tw)) {
            const ImVec2 mn = ImGui::GetItemRectMin(), mx = ImGui::GetItemRectMax();
            ImGui::SetNextWindowPos(ImVec2(mn.x, mx.y + 2.0f * k), ImGuiCond_Appearing);
            ImGui::OpenPopup("picker_type");
        }
        ImGui::PopStyleVar();
        if (ImGui::BeginPopup("picker_type")) {
            subPopupNow_ = true;
            static const char* kHooks[2] = {"picker.type.0", "picker.type.1"};
            for (int i = 0; i < 2; ++i) {
                const std::string item = TypeLabel(i);
                if (MenuItemHooked(item.c_str(), typeIdx_ == i, kHooks[i])) SetTypeFilter(i);
            }
            ImGui::EndPopup();
        }
    }
    const float leftX1 = rightEdge - 12.0f * k;

    // ---- 第一行左 ----
    const bool named = mode_ == Mode::Open || mode_ == Mode::Save || mode_ == Mode::Import;
    if (named) {
        // 「文件名：」+ 输入框（弹性；首帧抢键盘焦点；回车 = 主按钮）
        UpdateNameState();
        dl->AddText(ImVec2(x0, y1 + fpY), av::ColorOf(theme::kText), tr("fp.file_name"));
        const float ix = x0 + ImGui::CalcTextSize(tr("fp.file_name")).x + 8.0f * k;
        ImGui::SetCursorScreenPos(ImVec2(ix, y1));
        ImGui::SetNextItemWidth(std::max(80.0f * k, leftX1 - ix));
        if (firstFrame_) ImGui::SetKeyboardFocusHere();
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f * k, fpY));
        const bool enter = ImGui::InputText("##name", &fileName_,
                                            ImGuiInputTextFlags_EnterReturnsTrue |
                                                ImGuiInputTextFlags_AutoSelectAll);
        const bool nameEdited = ImGui::IsItemEdited();
        ImGui::PopStyleVar();
        const ImVec2 nameMin = ImGui::GetItemRectMin(), nameMax = ImGui::GetItemRectMax();
        testhooks::Stash("picker.name", nameMin, nameMax);
        if (nameEdited) {
            nameDirty_ = true;
            overwrite_ = false; // 改了名：旧的覆盖确认作废
        }
        if (overwrite_) // 提示「覆盖保存」针对的就是这个名字（输入框自身无框）
            dl->AddRect(ImVec2(nameMin.x - k, nameMin.y - k),
                        ImVec2(nameMax.x + k, nameMax.y + k),
                        av::ColorOf(theme::kTextWarn), 3.0f * k, 0, k);
        if (enter) RequestConfirm();
    } else {
        // 目录模式 = 「当前目录：」+ 路径；多选 = 「已选 N 项」+ 连选提示（13px 次级字）
        float tx = x0;
        if (mode_ == Mode::Dir) {
            dl->AddText(ImVec2(x0, y1 + fpY), av::ColorOf(theme::kText), tr("fp.current_dir"));
            tx = x0 + ImGui::CalcTextSize(tr("fp.current_dir")).x + 8.0f * k;
        }
        av::SecondaryFontScope fontScope;
        const std::string text = mode_ == Mode::Dir
                                     ? dirText_
                                     : loc::trFmt("fp.selected_fmt", {std::to_string(sel_.Count())});
        av::DrawTextEllipsified(dl, tx, y1 + TextY(ctlH, font13) - 1.0f, text, leftX1 - tx,
                                av::SecondaryTextColor());
    }

    // ---- 第二行：右对齐按钮；覆盖态在左侧加警示行 ----
    // style：0 普通 · 1 主按钮（主题蓝）· 2 覆盖保存（Stop 红调）
    const auto button = [k, ctlH, fpY](const char* label, float w, const char* hook,
                                       int style) -> bool {
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f * k, fpY));
        if (style == 1) {
            ImGui::PushStyleColor(ImGuiCol_Button, theme::kAccent);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImLerp(theme::kAccent, theme::kTextBright, 0.18f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, theme::kAccentDim);
        } else if (style == 2) {
            ImGui::PushStyleColor(ImGuiCol_Button, theme::kPlayStop);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImLerp(theme::kPlayStop, theme::kTextBright, 0.18f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImLerp(theme::kPlayStop, theme::kBgDeep, 0.30f));
        }
        const bool hit = ImGui::Button(label, ImVec2(w, ctlH));
        if (style != 0) ImGui::PopStyleColor(3);
        ImGui::PopStyleVar();
        testhooks::Stash(hook, ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
        return hit;
    };
    float r = x1;
    UpdateNameState();
    if (overwrite_) {
        const float okW = 128.0f * k, cw = 88.0f * k;
        r -= okW;
        ImGui::SetCursorScreenPos(ImVec2(r, y2));
        if (button(tr("fp.overwrite"), okW, "picker.overwrite", 2)) RequestConfirm();
        r -= cw + 8.0f * k;
        ImGui::SetCursorScreenPos(ImVec2(r, y2));
        if (button(tr("common.cancel"), cw, "picker.overwrite.cancel", 0)) overwrite_ = false;
        av::SecondaryFontScope fontScope;
        const std::string warn = loc::trFmt("fp.overwrite_fmt", {SaveTargetName()});
        av::DrawTextEllipsified(dl, x0, y2 + TextY(ctlH, font13) - 1.0f, warn, r - 12.0f * k - x0,
                                av::ColorOf(theme::kTextWarn));
    } else {
        const char* primary = mode_ == Mode::Save     ? tr("fp.save")
                              : mode_ == Mode::Import ? tr("fp.import")
                              : mode_ == Mode::Dir   ? tr("fp.select_this_dir")
                                                     : tr("fp.open");
        const float pw = std::max(96.0f * k, av::ToolButtonWidth(primary) + 12.0f * k);
        const float cw = 88.0f * k;
        const bool can = mode_ == Mode::Dir   ? true
                         : mode_ == Mode::Multi ? !sel_.Empty()
                                                : NameAllowed();
        r -= pw;
        ImGui::SetCursorScreenPos(ImVec2(r, y2));
        ImGui::BeginDisabled(!can); // 灰显仍在位：没选文件时主按钮不可点
        if (button(primary, pw, "picker.confirm", 1)) RequestConfirm();
        ImGui::EndDisabled();
        // picker.open = 主按钮的旧钩子名（--smoke-anim 按它的矩形点「打开」确认多选）
        testhooks::Stash("picker.open", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
        r -= cw + 8.0f * k;
        ImGui::SetCursorScreenPos(ImVec2(r, y2));
        if (button(tr("common.cancel"), cw, "picker.cancel", 0)) cancelRequested_ = true;
    }
}

// ---------------------------------------------------------------- 键盘 ----
// Enter = 主按钮 · Esc = 逐层退出（子弹层 → 筛选框 / 就地重命名 → 覆盖确认 → 对话框）·
// Ctrl/Cmd+L = 聚焦路径栏 · Backspace = 上级 · 多选 Ctrl/Cmd+A = 全选。
// 文本框活动时 Enter / Backspace 归文本编辑（文件名框的回车自己触发主按钮）
void FilePicker::HandleKeys(PickerResult& out) {
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        // 上一帧有子弹层：ImGui 已在 NewFrame 关掉它——这一下不落到对话框
        if (subPopupPrev_ || escEaten_) {
            escEaten_ = false;
        } else if (overwrite_) {
            overwrite_ = false; // 覆盖确认态：先退出确认（名字还在）
        } else {
            out = Finish(PickerAction::Cancel, "", {});
            return;
        }
    }
    if (cancelRequested_) {
        cancelRequested_ = false;
        out = Finish(PickerAction::Cancel, "", {});
        return;
    }
    // Ctrl/Cmd+L 在文本编辑中也生效（从文件名框跳到路径栏）
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_L) ||
        ImGui::IsKeyChordPressed(ImGuiMod_Super | ImGuiKey_L))
        focusPath_ = true;
    if (ImGui::GetIO().WantTextInput || subPopupPrev_) return;
    if (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false))
        RequestConfirm();
    if (ImGui::IsKeyPressed(ImGuiKey_Backspace, false)) GoUp();
    // mac 侧编辑器把 Ctrl 和弦映射为 Cmd → 双修饰都认
    if (mode_ == Mode::Multi &&
        (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_A) ||
         ImGui::IsKeyChordPressed(ImGuiMod_Super | ImGuiKey_A)))
        sel_.SelectAll(pickOrder_);
}

} // namespace lemon::editor
