// Lemon 引擎 — Renderable 管理器（02 §1 提取-双缓冲-插值，Luma RenderableManager 蓝本）
// 职责边界：Renderable 是渲染层最小单位（sprite/text/particle-chunk/line），不知道实体为何物。
//   * 模拟侧（60Hz 固定 tick）：BeginSimTick() 翻转双缓冲 → SetTransform/SetColor 写当前帧
//   * 渲染侧（每渲染帧）：SetViewport(世界矩形+margin) → Extract(alpha) 得到剔除+插值后的
//     有序 SpritePacket 视图（排序契约 ADR-026 D1：SortingLayer → order → 并列稳定——
//     同批键相邻成段、段间按桶序、段内按池序；跨纹理页严格按 order 排，先排序后合段）
// M2 的 ECS 提取系统把 Transform2D/SpriteRenderer 组件灌进本管理器；bench 直接驱动。
#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "Core/Math.h"
#include "Renderer/LightTypes.h"

namespace lemon {
class JobSystem;
}

namespace lemon::renderer {

// ------------------------------------------------------------- 批键（02 §3.1）
enum class BlendKind : uint8_t { Opaque = 0, Alpha = 1, Additive = 2, Multiply = 3 };
enum class FilterKind : uint8_t { Linear = 0, Point = 1 };

struct SpriteBatchKey {
    uint64_t textureAtlas;  // bindless 图集槽
    uint32_t blend : 4;
    uint32_t filter : 2;
    uint32_t wrap : 2;      // M1 恒 Clamp；进键保语义完整
    uint32_t layer : 10;    // SortingLayer id（≤1024 层）
    uint32_t _pad : 14;     // 含原 orderTier:6（M8 批⑤）——ADR-026 D2 退役，order 不进批键
    uint64_t hash;          // 构造时预计算（boost hash_combine 0x9e3779b9）

    constexpr bool SameBatch(const SpriteBatchKey& r) const {
        return hash == r.hash && textureAtlas == r.textureAtlas && blend == r.blend &&
               filter == r.filter && wrap == r.wrap && layer == r.layer;
    }
};
static_assert(sizeof(SpriteBatchKey) == 24 && __is_trivially_copyable(SpriteBatchKey),
              "POD 批键 24B（02 §3.1）");

/// 批键哈希混合面的盐位 = M8 批⑤ 档位中值（16<<14，落在 layer:10 之上）。orderTier
/// 已退出批键（ADR-026 D2），但同序并列跨页的先后 = 哈希序：盐位不动则原档 16 内容
/// （order 0..4095）的批键哈希逐位不变，存量并列画面不翻面。位值无语义，只为哈希稳定
constexpr uint32_t kKeyHashSalt = 16u << 14;

constexpr SpriteBatchKey MakeBatchKey(uint32_t atlasIndex, BlendKind blend, FilterKind filter,
                                      uint32_t layer) {
    SpriteBatchKey k{};
    k.textureAtlas = atlasIndex;
    k.blend = (uint32_t)blend;
    k.filter = (uint32_t)filter;
    k.wrap = 0;
    k.layer = layer;
    uint64_t h = 0x9e3779b97f4a7c15ull ^ (uint64_t)atlasIndex;
    h ^= (uint64_t)((uint32_t)blend | ((uint32_t)filter << 4) | (layer << 8) |
                    kKeyHashSalt) + 0x9e3779b9 +
         (h << 6) + (h >> 2);
    k.hash = h;
    return k;
}

// ------------------------------------------------------------ 提取产物 ----
struct SpritePacket {
    uint64_t sortKey; // layer<<56 | keyHash 摘要<<40 | order<<24 | seq（创建序戳）——包
                   //  自带的排序三元组；绘制序 = 包序列本身（Extract 全局稳定排序），
                   //  sortKey 供读取 order/layer 与同值对拍，不是比较键
    SpriteBatchKey key;
    uint32_t spriteId;
    uint32_t colorBits;
    uint32_t flags;   // kInstFlipX/kInstFlipY/kPktUvOverride
    float posX, posY; // 插值后世界坐标
    float rot;        // 弧度
    float scaleX, scaleY;
    // M7c 批① S2：逐实例 UV 覆盖（kPktUvOverride 置位时 Bake 用这组值替代
    // spriteId 查表——贴图血条横向裁剪用；实例块 48B 布局零改动，纯 CPU 产包侧
    // 来源切换，shader 无感）
    float uv0u = 0, uv0v = 0, uv1u = 0, uv1v = 0;
};

// --------------------------------------------------------- Renderable 管理 --
struct RenderableDesc {
    uint32_t spriteId = 0;
    uint32_t colorBits = 0xFFFFFFFFu; // 白
    uint8_t sortingLayer = 0;
    int16_t order = 0;
    uint8_t blend = (uint8_t)BlendKind::Alpha;
    uint8_t filter = (uint8_t)FilterKind::Linear;
    uint8_t flags = 0; // flipX/Y
};

class AtlasRegistry;

class RenderableManager {
public:
    static constexpr uint32_t kInvalid = 0;
    static constexpr uint32_t kMaxSpriteKeys = 64; // 键桶容量（精灵场景键数：图集×混合×层）

