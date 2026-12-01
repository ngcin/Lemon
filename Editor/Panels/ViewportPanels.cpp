// Lemon 编辑器 — SceneView / GameView 面板（M4.md §2.2；内核 #11/#13 消费端）
// SceneView：编辑相机（pan/zoom/F 自愈）+ 拾取（单选/Ctrl 多选）+ Gizmo 三态
// （移动十字/旋转圈/四角缩放）+ 网格吸附 + overlay 注入（网格/选框/Gizmo 手柄）。
// GameView：游戏相机离屏（编辑态也实时显示）；输入门控 M4.3。
// Gizmo 拖拽 = Transform 直写 + dirty；Undo 属性轨 M4.3 接入（拖拽合并）。
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib> // [zoomprobe] 临时（getenv）
#include <cstring>
#include <string>

#include "App/EditorApp.h"
#include "App/ImGuiBackend.h"
#include "Core/Math.h"
#include "Components/LightComponents.h"
#include "Components/RenderComponents.h"
#include "ECS/Hierarchy.h"
#include "ECS/NavField.h" // M9 批⑤：流场 overlay（收集/建场/采样）
#include "ECS/Tilemap.h" // M9 批④：笔刷落笔（TilemapData 完整类型）
#include "EditorContext.h"
#include "Interaction/TileBrush.h" // M9 批④：五工具纯逻辑
#include "Interaction/ViewportRenderer.h"
#include "Interaction/WheelZoom.h" // 滚轮缩放纯逻辑（Defold 同公式 + 指数趋近）
#include "Localization/Localization.h"
#include "Panels/BuiltInPanels.h"
#include "Tooling/AssetView.h" // av::SecondaryFontScope / DrawTextEllipsified（M15 批⑥ 画布叠字）
#include "Tooling/Icons.h"     // IconButton / IconButtonSize（画布工具胶囊）
#include "Tooling/TestHooks.h" // 冒烟矩形登记（胶囊壳 + 各按钮）
#include "Tooling/Theme.h"     // 胶囊配色 token
#include "imgui.h"
#include "imgui_internal.h" // GImGui（smoke-drag 诊断：ActiveId 归属）

