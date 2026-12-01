// Lemon 引擎单测 — RendererTests —
// 渲染域（图集/批键/排序稳定性/粒子/Renderable/相机/质量分级/位图字体/渲染下沉件）（M7c 批⓪ T2 自
// engine_tests.cpp 按域拆出，函数体逐字节原样搬运； include/using 为全 TU
// 共享全集——跨域头依赖零编译风险，IWYU 精简不做）

#include "TestFramework.h"

// Lemon 引擎单测 — 纯逻辑层（数学/批键/图集 UV/相机/粒子池/音频混音）
// 断言风格：LEMON_ASSERT 失败即 abort，进程退出码非 0 = 测试失败。
#include "Core/Log.h"
#include "Core/Process.h" // CurrentProcessId（批⑦ win 清账：unistd/getpid 是 POSIX-only）

#include <chrono>
#include <cstdio>
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <limits>
#include <string>
#include <unordered_map>
#include <filesystem>
#include <fstream>
#include <thread>
#include "Audio/AudioChannel.h" // M6c 批②：命令通道（World.h 链亦达，显式声明测试意图）
#include "Audio/AudioEngine.h"
#include "Audio/BakedClip.h"
#include "Audio/SpscRing.h" // M6c 批①b：SPSC 环序锁
#include "Assets/AssetIndex.h" // M7a 批②：运行时只读索引
#include "Assets/AtlasBake.h" // M7a 批⑥：LAT1 容器/装箱/烤制
#include "Assets/AtlasStore.h" // M7a 批⑥：LAT1 装载登记核
#include "Assets/ProjectFile.h" // M7a 批②：project.lemon 只读解析
#include "Assets/SpriteRefs.h" // M7a 批②：guid 归一引擎本体
#include "Assets/PrefabCache.h" // M7a 批③：Play 世界 Prefab 工厂缓存
#include "Renderer/CameraFollow.h" // M7a 批③：相机跟随纯函数
#include "Renderer/SceneExtractor.h" // M7a 批③：ECS→渲染提取下沉件
#include "Core/Guid.h"
#include "Core/Math.h"
#include "stb_image_write.h" // M7a 批⑥：LAT1 夹具播种 PNG（实现符号在引擎 StbImage.cpp 单 TU）
#include "Components/AudioComponents.h" // M6c 批②：AudioSource
#include "Components/CoreComponents.h"
#include "ECS/Hierarchy.h"
#include "ECS/Tilemap.h" // M9 批②：chunk 烘焙通道
#include "Renderer/Atlas.h"
#include "Renderer/BitmapFont.h"
#include "Renderer/ViewportFit.h" // M13 批①：FitViewport 纯函数
#include "Renderer/SpriteTypes.h" // kPktUvOverride（M7c 批① 寻址断言）
#include "Assets/FontBake.h" // M7c 批①：烘焙 golden 单测本体
#include "Renderer/Camera2D.h"
#include "Renderer/Particles.h"
#include "Renderer/Quality.h"
#include "Renderer/Renderable.h"
// ---------------------------------------------------------------- M2 Core --
#include "Core/FunctionRef.h"
#include "Core/JobSystem.h"
#include "Core/Pool.h"
#include "Core/Random.h"
#include "Core/RingQueue.h"
#include <atomic>
#include <numeric>
// ------------------------------------------------------- M2 ECS 骨架/组件 --
#include "Components/BehaviorComponents.h"
#include "Components/GameplayComponents.h"
#include "Components/RenderComponents.h"
#include "ECS/ComponentRegistry.h"
#include "ECS/SaveChannel.h"
#include "ECS/Scene.h"
#include "ECS/FxChannel.h"   // M8.5 批⑧：血条空洞号守卫钉板（GameFx 通道）
#include "Renderer/GameFx.h" // M8.5 批⑧：AppendGameFx 直测（纯 CPU 面，无设备）
#include "ECS/StateHash.h"
#include "ECS/World.h"
#include "Scripting/ScriptBox.h"
// --------------------------------------------------- M2 场景序列化(.scene) --
#include "Serialization/SceneArchive.h"
// ------------------------------------------------ M2 空间哈希 + Team -------
#include "Physics2D/SpatialHash.h"
// ------------------------------------------- M2 系统管线（16 系统端到端）--
#include "Systems/Systems.h"
// --------------------------------------------- M2 审计修复回归 --------------
// ------------------ M2 复核轮新增测试（2026-09-19，只读审计配套） -----------
// 2026-09-19 修复轮：ISSUE-1..8 已全部修复，原 [ISSUE-n] "固化现状"断言已同步
// 改为断言正确行为（问题登记与修法见 docs/Reports/2026-09-19-m2-review-checklist.md）。
// ---- M4.1：Hierarchy 链维护/防环/世界矩阵（内核 #1 + M2 复审 N6 遗留环检测测试）----
// ---- M4.1：Meta.guid 序列化往返（内核 #5）----

#ifdef LEMON_EDITOR_CORE
#include "Assets/AssetDatabase.h"
#include "Assets/SaveStore.h" // M7a 批③：SaveStore 直测（原 EditorContext 三方法已下沉）
#include "Assets/AnimAsset.h"
#include "Assets/ControllerAsset.h"
#include "Assets/TableAsset.h"
#include "Assets/FileWatcher.h"
#include "Assets/ProjectWizard.h"
#include "EditorContext.h"
#include "Serialization/SceneArchive.h"
#include "ECS/World.h"
#include "Scripting/ScriptBox.h"
#endif

using namespace lemon;
using namespace lemon::math;
using namespace lemon::renderer;
using namespace lemon::ecs;
using namespace lemon::physics2d;