    uint32_t Create(const RenderableDesc& desc);
    void Destroy(uint32_t id);
    void SetSprite(uint32_t id, uint32_t spriteId);   // 动画换帧（AnimatorSystem 用）
    void SetColor(uint32_t id, uint32_t colorBits);
    void SetSort(uint32_t id, uint8_t layer, int16_t order);
    /// 模拟侧整包推送（desc 五字段 + 变换一次寻址写全）——大场提取热路径用
    /// （逐 setter 独立寻址 ×N 实体是 ExtractScene 的纯耗成分）。flags 每帧随推
    ///（M8.5 批⑰ G-21：原只在 Create 采样一次，运行时改朝向（玩家翻面）冻结失效）
    void SetAll(uint32_t id, uint32_t spriteId, uint32_t colorBits, uint8_t layer,
                int16_t order, Vec2 pos, float rotRad, Vec2 scale, uint8_t flags);
    /// prev←cur 基线对齐（2026-09-29 复审 2b）：新建/换代实体首帧免从 Create 缺省
    /// (0,0) 原点插值拉丝——ExtractScene 建槽后紧随 SetAll 调用。编辑器专用语义，
    /// 引擎自驱路径（模拟侧逐 tick SetTransform）本就逐次落 prev，无需此口。
    void SnapPrev(uint32_t id);

    // --- 模拟侧 ---
    void BeginSimTick(); // prev ← cur 双缓冲翻转（未写实体的插值结果保持不变）
    void SetTransform(uint32_t id, Vec2 pos, float rotRad, Vec2 scale);

    // --- 渲染侧 ---
    void SetViewport(Vec2 center, float halfW, float halfH, float margin);
    void ClearViewport(); // 编辑器 SceneView：全量渲染（Luma 注释过的坑）
    /// E5（ADR-025 D3）：提炼准备段的保守视图（多视口 = 并集 + margin）。
    /// 准备时不在此视图内的实体直接打 0xFF 哨兵（Renderable 状态照常由
    /// SceneExtractor 更新——不破坏双缓冲插值基线）；未设置 = 全量准备。
    void SetExtractView(const Rect& view);
    void ClearExtractView();

    /// 剔除 + 插值 + 排序；返回本帧可见包（视图在下次 Extract 前有效）。
    /// 帧内计算（有效性/插值/键归类）按 sim 版本 + alpha 缓存跨视口共享——
    /// 同帧第二视口（编辑器双视口）免全量重算，只做各自剔除+分桶（2026-09-26
    /// 渲染提取批；搬运序与字段值逐位不变，绘制输出同构）。
    /// jobs != nullptr 时准备段按固定 chunk 序并行（每 chunk 独立键表，串行归并；
    /// 结果与 jobs=nullptr 逐位相同——E5 / ADR-025 D3）。
    std::span<const SpritePacket> Extract(const AtlasRegistry& atlas, float alpha,
                                          JobSystem* jobs = nullptr);

