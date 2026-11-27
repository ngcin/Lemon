// Lemon 引擎 — 03 §4 系统管线 22 系统（#67：AnimGraph/Tween/Audio 尾插后未回头
// 改头注——原"17 系统（13 真实现 + 4 里程碑占位）"计数失真；2026-11-27 Swarm #4.5）。里程碑占位仅剩
// Navigation(M6 FlowField)；Extract 侧仍无真实现（M7a 批③ 搬运，review #6）。
// 并行系统均为"逐实体读邻居/配置、只写自身"模式（01 §3.1 原生并行形态②/③）：
// 切分 = 组件池 packed 下标，块内独立、无共享写 → 与确定性回放兼容。
#pragma once

#include <unordered_map>
#include <vector>

#include "Core/Math.h"
#include "ECS/ClipTable.h"
#include "ECS/ControllerTable.h"
#include "ECS/Entity.h"
#include "ECS/Events.h"
#include "ECS/SystemPipeline.h"

namespace lemon {
class JobSystem;
}

namespace lemon::ecs {

// ------------------------------------------------- AI 目标板（最近邻）------
// 按 team 预收集的目标位置表。为什么不用哈希大半径查询：Chase/Shooter 的
// 目标 team 通常只有玩家等极少数实体（稀疏目标），大半径 OverlapCircle 扫的
// 是覆盖区全部 cell（O(cells)，retarget 帧尖峰源头）；预收集后线性最近邻为
// O(teamSize)。目标密集的查询（命中/分离/磁吸/触发）仍走空间哈希——各得其所。
struct TargetEntry {
    Entity e;
    Vec2 pos;
};

class TargetBoard {
public:
    /// 差量同步（review 2026-10-09 #M7）：声明与现有槽逐位一致（稳态）= 直接
    /// 返回，TeamList 对象（含 Grid 五组 vector 容量）跨帧保活复用，内容清空
    /// 由紧随的 Rebuild 负责；声明变化才增删槽（仍被声明的槽 move 保容量）。
    void DeclareTeams(const std::vector<uint32_t>& teamIds);
    /// 收集各声明队 + （可选）全部实体的位置（Meta+Transform+Health 池一遍——
    /// **战斗资格 = 有 Health**（M8 批⑤ 走查实报：弹幕/环绕刃/静态装饰均带
    /// Meta+team，无过滤时 Chase 每 tick 在玩家与逼近的子弹间翻转目标 = 鬼畜
    /// 折返；非战斗实体一律不入可追击表）。
    /// jobs 非空且实体量 ≥ kParallelMin 时并行收集/建桶（2026-09-26 五万场批）：
    /// list 序 = view 迭代序逐位不变（chunk 按 view 序切分、按序归并）；
    /// 桶内池序 = 排序键 (cellKey, 池索引) 唯一 → 并行建桶结果与串行逐位同构。
    void Rebuild(Scene& scene, bool collectAll, JobSystem* jobs = nullptr);
    /// outPos 非空 = 回填命中条目的位置快照（review 2026-10-02 #64）：并行段
    ///（如 Chase）跨实体读走帧内快照，不回源 registry（03 §4 条款 2）——快照
    /// 与同帧 registry 值逐位相同（Rebuild 后至本调用间无人改 Transform）
    Entity Nearest(uint32_t team, Vec2 from, float range, Entity exclude,
                   Vec2* outPos = nullptr) const;
    Entity NearestAny(Vec2 from, float range, Entity exclude) const; // Flee 威胁（全表桶双径，#M8）
    /// 声明队的收集表（view 序；串行/并行同构对拍等测试用）
    const std::vector<TargetEntry>& TeamEntries(uint32_t team) const;

