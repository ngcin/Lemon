// Lemon 引擎单测 — EcsTests — ECS
// 域（场景/World/组件目录/存档/空间哈希/TargetBoard/系统管线/存档通道/池护栏）（M7c 批⓪ T2 自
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
#include <filesystem>
#include <fstream>
#include <thread>
#ifndef _WIN32
#include <unistd.h> // geteuid（批① 不可写阴例的 root 豁免判）
#endif
#include "Audio/AudioChannel.h" // M6c 批②：命令通道（World.h 链亦达，显式声明测试意图）
#include "Audio/AudioEngine.h"
#include "Audio/BakedClip.h"
#include "Audio/SpscRing.h" // M6c 批①b：SPSC 环序锁
#include "Assets/AssetIndex.h" // M7a 批②：运行时只读索引
#include "Assets/AtlasBake.h" // M7a 批⑥：LAT1 容器/装箱/烤制
#include "Assets/AtlasStore.h" // M7a 批⑥：LAT1 装载登记核
#include "Assets/ProjectFile.h" // M7a 批②：project.lemon 只读解析
#include "Platform/UserDirs.h" // M7b 批①：包形态存档 OS 用户目录解析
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
#include "Renderer/Atlas.h"
#include "Renderer/BitmapFont.h"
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
#include "ECS/StateHash.h"
#include "ECS/World.h"
#include "Scripting/ScriptBox.h"
// ---------------------------------- M8.5 批②：脚本字段影子值袋（ADR-020 M4）--
#include "Scripting/ScriptFieldBag.h"
#include "Scripting/ScriptFieldMeta.h" // 批③：manifest 结构化表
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

void TestSceneLifecycle() {
    World world;
    Scene& scene = world.CreateScene("Arena");
    world.SetActiveScene(&scene);

    // 创建 + 组件
    Entity e = scene.Create();
    Expect(scene.Alive(e), "entity alive");
    auto& tf = scene.Emplace<Transform2D>(e, Transform2D{{10, 20}});
    tf.rot = 0.5f;
    Expect(scene.Has<Transform2D>(e), "has component");
    Expect(scene.Get<Transform2D>(e).pos == Vec2(10, 20), "component roundtrip");
    Expect(scene.TryGet<Velocity>(e) == nullptr, "tryget missing is null");

    // 两阶段销毁：Destroy 后当帧仍可访问，Commit 后才消失
    scene.Destroy(e);
    Expect(scene.Alive(e), "deferred destroy keeps alive in-frame");
    Expect(scene.PendingDestroyCount() == 1, "destroy queued");
    scene.CommitDestroys();
    Expect(!scene.Alive(e), "commit destroys entity");
    Expect(scene.PendingDestroyCount() == 0, "queue drained");
    Expect(scene.DestroyedTotal() == 1, "destroy counter");

    // 重复入队幂等（#51：push_back 纳入打标闸——队列态不虚高）
    Entity f = scene.Create();
    scene.Destroy(f);
    scene.Destroy(f);
    Expect(scene.PendingDestroyCount() == 1, "duplicate destroy queued once");
    scene.CommitDestroys();
    Expect(scene.DestroyedTotal() == 2, "duplicate destroy idempotent");

    // 实体 id 回收（EnTT version 位前进：旧句柄失活）
    Entity g = scene.Create();
    Expect(!scene.Alive(e), "stale handle invalid after recycle");
    Expect(scene.Alive(g), "new handle valid");
    Expect(scene.AliveCount() == 1, "alive count");
}

void TestWorldServices() {
    WorldDesc d;
    d.seed = 777;
    d.threadCount = 1;
    World world(d);
    Expect(world.Jobs().ThreadCount() == 1, "world owns jobs");
    Expect(world.ActiveScene() == nullptr, "no active scene initially");

    // 系统子流：同 id 同实例、不同 id 序列不同、与手动 Rng 同 seed 一致
    Rng& sys3 = world.SystemRng(3);
    Rng ref(777, kRngStreamBase + 3);
    Expect(sys3.Next() == ref.Next(), "system rng matches seed+stream");
    Rng& sys3Again = world.SystemRng(3);
    Expect(&sys3 == &sys3Again, "system rng cached");
    Rng& sys4 = world.SystemRng(4);
    Expect(sys4.Next() != sys3.Next(), "streams diverge");

    // 事件队列：入队 FIFO、帧末派发清空（派发端在块 6 系统）
    auto& q = world.Events();
    EventPacket p{};
    p.type = GameEvent::Hit;
    p.dst = Entity{42};
    p.payload[0] = 12.5f;
    q.Push(p);
    Expect(q.Size() == 1 && q.Front().payload[0] == 12.5f, "event queued");
    q.Clear();
    Expect(q.Empty(), "events drained");
}

void TestComponentRegistry() {
    RegisterAllComponents();
    auto& reg = ComponentRegistry::Instance();
    Expect(reg.Count() == 38,
           "catalog count (5 core + 4 render + 12 behavior + 6 gameplay + M5 批② WaveDirector + "
           "T3d AnimGraph/AnimParams + M6b 批③d 前置 UIDocument + M6c 批② AudioSource + "
           "M8 批① Light2D/BlobShadow2D + M9 批⑤ FlowFollower/NavGoal/NavBlocker + "
           "ADR-025 D1 SwarmAgent)");

    // 按 name 可查、id 稳定
    const ComponentMeta* tf = reg.Find("Transform2D");
    Expect(tf != nullptr && tf->fieldCount == 3, "transform meta");
    Expect(reg.Find("NoSuchComponent") == nullptr, "unknown name null");
    Expect(reg.At(tf->id).name == std::string_view("Transform2D"), "id lookup stable");

    // offset 元数据与真实布局一致（序列化正确性的前提）
    const ComponentMeta* chase = reg.Find("Chase");
    Expect(chase != nullptr && chase->sizeOf == sizeof(Chase), "chase size");
    for (uint16_t i = 0; i < chase->fieldCount; ++i) {
        const FieldMeta& f = chase->fields[i];
        Expect(f.offset + 4 <= chase->sizeOf, "field offset within struct");
    }
    const FieldMeta& speedField = *[](const ComponentMeta& m) {
        for (uint16_t i = 0; i < m.fieldCount; ++i)
            if (std::string_view(m.fields[i].name) == "speed") return m.fields + i;
        return m.fields;
    }(*chase);
    Chase sample;
    sample.speed = 123.0f;
    Expect(*(float*)((char*)&sample + speedField.offset) == 123.0f, "field offset deref");

    // 全组件 POD 校验（状态哈希/序列化的前提）
    Expect(std::is_trivially_copyable_v<Transform2D>, "transform trivial");
    Expect(std::is_trivially_copyable_v<Meta>, "meta trivial");
    Expect(std::is_trivially_copyable_v<Chase>, "chase trivial");
    Expect(std::is_trivially_copyable_v<Projectile>, "projectile trivial");
    Expect(std::is_trivially_copyable_v<StatusEffects>, "status trivial");
    Expect(std::is_trivially_copyable_v<Inventory>, "inventory trivial");

    // SpriteRenderer 默认启用（2026-09-21 回归：曾默认 flags=0 禁用 → 提取静默跳过，
    // Inspector Add Component / 脚本 Emplace 新增即不可见；NSDMI 经 Emplace 值初始化生效）
    Expect((SpriteRenderer{}.flags & kSrEnabled) != 0, "sprite flags default enabled");
    {
        World w;
        Scene& s = w.CreateScene("sr_defaults");
        Entity e = s.Create();
        s.Emplace<SpriteRenderer>(e);
        Expect((s.Get<SpriteRenderer>(e).flags & kSrEnabled) != 0,
               "sprite emplace default enabled");
    }
}

void TestVerifyWorldAutoRegistersCatalog() {
    // ISSUE-9 回归：World 构造即登记组件目录——bench-sim 曾漏调 RegisterAllComponents，
    // StateHash 遍历空注册表逐帧恒等，M2 回放验收恒真空转（M3-0 修复，2026-09-19）
    World world;
    Expect(ComponentRegistry::Instance().Count() == 38, "world ctor auto-registers catalog");
}

// M15 批⑯：组件分类——检查器「添加组件」弹层按 ComponentMeta::category 分组折叠。
// 期望表逐项核对登记归属：新增组件漏归类 → 默认 Other → 此处红，逼登记处补分类
//（登记处即分类处，不另设编辑器侧映射表）。同时核对：默认值 = Other、Other 在内置
// 目录内恒空（兜底只服务测试 / 外部登记）、具名分类均非空（枚举不留空壳组）、
// 登记序 id 契约不因分类而动。
void TestComponentCategories() {
    RegisterAllComponents();
    auto& reg = ComponentRegistry::Instance();
    // 默认归类 = Other（REGISTER* 不传分类时的兜底；弹层空组隐藏）
    Expect(ComponentMeta{}.category == ComponentCategory::Other,
           "component meta default category is Other");

    struct Row {
        const char* name;
        ComponentCategory cat;
    };
    static constexpr Row kRows[] = {
        {"Transform2D", ComponentCategory::Core},     {"Velocity", ComponentCategory::Core},
        {"Hierarchy", ComponentCategory::Core},       {"Meta", ComponentCategory::Core},
        {"DestroyQueueTag", ComponentCategory::Core}, {"SpriteRenderer", ComponentCategory::Rendering},
        {"Animator2D", ComponentCategory::Animation}, {"ParticleEmitterRef", ComponentCategory::Rendering},
        {"SortingOverride", ComponentCategory::Rendering}, {"Health", ComponentCategory::Combat},
        {"Mover", ComponentCategory::AiMovement},     {"Patrol", ComponentCategory::AiMovement},
        {"Chase", ComponentCategory::AiMovement},     {"Flee", ComponentCategory::AiMovement},
        {"Shooter", ComponentCategory::Combat},       {"Projectile", ComponentCategory::Combat},
        {"Spawner", ComponentCategory::LevelFlow},    {"Hazard", ComponentCategory::Combat},
        {"Collectible", ComponentCategory::Progression}, {"Trigger2D", ComponentCategory::Combat},
        {"Knockback", ComponentCategory::Combat},     {"Stats", ComponentCategory::Combat},
        {"StatusEffects", ComponentCategory::Progression}, {"Inventory", ComponentCategory::Progression},
        {"Equipment", ComponentCategory::Progression}, {"XpProgress", ComponentCategory::Progression},
        {"IncrementalState", ComponentCategory::Progression}, {"WaveDirector", ComponentCategory::LevelFlow},
        {"AnimGraph", ComponentCategory::Animation},  {"AnimParams", ComponentCategory::Animation},
        {"UIDocument", ComponentCategory::UiAudio},   {"AudioSource", ComponentCategory::UiAudio},
        {"Light2D", ComponentCategory::Rendering},    {"BlobShadow2D", ComponentCategory::Rendering},
        {"FlowFollower", ComponentCategory::AiMovement}, {"NavGoal", ComponentCategory::AiMovement},
        {"NavBlocker", ComponentCategory::AiMovement}, {"SwarmAgent", ComponentCategory::AiMovement},
    };
    int perCat[(int)ComponentCategory::Count] = {};
    for (const Row& r : kRows) {
        const ComponentMeta* m = reg.Find(r.name);
        Expect(m != nullptr, "category table names exist in catalog");
        if (!m) continue;
        const bool ok = m->category == r.cat;
        if (!ok)
            std::fprintf(stderr, "  %s → category %d (want %d)\n", r.name, (int)m->category,
                         (int)r.cat);
        Expect(ok, "component category matches table (see stderr line above)");
        ++perCat[(int)m->category];
    }
    Expect(sizeof(kRows) / sizeof(kRows[0]) == reg.Count(),
           "category table covers whole catalog (new component → add a row)");
    constexpr int kNamed = (int)ComponentCategory::Other; // 具名分类数（Other 之前）
    for (int c = 0; c < kNamed; ++c) {
        char what[64];
        std::snprintf(what, sizeof(what), "category #%d non-empty", c);
        Expect(perCat[c] > 0, what);
    }
    Expect(perCat[(int)ComponentCategory::Other] == 0,
           "built-ins never fall into Other (explicit category at REGISTER site)");
    // 登记序 = id 契约，分类只是旁挂字段：首 / 中 / 尾抽查
    Expect(std::string_view(reg.At(0).name) == "Transform2D" &&
               std::string_view(reg.At(28).name) == "AnimGraph" &&
               std::string_view(reg.At(37).name) == "SwarmAgent",
           "registration order untouched by categorization");
}

void TestSceneArchive() {
    RegisterAllComponents();
    World world;
    Scene& src = world.CreateScene("Arena01");

    // 怪物：Transform + Chase + Health + Meta(tag)
    Entity monster = src.Create();
    src.Emplace<Transform2D>(monster, Transform2D{{128, -64}, 0.25f, {2, 2}});
    Chase& chase = src.Emplace<Chase>(monster);
    chase.speed = 88.0f;
    chase.aggroRange = 400.0f;
    chase.targetTeam = 0;
    src.Emplace<Health>(monster, Health{.max = 200.0f, .cur = 150.0f, .iFrames = 0.5f});
    Meta& meta = src.Emplace<Meta>(monster);
    std::strcpy(meta.tag, "elite-01");

    // 父子（EntityRef roundtrip：parent 指向先出现的 monster）
    Entity child = src.Create();
    src.Emplace<Transform2D>(child, Transform2D{{1, 2}});
    Hierarchy& h = src.Emplace<Hierarchy>(child);
    h.parent = monster;

    std::string text = SceneArchive::Save(src);

    // 载入到新场景
    World world2;
    Scene& dst = world2.CreateScene("reload");
    Expect(SceneArchive::Load(dst, text), "scene load ok");
    // 场景名往返（M16：Load 原从不读回 doc["name"]，存"Arena01"再开回"reload"默认名）
    Expect(std::string(dst.Name()) == "Arena01", "scene name roundtrip restored");

    Expect(dst.AliveCount() == 2, "entity count roundtrip");
    // 找回组件（实体句柄会变，按组件数据定位）
    bool foundMonster = false, foundChild = false;
    dst.Each([&](Entity e) {
        if (auto* c = dst.TryGet<Chase>(e); c) {
            foundMonster = true;
            ExpectNear(c->speed, 88.0f, 1e-6f, "chase.speed roundtrip");
            ExpectNear(c->aggroRange, 400.0f, 1e-6f, "chase.aggro roundtrip");
            Expect(dst.Get<Health>(e).cur == 150.0f, "health.cur roundtrip");
            Expect(std::string_view(dst.Get<Meta>(e).tag) == "elite-01", "meta.tag roundtrip");
            const auto& tf = dst.Get<Transform2D>(e);
            Expect(tf.pos == Vec2(128, -64) && std::fabs(tf.rot - 0.25f) < 1e-6f &&
                       tf.scale == Vec2(2, 2),
                   "transform roundtrip");
        }
        if (auto* h2 = dst.TryGet<Hierarchy>(e); h2) {
            foundChild = true;
            Expect(!h2->parent.IsNull(), "hierarchy parent remapped");
            Expect(dst.Alive(h2->parent), "parent handle valid in new scene");
            Expect(dst.Has<Chase>(h2->parent), "parent points to monster");
        }
    });
    Expect(foundMonster && foundChild, "both entities located");

    // 二次 roundtrip 稳定（组件数据不动点；场景名自 M16 起随档往返，同样不动点）
    std::string text2 = SceneArchive::Save(dst);
    World world3;
    Scene& third = world3.CreateScene("reload");
    Expect(SceneArchive::Load(third, text2), "second load ok");
    Expect(SceneArchive::Save(third) == text2, "roundtrip is a fixed point");

    // 容错：未知组件跳过、坏 json 拒绝
    std::string withUnknown = R"({"schemaVersion":1,"name":"x","entities":[)"
                              R"({"components":{"FutureComponent":{"a":1},"Chase":{"speed":5}}}]})";
    World w4;
    Scene& s4 = w4.CreateScene("fwd");
    Expect(SceneArchive::Load(s4, withUnknown), "unknown component tolerated");
    Expect(!SceneArchive::Load(s4, "{ not json"), "invalid json rejected");
    Expect(!SceneArchive::Load(s4, R"({"name":"x","entities":[]})"), "missing version rejected");
}

