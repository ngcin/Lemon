#include "Renderer/Renderable.h"

#include <algorithm>
#include <cstring>

#include "Core/JobSystem.h"
#include "Core/Log.h"
#include "Renderer/Atlas.h"

namespace lemon::renderer {

namespace {
// E5：并行提取的 chunk 粒度——256 实体一 chunk（局部键表 64 键）；每任务吃 8 个
// chunk（≈2048 实体），任务数 ~25 @50k，远低于逐 chunk 的 196 个 packaged_task 开销
constexpr uint32_t kChunkGrain = 8;
// ADR-026：order 是 int16，偏置后占 16 位（sortKey 的 [24, 40)）——计数排序值域
constexpr uint32_t kOrderDomain = 65536;
inline uint32_t BiasedOrderOf(const SpritePacket& p) {
    return (uint32_t)((p.sortKey >> 24) & 0xFFFFull);
}
} // namespace

uint32_t RenderableManager::Create(const RenderableDesc& desc) {
    LEMON_ASSERT(desc.spriteId != 0, "renderable needs spriteId");
    // 批键位宽防御（blend:4 bit 可存 0–15，但 SpriteBatcher 只有 4 条管线/2 个采样器槽）：
    // 序列化数据驱动的越界值在此钳回合法域，否则 Record 端 pipelines_[blend] 越界读
    RenderableDesc sane = desc;
    if (sane.blend > (uint8_t)BlendKind::Multiply || sane.filter > (uint8_t)FilterKind::Point) {
        if (!warnedSanitize_) {
            warnedSanitize_ = true;
            LEMON_WARN("renderable desc blend/filter out of range (blend=%u filter=%u) — clamped",
                       sane.blend, sane.filter);
        }
        sane.blend &= 3u;
        sane.filter &= 1u;
    }
    uint32_t id;
    if (!free_.empty()) {
        id = free_.back();
        free_.pop_back();
    } else {
        entries_.emplace_back();
        id = (uint32_t)entries_.size();
    }
    Entry& e = entries_[id - 1];
    e = Entry{};
    e.desc = sane;
    e.alive = 1;
    e.seq = nextSeq_++;
    e.curScale = {1, 1};
    e.prevScale = {1, 1};
    ++alive_;
    ++simVersion_; // 提取缓存失效（暂停态无 BeginSimTick，新实体也须立即可见；与 Destroy 对齐）
    return id;
}

void RenderableManager::Destroy(uint32_t id) {
    if (id == kInvalid || id > entries_.size()) return;
    Entry& e = entries_[id - 1];
    LEMON_ASSERT(e.alive, "double destroy");
    e.alive = 0;
    free_.push_back(id);
    --alive_;
    ++simVersion_; // 提取缓存失效
}

void RenderableManager::SetSprite(uint32_t id, uint32_t spriteId) {
    auto& e = entries_[id - 1];
    LEMON_ASSERT(e.alive, "dead renderable");
    e.desc.spriteId = spriteId;
}

void RenderableManager::SetColor(uint32_t id, uint32_t colorBits) {
    auto& e = entries_[id - 1];
    LEMON_ASSERT(e.alive, "dead renderable");
    e.desc.colorBits = colorBits;
}

void RenderableManager::SetSort(uint32_t id, uint8_t layer, int16_t order) {
    auto& e = entries_[id - 1];
    LEMON_ASSERT(e.alive, "dead renderable");
    e.desc.sortingLayer = layer;
    e.desc.order = order;
}

void RenderableManager::SetAll(uint32_t id, uint32_t spriteId, uint32_t colorBits,
                               uint8_t layer, int16_t order, Vec2 pos, float rotRad,
                               Vec2 scale, uint8_t flags) {
    Entry& e = entries_[id - 1];
    LEMON_ASSERT(e.alive, "dead renderable");
    e.desc.spriteId = spriteId;
    e.desc.colorBits = colorBits;
    e.desc.sortingLayer = layer;
    e.desc.order = order;
    e.desc.flags = flags; // M8.5 批⑰ G-21：翻面位每帧随推（原冻结在 Create 帧值）
    e.curPos = pos;
    e.curRot = rotRad;
    e.curScale = scale;
}

void RenderableManager::SnapPrev(uint32_t id) {
    Entry& e = entries_[id - 1];
    LEMON_ASSERT(e.alive, "dead renderable");
    e.prevPos = e.curPos;
    e.prevRot = e.curRot;
    e.prevScale = e.curScale;
}

void RenderableManager::BeginSimTick() {
    for (auto& e : entries_)
        if (e.alive) {
            e.prevPos = e.curPos;
            e.prevRot = e.curRot;
            e.prevScale = e.curScale;
        }
    for (auto& e : lightEntries_) // 光通道同款双缓冲（M8 批②；脚本驱动的移动灯
        if (e.alive) {            // 与精灵同插值语义）
            e.prevPos = e.curPos;
            e.prevRot = e.curRot;
        }
    for (auto& e : blobEntries_)
        if (e.alive) e.prevPos = e.curPos;
    ++simVersion_;
}

void RenderableManager::SetTransform(uint32_t id, Vec2 pos, float rotRad, Vec2 scale) {
    Entry& e = entries_[id - 1];
    LEMON_ASSERT(e.alive, "dead renderable");
    e.curPos = pos;
    e.curRot = rotRad;
    e.curScale = scale;
}

void RenderableManager::SetViewport(Vec2 center, float halfW, float halfH, float margin) {
    viewport_ = Rect::FromCenterHalf(center, halfW, halfH).Expanded(margin);
    hasViewport_ = true;
    ++viewportVersion_;
}

void RenderableManager::ClearViewport() {
    hasViewport_ = false;
    ++viewportVersion_;
}

void RenderableManager::SetExtractView(const Rect& view) {
    if (hasExtractView_ && view.min.x == extractView_.min.x &&
        view.min.y == extractView_.min.y && view.max.x == extractView_.max.x &&
        view.max.y == extractView_.max.y)
        return; // 同一视图（暂停/静止场景）不失效准备缓存
    extractView_ = view;
    hasExtractView_ = true;
    ++extractViewVersion_;
}

void RenderableManager::ClearExtractView() {
    if (!hasExtractView_) return;
    hasExtractView_ = false;
    ++extractViewVersion_;
}

std::span<const SpritePacket> RenderableManager::Extract(const AtlasRegistry& atlas, float alpha,
                                                          JobSystem* jobs) {
    // 缓存命中：模拟未动 + 视口未动 + 同 alpha（暂停/静止场景零成本，Luma 同款）
    if (builtSimVersion_ == simVersion_ && builtViewportVersion_ == viewportVersion_ &&
        builtExtractVersion_ == extractViewVersion_ && builtAlpha_ == alpha &&
        !packets_.empty()) {
        return std::span<const SpritePacket>(packets_.data(), packetsVisible_);
    }

    // ---- 帧内共享段（per (simVersion, alpha) 缓存，双视口复用）------------------
    // 有效性/插值/键归类/sortKey 与视口无关；第二视口免全量重算。键桶化同原方案：
    // 单遍生成 + 槽缓存；order 全零时桶内池序即稳定序，免排序。
    // E5（ADR-025 D3）：准备段按固定 256 实体 chunk 并行——每个实体写自身
    // prepared_[索引]（无效 = slot 0xFF 哨兵），chunk 内独立键表，随后按 chunk
    // 序串行归并到全局 slots_（= 实体序；槽号/包序/排序结果与串行逐位相同；
    // jobs=nullptr = 单 chunk 串行）。归并只做槽号重映射，不做整表搬运。
    if (preparedSimVersion_ != simVersion_ || preparedAlpha_ != alpha ||
        preparedExtractVersion_ != extractViewVersion_ || prepared_.empty()) {
        // 串行档（jobs=nullptr）= 单 chunk（局部键表 64 键 = 全局上限，首见序同）；
        // 避免为兼容并行而给 samples/单测加逐 256 chunk 的归并开销
        const uint32_t prepSpan =
            jobs ? kPrepChunk : (uint32_t)std::max<size_t>(entries_.size(), 1);
        const uint32_t chunkCount =
            (uint32_t)((entries_.size() + prepSpan - 1) / prepSpan);
        if (prepChunks_.size() < chunkCount) prepChunks_.resize(chunkCount);
        if (prepared_.size() < entries_.size()) prepared_.resize(entries_.size());
        auto fillChunk = [&](uint32_t cb, uint32_t ce) { // 具名局部：FunctionRef 限左值
            for (uint32_t ci = cb; ci < ce; ++ci) {
                PrepChunk& ch = prepChunks_[ci];
                ch.keyCount = 0;
                ch.dropped = 0;
                const size_t e0 = (size_t)ci * prepSpan;
                const size_t e1 = std::min(e0 + (size_t)prepSpan, entries_.size());
                for (size_t i = e0; i < e1; ++i) {
                    const Entry& e = entries_[i];
                    Prepared& pr = prepared_[i];
                    if (!e.alive || !atlas.IsValidSprite(e.desc.spriteId)) {
                        pr.slot = 0xFF; // 哨兵：本帧不产包（归并/剔除段跳过）
                        continue;
                    }
                    const SpriteInfo& spr = atlas.GetSprite(e.desc.spriteId);
                    const Vec2 pos = math::Lerp(e.prevPos, e.curPos, alpha);
                    const float rot = math::Lerp(e.prevRot, e.curRot, alpha);
                    const Vec2 scale = math::Lerp(e.prevScale, e.curScale, alpha);

                    // E5：提炼视图粗剔（多视口并集 + margin）——不在此视图内的实体
                    // 不进入键表/包（Renderable 状态照由提取器更新，插值基线不破）
                    if (hasExtractView_) {
                        const float radX = 0.5f * std::fabs(scale.x * spr.widthPx);
                        const float radY = 0.5f * std::fabs(scale.y * spr.heightPx);
                        const float r = rot != 0.0f ? std::sqrt(radX * radX + radY * radY)
                                                    : std::max(radX, radY);
                        if (pos.x + r < extractView_.min.x || pos.x - r > extractView_.max.x ||
                            pos.y + r < extractView_.min.y || pos.y - r > extractView_.max.y) {
                            pr.slot = 0xFF;
                            continue;
                        }
                    }

                    // 批键 = 图集页 × 混合 × 过滤 × 层（order 不进键——ADR-026 D2：
                    // 先排序后合段，同页不同 order 的相邻包可合一批）
                    uint32_t li = 0;
                    while (li < ch.keyCount) {
                        const KeyDesc& kd = ch.keys[li];
                        if (kd.atlasIndex == spr.atlasIndex && kd.key.blend == e.desc.blend &&
                            kd.key.filter == e.desc.filter &&
                            kd.key.layer == e.desc.sortingLayer)
                            break;
                        ++li;
                    }
                    if (li == ch.keyCount) {
                        if (ch.keyCount >= kMaxSpriteKeys) { // 局部键表满：归并时统一计丢弃
                            ++ch.dropped;
                            pr.slot = 0xFF;
                            continue;
                        }
                        ch.keys[li].key = MakeBatchKey(spr.atlasIndex, (BlendKind)e.desc.blend,
                                                       (FilterKind)e.desc.filter,
                                                       e.desc.sortingLayer);
                        ch.keys[li].atlasIndex = spr.atlasIndex;
                        ++ch.keyCount;
                    }

                    pr.p.sortKey =
                        ((uint64_t)e.desc.sortingLayer << 56) |
                        ((ch.keys[li].key.hash >> 45) & 0xFFFFull) << 40 |
                        ((uint64_t)(uint32_t)(e.desc.order + 32768) << 24) |
                        ((uint64_t)e.seq & 0xFFFFFFull);
                    pr.p.key = ch.keys[li].key;
                    pr.p.spriteId = e.desc.spriteId;
                    pr.p.colorBits = e.desc.colorBits;
                    pr.p.flags = e.desc.flags;
                    pr.p.posX = pos.x;
                    pr.p.posY = pos.y;
                    pr.p.rot = rot;
                    pr.p.scaleX = scale.x * spr.widthPx;
                    pr.p.scaleY = scale.y * spr.heightPx;
                    pr.radX = 0.5f * scale.x * spr.widthPx;
                    pr.radY = 0.5f * scale.y * spr.heightPx;
                    pr.slot = (uint8_t)li; // 局部槽位；归并后重映射为全局槽号
                }
            }
        };
        if (jobs && chunkCount > 0) {
            jobs->ParallelFor(chunkCount, kChunkGrain, fillChunk);
        } else {
            fillChunk(0, chunkCount);
        }

        // 串行归并（chunk 序 = 实体序）：局部键 → 全局槽号 + 桶序/快路径统计
        slotCount_ = 0;
        stats_.droppedSprites = 0;
        uint8_t localToGlobal[kMaxSpriteKeys];
        for (uint32_t ci = 0; ci < chunkCount; ++ci) {
            PrepChunk& ch = prepChunks_[ci];
            for (uint32_t li = 0; li < ch.keyCount; ++li) {
                const KeyDesc& kd = ch.keys[li];
                uint32_t si = 0;
                while (si < slotCount_ &&
                       !(slots_[si].key.blend == kd.key.blend &&
                         slots_[si].key.filter == kd.key.filter &&
                         slots_[si].key.layer == kd.key.layer &&
                         slots_[si].atlasIndex == kd.atlasIndex))
                    ++si;
                if (si == slotCount_) {
                    if (slotCount_ >= kMaxSpriteKeys) { // 全局键表满（合并后超限）
                        localToGlobal[li] = 0xFF;
                        continue;
                    }
                    slots_[si] = KeySlot{};
                    slots_[si].key = kd.key;
                    slots_[si].atlasIndex = kd.atlasIndex;
                    ++slotCount_;
                }
                localToGlobal[li] = (uint8_t)si;
            }
            stats_.droppedSprites += ch.dropped;
            const size_t e0 = (size_t)ci * prepSpan;
            const size_t e1 = std::min(e0 + (size_t)prepSpan, entries_.size());
            for (size_t i = e0; i < e1; ++i) {
                Prepared& pr = prepared_[i];
                if (pr.slot == 0xFF) continue;
                const uint8_t g = localToGlobal[pr.slot];
                if (g == 0xFF) {
                    ++stats_.droppedSprites;
                    pr.slot = 0xFF;
                    continue;
                }
                pr.slot = g;
                KeySlot& sl = slots_[g];
                const uint32_t ord = BiasedOrderOf(pr.p);
                if (sl.count == 0)
                    sl.firstOrder = ord;
                else if (ord != sl.firstOrder)
                    sl.orderUniform = false;
                if (ord < sl.minOrder) sl.minOrder = ord;
                ++sl.count;
            }
        }
        if (stats_.droppedSprites > 0 && !dropWarned_) { // 只响一次（同旧口径）
            dropWarned_ = true;
            LEMON_WARN("sprite key table full (%u combos) — extra sprites "
                       "dropped from render (see stats.droppedSprites)",
                       kMaxSpriteKeys);
        }
        preparedSimVersion_ = simVersion_;
        preparedAlpha_ = alpha;
        preparedExtractVersion_ = extractViewVersion_;
    }

    // ---- per-viewport 段：剔除 + 计数 + 分桶 + 全局排序 -------------------------
    // E5：剔除/计数与分桶搬运按准备段同一 chunk 切分并行（逐 chunk 私有计数行 +
    // 串行前缀 = 桶内固定实体序；scatter 只写自身目标位，结果与串行逐位相同）。
    const uint32_t prepCount = (uint32_t)prepared_.size();
    const uint32_t chunkCount = (prepCount + kPrepChunk - 1) / kPrepChunk;
    if (packets_.size() < prepCount) packets_.resize(prepCount);
    if (visible_.size() < prepCount) visible_.resize(prepCount);
    if (chunkSlotCounts_.size() < (size_t)chunkCount * kMaxSpriteKeys)
        chunkSlotCounts_.resize((size_t)chunkCount * kMaxSpriteKeys);
    if (chunkCulled_.size() < chunkCount) chunkCulled_.resize(chunkCount);
    stats_.culled = 0;
    packetsVisible_ = 0;
    for (uint32_t si = 0; si < slotCount_; ++si) slots_[si].count = 0;
    if (prepCount == 0 || slotCount_ == 0) {
        stats_.visible = 0;
        stats_.segments = 0;
        builtSimVersion_ = simVersion_;
        builtViewportVersion_ = viewportVersion_;
        builtExtractVersion_ = extractViewVersion_;
        builtAlpha_ = alpha;
        return {};
    }

    auto countChunk = [&](uint32_t cb, uint32_t ce) { // 剔除 + 逐 chunk 槽计数
        for (uint32_t ci = cb; ci < ce; ++ci) {
            uint32_t* row = &chunkSlotCounts_[(size_t)ci * kMaxSpriteKeys];
            for (uint32_t si = 0; si < slotCount_; ++si) row[si] = 0;
            const size_t e0 = (size_t)ci * kPrepChunk;
            const size_t e1 = std::min(e0 + (size_t)kPrepChunk, prepared_.size());
            uint32_t culled = 0;
            for (size_t i = e0; i < e1; ++i) {
                const Prepared& pr = prepared_[i];
                if (pr.slot == 0xFF) {
                    visible_[i] = 0; // 无效/丢弃/局部键表满
                    continue;
                }
                bool vis = true;
                if (hasViewport_) {
                    // 轴对齐时半宽/半高即紧界；带旋转的角点最远到半对角线——max 界对
                    // 旋转矩形欠估，屏幕边缘旋转中的精灵会整帧消失。半对角线只是保守不多剔。
                    const float r =
                        pr.p.rot != 0.0f ? std::sqrt(pr.radX * pr.radX + pr.radY * pr.radY)
                                         : std::max(pr.radX, pr.radY);
                    if (pr.p.posX + r < viewport_.min.x || pr.p.posX - r > viewport_.max.x ||
                        pr.p.posY + r < viewport_.min.y || pr.p.posY - r > viewport_.max.y)
                        vis = false;
                }
                visible_[i] = vis ? 1 : 0;
                if (!vis) {
                    ++culled;
                    continue;
                }
                ++row[pr.slot];
            }
            chunkCulled_[ci] = culled;
        }
    };

    const bool useJobs = jobs != nullptr && prepCount >= 1024;
    if (useJobs) {
        jobs->ParallelFor(chunkCount, kChunkGrain, countChunk);
    } else {
        countChunk(0, chunkCount);
    }

    // 桶的搬运序（ADR-026 D2/D4）按「本视口可见桶的 order 是否全同」二选一：全同
    //（常见）=（layer, 桶内最小 order, hash）——每桶恰一段、段间按 minOrder 递增，
    // 序列天然有序（快路径免扫包）；有可见桶 order 不全同 =（layer, hash），minOrder
    // 退出。按 Y 排序时每页最小 order 就是该页当帧最小 Y、逐帧变化，若让它参与桶序，
    // 同 (layer, order) 的跨页并列会随两页最小 Y 互穿整体翻面；只按哈希则并列先后在
    // 页的生命周期内恒定（M12 批⑥）。判定必须用本视口可见合计——先归并（countChunk
    // 已产出逐 chunk 行；slots_.count 段首已清零，就地累加），再判「有无可见非全同
    // 桶」，与桶序紧邻同源。桶序不再是绘制序——绘制序由下方全局排序定，桶序只决定
    // 并列成段时谁在前。首遇序会让先创建的高层整桶排到低层前面，同样不可用
    for (uint32_t ci = 0; ci < chunkCount; ++ci) {
        const uint32_t* row = &chunkSlotCounts_[(size_t)ci * kMaxSpriteKeys];
        for (uint32_t si = 0; si < slotCount_; ++si) slots_[si].count += row[si];
    }
    bool uniformTies = true; // 可见桶 order 全同 = 快路径桶序（带 minOrder）
    for (uint32_t si = 0; si < slotCount_; ++si) {
        if (slots_[si].count != 0 && !slots_[si].orderUniform) {
            uniformTies = false;
            break;
        }
    }
    uint8_t order[kMaxSpriteKeys];
    for (uint32_t si = 0; si < slotCount_; ++si) order[si] = (uint8_t)si;
    std::sort(order, order + slotCount_, [&](uint8_t a, uint8_t b) {
        const KeySlot& sa = slots_[a];
        const KeySlot& sb = slots_[b];
        return sa.key.layer != sb.key.layer ? sa.key.layer < sb.key.layer
               : uniformTies && sa.minOrder != sb.minOrder ? sa.minOrder < sb.minOrder
                                                           : sa.key.hash < sb.key.hash;
    });

    // 串行前缀：可见计数 → 桶起点；chunk 行改写为该 chunk 在桶内的起始游标
    uint32_t offset = 0;
    for (uint32_t ci = 0; ci < chunkCount; ++ci) stats_.culled += chunkCulled_[ci];
    for (uint32_t k = 0; k < slotCount_; ++k) {
        const uint32_t si = order[k];
        uint32_t total = 0;
        for (uint32_t ci = 0; ci < chunkCount; ++ci) {
            uint32_t& c = chunkSlotCounts_[(size_t)ci * kMaxSpriteKeys + si];
            const uint32_t n = c;
            c = offset + total;
            total += n;
        }
        slots_[si].cursor = offset;
        slots_[si].count = total;
        offset += total;
    }
    packetsVisible_ = offset;

    auto scatterChunk = [&](uint32_t cb, uint32_t ce) { // 纯搬运：桶内固定实体序
        for (uint32_t ci = cb; ci < ce; ++ci) {
            uint32_t* cur = &chunkSlotCounts_[(size_t)ci * kMaxSpriteKeys];
            const size_t e0 = (size_t)ci * kPrepChunk;
            const size_t e1 = std::min(e0 + (size_t)kPrepChunk, prepared_.size());
            for (size_t i = e0; i < e1; ++i) {
                if (!visible_[i]) continue;
                const Prepared& pr = prepared_[i];
                packets_[cur[pr.slot]++] = pr.p;
            }
        }
    };
    if (useJobs) {
        jobs->ParallelFor(chunkCount, kChunkGrain, scatterChunk);
    } else {
        scatterChunk(0, chunkCount);
    }

    // ---- 全局排序（ADR-026 D1/D2/D4）：sortingLayer → order → 并列稳定 ----------
    // 绘制序的唯一契约 = 包序列按 (layer, order) 非降；并列保持分桶搬运序（桶序 →
    // 桶内池序；混合 order 时桶序 =（layer, hash），minOrder 不参与——见上）。快路径：
    // 可见桶 order 全同 ⇒ 每桶恰一段、段间按 minOrder 递增 ⇒ 序列已有序，不扫包——
    // 不开 Y 排序的常态零成本（取代 E5 的桶内排序门控；桶内 stable_sort 已退役，不与
    // 本排序叠加）。否则逐层检查：序列已按层成段，层内已按 order 非降则跳过，不然
    // 稳定计数排序（O(n + 值域)；朴素 std::sort 在 5 万可见包上 +3.3ms，见排序 spike
    // 报告）
    bool needScan = false;
    uint32_t segments = 0;
    for (uint32_t si = 0; si < slotCount_; ++si) {
        if (slots_[si].count == 0) continue;
        if (!slots_[si].orderUniform) {
            needScan = true;
            break;
        }
        ++segments; // 全同桶各成一段，相邻桶批键必不同
    }
    if (needScan) {
        SpritePacket* pk = packets_.data();
        const uint32_t n = packetsVisible_;
        segments = 0;
        uint32_t b = 0;
        while (b < n) {
            const uint64_t layer = pk[b].sortKey >> 56;
            uint32_t e = b;
            uint32_t lo = 0xFFFFu, hi = 0u;
            bool sorted = true;
            uint32_t prev = 0;
            while (e < n && (pk[e].sortKey >> 56) == layer) {
                const uint32_t ord = BiasedOrderOf(pk[e]);
                if (ord < prev) sorted = false;
                prev = ord;
                if (ord < lo) lo = ord;
                if (ord > hi) hi = ord;
                ++e;
            }
            if (!sorted) StableSortByOrder(pk + b, e - b, lo, hi);
            ++segments; // 段数 = Bake 的换段判据（相邻包批键不同）
            for (uint32_t i = b + 1; i < e; ++i)
                segments += !pk[i].key.SameBatch(pk[i - 1].key);
            b = e;
        }
    }
    stats_.segments = segments;

    stats_.visible = packetsVisible_;
    builtSimVersion_ = simVersion_;
    builtViewportVersion_ = viewportVersion_;
    builtExtractVersion_ = extractViewVersion_;
    builtAlpha_ = alpha;
    return std::span<const SpritePacket>(packets_.data(), packetsVisible_);
}

void RenderableManager::StableSortByOrder(SpritePacket* pk, uint32_t n, uint32_t lo,
                                          uint32_t hi) {
    // 稳定计数排序：只扫实际值域 [lo, hi]。稳定性即并列契约——同 (layer, order)
    // 的包保持原相对序 =「批键桶 → 池下标」。暂存懒分配、只增不减
    const uint32_t span = hi - lo + 1;
    if (sortHist_.size() < kOrderDomain) sortHist_.resize(kOrderDomain);
    if (sortTmp_.size() < n) sortTmp_.resize(n);
    uint32_t* hist = sortHist_.data();
    std::memset(hist + lo, 0, (size_t)span * sizeof(uint32_t));
    for (uint32_t i = 0; i < n; ++i) ++hist[BiasedOrderOf(pk[i])];
    uint32_t sum = 0;
    for (uint32_t o = lo; o <= hi; ++o) {
        const uint32_t c = hist[o];
        hist[o] = sum;
        sum += c;
    }
    for (uint32_t i = 0; i < n; ++i) sortTmp_[hist[BiasedOrderOf(pk[i])]++] = pk[i];
    std::memcpy(pk, sortTmp_.data(), (size_t)n * sizeof(SpritePacket));
}

// ------------------------------------------------------ 光/blob 通道（M8 批②）--
uint32_t RenderableManager::CreateLight() {
    uint32_t id;
    if (!lightFree_.empty()) {
        id = lightFree_.back();
        lightFree_.pop_back();
    } else {
        lightEntries_.emplace_back();
        id = (uint32_t)lightEntries_.size();
    }
    LightEntry& e = lightEntries_[id - 1];
    e = LightEntry{}; // 槽位复用回默认快照（字段由 SetLightAll 全量覆盖）
    e.alive = 1;
    ++lightAlive_;
    return id;
}

void RenderableManager::DestroyLight(uint32_t id) {
    if (id == kInvalid || id > lightEntries_.size()) return;
    LightEntry& e = lightEntries_[id - 1];
    LEMON_ASSERT(e.alive, "double destroy light");
    e.alive = 0;
    lightFree_.push_back(id);
    --lightAlive_;
}

void RenderableManager::SetLightAll(uint32_t id, const LightItem& it) {
    LightEntry& e = lightEntries_[id - 1];
    LEMON_ASSERT(e.alive, "dead light");
    e.type = it.type;
    e.blend = it.blend;
    e.color = it.color;
    e.intensity = it.intensity;
    e.range = it.range;
    e.angle = it.angle;
    e.innerRatio = it.innerRatio;
    e.maskSprite = it.maskSprite;
    e.curPos = Vec2{it.posX, it.posY};
    e.curRot = it.rot;
}

void RenderableManager::SnapPrevLight(uint32_t id) {
    LightEntry& e = lightEntries_[id - 1];
    LEMON_ASSERT(e.alive, "dead light");
    e.prevPos = e.curPos;
    e.prevRot = e.curRot;
}

std::span<const LightItem> RenderableManager::ExtractLights(float alpha) {
    lightItems_.clear();
    for (const LightEntry& e : lightEntries_) {
        if (!e.alive) continue;
        LightItem it{};
        it.type = e.type;
        it.blend = e.blend;
        it.color = e.color;
        it.intensity = e.intensity;
        it.range = e.range;
        it.angle = e.angle;
        it.innerRatio = e.innerRatio;
        it.maskSprite = e.maskSprite;
        it.enabled = true;
        const Vec2 pos = math::Lerp(e.prevPos, e.curPos, alpha);
        it.posX = pos.x;
        it.posY = pos.y;
        it.rot = math::Lerp(e.prevRot, e.curRot, alpha);
        // Global = ambient 底色源，无几何无范围——恒参与（合成要它的颜色）
        if (e.type != 0u /* Global */ && hasViewport_) {
            if (pos.x + e.range < viewport_.min.x || pos.x - e.range > viewport_.max.x ||
                pos.y + e.range < viewport_.min.y || pos.y - e.range > viewport_.max.y)
                continue;
        }
        lightItems_.push_back(it);
    }
    return lightItems_;
}

uint32_t RenderableManager::CreateBlob() {
    uint32_t id;
    if (!blobFree_.empty()) {
        id = blobFree_.back();
        blobFree_.pop_back();
    } else {
        blobEntries_.emplace_back();
        id = (uint32_t)blobEntries_.size();
    }
    BlobEntry& e = blobEntries_[id - 1];
    e = BlobEntry{};
    e.alive = 1;
    ++blobAlive_;
    return id;
}

void RenderableManager::DestroyBlob(uint32_t id) {
    if (id == kInvalid || id > blobEntries_.size()) return;
    BlobEntry& e = blobEntries_[id - 1];
    LEMON_ASSERT(e.alive, "double destroy blob");
    e.alive = 0;
    blobFree_.push_back(id);
    --blobAlive_;
}

void RenderableManager::SetBlobAll(uint32_t id, const BlobItem& it) {
    BlobEntry& e = blobEntries_[id - 1];
    LEMON_ASSERT(e.alive, "dead blob");
    e.radius = it.radius;
    e.aspect = it.aspect;
    e.offsetY = it.offsetY;
    e.opacity = it.opacity;
    e.curPos = Vec2{it.posX, it.posY};
}

void RenderableManager::SnapPrevBlob(uint32_t id) {
    BlobEntry& e = blobEntries_[id - 1];
    LEMON_ASSERT(e.alive, "dead blob");
    e.prevPos = e.curPos;
}

std::span<const BlobItem> RenderableManager::ExtractBlobs(float alpha) {
    blobItems_.clear();
    for (const BlobEntry& e : blobEntries_) {
        if (!e.alive) continue;
        BlobItem it{};
        it.radius = e.radius;
        it.aspect = e.aspect;
        it.offsetY = e.offsetY;
        it.opacity = e.opacity;
        const Vec2 pos = math::Lerp(e.prevPos, e.curPos, alpha);
        it.posX = pos.x;
        it.posY = pos.y;
        const float r = e.radius * (e.aspect >= 1.0f ? e.aspect : 1.0f);
        if (hasViewport_) {
            // 剔除 Y 界按渲染位置（posY+offsetY，FillBlobInstance 同源；review
            // F18：大偏移 blob 在视口边缘按锚点误剔 → 闪现/消失）
            const float ry = pos.y + e.offsetY;
            if (pos.x + r < viewport_.min.x || pos.x - r > viewport_.max.x ||
                ry + r < viewport_.min.y || ry - r > viewport_.max.y)
                continue;
        }
        blobItems_.push_back(it);
    }
    return blobItems_;
}

} // namespace lemon::renderer