    /// 并行收集门槛：低于此串行（并行派发不回本）；块粒度（chunk 内保序单元）
    static constexpr uint32_t kParallelMin = 8192;
    static constexpr uint32_t kParallelGrain = 2048;

private:
    struct TeamList {
        uint32_t id;
        std::vector<TargetEntry> list;
        /// 网格桶最近邻（2026-09-25）：many-vs-many 场（红蓝对抗：13500 查询者 ×
        /// 6500 候选 ≈ 25ms）暴露线性全扫的墙。Rebuild 建 CSR 桶（cell 32px——
        /// 2026-09-26 五万场从 64 收窄），
        /// Nearest 环搜（ring min 距离平方 ≥ bestD2 即停）——密场 O(邻域桶)。
        /// 列表 < kMinList 保留线性快径 = 存量场景（survivor 查单玩家）行为
        /// 逐位不变。等距平局语义：线性保池序靠前者；网格保环扫序先见者——
        /// 严格小于判定不变，m5b2 三档金回放零重录实证（2026-09-25，见 DevLog）。
        struct Grid {
            static constexpr float kCell = 32.0f; // 2026-09-26 五万场：对穿乱斗密场
                                             // 环扫候选减半（64→32 AI 28.5→~15ms）
            static constexpr size_t kMinList = 64;
            /// bbox 格数上限（review 2026-10-02 #19）：超限 = 极端/坏坐标特征
            ///（1e9×1e9 两簇 ≈ 百 TB 占位位图 = bad_alloc terminate）。弃格降级
            /// 线性扫描（occ 空 = Nearest 兜底路径）；1M 格 = 128KB occ，
            /// 32768px 轴向跨度对 2D 游戏世界已极端宽裕
            static constexpr int64_t kMaxCells = 1 << 20;
            std::vector<uint64_t> keys;  // 排序唯一 cell 键（(cx<<32)|cy）
            std::vector<uint32_t> offs;  // CSR 偏移（keys.size()+1）
            std::vector<uint32_t> items; // 指向 list 的索引（同 cell 保池序）
            // 占位位图（bbox 内 1bit/cell）：空环扫 = 一次界限比较 + 一次位读，
            // 不做键二分——空场远距查询（后排索敌无果）从 O(rings×log) 降为
            // O(rings)。bbox 外恒空，直接跳过。
            int minX = 0, minY = 0, maxX = -1, maxY = -1;
            // bbox 对角线（M8.5 review 高②）：Build 期一次算好——Nearest 用它把
            // 大有限 range 钳到网格实际覆盖范围（超 bbox 无候选可命中，语义等
            // 价），热路径只做一次比较；不放 sqrt 进每查询路径（万级追击者场景
            // 每查一次 sqrt 实测拉低 bench-survivor ~5%）
            float diag = 0.0f;
            std::vector<uint64_t> occ;
            std::vector<std::pair<uint64_t, uint32_t>> scratch_; // Build 暂存（复用免逐帧分配）
            void Build(const std::vector<TargetEntry>& list);
            Entity Nearest(const std::vector<TargetEntry>& list, Vec2 from, float range,
                           Entity exclude, Vec2* outPos = nullptr) const;
        };
        Grid grid;
    };
    std::vector<TeamList> teams_;
    std::vector<TargetEntry> all_;
    // 全表桶（review 2026-10-09 #M8）：NearestAny 原对 all_ 线性全扫，万级 Flee
    // 场撞自家教训注释记录的复杂度墙；与队桶同款双径（< kMinList 线性快径，
    // 等距平局语义差异同队版——Systems.h Grid 注释）。
    TeamList::Grid allGrid_;
    // 并行收集复用缓冲（稳态零分配）：主线程先按 view 序收集实体（view 无随机
    // 访问，list 序的等距平局语义系于此），再按索引切块并行构条目分桶，
    // 主线程按 chunk 序归并 = 保 view 序。chunkTeams_ 拍平 [chunk][team]。
    std::vector<Entity> collectEnts_;
    std::vector<std::vector<TargetEntry>> chunkTeams_;
    std::vector<std::vector<TargetEntry>> chunkAlls_;
};

// ---- FixedTick 主序（03 §4 表）-------------------------------------------

/// #1 输入快照：M2 输入经 World::ApplyInput 注入（录制/回放同一通道），
/// 本系统保留管线锚位；主线程采样→模拟线程投递在 M4 编辑器/窗口接驳时启用
class InputSnapshotSystem final : public ISystem {
public:
    const char* Name() const override { return "InputSnapshot"; }
    void Tick(World& world, Scene& scene, float dt) override;
};

/// #2 刷怪导演：波次表（WaveDirector 组件，数据驱动）→ 直接经 SpawnFn 出生 +
/// WaveStart/Spawn 事件；capAlive 同队闸门（30 tick 普查"约"语义）。M5 批②。
class DirectorSystem final : public ISystem {
public:
    const char* Name() const override { return "Director"; }
    void Tick(World& world, Scene& scene, float dt) override;

