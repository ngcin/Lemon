// Lemon M9 批⑤ 验收官 —— bench-td-flow（08 M9 判据：千怪走流场 CPU ≤2ms）
// 1000 FlowFollower @ 64×64 带墙场，NavGoal 每 15 tick 在两格间交替移动（强制
// 摊销上限 ≤4 次/秒）；测量窗口 = NavigationSystem 净时（采样+转向+摊销重建）。
// 口径（ADR-021 D4 / M9.md 批⑤）：avg ≤2.0ms/帧 = PASS；重建单次峰值单独报数
// （≤8ms 观察项，不进均值门禁）。批⑨ 增防假 PASS 闸：spawn 必须满员，且 ≥95%
// follower 在测量窗内累计路径 >2 cell（窗内零工作直接 FAIL）。--threads 1 = 单线程诊断档（确定性基线）。
// 用法：lemon-bench-td-flow [--followers N] [--frames N] [--threads N] [--no-gate]
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

#include "Components/BehaviorComponents.h"
#include "Components/CoreComponents.h"
#include "Core/Math.h"
#include "ECS/Scene.h"
#include "ECS/Tilemap.h"
#include "ECS/World.h"
#include "Systems/Systems.h"

using namespace lemon;
using namespace lemon::ecs;

namespace {

constexpr float kDt = 1.0f / 60.0f;
constexpr uint32_t kMapW = 64;
constexpr uint32_t kMapH = 64;
constexpr uint32_t kCell = 32;
constexpr uint32_t kWarmupFrames = 120;
constexpr uint32_t kGoalMoveTicks = 15; // 与 NavigationSystem::kRebuildIntervalTicks 同值
constexpr double kNavBudgetMs = 2.0;
constexpr double kRebuildSpikeObserveMs = 8.0;

struct Config {
    uint32_t followers = 1000;
    uint32_t frames = 600;
    int threads = 0;
    bool noGate = false;
};

void BuildNavTilemap(Scene& s) {
    auto tm = std::make_unique<TilemapData>();
    tm->w = kMapW;
    tm->h = kMapH;
    tm->cell = kCell;
    TilemapLayer layer;
    layer.id = 1;
    layer.name = "Ground";
    layer.tilesetGuid = 1;
    layer.order = -32768;
    layer.collision = true;
    layer.enabled = true;
    layer.tiles.assign((size_t)kMapW * kMapH, 0);
    layer.tileSolid = {0};
    layer.resolved = true;
    tm->layers.push_back(std::move(layer));
    tm->walkable.assign((size_t)kMapW * kMapH, 1);
    tm->collisionActive = true;
    tm->resolveEpoch = 1;
    tm->collisionEpoch = 1;
    const auto wall = [&](uint32_t x, uint32_t y) {
        tm->walkable[(size_t)y * kMapW + x] = 0;
    };
    // 三道竖墙（每 16 行留一个门洞）+ 柱阵（分流多源 BFS 工作量）
    for (uint32_t x : {16u, 32u, 48u})
        for (uint32_t y = 0; y < kMapH; ++y)
            if (y % 16 != 8) wall(x, y);
    for (uint32_t x = 8; x < kMapW; x += 16)
        for (uint32_t y = 4; y < kMapH; y += 16) wall(x, y);
    s.SetTilemap(std::move(tm));
}

Entity SpawnFollower(Scene& s, Vec2 pos, float speed) {
    Entity e = s.Create();
    s.Emplace<Transform2D>(e, Transform2D{pos});
    s.Emplace<Velocity>(e);
    s.Emplace<FlowFollower>(e, FlowFollower{speed});
    return e;
}

} // namespace

