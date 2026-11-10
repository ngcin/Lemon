// Lemon 引擎 — 流场建场/采样实现（M9 批⑤ T3；契约见头注）
#include "ECS/NavField.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "Components/BehaviorComponents.h"
#include "Components/CoreComponents.h"
#include "ECS/Scene.h"

namespace lemon::ecs {
namespace {

constexpr uint16_t kNavUnreachable = UINT16_MAX;
constexpr uint16_t kNavSaturated = UINT16_MAX - 1; // 1024² 蛇形迷宫理论上限截断

uint8_t WalkableByte(const TilemapData& tm, size_t idx) {
    return idx < tm.walkable.size() && tm.walkable[idx] ? 1 : 0;
}

bool BlockedContains(const std::vector<uint32_t>& blockers, uint32_t idx) {
    return std::binary_search(blockers.begin(), blockers.end(), idx);
}

void PushCell(const TilemapData& tm, Vec2 pos, std::vector<uint32_t>& out) {
    uint32_t idx = 0;
    if (NavCellOf(tm, pos, idx)) out.push_back(idx);
}

void SortUnique(std::vector<uint32_t>& v) {
    std::sort(v.begin(), v.end());
    v.erase(std::unique(v.begin(), v.end()), v.end());
}

} // namespace

bool NavCellOf(const TilemapData& tm, Vec2 worldPos, uint32_t& outIdx) {
    if (tm.cell == 0 || tm.w == 0 || tm.h == 0) return false;
    const int32_t cx = (int32_t)std::floor(worldPos.x / (float)tm.cell);
    const int32_t cy = (int32_t)std::floor(worldPos.y / (float)tm.cell);
    if (cx < 0 || cy < 0 || (uint32_t)cx >= tm.w || (uint32_t)cy >= tm.h) return false;
    outIdx = (uint32_t)cy * tm.w + (uint32_t)cx;
    return true;
}

NavInputs GatherNavInputs(Scene& scene, const TilemapData& tm) {
    NavInputs in;
    if (tm.cell == 0 || tm.w == 0 || tm.h == 0) return in;
    for (auto [ent, tf] : scene.View<NavGoal, Transform2D>().each()) {
        (void)ent;
        PushCell(tm, tf.pos, in.goals);
    }
    for (auto [ent, tf] : scene.View<NavBlocker, Transform2D>().each()) {
        (void)ent;
        PushCell(tm, tf.pos, in.blockers);
    }
    SortUnique(in.goals);
    SortUnique(in.blockers);
    return in;
}

uint64_t NavSignature(const TilemapData& tm, const NavInputs& in) {
    uint64_t h = 1469598103934665603ull;
    const auto mix = [&h](const void* p, size_t n) {
        const uint8_t* b = (const uint8_t*)p;
        for (size_t i = 0; i < n; ++i) {
            h ^= b[i];
            h *= 1099511628211ull;
        }
    };
    const uint64_t dims[2] = {tm.w, tm.h};
    mix(dims, sizeof dims);
    const uint64_t epoch = tm.resolveEpoch;
    mix(&epoch, sizeof epoch);
    const uint64_t counts[2] = {in.goals.size(), in.blockers.size()};
    mix(counts, sizeof counts);
    for (uint32_t g : in.goals) mix(&g, sizeof g);
    for (uint32_t b : in.blockers) mix(&b, sizeof b);
    return h;
}

void BuildNavField(TilemapData& tm, const NavInputs& in, uint64_t sig) {
    BuildNavField(tm, in, sig, tm.nav);
}

void BuildNavField(const TilemapData& tm, const NavInputs& in, uint64_t sig,
                   NavField& f) {
    const uint32_t epoch = f.epoch;
    const uint32_t rebuilds = f.rebuilds;
    const double lastMs = f.lastBuildMs;
    const double maxMs = f.maxBuildMs;
    const size_t n = (size_t)tm.w * tm.h;

    f = NavField{};
    f.w = tm.w;
    f.h = tm.h;
    f.walkable.resize(n);
    f.integration.assign(n, kNavUnreachable);
    f.dir.assign(n, Vec2::Zero());
    for (size_t i = 0; i < n; ++i) f.walkable[i] = WalkableByte(tm, i);
    for (uint32_t b : in.blockers)
        if (b < n) f.walkable[b] = 0;

    // 多源种子：solid 目标格仍作源（基地可占不可走；D-⑤b）；被 NavBlocker 阻挡的
    // 目标格不产场（阻挡优先——塔位不是可汇聚目标）
    std::vector<uint32_t> queue;
    queue.reserve(n);
    for (uint32_t g : in.goals) {
        if (g >= n || BlockedContains(in.blockers, g)) continue;
        if (f.integration[g] == 0) continue;
        f.integration[g] = 0;
        queue.push_back(g);
    }

    static constexpr int32_t kDx[4] = {0, 1, 0, -1}; // N/E/S/W（固定邻域序）
    static constexpr int32_t kDy[4] = {-1, 0, 1, 0};
    const int32_t w = (int32_t)tm.w, h = (int32_t)tm.h;
    for (size_t head = 0; head < queue.size(); ++head) {
        const uint32_t cur = queue[head];
        const int32_t cx = (int32_t)(cur % tm.w);
        const int32_t cy = (int32_t)(cur / tm.w);
        const uint32_t next = std::min<uint32_t>((uint32_t)f.integration[cur] + 1u,
                                                 kNavSaturated);
        for (int k = 0; k < 4; ++k) {
            const int32_t nx = cx + kDx[k];
            const int32_t ny = cy + kDy[k];
            if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
            const uint32_t ni = (uint32_t)ny * tm.w + (uint32_t)nx;
            if (!f.walkable[ni]) continue;
            if (f.integration[ni] != kNavUnreachable) continue;
            f.integration[ni] = (uint16_t)next;
            queue.push_back(ni);
        }
    }

    // 每格方向：四邻最小积分（平局按 N/E/S/W 取先）。邻格不要求行走——目标格
    // 可能是 solid（方向指入被 Movement 滑墙钳制吸收），行走格之间则只在可走邻格
    // 有积分（墙格恒 UINT16_MAX）→ 天然不指向墙。
    for (uint32_t idx = 0; idx < n; ++idx) {
        const uint16_t dist = f.integration[idx];
        if (dist == 0 || dist == kNavUnreachable) continue;
        const int32_t cx = (int32_t)(idx % tm.w);
        const int32_t cy = (int32_t)(idx / tm.w);
        int bestK = -1;
        uint16_t best = dist;
        for (int k = 0; k < 4; ++k) {
            const int32_t nx = cx + kDx[k];
            const int32_t ny = cy + kDy[k];
            if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
            const uint16_t nd = f.integration[(uint32_t)ny * tm.w + (uint32_t)nx];
            if (nd < best) {
                best = nd;
                bestK = k;
            }
        }
        if (bestK >= 0) f.dir[idx] = Vec2{(float)kDx[bestK], (float)kDy[bestK]};
    }

    f.inputSig = sig;
    f.epoch = epoch + 1;
    f.rebuilds = rebuilds + 1;
    f.lastBuildMs = lastMs;
    f.maxBuildMs = maxMs;
}

Vec2 SampleNavField(const NavField& field, float cell, Vec2 worldPos) {
    if (field.Empty() || cell <= 0.0f) return Vec2::Zero();
    // 格心对齐：格 i 的中心 = (i+0.5)·cell → 连续格坐标 = x/cell − 0.5
    const float fx = worldPos.x / cell - 0.5f;
    const float fy = worldPos.y / cell - 0.5f;
    const int32_t x0 = (int32_t)std::floor(fx);
    const int32_t y0 = (int32_t)std::floor(fy);
    const float tx = fx - (float)x0;
    const float ty = fy - (float)y0;

    const float weights[4] = {(1.0f - tx) * (1.0f - ty), tx * (1.0f - ty),
                              (1.0f - tx) * ty, tx * ty};
    const int32_t xs[4] = {x0, x0 + 1, x0, x0 + 1};
    const int32_t ys[4] = {y0, y0, y0 + 1, y0 + 1};

    Vec2 sum = Vec2::Zero();
    float weightSum = 0.0f;
    const int32_t w = (int32_t)field.w, h = (int32_t)field.h;
    for (int k = 0; k < 4; ++k) {
        if (xs[k] < 0 || ys[k] < 0 || xs[k] >= w || ys[k] >= h) continue;
        const size_t idx = (size_t)ys[k] * field.w + (size_t)xs[k];
        if (!field.walkable[idx]) continue; // 墙格权重排除（D-⑤c 不指穿墙）
        if (field.integration[idx] == UINT16_MAX) continue;
        sum += field.dir[idx] * weights[k];
        weightSum += weights[k];
    }
    if (weightSum <= 1e-8f) return Vec2::Zero(); // 四格全排除（贴身墙/图外）
    return Normalize(sum);
}

} // namespace lemon::ecs
