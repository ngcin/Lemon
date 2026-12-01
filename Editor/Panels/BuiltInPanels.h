// Lemon 编辑器 — 内建面板声明（实现分布见同名 .cpp；CreateAllPanels 统一注册）
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "ECS/Hierarchy.h" // WorldTransform2D（Select resize 的父链世界变换缓存）

#include "Assets/AssetDatabase.h"
#include "Assets/AnimAsset.h" // assets::ClipData（AnimationPanel 编辑态副本）
#include "Assets/AnimEventRegistry.h" // M8 批⑬：AnimEventIdByName（ForTest 钩子内联）
#include "Assets/ControllerAsset.h" // assets::ControllerData（AnimControllerPanel 编辑态）
#include "Assets/TableAsset.h" // assets::TableData（AssetBrowserPanel .tab 表格区缓存）
#include "Assets/TilesetAsset.h" // M9 批④：TilePalettePanel 编辑态（解析/序列化）
#include "Tooling/ItemModel.h" // av::ViewItem / SelectionModel（AssetBrowser 条目与选择，M11）
#include "Tooling/AssetView.h" // av::CellState / ListParams（AssetBrowser 内容区单元交互，M11）
#include "imgui_internal.h" // ImGuiID / ImRect / ImGuiPayload（AssetDragPayload 落点与预览矩形）
#include "Components/CoreComponents.h"
#include "ECS/ComponentRegistry.h"
#include "ECS/Entity.h"
#include "ECS/Tilemap.h" // M12 批⑤a：图层行/选择模型（活动层、锁、order）
#include "Interaction/WheelZoom.h" // 滚轮缩放纯逻辑（SceneView：Defold 同公式 + 指数趋近）
#include "Panels/Panel.h"
#include "Panels/WheelStepFilter.h" // 滚轮步进节流器（Animation/AnimController 两面板）
#include "SnapshotStack.h" // 批⑩b：AnimControllerPanel 面板本地撤销栈（editor-core 头）
#include "Tooling/FilePicker.h" // AnimationPanel 面板私有文件选择器（v3.1 选图）
#include "Renderer/Camera2D.h"

namespace lemon::scripting {
struct ScriptSlot; // M8.5 批③：Inspector 脚本字段行的槽参数（ScriptBox.h 定义）
}

namespace lemon::editor {

using renderer::Camera2D;

class ViewportRenderer;

// 性能批② ui 段探针（LEMON_BENCH_UI_PROBE 开启时 HierarchyPanel 累计；
// --bench-survivor 裁决打印"占 ui 段百分比"）。零开关零成本：环境变量不存在
// 时 OnGui 内只剩一次 bool 读。
struct UiPanelProbe {
    double totalMs = 0.0;
    uint64_t frames = 0;
};
UiPanelProbe HierarchyPanelProbe();

class HierarchyPanel final : public IEditorPanel {
public:
    const char* Name() const override { return "Hierarchy"; }
    void OnGui(EditorApp& app) override;

    // ---- M12 批⑤a：图层 UI（--smoke-tile 走同路径，对话框确认同函数）----
    bool CreateLayerForTest(EditorApp& app, const std::string& name);
    bool DuplicateLayerForTest(EditorApp& app, uint32_t layerId);
    bool DeleteLayerForTest(EditorApp& app, uint32_t layerId);
    bool RenameLayerForTest(EditorApp& app, uint32_t layerId, const std::string& name);
    bool MoveLayerToSideForTest(EditorApp& app, uint32_t layerId, bool above);
    bool TilemapGroupDrawnForTest() const { return tilemapGroupDrawn_; }
    /// 组可见性纯谓词（无图 / 搜索态隐藏）；面板绘制与冒烟共用
    static bool TilemapGroupVisibleForTest(const ecs::Scene& scene, const char* filter);

private:
    /// 单行绘制（树节点 + 图标 + 选择/重命名/拖拽/右键菜单）；返回节点展开态。
    /// 行体与子遍历拆分 = 万级平铺列表可走 ImGuiListClipper 只画可见行（性②）
    bool DrawNodeRow(EditorApp& app, ecs::Entity e);
    void DrawNode(EditorApp& app, ecs::Entity e, bool hasHierarchy);
    /// 批⑩：Play 态场景组渲染（DDOL 置顶合成组 → 已装载档案组（记录序）→
    /// 未指派兜底组；未指派根显示归并活动组）。编辑态平铺路径不经此。
    void DrawPlaySceneGroups(EditorApp& app);
    void StartRename(ecs::Scene& s, ecs::Entity e);  // M4.6 §4-7：F2/右键/叶子双击进入
    void CommitRename(EditorApp& app, ecs::Entity e, bool apply);
    static bool PassFilter(ecs::Scene& s, ecs::Entity e, const char* filter);
    static bool SubtreeMatches(ecs::Scene& s, ecs::Entity e, const char* filter);
    static bool SubtreeMatchesRec(ecs::Scene& s, ecs::Entity e, const char* filter,
                                  int depth); // #35：递归实现（深度帽 64 防坏档环链）

    // ---- M12 批⑤a：层级「瓦片地图」组 ----
    struct LayerRowAction {
        enum Kind : uint8_t { None, Duplicate, Delete, MoveBefore, MoveToSide } kind = None;
        uint32_t layerId = 0;
        uint32_t beforeId = 0;
        bool above = false;
    };
    void DrawTilemapGroup(EditorApp& app);
    LayerRowAction DrawLayerSeparator(EditorApp& app);
    LayerRowAction DrawLayerRow(EditorApp& app, ecs::TilemapLayer& layer, size_t index);
    void DrawLayerDialogs(EditorApp& app);
    void StartLayerRename(ecs::TilemapData& tm, uint32_t layerId);
    void CommitLayerRename(EditorApp& app, bool apply);
    void ApplyLayerAction(EditorApp& app, const LayerRowAction& action);
    bool CreateLayerInternal(EditorApp& app, const std::string& name, uint64_t tilesetGuid);
    bool DeleteLayerNow(EditorApp& app, uint32_t layerId); // 确认后/空层直接删
    void RequestLayerDelete(EditorApp& app, uint32_t layerId);
    void ToggleLayerEnabled(EditorApp& app, uint32_t layerId);

    std::string filter_;
    std::unordered_set<uint64_t> openedOnce_;
    // 批⑫ #32：openedOnce_ 的场景代数锚（ActiveScene 指针）——换场景/进出 Play
    // 即整集清空（首见默认展开语义只需在单场景渲染会话内有效；Play 期 spawn
    // 实体 id 逐条入集原为单调增长永不回收）
    const ecs::Scene* openedOnceScene_ = nullptr;
    std::vector<ecs::Entity> rootCache_; // 根收集复用容量（性②：每帧 Each 一次）
    ecs::Entity renaming_{};    // 重命名中的实体（Null = 无）
    bool renameFocus_ = false; // 重命名输入框首帧聚焦
    std::string renameBuf_;
    // （M15 批⑮：uiDocPickOpen_ 随 UIDocument 选择模态上移 EditorApp——「实体」
    // 菜单与层级弹窗/右键同源命令，面板关着也能走通）
    // ---- M12 批⑤a：图层 UI 状态 ----
    bool tilemapGroupDrawn_ = false; // 本帧组是否绘制（冒烟「无图隐藏」）
    uint32_t renamingLayer_ = 0;     // 图层重命名目标 id（0 = 无）
    bool layerRenameFocus_ = false;
    std::string layerRenameBuf_;
    bool layerCreateOpen_ = false;   // 延迟开模态（下一帧根窗口 OpenPopup）
    bool layerCreateFocus_ = false;
    char layerCreateName_[64] = {};
    uint64_t layerCreateTileset_ = 0;
    std::string layerCreateErr_;
    uint32_t layerDeletePending_ = 0; // 非空层删除确认待开（0 = 无）
    uint32_t layerDeleteTarget_ = 0;  // 确认弹窗当前目标
};

class InspectorPanel final : public IEditorPanel {
public:
    const char* Name() const override { return "Inspector"; }
    void OnGui(EditorApp& app) override;
    /// 全部展开组件头（= 组件头右键「全部展开」；冒烟注入定位用）
    void RequestExpandAll() { setAllOpen_ = 1; }

private:
    void DrawComponent(EditorApp& app, const ecs::ComponentMeta& meta, ecs::Entity e);
    void DrawFields(EditorApp& app, const ecs::ComponentMeta& meta, void* comp, ecs::Entity e);
    void DrawArraySeg(EditorApp& app, const ecs::ComponentMeta& meta, void* comp,
                      bool& anyActive, bool& anyDeactivated);
    /// 新建脚本（2026-10-14 A 件二轮）：模板 .cs 落盘 locRel（项目根相对，脚本工程
    /// （Assets/Scripts，旧布局 Game/ 兜底）内子目录按需创建，命名空间随目录推导）
    /// + GameMain.Configure 追加 Register 行；watcher 热重载链自动编译换域。
    /// 返回 false = 落盘/无工程/越界失败
    bool CreateNewScript(EditorApp& app, const std::string& name, const std::string& locRel);