// ---- M8.5 批②（ADR-020 M4/M5 数据面）：脚本字段影子值袋 + scripts[].fields ----
// 四面：写侧键位（有字段才写）/ 往返等值（含未知字段原文保留 + CJK）/ 二次 Save
// 不动点（键序确定化）/ 旧档无键零漂移 + 坏 fields 容错（非对象 = 跳过不阻断）。
void TestScriptFieldBagArchive() {
    RegisterAllComponents();
    World world;
    Scene& src = world.CreateScene("BagScene");

    // 实体 A：两脚本槽；仅 TowerBrain 有字段（多 kind + 未知键 + CJK）
    Entity a = src.Create();
    src.Emplace<Transform2D>(a, Transform2D{{0, 0}});
    scripting::ScriptBox& sba = src.Emplace<scripting::ScriptBox>(a);
    scripting::AppendSlot(sba, 0x1111222233334444ull, "TowerBrain");
    scripting::AppendSlot(sba, 0x5555666677778888ull, "WaveTable");
    scripting::ScriptFieldBag& bag = src.Emplace<scripting::ScriptFieldBag>(a);
    Expect(scripting::SetFieldsJson(
               bag, "TowerBrain",
               R"({"damage":42.5,"mode":2,"blade":{"guid":"0011223344556677","kind":"prefab"},)"
               R"("label":"TD塔","futureKey":{"nested":[1,2]}})"),
           "bag set fields");
    Expect(scripting::FieldsJsonOf(&bag, "TowerBrain") != nullptr,
           "FieldsJsonOf hits stored entry");
    Expect(scripting::FieldsJsonOf(&bag, "WaveTable") == nullptr,
           "FieldsJsonOf null for class without fields");

    // 实体 B：有脚本无袋（旧档口径 = 无 fields 键）
    Entity b = src.Create();
    src.Emplace<Transform2D>(b, Transform2D{{1, 1}});
    scripting::ScriptBox& sbb = src.Emplace<scripting::ScriptBox>(b);
    scripting::AppendSlot(sbb, 0x9999aaaabbbbccccull, "PlainScript");

    const std::string text = SceneArchive::Save(src);
    auto CountOf = [](const std::string& hay, const std::string& needle) {
        size_t n = 0;
        for (size_t p = hay.find(needle); p != std::string::npos;
             p = hay.find(needle, p + needle.size()))
            ++n;
        return n;
    };
    // 写侧：全档恰一处 fields（A.TowerBrain）；WaveTable/B 无键 = 旧档口径
    Expect(CountOf(text, "\"fields\"") == 1, "save writes fields key exactly once");
    Expect(text.find("\"label\":\"TD塔\"") != std::string::npos, "CJK value written as utf-8");
    Expect(text.find("\"futureKey\"") != std::string::npos, "unknown key preserved on write");

    // 载入 → 袋恢复（未知键原文保留）
    World w2;
    Scene& dst = w2.CreateScene("reload");
    Expect(SceneArchive::Load(dst, text), "bag scene load ok");
    Entity la = Entity::Null(), lb = Entity::Null();
    dst.Each([&](Entity e) {
        if (const scripting::ScriptBox* s = dst.TryGet<scripting::ScriptBox>(e)) {
            if (s->count == 2) la = e;
            else if (s->count == 1) lb = e;
        }
    });
    Expect(!la.IsNull() && !lb.IsNull(), "both entities located after load");
    const scripting::ScriptFieldBag* rbag = dst.TryGet<scripting::ScriptFieldBag>(la);
    Expect(rbag != nullptr, "bag restored on load");
    if (rbag) {
        const char* j = scripting::FieldsJsonOf(rbag, "TowerBrain");
        Expect(j != nullptr, "TowerBrain fields restored");
        if (j) {
            const std::string js(j);
            Expect(js.find("\"damage\":42.5") != std::string::npos, "float value restored");
            Expect(js.find("\"futureKey\":{\"nested\":[1,2]}") != std::string::npos,
                   "unknown nested key restored verbatim");
            Expect(js.find("\"label\":\"TD塔\"") != std::string::npos, "CJK restored");
        }
        Expect(scripting::FieldsJsonOf(rbag, "WaveTable") == nullptr,
               "class without fields stays keyless");
    }
    Expect(!dst.Has<scripting::ScriptFieldBag>(lb), "entity without fields has no bag");

    // 二次 Save = 不动点（键序/数值形态确定化——Stop 逐字节等值验收的前提）
    const std::string text2 = SceneArchive::Save(dst);
    Expect(text2 == text, "bag roundtrip is a fixed point");
    World w3;
    Scene& third = w3.CreateScene("reload2");
    Expect(SceneArchive::Load(third, text2), "second load ok");
    Expect(SceneArchive::Save(third) == text2, "second roundtrip fixed point");

    // prefab 树同构（SaveEntityTree 共用 WriteEntity）：塔属性 = prefab + 脚本字段
    const std::string tree = SceneArchive::SaveEntityTree(src, a);
    Expect(tree.find("\"fields\"") != std::string::npos, "prefab tree carries fields");
    World w4;
    Scene& s4 = w4.CreateScene("prefab");
    Entity root = SceneArchive::LoadEntityTree(s4, tree);
    Expect(!root.IsNull(), "prefab tree load ok");
    const scripting::ScriptFieldBag* pbag = s4.TryGet<scripting::ScriptFieldBag>(root);
    Expect(pbag && scripting::FieldsJsonOf(pbag, "TowerBrain") != nullptr,
           "prefab tree restores bag");

    // 容错：fields 非对象 = 红字跳过（槽保留、字段面全默认）；空对象 = 不建袋
    const std::string bad =
        R"({"schemaVersion":1,"name":"bad","entities":[)"
        R"({"components":{"Transform2D":{"pos":[0,0]}},)"
        R"("scripts":[{"guid":0,"class":"TowerBrain","fields":[1,2]}]},)"
        R"({"components":{"Transform2D":{"pos":[0,0]}},)"
        R"("scripts":[{"guid":0,"class":"TowerBrain","fields":{}}]}]})";
    World w5;
    Scene& s5 = w5.CreateScene("bad");
    Expect(SceneArchive::Load(s5, bad), "malformed fields tolerated (load ok)");
    int boxCount = 0, bagCount = 0;
    s5.Each([&](Entity e) {
        if (s5.Has<scripting::ScriptBox>(e)) ++boxCount;
        if (s5.Has<scripting::ScriptFieldBag>(e)) ++bagCount;
    });
    Expect(boxCount == 2, "script slots kept despite bad fields");
    Expect(bagCount == 0, "non-object/empty fields produce no bag");

    // helper 语义（批③ 编辑器写穿的口径）：空串 = 删条目；槽满 = false
    scripting::ScriptFieldBag solo{};
    Expect(scripting::SetFieldsJson(solo, "A", "{\"x\":1}") && solo.count == 1, "bag add");
    Expect(scripting::SetFieldsJson(solo, "A", "") && solo.count == 0, "empty json removes entry");
    for (int i = 0; i < (int)scripting::kMaxScriptsPerEntity; ++i) {
        char name[8];
        std::snprintf(name, sizeof name, "C%d", i);
        Expect(scripting::SetFieldsJson(solo, name, "{\"x\":1}"), "bag fill");
    }
    Expect(!scripting::SetFieldsJson(solo, "Overflow", "{\"x\":1}"), "bag full rejects");
    Expect(scripting::FindEntryIndex(solo, "C3") == 3, "bag keeps insertion order");
    scripting::RemoveEntry(solo, "C3");
    Expect(solo.count == scripting::kMaxScriptsPerEntity - 1 &&
               scripting::FindEntryIndex(solo, "C3") < 0,
           "remove entry compacts bag");
}

// ---- M8.5 批③（ADR-020 M3 消费端）：manifest 结构化解析 + 袋值读写 ----
// 两面：manifest → 描述表（kind/range/enum/tip/assetKind/def；未知 kind 跳过）/
// 袋单字段读写（kind 驱动编解码、未知键原样保留、类型不符 = 未命中）。
void TestScriptFieldMetaAndBagValues() {
    using lemon::scripting::ScriptFieldKind;
    const std::string man = R"({"schemaVersion":1,"types":[
      {"name":"TowerBrain","fields":[
        {"name":"damage","kind":"float","range":[0,5000],"def":42.5},
        {"name":"targetMode","kind":"enum","enum":["First","Strong","Close"],"def":1},
        {"name":"blade","kind":"assetRef","assetKind":"prefab"},
        {"name":"label","kind":"string","tip":"HUD 显示名","def":"TD塔"},
        {"name":"dir","kind":"vec2","def":[1.5,-2.5]},
        {"name":"tint","kind":"color","def":4278255615},
        {"name":"flag","kind":"bool","def":false},
        {"name":"count","kind":"int32","def":-7},
        {"name":"id","kind":"uint32","def":3735928559},
        {"name":"eps","kind":"double","def":0.25},
        {"name":"bogus","kind":"futureKind"}]}]})";
    const auto types = lemon::scripting::ParseScriptFieldsManifest(man);
    Expect(types.size() == 1, "manifest parse: one type");
    const auto* t = lemon::scripting::FindTypeDesc(types, "TowerBrain");
    Expect(t != nullptr, "manifest parse: type found by class name");
    if (!t) return;
    Expect(t->fields.size() == 10, "unknown kind field skipped (11 -> 10)");
    const auto* damage = lemon::scripting::FindFieldDesc(*t, "damage");
    Expect(damage && damage->kind == ScriptFieldKind::Float && damage->hasRange &&
               damage->rangeMin == 0.0f && damage->rangeMax == 5000.0f,
           "field desc: kind + range");
    Expect(damage && damage->hasDefault && damage->def.pod.num == 42.5,
           "field desc: float default");
    const auto* mode = lemon::scripting::FindFieldDesc(*t, "targetMode");
    Expect(mode && mode->kind == ScriptFieldKind::Enum && mode->enumNames.size() == 3 &&
               mode->enumNames[1] == "Strong" && mode->def.pod.u == 1,
           "field desc: enum names + index default");
    const auto* label = lemon::scripting::FindFieldDesc(*t, "label");
    Expect(label && label->tip == "HUD 显示名" && label->hasDefault && label->def.str == "TD塔",
           "field desc: tip + CJK string default");
    const auto* blade = lemon::scripting::FindFieldDesc(*t, "blade");
    Expect(blade && blade->kind == ScriptFieldKind::AssetRef && blade->assetKind == 0 &&
               !blade->hasDefault,
           "field desc: assetRef + assetKind, no default");
    const auto* dir = lemon::scripting::FindFieldDesc(*t, "dir");
    Expect(dir && dir->def.pod.v2[0] == 1.5f && dir->def.pod.v2[1] == -2.5f, "vec2 default");
    const auto* tint = lemon::scripting::FindFieldDesc(*t, "tint");
    Expect(tint && (uint32_t)tint->def.pod.u == 4278255615u, "color default (u32 ABGR)");
    const auto* flag = lemon::scripting::FindFieldDesc(*t, "flag");
    Expect(flag && flag->def.pod.u == 0 && flag->hasDefault, "bool false default");
    const auto* count = lemon::scripting::FindFieldDesc(*t, "count");
    Expect(count && (int32_t)(int64_t)count->def.pod.u == -7, "int32 negative default");
    const auto* eps = lemon::scripting::FindFieldDesc(*t, "eps");
    Expect(eps && eps->def.pod.num == 0.25, "double default");

    // 袋值读写（kind 驱动；未知键原样保留 = 改名期字段不丢）
    lemon::scripting::ScriptFieldBag bag{};
    lemon::scripting::SetFieldsJson(bag, "TowerBrain", R"({"futureKey":{"n":[1,2]}})");
    lemon::scripting::ScriptFieldValue v;
    v.SetKind(ScriptFieldKind::Float);
    v.pod.num = 12.5;
    Expect(lemon::scripting::BagSetValue(bag, "TowerBrain", "damage", ScriptFieldKind::Float, v),
           "bag set float");
    lemon::scripting::ScriptFieldValue got;
    Expect(lemon::scripting::BagGetValue(&bag, "TowerBrain", "damage", ScriptFieldKind::Float, got) &&
               got.pod.num == 12.5,
           "bag get float roundtrip");
    // 类型不符 = 未命中（不静默转 0）
    Expect(!lemon::scripting::BagGetValue(&bag, "TowerBrain", "damage", ScriptFieldKind::Bool, got),
           "bag get with wrong kind = miss");
    // string（CJK）/ vec2 / color / bool / enum
    v = lemon::scripting::ScriptFieldValue{};
    v.SetKind(ScriptFieldKind::String);
    v.str = "TD塔";
    Expect(lemon::scripting::BagSetValue(bag, "TowerBrain", "label", ScriptFieldKind::String, v) &&
               lemon::scripting::BagGetValue(&bag, "TowerBrain", "label",
                                             ScriptFieldKind::String, got) &&
               got.str == "TD塔",
           "bag string roundtrip (CJK)");
    v = lemon::scripting::ScriptFieldValue{};
    v.SetKind(ScriptFieldKind::Vec2);
    v.pod.v2[0] = -1.25f;
    v.pod.v2[1] = 3.5f;
    Expect(lemon::scripting::BagSetValue(bag, "TowerBrain", "dir", ScriptFieldKind::Vec2, v) &&
               lemon::scripting::BagGetValue(&bag, "TowerBrain", "dir", ScriptFieldKind::Vec2, got) &&
               got.pod.v2[0] == -1.25f && got.pod.v2[1] == 3.5f,
           "bag vec2 roundtrip");
    v = lemon::scripting::ScriptFieldValue{};
    v.SetKind(ScriptFieldKind::Color);
    v.pod.u = 0xFF00FF00u;
    Expect(lemon::scripting::BagSetValue(bag, "TowerBrain", "tint", ScriptFieldKind::Color, v) &&
               lemon::scripting::BagGetValue(&bag, "TowerBrain", "tint", ScriptFieldKind::Color,
                                             got) &&
               (uint32_t)got.pod.u == 0xFF00FF00u,
           "bag color roundtrip");
    v = lemon::scripting::ScriptFieldValue{};
    v.SetKind(ScriptFieldKind::Bool);
    v.pod.u = 1;
    Expect(lemon::scripting::BagSetValue(bag, "TowerBrain", "flag", ScriptFieldKind::Bool, v) &&
               lemon::scripting::BagGetValue(&bag, "TowerBrain", "flag", ScriptFieldKind::Bool,
                                             got) &&
               got.pod.u == 1,
           "bag bool roundtrip");
    v = lemon::scripting::ScriptFieldValue{};
    v.SetKind(ScriptFieldKind::AssetRef);
    v.pod.u = 0x0011223344556677ull;
    v.pod.aux = 0;
    Expect(lemon::scripting::BagSetValue(bag, "TowerBrain", "blade", ScriptFieldKind::AssetRef, v) &&
               lemon::scripting::BagGetValue(&bag, "TowerBrain", "blade",
                                             ScriptFieldKind::AssetRef, got) &&
               got.pod.u == 0x0011223344556677ull,
           "bag assetRef roundtrip (guid hex form)");
    // 未知键保留 + 未编辑字段保持缺键（"未编辑 = 用脚本默认"）
    const char* raw = lemon::scripting::FieldsJsonOf(&bag, "TowerBrain");
    Expect(raw && std::string(raw).find("\"futureKey\"") != std::string::npos,
           "bag set preserves unknown keys");
    Expect(raw && std::string(raw).find("\"eps\"") == std::string::npos,
           "untouched field stays absent (default applies)");
}

// ---- M8.5 批⑫（评审 #16/#64）：值编码出口护栏 + assetKind 未知类别显式拒 ----
// #16：ValueToJson 非法 UTF-8 不抛（nlohmann 316 曾直穿编辑器 UI 回调）、非有限
// 数值拒编空串（dump 会静默写 "null" → 存档后字段退脚本默认）；BagSetValue 收
// 空串走 false 红字且不碰袋原文。#64：AssetRef 未知 kind 串解析期拒收（0xFF 曾
// 经 EncodeValue 越界回退在下次存档时静默变回 "prefab" = 类别往返漂移）。
void TestScriptFieldEncodeGuards() {
    using lemon::scripting::ScriptFieldKind;
    using lemon::scripting::ScriptFieldValue;

    // #16a：非法 UTF-8 String——ValueToJson 不抛、返回空串；BagSetValue false
    ScriptFieldValue bad;
    bad.SetKind(ScriptFieldKind::String);
    bad.str = std::string("a\xFF\xFE z"); // 孤立续字节/无效序列（ImGui 不校验可入）
    bool survived = true;
    const std::string j = lemon::scripting::ValueToJson(ScriptFieldKind::String, bad);
    (void)survived; // 抛出 = 测试进程直接死（比断言更强）
    Expect(j.empty(), "#16 invalid-UTF8 string: ValueToJson returns empty (no throw)");
    lemon::scripting::ScriptFieldBag bag{};
    lemon::scripting::SetFieldsJson(bag, "P", R"({"hp":1})");
    Expect(!lemon::scripting::BagSetValue(bag, "P", "name", ScriptFieldKind::String, bad),
           "#16 invalid-UTF8 string: BagSetValue rejects (red path)");
    const char* kept = lemon::scripting::FieldsJsonOf(&bag, "P");
    Expect(kept && std::string(kept) == R"({"hp":1})",
           "#16 rejected write leaves bag intact");

    // #16b：非有限 float/double/vec2 → 拒编（空串），不入袋
    ScriptFieldValue nf;
    nf.SetKind(ScriptFieldKind::Float);
    nf.pod.num = std::numeric_limits<double>::quiet_NaN();
    Expect(lemon::scripting::ValueToJson(ScriptFieldKind::Float, nf).empty(),
           "#16 NaN float: encode rejects");
    nf.pod.num = std::numeric_limits<double>::infinity();
    Expect(!lemon::scripting::BagSetValue(bag, "P", "hp", ScriptFieldKind::Float, nf),
           "#16 inf float: BagSetValue rejects");
    nf.SetKind(ScriptFieldKind::Vec2);
    nf.pod.v2[0] = 1.0f;
    nf.pod.v2[1] = std::numeric_limits<float>::quiet_NaN();
    Expect(lemon::scripting::ValueToJson(ScriptFieldKind::Vec2, nf).empty(),
           "#16 NaN vec2 component: encode rejects");

    // #64a：值侧——assetRef "kind" 未知串 → ParseValueJson false（存档/袋读均拒）
    ScriptFieldValue out;
    Expect(!lemon::scripting::ParseValueJson(
               R"({"guid":"0011223344556677","kind":"bogus"})",
               ScriptFieldKind::AssetRef, out),
           "#64 unknown assetKind in value: decode rejects");
    // 合法类别照常往返（kind 保真；kNames 序：animset=3 audio=6）
    Expect(lemon::scripting::ParseValueJson(
               R"({"guid":"0011223344556677","kind":"animset"})",
               ScriptFieldKind::AssetRef, out) &&
               out.pod.aux == 3,
           "#64 known assetKind decodes (aux=3 animset)");
    const std::string enc =
        lemon::scripting::ValueToJson(ScriptFieldKind::AssetRef, out);
    Expect(enc.find("\"kind\":\"animset\"") != std::string::npos,
           "#64 assetRef kind survives encode roundtrip");

    // #64b：manifest 侧——assetKind 未知串 → 该字段跳过（面板既有红字路径）
    const auto types = lemon::scripting::ParseScriptFieldsManifest(
        R"({"types":[{"name":"Q","fields":[)"
        R"({"name":"a","kind":"assetRef","assetKind":"bogus"},)"
        R"({"name":"b","kind":"assetRef","assetKind":"audio"}]}]})");
    const auto* qt = lemon::scripting::FindTypeDesc(types, "Q");
    Expect(qt && qt->fields.size() == 1 && qt->fields[0].name == "b" &&
               qt->fields[0].assetKind == 6,
           "#64 manifest: unknown assetKind field skipped, known kept (audio=6)");
}

void TestTeamTable() {
    TeamTable t = TeamTable::Default();
    Expect(t.Relation(0, 1) == TeamRelation::Hostile, "player vs monsters hostile");
    Expect(t.Relation(1, 0) == TeamRelation::Hostile, "relation symmetric");
    Expect(t.Relation(1, 1) == TeamRelation::SoftCollide, "monsters self soft-collide");
    Expect(t.Relation(0, 3) == TeamRelation::Ghost, "bullets ghost through player");
    Expect(t.Relation(1, 3) == TeamRelation::Hostile, "bullets hit monsters");
    // 未声明组合默认 Ghost（安全失败）
    Expect(t.Relation(0, 7) == TeamRelation::Ghost, "undeclared pair defaults ghost");
    // 运行时覆写
    t.SetRelation(0, 7, TeamRelation::Hostile);
    Expect(t.Hostile(0, 7) && t.Hostile(7, 0), "override applies both ways");
}

