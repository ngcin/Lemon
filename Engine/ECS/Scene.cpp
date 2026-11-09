// Lemon 引擎 — Scene 非模板部分实现
#include "ECS/Scene.h"

#include "Components/CoreComponents.h"
#include "ECS/Tilemap.h"
#include "Physics2D/SpatialHash.h"

namespace lemon::ecs {

Scene::Scene(const char* name)
    : name_(name),
      spatial_(std::make_unique<physics2d::SpatialHash>()) {}

Scene::~Scene() = default;

physics2d::SpatialHash& Scene::Spatial() { return *spatial_; }
const physics2d::SpatialHash& Scene::Spatial() const { return *spatial_; }

void Scene::SetTilemap(std::unique_ptr<TilemapData> tm) {
    tilemap_ = std::move(tm);
    ++tilemapGen_;
}
void Scene::ClearTilemap() {
    tilemap_.reset();
    ++tilemapGen_;
}

Entity Scene::Create() {
    ++createdTotal_;
    return FromEntt(registry_.create());
}

void Scene::Destroy(Entity e) {
    if (e.IsNull()) return;
    entt::entity ent = ToEntt(e);
    {
        // 线程安全（2026-09 审计）：裸 vector 并发 push_back 是数据竞争，此处上锁。
        // 锁只保证不炸，不保证确定：入队序 = 锁获取序。03 §4 契约第 3 条要求并行
        // 段销毁走"收集意图 → 主线程稳定归并提交"（ProjectileLifetimeSystem 的
        // chunk 分桶即示范，review 2026-10-02 #2）——CommitDestroys 按入队序执行，
        // worker 直接调用本函数会让提交序随线程交错漂移，破坏状态哈希/金回放。
        // 锁内同时打销毁标记，提取/查询层按 DestroyQueueTag 过滤当帧待删实体；
        // Commit 时随 destroy 移除。
        std::lock_guard<std::mutex> lock(destroyMutex_);
        // #51：push_back 纳入打标闸（已打标 = 已在队列）——队列态幂等，
        // PendingDestroyCount 不虚高；提交侧 valid() 兜底保留（version 失配
        // 的历史入队仍安全跳过）。无效实体不入队（提交时也会被 valid() 跳过）
        if (registry_.valid(ent) && !registry_.all_of<DestroyQueueTag>(ent)) {
            registry_.emplace<DestroyQueueTag>(ent);
            destroyQueue_.push_back(ent);
        }
    }
}

bool Scene::Alive(Entity e) const {
    return !e.IsNull() && registry_.valid(ToEntt(e));
}

uint32_t Scene::AliveCount() const {
    // entt 3.15 实体池删除策略 = swap_only：销毁实体以 tombstone 留在 packed 数组
    // 等回收，storage size() 含回收位（审计修复：原实现销毁后虚高）。
    // 精确计数 = 累计创建 - 累计提交销毁（O(1)）。
    return (uint32_t)(createdTotal_ - destroyedTotal_);
}

void Scene::CommitDestroys() {
    std::vector<entt::entity> pending;
    {
        std::lock_guard<std::mutex> lock(destroyMutex_);
        if (destroyQueue_.empty()) return;
        pending.swap(destroyQueue_);
    }
    for (entt::entity e : pending) {
        if (registry_.valid(e)) { // version 失配（重复入队/已提交）静默跳过
            registry_.destroy(e); // 含 DestroyQueueTag，一并移除
            ++destroyedTotal_;
        }
    }
}

} // namespace lemon::ecs
