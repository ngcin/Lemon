// Lemon 编辑器 — 图标标识与烘焙常量（M15 批④ 图标管线）
// 源 = docs/EditorUI/ui.mjs ICONS（16 栅格 / 1.5 描边）；IconKind → 键的映射见 IconCatalog。
#pragma once

#include <cstdint>

namespace lemon::editor {

/// UI 图标集（M4.7b 决议 D1：自绘最小集；M15 批④ 源改原型 SVG 路径、贴图 64px）。
/// 槽位 = 枚举序（形状页单横条，白色形状 + alpha 覆盖 → ImGui::Image 染色）。
enum class IconKind : uint8_t {
    Play = 0,
    Pause,
    Step,
    Stop, // 传输控制
    Move,
    Rotate,
    Scale,
    Grid, // 变换工具
    Entity,
    Sprite,
    Camera,
    Script, // 实体类型（Hierarchy 行前）
    AssetSprite,
    AssetPrefab,
    AssetScript,
    AssetGeneric, // 资产类型
    AssetRml,
    AssetRcss, // UI 文档/样式表（M6b 批③b，ADR-014）
    AssetAudio, // 音频源（M6c 批①，ADR-015：扬声器 + 声波）
    Cursor, // Select 工具（Godot 式选择模式）
    Magnet, // 拖拽吸附开关（Godot 磁铁语义）
    Add,
    Duplicate,
    Delete,
    Rename,
    Search, // 列表行操作（动画工作台 v3.1 左列图标化）
    // ---- M11（ADR-024 D17）：资源面板 / 文件对话框的导航、文件夹与类型字形 ----
    Sidebar,
    Back,
    UpDir,
    ChevronRight,
    ChevronDown, // 导航条 / 目录树（前进 = Back 镜像）
    Folder,
    FolderOpen, // 文件夹（树行 / 卡片 / 侧栏）
    ViewGrid,
    ListView, // 视图切换
    Star,
    Check,
    Filter,
    Sort,
    Home,
    Import,
    Trash, // 工具条 / 操作栏 / 侧栏（刷新 = Rotate）
    FolderAdd,
    EyeOff,
    Clock, // 文件对话框（M11 批⑤）：新建文件夹 / 隐藏文件 / 最近
    AssetClip,
    AssetAnimSet,
    AssetController,
    AssetTable, // 类型字形（此前共用通用件）
    AssetTileset,
    AssetFont,
    AssetScene,
    // ---- M15 批④：图层行眼睛/锁并入形状页（原 LayerIcons 手画）----
    Eye,
    Lock,
    LockOpen,
    // ---- M15 批⑤：框架 shell（工具栏左段 + 主菜单行内图标）----
    Save,
    Undo,
    Redo,
    Close,
    Archive,
    // ---- M15 批⑥⑦⑩ 预置（三线并行前由主会话统一补枚；各批只消费不新增）----
    Warn,
    Err,
    Info, // 控制台三级别图标（批⑦）
    Merge, // 控制台「折叠重复」开关（批⑦）
    Start, // 动画面板「回起点」（批⑩）
    // ---- M15 批⑧ 预置（层级自绘：行类型图标 + 右键「脱离父级」）----
    Sun,    // Light2D 行图标（原型 ENT.light）
    Detach, // 层级右键「脱离父级」（原型 detach）
    // ---- M15 批⑪ 预置（动画状态机：Entry 角标 / Any 分支 / 检查器标题）----
    Entry,      // Entry 状态角标（原型 entry）
    Branch,     // Any State 节点（原型 branch）
    State,      // 节点检查器标题（原型 state）
    Transition, // 边检查器标题（原型 transition）
    Count
};
inline constexpr uint32_t kIconCount = (uint32_t)IconKind::Count;

/// 形状页烘焙口径（M15 批④；批④a spike 实测 ss=4 / 64px / sw=1.5 ≈ 0.4ms/枚）
inline constexpr uint32_t kIconPx = 64;
inline constexpr float kIconStrokeWidth = 1.5f; // 16 栅格单位（原型 icon() 默认）
inline constexpr int kIconSupersample = 4;

} // namespace lemon::editor