namespace lemon::editor {

using ecs::Entity;

namespace {

constexpr float kRefHalfHeight = 360.0f; // 编辑相机 zoom=1 基准半高（无配置回落）
constexpr float kGridSpacing = 32.0f;    // 网格间距（世界 px）
constexpr float kSnapPos = 8.0f;         // 平移吸附档
constexpr float kSnapRotDeg = 15.0f;     // 旋转吸附档

// M13 批②（ADR-028 D7）：参考半高 = 项目设计高/2（无配置 = 360 旧常量）。
// zoom=1 即 100% 设计尺度；GameView/SceneView 共用。
float RefHalfHeight(const EditorContext& ctx) {
    const renderer::ViewportSettings& vp = ctx.ProjectViewport();
    return vp.hasViewport ? (float)vp.height * 0.5f : kRefHalfHeight;
}
// 画布右上角悬浮工具胶囊：离画布上/右边缘的留白、胶囊内衬（点；IconButton 同为定尺）
constexpr float kToolPillMargin = 8.0f;
constexpr float kToolPillPad = 3.0f;
// overlay 颜色统一经 PackRGBA（与 sprite 着色同通道，避免字节序歧义）；
// 值定义于 Interaction/ViewportRenderer.h overlay::（EditorApp 冒烟像素断言共用）
const uint32_t kSelColor = overlay::kSelectColor;      // 选框青
const uint32_t kPrimaryColor = overlay::kPrimaryColor; // 主选亮青
const uint32_t kGridColor = overlay::kGridColor;       // 网格
const uint32_t kAxisColor = overlay::kAxisColor;       // 主轴稍亮
const uint32_t kHandleColor = overlay::kHandleColor;   // Gizmo 手柄黄
const uint32_t kHoverColor = math::PackRGBA(235, 235, 235, 90); // hover 轮廓（白淡）
const uint32_t kLightGizmoColor = overlay::kLightGizmoColor; // 灯范围圈/楔形（M8 批②）
const uint32_t kBlobGizmoColor = overlay::kBlobGizmoColor;   // blob 椭圆虚框（M8 批②）
// M9 批④：瓦片笔刷 hover 格/矩形预览（只进 sceneRT，gameRT 零污染）
const uint32_t kTileHoverColor = math::PackRGBA(120, 220, 160, 220);
const uint32_t kTileRectColor = math::PackRGBA(120, 220, 160, 140);
// Move 轴向色（Unity 语义：X 红 / Y 绿；hover 提亮）
inline uint32_t AxisColor(bool xAxis, bool hovered) {
    return xAxis ? math::PackRGBA(235, 90, 80, hovered ? 255 : 220)
                 : math::PackRGBA(100, 210, 110, hovered ? 255 : 220);
}

float SnapTo(float v, float step) { return std::round(v / step) * step; }

// ---- 滚轮缩放（2026-11-23 v2：Defold 式连续目标 + 指数趋近；四轮改真实单位）----
// 纯逻辑与量纲对照单源 = Interaction/WheelZoom.h（Defold camera.clj dolly 同构：
// 精密设备像素 → 同公式；整格滚轮/非 mac/冒烟注入 → SDL 格 ×1.064；τ=40ms 指数
// 趋近 + 0.8% 吸附）。10-14 档位表跳变与同日三轮限速/钳制均退役——手感差的根因
// 是输入量纲对不上（把 SDL 透传的 legacy deltaY 当"格"累加），限速只改到达快慢，
// 改不了"一次轻滚的总量顶到量程端"。

// [zoomprobe] 临时追踪（LEMON_ZOOM_TRACE=1；定位后整段移除）：手势级汇总——一次
// 滚动手势的真实像素量 / SDL 单位量 / 起止 zoom，及同一条流在 Defold 公式与旧映射
// 下的理论倍率对照（逐事件原始量在 ScrollWheelTap.mm 侧打印）。
void ZoomProbeFrame(bool input, float dt, float px, int evts, float sdl, float zoom) {
    static bool inGesture = false;
    static float gPx = 0, gSdl = 0, gIdle = 0, gZoom0 = 1, gZoomEnd = 1;
    static int gFrames = 0, gEvents = 0;
    if (input) {
        if (!inGesture) {
            inGesture = true;
            gPx = gSdl = gIdle = 0;
            gFrames = gEvents = 0;
            gZoom0 = zoom;
        }
        gPx += px;
        gSdl += sdl;
        gEvents += evts;
        ++gFrames;
        gIdle = 0;
        gZoomEnd = zoom;
        LEMON_LOG("[zoomprobe] frame dt=%.4f px=%.1f ev=%d sdl=%.3f zoom=%.4f", dt, px, evts,
                  sdl, zoom);
    } else if (inGesture) {
        gZoomEnd = zoom; // 趋近尾段继续记终值
        gIdle += dt;
        if (gIdle < 0.4f) return;
        const float oldLog = std::min(gSdl * std::log(WheelZoom::kNotchFactor),
                                      std::log(WheelZoom::kMax / std::max(gZoom0, 1e-6f)));
        LEMON_LOG("[zoomprobe] gesture: frames=%d events=%d px=%.1f sdlUnits=%.2f | zoom "
                  "%.3f -> %.3f (x%.3f) | model(gain) x%.3f | old-mapping x%.1f",
                  gFrames, gEvents, gPx, gSdl, gZoom0, gZoomEnd, gZoomEnd / gZoom0,
                  std::exp(WheelZoom::PreciseLog(gPx)), std::exp(oldLog));        inGesture = false;
    }
}
const bool kZoomProbe = std::getenv("LEMON_ZOOM_TRACE") != nullptr;

// ---- Gizmo 世界↔本地换算（父子实体；2026-09-25 P3 批）----
// Transform2D 存本地值，Gizmo 拖拽算的是世界增量/目标——原 Move/Rotate/Scale 直接
// 把世界量写进本地字段（Rotate/Scale 还拿本地 pos 与世界 pivot_ 混算），父链带
// 旋转/缩放时子实体拖拽方向、步长全错。Resize 路径早已有同款逆换算（selPw_）。
/// 父世界变换（无 Hierarchy/死父/链断 = false 且 pw 保持单位变换）
bool ParentWorldOf(ecs::Scene& s, ecs::Entity e, ecs::WorldTransform2D& pw) {
    const ecs::Hierarchy* h = s.TryGet<ecs::Hierarchy>(e);
    return h && !h->parent.IsNull() && s.Alive(h->parent) &&
           ecs::ComputeWorldTransform(s, h->parent, pw);
}
/// 本地 → 世界（pw 为默认单位变换时恒等——根实体路径与旧代码逐位一致）
Vec2 WorldOfLocal(const ecs::WorldTransform2D& pw, Vec2 local) {
    const float cs = std::cos(pw.rot), sn = std::sin(pw.rot);
    return pw.pos + Vec2{cs * local.x * pw.scale.x - sn * local.y * pw.scale.y,
                         sn * local.x * pw.scale.x + cs * local.y * pw.scale.y};
}
/// 世界 → 本地（父 TRS 之逆；|scale| 钳 1e-3 防除零，Resize 路径同款）
Vec2 LocalOfWorld(const ecs::WorldTransform2D& pw, Vec2 world) {
    const float cs = std::cos(pw.rot), sn = std::sin(pw.rot);
    const float sx = std::max(1e-3f, std::fabs(pw.scale.x));
    const float sy = std::max(1e-3f, std::fabs(pw.scale.y));
    const Vec2 off{world.x - pw.pos.x, world.y - pw.pos.y};
    return Vec2{(cs * off.x + sn * off.y) / sx, (-sn * off.x + cs * off.y) / sy};
}

// 轴对齐选框：四条边吸附到 RT 像素中心、线宽恒 1 物理像素——无 AA、颜色恒定
// （亚像素位置的 1.8px 线会被 AA 摊薄到任何像素都取不到纯色 → 冒烟 sel 断言抖动；
// 旋转框不吸附，仍走 AA 路径）。网格 v4 同一套吸附逻辑。
void PushOverlayRectSnapped(ViewportRenderer& vr, const Camera2D& cam, uint32_t rtW,
                            uint32_t rtH, Vec2 c, Vec2 s, uint32_t rgba, int16_t order) {
    const float aspect = (float)rtW / (float)rtH;
    const Rect v = cam.ViewRect(aspect);
    const float wppx = (v.max.x - v.min.x) / (float)rtW;
    const float wppy = (v.max.y - v.min.y) / (float)rtH;
    auto snapEdge = [&](float edge, float origin, float wpp) {
        return origin + (std::floor((edge - origin) / wpp) + 0.5f) * wpp;
    };
    const float x0 = snapEdge(c.x - s.x * 0.5f, v.min.x, wppx);
    const float x1 = snapEdge(c.x + s.x * 0.5f, v.min.x, wppx);
    const float y0 = snapEdge(c.y - s.y * 0.5f, v.min.y, wppy);
    const float y1 = snapEdge(c.y + s.y * 0.5f, v.min.y, wppy);
    vr.PushOverlayLine(Vec2{x0, y0}, Vec2{x1, y0}, rgba, wppy, order);
    vr.PushOverlayLine(Vec2{x1, y0}, Vec2{x1, y1}, rgba, wppx, order);
    vr.PushOverlayLine(Vec2{x1, y1}, Vec2{x0, y1}, rgba, wppy, order);
    vr.PushOverlayLine(Vec2{x0, y1}, Vec2{x0, y0}, rgba, wppx, order);
}

} // namespace

// M9 批⑤：流场箭头 overlay（定义在文件下部；SceneView 先把 overlay 推齐再 Render）
void DrawFlowArrows(ViewportRenderer& vr, const Camera2D& cam, const ecs::NavField& nav,
                    float cell);

// -------------------------------------------------------------- SceneView --
void SceneViewPanel::OnGui(EditorApp& app) {
    using lemon::editor::loc::tr;
    // 标题 = 本地化显示名 + ###稳定 ID（窗口身份/停靠/ini 持久化不随语言变）
    if (!BeginPanelWindow(app, Name(),
                          ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar |
                              ImGuiWindowFlags_NoScrollWithMouse))
        return;
    EditorContext& ctx = app.Ctx();
    ViewportRenderer& vr = app.Viewport();

    ImGui::BeginChild("sv", ImVec2(0, 0), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float dpi = app.Ui().DisplayScale();
    if (avail.x < 16 || avail.y < 16) {
        ImGui::EndChild();
        ImGui::End();
        return;
    }
    const uint32_t rtW = (uint32_t)(avail.x * dpi), rtH = (uint32_t)(avail.y * dpi);
    void* tex = vr.EnsureRenderTarget(0, rtW, rtH, "sceneRT");
    Camera2D& cam = vr.SceneCam();
    cam.halfHeight = RefHalfHeight(ctx) / cam.zoom; // zoom 语义半高重导（resize 自愈同路径）

    const ImVec2 imagePos = ImGui::GetCursorScreenPos();
    const ImGuiIO& io = ImGui::GetIO();
    const ImVec2 mouseRel(io.MousePos.x - imagePos.x, io.MousePos.y - imagePos.y);
    // SDL3 后端透传窗口“点”坐标，而 ScreenToWorld/锚点按 RT“像素”归一——
    // DPI≠1（Retina）时不换算会让拾取/拖拽/鼠标锚点整体偏移（点→像素 = rtW/avail）
    const float ptToPx = (float)rtW / std::max(1.0f, avail.x);
    const Vec2 mousePx{mouseRel.x * ptToPx, mouseRel.y * ptToPx};
    // 工具胶囊矩形先于交互逻辑算出（画布局域）：鼠标在其上 = 不算画布悬停。拾取/
    // 空白清选/平移起拖/滚轮缩放/瓦片落笔/hover 轮廓全走 hovered 门——此处扣除即
    // 全部不穿透（不依赖 ImGui 对叠放子窗口的悬停裁决）
    float pillX, pillY, pillW, pillH;
    ToolPillRect(avail.x, pillX, pillY, pillW, pillH);
    const bool overPill = mouseRel.x >= pillX && mouseRel.x < pillX + pillW &&
                          mouseRel.y >= pillY && mouseRel.y < pillY + pillH;
    const bool hovered =
        ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && !overPill;
    const Vec2 mouseWorld = vr.ScreenToWorld(cam, mousePx, rtW, rtH);
    lastMouseRel_ = Vec2{mouseRel.x, mouseRel.y};
    vpX_ = imagePos.x; vpY_ = imagePos.y; vpW_ = avail.x; vpH_ = avail.y;
    rtW_ = rtW; rtH_ = rtH;

    // ---- 相机：滚轮缩放（前推 = 放大；Defold 式连续目标 + 指数趋近）----
    // （WantCaptureKeyboard 不可作门：ImGui 1.92 语义 = 有窗口持有焦点即真，编辑器内
    // 恒真——曾经因此滚轮缩放/点击拾取全灭，M4.7 手测抓到；输入态由 WantTextInput 表达）
    // 输入源二选一（2026-11-23 四轮，实测驱动；量纲对照 = Interaction/WheelZoom.h）：
    // macOS 精密设备（Logitech MagSpeed/触控板/妙控鼠标）= NSEvent 像素 → Defold 同
    // 公式；整格滚轮 / 非 mac / 冒烟注入 = SDL 格 ×1.064/格。同帧并存时像素源优先
    // （SDL legacy deltaY 与 NSEvent 是同一批物理事件的两个量纲，叠加 = 双计）。
    // 锚点：有主选中 = 对象中心（±25% 余量内才锚，视野外禁锚）；无选中 = 鼠标点。
    const bool zoomGate = hovered && !io.WantTextInput && !panning_; // 拖拽中滚轮忽略（Defold movement==:idle 同语义）
    const ScrollWheelFrame native = app.Ui().WheelFrame();
    // 输入源单一化（2026-11-23 实机修订）：本会话旁听到过真实滚轮（native.ever）→
    // 旁听为唯一权威源。本帧有事件：精密像素走 Defold 同公式（×手感增益），纯整格
    // （真 notch 滚轮）走每格 ×1.064，零增量相位边界事件（momentum begin/end，
    // px=0）天然 no-op。本帧静默：真实设备下一律吞掉——右键拖拽等 tracking 场景
    // 的事件路径绕过本地监视器（实机抓到：拖拽中 SDL 侧连发 -7/帧，经整格回退放大
    // = "右键时突然缩到最小/放到最大"），绝不能让 SDL legacy 值走回退放大。旁听
    // 从未见事件（非 Apple / 冒烟注入）→ SDL 整格路径。
    const float wheelLog =
        native.events != 0
            ? (native.pxY != 0.0f ? WheelZoom::PreciseLog(native.pxY)
                                  : WheelZoom::NotchLog(native.notchY))
            : (native.ever ? 0.0f : WheelZoom::NotchLog(io.MouseWheel));
    if (kZoomProbe) // [zoomprobe] 临时
        ZoomProbeFrame(zoomGate && wheelLog != 0.0f, io.DeltaTime, native.pxY, native.events,
                       io.MouseWheel, cam.zoom);
    if (zoomGate && wheelLog != 0.0f) {
        Vec2 anchorPt{mousePx.x, mousePx.y}; // 屏幕锚点（RT px），默认 = 鼠标
        if (!ctx.Primary().IsNull()) {
            Vec2 c, s;
            float r = 0;
            if (vr.WorldBoundsOf(ctx, ctx.Primary(), c, s, r)) {
                const Vec2 a = vr.WorldToScreen(cam, c, rtW, rtH);
                // 仅当对象在视野附近（±25% 余量）才锚其中心。视野外对象若仍锚定，
                // 每格滚轮把相机向它拖 (1-1/k)·距离——父链变换爆炸的实体（Inspector
                // 显示的是局部值）一格就能甩出十万量级（手测第四轮 center=(1.2e4,1.4e5)）
                const float mx = 0.25f * (float)rtW, my = 0.25f * (float)rtH;
                if (a.x >= -mx && a.x <= (float)rtW + mx && a.y >= -my &&
                    a.y <= (float)rtH + my)
                    anchorPt = a; // 选中对象中心 → 屏幕点（Godot/Unity 手感）
            }
        }
        // （重）建锚定不变量：以当前相机为准取锚点世界点 Wa 与 D = (Wa − c)·z。
        // 追赶全程按 c = Wa − D/z 推进 → 锚点屏位任意时刻精确不动（比 Defold 的
        // position/focus 笛卡尔插值更强：那条 mid-chase 有微漂，冒烟 selΔ 4~15px
        // 实证）；log 空间追赶保证等比手感（±10% 在任何 zoom 下观感一致）。
        zoomAnchorWorld_ = vr.ScreenToWorld(cam, anchorPt, rtW, rtH);
        zoomAnchorD_ = (zoomAnchorWorld_ - cam.center) * cam.zoom;
        zoom_.Request(cam.zoom, wheelLog);
    }
    // 趋近步：每帧无条件走（滚轮停了/光标离场都继续收敛到请求靶）——log 空间指数
    // 趋近（Defold dolly-inertia 同构），距靶 0.8% 内吸附清靶（无渐近长尾）。
    if (zoom_.active) {
        cam.zoom = zoom_.Step(cam.zoom, io.DeltaTime);
        cam.center = zoomAnchorWorld_ - zoomAnchorD_ / cam.zoom;
        cam.halfHeight = RefHalfHeight(ctx) / cam.zoom;
    }
    // ---- 相机：平移（主手势 = 按住右键拖动；辅 = 中键 / 空格+左键 / Alt+左键）----
    // M4.7 手测修复：①门控原用裸 IsWindowHovered()——与上面缩放同款问题（有
    // ActiveId 持活时恒假），改用同源 hovered；②macOS 触控板/妙控鼠标没有中键，
    // 右键拖拽为无修饰主手势（Scene 视口无右键菜单，无冲突）。场景无固定大小：
    // 起拖后不再要求悬停，拖出视口边缘仍持续平移到松键（对象拖出屏后拖视口找回）。
    const bool panMod = ImGui::IsKeyDown(ImGuiKey_Space) || io.KeyAlt;
    if (!panning_ && hovered && !io.WantTextInput &&
        (ImGui::IsMouseClicked(ImGuiMouseButton_Right) ||
         ImGui::IsMouseClicked(ImGuiMouseButton_Middle) ||
         (panMod && ImGui::IsMouseClicked(ImGuiMouseButton_Left)))) {
        panning_ = true;
        zoom_.Cancel(); // 起拖接管相机，滑行靶作废（Defold reset-dolly 同语义）
    }
    if (panning_) {
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Right) &&
            !ImGui::IsMouseDown(ImGuiMouseButton_Middle) &&
            !(panMod && ImGui::IsMouseDown(ImGuiMouseButton_Left))) {
            panning_ = false; // 全部平移键已松开
        } else {
            ImVec2 d = ImGui::GetIO().MouseDelta;
            const float wppX = cam.HalfWidth((float)rtW / (float)rtH) * 2.0f / (float)rtW;
            const float wppY = cam.halfHeight * 2.0f / (float)rtH;
            cam.center.x -= d.x * ptToPx * wppX; // MouseDelta=点 → 换 RT 像素再乘世界/像素
            cam.center.y -= d.y * ptToPx * wppY;
        }
    }
    if (panning_ || (panMod && hovered))
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand); // 平移反馈/可发现性

    // ---- Gizmo / 拾取状态机（M4.7c：一段式 + 4px 阈值 + 轴约束 + Esc 取消）----
    // 同上：不再看 WantCaptureKeyboard（1.92 = 窗口焦点恒真；真在输入由 WantTextInput 拦）。
    // 平移修饰（空格/Alt）按住时左键归平移——不拾取不清选（Photoshop 式手型语义）
    const bool canInteract = hovered && !io.WantTextInput && !panMod;
    // ---- M9 批④：瓦片笔刷态（TilePalette 可见 + 工具≠选择；D-④c 帧戳/仲裁）----
    // M12 批⑤a：工具作用于活动图层（选中层 / 未选中回落首层）；锁定 / 停用只禁
    // 绘制类工具，取色仍可跨层。
    // 面板注册序在 Scene 之后，可见性用"最近绘制帧"判（本帧置位永不生效）。
    TileBrushState& tb = ctx.TileBrush();
    ecs::TilemapData* tm = ctx.ActiveScene().Tilemap();
    ecs::TilemapLayer* tmLayer = ctx.ActiveLayer();
    const int frameNow = ImGui::GetFrameCount();
    const bool tilePaletteVisible =
        tb.paletteFrame >= 0 && frameNow - tb.paletteFrame <= 1;
    const bool eraseTool = tb.tool == TileTool::Erase;
    const bool paintTool =
        tb.tool == TileTool::Brush || tb.tool == TileTool::Rect ||
        tb.tool == TileTool::Flood || eraseTool;
    const bool paintAllowed =
        tmLayer && tmLayer->resolved && tmLayer->enabled && !ctx.LayerLocked(tmLayer->id);
    const bool tileMode =
        tilePaletteVisible && tb.tool != TileTool::Select && !ctx.Playing() && tm &&
        tmLayer && tm->cell > 0 && drag_ == DragMode::None &&
        (paintTool ? paintAllowed : tmLayer->resolved);
    const uint32_t paintTile = eraseTool ? ecs::kNoTile : tb.selectedTile;
    const bool paintValid = tmLayer != nullptr;
    tileHoverValid_ = false;
    if (tileMode && hovered) {
        const int32_t cx = (int32_t)std::floor(mouseWorld.x / (float)tm->cell);
        const int32_t cy = (int32_t)std::floor(mouseWorld.y / (float)tm->cell);
        if (cx >= 0 && cy >= 0 && (uint32_t)cx < tm->w && (uint32_t)cy < tm->h) {
            tileHoverValid_ = true;
            tileHoverX_ = cx;
            tileHoverY_ = cy;
        }
    }
    if (tileMode && !io.WantTextInput && !panMod) {
        const bool clicked =
            hovered && tileHoverValid_ && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
        const bool down = ImGui::IsMouseDown(ImGuiMouseButton_Left);
        if (clicked) {
            if (tb.tool == TileTool::Eyedropper) {
                uint32_t hitLayerId = 0;
                const uint32_t picked = PickTileAcrossLayers(*tm, tileHoverX_, tileHoverY_,
                                                             &hitLayerId);
                if (picked != ecs::kNoTile) {
                    tb.selectedTile = picked;
                    if (hitLayerId != 0) ctx.SelectLayer(hitLayerId); // R3：切到命中层
                }
            } else if (paintValid && tb.tool == TileTool::Flood) {
                const uint32_t layerId = tmLayer->id;
                const std::vector<uint32_t> before = tmLayer->tiles;
                FloodFill(*tm, *tmLayer, tileHoverX_, tileHoverY_, paintTile);
                auto diff = DiffTiles(before, *tmLayer);
                if (!diff.empty()) ctx.PushTilemapUndo("瓦片洪水", layerId, std::move(diff));
            } else if (paintValid && tb.tool == TileTool::Rect) {
                tileBefore_ = tmLayer->tiles;
                tileLayerId_ = tmLayer->id;
                tileRect_ = true;
                tileRectX0_ = tileRectX1_ = tileHoverX_;
                tileRectY0_ = tileRectY1_ = tileHoverY_;
            } else if (paintValid) { // Brush / Erase
                tileBefore_ = tmLayer->tiles;
                tileLayerId_ = tmLayer->id;
                tileStroke_ = true;
                tileLastX_ = tileHoverX_;
                tileLastY_ = tileHoverY_;
                PaintCell(*tm, *tmLayer, tileLastX_, tileLastY_, paintTile);
            }
        }
        if (tileStroke_) {
            if (!down) {
                auto diff = DiffTiles(tileBefore_, *tmLayer);
                if (!diff.empty())
                    ctx.PushTilemapUndo(eraseTool ? "擦除瓦片" : "瓦片绘制", tileLayerId_,
                                        std::move(diff));
                tileStroke_ = false;
                tileBefore_.clear();
            } else if (tileHoverValid_ &&
                       (tileHoverX_ != tileLastX_ || tileHoverY_ != tileLastY_)) {
                PaintLine(*tm, *tmLayer, tileLastX_, tileLastY_, tileHoverX_, tileHoverY_,
                          paintTile);
                tileLastX_ = tileHoverX_;
                tileLastY_ = tileHoverY_;
            }
        }
        if (tileRect_) {
            if (tileHoverValid_) {
                tileRectX1_ = tileHoverX_;
                tileRectY1_ = tileHoverY_;
            }
            if (!down) {
                PaintRect(*tm, *tmLayer, tileRectX0_, tileRectY0_, tileRectX1_, tileRectY1_,
                          paintTile);
                auto diff = DiffTiles(tileBefore_, *tmLayer);
                if (!diff.empty())
                    ctx.PushTilemapUndo("瓦片矩形", tileLayerId_, std::move(diff));
                tileRect_ = false;
                tileBefore_.clear();
            }
        }
    } else if ((tileStroke_ || tileRect_) && !tileMode) {
        // 工具/面板中途关闭：笔刷已落格 = 按当前网格收一笔 Undo（不丢记录）；
        // 矩形尚未落笔 = 直接弃（无净变更）。防跨会话残留笔画态。
        if (tileStroke_ && tm) {
            ecs::TilemapLayer* strokeLayer =
                tileLayerId_ == 0 ? (tm ? tm->FirstLayer() : nullptr)
                                  : tm->LayerById(tileLayerId_);
            auto diff = strokeLayer ? DiffTiles(tileBefore_, *strokeLayer)
                                    : std::vector<TileCellChange>{};
            if (!diff.empty())
                ctx.PushTilemapUndo(eraseTool ? "擦除瓦片" : "瓦片绘制", tileLayerId_,
                                    std::move(diff));
        }
        tileStroke_ = false;
        tileRect_ = false;
        tileBefore_.clear();
    }
    if (dbgTrace_) // 逐帧视口矩形（smoke-drag 稳定性排查；仅注入帧区间开启）
        std::printf("[vp] f-rel=(%.0f,%.0f) vp=(%.0f,%.0f %.0fx%.0f) rt=%ux%u\n",
                    mouseRel.x, mouseRel.y, vpX_, vpY_, vpW_, vpH_, rtW_, rtH_);
    hoverAxis_ = AxisHint::None; // 每帧重拾（拖拽中锁定 dragAxis_）
    hoverKX_ = hoverKY_ = 0;
    if (!tileMode && drag_ == DragMode::None && canInteract &&
        ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        const Entity picked = vr.Pick(ctx, mouseWorld);
        AxisHint axis = AxisHint::None;
        DragMode forced = DragMode::None; // Select 模式的手柄命中直接定模式
        if (!ctx.Primary().IsNull() && app.Tool() == EditTool::Move) {
            Vec2 c, s;
            float rot = 0;
            if (vr.WorldBoundsOf(ctx, ctx.Primary(), c, s, rot))
                axis = HitTestMoveHandles(c, mouseWorld, cam); // 手柄命中 > 实体本体
            if (axis != AxisHint::None) forced = DragMode::Move;
        } else if (!ctx.Primary().IsNull() && app.Tool() == EditTool::Select &&
                   ctx.Selection().size() == 1) {
            // 8 向手柄仅在单选时激活（多选 = 移动/旋转合体框语义，不提供合拉）
            Vec2 c, s;
            float rot = 0;
            if (vr.WorldBoundsOf(ctx, ctx.Primary(), c, s, rot) &&
                HitTestSelectHandles(c, s, rot, mouseWorld, cam, resizeKX_, resizeKY_))
                forced = DragMode::Resize; // 8 向手柄：对侧锚定调整大小
        }
        if (!picked.IsNull() || forced != DragMode::None) {
            const Entity target = forced != DragMode::None ? ctx.Primary() : picked;
            dbgPress_++; // smoke-drag 诊断（拖拽失效分段定位）
            dbgHover_ = hovered;
            dbgCanInteract_ = canInteract;
            dbgPickedNull_ = 0;
            ctx.Select(target, io.KeyCtrl);
            if (ctx.IsSelected(target)) { // Ctrl 点已选项 = 取消选中 → 不 arm
                DragMode dm = forced;
                if (dm == DragMode::None) // 本体拖拽：Select/Move = 移动，其余按工具
                    dm = app.Tool() == EditTool::Rotate ? DragMode::Rotate
                         : app.Tool() == EditTool::Scale ? DragMode::Scale
                                                         : DragMode::Move;
                BeginGizmoDrag(app, target, mouseWorld,
                               axis != AxisHint::None ? axis : AxisHint::Free, dm);
            } else
                clickPending_ = false;
        } else {
            clickPending_ = true; // 空白按下：抬起时清选（Ctrl 除外）
        }
    }
    if (drag_ != DragMode::None) {
        const Vec2 d{mouseRel.x - dragScreenStart_.x, mouseRel.y - dragScreenStart_.y};
        if (!dragActive_ && Length(d) >= 4.0f) {
            dragActive_ = true; // D5 阈值：点 vs 拖
            dbgActiveEver_ = true;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            CancelGizmoDrag(app); // 恢复快照，不入 Undo
        } else if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            EndGizmoDrag(app, dragActive_); // 真拖过才入 Undo；纯点击 = 选择已生效
        } else if (dragActive_) {
            UpdateGizmoDrag(app, mouseWorld);
        }
    } else if (clickPending_ && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
        clickPending_ = false;
        if (canInteract && !io.KeyCtrl) ctx.ClearSelection();
    }
    // F 聚焦：不要求悬停 Scene 窗口（层级面板选中后直接按 F 即可——hover 门曾致
    // 相机甩飞后“选中还在却永远找不回”；文本输入中不抢键）
    if (!io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_F, false))
        FocusSelection(app, rtW, rtH);

    // ---- overlay 注入（Render 前；世界空间）----
    const float lineW = 1.2f / cam.zoom;
    if (app.GridVisible()) DrawGrid(vr, cam, rtW, rtH); // v4：像素吸附 + 主轴（纯视觉）
    // M9 批④：瓦片笔刷 hover 格 + 矩形预览（世界空间 overlay；只进 sceneRT）
    if (tileMode) {
        const float cell = (float)tm->cell;
        if (tileHoverValid_) {
            const Vec2 c{((float)tileHoverX_ + 0.5f) * cell,
                         ((float)tileHoverY_ + 0.5f) * cell};
            vr.PushOverlayRect(c, Vec2{cell, cell}, 0, kTileHoverColor, 1.2f / cam.zoom, 950);
        }
        if (tileRect_) {
            const int32_t rx0 = std::min(tileRectX0_, tileRectX1_);
            const int32_t ry0 = std::min(tileRectY0_, tileRectY1_);
            const int32_t rx1 = std::max(tileRectX0_, tileRectX1_);
            const int32_t ry1 = std::max(tileRectY0_, tileRectY1_);
            const Vec2 c{((float)rx0 + (float)(rx1 - rx0 + 1) * 0.5f) * cell,
                         ((float)ry0 + (float)(ry1 - ry0 + 1) * 0.5f) * cell};
            const Vec2 s{(float)(rx1 - rx0 + 1) * cell, (float)(ry1 - ry0 + 1) * cell};
            vr.PushOverlayRect(c, s, 0, kTileRectColor, 1.2f / cam.zoom, 949);
        }
    }
    // M9 批⑤（批④ 挂起项点亮）：流场箭头 overlay。优先用系统场（Play/编辑态
    // NavigationSystem 已建）；系统未建（编辑态无 FlowFollower = 早退）→ 按输入
    // 签名缓存的预览场（NavGoal/阻挡/地形变更才重建）。
    if (tb.showFlow && tm && tm->HasResolvedLayer()) {
        const ecs::NavField* nav = nullptr;
        if (!tm->nav.Empty() && tm->nav.w == tm->w && tm->nav.h == tm->h) {
            nav = &tm->nav;
        } else {
            ecs::NavInputs in = ecs::GatherNavInputs(ctx.ActiveScene(), *tm);
            const uint64_t sig = ecs::NavSignature(*tm, in);
            if (in.goals.empty()) {
                tb.navPreview = ecs::NavField{};
                tb.navPreviewSig = 0;
            } else if (tb.navPreview.Empty() || tb.navPreview.w != tm->w ||
                       tb.navPreview.h != tm->h || tb.navPreviewSig != sig) {
                ecs::BuildNavField(*tm, in, sig, tb.navPreview);
                tb.navPreviewSig = sig;
            }
            if (!tb.navPreview.Empty()) nav = &tb.navPreview;
        }
        if (nav && !nav->Empty()) DrawFlowArrows(vr, cam, *nav, (float)tm->cell);
    }
    for (Entity e : ctx.Selection())
        if (e != ctx.Primary()) {
            Vec2 c, s;
            float rot = 0;
            if (vr.WorldBoundsOf(ctx, e, c, s, rot)) {
                if (std::fabs(std::cos(rot)) > 0.999f)
                    PushOverlayRectSnapped(vr, cam, rtW, rtH, c, s, kSelColor, 1000);
                else
                    vr.PushOverlayRect(c, s, rot, kSelColor, lineW);
            }
        }
    { // 主选：选框 + Gizmo 手柄 + hover 轮廓（非拖拽时空白悬停实体亮边）
        Entity p = ctx.Primary();
        Vec2 c, s;
        float rot = 0;
        if (!p.IsNull() && vr.WorldBoundsOf(ctx, p, c, s, rot)) {
            if (std::fabs(std::cos(rot)) > 0.999f)
                PushOverlayRectSnapped(vr, cam, rtW, rtH, c, s, kPrimaryColor, 1000);
            else
                vr.PushOverlayRect(c, s, rot, kPrimaryColor, lineW * 1.5f);
            DrawGizmoHandles(app, vr, p, cam, c, s, rot); // Play 中也可编辑（落 Play 世界；Undo 侧已守卫）
        }
    }
    DrawLightGizmos(app, vr, cam); // M8 批②：选中灯的范围圈/楔形/blob 虚框
    if (!tileMode && drag_ == DragMode::None && canInteract && !ctx.Primary().IsNull()) {
        // 手柄 hover 高亮 + 光标（Move 轴：EW/NS；Select 8 向：NS/EW/NWSE/NESW；旋转：手型）
        Vec2 c, s;
        float rot = 0;
        if (vr.WorldBoundsOf(ctx, ctx.Primary(), c, s, rot)) {
            if (app.Tool() == EditTool::Move) {
                hoverAxis_ = HitTestMoveHandles(c, mouseWorld, cam);
                if (hoverAxis_ == AxisHint::X) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
                else if (hoverAxis_ == AxisHint::Y) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
                else if (hoverAxis_ == AxisHint::Free) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            } else if (app.Tool() == EditTool::Select && ctx.Selection().size() == 1 &&
                       HitTestSelectHandles(c, s, rot, mouseWorld, cam, hoverKX_, hoverKY_)) {
                if (hoverKX_ == 0) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
                else if (hoverKY_ == 0) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
                else if (hoverKX_ == hoverKY_)
                    ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNWSE);
                else ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNESW);
            }
        }
    }
    if (!tileMode && drag_ == DragMode::None && canInteract &&
        !app.Launch().benchScene) { // hover 轮廓（发现性根基；框选 M5 铺底）
        // --bench-scene：跳过 hover 拾取——Pick 是 O(实体数) 编辑器交互成本，
        // 与引擎容量门禁无关（50k 场实测占 ui 段 ~2ms，且随鼠标位置漂移）
        const Entity hoverEnt = vr.Pick(ctx, mouseWorld);
        if (!hoverEnt.IsNull() && !ctx.IsSelected(hoverEnt)) {
            Vec2 c, s;
            float rot = 0;
            if (vr.WorldBoundsOf(ctx, hoverEnt, c, s, rot)) {
                if (std::fabs(std::cos(rot)) > 0.999f)
                    PushOverlayRectSnapped(vr, cam, rtW, rtH, c, s, kHoverColor, 1000);
                else
                    vr.PushOverlayRect(c, s, rot, kHoverColor, lineW);
            }
        }
    }

    // 视口本体（UV：引擎 Y 向下与 ImGui 一致；0 号 RT）
    ImGui::Image(tex, avail, ImVec2(0, 0), ImVec2(1, 1));
    // 拖放落点不吃胶囊区域：工具条上松手 = 拒投（否则会在被盖住的画布位置建实体）
    if (!overPill && ImGui::BeginDragDropTarget()) { // 实体拖入视口 = 摘根（资产拖入 M4.4）
        if (const ImGuiPayload* pay = ImGui::AcceptDragDropPayload("LemonEntity")) {
            Entity dropped{};
            std::memcpy(&dropped, pay->Data, sizeof(dropped));
            // #93：与 Hierarchy 空白拖放同操作同轨——原仅 SetParent+dirty，同一
            // 摘根两个入口 Ctrl+Z 行为不一致
            const std::string before = ctx.SnapshotSceneJson();
            if (SceneSetParent(ctx.ActiveScene(), dropped, Entity::Null())) {
                ctx.MarkSceneDirty();
                if (!ctx.Playing()) ctx.PushStructuralUndo("摘根（视口拖放）", before);
            }
        }
        // 资产拖入（M4.4）：sprite = 光标处建实体；prefab = 光标处实例化
        if (const ImGuiPayload* pay = ImGui::AcceptDragDropPayload("LemonAsset")) {
            AssetDragPayload d{};
            std::memcpy(&d, pay->Data, sizeof(d));
            const std::string before = ctx.SnapshotSceneJson();
            Entity ne = Entity::Null();
            if (d.kind == 0)
                ne = ctx.CreateSpriteEntityFromAsset("Sprite", d.guid, mouseWorld);
            else if (d.kind == 1)
                ne = ctx.InstantiatePrefabAsset(d.guid, mouseWorld);
            if (!ne.IsNull()) {
                ctx.Select(ne, false);
                if (!ctx.Playing()) ctx.PushStructuralUndo("资产拖入视口", before);
            }
        }
        ImGui::EndDragDropTarget();
    }
    // M15 批⑥：画布叠字（状态胶囊 / 迷你轴向 / 笔刷提示）——基准 imagePos（画布左上屏幕坐标）
    DrawStatusPill(app, imagePos, avail);
    DrawMiniAxis(imagePos, avail);
    DrawBrushHint(tilePaletteVisible && paintTool && !ctx.Playing() && tm && tmLayer && tm->cell > 0,
                  imagePos, avail);
    DrawToolPill(app, avail.x); // 右上角悬浮工具胶囊（自定光标位，不接角标行）

    ImGui::EndChild();
    EndPanelWindow();
}