    std::unordered_set<uint64_t> openedHeaders_;
    // ---- 组件默认折叠三件套（2026-10-14）----
    int setAllOpen_ = -1;         // 右键"全部折叠/全部展开"请求：-1 无 / 0 折 / 1 展；
                                  // 组件遍历（含脚本段）逐头直写存储后消费
    int autoExpandCompId_ = -1;   // 新增组件 id：首帧强制展开（一次性；压过折叠记忆）
    bool autoExpandScript_ = false; // 挂脚本后脚本段强制展开（一次性）
    // ---- 新建脚本（2026-10-14 A 件；同日二轮重设计：类名 + 存储路径 + 预览）----
    FilePicker scriptPicker_;      // 存储目录浏览（脚本工程根内；模态不叠加，向导同款回路）
    std::string newScriptName_;    // 类名（std::string 直绑 InputText）
    std::string newScriptLoc_;     // 存储目录（项目根相对，默认 Assets/Scripts；会话内记忆上次）
    bool newScriptOpen_ = false;   // 延迟开模态（菜单项帧置位，add_script 弹窗收栈后消费）
    bool newScriptFocus_ = false;  // 模态首帧聚焦类名输入
    bool newScriptReopen_ = false; // 目录选择器关闭后重开对话框
    // 自动挂载（A 件三补）：创建成功 → 记实体+类名；热重载换域出新类型即挂
    //（轮询不挂钩子——换域时序在 EditorApp 侧；15s 超时兜编译失败）
    ecs::Entity pendingAttachEntity_ = ecs::Entity::Null();
    std::string pendingAttachClass_;
    double pendingAttachDeadline_ = 0.0; // ImGui::GetTime() 秒
    // 属性轨空闲缓存（M4.7d 修：按 组件键→快照 多槽——原单槽被"排最后的组件"
    // 的空闲刷新覆盖，编辑首个组件时 key 永不匹配 → 控件编辑不进 Undo）
    std::unordered_map<uint64_t, std::vector<uint8_t>> idleSnaps_;
    // ---- M8.5 批③：脚本字段拖拽的 Undo 前值（袋 JSON 原文；激活沿拍一次，
    // 松手沿入栈——拖拽天然合并，与组件属性轨同语义）----
    std::string sfUndoBefore_;
    uint64_t sfUndoGuid_ = 0;
    const void* sfUndoField_ = nullptr; // 字段描述指针（配对校验，防跨行串值）
    // 批⑫ #28：配对键升级为 (guid, &fd) 且 guid!=0；帧号 = 配对行最近一次
    // 绘制帧——行未绘制（段折叠/滚出裁剪/切换选中）超一帧即清配对（结束沿
    // IsItemDeactivatedAfterEdit 只在释放后那一帧有效，行不画则永不可达，
    // 陈旧配对会让后续别实体同名字段的编辑静默失 Undo）
    int sfUndoFrame_ = 0;
    // 批⑫ #28：组件属性轨同款护栏——上一帧仍在交互（anyActive）、本帧既无
    // active 也无 deactivated = 结束沿被吞（段折叠/滚出），空闲快照不得刷成
    // 改后值（否则该次编辑永不出现在 Undo）
    int lastFieldActiveFrame_ = 0;
    /// 脚本字段行（值双态：Edit = 影子值袋 / Play = field_get-set 桥）
    void DrawScriptFieldRow(EditorApp& app, ecs::Entity e, const scripting::ScriptSlot& slot,
                            const scripting::ScriptFieldDesc& fd);
    // ---- M12 批⑤b：检查器图层页（Primary 为空且图层选中时）----
    void DrawLayerPage(EditorApp& app);
    void DrawLayerDialogs(EditorApp& app);
    uint32_t layerNameId_ = 0;
    std::string layerNameBuf_;
    uint32_t layerActionPending_ = 0; // 清空/删除确认目标（0 = 无）
    uint32_t layerDialogTarget_ = 0;  // 当前弹窗目标
    bool layerActionClear_ = false;   // true = 清空；false = 删除
};

/// SceneView（M4.2）：编辑相机 + 拾取 + Gizmo 三态 + 网格吸附（§2.2）
/// M4.7c：一段式拖拽（4px 阈值，D5）/Move 轴约束/Esc 取消/hover 轮廓
class SceneViewPanel final : public IEditorPanel {
public:
    const char* Name() const override { return "Scene"; }
    void OnGui(EditorApp& app) override;

    // --smoke-drag 注入定位（M4.7c 交互回归）：上帧视口矩形/RT 尺寸 + 诊断计数
    float LastVpX() const { return vpX_; }
    float LastVpY() const { return vpY_; }
    float LastVpW() const { return vpW_; }
    float LastVpH() const { return vpH_; }
    uint32_t LastRtW() const { return rtW_; }
    uint32_t LastRtH() const { return rtH_; }
    // 冒烟/诊断口（v2 chase）：mid-chase 读 cam.zoom/屏锚会随帧节奏漂移
    // （smoke-drag f68 三跑 1.30/1.32/selΔ4~14px 误红实证）——断言与直写相机前
    // 先一步收敛到靶，断言终态而非中间态
    float ZoomTargetForTest(EditorApp& app) const;
    void FinishZoomChaseForTest(EditorApp& app);
    // 拖拽链路诊断（失效时打印分段定位：按下→arm→阈值→Update→位移）
    int dbgPress_ = 0;        // IsMouseClicked 且 drag_==None 到达次数
    bool dbgHover_ = false;   // 最近一次按下时 hovered
    bool dbgCanInteract_ = false;
    int dbgPickedNull_ = -1;  // 最近一次按下 Pick 结果（0=命中 1=空）
    int dbgArmed_ = 0;        // BeginGizmoDrag 次数
    bool dbgActiveEver_ = false; // 4px 阈值达成过
    int dbgUpdates_ = 0;      // UpdateGizmoDrag 次数
    bool dbgTrace_ = false;   // 按住期间逐帧打印（smoke-drag 诊断开关）

private:
    enum class DragMode { None, Move, Rotate, Scale, Resize };
    enum class AxisHint : uint8_t { None = 0, X = 1, Y = 2, Free = 3 };
    void BeginGizmoDrag(EditorApp& app, ecs::Entity primary, Vec2 world, AxisHint axis,
                        DragMode forced = DragMode::None);
    void UpdateGizmoDrag(EditorApp& app, Vec2 world);
    void EndGizmoDrag(EditorApp& app, bool dragged);
    void CancelGizmoDrag(EditorApp& app);
    void FocusSelection(EditorApp& app, uint32_t rtW, uint32_t rtH);
    /// Move 手柄命中（屏幕常量尺寸）：X/Y 轴段或中心块；None = 未命中
    AxisHint HitTestMoveHandles(Vec2 c, Vec2 world, const Camera2D& cam) const;
    /// Select 模式 8 向手柄命中：4 角 + 4 边中点（屏幕 8px 半径）；命中写入符号
    /// （角 = 双非零 / 边 = 单非零），返回 false = 未命中
    bool HitTestSelectHandles(Vec2 c, Vec2 size, float rot, Vec2 world, const Camera2D& cam,
                              int8_t& kx, int8_t& ky) const;
    void DrawGrid(ViewportRenderer& vr, const Camera2D& cam, uint32_t rtW, uint32_t rtH);
    void DrawGizmoHandles(EditorApp& app, ViewportRenderer& vr, ecs::Entity e,
                          const Camera2D& cam, Vec2 c, Vec2 s, float rot);
    /// M8 批②（ADR-019 M2）：选中实体的灯范围圈/Spot 楔形/Blob 椭圆虚框
    void DrawLightGizmos(EditorApp& app, ViewportRenderer& vr, const Camera2D& cam);
    /// 悬浮工具胶囊（2026-11-25：选择/移动/旋转/四角缩放 ‖ 网格显示/吸附，自全局
    /// 工具栏左段迁入画布右上角）。canvasW = 画布可用宽度，返回画布局部矩形（原点 =
    /// 画布左上；本头不引 imgui.h）。交互门控（悬停不穿透）与绘制共用同一算式。
    void ToolPillRect(float canvasW, float& x, float& y, float& w, float& h) const;
    void DrawToolPill(EditorApp& app, float canvasW);
    // M15 批⑥：画布叠字（drawlist 屏幕坐标，基准 = 画布左上角；不挪光标、不参与命中）
    void DrawStatusPill(EditorApp& app, const ImVec2& origin, const ImVec2& canvas);
    void DrawMiniAxis(const ImVec2& origin, const ImVec2& canvas);
    void DrawBrushHint(bool active, const ImVec2& origin, const ImVec2& canvas);

    DragMode drag_ = DragMode::None;
    bool dragActive_ = false;      // 位移超 4px 阈值后才真正改 Transform（D5 防误触）
    AxisHint dragAxis_ = AxisHint::None; // Move 轴约束（X/Y/自由）
    AxisHint hoverAxis_ = AxisHint::None; // 手柄 hover 高亮（每帧拾取）
    int8_t resizeKX_ = 0, resizeKY_ = 0;  // Resize 拖拽的手柄方向（−1/0/1）
    int8_t hoverKX_ = 0, hoverKY_ = 0;    // Select 手柄 hover（画高亮 + 光标形状）
    Vec2 selHalf0_{};              // Resize 起点：半尺寸（世界 px）
    Vec2 selWorldScale0_{};        // 起点世界缩放（= 本地缩放 ⊙ 父链缩放）
    Vec2 selD0_{};                 // arm 时鼠标相对锚点的本地投影（比例跟随基准）
    Vec2 selAnchor_{};             // 对侧手柄世界点（锚定不动）
    float selRot_ = 0.0f;          // 起点世界旋转（本地轴投影用）
    ecs::WorldTransform2D selPw_{}; // 父链世界变换（根 = 恒等；世界意图 → 本地）
    bool selHasPw_ = false;
    Vec2 dragScreenStart_{};       // 屏幕像素（阈值判据用）
    Vec2 lastMouseRel_{};          // 最近帧鼠标（视口内像素；BeginGizmoDrag 取起点）
    bool clickPending_ = false;
    bool panning_ = false; // 视口平移中（起拖后不要求悬停——拖出边缘仍平移到松键）
    // 滚轮缩放追赶靶（Defold 式连续缩放，2026-11-23 v2；四轮改真实单位）：zoom_ 有
    // 未收敛请求靶时 zoom 在 log 空间指数趋近，center 按锚定不变量 c = Wa − D/z
    // 同步——锚点屏位全程精确保持；滚轮/平移/F 均会重建或作废靶（ViewportPanels.cpp）。
    // 输入量纲与映射见 Interaction/WheelZoom.h 头注。
    WheelZoom zoom_{};
    Vec2 zoomAnchorWorld_{};  // 锚点世界点 Wa（最近一次输入时刻）
    Vec2 zoomAnchorD_{};      // 不变量 D = (Wa − c)·z（建靶时刻定值）
    Vec2 dragStart_{}, dragLast_{}, pivot_{};
    float startAngle_ = 0.0f, startDist_ = 0.0f;
    std::vector<std::pair<ecs::Entity, ecs::Transform2D>> dragTfs_; // 拖拽起点快照
    // ---- M9 批④：瓦片笔刷落笔态（SceneView 内单笔画；Undo 起笔快照）----
    bool tileStroke_ = false;      // 笔刷/擦除拖拽中
    bool tileRect_ = false;        // 矩形拖框中（松开才落笔）
    int32_t tileLastX_ = 0, tileLastY_ = 0; // 上一落笔格（直线插值起点）
    int32_t tileRectX0_ = 0, tileRectY0_ = 0, tileRectX1_ = 0, tileRectY1_ = 0;
    bool tileHoverValid_ = false;  // 本帧鼠标在瓦片图内（hover 格高亮）
    int32_t tileHoverX_ = 0, tileHoverY_ = 0;
    std::vector<uint32_t> tileBefore_; // 起笔全网格快照（收笔 DiffTiles）
    uint32_t tileLayerId_ = 0;         // 起笔图层（M12 批⑤a：Undo 按层回写）
    float vpX_ = 0, vpY_ = 0, vpW_ = 0, vpH_ = 0; // 视口矩形（smoke-drag 注入）
    uint32_t rtW_ = 0, rtH_ = 0;
};

/// GameView（M4.2）：编辑相机离屏；聚焦输入门控 M4.3（§3.6）
/// M4.7c：Aspect 下拉（Free/16:9/4:3/1:1 letterbox）
/// M13 批②：有项目 viewport 配置时增「Project (W×H)」项并默认选中（ADR-028 D7）；
/// 无配置维持 16:9 旧默认（2026-12-01 check-in——「老项目零变化」优先）
class GameViewPanel final : public IEditorPanel {
public:
    const char* Name() const override { return "Game"; }
    void OnGui(EditorApp& app) override;
    // M13 批②：--smoke-viewport 探针读口
    bool ProjectAspectSelectedForTest() const { return aspectProject_; }
    uint32_t CanvasWForTest() const { return gvW_; }
    uint32_t CanvasHForTest() const { return gvH_; }

private:
    int aspectIdx_ = 1; // 0=Free 1=16:9 2=4:3 3=1:1（无配置旧默认 16:9）
    bool aspectProject_ = false;        // M13 批②：Aspect = Project (W×H)
    uint32_t vpSeenW_ = 0, vpSeenH_ = 0; // 配置变化检测（换项目 → 回 Project 默认）
    uint32_t gvW_ = 0, gvH_ = 0; // M15 批⑥：上一帧画布点尺寸（工具条分辨率 / 画布角标读数）
};

/// AssetBrowser（M4.4 → M11 重设计，ADR-024；规格 = docs/Plans/M11 批⓪ §4）
/// 五区：① 导航条（树开关 · 后退 · 前进 · 上级 · 面包屑 · 搜索 · 类型▾ · 网格|列表）
///      ② 目录树（实盘目录，空文件夹可见）③ 内容区（共用内容视图 Tooling/AssetView.h）
///      表格预览区（选中 .tab）④ 操作栏（状态 · 新建▾ · 导入… · 重命名 · 删除）。
/// 数据源：AssetDatabase（GUID/.meta/manifest）+ AssetGpuCache 缩略图。
/// 交互：多选（Ctrl/Cmd 切换、Shift 范围）+ 键盘（方向键 / Enter / Backspace / F2 /
/// Delete / Ctrl+A·F·I·[·]）；双击 = 资产主操作（建实体 / 开专用编辑器）；拖出
/// "LemonAsset" 载荷，拖到文件夹 = 移动（.meta 随行 → 引用不断；按路径引用的类型禁移）；
/// 右键 = 主操作 / 重命名（就地，只改文件名）/ 复制 GUID / 删除（文件夹或多选弹确认）。
/// 目录树一行（AssetBrowserPanel 每帧重建；dir = nullptr 表示根 = 面包屑根「资源」）
struct AssetTreeRow {
    const std::string* dir = nullptr;
    std::string_view name;
    int depth = 0;               // 缩进级（根 = 0）
    bool hasKids = false, open = false, current = false;
};

struct AssetDragPayload {         // "LemonAsset" 拖拽载荷（面板间约定）
    uint64_t guid;
    uint32_t spriteId;
    uint8_t kind;                 // 与 AssetBrowserPanel::KindOf 单一出处对齐（批⑫ #66
                                  // 补全 6–10——此前注释停在 M6a 批②，按旧表接线会接错）：
                                  // 0=sprite 1=prefab 2=script 3=generic(兜底) 4=clip
                                  // 5=table 6=animset 7=controller 8=rml 9=rcss 10=audio
                                  // 255=文件夹（M11：仅资源面板内部「拖到文件夹 = 移动」
                                  // 消费；此时 guid 字段 = 目录键 ItemModel::PathKey，
                                  // 其余消费方按 kind 分派、天然忽略）
};

class AssetBrowserPanel final : public IEditorPanel {
public:
    const char* Name() const override { return "Assets"; }
    void OnGui(EditorApp& app) override;