    // ---- 光贴图通道（M8 批②，ADR-019 M1：镜像 sprite 双缓冲，光/blob 不入批键
    //      体系——LightCompositor 按 blend 分组、无排序契约；消费方仅 GameView）----
    /// 建光槽（字段由 SetLightAll 整包推送；禁用灯由提取侧滤除不建槽）
    uint32_t CreateLight();
    void DestroyLight(uint32_t id);
    /// 整包推送：组件快照 + cur 变换一次寻址写全（SetAll 同款语义）
    void SetLightAll(uint32_t id, const LightItem& snapshot);
    void SnapPrevLight(uint32_t id); // 新建/换代槽首帧基线对齐（防原点拉丝）
    /// 插值 + 视口剔除（Global 恒可见——ambient 计算需要）；返回项在下次提取前有效
    std::span<const LightItem> ExtractLights(float alpha);
    uint32_t AliveLightCount() const { return lightAlive_; }

    // ---- blob 阴影通道（数据面批② 先行；批③ 起渲染消费 = FillBlobInstance）----
    uint32_t CreateBlob();
    void DestroyBlob(uint32_t id);
    void SetBlobAll(uint32_t id, const BlobItem& snapshot);
    void SnapPrevBlob(uint32_t id);
    std::span<const BlobItem> ExtractBlobs(float alpha);
    uint32_t AliveBlobCount() const { return blobAlive_; }

    // 帧版本：sim 版本变化或视口变化时才可能复用缓存（Luma frameVersion/lastBuiltAlpha 思想）
    uint64_t SimFrameVersion() const { return simVersion_; }
    size_t AliveCount() const { return alive_; }

    struct Stats {
        uint32_t visible = 0;
        uint32_t culled = 0;
        uint32_t droppedSprites = 0; // 键表满（kMaxSpriteKeys）：超限键的精灵不渲染
        uint32_t segments = 0;       // 绘制段数（相邻包批键不同 = 换段；观察项，ADR-026 S1）
    };
    const Stats& LastStats() const { return stats_; }

private:
    /// 包序列的层内稳定计数排序（16 位偏置 order，值域 [lo, hi]）——Extract 的非
    /// 快路径；稳定性即 ADR-026 D4 并列契约（同 (layer, order) 保持搬运序）
    void StableSortByOrder(SpritePacket* pk, uint32_t n, uint32_t lo, uint32_t hi);

    struct Entry {
        RenderableDesc desc;
        uint32_t alive = 0;
        Vec2 prevPos, curPos;
        float prevRot = 0, curRot = 0;
        Vec2 prevScale{1, 1}, curScale{1, 1};
        uint32_t seq = 0; // 创建序戳（ADR-026 D4：并列末位 = 池序，seq 不再参与排序）
    };
    std::vector<Entry> entries_;
    std::vector<uint32_t> free_;
    uint32_t alive_ = 0;
    uint32_t nextSeq_ = 0;
    uint64_t simVersion_ = 0;

    // 光/blob 通道（M8 批②）：组件快照 + 双缓冲平移/旋转（无 scale——四边形尺寸
    // 由 range 承担；blob 椭圆由 aspect 承担）
    struct LightEntry {
        uint32_t type = 1, blend = 0, color = 0xFFFFFFFFu;
        float intensity = 1.0f, range = 256.0f, angle = 1.57079632f, innerRatio = 0.5f;
        uint32_t maskSprite = 0;
        uint32_t alive = 0;
        Vec2 prevPos, curPos;
        float prevRot = 0, curRot = 0;
    };
    std::vector<LightEntry> lightEntries_;
    std::vector<uint32_t> lightFree_;
    uint32_t lightAlive_ = 0;
    std::vector<LightItem> lightItems_; // 提取复用（零分配）