// ---- 悬浮工具胶囊（2026-11-25）----
// 选择/移动/旋转/四角缩放 ‖ 网格显示/吸附。原在全局工具栏左段（编辑器窗口左上），
// 从画布过去鼠标行程太远——迁到 Scene 画布右上角悬浮（Godot 4 2D 编辑器同构；通栏
// 横条方案弃用：6 个小按钮撑不满一行，还常驻占一行画布高度）。Q/W/E/R 不变，按钮
// ID / 文案 key 随迁。代价 = 遮住画布右上角一小块（平移画布可达）。
void SceneViewPanel::ToolPillRect(float canvasW, float& x, float& y, float& w, float& h) const {
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    const ImVec2 btn = ui::IconButtonSize();
    // 6 键 + 4 个组内间隔 + 组间加倍（分隔线位）= 6 个间隔
    w = kToolPillPad * 2.0f + btn.x * 6.0f + gap * 6.0f;
    h = kToolPillPad * 2.0f + btn.y;
    // 贴右上角；画布过窄则贴左缘、由父窗口裁剪（不隐藏——半露的按钮仍可点）
    x = std::max(kToolPillMargin, canvasW - w - kToolPillMargin);
    y = kToolPillMargin;
}

void SceneViewPanel::DrawToolPill(EditorApp& app, float canvasW) {
    using loc::tr;
    float mnX, mnY, w, h;
    ToolPillRect(canvasW, mnX, mnY, w, h);
    ImGui::SetCursorPos(ImVec2(mnX, mnY));
    // 胶囊壳：圆角 = 半高、控件底色微透 + 1px 边——在画布上浮起一层
    const ImVec4 bg(theme::kBgMid.x, theme::kBgMid.y, theme::kBgMid.z, 0.94f);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, h * 0.5f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(kToolPillPad, kToolPillPad));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, bg);
    ImGui::BeginChild("##svToolPill", ImVec2(w, h), ImGuiChildFlags_Borders,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    const ImVec2 wp = ImGui::GetWindowPos(), ws = ImGui::GetWindowSize();
    testhooks::Stash("scene.toolPill", wp, ImVec2(wp.x + ws.x, wp.y + ws.y));

    struct ToolBtn { IconKind icon; const char* id; const char* tipKey; const char* hook; EditTool tool; };
    static const ToolBtn kTools[] = {
        {IconKind::Cursor, "##toolSelect", "tool.select", "scene.tool.select", EditTool::Select},
        {IconKind::Move, "##toolMove", "tool.move", "scene.tool.move", EditTool::Move},
        {IconKind::Rotate, "##toolRotate", "tool.rotate", "scene.tool.rotate", EditTool::Rotate},
        {IconKind::Scale, "##toolScale", "tool.scale", "scene.tool.scale", EditTool::Scale}};
    bool first = true;
    for (const auto& t : kTools) {
        if (!first) ImGui::SameLine();
        first = false;
        if (ui::IconButton(app, t.icon, t.id, t.tool == app.Tool())) app.SetTool(t.tool);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr(t.tipKey));
        testhooks::Stash(t.hook, ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    }
    // 组间：间隔加倍，中线 1px 竖分隔
    ImGui::SameLine(0.0f, ImGui::GetStyle().ItemSpacing.x * 2.0f);
    const float sepX = (ImGui::GetItemRectMax().x + ImGui::GetCursorScreenPos().x) * 0.5f;
    const float btnY = ui::IconButtonSize().y;
    ImGui::GetWindowDrawList()->AddLine(
        ImVec2(sepX, wp.y + kToolPillPad + 2.0f), ImVec2(sepX, wp.y + kToolPillPad + btnY - 2.0f),
        ImGui::GetColorU32(ImGuiCol_Border));
    // 网格显示（纯视觉）与拖拽吸附（独立开关，默认关）——Godot/Unity 语义
    if (ui::IconButton(app, IconKind::Grid, "##gridVisible", app.GridVisible()))
        app.SetGridVisible(!app.GridVisible());
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("tool.grid"));
    testhooks::Stash("scene.tool.grid", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    ImGui::SameLine();
    if (ui::IconButton(app, IconKind::Magnet, "##snap", app.SnapEnabled()))
        app.SetSnapEnabled(!app.SnapEnabled());
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("tool.snap"));
    testhooks::Stash("scene.tool.snap", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());

    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
}

