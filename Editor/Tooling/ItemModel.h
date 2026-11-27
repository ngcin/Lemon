// Lemon 编辑器 — 条目模型（M11 批①：资源面板 / 文件对话框共用的纯逻辑件，ADR-024 D16）
// ImGui-free：编入 lemon-editor-core，lemon-tests 直测。
//   * ViewItem       —— 一格/一行的显示数据（键稳定：资产 = guid，文件夹/对话框条目 = 路径哈希）
//   * SortItems      —— 文件夹恒在前；名称（自然序）/ 修改时间 / 大小
//   * SelectionModel —— 文件管理器式多选：单击清并选 / Ctrl 切换 / Shift 范围 / 全选 /
//                       焦点移动（线性 + 网格）/ 换视图剔除
//   * 文件名工具     —— 合法性校验 / 词干·扩展名拆分 / 自动编号 / 大小写不敏感子串
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include "Assets/AssetTypes.h"

namespace lemon::editor::av {

struct ViewItem {
    uint64_t key = 0;       // 稳定键（0 = 无）
    std::string name;       // 显示名（文件名 / 文件夹名）
    std::string path;       // 资源面板 = 项目相对路径；文件对话框 = 绝对路径
    std::string sub;        // 名称下的次级行（搜索结果 = 相对子路径）；空 = 不画
    bool isDir = false;
    assets::AssetType type = assets::AssetType::Generic;
    uintmax_t size = 0;     // 字节（目录 = 0）
    int64_t mtime = 0;      // 修改时间（Unix 秒；0 = 未知）
};

// ------------------------------------------------------------------ 排序 ----
enum class SortKey : uint8_t { Name, Modified, Size };

struct SortState {
    SortKey key = SortKey::Name;
    bool ascending = true; // 名称默认升序；时间/大小首次点选 = 降序（见 ClickHeader）

    /// 表头点击：同键翻转升降；换键取该键惯用初始方向（名称升序，时间/大小降序）
    void ClickHeader(SortKey k) {
        if (key == k)
            ascending = !ascending;
        else
            key = k, ascending = (k == SortKey::Name);
    }
};

/// 自然序比较（数字段按数值："a2" < "a10"）；ASCII 大小写不敏感
bool NaturalLess(std::string_view a, std::string_view b);

/// 原地排序（稳定：同键按自然序名称兜底；文件夹恒在前、不参与键比较）
void SortItems(std::vector<ViewItem>& items, const SortState& sort);

// -------------------------------------------------------------- 文件名 ----
enum class FileNameIssue : uint8_t {
    Ok,
    Empty,              // 空串
    IllegalChar,        // 路径分隔符 / Windows 非法字符 / 控制字符 / 只由点组成（. 与 ..）
    Reserved,           // Windows 保留设备名（CON PRN AUX NUL COM1-9 LPT1-9）
    TrailingDotOrSpace, // 以点或空格结尾
};

/// 文件名合法性（就地重命名 / 新建文件夹共用，D8）。跨平台取 Windows 规则——
/// mac 上合法但换机器会出事的名字在这里就拒
FileNameIssue CheckFileName(std::string_view name);

/// 词干 / 扩展名拆分："hero.png" → "hero" + ".png"；点开头无扩展名的 ".gitignore" 整体为词干。
/// 两个视图都指向 name 内部（调用方即刻消费）
void SplitExt(std::string_view name, std::string_view& stem, std::string_view& ext);

/// 同目录自动编号："base" 不在 existing 里 = 原名；否则 "base 2"、"base 3" …
/// splitExtension = 文件（"hero.png" → "hero 2.png"）；文件夹传 false（名字里的点不动）。
/// existing = 该目录现有名字；ASCII 大小写不敏感（macOS / Windows 默认文件系统不区分）
std::string UniqueName(std::string_view base, const std::vector<std::string>& existing,
                       bool splitExtension);

/// ASCII 大小写不敏感子串（Hierarchy 搜索 / 资源搜索 / 对话框筛选同语义）
bool ContainsCI(std::string_view hay, std::string_view needle);

/// 路径 → 稳定键（FNV-1a 64 单源；文件夹 / 对话框条目的 ViewItem::key）
uint64_t PathKey(std::string_view path);

// ------------------------------------------------------------ 列表列文本 ----
/// 字节数 → "834 B" / "1.2 KB" / "3.4 MB"（一位小数，满 10 取整）；0 / 目录 = 空串
std::string FormatSize(uintmax_t bytes);

/// Unix 秒 → "11-26 20:14"（与 nowSec 同年）/ "2025-12-01"（往年）；0 = 空串。本地时区
std::string FormatTime(int64_t unixSec, int64_t nowSec);
/// 文件系统时间点 → Unix 秒（libc++ 的 file_clock 没有 to_utc：按「此刻」两种时钟的秒差
/// 当固定偏移——两钟都是稳态走秒，差值恒定）
int64_t FileClockToUnix(const std::filesystem::file_time_type& t);

// ------------------------------------------------------------ 选择模型 ----
// 选择集（无序）+ 锚点（Shift 范围基准）+ 焦点项（键盘移动起点）。键 = ViewItem::key；
// 「显示序」每次操作由调用方传入（过滤/排序后调用方才有）。鼠标语义对齐系统文件
// 管理器：按下即选（随后的拖动搬动整个选择集）；按下的是多选集里的一项且没拖动 →
// 松开时收敛为单选。
class SelectionModel {
public:
    // ---- 查询 ----
    bool Has(uint64_t key) const { return sel_.count(key) != 0; }
    bool Empty() const { return sel_.empty(); }
    size_t Count() const { return sel_.size(); }
    /// 按显示序取出（不在 order 里的选中键忽略）
    std::vector<uint64_t> SelectedInOrder(const std::vector<uint64_t>& order) const;
    /// 唯一选中键（Count() == 1 时有效，否则 0）
    uint64_t Sole() const;
    uint64_t Anchor() const { return anchor_; }
    uint64_t Focus() const { return focus_; } // 可不在选择集里