    static constexpr uint32_t kCensusInterval = 30; // 普查周期（tick；SpawnSystem 同款）

private:
    void Census(Scene& scene);
    std::vector<uint32_t> teamCounts_;
    uint32_t censusCountdown_ = 0; // 0 = 本 tick 普查（首 tick 必普查）
    bool warnedNoFactory_ = false; // 无工厂告警一次（仅场景确有导演时）
    // L12（review 2026-10-09）：spawn 请求表成员化复用——原每 tick 局部 vector +
    // reserve(16) = 每模拟帧一次 malloc/free（空转期照付，稳态零分配口径漏网）
    struct DeferredSpawn {
        Entity director; // 失败时回写该导演的 waveSpawned（重取，池可能已搬移）
        uint8_t entry;   // 波内条目下标
        uint32_t prefabId;
        uint32_t team;
        Vec2 pos;
    };
    std::vector<DeferredSpawn> deferred_;
};

/// #3 出生系统：Spawner cooldown → 预制体工厂实例化 + Spawn 事件；
/// maxAlive 配额按 team 计数（周期普查，半秒级滞后——压测红线语义）
class SpawnSystem final : public ISystem {
public:
    const char* Name() const override { return "Spawn"; }
    void Tick(World& world, Scene& scene, float dt) override;

    static constexpr uint32_t kCensusInterval = 30; // 普查周期（tick）

private:
    void Census(Scene& scene);
    std::vector<uint32_t> teamCounts_;
    uint32_t censusCountdown_ = 0; // 0 = 本 tick 普查（首 tick 必普查）
    bool warnedNoFactory_ = false; // 无工厂告警一次（[ISSUE-4] 仅场景确有 Spawner 时）
    // L12：同 DirectorSystem（形态略异：组号字段）
    struct DeferredSpawn {
        uint32_t prefabId;
        uint32_t team;
        Vec2 pos;
        int group; // 所属 Spawner（组号：工厂不认 prefab 时跳过该组余量 = 旧 break）
    };
    std::vector<DeferredSpawn> deferred_;
};

/// #4 行为 AI：Chase/Patrol/Flee/Shooter → Velocity（并行；最近邻走目标板）
class AISystem final : public ISystem {
public:
    const char* Name() const override { return "AI"; }
    void Tick(World& world, Scene& scene, float dt) override;

private:
    TargetBoard board_;
    std::vector<uint32_t> wantedTeams_;
    /// 全 lazy 场（policy=1 且无 Chase/Flee/非 lazy 射手）目标板刷新周期
    ///（tick）：60Hz 下 8 帧 ≙ 7.5Hz 索敌，行军 60px/s 目标位移 ≤4px，射程
    /// 320+ 精度无感（2026-11-22 五万场：板重建是 AI 段剩余大头 4.9ms）。
    /// 任一 Chase/Flee/非 lazy 射手在场 = 每帧重建（既有语义零漂移）。
    static constexpr uint32_t kLazyBoardPeriod = 8;
    uint32_t aiTick_ = 0;
    bool sawNonLazyShooter_ = false; // 串行开火段逐帧侦测（滞后一帧：板本至多一帧旧）
};

/// #4.5 群怪代理（ADR-025 D1，2026-11-27 容量批）：SwarmAgent 存在才工作
///（空池整段零成本）；并行写 Velocity/Animator2D/SpriteRenderer，近战伤害按
/// chunk 序聚合到 target Health（v1 单目标；一般 AI 仍走 Chase/AISystem）。
class SwarmSystem final : public ISystem {
public:
    const char* Name() const override { return "Swarm"; }
    void Tick(World& world, Scene& scene, float dt) override;

private:
    std::vector<float> chunkDamage_; // 每 chunk 近战伤害（固定 chunk 序归并）
};

/// #5 寻路：流场（M9 批⑤；ADR-021 D2/D4）——NavGoal 多源 BFS 积分场，
/// FlowFollower 双线性采样写 Velocity；变更触发 + ≤4 次/秒摊销重建。
/// 无 tilemap/无 FlowFollower = 早退（既有场景逐位不变，金回放零重录）。
class NavigationSystem final : public ISystem {
public:
    const char* Name() const override { return "Navigation"; }
    void Tick(World& world, Scene& scene, float dt) override;