// ---- M15 批⑥：画布叠字（ADR-030 D6 / K7）——drawlist 屏幕坐标，不挪光标、不参与命中 ----
// 状态胶囊：13px 单键 vp.status_fmt（双空格即分段，不拆键）；出视野提示在胶囊正下方
void SceneViewPanel::DrawStatusPill(EditorApp& app, const ImVec2& origin, const ImVec2& canvas) {
    using lemon::editor::loc::tr;
    EditorContext& ctx = app.Ctx();
    ViewportRenderer& vr = app.Viewport();
    const Camera2D& cam = vr.SceneCam();
    char zoomBuf[16], cxBuf[16], cyBuf[16];
    std::snprintf(zoomBuf, sizeof(zoomBuf), "%.2f", cam.zoom);
    std::snprintf(cxBuf, sizeof(cxBuf), "%.0f", cam.center.x);
    std::snprintf(cyBuf, sizeof(cyBuf), "%.0f", cam.center.y);
    const std::string status = loc::trFmt("vp.status_fmt", {zoomBuf, cxBuf, cyBuf,
                                       std::to_string(vr.LastSceneVisible())});
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p0(origin.x + 8.0f, origin.y + 8.0f);
    ImVec2 p1;
    {
        av::SecondaryFontScope sfs;
        p1 = ImVec2(p0.x + ImGui::CalcTextSize(status.c_str()).x + 20.0f, p0.y + 24.0f);
        dl->AddRectFilled(p0, p1,
                          av::ColorOf(ImVec4(theme::kTitleBg.x, theme::kTitleBg.y,
                                              theme::kTitleBg.z, 0.94f)), 3.0f);
        dl->AddRect(p0, p1, av::ColorOf(theme::kBorder), 3.0f);
        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(p0.x + 10.0f, p0.y + 3.0f),
                    av::ColorOf(theme::kText), status.c_str());
        if (vr.LastSceneVisible() == 0 && !ctx.Primary().IsNull())
            av::DrawTextEllipsified(dl, p0.x, p1.y + 4.0f, tr("vp.offscreen_hint"),
                                    canvas.x - 16.0f, av::ColorOf(theme::kTextDim));
    }
    testhooks::Stash("scene.statusPill", p0, p1);
}

// 迷你轴向：X 向右（红）/ Y 向下（绿）——引擎 Y+ 即屏幕向下，与原型「Y 向上」相反是刻意的
void SceneViewPanel::DrawMiniAxis(const ImVec2& origin, const ImVec2& canvas) {
    using lemon::editor::loc::tr;
    if (canvas.x < 120.0f || canvas.y < 120.0f) return;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 o(origin.x + 24.0f, origin.y + canvas.y - 70.0f); // 原点（画布左下）
    const ImU32 colX = av::ColorOf(theme::kTextError), colY = av::ColorOf(theme::kTextOk);
    dl->AddLine(o, ImVec2(o.x + 28.0f, o.y), colX, 2.0f);
    dl->AddTriangleFilled(ImVec2(o.x + 36.0f, o.y), ImVec2(o.x + 28.0f, o.y - 4.0f),
                          ImVec2(o.x + 28.0f, o.y + 4.0f), colX);
    dl->AddLine(o, ImVec2(o.x, o.y + 28.0f), colY, 2.0f);
    dl->AddTriangleFilled(ImVec2(o.x, o.y + 36.0f), ImVec2(o.x - 4.0f, o.y + 28.0f),
                          ImVec2(o.x + 4.0f, o.y + 28.0f), colY);
    {
        av::SecondaryFontScope sfs;
        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(),
                    ImVec2(origin.x + 30.0f, origin.y + canvas.y - 27.0f),
                    av::ColorOf(theme::kTextDim), tr("vp.world_label"));
    }
    testhooks::Stash("scene.miniAxis", ImVec2(origin.x + 20.0f, o.y - 4.0f),
                     ImVec2(origin.x + 64.0f, o.y + 40.0f));
}