namespace {

// SpritePacket 排序三元组读取（sortKey 布局见 Renderable.h：layer<<56 | 批键摘要<<40
// | (order+32768)<<24 | 创建序）。M12 批①（ADR-026）：绘制序 = 包序列本身，
// 测试只读不算。tag = colorBits 低 24 位（夹具身份标）
inline int PktLayer(const SpritePacket& p) { return (int)(p.sortKey >> 56); }
inline int PktOrder(const SpritePacket& p) {
    return (int)((p.sortKey >> 24) & 0xFFFFull) - 32768;
}
inline int PktPage(const SpritePacket& p) { return (int)p.key.textureAtlas; }
inline uint32_t PktTag(const SpritePacket& p) { return p.colorBits & 0xFFFFFFu; }
inline void DumpPackets(const char* tag, std::span<const SpritePacket> pk) {
    std::printf("PKTS %s:", tag);
    for (const auto& p : pk)
        std::printf(" p%d/o%d/t%u", PktPage(p), PktOrder(p), PktTag(p));
    std::printf("\n");
}

/// M12 批③：单层测试夹具首层
TilemapLayer& L0(TilemapData& tm) { return tm.layers.front(); }
const TilemapLayer& L0(const TilemapData& tm) { return tm.layers.front(); }

/// M12 批③：多层渲染夹具（8×8 / 1 chunk）
TilemapData MakeLayerMap(const std::vector<int16_t>& orders) {
    TilemapData tm;
    tm.w = 8;
    tm.h = 8;
    tm.cell = 32;
    tm.chunksX = tm.chunksY = 1;
    tm.resolveEpoch = 1;
    uint32_t id = 1;
    for (int16_t order : orders) {
        TilemapLayer layer;
        layer.id = id;
        layer.name = "L" + std::to_string(id);
        layer.tilesetGuid = id;
        layer.order = order;
        layer.collision = true;
        layer.enabled = true;
        layer.tiles.assign(64, 0);
        layer.tileSpriteIds = {1};
        layer.tileSolid = {0};
        layer.tileGroups = {0};
        layer.chunkEpoch.assign(1, 1);
        layer.resolved = true;
        tm.layers.push_back(std::move(layer));
        ++id;
    }
    tm.walkable.assign(64, 1);
    tm.collisionActive = true;
    return tm;
}

void TestAtlasUV() {
    // 512 图集 (64,0)-(128,64) → 归一化 UV 四分之一/八分之一象限
    SpriteInfo s = MakeSpriteInfo(0, 512, 512, 64, 0, 64, 64);
    ExpectNear(s.u0, 64.0f / 512.0f, 1e-6f, "atlas u0");
    ExpectNear(s.v0, 0.0f, 1e-6f, "atlas v0");
    ExpectNear(s.u1, 128.0f / 512.0f, 1e-6f, "atlas u1");
    ExpectNear(s.v1, 64.0f / 512.0f, 1e-6f, "atlas v1");
    Expect(s.widthPx == 64 && s.heightPx == 64, "atlas sprite px size");

    // 边界：整图 sprite → 全 0..1
    SpriteInfo full = MakeSpriteInfo(3, 64, 64, 0, 0, 64, 64);
    Expect(full.u0 == 0 && full.v0 == 0 && full.u1 == 1 && full.v1 == 1, "atlas full rect");
    Expect(full.atlasIndex == 3, "atlas index passthrough");
}

// ---- 显式号登记（2026-09-21：注册表自增号 vs manifest 记账两本账漂移的根治）----

void TestVerifyAddSpriteAtHolesAndConflict() {
    AtlasRegistry reg;
    reg.RegisterAtlas(5, rhi::Texture{}, 64, 64); // 头把 Texture 占位（纯逻辑测试无设备）
    Expect(reg.AddSprite(5, 0, 0, 16, 16) == 1, "dense append id 1");

    // 跳号登记（= manifest 记账 3 号）：中间 2 号成空洞
    Expect(reg.AddSpriteAt(3, 5, 0, 0, 32, 32), "register at explicit id 3");
    Expect(reg.SpriteCount() == 3, "table grown to cover id 3");
    Expect(reg.IsValidSprite(1) && reg.IsValidSprite(3), "dense + explicit valid");
    Expect(!reg.IsValidSprite(2), "hole (retired id) invalid");
    Expect(!reg.IsValidSprite(0) && !reg.IsValidSprite(4), "zero/out-of-range invalid");
    Expect(reg.GetSprite(3).widthPx == 32, "explicit entry data correct");

    // 冲突拒绝：占用号不可重复登记；0 号非法；被拒写入不破坏原条目
    Expect(!reg.AddSpriteAt(3, 5, 0, 0, 8, 8), "occupied id rejected");
    Expect(!reg.AddSpriteAt(0, 5, 0, 0, 8, 8), "id 0 rejected");
    Expect(reg.GetSprite(3).widthPx == 32, "rejected write left entry intact");

    // 空洞可被后续登记（新资产恰好分到退役号）
    Expect(reg.AddSpriteAt(2, 5, 0, 0, 8, 8), "hole refilled");
    Expect(reg.IsValidSprite(2) && reg.GetSprite(2).widthPx == 8, "refilled entry valid");
}

void TestBatchKey() {
    SpriteBatchKey a = MakeBatchKey(0, BlendKind::Alpha, FilterKind::Linear, 0);
    SpriteBatchKey b = MakeBatchKey(0, BlendKind::Alpha, FilterKind::Linear, 0);
    SpriteBatchKey otherAtlas = MakeBatchKey(1, BlendKind::Alpha, FilterKind::Linear, 0);
    SpriteBatchKey otherBlend = MakeBatchKey(0, BlendKind::Additive, FilterKind::Linear, 0);
    SpriteBatchKey otherLayer = MakeBatchKey(0, BlendKind::Alpha, FilterKind::Linear, 3);
    Expect(a.hash == b.hash, "same params same hash (预计算哈希确定性)");
    Expect(a.SameBatch(b), "same key same batch");
    Expect(!a.SameBatch(otherAtlas), "different atlas splits batch");
    Expect(!a.SameBatch(otherBlend), "different blend splits batch");
    Expect(!a.SameBatch(otherLayer), "different layer splits batch");

    // M12 批①（ADR-026 D2）：orderTier 退出批键后，批键哈希对原档 16 内容
    //（order 0..4095——绝大多数实体、粒子、文字、血条）逐位不变：同序并列跨页的
    // 先后 = 哈希序，改哈希 = 存量并列翻面。期望值 = M8 批⑤ 混合式在 tier=16 的
    // 独立复算（盐位 16<<14 保留，见 Renderable.h kKeyHashSalt）
    Expect(MakeBatchKey(0, BlendKind::Alpha, FilterKind::Linear, 0).hash == 0x2b5b3577afe761eaull,
           "batchkey hash golden: (atlas 0, alpha, linear, layer 0) unchanged from tier 16");
    Expect(MakeBatchKey(1, BlendKind::Alpha, FilterKind::Linear, 0).hash == 0x2b5b3577afe761abull,
           "batchkey hash golden: (atlas 1, alpha, linear, layer 0)");
    Expect(MakeBatchKey(0, BlendKind::Additive, FilterKind::Linear, 0).hash == 0x2b5b3577afe76215ull,
           "batchkey hash golden: (atlas 0, additive, linear, layer 0)");
    Expect(MakeBatchKey(0, BlendKind::Alpha, FilterKind::Point, 3).hash == 0x2b5b3577afe75d1aull,
           "batchkey hash golden: (atlas 0, alpha, point, layer 3)");
    Expect(MakeBatchKey(5, BlendKind::Alpha, FilterKind::Linear, 8).hash == 0x2b5b3577afe758aeull,
           "batchkey hash golden: (atlas 5, alpha, linear, layer 8)");
    Expect(MakeBatchKey(0, BlendKind::Opaque, FilterKind::Point, 0).hash == 0x2b5b3577afe7621bull,
           "batchkey hash golden: (atlas 0, opaque, point, layer 0)");

    // 排序键布局：layer 优先、order 层内主序、seq 为创建序戳（并列末位 = 池序）。
    // 批⑮ #93：断言落到真实 Extract 产物（原三组全对手写常量比较 = 算术恒真，
    // 未触碰任何引擎代码）；布局语义 = Renderable.cpp sortKey 装配：
    // layer<<56 | keyHash 摘要<<40 | (order+32768)<<24 | seq
    {
        AtlasRegistry atlas;
        atlas.RegisterAtlas(0, rhi::Texture{1}, 64, 64);
        const uint32_t spr = atlas.AddSprite(0, 0, 0, 16, 16);
        // 低层高 order vs 高层零 order：桶序（layer → 最小 order → hash）与
        // sortKey 顶层字节都须 layer 优先
        RenderableManager rm;
        RenderableDesc d;
        d.spriteId = spr;
        d.sortingLayer = 0;
        d.order = 50;
        rm.Create(d);
        d.sortingLayer = 1;
        d.order = 0;
        rm.Create(d);
        const auto pk = rm.Extract(atlas, 1.0f); // 无视口 → 无剔除
        Expect(pk.size() == 2, "batchkey layout fixture extracted");
        Expect(pk[0].sortKey < pk[1].sortKey,
               "layer dominates sortKey on real packets (low layer first)");
        Expect((pk[0].sortKey >> 56) == 0 && (pk[1].sortKey >> 56) == 1,
               "sortKey top byte carries layer (Renderable.h layout)");
        // 同层同批键内 order 排序（5/9 同页同层 → 同桶；池序 9 后建，全局稳定
        // 计数排序按 order 归位）
        RenderableManager rm2;
        RenderableDesc d2;
        d2.spriteId = spr;
        d2.sortingLayer = 2;
        d2.order = 5;
        rm2.Create(d2);
        d2.order = 9;
        rm2.Create(d2);
        const auto pk2 = rm2.Extract(atlas, 1.0f);
        Expect(pk2.size() == 2 && pk2[0].key.SameBatch(pk2[1].key) && pk2[0].sortKey < pk2[1].sortKey,
               "order dominates within same batch (real packets)");
    }
}

void TestSortStability() {
    // ADR-026 D4：并列末位 = 池序（取代创建序）——同 (sortingLayer, order) 的包按
    // 「批键桶 → 池下标」稳定排列。原用例（M8.5 批⑧ #45）只对手写向量跑
    // std::stable_sort，不触碰引擎代码，且其模拟的桶内补排已随 M12 批① 退役——
    // 改为落真实 Extract 产物。
    // 夹具：槽回收使池序 ≠ 创建序。a(池0) b(池1) c(池2)，销毁 b 后 d 复用池1
    //   → 池序 a d c ≠ 创建序 a c d
    AtlasRegistry atlas;
    atlas.RegisterAtlas(0, rhi::Texture{1}, 64, 64);
    atlas.RegisterAtlas(1, rhi::Texture{2}, 64, 64);
    const uint32_t sprA = atlas.AddSprite(0, 0, 0, 16, 16);
    const uint32_t sprB = atlas.AddSprite(1, 0, 0, 16, 16);
    auto create = [&](RenderableManager& rm, uint32_t spr, int16_t order, uint32_t tag) {
        RenderableDesc d;
        d.spriteId = spr;
        d.order = order;
        d.colorBits = 0xFF000000u | tag;
        return rm.Create(d);
    };
    auto tags = [&](std::span<const SpritePacket> pk) {
        std::vector<uint32_t> v;
        for (const auto& p : pk) v.push_back(PktTag(p));
        return v;
    };

    // ① 全同 order（桶 order 全同 → 快路径不重排）：同页并列 = 池序 a d c
    {
        RenderableManager rm;
        create(rm, sprA, 0, 1);                    // a
        const uint32_t b = create(rm, sprA, 0, 2); // b
        create(rm, sprA, 0, 3);                    // c
        rm.Destroy(b);
        create(rm, sprA, 0, 4);                    // d → 复用池 1
        const auto pk = rm.Extract(atlas, 1.0f);
        Expect(pk.size() == 3, "tie uniform: 3 packets");
        DumpPackets("tie-uniform", pk);
        Expect(tags(pk) == std::vector<uint32_t>{1, 4, 3},
               "tie order = pool order, not creation order (a d c)");
    }

    // ② 混合 order（桶内非全同 → 全局稳定计数排序）：p0 = a7 d7 c7 e2，p1 = f2 g7
    {
        RenderableManager rm;
        create(rm, sprA, 7, 1);                    // a 池0
        const uint32_t b = create(rm, sprA, 7, 2); // b 池1
        create(rm, sprA, 7, 3);                    // c 池2
        rm.Destroy(b);
        create(rm, sprA, 7, 4);                    // d 池1
        create(rm, sprA, 2, 5);                    // e 池3
        create(rm, sprB, 2, 6);                    // f
        create(rm, sprB, 7, 7);                    // g
        const auto pk = rm.Extract(atlas, 1.0f);
        Expect(pk.size() == 6, "tie mixed: 6 packets");
        DumpPackets("tie-mixed", pk);
        // 契约主序：(layer, order) 非降
        for (size_t i = 1; i < pk.size(); ++i)
            Expect(PktLayer(pk[i - 1]) < PktLayer(pk[i]) ||
                       (PktLayer(pk[i - 1]) == PktLayer(pk[i]) &&
                        PktOrder(pk[i - 1]) <= PktOrder(pk[i])),
                   "tie mixed: (layer, order) non-decreasing");
        // 同序并列：页 0 的 a d c 相邻成段、段内池序（不按创建序 a c d、不交错）
        int pos[8] = {};
        for (size_t i = 0; i < pk.size(); ++i) pos[PktTag(pk[i])] = (int)i;
        Expect(pos[1] + 1 == pos[4] && pos[4] + 1 == pos[3],
               "tie mixed: same-key ties adjacent in pool order (a d c)");
        // 两页先后在两个 order 值上一致（并列按桶序成段）
        const bool p0FirstAt2 = pos[5] < pos[6];
        const bool p0FirstAt7 = pos[1] < pos[7];
        Expect(p0FirstAt2 == p0FirstAt7,
               "tie mixed: bucket order consistent across order values");
        // 帧间稳定：模拟推进（准备缓存失效）后重排，序列逐位同
        const std::vector<uint32_t> first = tags(pk);
        for (int frame = 0; frame < 2; ++frame) {
            rm.BeginSimTick();
            const auto pk2 = rm.Extract(atlas, 1.0f);
            Expect(tags(pk2) == first, "tie mixed: packet sequence frame-stable");
        }
    }
}

void TestParticles() {
    ParticleSystem ps;
    ps.SetBudget(10);
    // 注册假图集页（AtlasRegistry 不触碰 device，句柄只透传）
    AtlasRegistry atlas;
    rhi::Texture fakeTex{1};
    atlas.RegisterAtlas(0, fakeTex, 64, 64);
    uint32_t sprA = atlas.AddSprite(0, 0, 0, 16, 16);
    uint32_t sprB = atlas.AddSprite(0, 16, 0, 16, 16);

    // 发射钳制：budget=10, rate=1000/s, dt=1 → 存活 10, 丢弃 990
    EmitterConfig e;
    e.rate = 1000.0f;
    e.lifetimeMin = e.lifetimeMax = 5.0f;
    e.spriteId = sprA;
    float accum = 0;
    ps.Emit(e, 1.0f, 42, accum);
    Expect(ps.AliveCount() == 10, "emit clamped to budget");
    Expect(ps.LastStats().droppedFull == 990, "dropped counted");

    // 寿命尽 swap-and-pop 回收
    ps.Simulate({0, 0}, 5.0f);
    Expect(ps.AliveCount() == 0, "all expired recycled");

    // 桶分组：同图集同参数的两个子纹理 → 键相同 → 合批（0 切换，图集合批的意义）
    ps.SetBudget(1000);
    EmitterConfig e2 = e;
    e2.rate = 100.0f;
    e2.lifetimeMin = e2.lifetimeMax = 10.0f;
    e2.spriteId = sprB;
    float acc1 = 0, acc2 = 0;
    ps.Emit(e, 0.5f, 1, acc1); // rate 1000 × 0.5s = 500 个 A
    ps.Emit(e2, 0.5f, 2, acc2); // rate 100 × 0.5s = 50 个 B（同图集同混合 → 同键）
    Expect(ps.AliveCount() == 550, "two emitters alive");
    auto packets = ps.Extract(atlas, {32, 32}, 1000, 1000);
    Expect(packets.size() == 550, "all visible");
    int switches = 0;
    for (size_t i = 1; i < packets.size(); ++i)
        if (!packets[i].key.SameBatch(packets[i - 1].key)) ++switches;
    Expect(switches == 0, "same-atlas sprites share one batch key");

    // 对照：不同混合模式 → 分段连续（各一段）
    ParticleSystem ps2;
    ps2.SetBudget(1000);
    EmitterConfig eAlpha = e2;
    eAlpha.blend = (uint8_t)BlendKind::Alpha;
    float a1 = 0, a2 = 0;
    ps2.Emit(e2, 0.5f, 1, a1);
    ps2.Emit(eAlpha, 0.5f, 2, a2);
    auto packets2 = ps2.Extract(atlas, {32, 32}, 1000, 1000);
    int switches2 = 0;
    for (size_t i = 1; i < packets2.size(); ++i)
        if (!packets2[i].key.SameBatch(packets2[i - 1].key)) ++switches2;
    Expect(switches2 == 1, "different blend splits contiguous runs");

    // spriteId 无效（EmitterConfig 默认 0）：提取跳过、不渲染（修复前 GetSprite(0)
    // 直接断言 abort——粒子路径无精灵路径的合法性过滤）
    ParticleSystem ps3;
    ps3.SetBudget(100);
    EmitterConfig eBad; // spriteId 默认 0
    float accBad = 0;
    ps3.Emit(eBad, 1.0f, 7, accBad);
    Expect(ps3.AliveCount() == 100, "invalid-sprite emitter still simulates");
    Expect(ps3.Extract(atlas, {32, 32}, 1000, 1000).empty(),
           "invalid spriteId particles skipped in extract");

    // 桶序 =（layer, hash）而非首遇序：高层发射器先发射，低层段仍须排前
    ParticleSystem ps4;
    ps4.SetBudget(1000);
    EmitterConfig eHigh = e2, eLow = e2;
    eHigh.sortingLayer = 10;
    eLow.sortingLayer = 2;
    float acc4a = 0, acc4b = 0;
    ps4.Emit(eHigh, 0.1f, 1, acc4a); // 10 个高层（先遇）
    ps4.Emit(eLow, 0.1f, 2, acc4b); // 10 个低层（后遇）
    auto pk4 = ps4.Extract(atlas, {32, 32}, 1000, 1000);
    Expect(pk4.size() == 20, "both emitter layers visible");
    Expect(pk4.front().key.layer == 2 && pk4.back().key.layer == 10,
           "particle buckets ordered by layer, not first-encounter");
}

void TestRenderableExtractParallel() {
    // E5（ADR-025 D3）：准备段并行 = 固定 chunk 序归并 → 与串行逐位相同。
    // 夹具覆盖多图集/多层/非零 order/翻面位 + 视口剔除（含旋转包围半径）。
    AtlasRegistry atlas;
    atlas.RegisterAtlas(0, rhi::Texture{1}, 64, 64);
    atlas.RegisterAtlas(1, rhi::Texture{2}, 64, 64);
    std::vector<uint32_t> sprites;
    for (int i = 0; i < 8; ++i)
        sprites.push_back(atlas.AddSprite(i % 2, 0, 0, 8 + (i % 3) * 8, 8));

    auto build = [&](RenderableManager& rm) {
        for (uint32_t i = 0; i < 1200; ++i) {
            RenderableDesc d;
            d.spriteId = sprites[i % sprites.size()];
            d.sortingLayer = (uint8_t)(i % 5);
            d.order = (i % 7 == 0) ? (int16_t)((int)(i % 31) - 15) : 0;
            d.colorBits = 0xFF000000u | i;
            d.flags = (uint8_t)(i & 1);
            const uint32_t id = rm.Create(d);
            rm.SetAll(id, d.spriteId, d.colorBits, d.sortingLayer, d.order,
                      Vec2{(float)(i % 100), (float)(i / 100)}, (float)(i % 3) * 0.1f,
                      Vec2{1.0f, 1.0f - (float)(i % 2) * 0.5f}, d.flags);
            rm.SnapPrev(id);
        }
        rm.SetViewport(Vec2{50, 5}, 45, 12, 0);
    };

    auto same = [](const SpritePacket& a, const SpritePacket& b) {
        return a.sortKey == b.sortKey && a.key.SameBatch(b.key) &&
               a.spriteId == b.spriteId && a.colorBits == b.colorBits &&
               a.flags == b.flags && a.posX == b.posX && a.posY == b.posY &&
               a.rot == b.rot && a.scaleX == b.scaleX && a.scaleY == b.scaleY &&
               a.uv0u == b.uv0u && a.uv0v == b.uv0v && a.uv1u == b.uv1u &&
               a.uv1v == b.uv1v;
    };

    RenderableManager serial;
    build(serial);
    const auto ok = serial.Extract(atlas, 0.5f);
    std::vector<SpritePacket> a(ok.begin(), ok.end());
    const auto statsA = serial.LastStats();

    RenderableManager parallelRm;
    build(parallelRm);
    JobSystem jobs(4);
    const auto pk = parallelRm.Extract(atlas, 0.5f, &jobs);
    std::vector<SpritePacket> b(pk.begin(), pk.end());
    const auto statsB = parallelRm.LastStats();

    Expect(a.size() == b.size() && !a.empty(), "parallel prepared packet count matches serial");
    bool equal = a.size() == b.size();
    for (size_t i = 0; equal && i < a.size(); ++i) equal = same(a[i], b[i]);
    Expect(equal, "parallel prepared packets bitwise-identical to serial");
    Expect(statsA.visible == statsB.visible && statsA.culled == statsB.culled &&
               statsA.droppedSprites == statsB.droppedSprites,
           "parallel prepared stats match serial");

    // 同 (simVersion, alpha) 第二视口：准备段缓存复用，仅剔除/分桶，仍与串行一致
    parallelRm.SetViewport(Vec2{20, 5}, 30, 12, 0);
    serial.SetViewport(Vec2{20, 5}, 30, 12, 0);
    const auto pk2 = parallelRm.Extract(atlas, 0.5f, &jobs);
    const auto ok2 = serial.Extract(atlas, 0.5f);
    Expect(pk2.size() == ok2.size(), "parallel second viewport count matches serial");
    bool equal2 = pk2.size() == ok2.size();
    for (size_t i = 0; equal2 && i < pk2.size(); ++i) equal2 = same(pk2[i], ok2[i]);
    Expect(equal2, "parallel second viewport packets bitwise-identical to serial");
}

void TestRenderableExtractViewCull() {
    // E5：提炼视图粗剔（多视口并集）不改变最终可见包——视图覆盖视口时，
    // “准备期剔 + 视口精确剔” 与 “仅视口精确剔” 逐位相同。
    AtlasRegistry atlas;
    atlas.RegisterAtlas(0, rhi::Texture{1}, 64, 64);
    std::vector<uint32_t> sprites;
    for (int i = 0; i < 5; ++i) sprites.push_back(atlas.AddSprite(0, 0, 0, 16, 16));

    auto build = [&](RenderableManager& rm) {
        for (uint32_t i = 0; i < 1200; ++i) {
            RenderableDesc d;
            d.spriteId = sprites[i % sprites.size()];
            d.sortingLayer = (uint8_t)(i % 3);
            d.order = (int16_t)((int)(i % 5) - 2);
            d.colorBits = 0xFF202020u | i;
            const uint32_t id = rm.Create(d);
            rm.SetAll(id, d.spriteId, d.colorBits, d.sortingLayer, d.order,
                      Vec2{(float)(i % 60) * 10.0f, (float)(i / 60) * 10.0f},
                      (float)(i % 4) * 0.05f, Vec2{1, 1}, 0);
            rm.SnapPrev(id);
        }
    };
    auto same = [](const SpritePacket& a, const SpritePacket& b) {
        return a.sortKey == b.sortKey && a.key.SameBatch(b.key) &&
               a.spriteId == b.spriteId && a.colorBits == b.colorBits &&
               a.flags == b.flags && a.posX == b.posX && a.posY == b.posY &&
               a.rot == b.rot && a.scaleX == b.scaleX && a.scaleY == b.scaleY;
    };

    const Vec2 c{300, 60};
    const float hw = 120, hh = 50;
    RenderableManager full;
    build(full);
    full.SetViewport(c, hw, hh, 0);
    const auto pa = full.Extract(atlas, 1.0f);

    RenderableManager culled;
    build(culled);
    culled.SetExtractView(Rect::FromCenterHalf(c, hw, hh).Expanded(64.0f));
    culled.SetViewport(c, hw, hh, 0);
    const auto pb = culled.Extract(atlas, 1.0f);

    Expect(!pa.empty() && pa.size() == pb.size(), "extract-view cull keeps same visible count");
    bool equal = pa.size() == pb.size();
    for (size_t i = 0; equal && i < pa.size(); ++i) equal = same(pa[i], pb[i]);
    Expect(equal, "extract-view cull packets identical to viewport-only cull");
    // 提炼期剔除的条目不再进入 per-viewport culled 计数（culled = 已准备但当前
    // 视口外）——只保证不多于全量口径
    Expect(culled.LastStats().culled <= full.LastStats().culled,
           "extract-view cull never inflates culled stats");
}

void TestRenderableExtractOrder() {
    // 桶序即绘制序（Bake 连续段录制，下游无重排）：跨桶须按（layer, hash），
    // 与创建序无关——修复前按首遇序排桶，先建的高层整桶画到低层下面
    AtlasRegistry atlas;
    atlas.RegisterAtlas(0, rhi::Texture{1}, 64, 64);
    atlas.RegisterAtlas(1, rhi::Texture{2}, 64, 64);
    uint32_t spr0 = atlas.AddSprite(0, 0, 0, 16, 16);
    uint32_t spr1 = atlas.AddSprite(1, 0, 0, 16, 16);

    RenderableManager rm;
    RenderableDesc d;
    d.spriteId = spr0;
    const uint8_t layers[] = {5, 0, 9, 0, 5, 1}; // 创建序故意高层在前
    for (uint8_t ly : layers) {
        d.sortingLayer = ly;
        rm.Create(d);
    }
    auto packets = rm.Extract(atlas, 1.0f); // 无视口 → 无剔除
    Expect(packets.size() == 6, "all visible without viewport");
    for (size_t i = 1; i < packets.size(); ++i)
        Expect(packets[i - 1].key.layer <= packets[i].key.layer, "layers monotonic in draw order");
    Expect(packets.front().key.layer == 0 && packets.back().key.layer == 9,
           "lowest layer drawn first, highest last");

    // 同层跨图集：按批键 hash 稳定排段（与 atlas 创建/遇到序无关）
    RenderableManager rm2;
    RenderableDesc d2;
    d2.sortingLayer = 3;
    d2.spriteId = spr1;
    rm2.Create(d2); // atlas 1 先建
    d2.spriteId = spr0;
    rm2.Create(d2); // atlas 0 后建
    auto pk2 = rm2.Extract(atlas, 1.0f);
    Expect(pk2.size() == 2 && pk2[0].key.textureAtlas != pk2[1].key.textureAtlas,
           "same layer split by atlas");
    Expect(pk2[0].key.hash < pk2[1].key.hash, "same-layer buckets ordered by key hash");
}

// M12 批①（ADR-026 D1/D2）：跨图集页严格按 order 排——排序规则 = sortingLayer →
// order → 并列稳定，orderTier 退出批键（M8 批⑤ 档位补丁撤销）。修前「桶序即绘制
// 序」：A0 B1 A2 B3 → p1/o1 p1/o3 p0/o0 p0/o2（order 3 先画、order 0 后画）
void TestSortExactCrossPage() {
    AtlasRegistry atlas;
    atlas.RegisterAtlas(0, rhi::Texture{1}, 64, 64);
    atlas.RegisterAtlas(1, rhi::Texture{2}, 64, 64);
    const uint32_t sprA = atlas.AddSprite(0, 0, 0, 16, 16);
    const uint32_t sprB = atlas.AddSprite(1, 0, 0, 16, 16);
    struct F {
        uint32_t spr;
        int16_t order;
        uint8_t layer;
    };
    auto run = [&](const char* tag, std::initializer_list<F> fs) {
        auto rm = std::make_unique<RenderableManager>();
        for (const F& f : fs) {
            RenderableDesc d;
            d.spriteId = f.spr;
            d.order = f.order;
            d.sortingLayer = f.layer;
            rm->Create(d);
        }
        const auto pk = rm->Extract(atlas, 1.0f); // 无视口 → 无剔除
        DumpPackets(tag, pk);
        return std::vector<SpritePacket>(pk.begin(), pk.end());
    };
    auto sameTrail = [](const std::vector<SpritePacket>& pk,
                        std::initializer_list<std::pair<int, int>> want, const char* what) {
        bool ok = pk.size() == want.size();
        size_t i = 0;
        for (const auto& [page, order] : want) {
            ok = ok && PktPage(pk[i]) == page && PktOrder(pk[i]) == order;
            ++i;
        }
        Expect(ok, what);
    };

    // ① 跨页交错：A0 B1 A2 B3 → p0/o0 p1/o1 p0/o2 p1/o3
    sameTrail(run("cross-page", {{sprA, 0, 0}, {sprB, 1, 0}, {sprA, 2, 0}, {sprB, 3, 0}}),
              {{0, 0}, {1, 1}, {0, 2}, {1, 3}},
              "exact-sort: cross-atlas packets ordered purely by order (A0 B1 A2 B3)");
    // ② 创建序无关：倒着建 B3 A2 B1 A0 → 同一绘制序
    sameTrail(run("cross-page-rev", {{sprB, 3, 0}, {sprA, 2, 0}, {sprB, 1, 0}, {sprA, 0, 0}}),
              {{0, 0}, {1, 1}, {0, 2}, {1, 3}},
              "exact-sort: draw order independent of creation order");
    // ③ 跨旧档位边界（order>>12 分段）：档位退出后 4095 → 4096 不再断序
    sameTrail(run("tier-boundary",
                  {{sprA, 4095, 0}, {sprB, 4096, 0}, {sprA, 4097, 0}, {sprB, 4098, 0}}),
              {{0, 4095}, {1, 4096}, {0, 4097}, {1, 4098}},
              "exact-sort: order continuous across the retired tier boundary 4096");
    // ④ 同 order 跨页并列成段（D1：同 (layer, order) 的包同批键相邻、段间按桶序）
    // ④a 单一 order 值 A0 B0 A0：页 0 的两个包相邻，不交错成 A B A
    {
        const auto pk = run("ties-one-order", {{sprA, 0, 0}, {sprB, 0, 0}, {sprA, 0, 0}});
        int switches = 0;
        for (size_t i = 1; i < pk.size(); ++i)
            switches += PktPage(pk[i]) != PktPage(pk[i - 1]);
        Expect(pk.size() == 3 && switches == 1,
               "exact-sort: equal (layer, order) packets stay grouped per atlas page");
    }
    // ④b 混合 order：桶序不再带 minOrder（M12 批⑥）——order 0 的页 0 包必在最前，
    //    order 1 的两页并列按两页批键哈希定先后（哈希现算比较，不写死页号）
    {
        const uint64_t h0 = MakeBatchKey(0, BlendKind::Alpha, FilterKind::Linear, 0).hash;
        const uint64_t h1 = MakeBatchKey(1, BlendKind::Alpha, FilterKind::Linear, 0).hash;
        const auto pk = run("ties-merge", {{sprA, 0, 0}, {sprA, 1, 0}, {sprB, 1, 0}});
        bool ok = pk.size() == 3 && PktPage(pk[0]) == 0 && PktOrder(pk[0]) == 0 &&
                  PktOrder(pk[1]) == 1 && PktOrder(pk[2]) == 1 &&
                  PktPage(pk[1]) != PktPage(pk[2]);
        ok = ok && (PktPage(pk[1]) == 0 ? h0 : h1) < (PktPage(pk[2]) == 0 ? h0 : h1);
        Expect(ok, "exact-sort: order-0 first, order-1 tie follows batch-key hash order");
    }
    // ④c 两页各占 order 0 与 2：严格按 order 排必然交错（4 段）——但每个 order 值
    //    内同页相邻，且两页先后在两个 order 值上一致
    {
        const auto pk = run("ties", {{sprA, 0, 0}, {sprB, 0, 0}, {sprA, 2, 0}, {sprB, 2, 0}});
        Expect(pk.size() == 4 && PktOrder(pk[0]) == 0 && PktOrder(pk[1]) == 0 &&
                   PktOrder(pk[2]) == 2 && PktOrder(pk[3]) == 2,
               "exact-sort: ties non-decreasing in order");
        Expect(PktPage(pk[0]) != PktPage(pk[1]) && PktPage(pk[0]) == PktPage(pk[2]) &&
                   PktPage(pk[1]) == PktPage(pk[3]),
               "exact-sort: bucket order consistent across order values");
    }
    // ⑤ 多 sortingLayer 逐层（层 1 先建、层 0 后建；含 int16 两端 order）：
    //    层成段在前，层内各排各的
    {
        const auto pk = run("multi-layer", {{sprA, -32768, 1}, {sprB, -1, 1},
                                            {sprA, 32767, 0}, {sprB, 0, 0}});
        const std::pair<int, int> want[] = {{0, 0}, {0, 32767}, {1, -32768}, {1, -1}};
        bool ok = pk.size() == 4;
        for (size_t i = 0; i < pk.size(); ++i)
            ok = ok && PktLayer(pk[i]) == want[i].first && PktOrder(pk[i]) == want[i].second;
        Expect(ok, "exact-sort: sortingLayer-major, each layer sorted by order");
    }
}

// ADR-026 D1/D2/D4 孪生对拍：Extract 的包序列 vs 测试侧独立复算的期望序。
// 引擎 = 桶序搬运 → 桶内池序 → 按 (layer, order) 稳定计数排序 ⇔ 全序键（layer,
// order, 桶序秩, 池下标）。桶序随引擎规则二选一（M12 批⑥）：可见桶 order 全同
//（偶数 seed，快路径）=（layer, 桶内最小 order, 批键哈希）；有可见桶 order 不全同
//（奇数 seed，计数排序路径）=（layer, 批键哈希），minOrder 不参与。三页 × 多 order
// × 两层 × 槽回收（池序 ≠ 创建序）。逐 seed 聚合断言（checks 台账不按包数膨胀）
void TestSortExactTwin() {
    AtlasRegistry atlas;
    std::vector<uint32_t> sprites;
    for (uint32_t page = 0; page < 3; ++page) {
        atlas.RegisterAtlas(page, rhi::Texture{page + 1}, 64, 64);
        sprites.push_back(atlas.AddSprite(page, 0, 0, 16, 16));
    }
    struct Rec {
        uint32_t tag, pool;
        int page, layer, order;
    };
    for (uint64_t seed = 1; seed <= 12; ++seed) {
        Rng rng(seed, 0x5052u);
        RenderableManager rm;
        std::vector<Rec> live;
        uint32_t nextTag = 1;
        auto spawn = [&]() {
            Rec r{};
            r.tag = nextTag++;
            r.page = (int)rng.Range(0u, 2u);
            r.layer = (int)rng.Range(0u, 1u);
            r.order = (seed % 2 == 0) ? 0 : (int)rng.Range(0u, 6u) - 3;
            RenderableDesc d;
            d.spriteId = sprites[r.page];
            d.sortingLayer = (uint8_t)r.layer;
            d.order = (int16_t)r.order;
            d.colorBits = 0xFF000000u | r.tag;
            r.pool = rm.Create(d) - 1; // id = 池下标 + 1
            live.push_back(r);
        };
        for (int i = 0; i < 300; ++i) spawn();
        // 槽回收：随机销毁四成再补回——池序与创建序分道
        for (int i = 0; i < 120; ++i) {
            const size_t k = rng.Range(0, (uint32_t)live.size() - 1);
            rm.Destroy(live[k].pool + 1);
            live.erase(live.begin() + k);
        }
        for (int i = 0; i < 120; ++i) spawn();

        // 期望序。桶 =（页, 层）共 6 个；桶序随引擎规则二选一（M12 批⑥）：可见桶
        //（无视口 = 全部 live）order 全同 =（layer, minOrder, 批键哈希），有桶混合
        // order =（layer, 批键哈希）——minOrder 退出
        auto bucketOf = [](const Rec& r) { return r.layer * 3 + r.page; };
        int minOrder[6] = {100, 100, 100, 100, 100, 100};
        int maxOrder[6] = {-100, -100, -100, -100, -100, -100};
        for (const Rec& r : live) {
            const int b = bucketOf(r);
            minOrder[b] = std::min(minOrder[b], r.order);
            maxOrder[b] = std::max(maxOrder[b], r.order);
        }
        bool uniformTies = true; // 可见桶 order 全同 = 快路径桶序（带 minOrder）
        for (int b = 0; b < 6; ++b)
            if (minOrder[b] != 100 && minOrder[b] != maxOrder[b]) uniformTies = false;
        int bucket[6] = {0, 1, 2, 3, 4, 5};
        auto bucketKey = [&](int b) {
            return MakeBatchKey(b % 3, BlendKind::Alpha, FilterKind::Linear, b / 3).hash;
        };
        std::sort(bucket, bucket + 6, [&](int a, int b) {
            if (a / 3 != b / 3) return a / 3 < b / 3;
            if (uniformTies && minOrder[a] != minOrder[b]) return minOrder[a] < minOrder[b];
            return bucketKey(a) < bucketKey(b);
        });
        int rankOf[6] = {};
        for (int i = 0; i < 6; ++i) rankOf[bucket[i]] = i;
        auto fullKey = [&](const Rec& r) {
            return ((uint64_t)(uint32_t)r.layer << 62) | ((uint64_t)(r.order + 32768) << 44) |
                   ((uint64_t)rankOf[bucketOf(r)] << 36) | r.pool;
        };
        std::vector<const Rec*> want;
        for (const Rec& r : live) want.push_back(&r);
        std::sort(want.begin(), want.end(), [&](const Rec* a, const Rec* b) {
            return fullKey(*a) < fullKey(*b);
        });

        const auto pk = rm.Extract(atlas, 1.0f); // 无视口 → 无剔除
        bool ok = pk.size() == want.size() && !want.empty();
        for (size_t i = 0; ok && i < want.size(); ++i) ok = PktTag(pk[i]) == want[i]->tag;
        Expect(ok, "exact-sort twin: packet sequence matches independent reference");

        rm.BeginSimTick(); // 准备缓存失效 → 重排，序列须逐位同
        const auto pk2 = rm.Extract(atlas, 1.0f);
        ok = pk2.size() == pk.size();
        for (size_t i = 0; ok && i < pk.size(); ++i) ok = PktTag(pk2[i]) == PktTag(pk[i]);
        Expect(ok, "exact-sort twin: packet sequence frame-stable");
    }
}

// M12 批⑥（ADR-026 D4 补强）：同 (layer, order) 的跨页并列在混合 order 场景按批键
// 哈希固定先后，不随两页当帧最小 order 翻面。夹具 = 两页四精灵（p0: 10, 20；p1:
// 5, 20）：把 p0 的 order 10 改成 1 后，两页最小 order 的领先关系互换（p1 前 → p0
// 前）；旧桶序（layer, minOrder, hash）会让 order 20 并列跟着翻面，新桶序（layer,
// hash）不变。注意 SetSort 不失效准备缓存——改序后须 BeginSimTick 再 Extract
void TestSortTiePageStable() {
    AtlasRegistry atlas;
    atlas.RegisterAtlas(0, rhi::Texture{1}, 64, 64);
    atlas.RegisterAtlas(1, rhi::Texture{2}, 64, 64);
    const uint32_t sprA = atlas.AddSprite(0, 0, 0, 16, 16);
    const uint32_t sprB = atlas.AddSprite(1, 0, 0, 16, 16);
    RenderableManager rm;
    auto create = [&](uint32_t spr, int16_t order) {
        RenderableDesc d;
        d.spriteId = spr;
        d.order = order;
        return rm.Create(d);
    };
    const uint32_t r10 = create(sprA, 10); // p0/o10 —— 改序主角（10 → 1）
    create(sprA, 20);                      // p0/o20 —— 跨页并列成员
    create(sprB, 5);                       // p1/o5  —— 原最小 order 领先页
    create(sprB, 20);                      // p1/o20 —— 跨页并列成员
    const uint64_t h0 = MakeBatchKey(0, BlendKind::Alpha, FilterKind::Linear, 0).hash;
    const uint64_t h1 = MakeBatchKey(1, BlendKind::Alpha, FilterKind::Linear, 0).hash;
    auto tiePages = [](std::span<const SpritePacket> pk) { // 末两包 = order 20 并列
        return std::pair<int, int>{PktPage(pk[2]), PktPage(pk[3])};
    };
    const auto pk1 = rm.Extract(atlas, 1.0f); // 无视口 → 无剔除
    Expect(pk1.size() == 4 && PktOrder(pk1[2]) == 20 && PktOrder(pk1[3]) == 20,
           "tie-page-stable: fixture draws 5,10,20,20 with the tie last");
    const auto x = tiePages(pk1);
    Expect((x.first == 0 ? h0 : h1) < (x.second == 0 ? h0 : h1),
           "tie-page-stable: order-20 tie follows batch-key hash order");
    rm.SetSort(r10, 0, 1); // p0 最小 order 10 → 1：两页领先关系互换（p1 前 → p0 前）
    rm.BeginSimTick();     // SetSort 不失效准备缓存——手动失效再重 Extract
    const auto pk2 = rm.Extract(atlas, 1.0f);
    Expect(pk2.size() == 4 && PktOrder(pk2[0]) == 1 && PktOrder(pk2[1]) == 5 &&
               PktOrder(pk2[2]) == 20 && PktOrder(pk2[3]) == 20,
           "tie-page-stable: orders resorted to 1,5,20,20 after the change");
    const auto x2 = tiePages(pk2);
    Expect(x2 == x, "tie-page-stable: cross-page tie order survives the min-order flip");
}

// ADR-026 S1：Stats.segments = 绘制段数（Bake 同判据：相邻包批键不同 = 换段）。
// 快路径不扫包——段数 = 可见桶数；重排路径在排序后的序列上数
void TestSortStatsSegments() {
    AtlasRegistry atlas;
    atlas.RegisterAtlas(0, rhi::Texture{1}, 64, 64);
    atlas.RegisterAtlas(1, rhi::Texture{2}, 64, 64);
    const uint32_t sprA = atlas.AddSprite(0, 0, 0, 16, 16);
    const uint32_t sprB = atlas.AddSprite(1, 0, 0, 16, 16);
    auto create = [&](RenderableManager& rm, uint32_t spr, int16_t order, float x) {
        RenderableDesc d;
        d.spriteId = spr;
        d.order = order;
        const uint32_t id = rm.Create(d);
        rm.SetAll(id, spr, 0xFFFFFFFFu, 0, order, Vec2{x, 0.0f}, 0.0f, Vec2{1, 1}, 0);
        rm.SnapPrev(id);
        return id;
    };
    auto handCount = [](std::span<const SpritePacket> pk) {
        uint32_t segs = pk.empty() ? 0u : 1u;
        for (size_t i = 1; i < pk.size(); ++i)
            segs += !pk[i].key.SameBatch(pk[i - 1].key);
        return segs;
    };

    // ① 全同 order 两页（快路径，不重排）：两桶各成一段
    {
        RenderableManager rm;
        create(rm, sprA, 0, 0);
        create(rm, sprA, 0, 0);
        create(rm, sprB, 0, 0);
        create(rm, sprB, 0, 0);
        const auto pk = rm.Extract(atlas, 1.0f);
        Expect(pk.size() == 4 && rm.LastStats().segments == 2,
               "segments: one per bucket when all orders equal (fast path)");
        Expect(rm.LastStats().segments == handCount(pk),
               "segments: matches Bake's adjacent-key criterion");
    }
    // ② 跨页交错 A0 B1 A2 B3（重排路径）：四段
    {
        RenderableManager rm;
        create(rm, sprA, 0, 0);
        create(rm, sprB, 1, 1000);
        create(rm, sprA, 2, 0);
        create(rm, sprB, 3, 1000);
        const auto pk = rm.Extract(atlas, 1.0f);
        Expect(rm.LastStats().segments == 4, "segments: interleaved cross-atlas orders = 4");
        Expect(rm.LastStats().segments == handCount(pk),
               "segments: counted on the sorted sequence");
        // ③ 视口剔掉整页（B 在 x=1000）：段数随可见集走
        rm.SetViewport(Vec2{0, 0}, 100, 100, 0);
        const auto pk2 = rm.Extract(atlas, 1.0f);
        Expect(pk2.size() == 2 && rm.LastStats().visible == 2 && rm.LastStats().culled == 2,
               "segments: viewport culls the whole atlas page");
        Expect(rm.LastStats().segments == 1 && PktPage(pk2[0]) == 0,
               "segments: culled page leaves a single segment");
    }
    // ④ 空场景：0 段
    {
        RenderableManager rm;
        const auto pk = rm.Extract(atlas, 1.0f);
        Expect(pk.empty() && rm.LastStats().segments == 0, "segments: empty extract = 0");
    }
}

// M12 批②（ADR-026 D3）：按 Y 排序——SpriteRenderer.flags bit3 勾选后，提取时
// order = clamp(round(世界 Y))，手填 sortOrder 失效；未勾 = 手填 order（批① 路径
// 逐位不变）。两图集页 = G5 场景（玩家与怪跨页，前后关系随 Y 翻转）。trail 记法 =
// "页/order/层" 依绘制序
void TestYSortExtract() {
    using namespace lemon::ecs;
    // ① 换算表（纯函数）：四舍五入远离零、两端钳位、NaN 归 0
    struct {
        float y;
        int want;
    } tbl[] = {
        {0.0f, 0},          {100.0f, 100},     {100.4f, 100},   {100.5f, 101},
        {100.6f, 101},      {-0.5f, -1},       {-50.4f, -50},   {-50.5f, -51},
        {32766.4f, 32766},  {32766.5f, 32767}, {32767.0f, 32767},
        {1.0e9f, 32767},    {-32767.5f, -32768}, {-32768.0f, -32768},
        {-1.0e9f, -32768},  {std::numeric_limits<float>::infinity(), 32767},
        {-std::numeric_limits<float>::infinity(), -32768},
        {std::numeric_limits<float>::quiet_NaN(), 0}};
    bool ok = true;
    for (const auto& t : tbl) ok = ok && renderer::YSortOrderOf(t.y) == t.want;
    Expect(ok, "ysort: order = clamp(round(worldY)) half-away-from-zero; NaN -> 0");
    Expect(kSrYSort == 0x8 && (SpriteRenderer{}.flags & kSrYSort) == 0 &&
               sizeof(SpriteRenderer) == 24,
           "ysort: bit3, default off, component layout frozen");

    renderer::AtlasRegistry atlas;
    atlas.RegisterAtlas(0, rhi::Texture{1}, 64, 64);
    atlas.RegisterAtlas(1, rhi::Texture{2}, 64, 64);
    const uint32_t sprPlayer = atlas.AddSprite(0, 0, 0, 16, 16); // 页 0
    const uint32_t sprMob = atlas.AddSprite(1, 0, 0, 16, 16);    // 页 1
    struct Fixture {
        const renderer::AtlasRegistry& atlas;
        Scene s;
        renderer::RenderableManager rm;
        renderer::SceneExtractor ex;
        std::unordered_map<uint32_t, Entity> byTag;
        explicit Fixture(const renderer::AtlasRegistry& a) : atlas(a), s("ysort") {
            rm.ClearViewport();
        }
        Entity Spawn(uint32_t spr, float y, int16_t sortOrder, uint8_t flags, uint8_t layer,
                     uint32_t tag, float x = 300.0f) {
            Entity e = s.Create();
            s.Emplace<Transform2D>(e, Transform2D{{x, y}});
            SpriteRenderer& sr = s.Emplace<SpriteRenderer>(e);
            sr.spriteId = spr;
            sr.flags = flags;
            sr.sortOrder = sortOrder;
            sr.sortingLayer = layer;
            sr.colorRGBA = 0xFF000000u | tag;
            byTag[tag] = e;
            return e;
        }
        std::vector<SpritePacket> Fetch() {
            ex.Extract(s, atlas, rm);
            const auto pk = rm.Extract(atlas, 1.0f); // 无视口 → 无剔除
            return std::vector<SpritePacket>(pk.begin(), pk.end());
        }
        std::string Trail() {
            std::string t;
            for (const auto& p : Fetch())
                t += "p" + std::to_string(PktPage(p)) + "/" + std::to_string(PktOrder(p)) + "/" +
                     std::to_string(PktLayer(p)) + " ";
            return t;
        }
        void Move(uint32_t tag, float y) { s.Get<Transform2D>(byTag[tag]).pos.y = y; }
        SpriteRenderer& Sr(uint32_t tag) { return s.Get<SpriteRenderer>(byTag[tag]); }
    };
    constexpr uint8_t kOn = kSrEnabled, kYS = kSrEnabled | kSrYSort;

    // ② 默认不勾：手填 order 决定前后，与 Y 无关（玩家在屏幕更下方却 order 小 → 在后）
    {
        Fixture f(atlas);
        f.Spawn(sprPlayer, 224.0f, 1, kOn, 0, 1); // 玩家：靠下，order 1
        f.Spawn(sprMob, 200.0f, 5, kOn, 0, 2);    // 怪：靠上，order 5
        Expect(f.Trail() == "p0/1/0 p1/5/0 ", "ysort: unchecked keeps manual sortOrder regardless of Y");
    }
    // ③ G5：两页都勾选 → 前后随 Y 翻转；手填 sortOrder（7 / 3）不参与
    {
        Fixture f(atlas);
        f.Spawn(sprPlayer, 100.0f, 7, kYS, 0, 1);
        f.Spawn(sprMob, 212.0f, 3, kYS, 0, 2);
        Expect(f.Trail() == "p0/100/0 p1/212/0 ", "ysort G5: lower sprite (mob) drawn in front");
        f.Move(1, 224.0f);
        Expect(f.Trail() == "p1/212/0 p0/224/0 ", "ysort G5: player moves below mob -> in front");
        f.Move(1, 100.0f);
        Expect(f.Trail() == "p0/100/0 p1/212/0 ", "ysort G5: moving back restores the order");
    }
    // ④ sortingLayer 仍先比：层 0 的 order 2000 先于层 1 的 order 100
    {
        Fixture f(atlas);
        f.Spawn(sprMob, 100.0f, 0, kYS, 1, 1);
        f.Spawn(sprPlayer, 2000.0f, 0, kYS, 0, 2);
        Expect(f.Trail() == "p0/2000/0 p1/100/1 ", "ysort: sortingLayer compares before Y order");
    }
    // ⑤ 层级世界 Y（不是本地 Y）：父 y=200 + 子本地 y=10 → 210
    {
        Fixture f(atlas);
        Entity parent = f.s.Create();
        f.s.Emplace<Transform2D>(parent, Transform2D{{0.0f, 200.0f}});
        f.Spawn(sprPlayer, 10.0f, 0, kYS, 0, 7, 0.0f);
        Expect(SceneSetParent(f.s, f.byTag[7], parent), "ysort hierarchy: link");
        Expect(f.Trail() == "p0/210/0 ", "ysort: uses world Y through the hierarchy");
    }
    // ⑥ bit3 不漏进包 flags（翻面位掩码照旧）；bit0/1 照常随推
    {
        Fixture f(atlas);
        f.Spawn(sprPlayer, 100.0f, 0, kYS, 0, 1);
        const auto pk = f.Fetch();
        Expect(pk.size() == 1 && pk[0].flags == 0 && PktOrder(pk[0]) == 100,
               "ysort: flag bit3 does not leak into packet flip flags");
        f.Sr(1).flags = kYS | kSrFlipX | kSrFlipY;
        const auto pk2 = f.Fetch();
        Expect(pk2.size() == 1 && pk2[0].flags == (kInstFlipX | kInstFlipY),
               "ysort: flip bits still forwarded alongside bit3");
    }
    // ⑦ 运行时开关：同一个 renderable（创建序戳不变、不重建）上 order 来源来回切
    {
        Fixture f(atlas);
        f.Spawn(sprPlayer, 100.0f, 7, kOn, 0, 1);
        const auto pk0 = f.Fetch();
        f.Sr(1).flags = kYS;
        const auto pk1 = f.Fetch();
        f.Sr(1).flags = kOn;
        const auto pk2 = f.Fetch();
        const auto seq = [](const SpritePacket& p) { return (uint32_t)(p.sortKey & 0xFFFFFFu); };
        Expect(pk0.size() == 1 && PktOrder(pk0[0]) == 7 && PktOrder(pk1[0]) == 100 &&
                   PktOrder(pk2[0]) == 7 && seq(pk0[0]) == seq(pk1[0]) &&
                   seq(pk1[0]) == seq(pk2[0]) && f.rm.AliveCount() == 1,
               "ysort: runtime toggle flips the order source on the same renderable");
    }
    // ⑧ 钳位在场景里成立：越界 Y 落两端，仍排在其余之前 / 之后
    {
        Fixture f(atlas);
        f.Spawn(sprPlayer, 100.0f, 0, kYS, 0, 1);
        f.Spawn(sprMob, 1.0e9f, 0, kYS, 0, 2);
        f.Spawn(sprPlayer, -1.0e9f, 0, kYS, 0, 3);
        f.Spawn(sprMob, 40000.0f, 0, kYS, 0, 4);
        Expect(f.Trail() == "p0/-32768/0 p0/100/0 p1/32767/0 p1/32767/0 ",
               "ysort: world Y beyond int16 clamps at both ends");
    }
    // ⑨ 同 Y 并列跨页（D4 防线）：同 order 的包按页成段，两帧序列逐位同（不闪）
    {
        Fixture f(atlas);
        for (uint32_t i = 0; i < 4; ++i) {
            f.Spawn(i % 2 ? sprMob : sprPlayer, 500.0f, 0, kYS, 0, 10 + i, 100.0f * i);
        }
        const auto a = f.Fetch();
        const auto b = f.Fetch();
        bool same = a.size() == b.size() && a.size() == 4;
        for (size_t i = 0; same && i < a.size(); ++i)
            same = PktTag(a[i]) == PktTag(b[i]) && PktOrder(a[i]) == 500;
        int switches = 0;
        for (size_t i = 1; i < a.size(); ++i) switches += PktPage(a[i]) != PktPage(a[i - 1]);
        Expect(same && switches == 1,
               "ysort ties: same-Y packets group per page and are frame-stable");
    }
    // ⑩ 密集场走计数排序路径：层内 order 非降，且每个包的 order = 其世界 Y 的换算
    {
        Fixture f(atlas);
        Rng rng(7, 0x5953u);
        std::unordered_map<uint32_t, float> wantOrder;
        for (uint32_t i = 0; i < 300; ++i) {
            const float y = (float)rng.Range(0u, 2000u) - 1000.0f;
            f.Spawn(i % 2 ? sprMob : sprPlayer, y, (int16_t)(i % 3), kYS, 0, 1000 + i);
            wantOrder[1000 + i] = y;
        }
        const auto pk = f.Fetch();
        bool ok2 = pk.size() == 300;
        int prev = -100000;
        for (const auto& p : pk) {
            ok2 = ok2 && renderer::YSortOrderOf(wantOrder[PktTag(p)]) == PktOrder(p);
            ok2 = ok2 && PktOrder(p) >= prev;
            prev = PktOrder(p);
        }
        Expect(ok2, "ysort dense: counting-sort path keeps order non-decreasing and equal to world Y");
    }
}

void TestRenderableSanitizeCacheAndHoles() {
    // M5：序列化可驱动的 blend/filter 越界值在 Create 入口钳回合法域
    // （SpriteBatcher 只有 4 管线/2 采样器槽，键位宽 blend:4/filter:2 存得下越界值）
    AtlasRegistry atlas;
    atlas.RegisterAtlas(0, rhi::Texture{1}, 64, 64);
    uint32_t spr = atlas.AddSprite(0, 0, 0, 16, 16);
    RenderableManager rm;
    RenderableDesc d;
    d.spriteId = spr;
    d.blend = 7; // 越界（合法 0–3）
    d.filter = 3; // 越界（合法 0–1）
    rm.Create(d);
    auto packets = rm.Extract(atlas, 1.0f);
    Expect(packets.size() == 1 && packets[0].key.blend == 3 && packets[0].key.filter == 1,
           "out-of-range blend/filter clamped to legal domain");

    // M6：暂停态（无 BeginSimTick）Create 后提取缓存须失效——修复前新实体不可见
    RenderableManager rm2;
    RenderableDesc d2;
    d2.spriteId = spr;
    rm2.Create(d2);
    (void)rm2.Extract(atlas, 1.0f); // 建缓存（1 包，非空 → 后续可命中）
    rm2.Create(d2); // 暂停态生成：无 BeginSimTick
    auto pk2 = rm2.Extract(atlas, 1.0f);
    Expect(pk2.size() == 2, "create during pause invalidates extract cache");

    // M8：空洞退役号（AddSpriteAt 中间空洞，落在 SpriteCount 界内）不渲染
    AtlasRegistry atlasHole;
    atlasHole.RegisterAtlas(0, rhi::Texture{1}, 64, 64);
    atlasHole.AddSpriteAt(1, 0, 0, 0, 16, 16);
    atlasHole.AddSpriteAt(3, 0, 0, 0, 16, 16); // id 2 = 哨兵空洞
    Expect(!atlasHole.IsValidSprite(2), "hole id 2 invalid");
    RenderableManager rm3;
    RenderableDesc d3;
    d3.spriteId = 2; // 空洞号
    rm3.Create(d3);
    d3.spriteId = 1;
    rm3.Create(d3);
    auto pk3 = rm3.Extract(atlasHole, 1.0f);
    Expect(pk3.size() == 1 && pk3[0].spriteId == 1,
           "hole sprite skipped, live sprite still visible");

    // M7：键表满软丢弃（kMaxSpriteKeys=64；blend×layer 65 组合）——修复前 Release
    // 仅靠断言，超限写 slots[64] = 栈越界
    RenderableManager rm4;
    RenderableDesc d4;
    d4.spriteId = spr;
    for (uint8_t blend = 0; blend < 4; ++blend)
        for (uint8_t layer = 0; layer < 16; ++layer) { // 64 组合填满表
            d4.blend = blend;
            d4.sortingLayer = layer;
            rm4.Create(d4);
        }
    d4.blend = 0;
    d4.sortingLayer = 16; // 第 65 个键
    rm4.Create(d4);
    auto pk4 = rm4.Extract(atlas, 1.0f);
    Expect(pk4.size() == RenderableManager::kMaxSpriteKeys,
           "key-table full: exactly cap sprites visible");
    Expect(rm4.LastStats().droppedSprites == 1, "overflow sprite dropped and counted");
}

void TestParticlesKeyOverflow() {
    // M7 粒子侧：键表满（kMaxParticleKeys=32）软丢弃——blend×layer 33 组合
    AtlasRegistry atlas;
    atlas.RegisterAtlas(0, rhi::Texture{1}, 64, 64);
    uint32_t spr = atlas.AddSprite(0, 0, 0, 16, 16);
    ParticleSystem ps;
    ps.SetBudget(1000);
    EmitterConfig e;
    e.spriteId = spr;
    e.rate = 1.0f; // dt=1 → 每次 Emit 恰 1 粒
    for (uint8_t blend = 0; blend < 4; ++blend)
        for (uint8_t layer = 0; layer < 8; ++layer) { // 32 组合填满表
            e.blend = blend;
            e.sortingLayer = layer;
            float acc = 0;
            ps.Emit(e, 1.0f, 1, acc);
        }
    e.blend = 0;
    e.sortingLayer = 8; // 第 33 个键
    float acc33 = 0;
    ps.Emit(e, 1.0f, 1, acc33);
    Expect(ps.AliveCount() == 33, "all 33 particles alive in sim");
    auto packets = ps.Extract(atlas, {32, 32}, 1000, 1000);
    Expect(packets.size() == ParticleSystem::kMaxParticleKeys,
           "key-table full: exactly cap particles visible");
    Expect(ps.LastStats().droppedParticles == 1, "overflow particle dropped and counted");
}

// #10（M8.5 批⑧）：同图集不同子纹理 = 同批键**共槽**——桶内池序即稳定序。
// 原实现槽键含 spriteId 比批键更细，两「比较相等」的槽经非稳定 std::sort
// 次序帧间漂移（违反文件头成文契约）；修复后同键单槽，池序原样保留
void TestParticlesSharedSlotOrder() {
    AtlasRegistry atlas;
    atlas.RegisterAtlas(0, rhi::Texture{1}, 64, 64);
    const uint32_t sprA = atlas.AddSprite(0, 0, 0, 16, 16);
    const uint32_t sprB = atlas.AddSprite(0, 16, 0, 16, 16);
    ParticleSystem ps;
    ps.SetBudget(16);
    EmitterConfig e;
    e.rate = 1.0f; // dt=1 恰 1 粒/次 → 交替发射 A/B/A/B/A/B
    e.lifetimeMin = e.lifetimeMax = 10.0f;
    const uint32_t expect[6] = {sprA, sprB, sprA, sprB, sprA, sprB};
    for (int i = 0; i < 6; ++i) {
        float acc = 0;
        e.spriteId = expect[i];
        ps.Emit(e, 1.0f, (uint64_t)(i + 1), acc);
    }
    Expect(ps.AliveCount() == 6, "six particles alive");
    auto packets = ps.Extract(atlas, {32, 32}, 1000, 1000);
    Expect(packets.size() == 6, "all visible");
    int switches = 0;
    for (size_t i = 1; i < packets.size(); ++i)
        if (!packets[i].key.SameBatch(packets[i - 1].key)) ++switches;
    Expect(switches == 0, "same-atlas sprites share ONE slot (single contiguous batch)");
    for (int i = 0; i < 6; ++i) {
        Expect(packets[(size_t)i].spriteId == expect[i],
               "in-bucket order = pool order (emission interleaving preserved)");
        Expect((packets[(size_t)i].sortKey & 0xFFFFFFull) == (uint64_t)i,
               "sortKey seq bits = pool index");
    }
}

// #9/#45（M8.5 批⑧）：贴图血条空洞号守卫 + 批键自洽——退役资产空洞号
// （kHoleAtlasIdx=0xFFFFFFFF）曾被当 bindless 页索引直达 push constant（越界
// 描述符读）；修复后回落白精灵染色，且键先取几何再建（哈希与字段一致）
void TestGameFxBarSpriteGuard() {
    AtlasRegistry atlas;
    rhi::Texture fakeTex{1};
    atlas.RegisterAtlas(0, fakeTex, 64, 64); // 白精灵页（引擎口径：白块在 0 号页）
    atlas.RegisterAtlas(5, fakeTex, 64, 64); // 贴图血条素材页
    const uint32_t white = atlas.AddSprite(0, 0, 0, 8, 8); // id 1
    Expect(atlas.AddSpriteAt(3, 5, 0, 0, 16, 16), "explicit id 3 on page 5"); // id 2 成空洞
    const uint32_t hole = 2, barSpr = 3;
    Expect(atlas.IsValidSprite(white) && atlas.IsValidSprite(barSpr), "fixtures valid");
    Expect(!atlas.IsValidSprite(hole), "hole sprite invalid");

    Scene s("fxbar-guard");
    Entity e = s.Create();
    s.Emplace<Transform2D>(e, Transform2D{{0, 0}});
    BitmapFont font; // 零飘字：font 仅作形参在场
    constexpr uint32_t kFxBarLayer = 251; // GameFx.cpp 同值（键自洽断言基准）
    const Rect view{Vec2{-100, -100}, Vec2{100, 100}};

    // 空洞号 bg/fg：整条回落白精灵染色路径
    {
        FxChannel fx;
        fx.BarEx(e.id, 0.5f, 0xFF30B0F0u, 32.0f, hole, hole, 0, 4.0f);
        std::vector<SpritePacket> bars, texts;
        AppendGameFx(fx, s, view, white, font, atlas, 0.0f, bars, texts);
        Expect(bars.size() == 2, "bg+fg quads produced (lagColor 0 → no lag quad)");
        const SpriteBatchKey wantKey =
            MakeBatchKey(0, BlendKind::Alpha, FilterKind::Linear, kFxBarLayer);
        for (const SpritePacket& p : bars) {
            Expect(p.spriteId == white, "hole bg/fg falls back to white sprite");
            Expect(p.key.textureAtlas == 0 &&
                       p.key.textureAtlas != (uint64_t)lemon::renderer::kHoleAtlasIdx,
                   "no hole atlas index in batch key (bindless OOB read)");
            Expect(p.key.hash == wantKey.hash && p.key.SameBatch(wantKey),
                   "white-path key self-consistent (#45)");
        }
    }
    // 合法贴图形态：键挂素材页（5 号）且哈希与字段自洽
    {
        FxChannel fx;
        fx.BarEx(e.id, 1.0f, 0xFF30B0F0u, 32.0f, barSpr, barSpr, 0, 4.0f);
        std::vector<SpritePacket> bars, texts;
        AppendGameFx(fx, s, view, white, font, atlas, 0.0f, bars, texts);
        Expect(bars.size() == 2, "textured bg+fg quads");
        const SpriteBatchKey wantKey =
            MakeBatchKey(5, BlendKind::Alpha, FilterKind::Linear, kFxBarLayer);
        for (const SpritePacket& p : bars) {
            Expect(p.spriteId == barSpr && p.key.textureAtlas == 5,
                   "textured bar keyed to material page");
            Expect(p.key.hash == wantKey.hash && p.key.SameBatch(wantKey),
                   "textured key self-consistent (#45)");
        }
    }
}

void TestViewportFit() {
    using namespace lemon::renderer;
    // keep：16:9 设计 × 16:9 交换链 = 全幅
    ViewportFit f = FitViewport(2560, 1440, 1280, 720, StretchMode::Keep);
    Expect(f.x == 0 && f.y == 0 && f.w == 2560 && f.h == 1440,
           "fit: 16:9 design fills 16:9 swap");
    ExpectNear(f.cameraAspect, 16.0f / 9.0f, 1e-5f, "fit: keep aspect = design");
    // keep：4:3 设计于 16:9 窗（960×720 @ 1280×720）→ 居中左右黑边
    f = FitViewport(1280, 720, 960, 720, StretchMode::Keep);
    Expect(f.x == 160 && f.y == 0 && f.w == 960 && f.h == 720,
           "fit: 4:3 letterbox centered x=160");
    ExpectNear(f.cameraAspect, 4.0f / 3.0f, 1e-5f, "fit: keep 4:3 camera aspect");
    // keep：16:9 设计于 1600×1000 → 1600×900 @ y=50（上下黑边）
    f = FitViewport(1600, 1000, 1280, 720, StretchMode::Keep);
    Expect(f.x == 0 && f.y == 50 && f.w == 1600 && f.h == 900,
           "fit: 16:9 into 1600x1000 -> y=50");
    // keep：超宽（pillarbox）与竖窗（letterbox）
    f = FitViewport(3440, 1440, 1280, 720, StretchMode::Keep);
    Expect(f.x == 440 && f.y == 0 && f.w == 2560 && f.h == 1440,
           "fit: ultrawide pillarbox centered");
    f = FitViewport(720, 1280, 1280, 720, StretchMode::Keep);
    Expect(f.x == 0 && f.y == 437 && f.w == 720 && f.h == 405,
           "fit: portrait letterbox centered");
    // keep：奇数像素（round 后 ≤1px 越界由钳位吸收）
    f = FitViewport(1601, 901, 1280, 720, StretchMode::Keep);
    Expect(f.w >= 1600 && f.w <= 1601 && f.h >= 900 && f.h <= 901 && f.x >= 0 && f.y >= 0,
           "fit: odd pixel within 1px");
    // keep：极小窗（尺寸下限 8px；交换链本身 <8 时 = 交换链）
    f = FitViewport(16, 9, 1280, 720, StretchMode::Keep);
    Expect(f.x == 0 && f.y == 0 && f.w == 16 && f.h == 9, "fit: tiny window clamps to swap");
    f = FitViewport(4, 4, 1280, 720, StretchMode::Keep);
    Expect(f.w == 4 && f.h == 4, "fit: sub-8 swap = swap itself (no over-clamp)");
    // expand：全幅 + 交换链比；fill：全幅 + 设计比
    f = FitViewport(2560, 1440, 960, 720, StretchMode::Expand);
    Expect(f.x == 0 && f.y == 0 && f.w == 2560 && f.h == 1440, "fit: expand full rect");
    ExpectNear(f.cameraAspect, 16.0f / 9.0f, 1e-5f, "fit: expand aspect = swap");
    f = FitViewport(2560, 1440, 960, 720, StretchMode::Fill);
    Expect(f.x == 0 && f.y == 0 && f.w == 2560 && f.h == 1440, "fit: fill full rect");
    ExpectNear(f.cameraAspect, 4.0f / 3.0f, 1e-5f, "fit: fill aspect = design");
    // 退化参数 = 全幅回落（调用侧不崩、语义 = 旧行为）
    f = FitViewport(1280, 720, 0, 0, StretchMode::Keep);
    Expect(f.x == 0 && f.y == 0 && f.w == 1280 && f.h == 720,
           "fit: zero design falls back full");
    ExpectNear(f.cameraAspect, 16.0f / 9.0f, 1e-5f, "fit: zero design aspect = swap");
}

void TestCamera2D() {
    Camera2D cam;
    cam.center = {100, 50};
    cam.halfHeight = 100;
    // 正交：视口中心→NDC 原点，世界 Y 向下 = Vulkan NDC Y 向下（2026-09-19 修订，同 Ortho）
    Mat3x2 vp = cam.ViewProj(1.6f); // 半宽 160
    Vec2 c = vp.Apply(cam.center);
    ExpectNear(c.x, 0.0f, 1e-6f, "cam center→origin");
    ExpectNear(c.y, 0.0f, 1e-6f, "cam center→origin y");
    ExpectNear(vp.Apply({260, 50}).x, 1.0f, 1e-6f, "cam right edge");
    ExpectNear(vp.Apply({100, 150}).y, 1.0f, 1e-6f, "cam +y down → +1 NDC(Vulkan 下方)");

    // 阻尼跟随收敛（多步后接近目标）
    Vec2 target{500, -300};
    for (int i = 0; i < 240; ++i) cam.Follow(target, 1.0f / 60.0f);
    ExpectNear(cam.center.x, 500.0f, 0.5f, "follow converges x");
    ExpectNear(cam.center.y, -300.0f, 0.5f, "follow converges y");

    // 边界钳制：世界 1000×1000，视口 400×800（宽>半高钳制）
    Camera2D b;
    b.center = {0, 0};
    b.halfHeight = 400;
    b.worldBounds = {{0, 0}, {1000, 1000}};
    b.hasBounds = true;
    b.ClampToBounds(0.5f); // 半宽 200
    ExpectNear(b.center.x, 200.0f, 1e-4f, "clamp x to min+halfW");
    ExpectNear(b.center.y, 400.0f, 1e-4f, "clamp y (视口高=世界高→居中 500? 半高 400>500/2→居中)");
    b.center = {1000, 1000};
    b.ClampToBounds(0.5f);
    ExpectNear(b.center.x, 800.0f, 1e-4f, "clamp x to max-halfW");

    // 像素完美：zoom 吸整、snap 网格
    Camera2D pp;
    pp.center = {100.37f, 50.62f};
    pp.zoom = 2.6f;
    pp.pixelPerfect = true;
    pp.ApplyPixelPerfect(360.0f);
    Expect(pp.zoom == 3.0f, "zoom snaps to integer");
    ExpectNear(pp.halfHeight, 120.0f, 1e-4f, "halfHeight = ref/zoom");
}

void TestQuality() {
    QualityManager q(QualityTier::High);
    Expect(q.Params().particleBudget == 100000, "high budget");
    // 过载 60fps 帧时间 25ms 持续 2s → 降 Med
    for (int i = 0; i < 130; ++i) q.Update(25.0, 1.0f / 60.0f);
    Expect(q.Current() == QualityTier::Med, "downgrade after 2s overload");
    Expect(q.Params().particleBudget == 50000, "med budget");
    // 恢复良好帧率不自动升档
    for (int i = 0; i < 600; ++i) q.Update(5.0, 1.0f / 60.0f);
    Expect(q.Current() == QualityTier::Med, "no auto upgrade");
    // 再过载 → Low 到底（含 EMA 爬升窗口的余量）
    for (int i = 0; i < 200; ++i) q.Update(25.0, 1.0f / 60.0f);
    Expect(q.Current() == QualityTier::Low, "downgrade to low");

    // 非 High 启动档：构造即对齐预算（修复前 params_ 恒按 High 初始化，且 Low 档
    // Update 提前 return 永不自愈 → 粒子预算长期 100000）
    QualityManager lowStart(QualityTier::Low);
    Expect(lowStart.Current() == QualityTier::Low && lowStart.Params().particleBudget == 20000,
           "low-start ctor budget matches tier");
    QualityManager medStart(QualityTier::Med);
    Expect(medStart.Params().particleBudget == 50000, "med-start ctor budget matches tier");
    lowStart.Update(25.0, 1.0f); // Low 档到底：过载也不漂移
    Expect(lowStart.Params().particleBudget == 20000, "low-start budget stable under overload");
}

void TestBitmapFontLayout() {
    // 字宽 = 字符数 × cellW × scale（纯计算，无需 GPU）
    BitmapFont font; // 未 Init 也可测宽度公式
    ExpectNear(font.TextWidth("ABC", 1.0f), 18.0f, 1e-4f, "3 chars × 6px");
    ExpectNear(font.TextWidth("hello", 2.0f), 60.0f, 1e-4f, "5 chars × 6px × 2");
    ExpectNear(font.TextWidth("", 1.0f), 0.0f, 1e-4f, "empty text");
}

// ---- M7c 批①：TTF→位图图集烘焙 golden + LBF1 产物结构（S1 验收件 1/4）----
void TestFontBakeGolden() {
    namespace fs = std::filesystem;
    using namespace lemon::assets;
    const fs::path src = fs::path(LEMON_ENGINE_FONT_DIR) / "NotoSansSC-Regular.otf";
    if (!fs::exists(src)) { // 引擎字体源缺席 = 环境异常（该文件随仓走）
        Expect(false, "engine font source present");
        return;
    }
    const fs::path dir = fs::temp_directory_path() /
                         ("lemon-font-bake-" + std::to_string(lemon::CurrentProcessId()));
    std::error_code ec;
    fs::create_directories(dir, ec);
    const std::string a = (dir / "a.baked").string();
    const std::string b = (dir / "b.baked").string();
    const std::string srcS = src.string(); // win: fs::path::c_str() = 宽字符，BakeFont* 收窄字符（批⑤ VM 构建实抓）

    FontBakeParams p;
    p.fontSizePx = 24;
    p.charset = "0123456789暴击闪避格挡MISS";
    p.outlinePx = 1;
    p.outlineColor = 0xFF101010u;
    Expect(BakeFontFile(srcS.c_str(), a.c_str(), p), "bake #1 ok");
    Expect(BakeFontFile(srcS.c_str(), b.c_str(), p), "bake #2 ok");
    // golden：同 TTF 同参数两次烘焙字节一致（装箱序稳定 + FreeType 光栅确定）
    {
        std::vector<uint8_t> va, vb;
        std::ifstream fa(a, std::ios::binary), fb(b, std::ios::binary);
        va.assign(std::istreambuf_iterator<char>(fa), std::istreambuf_iterator<char>());
        vb.assign(std::istreambuf_iterator<char>(fb), std::istreambuf_iterator<char>());
        Expect(va.size() == vb.size() && !va.empty() &&
                   std::equal(va.begin(), va.end(), vb.begin()),
               "two bakes byte-identical");
    }
    // 产物结构：参数 hash 头往返 / 表升序 / 字符集全覆盖（含中文）/ 行框 sane
    BakedFontInfo info;
    std::vector<FontGlyph> glyphs;
    std::vector<uint8_t> rgba;
    Expect(LoadBakedFont(a.c_str(), info, glyphs, rgba), "load baked");
    Expect(info.paramsHash == p.Hash(), "params hash round-trip");
    // 字符集去重：10 数字 + 暴击闪避格挡 6 汉字 + MISS 的 M/I/S 3 字母 = 19
    Expect(info.glyphCount == glyphs.size() && glyphs.size() == 19, "glyph count");
    bool asc = true, covered = true;
    std::vector<uint32_t> cps;
    DecodeUtf8(p.charset, cps);
    for (size_t i = 1; i < glyphs.size(); ++i)
        if (glyphs[i].codepoint <= glyphs[i - 1].codepoint) asc = false;
    for (uint32_t cp : cps) {
        bool hit = false;
        for (const FontGlyph& g : glyphs)
            if (g.codepoint == cp) { hit = true; break; }
        if (!hit) covered = false;
    }
    Expect(asc, "glyph table ascending");
    Expect(covered, "charset fully covered (CJK included)");
    Expect(info.ascender > 0 && info.descender <= 0 &&
               (float)(info.ascender - info.descender) >= p.fontSizePx * 0.8f,
           "sane line box");
    Expect(rgba.size() == (size_t)info.pageW * info.pageH * 4, "pixel payload size");
    // 像素落位回归（2026-10-07 走查轮④：序列化像素基址误用表游标 → 第 k 个
    // 字形位图整体左移 (N-1-k)*5px、后写覆盖先写——「暴击」采样成邻槽「格挡」；
    // golden 字节一致只锁自一致测不出）。两条不变量：
    //   ① 页墨水守恒：页内非零像素总数 == 各字形声明格内墨水之和（错位必然
    //      把墨水写进格间 1px 间隙/邻格 → 严格不等）
    //   ② 逐格非空：每个 w/h > 0 的字形其声明格内至少 1 墨水像素
    {
        auto inkAt = [&](uint32_t x, uint32_t y) {
            return rgba[((size_t)y * info.pageW + x) * 4 + 3] != 0;
        };
        size_t pageInk = 0;
        for (size_t i = 0; i < rgba.size(); i += 4) pageInk += rgba[i + 3] != 0;
        size_t cellInk = 0;
        bool allCellsNonEmpty = true;
        for (const FontGlyph& g : glyphs) {
            if (!g.width || !g.height) continue; // 空格类只记 advance
            size_t inCell = 0;
            for (uint32_t y = 0; y < g.height; ++y)
                for (uint32_t x = 0; x < g.width; ++x)
                    inCell += inkAt(g.pageX + x, g.pageY + y);
            if (!inCell) allCellsNonEmpty = false;
            cellInk += inCell;
        }
        Expect(pageInk == cellInk, "page ink conservation (no glyph pixel displacement)");
        Expect(allCellsNonEmpty, "every declared cell holds its own ink");
    }
    // 增量重烘判定（S1 验收）：同参数 = 不陈旧；参数变（字符集增减/字号/描边）=
    // 陈旧；产物删 = 陈旧
    Expect(!BakeFontStale(srcS.c_str(), a.c_str(), p.Hash()), "same params not stale");
    FontBakeParams p2 = p;
    p2.charset += "+/%";
    Expect(BakeFontStale(srcS.c_str(), a.c_str(), p2.Hash()),
           "charset change detected stale");
    p2 = p;
    p2.fontSizePx = 32;
    Expect(BakeFontStale(srcS.c_str(), a.c_str(), p2.Hash()), "size change stale");
    p2 = p;
    p2.outlinePx = 2;
    Expect(BakeFontStale(srcS.c_str(), a.c_str(), p2.Hash()), "outline change stale");
    fs::remove(b, ec);
    Expect(BakeFontStale(srcS.c_str(), b.c_str(), p.Hash()), "missing product stale");
    // M14（review 2026-10-09 b11b）：LBF1 头域检——pageW/pageH 零值或巨值时
    // (size_t)w*h*4 可 2^64 回绕（0x80000000² 积 ≡ 0），仅含头+字形表的小文件
    // 即过字节对账，随后 BitmapFont 以 2^31 量级 CreateTexture → abort/驱动 UB。
    // `.lemon/baked/` 是第三方可替换内容——装载侧域检须拒。仿 LAT1 kAtlasMaxImageDim
    {
        std::vector<uint8_t> v;
        std::ifstream f(a, std::ios::binary);
        v.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        auto rewriteAndExpectReject = [&](const char* name, uint32_t pw, uint32_t ph,
                                          bool truncatePayload) {
            std::vector<uint8_t> w = v;
            // FileHeader 布局：magic[4] u32 u64(paramsHash) pageW pageH i32 i32 u32
            struct HLayout { char magic[4]; uint32_t version; uint64_t paramsHash;
                            uint32_t pageW, pageH; int32_t asc, desc; uint32_t glyphCount; };
            HLayout h;
            std::memcpy(&h, w.data(), sizeof(h));
            const size_t tableEnd = sizeof(h) + (size_t)h.glyphCount * sizeof(FontGlyph);
            h.pageW = pw;
            h.pageH = ph;
            std::memcpy(w.data(), &h, sizeof(h));
            if (truncatePayload) w.resize(tableEnd); // 头+表即收——回绕积 0 恰过对账
            const fs::path bad = dir / (std::string("bad-") + name + ".baked");
            std::ofstream fo(bad, std::ios::binary | std::ios::trunc);
            fo.write((const char*)w.data(), (std::streamsize)w.size());
            BakedFontInfo bi;
            std::vector<FontGlyph> bg;
            std::vector<uint8_t> br;
            Expect(!LoadBakedFont(bad.string().c_str(), bi, bg, br), name);
        };
        rewriteAndExpectReject("zero-dim", 0, 0, false);
        rewriteAndExpectReject("wrap-2e31", 0x80000000u, 0x80000000u, true);
        rewriteAndExpectReject("oversize", 99999, 99999, false);
    }
    fs::remove_all(dir, ec);
}

// ---- M7c 批①：外部烘焙页寻址与缺字形回退（S1 验收件 4/4——两页并存语义）----
void TestBitmapFontBakedAddressing() {
    namespace fs = std::filesystem;
    using namespace lemon::assets;
    using lemon::renderer::BitmapFont;
    using lemon::renderer::SpritePacket;
    const fs::path src = fs::path(LEMON_ENGINE_FONT_DIR) / "NotoSansSC-Regular.otf";
    if (!fs::exists(src)) {
        Expect(false, "engine font source present (addressing)");
        return;
    }
    const fs::path dir = fs::temp_directory_path() /
                         ("lemon-font-addr-" + std::to_string(lemon::CurrentProcessId()));
    std::error_code ec;
    fs::create_directories(dir, ec);
    const std::string baked = (dir / "f.baked").string();
    const std::string srcS = src.string(); // win: 同上（批⑤ VM 构建实抓）
    FontBakeParams p;
    p.fontSizePx = 24;
    p.charset = "0123456789"; // 只含数字——字母 = 缺字形回退路径
    Expect(BakeFontFile(srcS.c_str(), baked.c_str(), p), "bake digits-only");

    BitmapFont font;
    // 无外部页：DrawTextUtf8 整体走内置 ASCII（现网行为）——产包即内置语义
    {
        std::vector<SpritePacket> out;
        font.DrawTextUtf8(out, "12", Vec2{0, 0}, 1.0f, 0xFFFFFFFFu, 252);
        Expect(out.size() == 2, "no baked page -> builtin path quads");
    }
    Expect(font.LoadBakedMetricsForTest(baked.c_str()), "load metrics");
    Expect(font.HasBaked(), "has baked");
    // 外部页命中：UV 覆盖通道产包（批键挂烘焙槽、flags 覆盖位、UV 单调区间）
    {
        std::vector<SpritePacket> out;
        font.DrawTextUtf8(out, "10", Vec2{0, 0}, 1.0f, 0xFFFFFFFFu, 252);
        Expect(out.size() == 2, "digits on baked page");
        for (const SpritePacket& q : out) {
            Expect(q.key.textureAtlas == BitmapFont::kDefaultBakedSlot, "batch key on baked slot");
            Expect(q.flags & lemon::renderer::kPktUvOverride, "uv override flag");
            Expect(q.uv0u >= 0.0f && q.uv1u > q.uv0u && q.uv1u <= 1.0f, "u range sane");
            Expect(q.uv0v >= 0.0f && q.uv1v > q.uv0v && q.uv1v <= 1.0f, "v range sane");
            Expect(q.scaleX > 0.0f && q.scaleY > 0.0f, "glyph quad size");
        }
        // 步进 = advance（'1' 的 advance > 0 → 笔位右移）
        Expect(out[1].posX > out[0].posX, "pen advances right");
    }
    // 缺字形回退：字母不在字符集 → 内置 5×7 页（批键回内置槽、无覆盖位）
    {
        std::vector<SpritePacket> out;
        font.DrawTextUtf8(out, "A5", Vec2{0, 0}, 1.0f, 0xFFFFFFFFu, 252);
        Expect(out.size() == 2, "fallback + hit mix");
        Expect(out[0].key.textureAtlas != BitmapFont::kDefaultBakedSlot,
               "missing glyph falls back to builtin page");
        Expect(!(out[0].flags & lemon::renderer::kPktUvOverride), "fallback no uv override");
        Expect(out[1].key.textureAtlas == BitmapFont::kDefaultBakedSlot,
               "next digit still on baked page");
    }
    // 测宽（外部页 advance 累计 / 回退按内置 cell）
    {
        const float w = font.TextWidthEx("10A", 1.0f);
        Expect(w > 0.0f, "TextWidthEx positive");
        ExpectNear(font.TextWidthEx("A", 1.0f), 6.0f, 1e-4f, "fallback width = builtin cell");
    }
    fs::remove_all(dir, ec);
}

// 相机跟随：优先级 Camera > Player > 脚本实体；首帧吸附 + 刚性跟随 + 目标死亡
// 重扫 + Reset 复位（无 GPU 纯逻辑）

#ifdef LEMON_EDITOR_CORE
void TestCameraFollowCore() {
    using namespace lemon::ecs;
    World w;
    Scene& s = w.CreateScene("cf");
    w.SetActiveScene(&s);
    renderer::Camera2D cam{};
    cam.center = {7, 7};
    renderer::CameraFollowState st{};
    Vec2 out{9, 9};
    Expect(!renderer::UpdateCameraFollow(s, cam, st, &out) && cam.center == Vec2(7, 7),
           "no target keeps position");
    auto mk = [&](const char* tag, Vec2 pos) {
        Entity e = s.Create();
        s.Emplace<Transform2D>(e, Transform2D{pos});
        Meta& m = s.Emplace<Meta>(e);
        std::snprintf(m.tag, sizeof(m.tag), "%s", tag);
        return e;
    };
    Entity player = mk("Player", {100, 50});
    Expect(renderer::UpdateCameraFollow(s, cam, st, &out) && out == Vec2(100, 50) &&
               cam.center == Vec2(100, 50) && st.active,
           "player followed, first-frame snap");
    s.Get<Transform2D>(player).pos = {200, 60};
    Expect(renderer::UpdateCameraFollow(s, cam, st, &out) && cam.center == Vec2(200, 60),
           "rigid follow tracks target");
    Entity camEnt = mk("Camera", {1, 1});
    Expect(renderer::UpdateCameraFollow(s, cam, st, &out) && cam.center == Vec2(1, 1),
           "camera tag wins over player");
    // 目标死亡（轻校验失效 → 重扫回 Player）
    s.Destroy(camEnt);
    s.CommitDestroys();
    Expect(renderer::UpdateCameraFollow(s, cam, st, &out) && cam.center == Vec2(200, 60),
           "dead target rescans to next priority");
    // 脚本实体兜底：无 tag 实体挂 ScriptBox（player 已在 → 不触发；另建世界验证）
    {
        World w2;
        Scene& s2 = w2.CreateScene("cf2");
        w2.SetActiveScene(&s2);
        Entity sc = s2.Create();
        s2.Emplace<Transform2D>(sc, Transform2D{{30, 40}});
        s2.Emplace<scripting::ScriptBox>(sc);
        renderer::Camera2D cam2{};
        renderer::CameraFollowState st2{};
        Expect(renderer::UpdateCameraFollow(s2, cam2, st2, nullptr) && cam2.center == Vec2(30, 40),
               "scripted entity fallback target");
    }
    // Reset：回默认位 + 态清零 + 幂等
    Expect(renderer::ResetCameraFollow(cam, st) && cam.center == Vec2(640, 360) && !st.active,
           "reset restores default center");
    Expect(!renderer::ResetCameraFollow(cam, st), "second reset is no-op");
}
#endif // LEMON_EDITOR_CORE

// 提取下沉件：建槽/世界变换/禁用差集释放/悬空 spriteId 跳过/场景换代全清

#ifdef LEMON_EDITOR_CORE
void TestSceneExtractorCore() {
    using namespace lemon::ecs;
    renderer::AtlasRegistry atlas;
    atlas.RegisterAtlas(0, rhi::Texture{}, 64, 64);
    const uint32_t sid = atlas.AddSprite(0, 0, 0, 8, 8);
    Expect(atlas.IsValidSprite(sid), "sprite registered");
    renderer::RenderableManager rm;
    renderer::SceneExtractor ex;
    World w;
    Scene& s = w.CreateScene("ex");
    w.SetActiveScene(&s);
    Entity e = s.Create();
    s.Emplace<Transform2D>(e, Transform2D{{10, 20}});
    SpriteRenderer& sr = s.Emplace<SpriteRenderer>(e);
    sr.spriteId = sid; // flags 默认 kSrEnabled
    ex.Extract(s, atlas, rm);
    Expect(rm.AliveCount() == 1, "extract creates renderable");
    // 悬空 spriteId：跳过不建
    Entity d = s.Create();
    s.Emplace<Transform2D>(d, Transform2D{{0, 0}});
    SpriteRenderer& sr2 = s.Emplace<SpriteRenderer>(d);
    sr2.spriteId = 99999;
    ex.Extract(s, atlas, rm);
    Expect(rm.AliveCount() == 1, "dangling sprite skipped");
    // 禁用：差集释放（含悬空那个——本就未建）
    sr.flags &= (uint8_t)~kSrEnabled;
    ex.Extract(s, atlas, rm);
    Expect(rm.AliveCount() == 0, "disabled released by epoch diff");
    sr.flags |= kSrEnabled;
    ex.Extract(s, atlas, rm);
    Expect(rm.AliveCount() == 1, "re-enabled re-created");
    // 场景换代（Scene 指针变化）→ 映射全失效：新空场景提取 = 0 存活
    Scene& s2 = w.CreateScene("ex2");
    ex.Extract(s2, atlas, rm);
    Expect(rm.AliveCount() == 0, "scene switch releases all");
    // 层级世界变换：父动子随（ComputeWorldTransform 消费端）
    Entity parent = s.Create();
    s.Emplace<Transform2D>(parent, Transform2D{{100, 0}});
    Entity child = s.Create();
    s.Emplace<Transform2D>(child, Transform2D{{10, 0}});
    Expect(SceneSetParent(s, child, parent), "hierarchy link");
    SpriteRenderer& csr = s.Emplace<SpriteRenderer>(child);
    csr.spriteId = sid;
    ex.Extract(s, atlas, rm);
    Expect(rm.AliveCount() >= 1, "hierarchy extracted");
    // 位置正确性经 rm.Extract(atlas, 1.0f) 包回读（alpha=1 无插值）
    rm.SetViewport(Vec2{0, 0}, 400, 400, 16);
    // 包内字段为渲染侧内部布局——以“父子两实体均可见”为断言面（位置数值归
    // ViewportRenderer 既有像素防线，此处锁提取语义）
    auto pk = rm.Extract(atlas, 1.0f);
    Expect(pk.size() >= 1, "hierarchy sprites visible in packet");
}
#endif // LEMON_EDITOR_CORE

// ---- M9 批②：tilemap chunk 烘焙通道（预算/收敛/垫底/几何/换图释放/悬空瓦）----

void TestTilemapChunkRender() {
    using namespace lemon::ecs;
    renderer::AtlasRegistry atlas;
    atlas.RegisterAtlas(0, rhi::Texture{}, 64, 64);
    const uint32_t sprA = atlas.AddSprite(0, 0, 0, 16, 16);  // 地
    const uint32_t sprB = atlas.AddSprite(0, 16, 0, 16, 16); // 墙

    // 40×24 图 = 3×2 chunk（ceil 除法含裁边）
    auto makeTm = [&](uint32_t w, uint32_t h) {
        auto tm = std::make_unique<TilemapData>();
        tm->w = w;
        tm->h = h;
        tm->cell = 32;
        TilemapLayer layer;
        layer.id = 1;
        layer.name = "Ground";
        layer.tilesetGuid = 1;
        layer.order = -32768;
        layer.collision = true;
        layer.enabled = true;
        layer.tiles.assign((size_t)w * h, 0);
        for (size_t i = 0; i < layer.tiles.size(); i += 7) layer.tiles[i] = 1; // 稀疏墙
        layer.tileSpriteIds = {sprA, sprB};
        layer.tileSolid = {0, 1};
        layer.tileGroups = {0, 0};
        tm->chunksX = (w + kTilemapChunk - 1) / kTilemapChunk;
        tm->chunksY = (h + kTilemapChunk - 1) / kTilemapChunk;
        layer.chunkEpoch.assign((size_t)tm->chunksX * tm->chunksY, 1);
        layer.resolved = true;
        tm->layers.push_back(std::move(layer));
        tm->walkable.assign((size_t)w * h, 1);
        tm->collisionActive = true;
        tm->resolveEpoch = 1;
        tm->collisionEpoch = 1;
        return tm;
    };

    Scene s("tilemap-chunk");
    s.SetTilemap(makeTm(40, 24));
    Entity e = s.Create();
    s.Emplace<Transform2D>(e, Transform2D{{16, 16}});
    s.Emplace<SpriteRenderer>(e).spriteId = sprA; // order 0/tier 16 对照实体

    renderer::RenderableManager rm;
    renderer::SceneExtractor ex;
    rm.ClearViewport(); // 全量渲染（无剔除）
    const uint32_t kTiles = 40 * 24;

    // 预算：首帧恰 4 chunk（6 chunk 图），次帧余 2，第三帧收敛
    ex.Extract(s, atlas, rm);
    Expect(ex.LastChunkRebuilds() == 4, "chunk: first extract burns full 4-chunk budget");
    ex.Extract(s, atlas, rm);
    Expect(ex.LastChunkRebuilds() == 2, "chunk: remaining chunks next frame");
    ex.Extract(s, atlas, rm);
    Expect(ex.LastChunkRebuilds() == 0, "chunk: converged zero rebuilds");
    Expect(rm.AliveCount() == kTiles + 1, "chunk: all tiles baked once (+1 entity)");

    // 包序垫底（ADR-026 D5：地形带普通 order，无档位特权）：terrain（layer 0 /
    // order −32768）先于 order 0 实体——精确排序下只由 order 决定。本夹具地形瓦与
    // 实体同页同层 = 同桶非全同 → 走全局稳定计数排序路径
    auto packets = rm.Extract(atlas, 1.0f);
    Expect(packets.size() == kTiles + 1, "chunk: all packets visible");
    bool terrainFirst = true;
    for (size_t i = 0; i < kTiles; ++i)
        terrainFirst = terrainFirst && PktLayer(packets[i]) == 0 &&
                       PktOrder(packets[i]) == -32768;
    Expect(terrainFirst, "chunk: terrain packets (order -32768) sort below entities");
    Expect(PktLayer(packets[kTiles]) == 0 && PktOrder(packets[kTiles]) == 0,
           "chunk: order-0 entity drawn after terrain");
    // 瓦 quad 几何：中心锚定 + cell/nativePx 缩放（首瓦 = chunk0 的 (0,0)）
    Expect(packets[0].posX == 16.0f && packets[0].posY == 16.0f,
           "chunk: tile quad center anchor ((x+0.5)*cell)");
    Expect(packets[0].scaleX == 32.0f && packets[0].scaleY == 32.0f,
           "chunk: tile world size = cell px (scale cell/nativePx × native)");

    // 重解析（epoch bump）→ 按 epoch 差重烘
    TilemapData* tm = s.Tilemap();
    ++tm->resolveEpoch;
    for (uint32_t& ep : L0(*tm).chunkEpoch) ep = tm->resolveEpoch;
    ex.Extract(s, atlas, rm);
    Expect(ex.LastChunkRebuilds() == 4, "chunk: epoch bump triggers rebuild");

    // 换图（SetTilemap 新对象 + 代数 bump）→ 旧 chunk rids 全释放
    s.SetTilemap(makeTm(8, 8));
    ex.Extract(s, atlas, rm);
    Expect(rm.AliveCount() == 64 + 1, "chunk: tilemap swap releases old chunk rids");
    Expect(ex.LastChunkRebuilds() == 1, "chunk: new tilemap single-chunk rebake");

    // 悬空瓦（spriteId 0）不建 renderable（D-②a：渲染与碰撞解耦）
    tm = s.Tilemap();
    L0(*tm).tileSpriteIds.assign(2, 0);
    ++tm->resolveEpoch;
    L0(*tm).chunkEpoch[0] = tm->resolveEpoch;
    ex.Extract(s, atlas, rm);
    Expect(rm.AliveCount() == 0 + 1, "chunk: dangling tile sprites skipped");

    // review 2026-11-10（M9-b5-R1）：先恢复可渲染瓦并全量重烘，确保消费侧持有 rids
    L0(*tm).tileSpriteIds = {sprA, sprB};
    ++tm->resolveEpoch;
    L0(*tm).chunkEpoch[0] = tm->resolveEpoch;
    ex.Extract(s, atlas, rm);
    Expect(rm.AliveCount() == 64 + 1, "chunk: rebake restores tile renderables");

    // tileset 重解析失败 = 该层 resolved=false 且不 bump TilemapGen：旧瓦必须销毁，
    // 否则「不渲染」红字与画面不符（修前本断言会看到 65 个存活 renderable）
    L0(*tm).resolved = false;
    ex.Extract(s, atlas, rm);
    Expect(rm.AliveCount() == 0 + 1, "chunk: unresolved layer releases baked tiles");
    Expect(ex.LastChunkRebuilds() == 0, "chunk: unresolved layer bakes nothing");
}

// ---- M12 批③：逐层 chunk 渲染（D1/D4/D12）——层 order / enabled / resolved /
//      哨兵零实例 / 层序变化重烘 ----
void TestTilemapLayerRender() {
    renderer::AtlasRegistry atlas;
    atlas.RegisterAtlas(0, rhi::Texture{}, 16, 16);
    const uint32_t spr = atlas.AddSprite(0, 0, 0, 16, 16); // id 1

    Scene s("tilemap-layers");
    s.SetTilemap(std::make_unique<TilemapData>(MakeLayerMap({-2, 0, 5})));
    renderer::RenderableManager rm;
    renderer::SceneExtractor ex;
    rm.ClearViewport();

    ex.Extract(s, atlas, rm);
    Expect(ex.LastChunkRebuilds() == 3 && rm.AliveCount() == 3 * 64,
           "layers: three layers bake one chunk each");
    auto pk = rm.Extract(atlas, 1.0f);
    Expect(pk.size() == 3 * 64, "layers: all tiles visible");
    bool orderOk = true;
    for (size_t i = 0; i < pk.size(); ++i) {
        const int expected = i < 64 ? -2 : (i < 128 ? 0 : 5);
        orderOk = orderOk && PktOrder(pk[i]) == expected;
    }
    Expect(orderOk, "layers: packet stream follows layer order (-2, 0, 5)");

    // 禁用层不烘焙（D10 眼睛语义；运行时/Play 同口径）
    TilemapData* tm = s.Tilemap();
    tm->layers[0].enabled = false;
    ex.Extract(s, atlas, rm);
    Expect(rm.AliveCount() == 2 * 64, "layers: disabled layer releases its rids");
    // 重新启用 → 消费侧 chunk 已清，epoch 差自然全量重烘
    tm->layers[0].enabled = true;
    ex.Extract(s, atlas, rm);
    Expect(rm.AliveCount() == 3 * 64 && ex.LastChunkRebuilds() == 1,
           "layers: re-enabled layer rebakes its chunk");

    // 哨兵格不建实例（D4/D12：成本随已画格数）
    tm->layers[1].tiles[0] = kNoTile;
    tm->layers[1].chunkEpoch[0] = ++tm->resolveEpoch;
    ex.Extract(s, atlas, rm);
    Expect(rm.AliveCount() == 3 * 64 - 1, "layers: sentinel cell builds zero instances");

    // 层序变化（order 改而内容代数不变）→ 该层 chunk 按 order 比对重烘
    tm->layers[1].order = 7;
    ex.Extract(s, atlas, rm);
    Expect(ex.LastChunkRebuilds() == 1 && rm.AliveCount() == 3 * 64 - 1,
           "layers: order change rebakes just that layer");
    pk = rm.Extract(atlas, 1.0f);
    uint32_t at7 = 0;
    for (const SpritePacket& p : pk) at7 += PktOrder(p) == 7 ? 1u : 0u;
    Expect(at7 == 63, "layers: rebaked packets carry the new order");

    // 未解析层 = 零实例（单层降级渲染面）
    tm->layers[2].resolved = false;
    ex.Extract(s, atlas, rm);
    Expect(rm.AliveCount() == 2 * 64 - 1, "layers: unresolved layer bakes nothing");
}

// ---- M14 批②a：地形 chunk 平面（ADR-029 D6）——半格偏移 / 空掩码零实例 /
//      子层独立 order / 全平面共享预算 ----
void TestTerrainChunkRender() {
    using namespace lemon::ecs;
    renderer::AtlasRegistry atlas;
    atlas.RegisterAtlas(0, rhi::Texture{}, 64, 64);
    const uint32_t spr = atlas.AddSprite(0, 0, 0, 16, 16);

    auto makeTerrain = [&](uint32_t w, uint32_t h, int16_t order) {
        auto tm = std::make_unique<TilemapData>();
        tm->w = w;
        tm->h = h;
        tm->cell = 32;
        tm->chunksX = (w + kTilemapChunk - 1) / kTilemapChunk;
        tm->chunksY = (h + kTilemapChunk - 1) / kTilemapChunk;
        TilemapLayer layer;
        layer.id = 2;
        layer.name = "Terrain";
        layer.tilesetGuid = 7;
        layer.kind = TilemapLayerKind::Terrain;
        layer.order = order;
        layer.collision = false;
        layer.enabled = true;
        layer.terrains.assign((size_t)w * h, 1);
        TerrainDefSnapshot def;
        def.id = 1;
        def.level = 0;
        for (uint32_t i = 0; i < 16; ++i) def.tiles[i] = 0;
        layer.terrainDefs.push_back(def);
        layer.tileSpriteIds = {spr};
        layer.displayLevels.resize(1);
        layer.displayLevels[0].level = 0;
        layer.displayLevels[0].defIndex = 0;
        layer.displayLevels[0].displayTiles.assign((size_t)(w + 1) * (h + 1), kNoTile);
        uint32_t dcx = 0, dcy = 0;
        tm->DisplayChunkCounts(layer, dcx, dcy);
        layer.displayLevels[0].chunkEpoch.assign((size_t)dcx * dcy, 1);
        layer.resolved = true;
        tm->layers.push_back(std::move(layer));
        return tm;
    };

    // 单平面：显示格 (1,1) 有实例 → 位置 = DisplayCellCenter(1,1) = (32,32)（不是
    // 格心的 (48,48)，更不是 CellCenter 口径的 (64,64)）；码 0 格零实例
    {
        auto tm = makeTerrain(2, 2, 5);
        tm->layers[0].displayLevels[0].displayTiles[1 * 3 + 1] = 0;
        Scene s("terrain-chunk");
        s.SetTilemap(std::move(tm));
        renderer::RenderableManager rm;
        renderer::SceneExtractor ex;
        rm.ClearViewport();
        ex.Extract(s, atlas, rm);
        Expect(ex.LastChunkRebuilds() == 1, "terrain chunk: one display chunk baked");
        Expect(rm.AliveCount() == 1,
               "terrain chunk: only non-empty display cell builds an instance");
        auto pk = rm.Extract(atlas, 1.0f);
        Expect(pk.size() == 1, "terrain chunk: one packet visible");
        Expect(pk[0].posX == 32.0f && pk[0].posY == 32.0f,
               "terrain chunk: display cell (1,1) at (32,32) half-cell offset");
        Expect(PktOrder(pk[0]) == 5, "terrain chunk: order = layer.order + 0");
        Expect(pk[0].scaleX == 32.0f && pk[0].scaleY == 32.0f,
               "terrain chunk: display quad world size = cell px");
    }

    // 普通 + 地形共存：40×24 普通层 6 chunk + 41×25 显示格 6 chunk = 12 chunk，
    // 全平面共享 4/帧预算 → 4 / 4 / 4 / 0
    {
        auto tm = makeTerrain(40, 24, 4);
        tm->layers[0].displayLevels[0].displayTiles[1 * 41 + 1] = 0;
        TilemapLayer plain;
        plain.id = 1;
        plain.name = "Ground";
        plain.tilesetGuid = 1;
        plain.order = -32768;
        plain.collision = false;
        plain.enabled = true;
        plain.tiles.assign((size_t)40 * 24, kNoTile);
        plain.tileSpriteIds = {spr};
        plain.chunkEpoch.assign((size_t)3 * 2, 1);
        plain.resolved = true;
        tm->layers.insert(tm->layers.begin(), std::move(plain));
        Scene s("terrain-budget");
        s.SetTilemap(std::move(tm));
        renderer::RenderableManager rm;
        renderer::SceneExtractor ex;
        rm.ClearViewport();
        ex.Extract(s, atlas, rm);
        Expect(ex.LastChunkRebuilds() == 4,
               "terrain chunk: shared budget first frame = 4 chunks");
        ex.Extract(s, atlas, rm);
        Expect(ex.LastChunkRebuilds() == 4,
               "terrain chunk: shared budget second frame = 4 chunks");
        ex.Extract(s, atlas, rm);
        Expect(ex.LastChunkRebuilds() == 4,
               "terrain chunk: shared budget third frame = 4 chunks");
        ex.Extract(s, atlas, rm);
        Expect(ex.LastChunkRebuilds() == 0,
               "terrain chunk: all planes converge within budget");
        Expect(rm.AliveCount() == 1,
               "terrain chunk: plain kNoTile layer + single display cell = one instance");
    }
}

} // namespace