void TestSpatialHash() {
    World world;
    Scene& s = world.CreateScene("hash");

    // 网格布置：4×4 间距 100px，team 交错（0/1）
    Entity ents[16];
    for (int i = 0; i < 16; ++i) {
        ents[i] = s.Create();
        s.Emplace<Transform2D>(ents[i],
                               Transform2D{{(float)(i % 4) * 100.0f, (float)(i / 4) * 100.0f}});
        s.Emplace<Meta>(ents[i]).team = (uint32_t)(i % 2);
    }

    SpatialHash hash;
    hash.Configure(64.0f);
    hash.Rebuild(s);
    Expect(hash.ItemCount() == 16, "all items hashed");
    Expect(hash.CellCount() > 0 && hash.CellCount() <= 16, "cell count sane");

    // OverlapCircle：中心 (50,50) 半径 75 → 四角距离 70.7 全命中，其余 ≥ 112 不命中
    {
        int hits = 0;
        QueryFilter f; // 全队
        auto overlapCb0 = [&](Entity, const Transform2D&) {
            ++hits;
            return true;
        };
        hash.OverlapCircle(s, {50, 50}, 75.0f, f, 0.0f, overlapCb0);
        Expect(hits == 4, "circle overlap count");
    }
    // teamMask 过滤：只 team1（奇数下标 → (100,0) 和 (0,100)）
    {
        int hits = 0;
        QueryFilter f;
        f.teamMask = 1u << 1;
        auto overlapCb1 = [&](Entity, const Transform2D&) {
            ++hits;
            return true;
        };
        hash.OverlapCircle(s, {50, 50}, 75.0f, f, 0.0f, overlapCb1);
        Expect(hits == 2, "team mask filters");
    }
    // exclude
    {
        QueryFilter f;
        f.exclude = ents[0];
        bool seen0 = false;
        auto overlapCb2 = [&](Entity e, const Transform2D&) {
            seen0 |= (e == ents[0]);
            return true;
        };
        hash.OverlapCircle(s, {0, 0}, 10.0f, f, 0.0f, overlapCb2);
        Expect(!seen0, "exclude filters self");
    }

    // cell 边界跨格查询（实体在 (200,200) 恰在 cell 角）
    {
        int hits = 0;
        auto overlapCb3 = [&](Entity, const Transform2D&) {
            ++hits;
            return true;
        };
        hash.OverlapCircle(s, {200, 200}, 1.0f, QueryFilter{}, 0.0f, overlapCb3);
        Expect(hits == 1, "boundary point found");
    }

    // OverlapBox
    {
        int hits = 0;
        auto overlapCb0 = [&](Entity, const Transform2D&) {
            ++hits;
            return true;
        };
        hash.OverlapBox(s, Rect::FromCenterHalf({50, 50}, 55, 55), QueryFilter{}, 0.0f, overlapCb0);
        Expect(hits == 4, "box overlap count");
    }

    // Raycast：从 (-50, 0) 向 +x，最近命中 (0,0)
    {
        RayHit h = hash.Raycast(s, {-50, 0}, {1, 0}, 1000.0f, QueryFilter{}, 4.0f);
        Expect(!h.entity.IsNull(), "raycast hit");
        ExpectNear(h.point.x, 0.0f, 4.1f, "raycast near (0,0)");
        // 排除首实体后命中 (100,0)
        QueryFilter f;
        f.exclude = h.entity;
        RayHit h2 = hash.Raycast(s, {-50, 0}, {1, 0}, 1000.0f, f, 4.0f);
        ExpectNear(h2.point.x, 100.0f, 4.1f, "raycast next along +x");
    }

    // 命中序确定性：cell 内 id 升序（两次重建后同序）
    {
        std::vector<uint64_t> order1, order2;
        for (int round = 0; round < 2; ++round) {
            hash.Rebuild(s);
            if (round == 0) {
                auto overlapCb4 = [&](Entity e, const Transform2D&) {
                    order1.push_back(e.id);
                    return true;
                };
                hash.OverlapCircle(s, {50, 50}, 60.0f, QueryFilter{}, 0.0f, overlapCb4);
            } else {
                auto overlapCb5 = [&](Entity e, const Transform2D&) {
                    order2.push_back(e.id);
                    return true;
                };
                hash.OverlapCircle(s, {50, 50}, 60.0f, QueryFilter{}, 0.0f, overlapCb5);
            }
        }
        Expect(order1 == order2, "hit order stable across rebuilds");
        Expect(std::is_sorted(order1.begin(), order1.end()), "hit order = id ascending");
    }

    // PointQuery（id 最小优先）
    {
        Entity e = hash.PointQuery(s, {100, 100}, QueryFilter{}, 10.0f);
        Expect(!e.IsNull() && s.Has<Transform2D>(e), "point query finds");
    }
}

void TestSpatialHashBoundary() {
    // mutation 体检钉板（2026-11-08，Reports/2026-11-08-mutation-audit.md）：
    // 恰在判据边界上的命中案例族——此前"恰好"案例整体缺席，
    // 判据边界（<=/< 与 +reach 口径）变异全部幸存。
    World world;
    Scene& s = world.CreateScene("hash-boundary");
    auto place = [&](Vec2 p) {
        Entity e = s.Create();
        s.Emplace<Transform2D>(e, Transform2D{p});
        s.Emplace<Meta>(e);
        return e;
    };
    Entity endpoint = place({28, 0});   // q1 射线终点恰达
    Entity onOrigin = place({200, 50}); // q2 原点恰在目标上
    Entity reachEdge = place({60, 80}); // q4 距离恰 = radius+probe（60²+80²=100²）
    Entity tieA = place({300, 0});      // q3 并列距离（先建 = id 小 = 先扫）
    Entity tieB = place({300, 0});
    (void)endpoint;
    (void)tieB;

    SpatialHash hash;
    hash.Configure(64.0f);
    hash.Rebuild(s);

    // q1 终点恰达：tHit == maxDist == 采样终点（cell 步长 32 下终点样本才进目标格）
    {
        RayHit h = hash.Raycast(s, {-100, 0}, {1, 0}, 128.0f, QueryFilter{}, 0.0f);
        Expect(!h.entity.IsNull(), "raycast hit at exactly maxDist (endpoint sample)");
    }
    // q2 原点恰在目标上：tHit == 0 必须命中（tHit<0 拒绝判据的 0 边界）
    {
        RayHit h = hash.Raycast(s, {200, 50}, {1, 0}, 10.0f, QueryFilter{}, 0.0f);
        Expect(!h.entity.IsNull(), "raycast origin exactly on target (tHit=0)");
    }
    // q3 并列距离：先扫者胜（cell 内 id 升序）；probe=0 时 perp=0 恰等边界也必须收
    {
        RayHit h = hash.Raycast(s, {236, 0}, {1, 0}, 100.0f, QueryFilter{}, 0.0f);
        Expect(!h.entity.IsNull(), "raycast tie: perp=0 boundary included");
        Expect(h.entity == tieA, "raycast tie-break keeps first scanned (id ascending)");
    }
    // q4 reach 恰达：reach = radius + probeRadius 口径（probe 只扩扫描窗）
    {
        int hits = 0;
        bool sawEdge = false;
        auto cb = [&](Entity e, const Transform2D&) {
            ++hits;
            sawEdge |= (e == reachEdge);
            return true;
        };
        hash.OverlapCircle(s, {0, 0}, 60.0f, QueryFilter{}, 40.0f, cb);
        Expect(hits == 2, "probe reach window exact");
        Expect(sawEdge, "target at exactly radius+probe included (boundary <=)");
    }
}

void TestSceneArchiveRefPins() {
    // mutation 体检钉板（2026-11-08）：EntityRef 防御族 + 顶层坏档不炸契约。
    // M21 只钉了尾垃圾 "e5x"（当时错前缀被数字位兜住）；c_str()+1 收口后
    // 错前缀 "x0" 会静默指到实体 0——此处补齐防御族。
    RegisterAllComponents();

    // 错前缀 "x0"：必须拒（WARN + 引用保持 null），不得静默指到实体 0
    {
        World w;
        Scene& s = w.CreateScene("bad-ref");
        const std::string bad =
            R"({"schemaVersion":2,"name":"bad-ref","entities":[)"
            R"({"components":{"Transform2D":{"pos":[0,0]}}},)"
            R"({"components":{"Hierarchy":{"parent":"x0"}}}]})";
        Expect(SceneArchive::Load(s, bad), "bad-prefix ref: load ok (ref nulled)");
        bool sawH = false;
        s.Each([&](Entity e) {
            if (auto* h = s.TryGet<Hierarchy>(e); h) {
                sawH = true;
                Expect(h->parent.IsNull(), "bad-prefix ref kept null");
            }
        });
        Expect(sawH, "hierarchy entity located");
    }

    // 恰越界：3 实体档里 "e3"（idx == remapCount）必须拒，不得读 remap 越界槽
    {
        World w;
        Scene& s = w.CreateScene("oob");
        const std::string oob =
            R"({"schemaVersion":2,"name":"oob","entities":[)"
            R"({"components":{"Transform2D":{"pos":[1,0]}}},)"
            R"({"components":{"Transform2D":{"pos":[2,0]}}},)"
            R"({"components":{"Hierarchy":{"parent":"e3"}}}]})";
        Expect(SceneArchive::Load(s, oob), "oob ref: load ok (ref nulled)");
        s.Each([&](Entity e) {
            if (auto* h = s.TryGet<Hierarchy>(e); h)
                Expect(h->parent.IsNull(), "idx == remapCount rejected");
        });
    }

    // 数字 9 边界：'9' 必须是合法数字位（11 实体档 parent "e9" → 第 10 实体）
    {
        World w;
        Scene& s = w.CreateScene("nine");
        std::string ten =
            R"({"schemaVersion":2,"name":"nine","entities":[)";
        for (int i = 0; i < 10; ++i) {
            ten += (i ? "," : "");
            ten += std::string(R"({"components":{"Transform2D":{"pos":[)") +
                               std::to_string(i) + R"(,0]}}})";
        }
        ten += R"(,{"components":{"Hierarchy":{"parent":"e9"}}}]})";
        Expect(SceneArchive::Load(s, ten), "digit-9 ref loads");
        bool ok = false;
        s.Each([&](Entity e) {
            if (auto* h = s.TryGet<Hierarchy>(e); h && !h->parent.IsNull())
                ok = s.Alive(h->parent) && s.Get<Transform2D>(h->parent).pos.x == 9.0f;
        });
        Expect(ok, "ref e9 resolves to entity index 9 (digit 9 legal)");
    }

    // 悬空引用 Save → null（句柄失效不得产出悬空 "eN"；重载回读断言）
    {
        World w;
        Scene& s = w.CreateScene("dangling");
        const std::string good =
            R"({"schemaVersion":2,"name":"dangling","entities":[)"
            R"({"components":{"Transform2D":{"pos":[0,0]}}},)"
            R"({"components":{"Hierarchy":{"parent":"e0"}}}]})";
        Expect(SceneArchive::Load(s, good), "dangling setup load ok");
        Entity child = Entity::Null();
        s.Each([&](Entity e) {
            if (s.TryGet<Hierarchy>(e)) child = e;
        });
        Expect(!child.IsNull(), "dangling setup child found");
        // 伪造失效句柄（真实销毁链会被 Hierarchy 清理先置 Null，到不了序列化面
        //——存档契约"悬空引用写 null"要直接打在 FieldToJson 上）
        s.Get<Hierarchy>(child).parent = Entity{0xDEADu};
        const std::string saved = SceneArchive::Save(s);

        Expect(saved.find("\"parent\":null") != std::string::npos,
               "dangling ref serialized as null (text-level)");
        Expect(saved.find("\"parent\":\"e") == std::string::npos,
               "no dangling eN emitted (text-level)");
        World w2;
        Scene& s2 = w2.CreateScene("reload");
        Expect(SceneArchive::Load(s2, saved), "dangling save reloads");
        bool nulled = false;
        s2.Each([&](Entity e) {
            if (auto* h = s2.TryGet<Hierarchy>(e); h) nulled = h->parent.IsNull();
        });
        Expect(nulled, "dangling ref saved as null (no eN emitted)");
    }

    // 顶层坏档不炸：非对象档 / name 非 string（解析失败/缺省，不得抛穿）
    {
        World w;
        Scene& s = w.CreateScene("toplevel");
        Expect(!SceneArchive::Load(s, "[1,2]"), "non-object doc rejected");
        Expect(SceneArchive::Load(s, R"({"schemaVersion":1,"name":5,"entities":[]})"),
               "name non-string tolerated (kept default)");
    }
}

void TestSceneDocGuardPins() {
    // mutation 体检钉板（2026-11-08）：预解析/档名/分帧 Parse 公共面的坏档不炸契约
    //（Load 面守卫已有钉板；这三条各走独立守卫，L463/L663/L721 变异幸存即因测试
    // 只打到了 Load 面）
    Expect(SceneArchive::ParseEntityTree("[1,2]") == nullptr,
           "entity tree: non-object doc -> null (no throw)");
    Expect(SceneArchive::ParseEntityTree(R"({"schemaVersion":2})") == nullptr,
           "entity tree: missing entities -> null (no throw)");
    std::string n = "keep";
    Expect(SceneArchive::SceneDocName(R"({"schemaVersion":2,"name":5,"entities":[]})", n),
           "scene name: non-string tolerated");
    Expect(n.empty(), "scene name: non-string leaves out untouched");
    auto staged = StagedSceneBuild::Parse(R"({"schemaVersion":2,"name":5,"entities":[]})");
    Expect(staged != nullptr, "staged parse: non-string name tolerated");
}

/// 最小预制体工厂：monster(prefab 1) / projectile(prefab 2)

Entity TestSpawnFactory(Scene& s, uint32_t prefabId, Vec2 pos, uint32_t team) {
    Entity e = s.Create();
    s.Emplace<Transform2D>(e, Transform2D{pos});
    s.Emplace<Meta>(e).team = team;
    s.Emplace<Velocity>(e);
    if (prefabId == 1) { // 怪
        s.Emplace<Health>(e, Health{.max = 50.0f, .cur = 50.0f});
        s.Emplace<Chase>(e);
    } else if (prefabId == 2) { // 投射物
        s.Emplace<Projectile>(e, Projectile{.speed = 300.0f, .lifetime = 3.0f, .damage = 15.0f});
    } else {
        return Entity::Null();
    }
    return e;
}

void TestSystemPipelineOrder() {
    WorldDesc d;
    d.threadCount = 1;
    World world(d);
    world.InstallDefaultSystems();
    auto& p = world.Pipeline();

    Expect(p.Systems().size() == 22, "22 systems installed（… + ADR-025 D1 SwarmSystem #4.5）");
    // Essential 阶段 = DestroyCommit + SceneSwitch（批⑥b 换场编排，After DestroyCommit）；FixedTick 按表序
    // （#9 Pickup = M5 批①；T3d 批② AnimGraph 插在 CSharpBatch 后——图评估读当
    // tick 脚本参数，写段由下一 tick Animator 消费，与脚本直写 Play 同拍；
    // A 档补间 Tween 插在 AnimGraph 后、事件派发前——脚本当 tick 发起即首写、
    // 存活补间拥有字段、完成事件当帧派发；M6c 批② Audio 插在 Tween 后、事件
    // 派发前——C# 当 tick staging 的音频命令本 tick 落地、零 RNG/零 ECS 写）
    const char* expected[] = {"InputSnapshot",
                              "Director",
                              "Spawn",
                              "AI",
                              "Swarm",
                              "Navigation",
                              "Separation",
                              "Movement",
                              "SpatialHashRebuild",
                              "Pickup",
                              "Hitbox",
                              "Trigger",
                              "Stat",
                              "Animator",
                              "ProjectileLifetime",
                              "CSharpBatch",
                              "AnimGraph",
                              "Tween",
                              "Audio",
                              "ScriptEventDispatch"};
    uint32_t fi = 0, essentialSeen = 0;
    for (const auto& s : p.Systems()) {
        if (s->Stage() == SystemStage::Essential) {
            // 批⑥b：Essential 段 = DestroyCommit 在前、SceneSwitch 在后（After 依赖）
            if (essentialSeen == 0)
                Expect(std::string_view(s->Name()) == "DestroyCommit", "essential[0] destroy");
            else
                Expect(std::string_view(s->Name()) == "SceneSwitch", "essential[1] sceneswitch");
            ++essentialSeen;
        } else {
            Expect(fi < 20 && std::string_view(s->Name()) == expected[fi], "fixedtick order");
            ++fi;
        }
    }
    Expect(fi == 20, "20 fixedtick systems");
    Expect(essentialSeen == 2, "2 essential systems");
    Expect(p.Profiles().size() == 22, "profiles allocated");
}

void TestSimulationEndToEnd() {
    WorldDesc d;
    d.threadCount = 1; // 诊断档（逻辑验证单线程）
    World world(d);
    world.SetSpawnFn(TestSpawnFactory);
    world.InstallDefaultSystems();

    Scene& s = world.CreateScene("arena");
    world.SetActiveScene(&s);
    world.SetBounds(Rect::FromMinSize({-500, -500}, {1000, 1000}));

    // 玩家（team 0）+ 追击怪（team 1, Chase→0）+ 射手怪（team 1, Shooter→0）
    Entity player = s.Create();
    s.Emplace<Transform2D>(player, Transform2D{{0, 0}});
    s.Emplace<Meta>(player).team = 0;
    s.Emplace<Health>(player); // M8 批⑤：入板资格 = 有 Health（玩家是战斗实体）

    Entity monster = TestSpawnFactory(s, 1, {100, 0}, 1);
    Chase& chase = s.Get<Chase>(monster);
    chase.speed = 100;
    chase.aggroRange = 500;
    chase.targetTeam = 0;

    Entity shooter = TestSpawnFactory(s, 1, {-100, 0}, 1);
    s.Remove<Chase>(shooter);
    Shooter& sh = s.Emplace<Shooter>(shooter);
    sh.interval = 0.2f;
    sh.range = 500;
    sh.targetTeam = 0;
    sh.projectileId = 2;
    sh.cooldown = 0.1f;

    // 事件收集（帧末派发）
    int spawnEvents = 0, hitEvents = 0, deathEvents = 0;
    world.SetEventSink([&](World&, const EventPacket& e) {
        if (e.type == GameEvent::Spawn) ++spawnEvents;
        if (e.type == GameEvent::Hit) ++hitEvents;
        if (e.type == GameEvent::Death) ++deathEvents;
    });

    const float dt = 1.0f / 60.0f;

    // 帧 1：目标板当帧生效（AI 最近邻不再依赖哈希暖场），怪朝玩家 (-x) 移动
    world.Step(dt);
    Expect(s.Get<Velocity>(monster).v.x < 0.0f, "chase moves toward player (-x)");
    float d0 = Length(s.Get<Transform2D>(monster).pos - Vec2(0, 0));

    // 60 帧（1 秒）：怪贴近（keepRange 内停）；射手持续开火生成投射物
    for (int i = 0; i < 60; ++i) world.Step(dt);
    float d1 = Length(s.Get<Transform2D>(monster).pos - Vec2(0, 0));
    Expect(d1 < d0, "chaser closed distance");
    Expect(spawnEvents > 0, "shooter spawned projectiles (spawn events)");
    // 投射物生成且带速度朝玩家
    uint32_t projectiles = 0;
    s.Each([&](Entity e) {
        if (s.Has<Projectile>(e)) {
            ++projectiles;
        }
    });
    Expect(projectiles > 0, "projectiles alive");

    // 命中链路：改玩家血量，怪队投射物 hostile→0 命中 → Hit/Death 事件。
    // T1（M5 批⓪）后多段伤害真实致死：30 hp / 弹伤 15 → 2 击（隔 ~6 tick 无敌窗）
    // → 玩家死亡并销毁（修复前：首击置 iFrames 后无递减 → 恒免疫、永不死）。
    // M8.5 review 高⑥：上方已 Emplace<Health>（入板资格）——二次 emplace 违反
    // entt「同实体同组件只能 emplace 一次」契约（Debug 即 assert abort；Release
    // packed 双份污染组件池、静默改变 View 语义），改赋值
    s.Get<Health>(player) = Health{.max = 30.0f, .cur = 30.0f};
    { // 防回归钉板：改值不产生池重复项（view 规模 = 带组件实体数 = 3）
        uint32_t healthOwners = 0;
        s.View<Health>().each([&](auto, Health&) { ++healthOwners; });
        Expect(healthOwners == 3, "Health view has exactly 3 owners (no pool duplicates)");
    }
    for (int i = 0; i < 120 && s.Alive(player); ++i) world.Step(dt);
    Expect(hitEvents > 0, "projectiles hit player");
    Expect(!s.Alive(player), "multi-hit damage killed player (T1)");
    Expect(deathEvents >= 1, "death events fired");

    // 投射物寿命回收：跑足寿命周期，场上投射物数受控（生成率≈销毁率）
    for (int i = 0; i < 300; ++i) world.Step(dt);
    uint32_t projAfter = 0;
    s.Each([&](Entity e) { projAfter += s.Has<Projectile>(e) ? 1 : 0; });
    Expect(projAfter < 50, "lifetime reaps projectiles");

    // 管线 profile 数据（F3 数据源）
    const SystemProfile* ai = world.Pipeline().FindProfile("AI");
    const SystemProfile* mv = world.Pipeline().FindProfile("Movement");
    Expect(ai && ai->runs == world.TickIndex(), "AI ran every tick");
    Expect(mv && mv->runs == world.TickIndex(), "Movement ran every tick");
    Expect(ai->totalMs >= 0.0 && mv->lastMs >= 0.0f, "timings sane");
}

