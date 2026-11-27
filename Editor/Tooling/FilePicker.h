// Lemon 编辑器 — 文件对话框 v2（M11 批⑤，ADR-024 D14–D15；原型
// docs/AssetBrowser/prototype-file-dialog.svg）。五区：导航条 / 工具条 / 侧栏 / 内容区 /
// 底部条；内容区与资源面板共用 av::Grid / av::List / av::SelectionModel（D16）。
// 不用 OS 原生对话框（SDL dialog 异步回调 + 平台差异；编辑器内实现可无头冒烟）。
// 用法：Open*() 后每帧 Draw()，返回 PickerResult（弹窗打开期间 None 以外的动作恰好一次）。
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Tooling/ItemModel.h"

namespace lemon::editor {

class EditorApp;
namespace av {
struct CellState; // AssetView.h（本头被 EditorApp.h 引入，不反向包含）
}

enum class PickerAction { None, Open, Save, Cancel };
struct PickerResult {
    PickerAction action = PickerAction::None;
    std::string path; // 完整路径（目录 + 文件名）
    std::vector<std::string> paths; // 多选模式（action=Open 且非空 = 多选集；path = 首项）
};

/// 打开类对话框的三种形态（同一骨架，只差主按钮与确认规则）
enum class PickerKind : uint8_t { Open, Save, Import };

class FilePicker {
public:
    /// 打开 / 另存 / 导入文件。title 弹窗标题（本地化名；窗口 ID = 标题 ### 模式英文 ID）。
    /// defaultDir 起始目录（不存在 = 回落项目根 → 主目录）；defaultName 另存预填文件名；
    /// typeExts 非空 = 类型下拉「该类型 / 所有文件」（其余文件灰显不可选），另存模式下
    /// 兼作缺后缀自动补（如 {".scene"}）
    void Open(const char* title, const std::string& defaultDir, PickerKind kind,
              const std::string& defaultName = "", std::vector<std::string> typeExts = {});
    /// 目录选择模式：只列目录 + 主按钮「选择此目录」返回当前目录（action=Open）
    void OpenDir(const char* title, const std::string& defaultDir);
    /// 多选模式（动画工作台图片多选加帧）：filterExts 非空 = 类型下拉（图片 / 所有文件）。
    /// 系统式选择语义（T3-UX4）：单击 = 单选清余；Ctrl+单击 = 加选/移除；Shift+单击 = 锚点
    /// 范围连选（跳过目录与类型不符项）；Ctrl+A = 全选可选文件；双击 = 确认。确认返回 paths
    ///（action=Open，按显示序）
    void OpenMulti(const char* title, const std::string& defaultDir,
                   std::vector<std::string> filterExts);
    /// 每帧调用（app = 图标图集宿主）；弹窗打开期间返回 None 以外的动作恰好一次
    PickerResult Draw(EditorApp& app);
    bool IsOpen() const { return open_; }

    /// 侧栏「快捷位置」条目：(标签, 绝对路径)，如当前项目根 / 脚本目录。主目录由对话框
    /// 自带，不必传。打开前（或打开期间每帧）设置；内容变化时下一帧重建侧栏（调用方通常
    /// 在 IsOpen() 后才传——首帧侧栏的旧快照靠这里补上）
    void SetQuickDirs(std::vector<std::pair<std::string, std::string>> dirs) {
        if (dirs != quickDirs_) {
            quickDirs_ = std::move(dirs);
            sideDirty_ = true;
        }
    }
    /// 项目根（起始目录不存在时的第一回落；无项目 = 空）。EditorApp 开 / 关项目时设置
    static void SetProjectRoot(std::string root);