    /// 重建摊销窗（tick；60Hz 下 15 ≙ ≤4 次/秒，03 §7/ADR-021 D4）
    static constexpr uint64_t kRebuildIntervalTicks = 15;

private:
    uint64_t ticks_ = 0;        // 系统 tick 计数（摊销窗；与帧号无关）
    uint64_t lastBuildTick_ = 0; // 最近一次重建的 ticks_
};

/// #6 分离力：同队 soft-collide 的 boids 式排斥（并行；读上一帧哈希邻居，
/// 只写自身 Velocity；密度上限衰减防堆爆）
class SeparationSystem final : public ISystem {
public:
    const char* Name() const override { return "Separation"; }
    void Tick(World& world, Scene& scene, float dt) override;

    float radius = 32.0f;          // 邻居判定半径（px）
    float strength = 140.0f;       // 分离加速度
    uint32_t densityCap = 12;      // 超过此有效邻居数按比例衰减力
    uint32_t maxNeighbors = 10;    // 每实体处理上限（密度截断，见实现注释）
    uint32_t scanBudget = 0;       // 每实体候选扫描上限（0 = 不限）；万人密度场由
                                   // Physics.Separation 尾参 opt-in，默认零漂移

private:
    // E4b（ADR-025 D2）：SwarmAgent 粗格密度分离（3×3 粗格 count/centroid；
    // 替代 50k 逐邻居查询；现有 boids 只处理非 SwarmAgent 实体）。
    struct CoarseCell {
        uint32_t count = 0;
        float sx = 0.0f, sy = 0.0f; // 位置和（质心 = /count）
    };
    std::vector<CoarseCell> coarse_; // 复用（容量只增）
    Vec2 coarseMin_{};
    int coarseW_ = 0, coarseH_ = 0;
    /// 返回 true = 本 tick 已消化全部 SwarmAgent（boids 段须跳过它们）；
    /// false = 不适用（无 SwarmAgent / 多队混场 / 非 soft-collide 队），
    /// SwarmAgent 留 boids 段按旧语义处理。
    bool SwarmSeparate(World& world, Scene& scene, float dt);
};

/// #7 移动积分：Velocity + Knockback 衰减 → Transform2D（并行；边界钳制）
class MovementSystem final : public ISystem {
public:
    const char* Name() const override { return "Movement"; }
    void Tick(World& world, Scene& scene, float dt) override;
};

/// #8 空间哈希重建（Movement 后、Hitbox 前——命中判新位置，AI 用旧位置）
class SpatialHashRebuildSystem final : public ISystem {
public:
    const char* Name() const override { return "SpatialHashRebuild"; }
    void Tick(World& world, Scene& scene, float dt) override;
};

/// #9 拾取：Collectible 磁吸（双侧取大触程）→ 飞行 → 触距入账 + Pickup 事件。
/// 收集者约定 = 持 XpProgress 的实体（VS 心智：唯玩家拾取）；磁吸直写 pos
/// （不经 Velocity——无 Movement/Separation 竞争）；不用 RNG（子流零扰动）
class PickupSystem final : public ISystem {
public:
    const char* Name() const override { return "Pickup"; }
    void Tick(World& world, Scene& scene, float dt) override;