void TestSeparationForce() {
    WorldDesc d;
    d.threadCount = 1;
    World world(d);
    world.InstallDefaultSystems();
    Scene& s = world.CreateScene("sep");
    world.SetActiveScene(&s);

    // 两只同队怪（soft-collide）贴近：分离力应把彼此推开
    Entity a = s.Create(), b = s.Create();
    for (Entity e : {a, b}) {
        s.Emplace<Transform2D>(e, Transform2D{{0, 0}});
        s.Emplace<Meta>(e).team = 1; // monsters: (1,1) soft-collide
        s.Emplace<Velocity>(e);
    }
    s.Get<Transform2D>(a).pos = {0, 0};
    s.Get<Transform2D>(b).pos = {10, 0};

    const float dt = 1.0f / 60.0f;
    world.Step(dt); // AI（无行为组件不动）→ Separation 读哈希（首帧空）
    world.Step(dt); // 第二帧哈希已有数据 → 分离力生效
    Vec2 va = s.Get<Velocity>(a).v, vb = s.Get<Velocity>(b).v;
    Expect(va.x < 0.0f && vb.x > 0.0f, "separation pushes apart on x");
    ExpectNear(va.x, -vb.x, 1e-4f, "separation symmetric");

    // 不同队（无 soft-collide 关系）不分离
    s.Get<Meta>(b).team = 2;
    s.Get<Velocity>(a).v = {};
    s.Get<Velocity>(b).v = {};
    world.Step(dt);
    world.Step(dt);
    Expect(s.Get<Velocity>(a).v == Vec2::Zero(), "non-softcollide no force");

    // E2（2026-11-27 容量批）：maxNeighbors=0 = 整系统早退（文档“关闭分离力”
    // 语义；原实现仍逐实体跑空间查询，50k 实测 6.8ms 纯查询）
    SeparationSystem* sep = world.Separation();
    Expect(sep != nullptr, "separation system installed");
    if (sep) {
        sep->maxNeighbors = 0;
        s.Get<Meta>(b).team = 1; // 恢复 soft-collide 对，确保不是关系原因
        s.Get<Velocity>(a).v = {};
        s.Get<Velocity>(b).v = {};
        world.Step(dt);
        world.Step(dt);
        Expect(s.Get<Velocity>(a).v == Vec2::Zero() &&
                   s.Get<Velocity>(b).v == Vec2::Zero(),
               "maxNeighbors=0 disables separation (true early-out)");
        sep->maxNeighbors = 10;
    }
}

void TestSwarmSeparationCoarse() {
    using namespace lemon::ecs;
    WorldDesc d;
    d.threadCount = 1;
    World world(d);
    world.InstallDefaultSystems();
    Scene& s = world.CreateScene("swarm-sep");
    world.SetActiveScene(&s);

    auto make = [&](Vec2 pos, uint32_t team) {
        Entity e = s.Create();
        s.Emplace<Transform2D>(e, Transform2D{pos});
        s.Emplace<Velocity>(e);
        s.Emplace<Meta>(e).team = team;
        s.Emplace<SwarmAgent>(e); // target 空 → SwarmSystem 早退，不覆盖 Velocity
        return e;
    };
    Entity left = make({0, 0}, 1);
    Entity mid = make({10, 0}, 1);
    Entity right = make({20, 0}, 1);
    Entity far = make({1000, 0}, 1);

    const float dt = 1.0f / 60.0f;
    world.Step(dt); // 粗分离不读空间哈希 → 首帧即生效
    const float vl = s.Get<Velocity>(left).v.x;
    const float vr = s.Get<Velocity>(right).v.x;
    Expect(vl < 0.0f && vr > 0.0f, "coarse swarm separation pushes outward");
    ExpectNear(vl, -vr, 1e-6f, "coarse swarm separation symmetric");
    Expect(s.Get<Velocity>(mid).v == Vec2::Zero(), "coarse swarm centroid-balanced middle stays");
    Expect(s.Get<Velocity>(far).v == Vec2::Zero(), "coarse swarm far cell no force");

    // 确定性：同位置重跑，力逐位相同（串行统计 + 固定格序）
    s.Get<Velocity>(left).v = {};
    s.Get<Velocity>(right).v = {};
    s.Get<Velocity>(mid).v = {};
    s.Get<Transform2D>(left).pos = {0, 0};
    s.Get<Transform2D>(mid).pos = {10, 0};
    s.Get<Transform2D>(right).pos = {20, 0};
    world.Step(dt);
    Expect(s.Get<Velocity>(left).v.x == vl && s.Get<Velocity>(right).v.x == vr,
           "coarse swarm separation deterministic");

    // 多队混场：粗分离整体回退 boids（团队 1/2 非 soft-collide = 不互推）
    World w2;
    w2.InstallDefaultSystems();
    Scene& s2 = w2.CreateScene("swarm-mixed");
    w2.SetActiveScene(&s2);
    auto make2 = [&](Vec2 pos, uint32_t team) {
        Entity e = s2.Create();
        s2.Emplace<Transform2D>(e, Transform2D{pos});
        s2.Emplace<Velocity>(e);
        s2.Emplace<Meta>(e).team = team;
        s2.Emplace<SwarmAgent>(e);
        return e;
    };
    Entity a = make2({0, 0}, 1);
    Entity b = make2({10, 0}, 2);
    w2.Step(dt);
    w2.Step(dt);
    Expect(s2.Get<Velocity>(a).v == Vec2::Zero() &&
               s2.Get<Velocity>(b).v == Vec2::Zero(),
           "mixed swarm teams fall back to boids (no cross-team force)");
}

void TestSwarmSystem() {
    using namespace lemon::ecs;
    WorldDesc d;
    d.threadCount = 1;
    World world(d);
    world.InstallDefaultSystems();
    Scene& s = world.CreateScene("swarm");
    world.SetActiveScene(&s);

    Entity target = s.Create();
    s.Emplace<Transform2D>(target, Transform2D{{100, 0}});
    s.Emplace<Health>(target, Health{100.0f, 100.0f, 0.0f, 0.1f});

    auto make = [&](Vec2 pos) {
        Entity e = s.Create();
        s.Emplace<Transform2D>(e, Transform2D{pos});
        s.Emplace<Velocity>(e);
        s.Emplace<Health>(e, Health{40.0f, 40.0f, 0.0f, 0.1f});
        s.Emplace<Meta>(e);
        s.Emplace<Animator2D>(e);
        s.Emplace<SpriteRenderer>(e);
        SwarmAgent a;
        a.speed = 62.0f; a.attackRange = 26.0f;
        a.attackDamage = 5.0f; a.attackInterval = 1.0f;
        a.walkClip = 11; a.attackClip = 12; a.target = target;
        s.Emplace<SwarmAgent>(e, a);
        return e;
    };
    Entity far = make({0, 0});
    Entity near = make({90, 0});
    Entity right = make({110, 0});

    const float dt = 1.0f / 60.0f;
    world.Step(dt);
    Expect(s.Get<Velocity>(far).v.x > 0.0f, "swarm far chases target");
    Expect(s.Get<Velocity>(near).v == Vec2::Zero(), "swarm near stops");
    Expect(s.Get<Animator2D>(far).clipId == 11, "swarm far uses walk clip");
    Expect(s.Get<Animator2D>(near).clipId == 12, "swarm near uses attack clip");
    Expect(s.Get<Animator2D>(near).loop == 0, "swarm attack clip once");
    Expect((s.Get<SpriteRenderer>(right).flags & kSrFlipX) != 0, "swarm right flips");
    ExpectNear(s.Get<Health>(target).cur, 100.0f - 2.0f * 5.0f * dt, 1e-4f,
               "swarm melee damage aggregated (2 in range)");

    for (int i = 0; i < 59; i++) world.Step(dt);
    ExpectNear(s.Get<Health>(target).cur, 90.0f, 0.06f,
               "swarm 60-tick damage = 2 * 5 (far still out of range)");

    // 无 SwarmAgent 场：系统空池零成本（profile runs 仍增长 = 系统在跑）
    World w2;
    w2.InstallDefaultSystems();
    Scene& s2 = w2.CreateScene("swarm-empty");
    w2.SetActiveScene(&s2);
    w2.Step(dt);
    const SystemProfile* sp = w2.Pipeline().FindProfile("Swarm");
    Expect(sp && sp->runs == w2.TickIndex(), "Swarm runs on empty pool");
}

// 数组段保真 + RT 字段不入档（SceneArchive 修复回归）

void TestArchiveArraySegAndRuntimeFields() {
    World world;
    Scene& src = world.CreateScene("seg");

    Entity e = src.Create();
    src.Emplace<Transform2D>(e, Transform2D{{3, 4}});
    StatusEffects& st = src.Emplace<StatusEffects>(e);
    st.active[0] = StatusInst{11, 2, 4.5f, 0xABCDu};
    st.active[1] = StatusInst{12, 1, 0.25f, 0x1234u};
    st.count = 2;
    Inventory& inv = src.Emplace<Inventory>(e);
    inv.items[0] = ItemStack{101, 3};
    inv.items[1] = ItemStack{102, 8};
    inv.items[2] = ItemStack{103, 1};
    inv.count = 3;
    inv.gold = 777;
    Equipment& eq = src.Emplace<Equipment>(e);
    eq.relicIds[0] = 7;
    eq.relicIds[1] = 8;
    eq.relicIds[2] = 9;

    // RT 字段（修复：此前漏标被误序列化）
    src.Emplace<Health>(e, Health{.max = 200.0f,
                                  .cur = 150.0f,
                                  .iFrames = 0.5f,
                                  .iframeWindow = 0.35f}); // iFrames RT；iframeWindow 落档
    Entity sp = src.Create();
    src.Emplace<Transform2D>(sp, Transform2D{{0, 0}});
    Spawner& spo = src.Emplace<Spawner>(sp);
    spo.cooldown = 0.42f; // RT

    // Projectile：配置字段落档 roundtrip；命中记忆/计数 RT 不入档（M5 批⓪ T2）
    Entity pe = src.Create();
    src.Emplace<Transform2D>(pe, Transform2D{{2, 2}});
    Projectile& pp = src.Emplace<Projectile>(pe);
    pp.hitRadius = 9.0f;
    pp.knockback = 120.0f;
    pp.pierce = 2;
    pp.hits = 3; // RT
    pp.hitMemory[0] = 0x1234u; // RT

    // Collectible：磁吸三参数落档；state/target RT 不入档（M5 批① T1）
    Entity ce = src.Create();
    src.Emplace<Transform2D>(ce, Transform2D{{6, 6}});
    Collectible& cc = src.Emplace<Collectible>(ce);
    cc.kind = 2;
    cc.magnetRadius = 64.0f;
    cc.magnetSpeed = 400.0f;
    cc.value = 3.5f;
    cc.state = 1; // RT
    cc.target = Entity{1}; // RT（非空以验读档回落）

    std::string text = SceneArchive::Save(src);
    Expect(text.find("\"iFrames\"") == std::string::npos, "iFrames not serialized");
    Expect(text.find("\"iframeWindow\"") != std::string::npos,
           "iframeWindow serialized (config field)");
    Expect(text.find("\"cooldown\"") == std::string::npos, "spawner cooldown not serialized");
    Expect(text.find("\"hitRadius\"") != std::string::npos,
           "projectile hitRadius serialized (config)");
    Expect(text.find("\"hitMemory0\"") == std::string::npos, "hit memory not serialized (runtime)");
    Expect(text.find("\"magnetSpeed\"") != std::string::npos,
           "collectible magnetSpeed serialized (config)");
    Expect(text.find("\"state\"") == std::string::npos,
           "collectible state not serialized (runtime)");
    Expect(text.find("\"target\"") == std::string::npos,
           "collectible target not serialized (runtime)");

    World w2;
    Scene& dst = w2.CreateScene("seg2");
    Expect(SceneArchive::Load(dst, text), "seg scene load");
    Expect(dst.AliveCount() == 4, "seg entity count");

    bool found = false;
    dst.View<StatusEffects>().each([&](auto, StatusEffects& s2) {
        found = true;
        Expect(s2.count == 2, "status count roundtrip");
        Expect(s2.active[0].id == 11 && s2.active[0].stacks == 2 &&
                   s2.active[0].source == 0xABCDu && ExpectNear0(s2.active[0].remain, 4.5f),
               "status[0] roundtrip");
        Expect(s2.active[1].id == 12 && s2.active[1].source == 0x1234u, "status[1] roundtrip");
    });
    Expect(found, "status entity located");
    dst.View<Inventory>().each([&](auto, Inventory& i2) {
        Expect(i2.count == 3, "inventory count roundtrip");
        Expect(i2.items[0].itemId == 101 && i2.items[0].count == 3, "item[0] roundtrip");
        Expect(i2.items[2].itemId == 103 && i2.items[2].count == 1, "item[2] roundtrip");
        Expect(i2.gold == 777, "gold roundtrip");
    });
    dst.View<Equipment>().each([&](auto, Equipment& e2) {
        Expect(e2.relicIds[0] == 7 && e2.relicIds[1] == 8 && e2.relicIds[2] == 9,
               "relicIds[0..2] roundtrip");
    });
    // RT 字段读档后回落默认值；配置字段 roundtrip
    dst.View<Spawner>().each(
        [&](auto, Spawner& s2) { Expect(s2.cooldown == 0.0f, "cooldown reset (runtime)"); });
    bool sawHealth = false;
    dst.View<Health>().each([&](auto, Health& h2) {
        sawHealth = true;
        Expect(h2.iFrames == 0.0f, "iFrames reset (runtime)");
        Expect(ExpectNear0(h2.iframeWindow, 0.35f), "iframeWindow roundtrip");
    });
    Expect(sawHealth, "health entity located after load");
    bool sawProj = false;
    dst.View<Projectile>().each([&](auto, Projectile& p2) {
        sawProj = true;
        Expect(ExpectNear0(p2.hitRadius, 9.0f), "hitRadius roundtrip");
        Expect(ExpectNear0(p2.knockback, 120.0f), "knockback roundtrip");
        Expect(p2.pierce == 2, "pierce roundtrip");
        Expect(p2.hits == 0 && p2.hitMemory[0] == 0, "runtime fields reset");
    });
    Expect(sawProj, "projectile entity located after load");
    bool sawCol = false;
    dst.View<Collectible>().each([&](auto, Collectible& c2) {
        sawCol = true;
        Expect(c2.kind == 2, "collectible kind roundtrip");
        Expect(ExpectNear0(c2.magnetRadius, 64.0f), "magnetRadius roundtrip");
        Expect(ExpectNear0(c2.magnetSpeed, 400.0f), "magnetSpeed roundtrip");
        Expect(ExpectNear0(c2.value, 3.5f), "value roundtrip");
        Expect(c2.state == 0 && c2.target.IsNull(), "collectible runtime fields reset");
    });
    Expect(sawCol, "collectible entity located after load");
}

// 恶意/畸形 .scene 不抛穿加载器（json 异常降级修复回归）

void TestArchiveMalformedTolerance() {
    World w;
    Scene& s = w.CreateScene("bad");
    // 字段类型错（pos 是字符串）
    Expect(SceneArchive::Load(s, R"({"schemaVersion":1,"entities":[)"
                                 R"({"components":{"Transform2D":{"pos":"oops","rot":0}}}]})"),
           "type-mismatched field tolerated");
    bool sawDefaultTf = false;
    s.View<Transform2D>().each([&](auto, Transform2D& tf) {
        sawDefaultTf = true;
        Expect(tf.pos == Vec2::Zero(), "bad field left at default");
        Expect(tf.rot == 0.0f, "sibling field still read");
    });
    Expect(sawDefaultTf, "entity created despite bad field");
    // entities 非数组
    Expect(!SceneArchive::Load(s, R"({"schemaVersion":1,"entities":5})"),
           "non-array entities rejected");
    // components 非对象
    Expect(SceneArchive::Load(s, R"({"schemaVersion":1,"entities":[)"
                                 R"({"components":17}]})"),
           "non-object components tolerated");
    // 数组段类型坏（items 非数组）→ 不崩，count 保持 0
    Expect(SceneArchive::Load(s, R"({"schemaVersion":1,"entities":[)"
                                 R"({"components":{"Inventory":{"gold":9,"items":"x"}}}]})"),
           "bad array seg tolerated");
    bool sawInv = false;
    s.View<Inventory>().each([&](auto, Inventory& inv) {
        sawInv = true;
        Expect(inv.count == 0, "bad items leaves count 0");
        Expect(inv.gold == 9, "sibling scalar still read");
    });
    Expect(sawInv, "inventory present after bad seg");
}

// 越界 team/layer 实体静默不命中（PassFilter 判断反转修复回归）

void TestSpatialHashRangeClamp() {
    World world;
    Scene& s = world.CreateScene("range");
    Entity bad = s.Create();
    s.Emplace<Transform2D>(bad, Transform2D{{0, 0}});
    s.Emplace<Meta>(bad).team = 40; // 越界（位索引域 [0,32)）
    Entity badLayer = s.Create();
    s.Emplace<Transform2D>(badLayer, Transform2D{{10, 0}});
    s.Emplace<Meta>(badLayer).layer = 20;

    SpatialHash hash;
    hash.Configure(64.0f);
    hash.Rebuild(s);
    int hits = 0;
    auto overlapCb6 = [&](Entity, const Transform2D&) {
        ++hits;
        return true;
    };
    hash.OverlapCircle(s, {0, 0}, 100.0f, QueryFilter{}, 0.0f, overlapCb6);
    Expect(hits == 0, "out-of-range team/layer never hit");
}