    /// 窗口（含子窗）持焦点且有选中项时捕获 Delete / Ctrl+D（ADR-024 D7）——EditorApp
    /// 据此跳过实体级同名键：焦点在资源面板时按 Delete 不再误删场景实体
    bool CapturesGlobalKeys() const override { return keysFocused_ && !sel_.Empty(); }

    /// 当前浏览目录（"" = 根视图：Assets/ 直下 + 顶层同级目录；M4.6 §5-3 拖拽导入落点）
    const std::string& CurrentDir() const { return currentDir_; }

    // ---- 冒烟探针（--smoke-assets / --smoke-ui；只读）----
    size_t SelCountForTest() const { return sel_.Count(); }
    bool RenameActiveForTest() const { return renamingKey_ != 0; }
    bool DeleteConfirmForTest() const { return deleteOpen_; }
    int TypeFilterForTest() const { return typeFilter_; }
    bool ListViewForTest() const { return view_ == View::List; }
    bool TreeShownForTest() const { return treeShown_; }
    bool CanGoBackForTest() const { return !back_.empty(); }
    bool CanGoForwardForTest() const { return !fwd_.empty(); }
    const std::vector<av::ViewItem>& ItemsForTest() const { return items_; }
    /// 焦点项在显示序里的下标（无焦点项 = -1）
    int FocusIndexForTest() const;
    /// ImGui 自带导航是否仍挂在资源窗口的条目上（应为 0：本面板自带键位，不走 ImGui 导航）
    ImGuiID NavIdForTest() const;

private:
    enum class View : uint8_t { Grid, List };
    struct Metrics;   // 密度三档（按面板体高度选；数值见 .cpp MetricsFor）
    struct Layout;    // 本帧的面板体切分

    static Metrics MetricsFor(float bodyH);

    void DrawTableArea(EditorApp& app, const AssetEntry& e); // .tab 内嵌表格区（M6a 批② T1）
    void RenderTableGrid(EditorApp& app, const AssetEntry& e); // 内嵌区/浮动窗共用的表格渲染
    void DrawTableEditorWindow(EditorApp& app); // .tab 浮动放大编辑器（按需工具窗）

    // ---- 五区 ----
    void DrawNavBar(EditorApp& app, const Layout& L);
    void DrawTree(EditorApp& app, const Layout& L, float x, float w);
    void DrawContent(EditorApp& app, const Layout& L, float x, float w);
    void DrawActionBar(EditorApp& app, const Layout& L);
    // ---- 条目交互 ----
    bool OnCell(EditorApp& app, const av::CellState& st, const Metrics& m);
    void DrawRenameInput(EditorApp& app, const av::CellState& st, const Metrics& m);
    std::string AudioTip(EditorApp& app, uint64_t guid);
    void OpenItem(EditorApp& app, const av::ViewItem& it);
    void AssetMenu(EditorApp& app, const av::ViewItem& it);
    void FolderMenu(EditorApp& app, const std::string& dir);
    void NewMenu(EditorApp& app, const std::string& destDir);
    void BlankMenu(EditorApp& app);
    void NewFolder(EditorApp& app, const std::string& parentDir);
    // ---- 就地重命名 ----
    void StartRename(EditorApp& app, uint64_t key, const char* dirHint = nullptr);
    void CommitRename(EditorApp& app);
    void CloseRename();
    // ---- 删除 ----
    void RequestDelete(EditorApp& app);
    void DoDelete(EditorApp& app);
    // ---- 导航 ----
    void NavigateTo(const std::string& dir); // 入历史
    void SetDir(const std::string& dir);     // 不动历史（后退 / 前进用）
    void GoBack();
    void GoForward();
    void GoUp();
    void RemapDir(const std::string& from, const std::string& to); // 目录改名后状态随行
    // ---- 拖放移动 ----
    std::vector<uint64_t> DraggedKeys(const ImGuiPayload& pay) const; // 载荷项 ∪ 选区
    int DropStateFor(EditorApp& app, const ImGuiPayload& pay, const std::string& target);
    bool FolderHasPathAddressed(const AssetDatabase& db, const std::string& dir) const;
    void DrawDropHighlight();
    bool MoveKeysInto(EditorApp& app, const std::string& targetDir,
                      const std::vector<uint64_t>& keys);
    // ---- 杂项 ----
    void HandleKeys(EditorApp& app);
    void RebuildItems(const AssetDatabase& db);
    const av::ViewItem* FindItem(uint64_t key) const;
    std::string DestDir() const;                              // 新建 / 导入的落点目录
    std::string DirName(const std::string& dir) const;        // 目录显示名（"" = 面包屑根）
    const AssetEntry* SoleTable(const AssetDatabase& db) const; // 选中单个 .tab = 预览区目标
    void SetNotice(std::string text, bool error);

    std::string currentDir_ = ""; // "" = 根视图
    std::vector<std::string> back_, fwd_; // 目录历史（上限 64）
    std::string filter_;         // 搜索（递归当前目录及子目录）
    int typeFilter_ = 0;         // 类型过滤：0 全部 / n+1 = 类型表下标（见 .cpp kFilterTypes）
    View view_ = View::Grid;
    av::SortState sort_;         // 网格与列表共用的排序状态
    av::SelectionModel sel_;
    std::vector<av::ViewItem> items_; // 当前视图条目（文件夹在前）
    std::vector<uint64_t> order_;     // items_ 的键序（选择模型实参）
    uint64_t cacheEpoch_ = 0;   // 条目缓存键：世代 + 目录 + 搜索 + 类型 + 排序 + 视图
    std::string cacheDir_, cacheFilter_;
    int cacheType_ = -1;
    av::SortKey cacheSortKey_ = av::SortKey::Name;
    bool cacheSortAsc_ = true;
    View cacheView_ = View::Grid;
    int gridCols_ = 0;
    av::ListParams listP_;      // 列表视图参数（List() 回填列位置，就地重命名取用）
    std::vector<AssetTreeRow> treeRows_; // 目录树行表（每帧重建，复用容量）
    std::vector<uint64_t> dropKeys_;     // 送达帧先取出的拖放键（EndDragDropTarget 即清载荷）
    bool treeShown_ = true;     // 树开关（会话内保持）
    float treeW_ = 220.0f;      // 树宽（分隔条可拖，120–320）
    std::unordered_set<std::string> expanded_; // 展开的树节点（根恒展开）
    bool treeScrollToCurrent_ = false;
    bool scrollToTop_ = false;  // 换目录 / 改搜索后内容区回顶
    bool scrollToFocus_ = false; // 键盘移动后把焦点项滚进视野（一帧）
    bool keysFocused_ = false;  // 键仲裁（上一帧值；EditorApp 快捷键先行一帧）
    // 就地重命名（ADR-024 D8）：只改文件名；失败不关框、就地红字
    uint64_t renamingKey_ = 0; // 0 = 无重命名进行中
    std::string renameBuf_, renameErr_;
    bool renameJustStarted_ = false; // 首帧预选主名
    bool renameRefocus_ = false;     // 校验失败后把键盘焦点收回输入框
    // 删除确认（ADR-024 D10）：待删清单自带条目副本（树节点可不在当前视图里）
    bool deleteOpen_ = false;
    std::vector<av::ViewItem> pendingDelete_;
    // 操作栏状态行提示（成功 4 秒 / 失败 8 秒后淡出）
    std::string notice_;
    bool noticeErr_ = false;
    float noticeUntil_ = 0.0f;
    // 拖放（本帧量）：悬停的落点文件夹 + 提示
    std::string dropHoverDir_, dropMsg_;
    ImRect dropHoverRect_;
    int dropState_ = 0;         // 0 无 1 可放 2 同目录 3 禁移
    bool cellClicked_ = false;  // 本帧有单元吃到一次左键点击（空白清选让位）
    bool mutated_ = false;      // 本帧已改库（其后的单元交互整段跳过）
    bool focusSearchNext_ = false;
    bool searchWasActive_ = false; // 上一帧搜索框是否持焦点（Esc 退出的清空判据）