    static constexpr float kPickupTouch = 8.0f; // 触距（px）：入账判定口径
};

/// #10 命中：投射物/Hazard → Team 判定 → 伤害/击退/Hit/Death 事件
class HitboxSystem final : public ISystem {
public:
    const char* Name() const override { return "Hitbox"; }
    void Tick(World& world, Scene& scene, float dt) override;
};

/// #11 触发器：Trigger2D 圆域差分 → Enter/Exit 事件（once 语义）
class TriggerSystem final : public ISystem {
public:
    const char* Name() const override { return "Trigger"; }
    void Tick(World& world, Scene& scene, float dt) override;
};

/// #12 数值：StatusEffects 计时/到期 + XpProgress 升级（幂曲线，资产化 M5）
class StatSystem final : public ISystem {
public:
    const char* Name() const override { return "Stat"; }
    void Tick(World& world, Scene& scene, float dt) override;
    // xpCurveK（xpToNext 增长系数）M6a 批② T4 提 World 级（ADR-012 D3；
    // World::XpCurveK()，默认 1.25 与原硬编码一致 = 金档零漂移）
};

/// #13 动画推进（M5 批③：ClipTable 帧映射 → curFrame/spriteId；clipId=0 或
/// 未命中 = M2 旧路径逐位不变——金档零漂移前提，M5.md §18。M6a 批①：换段队列
/// Play/Queue/CrossFade——先推进后判定，语义见实现头注）
class AnimatorSystem final : public ISystem {
public:
    const char* Name() const override { return "Animator"; }
    void Tick(World& world, Scene& scene, float dt) override;

private:
    bool warnedQueueMiss_ = false; // 换段目标未命中告警一次（World 级 = 每局一次）
};

/// #14 投射物回收：寿命/越界 → 销毁队列（并行）
class ProjectileLifetimeSystem final : public ISystem {
public:
    const char* Name() const override { return "ProjectileLifetime"; }
    void Tick(World& world, Scene& scene, float dt) override;

private:
    // 并行销毁意图 chunk 分桶（review 2026-10-02 #2；TargetBoard chunkTeams_ 同款
    // "只增不减"容量策略）：worker 内直接 Destroy 的入队序 = 互斥锁获取序，跨线程
    // 漂移 → CommitDestroys 提交序漂移 → 池布局/槽回收序不定（03 §4 契约第 3 条）
    std::vector<std::vector<Entity>> chunkIntents_;
};

/// #15 C# 批量系统：M3（IForEachSystem 块回调）；占位
class CSharpBatchSystem final : public ISystem {
public:
    const char* Name() const override { return "CSharpBatch"; }
    void Tick(World& world, Scene& scene, float dt) override;
};

/// #16 动画状态机评估（M6a 批② T3d；ADR-013 D1 决策层）：AnimGraph 绑定的
/// controller 出边评估 → 写 Animator2D（Play 语义直写，清在途队列）。排 C# 批量
/// 之后（读当 tick 脚本写的 AnimParams）、写完由下一 tick #13 消费——与脚本直写
/// Play 完全同拍，回放语义零新增例外。不消费 RNG（不占子流，尾插不移位既有 id）。
/// 当前状态 = 换段消费后的 clipId 经集绑定反查（ClipTable::NameOfClip），无逐帧
/// 累加图状态；trigger 评估命中即清。脚本直写优先于图：段被 Play 到集外/词表外
/// clip = 图让位（不抢回）。反查热路径走 F10 直映射缓存（稳态零字符串操作）。
class AnimGraphSystem final : public ISystem {
public:
    const char* Name() const override { return "AnimGraph"; }
    void Tick(World& world, Scene& scene, float dt) override;

private:
    bool warnedBindingMiss_ = false; // 图目标状态缺绑告警一次（World 级）
    bool warnedStateMiss_ = false;   // 当前段反查词表失败告警一次