// 查询侧两级加速（2026-09-24 方案 A）：Item 内联 team/layer 位 + cell 级 team
// 位图整格早退——语义零漂移的机制证明（无 Meta 恒放行 / 越界恒不命中 / 掩码
// 命中集合与回调序 = 默认过滤 + 回调内手过滤逐项一致）

// M8.5 #8：坐标幅值越 int32 cell 域——L11 只查 isfinite 不够（有限但
// |coord·invCell_| ≥ 2^31 的 float→int 是 UB，主流 ABI 饱和 INT32_MIN：
// ±大坐标实体折进同一垃圾 cell 互报命中；查询循环跨度可达 2^31 次）。
// 钳位后：Rebuild 剪除超幅实体（与 team/layer 越界同档坏数据防线）、
// 超幅查询空结果快速返回、界内语义零漂移
void TestSpatialHashMagnitudeClamp() {
    World world;
    Scene& s = world.CreateScene("magnitude");
    Entity huge1 = s.Create();
    s.Emplace<Transform2D>(huge1, Transform2D{{1e12f, 0.0f}});
    Entity huge2 = s.Create();
    s.Emplace<Transform2D>(huge2, Transform2D{{-1e12f, 0.0f}});
    Entity ok = s.Create();
    s.Emplace<Transform2D>(ok, Transform2D{{5.0f, 5.0f}});

    SpatialHash hash;
    hash.Configure(64.0f);
    hash.Rebuild(s);
    Expect(hash.ItemCount() == 1, "magnitude-out-of-range entities dropped at rebuild");

    // 修复前此查询在 UB 折叠下可把 huge1/huge2 报成互命中，且格循环
    // 跨度 2^31（x0 溢出 INT32_MIN）——现在即时返回空
    int hits = 0;
    auto magnitudeCb = [&](Entity, const Transform2D&) {
        ++hits;
        return true;
    };
    hash.OverlapCircle(s, {-1e11f, 0.0f}, 1e11f, QueryFilter{}, 0.0f, magnitudeCb);
    Expect(hits == 0, "huge-radius query: empty result, no UB fold / 2^31 span");
    hash.OverlapBox(s, Rect{{-1e12f, -1e12f}, {1e12f, 1e12f}}, QueryFilter{}, 0.0f,
                    magnitudeCb);
    Expect(hits == 0, "huge-box query: empty result");
    // 界内查询不受扰（钳域 ±(1<<20) 格 = 64px cell 下 ±6.7e7px）
    hash.OverlapCircle(s, {0.0f, 0.0f}, 64.0f, QueryFilter{}, 0.0f, magnitudeCb);
    Expect(hits == 1, "in-range query unaffected by clamp");

    // R-b4 另一半：两有限大值 reach 相加溢出 inf → 空结果（不进循环）
    hash.OverlapCircle(s, {0.0f, 0.0f}, 3e38f, QueryFilter{}, 3e38f, magnitudeCb);
    Expect(hits == 1, "inf-overflow reach: empty result, in-range hits unchanged");
}

void TestSpatialHashQueryFastPath() {
    World world;
    Scene& s = world.CreateScene("fastpath");

    // 混合布置（同格 (0..30)² 内）：team1 ×2 / team2 ×1 / 无 Meta ×1 / 越界 ×1；
    // 远处格 (500,0)：纯 team1 群 ×3（整格早退靶）
    Entity t1a = s.Create(), t1b = s.Create(), t2 = s.Create(), noMeta = s.Create(),
           bad = s.Create();
    for (Entity e : {t1a, t1b, t2, noMeta, bad})
        s.Emplace<Transform2D>(e, Transform2D{{10.0f, 10.0f}});
    s.Emplace<Meta>(t1a).team = 1;
    s.Emplace<Meta>(t1b).team = 1;
    s.Emplace<Meta>(t2).team = 2;
    s.Emplace<Meta>(bad).team = 40;
    Entity farEnt[3];
    for (int i = 0; i < 3; ++i) {
        farEnt[i] = s.Create();
        s.Emplace<Transform2D>(farEnt[i], Transform2D{{500.0f + (float)i, 0.0f}});
        s.Emplace<Meta>(farEnt[i]).team = 1;
    }

    SpatialHash hash;
    hash.Configure(64.0f);
    hash.Rebuild(s);

    // ① 无 Meta 实体恒放行（默认过滤命中近格全部 4 个有效实体）
    {
        int hits = 0;
        auto overlapCb7 = [&](Entity, const Transform2D&) {
            ++hits;
            return true;
        };
        hash.OverlapCircle(s, {0, 0}, 64.0f, QueryFilter{}, 0.0f, overlapCb7);
        Expect(hits == 4, "noMeta passes default filter");
    }
    // ② teamMask 查询：同格无 Meta 实体不被掩码误杀、不被整格早退漏掉
    {
        int hits = 0;
        bool sawNoMeta = false;
        QueryFilter f;
        f.teamMask = 1u << 2; // 只要 team2
        auto overlapCb8 = [&](Entity e, const Transform2D&) {
            ++hits;
            sawNoMeta |= (e == noMeta);
            return true;
        };
        hash.OverlapCircle(s, {0, 0}, 64.0f, f, 0.0f, overlapCb8);
        Expect(hits == 2 && sawNoMeta, "team2 + noMeta (hasNoMeta 钉住整格)");
    }
    // ③ 纯 team1 远格 + teamMask=team2 → 整格早退零命中
    {
        int hits = 0;
        QueryFilter f;
        f.teamMask = 1u << 2;
        auto overlapCb9 = [&](Entity, const Transform2D&) {
            ++hits;
            return true;
        };
        hash.OverlapCircle(s, {500.0f, 0.0f}, 64.0f, f, 0.0f, overlapCb9);
        Expect(hits == 0, "pure-team1 cell skipped for team2 mask");
    }
    // ④ layerMask 过滤走内联位（t2 的 Meta 在布置段已建——此处 Get 即可；
    // 重复 Emplace 在 Debug 撞 EnTT "Slot not available"、Release 静默重复入池）
    {
        s.Get<Meta>(t2).layer = 3;
        hash.Rebuild(s);
        int hits = 0;
        QueryFilter f;
        f.layerMask = 1u << 3;
        auto overlapCb10 = [&](Entity e, const Transform2D&) {
            ++hits;
            return e == t2 || e == noMeta; // 命中只允许 t2 与无 Meta 实体
        };
        hash.OverlapCircle(s, {0, 0}, 64.0f, f, 0.0f, overlapCb10);
        Expect(hits == 2, "layer mask via inline bits");
        s.Get<Meta>(t2).layer = 0;
        hash.Rebuild(s);
    }
    // ⑤ 差分等价：掩码查询命中序 ≡ 默认查询 + 回调内手过滤（含跨格排序）
    {
        for (uint32_t mask = 1; mask < 8; ++mask) {
            std::vector<uint64_t> masked, manual;
            QueryFilter f;
            f.teamMask = mask;
            auto overlapCb11 = [&](Entity e, const Transform2D&) {
                masked.push_back(e.id);
                return true;
            };
            hash.OverlapCircle(s, {0, 0}, 600.0f, f, 0.0f, overlapCb11);
            auto overlapCb12 = [&](Entity e, const Transform2D&) {
                if (const Meta* m = s.TryGet<Meta>(e)) {
                    if (m->team >= 32 || !(mask & (1u << m->team)))
                        return true; // 旧 PassFilter 语义（越界恒不命中）
                }
                manual.push_back(e.id);
                return true;
            };
            hash.OverlapCircle(s, {0, 0}, 600.0f, QueryFilter{}, 0.0f, overlapCb12);
            Expect(masked == manual, "mask query == manual filter (order included)");
        }
    }
    // ⑥ HostileMask（TeamTable 行掩码）
    {
        TeamTable t = TeamTable::Default();
        Expect(t.HostileMask(0) == (1u << 1), "player hostile to monsters only");
        Expect(t.HostileMask(1) == ((1u << 0) | (1u << 3)), "monsters hostile to player + bullets");
        Expect(t.HostileMask(31) == 0, "unconfigured team = empty mask");
        Expect(t.HostileMask(40) == 0, "out-of-range team = empty mask");
    }
}

// TargetBoard 网格最近邻等价性钉板（2026-09-26）：随机布点下网格路径（≥kMinList
// 走 CSR 桶 + 位图环搜）与线性参考（旧实现语义）逐查询一致——网格化/后续并行化
// 改动的正确性由"金回放实证"升级为单测钉板。等距平局是文档化语义差异（网格 =
// 环扫序先见者 vs 线性 = 池序靠前者，Systems.h 注释）；随机浮点布点下精确等距
// 概率为零，若出现（布点退化）按失败报而非静默跳过。边界一并钉格：未声明队恒
// Null、空程无候选 Null、排除自身、无 Meta 实体不入板。

void TestTargetBoardGridEquivalence() {
    World world;
    Scene& s = world.CreateScene("board");

    // 确定性布点（本地 LCG，零依赖；续战同源可复现）
    uint64_t seed = 0x9E3779B97F4A7C15ull;
    auto rand01 = [&seed]() {
        seed = seed * 6364136223846793005ull + 1442695040888963407ull;
        return ((seed >> 33) & 0xFFFFFF) / (float)0x1000000;
    };
    auto randPos = [&rand01]() {
        return Vec2{(rand01() - 0.5f) * 2000.0f, (rand01() - 0.5f) * 2000.0f};
    };

    // 布置：team1 ×200（≥ kMinList=64 → 网格路径）/ team3 ×150 / team0 ×30（未
    // 声明队）/ 无 Meta ×20（不进板）。创建序 = Rebuild 收集序（新场景无销毁）。
    // M8 批⑤：入板资格 = Meta+Transform+Health（战斗实体）——spawn 均补 Health。
    struct Ref {
        Entity e;
        Vec2 pos;
    };
    std::vector<Ref> team1, team3;
    auto spawnTeam = [&](uint32_t team, std::vector<Ref>& into, int n) {
        for (int i = 0; i < n; ++i) {
            Entity e = s.Create();
            Vec2 p = randPos();
            s.Emplace<Transform2D>(e, Transform2D{p});
            s.Emplace<Meta>(e).team = team;
            s.Emplace<Health>(e);
            into.push_back({e, p});
        }
    };
    spawnTeam(1, team1, 200);
    spawnTeam(3, team3, 150);
    for (int i = 0; i < 30; ++i) {
        Entity e = s.Create();
        s.Emplace<Transform2D>(e, Transform2D{randPos()});
        s.Emplace<Meta>(e).team = 0;
        s.Emplace<Health>(e); // 未声明队仍收集（M8 批⑤ 资格口径同款）
    }
    for (int i = 0; i < 20; ++i) {
        Entity e = s.Create();
        s.Emplace<Transform2D>(e, Transform2D{randPos()}); // 无 Meta：不入板
    }

    TargetBoard board;
    board.DeclareTeams({1u, 3u});
    board.Rebuild(s, false);

    // 线性参考（旧实现语义：严格小于 = 等距保池序靠前者；tie 位 = 存在等距并列）
    struct LinResult {
        Entity e;
        float d2;
        bool tied;
    };
    auto linearNearest = [](const std::vector<Ref>& list, Vec2 from, float range, Entity exclude) {
        LinResult r{Entity::Null(), range * range, false};
        float best = r.d2;
        Entity bestE = Entity::Null();
        for (const Ref& ref : list) {
            if (ref.e == exclude) continue;
            float d2 = LengthSq(ref.pos - from);
            if (d2 < best) {
                best = d2;
                bestE = ref.e;
                r.tied = false;
            } else if (d2 == best && bestE != Entity::Null()) {
                r.tied = true; // 精确等距并列（随机浮点下不应发生）
            }
        }
        r.e = bestE;
        r.d2 = best;
        return r;
    };

    // 查询矩阵：400 随机点 × 4 档半径 × 排除自身/无排除，双队对拍
    int checked = 0, tied = 0;
    const float ranges[] = {40.0f, 180.0f, 600.0f, 2500.0f};
    for (int q = 0; q < 400; ++q) {
        Vec2 from = randPos() * 1.2f; // 含板外查询点
        for (float range : ranges) {
            for (int excl = 0; excl < 2; ++excl) {
                Entity exclude = excl ? team1[(q * 7) % team1.size()].e : Entity::Null();
                LinResult want = linearNearest(team1, from, range, exclude);
                Entity got = board.Nearest(1u, from, range, exclude);
                if (want.tied) {
                    ++tied;
                    continue; // 语义差异域：见函数头注释
                }
                Expect(got == want.e, "team1 grid nearest == linear reference");
                ++checked;

                LinResult want3 = linearNearest(team3, from, range, Entity::Null());
                Entity got3 = board.Nearest(3u, from, range, Entity::Null());
                if (!want3.tied) {
                    Expect(got3 == want3.e, "team3 grid nearest == linear reference");
                    ++checked;
                }
            }
        }
    }
    // 边界：未声明队恒 Null；远离布点域的短程 = Null
    Expect(board.Nearest(0u, {0.0f, 0.0f}, 5000.0f, Entity::Null()).IsNull(),
           "undeclared team always null");
    Expect(board.Nearest(1u, {9000.0f, 9000.0f}, 100.0f, Entity::Null()).IsNull(),
           "empty range null");
    Expect(checked >= 3000, "query matrix coverage");
    Expect(tied == 0, "random floats must not produce exact ties");
}

// TargetBoard 坏坐标防御（review 2026-10-02 #19）：NaN/极端坐标（脚本写
// Transform、手改场景档可达）不得把进程炸掉——原实现 NaN 的 float→int 是 UB、
// 1e9×1e9 两簇要分配 >百 TB 占位位图 = bad_alloc terminate。修复后：NaN 剪除、
// 跨度弃格降级线性，Nearest 仍正确返回最近正常目标。

void TestTargetBoardBadCoordDefense() {
    World world;
    Scene& s = world.CreateScene("board-bad");
    auto spawn = [&s](uint32_t team, Vec2 pos) {
        Entity e = s.Create();
        s.Emplace<Transform2D>(e, Transform2D{pos});
        s.Emplace<Meta>(e).team = team;
        s.Emplace<Health>(e); // M8 批⑤：入板资格 = 有 Health
        return e;
    };
    // 100 正常点（≥ kMinList=64 触发网格路径）+ NaN / ±Inf / 1e9 三簇毒点
    Entity near0 = spawn(1, {10.0f, 0.0f});
    for (int i = 0; i < 99; ++i) spawn(1, {(float)(100 + i * 8), 0.0f});
    spawn(1, {std::numeric_limits<float>::quiet_NaN(), 0.0f});
    spawn(1, {0.0f, std::numeric_limits<float>::infinity()});
    spawn(1, {1e9f, 1e9f});
    spawn(1, {-1e9f, -1e9f});
    TargetBoard board;
    board.DeclareTeams({1u});
    board.Rebuild(s, false); // 修复前：此处 bad_alloc / UB
    Expect(board.Nearest(1u, {0.0f, 0.0f}, 500.0f, Entity::Null()) == near0,
           "bad-coord board still finds nearest sane target");
    Expect(
        board.Nearest(1u, {std::numeric_limits<float>::quiet_NaN(), 0.0f}, 500.0f, Entity::Null())
            .IsNull(),
        "NaN query point returns null safely");
}

// 坏 range 防御（M8.5 review 高②）：inf/NaN/平方溢出级大 range 使 Grid::Nearest
// 环搜两终止条件恒假 → r 无限递增挂死整帧（手改场景档 1e999 经裸 get<float> 直达
// Chase.aggroRange/Shooter.range）。修复 = 入口拒收非有限/非正 + 大有限值钳到网格
// bbox 对角线。挂死形态由 ctest 超时兜底，此处钉行为面。
void TestTargetBoardBadRangeDefense() {
    World world;
    Scene& s = world.CreateScene("board-badrange");
    auto spawn = [&s](uint32_t team, Vec2 pos) {
        Entity e = s.Create();
        s.Emplace<Transform2D>(e, Transform2D{pos});
        s.Emplace<Meta>(e).team = team;
        s.Emplace<Health>(e); // M8 批⑤：入板资格 = 有 Health
        return e;
    };
    // 100 正常点（≥ kMinList=64 触发网格环搜路径）
    Entity near0 = spawn(1, {10.0f, 0.0f});
    for (int i = 0; i < 99; ++i) spawn(1, {(float)(100 + i * 8), 0.0f});
    TargetBoard board;
    board.DeclareTeams({1u});
    board.Rebuild(s, false);
    const auto inf = std::numeric_limits<float>::infinity();
    const auto nan = std::numeric_limits<float>::quiet_NaN();
    Expect(board.Nearest(1u, {0.0f, 0.0f}, inf, Entity::Null()).IsNull(),
           "inf range rejected: no hang, no target");
    Expect(board.Nearest(1u, {0.0f, 0.0f}, nan, Entity::Null()).IsNull(),
           "NaN range rejected: no hang, no target");
    Expect(board.Nearest(1u, {0.0f, 0.0f}, 0.0f, Entity::Null()).IsNull(),
           "zero range = no target (与旧行为一致，短路不建环)");
    Expect(board.Nearest(1u, {0.0f, 0.0f}, 1e30f, Entity::Null()) == near0,
           "huge finite range clamped to grid diag, nearest still found (no hang)");
    Expect(board.Nearest(1u, {0.0f, 0.0f}, 500.0f, Entity::Null()) == near0,
           "normal range unaffected");
}

// TargetBoard 并行 Rebuild 同构钉板（2026-09-26 并行化批）：大场（≥kParallelMin）
// 下并行收集/归并/逐队建桶与串行路径逐位一致——list 内容（序+值）强比较 +
// NearestAny/Nearest 行为对拍。平局布点（同 cell ±8px 等距对）专钉"收集序 = view
// 序"：等距平局语义 = 序先见者，序乱即翻结果。掺销毁+重建（entt swap_only 池回收
// → view 序与创建序分叉），避免只测到"新场景顺序退化"。

