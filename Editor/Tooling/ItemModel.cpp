// Lemon 编辑器 — 条目模型实现（接口见 ItemModel.h）
#include "Tooling/ItemModel.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <ctime>

#include "Core/Fnv1a64.h"

namespace lemon::editor::av {

namespace {
unsigned char LowerAscii(unsigned char c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

bool EqualCI(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (LowerAscii((unsigned char)a[i]) != LowerAscii((unsigned char)b[i])) return false;
    return true;
}

bool IsDigit(char c) { return c >= '0' && c <= '9'; }
} // namespace

// ------------------------------------------------------------------ 排序 ----
bool NaturalLess(std::string_view a, std::string_view b) {
    size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (IsDigit(a[i]) && IsDigit(b[j])) {
            // 数字段按数值：先比有效位数，再比有效数字串（前导零不计）
            size_t ia = i, jb = j;
            while (ia < a.size() && a[ia] == '0') ++ia;
            while (jb < b.size() && b[jb] == '0') ++jb;
            size_t ie = ia, je = jb;
            while (ie < a.size() && IsDigit(a[ie])) ++ie;
            while (je < b.size() && IsDigit(b[je])) ++je;
            const size_t la = ie - ia, lb = je - jb;
            if (la != lb) return la < lb;
            if (la > 0) {
                const int c = a.compare(ia, la, b, jb, lb);
                if (c != 0) return c < 0;
            }
            i = ie;
            j = je;
            continue;
        }
        const unsigned char x = LowerAscii((unsigned char)a[i]);
        const unsigned char y = LowerAscii((unsigned char)b[j]);
        if (x != y) return x < y;
        ++i;
        ++j;
    }
    return (a.size() - i) < (b.size() - j); // 互为前缀：短者在前
}

void SortItems(std::vector<ViewItem>& items, const SortState& sort) {
    const auto less = [&sort](const ViewItem& p, const ViewItem& q) {
        if (p.isDir != q.isDir) return p.isDir; // 文件夹恒在前
        int key = 0;
        switch (sort.key) {
            case SortKey::Name:
                key = NaturalLess(q.name, p.name) ? 1 : (NaturalLess(p.name, q.name) ? -1 : 0);
                break;
            case SortKey::Modified: key = p.mtime < q.mtime ? -1 : (p.mtime > q.mtime ? 1 : 0); break;
            case SortKey::Size: key = p.size < q.size ? -1 : (p.size > q.size ? 1 : 0); break;
        }
        if (key != 0) return sort.ascending ? key < 0 : key > 0;
        return NaturalLess(p.name, q.name); // 同键：名称自然序兜底（恒升序，结果稳定）
    };
    std::stable_sort(items.begin(), items.end(), less);
}

// -------------------------------------------------------------- 文件名 ----
FileNameIssue CheckFileName(std::string_view name) {
    if (name.empty()) return FileNameIssue::Empty;
    bool onlyDots = true;
    for (const char c : name) {
        const auto u = (unsigned char)c;
        const bool illegal = u < 0x20 || u == 0x7F || c == '/' || c == '\\' || c == '<' ||
                             c == '>' || c == ':' || c == '"' || c == '|' || c == '?' || c == '*';
        if (illegal) return FileNameIssue::IllegalChar;
        if (c != '.') onlyDots = false;
    }
    if (onlyDots) return FileNameIssue::IllegalChar; // "." / ".."
    const std::string_view head = name.substr(0, name.find('.'));
    static const char* const kReserved[] = {"CON",  "PRN",  "AUX",  "NUL",  "COM1", "COM2",
                                            "COM3", "COM4", "COM5", "COM6", "COM7", "COM8",
                                            "COM9", "LPT1", "LPT2", "LPT3", "LPT4", "LPT5",
                                            "LPT6", "LPT7", "LPT8", "LPT9"};
    for (const char* r : kReserved)
        if (EqualCI(head, r)) return FileNameIssue::Reserved;
    const char last = name.back();
    if (last == '.' || last == ' ') return FileNameIssue::TrailingDotOrSpace;
    return FileNameIssue::Ok;
}

void SplitExt(std::string_view name, std::string_view& stem, std::string_view& ext) {
    const size_t dot = name.rfind('.');
    if (dot == std::string_view::npos || dot == 0) {
        stem = name;
        ext = {};
        return;
    }
    stem = name.substr(0, dot);
    ext = name.substr(dot);
}

std::string UniqueName(std::string_view base, const std::vector<std::string>& existing,
                       bool splitExtension) {
    const auto taken = [&](std::string_view n) {
        for (const std::string& e : existing)
            if (EqualCI(e, n)) return true;
        return false;
    };
    if (!taken(base)) return std::string(base);
    std::string_view stem = base, ext;
    if (splitExtension) SplitExt(base, stem, ext);
    for (int i = 2; i < 1000000; ++i) {
        std::string cand = std::string(stem) + " " + std::to_string(i) + std::string(ext);
        if (!taken(cand)) return cand;
    }
    return std::string(stem) + " ~" + std::string(ext); // 百万重名 = 理论兜底
}

bool ContainsCI(std::string_view hay, std::string_view needle) {
    if (needle.empty()) return true;
    if (needle.size() > hay.size()) return false;
    for (size_t i = 0; i + needle.size() <= hay.size(); ++i) {
        size_t k = 0;
        while (k < needle.size() &&
               LowerAscii((unsigned char)hay[i + k]) == LowerAscii((unsigned char)needle[k]))
            ++k;
        if (k == needle.size()) return true;
    }
    return false;
}

uint64_t PathKey(std::string_view path) {
    // "D:" 前缀 = 文件夹域（与资产 guid 键共处一个选择集时免除同值之虞）
    Fnv1a64 f;
    f.Mix("D:", 2);
    f.Mix(path.data(), path.size());
    const uint64_t h = f.Value();
    return h ? h : 1;
}

// ------------------------------------------------------------ 列表列文本 ----
std::string FormatSize(uintmax_t bytes) {
    if (bytes == 0) return {};
    char buf[32];
    if (bytes < 1024) {
        std::snprintf(buf, sizeof(buf), "%llu B", (unsigned long long)bytes);
    } else {
        const char* const units[] = {"KB", "MB", "GB", "TB"};
        double v = (double)bytes / 1024.0;
        int u = 0;
        while (v >= 1024.0 && u < 3) {
            v /= 1024.0;
            ++u;
        }
        std::snprintf(buf, sizeof(buf), v >= 10.0 ? "%.0f %s" : "%.1f %s", v, units[u]);
    }
    return buf;
}

std::string FormatTime(int64_t unixSec, int64_t nowSec) {
    if (unixSec <= 0) return {};
    const std::time_t t = (std::time_t)unixSec, now = (std::time_t)nowSec;
    // 主线程调用（UI 列）。std::localtime 每次返回同一个静态缓冲——两次调完再拷
    // 会拿到同一个值（单测实抓：往年恒判成同年），必须调一次拷一次。
    // MSVC 对 localtime 报 C4996（建议 localtime_s，而其 C11 / C++17 两种签名参数序
    // 相反）——就地压制
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4996)
#endif
    const std::tm* pt = std::localtime(&t);
    if (!pt) return {};
    const std::tm tm = *pt;
    const std::tm* pn = std::localtime(&now);
    if (!pn) return {};
    const std::tm tmNow = *pn;
#if defined(_MSC_VER)
#pragma warning(pop)
#endif
    char buf[32];
    if (tm.tm_year == tmNow.tm_year)
        std::snprintf(buf, sizeof(buf), "%02d-%02d %02d:%02d", tm.tm_mon + 1, tm.tm_mday,
                      tm.tm_hour, tm.tm_min);
    else
        std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d", tm.tm_year + 1900, tm.tm_mon + 1,
                      tm.tm_mday);
    return buf;
}