    struct BlobEntry {
        float radius = 32.0f, aspect = 1.0f, offsetY = 0.0f, opacity = 0.5f;
        uint32_t alive = 0;
        Vec2 prevPos, curPos;
    };
    std::vector<BlobEntry> blobEntries_;
    std::vector<uint32_t> blobFree_;
    uint32_t blobAlive_ = 0;
    std::vector<BlobItem> blobItems_;

    Rect viewport_{Vec2{0, 0}, Vec2{0, 0}};
    bool hasViewport_ = false;
    uint64_t viewportVersion_ = 0;
    Rect extractView_{Vec2{0, 0}, Vec2{0, 0}};
    bool hasExtractView_ = false;
    uint64_t extractViewVersion_ = 0;

    std::vector<SpritePacket> packets_;  // 复用（提取段零分配；size = 准备条数上界，有效前缀 = packetsVisible_）
    uint32_t packetsVisible_ = 0;
    std::vector<uint8_t> visible_;             // 逐实体剔除结果（E5 并行段）
    std::vector<uint32_t> chunkSlotCounts_;    // chunkCount × kMaxSpriteKeys（计数 → 游标）
    std::vector<uint32_t> chunkCulled_;        // 逐 chunk 剔除数（归并 stats）
    std::vector<uint32_t> sortHist_;           // 计数排序直方图（65536 桶；首次重排时分配）
    std::vector<SpritePacket> sortTmp_;        // 计数排序搬运缓冲（只增不减 → 稳态零分配）

    // 帧内共享预计算（Extract 首次调用时构建；同 (simVersion, alpha) 的后续视口复用）
    struct Prepared {
        SpritePacket p; // 剔除无关字段全量填好（剔除后原样搬运）
        float radX = 0, radY = 0; // 剔除半宽/半高（含 sprite 尺寸；视口判定用）
        uint8_t slot = 0;         // 键槽索引（分桶用）
    };
    struct KeySlot {
        SpriteBatchKey key;
        uint32_t atlasIndex;
        uint32_t count, cursor;
        // 桶序与快路径统计（准备段归并时累计，视口无关）：minOrder = 桶内最小 order
        //（偏置值）。可见桶 order 全同时桶序 =（layer, minOrder, hash）——桶内全同
        // 的可见桶各自恰成一段 → 序列天然按 (layer, order) 非降，Extract 免扫包；有
        // 可见桶 order 不全同时桶序 =（layer, hash），minOrder 不参与（M12 批⑥：按
        // Y 排序时每页最小 order 逐帧变化，参与桶序会让同序跨页并列翻面）
        uint32_t firstOrder = 0;
        uint32_t minOrder = 0xFFFF;
        bool orderUniform = true;
    };
    // E5 并行准备：固定 256 实体一 chunk，各 chunk 独立键表（≤64 键），串行归并
    // 到 slots_；归并按 chunk 序 = 实体序 → 槽号/包序与串行逐位相同。
    static constexpr uint32_t kPrepChunk = 256;
    struct KeyDesc {
        SpriteBatchKey key;
        uint32_t atlasIndex = 0;
    };
    struct PrepChunk {
        KeyDesc keys[kMaxSpriteKeys];
        uint32_t keyCount = 0;
        uint32_t dropped = 0;
    };
    std::vector<PrepChunk> prepChunks_;
    std::vector<Prepared> prepared_;
    KeySlot slots_[kMaxSpriteKeys];
    uint32_t slotCount_ = 0;
    uint64_t preparedSimVersion_ = 0;
    float preparedAlpha_ = -1.0f;
    uint64_t preparedExtractVersion_ = ~0ull;

    uint64_t builtSimVersion_ = 0;
    uint64_t builtViewportVersion_ = 0;
    float builtAlpha_ = -1.0f;
    uint64_t builtExtractVersion_ = ~0ull;
    Stats stats_;
    bool warnedSanitize_ = false; // desc 钳制告警只响一次
    bool dropWarned_ = false;     // 键表满丢弃告警只响一次（评审 M1：计数只写不读）
};

} // namespace lemon::renderer