void TestTargetBoardParallelRebuildIsomorphic() {
    World world; // 默认多线程 JobSystem
    Scene& s = world.CreateScene("board-par");

    auto spawn = [&s](uint32_t team, Vec2 pos) {
        Entity e = s.Create();
        s.Emplace<Transform2D>(e, Transform2D{pos});
        s.Emplace<Meta>(e).team = team;
        s.Emplace<Health>(e); // M8 批⑤：入板资格 = 有 Health
        return e;
    };

    // team1 ×4200 成对平局布点（±8px 同 cell 32px 内）；team3 ×4200 平移域同款；
    // team0 ×300（未声明队）；无 Meta ×100（不入板）。总 8700 ≥ kParallelMin。
    for (int i = 0; i < 4200; i += 2) {
        const int gx = (i / 2) % 70, gy = (i / 2) / 70;
        const Vec2 c{(float)(gx * 32 + 16), (float)(gy * 32 + 16)};
        spawn(1u, c + Vec2{-8.0f, 0.0f});
        spawn(1u, c + Vec2{8.0f, 0.0f});
        const Vec2 c3{(float)(gx * 32 + 16 + 5000), (float)(gy * 32 + 16)};
        spawn(3u, c3 + Vec2{-8.0f, 0.0f});
        spawn(3u, c3 + Vec2{8.0f, 0.0f});
    }
    for (int i = 0; i < 300; ++i) spawn(0u, Vec2{(float)(i * 17), (float)(i * 13 - 900)});
    for (int i = 0; i < 100; ++i) {
        Entity e = s.Create();
        s.Emplace<Transform2D>(e, Transform2D{Vec2{(float)(i * 31 - 950), (float)(i * 7)}});
    }
    // 销毁散布 + 重建（池 slot 复用 → view 序与创建序分叉）
    {
        // team3 每 10 个销毁 1 个（从场景扫描，避免依赖创建序簿记）
        std::vector<Entity> t3;
        for (auto [ent, meta, tf] : s.View<Meta, Transform2D>().each())
            if (meta.team == 3u) t3.push_back(Scene::FromEntt(ent));
        for (size_t i = 0; i < t3.size(); i += 10) s.Destroy(t3[i]);
    }
    s.CommitDestroys();
    for (int i = 0; i < 50; ++i) // 重建队（复用回收 slot）
        spawn(1u, Vec2{(float)(i * 41 + 8000), (float)(i * 3)});

    TargetBoard serial, par;
    serial.DeclareTeams({1u, 3u});
    par.DeclareTeams({1u, 3u});
    serial.Rebuild(s, /*collectAll=*/true, /*jobs=*/nullptr);
    par.Rebuild(s, true, &world.Jobs());

    // 内容级：list 逐位（序 + 值）强比较
    for (uint32_t team : {1u, 3u}) {
        const auto& a = serial.TeamEntries(team);
        const auto& b = par.TeamEntries(team);
        Expect(a.size() == b.size(), "parallel rebuild list size matches serial");
        bool same = a.size() == b.size();
        for (size_t i = 0; same && i < a.size(); ++i)
            same = a[i].e.id == b[i].e.id && a[i].pos.x == b[i].pos.x && a[i].pos.y == b[i].pos.y;
        Expect(same, "parallel rebuild list bit-identical to serial (view order)");
    }

    // 行为级：平局查询（同 cell 等距对 → 序先见者）+ 随机查询对拍（双队 + 全表）
    for (int i = 0; i < 2100; i += 2) { // 平局点 = 对中心（每对一格，抽一半格）
        const int gx = (i / 2) % 70, gy = (i / 2) / 70;
        const Vec2 c{(float)(gx * 32 + 16), (float)(gy * 32 + 16)};
        const Vec2 c3{c.x + 5000.0f, c.y};
        Expect(serial.Nearest(1u, c, 64.0f, Entity::Null()) ==
                   par.Nearest(1u, c, 64.0f, Entity::Null()),
               "team1 tie-break identical (order-sensitive)");
        Expect(serial.Nearest(3u, c3, 64.0f, Entity::Null()) ==
                   par.Nearest(3u, c3, 64.0f, Entity::Null()),
               "team3 tie-break identical (order-sensitive)");
    }
    uint64_t seed = 0x853C49E6748FEA9Bull;
    auto rand01 = [&seed]() {
        seed = seed * 6364136223846793005ull + 1442695040888963407ull;
        return ((seed >> 33) & 0xFFFFFF) / (float)0x1000000;
    };
    const float ranges[] = {40.0f, 180.0f, 900.0f, 4000.0f};
    for (int q = 0; q < 200; ++q) {
        const Vec2 from{(rand01() - 0.5f) * 11000.0f, (rand01() - 0.5f) * 4000.0f};
        for (float range : ranges) {
            Expect(serial.Nearest(1u, from, range, Entity::Null()) ==
                       par.Nearest(1u, from, range, Entity::Null()),
                   "random nearest team1 identical");
            Expect(serial.NearestAny(from, range, Entity::Null()) ==
                       par.NearestAny(from, range, Entity::Null()),
                   "random nearest-any identical");
        }
    }
}

// 并发 Destroy（Scene::Destroy 数据竞争修复回归；ASan/TSan 下有效放大）

void TestConcurrentDestroy() {
    World world; // 默认多线程 JobSystem
    Scene& s = world.CreateScene("concurrent");
    std::vector<Entity> ents(4000);
    for (Entity& e : ents) e = s.Create();

    auto pforCb0 = [&](uint32_t b, uint32_t e2) {
        for (uint32_t i = b; i < e2; ++i) s.Destroy(ents[i]);
    };
world.Jobs().ParallelFor((uint32_t)ents.size(), 64, pforCb0);
    Expect(s.PendingDestroyCount() == 4000, "all destroys queued");
    s.CommitDestroys();
    Expect(s.AliveCount() == 0, "all destroys committed");
    Expect(s.PendingDestroyCount() == 0, "queue drained");
}

// DestroyQueueTag 语义（Destroy 打标、Commit 随销毁移除）

void TestDestroyQueueTagLifecycle() {
    Scene s("tag");
    Entity e = s.Create();
    s.Emplace<Transform2D>(e, Transform2D{{1, 1}});
    s.Destroy(e);
    Expect(s.Has<DestroyQueueTag>(e), "destroy tags entity");
    Expect(s.Alive(e), "still alive until commit");
    s.CommitDestroys();
    Expect(!s.Alive(e), "committed destroy");
}

// ---- F-03（2026-09-24）：SaveChannel 坏档防线——长度字段先验上限再分配 ----

void TestSaveChannelHardening() {
    using ecs::SaveChannel;

    // 正常 roundtrip（含空值条目）
    SaveChannel ch;
    const uint8_t payload[] = {1, 2, 3, 4, 5};
    Expect(ch.Set("score", payload, sizeof(payload)), "set entry");
    Expect(ch.Set("empty", nullptr, 0), "set empty value");
    const std::vector<uint8_t> bytes = ch.Encode();
    SaveChannel back;
    Expect(back.Decode(bytes.data(), bytes.size()), "roundtrip decode");
    Expect(back.Count() == 2 && back.GetLen("score") == 5, "roundtrip entries");

    auto u16 = [](std::vector<uint8_t>& v, uint16_t x) {
        v.push_back((uint8_t)x);
        v.push_back((uint8_t)(x >> 8));
    };
    auto u32 = [](std::vector<uint8_t>& v, uint32_t x) {
        v.push_back((uint8_t)x);
        v.push_back((uint8_t)(x >> 8));
        v.push_back((uint8_t)(x >> 16));
        v.push_back((uint8_t)(x >> 24));
    };
    auto header = [&](std::vector<uint8_t>& v, uint32_t count) {
        v.insert(v.end(), {'L', 'E', 'M', 'O', 'N', 'S', 'A', 'V'});
        u32(v, 1);
        u32(v, count);
    };

    // 巨额条目数：4 B 头声明 ~4e9 条 → 拒绝（老实现 reserve(count) 直接 bad_alloc）
    {
        std::vector<uint8_t> bad;
        header(bad, 0xFFFFFFFEu);
        SaveChannel s;
        Expect(!s.Decode(bad.data(), bad.size()), "huge entry count rejected");
    }
    // 巨额单值：valLen 声明近 4 GiB 而剩余 0 字节 → 拒绝（老实现 vector(valLen) 先炸）
    {
        std::vector<uint8_t> bad;
        header(bad, 1);
        u16(bad, 1);
        bad.push_back('k');
        u32(bad, 0xFFFFFFF0u);
        SaveChannel s;
        Expect(!s.Decode(bad.data(), bad.size()), "huge valLen rejected");
    }
    // 截断半档拒绝（宁可不载不载错）
    {
        std::vector<uint8_t> bad = bytes;
        bad.resize(bad.size() - 2);
        SaveChannel s;
        Expect(!s.Decode(bad.data(), bad.size()), "truncated archive rejected");
    }
    // 尾随垃圾拒绝（写侧精确落盘，多字节 = 损坏信号）
    {
        std::vector<uint8_t> bad = bytes;
        bad.push_back(0xAA);
        SaveChannel s;
        Expect(!s.Decode(bad.data(), bad.size()), "trailing garbage rejected");
    }
    // 重复 key 拒绝（写侧 map 语义不产生）
    {
        std::vector<uint8_t> bad;
        header(bad, 2);
        u16(bad, 1);
        bad.push_back('k');
        u32(bad, 1);
        bad.push_back('v');
        u16(bad, 1);
        bad.push_back('k');
        u32(bad, 1);
        bad.push_back('w');
        SaveChannel s;
        Expect(!s.Decode(bad.data(), bad.size()), "duplicate key rejected");
    }
    // key 超长拒绝（>255 与 Set 契约一致）
    {
        std::vector<uint8_t> bad;
        header(bad, 1);
        u16(bad, 300);
        bad.insert(bad.end(), 300, 'k');
        u32(bad, 0);
        SaveChannel s;
        Expect(!s.Decode(bad.data(), bad.size()), "oversized key rejected");
    }
}

// ---- F-08.2（2026-09-24）：销毁提交点通知接线——C++ 路径入队的销毁也走
// IScriptBackend::NotifyPendingDestroys（真链路 C# OnDestroy 在 script-tests 对拍）----

void TestDestroyNotifyWiring() {
    struct RecordingBackend final : ecs::IScriptBackend {
        std::vector<uint64_t> notified;
        int structuralCalls = 0;
        void TickBatch(ecs::World&, ecs::Scene&, float) override {}
        void PullPendingEvents(ecs::World&) override {}
        void DispatchEvents(ecs::World&, ecs::Scene&, const ecs::EventPacket*, uint32_t) override {}
        void ApplyStructural(ecs::World&, ecs::Scene&) override { ++structuralCalls; }
        void NotifyPendingDestroys(ecs::World&, ecs::Scene& s) override {
            // 与 ScriptHost 实现同形状：待销毁 ∩ ScriptBox，实体级 notified 去重
            // 恰好一次（空 tag 不进 each() 载荷——entt 3.15 语义，tag 只作过滤器）
            for (auto&& [ent, sb] : s.View<ecs::DestroyQueueTag, scripting::ScriptBox>().each()) {
                if (sb.notified & scripting::kScriptFlagDestroyNotified) continue;
                sb.notified |= scripting::kScriptFlagDestroyNotified;
                notified.push_back(ecs::Scene::FromEntt(ent).id);
            }
        }
    };

    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("notify");
    w.SetActiveScene(&s);
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().ResolveOrder();
    RecordingBackend backend;
    w.SetScriptBackend(&backend);

    Entity scripted = s.Create();
    s.Emplace<scripting::ScriptBox>(scripted);
    Entity plain = s.Create();

    s.Destroy(scripted); // C++ 系统路径（战斗击杀/投射物到期同形状）
    s.Destroy(plain);
    w.Step(1.0f / 60.0f);
    Expect(backend.structuralCalls == 1, "structural applied each step");
    Expect(backend.notified.size() == 1 && backend.notified[0] == scripted.id,
           "queued scripted entity notified once (plain entity skipped)");
    Expect(!s.Alive(scripted) && !s.Alive(plain), "destroys committed after notify");

    w.Step(1.0f / 60.0f);
    Expect(backend.notified.size() == 1, "no duplicate notify on later steps");
}

// World::Step 无活动场景 = 空步不崩

void TestWorldStepWithoutScene() {
    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    w.InstallDefaultSystems();
    w.Step(1.0f / 60.0f);
    Expect(w.TickIndex() == 0, "no-scene step is a no-op");
}

// ---- 实体生命周期：回收槽位版本号 ----

void TestVerifyEntityRecycleAndVersion() {
    Scene s("recycle");
    Entity a = s.Create(), b = s.Create();
    Expect(s.AliveCount() == 2, "recycle: two alive");
    s.Destroy(b);
    s.CommitDestroys();
    Expect(!s.Alive(b), "recycle: destroyed handle invalid");
    Expect(s.Alive(a), "recycle: sibling untouched");
    Expect(s.AliveCount() == 1, "recycle: exact alive count");
    Entity c = s.Create(); // entt 回收：同 index、version+1 → 新句柄 ≠ 旧句柄
    Expect(s.Alive(c), "recycle: new handle valid");
    Expect(c.id != b.id, "recycle: version bumped on reuse");
    Expect(!s.Alive(b), "recycle: stale handle stays invalid");
}

// ---- 存档不含已销毁实体（Each tombstone 过滤端到端回归）----

void TestVerifySaveExcludesDestroyed() {
    World w;
    Scene& s = w.CreateScene("dead");
    Entity keep = s.Create();
    s.Emplace<Transform2D>(keep, Transform2D{{1, 1}});
    Entity kill = s.Create();
    s.Emplace<Transform2D>(kill, Transform2D{{2, 2}});
    s.Destroy(kill);
    s.CommitDestroys();
    std::string text = SceneArchive::Save(s);
    size_t slots = 0;
    for (size_t p = text.find("\"Transform2D\""); p != std::string::npos;
         p = text.find("\"Transform2D\"", p + 1))
        ++slots;
    Expect(slots == 1, "save excludes destroyed entity");
    World w2;
    Scene& dst = w2.CreateScene("dead2");
    Expect(SceneArchive::Load(dst, text), "load after destroy ok");
    Expect(dst.AliveCount() == 1, "reload alive count exact");

    // review 2026-10-02 #10：销毁窗口期（已入队未提交）保存——引擎侧防线。
    // 修复前死实体 + "DestroyQueueTag":{} 一并入档，读档复活成永生僵尸
    // （Load 后永不入队，CommitDestroys 只消费当帧队列）
    World w3;
    Scene& s3 = w3.CreateScene("win");
    Entity keep3 = s3.Create();
    s3.Emplace<Transform2D>(keep3, Transform2D{{3, 3}});
    Entity dying = s3.Create();
    s3.Emplace<Transform2D>(dying, Transform2D{{4, 4}});
    s3.Destroy(dying); // 只入队，不提交（真实事故 = 结构轨 after 快照先于清队）
    std::string text3 = SceneArchive::Save(s3);
    size_t slots3 = 0;
    for (size_t p = text3.find("\"Transform2D\""); p != std::string::npos;
         p = text3.find("\"Transform2D\"", p + 1))
        ++slots3;
    Expect(slots3 == 1, "save excludes queued-destroy entity (window)");
    Expect(text3.find("DestroyQueueTag") == std::string::npos, "save never serializes queue tag");
    World w4;
    Scene& dst4 = w4.CreateScene("win2");
    Expect(SceneArchive::Load(dst4, text3), "load queued-window save ok");
    Expect(dst4.AliveCount() == 1, "queued-window reload has no zombie");
    // 旧档防御：手工构造含 DestroyQueueTag 的档（历史版本写出的形态）拒读标记。
    // 批⑮ #36：tag 必须挂 components 内部——读侧只遍历 ent.at("components")，
    // 原夹具把 tag 放实体级兄弟键 = 守卫根本走不到、断言恒真；对照组断言
    // Transform2D 照常读入 = 证「实体确实被读到、只拒 tag 不拒邻居」
    const std::string legacy = "{\"schemaVersion\":2,\"name\":\"lz\",\"entities\":[{\"components\":"
                               "{\"Transform2D\":{\"pos\":[5,5]},\"DestroyQueueTag\":{}}}]}";
    World w5;
    Scene& dst5 = w5.CreateScene("lz");
    Expect(SceneArchive::Load(dst5, legacy), "legacy tag archive loads");
    Entity first5{};
    dst5.Each([&](Entity e) {
        if (first5.IsNull()) first5 = e;
    });
    Expect(dst5.AliveCount() == 1 && !first5.IsNull() && dst5.Has<Transform2D>(first5) &&
               !dst5.Has<DestroyQueueTag>(first5),
           "legacy tag refused on read (no zombie marker; neighbor kept)");
}

// ---- schema 版本防线 ----

void TestVerifySchemaVersionGuards() {
    World w;
    Scene& s = w.CreateScene("ver");
    Expect(!SceneArchive::Load(s, R"({"schemaVersion":999,"entities":[]})"),
           "future schema rejected");
    // [ISSUE-1 已修复] schemaVersion 类型错（字符串/负数/浮点）不再抛穿 Load，
    // 一律按无效版本拒绝（原 doc.value() 对字符串抛 type_error 抛穿加载器）
    bool threw = false;
    bool loaded = true;
    try {
        loaded = SceneArchive::Load(s, R"({"schemaVersion":"1","entities":[]})");
    } catch (const std::exception&) {
        threw = true;
    }
    Expect(!threw, "issue-1 fixed: string schemaVersion no longer throws");
    Expect(!loaded, "issue-1 fixed: string schemaVersion rejected");
    Expect(!SceneArchive::Load(s, R"({"schemaVersion":-1,"entities":[]})"),
           "issue-1 fixed: negative version rejected");
    Expect(!SceneArchive::Load(s, R"({"schemaVersion":1.5,"entities":[]})"),
           "issue-1 fixed: float version rejected");
}

// ---- [ISSUE-2 已修复] 数组段 count 越容量读档即钳制 ----
// {"StatusEffects":{"count":200}}（无 active 键）→ Load 钳到容量 4，StatSystem
// 按 count 遍历安全（修复前越界读写，ASan 实锤 Systems.cpp:501）

void TestVerifyArrayCountClamped() {
    World w;
    w.InstallDefaultSystems();
    Scene& s = w.CreateScene("cnt");
    w.SetActiveScene(&s);
    Expect(SceneArchive::Load(s, R"({"schemaVersion":1,"entities":[)"
                                 R"({"components":{"StatusEffects":{"count":200}}}]})"),
           "issue-2 fixed: load succeeds");
    bool checked = false;
    s.View<StatusEffects>().each([&](auto, StatusEffects& st) {
        Expect(st.count == 4, "issue-2 fixed: count clamped to capacity");
        checked = true;
    });
    Expect(checked, "issue-2 fixed: component present");
    w.Step(1.0f / 60.0f); // 修复前此步按 count=200 越界遍历
    s.View<StatusEffects>().each([&](auto, StatusEffects& st) {
        Expect(st.count == 0, "issue-2 fixed: zeroed effects expire safely");
    });
}

// ---- 空间查询：盒重叠 + 销毁后陈旧条目（惰性语义）----

void TestVerifyBoxQueryAndStaleEntries() {
    World w;
    Scene& s = w.CreateScene("box");
    for (int i = 0; i < 3; ++i)
        s.Emplace<Transform2D>(s.Create(), Transform2D{{(float)i * 100.0f, 0}});
    SpatialHash h;
    h.Configure(64.0f);
    h.Rebuild(s);
    int hits = 0;
    auto overlapCb1 = [&](Entity, const Transform2D&) {
        ++hits;
        return true;
    };
    h.OverlapBox(s, Rect{Vec2{-10, -10}, Vec2{10, 10}}, QueryFilter{}, 0.0f, overlapCb1);
    Expect(hits == 1, "box: exact hit");
    hits = 0;
    auto overlapCb2 = [&](Entity, const Transform2D&) {
        ++hits;
        return true;
    };
    h.OverlapBox(s, Rect{Vec2{-10, -10}, Vec2{10, 10}}, QueryFilter{}, 100.0f, overlapCb2);
    Expect(hits == 2, "box: probeRadius expands reach");

    // 销毁后、重建前：valid() 过滤保命中正确；条目留在 items 里（惰性）
    Entity victim;
    int idx = 0;
    s.Each([&](Entity e) {
        if (idx++ == 1) victim = e;
    });
    Expect(!victim.IsNull(), "stale: entity located");
    s.Destroy(victim);
    s.CommitDestroys();
    hits = 0;
    auto overlapCb13 = [&](Entity, const Transform2D&) {
        ++hits;
        return true;
    };
    h.OverlapCircle(s, {100, 0}, 10.0f, QueryFilter{}, 0.0f, overlapCb13);
    Expect(hits == 0, "stale: destroyed entity never reported");
    Expect(h.ItemCount() == 3, "stale: entry lingers until rebuild");
    h.Rebuild(s);
    Expect(h.ItemCount() == 2, "stale: rebuild purges");
}