// 笔刷提示条（K7）：瓦片绘制态在画布底部居中；会压到左下迷你轴向时上移
void SceneViewPanel::DrawBrushHint(bool active, const ImVec2& origin, const ImVec2& canvas) {
    if (!active) return;
    using lemon::editor::loc::tr;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p0, p1;
    {
        av::SecondaryFontScope sfs;
        const char* txt = tr("tilemap.paint_hint");
        const float w = ImGui::CalcTextSize(txt).x + 24.0f;
        if (w > canvas.x - 16.0f) return; // 放不下不画
        const float y = (canvas.x - w) * 0.5f < 72.0f ? canvas.y - 104.0f : canvas.y - 38.0f;
        p0 = ImVec2(origin.x + (canvas.x - w) * 0.5f, origin.y + y);
        p1 = ImVec2(p0.x + w, p0.y + 26.0f);
        dl->AddRectFilled(p0, p1,
                          av::ColorOf(ImVec4(theme::kTitleBg.x, theme::kTitleBg.y,
                                              theme::kTitleBg.z, 0.95f)), 4.0f);
        dl->AddRect(p0, p1, av::ColorOf(theme::kBorder), 4.0f);
        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(p0.x + 12.0f, p0.y + 4.0f),
                    av::ColorOf(theme::kText), txt);
    }
    testhooks::Stash("scene.brushHint", p0, p1);
}

void SceneViewPanel::BeginGizmoDrag(EditorApp& app, Entity /*primary*/, Vec2 world,
                                    AxisHint axis, DragMode forced) {
    EditorContext& ctx = app.Ctx();
    dbgArmed_++; // smoke-drag 诊断
    dragStart_ = world;
    dragLast_ = world;
    dragTfs_.clear();
    for (Entity e : ctx.Selection()) {
        if (ctx.ActiveScene().Has<ecs::Transform2D>(e))
            dragTfs_.push_back({e, ctx.ActiveScene().Get<ecs::Transform2D>(e)});
    }
    pivot_ = ctx.Primary().IsNull() ? world : [&] {
        Vec2 c, s;
        float r = 0;
        return app.Viewport().WorldBoundsOf(ctx, ctx.Primary(), c, s, r) ? c : world;
    }();
    drag_ = forced != DragMode::None
              ? forced
              : app.Tool() == EditTool::Move ? DragMode::Move
            : app.Tool() == EditTool::Rotate ? DragMode::Rotate
            : app.Tool() == EditTool::Scale  ? DragMode::Scale
                                             : DragMode::Move; // Select 本体 = 移动
    dragAxis_ = drag_ == DragMode::Move ? axis : AxisHint::Free;
    dragActive_ = false;           // 4px 阈值内 = 点击语义（D5）
    dragScreenStart_ = lastMouseRel_;
    startAngle_ = std::atan2(world.y - pivot_.y, world.x - pivot_.x);
    startDist_ = Length(Vec2{world.x - pivot_.x, world.y - pivot_.y});
    if (drag_ == DragMode::Resize) { // 对侧手柄锚定数据（Godot 式 8 向调整）
        if (Entity p = ctx.Primary(); !p.IsNull()) {
            Vec2 c, s;
            float r = 0;
            if (app.Viewport().WorldBoundsOf(ctx, p, c, s, r)) {
                selHalf0_ = Vec2{s.x * 0.5f, s.y * 0.5f};
                selRot_ = r;
                // 对侧手柄世界点（锚定不动）：c + R(rot)·((−kx,−ky)∘半尺寸)
                {
                    const float acs = std::cos(r), asn = std::sin(r);
                    selAnchor_ =
                        c + Vec2{acs * (-resizeKX_) * selHalf0_.x - asn * (-resizeKY_) * selHalf0_.y,
                                 asn * (-resizeKX_) * selHalf0_.x + acs * (-resizeKY_) * selHalf0_.y};
                }
                // 世界缩放 = 本地缩放 ⊙ 父链缩放（Hierarchy TRS 复合语义）
                const ecs::Transform2D* tf = ctx.ActiveScene().TryGet<ecs::Transform2D>(p);
                Vec2 ws = tf ? Vec2{std::max(1e-3f, std::fabs(tf->scale.x)),
                                    std::max(1e-3f, std::fabs(tf->scale.y))}
                             : Vec2{1, 1};
                selHasPw_ = false;
                selPw_ = ecs::WorldTransform2D{};
                if (const ecs::Hierarchy* h = ctx.ActiveScene().TryGet<ecs::Hierarchy>(p);
                    h && !h->parent.IsNull() && ctx.ActiveScene().Alive(h->parent)) {
                    if (ecs::ComputeWorldTransform(ctx.ActiveScene(), h->parent, selPw_)) {
                        selHasPw_ = true;
                        ws.x *= std::max(1e-3f, std::fabs(selPw_.scale.x));
                        ws.y *= std::max(1e-3f, std::fabs(selPw_.scale.y));
                    }
                }
                selWorldScale0_ = ws;
                // 鼠标起点相对锚点的本地投影（比例跟随基准；arm 时 = 2×半宽）
                Vec2 d{world.x - selAnchor_.x, world.y - selAnchor_.y};
                const float cs = std::cos(r), sn = std::sin(r);
                selD0_ = Vec2{cs * d.x + sn * d.y, -sn * d.x + cs * d.y};
            }
        }
    }
}

void SceneViewPanel::UpdateGizmoDrag(EditorApp& app, Vec2 world) {
    EditorContext& ctx = app.Ctx();
    dbgUpdates_++; // smoke-drag 诊断
    // 吸附默认关（Godot/Unity 丝滑手感）；按住 Ctrl 拖拽 = 临时取反
    const bool snap = app.SnapEnabled() != ImGui::GetIO().KeyCtrl;
    if (drag_ == DragMode::Move) {
        Vec2 delta{world.x - dragStart_.x, world.y - dragStart_.y};
        if (dragAxis_ == AxisHint::X) delta.y = 0.0f;   // 轴约束：只动 x / 只动 y
        else if (dragAxis_ == AxisHint::Y) delta.x = 0.0f;
        for (auto& [e, start] : dragTfs_) {
            if (!ctx.ActiveScene().Alive(e)) continue;
            ecs::Scene& s = ctx.ActiveScene();
            ecs::Transform2D& tf = s.Get<ecs::Transform2D>(e);
            ecs::WorldTransform2D pw{}; // 默认单位（根：本地即世界）
            ParentWorldOf(s, e, pw);
            // 世界意图 = 起点世界位 + 世界增量；吸附在世界空间做（父子步长一致）；
            // 落本地经父 TRS 之逆（原直加本地 = 父带旋转/缩放时方向步长全错）
            Vec2 target = WorldOfLocal(pw, start.pos) + delta;
            if (snap) {
                target.x = SnapTo(target.x, kSnapPos);
                target.y = SnapTo(target.y, kSnapPos);
            }
            tf.pos = LocalOfWorld(pw, target);
        }
    } else if (drag_ == DragMode::Rotate) {
        float ang = std::atan2(world.y - pivot_.y, world.x - pivot_.x) - startAngle_;
        if (snap) ang = math::kTau * SnapTo(ang / math::kTau * 360.0f, kSnapRotDeg) / 360.0f;
        const float c = std::cos(ang), sn = std::sin(ang);
        for (auto& [e, start] : dragTfs_) {
            if (!ctx.ActiveScene().Alive(e)) continue;
            ecs::Scene& s = ctx.ActiveScene();
            ecs::Transform2D& tf = s.Get<ecs::Transform2D>(e);
            ecs::WorldTransform2D pw{};
            ParentWorldOf(s, e, pw);
            // 绕质心公转在世界系算（原拿本地 start.pos 与世界 pivot_ 混算）；
            // Δrot 在 2D TRS 下世界=本地（父旋转只是常量偏移），本地直接加
            const Vec2 wp = WorldOfLocal(pw, start.pos);
            const Vec2 rel{wp.x - pivot_.x, wp.y - pivot_.y};
            tf.pos = LocalOfWorld(pw, pivot_ + Vec2{c * rel.x - sn * rel.y,
                                                    sn * rel.x + c * rel.y});
            tf.rot = start.rot + ang;
        }
    } else if (drag_ == DragMode::Resize) {
        // Godot 式 8 向：对侧手柄锚定 + 比例跟随（arm 时鼠标=手柄 → f=1 不跳变，
        // 之后手柄 1:1 跟随鼠标）。缩放硬钳 [~0.01, 200]（下限 = 2 世界 px 半宽）：
        // 极缩放下 1pt = 数十世界 px，无钳制时连拖几次即乘到天文数字（实测 pos 4.3e7）。
        constexpr float kMaxScale = 200.0f;
        Vec2 d{world.x - selAnchor_.x, world.y - selAnchor_.y};
        const float cs = std::cos(selRot_), sn = std::sin(selRot_);
        d = Vec2{cs * d.x + sn * d.y, -sn * d.x + cs * d.y}; // R(−rot)
        float hx = selHalf0_.x, hy = selHalf0_.y;
        if (resizeKX_ != 0)
            hx = selHalf0_.x * (d.x * resizeKX_) / std::max(2.0f, selD0_.x * resizeKX_);
        if (resizeKY_ != 0)
            hy = selHalf0_.y * (d.y * resizeKY_) / std::max(2.0f, selD0_.y * resizeKY_);
        const Vec2 halfPerScale{selHalf0_.x / selWorldScale0_.x, selHalf0_.y / selWorldScale0_.y};
        hx = std::clamp(hx, 2.0f, kMaxScale * halfPerScale.x);
        hy = std::clamp(hy, 2.0f, kMaxScale * halfPerScale.y);
        if (snap) { // 8px 档（与平移吸附同格）
            hx = std::clamp(SnapTo(hx, kSnapPos), 2.0f, kMaxScale * halfPerScale.x);
            hy = std::clamp(SnapTo(hy, kSnapPos), 2.0f, kMaxScale * halfPerScale.y);
        }
        const Vec2 f{hx / selHalf0_.x, hy / selHalf0_.y};
        // 世界意图：中心 = 锚 + R(rot)·((kx,ky)∘新半尺寸)；再逆父链变换落本地
        // （子实体此前直接把世界值写进本地 pos —— 父链放大器，爆炸主因之一）
        const Vec2 halfNew{selHalf0_.x * f.x, selHalf0_.y * f.y};
        const Vec2 wc{selAnchor_.x + cs * resizeKX_ * halfNew.x - sn * resizeKY_ * halfNew.y,
                      selAnchor_.y + sn * resizeKX_ * halfNew.x + cs * resizeKY_ * halfNew.y};
        for (auto& [e, start] : dragTfs_) {
            if (!ctx.ActiveScene().Alive(e)) continue;
            ecs::Transform2D& tf = ctx.ActiveScene().Get<ecs::Transform2D>(e);
            if (selHasPw_) {
                const float pcs = std::cos(selPw_.rot), psn = std::sin(selPw_.rot);
                const float psx = std::max(1e-3f, std::fabs(selPw_.scale.x));
                const float psy = std::max(1e-3f, std::fabs(selPw_.scale.y));
                const Vec2 off{wc.x - selPw_.pos.x, wc.y - selPw_.pos.y};
                // lo = R(−pw.rot)(off)；local = lo ⊘ pw.scale（TRS 复合之逆）
                const Vec2 lo{pcs * off.x + psn * off.y, -psn * off.x + pcs * off.y};
                tf.pos = Vec2{selPw_.pos.x + (pcs * (lo.x / psx) - psn * (lo.y / psy)),
                              selPw_.pos.y + (psn * (lo.x / psx) + pcs * (lo.y / psy))};
            } else {
                tf.pos = wc;
            }
            tf.scale = Vec2{start.scale.x * f.x, start.scale.y * f.y};
        }
    } else if (drag_ == DragMode::Scale) {
        float dist = Length(Vec2{world.x - pivot_.x, world.y - pivot_.y});
        float f = startDist_ > 1.0f ? dist / startDist_ : 1.0f;
        if (snap) f = std::max(0.25f, SnapTo(f, 0.25f)); // 0.25 步进档
        for (auto& [e, start] : dragTfs_) {
            if (!ctx.ActiveScene().Alive(e)) continue;
            ecs::Scene& s = ctx.ActiveScene();
            ecs::Transform2D& tf = s.Get<ecs::Transform2D>(e);
            ecs::WorldTransform2D pw{};
            ParentWorldOf(s, e, pw);
            // 缩放跟随在世界系算后回本地（原本地 pos × 世界 pivot_ 混算）；
            // 世界缩放因子 f 经父链乘性传递 → 本地 scale 直接乘 f 即正确
            const Vec2 wp = WorldOfLocal(pw, start.pos);
            tf.pos = LocalOfWorld(pw, pivot_ + (wp - pivot_) * f);
            tf.scale = Vec2{start.scale.x * f, start.scale.y * f};
        }
    }
    ctx.MarkSceneDirty();
}