    // ---- 冒烟探针（--smoke-anim / --smoke-assets）----
    /// 多选计数（真实选择集大小）
    size_t MultiSelCountForTest() const { return sel_.Count(); }
    /// 直接走真实选择语义（点击处理器同入口；idx = 第 idx 个可选文件的下标，与
    /// 冒烟矩形 picker.tile<idx> 同一序）
    void ApplyMultiClickForTest(size_t idx, bool ctrl, bool shift);
    bool IsOpenForTest() const { return open_; }
    const std::string& DirForTest() const { return dirText_; }
    const std::vector<av::ViewItem>& ItemsForTest() const { return view_; }
    const std::string& FileNameForTest() const { return fileName_; }
    bool OverwriteForTest() const { return overwrite_; }
    bool CanGoBackForTest() const { return histIdx_ > 0; }
    bool PathBadForTest() const { return pathBad_; }
    const std::string& PathBufForTest() const { return pathBuf_; }
    int TypeFilterForTest() const { return typeIdx_; }
    bool ListViewForTest() const;
    std::vector<std::string> FavoritesForTest() const;
    std::vector<std::string> RecentForTest() const;

private:
    enum class Mode : uint8_t { Open, Save, Import, Dir, Multi };
    /// 侧栏行（三段交错：段题 / 快捷位置 / 收藏 / 最近）。icon = IconKind 的整数值
    ///（本头不引 ViewportRenderer.h）
    struct SideRow {
        int kind = 0; // 0 段题 · 1 快捷位置 · 2 收藏 · 3 最近
        int icon = 0;
        std::string label, path;
        std::string key;  // 路径的比较键（见 .cpp DirKey）
        std::string hook; // 冒烟矩形键（picker.place.<n> / picker.fav.<n> / picker.recent.<n>）
    };

    // ---- 打开 ----
    void Begin(Mode mode, const char* title, const std::string& defaultDir,
               const std::string& defaultName, std::vector<std::string> typeExts);

    // ---- 目录与条目 ----
    void SetDir(const std::filesystem::path& dir); // 换目录（清选 + 重刷；不记历史）
    void NavigateTo(const std::filesystem::path& dir); // 用户导航：压历史 + 记最近
    void GoBack();
    void GoForward();
    void GoUp();
    void Refresh();      // 枚举当前目录 → 排序 → RebuildView
    void RebuildView();  // 排序 / 名称筛选后的显示序 + 可选序 + 选择集对账
    void RebuildSideRows();
    bool TypeMatched(const av::ViewItem& it) const; // 文件扩展名在当前类型下拉范围内
    bool CanSelect(const av::ViewItem& it) const;   // 可进选择集（多选模式目录不可选）
    void NewFolder();
    void ApplyPendingRename(); // 帧末：就地重命名的提交（盘上改名 + 重刷 + 保持选中）
    void ToggleFavorite();
    void RecordRecent(const std::string& display, const std::string& key); // 最近（新 → 旧，≤ 10）
    void CommitPathInput(); // 路径栏回车：目录 = 进入；文件 = 选中回填
    void SetTypeFilter(int idx);
    void SetSortKey(av::SortKey key);
    void SetListView(bool list);
    void UpdateNameState(); // fileName_ / dir_ / 类型变了：重算「已存在的可选文件」
    std::string SaveTargetName() const; // 另存目标名（缺后缀自动补）
    std::string TypeLabel(int idx) const; // 类型下拉条目文案（0 = 指定类型；1 = 所有文件）

    // ---- 确认 ----
    void RequestConfirm() { confirmRequested_ = true; }
    bool NameAllowed() const;
    bool TryConfirm(PickerResult& out); // 主按钮 / Enter / 双击文件 的统一出口
    PickerResult Finish(PickerAction action, std::string path, std::vector<std::string> paths);

    // ---- 五区 ----
    void DrawNavBar(EditorApp& app);
    void DrawToolBar(EditorApp& app);
    void DrawSidebar(EditorApp& app);
    void DrawContent(EditorApp& app);
    void DrawFooter(EditorApp& app);
    bool OnCell(const av::CellState& st);
    void DrawRenameInput(const av::CellState& st);
    /// 单元名称的位置（标签带 / 名称列）：列表返回 false = 本视图没有名称位
    bool LabelRect(const av::CellState& st, float& x, float& y, float& w) const;
    void HandleKeys(PickerResult& out);

    // ---- 持久化（收藏 / 最近 / 视图 / 排序键：全部实例共享一份；改动即写盘）----
    static void EnsurePrefs();
    static void SavePrefs();