int64_t FileClockToUnix(const std::filesystem::file_time_type& t) {
    using namespace std::chrono;
    static const int64_t offset = [] {
        const auto sys = duration_cast<seconds>(system_clock::now().time_since_epoch()).count();
        const auto file =
            duration_cast<seconds>(std::filesystem::file_time_type::clock::now().time_since_epoch())
                .count();
        return (int64_t)sys - (int64_t)file;
    }();
    return offset + (int64_t)duration_cast<seconds>(t.time_since_epoch()).count();
}

// ------------------------------------------------------------ 选择模型 ----
std::vector<uint64_t> SelectionModel::SelectedInOrder(const std::vector<uint64_t>& order) const {
    std::vector<uint64_t> out;
    out.reserve(sel_.size());
    for (uint64_t k : order)
        if (sel_.count(k)) out.push_back(k);
    return out;
}

uint64_t SelectionModel::Sole() const {
    if (sel_.size() != 1) return 0;
    return *sel_.begin();
}

void SelectionModel::Clear() { // 点空白 / 换目录：选择、锚点、焦点一并清
    sel_.clear();
    anchor_ = 0;
    focus_ = 0;
    collapseKey_ = 0;
}

void SelectionModel::SelectOnly(uint64_t key) {
    sel_.clear();
    sel_.insert(key);
    anchor_ = key;
    focus_ = key;
    collapseKey_ = 0;
}