    // ---- 音频参数模态（M7c 批②：loop/preload + 听感覆写三件 → SetAudioImporter）----
    uint64_t audioFxGuid_ = 0;   // 0 = 无编辑进行中
    float afxLoopStart_ = 0.0f, afxLoopEnd_ = 0.0f;
    bool afxPreload_ = false;
    bool afxCdOn_ = false, afxCapOn_ = false, afxJitOn_ = false; // 覆写启用位（关 = 继承全局）
    float afxCd_ = 0.045f, afxJit_ = 0.02f;
    int afxCap_ = 4;

    // ---- .tab 表格区（M6a 批② T1 / ADR-012 D1）----
    bool tableOpen_ = true;      // CollapsingHeader 开合（空间预留用上一帧值）
    assets::TableData table_;            // 缓存网格（键 = guid + 内容 hash，写回后失效重读）
    uint64_t tableGuid_ = 0, tableHash_ = 0;
    int editRow_ = -1, editCol_ = -1; // 双击进入编辑的格（-1 = 无）
    bool editJustStarted_ = false;    // 编辑首帧抢键盘焦点（IME 输入前提）
    std::string editBuf_;
    std::string tableError_;     // 上次提交/解析的红字提示（成功即清）
    // 浮动放大编辑器（T1 反馈批：内嵌区可操作面不足——横向滚动 + 大编辑面）。
    // 按需工具窗，不进 CreateAllPanels/DockBuilder = 不破 05 §3 面板集冻结。
    bool tableWinOpen_ = false;
    uint64_t tableWinGuid_ = 0;  // 编辑目标（guid 稳定；条目被删自动关窗）

