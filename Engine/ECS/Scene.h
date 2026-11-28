// Lemon 引擎 — Scene：一个游戏状态（03 文档 §2）
// 对 EnTT registry 的封装层：EnTT 类型只允许出现在 Engine/ECS/*.h（本层）与系统
// 实现内部；Samples/Editor/Templates 只 include 本头与 Entity.h，不接触 entt::*。
//
// 实体销毁两阶段（03 §2 纪律）：
//   Destroy(e)  仅入销毁队列（系统遍历中安全）；
//   CommitDestroys()  DestroyCommit 系统在 Essential 阶段统一提交（真正的
//   registry.destroy + 池语义由 EnTT 实体回收承担）。重复入队天然幂等：提交时
//   以 registry.valid 校验（version 失配即已提交过）。
#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <entt/entt.hpp>

#include "ECS/Entity.h"

namespace lemon::physics2d {
class SpatialHash; // 前置：Scene 持有每场景 broadphase（实现见 Physics2D/）
}

namespace lemon::ecs {

struct TilemapData; // M9 批① T2：网格数据（ECS/Tilemap.h；unique_ptr 同 SpatialHash 先例）

class Scene {
public:
public:
    explicit Scene(const char* name);
    ~Scene(); // unique_ptr<SpatialHash/TilemapData> 析构需完整类型，定义在 .cpp

    Entity Create();
    /// 两阶段：入队，帧末 CommitDestroys 提交。仅主线程调用（L7 review
    /// 2026-10-09 改口：锁只保护队列本身，锁内 registry 结构写与并行迭代仍是
    /// 数据竞争——原「worker 直调」点名方已改主线程收集提交，03 §4 契约 3；
    /// 并行销毁 = 收集意图 → 主线程归并）。
    void Destroy(Entity e);
    bool Alive(Entity e) const;
    uint32_t AliveCount() const;

    template <typename T, typename... Args>
    T& Emplace(Entity e, Args&&... args) {
        if constexpr (std::is_empty_v<T>) {
            // entt 对空组件（tag）emplace/get 均为 void；tag 无数据，共享空实例即可
            registry_.emplace<T>(ToEntt(e), std::forward<Args>(args)...);
            static T kEmpty{};
            return kEmpty;
        } else {
            return registry_.emplace<T>(ToEntt(e), std::forward<Args>(args)...);
        }
    }
    template <typename T>
    T& Get(Entity e) {
        if constexpr (std::is_empty_v<T>) {
            static T kEmpty{};
            return kEmpty;
        } else {
            return registry_.get<T>(ToEntt(e));
        }
    }
    template <typename T>
    T* TryGet(Entity e) {
        if constexpr (std::is_empty_v<T>) {
            static T kEmpty{};
            return registry_.all_of<T>(ToEntt(e)) ? &kEmpty : nullptr;
        } else {
            return registry_.try_get<T>(ToEntt(e));
        }
    }
    template <typename T>
    bool Has(Entity e) const {
        return registry_.all_of<T>(ToEntt(e));
    }
    template <typename T>
    void Remove(Entity e) {
        registry_.remove<T>(ToEntt(e));
    }

    /// 多组件视图（返回类型属 EnTT，经 auto 推导会进入调用方编译单元——引擎系统
    /// 与编辑器视口提取/冒烟夹具在用，review 2026-10-02 #50：原注释"引擎系统内部
    /// 使用；不越过封装层泄漏"与实况不符，按实况收敛。01 §5 EnTT 头 pimpl 化
    ///（评审 #43）前为已知越界；新代码优先 Each/TryGet/Get 实体句柄面）
    template <typename... Ts, typename... Exclude>
    auto View(entt::exclude_t<Exclude...> ex = entt::exclude_t<Exclude...>{}) {
        return registry_.view<Ts...>(ex);
    }

    /// 单组件池直接访问（批量写热路径，如 MovementSystem 写 Transform2D；编辑器
    /// 提取层同用——同 View 的 #50 口径）
    template <typename T>
    auto& Pool() {
        return registry_.storage<T>();
    }