    // ---- 鼠标 ----
    void Clear();
    void SelectOnly(uint64_t key);
    /// 按下：range = 锚点到 key 的连续段；toggle = 切换 key；否则 key 未选中时清并选。
    /// 返回 true = 选择集变化
    bool Press(uint64_t key, const std::vector<uint64_t>& order, bool toggle, bool range);
    /// 松开（未发生拖动、且就松在该项上）：按下时 key 已在多选集里且无修饰键 →
    /// 收敛为单选。返回 true = 变化
    bool ReleaseCollapse(uint64_t key, bool toggle, bool range);
    void SelectAll(const std::vector<uint64_t>& order);
    /// 剔除不再显示的键（删除 / 换目录 / 换过滤后）；锚点或焦点被剔除时清零
    void RetainOnly(const std::vector<uint64_t>& order);

    // ---- 键盘 ----
    void SetFocus(uint64_t key) { focus_ = key; }
    /// 线性步进（列表 ↑↓；网格 = dx + dy × 列数，行尾自然折行）。焦点不在显示序里
    /// 时从头/尾进入。shift = 以锚点扩选，否则单选。返回新焦点键（空表 = 0）
    uint64_t MoveLinear(int delta, const std::vector<uint64_t>& order, bool shift);
    /// 网格步进（←→ 行内移动、行尾折到下一行 / 上一行；↑↓ 按列数）
    uint64_t MoveGrid(int dx, int dy, int cols, const std::vector<uint64_t>& order, bool shift);

private:
    uint64_t Land(uint64_t key, const std::vector<uint64_t>& order, bool shift);
    void RangeTo(uint64_t key, const std::vector<uint64_t>& order);

    std::unordered_set<uint64_t> sel_;
    uint64_t anchor_ = 0;
    uint64_t focus_ = 0;
    uint64_t collapseKey_ = 0; // 非 0 = 该键按下时已在多选集内，松开时收敛
};

} // namespace lemon::editor::av