    // ---- 音频 tooltip 烤制状态缓存（review 2026-10-02 #25）----
    // 悬停期每帧 PeekBakedClip（fopen/fread）→ 大项目卡顿 + 头坏时每帧重复红字；
    // 三键 guid+源hash+.baked mtime 失效，仅变更时重读一次
    uint64_t audioTipGuid_ = 0, audioTipHash_ = 0;
    int64_t audioTipBakedWrite_ = -2; // .baked mtime 计数（-2 = 初值必失效）
    std::string audioTipText_;
};

class ProfilerPanel final : public IEditorPanel {
public:
    const char* Name() const override { return "Profiler"; }
    void OnGui(EditorApp& app) override;
    PanelGroup Group() const override { return PanelGroup::Tool; } // 窗口菜单工具组（M15 批⑮ ADR-031 D-E）


private:
    std::vector<float> frameMs_;
    bool showGpu_ = true;
    uint64_t gcPrev_ = 0; // GcAllocated 差分基线（M4.5 GC 红字口径）
};

/// Animation（M6a 批② T3/T3b/T3c + 工作台 v3 交互重设计）：.clip 帧动画编辑
/// ——05 §7 内容编辑器三件套之一。Godot SpriteFrames 式主从工作台（用户实测
/// 三轮反馈收敛）：左列段清单（inline 新建/改名、搜索、复制段——建段只输入
/// 名字，选帧回到右区做）+ 右区（帧操作/播放工具条 · 大预览自适应 ·
/// 胶片带——底部属性行 T3-UX8 退役）。帧操作键盘化（←/→ 移选 · Ctrl+←/→ 换序 · Del 删 ·
/// Ctrl+D 复制 · Space 播放，面板持焦点时经 CapturesGlobalKeys 仲裁吃键）；
/// 拖 Assets 精灵入胶片带格=换图、入带尾/预览=加帧；从精灵表对话框 =
/// 全选/点选序/缩放（Godot Select Frames 式）。数据模型（.clip/.ani schema）
/// 与三通道向导/集弹窗边沿触发机制不变；EnterPlay 快照语义 = 保存后下次
/// Enter Play 生效；Play 中只读。双击 AssetBrowser 的 .clip/.ani 进入。
class AnimationPanel final : public IEditorPanel {
public:
    const char* Name() const override { return "Animation"; }
    /// 按需窗口（Unity 同款：双击资产/Window 菜单打开，不占默认布局位）
    bool OpenByDefault() const override { return false; }
    PanelGroup Group() const override { return PanelGroup::Tool; } // 窗口菜单工具组（M15 批⑮ ADR-031 D-E）
    void OnGui(EditorApp& app) override;
    /// 窗口（含子窗）持焦点时捕获 Delete/Ctrl+D（帧操作）——EditorApp 据此
    /// 跳过实体级同名键，防双触发（见 Panel.h / BuildShortcuts）
    bool CapturesGlobalKeys() const override { return keysFocused_; }
    /// AssetBrowser 双击 clip → EditorApp::OpenAnimationEditor 的落点
    void SetTarget(uint64_t guid) { targetGuid_ = guid; }
    /// 文件夹右键「从此文件夹创建动画…」唯一创建入口（T3-UX7 向导退役）：
    /// destDir = 保存位置（AssetBrowser 当前浏览目录——Unity 同款隐式，只读展示）
    void StartCreateFromFolder(const std::string& relDir, const std::string& destDir);
    // ---- T3c 动画集工作台 ----
    /// 打开 .ani 集（浏览器双击 .ani / OpenAnimationEditor 集归并解析落点）
    void OpenSet(uint64_t setGuid) { setGuid_ = setGuid; }
    /// 集模式下选中段（双击 .clip → 归属集解析后调；clipGuid 0 = 清选）
    void SelectSegment(uint64_t clipGuid) { segGuid_ = clipGuid; targetGuid_ = clipGuid; }
    /// 空白区右键"新建动画集…"入口：开新建集弹窗（srcDir 非空 = 并建首段勾选）
    void StartCreateSet(const std::string& relDir, const std::string& destDir);
    /// 冒烟回归钩子：当前集模式目标（0 = 传统 clip 模式）——2026-09-27 修复
    /// "双击 .ani 不开集"后补的程序化断言面（OpenAnimationEditor 直接分支）
    uint64_t SetGuidForTest() const { return setGuid_; }
    /// 冒烟（T3-UX7 断路回归）：当前编辑目标（裸 clip 双击后应切到此、集态归零）
    uint64_t TargetGuidForTest() const { return targetGuid_; }
    /// 工具条「从图片文件…」同款入口（T3-UX4 抽取：菜单与冒烟注入共用）
    void StartImageFilePick(EditorApp& app);
    /// 冒烟：多选计数（FilePicker.multiSel_ 大小）
    size_t PickerSelCountForTest() const { return picker_.MultiSelCountForTest(); }
    /// 冒烟：直走真实选择语义（Shift 范围/Ctrl 加选——修饰键不便注入）
    void PickerClickForTest(size_t idx, bool ctrl, bool shift) {
        picker_.ApplyMultiClickForTest(idx, ctrl, shift);
    }
    /// 冒烟（三图优化点③）：语义直开选帧对话框第二段（跳过文件选择器——第一段
    /// 已有 pick(click/shift/all) 独立回归位）；网格参数取该图 .meta 现值
    void OpenSheetPickForTest(EditorApp& app, uint64_t guid);
    /// 冒烟：对话框本帧渲染的已选帧数（右栏计数同源；-1 = 对话框未画过）
    int SheetPickCountForTest() const { return pickCountLast_; }
    /// 冒烟：选帧对话框开态（取消真实点击后的回落断言）
    bool SheetPickOpenForTest() const { return pickOpen_; }
    /// 冒烟（帧序事故回归）：当前编辑态帧数 / 第 idx 帧 sheet guid（越界 = 0）
    size_t EditFrameCountForTest() const { return edit_.frames.size(); }
    uint64_t EditFrameSheetForTest(size_t idx) const {
        return idx < edit_.frames.size() ? edit_.frames[idx].sheetGuid : 0;
    }
    /// 冒烟（T3-UX9 拖拽通道回归锁）：本帧渲染的帧格 ImGui 项 ID——非零 = 帧格
    /// 是真交互件（InvisibleButton），拖源/拖靶挂得上；0 = 退化成裸 Image =
    /// 拖拽重排/入格换图整链死（出生即死事故的回归位）
    unsigned StripCellItemForTest() const { return stripCellItem_; }
    /// 冒烟：左列段行元信息缓存（三图优化点①回归位）——返回该段 .clip 帧数；
    /// -1 = 面板尚未画过该行 / 越界 / 集未开（缓存由左列绘制侧填充）
    int SegRowFramesForTest(size_t idx) const;
    /// 冒烟（2026-10-12 修复回归位）：以指定名走左列 inline 新建输入的 Enter
    /// 语义（QuickCreateSegment 直调——"移除出集后同名重建 = 接回既有文件"）
    void QuickCreateSegmentForTest(EditorApp& app, const std::string& name) {
        segNewName_ = name;
        QuickCreateSegment(app);
    }
    // ---- 帧事件（M8 批⑫）冒烟钩子：全部走 UI 同款提交路径（f39 链）----
    size_t EventCountForTest() const { return edit_.events.size(); }
    /// 越界哨兵 = 0xFFFFFFFF（事件帧号/id 均不可能取到）
    uint32_t EventFrameAtForTest(size_t i) const {
        return i < edit_.events.size() ? edit_.events[i].frame : 0xFFFFFFFFu;
    }
    uint32_t EventIdAtForTest(size_t i) const {
        return i < edit_.events.size() ? edit_.events[i].id : 0xFFFFFFFFu;
    }
    /// ⑬c：打点数值载荷读取（无 val = hasVal false / val 0）
    bool EventHasValAtForTest(size_t i) const {
        return i < edit_.events.size() && edit_.events[i].hasVal;
    }
    float EventValAtForTest(size_t i) const {
        return i < edit_.events.size() ? edit_.events[i].val : 0.0f;
    }
    /// 添加打点（模态「确定」同一条 CommitEvent 路径；完全重复 (frame,id) 拒）
    bool AddEventForTest(uint32_t frame, uint32_t id, float val = 0.0f,
                         bool hasVal = false) {
        return CommitEvent(frame, id, kEventNew, val, hasVal);
    }
    /// 删指定 (frame,id)（命中删 = true）
    bool DeleteEventForTest(uint32_t frame, uint32_t id) {
        for (size_t k = 0; k < edit_.events.size(); ++k)
            if (edit_.events[k].frame == frame && edit_.events[k].id == id) {
                DeleteEventAt(k);
                return true;
            }
        return false;
    }
    /// 以真实 UI 路径头插一帧（右键「在之前插入」同款——重映射回归位）
    void InsertFrameHeadForTest() {
        if (!edit_.frames.empty()) InsertFrameAfter(-1, edit_.frames.front());
    }
    /// 以真实 UI 路径删帧（选中 → DeleteSelectedFrames——重映射回归位）
    void DeleteFrameAtForTest(int idx) {
        if (idx < 0 || idx >= (int)edit_.frames.size()) return;
        selFrame_ = idx;
        selSet_.assign(1, idx);
        DeleteSelectedFrames();
    }
    // ---- 帧事件注册表（M8 批⑬）冒烟钩子：UI 同款路径（f134 链）----
    /// 模态「新建事件…」同一条 CreateAnimEvent 路径（建行即写表 + Rescan + 注入）
    bool CreateAnimEventForTest(EditorApp& app, const std::string& name) {
        std::string err;
        return CreateAnimEvent(app, name, err);
    }
    /// 按名打点（模态下拉选中 → 确定同径：下拉数据面 = 注册表条目，取条目 id
    /// 走 CommitEvent——**不经 IdByName 桥**：桥查询 = C# 订阅者声明面（批⑬b
    /// lint ② 数据源），编辑器侧调用会污染订阅者面）
    bool AddNamedEventForTest(uint32_t frame, const std::string& name) {
        for (size_t i = 0; i < lemon::assets::AnimEventCount(); ++i) {
            lemon::assets::AnimEventDef d;
            if (lemon::assets::AnimEventAt(i, d) && d.name == name)
                return CommitEvent(frame, d.id, kEventNew);
        }
        return false;
    }
    // ---- 反向 lint（M8 批⑬b）冒烟钩子：强制重算（绕缓存）返回 lint 三件结果
    const std::vector<lemon::assets::AnimEventLintItem>& RefreshEventLintForTest(
        EditorApp& app);

private:
    void LoadFrom(const AssetDatabase& db, const AssetEntry& e); // 缓存键失效 → 重读
    void DrawCellImage(EditorApp& app, const AssetEntry* sheet, uint32_t cell,
                       float edge, const char* idStr = nullptr); // idStr 非空 = 交互帧格
    //（InvisibleButton + drawlist 直贴——拖源/拖靶挂得上；裸 Image 无 ID 拖不动）
    bool TrySave(EditorApp& app, const AssetEntry& e); // 校验 + 原子写 + 主动 Rescan
    /// 统一保存（v3）：段 TrySave 成功 → 集模式连存集（一个按钮，替代双保存位）
    bool SaveAll(EditorApp& app);
    /// 新建落盘共用：Assets 下 dir/<name>.clip 写盘 + Rescan + SetTarget（T3b-5/6）
    bool TryCreateClip(EditorApp& app, const assets::ClipData& c, const std::string& dir,
                       std::string& err);
    // ---- 帧操作原语（工具条/键盘/右键菜单三入口共用）----
    /// idx 后插入帧（idx=-1 = 末尾追加）并选中新帧
    void InsertFrameAfter(int idx, const assets::ClipFrame& f);
    void DuplicateSelectedFrames(); // 复制选中帧插其后（多选 = 各自插后）
    void DeleteSelectedFrames();    // 删 selSet_（无多选 = selFrame_ 单帧）
    // ---- 右区三层 ----
    void DrawFrameToolbar(EditorApp& app, bool ro); // 帧操作+播放传输+fps/循环+保存
    void DrawPreview(EditorApp& app, bool ro, int shown); // 大预览（fit ≤512）+拖入加帧+信息角标
    void DrawFilmstrip(EditorApp& app, bool ro, int playFrame); // 胶片带（v3）
    void HandleKeys(bool ro); // 键盘帧操作（焦点/WantTextInput/弹窗守卫）
    // ---- 帧事件（M8 批⑫）：角标在 DrawFilmstrip、chips 行在 DrawPreview ----
    /// 事件 chips 行（预览条下方）：全部打点一览（点击跳帧选中 / × 删除 /
    /// 右键编辑）+ ＋ 在选中帧打点；流式折行（M7c 批⑫ 越窗教训）
    void DrawEventRow(EditorApp& app, bool ro);
    /// 编辑模态（边沿触发同 wiz/pick 族）：帧号（0 起，与 events[].frame 同基）
    /// + 事件 = 注册表下拉（M8 批⑬：名字选择，id 隐含；无表降级 DragInt
    /// 0..65535 裸 id 模式）+ 内联「新建事件…」（建行即写表）
    void DrawEventModal(EditorApp& app);
    /// 入口统一（右键帧格/chips 右键/＋）：editIdx = kEventNew 新建（frame =
    /// 预填帧号）；否则编辑该下标（frame 被事件自身帧号覆盖）
    void OpenEventModal(int frame, size_t editIdx);
    /// 提交一条打点：帧界内 / id ≤ 65535 / (frame,id) 无完全重复，三关过则按
    /// (frame,id) 升序落位 + dirty；失败写 evErr_ 返 false（模态保持开）。
    /// ⑬c val/hasVal = 可选数值载荷（.clip "val"；缺省参数 = 既有调用面不变）
    bool CommitEvent(uint32_t frame, uint32_t id, size_t idx,
                     float val = 0.0f, bool hasVal = false);
    /// 注册表建行（M8 批⑬「新建事件」唯一写路径）：名检/重名拒 → 追加行
    /// （id = AnimEventNextId，永不复用）→ TableToJson 原子写 → Rescan（尾部
    /// RefreshAnimEventRegistry 注入进程级注册表）。缺表 = 建表（目录跟随项目
    /// 既有 tables/ 拼写）。成功后自证注册表解析吃到新行。
    bool CreateAnimEvent(EditorApp& app, const std::string& name, std::string& err);
    void DeleteEventAt(size_t idx); // 下标删（chips × / 模态删除共用）
    // ---- 反向 lint 三件（M8 批⑬b）：项目级聚合黄字条（打点未注册 / 注册名无
    // 订阅者 / 订阅名无打点）——聚合含当前编辑未保存态；订阅者面 = 引擎桥查询
    /// 记录（AnimEventRegistry，Play 装载后有效；Edit 态显示"上次 Play"面）
    void DrawEventLint(EditorApp& app);
    /// 重算（缓存戳 = 注册表变更门 ^ DB 条目签名；force = 绕缓存——ForTest/编辑
    /// 脏标置位后同帧取数）
    void RecomputeEventLint(EditorApp& app, bool force);
    /// 极简文件夹创建框（T3-UX7：三 tab 向导退役——单页无 tab，保存位置只读）
    void DrawFolderCreate(EditorApp& app);
    // ---- 从精灵表添加帧 v3.1（用户实测反馈重做）：文件选择 → 选帧对话框 ----
    /// 开文件选择器选精灵图（T3-UX7：createMode 流随创建向导退役，仅剩加帧）
    void StartSheetPick(EditorApp& app);
    /// 文件选择器结果路由（两流：精灵表单图 / 多图整图入帧）。
    /// 项目内文件 → FindByPath（未登记则 Rescan 收编）；项目外 → ImportFile 落
    /// 到集目录/浏览器目录。内含 Rescan——调用后 OnGui 只用 guid 重查。
    void HandlePickerResult(EditorApp& app);
    /// 选帧对话框 v3.1（Godot Select Frames 式）：左图区（网格实时重绘 +
    /// InvisibleButton 覆盖捕获拖动——修复"拖框选变成拖窗口"）+ 右参数栏（按
    /// 块数/按像素，改动即清选区）+ 底行动态按钮。**添加时**才把网格写 .meta
    /// （SetGridSlice + Rescan + guid 重查）——分割全程所见即所得。
    void DrawSheetPicker(EditorApp& app);
    /// 从 .anim 复制帧：列表弹窗（v3.1 加帧通道之一）
    void DrawClipPickModal(EditorApp& app);
    /// 读 clip 资产帧表追加到当前编辑态（弹窗与拖 .clip 资产两入口共用）
    void AppendClipFrames(EditorApp& app, uint64_t clipGuid);
    // ---- T3c 动画集工作台 ----
    void LoadSetFrom(const AssetDatabase& db, const AssetEntry& e); // 集档缓存键失效 → 重读
    /// 集校验（段名非空唯一 / 段引用可解析）+ 原子写 + Rescan（调用后段/集指针失效）
    bool TrySaveSet(EditorApp& app, const AssetEntry& setEntry);
    /// .ani 新建落盘（TryCreateClip 同款：撞路拒 + 已删放行 + Rescan + OpenSet）
    bool TryCreateSet(EditorApp& app, const std::string& dir, const std::string& name,
                      std::vector<assets::AnimSetSeg> segs, std::string& err);
    /// 创建流程入口统一清编辑态（2026-09-27 热修②：面板常驻 PanelRegistry，
    /// 右键"新建…"弹窗背后不得照渲染上次打开的集/剪辑——历史数据误读源）
    void ResetEditingState();
    /// 左列 v3.2（Godot Animations 列）：集名行 + 图标工具条（新动画/改名/复制/
    /// 移除）+ 搜索 + 动画清单（inline 改名 + 右键菜单）+ 底部 inline 新建输入。
    /// width/height <0 = 该向填满（宽窗 = 竖列全高 230px；窄窗 = 顶部横条 38% 高）；
    /// sameLineAfter = 画完回右侧同行（宽窗并排；窄窗堆叠传 false）
    void DrawLeftColumn(EditorApp& app, float width, float height, bool sameLineAfter);
    /// 右区 v3.2：ro 横幅 → 工具条 → 预览条 → 帧网格（时钟推进在内；底部属性行
    /// T3-UX8 退役）。
    /// 宿主为 ##right child——窄窗内容超宽出滚动条（v3.1 前直接裁切 = "右侧
    /// 空白不可编辑"的窄窗根因）
    void DrawRightArea(EditorApp& app, bool ro);
    /// inline 新建落点：空 .clip 落盘 + 入集 + 选中（输入框保持开 = 连续建段）
    void QuickCreateSegment(EditorApp& app);
    /// inline 改名提交：校验 → db.Rename 段文件 → 集段名同步 → TrySaveSet
    /// （失败保持输入开，setErr_ 提示；M7a 批① M24：集保存失败连文件名一起回滚）
    void CommitSegRename(EditorApp& app, int idx);
    /// 复制段：读源 .clip → 撞名后缀 -2.. 落盘 + 入集 + 选中
    void DuplicateSegment(EditorApp& app, size_t idx);
    /// M7a 批① M24：集面结构性操作收口——内存先改 → TrySaveSet → 失败回滚 +
    /// 红字；工具条与右键菜单共用（此前六处返回值被吞 = 盘上集与编辑态分叉）
    void RemoveSegmentAt(EditorApp& app, size_t i);
    /// M24 重排：先存集（断引用面）后删文件——不可逆步仅在集保存成功后做
    void DeleteSegmentFile(EditorApp& app, size_t i);
    void DrawSetModals(EditorApp& app);      // 新建集弹窗（边沿触发）

