// Lemon 编辑器 — 瓦片笔刷纯逻辑（M9 批④ T4；D-④d/e；M12 批③ 多层化）
// 无 ImGui/无窗口（editor-core）：面板选工具、SceneView 把鼠标格坐标喂进来，
// 落笔语义 = 批③ AutotilePaintTile（写格 + 3×3 重算 + 合并 walkable/chunk 同步）。
// 多层：API 显式带 TilemapLayer&（活动层来源 = 批⑤ 图层选中/图层条）。
// 笔画 Undo = 起笔全网格快照 → 收笔 DiffTiles（净变化格）→ PushTilemapUndo(layerId)；
// 撤销/重做由 ApplyTileChanges 精确回写（不走 3×3 收敛，保证逐位还原）。
#pragma once

#include <cstdint>
#include <vector>

#include "ECS/Tilemap.h"

namespace lemon::editor {

/// 五件工具（D6；Select = 不落笔，SceneView 保持既有拾取/Gizmo 语义）
enum class TileTool : uint8_t { Select = 0, Brush, Rect, Flood, Eyedropper, Erase };

/// 跨面板共享编辑态（TilePalette 写；SceneView 读）。paletteFrame = 面板最近
/// 绘制帧（ImGui::GetFrameCount()；-1 = 从未绘制）——SceneView 注册序在前，
/// 不能用"本帧置位"判可见性（D-④c 帧戳）。
struct TileBrushState {
    TileTool tool = TileTool::Select;
    uint32_t selectedTile = 0;
    uint64_t tilesetGuid = 0; // 双击 .tileset 的目标（场景无图时作新建默认）
    int paletteFrame = -1;
    // M9 批⑤：流场箭头 overlay（面板开关；SceneView 消费）。系统场不可用
    //（编辑态无 FlowFollower 时 NavigationSystem 早退）时用签名缓存的预览场。
    bool showFlow = false;
    ecs::NavField navPreview;
    uint64_t navPreviewSig = 0;
};

/// 单格前后值（idx = y*w+x 行主序；Undo 记录原料）
struct TileCellChange {
    uint32_t idx = 0;
    uint32_t before = 0;
    uint32_t after = 0;
};

struct TilePaintResult {
    uint32_t writes = 0;  // 实际进入落笔的格数（含同值 no-op）
    uint32_t changed = 0; // 批③ 净变化计数聚合（诊断/测试用）
};

/// 落笔前置闸：层已解析 + 网格/合并行走性/chunk 代数成形 + tileSolid/tileGroups 可用
bool TilemapPaintReady(const ecs::TilemapData& tm, const ecs::TilemapLayer& layer);

/// 单格：越界/瓦号越域/未就绪 = no-op；自动瓦组瓦逐格走批③ 3×3 重算。
/// tile == kNoTile = 擦除为未画（哨兵；批⑤ 编辑器落点）。
TilePaintResult PaintCell(ecs::TilemapData& tm, ecs::TilemapLayer& layer, int32_t x,
                          int32_t y, uint32_t tile);

/// Bresenham 直线（含端点；拖拽相邻帧之间防丢格；图外点跳过不截断）
TilePaintResult PaintLine(ecs::TilemapData& tm, ecs::TilemapLayer& layer, int32_t x0,
                          int32_t y0, int32_t x1, int32_t y1, uint32_t tile);

/// 闭区间矩形（反向拖自动归一；越界裁剪）
TilePaintResult PaintRect(ecs::TilemapData& tm, ecs::TilemapLayer& layer, int32_t x0,
                          int32_t y0, int32_t x1, int32_t y1, uint32_t tile);

/// 4 邻域洪水：只替换与点击格当前瓦值相同的连通格；目标相同 = no-op
TilePaintResult FloodFill(ecs::TilemapData& tm, ecs::TilemapLayer& layer, int32_t x,
                          int32_t y, uint32_t tile);

/// 取色：图内 = 格瓦号；图外/网格未成形 = kNoTile
uint32_t PickTile(const ecs::TilemapData& tm, const ecs::TilemapLayer& layer, int32_t x,
                  int32_t y);

/// 跨层取色（ADR-027 D10 R3）：数组序自上而下，跳过停用/未解析层，命中首个非
/// 哨兵格；返回瓦号并写 hitLayerId（未命中/图外 = kNoTile / 0）
uint32_t PickTileAcrossLayers(const ecs::TilemapData& tm, int32_t x, int32_t y,
                              uint32_t* hitLayerId);

/// 全网格差分（before 尺寸不符 = 空集）；结果按 idx 升序
std::vector<TileCellChange> DiffTiles(const std::vector<uint32_t>& before,
                                      const ecs::TilemapLayer& layer);

/// 精确回写变更集（undo ? before : after）→ 合并 walkable 重导 → 受影响 chunk 升序
/// bump（任意多 chunk）。返回实际变化格数；层网格尺寸不符 = 0（调用方守卫）。
uint32_t ApplyTileChanges(ecs::TilemapData& tm, ecs::TilemapLayer& layer,
                          const std::vector<TileCellChange>& changes, bool undo);

} // namespace lemon::editor