// ---- Raycast：命中/截距/背面/退化方向 ----

// M8.5 #53：RtUiChannel::At 越界钳（与 SceneRecordAt 同款自校验口径；
// kMaxSlots 常量化消 slots_[8]/>=8 双处硬编码失同步面）
void TestRtUiChannelAtClamp() {
    RtUiChannel rt;
    Expect(rt.Count() == 0, "rtui: empty channel");
    Expect(rt.At(0).key[0] == '\0' && rt.At(999).key[0] == '\0',
           "rtui: At out-of-range clamps to empty first slot (no OOB read)");
    Expect(rt.Set("hp", "100", 0.5f) && rt.Set("mp", "50", -1.0f), "rtui: set two slots");
    Expect(rt.At(rt.Count()).key[0] != '\0', "rtui: At(count) clamps into valid slot 0");
    Expect(std::strcmp(rt.At(0).key, "hp") == 0, "rtui: slot order = write order");
}

void TestVerifyRaycast() {
    World w;
    Scene& s = w.CreateScene("ray");
    s.Emplace<Transform2D>(s.Create(), Transform2D{{0, 0}});
    SpatialHash h;
    h.Configure(64.0f);
    h.Rebuild(s);

    RayHit hit = h.Raycast(s, {-100, 0}, {1, 0}, 1000.0f, QueryFilter{}, 8.0f);
    Expect(!hit.entity.IsNull(), "ray: hits entity ahead");
    ExpectNear(hit.distance, 100.0f, 0.5f, "ray: distance to center");
    ExpectNear(hit.normal.x, -1.0f, 1e-4f, "ray: normal faces ray origin");

    hit = h.Raycast(s, {-100, 0}, {1, 0}, 50.0f, QueryFilter{}, 8.0f);
    Expect(hit.entity.IsNull(), "ray: beyond maxDist no hit");

    hit = h.Raycast(s, {100, 0}, {1, 0}, 1000.0f, QueryFilter{}, 8.0f);
    Expect(hit.entity.IsNull(), "ray: behind origin no hit");

    hit = h.Raycast(s, {0, 0}, {0, 0}, 1000.0f, QueryFilter{}, 8.0f);
    Expect(!hit.entity.IsNull(), "ray: degenerate dir falls back to point query");
    // #55：退化分支补确定字段——命中时 distance=0（点查询命中即在原点，
    // 原实现留 3.4e38 哨兵 = 「命中」与「距离未命中」矛盾信号）+ 法线
    // {0,-1}（原留零向量，消费方 Normalize 再退化）；未命中哨兵自洽
    Expect(hit.distance == 0.0f, "ray: degenerate hit distance = 0 (not sentinel)");
    Expect(hit.normal == Vec2(0.0f, -1.0f), "ray: degenerate hit normal deterministic");
    hit = h.Raycast(s, {500.0f, 500.0f}, {0, 0}, 1000.0f, QueryFilter{}, 8.0f);
    Expect(hit.entity.IsNull() && hit.distance >= 3.4e38f,
           "ray: degenerate miss keeps null + sentinel self-consistent");
}

// ---- ParallelFor：单线程档与多线程池全下标恰一次覆盖 ----

void TestVerifyParallelForCoverage() {
    for (int mode = 0; mode < 2; ++mode) {
        WorldDesc d;
        d.threadCount = (mode == 0) ? 1 : 0; // 单线程诊断档 / 多线程池
        World w(d);
        constexpr uint32_t kN = 997; // 质数：块不整除
        std::vector<uint8_t> seen(kN, 0);
        std::atomic<uint32_t> total{0};
        auto pforCb1 = [&](uint32_t b, uint32_t e) {
            for (uint32_t i = b; i < e; ++i) {
                seen[i] += 1;
                total.fetch_add(1, std::memory_order_relaxed);
            }
        };
w.Jobs().ParallelFor(kN, 64, pforCb1);
        Expect(total.load() == kN, "pfor: every index visited");
        bool allOnce = true;
        for (uint32_t i = 0; i < kN; ++i) allOnce &= (seen[i] == 1);
        Expect(allOnce, "pfor: each index exactly once");
    }
}

// ---- RingQueue：跨多次扩容的 FIFO 保序 ----

void TestVerifyRingQueueGrowOrder() {
    RingQueue<uint32_t> q(16); // 16→32→…→1024 连续扩容
    for (uint32_t i = 0; i < 600; ++i) Expect(q.Push(i * 3u), "rq: push ok");
    Expect(q.Size() == 600, "rq: size after growth");
    for (uint32_t i = 0; i < 600; ++i) {
        Expect(q.Front() == i * 3u, "rq: FIFO order across growth");
        q.Pop();
    }
    Expect(q.Empty(), "rq: drained");
}

// ---- Pool：槽位复用与计数 ----

void TestVerifyPoolSlotReuse() {
    Pool<uint64_t> p;
    uint32_t a = p.Acquire(11u);
    uint32_t b = p.Acquire(22u);
    Expect(a != b, "pool: distinct slots");
    p.Release(a);
    uint32_t c = p.Acquire(33u);
    Expect(c == a, "pool: freed slot reused");
    Expect(p[c] == 33u && p[b] == 22u, "pool: payloads intact");
    Expect(p.ReuseHits() == 1 && p.LiveCount() == 2, "pool: counters");
}

// ---- 系统子流：同 id 稳定、异 id 独立 ----

void TestVerifySystemRngStreams() {
    World w;
    Rng& r0 = w.SystemRng(0);
    Expect(&w.SystemRng(0) == &r0, "srng: same id same stream");
    Rng& r1 = w.SystemRng(1);
    Expect(r0.Next() != r1.Next(), "srng: distinct streams diverge");
}

// ---- TeamTable：越界关系安全方向 ----

void TestVerifyTeamRangeSafety() {
    TeamTable t = TeamTable::Default();
    Expect(t.Relation(32, 0) == TeamRelation::Neutral, "team: oor returns neutral");
    Expect(t.Relation(4096, 1) == TeamRelation::Neutral, "team: big oor neutral");
}

// ---- null EntityRef roundtrip ----

void TestVerifyNullEntityRefRoundtrip() {
    World w;
    Scene& src = w.CreateScene("nullref");
    Entity e = src.Create();
    src.Emplace<Transform2D>(e, Transform2D{{5, 5}});
    src.Emplace<Hierarchy>(e); // 全 null
    std::string text = SceneArchive::Save(src);
    Expect(text.find("null") != std::string::npos, "null refs serialized");
    World w2;
    Scene& dst = w2.CreateScene("nullref2");
    Expect(SceneArchive::Load(dst, text), "null-ref load ok");
    dst.View<Hierarchy>().each([&](auto, Hierarchy& h) {
        Expect(h.parent.IsNull() && h.firstChild.IsNull(), "null refs preserved");
    });
}

// ---- M21（review 2026-10-09 b11b）：EntityRef 坏格式档拒读 ----
// strtoull 前缀解析不查 endptr："e1x"/"e 1"/"e-1" 原静默指向实体 1（编号越界有
// 防、格式垃圾无防）——修复后要求整串消费 + 首字符数字，非法 = 红字 + 保持默认
// null（ReadEntity 契约），与编号越界同款。控制组：合法 "e1" 正常往返。

void TestBadEntityRefFormatRejected() {
    auto buildText = [] {
        World w;
        Scene& src = w.CreateScene("badref");
        Entity monster = src.Create();
        src.Emplace<Transform2D>(monster, Transform2D{{0, 0}});
        Entity child = src.Create();
        src.Emplace<Transform2D>(child, Transform2D{{1, 2}});
        Hierarchy& h = src.Emplace<Hierarchy>(child);
        h.parent = monster;
        return SceneArchive::Save(src);
    };
    // 控制组：未篡改档 parent 往返非空（篡改基线证明字段确实在读）
    {
        World w2;
        Scene& dst = w2.CreateScene("ctl");
        Expect(SceneArchive::Load(dst, buildText()), "control load ok");
        bool seen = false;
        dst.View<Hierarchy>().each([&](auto, Hierarchy& h) {
            seen = true;
            Expect(!h.parent.IsNull(), "control: parent roundtrip non-null");
        });
        Expect(seen, "control: hierarchy present");
    }
    // 篡改组：三变体全部拒读（parent 保持默认 null）。索引不设假设——按
    // `"parent":"e` 前缀定位后替换到引号闭（合法基线无论是 e0/e1）
    for (const char* variant : {"e1x", "e 1", "e-1"}) {
        std::string text = buildText();
        const size_t at = text.find("\"parent\":\"e");
        if (at == std::string::npos) { Expect(false, "parent ref found in text"); continue; }
        const size_t close = text.find('"', at + 11); // 11 = len("\"parent\":\"e")
        if (close == std::string::npos) { Expect(false, "parent ref closes"); continue; }
        const std::string repl = std::string("\"parent\":\"") + variant + "\"";
        text.replace(at, close - at + 1, repl);
        World w2;
        Scene& dst = w2.CreateScene("bad");
        Expect(SceneArchive::Load(dst, text), "load proceeds (warn per-field)");
        bool seen = false;
        dst.View<Hierarchy>().each([&](auto, Hierarchy& h) {
            seen = true;
            Expect(h.parent.IsNull(), "bad-format ref kept default null");
        });
        Expect(seen, "hierarchy present after bad ref");
    }
}

// ---- StateHash：重复稳定 / 裸实体不可见 / 状态变化可检 ----

void TestVerifyStateHashStability() {
    World w;
    Scene& s = w.CreateScene("hashst");
    Entity e = s.Create();
    s.Emplace<Transform2D>(e, Transform2D{{1, 2}});
    s.Emplace<Health>(e, Health{.max = 10.0f, .cur = 10.0f});
    uint64_t h0 = ComputeStateHash(s);
    Expect(h0 == ComputeStateHash(s), "hash: deterministic repeat");
    Entity spare = s.Create(); // 无组件实体不改变哈希
    Expect(ComputeStateHash(s) == h0, "hash: bare entity invisible");
    s.Destroy(spare);
    s.CommitDestroys();
    Expect(ComputeStateHash(s) == h0, "hash: bare destroy invisible");
    s.Get<Health>(e).cur = 5.0f;
    Expect(ComputeStateHash(s) != h0, "hash: state change detectable");
}

void TestHierarchyChainLifecycle() {
    using namespace lemon::ecs;
    RegisterAllComponents();
    Scene s("h");
    auto mk = [&](Vec2 pos, float rot = 0, Vec2 scale = {1, 1}) {
        Entity e = s.Create();
        Transform2D t;
        t.pos = pos;
        t.rot = rot;
        t.scale = scale;
        s.Emplace<Transform2D>(e, t);
        return e;
    };

    // 直链 root→a→b→c（深度 0/1/2/3）
    Entity root = mk({100, 50});
    Entity a = mk({10, 0});
    Entity b = mk({5, 5}, lemon::math::kPi / 2); // 90°（Y 向下系顺时针）
    Entity c = mk({20, 0}, 0, {2, 3});
    Expect(SceneSetParent(s, a, root), "set parent a-root");
    Expect(SceneSetParent(s, b, a), "set parent b-a");
    Expect(SceneSetParent(s, c, b), "set parent c-b");
    Expect(HierarchyDepth(s, root) == 0 && HierarchyDepth(s, c) == 3, "depths 0..3");

    // 链完整性：firstChild/next/prev 三向
    Expect(s.Get<Hierarchy>(root).firstChild == a, "root.firstChild = a");
    Expect(s.Get<Hierarchy>(a).firstChild == b && s.Get<Hierarchy>(b).firstChild == c,
           "chain down");
    Expect(s.Get<Hierarchy>(b).prev.IsNull() && s.Get<Hierarchy>(c).next.IsNull(),
           "edge links null");

    // 防环：父挂到自身后代被拒（N6 遗留项落地）
    Expect(!SceneSetParent(s, root, c), "cycle reject root→c(descendant)");
    Expect(!SceneSetParent(s, a, b), "cycle reject a→b(child)");
    Expect(!SceneSetParent(s, a, a), "self parent reject");
    // 拒绝后结构不变
    Expect(s.Get<Hierarchy>(a).parent == root, "a still child of root");

    // 深度上限：c(3) 下再挂 6 层——第 6 层落深度 9 > 8 被拒；成功链最深恰为 8
    Entity chain[6];
    Entity cur = c;
    bool lastOk = true;
    for (int i = 0; i < 6; ++i) {
        chain[i] = mk({0, 0});
        lastOk = SceneSetParent(s, chain[i], cur);
        if (lastOk) cur = chain[i];
    }
    Expect(!lastOk, "depth limit 8 enforced");
    Expect(HierarchyDepth(s, cur) == (int)kMaxHierarchyDepth, "deepest = exactly 8");

    // 世界矩阵合成 vs Mat3x2 参照（内核 #1 验收口径）
    WorldTransform2D wt;
    Expect(ComputeWorldTransform(s, c, wt), "world transform ok");
    Mat3x2 ref = Mat3x2::FromTRS({100, 50}, 0, {1, 1}) * Mat3x2::FromTRS({10, 0}, 0, {1, 1}) *
                 Mat3x2::FromTRS({5, 5}, lemon::math::kPi / 2, {1, 1}) *
                 Mat3x2::FromTRS({20, 0}, 0, {2, 3});
    Vec2 rp = ref.Apply({0, 0}); // 原点 = 世界位置
    ExpectNear(wt.pos.x, rp.x, 1e-3f, "world pos x matches Mat3x2");
    ExpectNear(wt.pos.y, rp.y, 1e-3f, "world pos y matches Mat3x2");
    ExpectNear(wt.rot, lemon::math::kPi / 2, 1e-5f, "world rot additive");
    Expect(wt.scale == Vec2(2, 3), "world scale multiplicative");
    // 带父缩放/父旋转的局部偏移：换 b 的 scale 验证 scale ⊙ localPos
    s.Get<Transform2D>(b).scale = {2, 2};
    Expect(ComputeWorldTransform(s, c, wt), "recompute ok");
    Mat3x2 ref2 = Mat3x2::FromTRS({100, 50}, 0, {1, 1}) * Mat3x2::FromTRS({10, 0}, 0, {1, 1}) *
                  Mat3x2::FromTRS({5, 5}, lemon::math::kPi / 2, {2, 2}) *
                  Mat3x2::FromTRS({20, 0}, 0, {2, 3});
    Vec2 rp2 = ref2.Apply({0, 0});
    ExpectNear(wt.pos.x, rp2.x, 1e-3f, "scaled parent pos x");
    ExpectNear(wt.pos.y, rp2.y, 1e-3f, "scaled parent pos y");
    s.Get<Transform2D>(b).scale = {1, 1};

    // 摘根：b 摘出后 a.firstChild 置空、b 子树随行
    Expect(SceneDetach(s, b), "detach b");
    Expect(s.Get<Hierarchy>(a).firstChild.IsNull(), "a.firstChild cleared");
    Expect(s.Get<Hierarchy>(b).firstChild == c, "b keeps child c");
    Expect(HierarchyDepth(s, c) == 1, "c depth 1 after detach");

    // 重挂：b→root（a 的兄弟）
    Expect(SceneSetParent(s, b, root), "rehang b under root");
    Expect(s.Get<Hierarchy>(root).firstChild == b, "new child at head");
    Expect(s.Get<Hierarchy>(b).next == a && s.Get<Hierarchy>(a).prev == b, "sibling links");

    // 子树销毁：root 树（a、b、c 及深链）全灭，旁观者存活
    Entity outsider = mk({0, 0});
    SceneDestroyEntityTree(s, root);
    s.CommitDestroys();
    Expect(!s.Alive(root) && !s.Alive(a) && !s.Alive(b) && !s.Alive(c), "tree destroyed");
    Expect(s.Alive(outsider), "outsider survives");
    bool chainGone = true;
    for (int i = 0; i < 5; ++i) // chain[5] 被深度拒绝、不在树内 → 必须存活
        if (s.Alive(chain[i])) chainGone = false;
    Expect(chainGone, "in-tree chain destroyed");
    Expect(s.Alive(chain[5]), "rejected node not in tree, survives");
}

// ---- 用户手测复现（2026-09-21 第八轮）：C 拖拽挂到 P（全链）→ 存档往返
// （= EnterPlay 快照同路径）→ 移动 P → 子世界位置必须跟随。此前数学有测、
// 往返只有"半链"（手写 Hierarchy 只设 parent）覆盖，全链往返 + 跟随是空白。----

void TestVerifyFullChainFollowsAfterRoundtrip() {
    World w;
    Scene& s = w.CreateScene("chain");
    Entity p = s.Create();
    s.Emplace<Transform2D>(p, Transform2D{{100, 100}, 0, {1, 1}});
    Entity c = s.Create();
    s.Emplace<Transform2D>(c, Transform2D{{10, 0}, 0, {1, 1}});
    Expect(SceneSetParent(s, c, p), "full link c-p");

    const std::string json = SceneArchive::Save(s);
    World w2;
    Scene& d = w2.CreateScene("reload");
    Expect(SceneArchive::Load(d, json), "reload ok");

    Entity dp{}, dc{}; // 找回：父也持有 Hierarchy（firstChild），按 parent 非空判子
    d.Each([&](Entity e) {
        const Hierarchy* h = d.TryGet<Hierarchy>(e);
        if (h && !h->parent.IsNull())
            dc = e;
        else
            dp = e;
    });
    Expect(!dp.IsNull() && !dc.IsNull(), "entities located after reload");
    Expect(d.Get<Hierarchy>(dc).parent == dp, "parent remapped");
    Expect(d.Get<Hierarchy>(dp).firstChild == dc, "firstChild remapped（全链非半链）");

    // 父移动（同脚本每帧写 pos）→ 子世界位置精确跟随（渲染消费端同一函数）
    WorldTransform2D wt;
    Expect(ComputeWorldTransform(d, dc, wt), "world before");
    const Vec2 before = wt.pos;
    ExpectNear(before.x, 110.0f, 1e-4f, "child world = parent+local");
    d.Get<Transform2D>(dp).pos = {150, 100};
    Expect(ComputeWorldTransform(d, dc, wt), "world after");
    ExpectNear(wt.pos.x, 160.0f, 1e-4f, "child follows parent move after roundtrip");
    ExpectNear(wt.pos.y, 100.0f, 1e-4f, "child y follows");
}

// ---- M6a 批② T5：存档分档——三档三文件路径 + 三档落盘/回读独立 + 空通道跳过 +
// 旧 game.sav 惰性迁移（写恒写新名）+ 坏档兜底按档隔离 + 16 MiB 上限按档 ----