    uint64_t targetGuid_ = 0;               // 编辑目标（0 = 未选）
    uint64_t loadedGuid_ = 0, loadedHash_ = 0; // 缓存键（外部改动/保存回读 = 重读）
    assets::ClipData edit_;                         // 编辑态副本（ok=false = 坏档红字只读态）
    int fpsI_ = 8;                          // DragInt 镜像（1..60；schema 仍存 float）
    bool dirty_ = false;                    // 有未保存改动（关面板不拦——资产在 git）
    std::string saveMsg_;                   // 上次保存/校验结果（一行红/绿）
    bool saveOk_ = false;                   // saveMsg_ 的着色位（√ 绿 / × 红）
    // 播放预览：编辑器时钟推进（非确定无妨——纯预览，不进模拟/回放）
    bool previewing_ = false;
    double previewT0_ = 0.0;
    int previewFrame_ = 0; // 暂停位/手动步进（v3：暂停态跟随选中帧）
    // 胶片带（v3）：当前选中帧 + 多选集 + Shift 范围锚 + 缩放
    int selFrame_ = -1;
    std::vector<int> selSet_;
    int selAnchor_ = -1;              // Shift 范围选锚（上次单选位）
    float stripEdge_ = 64.0f;         // 帧缩略图边长（Ctrl+滚轮 / ± 按钮，40..128）
    WheelStepFilter stripWheel_{};    // 胶片带滚轮步进节流（时间域限速封顶惯性洪峰）
    bool keysFocused_ = false;        // 本面板窗口（含子窗）持焦点（键捕获仲裁）
    // 极简文件夹创建框（T3-UX7：三 tab 向导退役，独立 clip 唯一创建入口）。
    // wizPending_ = 边沿触发（只在入口点击帧调一次 OpenPopup——每帧重调破坏
    // 弹窗栈序，T3b 修正批实测）
    bool wizOpen_ = false, wizPending_ = false;
    std::string wizDir_;          // 源文件夹（"Assets/..."）
    std::string wizSaveDir_;      // 保存位置（相对项目根；"Assets" = 根；只读展示）
    std::string wizName_ = "new-clip";
    int wizFps_ = 8, wizLoop_ = 1;
    std::string wizErr_;
    // 从精灵表加帧（T3b-4 → v3.1 两段式：文件选择器 → 选帧对话框）；边沿触发
    bool pickOpen_ = false, pickPending_ = false; // 选帧对话框（第二段模态）
    uint64_t pickGuid_ = 0;       // 目标精灵资产
    int pickCols_ = 4, pickRows_ = 4, pickCellW_ = 32, pickCellH_ = 32;
    int pickInput_ = 0;          // 分割输入法：0 = 按块数 / 1 = 按像素 cell 尺寸
    bool pickHasRect_ = false, pickDrag_ = false; // 拖框选状态
    int pickR0_ = 0, pickC0_ = 0, pickR1_ = 0, pickC1_ = 0; // 框选格区间（含端点）
    float pickZoom_ = 1.0f;      // 表预览缩放（0.25..8 × fit 宽；Ctrl+滚轮/按钮）
    WheelStepFilter pickWheel_{}; // 表预览滚轮步进节流（同 SceneView 手感）
    int pickOrderMode_ = 0;      // 0 = 拖框选（行优先）/ 1 = 点选（按点击序 = Godot As Selected）
    std::vector<uint32_t> pickSelCells_; // 点选序收集的 cell（有序去重）
    int pickCountLast_ = -1;     // 冒烟探针：本帧渲染的已选帧数（右栏计数渲染侧缓存）
    unsigned stripCellItem_ = 0; // 冒烟探针：本帧渲染的帧格 ImGui 项 ID（0 = 非交互件 =
                                 // 拖拽通道死，T3-UX9 回归锁）
    int pickFlow_ = 0;           // 0 无 / 1 精灵表单图（编辑态）/ 2 多图整图入帧
    FilePicker picker_;          // 面板私有文件选择器（v3.1：选图入口）
    bool clipPickOpen_ = false, clipPickPending_ = false; // 从 .anim 复制列表弹窗
    // ---- 帧事件（M8 批⑫）：编辑模态（边沿触发同 wiz/pick 族）----
    static constexpr size_t kEventNew = static_cast<size_t>(-1); // 新建哨兵
    bool evModalOpen_ = false, evModalPending_ = false;
    size_t evEditIdx_ = kEventNew; // 编辑目标下标（kEventNew = 新建）
    int evFrame_ = 0;              // 模态字段：帧号（0 起；DragInt 钳 0..n-1）
    int evId_ = 1;                 // 模态字段：事件 id（下拉选中项的 id；裸 id 模态 = DragInt 钳 0..65535）
    float evVal_ = 0.0f;           // ⑬c 模态字段：数值载荷（evHasVal_ 开才生效/落盘）
    bool evHasVal_ = false;
    std::string evErr_;            // 模态内校验消息（越界/超上限/完全重复）
    // M8 批⑬：内联「新建事件…」（注册表下拉旁；建行即写表）
    bool evNewOpen_ = false;
    bool evNewFocus_ = false;      // 打开拍聚焦输入框（SetKeyboardFocusHere 时序）
    char evNameNew_[80] = {};      // 新事件名输入（80 字节缓冲，校验 ≤64）
    std::string evNewErr_;         // 新建校验消息（非法名/重名/写盘失败）
    // ---- 反向 lint（M8 批⑬b）：项目级聚合缓存—— stamps 变（注册表/DB）或
    // 编辑脏标（CommitEvent/DeleteEventAt 置位）触发重算；面板常驻不失效
    std::vector<lemon::assets::AnimEventLintItem> lintItems_;
    uint64_t lintStamp_ = 0;
    bool lintDirty_ = true;
    // ---- T3c 动画集工作台（目标 = .ani；段编辑复用上方 clip 机制——集模式下
    // targetGuid_ 指向当前段，setGuid_ 指向集容器）----
    uint64_t setGuid_ = 0;                    // 当前集（0 = 裸 clip 传统模式）
    uint64_t setLoadedGuid_ = 0, setLoadedHash_ = 0; // 集档缓存键
    assets::AnimSetData setEdit_;                     // 集编辑态副本（ok=false = 坏档红字）
    // M7a 批① M25：集面独立脏标（dirty_ 只由 clip 帧编辑置位，集名/加段/删段
    // 此前不置 = 无提示丢失）；setLoadedName_ = 集名改动判基准（Enter/失焦即存）
    bool setDirty_ = false;
    std::string setLoadedName_;
    uint64_t segGuid_ = 0;                    // 集模式当前选中段（0 = 未选）
    // 左列 v3：inline 新建（Enter 建段后输入保持开 = 连续建段）/ inline 改名 / 搜索
    bool segNewActive_ = false;
    std::string segNewName_;
    bool segNewFocus_ = false;      // 建段输入一次性抢焦点（Enter 提交后重新抢）
    int segEditIdx_ = -1;         // inline 改名目标段下标（-1 = 无）
    std::string segEditBuf_;
    bool segEditFocus_ = false;    // 改名输入一次性抢焦点
    std::string segFilter_;       // 段搜索子串（大小写不敏感；建段时自动清）
    // 左列段行元信息缓存（三图优化点①）：键 = 段 clip guid，命中判据 = 段文件
    // 内容哈希（保存/外部改动触发 Rescan → hash 变 → 下帧重读，零轮询）。
    // 换集/重置编辑态时整表清空。行小图取 first 帧经 AssetGpu 页缩略图直染。
    struct SegRowInfo {
        uint64_t hash = 0;    // AssetEntry.hash（0 = 未填——首画该行才解析）
        bool ok = false;      // .clip 可解析（false = 坏档，行元信息标"坏档"）
        int frames = 0;
        float fps = 8.0f;
        assets::ClipFrame first{};    // 首帧（frames==0 时无效，画占位）
    };
    const SegRowInfo& LoadSegRow(EditorApp& app, const AssetEntry& clip);
    void DrawSegRowThumb(EditorApp& app, const AssetEntry* sheet, uint32_t cell,
                         float posX, float posY, float edge);
    std::unordered_map<uint64_t, SegRowInfo> segRowCache_;
    std::string setMsg_;          // 集保存/校验结果行（左列底部）
    bool setOk_ = false;
    bool setCreateOpen_ = false, setCreatePending_ = false; // 新建集弹窗（边沿触发）
    std::string setCreateName_ = "player";
    std::string setCreateDir_;                // 落点目录（相对项目根）
    std::string setCreateSrc_;                // 源目录（非空 = 显示"并建首段"勾选）
    bool setCreateWithSeg_ = false;
    std::string setErr_;
};

/// AnimController（M8 批⑨ 三表工作台 / 批⑩a 画布化）：.controller 状态机工作台
/// ——ADR-013 D6 定形"图管结构 + 检查器管细节"。**精简可视化图**（批⑩：节点=
/// 状态/边=transition 画布 + 布局随档持久化；不做 any-state/blend/layers/sub-FSM，
/// D4 红线）。布局 = 左画布（自绘 ImDrawList：节点拖动/平移/缩放/适配；边=贝塞尔
/// +箭头）+ 右检查器列（参数表 + 状态词表 + 选中状态出边表——b9 三表保留）。
/// 布局数据随 .controller 顶层可选 editor.nodes（旧档缺省 = 确定性自动布局，
/// 运行时/旧档零感知）。灵魂 = 编辑期校验：结构 lint（不可达状态，引擎
/// ControllerStructuralWarnings/ControllerReachability 同源——画布灰化同数据）
/// + 跨资产黄字（exitTime 出边状态在项目 .ani 集中绑定的 clip 为 Loop 模式 →
/// 段末边沿永不触发——Systems exitTime 只认非 loop 收尾的登记边角，编辑面堵而非
/// 改运行时求值）；保存门禁拦悬空引用/空条件/超 8 参数（ParseControllerJson
/// 同一判据）。保存走 Animation 面板三关范式（校验 → 序列化 → roundtrip 预验 →
/// 原子写 → Rescan）。Play 态只读（快照语义横幅）。新建 = 空态 inline（落
/// Assets/Controllers/，ADR-013 D3）。双击 AssetBrowser 的 .controller 进入。
class AnimControllerPanel final : public IEditorPanel {
public:
    const char* Name() const override { return "AnimController"; }
    /// 按需窗口（Animation 同款：双击资产/Window 菜单打开）。浮动默认（不进
    /// DockBuilder，Audio Mixer 工具窗同款）——预挂进 bottomId 会与 Animation
    /// 抢同一标签组（双击 .controller 把胶片带压成后台标签 + smoke 复跑 ini
    /// 恢复态互踩，批⑨ 实测）；表单型工作台对窗形不挑，用户停靠一次 ini 记忆
    bool OpenByDefault() const override { return false; }
    PanelGroup Group() const override { return PanelGroup::Tool; } // 窗口菜单工具组（M15 批⑮ ADR-031 D-E）
    void OnGui(EditorApp& app) override;
    /// 键仲裁（批⑩b）：面板持焦点时吃 Del（删节点/边）；撤销位独立声明
    ///（CapturesUndoKeys）——Ctrl+Z/Y 走面板本地栈，EditorApp 跳全局结构轨
    bool CapturesGlobalKeys() const override { return keysFocused_; }
    bool CapturesUndoKeys() const override { return keysFocused_; }
    /// AssetBrowser 双击 .controller → EditorApp::OpenAnimControllerEditor 落点
    void SetTarget(uint64_t guid) { targetGuid_ = guid; }
    /// 急切装载（OpenAnimControllerEditor 与冒烟无头路径共用）：目标有效且缓存
    /// 键失效即 LoadFrom——窗口不开/被标签页遮住（Begin 折叠不绘制）也持有
    /// 编辑态，语义直调面可用。OnGui 的缓存键判定照旧（外部改动仍能失效重读）
    void EnsureLoaded(EditorApp& app);
    /// 空白区右键「新建动画状态机…」入口：开面板并进入空态新建表单
    void StartCreate(const std::string& relDir);
    // ---- 冒烟回归钩子（--smoke-anim 扩展，M8 批⑨）----
    uint64_t TargetGuidForTest() const { return targetGuid_; }
    /// 装载链证据：OnGui 缓存键命中后为真（f33 断言装载、非仅 setter 置位）
    bool LoadedForTest() const { return loadedGuid_ != 0; }
    size_t StateCountForTest() const { return edit_.ok ? edit_.states.size() : 0; }
    /// 当前编辑期告警条数（结构 lint 实时算 + 跨资产黄字缓存——与 OnGui 渲染面
    /// 同源；SmokeAnimFrame 先于 OnGui 跑，实时算保证断言不依赖上一帧渲染）
    size_t WarningCountForTest() const {
        return warnings_.size() + assets::ControllerStructuralWarnings(edit_).size();
    }
    /// 语义直调：加状态（与画布右键「新建状态」同入口——不绕过 dirty/重算告警）
    void AddStateForTest(const std::string& name) { AddState(name); }
    /// 语义直调：整表替换过渡（冒烟构造合法/非法形态用；走同一 dirty 通道）
    void SetTransitionsForTest(std::vector<assets::ControllerTransitionEdit> ts) {
        edit_.transitions = std::move(ts);
        MarkDirty();
    }
    /// 语义直调：选中状态（冒烟渲染面——让检查器进绘制路径；同 UI 入口
    /// SelectState：清边选 + 同步改名缓冲）
    void SelectStateForTest(int idx) { SelectState(idx); }
    /// 语义直调：保存（与「保存」按钮同入口——门禁/roundtrip/落盘全链）
    bool SaveForTest(EditorApp& app);
    // ---- 批⑩a：画布布局（冒烟：拖拽同通道移动 + 盘上 editor 块 roundtrip）----
    /// 状态布局坐标查询（缺 = false；EnsureLayout 后恒有——自动布局已生成）
    bool NodePosForTest(const std::string& state, int& x, int& y) const;
    /// 语义直调：落位（与画布拖动同一通道 SetNodePosition——网格量化/归一同款）
    void MoveNodeForTest(const std::string& state, int x, int y) {
        SetNodePosition(state, x, y);
    }
    // ---- 批⑩b：连线/撤销（冒烟：建边 +1 / 删边 -1 / undo-redo 往返）----
    size_t TransitionCountForTest() const { return edit_.ok ? edit_.transitions.size() : 0; }
    /// 语义直调：建边（与画布拖线/检查器「+ 出边」同入口 AddTransitionByIndex；
    /// 含撤销压栈）；返回新边下标，-1 = 拒（下标无效或 from==to 自环，批⑪ B16）
    int AddTransitionForTest(int fromIdx, int toIdx) { return AddTransitionByIndex(fromIdx, toIdx); }
    /// 语义直调：建 any 边（与 Any 节点把手拖线/右键「新建出边」同入口；from="*"，
    /// 批⑪）——目标 = 任意当前状态出发的全局中断边
    int AddAnyTransitionForTest(int toIdx) { return AddAnyTransitionByIndex(toIdx); }
    /// 语义直调：删边（与 Del/检查器删边同入口）；false = 下标无效
    bool DeleteTransitionForTest(int idx) { return DeleteTransition(idx); }
    bool UndoForTest() { return UndoLocal(); }
    bool RedoForTest() { return RedoLocal(); }
    // ---- review 修复回归位（2026-10-16 B1/B2）：Play 态相机 + 把手单击防误触 ----
    /// 当前画布缩放（Play 态滚轮注入后断言变化——B2 回归位）
    float CanvasZoomForTest() const { return canvasZoom_; }
    /// 状态下标 → 右侧把手屏幕坐标（与 DrawCanvas handlePos 同式；需窗口画过一帧）
    bool StateHandlePosForTest(int stateIdx, float& x, float& y) const;
    /// 建边会话源状态下标（-1 = 无——B1 单击不落边后应回 -1）
    int EdgeDragFromForTest() const { return edgeDragFrom_; }
    /// 选中状态下标（B3 回归位：保存回读不再清选择）
    int SelStateForTest() const { return selState_; }
    // ---- 批⑮a：终态（terminal）——徽记/toggle 数据面（冒烟断言位）----
    /// 状态是否终态（false = 未列/无效）
    bool TerminalForTest(int stateIdx) const {
        return stateIdx >= 0 && stateIdx < (int)edit_.states.size() &&
               std::find(edit_.terminal.begin(), edit_.terminal.end(),
                         edit_.states[(size_t)stateIdx]) != edit_.terminal.end();
    }
    /// 语义直调：终态 toggle（与检查器复选/右键菜单同入口——含撤销压栈）
    void ToggleTerminalForTest(int stateIdx) { ToggleTerminalState(stateIdx); }

private:
    void LoadFrom(const AssetDatabase& db, const AssetEntry& e); // 缓存键失效 → 重读
    bool TrySave(EditorApp& app, const AssetEntry& e); // 校验 + roundtrip 预验 + 原子写
    bool TryCreate(EditorApp& app, const std::string& dir, const std::string& name,
                   std::string& err); // 新建落盘（撞路双查 + Rescan + SetTarget）
    void AddState(const std::string& name);
    void MarkDirty() {
        dirty_ = true;
        lintDirty_ = true; // 结构变更 → 跨资产 lint 重算（结构 lint 每帧 O(N+M) 直算）
    }
    /// 值变更（条件阈值/参数默认值拖动）：存盘要，lint 判据不动（exitTime×源
    /// 状态名的结构面——review 2026-11-02 F9：无差别 MarkDirty 会让拖动每帧
    /// 置 lintDirty_ → 全项目 .ani 读盘 + JSON 解析，拖动卡顿真实可感）
    void MarkValueDirty() { dirty_ = true; }
    void DrawCreateForm(EditorApp& app, bool ro);  // 空态新建表单（边沿开）
    void DrawCanvas(EditorApp& app, bool ro);      // 左画布（批⑩a：节点/边/拖动/相机）
    void DrawNodeInspector(EditorApp& app);        // 检查器：选中节点（批⑩b）
    void DrawEdgeInspector(EditorApp& app);        // 检查器：选中边（批⑩b）
    /// 条件行控件（b9 出边表提取——参数 combo/算子按 kind 收窄/值/删行）；
    /// true = 本行已删（调用方收手，迭代器失效）
    bool DrawCondRow(assets::ControllerTransitionEdit& t, size_t j);
    void DrawParamsTable(EditorApp& app);          // 检查器：参数（≤8 拦）
    void RecomputeLint(EditorApp& app); // 跨资产 lint（exitTime×Loop 扫集，缓存剪枝）
    /// lint 同步口（OnGui/EnsureLoaded 共用）：结构失效位（lintDirty_）或项目
    /// .ani/.clip 组合戳变（F28：面板打开期间外部改档，Rescan 后 hash 变）→ 重算
    void SyncLint(EditorApp& app);
    /// 状态名 → 下标（-1 = 未列；combo/入边归一单源）
    int StateIndex(const std::string& name) const;
    /// 选中/删除/建边/改名/撤销共用的结构变更（批⑩b）
    void SelectState(int idx); // 联动：清边选 + 改名缓冲同步
    void SelectEdge(int idx);
    void CommitStateRename(int idx, const std::string& newName); // 空/重名 = 静默保旧
    void DeleteState(int idx);                                   // 级联过渡 + 布局键
    void ToggleTerminalState(int idx); // 终态白名单进出（⑮a；复选/右键共用落点）
    int AddTransitionByIndex(int fromIdx, int toIdx); // 起步条件 b9 规则；-1 = 拒（B16 自环同拒）
    int AddAnyTransitionByIndex(int toIdx);           // any 边（from="*"，批⑪）；-1 = 拒
    /// 建边单一落点（状态/any 源共用；批⑪ 抽取）：起步条件 b9 规则 + 新边即选
    int AddTransitionInternal(const std::string& from, int toIdx);
    bool DeleteTransition(int idx);
    void PushUndo() {
        if (edit_.ok) undoStack_.Push(edit_);
    }
    bool UndoLocal();
    bool RedoLocal();
    void AfterHistoryRestore(); // 选择面收口 + dirty/lint + 布局补齐
    std::string EdgeSummary(const assets::ControllerTransitionEdit& t) const; // 边标签
    void HandleKeys(bool ro); // Del / Ctrl+Z / Ctrl+Shift+Z / Ctrl+Y（焦点内）
    // ---- 批⑩a：布局（editor.nodes）----
    int LayoutIndexOf(const std::string& state) const; // -1 = 无布局项
    /// 缺失状态补自动布局（不改 dirty——打开旧档不显"未保存"）；幂等
    void EnsureLayout();
    /// 归一 states 序 + 丢弃悬空键（序列化/roundtrip 等值前提；TrySave 前必调）；
    /// 保留键 "*"（Any 节点，批⑪ 五轮）恒居尾
    void NormalizeLayout();
    /// Any 节点图空间矩形：editor.nodes 保留键 "*"（未拖过 = 无档键，取布局
    /// 包围盒左外侧缺省——自动布局 x≥0 恒不重叠）（批⑪ 五轮：可拖/持久化）；
    /// 本头不引 imgui.h——ImVec4 组装在 .cpp
    void AnyRectGraph(float& x, float& y, float& z, float& w) const;
    /// 落位单一入口（画布拖动与 ForTest 同通道）：网格量化 + dirty；
    /// true = 坐标实际变化（拖动手势行为"松手拍一次"撤销判定）
    bool SetNodePosition(const std::string& state, int x, int y);
    void FitCanvas(float availW, float availH); // F/首次打开：全节点适配视图

