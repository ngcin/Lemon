// Lemon 引擎 — 流场（FlowField）纯逻辑（M9 批⑤ T3；ADR-021 D2/D4/S3）
// 分工：NavigationSystem（Systems.cpp）管触发/摊销/并行采样写 Velocity；本模块
// 提供无世界依赖的建场/采样/签名原语——编辑器 overlay 预览与单测同源消费。
// 语义定案见 docs/Plans/M9/2026-11-09-b5-flowfield.md §3（D-⑤a–c）。
//   * 建场 = 多源 4 邻 BFS 积分场（u32 无饱和 / UINT32_MAX 不可达）；
//   * 方向 = 四邻最小积分（固定邻域序 N/E/S/W 平局取先；目标格零向量）；
//   * 采样 = 双线性；越界/非行走格权重排除（墙边不指穿墙，D-⑤c）。
//   * 输入集合由签名/建场内部归一化，池序无关不依赖调用方（review 2026-11-10）。
#pragma once

#include <cstdint>
#include <vector>

#include "Core/Math.h"
#include "ECS/Tilemap.h"

namespace lemon::ecs {

class Scene;

/// 流场输入（NavGoal/NavBlocker 的 Transform 所在格）。**不要求有序/去重**：
/// NavSignature 与 BuildNavField 内部归一化，签名与实体池序/收集序无关由函数承载。
struct NavInputs {
    std::vector<uint32_t> goals;
    std::vector<uint32_t> blockers;
};

/// 收集场景流场输入：NavGoal/NavBlocker + Transform2D → 格 idx（图外丢弃）
NavInputs GatherNavInputs(Scene& scene, const TilemapData& tm);

/// 输入签名（FNV64：w/h/collisionEpoch/目标格/阻挡格）。地形内容变更 = 合并
/// 碰撞面代数变化（ResolveTilemap 与落笔事务/Undo 在真变时 bump）——全场逐字节
/// 哈希太贵，代数即够。乱序/重复输入先归一化再入流；正常路径（已排序）零分配、
/// mix 序列逐位不变。
uint64_t NavSignature(const TilemapData& tm, const NavInputs& in);

/// 重建场（多源 4 邻 BFS；写入 tm.nav，保留 epoch/rebuilds 累计并 +1）
void BuildNavField(TilemapData& tm, const NavInputs& in, uint64_t sig);

/// 重建场到任意 NavField（编辑器预览场用——不触碰 tm.nav；语义同上）
void BuildNavField(const TilemapData& tm, const NavInputs& in, uint64_t sig,
                   NavField& out);

/// 双线性采样：世界点 → 四邻格方向加权（格心对齐；非行走/越界格权重排除；
/// 四格全排除 = 零向量）。返回单位方向（无方向 = 零向量）。
Vec2 SampleNavField(const NavField& field, float cell, Vec2 worldPos);

/// 世界点 → 格 idx（图外 false；cell=0/负坐标 false）
bool NavCellOf(const TilemapData& tm, Vec2 worldPos, uint32_t& outIdx);

} // namespace lemon::ecs