void SceneViewPanel::EndGizmoDrag(EditorApp& app, bool dragged) {
    EditorContext& ctx = app.Ctx();
    if (dragged) { // 属性轨：拖拽整段 = 一条记录/实体（before = 起点快照，§3.5 合并）
        auto& reg = ecs::ComponentRegistry::Instance();
        if (!ctx.Playing()) {
            const ecs::ComponentMeta* tfMeta = reg.Find("Transform2D");
            for (auto& [e, start] : dragTfs_) {
                const ecs::Meta* m = ctx.ActiveScene().TryGet<ecs::Meta>(e);
                if (!m || !m->guid || !tfMeta) continue;
                std::vector<uint8_t> before((const uint8_t*)&start,
                                            (const uint8_t*)&start + sizeof(start));
                ctx.PushPropertyUndo("Transform 拖拽", m->guid, tfMeta->id, std::move(before),
                                     ctx.SnapshotComponent(e, tfMeta->id));
            }
        }
    } // 纯点击（阈值内）= 选择已生效，无 Undo
    drag_ = DragMode::None;
    dragActive_ = false;
    dragTfs_.clear();
    clickPending_ = false;
}

void SceneViewPanel::CancelGizmoDrag(EditorApp& app) {
    // Esc：恢复起点快照（不入 Undo——世界回到拖拽前，无净变更）
    EditorContext& ctx = app.Ctx();
    for (auto& [e, start] : dragTfs_) {
        if (!ctx.ActiveScene().Alive(e)) continue;
        ctx.ActiveScene().Get<ecs::Transform2D>(e) = start;
    }
    drag_ = DragMode::None;
    dragActive_ = false;
    dragTfs_.clear();
    clickPending_ = false;
    // 批⑫ #30：置位删除——世界已恢复起点快照（零净变更），置 dirty = 纯误报
}

// v2 chase 测试口：滑行一步收敛（smoke-drag f68 断言终态 / f70 直写相机前清靶）
float SceneViewPanel::ZoomTargetForTest(EditorApp& app) const {
    return zoom_.active ? zoom_.Target() : app.Viewport().SceneCam().zoom;
}

void SceneViewPanel::FinishZoomChaseForTest(EditorApp& app) {
    if (!zoom_.active) return;
    Camera2D& cam = app.Viewport().SceneCam();
    cam.zoom = zoom_.Settle();
    cam.center = zoomAnchorWorld_ - zoomAnchorD_ / cam.zoom;
    cam.halfHeight = RefHalfHeight(app.Ctx()) / cam.zoom;
}

void SceneViewPanel::FocusSelection(EditorApp& app, uint32_t rtW, uint32_t rtH) {
    // F：选中集包围盒 → 视野 60% 覆盖（zoom = clamp(min(rtH*0.6/h, rtW*0.6/w))）；
    // 空选中 = 全部可绘制实体（迷路/甩飞后的“回家”键）
    EditorContext& ctx = app.Ctx();
    ViewportRenderer& vr = app.Viewport();
    Rect bounds{{1e30f, 1e30f}, {-1e30f, -1e30f}};
    bool any = false;
    auto acc = [&](Entity e) {
        Vec2 c, s;
        float rot = 0;
        if (!vr.WorldBoundsOf(ctx, e, c, s, rot)) return;
        any = true;
        bounds.min.x = std::min(bounds.min.x, c.x - s.x * 0.5f);
        bounds.min.y = std::min(bounds.min.y, c.y - s.y * 0.5f);
        bounds.max.x = std::max(bounds.max.x, c.x + s.x * 0.5f);
        bounds.max.y = std::max(bounds.max.y, c.y + s.y * 0.5f);
    };
    if (ctx.Selection().empty()) {
        for (auto [ent, tf, sr] :
             ctx.ActiveScene().View<ecs::Transform2D, ecs::SpriteRenderer>().each()) {
            (void)tf;
            (void)sr;
            acc(ecs::Scene::FromEntt(ent));
        }
    } else {
        for (Entity e : ctx.Selection()) acc(e);
    }
    if (!any) return;
    const float w = std::max(bounds.max.x - bounds.min.x, 32.0f);
    const float h = std::max(bounds.max.y - bounds.min.y, 32.0f);
    Camera2D& cam = vr.SceneCam();
    cam.center = (bounds.min + bounds.max) * 0.5f;
    // zoom 量纲 = 相对参考半高的缩小率（halfHeight=ref/zoom，视口高恒映射
    // 2×ref 世界单位），非真实 RT"像素/世界单位"——原公式用 rtH 像素算出后直接存
    // zoom = 偏大 rtH/2ref 倍（视口越高聚焦过度放大越狠；rtH=2ref 才碰巧正确）
    const float refHalf = RefHalfHeight(ctx);
    const float aspect = (float)rtW / (float)std::max(1u, rtH);
    float zoom = 0.6f * std::min(2.0f * refHalf / h,
                                 2.0f * refHalf * aspect / w);
    cam.zoom = std::clamp(zoom, WheelZoom::kMin, WheelZoom::kMax); // 连续量程界
    cam.halfHeight = refHalf / cam.zoom;
    zoom_.Cancel(); // F 直落目标态，滑行靶作废（Defold cancel-dolly 同语义）
}

void SceneViewPanel::DrawGrid(ViewportRenderer& vr, const Camera2D& cam, uint32_t rtW,
                              uint32_t rtH) {
    // 网格 v4（Godot 样式，手测反馈第二轮）：网格线吸附到 RT 像素中心且宽度恒等于
    // 1 个物理像素——任何缩放下等宽等距（v3 的 1/zoom 世界宽线在极缩放下半像素
    // 覆盖，α 网格几乎隐形 → "格子忽大忽小/忽有忽无"）。原点主轴 Godot 语义
    // X 红 / Y 绿，同宽不透明。
    const float aspect = (float)rtW / (float)rtH;
    const Rect v = cam.ViewRect(aspect);
    float minor = kGridSpacing;                 // 32px 基准
    while (minor * cam.zoom < 14.0f) minor *= 2.0f;  // 缩远：翻倍间距防过密
    while (minor * cam.zoom > 72.0f && minor > 4.0f) minor *= 0.5f; // 拉近：减半加密
    const float major = minor * 4.0f;
    const float wppx = (v.max.x - v.min.x) / (float)rtW; // 每物理像素的世界宽（等比）
    const uint32_t kAxisXRGBA = math::PackRGBA(255, 72, 64, 255);   // 原点 X 轴红
    const uint32_t kAxisYRGBA = math::PackRGBA(110, 210, 100, 255); // 原点 Y 轴绿
    auto vline = [&](float wx, uint32_t col) {
        const float sx = std::floor((wx - v.min.x) / wppx) + 0.5f; // 像素中心
        const float x = v.min.x + sx * wppx;
        vr.PushOverlayLine(Vec2{x, v.min.y}, Vec2{x, v.max.y}, col, wppx);
    };
    auto hline = [&](float wy, uint32_t col) {
        const float wppy = (v.max.y - v.min.y) / (float)rtH;
        const float sy = std::floor((wy - v.min.y) / wppy) + 0.5f;
        const float y = v.min.y + sy * wppy;
        vr.PushOverlayLine(Vec2{v.min.x, y}, Vec2{v.max.x, y}, col, wppy);
    };
    const float cap = 600.0f; // 线预算上限（极端缩远的护栏；自适应密度下正常远低于此）
    auto lineColor = [&](float coord) {
        if (std::fmod(std::fabs(coord), major) < minor * 0.25f) return kAxisColor; // major
        return kGridColor;                                            // minor（主轴见下方覆盖线）
    };
    uint32_t n = 0;
    for (float x = std::floor(v.min.x / minor) * minor; x <= v.max.x && n < cap;
         x += minor, ++n)
        vline(x, lineColor(x));
    for (float y = std::floor(v.min.y / minor) * minor; y <= v.max.y && n < cap;
         y += minor, ++n)
        hline(y, lineColor(y));
    // 原点主轴：Godot 语义 X 轴（y=0 横线）红 / Y 轴（x=0 竖线）绿；吸附后偏差 ≤ 0.5 像素
    hline(0.0f, kAxisXRGBA);
    vline(0.0f, kAxisYRGBA);
}

SceneViewPanel::AxisHint SceneViewPanel::HitTestMoveHandles(Vec2 c, Vec2 world,
                                                            const Camera2D& cam) const {
    // 屏幕常量命中带：轴段宽 7px、中心块 9px（世界尺寸 = px/zoom）
    const float px = 1.0f / cam.zoom;
    const float L = 44.0f * px;
    auto distToSeg = [](Vec2 p, Vec2 a, Vec2 b) {
        Vec2 d{b.x - a.x, b.y - a.y};
        float t = std::clamp(((p.x - a.x) * d.x + (p.y - a.y) * d.y) / (d.x * d.x + d.y * d.y),
                             0.0f, 1.0f);
        return Length(Vec2{a.x + d.x * t - p.x, a.y + d.y * t - p.y});
    };
    if (Length(Vec2{world.x - c.x, world.y - c.y}) < 9.0f * px) return AxisHint::Free;
    if (distToSeg(world, c, c + Vec2{L, 0}) < 7.0f * px) return AxisHint::X;
    if (distToSeg(world, c, c + Vec2{0, L}) < 7.0f * px) return AxisHint::Y;
    return AxisHint::None;
}

bool SceneViewPanel::HitTestSelectHandles(Vec2 c, Vec2 size, float rot, Vec2 world,
                                          const Camera2D& cam, int8_t& kx, int8_t& ky) const {
    // 8 向手柄（Godot 式）：4 角 + 4 边中点，屏幕常量 8px 半径
    const float px = 1.0f / cam.zoom;
    const Vec2 h{size.x * 0.5f, size.y * 0.5f};
    const float cs = std::cos(rot), sn = std::sin(rot);
    static constexpr int8_t kDirs[8][2] = {{1, 1},   {1, -1},  {-1, 1},  {-1, -1},
                                           {1, 0},   {-1, 0},  {0, 1},   {0, -1}};
    for (const auto& d : kDirs) {
        const Vec2 hp{c.x + cs * d[0] * h.x - sn * d[1] * h.y,
                      c.y + sn * d[0] * h.x + cs * d[1] * h.y};
        if (Length(Vec2{world.x - hp.x, world.y - hp.y}) < 8.0f * px) {
            kx = d[0];
            ky = d[1];
            return true;
        }
    }
    return false;
}

