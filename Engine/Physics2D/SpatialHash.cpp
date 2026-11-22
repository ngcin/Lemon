// Lemon 引擎 — 空间哈希实现
#include "Physics2D/SpatialHash.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "Components/CoreComponents.h"
#include "Core/JobSystem.h"
#include "ECS/Scene.h"

namespace lemon::physics2d {

using ecs::Entity;
using ecs::Scene;
using ecs::Transform2D;

namespace {

// M8.5 #8：cell 换算钳位单源——L11 只查 isfinite 不够，有限但 |coord·invCell_|
// ≥ 2^31 的 float→int 仍是 UB（主流 ABI 饱和为 INT32_MIN，±大坐标实体被折进
// 同一垃圾 cell，查询报数万亿像素外实体；查询循环跨度可达 2^31 次）。钳域
// ±(1<<20) 格 = 64px cell 下 ±6.7e7px，远超任何 2D 场景——越界即坏数据
//（脚本写 Transform/手改场景档），与 team/layer 越界同档防线。NaN 亦在此被拒
//（NaN 比较恒 false），L11 非有限剪除由此一并覆盖。
constexpr double kCellClamp = 1048576.0; // 1 << 20 格
bool CellOf(float v, float invCell, int32_t& out) {
    const double c = std::floor((double)v * (double)invCell);
    if (!(c >= -kCellClamp && c <= kCellClamp)) return false;
    out = (int32_t)c;
    return true;
}

} // namespace

void SpatialHash::Rebuild(Scene& scene, JobSystem* jobs) {
    items_.clear();

    // 收集（Transform2D 池遍历；push_back 均摊零分配——容量只增）。
    // 内联过滤位同遍快照自 Meta（方案 A）：查询拒绝路径免逐候选 Meta 取
    auto& pool = scene.Pool<Transform2D>();
    entt::registry& reg = scene.Registry();
    const uint32_t n = (uint32_t)pool.size();
    items_.reserve(n);

    constexpr uint64_t kSkipKey = ~uint64_t{0}; // 坏坐标哨兵（排序沉底后剥离）

    // 并行路径（2026-11-22 五万场 profile 触发，原注释预留位兑现）：收集/分块
    // 排序并行 + 串行成对归并。确定性论证：排序键 (cellKey, ent) 全唯一 → 最终
    // 序由比较器全序唯一决定，与分块边界/归并趟数无关；cell 内 ent 升序命中序
    // 与串行版逐位同构（金回放零漂移）。池密序（data()）= view 迭代序，收集免
    // 主线程预扫。
    if (jobs && jobs->ThreadCount() > 1 && n >= kParallelMin) {
        const entt::entity* ents = pool.data();
        items_.resize(n);
        auto collectFn = [&](uint32_t b, uint32_t e) { // 具名局部：FunctionRef 限左值
            for (uint32_t i = b; i < e; ++i) {
                const Transform2D& tf = reg.get<Transform2D>(ents[i]);
                int32_t cx = 0, cy = 0;
                uint16_t bits = kBitsNoMeta;
                if (CellOf(tf.pos.x, invCell_, cx) && CellOf(tf.pos.y, invCell_, cy)) {
                    bits = 0;
                    if (const ecs::Meta* m = reg.try_get<ecs::Meta>(ents[i])) {
                        if (m->team >= 32) bits |= kBitsBadTeam;
                        else bits |= (uint16_t)(m->team & kTeamField);
                        if (m->layer >= 16) bits |= kBitsBadLayer;
                        else bits |= (uint16_t)((m->layer << 5) & kLayerField);
                    } else {
                        bits = kBitsNoMeta;
                    }
                    items_[i] = {CellKey(cx, cy), (uint32_t)ents[i], bits, 0};
                } else {
                    // L11/#8 坏坐标：串行版 = 跳过不收录；并行版哨兵沉底后剥离
                    //（同帧同集合，语义等价）
                    items_[i] = {kSkipKey, (uint32_t)ents[i], kBitsNoMeta, 0};
                }
            }
        };
        jobs->ParallelFor(n, 2048, collectFn);
        // 分块排序（静态 K 块）+ 成对归并（宽倍增；scratch_ 往返）
        uint32_t K = std::min<uint32_t>((uint32_t)jobs->ThreadCount(), 16u);
        if (K == 0) K = 1;
        const uint32_t per = (n + K - 1) / K;
        auto sortFn = [&](uint32_t t, uint32_t) { // 具名局部：FunctionRef 限左值
            const uint32_t b = t * per;
            const uint32_t e = std::min(b + per, n);
            if (b < e) std::sort(items_.begin() + b, items_.begin() + e,
                                 [](const Item& a, const Item& c) {
                                     return a.key != c.key ? a.key < c.key
                                                           : a.ent < c.ent;
                                 });
        };
        jobs->ParallelFor(K, 1, sortFn);
        std::vector<Item>* src = &items_;
        std::vector<Item>* dst = &scratch_;
        for (uint32_t width = per; width < n; width *= 2) {
            dst->clear();
            for (uint32_t b = 0; b < n; b += 2 * width) {
                const uint32_t mid = std::min(b + width, n);
                const uint32_t e = std::min(b + 2 * width, n);
                std::merge(src->begin() + b, src->begin() + mid,
                           src->begin() + mid, src->begin() + e,
                           std::back_inserter(*dst),
                           [](const Item& a, const Item& c) {
                               return a.key != c.key ? a.key < c.key
                                                     : a.ent < c.ent;
                           });
            }
            std::swap(src, dst);
        }
        if (src != &items_) items_.swap(scratch_); // 结果偶发落在 scratch_：搬回
        if (items_.size() != n) // 有哨兵（坏坐标）：排序后必沉底，尾部剥离即等价
            items_.erase(
                std::remove_if(items_.begin(), items_.end(),
                               [](const Item& it) { return it.key == kSkipKey; }),
                items_.end());
    } else {
        for (auto [ent, tf] : scene.View<Transform2D>().each()) {
            // L11（review 2026-10-09，#19 同款）+#8：非有限/超幅坐标静默剪除
            //（不收录 = 不命中，坏数据只丢功能不炸）
            int32_t cx = 0, cy = 0;
            if (!CellOf(tf.pos.x, invCell_, cx) || !CellOf(tf.pos.y, invCell_, cy))
                continue;
            uint16_t bits = 0;
            if (const ecs::Meta* m = scene.Registry().try_get<ecs::Meta>(ent)) {
                if (m->team >= 32) bits |= kBitsBadTeam;         // 数据错误 → 恒不命中
                else bits |= (uint16_t)(m->team & kTeamField);
                if (m->layer >= 16) bits |= kBitsBadLayer;       // 同上（旧 PassFilter 语义）
                else bits |= (uint16_t)((m->layer << 5) & kLayerField);
            } else {
                bits = kBitsNoMeta;                              // 无 Meta → 恒放行
            }
            items_.push_back({CellKey(cx, cy), (uint32_t)ent, bits, 0});
        }
    }

    // 双关键字排序：cellKey → entityId（cell 内 id 升序 = 确定性命中序）
    std::sort(items_.begin(), items_.end(), [](const Item& a, const Item& b) {
        return a.key != b.key ? a.key < b.key : a.ent < b.ent;
    });

    // 压出 cell 区间表（前缀）+ cell 级 team 位图（整格早退）
    cellKeys_.clear();
    cellInfos_.clear();
    cellStarts_.clear();
    cellStarts_.push_back(0);
    for (uint32_t i = 0; i < items_.size();) {
        uint64_t key = items_[i].key;
        CellInfo info;
        while (i < items_.size() && items_[i].key == key) {
            const uint16_t b = items_[i].bits;
            if (b & kBitsNoMeta) info.hasNoMeta = true;
            else if (!(b & kBitsBad)) info.teams |= 1u << (b & kTeamField);
            ++i;
        }
        cellKeys_.push_back(key);
        cellInfos_.push_back(info);
        cellStarts_.push_back(i);
    }
}

bool SpatialHash::CellRange(uint64_t key, uint32_t& begin, uint32_t& end,
                            uint32_t& cellIdx) const {
    // 二分 cellKeys_（元素少、缓存友好；cell 数 ≈ n/密度）
    auto it = std::lower_bound(cellKeys_.begin(), cellKeys_.end(), key);
    if (it == cellKeys_.end() || *it != key) {
        begin = end = cellIdx = 0;
        return false;
    }
    cellIdx = (uint32_t)(it - cellKeys_.begin());
    begin = cellStarts_[cellIdx];
    end = cellStarts_[cellIdx + 1];
    return true;
}

bool SpatialHash::PassSlow(Scene& s, uint32_t entRaw, const QueryFilter& f) const {
    entt::entity ent = (entt::entity)entRaw;
    if (!s.Registry().valid(ent)) return false; // 重建后已销毁
    if (Scene::FromEntt(ent) == f.exclude) return false;
    return true;
}

void SpatialHash::OverlapCircle(Scene& scene, Vec2 center, float radius,
                                const QueryFilter& f, float probeRadius,
                                FunctionRef<bool(Entity, const Transform2D&)> cb) const {
    // L11：坏查询防御（NaN/inf 的 float→int 网格换算 UB）——空结果返回
    if (!std::isfinite(center.x) || !std::isfinite(center.y) ||
        !std::isfinite(radius) || !std::isfinite(probeRadius))
        return;
    // #8 / R-b4 另一半：两有限大值相加溢出为 inf 的 reach 也拒（域外与
    // 非有限同口径——空结果，不进循环）
    const float reach = radius + probeRadius;
    if (!std::isfinite(reach)) return;
    int32_t x0 = 0, x1 = 0, y0 = 0, y1 = 0;
    if (!CellOf(center.x - reach, invCell_, x0) || !CellOf(center.x + reach, invCell_, x1) ||
        !CellOf(center.y - reach, invCell_, y0) || !CellOf(center.y + reach, invCell_, y1))
        return; // 覆盖格超钳域 = 坏查询，空结果（#8）

    for (int32_t cy = y0; cy <= y1; ++cy) {
        for (int32_t cx = x0; cx <= x1; ++cx) {
            uint32_t begin, end, ci;
            if (!CellRange(CellKey(cx, cy), begin, end, ci)) continue;
            // 整格早退：格内无可命中 team（无 Meta 实体除外——恒放行不得跳格）
            if (!(cellInfos_[ci].teams & f.teamMask) && !cellInfos_[ci].hasNoMeta)
                continue;
            for (uint32_t i = begin; i < end; ++i) {
                if (FastReject(items_[i].bits, f)) continue;
                uint32_t entRaw = items_[i].ent;
                entt::entity ent = (entt::entity)entRaw;
                if (!PassSlow(scene, entRaw, f)) continue;
                const Transform2D* tf = scene.Registry().try_get<Transform2D>(ent);
                if (!tf) continue;
                float r2 = LengthSq(tf->pos - center);
                if (r2 <= reach * reach) {
                    if (!cb(Scene::FromEntt(ent), *tf)) return;
                }
            }
        }
    }
}

void SpatialHash::OverlapBox(Scene& scene, Rect box, const QueryFilter& f,
                             float probeRadius,
                             FunctionRef<bool(Entity, const Transform2D&)> cb) const {
    // L11：坏查询防御（同 OverlapCircle）
    if (!std::isfinite(box.min.x) || !std::isfinite(box.min.y) ||
        !std::isfinite(box.max.x) || !std::isfinite(box.max.y) ||
        !std::isfinite(probeRadius))
        return;
    Rect reach = box.Expanded(probeRadius);
    int32_t x0 = 0, x1 = 0, y0 = 0, y1 = 0;
    if (!CellOf(reach.min.x, invCell_, x0) || !CellOf(reach.max.x, invCell_, x1) ||
        !CellOf(reach.min.y, invCell_, y0) || !CellOf(reach.max.y, invCell_, y1))
        return; // 覆盖格超钳域 = 坏查询，空结果（#8）

    for (int32_t cy = y0; cy <= y1; ++cy) {
        for (int32_t cx = x0; cx <= x1; ++cx) {
            uint32_t begin, end, ci;
            if (!CellRange(CellKey(cx, cy), begin, end, ci)) continue;
            if (!(cellInfos_[ci].teams & f.teamMask) && !cellInfos_[ci].hasNoMeta)
                continue;
            for (uint32_t i = begin; i < end; ++i) {
                if (FastReject(items_[i].bits, f)) continue;
                uint32_t entRaw = items_[i].ent;
                entt::entity ent = (entt::entity)entRaw;
                if (!PassSlow(scene, entRaw, f)) continue;
                const Transform2D* tf = scene.Registry().try_get<Transform2D>(ent);
                if (!tf) continue;
                if (reach.Contains(tf->pos)) {
                    if (!cb(Scene::FromEntt(ent), *tf)) return;
                }
            }
        }
    }
}

RayHit SpatialHash::Raycast(Scene& scene, Vec2 origin, Vec2 dir, float maxDist,
                            const QueryFilter& f, float probeRadius) const {
    RayHit best;
    best.entity = Entity::Null();
    best.distance = 3.4e38f; // FLT_MAX：未命中的哨兵（tHit < best 比较基线）

    // L11：坏查询防御（origin/dir/maxDist 非有限 = 采样点 floor→int UB）
    if (!std::isfinite(origin.x) || !std::isfinite(origin.y) ||
        !std::isfinite(dir.x) || !std::isfinite(dir.y) || !std::isfinite(maxDist))
        return best; // 未命中哨兵
    Vec2 d = Normalize(dir);
    if (d == Vec2::Zero()) {
        // 退化：按点查询处理。#55：命中补确定 distance=0（点查询命中即在
        // 原点上；原实现留 3.4e38 哨兵 = 「命中」与「距离未命中」两矛盾信号）
        // 与确定法线 {0,-1}（d 为零向量不可取 -d；零向量会让消费方 Normalize
        // 再退化）。未命中维持哨兵（entity Null + 3.4e38 自洽）。
        Entity e = PointQuery(scene, origin, f, probeRadius);
        best.entity = e;
        best.point = origin;
        if (!e.IsNull()) {
            best.distance = 0.0f;
            best.normal = Vec2{0.0f, -1.0f};
        }
        return best;
    }

    // 粗扫：沿线段采样覆盖 cell（步长 = cell 对角线一半，简单稳健；
    // DDA 优化待 profile 数据（命中候选通常稀疏））
    float cellSize = 1.0f / invCell_;
    float step = cellSize * 0.5f;
    Vec2 start = origin - d * probeRadius;
    // #8：maxDist + probeRadius 两有限大值相加可溢出为 inf → t <= inf 步进
    // 永真（t 涨到 inf 后 inf+step 仍 inf）= 无限循环；同 OverlapCircle reach 口径拒
    const float total = maxDist + probeRadius;
    if (!std::isfinite(total)) return best;

    for (float t = 0.0f; t <= total; t += step) {
        Vec2 p = start + d * t;
        int32_t cx = 0, cy = 0;
        if (!CellOf(p.x, invCell_, cx) || !CellOf(p.y, invCell_, cy))
            continue; // 该采样点超钳域：跳过（射线后续采样点可能回界内，#8）
        // 该采样点 cell 及邻接 cell（防步长跨 cell 漏检）
        for (int32_t oy = -1; oy <= 1; ++oy) {
            for (int32_t ox = -1; ox <= 1; ++ox) {
                uint32_t begin, end, ci;
                if (!CellRange(CellKey(cx + ox, cy + oy), begin, end, ci)) continue;
                if (!(cellInfos_[ci].teams & f.teamMask) && !cellInfos_[ci].hasNoMeta)
                    continue;
                for (uint32_t i = begin; i < end; ++i) {
                    if (FastReject(items_[i].bits, f)) continue;
                    uint32_t entRaw = items_[i].ent;
                    entt::entity ent = (entt::entity)entRaw;
                    if (!PassSlow(scene, entRaw, f)) continue;
                    const Transform2D* tf = scene.Registry().try_get<Transform2D>(ent);
                    if (!tf) continue;
                    // 精确：点到射线参数 t̂ 与垂距
                    Vec2 toT = tf->pos - origin;
                    float tHit = Dot(toT, d);
                    if (tHit < 0.0f || tHit > maxDist) continue;
                    float perp = LengthSq(toT - d * tHit);
                    if (perp <= probeRadius * probeRadius && tHit < best.distance) {
                        best.entity = Scene::FromEntt(ent);
                        best.distance = tHit;
                        best.point = origin + d * tHit;
                        // 法线 = 从实体中心指向命中点（圆近似）
                        Vec2 n = best.point - tf->pos;
                        best.normal = Length(n) > 1e-6f ? Normalize(n) : -d;
                    }
                }
            }
        }
        if (!best.entity.IsNull() && best.distance <= t + step) break; // 已过最近命中
    }
    return best;
}

ecs::Entity SpatialHash::PointQuery(Scene& scene, Vec2 point, const QueryFilter& f,
                                    float probeRadius) const {
    Entity found = Entity::Null();
    // 具名局部：FunctionRef 限左值（M8.5 #13）
    auto takeFirst = [&found](Entity e, const Transform2D&) {
        found = e;
        return false; // 第一个（id 最小）即返回
    };
    OverlapCircle(scene, point, probeRadius, f, 0.0f, takeFirst);
    return found;
}

} // namespace lemon::physics2d