    // ---- 会话态 ----
    bool open_ = false;
    bool opening_ = false;    // Open 后首帧 OpenPopup
    bool firstFrame_ = true;  // 首帧：文件名框抢键盘焦点
    Mode mode_ = Mode::Open;
    std::string title_;
    std::string popupName_;   // <本地化标题>###<模式英文 ID>
    std::vector<std::string> typeExts_; // 类型下拉的扩展名集（小写含点；空 = 无下拉）
    int typeIdx_ = 0;         // 类型下拉当前项（0 = 指定类型；1 = 所有文件）
    std::vector<std::pair<std::string, std::string>> quickDirs_;

    // 目录 / 历史
    std::filesystem::path dir_;
    std::string dirText_;     // dir_ 的规范化文本（无尾斜杠）：显示 / 返回值
    std::string dirKey_;      // dir_ 的比较键（解析符号链接；收藏 / 最近 / 当前目录高亮按它比）
    std::vector<std::string> hist_;
    size_t histIdx_ = 0;

    // 条目：items_ = 当前目录全部可见条目（已排序）；view_ = 再过名称筛选后的显示序
    std::vector<av::ViewItem> items_, view_;
    std::vector<int> viewPick_;        // 与 view_ 对齐：可选序下标（不可选 = -1）
    std::vector<uint64_t> order_;      // 显示序全部键（单选模式的选择序）
    std::vector<uint64_t> pickOrder_;  // 显示序里可选文件的键（多选范围 / 全选 / picker.tile<idx>）
    av::SelectionModel sel_;
    av::SortState sort_;
    float listColX_[4] = {0, 0, 0, 0}; // 列表视图各列左边 x（名称 / 类型 / 大小 / 时间）
    int gridCols_ = 1;
    bool scrollToTop_ = false;
    std::vector<SideRow> sideRows_;
    bool sideDirty_ = false;           // quickDirs / 收藏最近变了：下一帧 Draw 重建侧栏
    std::vector<std::string> favKeys_; // 收藏条目的比较键（RebuildSideRows 同步；导航条 ★ 按它判）

    // 路径栏
    std::string pathBuf_;
    bool pathBad_ = false;        // 输入/回车了不存在的路径：红字，失焦还原
    bool pathWasActive_ = false;
    bool pathRefocus_ = false;    // 非法路径回车后正在重新聚焦（中间那一帧不算失焦）
    bool focusPath_ = false;      // Ctrl/Cmd+L：下一帧聚焦路径栏

    // 底部条
    std::string fileName_;
    std::string requireExt_;      // 另存：缺后缀自动补
    bool nameDirty_ = true;       // fileName_ / dir_ / 类型变了：重算 nameExists_
    bool nameExists_ = false;     // 打开类：fileName_ 是当前目录里可选的已存在文件
    bool overwrite_ = false;      // 另存覆盖确认态（底部条变警示行 + 覆盖保存）
    bool confirmRequested_ = false;
    bool cancelRequested_ = false; // 本帧点了「取消」

    // 工具条
    std::string filter_;
    bool filterWasActive_ = false; // 上一帧筛选框在输入（Esc 帧的焦点判定靠它）
    bool focusFilter_ = false;

    // 新建文件夹的就地重命名（提交延到帧末：改名要重刷条目，不能在网格遍历中途做）
    uint64_t renameKey_ = 0;
    std::string renameBuf_;
    bool renameFocus_ = false;              // 新输入框要主动抢键盘焦点（窗口 NoNavInputs）
    uint64_t renameCommitKey_ = 0;          // 非 0 = 帧末提交（改名为 renameCommitName_）
    std::string renameCommitName_;

    // 嵌套弹层（类型 / 排序 / 侧栏菜单）上一帧是否开着：ImGui 在 NewFrame 里先关弹层，
    // 同一帧的 Esc 不再落到对话框（否则一次 Esc 关两层）。escEaten_ = 本帧的 Esc 已被
    // 更内一层消费（筛选框清空 / 就地重命名取消）
    bool subPopupPrev_ = false, subPopupNow_ = false;
    bool escEaten_ = false;
    bool cellClicked_ = false;
};

} // namespace lemon::editor