/// M9 批⑤：流场箭头 overlay（只进 sceneRT；格心 → 方向短线 + 箭头）。格数大时
/// 抽稀（>16k 格按步长隔格画），颜色按积分距离由亮到暗。
void DrawFlowArrows(ViewportRenderer& vr, const Camera2D& cam, const ecs::NavField& nav,
                    float cell) {
    if (nav.Empty() || cell <= 0.0f) return;
    const float px = 1.0f / cam.zoom;
    const float len = cell * 0.42f;
    const float w = 1.1f * px;
    uint32_t step = 1;
    while ((nav.w / step) * (nav.h / step) > 16384) ++step;
    for (uint32_t y = 0; y < nav.h; y += step) {
        for (uint32_t x = 0; x < nav.w; x += step) {
            const size_t idx = (size_t)y * nav.w + x;
            if (!nav.walkable[idx]) continue;
            const Vec2 d = nav.dir[idx];
            if (d == Vec2::Zero()) continue; // 目标格/不可达
            const uint32_t dist = nav.integration[idx];
            const uint8_t a = dist < 8 ? 235 : (dist < 32 ? 195 : 145);
            const uint32_t col = math::PackRGBA(110, 200, 255, a);
            const Vec2 c{((float)x + 0.5f) * cell, ((float)y + 0.5f) * cell};
            const Vec2 tail = c - d * (len * 0.45f);
            const Vec2 tip = c + d * (len * 0.55f);
            vr.PushOverlayLine(tail, tip, col, w, 900);
            const Vec2 perp{-d.y, d.x};
            vr.PushOverlayLine(tip - d * (7.0f * px) - perp * (4.0f * px), tip, col, w, 901);
            vr.PushOverlayLine(tip - d * (7.0f * px) + perp * (4.0f * px), tip, col, w, 901);
        }
    }
}

void SceneViewPanel::DrawGizmoHandles(EditorApp& app, ViewportRenderer& vr, ecs::Entity e,
                                      const Camera2D& cam, Vec2 c, Vec2 s, float rot) {
    const float px = 1.0f / cam.zoom;
    if (app.Tool() == EditTool::Move) {
        // M4.7c：Unity 语义轴箭头（X 红 / Y 绿）+ 箭头头部 + 中心块（自由拖）；
        // hover/drag 命中轴提亮（dragAxis_ 拖拽中锁定高亮，hoverAxis_ 平时）
        const AxisHint active = drag_ == DragMode::None ? hoverAxis_ : dragAxis_;
        const float len = 44.0f * px;
        auto arrow = [&](bool xAxis) {
            const bool hot = active == (xAxis ? AxisHint::X : AxisHint::Y);
            const uint32_t col = AxisColor(xAxis, hot);
            const float w = (hot ? 3.2f : 2.2f) * px;
            Vec2 dir = xAxis ? Vec2{1, 0} : Vec2{0, 1};
            vr.PushOverlayLine(c, c + dir * len, col, w, 900);
            // 箭头头（等腰三角两条边）
            Vec2 tip = c + dir * (len + 8.0f * px);
            Vec2 perp{xAxis ? Vec2{0, 1} : Vec2{1, 0}};
            vr.PushOverlayLine(tip - dir * 8.0f * px - perp * 5.0f * px, tip, col, w, 901);
            vr.PushOverlayLine(tip - dir * 8.0f * px + perp * 5.0f * px, tip, col, w, 901);
        };
        arrow(true);
        arrow(false);
        // M15 批⑥：中心块改空心方块（ADR-030 D6）。外沿与原实心块同占位（10px / Free 热 13px）、
        // 描边 2px——1× 冒烟 handle≥20 钉板要求描边至少 2px（1.2px 时混色后仅 16 px 计入）；
        // 原型为 8×8 / 1.2，此处按钉板取大，登记残差。命中半径不变
        const float half = (active == AxisHint::Free ? 6.5f : 5.0f) * px;
        const float lw = (active == AxisHint::Free ? 2.4f : 2.0f) * px;
        const Vec2 cA{c.x - half, c.y - half}, cB{c.x + half, c.y - half};
        const Vec2 cC{c.x + half, c.y + half}, cD{c.x - half, c.y + half};
        vr.PushOverlayLine(cA, cB, kHandleColor, lw, 902);
        vr.PushOverlayLine(cB, cC, kHandleColor, lw, 902);
        vr.PushOverlayLine(cC, cD, kHandleColor, lw, 902);
        vr.PushOverlayLine(cD, cA, kHandleColor, lw, 902);
    } else if (app.Tool() == EditTool::Select && app.Ctx().Selection().size() == 1) {
        // Godot 式 8 向手柄：白圈红点（4 角 + 4 边中点）；hover 放大（仅单选）
        const Vec2 h{s.x * 0.5f, s.y * 0.5f};
        const float cs = std::cos(rot), sn = std::sin(rot);
        static constexpr int8_t kDirs[8][2] = {{1, 1},   {1, -1},  {-1, 1},  {-1, -1},
                                               {1, 0},   {-1, 0},  {0, 1},   {0, -1}};
        const uint32_t kDotWhite = math::PackRGBA(245, 245, 245, 255);
        const uint32_t kDotRed = math::PackRGBA(235, 70, 60, 255);
        for (const auto& d : kDirs) {
            const bool hot = hoverKX_ == d[0] && hoverKY_ == d[1];
            const Vec2 hp{c.x + cs * d[0] * h.x - sn * d[1] * h.y,
                          c.y + sn * d[0] * h.x + cs * d[1] * h.y};
            vr.PushOverlayQuad(hp, Vec2{(hot ? 15.0f : 12.0f) * px, (hot ? 15.0f : 12.0f) * px},
                               rot, kDotWhite, 903);
            vr.PushOverlayQuad(hp, Vec2{(hot ? 10.0f : 8.0f) * px, (hot ? 10.0f : 8.0f) * px},
                               rot, kDotRed, 904);
        }
    } else if (app.Tool() == EditTool::Rotate) {
        // 圆环（32 段细线；拖拽中锁定高亮）
        const float r = std::max(s.x, s.y) * 0.5f + 18.0f * px;
        const bool hot = drag_ == DragMode::Rotate;
        const uint32_t col = hot ? math::PackRGBA(255, 240, 150, 255) : kHandleColor;
        Vec2 prev = c + Vec2{r, 0};
        for (int i = 1; i <= 32; ++i) {
            float a = (float)i / 32.0f * math::kTau;
            Vec2 cur = c + Vec2{std::cos(a) * r, std::sin(a) * r};
            vr.PushOverlayLine(prev, cur, col, hot ? 2.4f * px : 1.6f * px, 900);
            prev = cur;
        }
    } else { // Scale：四角手柄方块（角块命中走实体本体；块体拖拽中放大）
        const float cs = std::cos(rot), sn = std::sin(rot);
        const Vec2 h{s.x * 0.5f, s.y * 0.5f};
        const float hs = (drag_ == DragMode::Scale ? 15.0f : 12.0f) * px;
        const Vec2 corners[4] = {
            Vec2{c.x + cs * h.x - sn * h.y, c.y + sn * h.x + cs * h.y},
            Vec2{c.x + cs * h.x + sn * h.y, c.y + sn * h.x - cs * h.y},
            Vec2{c.x - cs * h.x + sn * h.y, c.y - sn * h.x + cs * h.y},
            Vec2{c.x - cs * h.x - sn * h.y, c.y - sn * h.x - cs * h.y}};
        for (Vec2 k : corners)
            vr.PushOverlayQuad(k, Vec2{hs, hs}, rot, kHandleColor, 901);
    }
    (void)e;
}

// --------------------------------------------------------- 灯 gizmo（M8 批②）--
void SceneViewPanel::DrawLightGizmos(EditorApp& app, ViewportRenderer& vr,
                                      const Camera2D& cam) {
    // ADR-019 M2 + 2026-10-11 拍板：Point/Spot 画 range 折线圈（32 段，旋转圈先例
    // 748-759）；Spot 加锥光楔形两边线（张角/朝向直观性，内角软边不画——楔形给外缘）；
    // Global 无 range 不画；BlobShadow2D 椭圆虚框（半轴 radius×aspect / radius、
    // offsetY 贴地偏移，隔段虚线）。SceneView 恒不渲光照（ADR-019 Non-goal——
    // gizmo 圈代替实时预览，开灯观感看 GameView）
    auto& ctx = app.Ctx();
    auto& s = ctx.ActiveScene();
    const float lineW = 1.6f / cam.zoom;
    for (Entity e : ctx.Selection()) {
        if (!s.Alive(e)) continue;
        const ecs::Transform2D* t = s.TryGet<ecs::Transform2D>(e);
        if (!t) continue;
        ecs::WorldTransform2D wt{};
        if (!ecs::ComputeWorldTransform(s, e, wt)) {
            wt.pos = t->pos;
            wt.rot = t->rot;
            wt.scale = t->scale;
        }
        if (const ecs::Light2D* lt = s.TryGet<ecs::Light2D>(e);
            lt && (lt->flags & ecs::kLightEnabled) &&
            lt->type != ecs::kLightTypeGlobal) {
            const float r = lt->range;
            Vec2 prev = wt.pos + Vec2{r, 0};
            for (int i = 1; i <= 32; ++i) {
                const float a = (float)i / 32.0f * math::kTau;
                const Vec2 cur = wt.pos + Vec2{std::cos(a) * r, std::sin(a) * r};
                vr.PushOverlayLine(prev, cur, kLightGizmoColor, lineW, 905);
                prev = cur;
            }
            if (lt->type == ecs::kLightTypeSpot) {
                const float half = lt->angle * 0.5f;
                for (int side = -1; side <= 1; side += 2) {
                    const float a = wt.rot + (float)side * half;
                    vr.PushOverlayLine(wt.pos,
                                       wt.pos + Vec2{std::cos(a) * r, std::sin(a) * r},
                                       kLightGizmoColor, lineW, 906);
                }
            }
        }
        // review 2026-11-02 F24：opacity≤0 = 渲染侧不存在（批③「blob opacity=0=关」）
        // ——虚框同判（Light2D gizmo 滤启用位的同款口径，防关掉的 blob 留虚框误导）
        if (const ecs::BlobShadow2D* bs = s.TryGet<ecs::BlobShadow2D>(e);
            bs && bs->opacity > 0.0f) {
            const Vec2 c{wt.pos.x, wt.pos.y + bs->offsetY};
            const float ax = bs->radius * bs->aspect, ay = bs->radius;
            Vec2 prev = c + Vec2{ax, 0};
            for (int i = 1; i <= 32; ++i) {
                const float a = (float)i / 32.0f * math::kTau;
                const Vec2 cur = c + Vec2{std::cos(a) * ax, std::sin(a) * ay};
                if (i % 3 != 0) vr.PushOverlayLine(prev, cur, kBlobGizmoColor, lineW, 907);
                prev = cur;
            }
        }
    }
}

