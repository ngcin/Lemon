// Lemon 引擎 — ECS → RenderableManager 场景提取（M7a 批③；2026-09-26 渲染提取
// 批随迁）自 Editor ViewportRenderer::ExtractScene 下沉（搬家非复制，去
// EditorContext& 锚定改世界参数）：视口剔除前的全量提取——世界变换合成、
// 悬空引用跳过、位索引槽位映射（version 防回收串槽）、纪元差集释放。
// EditorApp（ViewportRenderer，每渲染帧直调——插值 simAlpha 契约）与 lemon-game
//（批④，经 RenderExtractSystem 挂 SystemStage::Extract）两薄壳消费——现状盘点
// #12 / review 2026-10-02 #6，防第三套实现。
#pragma once

#include <cstdint>
#include <vector>

#include "ECS/SystemPipeline.h"
#include "Renderer/Atlas.h"
#include "Renderer/Renderable.h"

namespace lemon::ecs {
class Scene;
struct TilemapData; // M9 批②：tilemap chunk 通道（ECS/Tilemap.h）
}

namespace lemon::renderer {

/// 按 Y 排序的 order 换算（M12 批②，ADR-026 D3）：order = clamp(round(世界 Y), −32768,
/// 32767)，1 单位 = 1 像素。世界 Y 向下 → 屏幕靠下的 order 大 = 后画 = 在前。
/// round = 四舍五入远离零（std::round 同义）；先钳后转（越界浮点→整型是 UB）；
/// NaN 归 0（坏变换不炸排序）。取 sim tick 的世界 Y，不随渲染插值。
inline int16_t YSortOrderOf(float worldY) {
    if (!(worldY == worldY)) return 0;
    if (worldY >= 32767.0f) return 32767;
    if (worldY <= -32768.0f) return -32768;
    return (int16_t)(worldY >= 0.0f ? worldY + 0.5f : worldY - 0.5f);
}

/// 提取器（消费方各持一份——槽位映射/纪元态属消费方视口会话）
class SceneExtractor {
public:
    /// 单次提取：View<Transform2D, SpriteRenderer> → rm（建槽/整包寻址/SnapPrev）
    /// + 销毁/禁用差集释放。atlas = 精灵有效性判源（悬空引用不建 renderable）。
    void Extract(ecs::Scene& s, const AtlasRegistry& atlas, RenderableManager& rm);

    /// 上次 Extract 的 tilemap chunk 重建数（M9 批②：≤4/帧预算钉板探针）
    uint32_t LastChunkRebuilds() const { return lastChunkRebuilds_; }

private:
    // Entity → renderable 映射（2026-09-26 渲染提取批：unordered_map → 位索引
    // 数组。原 map find 是五万场提取的单项大头；数组 = Scene::EnttIndex 直下标 +
    // EnttVersion 防回收串槽。容量随实体池只增；稳态零分配）
    struct SlotMap {
        uint32_t rid = 0;     // 0 = 空
        uint32_t version = 0; // 写入时实体 version（校验防串）
        uint64_t lastSeen = 0;
    };
    std::vector<SlotMap> ridBySlot_;
    // 光/blob 同款槽位映射（M8 批②：rid 复用为 lightId/blobId——各自独立号池）
    std::vector<SlotMap> lightBySlot_;
    std::vector<SlotMap> blobBySlot_;
    uint64_t lastSceneStamp_ = 0;
    uint64_t extractEpoch_ = 0; // 提取调用计数（差集判定：lastSeen != 当前纪元 → 释放）

    // ---- tilemap chunk 通道（M9 批②，ADR-021 D1；M12 批③ 逐层——ADR-027 D1/D4；
    //      M14 批②a chunk 平面——ADR-029 D6：普通层一层一平面，地形层每个显示子层
    //      一平面。内容侧代数住 chunkEpoch / displayLevels[k].chunkEpoch；绑定 =
    //      指针 + Scene::TilemapGen + 平面描述（层/子层/尺寸）逐项比对，任一不同 =
    //      整体销毁重建）----
    struct TileChunk {
        uint32_t epoch = 0;         // 已烘焙内容代数（0 = 未烘焙）
        int16_t order = 0;          // 已烘焙排序值（平面 order 改变 = 重烘）
        std::vector<uint32_t> rids; // 本 chunk 瓦 renderable（哨兵/悬空瓦不入列）
    };
    struct TilePlane {
        uint32_t layer = 0;   // tilemap.layers[] 下标
        int32_t sub = -1;     // −1 = 普通层；≥0 = displayLevels 下标（子层序 k）
        uint32_t chunksX = 0, chunksY = 0;
        int16_t order = 0;    // 烘焙排序值（地形子层 = layer.order + k 钳制）
        std::vector<TileChunk> chunks;
    };
    std::vector<TilePlane> tilePlanes_;
    std::vector<TilePlane> planeDescs_; // 每帧平面描述 scratch（容量只增，稳态零分配）
    const ecs::TilemapData* boundTilemap_ = nullptr;
    uint64_t boundTilemapGen_ = ~0ull; // 哨兵：强制首见绑定
    uint32_t lastChunkRebuilds_ = 0;
};

/// SystemStage::Extract 首个真实现（M7a 批③）：管线驱动的提取（消费方装配期
/// AddSystem + ResolveOrder——批④ lemon-game；编辑器视口维持每渲染帧直调，不装
/// 本系统＝插值时序契约保留）。引用 AtlasRegistry/RenderableManager 由消费方
/// 注入（装配期两者必须已就位且地址稳定）。
class RenderExtractSystem final : public ecs::ISystem {
public:
    RenderExtractSystem(const AtlasRegistry& atlas, RenderableManager& rm)
        : atlas_(atlas), rm_(rm) {}

    const char* Name() const override { return "RenderExtract"; }
    ecs::SystemStage Stage() const override { return ecs::SystemStage::Extract; }
    void Tick(ecs::World& world, ecs::Scene& scene, float dt) override;

private:
    SceneExtractor extractor_;
    const AtlasRegistry& atlas_;
    RenderableManager& rm_;
};

} // namespace lemon::renderer