    /// 遍历全部活跃实体（SceneArchive / 提取层用）。遍历序 = EnTT packed 数组
    /// **逆序**（sparse_set 迭代器递增即下标递减），且随创建/回收历史变化——
    /// 需要创建序/句柄序的消费方必须自行 sort（SceneArchive::Save 即此先例），
    /// 勿依赖「首个匹配」语义（#50：原注释「序 = 实体池内部序」与实况不符）。
    /// 过滤无效槽位：entt 3.15 swap_only 策略下死亡槽位以 tombstone 留在池内。
    template <typename F>
    void Each(F&& fn) {
        auto& pool = registry_.template storage<entt::entity>();
        for (entt::entity e : pool)
            if (registry_.valid(e)) fn(FromEntt(e));
    }

    void CommitDestroys();
    uint32_t PendingDestroyCount() const { return (uint32_t)destroyQueue_.size(); }

    /// 本场景的空间哈希 broadphase（03 §2：每 Scene 一份；重建由系统管线驱动）
    physics2d::SpatialHash& Spatial();
    const physics2d::SpatialHash& Spatial() const;

    /// M9 批① T2：tilemap 网格（ADR-021 D3 Scene 级；M12 批③ 多层 layers[]；
    /// 空态 = nullptr → StateHash 零字节）。getter 内联（get() 不需完整类型）；
    /// Set/Clear 定义在 .cpp（unique_ptr deleter 需完整类型，SpatialHash 同款）
    const TilemapData* Tilemap() const { return tilemap_.get(); }
    TilemapData* Tilemap() { return tilemap_.get(); }
    bool HasTilemap() const { return tilemap_ != nullptr; }
    void SetTilemap(std::unique_ptr<TilemapData> tm);
    void ClearTilemap();
    /// tilemap 换代代数（M9 批②：Set/Clear 单调 +1——提取侧绑定判据 = 指针+
    /// 代数双键，防 unique_ptr 释放后同址复用被误判"同图" stale 缓存）
    uint64_t TilemapGen() const { return tilemapGen_; }

    const char* Name() const { return name_.c_str(); }
    void SetName(const char* name) { name_ = name; } // 装载器恢复场景名（Save 写 name，Load 读回）
    uint64_t CreatedTotal() const { return createdTotal_; }
    uint64_t DestroyedTotal() const { return destroyedTotal_; }

    /// 封装层转换（引擎系统与编辑器夹具在用——#50 同款实况口径；业务代码不经由
    /// entt::entity 操作实体）
    static entt::entity ToEntt(Entity e) { return static_cast<entt::entity>((uint32_t)e.id - 1u); }
    static Entity FromEntt(entt::entity e) { return Entity{(uint64_t)(uint32_t)e + 1u}; }

    /// index/version 位切割（提取层映射数组用：idx 稠密、回收同槽新实体 version+1
    /// ——映射槽须校验 version 防串，2026-09-26 渲染提取批）。断言钉住 entt 布局，
    /// 依赖升级漂移即编译期报。
    static uint32_t EnttIndex(Entity e) {
        return ((uint32_t)e.id - 1u) & entt::entt_traits<entt::entity>::entity_mask;
    }
    static uint32_t EnttVersion(Entity e) {
        return (uint32_t)entt::to_version(ToEntt(e));
    }

    /// 底层 registry 直访（引擎系统/查询层实现用；不得越过封装层泄漏）
    entt::registry& Registry() { return registry_; }
    const entt::registry& Registry() const { return registry_; }

private:
    entt::registry registry_;
    std::vector<entt::entity> destroyQueue_;
    mutable std::mutex destroyMutex_; // Destroy（可多线程）↔ CommitDestroys 互斥
    std::string name_;
    std::unique_ptr<class physics2d::SpatialHash> spatial_;
    std::unique_ptr<TilemapData> tilemap_; // M9 批① T2：空态 = 无（析构定义在 .cpp）
    uint64_t tilemapGen_ = 0;              // M9 批②：Set/Clear 单调换代
    uint64_t createdTotal_ = 0;
    uint64_t destroyedTotal_ = 0;
};

} // namespace lemon::ecs