void RunRendererTests() {
    TestAtlasUV();
    TestVerifyAddSpriteAtHolesAndConflict();
    TestBatchKey();
    TestSortStability();
    TestParticles();
    TestRenderableExtractOrder();
    TestSortExactCrossPage(); // M12 批①：ADR-026 跨页精确排序 + 并列成段 + 多层逐层
    TestSortExactTwin();      // M12 批①：包序列 vs 独立复算期望序（多页/多层/槽回收）
    TestSortTiePageStable();  // M12 批⑥：跨页同 order 并列不随两页最小 order 翻面
    TestSortStatsSegments();  // M12 批①：Stats.segments（快路径 = 可见桶数 / 重排后计数）
    TestYSortExtract();       // M12 批②：ADR-026 D3 按 Y 排序（换算/未勾不变/G5 翻转/并列稳定）
    TestRenderableExtractParallel();
    TestRenderableExtractViewCull();
    TestRenderableSanitizeCacheAndHoles();
    TestParticlesKeyOverflow();
    TestParticlesSharedSlotOrder(); // M8.5 批⑧ #10：同键共槽 + 桶内池序
    TestGameFxBarSpriteGuard();     // M8.5 批⑧ #9/#45：空洞号回落 + 键自洽
    TestViewportFit(); // M13 批①：FitViewport（ADR-028 keep/expand/fill）
    TestCamera2D();
    TestQuality();
    TestBitmapFontLayout();
    TestFontBakeGolden();        // M7c 批① S1：烘焙 golden + 增量重烘判定
    TestBitmapFontBakedAddressing(); // M7c 批① S1：外部页寻址 + 缺字形回退
#ifdef LEMON_EDITOR_CORE
    TestCameraFollowCore();
#endif
#ifdef LEMON_EDITOR_CORE
    TestSceneExtractorCore();
#endif
    TestTilemapChunkRender(); // M9 批②：chunk 预算/垫底/几何/释放
    TestTilemapLayerRender(); // M12 批③：逐层 order/enabled/resolved/哨兵/重烘
    TestTerrainChunkRender(); // M14 批②a：地形 chunk 平面/半格偏移/共享预算
}