#ifdef LEMON_EDITOR_CORE
void TestSaveChannelSplits() {
    namespace fs = std::filesystem;
    using ecs::SaveChannel;
    using namespace lemon::ecs;
    using lemon::assets::SaveStore;

    const std::string tag = std::to_string(lemon::CurrentProcessId());
    const fs::path root = fs::temp_directory_path() / ("lemon-test-savesplit-" + tag);
    std::error_code ec;
    fs::remove_all(root, ec);
    const std::string rootStr = root.string();
    // M7b 批① 起参数 = 存档目录（dev 形态单源 ProjectSavesDir——路径断言全部
    // 不变，即 dev 形态逐位等价的单测面）
    const std::string dirStr = SaveStore::ProjectSavesDir(rootStr);

    // ① 三档路径独立；越界 ch 钳 slot_0（防御面——装载循环只传常量不触发）；
    //    空目录 = 空串（无存档根裸会话全链 no-op 口径）；ProjectSavesDir 空 root
    //    同样归空（编辑器无项目 = no-op 既有口径保留）
    Expect(SaveStore::FilePath(dirStr, kSaveSlot).ends_with("slot_0.sav") &&
               SaveStore::FilePath(dirStr, kSaveSettings).ends_with("settings.sav") &&
               SaveStore::FilePath(dirStr, kSaveMeta).ends_with("meta.sav"),
           "three channel file paths");
    Expect(SaveStore::FilePath(dirStr, 77).ends_with("slot_0.sav"), "oob ch clamps to slot_0");
    Expect(SaveStore::FilePath("", kSaveSlot).empty(), "empty dir -> empty path");
    Expect(SaveStore::ProjectSavesDir("").empty(), "empty root -> empty project saves dir");
    Expect(SaveStore::ProjectSavesDir(rootStr) ==
               rootStr + "/.lemon/saves",
           "project saves dir = <root>/.lemon/saves");

    // ② 三档落盘互不覆盖 + 空通道跳过 + 回读独立
    {
        SaveChannel slot;
        slot.Set("run.kills", "5", 1);
        SaveChannel meta;
        meta.Set("vs.best", "77", 2);
        Expect(SaveStore::Write(dirStr, kSaveSlot, slot), "slot written");
        Expect(SaveStore::Write(dirStr, kSaveMeta, meta), "meta written");
        Expect(!SaveStore::Write(dirStr, kSaveSettings, SaveChannel{}), "empty channel skipped");
        Expect(!SaveStore::Write("", kSaveSlot, slot), "no project -> write no-op");
        Expect(fs::exists(root / ".lemon/saves/slot_0.sav", ec), "slot file exists");
        Expect(fs::exists(root / ".lemon/saves/meta.sav", ec), "meta file exists");
        Expect(!fs::exists(root / ".lemon/saves/settings.sav", ec), "settings not written");
        SaveChannel back;
        SaveStore::Load(dirStr, kSaveMeta, back);
        Expect(back.Count() == 1 && back.GetLen("vs.best") == 2, "meta roundtrip");
    }

    // ③ 旧 game.sav 惰性迁移：删新档留旧名 → 载入走旧路径；写恒写新名、旧文件保留
    {
        fs::remove(root / ".lemon/saves/slot_0.sav", ec);
        SaveChannel legacy;
        legacy.Set("old.key", "v1", 2);
        {
            std::ofstream f(root / ".lemon/saves/game.sav", std::ios::binary | std::ios::trunc);
            const std::vector<uint8_t> b = legacy.Encode();
            f.write((const char*)b.data(), (std::streamsize)b.size());
        }
        SaveChannel back;
        SaveStore::Load(dirStr, kSaveSlot, back);
        Expect(back.Count() == 1 && back.GetLen("old.key") == 2, "legacy game.sav lazy-migrated");
        Expect(SaveStore::Write(dirStr, kSaveSlot, back), "migrated slot written to new name");
        Expect(fs::exists(root / ".lemon/saves/slot_0.sav", ec), "new name file back");
        Expect(fs::exists(root / ".lemon/saves/game.sav", ec), "legacy file untouched");
        SaveChannel st; // settings 无旧名对应 → 不受迁移影响
        SaveStore::Load(dirStr, kSaveSettings, st);
        Expect(st.Count() == 0, "settings independent of legacy");
    }

    // ④ 坏档兜底按档隔离：settings 主档垃圾 + .bak 好档 → 走 bak；meta 垃圾无
    //    bak → 空通道开局；slot 既有好档不受邻居损坏影响
    {
        SaveChannel good;
        good.Set("bak.key", "1", 1);
        {
            std::ofstream f(root / ".lemon/saves/settings.sav", std::ios::binary | std::ios::trunc);
            f << "garbage-not-lemonsav";
        }
        {
            std::ofstream f(root / ".lemon/saves/settings.sav.bak",
                            std::ios::binary | std::ios::trunc);
            const std::vector<uint8_t> b = good.Encode();
            f.write((const char*)b.data(), (std::streamsize)b.size());
        }
        {
            std::ofstream f(root / ".lemon/saves/meta.sav", std::ios::binary | std::ios::trunc);
            f << "garbage-too";
        }
        SaveChannel st, mt, sl;
        SaveStore::Load(dirStr, kSaveSettings, st);
        SaveStore::Load(dirStr, kSaveMeta, mt);
        SaveStore::Load(dirStr, kSaveSlot, sl);
        Expect(st.Count() == 1 && st.GetLen("bak.key") == 1, "settings bad main -> bak fallback");
        Expect(mt.Count() == 0, "meta corrupt no bak -> empty start");
        Expect(sl.GetLen("old.key") == 2, "slot unaffected by other channels' corruption");
    }

    // ⑤ 16 MiB 上限按档：slot_0.sav 超限 → 跳过不 slurp；主档视为不存在 → 旧名
    //    惰性迁移接力（game.sav 仍在，链式兜底语义钉板）
    {
        {
            std::ofstream f(root / ".lemon/saves/slot_0.sav", std::ios::binary | std::ios::trunc);
            const std::vector<char> big((16u << 20) + 1, 'x');
            f.write(big.data(), (std::streamsize)big.size());
        }
        SaveChannel sl;
        SaveStore::Load(dirStr, kSaveSlot, sl);
        Expect(sl.GetLen("old.key") == 2, "oversize slot skipped, legacy migration takes over");
    }

    // ⑥ M7b 批① 双根（包形态目录）：无 .lemon 段的 OS 用户目录形（<base>/<name>/
    //    saves）——路径三件套/落盘/回读/旧名迁移同语义（目录形状不改变行为）
    {
        const fs::path pkgBase = fs::temp_directory_path() / ("lemon-test-savepkg-" + tag);
        fs::remove_all(pkgBase, ec);
        const std::string pkgDir = (pkgBase / "SomeGame" / "saves").string();
        Expect(SaveStore::FilePath(pkgDir, kSaveSlot) == pkgDir + "/slot_0.sav" &&
                   SaveStore::FilePath(pkgDir, kSaveSettings) == pkgDir + "/settings.sav",
               "package-form paths have no .lemon segment");
        SaveChannel slot;
        slot.Set("pkg.kills", "9", 1);
        Expect(SaveStore::Write(pkgDir, kSaveSlot, slot), "package-form slot written");
        Expect(fs::exists(pkgBase / "SomeGame" / "saves" / "slot_0.sav", ec),
               "package-form file exists at OS-dir shape");
        SaveChannel back;
        SaveStore::Load(pkgDir, kSaveSlot, back);
        Expect(back.Count() == 1 && back.GetLen("pkg.kills") == 1, "package-form roundtrip");
        // 旧 game.sav 惰性迁移在包形态目录同样按目录内旧名接力（行为一致面）
        fs::remove(pkgBase / "SomeGame" / "saves" / "slot_0.sav", ec);
        SaveChannel legacy;
        legacy.Set("pkg.old", "v0", 2);
        {
            std::ofstream f(pkgBase / "SomeGame" / "saves" / "game.sav",
                            std::ios::binary | std::ios::trunc);
            const std::vector<uint8_t> b = legacy.Encode();
            f.write((const char*)b.data(), (std::streamsize)b.size());
        }
        SaveChannel back2;
        SaveStore::Load(pkgDir, kSaveSlot, back2);
        Expect(back2.GetLen("pkg.old") == 2, "legacy lazy-migration uniform in package dir");
        fs::remove_all(pkgBase, ec);
    }

    fs::remove_all(root, ec);
}
#endif // LEMON_EDITOR_CORE

// ---- M7b 批①：OS 用户目录解析（ResolveUserSaveDir——env 重定向单源/不可写
// 红字/name 净化与全点拒收；SDL 平台基目录路径不进单测 = 防污染真机用户目录）----
#ifdef LEMON_EDITOR_CORE
void TestUserSaveDirResolve() {
    namespace fs = std::filesystem;
    using lemon::platform::ResolveUserSaveDir;
    const std::string tag = std::to_string(lemon::CurrentProcessId());
    const fs::path base = fs::temp_directory_path() / ("lemon-test-userdir-" + tag);
    std::error_code ec;
    fs::remove_all(base, ec);
    fs::create_directories(base, ec);
    // env 助手（双平台；析构即清——防泄漏到后续测试）
    struct EnvGuard {
        ~EnvGuard() { Set(""); }
        static void Set(const std::string& v) {
#ifdef _WIN32
            _putenv_s("LEMON_USERDATA_DIR", v.c_str());
#else
            if (v.empty()) unsetenv("LEMON_USERDATA_DIR");
            else setenv("LEMON_USERDATA_DIR", v.c_str(), /*overwrite=*/1);
#endif
        }
    } env;

    // ① env 重定向：<env>/<name>（目录自建 + probe 可写 + 尾无斜杠 + probe 清场）
    {
        EnvGuard::Set((base / "ud1").string());
        const auto r = ResolveUserSaveDir("vs-survivor");
        Expect(r.ok, "env override resolves ok");
        Expect(r.path == (base / "ud1" / "vs-survivor").string(), "path = <env>/<name>");
        Expect(!r.path.empty() && r.path.back() != '/', "no trailing slash");
        Expect(fs::is_directory(base / "ud1" / "vs-survivor", ec), "dir auto-created");
        Expect(!fs::exists(base / "ud1" / "vs-survivor" / ".write-probe", ec),
               "probe file cleaned up");
    }

    // ② name 净化：跨平台非法字符/分隔符 → '_'（单段目录）；全点（'.'/'..'）与
    //    空名拒收（ok=false——'..' 越层防线）
    {
        EnvGuard::Set((base / "ud2").string());
        const auto r = ResolveUserSaveDir("a/b\\c:d*e?f\"g<h>i|j");
        Expect(r.ok, "sanitized name resolves ok");
        Expect(r.path == (base / "ud2" / "a_b_c_d_e_f_g_h_i_j").string(),
               "separators/reserved chars sanitized to single segment");
        Expect(!ResolveUserSaveDir("..").ok, "all-dots name rejected");
        Expect(!ResolveUserSaveDir(".").ok, "dot name rejected");
        Expect(!ResolveUserSaveDir("").ok, "empty name rejected");
    }

    // ③ 不可写红字（D2 不回退）：目录在场但只读 → probe 写失败 = ok=false。
    //    POSIX chmod 阴例（Windows ACL 面归批⑤ VM 载体；以 root 跑测试时 chmod
    //    不拦写——按 euid 判空过，不为假绿硬凑）
    {
#ifndef _WIN32
        if (geteuid() != 0) {
            const fs::path ro = base / "ud3" / "locked";
            fs::create_directories(ro, ec);
            EnvGuard::Set(ro.string());
            fs::permissions(ro, fs::perms::owner_read | fs::perms::owner_exec, ec);
            Expect(!ResolveUserSaveDir("anygame").ok, "read-only dir -> ok=false (red exit)");
            fs::permissions(ro, fs::perms::owner_all, ec); // 还原后再清场
        }
#endif
    }

    fs::remove_all(base, ec);
}
#endif // LEMON_EDITOR_CORE

// poolDataFn（D5 基础）：全组件可判 + 容量内基址不动 + 越容量搬移

#ifdef LEMON_EDITOR_CORE
void TestPoolDataStable() {
    using namespace lemon::ecs;
    auto& reg = ComponentRegistry::Instance();
    for (uint16_t id = 0; id < reg.Count(); ++id) {
        Expect(reg.At(id).poolDataFn != nullptr, "poolDataFn registered for all");
    }
    const ComponentMeta* tfm = reg.Find("Transform2D");
    Expect(tfm && tfm->poolDataFn, "transform poolDataFn");
    World w;
    Scene& s = w.CreateScene("pd");
    w.SetActiveScene(&s);
    Entity e0 = s.Create();
    s.Emplace<Transform2D>(e0, Transform2D{{0, 0}});
    Expect(tfm->poolDataFn(s) != nullptr, "pool base valid after first emplace");
    // 双观察式（与 entt 扩容策略无关）：连续 emplace 中应存在"基址稳定段"
    // （容量余量内，D5 零误伤的机制保证）与随后的"搬移拍"（越容量重分配）
    const void* prev = tfm->poolDataFn(s);
    int stableRun = 0;
    bool sawStable = false, movedAfterStable = false;
    for (int i = 0; i < 100000 && !movedAfterStable; i++) {
        Entity e = s.Create();
        s.Emplace<Transform2D>(e, Transform2D{{0, 0}});
        const void* cur = tfm->poolDataFn(s);
        if (cur == prev) {
            if (++stableRun >= 3) sawStable = true; // 连续 3 次不动 = 稳定段实证
        } else {
            if (sawStable) movedAfterStable = true; // 稳定段后的搬移拍
            stableRun = 0;
        }
        prev = cur;
    }
    Expect(sawStable, "within-capacity stable run observed");
    Expect(movedAfterStable, "over-capacity emplace moves pool base");
}
#endif // LEMON_EDITOR_CORE

} // namespace

// Meta.tag[24] UTF-8 边界对齐截断（CopyTag24）：长中文名按字节裸截断会留半字符，
// 存档期 nlohmann 316 崩（2026-10-11 light.scene 实抓；读档/建实体/改名三链路共用）
void TestMetaTagUtf8Truncation() {
    // 前向解码器：走到串尾恰好对齐 = 无半字符
    const auto noPartialTail = [](const std::string& s) {
        size_t i = 0;
        while (i < s.size()) {
            const unsigned char c = (unsigned char)s[i];
            const size_t need = (c & 0xE0) == 0xC0   ? 2
                                : (c & 0xF0) == 0xE0 ? 3
                                : (c & 0xF8) == 0xF0 ? 4
                                                     : 1;
            if (need == 1 ? c >= 0x80 : false) return false; // 孤立续字节
            if (i + need > s.size()) return false;           // 半字符在尾部
            i += need;
        }
        return true;
    };
    char tag[24] = {};
    // 恰好装下：不截断
    ecs::CopyTag24(tag, "L_Red_Add");
    Expect(std::strcmp(tag, "L_Red_Add") == 0, "short ASCII tag kept verbatim");
    // 超长纯中文：截到字符边界
    ecs::CopyTag24(tag, "一二三四五六七八九十甲乙丙丁戊己庚辛壬癸");
    Expect(std::strlen(tag) <= 23 && noPartialTail(tag),
           "long CJK tag truncated at char boundary");
    // 混合名（重现位：13B ASCII 前缀 + 中文，23B 裸截断留 0xE8 半字符）
    ecs::CopyTag24(tag, "L_Global_OFF_试试染色"); // 25B 源
    const std::string mixed = tag;
    Expect(mixed.rfind("L_Global_OFF_", 0) == 0 && mixed.size() < 25,
           "mixed tag truncated but ASCII prefix kept");
    Expect(noPartialTail(mixed), "mixed tag has no partial UTF-8 tail");
    // 孤立 lead 收尾（单字节 0xE8 打头再截）也归位
    ecs::CopyTag24(tag, "试");
    Expect(std::strcmp(tag, "试") == 0, "single CJK char fits (3B)");
}

void RunEcsTests() {
    TestSceneLifecycle();
    TestWorldServices();
    TestComponentRegistry();
    TestVerifyWorldAutoRegistersCatalog();
    TestComponentCategories(); // M15 批⑯：分类归属逐项核对 + Other 恒空
    TestSceneArchive();
    TestScriptFieldBagArchive(); // M8.5 批②：脚本字段袋 + scripts[].fields 往返
    TestScriptFieldMetaAndBagValues(); // M8.5 批③：manifest 解析 + 袋值读写
    TestScriptFieldEncodeGuards(); // M8.5 批⑫ #16/#64：编码护栏 + assetKind 显式拒
    TestTeamTable();
    TestSpatialHash();
    TestSpatialHashBoundary(); // mutation 体检钉板（2026-11-08）：判据边界命中族
    TestSceneArchiveRefPins(); // mutation 体检钉板：EntityRef 防御族 + 坏档不炸
    TestSceneDocGuardPins();   // mutation 体检钉板：预解析/档名/分帧 Parse 守卫面
    TestSystemPipelineOrder();
    TestSimulationEndToEnd();
    TestSeparationForce();
    TestSwarmSystem();
    TestSwarmSeparationCoarse();
    TestArchiveArraySegAndRuntimeFields();
    TestArchiveMalformedTolerance();
    TestSpatialHashRangeClamp();
    TestSpatialHashMagnitudeClamp(); // M8.5 #8：坐标幅值钳（UB 折叠/2^31 跨度）
    TestSpatialHashQueryFastPath();
    TestTargetBoardGridEquivalence();
    TestTargetBoardBadCoordDefense();
    TestTargetBoardBadRangeDefense();
    TestTargetBoardParallelRebuildIsomorphic();
    TestConcurrentDestroy();
    TestDestroyQueueTagLifecycle();
    TestSaveChannelHardening();
    TestDestroyNotifyWiring();
    TestWorldStepWithoutScene();
    TestVerifyEntityRecycleAndVersion();
    TestVerifySaveExcludesDestroyed();
    TestVerifySchemaVersionGuards();
    TestVerifyArrayCountClamped();
    TestVerifyBoxQueryAndStaleEntries();
    TestVerifyRaycast();
    TestRtUiChannelAtClamp(); // M8.5 #53：At 越界钳
    TestVerifyParallelForCoverage();
    TestVerifyRingQueueGrowOrder();
    TestVerifyPoolSlotReuse();
    TestVerifySystemRngStreams();
    TestVerifyTeamRangeSafety();
    TestVerifyNullEntityRefRoundtrip();
    TestBadEntityRefFormatRejected(); // M21：坏格式 EntityRef 拒读（b11b）
    TestVerifyStateHashStability();
    TestHierarchyChainLifecycle();
    TestVerifyFullChainFollowsAfterRoundtrip();
#ifdef LEMON_EDITOR_CORE
    TestSaveChannelSplits();
    TestUserSaveDirResolve(); // M7b 批①：包形态存档 OS 目录解析
    TestMetaTagUtf8Truncation();
#endif
#ifdef LEMON_EDITOR_CORE
    TestPoolDataStable();
#endif
}