void SelectionModel::RangeTo(uint64_t key, const std::vector<uint64_t>& order) {
    if (order.empty()) return;
    const uint64_t from = anchor_ ? anchor_ : order.front();
    auto pos = [&](uint64_t k) {
        const auto it = std::find(order.begin(), order.end(), k);
        return it == order.end() ? -1 : (int)(it - order.begin());
    };
    int a = pos(from), b = pos(key);
    if (a < 0) a = 0;
    if (b < 0) return;
    if (a > b) std::swap(a, b);
    sel_.clear();
    for (int i = a; i <= b; ++i) sel_.insert(order[(size_t)i]);
}

bool SelectionModel::Press(uint64_t key, const std::vector<uint64_t>& order, bool toggle,
                           bool range) {
    focus_ = key;
    collapseKey_ = 0;
    if (range) {
        if (!anchor_) anchor_ = order.empty() ? key : order.front();
        std::unordered_set<uint64_t> prev = sel_;
        RangeTo(key, order);
        return prev != sel_;
    }
    anchor_ = key;
    if (toggle) {
        if (sel_.count(key))
            sel_.erase(key);
        else
            sel_.insert(key);
        return true;
    }
    if (sel_.count(key)) { // 已选中：保持多选（拖动将搬动整个选择集），松开再收敛
        if (sel_.size() > 1) collapseKey_ = key;
        return false;
    }
    sel_.clear();
    sel_.insert(key);
    return true;
}

bool SelectionModel::ReleaseCollapse(uint64_t key, bool toggle, bool range) {
    const uint64_t armed = collapseKey_;
    collapseKey_ = 0;
    if (!armed || armed != key || toggle || range) return false;
    if (sel_.size() <= 1 || !sel_.count(key)) return false;
    sel_.clear();
    sel_.insert(key);
    anchor_ = key;
    return true;
}

void SelectionModel::SelectAll(const std::vector<uint64_t>& order) {
    sel_.clear();
    for (uint64_t k : order) sel_.insert(k);
    if (!order.empty()) anchor_ = order.front();
}

void SelectionModel::RetainOnly(const std::vector<uint64_t>& order) {
    std::unordered_set<uint64_t> keep(order.begin(), order.end());
    for (auto it = sel_.begin(); it != sel_.end();)
        it = keep.count(*it) ? ++it : sel_.erase(it);
    if (!keep.count(anchor_)) anchor_ = 0;
    if (!keep.count(focus_)) focus_ = 0;
    if (!keep.count(collapseKey_)) collapseKey_ = 0;
}

uint64_t SelectionModel::Land(uint64_t key, const std::vector<uint64_t>& order, bool shift) {
    focus_ = key;
    collapseKey_ = 0;
    if (shift)
        RangeTo(key, order);
    else
        SelectOnly(key);
    return key;
}

uint64_t SelectionModel::MoveLinear(int delta, const std::vector<uint64_t>& order, bool shift) {
    if (order.empty() || delta == 0) return 0;
    const int n = (int)order.size();
    const auto it = std::find(order.begin(), order.end(), focus_);
    if (it == order.end()) // 无焦点（初进 / 清选后）：从行进方向的对侧进入
        return Land(order[(size_t)(delta > 0 ? 0 : n - 1)], order, shift);
    const int next = (int)(it - order.begin()) + delta;
    if (next < 0 || next >= n) return focus_; // 到头：原地不动
    return Land(order[(size_t)next], order, shift);
}

uint64_t SelectionModel::MoveGrid(int dx, int dy, int cols, const std::vector<uint64_t>& order,
                                  bool shift) {
    if (order.empty() || cols <= 0) return 0;
    return MoveLinear(dx + dy * cols, order, shift);
}

} // namespace lemon::editor::av