int main(int argc, char** argv) {
    Config cfg;
    for (int i = 1; i < argc; ++i) {
        const auto next = [&]() -> const char* { return (i + 1 < argc) ? argv[++i] : ""; };
        if (!std::strcmp(argv[i], "--followers")) cfg.followers = (uint32_t)std::atoi(next());
        else if (!std::strcmp(argv[i], "--frames"))
            cfg.frames = (uint32_t)std::max(1, std::atoi(next()));
        else if (!std::strcmp(argv[i], "--threads")) cfg.threads = std::atoi(next());
        else if (!std::strcmp(argv[i], "--no-gate")) cfg.noGate = true;
    }

    WorldDesc wd;
    wd.seed = 20261109ull;
    wd.threadCount = cfg.threads;
    World world(wd);
    world.InstallDefaultSystems();
    Scene& s = world.CreateScene("bench-td-flow");
    world.SetActiveScene(&s);
    BuildNavTilemap(s);
    const TilemapData* tm = s.Tilemap();

    // 目标：两格交替（均落可走格；移动周期 = 摊销窗 → 每窗恰一次重建）
    const uint32_t goalA = (uint32_t)(kMapH / 2) * kMapW + 2;
    const uint32_t goalB = (uint32_t)(kMapH / 2) * kMapW + (kMapW - 3);
    const auto cellCenter = [](uint32_t idx) {
        return Vec2{((float)(idx % kMapW) + 0.5f) * (float)kCell,
                    ((float)(idx / kMapW) + 0.5f) * (float)kCell};
    };
    Entity goal = s.Create();
    s.Emplace<Transform2D>(goal, Transform2D{cellCenter(goalA)});
    s.Emplace<NavGoal>(goal);

    // 1000 跟随者：确定性网格散布（跳过墙格），速度 60..120 px/s
    std::vector<Entity> followers;
    uint32_t spawned = 0;
    for (uint32_t y = 1; y < kMapH && spawned < cfg.followers; y += 2) {
        for (uint32_t x = 1; x < kMapW && spawned < cfg.followers; x += 2) {
            if (!tm->walkable[(size_t)y * kMapW + x]) continue;
            const Vec2 pos = cellCenter(y * kMapW + x);
            followers.push_back(SpawnFollower(s, pos, 60.0f + (float)(spawned % 61)));
            ++spawned;
        }
    }
    const bool spawnOk = spawned == cfg.followers;
    if (!spawnOk) {
        std::printf("[lemon] bench-td-flow: spawn shortfall (%u/%u)\n", spawned,
                    cfg.followers);
    }

    for (uint32_t f = 0; f < kWarmupFrames; ++f) world.Step(kDt);
    world.Pipeline().ZeroProfiles(); // 测量窗口起点（预热剔除）

    // 位移基线 = 测量窗起点（预热位移不计入）；窗内按**累计路径长度**统计（目标
    // 每 15 tick 折返，净位移/最大偏移会被往返抵消，路径长度才是「真在动」判据）。
    std::vector<Vec2> prevPos;
    std::vector<float> pathLen(followers.size(), 0.0f);
    prevPos.reserve(followers.size());
    for (Entity e : followers) prevPos.push_back(s.Get<Transform2D>(e).pos);

    const auto t0 = std::chrono::steady_clock::now();
    for (uint32_t f = 0; f < cfg.frames; ++f) {
        if (f % kGoalMoveTicks == 0) {
            const bool a = ((f / kGoalMoveTicks) % 2) == 0;
            s.Get<Transform2D>(goal).pos = cellCenter(a ? goalB : goalA);
        }
        world.Step(kDt);
        if (f % 4 == 3) {
            for (size_t i = 0; i < followers.size(); ++i) {
                const Vec2 p = s.Get<Transform2D>(followers[i]).pos;
                pathLen[i] += Length(p - prevPos[i]);
                prevPos[i] = p;
            }
        }
    }
    const double wallMs = std::chrono::duration<double, std::milli>(
                              std::chrono::steady_clock::now() - t0)
                              .count();

    const SystemProfile* nav = world.Pipeline().FindProfile("Navigation");
    const double navAvg = (nav && nav->runs > 0) ? nav->totalMs / (double)nav->runs : -1.0;
    const double navMax = nav ? (double)nav->maxMs : -1.0;
    const uint32_t rebuilds = tm->nav.rebuilds;
    const double rebuildMax = tm->nav.maxBuildMs;

    // 防「零工作假 PASS」：跟随者必须在**测量窗内**真按流场移动。目标来回移动，
    // 到场数是趋势观察项；门禁只收窗内位移覆盖率。
    const Vec2 goalNow = s.Get<Transform2D>(goal).pos;
    uint32_t moved = 0;
    uint32_t arrived = 0;
    for (size_t i = 0; i < followers.size(); ++i) {
        if (pathLen[i] > 2.0f * (float)kCell) ++moved;
        const Vec2 p = s.Get<Transform2D>(followers[i]).pos;
        if (Length(p - goalNow) <= 4.0f * (float)kCell) ++arrived;
    }
    const bool navOk = navAvg >= 0.0 && navAvg <= kNavBudgetMs;
    const bool movedRatioOk = spawned > 0 && moved * 100u >= spawned * 95u;
    const bool gate = navOk && spawnOk && movedRatioOk;

    std::printf("[lemon] bench-td-flow: followers=%u map=%ux%u cell=%u frames=%u "
                "threads=%d warmup=%u\n",
                spawned, kMapW, kMapH, kCell, cfg.frames, world.Jobs().ThreadCount(),
                kWarmupFrames);
    std::printf("RESULT td-flow nav_avg=%.3fms nav_max=%.3fms rebuilds=%u "
                "rebuild_max=%.3fms wall=%.0fms followers=%u moved=%u arrived=%u "
                "threads=%d\n",
                navAvg, navMax, rebuilds, rebuildMax, wallMs, spawned, moved, arrived,
                world.Jobs().ThreadCount());
    std::printf("=> %s (nav_avg %.3fms %s %.1fms; rebuild_max %.3fms observe<=%.1fms; "
                "spawn %u/%u %s; moved %u/%u %s 95%%; arrived %u observe)\n",
                gate ? "PASS" : "FAIL", navAvg, navOk ? "<=" : ">", kNavBudgetMs,
                rebuildMax, kRebuildSpikeObserveMs, spawned, cfg.followers,
                spawnOk ? "ok" : "SHORT", moved, spawned,
                movedRatioOk ? ">=" : "<", arrived);
    if (cfg.noGate) return 0;
    return gate ? 0 : 1;
}