    uint64_t targetGuid_ = 0;
    uint64_t loadedGuid_ = 0, loadedHash_ = 0; // 缓存键（外部改动/保存回读 = 重读）
    assets::ControllerData edit_;              // 编辑态副本（ok=false = 坏档红字只读态）
    bool dirty_ = false;
    std::string saveMsg_;  // 上次保存/校验结果（红/绿一行）
    bool saveOk_ = false;
    std::vector<std::string> warnings_; // 跨资产黄字（缓存）；结构 lint 每帧直算
    bool lintDirty_ = true;             // 跨资产 lint 失效位（结构变更/装载置位）
    uint64_t lintAssetStamp_ = 0; // F28：项目 .ani/.clip 面 hash 组合戳——外部改档
                                  // 经 Rescan 反映到 db hash，比对零 IO 即知需重算
    int selState_ = -1;                // 选中状态（检查器宿主；-1 = 未选）
    int selEdge_ = -1;                 // 选中边（transitions 全局下标；-1 = 无；优先于 selState_）
    // inline 改名（画布双击 / 检查器名称栏；AnimationPanel 段改名同款交互）
    std::string renameBuf_;
    bool renameFocus_ = false;
    std::string paramRenameOld_; // 参数名编辑会话起拍快照（改名传播到条件引用）
    // 新建表单（空态 + 浏览器右键入口；边沿触发同 Animation 弹窗纪律）
    bool createOpen_ = false;
    std::string createDir_; // 落点目录（相对项目根；空 = Assets/Controllers）
    std::string createName_ = "new-controller";
    std::string createErr_;
    // 画布相机/拖动（批⑩a；布局数据住 edit_.layout——随档。坐标用裸 float 对，
    // 本头文件不引 imgui.h——ImVec2 只在 .cpp 内用）
    float canvasZoom_ = 1.0f;
    float canvasPanX_ = 0.0f, canvasPanY_ = 0.0f;
    WheelStepFilter canvasWheel_{}; // 画布滚轮步进节流（时间域限速封顶惯性洪峰）
    bool canvasFitPending_ = true; // 装载/自动布局后首帧适配视图（F 键同口径）
    int dragNode_ = -1;            // 拖动中的状态下标（-1 = 无）
    float dragStartGX_ = 0.0f, dragStartGY_ = 0.0f;
    int dragOrigX_ = 0, dragOrigY_ = 0;
    // 拖动撤销按"松手拍一次"：会话起拍快照，松手时有实际位移才 Push（批⑩b）
    assets::ControllerData preDrag_;
    bool dragMutated_ = false;
    // 拖线建边（批⑩b）：源状态下标 + 是否按住（把手拖出 = true；右键菜单
    // 「新建出边」= false 的待点模式——下一左键落目标节点/空处取消）。
    // 批⑪：-2 = kEdgeDragAny（源 = Any 节点，from="*"）——"无手势"判据一律
    // 用 == -1（-2 也是手势中，勿用 >= 0/< 0 判）
    int edgeDragFrom_ = -1;
    bool edgeDragHeld_ = false;
    int edgeDragSide_ = 0; // 抓取的四向把手（0 右/1 左/2 上/3 下——幽灵线起点；批⑪ 三轮）
    // review B1：按住拖会话的起手屏幕坐标——松手位移 < 6px = 单击误触把手，不落边
    float edgeDragStartX_ = 0.0f, edgeDragStartY_ = 0.0f;
    // 最近一次绘制的画布原点（屏幕）——StateHandlePosForTest 用（B1 冒烟注入锚）
    float lastCanvasP0X_ = 0.0f, lastCanvasP0Y_ = 0.0f;
    bool keysFocused_ = false; // 键仲裁（上一帧值；EditorApp 快捷键先行一帧）
    SnapshotStack<assets::ControllerData> undoStack_; // 面板本地撤销/重做（容量 50）
};

/// TilePalette（M9 批④）：`.tileset` 瓦格选择 + 五工具（笔刷/矩形/洪水/取色/擦除）
/// + 碰撞 solid/空瓦编辑 + 瓦片类型管理（M9 S2：添加瓦片/换贴图/组编辑——tiles[]
/// 全 UI 化，免手改 JSON）+ 新建 tilemap。按需窗口（OpenByDefault=false；双击
/// .tileset / Window 菜单进入），预停靠右栏（不抢 Scene/Animation 标签组）。
/// 目标图 = 场景 tilemap 的 tileset（防双 tileset 混用）；Play 中只读。
/// 落笔本体在 SceneView（TileBrushState 帧戳可见性 + 左键仲裁）；本面板只做
/// 选瓦/工具/资产写盘（tiles/empty → WriteFileAtomic + Rescan + ResolveTilemap）。
/// M14 批①：图集瓦片集按格显示 + 地形定义区；瓦片集编辑进 Undo 资产轨。
class TilePalettePanel final : public IEditorPanel {
public:
    const char* Name() const override { return "TilePalette"; }
    bool OpenByDefault() const override { return false; }
    PanelGroup Group() const override { return PanelGroup::Tool; } // 窗口菜单工具组（M15 批⑮ ADR-031 D-E）
    void OnGui(EditorApp& app) override;
    /// AssetBrowser 双击 .tileset → EditorApp::OpenTilePaletteEditor 落点
    void SetTarget(uint64_t guid) { targetGuid_ = guid; }
    // ---- smoke-tile hooks（全部走 UI 同路径：新建/碰撞/空瓦/添加/换贴/组）----
    bool CreateTilemapForTest(EditorApp& app, uint32_t w, uint32_t h, uint32_t cell);
    bool SetTileSolidForTest(EditorApp& app, uint32_t tile, bool solid);
    bool AddTileForTest(EditorApp& app, uint64_t spriteGuid, bool solid, uint32_t group);
    bool SetTileGroupForTest(EditorApp& app, uint32_t tile, uint32_t group);
    bool SetTileSpriteForTest(EditorApp& app, uint32_t tile, uint64_t spriteGuid);
    uint64_t TargetGuidForTest() const { return targetGuid_; }
    uint64_t LoadedGuidForTest() const { return loadedGuid_; }
    const std::string& LastMessageForTest() const { return msg_; }
    /// M14 批①：外部投递一行结果消息（新建瓦片集的体检警告等；ok=false 红字 / true 绿字）
    void ShowMessage(const std::string& msg, bool ok) {
        msg_ = msg;
        msgOk_ = ok;
    }
    /// M12 批⑤b：活动层锁定/停用 = 绘制类工具禁用（黄字提示同源）
    bool PaintBlockedForTest(EditorApp& app) const;
    // ---- M14 批① smoke-tile hooks（地形定义区 + 图集网格；全部走 UI 同一路径）----
    bool AddTerrainForTest(EditorApp& app);
    bool RemoveTerrainForTest(EditorApp& app, uint32_t idx);
    bool SetTerrainPropsForTest(EditorApp& app, uint32_t idx, const std::string& name,
                                uint32_t level, bool blocking);
    bool AssignTerrainTileForTest(EditorApp& app, uint32_t idx, uint32_t code, uint32_t cell);
    bool RecognizeStandardForTest(EditorApp& app, uint32_t base);
    const std::vector<assets::TilesetTerrain>& TerrainsForTest() const { return data_.terrains; }
    int PaletteColsForTest() const { return gridColsDrawn_; }

private:
    /// 目标 tileset 解析/缓存键（guid+hash）失效重读；data_ + err 落定
    bool EnsureTileset(EditorApp& app);
    bool WriteTileset(EditorApp& app, const assets::TilesetData& d, const char* undoName,
                      std::string& err);
    bool CreateTilemap(EditorApp& app, uint32_t w, uint32_t h, uint32_t cell,
                       std::string& err);
    bool SetTileSolid(EditorApp& app, uint32_t tile, bool solid, std::string& err);
    /// M9 S2 瓦片类型管理：添加（append-only——场景瓦存 tiles 下标，中段插删会
    /// 整体移位改坏已有地图）/ 换贴图（只改 guid 不动下标）/ 组编辑（自动瓦表
    /// 引用瓦拒移出组；空瓦拒入组——两防线都在落盘前）
    bool AddTile(EditorApp& app, uint64_t spriteGuid, bool solid, uint32_t group,
                 std::string& err);
    bool SetTileGroup(EditorApp& app, uint32_t tile, uint32_t group, std::string& err);
    bool SetTileSprite(EditorApp& app, uint32_t tile, uint64_t spriteGuid, std::string& err);
    /// M14 批①：地形定义写回（全部经 WriteTileset 入 Undo 资产轨）
    bool AddTerrain(EditorApp& app, std::string& err);
    bool RemoveTerrain(EditorApp& app, uint32_t idx, std::string& err);
    bool SetTerrainProps(EditorApp& app, uint32_t idx, const std::string& name, uint32_t level,
                         bool blocking, std::string& err);
    bool AssignTerrainTile(EditorApp& app, uint32_t idx, uint32_t code, uint32_t cell,
                           std::string& err);
    bool RecognizeStandard(EditorApp& app, uint32_t base, std::string& err);
    void DrawTerrainSection(EditorApp& app, bool playing);
    void DrawLayerBar(EditorApp& app);
    void DrawTools(EditorApp& app, const ecs::TilemapLayer& layer, bool playing);
    void DrawTileGrid(EditorApp& app);
    void DrawTileDetails(EditorApp& app, bool playing);
    void DrawCreateForm(EditorApp& app, bool playing);
    /// 「+」尾格 popup 表单（sprite 下拉 + 拖入 + solid + group）
    void DrawAddTileForm(EditorApp& app);