    /// F10 热路径缓存：(setId<<32|controllerGuid) → {clipId → states 下标} 直映射。
    /// 两表为 Play 快照（装载后冻结），epoch 任一变（换 Play/重装载）= 缓存整
    /// 作废重建；映射语义与旧链（NameOfClip→StateIndex）逐位一致——首段名胜 +
    /// states 序首同名下标胜，均由 RegisterSet 去重与构建序保证。
    uint32_t clipEpoch_ = 0, ctrlEpoch_ = 0;
    std::unordered_map<uint64_t, std::unordered_map<uint32_t, int32_t>> clipToState_;
    /// 取（或惰性建）该 (setId,controllerGuid) 的直映射
    const std::unordered_map<uint32_t, int32_t>& StateMapFor(const ClipTable& clips,
                                                             const ControllerDef& ctrl,
                                                             uint32_t setId,
                                                             uint32_t ctrlGuid);
};

/// #16.5 属性补间推进（A 档 tween，2026-09-28）：World.Tweens 表消费——推进 +
/// 经 FieldMeta 偏移直写组件字段 + Once 完成入队 TweenFinished。插 AnimGraph 后、
/// 事件派发前：脚本（CSharpBatch）当 tick 发起的补间**本 tick 即首写**；存活
/// tween 拥有字段（同帧脚本写被覆写——瞬时指令最近者终审，与 Animator 的
/// "持久档面脚本终审"相反但同族自洽，语义见 03 §8.3）；完成事件当帧派发。
/// 不消费 RNG（不占子流，尾插不移位既有 id）。空表早退 = 基准场零成本零漂移。
class TweenSystem final : public ISystem {
public:
    const char* Name() const override { return "Tween"; }
    void Tick(World& world, Scene& scene, float dt) override;
};

/// #16.7 音频通道提交 + 2D 声源空间化（M6c 批②，ADR-015 M3/M5）：World.Audio
/// 命令统一提交 AudioEngine（C# 当 tick staging 的播放/控制/BGM 槽/暂停在此
/// 落地）；AudioSource 组件绑定生命周期（playOnStart 起播一次/实体亡或组件摘
/// 停/换片重绑）+ 逐 tick 监听器衰减声像热更。只读 AudioSource+Transform+World
/// 监听器/命令表——零 RNG（不占子流，尾插不移位既有 id）、零 ECS 写（绑定表 =
/// 系统局部）→ 自身零哈希漂移；基准场零 AudioSource/零音频调用 = 空转零成本。
class AudioSystem final : public ISystem {
public:
    const char* Name() const override { return "Audio"; }
    void Tick(World& world, Scene& scene, float dt) override;

private:
    struct SourceBinding {
        Entity e{};
        uint32_t engineVoice = 0; // 0 = 已停/一次性放完（记账防 playOnStart 重触发）
        uint64_t clipGuid = 0;
    };
    std::vector<SourceBinding> bindings_; // 系统局部（非 ECS 非 World 通道，不入 StateHash）
    bool warnedClipMiss_ = false;         // clipGuid 解析失败告警一次（作者错误）
};

/// #17 事件派发：帧末批量派发给事件汇后清空（M3 换 C# 桥端）
class ScriptEventDispatchSystem final : public ISystem {
public:
    const char* Name() const override { return "ScriptEventDispatch"; }
    void Tick(World& world, Scene& scene, float dt) override;

private:
    std::vector<EventPacket> dispatchBuf_; // 派发快照（跨帧复用；与队列底层分离）
};

// ---- Essential -------------------------------------------------------------

/// #17 销毁提交：两阶段销毁的统一提交点（Essential 阶段）
class DestroyCommitSystem final : public ISystem {
public:
    const char* Name() const override { return "DestroyCommit"; }
    SystemStage Stage() const override { return SystemStage::Essential; }
    void Tick(World& world, Scene& scene, float dt) override;
};

} // namespace lemon::ecs
