// Lemon 引擎 — ECS → RenderableManager 场景提取实现（M7a 批③ 自 Editor
// ViewportRenderer 搬家，逐行同源）
#include "Renderer/SceneExtractor.h"

#include <algorithm>

#include "Components/CoreComponents.h"
#include "Components/LightComponents.h"
#include "Components/RenderComponents.h"
#include "Core/Log.h"
#include "ECS/Hierarchy.h"
#include "ECS/Scene.h"
#include "ECS/Tilemap.h" // M9 批②：chunk 烘焙通道

namespace lemon::renderer {

namespace {
/// 脏 chunk 重建预算（ADR-021 D1：≤4/帧防尖峰；02 §5 口径平移）
constexpr uint32_t kChunkRebuildBudget = 4;
} // namespace

void SceneExtractor::Extract(ecs::Scene& s, const AtlasRegistry& atlas,
                             RenderableManager& rm) {
    // 内核 #4：场景对象变化（新建/打开/Play 切换 → Scene 指针不同）→ 映射全失效
    const uint64_t stamp = (uint64_t)(uintptr_t)&s;
    if (stamp != lastSceneStamp_) {
        for (SlotMap& sl : ridBySlot_)
            if (sl.rid) rm.Destroy(sl.rid);
        std::fill(ridBySlot_.begin(), ridBySlot_.end(), SlotMap{});
        for (SlotMap& sl : lightBySlot_) // 光/blob 通道同款失效（M8 批②）
            if (sl.rid) rm.DestroyLight(sl.rid);
        std::fill(lightBySlot_.begin(), lightBySlot_.end(), SlotMap{});
        for (SlotMap& sl : blobBySlot_)
            if (sl.rid) rm.DestroyBlob(sl.rid);
        std::fill(blobBySlot_.begin(), blobBySlot_.end(), SlotMap{});
        for (auto& chunkList : tileChunksByLayer_) // tilemap chunk 同款失效（M9 批②）
            for (TileChunk& c : chunkList)
                for (uint32_t rid : c.rids) rm.Destroy(rid);
        tileChunksByLayer_.clear();
        boundTilemap_ = nullptr;
        boundTilemapGen_ = ~0ull;
        boundLayerCount_ = 0;
        lastSceneStamp_ = stamp;
    }

    rm.BeginSimTick();
    const uint64_t epoch = ++extractEpoch_;
    // 容量随实体池只增（entt index < 池 capacity；回收槽 tombstone 留池内）
    const size_t wantSlots = s.Pool<entt::entity>().capacity() + 1;
    if (ridBySlot_.size() < wantSlots) ridBySlot_.resize(wantSlots);
    if (lightBySlot_.size() < wantSlots) lightBySlot_.resize(wantSlots);
    if (blobBySlot_.size() < wantSlots) blobBySlot_.resize(wantSlots);
    for (auto [ent, tf, sr] : s.View<ecs::Transform2D, ecs::SpriteRenderer>().each()) {
        (void)tf;
        ecs::Entity e = ecs::Scene::FromEntt(ent);
        if (!(sr.flags & ecs::kSrEnabled)) continue;
        // 悬空引用（资产已删/未导入）：不建 renderable（Inspector 槽红显 + 体检红字；
        // GetSprite 越界断言的编辑器侧防线）。空洞号（退役资产）同理不渲染
        if (!atlas.IsValidSprite(sr.spriteId)) continue;

        // 世界变换（内核 #1 消费端；链异常回退本地，保持可渲染）
        ecs::WorldTransform2D wt{};
        if (!ecs::ComputeWorldTransform(s, e, wt)) {
            wt.pos = tf.pos;
            wt.rot = tf.rot;
            wt.scale = tf.scale;
        }
        // 位索引映射（2026-09-26 渲染提取批）：unordered_map find（五万实体 ~1ms/帧）
        // → 直下标 + version 校验。同槽 version 不同 = 回收后的新一代实体：上一代
        // 已死但其 rid 尚未走差集释放，就地回收防泄漏
        // M12 批②（ADR-026 D3）：按 Y 排序的精灵 order = 世界 Y（每帧随推），手填
        // sortOrder 失效；未勾 = 原路径逐位不变
        const int16_t order =
            (sr.flags & ecs::kSrYSort) ? YSortOrderOf(wt.pos.y) : sr.sortOrder;
        const uint32_t idx = ecs::Scene::EnttIndex(e);
        LEMON_ASSERT(idx < ridBySlot_.size(), "slot array must cover entity pool");
        const uint32_t ver = ecs::Scene::EnttVersion(e);
        SlotMap& slot = ridBySlot_[idx];
        const bool freshSlot = slot.rid == 0 || slot.version != ver;
        if (freshSlot) {
            if (slot.rid) rm.Destroy(slot.rid);
            slot.rid = rm.Create({.spriteId = sr.spriteId,
                                  .colorBits = sr.colorRGBA,
                                  .sortingLayer = sr.sortingLayer,
                                  .order = order,
                                  .blend = (uint8_t)renderer::BlendKind::Alpha,
                                  .filter = (uint8_t)renderer::FilterKind::Linear,
                                  .flags = (uint8_t)(sr.flags & ecs::kSrFlipMask)});
            slot.version = ver;
        }
        slot.lastSeen = epoch;
        // 整包一次寻址推送：逐 setter ×N 实体是大场提取的纯耗成分
        rm.SetAll(slot.rid, sr.spriteId, sr.colorRGBA, sr.sortingLayer, order,
                  wt.pos, wt.rot, wt.scale,
                  (uint8_t)(sr.flags & ecs::kSrFlipMask)); // M8.5 批⑰ G-21：翻面位
        // 每帧随推——原只在 freshSlot Create 采样一次，运行时改朝向被冻结
        //（一帧竞速决定生死：脚本附加晚于提取首见 = 永久不翻，真人局全输）
        // 新建/换代槽首帧基线对齐（复审 2b）：插值开启（alpha<1）时免从 Create 缺省
        // 原点拉丝——spawn 密集场（Spawner/弹幕）每帧都有新槽
        if (freshSlot) rm.SnapPrev(slot.rid);
    }
    // 内核 #2：销毁/禁用差集 → renderable 释放（纪元比对；含空槽全容量顺序扫）
    for (SlotMap& slot : ridBySlot_) {
        if (slot.rid && slot.lastSeen != epoch) {
            rm.Destroy(slot.rid);
            slot = SlotMap{};
        }
    }

    // ---- tilemap chunk 通道（M9 批②，ADR-021 D1；M12 批③ 逐层——ADR-027 D1/D4/
    //      D12：路径 A chunk 烘焙精灵实例；编辑器/运行时经本提取器同路径。脏判定 =
    //      逐层 chunkEpoch ≠ 消费侧已烘代数；重建 ≤4/帧、层数组序 + chunk 下标序
    //      （确定性）；瓦 quad 中心锚定、cell/nativePx 缩放（D-②f）；层 order 参与
    //      精确排序；未画哨兵 / 悬空瓦不建 renderable；disabled / unresolved 层不烘焙）
    const ecs::TilemapData* tm = s.Tilemap();
    const uint64_t tmGen = s.TilemapGen();
    const uint32_t layerCount = tm ? tm->LayerCount() : 0;
    // review 2026-11-10（M9-b5-R1）：ResolveTilemap 失败只置逐层 resolved=false，不
    // bump Scene::TilemapGen——若只在「指针+gen 变化」时清理，旧 chunk rids 会继续画。
    // 失效态（无图 / 未解析 / 层数变化）统一销毁；恢复解析时 chunkEpoch 代数已 bump，
    // 自然全量重烘。层序变化走逐 chunk order 比对（不依赖内容代数）。
    if (!tm || tm != boundTilemap_ || tmGen != boundTilemapGen_ ||
        layerCount != boundLayerCount_) {
        for (auto& chunkList : tileChunksByLayer_)
            for (TileChunk& c : chunkList)
                for (uint32_t rid : c.rids) rm.Destroy(rid);
        tileChunksByLayer_.clear();
        boundTilemap_ = tm;
        boundTilemapGen_ = tmGen;
        boundLayerCount_ = layerCount;
    }
    lastChunkRebuilds_ = 0;
    if (tm && layerCount > 0) {
        if (tileChunksByLayer_.size() != layerCount) tileChunksByLayer_.resize(layerCount);
        const uint32_t nch = tm->chunksX * tm->chunksY;
        const size_t cellCount = (size_t)tm->w * tm->h;
        uint32_t budget = kChunkRebuildBudget;
        for (uint32_t li = 0; li < layerCount && budget > 0; ++li) {
            const ecs::TilemapLayer& layer = tm->layers[li];
            std::vector<TileChunk>& chunks = tileChunksByLayer_[li];
            const bool usable =
                layer.enabled && layer.resolved && nch > 0 && layer.tiles.size() == cellCount &&
                layer.chunkEpoch.size() == (size_t)nch;
            if (!usable) {
                for (TileChunk& c : chunks)
                    for (uint32_t rid : c.rids) rm.Destroy(rid);
                chunks.clear();
                continue;
            }
            if (chunks.size() != nch) {
                for (TileChunk& c : chunks)
                    for (uint32_t rid : c.rids) rm.Destroy(rid);
                chunks.clear();
                chunks.resize(nch);
            }
            for (uint32_t ci = 0; ci < nch && budget > 0; ++ci) {
                TileChunk& c = chunks[ci];
                if (c.epoch != 0 && c.epoch == layer.chunkEpoch[ci] &&
                    c.order == layer.order)
                    continue;
                for (uint32_t rid : c.rids) rm.Destroy(rid);
                c.rids.clear();
                const uint32_t x0 = (ci % tm->chunksX) * ecs::kTilemapChunk;
                const uint32_t y0 = (ci / tm->chunksX) * ecs::kTilemapChunk;
                const uint32_t x1 = std::min(x0 + ecs::kTilemapChunk, tm->w);
                const uint32_t y1 = std::min(y0 + ecs::kTilemapChunk, tm->h);
                for (uint32_t y = y0; y < y1; ++y) {
                    for (uint32_t x = x0; x < x1; ++x) {
                        const uint32_t tile = layer.tiles[(size_t)y * tm->w + x];
                        // 哨兵 = 未画；越域防御：resolved 蕴含 tiles 值 < tileset 数
                        //（ResolveTilemap 二级校验），手工构造/陈旧缓存的坏值在此跳过
                        if (tile == ecs::kNoTile || tile >= layer.tileSpriteIds.size())
                            continue;
                        const uint32_t spriteId = layer.tileSpriteIds[tile];
                        if (!atlas.IsValidSprite(spriteId)) continue;
                        const SpriteInfo& spr = atlas.GetSprite(spriteId);
                        const uint32_t rid = rm.Create(
                            {.spriteId = spriteId,
                             .colorBits = 0xFFFFFFFFu,
                             .sortingLayer = 0,
                             .order = layer.order,
                             .blend = (uint8_t)BlendKind::Alpha,
                             .filter = (uint8_t)FilterKind::Linear,
                             .flags = 0});
                        float px, py;
                        tm->CellCenter((int32_t)x, (int32_t)y, px, py);
                        rm.SetAll(rid, spriteId, 0xFFFFFFFFu, 0, layer.order,
                                  Vec2{px, py}, 0.0f,
                                  Vec2{(float)tm->cell / spr.widthPx,
                                       (float)tm->cell / spr.heightPx},
                                  0);
                        rm.SnapPrev(rid); // 静态瓦首帧基线对齐（免原点拉丝）
                        c.rids.push_back(rid);
                    }
                }
                c.epoch = layer.chunkEpoch[ci];
                c.order = layer.order;
                ++lastChunkRebuilds_;
                --budget;
            }
        }
    }

    // ---- 光/blob 通道（M8 批②，ADR-019 M1：镜像 sprite 槽位语义——位索引 +
    //      version 防回收串槽 + 纪元差集释放；悬空 maskSprite 不阻断提取——
    //      渲染期回退 = Prepare dropped + 一次性 WARN，批③ 落地）----
    for (auto [ent, tf, lt] : s.View<ecs::Transform2D, ecs::Light2D>().each()) {
        if (!(lt.flags & ecs::kLightEnabled)) continue;
        ecs::Entity e = ecs::Scene::FromEntt(ent);
        ecs::WorldTransform2D wt{};
        if (!ecs::ComputeWorldTransform(s, e, wt)) {
            wt.pos = tf.pos;
            wt.rot = tf.rot;
            wt.scale = tf.scale;
        }
        const uint32_t idx = ecs::Scene::EnttIndex(e);
        LEMON_ASSERT(idx < lightBySlot_.size(), "slot array must cover entity pool");
        const uint32_t ver = ecs::Scene::EnttVersion(e);
        SlotMap& slot = lightBySlot_[idx];
        const bool freshSlot = slot.rid == 0 || slot.version != ver;
        if (freshSlot) {
            if (slot.rid) rm.DestroyLight(slot.rid);
            slot.rid = rm.CreateLight();
            slot.version = ver;
        }
        slot.lastSeen = epoch;
        LightItem it{};
        it.posX = wt.pos.x;
        it.posY = wt.pos.y;
        it.rot = wt.rot;
        it.type = lt.type;
        it.blend = lt.blend;
        it.color = lt.color;
        it.intensity = lt.intensity;
        it.range = lt.range;
        it.angle = lt.angle;
        it.innerRatio = lt.innerRatio;
        it.maskSprite = lt.maskSprite;
        rm.SetLightAll(slot.rid, it);
        if (freshSlot) rm.SnapPrevLight(slot.rid);
    }
    for (SlotMap& slot : lightBySlot_) {
        if (slot.rid && slot.lastSeen != epoch) {
            rm.DestroyLight(slot.rid);
            slot = SlotMap{};
        }
    }

    for (auto [ent, tf, bs] : s.View<ecs::Transform2D, ecs::BlobShadow2D>().each()) {
        // opacity≤0 = 关（M8 批③）：BlobShadow2D 无 flags 字段，opacity 归零即
        // "本 blob 不存在"——镜像 kLightEnabled 滤除；blob-only 场景全归零 ⇒ 关灯
        // 帧 gate（AliveBlobCount==0）正确回落无光照原路径
        if (bs.opacity <= 0.0f) continue;
        (void)tf;
        ecs::Entity e = ecs::Scene::FromEntt(ent);
        ecs::WorldTransform2D wt{};
        if (!ecs::ComputeWorldTransform(s, e, wt)) {
            wt.pos = tf.pos;
            wt.rot = tf.rot;
            wt.scale = tf.scale;
        }
        const uint32_t idx = ecs::Scene::EnttIndex(e);
        LEMON_ASSERT(idx < blobBySlot_.size(), "slot array must cover entity pool");
        const uint32_t ver = ecs::Scene::EnttVersion(e);
        SlotMap& slot = blobBySlot_[idx];
        const bool freshSlot = slot.rid == 0 || slot.version != ver;
        if (freshSlot) {
            if (slot.rid) rm.DestroyBlob(slot.rid);
            slot.rid = rm.CreateBlob();
            slot.version = ver;
        }
        slot.lastSeen = epoch;
        BlobItem it{};
        it.posX = wt.pos.x;
        it.posY = wt.pos.y;
        it.radius = bs.radius;
        it.aspect = bs.aspect;
        it.offsetY = bs.offsetY;
        it.opacity = bs.opacity;
        rm.SetBlobAll(slot.rid, it);
        if (freshSlot) rm.SnapPrevBlob(slot.rid);
    }
    for (SlotMap& slot : blobBySlot_) {
        if (slot.rid && slot.lastSeen != epoch) {
            rm.DestroyBlob(slot.rid);
            slot = SlotMap{};
        }
    }
}

void RenderExtractSystem::Tick(ecs::World& world, ecs::Scene& scene, float dt) {
    (void)world;
    (void)dt; // 提取不消费时间（插值系数归渲染侧）
    extractor_.Extract(scene, atlas_, rm_);
}

} // namespace lemon::renderer