    uint64_t targetGuid_ = 0;              // 双击目标（场景无图时 = 新建默认）
    uint64_t loadedGuid_ = 0, loadedHash_ = 0; // 解析缓存键
    uint64_t cellSyncGuid_ = 0;            // 新建 cell 默认跟随 tileset 一次
    assets::TilesetData data_;             // 编辑态副本（ok=false = 红字只读）
    std::string msg_;                      // 上次写盘/新建结果（红/绿一行）
    bool msgOk_ = false;
    int newW_ = 40, newH_ = 24, newCell_ = 32;
    uint64_t addSpriteGuid_ = 0;           // 添加表单态（打开「+」时重置）
    bool addSolid_ = false;
    int addGroup_ = 0;
    // M14 批①：图集瓦片集 / 地形定义区
    std::string loadedText_;   // EnsureTileset 读到的原始文件文本（Undo before）
    int assignTerrain_ = -1;   // 选格态：待赋值的地形下标（-1 = 未进入）
    uint32_t assignCode_ = 0;  // 选格态：待赋值的四角编码
    int recognizeBase_ = 0;    // 「识别为标准布局」起点格
    int gridColsDrawn_ = 0;    // 上帧调色板列数（图集模式 = gridCols）
};

// ---- Package（S2 批②：Windows 打包薄壳——VM 农场编排链编辑器面）----
// 打包逻辑零下沉（Unity Build Settings 分层纪律）：面板只收集参数（产物形态 +
// 输出目录）驱动 S2 批① tools/package-win.sh，流式日志 + RESULT 单一结论行 +
// 前置 chips（prlctl/VM/packager/makensis——开面板即发 dry-run 同链复用）。
// 长任务面 = PackageRunner 文件轮询（非线程），取消 = SIGTERM。
class PackagePanel final : public IEditorPanel {
public:
    const char* Name() const override { return "Package"; }
    bool OpenByDefault() const override { return false; }
    PanelGroup Group() const override { return PanelGroup::Tool; } // 窗口菜单工具组（M15 批⑮ ADR-031 D-E）
    void OnGui(EditorApp& app) override;

private:
    bool zip_ = true, nsi_ = true;
    char outDir_[512] = {};                // 产物目录（空 = 启动时填 <root>/.lemon/pkg）
    bool outDirFilled_ = false;            // 默认值只填一次（切项目重开面板再评估）
    FilePicker picker_;                    // 内置目录选择（无 OS 对话框，冒烟可测）
};

} // namespace lemon::editor