// -------------------------------------------------------------- GameView --
void GameViewPanel::OnGui(EditorApp& app) {
    using lemon::editor::loc::tr;
    using lemon::editor::loc::trFmt;
    // 标题 = 本地化显示名 + ###稳定 ID（窗口身份/停靠/ini 持久化不随语言变）
    if (!BeginPanelWindow(app, Name(),
                          ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar |
                              ImGuiWindowFlags_NoScrollWithMouse))
        return;
    ViewportRenderer& vr = app.Viewport();
    // M15 批⑥（D5）：工具条单行——比例下拉 / 显示比例 / 分辨率 … Play 提示 / Ui 预览胶囊。
    // 比例下拉的 ID / 选项 / tooltip 不变；Ui 预览开关语义不变（Play 中挂起），只换呈现。
    // M13 批②（ADR-028 D7）：有项目 viewport 配置时首项 =「Project (W×H)」并默认选中
    //（开/换项目 → 回 Project）；无配置 = 四项旧表 + 16:9 旧默认（2026-12-01 check-in
    //「老项目零变化」——ADR-028 D7「Free（旧行为）」括注经实施注记订正）。
    EditorContext& ctx = app.Ctx();
    const renderer::ViewportSettings& vp = ctx.ProjectViewport();
    if (vp.hasViewport) {
        if (vp.width != vpSeenW_ || vp.height != vpSeenH_) {
            aspectProject_ = true;
            vpSeenW_ = vp.width;
            vpSeenH_ = vp.height;
        }
    } else {
        vpSeenW_ = vpSeenH_ = 0;
        aspectProject_ = false;
    }
    const char* aspects[] = {tr("vp.aspect_free"), "16:9", "4:3", "1:1"};
    const bool uiPrev = app.GameViewUiPreview();
    const char* uiLabel = tr("vp.ui_preview");
    const char* canvasHint = tr("vp.play_canvas_hint");
    float pillW = 0.0f, hintW = 0.0f;
    {
        av::SecondaryFontScope sfs;
        pillW = 10.0f + 6.0f + 8.0f + ImGui::CalcTextSize(uiLabel).x + 10.0f;
        hintW = ImGui::CalcTextSize(canvasHint).x;
    }
    av::BeginBar(36.0f, true);
    const float barX0 = ImGui::GetCursorPosX();
    const float barRight = barX0 + ImGui::GetContentRegionAvail().x;
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const ImVec2 barP0 = ImGui::GetCursorScreenPos();
    const float pillX = barRight - pillW;
    const float hintX = pillX - spacing - hintW;
    // 1) 比例下拉（M13 批②：有配置时 0 = Project (W×H)，其后四项旧表）
    ImGui::SetNextItemWidth(96.0f);
    if (vp.hasViewport) {
        const std::string projectLabel =
            trFmt("vp.aspect_project_fmt", {std::to_string(vp.width), std::to_string(vp.height)});
        const char* items5[5] = {projectLabel.c_str(), aspects[0], aspects[1], aspects[2],
                                 aspects[3]};
        int comboIdx = aspectProject_ ? 0 : aspectIdx_ + 1;
        if (ImGui::Combo("##aspect", &comboIdx, items5, 5)) {
            if (comboIdx == 0) {
                aspectProject_ = true;
            } else {
                aspectProject_ = false;
                aspectIdx_ = comboIdx - 1;
            }
        }
    } else {
        ImGui::Combo("##aspect", &aspectIdx_, aspects, 4);
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("vp.aspect_tooltip"));
    testhooks::Stash("gv.aspect", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    // 2) 「显示比例」+ 分辨率（上一帧画布点尺寸；首帧为 0 不画）
    ImGui::SameLine();
    {
        av::SecondaryFontScope sfs;
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 2.0f); // 13px 行在 26 行内居中
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%s", tr("vp.scale_label"));
    }
    if (gvW_ > 0 && gvH_ > 0) {
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::Text("%u×%u", gvW_, gvH_);
    }
    // 3) 右对齐的 Play 提示（放不下就不画）
    if (hintX >= ImGui::GetItemRectMax().x + spacing) {
        ImGui::SameLine();
        ImGui::SetCursorPosX(hintX);
        av::SecondaryFontScope sfs;
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 2.0f);
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%s", canvasHint);
    }
    // 4) Ui 预览胶囊开关（高 24，在 26 行内居中）
    ImGui::SameLine();
    ImGui::SetCursorPosX(pillX);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 1.0f);
    ImGui::PushID("uipreview");
    const ImVec2 pp = ImGui::GetCursorScreenPos();
    if (ImGui::InvisibleButton("##toggle", ImVec2(pillW, 24.0f))) app.SetGameViewUiPreview(!uiPrev);
    const bool pillHover = ImGui::IsItemHovered();
    testhooks::Stash("gv.ui_preview", ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), pillHover);
    ImGui::PopID();
    if (pillHover) ImGui::SetTooltip("%s", tr("vp.ui_preview_tooltip"));
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 p1(pp.x + pillW, pp.y + 24.0f);
        dl->AddRectFilled(pp, p1, av::ColorOf(uiPrev ? theme::kAccentDim : theme::kBgMid), 3.0f);
        dl->AddRect(pp, p1, av::ColorOf(uiPrev ? theme::kAccent : theme::kBorder), 3.0f);
        dl->AddCircleFilled(ImVec2(pp.x + 13.0f, pp.y + 12.0f), 3.0f,
                            av::ColorOf(uiPrev ? theme::kAccent : theme::kTextDim));
        av::SecondaryFontScope sfs;
        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(pp.x + 24.0f, pp.y + 3.0f),
                    av::ColorOf(uiPrev ? theme::kTextBright : theme::kText), uiLabel);
    }
    testhooks::Stash("gv.toolbar", barP0, ImGui::GetItemRectMax());
    av::EndBar();
    ImGui::BeginChild("gv", ImVec2(0, 0), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    app.SetGameViewCanvas(0, 0, 0, 0, 0, 0, false); // 先失效，可用时下方覆写
    if (avail.x >= 16 && avail.y >= 16) {
        const float dpi = app.Ui().DisplayScale();
        // 先算 letterbox 显示矩形，RT 按**显示矩形**的像素尺寸建 → 1:1 呈现。
        // （2026-09-21 手测第九轮修复：曾 RT=整面板尺寸 + Image 压进 16:9 矩形，
        // 相机每帧亚像素移动 = 整幅画面逐帧重采样 = 「全屏抖动/不平顺」+ 比例畸变）
        float imgW = avail.x, imgH = avail.y;
        float gameAspect = 0.0f; // 0 = Free 铺满
        if (aspectProject_ && vp.hasViewport) {
            gameAspect = (float)vp.width / (float)vp.height; // M13 批②：设计比 letterbox
        } else if (aspectIdx_ != 0) {
            static const float kRatio[] = {0.0f, 16.0f / 9.0f, 4.0f / 3.0f, 1.0f};
            gameAspect = kRatio[aspectIdx_];
        }
        if (gameAspect > 0.0f) { // letterbox 居中
            if (imgW / imgH > gameAspect) imgW = imgH * gameAspect;
            else imgH = imgW / gameAspect;
        }
        gvW_ = (uint32_t)(imgW + 0.5f); gvH_ = (uint32_t)(imgH + 0.5f); // M15 批⑥：供下一帧工具条 / 角标读数
        void* tex = vr.EnsureRenderTarget(1, (uint32_t)(imgW * dpi),
                                          (uint32_t)(imgH * dpi), "gameRT");
        // 批③c（M7）：画布矩形上报（真实 RT 尺寸——EnsureRenderTarget 可能钳位）
        const uint32_t gvRtW = vr.RenderTargetWidth(1), gvRtH = vr.RenderTargetHeight(1);
        Camera2D& cam = vr.GameCam();
        cam.halfHeight = RefHalfHeight(ctx) / cam.zoom;
        const ImVec2 off((avail.x - imgW) * 0.5f, (avail.y - imgH) * 0.5f);
        ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + off.x, ImGui::GetCursorPosY() + off.y));
        // 批③c（M7）：Image 紧前的光标位 = 画布左上（ImGui 屏幕点 = 窗口点）；
        // 悬停取 Image 后的 IsItemHovered（浮窗遮挡 = false；全局 WantCaptureMouse
        // 在 Game 窗口上恒真，不可作门）
        const ImVec2 gvMin = ImGui::GetCursorScreenPos();
        ImGui::Image(tex, ImVec2(imgW, imgH), ImVec2(0, 0), ImVec2(1, 1));
        app.SetGameViewCanvas(gvMin.x, gvMin.y, imgW, imgH, gvRtW, gvRtH,
                              ImGui::IsItemHovered());
        // §3.6 门控：聚焦（且悬停）时键鼠进 Play World；失焦不进
        app.SetGameViewFocused(ImGui::IsWindowFocused() && ImGui::IsWindowHovered());
        if (app.Ctx().Playing()) {
            // M5 批①：Game RT UI 数据桥——C# Lemon.Ui.Set 写 World.RtUi 定长槽，
            // Play 时叠画在游戏画面左上角；frac≥0 附进度条；M5 批④：color 非 0 时
            // 文本与进度条着色（ABGR）。M10 批⑤（ADR-023 D8）：本叠画 = 数据桥
            // 兼容层的过渡呈现面（卡片直画已退役——卡片/对话框归 RmlUi 文档线）。
            const lemon::ecs::RtUiChannel& rt = app.Ctx().ActiveWorld().RtUi();
            for (uint32_t i = 0; i < rt.Count(); ++i) {
                const lemon::ecs::RtUiSlot& slot = rt.At(i);
                ImGui::SetCursorPos(ImVec2(off.x + 10.0f, off.y + 26.0f + i * 24.0f));
                const bool colored = slot.color != 0;
                if (colored) ImGui::PushStyleColor(ImGuiCol_Text, slot.color);
                ImGui::TextUnformatted(slot.text);
                if (colored) ImGui::PopStyleColor();
                if (slot.frac >= 0.0f) {
                    ImGui::SameLine();
                    if (colored) ImGui::PushStyleColor(ImGuiCol_PlotHistogram, slot.color);
                    ImGui::ProgressBar(slot.frac, ImVec2(120.0f, 10.0f), "");
                    if (colored) ImGui::PopStyleColor();
                }
            }
        }
        // M15 批⑥（D6）：画布叠字——以 gvMin 为基准、drawlist 屏幕坐标；不挪光标，
        // 上方 RtUi 叠画（走 SetCursorPos）的位置不受影响
        {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const bool playing = app.Ctx().Playing();
            av::SecondaryFontScope sfs;
            ImFont* font = ImGui::GetFont();
            const float fs = ImGui::GetFontSize();
            // Play 提示：图像左上 (10, 4)，文案逻辑不变
            if (playing)
                av::DrawTextEllipsified(dl, gvMin.x + 10.0f, gvMin.y + 4.0f,
                                        ImGui::IsWindowFocused() && ImGui::IsWindowHovered()
                                            ? tr("vp.input_routed")
                                            : tr("vp.click_to_focus"),
                                        imgW - 20.0f, av::ColorOf(theme::kTextDim));
            // 右上 chip：Play 中 / Ui 预览态（accent 描边与文字）
            const char* chip = playing ? tr("vp.playing_chip")
                              : (app.GameViewUiPreview() ? tr("vp.ui_preview_chip") : nullptr);
            if (chip) {
                const float cw = ImGui::CalcTextSize(chip).x + 20.0f;
                if (imgW >= cw + 16.0f) {
                    const ImVec2 c0(gvMin.x + imgW - cw - 8.0f, gvMin.y + 8.0f);
                    const ImVec2 c1(c0.x + cw, c0.y + 24.0f);
                    const ImU32 accent = av::ColorOf(theme::kAccent);
                    dl->AddRectFilled(c0, c1,
                                      av::ColorOf(ImVec4(theme::kTitleBg.x, theme::kTitleBg.y,
                                                          theme::kTitleBg.z, 0.94f)), 3.0f);
                    dl->AddRect(c0, c1, accent, 3.0f);
                    dl->AddText(font, fs, ImVec2(c0.x + 10.0f, c0.y + 3.0f), accent, chip);
                    testhooks::Stash("gv.chip", c0, c1);
                }
            }
            // 右下角标：宽×高 · 比例
            {
                static const char* const kAspectName[] = {"", "16:9", "4:3", "1:1"};
                std::string aspectBuf;
                const char* aspectName;
                if (aspectProject_ && vp.hasViewport) { // M13 批②：Project 项显示设计分辨率
                    aspectBuf = trFmt("vp.aspect_project_fmt",
                                      {std::to_string(vp.width), std::to_string(vp.height)});
                    aspectName = aspectBuf.c_str();
                } else {
                    aspectName = aspectIdx_ == 0 ? tr("vp.aspect_free") : kAspectName[aspectIdx_];
                }
                char buf[64];
                std::snprintf(buf, sizeof(buf), "%u×%u · %s", gvW_, gvH_, aspectName);
                const float tw = ImGui::CalcTextSize(buf).x;
                const ImVec2 b0(gvMin.x + imgW - tw - 14.0f, gvMin.y + imgH - fs - 6.0f);
                av::DrawTextEllipsified(dl, b0.x, b0.y, buf, tw + 8.0f,
                                        av::ColorOf(theme::kTextDim));
                testhooks::Stash("gv.cornerBadge", b0,
                                 ImVec2(gvMin.x + imgW - 6.0f, gvMin.y + imgH - 6.0f));
            }
        }
    }
    ImGui::EndChild();
    EndPanelWindow();
}

} // namespace lemon::editor
