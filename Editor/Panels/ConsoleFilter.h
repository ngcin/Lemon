// Lemon 编辑器 — 控制台纯逻辑（M15 批⑦）：过滤 / 折叠分组。无 ImGui 依赖，入单测。
#pragma once

#include <cctype>
#include <vector>

#include "Tooling/EditorLog.h"

namespace lemon::editor::console {

/// 行是否可见：级别位在掩码内，且（needle 为空 或 大小写不敏感子串命中——仅 ASCII 折大小写，
/// 非 ASCII 字节原样比较，UTF-8 文本不会因截断误配）
inline bool LineVisible(const EditorLogLine& l, uint32_t levelMask, const char* needle) {
    if (!(levelMask & (1u << (int)l.level))) return false;
    if (needle == nullptr || *needle == '\0') return true;
    for (const char* p = l.text.c_str(); *p; ++p) {
        const char* a = p;
        const char* b = needle;
        while (*b) {
            if (*a == '\0') break;
            const int ca = (unsigned char)*a < 0x80 ? std::tolower((unsigned char)*a)
                                                     : (unsigned char)*a;
            const int cb = (unsigned char)*b < 0x80 ? std::tolower((unsigned char)*b)
                                                     : (unsigned char)*b;
            if (ca != cb) break;
            ++a;
            ++b;
        }
        if (*b == '\0') return true;
    }
    return false;
}

/// 折叠分组末下标：从 i 起「连续同级别同文本」的最后一条（≥ i）
inline size_t CollapseRunEnd(const std::vector<EditorLogLine>& lines, size_t i) {
    size_t j = i;
    while (j + 1 < lines.size() && lines[j + 1].level == lines[i].level &&
           lines[j + 1].text == lines[i].text)
        ++j;
    return j;
}

} // namespace lemon::editor::console
