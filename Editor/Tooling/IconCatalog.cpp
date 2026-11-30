// Lemon 编辑器 — 图标目录实现（M15 批④；映射表 = docs/EditorUI/icon-map.md 的代码面）
#include "Tooling/IconCatalog.h"

#include <cstring>

#include "Tooling/IconMarkup.gen.h"
#include "Tooling/IconRaster.h"

namespace lemon::editor {
namespace {

constexpr const char* kKeys[kIconCount] = {
    "play",       "pause",      "step",         "stop", // 传输控制
    "move",       "rotate",     "scale",        "grid", // 变换工具
    "entity",     "image",      "camera",       "script", // 实体类型（Entity = 批④ 补画）
    "image",      "prefab",     "script",       "box", // 资产类型
    "ui",         "styleSheet", // UI 文档 / 样式表（补画）
    "audio", // 音频源
    "cursor", // Select 工具
    "magnet", // 拖拽吸附
    "plus",       "copy",       "trash",        "pencil", "search", // 列表行操作
    "sidebar",    "chevL",      "chevU",        "chevR",  "chevD", // 导航（补画 Sidebar）
    "folder",     "folderOpen", // 文件夹
    "grid",       "list", // 视图切换
    "star",       "check",      "filter",       "sort",   "home", // 工具条（Star/Sort/Home 补画）
    "import",     "trash", // 导入 / 垃圾桶（Import 补画）
    "folderPlus", "eyeOff",     "clock", // 新建文件夹（补画）/ 隐藏 / 最近
    "clip",       "animset",    "stateMachine", "table", // 类型字形（后两枚补画）
    "tileset",    "font",       "assetScene", // 类型字形（后两枚补画）
    "eye",        "lock",       "lockOpen", // 图层行（批④ 并入图集）
    "save",       "undo",       "redo",       "close",   "archive", // 框架 shell（批⑤）
    "warn",       "err",        "info",       "merge",   "start", // 批⑦ 控制台级别 / 折叠 · 批⑩ 回起点（预置）
    "sun",        "detach", // 批⑧ 层级：Light2D 行 / 脱离父级（预置）
    "entry",      "branch",     "state",      "transition", // 批⑪ 动画状态机（预置）
};
static_assert(sizeof(kKeys) / sizeof(kKeys[0]) == kIconCount, "IconKey table size");

} // namespace

const char* IconKey(IconKind k) {
    const auto i = (size_t)(uint8_t)k;
    return i < kIconCount ? kKeys[i] : nullptr;
}

const char* IconMarkup(IconKind k) {
    const char* key = IconKey(k);
    if (!key) return nullptr;
    for (const IconMarkupEntry& e : kIconMarkupTable)
        if (std::strcmp(e.key, key) == 0) return e.svg;
    return nullptr;
}

bool IconCatalogSelfCheck(std::string& err) {
    constexpr size_t tableN = sizeof(kIconMarkupTable) / sizeof(kIconMarkupTable[0]);
    if ((int)tableN != kIconMarkupCount) {
        err = "icon markup table count mismatch";
        return false;
    }
    for (uint32_t i = 0; i < kIconCount; ++i) {
        const IconKind k = (IconKind)i;
        const char* key = IconKey(k);
        if (!key || !*key) {
            err = "icon kind #" + std::to_string(i) + " has no key";
            return false;
        }
        const char* markup = IconMarkup(k);
        if (!markup) {
            err = std::string("icon key missing from markup table: ") + key;
            return false;
        }
        iconraster::Mask mask;
        if (!iconraster::RenderMarkup(markup, kIconStrokeWidth, (int)kIconPx, kIconSupersample,
                                      mask, err))
            return false; // RenderMarkup 的 err 已带原因
        bool ink = false;
        for (uint8_t a : mask.a)
            if (a > 0) {
                ink = true;
                break;
            }
        if (!ink) {
            err = std::string("icon rasterized empty: ") + key;
            return false;
        }
    }
    return true;
}

} // namespace lemon::editor