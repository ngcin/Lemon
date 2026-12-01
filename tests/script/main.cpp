// ---------------------------------------------------------------------------
// lemon-script-tests — M3 脚本桥测试。
// M3-2a：CoreCLRHost 最小闭环（bootstrap 哨兵）。
// M3-1：布局一致性护栏——C# 镜像自报表 vs ComponentRegistry 逐项对照、整块 blit、
//       typed roundtrip、PCG32 golden（位级）、EventPacket 布局。
// ---------------------------------------------------------------------------
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

// strtok_r 是 POSIX 接口；MSVC 的等价物是 strtok_s（签名一致：str/delim/&ctx）
#if defined(_MSC_VER)
#define strtok_r strtok_s
#endif

#include <memory>

#include "Components/BehaviorComponents.h"
#include "Components/CoreComponents.h"
#include "Components/GameplayComponents.h"
#include "Components/LightComponents.h" // M8 批①：TestLightSdk 引擎侧对拍
#include "Components/RenderComponents.h"
#include "Audio/AudioEngine.h" // M6c 批②：TestAudioSdk 静音引擎
#include "Core/Random.h"
#include "ECS/ComponentRegistry.h"
#include "ECS/ControllerTable.h" // T3d：ControllerDef/AnimParamKind（AnimGraph 探针）
#include "ECS/Events.h"
#include "Assets/AnimEventRegistry.h" // M8 批⑬：注册表夹具注入
#include "ECS/SceneMembership.h" // 批⑦：TestSceneSdk 打标/DDOL 系/孤组断言
#include "ECS/StateHash.h"
#include "ECS/Tilemap.h" // M9 批②：Lemon.Tilemap 通道端到端
#include "ECS/World.h"
#include "Renderer/Atlas.h"          // M12 批②：TestYSortSdk 提取对拍夹具图集
#include "Renderer/Renderable.h"     // M12 批②：TestYSortSdk 提取对拍
#include "Renderer/SceneExtractor.h" // M12 批②：SpriteRenderer.YSort → 提取 order 端到端
#include "Scripting/CoreCLRHost.h"
#include "Scripting/ScriptFieldBag.h" // M8.5 批②：影子值袋 → attach_ex 端到端
#include "Scripting/ScriptHost.h"
#include "Serialization/SceneArchive.h" // M8.5 批②：scripts[].fields 档装载
#include "Systems/Systems.h"

namespace {

int g_checks = 0;

void Expect(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        std::printf("script-tests: FAIL %s\n", what);
        std::exit(1);
    }
}

// 与 Lemon.SDK LayoutTables.Fnv64 同源（basis/prime 一致即可）
uint64_t Fnv64(const char* s) {
    uint64_t h = 1469598103934665603ull;
    for (const char* p = s; *p; ++p) {
        h ^= (uint8_t)*p;
        h *= 1099511628211ull;
    }
    return h;
}

// ---- 桥侧布局表 POD 镜像（与 Lemon.SDK/Interop/LayoutTables.cs 声明逐字节一致）----
struct CompLayoutRow {
    uint64_t nameHash;
    uint32_t sizeOf;
    uint16_t fieldCount, firstField;
};
struct FieldLayoutRow {
    uint64_t nameHash;
    uint16_t offset;
    uint8_t type, flags;
};
struct SegLayoutRow {
    uint64_t nameHash;
    uint16_t segOffset, elemSize, countOffset, maxCount, elemFieldFirst, elemFieldCount;
};
static_assert(sizeof(CompLayoutRow) == 16);
static_assert(sizeof(FieldLayoutRow) == 16); // ulong 对齐 8：12B 字段 + 4B 尾垫（C# 同规则）
static_assert(sizeof(SegLayoutRow) == 24); // 同上（C# Sequential 自然对齐同规则）

// ---- 导出函数指针（启动期一次取全）----
int (*lemonSdkLayout)(void*, int, void*, int, void*, int) = nullptr;
void (*lemonBlitCopy)(void*, const void*, int, int) = nullptr;
void (*lemonRoundtripTyped)(void*, void*) = nullptr;
void (*lemonRngFill)(uint64_t, uint64_t, void*, int) = nullptr;
void (*lemonRngFloat01)(uint64_t, uint64_t, void*, int) = nullptr;
uint32_t (*lemonRngRange)(uint32_t, uint32_t) = nullptr;
int (*lemonEventPacketLayout)(uint16_t*, uint16_t*, uint16_t*, uint16_t*, uint16_t*,
                              uint16_t*) = nullptr;

void TestLayoutAgainstRegistry() {
    lemon::ecs::RegisterAllComponents();
    auto& reg = lemon::ecs::ComponentRegistry::Instance();
    Expect(reg.Count() == 38, "registry count 38（… + ADR-025 D1 SwarmAgent）");

    std::vector<CompLayoutRow> comps(64);
    std::vector<FieldLayoutRow> fields(256);
    std::vector<SegLayoutRow> segs(8);
    int n = lemonSdkLayout(comps.data(), (int)comps.size(), fields.data(), (int)fields.size(),
                           segs.data(), (int)segs.size());
    Expect(n == 38, "sdk layout comp count");

    uint32_t totalFields = 0;
    for (int i = 0; i < n; i++) {
        const auto& cm = reg.At((uint16_t)i);
        const auto& cr = comps[i];
        char what[128];
        std::snprintf(what, sizeof what, "comp[%d] name %s", i, cm.name);
        Expect(cr.nameHash == Fnv64(cm.name), what);
        std::snprintf(what, sizeof what, "comp[%d] %s sizeOf %u vs %u", i, cm.name, cr.sizeOf,
                      cm.sizeOf);
        Expect(cr.sizeOf == cm.sizeOf, what);
        std::snprintf(what, sizeof what, "comp[%d] %s fieldCount", i, cm.name);
        Expect(cr.fieldCount == cm.fieldCount, what);

        for (uint16_t f = 0; f < cm.fieldCount; f++) {
            const auto& fm = cm.fields[f];
            const auto& fr = fields[cr.firstField + f];
            std::snprintf(what, sizeof what, "%s.%s name", cm.name, fm.name);
            Expect(fr.nameHash == Fnv64(fm.name), what);
            std::snprintf(what, sizeof what, "%s.%s offset %u vs %u", cm.name, fm.name, fr.offset,
                          fm.offset);
            Expect(fr.offset == fm.offset, what);
            std::snprintf(what, sizeof what, "%s.%s type %u vs %u", cm.name, fm.name, fr.type,
                          (unsigned)fm.type);
            Expect(fr.type == (uint8_t)fm.type, what);
            std::snprintf(what, sizeof what, "%s.%s flags(runtime)", cm.name, fm.name);
            Expect(fr.flags == (fm.flags & lemon::ecs::kFieldRuntime), what);
            ++totalFields;
        }

        // 数组段对照（ArraySegMeta）
        if (cm.arraySeg) {
            const auto& s = *cm.arraySeg;
            const SegLayoutRow* found = nullptr;
            for (const auto& sr : segs)
                if (sr.nameHash == cr.nameHash) { found = &sr; break; }
            std::snprintf(what, sizeof what, "%s seg present", cm.name);
            Expect(found != nullptr, what);
            if (found) {
                std::snprintf(what, sizeof what, "%s seg offset", cm.name);
                Expect(found->segOffset == s.offset, what);
                std::snprintf(what, sizeof what, "%s seg elemSize", cm.name);
                Expect(found->elemSize == s.elemSize, what);
                std::snprintf(what, sizeof what, "%s seg countOffset", cm.name);
                Expect(found->countOffset == s.countOffset, what);
                std::snprintf(what, sizeof what, "%s seg maxCount", cm.name);
                Expect(found->maxCount == s.maxCount, what);
                if (s.elemFields) {
                    for (uint16_t e = 0; e < s.elemFieldCount; e++) {
                        const auto& em = s.elemFields[e];
                        const auto& er = fields[found->elemFieldFirst + e];
                        std::snprintf(what, sizeof what, "%s elem[%u] %s name", cm.name, e,
                                      em.name);
                        Expect(er.nameHash == Fnv64(em.name), what);
                        std::snprintf(what, sizeof what, "%s elem[%u] %s offset", cm.name, e,
                                      em.name);
                        Expect(er.offset == em.offset, what);
                        std::snprintf(what, sizeof what, "%s elem[%u] %s type", cm.name, e,
                                      em.name);
                        Expect(er.type == (uint8_t)em.type, what);
                    }
                }
            }
        }
    }
    std::printf("script-tests: layout %u comps / %u fields checked\n",
                lemon::ecs::ComponentRegistry::Instance().Count(), totalFields);
}

void TestBlitCopy() {
    auto& reg = lemon::ecs::ComponentRegistry::Instance();
    lemon::Rng rng(0xDEADBEEFu, 0x77u);
    for (uint16_t id = 0; id < reg.Count(); id++) {
        const auto& m = reg.At(id);
        const int N = 8;
        std::vector<uint8_t> src((size_t)m.sizeOf * N), dst((size_t)m.sizeOf * N, 0xAB);
        for (auto& b : src) b = (uint8_t)rng.Next();
        lemonBlitCopy(dst.data(), src.data(), id, N);
        char what[96];
        std::snprintf(what, sizeof what, "blit %s (size %u x8)", m.name, m.sizeOf);
        Expect(std::memcmp(dst.data(), src.data(), src.size()) == 0, what);
    }
}

void TestRoundtripTyped() {
    lemon::ecs::Transform2D t{};
    lemon::ecs::StatusEffects s{};
    std::memset(&t, 0, sizeof t);
    std::memset(&s, 0, sizeof s);
    lemonRoundtripTyped(&t, &s);
    Expect(t.pos.x == 11.0f && t.pos.y == 22.0f && t.rot == 0.5f && t.scale.x == 3.0f &&
               t.scale.y == 4.0f,
           "typed roundtrip Transform2D");
    Expect(s.count == 2, "typed roundtrip StatusEffects.count");
    Expect(s.active[1].id == 7 && s.active[1].stacks == 3 && s.active[1].remain == 1.25f &&
               s.active[1].source == 9,
           "typed roundtrip StatusEffects slot 1");
}

void TestRngGolden() {
    const uint64_t seeds[] = {1, 0x4C454D4F4Eull, 0x123456789ABCDEF0ull};
    const uint64_t streams[] = {0, 1, 0x4C320000ull + 14, 0x51};
    uint32_t u32[64];
    float f01[64];
    for (uint64_t seed : seeds) {
        for (uint64_t stream : streams) {
            lemon::Rng cpp(seed, stream);
            lemonRngFill(seed, stream, u32, 64);
            bool same = true;
            for (int i = 0; i < 64; i++) same = same && u32[i] == cpp.Next();
            Expect(same, "pcg32 Next sequence bit-exact");

            lemon::Rng cpp2(seed, stream);
            lemonRngFloat01(seed, stream, f01, 64);
            bool sameF = true;
            for (int i = 0; i < 64; i++) sameF = sameF && f01[i] == cpp2.Float01();
            Expect(sameF, "pcg32 Float01 sequence bit-exact");
        }
    }
    // F-10（2026-09-24）：单点/逆序区间双端同语义——C# 老实现此处永久死循环
    Expect(lemonRngRange(5, 5) == 5 && lemon::Rng(1, 1).Range(5u, 5u) == 5u,
           "pcg32 Range(x,x) single point no-hang, both ends");
    Expect(lemonRngRange(7, 3) == 7 && lemon::Rng(1, 1).Range(7u, 3u) == 7u,
           "pcg32 Range inverted contract returns lo, both ends");
    // 二次幂 span（整除 2^32、无拒绝区间）：zone 计算截 0，老实现永久死循环
    // （Range(0,1) 抛硬币即中招——C++/C# 双端同修后此处可达）
    Expect(lemonRngRange(0, 1) == lemon::Rng(1, 1).Range(0u, 1u),
           "pcg32 Range pow2 span (0,1) bit-exact, both ends (no hang)");
    Expect(lemonRngRange(0, 3) == lemon::Rng(1, 1).Range(0u, 3u),
           "pcg32 Range pow2 span (0,3) bit-exact, both ends (no hang)");
}

void TestEventPacketLayout() {
    uint16_t oType, oUser, oSrc, oDst, oPayload, oUserArg;
    int size = lemonEventPacketLayout(&oType, &oUser, &oSrc, &oDst, &oPayload, &oUserArg);
    using lemon::ecs::EventPacket;
    Expect(size == sizeof(EventPacket) && size == 48, "eventpacket sizeof 48");
    Expect(oType == offsetof(EventPacket, type), "eventpacket off type");
    Expect(oUser == offsetof(EventPacket, user), "eventpacket off user");
    Expect(oSrc == offsetof(EventPacket, src), "eventpacket off src");
    Expect(oDst == offsetof(EventPacket, dst), "eventpacket off dst");
    Expect(oPayload == offsetof(EventPacket, payload), "eventpacket off payload");
    Expect(oUserArg == offsetof(EventPacket, userArg), "eventpacket off userArg");
}

int (*lemonDmLoad)(const char*) = nullptr;
int (*lemonDmUnload)() = nullptr;
double (*lemonDmTick)(float) = nullptr;
lemon::scripting::ScriptHost g_sh;

static void* GetExport(const char* method) {
    return g_sh.RawHost().GetExport("Lemon.Entry.Exports, Lemon.Entry", method);
}

// 复审 4b（2026-09-29）：lemon_api_register2 尺寸握手——SDK 侧截短注册（仅前 3 槽
// 有效）后尾部槽必须为 null（判空降级而非越界读出的野指针）；自检内存/还原全在
// SDK 侧完成，本测试线程串行独占域，Api 换装窗口无并发 tick。
void TestApiHandshake() {
    auto selftest = (int (*)())GetExport("lemon_api_handshake_selftest");
    Expect(selftest, "api handshake selftest export resolved");
    Expect(selftest() == 1, "register2: tail slots null after truncated register");
}

void TestDomainManager() {
    // 诊断 0：UCO 线程就地 load→unload（spike UnloadSelfTest 同形态；本测试进程内首个对照）
    auto minCycleUco =
        (int (*)(const char*))GetExport("lemon_diag_min_cycle_uco");
    if (minCycleUco)
        std::printf("script-tests: [diag] min-cycle on UCO thread (spike selftest form): %s\n",
                    minCycleUco(LEMON_SCRIPT_DIR "/TestScript.dll") ? "OK" : "TIMEOUT");

    // 诊断 1：单命令内 load→unload（域线程）
    auto minCycleFn = (int (*)(const char*))GetExport("lemon_diag_min_cycle");
    auto loadMinimalFn = (int (*)(const char*))GetExport("lemon_diag_load_minimal");
    if (minCycleFn)
        std::printf("script-tests: [diag] min-cycle (load+unload in one command): %s\n",
                    minCycleFn(LEMON_SCRIPT_DIR "/TestScript.dll") ? "OK" : "TIMEOUT");

    // 诊断 2：裸 LoadFromAssemblyPath（无委托/反射缓存）→ 跨命令 unload
    if (loadMinimalFn) {
        std::printf("script-tests: [diag] minimal load: %s\n",
                    loadMinimalFn(LEMON_SCRIPT_DIR "/TestScript.dll") ? "OK" : "FAIL");
        std::printf("script-tests: [diag] minimal load -> cross-command unload: %s\n",
                    lemonDmUnload() ? "OK" : "TIMEOUT");
    }

    // 对照组 A：load → 不执行 → unload
    // M3-2b 实测（.NET 10.0.12 / macOS x64）：常驻域线程触碰 ALC 类型系统后必然 pin
    // ——卸载能力本身存在（见 UCO 探针 OK），但域线程执行模型下收不回（ADR-010 修订）。
    // 断言固化现状：unload=0（pin）；runtime 修复后此断言与探针一起翻转。
    Expect(lemonDmLoad(LEMON_SCRIPT_DIR "/TestScript.dll") == 1, "dm load TestScript");
    int clean = lemonDmUnload();
    std::printf("script-tests: [diag] clean load->unload (no tick): %s\n", clean ? "OK" : "TIMEOUT");
    Expect(clean == 0, "dm unload pinned by resident domain thread (known runtime behavior)");

    // 正式组：load → tick → unload（M4 热重载走整域重建路线，见 ADR-010 修订）
    Expect(lemonDmLoad(LEMON_SCRIPT_DIR "/TestScript.dll") == 1, "dm load TestScript (2nd)");
    double a = lemonDmTick(0.5f);
    double b = lemonDmTick(0.25f);
    Expect(a == 0.5 && b == 0.75, "dm tick state kept across calls");

    int unloaded = lemonDmUnload();
    std::printf("script-tests: [diag] load->tick->unload: %s\n", unloaded ? "OK" : "TIMEOUT");
    Expect(unloaded == 0, "dm unload after tick pinned (known runtime behavior)");

    // 卸载后调用 = NaN 哨兵（隔离；不崩、不复活——域状态已清）
    Expect(std::isnan(lemonDmTick(1.0f)), "dm tick after unload = NaN");

    // 重载：状态归零（新域），恢复工作
    Expect(lemonDmLoad(LEMON_SCRIPT_DIR "/TestScript.dll") == 1, "dm reload");
    double c = lemonDmTick(0.1f);
    std::printf("script-tests: [diag] reload first tick = %f\n", c);
    Expect(c == (double)0.1f, "dm reload state reset + working");

    // ---- M4.5 换装探针（ADR-010 A 线；lemon_dm_reload = 热重载真实路径）----
    // tick 换状态 → 整域换装（StateBag 捕获/丢引用/尽力卸载/新域装载）→ 新域可用 +
    // 计数可见。本 runtime 预期 leak ≥ 1（域线程 pin；探针复测 2026-09-20 同 M3-2b）。
    {
        // 0.25f 二进制精确（0.1f+0.3f 会有双精度舍入差——比较口径必须两侧同算式）
        double d1 = lemonDmTick(0.25f);
        Expect(d1 == 0.1f + 0.25, "pre-reload tick 0.35 (exact binary)");
        auto reloadFn = (int (*)(const char*, int*, int*))GetExport("lemon_dm_reload");
        auto leaksFn = (int (*)())GetExport("lemon_hr_leaks");
        auto reloadsFn = (int (*)())GetExport("lemon_hr_reloads");
        Expect(reloadFn != nullptr, "lemon_dm_reload exported");
        int leaks = -1, collected = -1;
        Expect(reloadFn(LEMON_SCRIPT_DIR "/TestScript.dll", &leaks, &collected) == 1,
               "dm reload (hot swap) ok");
        double d2 = lemonDmTick(0.1f);
        std::printf("script-tests: [diag] hot-reload: leak=%d collected=%d reloads=%d "
                    "fresh-tick=%f\n",
                    leaks, collected, reloadsFn ? reloadsFn() : -1, d2);
        Expect(d2 == (double)0.1f, "hot-reload new domain fresh state");
        Expect(leaks >= 0 && leaksFn && leaksFn() == leaks, "leak count visible + consistent");
        Expect(reloadsFn && reloadsFn() >= 1, "reload count visible");
        // 换装后新域 GameMain.Configure 已跑：behaviours 列表可拉（38 个类型）
        auto listFn = (int (*)(char*, int))GetExport("lemon_behaviours_list");
        char buf[4096];
        int n = listFn ? listFn(buf, (int)sizeof buf) : -1;
        Expect(n == 38, "behaviours list after hot reload (+M11/M15/F-08.2/T3/b1/b2/T3c/T3d/A档tween/T5存档档/b3c UI/M6c b2 audio/M7c b1 fx/M7c b7 scene/M7c b8 async/b11 H1 stale/b11 R-a1 multi-slot/M8 b1 light/M8 b13 aname/M8 b15c animfin/M8.5 b1 fieldmeta/M8.5 b4 assetref/M8.5 批⑪ sdkguard/async-retire/M8.5 批⑬ loading-apply/M9 批② tilemap probes/M9 批⑧ uibulk probe/M10 批② uibind probe/M12 批② ysort probe)");
        // M4.6 回归（用户实测闪退根因）：相对路径进 dm_reload 曾抛 ArgumentException
        // 逃逸 UnmanagedCallersOnly → coreclr abort。拦截层必须转 0 返回且进程存活
        // （本断言能跑到 = 进程没死）。换装失败后旧域已弃——再换一次真路径恢复。
        Expect(reloadFn("./not/absolute.dll", &leaks, &collected) == 0,
               "dm reload relative path contained (no abort)");
        Expect(reloadFn(LEMON_SCRIPT_DIR "/TestScript.dll", &leaks, &collected) == 1,
               "dm reload recovers after contained failure");
        Expect(lemonDmTick(0.1f) == (double)0.1f, "recovered domain ticks");
    }
}


void TestBatchSystem() {
    using namespace lemon::ecs;
    // 档②：ScriptHost 装配用户程序集 → World 注入 → #14 域线程执行 → 精确断言
    Expect(g_sh.LoadUserAssembly(LEMON_SCRIPT_DIR "/TestScript.dll"), "load user assembly");
    {
        auto diagS = (int (*)(unsigned char*, int))GetExport("lemon_diag_scripting");
        char info[256] = {};
        diagS((unsigned char*)info, (int)sizeof info - 1);
        std::printf("script-tests: [diag] scripting: %s", info);
    }
    std::printf("script-tests: [diag] batch systems = %u\n", g_sh.BatchSystemCount());
    Expect(g_sh.BatchSystemCount() == 5,
           "five batch systems registered (+D5 BurstSpawn, +批⑪ FlakyBatch 禁用复活, +E3 Quad 4 组件)");

    auto runSim = [&](uint64_t seed) {
        WorldDesc d;
        d.threadCount = 1;
        d.seed = seed;
        World w(d);
        Scene& s = w.CreateScene("BatchT");
        w.SetActiveScene(&s);
        w.SetScriptBackend(&g_sh);
        w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
        w.Pipeline().ResolveOrder();

        for (int i = 0; i < 100; i++) {
            Entity e = s.Create();
            s.Emplace<Velocity>(e, Velocity{{1.0f, 0.5f}});
            if (i < 30) {
                s.Emplace<Projectile>(e); // 30 个双组件实体（AND 查询）
                // E3：四组件实体（Projectile+Velocity+Transform2D+Meta）→ Quad 查询
                s.Emplace<Transform2D>(e);
                s.Emplace<Meta>(e);
            }
        }
        for (int step = 0; step < 4; step++) w.Step(0.25f);

        int velChecked = 0, projChecked = 0, quadChecked = 0;
        for (auto [e, v] : s.View<Velocity>().each()) {
            (void)e;
            Expect(v.v.x == 61.0f, "velocity x == 1 + 4*15");
            Expect(v.v.y == 0.5f, "velocity y untouched");
            ++velChecked;
        }
        for (auto [e, pr] : s.View<Projectile>().each()) {
            (void)e;
            Expect(pr.age == 1.0f, "projectile age == 4*0.25");
            ++projChecked;
            // E3：Quad 系统的 4 组件查询每步 +1 → 4
            if (s.Get<Meta>(Scene::FromEntt(e)).layer == 4) ++quadChecked;
        }
        Expect(velChecked == 100, "all velocities iterated");
        Expect(projChecked == 30, "AND query matched 30");
        Expect(quadChecked == 30, "4-component query matched 30 and wrote Meta.layer");
        return ComputeStateHash(s);
    };

    uint64_t h1 = runSim(1234);
    uint64_t h2 = runSim(1234);
    Expect(h1 == h2, "script batch deterministic (same seed, same hash)");
    uint64_t h3 = runSim(9999);
    (void)h3; // 不同种子路径仅执行（哈希值本身与种子无强绑定，不做不等断言）

    // ---- M7a 批③ D5 护栏（评审 §D5）：批量帧窗口内爆量 Spawn → 池重分配 →
    // stale fail-stop。三断言：置位计数 >0 / 生成照常落地（fail-stop 跳的是剩余
    // 块不是生成本身）/ 后续帧零误报 + 世界稳定。
    {
        using namespace lemon::ecs;
        lemon::scripting::ResetBatchStaleMarkCount();
        WorldDesc d;
        d.threadCount = 1;
        d.seed = 4242;
        World w(d);
        Scene& s = w.CreateScene("D5Burst");
        w.SetActiveScene(&s);
        w.SetScriptBackend(&g_sh);
        w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
        w.Pipeline().ResolveOrder();
        // 70 个标记实体（Transform2D+StatusEffects）= 2 个满步长块——BurstSpawn
        // 首块首实体爆 1000 只，Transform2D 池必越容量重分配（首块之后的块 =
        // 悬垂跳过对象）
        for (int i = 0; i < 70; i++) {
            Entity e = s.Create();
            s.Emplace<Transform2D>(e, Transform2D{{(float)i, 0}});
            s.Emplace<StatusEffects>(e);
        }
        w.Step(0.25f);
        Expect(lemon::scripting::BatchStaleMarkCount() >= 1,
               "D5: in-window burst spawn marks batch stale");
        Expect(s.AliveCount() == 70 + 3000, "D5: spawns land, remaining blocks skipped not spawned");
        w.Step(0.25f);
        w.Step(0.25f);
        Expect(lemon::scripting::BatchStaleMarkCount() == 1, "D5: subsequent frames clean");
        Expect(s.AliveCount() == 70 + 3000, "D5: world stable after stale frame");
    }
}


void TestEventBridge() {
    using namespace lemon::ecs;
    // M3-4：C++ 入队 Hit → C# 订阅者（同帧）→ C# push Custom → 下一帧 sink 收到
    auto receivedFn = (int (*)(int))GetExport("lemon_events_received");
    Expect(receivedFn != nullptr, "events exports resolved");

    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("EvtT");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().ResolveOrder();

    int customSeen = 0, badUser = 0;
    w.SetEventSink([&](World&, const EventPacket& p) {
        if (p.type == GameEvent::Custom) {
            ++customSeen;
            if (p.user != 42) ++badUser;
        }
    });

    for (int i = 0; i < 3; i++) {
        EventPacket p{};
        p.type = GameEvent::Hit;
        p.src = Entity{(uint64_t)(i + 1)};
        w.Events().Push(p);
    }
    w.Step(0.25f); // C# 收 3 Hit、push 3 Custom（pending）；sink 尚未收到 Custom
    Expect(receivedFn((int)GameEvent::Hit) == 3, "C# received 3 Hit same frame");
    w.Step(0.25f); // #15 拉取 3 Custom 入队 → sink + C# 同帧收到
    Expect(customSeen == 3 && badUser == 0, "sink received 3 Custom (user=42)");
    Expect(receivedFn((int)GameEvent::Custom) == 3, "C# received 3 Custom");
    Expect(w.Events().Size() == 0, "queue drained");
}


void TestBehaviourAndStructuralOps() {
    using namespace lemon::ecs;
    // M3-5/6：命令缓冲（Create+AddComponent+AttachScript 占位链）→ 生命周期 → 自毁
    auto opsSubmit = (void (*)(unsigned char, unsigned char, uint64_t))GetExport("lemon_ops_submit");
    auto behAttached = (int (*)())GetExport("lemon_behaviours_attached");
    Expect(opsSubmit && behAttached, "ops/behaviour exports resolved");

    // M5 清障①：Time 属于"一局"——本测试 = 新的一局（前面 TestBatch/EventBridge 已把
    // FrameCount 推走；不归零则 TimeProbe 的 FrameCount==1 永不命中，编辑器同语义）
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    Expect(timeResetFn != nullptr, "lemon_time_reset exported");
    timeResetFn();

    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("BehT");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().ResolveOrder();

    // sink 记录 behaviour 生命周期回报（Custom 100=Awake 101=Start 102=OnDestroy 201=Update2 读组件）
    // M5 清障①：TimeProbe 回报 250/500/3（DeltaTime/Time/FrameCount × 精确值，见类注释）
    int awake = 0, start = 0, destroy = 0, readBack = 0;
    int timeDt = 0, timeSum = 0, timeFrames = 0;
    w.SetEventSink([&](World&, const EventPacket& p) {
        if (p.type != GameEvent::Custom) return;
        if (p.user == 100) ++awake;
        else if (p.user == 101) ++start;
        else if (p.user == 102) ++destroy;
        else if (p.user == 201) readBack = 1; // 精确匹配（250 语义 = dt×1000，勿用区间判定）
        else if (p.user == 250) ++timeDt;
        else if (p.user == 500) ++timeSum;
        else if (p.user == 3) ++timeFrames;
    });

    // 命令流：Create(占位) → AddComponent<Transform2D>(占位) → AttachScript(占位, typeId 0)
    //（模拟脚本 API：SceneOps.Create/AddComponent/AttachScript —— 走同一条 pending 队列）
    opsSubmit(0, 0, 0x8000000000000001ull); // Create（entity 字段=占位符）
    opsSubmit(2, (unsigned char)0 /*Transform2D id*/, 0x8000000000000001ull);
    opsSubmit(4, 0 /*CountingBehaviour typeId*/, 0x8000000000000001ull);
    // M5 清障①：同帧挂 TimeProbe（typeId 3，表尾注册序；无组件——Update 只读 Time）
    opsSubmit(0, 0, 0x8000000000000002ull);
    opsSubmit(4, 3 /*TimeProbeBehaviour typeId*/, 0x8000000000000002ull);

    w.Step(0.25f); // Essential 应用（Awake）→ #14（Start + Update1：Time 帧1 报 250）→ #15
    Expect(behAttached() == 2, "behaviours attached (Counting + TimeProbe)");
    // 帧首已建实体 + 组件：直接查场景
    int withTransform = 0;
    for (auto [e, t] : s.View<Transform2D>().each()) { (void)e; (void)t; ++withTransform; }
    Expect(withTransform == 1, "structural op created entity + component");

    w.Step(0.25f); // Counting Update2：读组件（报 201）+ Destroy 命令；TimeProbe 帧2 报 500
    w.Step(0.25f); // Counting 应用 Destroy（OnDestroy）；TimeProbe 帧3 报 3 + Destroy 命令
    w.Step(0.25f); // TimeProbe 应用 Destroy；#15 派发帧3 事件（sink 收齐 3）
    Expect(awake == 1 && start == 1 && destroy == 1, "lifecycle Awake/Start/OnDestroy once each");
    Expect(readBack == 1, "behaviour read Transform2D via native api (scale.x default 1)");
    Expect(timeDt == 1 && timeSum == 1 && timeFrames == 1,
           "Time: DeltaTime=0.25 / Time=0.5@f2 / FrameCount=3 reported exactly");
    Expect(behAttached() == 0, "behaviours detached");
    uint32_t alive = s.AliveCount();
    Expect(alive == 0, "entities destroyed via structural op");

    // M5 清障①（续）：lemon_time_reset（编辑器重进 Play 路径）→ 新一局 Time 从零
    timeResetFn();
    {
        World w2(d);
        Scene* s2 = &w2.CreateScene("BehT2");
        w2.SetActiveScene(s2);
        w2.SetScriptBackend(&g_sh);
        w2.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
        w2.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
        w2.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
        w2.Pipeline().ResolveOrder();
        int dtSeenAgain = 0;
        w2.SetEventSink([&](World&, const EventPacket& p) {
            if (p.type == GameEvent::Custom && p.user == 250) ++dtSeenAgain;
        });
        opsSubmit(0, 0, 0x8000000000000003ull); // Create + Attach TimeProbe（新一局）
        opsSubmit(4, 3, 0x8000000000000003ull);
        for (int i = 0; i < 3; i++) w2.Step(0.25f); // 帧1 重新报 250（FrameCount 从 1 重计）
        Expect(dtSeenAgain == 1, "time reset: new session restarts at FrameCount 1");
    }
}

// 批⑪ H1（review 2026-10-09 #H1）：失效实体句柄三闸端到端——StaleHandleProbeBehaviour
// （typeId 22，表尾注册序）帧1 Spawn target / 帧2 Destroy / 帧3 stale 三连（帧3
// Essential 应用 op1 + #17 提交后即死；C# 侧 SetComponent=write 闸 + AddComponent
// 值组件=op2 闸 + AddComponent 脚本=op4→AttachBehaviour 闸）/ 帧4 健康标记。
// 事件号 1871-1874（b11a review F1：避 SceneProbe 1800-1819 撞段）。断言：标记序
// 1871→1874 各恰一次 + 终局场景
// AliveCount==0 且 Velocity/ScriptBox/Transform2D 三视图计数全零——无闸时 Release
// 恰好把幽灵注进这三个池（D1 口径：红字 WARN + 默认值，不炸不注）。
// 批⑪ R-a1（b11c review）：多槽实体销毁序对拍——M12 Detach 索引化执行序必须 =
// 槽注册序升序（降序 Sort+倒序循环）；曾因 Sort 方向叠加返转（升序 Sort+倒序循环
// = 降序执行）破坏回放确定性。事件号 1881(A,typeId 23)→1882(B,typeId 24)，
// 断言到达序严格先 A 后 B（覆盖 M11 批量销毁段 + M12 索引化组合链）。
void TestMultiSlotDestroyOrder() {
    using namespace lemon::ecs;
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    timeResetFn(); // Time 属于"一局"——fc==1 编排依赖归零

    auto opsSubmit = (void (*)(unsigned char, unsigned char, uint64_t))GetExport("lemon_ops_submit");
    Expect(opsSubmit != nullptr, "ops export resolved");

    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("MultiSlot");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().ResolveOrder();

    int seq = 0, seqA = 0, seqB = 0;
    w.SetEventSink([&](World&, const EventPacket& p) {
        if (p.type != GameEvent::Custom) return;
        ++seq;
        if (p.user == 1881) seqA = seq;
        else if (p.user == 1882) seqB = seq;
    });

    // 驱动经占位链挂载（typeId 25，表尾注册序）
    opsSubmit(0, 0, 0x8000000000000001ull);
    opsSubmit(4, 25, 0x8000000000000001ull);

    for (int i = 0; i < 8; i++) w.Step(0.25f); // fc1..8：spawn/挂载/销毁/OnDestroy×2/收工

    Expect(seqA > 0 && seqB > 0, "multi-slot: both OnDestroy fired (A and B)");
    Expect(seqA < seqB, "multi-slot destroy order: slot order ascending (A before B)");

    int sb = 0;
    for (auto [e, c] : s.View<lemon::scripting::ScriptBox>().each()) { (void)e; (void)c; ++sb; }
    Expect(sb == 0, "multi-slot: clean teardown (no residual ScriptBox)");
}

// M8 批①：Light2D/BlobShadow2D 数据面全链（LightProbeBehaviour typeId 26 装配
// ——门面 Add/Get/Set/Remove + op2/op3 结构命令）。断言：C++ emplace 默认值到达
// 池（引擎侧对拍 Point/白/enabled）/ op2 整写落地（Spot/染色/强度）/ op3 移除
// 生效 / **ComputeStateHash 随光照数据入流出哈希**（组件注册入哈希流 ⇒ 三档
// 金回放一次性重录口径的桥侧证据，ADR-019 后果与风险）+ 销毁后回空场基准。
void TestLightSdk() {
    using namespace lemon::ecs;
    auto opsSubmit = (void (*)(unsigned char, unsigned char, uint64_t))GetExport("lemon_ops_submit");
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    Expect(opsSubmit && timeResetFn, "ops/time exports resolved (light)");
    timeResetFn(); // LightProbe 按 FrameCount 分段

    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("LightT");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    // FixedTick 段注册序 = 执行序（TestTweenSdk 同款；批③ 增 TweenSystem——DayNight
    // 双补间推进。DestroyCommit 为 Essential 段帧首跑，与本注册序无关）
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<TweenSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().ResolveOrder();

    const uint64_t h0 = ComputeStateHash(s);
    int mark = 0;
    w.SetEventSink([&](World&, const EventPacket& p) {
        if (p.type == GameEvent::Custom && p.user >= 1900 && p.user < 1920)
            mark = (int)p.user - 1900;
    });
    opsSubmit(0, 0, 0x800000000000C001ull);                 // Create
    opsSubmit(2, 0 /*Transform2D*/, 0x800000000000C001ull); // 组件在场 = 哈希非平凡
    opsSubmit(4, 26 /*LightProbeBehaviour*/, 0x800000000000C001ull);

    w.Step(0.25f); // 帧1：Add 两组件（命令提交，帧2 首应用）
    Expect(mark == 0, "probe f1 ran (add submitted)");
    w.Step(0.25f); // 帧2：C++ 默认对拍（探针 C# 读回 mark 证）+ SetComponent 即时整写
    // mark 值域：1910 + (cpp 默认对 1 / blob 默认对 2)——全对 = 13
    Expect(mark == 13, "probe f2: cpp defaults read from C# (point/white/enabled + blob)");
    {
        // SetComponent = NativeWrite 即时 memcpy（ScriptHost NativeWrite）——帧2 末
        // 池里已是显式整写值（镜像坑规避路径的引擎侧对拍；非暂存命令）
        auto lv = s.View<Light2D>();
        auto bv = s.View<BlobShadow2D>();
        Expect(lv.size() == 1 && bv.size() == 1, "both components reached pools");
        const Light2D* l = nullptr;
        const BlobShadow2D* b = nullptr;
        for (auto [e, c] : lv.each()) { (void)e; l = &c; }
        for (auto [e, c] : bv.each()) { (void)e; b = &c; }
        Expect(l && l->type == kLightTypeSpot && l->blend == kLightBlendScreen &&
                   l->color == 0x66AAFFFFu && std::fabs(l->intensity - 2.5f) < 1e-6f &&
                   (l->flags & kLightEnabled),
               "immediate whole-write landed in pool (pitfall-avoiding path)");
        Expect(b && std::fabs(b->radius - 48.0f) < 1e-6f &&
                   std::fabs(b->aspect - 1.5f) < 1e-6f,
               "blob whole-write landed in pool");
    }
    w.Step(0.25f); // 帧3：探针 C# 读回整写持久 + Remove 提交（op3 暂存，帧4 首应用）
    // mark 值域：1912 + (整写落地 1 / remove 受理 2)——全对 = 15
    Expect(mark == 15, "probe f3: op2 whole-write landed + remove submitted");
    const uint64_t hLit = ComputeStateHash(s);
    Expect(hLit != h0, "light component data enters state hash (re-record rationale)");
    w.Step(0.25f); // 帧4：op3 应用（灯移除）+ 批③ 门面拍一（SetOpacity 即时 / 环境光暂存）
    // mark 值域：1914 + (SetOpacity 落 1 / 首拍暂存 2)——全对 = 17
    Expect(mark == 17, "probe f4: blob opacity via facade + SetGlobalAmbient first beat staged");
    Expect(s.View<Light2D>().size() == 0 && s.View<BlobShadow2D>().size() == 1,
           "light removed, blob survives (facade opacity write in pool)");
    {
        // SetOpacity = 即时整写：池内 0.75 → 0.25（Lighting.BlobShadow 门面引擎侧对拍）
        const BlobShadow2D* b = nullptr;
        for (auto [e, c] : s.View<BlobShadow2D>().each()) { (void)e; b = &c; }
        Expect(b && std::fabs(b->opacity - 0.25f) < 1e-6f,
               "facade BlobShadow.SetOpacity landed immediately");
    }
    w.Step(0.25f); // 帧5：op2 应用（引擎 C++ 默认值落场：Point/白/启用）→ 门面拍二整写 + 开关翻转 + 昼夜发启
    // mark 值域：1916 + (环境光落地 1 / 开关翻转 2)——全对 = 19
    Expect(mark == 19, "probe f5: SetGlobalAmbient second beat landed + toggle bits");
    {
        // 门面整写的引擎侧对拍：Global/启用 + 强度已落地（0.4）且被昼夜补间当拍
        // 首写推移（TweenSystem 同拍 >0.4——发启即生效语义的顺带证据）
        const Light2D* l = nullptr;
        for (auto [e, c] : s.View<Light2D>().each()) { (void)e; l = &c; }
        Expect(l && l->type == kLightTypeGlobal && (l->flags & kLightEnabled) &&
                   l->intensity > 0.4f && l->intensity <= 0.8f,
               "facade ambient whole-write landed in pool (pitfalls avoided; tween in flight)");
    }
    w.Step(0.25f); // 帧6-7：昼夜双补间推进（当 tick 首写 + 每拍渐变；0.75s 在途）
    w.Step(0.25f);
    {
        const Light2D* l = nullptr;
        for (auto [e, c] : s.View<Light2D>().each()) { (void)e; l = &c; }
        Expect(l && l->intensity > 0.4f && l->intensity < 0.8f,
               "day-night tween in flight (partial intensity between beats)");
    }
    w.Step(0.25f); // 帧8：补间恰完（发启帧5 + 四拍 0.25 = 1.0s，终值本拍写入）
    w.Step(0.25f); // 帧9：缓冲拍（探针无动作）
    w.Step(0.25f); // 帧10：探针断言昼夜落地
    // mark 值域：1918 + (落地 1)——对 = 19
    Expect(mark == 19, "probe f10: day-night color+intensity tweens landed");
    {
        const Light2D* l = nullptr;
        for (auto [e, c] : s.View<Light2D>().each()) { (void)e; l = &c; }
        Expect(l && std::fabs(l->intensity - 0.8f) < 1e-4f && l->color == 0xFFFF8C78u,
               "day-night final values in pool (color byte-channel tween exact)");
    }
    w.Step(0.25f); // 帧11：自毁提交 → 帧落地
    w.Step(0.25f);
    Expect(ComputeStateHash(s) == h0, "scene back to empty after destroy (light)");
}

void TestStaleHandleSdk() {
    using namespace lemon::ecs;
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    Expect(timeResetFn != nullptr, "lemon_time_reset exported");
    timeResetFn(); // Time 属于"一局"——fc==1 编排依赖归零

    auto opsSubmit = (void (*)(unsigned char, unsigned char, uint64_t))GetExport("lemon_ops_submit");
    Expect(opsSubmit != nullptr, "ops export resolved");

    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("StaleT");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().ResolveOrder();

    int m1871 = 0, m1872 = 0, m1873 = 0, m1874 = 0;
    w.SetEventSink([&](World&, const EventPacket& p) {
        if (p.type != GameEvent::Custom) return;
        if (p.user == 1871) ++m1871;
        else if (p.user == 1872) ++m1872;
        else if (p.user == 1873) ++m1873;
        else if (p.user == 1874) ++m1874;
    });

    // 探针经占位链挂载（typeId 22）
    opsSubmit(0, 0, 0x8000000000000001ull);
    opsSubmit(4, 22, 0x8000000000000001ull);

    for (int i = 0; i < 7; i++) w.Step(0.25f); // fc1..7：编排 + stale 三连 + 自毁落地

    Expect(m1871 == 1 && m1872 == 1, "stale probe: target created (non-zero handle) + destroy queued");
    Expect(m1873 == 1, "stale probe: trio survived (no exception/crash through gate)");
    Expect(m1874 == 1, "stale probe: healthy frame after stale calls");

    // 无幽灵：三池计数全零（无闸时 SetComponent 注 Velocity、AttachScript 注
    // ScriptBox、且幽灵实体永不清除——视图计数会卡 1）
    int vel = 0, sb = 0, tf = 0;
    for (auto [e, c] : s.View<Velocity>().each()) { (void)e; (void)c; ++vel; }
    for (auto [e, c] : s.View<lemon::scripting::ScriptBox>().each()) { (void)e; (void)c; ++sb; }
    for (auto [e, c] : s.View<Transform2D>().each()) { (void)e; (void)c; ++tf; }
    Expect(vel == 0, "no ghost Velocity injected by stale SetComponent/AddComponent");
    Expect(sb == 0, "no ghost ScriptBox injected by stale AttachScript");
    Expect(tf == 0, "no ghost Transform2D (target destroyed cleanly)");
    Expect(s.AliveCount() == 0, "stale probe: scene empty at end (probe self-destroyed)");

    // C++ 侧第二组：对已销毁实体直接走命令流（真实 stale id 非占位）——覆盖
    // ApplyStructural case2/case4 的 Alive 闸在非 C# 发起路径下同样成立
    {
        Entity victim = s.Create();
        s.Emplace<Transform2D>(victim);
        s.Destroy(victim);
        s.CommitDestroys();
        const uint64_t stale = victim.id; // 版本已 bump = 失效句柄
        const ComponentRegistry& reg = ComponentRegistry::Instance();
        const ComponentMeta* velMeta = reg.Find("Velocity");
        Expect(velMeta != nullptr, "Velocity in registry");
        opsSubmit(2, (unsigned char)velMeta->id, stale); // op2 AddComponent on stale
        opsSubmit(4, 22, stale);                         // op4 AttachScript on stale
        w.Step(0.25f);
        int vel2 = 0, sb2 = 0;
        for (auto [e, c] : s.View<Velocity>().each()) { (void)e; (void)c; ++vel2; }
        for (auto [e, c] : s.View<lemon::scripting::ScriptBox>().each()) { (void)e; (void)c; ++sb2; }
        Expect(vel2 == 0 && sb2 == 0, "cpp-side stale ops dropped by Alive gates");
        Expect(s.AliveCount() == 0, "no entity resurrected by stale ops");
    }
}

// M6c 批②：Lemon.Audio 全 API 面（AudioProbeBehaviour typeId 18 装配——静音引擎 +
// guid 0x1111 单 clip + resolver）。断言：staging 返回值语义（Play/PlayAt 非零、
// 坏 guid = 0）/ Stop 真值序（已提交真、二次假）/ MasterVolume 往返（D6）/
// BGM 槽引擎侧对拍（受理 → 硬切释放）/ StopAll 清场；**ComputeStateHash 跨帧
// 逐位不变** = 音频调用零哈希面的机械反例（零重录纪律，09 §6.8）。
void TestAudioSdk() {
    using namespace lemon::ecs;
    auto opsSubmit = (void (*)(unsigned char, unsigned char, uint64_t))GetExport("lemon_ops_submit");
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    Expect(opsSubmit && timeResetFn, "ops/time exports resolved");
    timeResetFn(); // 本测试 = 新一局（AudioProbe 按 FrameCount 分段）

    lemon::audio::AudioEngine eng;
    Expect(eng.Init({.forceSilent = true}), "silent engine for audio sdk test");
    eng.SetRetriggerCooldown(0); // 探针同帧同 clip 连发 Play+PlayAt（API 语义断言）——节流让路
    std::vector<int16_t> pcm(4800 * 2, 4000); // 0.1s 恒幅
    const uint32_t clip = eng.RegisterClip(std::move(pcm), 2, 4800, 0, 0);
    struct AudCtx {
        uint32_t clip;
    } actx{clip};
    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("AudT");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    // 最小管线（AudioSystem 必在——staging 命令的统一提交点）
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<AudioSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().ResolveOrder();
    w.SetAudioBackend(&eng,
                      [](uint64_t g, void* p) -> uint32_t {
                          return g == 0x1111ull ? static_cast<AudCtx*>(p)->clip : 0;
                      },
                      &actx);
    w.SetAudioListener({{0, 0}, 640.0f});

    const uint64_t h0 = ComputeStateHash(s); // 空场基准
    int mark1 = 0, mark2 = 0, mark3 = 0;
    w.SetEventSink([&](World&, const EventPacket& p) {
        if (p.type != GameEvent::Custom) return;
        // review 2026-10-02 #22：AudioProbe 号段迁 1500..1559（原 1300..1307 与
        // AnimFx 1300/1400 撞段且 mark3 无上界会误收 1400）
        if (p.user >= 1500 && p.user < 1520) mark1 = (int)p.user - 1500;
        else if (p.user >= 1520 && p.user < 1540) mark2 = (int)p.user - 1520;
        else if (p.user >= 1540 && p.user < 1560) mark3 = (int)p.user - 1540;
    });

    opsSubmit(0, 0, 0x800000000000A001ull);            // Create
    opsSubmit(2, 0 /*Transform2D*/, 0x800000000000A001ull); // 组件在场 = 哈希非平凡
    opsSubmit(4, 18 /*AudioProbeBehaviour*/, 0x800000000000A001ull);

    w.Step(0.25f); // 帧1：Play/PlayAt/Bgm + 坏 guid
    Expect(mark1 == 7, "probe f1: play+at nonzero, bad guid zero");
    Expect(w.Audio().bgmVoice() != 0, "bgm slot occupied (accepted)");
    Expect(eng.ActiveVoiceCount() == 3, "play + playat + bgm voices active");
    const uint64_t h1 = ComputeStateHash(s); // 探针实体 + Transform 在场

    w.Step(0.25f); // 帧2：Stop 真 + MasterVolume/组音量写 + StopBgm(0) 硬切
    Expect(mark2 == 1, "probe f2: stop submitted voice true");
    Expect(w.Audio().bgmVoice() == 0, "bgm slot released (hard stop)");
    Expect(eng.ActiveVoiceCount() == 1, "only playat remains after stops");
    // review 2026-10-02 #23：SDK 组音量桥首覆盖（NativeAudioSetGroupVolume 此前
    // 经脚本零覆盖）
    Expect(std::fabs(eng.GroupVolume(lemon::audio::Group::Bgm) - 0.25f) < 1e-6f,
           "group volume bridge applied via C# staging");
    Expect(ComputeStateHash(s) == h1,
           "audio calls never touch state hash (zero-replay counterexample)");

    w.Step(0.25f); // 帧3：二次 Stop 假 + MasterVolume 读回 + Paused 置真 + 挂起出生
    Expect(mark3 == 7, "probe f3: second stop false + master roundtrip + paused loop issued");
    // review 2026-10-02 #34：D5 Paused 的 C# staging→命令落地链（此前只演练未断言）
    Expect(w.Audio().pausedStaged(), "paused staged flag landed via C# command");
    Expect(eng.ActiveVoiceCount() == 2,
           "paused Bgm loop occupies slot alongside playat oneshot");

    w.Step(0.25f); // 帧4：Paused getter 读回（#71 桥首覆盖）+ 复位 + StopAll 清场 + 自毁
    Expect(mark3 == 13, "probe f4: Paused getter reads engine state true (bridge #71)");
    Expect(!w.Audio().pausedStaged(), "pause released via C# command");
    Expect(eng.ActiveVoiceCount() == 0, "stopall cleared engine voices");
    w.Step(0.25f); // 销毁提交 + 派发
    Expect(ComputeStateHash(s) == h0, "scene back to empty after destroy");
}

// M7c 批①：Lemon.Fx 表现升级全 API 面（FxProbeBehaviour typeId 19 装配——动效
// FxStyle / 贴图血条 FxBarSkin（假 guid 白精灵降级）/ Crit/Miss 糖 / 旧签名并存）。
// 断言：Fx 通道被写入（引擎侧对拍 TextCount/BarCount——升级面真实到达通道）+
// **ComputeStateHash 跨帧逐位不变**（新参数全开调用零哈希面——表现层永不入回放
// 在 S2/S3/S4 扩张后仍锁死；TestAudioSdk 同款机械反例）。
void TestFxSdk() {
    using namespace lemon::ecs;
    auto opsSubmit = (void (*)(unsigned char, unsigned char, uint64_t))GetExport("lemon_ops_submit");
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    Expect(opsSubmit && timeResetFn, "ops/time exports resolved (fx)");
    timeResetFn(); // FxProbe 按 FrameCount 分段

    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("FxT");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().ResolveOrder();

    const uint64_t h0 = ComputeStateHash(s);
    int mark = 0;
    w.SetEventSink([&](World&, const EventPacket& p) {
        if (p.type == GameEvent::Custom && p.user >= 1700 && p.user < 1720)
            mark = (int)p.user - 1700;
    });
    opsSubmit(0, 0, 0x800000000000B001ull);                // Create
    opsSubmit(2, 0 /*Transform2D*/, 0x800000000000B001ull); // 组件在场 = 哈希非平凡
    opsSubmit(4, 19 /*FxProbeBehaviour*/, 0x800000000000B001ull);

    w.Step(0.25f); // 帧1：新参数全开全家桶（动效/贴图/糖）+ 旧签名
    Expect(mark == 1, "probe f1 ran");
    Expect(w.Fx().TextCount() == 4, "fx: styled+crit+miss+legacy texts in channel");
    Expect(w.Fx().BarCount() == 1, "fx: skinned+legacy bars collapse to one entity slot");
    const FxBar* fb = nullptr;
    for (const FxBar& b : w.Fx().Bars())
        if (b.entity != 0) fb = &b;
    Expect(fb && fb->lagColor == 0xFFE0F0F0u && fb->height == 6.0f &&
               fb->bgSpriteId == 0 && fb->fgSpriteId == 0,
           "fx: skin fields landed (fake guid -> white sprite fallback)");
    const uint64_t h1 = ComputeStateHash(s); // 探针实体 + Transform 在场
    w.Step(0.25f); // 帧2：自毁提交
    Expect(ComputeStateHash(s) == h1,
           "fx upgraded calls never touch state hash (replay-immune counterexample)");
    w.Step(0.25f); // 销毁落地
    Expect(ComputeStateHash(s) == h0, "scene back to empty after destroy (fx)");
}

// M7c 批⑦：SceneManager 全链（LoadScene 路径/stem 式、四跳含同名重装、三事件
// 序/时序、DontDestroyOnLoad 幸存、Additive/坏名红字拒、Scene 查询面）。探针 =
// SceneProbeBehaviour（typeId 20），Mark 18xx；事件序断言在 C# 侧（log 全序对拍）。
void TestSceneSdk() {
    using namespace lemon::ecs;
    auto opsSubmit = (void (*)(unsigned char, unsigned char, uint64_t))GetExport("lemon_ops_submit");
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    Expect(opsSubmit && timeResetFn, "ops/time exports resolved (scene)");
    timeResetFn(); // SceneProbe 按 FrameCount 分段

    // 内存场景源（SetSceneSourceHooks 宿主实现：stem 与 "Scenes/<stem>.scene" 双键）
    static const std::map<std::string, std::string> kSceneDocs = {
        {"Main", R"({"schemaVersion":2,"name":"Main","entities":[{"components":{"Transform2D":{"pos":[1.0,2.0],"rot":0.0,"scale":[1.0,1.0]}}}]})"},
        {"Grass", R"({"schemaVersion":2,"name":"Grass","entities":[{"components":{"Transform2D":{"pos":[10.0,20.0],"rot":0.0,"scale":[1.0,1.0]}}}]})"},
        {"Volcano", R"({"schemaVersion":2,"name":"Volcano","entities":[{"components":{"Transform2D":{"pos":[30.0,40.0],"rot":0.0,"scale":[1.0,1.0]}}}]})"},
        {"Cave", R"({"schemaVersion":2,"name":"Cave","entities":[{"components":{"Transform2D":{"pos":[50.0,60.0],"rot":0.0,"scale":[1.0,1.0]}}},{"components":{"Transform2D":{"pos":[70.0,80.0],"rot":0.0,"scale":[1.0,1.0]}}}]})"},
    };
    lemon::scripting::SetSceneSourceHooks(
        {[](const char* nameOrPath, lemon::ecs::SceneSwitchRequest& out) -> bool {
            std::string key = nameOrPath ? nameOrPath : "";
            std::string stem = key;
            if (key.rfind("Scenes/", 0) == 0 && key.size() > 7 &&
                key.substr(key.size() - 6) == ".scene")
                stem = key.substr(7, key.size() - 7 - 6);
            const auto it = kSceneDocs.find(stem);
            if (it == kSceneDocs.end()) return false;
            out.name = it->first;
            out.path = "Scenes/" + it->first + ".scene";
            out.jsonText = it->second;
            out.mode = 0;
            return true;
        }});

    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("SceneT");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().AddSystem(std::make_unique<SceneSwitchSystem>()); // Essential（After DestroyCommit）
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().ResolveOrder();

    // F2：初始建档 + 打标（零未打标从第一帧成立；isLoaded=true——宿主同款）
    const uint32_t hMain = w.CreateSceneRecord("Main", "Scenes/Main.scene");
    if (lemon::ecs::World::SceneRecord* r = w.FindSceneRecord(hMain)) r->isLoaded = true;
    StampSceneMembership(s, hMain);
    w.SetActiveSceneHandle(hMain);

    int mark = 0;
    w.SetEventSink([&](World&, const EventPacket& p) {
        if (p.type == GameEvent::Custom && p.user >= 1800 && p.user < 1820)
            mark = (int)p.user - 1800;
    });
    opsSubmit(0, 0, 0x800000000000C001ull);                  // Create（ApplyStructural 打 active 标）
    opsSubmit(2, 0 /*Transform2D*/, 0x800000000000C001ull);
    opsSubmit(4, 20 /*SceneProbeBehaviour*/, 0x800000000000C001ull);

    w.Step(0.25f); // 帧1：初始查询面
    Expect(mark == 1, "scene: initial query face ok");
    w.Step(0.25f); // 帧2：自标 DDOL（根位）
    Expect(mark == 2, "scene: ddol marked");
    w.Step(0.25f); // 帧3：路径式请求入队
    Expect(mark == 3, "scene: load requested (path form)");
    w.Step(0.25f); // 帧4：Essential 换场（Grass）+ 探针断言事件三连
    Expect(mark == 4, "scene: hop1 events ordered+timed, queries ok");
    const uint32_t hGrass1 = w.ActiveSceneHandle();
    Expect(hGrass1 != hMain, "scene: hop1 active handle");
    w.Step(0.25f); // 帧5：Volcano
    Expect(mark == 5, "scene: hop2 ok (stem form, fresh handle)");
    w.Step(0.25f); // 帧6：Grass 同名重装 + 坏名拒
    Expect(mark == 6, "scene: reload ok (fresh handle), bad name rejected");
    w.Step(0.25f); // 帧7：坏名拒后世界不动 + Additive 拒
    Expect(mark == 7, "scene: bad name left world intact");
    w.Step(0.25f); // 帧8：Additive 拒后世界不动 + Cave 请求
    Expect(mark == 8, "scene: additive rejected, world intact");
    w.Step(0.25f); // 帧9：终态（12 事件全序 + DDOL 跨四跳 + 查询面）
    Expect(mark == 9, "scene: final state + full event log + ddol survivor");
    // 引擎面对拍：四跳后 active = Cave 新句柄、DDOL 系幸存 1（探针实体）、零孤组、
    // 档案 5 份（Main + Grass + Volcano + Grass + Cave——每载一档）
    Expect(w.ActiveSceneHandle() != hGrass1 && w.ActiveSceneHandle() != hMain,
           "scene: engine active handle progressed");
    Expect(w.SceneRecordCount() == 5, "scene: one record per load (handles never reused)");
    Expect(CountSceneGroup(s, lemon::ecs::kSceneHandleUnassigned) == 0, "scene: zero orphans");
    const std::vector<Entity> ddol = CollectDontDestroyOnLoadLineage(s);
    bool probeSurvived = ddol.size() == 1;
    if (probeSurvived) // 唯一 DDOL 幸存者 = 带脚本盒的探针实体（句柄值不写死）
        probeSurvived = s.Alive(ddol[0]) && s.TryGet<lemon::scripting::ScriptBox>(ddol[0]) != nullptr;
    Expect(probeSurvived, "scene: probe entity is the lone ddol survivor (root-bit)");
}

// M7c 批⑧：LoadSceneAsync C# 语义全链（AsyncSceneProbeBehaviour typeId 21；Mark
// 1851..1861）：直通激活 + progress 契约 + 门控 0.9/开门 + await 域线程续跑 +
// 单槽取代（被取代 completed 不推）+ Additive/坏名无效 op。引擎面对拍：档案数/
// 零孤组/终态 active/DDOL 幸存。进度单调性引擎面已由 SceneTests 钉（此处 C# 面）。
void TestSceneAsyncSdk() {
    using namespace lemon::ecs;
    auto opsSubmit = (void (*)(unsigned char, unsigned char, uint64_t))GetExport("lemon_ops_submit");
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    auto playResetFn = (void (*)())GetExport("lemon_play_reset");
    Expect(opsSubmit && timeResetFn && playResetFn,
           "ops/time/play-reset exports resolved (scene-async)");
    timeResetFn();   // AsyncSceneProbe 按 FrameCount 分段
    playResetFn();   // **新 World = 新一局**（编辑器重进 Play 同款）：清 SceneManager
                     // 句柄记忆化（否则上一测试世界的句柄 2/3/4 缓存把本世界同名号
                     // 误映射——TestSceneSdk 后首个再造档案的测试才会踩到的面）+ 清
                     // 上一世界遗留的 behaviour 实例（句柄重发跨域撞车，M5 批④ 同源）
    // 内存场景源已进程级注册（TestSceneSdk 的 kSceneDocs 同域复用——脚本侧
    // LoadSceneAsync 经同一条 SceneSourceHooks 寻址）

    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("SceneAsyncT");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().AddSystem(std::make_unique<SceneSwitchSystem>());
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().ResolveOrder();

    const uint32_t hMain = w.CreateSceneRecord("Main", "Scenes/Main.scene");
    if (lemon::ecs::World::SceneRecord* r = w.FindSceneRecord(hMain)) r->isLoaded = true;
    StampSceneMembership(s, hMain);
    w.SetActiveSceneHandle(hMain);

    int mark = 0;
    w.SetEventSink([&](World&, const EventPacket& p) {
        if (p.type == GameEvent::Custom && p.user >= 1850 && p.user < 1870)
            mark = (int)p.user - 1850;
    });
    opsSubmit(0, 0, 0x800000000000C021ull);                  // Create
    opsSubmit(2, 0 /*Transform2D*/, 0x800000000000C021ull);
    opsSubmit(4, 21 /*AsyncSceneProbeBehaviour*/, 0x800000000000C021ull);

    for (int f = 1; f <= 11; ++f) {
        w.Step(0.25f);
        Expect(mark == f, "scene-async: frame-by-frame contract holds at fc");
    }
    // 引擎面对拍：4 次装载（Volcano/Grass/Cave/Cave——被取代的 Volcano 不建档）
    // + Main 初始档 = 5 档；终态 Cave；零孤组；探针 DDOL 幸存
    Expect(w.SceneRecordCount() == 5, "scene-async: one record per completed load");
    Expect(w.FindSceneRecord(w.ActiveSceneHandle()) &&
                w.FindSceneRecord(w.ActiveSceneHandle())->name == std::string("Cave"),
           "scene-async: final active is Cave");
    Expect(CountSceneGroup(s, lemon::ecs::kSceneHandleUnassigned) == 0, "scene-async: zero orphans");
    Expect(CollectDontDestroyOnLoadLineage(s).size() == 1, "scene-async: probe ddol survivor");
}

// M5 批①：Time.Scale（native 表往返 + 缩放 dt 链到 Time.DeltaTime）与
// Lemon.Ui.Set（World RtUi 定长槽，C++ 侧读回断言）
void TestTimeScaleAndUiChannel() {
    using namespace lemon::ecs;
    auto opsSubmit = (void (*)(unsigned char, unsigned char, uint64_t))GetExport("lemon_ops_submit");
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    Expect(opsSubmit && timeResetFn, "ops/time exports resolved");
    timeResetFn(); // 本测试 = 新一局（ScaleUiProbe 按 FrameCount 分段）

    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("TsT");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().ResolveOrder();

    int sawSet = 0, sawDt = 0, sawReset = 0;
    w.SetEventSink([&](World&, const EventPacket& p) {
        if (p.type != GameEvent::Custom) return;
        if (p.user == 305) ++sawSet;      // 帧1：C# 读回 Scale=0.5 → 300+5
        else if (p.user == 525) ++sawDt;  // 帧2：缩放 DeltaTime 0.125 → 400+125
        else if (p.user == 610) ++sawReset; // 帧3：复位读回 1.0 → 600+10
    });

    opsSubmit(0, 0, 0x8000000000000004ull); // Create + Attach ScaleUiProbe（typeId 4 表尾）
    opsSubmit(4, 4, 0x8000000000000004ull);

    w.Step(0.25f); // 帧1：置 Scale=0.5、报 305
    Expect(sawSet == 1, "C# Time.Scale readback 0.5 (Custom 305)");
    Expect(w.TimeScale() == 0.5f, "native set: World.TimeScale == 0.5");

    w.Step(0.25f); // 帧2：DeltaTime = 0.25×0.5、报 525；Ui.Set("xp",...)
    Expect(sawDt == 1, "scaled DeltaTime 0.125 reached C# (Custom 525)");
    bool slotOk = w.RtUi().Count() == 1;
    if (slotOk) {
        const RtUiSlot& slot = w.RtUi().At(0);
        slotOk = std::strcmp(slot.key, "xp") == 0 &&
                 std::strcmp(slot.text, "LV3 45/120") == 0 &&
                 std::fabs(slot.frac - 0.45f) < 1e-5f;
    }
    Expect(slotOk, "ui slot key/text/frac written via Lemon.Ui.Set");

    w.Step(0.25f); // 帧3：复位 Scale=1、报 610、自毁命令
    w.Step(0.25f); // 应用销毁 + 派发
    Expect(sawReset == 1 && w.TimeScale() == 1.0f, "scale restored to 1.0 (Custom 610)");

    // 新 World 自清零（EnterPlay 同语义——编辑器每局新建 playWorld）
    {
        World w2(d);
        Expect(w2.RtUi().Count() == 0 && w2.TimeScale() == 1.0f,
               "fresh world: ui slots clear + scale 1");
    }
}

// M5 批②：WaveStart → C# 订阅 → Ui.Set 波次行（引擎事件→RT UI 最小闭环；
// WaveBannerBehaviour typeId 5 表尾注册，构造期 Subscribe）
void TestWaveStartToUi() {
    using namespace lemon::ecs;
    auto opsSubmit = (void (*)(unsigned char, unsigned char, uint64_t))GetExport("lemon_ops_submit");
    Expect(opsSubmit, "ops export resolved");

    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("Wav");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().ResolveOrder();

    opsSubmit(0, 0, 0x8000000000000005ull); // Create + Attach WaveBannerBehaviour（typeId 5）
    opsSubmit(4, 5, 0x8000000000000005ull);

    // 人工推 WaveStart 包（引擎侧 DirectorSystem 同款契约：[0]=波序号 [1]=计划数）
    EventPacket p{};
    p.type = GameEvent::WaveStart;
    p.payload[0] = 2.0f; // 第 3 波（0 起）
    p.payload[1] = 45.0f;
    w.Events().Push(p);

    w.Step(0.25f); // 帧末派发 → C# 订阅 → Ui.Set
    bool slotOk = w.RtUi().Count() == 1;
    if (slotOk) {
        const RtUiSlot& slot = w.RtUi().At(0);
        slotOk = std::strcmp(slot.key, "wave") == 0 &&
                 std::strcmp(slot.text, "WAVE 3 x45") == 0 && slot.frac < 0.0f;
    }
    Expect(slotOk, "WaveStart -> Ui.Set wave banner (key/text/text-only)");
}

// M5 批④：存档通道（SaveChannel 编解码/边界 + C# Save API 往返/Flush no-op）
// + HUD 着色槽/Clear + Input.Confirm 位。M10 批⑤ D8：卡片/CardPick 断言随
// RtUiCards 通道退役（更名自 TestSaveChannelAndUiCards——卡片/对话框呈现归
// RmlUi 文档线）。SaveUiProbeBehaviour typeId 6 表尾注册；Custom 编码见
// TestScript.cs 注释。
void TestSaveChannelAndUi() {
    using namespace lemon::ecs;
    // ---- 引擎侧单元：Encode/Decode 往返 + 边界（坏档拒绝/键长上限/cap 不足）----
    {
        SaveChannel ch;
        const uint8_t raw[4] = {1, 2, 3, 255};
        Expect(ch.Set("k0", raw, 4) && ch.Set("k1", "ab", 2), "save set entries");
        Expect(ch.GetLen("k0") == 4 && ch.GetLen("nope") == -1, "getlen hit/miss");
        uint8_t out[4] = {};
        Expect(ch.Get("k0", out, 4) == 4 && out[3] == 255, "get copies bytes");
        Expect(ch.Get("k0", out, 3) == -2, "get cap insufficient = -2");
        Expect(!ch.Set("", raw, 4), "empty key rejected");
        const std::vector<uint8_t> enc = ch.Encode();
        SaveChannel ch2;
        Expect(ch2.Decode(enc.data(), enc.size()) && ch2.GetLen("k0") == 4 &&
                   ch2.GetLen("k1") == 2,
               "encode/decode roundtrip");
        Expect(!ch2.Decode(enc.data(), enc.size() / 2), "corrupt (truncated) rejected");
        Expect(ch2.Remove("k0") && !ch2.Remove("k0") && ch2.Count() == 1, "remove once");
    }

    auto opsSubmit = (void (*)(unsigned char, unsigned char, uint64_t))GetExport("lemon_ops_submit");
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    Expect(opsSubmit && timeResetFn, "ops/time exports resolved");
    timeResetFn(); // 探针按 FrameCount 分段——本测试 = 新一局（批① 测试同款处理）

    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("SvC");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().ResolveOrder();

    int saw700 = 0, saw800 = 0, saw960 = 0;
    w.SetEventSink([&](World&, const EventPacket& p) {
        if (p.type != GameEvent::Custom) return;
        if (p.user == 700) ++saw700;
        else if (p.user == 801) ++saw800;
        else if (p.user == 965) ++saw960;
    });

    opsSubmit(0, 0, 0x8000000000000006ull); // Create + Attach SaveUiProbe（typeId 6 表尾）
    opsSubmit(4, 6, 0x8000000000000006ull);

    w.Step(0.25f); // 帧1：写档 + 着色槽 + Clear 删行
    Expect(saw700 == 1, "frame1 probe report (Custom 700)");
    Expect(w.Saves().GetLen("probe") == 7 && w.Saves().GetLen("raw") == 4,
           "C# Save.SetString/Set landed in World.Saves");
    bool slotOk = w.RtUi().Count() == 1;
    if (slotOk) {
        const RtUiSlot& slot = w.RtUi().At(0);
        slotOk = std::strcmp(slot.key, "hp") == 0 && slot.color == 0xFF30B0F0u &&
                 std::fabs(slot.frac - 0.68f) < 1e-5f;
    }
    Expect(slotOk, "colored ui slot (key/color/frac); tmp row cleared");

    w.Step(0.25f); // 帧2：读回
    Expect(saw800 == 1, "frame2 readback ok (Custom 801: string+bytes+HasKey)");
    InputState in{};
    in.buttons = 1ull << 5; // bit5 confirm（R 键语义）
    w.ApplyInput(in);

    w.Step(0.25f); // 帧3：Confirm + Flush(no-op) + 自毁
    Expect(saw960 == 1, "Input.Confirm bit5 reached C# (Custom 965)");
    w.Step(0.25f); // 销毁提交
}

// M5 批④后修（用户实测）：Stop→Play 后 Blade 每局递增——脚本域跨局残留。
// 根因：ExitPlay 弃 playWorld 时 C# 侧无人 Detach（Detach 只挂单实体 Destroy
// 命令路径），EnterPlay 对同实体 id（新世界确定性重排 = 同 id）再 Attach =
// 同实体双实例双 tick。修复 = lemon_play_reset（EnterPlay 期硬清实例/事件
// 订阅；Unity "Enter Play = 新域"同语义）。bench/回放不经该路径 = 金档零扰动。
void TestPlayDomainReset() {
    using namespace lemon::ecs;
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    auto attachedFn = (int (*)())GetExport("lemon_behaviours_attached");
    Expect(timeResetFn && attachedFn, "play-reset exports resolved");
    timeResetFn();

    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("PDR");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().ResolveOrder();

    int saw700 = 0, saw801 = 0, saw42 = 0;
    w.SetEventSink([&](World&, const EventPacket& p) {
        if (p.type != GameEvent::Custom) return;
        if (p.user == 700) ++saw700;
        else if (p.user == 801) ++saw801;
        else if (p.user == 42) ++saw42;
    });

    // 局1：装配探针（M6a 批⓪ 起 AttachBehaviour = 追加路径，同实体同类型唯一）
    Entity e = s.Create();
    g_sh.AttachBehaviour(w, s, e, 6);
    w.Step(0.25f); // 帧1
    Expect(attachedFn() == 1 && saw700 == 1, "session1: single instance reports once");

    // 同实体同类型重复挂载 = 双层拒绝（M6a 批⓪ 决策 4）：C++ AttachBehaviour 按
    // typeId 查重不追加槽，C# Behaviours.Attach 断言跳过。原泄漏复现（残留实例 +
    // 同实体 id 再 Attach = 双实例双 tick）在新不变量下不可达——检测面从
    // "双实例可观测"升级为"重复挂载被拒"，本段断言其确被拒绝。
    g_sh.AttachBehaviour(w, s, e, 6);
    Expect(attachedFn() == 1, "duplicate attach rejected: instance count stays 1");
    w.Step(0.25f); // 帧2：单实例照常 tick（读回报告 ×1）
    Expect(saw801 == 1, "single instance ticks once (Custom 801 x1)");

    // 修复：EnterPlay 序（Time 归零 → 域复位 → 重挂）
    g_sh.ResetPlayDomain();
    Expect(attachedFn() == 0, "play reset clears instances");
    timeResetFn();
    g_sh.AttachBehaviour(w, s, e, 6);
    Expect(attachedFn() == 1, "re-play: single instance (leak fixed)");
    w.Step(0.25f); // 新局帧1
    Expect(saw700 == 2, "re-play adds exactly one report (2 = 1+1)");

    // 静态订阅跨局存活（P2 批 2026-09-25 修复回归）：Configure 期
    // Events.Subscribe(Hit→Custom42) 不随 lemon_play_reset 清（原 Events.Reset
    // 误清 = Stop→Play 后静态链全哑）；实例级订阅由 ClearInstances 逐实例退订
    //（M15 Subscribe 助手路径另有专测）
    {
        EventPacket hit{};
        hit.type = GameEvent::Hit;
        w.Events().Push(hit);
        w.Step(0.25f); // C# 静态 handler 收 Hit → push Custom 42 入 pending
        w.Step(0.25f); // #15 拉取入队 → sink 收 42
        Expect(saw42 == 1, "static subscription survives play reset (Custom 42 x1)");
    }
    // M10 批⑤（SaveUiProbe 帧3 自毁）：销毁命令走**域级** SceneOps staging——本测试
    // 无后续帧冲刷，残留 destroy op 会混入下测首个 ApplyStructural（实体验证：AWN
    // 首实体 id 撞上 = 静默误销）。收尾先冲刷再清域。
    w.Step(0.25f);

    g_sh.ResetPlayDomain(); // 收尾自清：不让本测试实例泄给后续（进程内域共享）
    Expect(attachedFn() == 0, "post-test domain clean");
}

// M11：Attach/Destroy 期 native 窗口（修复前窗口只盖 TickBatch/DispatchEvents，
// Awake/OnDestroy 内 Ui.Set 静默空转）+ M12：结构命令 AddComponent/AttachScript
// 的 get-or-create（修复前无条件 Emplace = entt 池损坏）。
void TestAwakeWindowAndDoubleAdd() {
    using namespace lemon::ecs;
    auto opsSubmit =
        (void (*)(unsigned char, unsigned char, uint64_t))GetExport("lemon_ops_submit");
    auto attachedFn = (int (*)())GetExport("lemon_behaviours_attached");
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    Expect(opsSubmit && attachedFn && timeResetFn, "awake-window exports resolved");
    timeResetFn();

    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("AWN");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().ResolveOrder();

    // M11 attach：Awake 与 AttachBehaviour 同步执行 → 调用返回即应已写 RT UI
    //（修复前 g_world 未设 → NativeRtUiSet 早退，槽位为空）
    Entity e = s.Create();
    g_sh.AttachBehaviour(w, s, e, 7); // AwakeUiProbeBehaviour（表尾 typeId 7）
    bool aliveOk = w.RtUi().Count() == 1;
    if (aliveOk) {
        const RtUiSlot& slot = w.RtUi().At(0);
        aliveOk = std::strcmp(slot.key, "awake") == 0 &&
                  std::strcmp(slot.text, "alive") == 0 &&
                  std::fabs(slot.frac - 1.0f) < 1e-5f;
    }
    Expect(aliveOk, "Awake Ui.Set visible right after AttachBehaviour (M11 window)");
    const int attached0 = attachedFn();

    // M12 case4 → M6a 批⓪ 语义升级：AttachScript 结构命令对已带同类型 ScriptBox 的
    // 实体 = 幂等（槽层查重不追加 + C# Attach 断言拒双挂）。修复前的两个坑分别
    // 消解：无条件 Emplace = entt 池损坏（M12，TryGet 分支）；再挂一实例 = 双实例
    // 双 tick（决策 4，Attach 断言——实例数不增即证）
    opsSubmit(4, 7, e.id);
    w.Step(0.25f); // ApplyStructural 帧首应用
    Expect(s.TryGet<lemon::scripting::ScriptBox>(e) != nullptr &&
               attachedFn() == attached0,
           "AttachScript op idempotent on scripted entity: no double instance");

    // M12 case2：AddComponent 对已有组件重复提交 = no-op（修复前二次 emplace）
    const ComponentMeta* vel = ComponentRegistry::Instance().Find("Velocity");
    Expect(vel != nullptr, "Velocity meta found");
    opsSubmit(2, (unsigned char)vel->id, e.id);
    opsSubmit(2, (unsigned char)vel->id, e.id);
    w.Step(0.25f);
    bool poolOk = s.Has<Velocity>(e);
    uint32_t ents = 0;
    s.Each([&](Entity) { ++ents; });
    poolOk = poolOk && ents == 1;
    Expect(poolOk, "double AddComponent op: single component, pool intact (M12)");

    // M11 destroy：OnDestroy 内 Ui.Set 生效（alive 行覆写为 dead；同 key 槽位更新）。
    // Detach 清实体全部实例（直挂 + 命令挂共 2 个）→ 计数归零
    opsSubmit(1, 0, e.id);
    w.Step(0.25f); // 帧首应用销毁命令（OnDestroy 同步执行）
    Expect(attachedFn() == 0, "both instances detached after destroy op");
    bool deadOk = w.RtUi().Count() == 1;
    if (deadOk) {
        const RtUiSlot& slot = w.RtUi().At(0);
        deadOk = std::strcmp(slot.key, "awake") == 0 && std::strcmp(slot.text, "dead") == 0;
    }
    Expect(deadOk, "OnDestroy Ui.Set visible (M11 destroy window)");

    g_sh.ResetPlayDomain(); // 收尾自清（同上）
}

// M15：Subscribe 助手 + Detach 自动退订——挂载→销毁→再挂载后推一次 900，
// 恰一份 901 回执（旧实例订阅残留 = 双份；裸 Events.Subscribe 的旧行为）。
void TestSubscribeAutoUnsubscribe() {
    using namespace lemon::ecs;
    auto opsSubmit =
        (void (*)(unsigned char, unsigned char, uint64_t))GetExport("lemon_ops_submit");
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    Expect(opsSubmit && timeResetFn, "subscribe-probe exports resolved");
    timeResetFn();

    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("SUB");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().ResolveOrder();

    int got = 0;
    w.SetEventSink([&](World&, const EventPacket& p) {
        if (p.type == GameEvent::Custom && p.user == 901) ++got;
    });

    // 局1：挂载 → 销毁（Detach 必须连带退订）
    Entity e1 = s.Create();
    g_sh.AttachBehaviour(w, s, e1, 8); // SubProbeBehaviour（表尾 typeId 8）
    opsSubmit(1, 0, e1.id);
    w.Step(0.25f); // 应用销毁 → Detach → ClearSubscriptions
    w.Step(0.25f);

    // 局2：同域再挂载新实例 → 推一次 900 → 恰一份回执
    Entity e2 = s.Create();
    g_sh.AttachBehaviour(w, s, e2, 8);
    EventPacket p{};
    p.type = GameEvent::Custom;
    p.user = 900;
    w.Events().Push(p);
    w.Step(0.25f); // 帧末派发：900 → handler → Push(901) 入托管 pending
    w.Step(0.25f); // 下帧派发头部拉 pending（派发期回推 = 下帧送达，#15 语义）
    Expect(got == 1, "single receipt after re-attach (stale subscription would double)");

    g_sh.ResetPlayDomain(); // 收尾自清（同上）
}

// ---- F-08.2（2026-09-24）：C++ 路径销毁的 OnDestroy 通知 ----
// 旧链：脚本命令路径 Destroy 在 ApplyStructural 通知；C++ 系统直接 scene.Destroy
// 入队后无人通知——托管实例/实例级订阅（M15 自动退订挂 OnDestroy）残留到换域。
// 新链：DestroyCommitSystem 提交前对待销毁队列 ∩ ScriptBox 补发（flag 去重恰好一次）。
void TestCppDestroyNotify() {
    using namespace lemon::ecs;
    auto behAttached = (int (*)())GetExport("lemon_behaviours_attached");
    auto listFn = (int (*)(char*, int))GetExport("lemon_behaviours_list");
    Expect(behAttached && listFn, "behaviour exports resolved");

    // typeId 按名解析（表尾注册 = 9；按名找免硬编码漂移）。
    // 批⑮ #39：改走 ScriptHost::BehaviourTypeNames()（零初始化 vector，容量不足
    // 自动重拉）——原手写 strtok 直调导出：栈缓冲未零初始化 + 先遍历后判返回值，
    // 导出失败（容量不足返回 -1 且不写缓冲）时遍历未初始化内存
    int probeId = -1;
    {
        const auto& names = g_sh.BehaviourTypeNames();
        for (size_t i = 0; i < names.size(); ++i)
            if (names[i] == "CppDestroyProbeBehaviour") probeId = (int)i;
        Expect(!names.empty() && probeId >= 0, "CppDestroyProbeBehaviour registered");
    }

    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("CppDestruct");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().ResolveOrder();

    int onDestroyCpp = 0;
    w.SetEventSink([&](World&, const EventPacket& p) {
        if (p.type == GameEvent::Custom && p.user == 177) ++onDestroyCpp;
    });

    // C++ 侧建实体 + 挂脚本（不经命令流——正是 C++ 路径的形状）
    Entity e = s.Create();
    g_sh.AttachBehaviour(w, s, e, probeId);
    w.Step(0.25f); // Update 帧1
    Expect(behAttached() >= 1, "probe attached");

    s.Destroy(e);  // C++ 系统路径入队（战斗击杀/投射物到期同形状）
    w.Step(0.25f); // Essential 通知 → Detach → OnDestroy push（#15 同帧/下帧派发）
    w.Step(0.25f); // 送达余量（派发期回推 = 下帧送达，#15 语义）
    Expect(onDestroyCpp == 1, "C++-path destroy fires OnDestroy exactly once");
    Expect(!s.Alive(e), "entity committed");
    w.Step(0.25f);
    Expect(onDestroyCpp == 1, "no duplicate OnDestroy on later steps");

    g_sh.ResetPlayDomain(); // 收尾自清（同上）
}

// M6a 批⓪ T3：GameObject 统一门面双路由（C# DualRouteProbe typeId 10 订阅驱动）。
// 覆盖：AddComponent 值组件(op2)/脚本(op4 ×2 幂等 get-or-add)、GetComponent 帧边界
//（命令帧首应用——同帧脚本查 = null）与实例命中/值读回、RemoveComponent 脚本
//（op5：单槽 OnDestroy+退订+槽移除，空盒随卸）与值组件(op3)。回报码 15xx = ok。
void TestSdkDualRoute() {
    using namespace lemon::ecs;
    using lemon::scripting::ScriptBox;
    auto attachedFn = (int (*)())GetExport("lemon_behaviours_attached");
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    Expect(attachedFn && timeResetFn, "dual-route exports resolved");
    timeResetFn();

    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("DualRoute");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().ResolveOrder();

    int ok1541 = 0, ok1542 = 0, ok1543 = 0, ok1544 = 0, bad = 0;
    w.SetEventSink([&](World&, const EventPacket& p) {
        if (p.type != GameEvent::Custom) return;
        if (p.user == 1541) ++ok1541;
        else if (p.user == 1542) ++ok1542;
        else if (p.user == 1543) ++ok1543;
        else if (p.user == 1544) ++ok1544;
        else if (p.user >= 2541 && p.user <= 2543) ++bad;
    });

    Entity e = s.Create();
    s.Emplace<Transform2D>(e);
    g_sh.AttachBehaviour(w, s, e, 10); // DualRouteProbe（表尾 typeId 10）
    w.Step(0.25f); // 帧1：订阅就位
    const int attached0 = attachedFn();

    auto push = [&](unsigned user) {
        EventPacket p{};
        p.type = GameEvent::Custom;
        p.user = (uint16_t)user;
        p.src = e;
        w.Events().Push(p);
    };

    // 相位1（1500）：值组件 + 脚本 ×2（门面去重）。帧2 分发回调入命令；
    // 帧3 帧首应用（Health + InputMover 槽/实例），#15 送达 1541。
    push(1500);
    w.Step(0.25f);
    w.Step(0.25f);
    Expect(attachedFn() == attached0 + 1,
           "AddComponent x2 deduped (get-or-add facade gate)");
    Expect(s.Has<Health>(e), "AddComponent value route emplaced Health");
    if (const ScriptBox* sb = s.TryGet<ScriptBox>(e))
        Expect(sb->count == 2 && sb->slots[1].typeId == 2,
               "script route appended one InputMover slot");
    else
        Expect(false, "ScriptBox present after script AddComponent");
    w.Step(0.25f); // 送达余量
    Expect(ok1541 == 1, "same-frame GetComponent after AddComponent = null (frame boundary)");
    Expect(bad == 0, "no failure markers from phase 1");

    // 相位2（1501）：实例命中 + 值读回 → 卸双份（op5 + op3，帧首应用）
    push(1501);
    w.Step(0.25f);
    w.Step(0.25f);
    Expect(!s.Has<Health>(e), "RemoveComponent value route removed Health");
    if (const ScriptBox* sb = s.TryGet<ScriptBox>(e))
        Expect(sb->count == 1 && sb->slots[0].typeId == 10,
               "op5 removed script slot in place (DualRoute remains)");
    else
        Expect(false, "ScriptBox remains while DualRoute attached");
    Expect(attachedFn() == attached0, "InputMover instance detached (attached back to base)");
    w.Step(0.25f);
    Expect(ok1542 == 1 && ok1543 == 1, "GetComponent hits: instance + value copy");
    Expect(bad == 0, "no failure markers from phase 2");

    // 相位3（1502）：自卸 → 空盒随卸（ScriptBox 组件整体移除）+ OnDestroy 恰一次
    push(1502);
    w.Step(0.25f);
    w.Step(0.25f);
    Expect(!s.Has<ScriptBox>(e), "empty ScriptBox removed after last detach");
    Expect(attachedFn() == attached0 - 1, "self-detach released the instance");
    w.Step(0.25f);
    Expect(ok1544 == 1, "self-detach fired OnDestroy exactly once");
    Expect(attachedFn() == attached0 - 1 && bad == 0, "final state consistent");
}

// M6a 批①：Lemon.Anim SDK 字段契约 + Lemon.Fx 通道（AnimFxProbeBehaviour
// typeId 11 表尾注册）。管线不含 AnimatorSystem——帧间无引擎消费扰动，
// 断言"SDK 写什么落什么"；队列消费语义在 engine-tests 全管线覆盖。
void TestAnimFxSdk() {
    using namespace lemon::ecs;
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    Expect(timeResetFn, "animfx: time reset export resolved");
    timeResetFn(); // 探针按 FrameCount 分段（新一局）

    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("AnimFx");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().ResolveOrder();

    int saw[5] = {0, 0, 0, 0, 0};
    w.SetEventSink([&](World&, const EventPacket& p) {
        if (p.type != GameEvent::Custom) return;
        if (p.user == 1100) ++saw[0];
        else if (p.user == 1200) ++saw[1];
        else if (p.user == 1300) ++saw[2];
        else if (p.user == 1400) ++saw[3];
        else if (p.user == 1511) ++saw[4];
    });

    Entity e = s.Create();
    s.Emplace<Transform2D>(e);
    Animator2D& an = s.Emplace<Animator2D>(e);
    an.clipId = 0x77u; // 初始 walk 段
    g_sh.AttachBehaviour(w, s, e, 11); // AnimFxProbe（表尾 typeId 11）

    w.Step(0.25f); // 帧1：Play(hit,loop:false) + Queue(walk)
    Expect(saw[0] == 1, "animfx: frame1 marker");
    const Animator2D& a1 = s.Get<Animator2D>(e);
    Expect(a1.clipId == 0x88u && a1.loop == 0 && a1.time == 0.0f && a1.playOnStart == 1,
           "animfx: Play writes clip/loop/time/playOnStart");
    Expect(a1.nextClipId == 0x77u && a1.nextLoop == 1 && a1.fadeRemain == -1.0f,
           "animfx: Queue writes pending clip with -1 fade");

    w.Step(0.25f); // 帧2：Pause（队列不受扰）
    Expect(saw[1] == 1, "animfx: frame2 marker");
    const Animator2D& a2 = s.Get<Animator2D>(e);
    Expect(a2.playOnStart == 0 && a2.nextClipId == 0x77u && a2.fadeRemain == -1.0f,
           "animfx: Pause toggles playOnStart only");

    w.Step(0.25f); // 帧3：Resume + Fx.Text/Fx.Bar
    Expect(saw[2] == 1, "animfx: frame3 marker");
    Expect(s.Get<Animator2D>(e).playOnStart == 1, "animfx: Resume restores playOnStart");
    bool fxOk = w.Fx().TextCount() == 1 && w.Fx().BarCount() == 1;
    if (fxOk) {
        const FxText& t = w.Fx().TextAt(0);
        fxOk = std::strcmp(t.text, "12") == 0 && t.x == 10.0f && t.y == 20.0f &&
               t.color == 0xFF5060F0u;
    }
    Expect(fxOk, "animfx: Fx.Text pooled with text/pos/color");
    bool barOk = false;
    for (const FxBar& b : w.Fx().Bars())
        if (b.entity == e.id) barOk = b.frac == 0.5f && b.color == 0xFF30B0F0u && b.width == 40.0f;
    Expect(barOk, "animfx: Fx.Bar keyed by entity with frac/color/width");

    w.Step(0.25f); // 帧4：CrossFade(walk, 0.5)
    Expect(saw[3] == 1, "animfx: frame4 marker");
    const Animator2D& a4 = s.Get<Animator2D>(e);
    Expect(a4.nextClipId == 0x77u && a4.nextLoop == 1 && a4.fadeRemain == 0.5f,
           "animfx: CrossFade overwrites queue with positive fade");

    w.Step(0.25f); // 帧5：IsPlaying/Queued → 1511 + 自毁命令
    w.Step(0.25f); // 应用销毁
    Expect(saw[4] == 1, "animfx: IsPlaying+Queued poll codes 1/1 (1511)");
    Expect(!s.Alive(e), "animfx: probe self-destroyed");

    // 新 World 自清零（EnterPlay 同语义）
    World w2(d);
    Expect(w2.Fx().TextCount() == 0 && w2.Fx().BarCount() == 0,
           "animfx: fresh world fx channel clear");
}

// M6a 批② T3c：动画集按名解析端到端（World.Clips 预登记集 → vtable clipByName →
// C# Anim.Play(name)）。管线不含 AnimatorSystem——只断言解析结果落 Animator2D；
// 三分支：按名命中 / 集内无名 no-op（stderr 红字一次）/ GUID hex 回退（旧脚本
// 兼容）。ClipByNameProbeBehaviour typeId 13 表尾注册。
void TestClipByName() {
    using namespace lemon::ecs;
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    Expect(timeResetFn, "clipname: time reset export resolved");
    timeResetFn();

    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("ClipByName");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().ResolveOrder();

    // 预登记集（桥只查名索引，段无需 Add 帧——管线无 AnimatorSystem 不消费帧表）
    w.Clips().RegisterSet(0xABu, {{"idle", 0x11u}, {"hit", 0x22u}});

    int saw[3] = {0, 0, 0};
    w.SetEventSink([&](World&, const EventPacket& p) {
        if (p.type != GameEvent::Custom) return;
        if (p.user == 1301) ++saw[0];
        else if (p.user == 1302) ++saw[1];
        else if (p.user == 1303) ++saw[2];
    });

    Entity e = s.Create();
    s.Emplace<Transform2D>(e);
    Animator2D& an = s.Emplace<Animator2D>(e);
    an.clipId = 0x11u; // 集成员 = 按名作用域锚点
    g_sh.AttachBehaviour(w, s, e, 13); // ClipByNameProbe（表尾 typeId 13）

    w.Step(0.25f); // 帧1：Play("hit") 按名命中
    Expect(saw[0] == 1, "clipname: frame1 marker");
    Expect(s.Get<Animator2D>(e).clipId == 0x22u, "clipname: Play(\"hit\") resolves in set");

    w.Step(0.25f); // 帧2：Play("nope") 集内无名 → no-op
    Expect(saw[1] == 1, "clipname: frame2 marker");
    Expect(s.Get<Animator2D>(e).clipId == 0x22u, "clipname: unknown name leaves clipId");

    w.Step(0.25f); // 帧3："0000000000000033" 非段名 → GUID hex 回退（旧脚本兼容）
    Expect(saw[2] == 1, "clipname: frame3 marker");
    Expect(s.Get<Animator2D>(e).clipId == 0x33u, "clipname: GUID hex fallback (legacy)");
    w.Step(0.25f); // 应用自毁
    Expect(!s.Alive(e), "clipname: probe self-destroyed");
}

// M6a 批② T3d：状态机通道端到端（ControllerTable + ClipTable 集/事件登记 →
// AnimGraphSystem 图评估 → 换段消费 → 帧事件/段末事件）。AnimGraphProbeBehaviour
// typeId 14 表尾注册。覆盖：绑定集按状态名解析、SetParam 条件边、Trigger 边 +
// 消费即清、exitTime 段末回归（非 loop 收尾）、GetParam 回读、AnimFinished/
// AnimFrame 事件入队。
void TestAnimGraphProbe() {
    using namespace lemon::ecs;
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    Expect(timeResetFn, "animgraph: time reset export resolved");
    timeResetFn();

    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("AnimGraph");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    // 注册序 = 执行序：Animator（帧映射+段末）→ CSharpBatch（脚本写参数）→
    // AnimGraph（图评估，读当 tick 参数写段）→ 事件派发 → 销毁提交
    w.Pipeline().AddSystem(std::make_unique<AnimatorSystem>());
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<AnimGraphSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().ResolveOrder();

    // 集绑定：状态名 → clip（Attack 非 loop 2 帧 @10fps = 0.2s；帧 1 打点事件 id 9）
    w.Clips().Add(0x11u, {1, 1, 1, 1}, 10.0f, true);
    w.Clips().Add(0x22u, {2, 2, 2, 2}, 10.0f, true);
    w.Clips().Add(0x33u, {3, 3}, 10.0f, false, {{1, 9}});
    w.Clips().RegisterSet(0xABu, {{"Idle", 0x11u}, {"Walk", 0x22u}, {"Attack", 0x33u}});
    // controller 0x77：Idle↔Walk（speed 条件）、Walk→Attack（trigger）、
    // Attack→Idle（exitTime）
    ControllerDef def;
    def.states = {"Idle", "Walk", "Attack"};
    def.params = {{"speed", AnimParamKind::Float, 0.0f},
                  {"atk", AnimParamKind::Trigger, 0.0f}};
    def.transitions.push_back({0, 1, false, {{0, AnimCondOp::Gt, 0.1f}}});
    def.transitions.push_back({1, 0, false, {{0, AnimCondOp::Le, 0.1f}}});
    def.transitions.push_back({1, 2, false, {{1, AnimCondOp::Trigger, 0.0f}}});
    def.transitions.push_back({2, 0, true, {}}); // exitTime（聚合初始化：from,to,exitTime,conds）
    w.Controllers().Add(0x77u, std::move(def));

    int saw[8] = {0};
    int animFinished = 0, animFrame9 = 0;
    w.SetEventSink([&](World&, const EventPacket& p) {
        if (p.type == GameEvent::Custom) {
            int idx = p.user == 1401 ? 0 : p.user == 1402 ? 1 : p.user == 1403 ? 2
                     : p.user == 1404   ? 3 : p.user == 1405 ? 4 : p.user == 1406 ? 5
                                                                : p.user == 1420 ? 6 : 7;
            ++saw[idx];
        } else if (p.type == GameEvent::AnimFinished && p.userArg == 0x33u) {
            ++animFinished;
        } else if (p.type == GameEvent::AnimFrame && p.user == 9 && p.userArg == 0x33u) {
            ++animFrame9;
        }
    });

    Entity e = s.Create();
    s.Emplace<Transform2D>(e);
    Animator2D& an = s.Emplace<Animator2D>(e); // clipId=0：图初始化 tick 应 Play(entry Idle)
    (void)an;
    AnimGraph& gr = s.Emplace<AnimGraph>(e);
    gr.controllerGuid = 0x77u;
    gr.setGuid = 0xABu;
    s.Emplace<AnimParams>(e);
    g_sh.AttachBehaviour(w, s, e, 14); // AnimGraphProbe（表尾 typeId 14）

    const float dt = 1.0f / 60.0f;
    for (int i = 0; i < 22; ++i) w.Step(dt);
    Expect(saw[0] == 1 && saw[1] == 1 && saw[3] == 1 && saw[4] == 1, "animgraph: 帧标记齐");
    Expect(saw[2] == 1, "animgraph: SetParam(speed) → 条件边切 Walk");
    Expect(saw[5] == 1, "animgraph: GetParam 回读");
    Expect(saw[6] == 1, "animgraph: exitTime 段末回 Idle");
    Expect(saw[7] == 0, "animgraph: 无失败标记");
    Expect(animFinished >= 1, "animgraph: AnimFinished(Attack) 事件");
    Expect(animFrame9 >= 1, "animgraph: AnimFrame(帧1 打点) 事件");
    if (s.Alive(e)) { // 帧 20 自毁，销毁提交下一 tick 生效
        w.Step(dt);
        Expect(!s.Alive(e), "animgraph: probe self-destroyed");
    }
}

// A 档补间通道端到端（2026-09-28 用户插入项；vtable 尾加 4 项 → C# Lemon.Tween
// 全 API 面 → TweenSystem 推进 → 组件字段精确值/事件/所有权语义）。管线：
// 脚本批 → Tween（脚本后跑 = 存活补间拥有字段、当 tick 首写）→ 事件派发 →
// 销毁提交。TweenProbeBehaviour typeId 15 表尾注册。
void TestTweenSdk() {
    using namespace lemon::ecs;
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    Expect(timeResetFn, "tween: time reset export resolved");
    timeResetFn(); // 探针按 FrameCount 分段——本测试 = 新一局

    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("Tween");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    // 注册序 = 执行序：脚本批 → 补间推进 → 事件派发（完成事件当帧可见）→ 销毁提交
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<TweenSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().ResolveOrder();

    // 标记位：1601=建 1611=拒建双探 1701=句柄活 1620=Yoko 起 1631=Kill(pos)
    // 1640=冲突起 1651=轮询(亡/活) 1661=KillAll
    int saw[8] = {0};
    int finished = 0;
    w.SetEventSink([&](World&, const EventPacket& p) {
        if (p.type == GameEvent::Custom) {
            int idx = p.user == 1601 ? 0 : p.user == 1611 ? 1 : p.user == 1701 ? 2
                     : p.user == 1620   ? 3 : p.user == 1631 ? 4 : p.user == 1640 ? 5
                     : p.user == 1651   ? 6 : p.user == 1661 ? 7 : -1;
            if (idx >= 0) ++saw[idx];
        } else if (p.type == GameEvent::TweenFinished) {
            ++finished;
        }
    });

    Entity e = s.Create();
    s.Emplace<Transform2D>(e); // scale=(1,1)、pos=(0,0) 默认
    SpriteRenderer& sr = s.Emplace<SpriteRenderer>(e);
    sr.colorRGBA = 0xFF0000FFu; // 不透明红（r=255,g=b=0）
    g_sh.AttachBehaviour(w, s, e, 15); // TweenProbe（表尾 typeId 15）

    const float dt = 0.25f;
    w.Step(dt); // 帧1：建 Scale(1→3,1s,Linear) + 拒建双探 + 存活轮询
    Expect(saw[0] == 1 && saw[1] == 1 && saw[2] == 1, "tween: 帧标记齐（建/拒建双探/活）");
    {
        const Transform2D& t = s.Get<Transform2D>(e);
        Expect(t.scale.x == 1.5f && t.scale.y == 1.5f, "tween: 当 tick 首写（0.25 → 1.5）");
    }
    Expect(w.Tweens().Count() == 1, "tween: 单条存活");

    w.Step(dt); // 帧2-3：线性中值
    Expect(s.Get<Transform2D>(e).scale.x == 2.0f, "tween: 线性 0.5 → 2.0");
    w.Step(dt);
    Expect(s.Get<Transform2D>(e).scale.x == 2.5f, "tween: 线性 0.75 → 2.5");

    w.Step(dt); // 帧4：Once 完成
    {
        const Transform2D& t = s.Get<Transform2D>(e);
        Expect(t.scale.x == 3.0f && t.scale.y == 3.0f, "tween: 终值精确 3.0");
    }
    Expect(finished == 1, "tween: TweenFinished 恰一次");
    Expect(w.Tweens().Count() == 0, "tween: 完成即移除");

    w.Step(dt); // 帧5：Yoyo pos 0→10（1s）
    Expect(saw[3] == 1, "tween: Yoyo 起标");
    Expect(s.Get<Transform2D>(e).pos.x == 2.5f, "tween: Yoyo 上行 0.25 → 2.5");
    w.Step(dt);
    w.Step(dt);
    Expect(s.Get<Transform2D>(e).pos.x == 7.5f, "tween: Yoyo 上行 0.75 → 7.5");
    w.Step(dt); // 帧8：峰
    Expect(s.Get<Transform2D>(e).pos.x == 10.0f, "tween: Yoyo 峰值 10");

    w.Step(dt); // 帧9：Kill(pos) + Color(白,0.5s)
    Expect(saw[4] == 1, "tween: Kill(pos) 移除 1");
    {
        const Transform2D& t = s.Get<Transform2D>(e);
        Expect(t.pos.x == 10.0f && t.pos.y == 0.0f, "tween: Kill 后字段冻结峰值");
    }
    Expect(s.Get<SpriteRenderer>(e).colorRGBA == 0xFF8080FFu, "tween: 颜色字节中值 0x80");
    Expect(w.Tweens().Count() == 1, "tween: 颜色补间存活");

    w.Step(dt); // 帧10：颜色完成
    Expect(s.Get<SpriteRenderer>(e).colorRGBA == 0xFFFFFFFFu, "tween: 颜色终值白");
    Expect(finished == 2, "tween: 第二次完成事件");
    Expect(w.Tweens().Count() == 0, "tween: 表清空");

    w.Step(dt); // 帧11：字段所有权（脚本写 99 从下帧起，本帧 tween 独写）
    Expect(saw[5] == 1, "tween: 冲突起标");
    Expect(s.Get<Transform2D>(e).pos.x == 15.0f, "tween: 脚本后建 tween 当帧生效（10→30 的 0.25 → 15）");

    w.Step(dt); // 帧12：轮询 + KillAll + 自毁
    Expect(saw[6] == 1, "tween: 轮询（scale 句柄亡/pos 句柄活）");
    Expect(saw[7] == 1, "tween: KillAll 移除 1");
    Expect(s.Get<Transform2D>(e).pos.x == 99.0f, "tween: Kill 归还字段（脚本 99 站住）");
    Expect(w.Tweens().Count() == 0, "tween: KillAll 后清空");
    w.Step(dt); // 应用销毁
    Expect(!s.Alive(e), "tween: probe self-destroyed");

    // 新 World 自清零（EnterPlay 同语义）
    World w2(d);
    Expect(w2.Tweens().Count() == 0, "tween: fresh world table clear");
}

// M6a 批② T2：配置表通道端到端（TableStore 登记 → vtable 尾加 3 项 →
// C# Lemon.Table 全 API 面 + 无表降级 + 越界格 + 容错数值 → RtUi 回读断言；
// TableProbeBehaviour typeId 12 表尾注册）
void TestTableChannel() {
    using namespace lemon::ecs;
    auto opsSubmit = (void (*)(unsigned char, unsigned char, uint64_t))GetExport("lemon_ops_submit");
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    Expect(opsSubmit && timeResetFn, "ops/time exports resolved");
    timeResetFn(); // 探针按 FrameCount 分段——本测试 = 新一局

    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("Tbl");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().ResolveOrder();

    // ---- 引擎侧单元：TableStore 登记/查格/越界/坏参拒绝 ----
    {
        TableStore ts;
        Expect(!ts.Add(0, {{"x"}}), "id 0 rejected");
        Expect(!ts.Add(7, {}), "empty grid rejected");
        Expect(ts.Add(0x0000beefu, {{"id", "label", "count", "rate"},
                                     {"shoot", "直射", "12", "0.5"},
                                     {"pierce", "穿透", "7", "bad"}}),
               "table registered");
        Expect(ts.Count() == 1 && ts.Find(0x0000beefu) && !ts.Find(1), "find hit/miss");
        const std::string* c = ts.Cell(0x0000beefu, 1, 1);
        Expect(c && *c == "直射", "cell utf8 readback");
        Expect(!ts.Cell(0x0000beefu, 9, 9) && !ts.Cell(0x0000beefu, 0, 4) &&
                   !ts.Cell(0x1234u, 0, 0),
               "oob/unknown-table cell null");
        ts.Clear();
        Expect(ts.Count() == 0 && !ts.Find(0x0000beefu), "clear");
    }

    // 预登记（guid "123456780000beef" 低 32 = 0x0000beef；编辑器 BuildPlayTableCache 同构）
    Expect(w.Tables().Add(0x0000beefu, {{"id", "label", "count", "rate"},
                                        {"shoot", "直射", "12", "0.5"},
                                        {"pierce", "穿透", "7", "bad"}}),
           "world table registered");

    int sawDone = 0;
    w.SetEventSink([&](World&, const EventPacket& p) {
        if (p.type == GameEvent::Custom && p.user == 1260) ++sawDone;
    });

    opsSubmit(0, 0, 0x800000000000000Cull); // Create + Attach TableProbeBehaviour（typeId 12 表尾）
    opsSubmit(4, 12, 0x800000000000000Cull);

    w.Step(0.25f); // 帧1：全 API 读 + Ui.Set("tbl") + Custom 1260 + 自毁命令
    w.Step(0.25f); // 应用销毁
    Expect(sawDone == 1, "table: probe done (Custom 1260)");

    if (w.RtUi().Count() == 1) {
        const RtUiSlot& slot = w.RtUi().At(0);
        std::printf("script-tests: [diag] table slot: key='%s' text='%s'\n", slot.key,
                    slot.text);
    }

    // 批 Q1：坏 guid 族降级数专项钉，先于整串比对（Expect fail-fast，顺序即归因）
    // ——短/超长/尾垃圾三例截断后低 32 位恰命中已登记真表 0xbeef，桥内自持
    // 解析器即静默错绑使此位红。
    int degraded = -1;
    if (w.RtUi().Count() == 1) {
        const char* x = std::strstr(w.RtUi().At(0).text, " X");
        if (x && x[2] >= '0' && x[2] <= '9' && x[3] == '\0') degraded = x[2] - '0';
    }
    Expect(degraded == 4, "table: bad-guid family all degrade (short/overlong/tail/0x)");

    const bool slotOk = w.RtUi().Count() == 1 &&
                        std::strcmp(w.RtUi().At(0).key, "tbl") == 0 &&
                        std::strcmp(w.RtUi().At(0).text,
                                    "3x4 直射 i12 f5 b0 m-1 FFalse TTrue X4") == 0;
    Expect(slotOk, "table: Rows/Cols/Str/Int/Float/Has + degrade + oob roundtrip");

    // 新 World 自清零（EnterPlay 同语义——编辑器每局新建 playWorld）
    {
        World w2(d);
        Expect(w2.Tables().Count() == 0, "table: fresh world store clear");
    }

    g_sh.ResetPlayDomain(); // 收尾自清（同上）
}

// M6a 批② T5：存档分档端到端（World 三通道 → vtable 尾加 Ex 3 项 → C#
// Lemon.Save × Chan 全 API 面 + 档间隔离 + 越界 chan 回落 slot → 原生通道对拍；
// SaveChanProbeBehaviour typeId 16 表尾注册）
void TestSaveChannels() {
    using namespace lemon::ecs;
    auto opsSubmit = (void (*)(unsigned char, unsigned char, uint64_t))GetExport("lemon_ops_submit");
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    Expect(opsSubmit && timeResetFn, "ops/time exports resolved");
    timeResetFn(); // 探针按 FrameCount 分段——本测试 = 新一局

    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("Sav");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().ResolveOrder();

    // ---- 引擎侧单元：三通道隔离 + Saves() 默认 = slot + 越界钳位 + 新 World 自清 ----
    {
        Expect(&w.Saves() == &w.Saves(kSaveSlot), "saves() default param = slot");
        w.Saves(kSaveSlot).Set("a", "1", 1);
        w.Saves(kSaveSettings).Set("a", "2", 1);
        w.Saves(kSaveMeta).Set("a", "3", 1);
        char buf[2] = {};
        Expect(w.Saves(kSaveSlot).Get("a", buf, 1) == 1 && buf[0] == '1', "slot isolation");
        Expect(w.Saves(kSaveSettings).Get("a", buf, 1) == 1 && buf[0] == '2',
               "settings isolation");
        Expect(w.Saves(kSaveMeta).Get("a", buf, 1) == 1 && buf[0] == '3', "meta isolation");
        Expect(&w.Saves(99) == &w.Saves(kSaveSlot), "oob ch clamps to slot");
        World w2(d); // 新 World 三通道全空（EnterPlay 每局新建 playWorld 同语义）
        Expect(w2.Saves(kSaveSlot).Count() == 0 && w2.Saves(kSaveSettings).Count() == 0 &&
                   w2.Saves(kSaveMeta).Count() == 0,
               "fresh world three channels clear");
    }

    int sawMark = 0, sawOk = 0;
    w.SetEventSink([&](World&, const EventPacket& p) {
        if (p.type != GameEvent::Custom) return;
        if (p.user == 1281) ++sawMark;
        else if (p.user == 1291) ++sawOk; // 1290+ok：C# 侧九项回读全过才回报 1291
    });

    opsSubmit(0, 0, 0x8000000000000010ull); // Create + Attach SaveChanProbeBehaviour（typeId 16 表尾）
    opsSubmit(4, 16, 0x8000000000000010ull);

    w.Step(0.25f); // 帧1：三档写入（settings 版本键/meta 收集键约定）+ 越界回落
    w.Step(0.25f); // 帧2：档间隔离回读 + Ui.Set("svch")
    w.Step(0.25f); // 帧3：自毁
    w.Step(0.25f); // 应用销毁
    Expect(sawMark == 1 && sawOk == 1, "save-chan: probe marks (1281/1291)");

    // C++ 侧原生通道对拍（探针写入落点——Ex vtable 真到了 World 三通道）
    {
        char buf[16] = {};
        auto str = [&](uint8_t ch, const char* k) {
            std::string out;
            const int len = w.Saves(ch).GetLen(k);
            if (len > 0 && len < 15 && w.Saves(ch).Get(k, buf, 14) == len)
                out.assign(buf, (size_t)len);
            return out;
        };
        Expect(str(kSaveSettings, "version") == "1" && str(kSaveSettings, "volume") == "0.8",
               "save-chan: settings versioned kv lands");
        Expect(str(kSaveMeta, "vs.best") == "77" && str(kSaveMeta, "col.sword.count") == "3" &&
                   str(kSaveMeta, "col.sword.state") == "owned",
               "save-chan: meta collection keys land");
        Expect(str(kSaveSlot, "run.kills") == "5" && str(kSaveSlot, "bad.chan") == "x",
               "save-chan: slot default param + oob fallback");
        Expect(w.Saves(kSaveSlot).GetLen("volume") < 0 &&
                   w.Saves(kSaveMeta).GetLen("run.kills") < 0,
               "save-chan: no cross-channel leak");
    }
    bool uiOk = w.RtUi().Count() == 1;
    if (uiOk) {
        const RtUiSlot& slot = w.RtUi().At(0);
        uiOk = std::strcmp(slot.key, "svch") == 0 && std::strcmp(slot.text, "ok") == 0;
    }
    Expect(uiOk, "save-chan: C# readback verdict via RtUi");

    g_sh.ResetPlayDomain(); // 收尾自清（同上）
}

} // namespace

// ---------------------------------------------------------------------------
// M6b 批③c：Lemon.UI 桥面双测（线格式字节对拍 + 事件反向直灌）——不依赖 RmlUi
// （引擎文档应用面由 --smoke-uirml 全链覆盖；本测钉死 SDK 编码 ↔ UiBridge 契约）。
// ---------------------------------------------------------------------------
static std::vector<lemon::ui::UiOpC> s_uiCapOps;
static std::vector<char> s_uiCapArena;
static lemon::ui::UiEventC s_uiInjectEvent;
static bool s_uiInjectPending = false;

static void UiCapApplyOps(const lemon::ui::UiOpC* ops, uint32_t n, const char* arena,
                          uint32_t bytes) {
    s_uiCapOps.assign(ops, ops + n);
    s_uiCapArena.assign(arena, arena + bytes);
}
static uint32_t UiCapDrainEvents(lemon::ui::UiEventC* dst, uint32_t cap) {
    if (!s_uiInjectPending || cap == 0) return 0;
    s_uiInjectPending = false;
    dst[0] = s_uiInjectEvent;
    return 1;
}

static const char* CapStr(uint32_t off) {
    if (off >= s_uiCapArena.size()) {
        // 批⑮ #38：越界 = 引擎 op 编码回退，硬失败早退——原返回 "" 指向 1 字节
        // 字面量，后续 *rp++/2 字节 memcpy 读的是字面量外内存，OOB 检测不到还
        // 污染后续断言方向
        Expect(false, "ui: CapStr 偏移越界（引擎 op 编码回退）");
        return "";
    }
    return s_uiCapArena.data() + off;
}

void TestUiSdk() {
    using namespace lemon::ecs;
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    Expect(timeResetFn, "ui: time reset export resolved");
    timeResetFn(); // 探针按 FrameCount==1 播种——本测试 = 新一局

    // 桥钩子：ops 捕获 + 事件注入（一次 Click cards/opt0）
    lemon::scripting::UiHooks hooks{UiCapApplyOps, UiCapDrainEvents};
    lemon::scripting::SetUiHooks(hooks);
    s_uiInjectEvent = {};
    s_uiInjectEvent.kind = (uint8_t)lemon::ui::UiEventKind::Click;
    std::snprintf(s_uiInjectEvent.doc, sizeof(s_uiInjectEvent.doc), "Assets/UI/uirml.rml");
    std::snprintf(s_uiInjectEvent.key, sizeof(s_uiInjectEvent.key), "cards/opt0");
    std::snprintf(s_uiInjectEvent.ev, sizeof(s_uiInjectEvent.ev), "pick");
    s_uiInjectPending = true;

    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("UiSdk");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().ResolveOrder();

    Entity e = s.Create();
    g_sh.AttachBehaviour(w, s, e, 17); // UiProbe（表尾 typeId 17）

    s_uiCapOps.clear();
    w.Step(0.25f);

    // ---- ① ops 线格式对拍：UiRefill() = Show+SetText+SetItems+SetClass（主文档）+
    //      Show+SetText（批③d 前置通道 B 动态屏 dyn——Show 落空兜底 + 同批可达） ----
    Expect(s_uiCapOps.size() == 6, "ui: Apply 产出 6 op（主文档 4 + dyn 通道 B 2）");
    if (s_uiCapOps.size() == 6) {
        const auto& opShow = s_uiCapOps[0];
        Expect(opShow.type == (uint8_t)lemon::ui::UiOpType::Show && opShow.strCount == 1,
               "ui: op0 = Show(doc)");
        Expect(std::strcmp(CapStr(opShow.s0), "Assets/UI/uirml.rml") == 0,
               "ui: op0 doc 字符串命中（NUL 终止契约）");
        const auto& opText = s_uiCapOps[1];
        Expect(opText.type == (uint8_t)lemon::ui::UiOpType::SetText && opText.strCount == 3,
               "ui: op1 = SetText(doc,key,text)");
        Expect(std::strcmp(CapStr(opText.s1), "title") == 0 &&
                   std::strcmp(CapStr(opText.s2), "升级！三选一") == 0,
               "ui: op1 key/text 字节命中（UTF-8 零乱码）");
        const auto& opItems = s_uiCapOps[2];
        Expect(opItems.type == (uint8_t)lemon::ui::UiOpType::SetItems && opItems.i0 == 2,
               "ui: op2 = SetItems(2 行)");
        Expect(std::strcmp(CapStr(opItems.s1), "cards") == 0 &&
                   std::strcmp(CapStr(opItems.s2), "card") == 0,
               "ui: op2 容器/模板名命中");
        // 行块解码（引擎 UiSubsystem::SetItems 同款口径）：每行 = key + 字段。
        // 2026-10-03 收紧为字节精确对拍：key/值均以多字节字符结尾（"选项乙"9B、
        // "移速加成"/"磁力提升"12B）——批① #22/#60 的编码回退若误剪完整码点或留
        // 悬空导引字节，长度即不等，此处必红（原仅查 valLen 范围，坏串漏网）。
        // 批⑮ #38：边界校验前置——长度字段全来自 arena 内容，原样直接
        // memcmp/memcpy（唯一越界断言在循环后）= 编码回退时是 OOB 读而非可读 FAIL
        const uint8_t* rp = (const uint8_t*)CapStr(opItems.s3);
        const uint8_t* const end = (const uint8_t*)s_uiCapArena.data() + s_uiCapArena.size();
        const struct { const char* key; const char* val; } rows[2] = {
            {"opt0", "移速加成"}, {"选项乙", "磁力提升"}};
        for (int r = 0; r < 2; ++r) {
            Expect(rp + 1 <= end, "ui: 行块自描述长度越界（keyLen 头）");
            const uint8_t keyLen = *rp++;
            const size_t keyBytes = std::strlen(rows[r].key);
            Expect(rp + keyLen <= end, "ui: 行块自描述长度越界（key 体）");
            Expect(keyLen == keyBytes && std::memcmp(rp, rows[r].key, keyBytes) == 0,
                   "ui: 行 key 字节精确命中（含 CJK key）");
            rp += keyLen;
            Expect(rp + 2 <= end, "ui: 行块自描述长度越界（fieldCount）");
            uint16_t fieldCount;
            std::memcpy(&fieldCount, rp, 2);
            rp += 2;
            Expect(fieldCount == 1, "ui: 行字段数 = 1");
            Expect(rp + 1 <= end, "ui: 行块自描述长度越界（nameLen 头）");
            const uint8_t nameLen = *rp++;
            Expect(rp + nameLen <= end, "ui: 行块自描述长度越界（name 体）");
            Expect(nameLen == 5 && std::memcmp(rp, "label", 5) == 0, "ui: 字段名命中");
            rp += nameLen;
            Expect(rp + 2 <= end, "ui: 行块自描述长度越界（valLen）");
            uint16_t valLen;
            std::memcpy(&valLen, rp, 2);
            rp += 2;
            Expect(rp + valLen <= end, "ui: 行块自描述长度越界（val 体）");
            const size_t valBytes = std::strlen(rows[r].val);
            Expect(valLen == valBytes && std::memcmp(rp, rows[r].val, valBytes) == 0,
                   "ui: 字段值 CJK 字节精确（不得截尾/产悬空导引字节）");
            rp += valLen;
        }
        Expect((size_t)(rp - (const uint8_t*)s_uiCapArena.data()) <= s_uiCapArena.size(),
               "ui: 行块解码未越界（自描述长度闭合）");
        const auto& opCls = s_uiCapOps[3];
        Expect(opCls.type == (uint8_t)lemon::ui::UiOpType::SetClass &&
                   (opCls.flags & 1) != 0 && opCls.strCount == 3,
               "ui: op3 = SetClass(add)");
        Expect(std::strcmp(CapStr(opCls.s1), "cards/opt0") == 0 &&
                   std::strcmp(CapStr(opCls.s2), "rare") == 0,
               "ui: op3 路径 key/class 命中");
        // 批③d 前置：通道 B 动态屏两条（未装载文档的 Show = 落空兜底面；SetText
        // 同批可达 = 装载在 Show op 处完成的顺序契约）
        const auto& opShowDyn = s_uiCapOps[4];
        Expect(opShowDyn.type == (uint8_t)lemon::ui::UiOpType::Show && opShowDyn.strCount == 1,
               "ui: op4 = Show(dyn)");
        Expect(std::strcmp(CapStr(opShowDyn.s0), "Assets/UI/dyn.rml") == 0,
               "ui: op4 动态屏文档名命中");
        const auto& opTextDyn = s_uiCapOps[5];
        Expect(opTextDyn.type == (uint8_t)lemon::ui::UiOpType::SetText && opTextDyn.strCount == 3,
               "ui: op5 = SetText(dyn,dyntitle)");
        Expect(std::strcmp(CapStr(opTextDyn.s1), "dyntitle") == 0,
               "ui: op5 动态屏 key 命中");
    }

    // ---- ② 事件反向直灌：drainEvents → lemon_ui_events_dispatch → 静态订阅 →
    //      计数经 Lemon.Ui.Set 落 World.RtUi（同帧 #16 窗口内 native 可用） ----
    const RtUiChannel& rtui = w.RtUi();
    bool sawUiev = false;
    char uievText[48] = {};
    for (uint32_t i = 0; i < rtui.Count(); ++i)
        if (std::strcmp(rtui.At(i).key, "uiev") == 0) {
            sawUiev = true;
            std::snprintf(uievText, sizeof uievText, "%s", rtui.At(i).text);
        }
    Expect(sawUiev && std::strcmp(uievText, "c1r0") == 0,
           "ui: 注入 Click → C# 订阅回执 → RtUi uiev=c1r0（全链反向）");

    // ---- ③ 批③c-2 staging 同值去重：帧 2 UiDedupProbe 三写（A/同A/B）→
    //      恰 2 op（同值跳 / 异值过）。DocumentReloaded 复位由 --smoke-uirml
    //      终帧 title 断言端到端覆盖（fixture 静态值 ≠ 重灌值，误吞必红）----
    w.Step(0.25f);
    Expect(s_uiCapOps.size() == 2, "ui-dedup: 三写恰 2 op（同值跳过/异值通过）");
    if (s_uiCapOps.size() == 2) {
        const auto& d0 = s_uiCapOps[0];
        Expect(d0.type == (uint8_t)lemon::ui::UiOpType::SetText, "ui-dedup: op0 = SetText");
        Expect(std::strcmp(CapStr(d0.s1), "body") == 0 &&
                   std::strcmp(CapStr(d0.s2), "dedupA") == 0,
               "ui-dedup: op0 = 首写 A（缓存空必过）");
        const auto& d1 = s_uiCapOps[1];
        Expect(d1.type == (uint8_t)lemon::ui::UiOpType::SetText &&
                   std::strcmp(CapStr(d1.s1), "body") == 0 &&
                   std::strcmp(CapStr(d1.s2), "dedupB") == 0,
               "ui-dedup: op1 = 异值 B（同值 A 未入列）");
    }

    // ---- ④ 批③c-2 DocumentReloaded 复位契约：注入重装载事件 → OnUiEvent →
    //      UiRefill 同值重写——缓存已清 = 6 op 全发（含被去重过的同值 SetText）；
    //      缓存未清 = 只发 3（Show×2 + SetItems——永不去重的三条）→ 此处必红 ----
    s_uiInjectEvent = {};
    s_uiInjectEvent.kind = (uint8_t)lemon::ui::UiEventKind::DocumentReloaded;
    std::snprintf(s_uiInjectEvent.doc, sizeof s_uiInjectEvent.doc, "Assets/UI/uirml.rml");
    s_uiInjectPending = true;
    // 派发（#16 插 CSharpBatch 后）与本轮 ops 拉取点的先后：事件驱动的重灌入
    // ready 晚于当轮拉取 → 再步进一步取到（引擎侧事件驱动 UI 写 = 下一帧可见，
    // 与既有行为一致，非去重引入）
    w.Step(0.25f);
    w.Step(0.25f);
    Expect(s_uiCapOps.size() == 6, "ui-dedup: 重装载后重灌 6 op 全发（缓存复位）");
    if (s_uiCapOps.size() == 6) {
        const auto& r1 = s_uiCapOps[1];
        Expect(r1.type == (uint8_t)lemon::ui::UiOpType::SetText &&
                   std::strcmp(CapStr(r1.s1), "title") == 0 &&
                   std::strcmp(CapStr(r1.s2), "升级！三选一") == 0,
               "ui-dedup: 同值 SetText 在重装载后重新入列（复位契约核心位）");
    }

    // ---- ⑦ M8.5 评审批⑬ #27：LoadingScreen 驱动面「写 staging ≠ 生效，Apply 才
    //      入列」。LoadingApplyProbe（typeId 33 表尾）帧1 只写不 Apply（修复前
    //      LoadingScreenDriver 旧病对照）→ 拉取零 SetAttr；帧2 写 + Apply →
    //      积压冲刷 SetAttr(load-bar) 恰 2 条（同键异值不去重），末条 value=73 ----
    Entity le = s.Create();
    g_sh.AttachBehaviour(w, s, le, 33); // LoadingApplyProbe（表尾 typeId 33）
    s_uiCapOps.clear();
    w.Step(0.25f);
    {
        int n = 0;
        for (const auto& op : s_uiCapOps)
            if (op.type == (uint8_t)lemon::ui::UiOpType::SetAttr) ++n;
        Expect(n == 0, "load: 只写不 Apply → SetAttr 不入列（staging 隔离，#27 阴性）");
    }
    s_uiCapOps.clear();
    w.Step(0.25f);
    {
        int n = 0;
        const lemon::ui::UiOpC* last = nullptr;
        for (const auto& op : s_uiCapOps)
            if (op.type == (uint8_t)lemon::ui::UiOpType::SetAttr) { ++n; last = &op; }
        Expect(n == 2, "load: Apply 冲刷积压 SetAttr×2（帧1+帧2，同键异值不去重）");
        if (last != nullptr)
            Expect(std::strcmp(CapStr(last->s1), "load-bar") == 0 &&
                       std::strcmp(CapStr(last->s3), "73") == 0,
                   "load: SetAttr(load-bar, value=73) 抵达引擎（Apply 后可见，#27 阳性）");
    }

    lemon::scripting::SetUiHooks({nullptr, nullptr}); // 后续测试零扰动
    std::printf("script-tests: TestUiSdk OK（ops 6 条字节对拍（含通道 B dyn 2 条） + 事件反向 c1r0 + 去重 3写2过 + 重装载复位 6 op + 加载屏 Apply 语义阴/阳）\n");
}

// ---------------------------------------------------------------------------
// M9 批⑧：500 条 SetItems 预算场（08 随迁判据，M6b 出口判据④口径）——
// UiBulkProbeBehaviour（typeId 35 表尾）帧 1–5 各一次 500 富行全量重灌，
// C++ 逐帧捕获断言：**每帧 ops arena 实耗 <64KiB 硬闸** + 行块自描述闭合
// （恰 500 行走完 = arena 末位）+ 首尾行 key/字段值对拍（防 0 行假绿）+
// tick 包络计时（min-of-5，stderr 与 C# [ui-bulk] 编码计时互证）。
// 时间判读归 DevLog 不设门禁（CI 时间断言必 flaky；arena/行数是机器面）；
// 真 RmlUi DOM 面 = --smoke-td 505 行（FIFO 帧差量子口径，批文件 D-f）。
// ---------------------------------------------------------------------------
void TestUiBulk() {
    using namespace lemon::ecs;
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    Expect(timeResetFn, "ui-bulk: time reset export resolved");
    timeResetFn(); // 探针按 FrameCount 播种——本测 = 新一局

    lemon::scripting::UiHooks hooks{UiCapApplyOps, UiCapDrainEvents};
    lemon::scripting::SetUiHooks(hooks);
    s_uiInjectPending = false;

    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("UiBulk");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().ResolveOrder();

    Entity e = s.Create();
    g_sh.AttachBehaviour(w, s, e, 35); // UiBulkProbe（表尾 typeId 35）

    size_t peakArena = 0;
    double minTickMs = 1e9;
    for (int tick = 0; tick < 6; ++tick) {
        s_uiCapOps.clear();
        s_uiCapArena.clear();
        const auto t0 = std::chrono::steady_clock::now();
        w.Step(1.0f / 60.0f);
        const double ms =
            std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - t0)
                .count();
        if (tick == 0) {
            // 排水帧：共享域里上一测（TestUiSdk 去重/重装载段）的残留 staging/
            // 陈旧事件会经首个 Apply 全量冲刷——本帧不设断言
            continue;
        }
        if (tick == 5) break; // 探针 _tick 1..5 = tick 0..4——第 6 帧已无 bulk op
        minTickMs = std::min(minTickMs, ms);
        // 断言按 bulk 文档过滤（对共享域任何残留串扰鲁棒）：本帧恰 1 条
        // SetItems(500)，doc = Assets/UI/bulk.rml
        const lemon::ui::UiOpC* bulk = nullptr;
        int bulkN = 0;
        for (const auto& op : s_uiCapOps)
            if (op.type == (uint8_t)lemon::ui::UiOpType::SetItems &&
                std::strcmp(CapStr(op.s0), "Assets/UI/bulk.rml") == 0) {
                bulk = &op;
                ++bulkN;
            }
        Expect(bulkN == 1, "ui-bulk: 每帧恰 1 条 bulk SetItems");
        if (bulkN != 1) break;
        Expect(bulk->i0 == 500, "ui-bulk: SetItems(500 行)");
        peakArena = std::max(peakArena, s_uiCapArena.size());
        // 08 随迁判据硬闸：单帧 ops arena 实耗 < 64KiB（kUiArenaBytesPerFrame
        // 契约；超限 = PullOps -1 整批丢弃，此处直接量化余量）
        Expect(s_uiCapArena.size() < 64u * 1024u,
               "ui-bulk: arena 实耗 <64KiB（M6b 判据④）");
        // 实编码下界：富行形 ≈90B/行，>40B/行 = 0 行/半行编码假绿防线
        Expect(s_uiCapArena.size() > (size_t)500 * 40u,
               "ui-bulk: 行块实编码下界（>40B/行）");
        if (tick == 1) {
            // 行块自描述漫步（UiBridge.h 契约：u8 keyLen|key|u16 fields|
            // (u8 nlen|u16 vlen|val)*）——500 行聚合核验（越界即 fail-fast 计入），
            // 台账口径 = 聚合断言不逐行 Expect（500 行循环不该放大 checks 计数）。
            const uint8_t* rp = (const uint8_t*)s_uiCapArena.data() + bulk->s3;
            const uint8_t* const end =
                (const uint8_t*)s_uiCapArena.data() + s_uiCapArena.size();
            int walkErrs = 0;
            std::string firstKey, lastKey, firstName, firstCount, lastCount;
            bool firstSet = false;
            for (int r = 0; r < 500; ++r) {
                if (rp + 1 > end) { ++walkErrs; break; }
                const uint8_t keyLen = *rp++;
                if (rp + keyLen + 2 > end) { ++walkErrs; break; }
                std::string key((const char*)rp, keyLen);
                rp += keyLen;
                uint16_t fieldCount;
                std::memcpy(&fieldCount, rp, 2);
                rp += 2;
                char expKey[16];
                std::snprintf(expKey, sizeof expKey, "bulk-%d", r);
                if (key != expKey || fieldCount != 4) ++walkErrs;
                if (!firstSet) { firstKey = key; firstSet = true; }
                lastKey = key;
                for (int f = 0; f < fieldCount; ++f) {
                    if (rp + 1 > end) { ++walkErrs; break; }
                    const uint8_t nlen = *rp++;
                    if (rp + nlen + 2 > end) { ++walkErrs; break; }
                    std::string n((const char*)rp, nlen);
                    rp += nlen;
                    uint16_t vlen;
                    std::memcpy(&vlen, rp, 2);
                    rp += 2;
                    if (rp + vlen > end) { ++walkErrs; break; }
                    std::string v((const char*)rp, vlen);
                    rp += vlen;
                    if (n == "name") {
                        if (r == 0) firstName = v;
                    } else if (n == "count") {
                        if (r == 0) firstCount = v;
                        if (r == 499) lastCount = v;
                    }
                }
            }
            Expect(rp <= end && walkErrs == 0,
                   "ui-bulk: 行块自描述闭合 + 500 行 key 序列/字段数全对");
            Expect(firstKey == "bulk-0" && lastKey == "bulk-499" &&
                       firstName == "条目0" && firstCount == "0" &&
                       lastCount == "3493",
                   "ui-bulk: 首尾行 key/name/count 对拍（CJK + 末行值）");
        }
    }
    lemon::scripting::SetUiHooks({nullptr, nullptr}); // 后续测试零扰动
    std::printf("script-tests: TestUiBulk OK（4×500 行 SetItems 纯净批：arena 实耗峰值 "
                "%zuB <64KiB 硬闸 + 行块闭合/首尾对拍 + tick 包络 min %.3fms，"
                "C# 编码计时见 [ui-bulk] stderr 行）\n",
                peakArena, minTickMs);
    g_sh.ResetPlayDomain();
}

// M10 批②：声明式绑定注册表端到端（ADR-023 D1/D3）——BindText/BindAttr op 走
// staging arena（捕获面按 doc 过滤解码）+ 模型级逐 key 去重（同值零 op）+
// park/resume/Reloaded 缓存作废（drain 注入引擎事件驱动——注意事件派发 = #17 帧末，
// 晚于 #15 C# 批量：注入信号下一帧 Apply 才生效，相位按此排）+ Unbind/重绑全量
// 重推。UiBindProbeBehaviour typeId 36 表尾注册（0 基——第 37 个注册）。
// 未命中响亮（bindMisses）属引擎 UiSubsystem 面 = smoke-uibind 判定，本测不设
// （捕获钩子无真实文档）。
void TestUiBind() {
    using namespace lemon::ecs;
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    Expect(timeResetFn, "ui-bind: time reset export resolved");
    timeResetFn(); // 探针按 FrameCount 相位播报——本测试 = 新一局

    lemon::scripting::UiHooks hooks{UiCapApplyOps, UiCapDrainEvents};
    lemon::scripting::SetUiHooks(hooks);
    s_uiInjectPending = false;

    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("UiBind");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().ResolveOrder();

    Entity e = s.Create();
    g_sh.AttachBehaviour(w, s, e, 36); // UiBindProbe（表尾 typeId 36）

    const char* kDoc = "Assets/UI/bind.rml";
    // 按文档过滤的 bind op 计数（对共享域任何残留串扰鲁棒——批⑧(85) 坑口径）
    auto countBind = [&](int* text, int* attr) {
        *text = 0;
        *attr = 0;
        for (const auto& op : s_uiCapOps) {
            if (std::strcmp(CapStr(op.s0), kDoc) != 0) continue;
            if (op.type == (uint8_t)lemon::ui::UiOpType::BindText) ++*text;
            else if (op.type == (uint8_t)lemon::ui::UiOpType::BindAttr) ++*attr;
        }
    };
    auto findBind = [&](lemon::ui::UiOpType type) -> const lemon::ui::UiOpC* {
        for (const auto& op : s_uiCapOps)
            if (op.type == (uint8_t)type && std::strcmp(CapStr(op.s0), kDoc) == 0)
                return &op;
        return nullptr;
    };
    auto inject = [&](lemon::ui::UiEventKind kind) {
        s_uiInjectEvent = {};
        s_uiInjectEvent.kind = (uint8_t)kind;
        std::snprintf(s_uiInjectEvent.doc, sizeof(s_uiInjectEvent.doc), "%s", kDoc);
        s_uiInjectPending = true; // 帧首 #16 窗口派发（TestUiSdk 注入同款）
    };

    // 相位与事件派发时序对齐（C# 批量 #15 先于 #17 帧末派发——注入事件下一帧
    // Apply 生效）：Unloaded 在 f4 变值后 park（f5 起变值被压 = park 真证）、
    // Loaded f5 末 resume（f6 全量重推）、Reloaded f6 末作废（f7 重推）。
    for (int f = 1; f <= 9; ++f) {
        if (f == 4) inject(lemon::ui::UiEventKind::DocumentUnloaded);
        if (f == 5) inject(lemon::ui::UiEventKind::DocumentLoaded);
        if (f == 6) inject(lemon::ui::UiEventKind::DocumentReloaded);
        s_uiCapOps.clear();
        s_uiCapArena.clear();
        w.Step(1.0f / 60.0f);
        int text = 0, attr = 0;
        countBind(&text, &attr);
        switch (f) {
        case 1:
            Expect(text == 1 && attr == 1, "ui-bind: f1 首推 text+attr 2 op");
            if (text == 1 && attr == 1) {
                const auto* t = findBind(lemon::ui::UiOpType::BindText);
                const auto* a = findBind(lemon::ui::UiOpType::BindAttr);
                Expect(t && std::strcmp(CapStr(t->s1), "hp") == 0 &&
                           std::strcmp(CapStr(t->s2), "hello") == 0,
                       "ui-bind: f1 text op key=value = hp=hello");
                Expect(a && std::strcmp(CapStr(a->s1), "hpv") == 0 &&
                           std::strcmp(CapStr(a->s2), "10") == 0,
                       "ui-bind: f1 attr op key=value = hpv=10");
            }
            break;
        case 2:
            Expect(text == 0 && attr == 0,
                   "ui-bind: f2 同值零 op（模型级逐 key 去重生效）");
            break;
        case 3: {
            Expect(text == 1 && attr == 0,
                   "ui-bind: f3 变值恰 1 op（仅 text；attr 同值早退）");
            const auto* t = findBind(lemon::ui::UiOpType::BindText);
            Expect(t && std::strcmp(CapStr(t->s2), "world") == 0,
                   "ui-bind: f3 text op 值 = world");
            break;
        }
        case 4: {
            // Unloaded 本帧 #17 才派发——变值先达（下一帧起被压）
            Expect(text == 1 && attr == 0,
                   "ui-bind: f4 变值 1 op（Unloaded 帧末才 park——派发时序对齐）");
            const auto* t = findBind(lemon::ui::UiOpType::BindText);
            Expect(t && std::strcmp(CapStr(t->s2), "parked-check") == 0,
                   "ui-bind: f4 text op 值 = parked-check");
            break;
        }
        case 5:
            Expect(text == 0 && attr == 0,
                   "ui-bind: f5 park 真证（变值被压零推送——换场防响亮噪声语义）");
            break;
        case 6:
            Expect(text == 1 && attr == 1,
                   "ui-bind: f6 resume（Loaded + 缓存作废）→ 全量 2 op 重推");
            break;
        case 7:
            Expect(text == 1 && attr == 1,
                   "ui-bind: f7 Reloaded 缓存作废 → 2 op 重灌写可达");
            break;
        case 8:
            Expect(text == 0 && attr == 0, "ui-bind: f8 Unbind → 零 op");
            break;
        case 9:
            Expect(text == 1 && attr == 1,
                   "ui-bind: f9 重绑（Bind 作废缓存）→ 全量 2 op 重推");
            break;
        }
    }

    lemon::scripting::SetUiHooks({nullptr, nullptr}); // 后续测试零扰动
    std::printf("script-tests: TestUiBind OK（九相位：首推2/同值0/变值1/末帧派发1/"
                "park真证0/resume2/Reloaded2/Unbind0/重绑2——模型级逐 key 去重 + "
                "park/resume/Reloaded 事件语义全链）\n");
    g_sh.ResetPlayDomain();
}

// M8 批⑬：帧事件注册表桥端到端（进程级 AnimEventRegistry ← tab 夹具 → vtable
// 尾加 animEventIdByName → C# AnimEvents.Define 对账红字面 + OnFrame 实例/静态
// 双路径订阅 → AnimFrame 队列 u16 逐位比较：命中/错 id/错实体三分支 +
// 未注册订阅挂空。AnimEventProbeBehaviour typeId 27 表尾注册（0 基——第 28 个注册））。
void TestAnimEventBridge() {
    using namespace lemon::ecs;
    using namespace lemon::assets;
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    Expect(timeResetFn != nullptr, "time export resolved");
    timeResetFn(); // 探针按 FrameCount 分段——本测试 = 新一局

    // 夹具（表解析/冲突行拒/漂移告警归引擎单测 TestAnimEventRegistry——此处只走桥）
    std::string err;
    Expect(SetAnimEventTable(R"({"schemaVersion":1,"name":"anim-events","rows":[
        ["name","id","payload","desc"],
        ["probe-hit","7","-",""],
        ["probe-other","9","-",""] ]})",
                             &err),
           "registry fixture injected");
    Expect(AnimEventIdByName("probe-hit") == 7 && AnimEventIdByName("nope") == 0,
           "engine lookup hit/miss");

    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("AnimEv");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().ResolveOrder();

    int sawDone = 0;
    w.SetEventSink([&](World&, const EventPacket& p) {
        if (p.type == GameEvent::Custom && p.user == 1360) ++sawDone;
    });

    Entity e = s.Create();
    s.Emplace<Transform2D>(e);
    g_sh.AttachBehaviour(w, s, e, 27); // AnimEventProbeBehaviour（typeId 27 表尾——0 基：第 28 个注册）
    Entity other = s.Create();
    s.Emplace<Transform2D>(other);

    auto pushFrame = [&](uint16_t user, Entity src, float p1 = 0.0f) {
        EventPacket p{};
        p.type = GameEvent::AnimFrame;
        p.user = user;
        p.src = src;
        p.payload[1] = p1; // ⑬c：数值载荷（引擎侧 = clip "val" → AnimatorSystem）
        w.Events().Push(p);
    };

    w.Step(0.25f); // 帧1：Define 对账（miss = stderr 红字）+ 双路径订阅 + 挂空订阅
    pushFrame(7, e, 2.5f); // 命中：id 对 + 实体对 + val 载荷（⑬c msg 重载读 P1）
    w.Step(0.25f);   // 帧2：#16 分发（Update 后）→ 双回调
    pushFrame(9, e);     // 错 id（probe-other）
    pushFrame(7, other); // 错实体
    w.Step(0.25f);       // 帧3：零触发 + 中报
    w.Step(0.25f);       // 帧4：终报 + Custom 1360 + 自毁命令
    w.Step(0.25f);       // 应用销毁
    Expect(sawDone == 1, "anim-event: probe done (Custom 1360)");

    const auto slotText = [&](const char* key) -> const char* {
        for (uint32_t i = 0; i < w.RtUi().Count(); ++i) {
            const RtUiSlot& slot = w.RtUi().At(i);
            if (std::strcmp(slot.key, key) == 0) return slot.text;
        }
        return nullptr;
    };
    const char* def = slotText("animreg");
    const char* mid = slotText("animreg-hits");
    const char* fin = slotText("animreg-final");
    const char* msg = slotText("animreg-msg");
    std::printf("script-tests: [diag] anim-event slots: def='%s' mid='%s' fin='%s' msg='%s'\n",
                def ? def : "(null)", mid ? mid : "(null)", fin ? fin : "(null)",
                msg ? msg : "(null)");
    Expect(def && std::strcmp(def, "d1 m0") == 0,
           "anim-event: Define hit=true miss=false (对账面)");
    Expect(mid && std::strcmp(mid, "1|1") == 0,
           "anim-event: hit fired on both subscribe paths");
    Expect(fin && std::strcmp(fin, "1|1") == 0,
           "anim-event: wrong id/src/unresolved never fired (三分支零触发)");
    // ⑬c：带载荷重载命中恰一次 + P1 载荷读数（2.5 → ×10 整数化 25）
    Expect(msg && std::strcmp(msg, "1|25") == 0,
           "anim-event: msg overload fired once reading payload[1] (⑬c val)");

    SetAnimEventTable(""); // 进程级状态还原（后续测试裸 id 模式起步）
    g_sh.ResetPlayDomain();
}

// M8 ⑮c：Anim.IsFinished 直读 ended 镜像（AnimFinishedProbeBehaviour typeId 28
// 表尾注册——0 基：第 29 个注册）。管线不含 AnimatorSystem——C++ 帧间直接改
// Animator2D.ended 模拟引擎置位（Once 段钳 total = 1 / Play 切段 SDK 归零 = 0）。
// 三分支：loop 恒 false（1570）/ 引擎段末置位 true（1571）/ Play 切段归零
/// false（1572）。
void TestAnimFinishedSdk() {
    using namespace lemon::ecs;
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    Expect(timeResetFn, "animfin: time reset export resolved");
    timeResetFn();

    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("AnimFin");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().ResolveOrder();

    int sawLoopFalse = 0, sawOnceTrue = 0, sawResetFalse = 0;
    w.SetEventSink([&](World&, const EventPacket& p) {
        if (p.type != GameEvent::Custom) return;
        if (p.user == 1570) ++sawLoopFalse;
        else if (p.user == 1571) ++sawOnceTrue;
        else if (p.user == 1572) ++sawResetFalse;
    });

    Entity e = s.Create();
    s.Emplace<Transform2D>(e);
    Animator2D& an = s.Emplace<Animator2D>(e);
    an.clipId = 0x77u; // walk 循环段（loop=1：ended 语义恒 0）
    an.loop = 1;
    g_sh.AttachBehaviour(w, s, e, 28); // AnimFinishedProbeBehaviour

    w.Step(0.25f); // 帧1：loop 段 ended=0 → IsFinished false
    Expect(sawLoopFalse == 1, "animfin: loop clip reads finished=false (1570)");

    s.Get<Animator2D>(e).ended = 1; // 模拟引擎 Once 段钳 total 置位（批⑮a 前的既有语义）
    w.Step(0.25f); // 帧2：ended=1 → IsFinished true
    Expect(sawOnceTrue == 1, "animfin: engine-set ended reads finished=true (1571)");

    w.Step(0.25f); // 帧3：Anim.Play 切段（SDK 写 ended=0，帧末落地）
    {
        const Animator2D& a = s.Get<Animator2D>(e);
        Expect(a.clipId == 0x88u && a.ended == 0,
               "animfin: Play wrote clip + ended=0 (切段归零)");
    }
    w.Step(0.25f); // 帧4：落地后读 → false + 自毁命令
    Expect(sawResetFalse == 1 && sawLoopFalse == 1,
           "animfin: Play resets ended → finished=false (1572, loop seen once)");
    w.Step(0.25f); // 应用销毁
    Expect(!s.Alive(e), "animfin: probe self-destroyed");
}

// ---- M8.5 批①（ADR-020）：字段元数据协议 ----
// manifest 导出对账 / attach_ex Awake 前落值（D5 时序探针）/ 空 fields 与旧槽可观察
// 等价（金回放零重录的机械证）/ field get-set roundtrip（全 POD kind + string
// 两段式 + 失败码 + 错 kind 拒绝）。三阶段各一实例（带值 → 空 JSON → 旧 Attach
// 路径），探针自毁于帧 2（两阶段销毁）——阶段间 attached 归零即事件不串段。
void TestScriptFields() {
    using namespace lemon::ecs;
    using lemon::scripting::ScriptFieldValueC;
    using lemon::scripting::ScriptFieldKind;
    constexpr const char* kCls = "FieldMetaProbeBehaviour";

    auto opsSubmit = (void (*)(unsigned char, unsigned char, uint64_t))GetExport("lemon_ops_submit");
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    auto attachEx = (int (*)(int, uint64_t, const char*))GetExport("lemon_scripts_attach_ex");
    auto fieldGet = (int (*)(uint64_t, const char*, const char*, unsigned char*, int))GetExport(
        "lemon_script_field_get");
    auto fieldSet = (int (*)(uint64_t, const char*, const char*, const unsigned char*, int))GetExport(
        "lemon_script_field_set");
    auto behAttached = (int (*)())GetExport("lemon_behaviours_attached");
    Expect(opsSubmit && timeResetFn && attachEx && fieldGet && fieldSet && behAttached,
           "M8.5 b1 field channel exports resolved");

    // ---- 1) manifest 导出对账（直调导出 + ScriptHost 缓存同源 + opt-in 对照）----
    auto manifestFn = (int (*)(unsigned char*, int))GetExport("lemon_script_fields_manifest");
    Expect(manifestFn != nullptr, "lemon_script_fields_manifest exported");
    std::vector<char> mbuf(4096);
    int mn = manifestFn((unsigned char*)mbuf.data(), (int)mbuf.size());
    while (mn == -1 && mbuf.size() < (1u << 20)) {
        mbuf.resize(mbuf.size() * 2);
        mn = manifestFn((unsigned char*)mbuf.data(), (int)mbuf.size());
    }
    Expect(mn > 0, "manifest pulled non-empty");
    const std::string man(mbuf.data(), (size_t)mn);
    Expect(g_sh.ScriptFieldsManifest() == man, "ScriptHost manifest cache identical to export");
    auto Has = [&](const char* sub) { return man.find(sub) != std::string::npos; };
    Expect(Has("\"schemaVersion\":1"), "manifest schemaVersion");
    Expect(Has("\"name\":\"FieldMetaProbeBehaviour\""), "probe type present");
    Expect(Has("\"name\":\"Speed\",\"kind\":\"float\",\"range\":[0,500]"),
           "Speed kind=float + range");
    Expect(Has("\"name\":\"Mode\",\"kind\":\"enum\",\"enum\":[\"First\",\"Strong\",\"Close\"]"),
           "Mode kind=enum + name table");
    Expect(Has("\"name\":\"Label\",\"kind\":\"string\",\"tip\":\"HUD 名\""),
           "Label kind=string + tip");
    Expect(Has("\"kind\":\"bool\"") && Has("\"kind\":\"int32\"") && Has("\"kind\":\"uint32\"") &&
               Has("\"kind\":\"double\"") && Has("\"kind\":\"vec2\"") && Has("\"kind\":\"color\""),
           "all closed-family kinds present in probe");
    Expect(Has("\"name\":\"Blade\",\"kind\":\"assetRef\",\"assetKind\":\"prefab\""),
           "M8.5 b4: AssetRef field with [Asset(Prefab)] in manifest");
    Expect(!Has("NotExposedField"), "opt-in (D1): unattributed field absent from manifest");
    const auto& names = g_sh.BehaviourTypeNames();
    Expect(names.size() == 38 && names[29] == kCls &&
               names[30] == "AssetRefProbeBehaviour" &&
               names[31] == "SdkGuardProbeBehaviour" &&
               names[32] == "AsyncRetireProbeBehaviour" &&
               names[33] == "LoadingApplyProbeBehaviour" &&
               names[34] == "TilemapProbeBehaviour" &&
               names[35] == "UiBulkProbeBehaviour" &&
               names[36] == "UiBindProbeBehaviour" &&
               names[37] == "YSortProbeBehaviour",
           "probe typeId 29 + assetRef 30 + 批⑪ guards 31/32 + 批⑬ loading-apply 33 + M9 批② tilemap 34 + M9 批⑧ uibulk 35 + M10 批② uibind 36 + M12 批② ysort 37 (tail registration)");

    // ---- 2) 世界 + 报值 sink（2100-2108 段；精确值断言）----
    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("FieldT");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().ResolveOrder();

    struct FieldReport {
        float speed, mode, flag, count, eps, labelBytes, dirX, dirY;
        uint64_t id, labelHash, tint;
        int cnt[9];
        void Reset() { *this = {}; }
    };
    FieldReport r;
    w.SetEventSink([&](World&, const EventPacket& p) {
        if (p.type != GameEvent::Custom || p.user < 2100 || p.user > 2108) return;
        ++r.cnt[p.user - 2100];
        switch (p.user) {
        case 2100: r.speed = p.payload[0]; break;
        case 2101: r.mode = p.payload[0]; break;
        case 2102: r.flag = p.payload[0]; break;
        case 2103: r.count = p.payload[0]; break;
        case 2104: r.id = p.userArg; break;
        case 2105: r.eps = p.payload[0]; break;
        case 2106: r.labelBytes = p.payload[0]; r.labelHash = p.userArg; break;
        case 2107: r.dirX = p.payload[0]; r.dirY = p.payload[1]; break;
        case 2108: r.tint = p.userArg; break;
        }
    });
    auto AllOnce = [&](const char* what) {
        for (int i = 0; i < 9; i++) {
            if (r.cnt[i] != 1) {
                Expect(false, what);
                return;
            }
        }
    };
    auto MakeEntity = [&](uint64_t ph) -> uint64_t {
        opsSubmit(0, 0, ph);
        opsSubmit(2, 0, ph); // Transform2D（找回真实 id 用）
        w.Step(0.25f);
        uint64_t found = 0;
        s.Each([&](Entity e) { // 句柄面遍历（#50 口径）；新建实体 id 取最大（池内递增）
            if (e.id > found) found = e.id;
        });
        Expect(found != 0, "entity created via ops");
        return found;
    };

    // ---- 3) 阶段 A：attach_ex 带 fields（Awake 前落值 = D5 机械证）----
    timeResetFn();
    const uint64_t e1 = MakeEntity(0x800000000000D001ull);
    r.Reset();
    // 值全取二进制精确表示；Label 换 "TD塔"（5 字节 UTF-8）证明 JSON 生效（默认是 夜战塔）
    const char* fieldsJson =
        "{\"Speed\":99,\"Mode\":2,\"Flag\":false,\"Count\":7,\"Id\":3735928559,"
        "\"Eps\":0.5,\"Label\":\"TD塔\",\"Dir\":[1.5,-2.5],\"Tint\":4278255615,"
        "\"Blade\":{\"guid\":\"8899aabbccddeeff\",\"kind\":\"prefab\"},"
        "\"NotExposedField\":123}";
    Expect(attachEx(29, e1, fieldsJson) == 1, "attach_ex with fields accepted");
    Expect(behAttached() == 1, "probe attached");

    // roundtrip（实例活着、Awake 已跑；get/set 直调导出）
    ScriptFieldValueC v{};
    Expect(fieldGet(e1, kCls, "Speed", nullptr, 0) == 16, "get cap0: POD need 16");
    Expect(fieldGet(e1, kCls, "Speed", (unsigned char*)&v, 16) == (int)ScriptFieldKind::Float,
           "get Speed kind");
    Expect(v.num == 99.0, "get Speed value (applied pre-Awake)");
    v.kind = (int)ScriptFieldKind::Float;
    v.num = 123.25;
    Expect(fieldSet(e1, kCls, "Speed", (const unsigned char*)&v, 16) == 1, "set Speed");
    Expect(fieldGet(e1, kCls, "Speed", (unsigned char*)&v, 16) == (int)ScriptFieldKind::Float &&
               v.num == 123.25,
           "get Speed roundtrip");
    v = {};
    v.kind = (int)ScriptFieldKind::Int32;
    v.u = (uint64_t)(long)-7;
    Expect(fieldSet(e1, kCls, "Count", (const unsigned char*)&v, 16) == 1, "set Count (negative)");
    v = {};
    Expect(fieldGet(e1, kCls, "Count", (unsigned char*)&v, 16) == (int)ScriptFieldKind::Int32 &&
               (int)(long)v.u == -7,
           "get Count roundtrip (sign-extended)");
    v = {};
    v.kind = (int)ScriptFieldKind::UInt32;
    v.u = 0xDEADBEEF;
    Expect(fieldSet(e1, kCls, "Id", (const unsigned char*)&v, 16) == 1, "set Id");
    v = {};
    Expect(fieldGet(e1, kCls, "Id", (unsigned char*)&v, 16) == (int)ScriptFieldKind::UInt32 &&
               (uint32_t)v.u == 0xDEADBEEFu,
           "get Id roundtrip");
    v = {};
    v.kind = (int)ScriptFieldKind::Bool;
    v.u = 1;
    Expect(fieldSet(e1, kCls, "Flag", (const unsigned char*)&v, 16) == 1, "set Flag");
    v = {};
    Expect(fieldGet(e1, kCls, "Flag", (unsigned char*)&v, 16) == (int)ScriptFieldKind::Bool &&
               v.u == 1,
           "get Flag roundtrip");
    v = {};
    v.kind = (int)ScriptFieldKind::Enum;
    v.u = 0;
    Expect(fieldSet(e1, kCls, "Mode", (const unsigned char*)&v, 16) == 1, "set Mode index 0");
    v = {};
    Expect(fieldGet(e1, kCls, "Mode", (unsigned char*)&v, 16) == (int)ScriptFieldKind::Enum &&
               v.u == 0,
           "get Mode roundtrip (index-valued)");
    v = {};
    v.kind = (int)ScriptFieldKind::Double;
    v.num = 0.75;
    Expect(fieldSet(e1, kCls, "Eps", (const unsigned char*)&v, 16) == 1, "set Eps double");
    v = {};
    Expect(fieldGet(e1, kCls, "Eps", (unsigned char*)&v, 16) == (int)ScriptFieldKind::Double &&
               v.num == 0.75,
           "get Eps roundtrip");
    v = {};
    v.kind = (int)ScriptFieldKind::Vec2;
    v.v2[0] = 6.5f;
    v.v2[1] = -0.5f;
    Expect(fieldSet(e1, kCls, "Dir", (const unsigned char*)&v, 16) == 1, "set Dir vec2");
    v = {};
    Expect(fieldGet(e1, kCls, "Dir", (unsigned char*)&v, 16) == (int)ScriptFieldKind::Vec2 &&
               v.v2[0] == 6.5f && v.v2[1] == -0.5f,
           "get Dir roundtrip");
    v = {};
    v.kind = (int)ScriptFieldKind::Color;
    v.u = 0x11223344;
    Expect(fieldSet(e1, kCls, "Tint", (const unsigned char*)&v, 16) == 1, "set Tint color");
    v = {};
    Expect(fieldGet(e1, kCls, "Tint", (unsigned char*)&v, 16) == (int)ScriptFieldKind::Color &&
               (uint32_t)v.u == 0x11223344u,
           "get Tint roundtrip");
    // string 两段式
    const char* newLabel = "abc";
    Expect(fieldSet(e1, kCls, "Label", (const unsigned char*)newLabel, 3) == 1, "set Label utf8");
    int need = fieldGet(e1, kCls, "Label", nullptr, 0);
    Expect(need == 4, "get Label cap0 need = bytes+1");
    char lb[16] = {};
    Expect(fieldGet(e1, kCls, "Label", (unsigned char*)lb, (int)sizeof lb) ==
               (int)ScriptFieldKind::String,
           "get Label kind");
    Expect(std::strcmp(lb, "abc") == 0, "get Label roundtrip");
    // M8.5 批④：assetRef 字段（值形态 {"guid","kind"}；U = guid 全量，Aux = 类别）
    v = {};
    Expect(fieldGet(e1, kCls, "Blade", (unsigned char*)&v, 16) ==
               (int)ScriptFieldKind::AssetRef &&
               v.u == 0x8899aabbccddeeffull && v.aux == 0,
           "assetRef: attach_ex applied {guid,kind} (prefab)");
    v = {};
    v.kind = (int)ScriptFieldKind::AssetRef;
    v.u = 0x0011223344556677ull;
    v.aux = (uint32_t)lemon::scripting::AssetKindFromName("audio");
    Expect(fieldSet(e1, kCls, "Blade", (const unsigned char*)&v, 16) == 1,
           "assetRef: set guid+kind");
    v = {};
    Expect(fieldGet(e1, kCls, "Blade", (unsigned char*)&v, 16) ==
               (int)ScriptFieldKind::AssetRef &&
               v.u == 0x0011223344556677ull && v.aux == (uint32_t)lemon::scripting::AssetKindFromName("audio"),
           "assetRef: get roundtrip keeps kind");

    // 失败码 + 错 kind 拒绝
    Expect(fieldGet(e1, kCls, "Nope", nullptr, 0) == -1, "get unknown field = -1");
    Expect(fieldGet(0xDEAD, kCls, "Speed", nullptr, 0) == -1, "get unknown entity = -1");
    Expect(fieldGet(e1, "NoSuchClass", "Speed", nullptr, 0) == -1, "get unknown class = -1");
    v = {};
    v.kind = (int)ScriptFieldKind::Bool; // 声明 float 的字段喂 Bool 变体 = 拒
    v.u = 1;
    Expect(fieldSet(e1, kCls, "Speed", (const unsigned char*)&v, 16) == 0,
           "set kind-mismatch rejected");
    v = {};
    Expect(fieldGet(e1, kCls, "Speed", (unsigned char*)&v, 16) == (int)ScriptFieldKind::Float &&
               v.num == 123.25,
           "Speed unaffected by rejected set");

    w.Step(0.25f); // 帧2：探针自毁入队 + Awake 报值经 #15 到 sink
    w.Step(0.25f); // 销毁应用
    Expect(behAttached() == 0, "phase A probe destroyed");
    AllOnce("phase A: all 9 field reports exactly once");
    Expect(r.speed == 99.0f && r.mode == 2.0f && r.flag == 0.0f && r.count == 7.0f &&
               r.id == 3735928559ull && r.eps == 0.5f && r.dirX == 1.5f && r.dirY == -2.5f &&
               r.tint == 4278255615ull,
           "phase A: JSON values visible in Awake (pre-Awake application, D5)");
    Expect(r.labelBytes == 5.0f && r.labelHash == Fnv64("TD塔"),
           "phase A: Label utf8 applied (5 bytes + fnv)"); // 批⑮ #98：T+D+塔(3B)=5，原消息写 4 误导读红字方向

    // ---- 4) 阶段 B/C：空 JSON 与旧 Attach 路径的可观察等价（ADR-020 M5 机械证）----
    FieldReport defB{}, defC{};
    timeResetFn();
    const uint64_t e2 = MakeEntity(0x800000000000D002ull);
    r.Reset();
    Expect(attachEx(29, e2, "") == 1, "attach_ex empty json accepted");
    w.Step(0.25f);
    w.Step(0.25f);
    Expect(behAttached() == 0, "phase B probe destroyed");
    defB = r;
    timeResetFn();
    const uint64_t e3 = MakeEntity(0x800000000000D003ull);
    r.Reset();
    g_sh.AttachBehaviour(w, s, Entity{e3}, 29); // 旧路径（结构命令装配同款导出）
    w.Step(0.25f);
    w.Step(0.25f);
    Expect(behAttached() == 0, "phase C probe destroyed");
    defC = r;
    // 默认值精确断言（B）
    Expect(defB.speed == 7.5f && defB.mode == 1.0f && defB.flag == 1.0f && defB.count == -42.0f &&
               defB.id == 0x1234ABCDull && defB.eps == 0.25f && defB.dirX == 3.0f &&
               defB.dirY == -4.0f && defB.tint == 0xFFCC8800ull,
           "phase B: ctor defaults reported");
    Expect(defB.labelBytes == 9.0f && defB.labelHash == Fnv64("夜战塔"),
           "phase B: default Label utf8 (9 bytes)");
    // B ≡ C（可观察等价：值 + 每码恰一次）
    bool eq = true;
    for (int i = 0; i < 9; i++) eq = eq && defB.cnt[i] == 1 && defC.cnt[i] == defB.cnt[i];
    eq = eq && defB.speed == defC.speed && defB.mode == defC.mode && defB.flag == defC.flag &&
         defB.count == defC.count && defB.id == defC.id && defB.eps == defC.eps &&
         defB.labelBytes == defC.labelBytes && defB.labelHash == defC.labelHash &&
         defB.dirX == defC.dirX && defB.dirY == defC.dirY && defB.tint == defC.tint;
    Expect(eq, "empty-fields attach_ex ≡ legacy attach (observable equivalence)");
}

// ---- M8.5 批②（ADR-020 M4/M5）：影子值袋 → attach_ex 端到端 ----
// 档（手写 .scene 原文，scripts[].fields）→ SceneArchive::Load → 袋 → 编辑器/装载
// 同款解析入口（ResolveSlotBehaviourEx）→ Awake 报值。两阶段对拍：带字段档 = 档内
// 值；无 fields 键档 = C# 默认值（旧档零漂移的可观察面）。
void TestFieldBagAttach() {
    using namespace lemon::ecs;
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    Expect(timeResetFn != nullptr, "M8.5 b2 bag-attach exports resolved");

    struct Rep {
        float speed, mode, flag, count, eps, labelBytes, dirX, dirY;
        uint64_t id, labelHash, tint;
        bool sawBag;
        int cnt[9];
    };
    // 单阶段：独立世界（sink/时间隔离）+ 档装载 + 袋透传解析 + 两帧（Awake 报值经
    // #15 到 sink；探针帧 2 自毁）
    auto RunPhase = [&](const char* sceneJson, Rep& out) {
        timeResetFn();
        // 两阶段各自的实体句柄同号（每 World 首个实体）——必须清上一阶段的托管
        // 实例表，否则 (typeId, 实体) 撞键（编辑器 EnterPlay 同款两拍：Time 归零 +
        // ResetPlayDomain 清残留实例）
        g_sh.ResetPlayDomain();
        WorldDesc d;
        d.threadCount = 1;
        World w(d);
        Scene& s = w.CreateScene("BagAttach");
        w.SetActiveScene(&s);
        w.SetScriptBackend(&g_sh);
        w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
        w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
        w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
        w.Pipeline().ResolveOrder();
        out = Rep{};
        w.SetEventSink([&](World&, const EventPacket& p) {
            if (p.type != GameEvent::Custom || p.user < 2100 || p.user > 2108) return;
            ++out.cnt[p.user - 2100];
            switch (p.user) {
            case 2100: out.speed = p.payload[0]; break;
            case 2101: out.mode = p.payload[0]; break;
            case 2102: out.flag = p.payload[0]; break;
            case 2103: out.count = p.payload[0]; break;
            case 2104: out.id = p.userArg; break;
            case 2105: out.eps = p.payload[0]; break;
            case 2106: out.labelBytes = p.payload[0]; out.labelHash = p.userArg; break;
            case 2107: out.dirX = p.payload[0]; out.dirY = p.payload[1]; break;
            case 2108: out.tint = p.userArg; break;
            }
        });
        Expect(SceneArchive::Load(s, sceneJson), "bag-attach: scene archive loaded");
        int resolved = 0;
        bool sawBag = false;
        s.Each([&](Entity e) {
            lemon::scripting::ScriptBox* sb = s.TryGet<lemon::scripting::ScriptBox>(e);
            if (!sb) return;
            const lemon::scripting::ScriptFieldBag* bag = s.TryGet<lemon::scripting::ScriptFieldBag>(e);
            if (bag) sawBag = true;
            for (uint32_t i = 0; i < sb->count; ++i) {
                if (sb->slots[i].typeId >= 0) continue;
                // 装配入口 = 编辑器 EnterPlay / lemon-game 装载同一函数
                g_sh.ResolveSlotBehaviourEx(w, s, e, i, 29,
                                            lemon::scripting::FieldsJsonOf(bag, sb->slots[i].className));
                ++resolved;
            }
        });
        Expect(resolved == 1, "bag-attach: one slot resolved");
        out.sawBag = sawBag;
        w.Step(0.25f); // Awake 报值派发
        w.Step(0.25f); // 探针自毁应用
    };

    // 阶段 A：档内字段生效（含 CJK string / vec2 / color）
    Rep a{};
    RunPhase(R"({"schemaVersion":2,"name":"BagAttach","entities":[)"
             R"({"components":{"Transform2D":{"pos":[0,0]}},)"
             R"("scripts":[{"guid":0,"class":"FieldMetaProbeBehaviour",)"
             R"("fields":{"Speed":99,"Mode":2,"Flag":false,"Count":7,"Id":3735928559,)"
             R"("Eps":0.5,"Label":"TD塔","Dir":[1.5,-2.5],"Tint":4278255615}}]}]})",
             a);
    Expect(a.sawBag, "phase A: bag built from scripts[].fields");
    bool allOnceA = true;
    for (int i = 0; i < 9; ++i) allOnceA = allOnceA && a.cnt[i] == 1;
    Expect(allOnceA, "phase A: 9 reports exactly once");
    Expect(a.speed == 99.0f && a.mode == 2.0f && a.flag == 0.0f && a.count == 7.0f &&
               a.id == 3735928559ull && a.eps == 0.5f && a.dirX == 1.5f && a.dirY == -2.5f &&
               a.tint == 4278255615ull,
           "phase A: scene-archived fields visible in Awake (bag → attach_ex)");
    Expect(a.labelBytes == 5.0f && a.labelHash == Fnv64("TD塔"),
           "phase A: CJK string field applied from archive");

    // 阶段 B：无 fields 键（旧档）= C# 默认值（零漂移）
    Rep b{};
    RunPhase(R"({"schemaVersion":2,"name":"BagAttach","entities":[)"
             R"({"components":{"Transform2D":{"pos":[0,0]}},)"
             R"("scripts":[{"guid":0,"class":"FieldMetaProbeBehaviour"}]}]})",
             b);
    Expect(!b.sawBag, "phase B: legacy archive has no bag");
    bool allOnceB = true;
    for (int i = 0; i < 9; ++i) allOnceB = allOnceB && b.cnt[i] == 1;
    Expect(allOnceB, "phase B: 9 reports exactly once");
    Expect(b.speed == 7.5f && b.mode == 1.0f && b.flag == 1.0f && b.count == -42.0f &&
               b.id == 0x1234ABCDull && b.eps == 0.25f && b.dirX == 3.0f && b.dirY == -4.0f &&
               b.tint == 0xFFCC8800ull,
           "phase B: legacy archive yields ctor defaults");
    Expect(b.labelBytes == 9.0f && b.labelHash == Fnv64("夜战塔"),
           "phase B: default Label (9 bytes)");
}

// ---- M8.5 批④（ADR-020 D7）：AssetRef 类型 + SDK 重载守卫 ----
// 探针（typeId 30）在 Awake 跑断言集，事件 2111 载荷 = 失败计数（0 = 全过）：
// FromHex/Hex 全宽往返、坏 hex = 空引用、GuidLow32 换算、值语义相等、以及
// Instantiate.Prefab / Audio.Play 的"空/错类目不实例化不播"守卫。
void TestAssetRefSdk() {
    using namespace lemon::ecs;
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    Expect(timeResetFn != nullptr, "assetref probe exports resolved");
    timeResetFn();

    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("AREF");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().ResolveOrder();

    int fails = -1;
    w.SetEventSink([&](World&, const EventPacket& p) {
        if (p.type == GameEvent::Custom && p.user == 2111) fails = (int)p.payload[0];
    });
    Entity e = s.Create();
    g_sh.AttachBehaviour(w, s, e, 30); // AssetRefProbeBehaviour（表尾 typeId 30）
    w.Step(0.25f);                     // Awake 报失败计数
    w.Step(0.25f);                     // 探针自毁应用
    Expect(fails == 0,
           "AssetRef SDK: hex roundtrip/low32/equality + prefab+audio overload guards");
}

// ---- M8.5 批⑫（评审 #63）：op4/C# AddComponent 运行期挂载携带袋内序列化字段 ----
// ApplyStructural case 4 原走 AttachBehaviour（无字段）——运行期经 C# AddComponent
// 挂上的脚本永远拿不到 scripts[].fields 序列化值（ADR-020 M5 承诺缺口）。修后：
// 实体袋有该类条目 → 单发 attach_ex 携带 FieldsJsonOf（Awake 前落值）；无袋实体
// 仍走批量路径（零扰动）。对拍两阶段：有袋 = 档内值；无袋 = C# 默认值。
void TestOp4AttachFields() {
    using namespace lemon::ecs;
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    auto opsSubmit =
        (void (*)(unsigned char, unsigned char, uint64_t))GetExport("lemon_ops_submit");
    Expect(timeResetFn != nullptr && opsSubmit != nullptr, "op4-fields: exports resolved");

    struct Rep {
        float speed = -1.0f;
        int cnt[9] = {};
    };
    auto RunPhase = [&](bool withBag, Rep& out) {
        timeResetFn();
        g_sh.ResetPlayDomain(); // 每 Phase 独立世界，实体同号——清托管实例表防撞键
        WorldDesc d;
        d.threadCount = 1;
        World w(d);
        Scene& s = w.CreateScene("Op4Bag");
        w.SetActiveScene(&s);
        w.SetScriptBackend(&g_sh);
        w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
        w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
        w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
        w.Pipeline().ResolveOrder();
        out = Rep{};
        w.SetEventSink([&](World&, const EventPacket& p) {
            if (p.type != GameEvent::Custom || p.user < 2100 || p.user > 2108) return;
            ++out.cnt[p.user - 2100];
            if (p.user == 2100) out.speed = p.payload[0];
        });
        Entity e = s.Create();
        if (withBag) { // 袋条目 = 场景档 scripts[].fields 装载后的编辑态同构
            auto& bag = s.Emplace<lemon::scripting::ScriptFieldBag>(e);
            lemon::scripting::SetFieldsJson(bag, "FieldMetaProbeBehaviour",
                                            R"({"Speed":123})");
        }
        opsSubmit(4, 29 /*FieldMetaProbeBehaviour typeId*/, e.id); // C# AddComponent 同队列
        w.Step(0.25f); // ApplyStructural 帧首应用：attach_ex 带 fields → Awake 报值
        w.Step(0.25f); // 事件派发/探针自毁余波
    };

    Rep a{};
    RunPhase(true, a);
    Expect(a.cnt[0] == 1 && a.speed == 123.0f,
           "op4 with bag: Awake sees serialized Speed=123 (attach_ex fields landed)");
    Rep b{};
    RunPhase(false, b);
    Expect(b.cnt[0] == 1 && b.speed == 7.5f,
           "op4 without bag: C# default 7.5 (legacy batch path untouched)");
}

// ---- M9 批②：Lemon.Tilemap 查询门面端到端（vtable 三槽 + 场景作用域 + 降级）；
// M12 批③：多层扩展（layerCount / 按层取瓦 / LayerId）----
// Phase A：4×4 三层图（cell 32）——Ground（id 1，列 x=2 行 0..2 墙，碰撞）+
// Deco（id 2，order 10，(1,1) 瓦 5、其余哨兵，不碰撞）+ Terrain（id 3，地形层，
// (1,1) 地形 7、其余 0；M14 批②a）。直接置派生字段（Resolver 本体由 engine-tests
// 钉住；此处钉桥 + g_scene 作用域 + C# 全 API 面）。
// Phase B：无图场景同探针 → 降级口径（Info=false/GetTile=-1/IsWalkable=true/
// 转换哨兵/L0/i000/地形 0）。
void TestTilemapChannel() {
    using namespace lemon::ecs;
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    auto opsSubmit =
        (void (*)(unsigned char, unsigned char, uint64_t))GetExport("lemon_ops_submit");
    Expect(timeResetFn != nullptr && opsSubmit != nullptr, "tilemap: exports resolved");

    auto RunPhase = [&](bool withMap, std::string& slotText) {
        timeResetFn();
        g_sh.ResetPlayDomain(); // 每 Phase 独立世界，实体同号——清托管实例表防撞键
        WorldDesc d;
        d.threadCount = 1;
        World w(d);
        Scene& s = w.CreateScene("Tmap");
        w.SetActiveScene(&s);
        w.SetScriptBackend(&g_sh);
        w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
        w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
        w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
        w.Pipeline().ResolveOrder();
        if (withMap) {
            auto tm = std::make_unique<TilemapData>();
            tm->w = 4;
            tm->h = 4;
            tm->cell = 32;
            tm->chunksX = tm->chunksY = 1;
            tm->resolveEpoch = 1;

            TilemapLayer ground;
            ground.id = 1;
            ground.name = "Ground";
            ground.tilesetGuid = 0x7e59000000000001ull;
            ground.order = -32768;
            ground.collision = true;
            ground.enabled = true;
            ground.tiles.assign(16, 0);
            ground.tiles[2] = ground.tiles[6] = ground.tiles[10] = 1; // 列 x=2 墙
            ground.tileSpriteIds.assign(2, 0);
            ground.tileSolid = {0, 1};
            ground.tileGroups = {0, 0};
            ground.chunkEpoch.assign(1, 1);
            ground.resolved = true;

            TilemapLayer deco;
            deco.id = 2;
            deco.name = "Deco";
            deco.tilesetGuid = 0x7e59000000000002ull;
            deco.order = 10;
            deco.collision = false;
            deco.enabled = true;
            deco.tiles.assign(16, kNoTile);
            deco.tiles[1 * 4 + 1] = 5;
            deco.tileSpriteIds.assign(6, 0);
            deco.tileSolid.assign(6, 0);
            deco.tileGroups.assign(6, 0);
            deco.chunkEpoch.assign(1, 1);
            deco.resolved = true;

            // M14 批②a：地形层 id 3（(1,1) 地形 7；定义快照手种 id 7 / level 0）
            TilemapLayer terrain;
            terrain.id = 3;
            terrain.name = "Terrain";
            terrain.tilesetGuid = 0x7e59000000000003ull;
            terrain.order = 20;
            terrain.kind = TilemapLayerKind::Terrain;
            terrain.collision = false;
            terrain.enabled = true;
            terrain.terrains.assign(16, 0);
            terrain.terrains[1 * 4 + 1] = 7;
            TerrainDefSnapshot tdef;
            tdef.id = 7;
            tdef.level = 0;
            for (uint32_t i = 0; i < 16; ++i) tdef.tiles[i] = i;
            terrain.terrainDefs.push_back(tdef);
            terrain.resolved = true;

            tm->layers.push_back(std::move(ground));
            tm->layers.push_back(std::move(deco));
            tm->layers.push_back(std::move(terrain));
            tm->nextLayerId = 4;
            // M14 批②b：墙改由 Ground tileSolid 合并派生（不再手种 walkable）——
            // 先断言与原手种值（x=2 列三格 = 0）一致，再铺手绘阻挡位 (1,1)
            Expect(tm->RebuildMergedWalkable(), "tilemap: fixture merge rebuild changes");
            Expect(tm->walkable[2] == 0 && tm->walkable[6] == 0 && tm->walkable[10] == 0 &&
                       tm->walkable[0] == 1 && tm->walkable[5] == 1,
                   "tilemap: fixture rebuild matches hand-seeded walkable");
            tm->blocked.assign(16, 0);
            tm->blocked[1 * 4 + 1] = kBlockHand;
            tm->RebuildMergedWalkable();
            s.SetTilemap(std::move(tm));
        }
        int sawDone = 0;
        w.SetEventSink([&](World&, const EventPacket& p) {
            if (p.type == GameEvent::Custom && p.user == 1261) ++sawDone;
        });
        Entity e = s.Create();
        opsSubmit(4, 34 /*TilemapProbeBehaviour*/, e.id); // op4 结构化挂载
        w.Step(0.25f);
        w.Step(0.25f);
        Expect(sawDone == 1, "tilemap: probe done (Custom 1261)");
        // 三槽：tmap（既有 13 段）+ tmapg（M14 批②a 地形段）+ tmapb（批②b 阻挡段；
        // RtUi 47 字符截断防线——各自独立槽）
        slotText.clear();
        std::string gtext;
        std::string btext;
        for (uint32_t i = 0; i < w.RtUi().Count(); ++i) {
            const RtUiSlot& slot = w.RtUi().At(i);
            if (std::strcmp(slot.key, "tmap") == 0) slotText = slot.text;
            if (std::strcmp(slot.key, "tmapg") == 0) gtext = slot.text;
            if (std::strcmp(slot.key, "tmapb") == 0) btext = slot.text;
        }
        if (!gtext.empty()) slotText += " " + gtext;
        if (!btext.empty()) slotText += " " + btext;
        std::printf("script-tests: [diag] tilemap slot: '%s'\n", slotText.c_str());
    };

    std::string withMap, noMap;
    RunPhase(true, withMap);
    Expect(withMap == "T 4x4c32 L3 t10-1-15 wTFF c20 p8016 i120 g7000 b1F1T0F330",
           "tilemap: multi-layer full API (info/get/walk/convert/layer id/terrain/blocked)");
    RunPhase(false, noMap);
    Expect(noMap == "F 0x0c0 L0 t-1-1-1-1-1 wTTT c-1-1 p-1-1 i000 g0000 b0T0T0T000",
           "tilemap: no-map degradation (vacuous walkable + sentinels + L0 + terrain/blocked 0)");
    g_sh.ResetPlayDomain(); // 收尾自清（同上）
}

// ---- M12 批②（ADR-026 D3）：SpriteRenderer.YSort 属性 → flags → 提取 order 端到端 ----
// C# 侧只证「属性读写 Flags bit3 且保留 enabled」；勾选后的语义（order = 世界 Y，
// 手填 order 失效）由引擎侧对拍：探针写回 SortOrder=7 / y=100.5，宿主用独立图集跑
// 真实 SceneExtractor，断言包 order = 101。
void TestYSortSdk() {
    using namespace lemon::ecs;
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    auto opsSubmit =
        (void (*)(unsigned char, unsigned char, uint64_t))GetExport("lemon_ops_submit");
    Expect(timeResetFn != nullptr && opsSubmit != nullptr, "ysort: exports resolved");

    timeResetFn();
    g_sh.ResetPlayDomain(); // 每 Phase 独立世界，实体同号——清托管实例表防撞键
    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("YSort");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().ResolveOrder();

    int sawDone = 0;
    w.SetEventSink([&](World&, const EventPacket& p) {
        if (p.type == GameEvent::Custom && p.user == 1262) ++sawDone;
    });
    Entity e = s.Create();
    s.Emplace<Transform2D>(e, Transform2D{{300.0f, 20.0f}});
    opsSubmit(4, 37 /*YSortProbeBehaviour*/, e.id); // op4 结构化挂载
    for (int i = 0; i < 3; ++i) w.Step(0.25f); // f1 AddComponent 入队 → f2 读改写上报
    Expect(sawDone == 1, "ysort: probe done (Custom 1262)");
    std::string slot;
    if (w.RtUi().Count() == 1) slot = w.RtUi().At(0).text;
    std::printf("script-tests: [diag] ysort slot: '%s'\n", slot.c_str());
    Expect(slot == "FTTT f12",
           "ysort: property default off / set keeps enabled bit / clear restores / forwards");

    // 引擎侧：组件带 bit3、手填 order 原样保留；提取 order = round(100.5) = 101
    const SpriteRenderer* sr = s.TryGet<SpriteRenderer>(e);
    Expect(sr != nullptr && sr->flags == (kSrEnabled | kSrYSort) && sr->sortOrder == 7,
           "ysort: engine component carries bit3 next to the untouched manual order");
    lemon::renderer::AtlasRegistry atlas;
    atlas.RegisterAtlas(0, lemon::rhi::Texture{}, 8, 8);
    const uint32_t sid = atlas.AddSprite(0, 0, 0, 8, 8);
    Expect(sid == 1, "ysort: fixture sprite is id 1 (probe hardcodes SpriteId=1)");
    lemon::renderer::RenderableManager rm;
    lemon::renderer::SceneExtractor ex;
    rm.ClearViewport();
    ex.Extract(s, atlas, rm);
    const auto pk = rm.Extract(atlas, 1.0f);
    const int order = pk.size() == 1
                          ? (int)((pk[0].sortKey >> 24) & 0xFFFFull) - 32768
                          : -100000;
    Expect(pk.size() == 1 && order == 101,
           "ysort: extracted order = round(worldY) even though manual order is 7");
    g_sh.ResetPlayDomain(); // 收尾自清（同上）
}

// ---- M8.5 批⑤（ADR-020 M6）：热重载自动保值（`__f:` 前缀）----
// 回路：.scene 真源 → attach_ex 落值 → Play 中调参（活值）→ 整域换装（自动捕获）→
// 重挂（带**同一份** scene fieldsJson）→ 断言活值赢过 scene 值。
// 关键两条：
//   1) 活值优先：重挂时 attach_ex 先落 scene 快照，自动保值随后覆盖 —— 若顺序反了
//      （或自动保值没生效），Speed/Count/Mode 会退回 scene 值，断言当场红；
//   2) string 不入包：Label 必须回 scene 值（"场景"），且 dropped 计数 = 1 —— 这是
//      白名单边界的机械证，不是"顺手实现"。
void TestHotReloadFieldPreservation() {
    using namespace lemon::ecs;
    using lemon::scripting::ScriptFieldValueC;
    using lemon::scripting::ScriptFieldKind;
    constexpr const char* kCls = "FieldMetaProbeBehaviour";

    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    auto attachEx = (int (*)(int, uint64_t, const char*))GetExport("lemon_scripts_attach_ex");
    auto fieldGet = (int (*)(uint64_t, const char*, const char*, unsigned char*, int))GetExport(
        "lemon_script_field_get");
    auto fieldSet = (int (*)(uint64_t, const char*, const char*, const unsigned char*, int))GetExport(
        "lemon_script_field_set");
    auto behAttached = (int (*)())GetExport("lemon_behaviours_attached");
    auto hrFields = (int (*)(int*, int*))GetExport("lemon_hr_fields");
    Expect(timeResetFn && attachEx && fieldGet && fieldSet && behAttached && hrFields,
           "M8.5 b5 hot-reload exports resolved");
    timeResetFn();

    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("HotBag");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().ResolveOrder();

    // .scene 真源（重挂时原样再喂一次：模拟"换装后从存档重建"）
    const char* sceneFields = R"({"Speed":1.5,"Count":7,"Mode":0,"Label":"场景"})";
    Entity e = s.Create();
    const uint64_t eid = e.id;
    Expect(attachEx(29, eid, sceneFields) == 1, "b5: attach_ex with scene fields");
    ScriptFieldValueC v{};
    Expect(fieldGet(eid, kCls, "Speed", (unsigned char*)&v, 16) == (int)ScriptFieldKind::Float &&
               v.num == 1.5,
           "b5: scene value applied");

    // Play 中调参（活值）——九个非 string 字段全改，Label 也改（验证它被丢弃）
    v = {};
    v.kind = (int)ScriptFieldKind::Float;
    v.num = 42.25;
    Expect(fieldSet(eid, kCls, "Speed", (const unsigned char*)&v, 16) == 1, "b5: set Speed");
    v = {};
    v.kind = (int)ScriptFieldKind::Int32;
    v.u = (uint64_t)(long)-9;
    Expect(fieldSet(eid, kCls, "Count", (const unsigned char*)&v, 16) == 1, "b5: set Count");
    v = {};
    v.kind = (int)ScriptFieldKind::Enum;
    v.u = 2;
    Expect(fieldSet(eid, kCls, "Mode", (const unsigned char*)&v, 16) == 1, "b5: set Mode");
    v = {};
    v.kind = (int)ScriptFieldKind::Bool;
    v.u = 0;
    Expect(fieldSet(eid, kCls, "Flag", (const unsigned char*)&v, 16) == 1, "b5: set Flag");
    v = {};
    v.kind = (int)ScriptFieldKind::UInt32;
    v.u = 0xFEEDFACE;
    Expect(fieldSet(eid, kCls, "Id", (const unsigned char*)&v, 16) == 1, "b5: set Id");
    v = {};
    v.kind = (int)ScriptFieldKind::Double;
    v.num = 1.0 / 3.0;
    Expect(fieldSet(eid, kCls, "Eps", (const unsigned char*)&v, 16) == 1, "b5: set Eps");
    v = {};
    v.kind = (int)ScriptFieldKind::Vec2;
    v.v2[0] = -12.5f;
    v.v2[1] = 8.25f;
    Expect(fieldSet(eid, kCls, "Dir", (const unsigned char*)&v, 16) == 1, "b5: set Dir");
    v = {};
    v.kind = (int)ScriptFieldKind::Color;
    v.u = 0xA1B2C3D4u;
    Expect(fieldSet(eid, kCls, "Tint", (const unsigned char*)&v, 16) == 1, "b5: set Tint");
    v = {};
    v.kind = (int)ScriptFieldKind::AssetRef;
    v.u = 0xCAFEBABE12345678ull;
    v.aux = (uint32_t)lemon::scripting::AssetKindFromName("audio");
    Expect(fieldSet(eid, kCls, "Blade", (const unsigned char*)&v, 16) == 1, "b5: set Blade");
    const char* liveLabel = "活值";
    Expect(fieldSet(eid, kCls, "Label", (const unsigned char*)liveLabel, 6) == 1,
           "b5: set Label (string, 不入包)");

    // ---- 整域换装：自动捕获 ----
    const auto info = g_sh.HotReloadAssembly(LEMON_SCRIPT_DIR "/TestScript.dll");
    Expect(info.ok, "b5: hot reload ok");
    Expect(behAttached() == 0, "b5: instances dropped by reload");
    int restored = -1, dropped = -1;
    int bags = hrFields(&restored, &dropped);
    std::printf("script-tests: [diag] hot-reload fields: restored=%d dropped=%d bags=%d\n",
                restored, dropped, bags);
    Expect(bags == 0, "b5: no unconsumed bag");
    Expect(restored == 0 && dropped == 1,
           "b5: capture = 9 fields in bag + 1 string dropped (Label)");

    // ---- 重挂（同一份 scene 快照）：自动保值覆盖 scene 值 ----
    Expect(attachEx(29, eid, sceneFields) == 1, "b5: re-attach after reload");
    Expect(hrFields(&restored, &dropped) == 0 && restored == 9 && dropped == 1,
           "b5: restore = 9 fields, 1 drop (string boundary)");

    v = {};
    Expect(fieldGet(eid, kCls, "Speed", (unsigned char*)&v, 16) == (int)ScriptFieldKind::Float &&
               v.num == 42.25,
           "b5: live Speed survives reload (beats scene 1.5)");
    v = {};
    Expect(fieldGet(eid, kCls, "Count", (unsigned char*)&v, 16) == (int)ScriptFieldKind::Int32 &&
               (int)(long)v.u == -9,
           "b5: live Count survives (negative int32)");
    v = {};
    Expect(fieldGet(eid, kCls, "Mode", (unsigned char*)&v, 16) == (int)ScriptFieldKind::Enum &&
               v.u == 2,
           "b5: live enum survives (long-normalized in bag)");
    v = {};
    Expect(fieldGet(eid, kCls, "Flag", (unsigned char*)&v, 16) == (int)ScriptFieldKind::Bool &&
               v.u == 0,
           "b5: live bool survives");
    v = {};
    Expect(fieldGet(eid, kCls, "Id", (unsigned char*)&v, 16) == (int)ScriptFieldKind::UInt32 &&
               (uint32_t)v.u == 0xFEEDFACEu,
           "b5: live uint32 survives");
    v = {};
    Expect(fieldGet(eid, kCls, "Eps", (unsigned char*)&v, 16) == (int)ScriptFieldKind::Double &&
               v.num == 1.0 / 3.0,
           "b5: live double survives (bit-exact)");
    v = {};
    Expect(fieldGet(eid, kCls, "Dir", (unsigned char*)&v, 16) == (int)ScriptFieldKind::Vec2 &&
               v.v2[0] == -12.5f && v.v2[1] == 8.25f,
           "b5: live vec2 survives");
    v = {};
    Expect(fieldGet(eid, kCls, "Tint", (unsigned char*)&v, 16) == (int)ScriptFieldKind::Color &&
               (uint32_t)v.u == 0xA1B2C3D4u,
           "b5: live color survives");
    v = {};
    Expect(fieldGet(eid, kCls, "Blade", (unsigned char*)&v, 16) ==
               (int)ScriptFieldKind::AssetRef &&
               v.u == 0xCAFEBABE12345678ull &&
               v.aux == (uint32_t)lemon::scripting::AssetKindFromName("audio"),
           "b5: live assetRef survives (guid + kind)");
    int need = fieldGet(eid, kCls, "Label", nullptr, 0);
    char lb[16] = {};
    Expect(need == 7 && fieldGet(eid, kCls, "Label", (unsigned char*)lb, (int)sizeof lb) ==
                            (int)ScriptFieldKind::String &&
               std::strcmp(lb, "场景") == 0,
           "b5: string NOT preserved (bag contract) — scene value back");

    // 收尾：探针自毁（帧 2 入队 → 帧 3 应用）→ 实例表归零，不给后续用例留残留
    w.Step(0.25f);
    w.Step(0.25f);
    w.Step(0.25f);
    Expect(behAttached() == 0, "b5: probe destroyed after assertions");
}

// ---------------------------------------------------------------------------
// M8.5 评审批⑪：SDK 入口护栏（探针 typeId 31 = SdkGuardProbeBehaviour）。
// C# 侧终报 Custom 2210 载荷 = 失败计数（StateBag enum 三态/事件越界闸/hex 严格
// 口径/Anim uint 0 闸/await 无效 op 直跑）；UI null 归一 + 去重键防碰撞由
// UiCap 钩子对拍 ops（#31/#81）；#76 重复挂载 O(1) 判重 = behAttached 计数不增。
// ---------------------------------------------------------------------------
void TestSdkGuards() {
    using namespace lemon::ecs;
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    auto behAttached = (int (*)())GetExport("lemon_behaviours_attached");
    Expect(timeResetFn && behAttached, "sdk-guards: exports resolved");
    timeResetFn(); // 探针按 FrameCount 分段

    lemon::scripting::UiHooks hooks{UiCapApplyOps, UiCapDrainEvents};
    lemon::scripting::SetUiHooks(hooks);
    s_uiInjectPending = false; // 不注入 UI 事件（TestUiSdk 的直灌面与本测无关）

    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("SdkGuardT");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().ResolveOrder();

    int fails = -1;
    w.SetEventSink([&](World&, const EventPacket& p) {
        if (p.type == GameEvent::Custom && p.user == 2210) fails = (int)p.payload[0];
    });

    // ---- #76：同实体同类型二次挂载 = 拒绝（ByEntity O(1) 判重与线性扫描等价）----
    Entity e = s.Create();
    g_sh.AttachBehaviour(w, s, e, 31); // SdkGuardProbeBehaviour（表尾 typeId 31）
    w.Step(0.25f);                     // 帧1：Awake 静态断言集
    const int before = behAttached();
    g_sh.AttachBehaviour(w, s, e, 31); // 重复挂载 → 红字拒
    w.Step(0.25f);
    Expect(behAttached() == before, "sdk: duplicate attach rejected (#76 O(1) gate)");

    s_uiCapOps.clear();
    w.Step(0.25f); // 帧3：Anim 0x64 落地 + 三闸 no-op 验证 + 777 派发不达
    w.Step(0.25f); // 帧4：UI null/碰撞写 + Apply + 终报 2210
    w.Step(0.25f); // 帧5：自毁入队
    w.Step(0.25f); // 帧6：销毁提交
    Expect(fails == 0, "sdk guards: StateBag enum x3 / event bounds / hex / anim-0 / await (#22 75 77 78 80 83)");

    // ---- #31/#81：UI ops 对拍（UiCap 钩子）----
    // 期望 8 op：Show("")/Hide("")/SetText("","","")/SetAttr/SetStyle/SetInnerRml
    //（null 归一落空串）+ 碰撞对两条 SetText；SetItems(null) 被拒不产 op。
    int nShow = 0, nHide = 0, nTextNull = 0, nAttr = 0, nStyle = 0, nRml = 0;
    int nItems = 0, nColA = 0, nColB = 0;
    for (const auto& op : s_uiCapOps) {
        if (op.type == (uint8_t)lemon::ui::UiOpType::Show) ++nShow;
        else if (op.type == (uint8_t)lemon::ui::UiOpType::Hide) ++nHide;
        else if (op.type == (uint8_t)lemon::ui::UiOpType::SetText) {
            const char* a = CapStr(op.s0);
            const char* b = CapStr(op.s1);
            if (a[0] == 0 && b[0] == 0) ++nTextNull;
            else if (std::strcmp(a, "a") == 0 && std::strcmp(b, "b|c") == 0) ++nColA;
            else if (std::strcmp(a, "a|b") == 0 && std::strcmp(b, "c") == 0) ++nColB;
        }
        else if (op.type == (uint8_t)lemon::ui::UiOpType::SetAttr) ++nAttr;
        else if (op.type == (uint8_t)lemon::ui::UiOpType::SetStyle) ++nStyle;
        else if (op.type == (uint8_t)lemon::ui::UiOpType::SetInnerRml) ++nRml;
        else if (op.type == (uint8_t)lemon::ui::UiOpType::SetItems) ++nItems;
    }
    Expect(nShow == 1 && nHide == 1 && nTextNull == 1 && nAttr == 1 && nStyle == 1 && nRml == 1,
           "ui: null writes normalized to empty-string ops, no throw (#31)");
    Expect(nItems == 0, "ui: SetItems(null) rejected, no op (#31)");
    Expect(nColA == 1 && nColB == 1,
           "ui: dedup key length-prefix — (a,b|c) vs (a|b,c) both enqueued (#81)");
}

// ---------------------------------------------------------------------------
// M8.5 评审批⑪ #23：批量系统异常自动禁用 → 热重载复活。FlakyBatchSystem（表尾
// 注册）由 Custom 2250 事件置 Throw；Beats 每 10 拍推 Custom 2300（载荷 = Beats）。
// 禁用后 Beats 冻结（无新 2300）；lemon_dm_reload 后新域从 0 重涨 = 复活证据。
// ---------------------------------------------------------------------------
void TestBatchDisableReset() {
    using namespace lemon::ecs;

    WorldDesc d;
    d.threadCount = 1;
    World w(d);
    Scene& s = w.CreateScene("BatchDisT");
    w.SetActiveScene(&s);
    w.SetScriptBackend(&g_sh);
    w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
    w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
    w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
    w.Pipeline().ResolveOrder();

    int maxBeats = 0, pushes = 0;
    w.SetEventSink([&](World&, const EventPacket& p) {
        if (p.type == (GameEvent)40 && p.user == 2300) { // 带外心跳（FlakyBatchSystem）
            ++pushes;
            maxBeats = std::max(maxBeats, (int)p.payload[0]);
        }
    });

    Entity e = s.Create();
    s.Emplace<Transform2D>(e); // flaky 查询 = Transform2D → 每帧 1 块

    EventPacket arm{};
    arm.type = GameEvent::Custom;
    arm.user = 2250; // C++ 注入 Throw 开关（事件驱动——native 无法直写托管静态）
    w.Events().Push(arm);
    w.Step(0.25f); // 派发 → Throw=true

    for (int i = 0; i < 65; ++i) // 60 连坏帧 → 禁用（每帧一条 stderr 红字 = 预期噪声）
        w.Step(0.25f);
    w.Step(0.25f);
    w.Step(0.25f); // 送达余量：禁用帧在途的 2300 排空
    const int pushesAtFreeze = pushes;
    Expect(pushesAtFreeze > 0, "batch-disable: beats reported before disable");

    // 禁用后静默哑火：Beats 冻结 → 无新 2300（C++ 跳帧构造 + C# Disabled 双闸同源）
    for (int i = 0; i < 10; ++i) w.Step(0.25f);
    Expect(pushes == pushesAtFreeze, "batch-disable: no new beats after disable (frozen)");

    // 热重载 → 新域：注册表重拉 + Batch.Reset 清禁用态 → 系统复活、Beats 从 0 重涨
    // 走 g_sh.HotReloadAssembly（真实换装路径：batchPulled_ 重拉 + .hr 暂存副本）——
    // 裸 lemon_dm_reload 直达 C# 侧，C++ batch_ 的 disabled 位不随换装重置（首跑
    // 实测：frames=0 空帧——该位属宿主态而非域态，编辑器路径经 HotReloadAssembly
    // 重拉；排期 #23 的 C# 侧缺口由本测试的「复活」断言覆盖）
    const auto ri = g_sh.HotReloadAssembly(LEMON_SCRIPT_DIR "/TestScript.dll");
    Expect(ri.ok, "batch-disable: hot reload ok");
    maxBeats = 0;
    int revived = 0;
    w.SetEventSink([&](World&, const EventPacket& p) {
        if (p.type == (GameEvent)40 && p.user == 2300) { // 带外心跳（FlakyBatchSystem）
            ++revived;
            maxBeats = std::max(maxBeats, (int)p.payload[0]);
        }
    });
    for (int i = 0; i < 12; ++i) w.Step(0.25f);
    Expect(revived >= 1 && maxBeats <= 12,
           "batch-disable: system revived in new domain, beats from zero (#23)");
}

// ---------------------------------------------------------------------------
// M8.5 评审批⑪ #82 + #24：同步 LoadScene 代收清退 + 换场事件换域单发。
// 探针 typeId 32 = AsyncRetireProbeBehaviour：LoadSceneAsync(Grass) + completed
// 订阅 + allow 镜像 → 同步 LoadScene(Main) → 终报 Custom 2211 载荷 = 残留数
//（期望 0——修前 completed+镜像 = 2）。换场本身触发 Configure 订阅的 sceneLoaded
// → Custom 2200 恰 1 条；lemon_dm_reload 后再换场仍恰 1 条（修前 = 域数条累加）。
// ---------------------------------------------------------------------------
void TestAsyncRetireAndSingleFire() {
    using namespace lemon::ecs;
    auto timeResetFn = (void (*)())GetExport("lemon_time_reset");
    Expect(timeResetFn != nullptr, "async-retire: exports resolved");

    // 内存场景源（进程级：TestSceneSdk 的 kSceneDocs 若已注册则等价覆盖）
    static const std::map<std::string, std::string> kDocs = {
        {"Main", R"({"schemaVersion":2,"name":"Main","entities":[{"components":{"Transform2D":{"pos":[1.0,2.0],"rot":0.0,"scale":[1.0,1.0]}}}]})"},
        {"Grass", R"({"schemaVersion":2,"name":"Grass","entities":[{"components":{"Transform2D":{"pos":[10.0,20.0],"rot":0.0,"scale":[1.0,1.0]}}}]})"},
    };
    lemon::scripting::SetSceneSourceHooks(
        {[](const char* nameOrPath, lemon::ecs::SceneSwitchRequest& out) -> bool {
            const std::string key = nameOrPath ? nameOrPath : "";
            const auto it = kDocs.find(key);
            if (it == kDocs.end()) return false;
            out.name = it->first;
            out.path = "Scenes/" + it->first + ".scene";
            out.jsonText = it->second;
            out.mode = 0;
            return true;
        }});

    int fires2200 = 0;
    auto runPhase = [&](World& w, Scene& s) {
        timeResetFn();
        const uint32_t hMain = w.CreateSceneRecord("Main", "Scenes/Main.scene");
        if (lemon::ecs::World::SceneRecord* r = w.FindSceneRecord(hMain)) r->isLoaded = true;
        StampSceneMembership(s, hMain);
        w.SetActiveSceneHandle(hMain);

        int retireFails = -1;
        w.SetEventSink([&](World&, const EventPacket& p) {
            if (p.type == GameEvent::Custom && p.user == 2211) retireFails = (int)p.payload[0];
            else if (p.type == GameEvent::Custom && p.user == 2200) ++fires2200;
        });
        Entity e = s.Create();
        g_sh.AttachBehaviour(w, s, e, 32); // AsyncRetireProbeBehaviour
        w.Step(0.25f); // 帧1：Awake 全序列（async 受理→取消→清退→2211）+ 换场请求
        w.Step(0.25f); // 帧2：Essential 换场（Main）→ sceneLoaded → 2200
        w.Step(0.25f); // 帧3：事件送达余量
        w.Step(0.25f); // 帧4：探针自毁落地
        return retireFails;
    };

    { // 阶段一：当前域（本测前的 suite 域）——清退断言 + 基线单发
        WorldDesc d;
        d.threadCount = 1;
        World w(d);
        Scene& s = w.CreateScene("RetireT1");
        w.SetActiveScene(&s);
        w.SetScriptBackend(&g_sh);
        w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
        w.Pipeline().AddSystem(std::make_unique<SceneSwitchSystem>());
        w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
        w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
        w.Pipeline().ResolveOrder();
        const int fails = runPhase(w, s);
        Expect(fails == 0, "async-retire: sync LoadScene retired in-flight registry (#82)");
        // 阶段一不改断言 2200 条数（域历史不定——TestHotReloadPath 已 reload 过）；
        // 单发断言在阶段二（reload 后的确定域态）
    }

    { // 阶段二：热重载 → 新域 Configure 重订 → 再换场仍恰 1 发（修前 = 累加双发）
        Expect(g_sh.HotReloadAssembly(LEMON_SCRIPT_DIR "/TestScript.dll").ok,
               "async-retire: hot reload ok");
        fires2200 = 0;
        WorldDesc d;
        d.threadCount = 1;
        World w(d);
        Scene& s = w.CreateScene("RetireT2");
        w.SetActiveScene(&s);
        w.SetScriptBackend(&g_sh);
        w.Pipeline().AddSystem(std::make_unique<DestroyCommitSystem>());
        w.Pipeline().AddSystem(std::make_unique<SceneSwitchSystem>());
        w.Pipeline().AddSystem(std::make_unique<CSharpBatchSystem>());
        w.Pipeline().AddSystem(std::make_unique<ScriptEventDispatchSystem>());
        w.Pipeline().ResolveOrder();
        const int fails = runPhase(w, s);
        Expect(fails == 0, "async-retire: registry clean again in new domain (#82)");
        Expect(fires2200 == 1, "scene event single fire after hot reload (#24)");
    }
}

int main() {
    Expect(g_sh.Initialize(nullptr, LEMON_SCRIPT_DIR "/Lemon.Entry.runtimeconfig.json",
                            LEMON_SCRIPT_DIR "/Lemon.Entry.dll"),
           "script host init (CoreCLR + exports)");

    auto bootstrap = (int (*)())GetExport("Bootstrap");
    Expect(bootstrap != nullptr && bootstrap() == 0x1E0F, "bootstrap magic");

    lemonSdkLayout = (int (*)(void*, int, void*, int, void*, int))GetExport("lemon_sdk_layout");
    lemonBlitCopy = (void (*)(void*, const void*, int, int))GetExport("lemon_blit_copy");
    lemonRoundtripTyped = (void (*)(void*, void*))GetExport("lemon_roundtrip_typed");
    lemonRngFill = (void (*)(uint64_t, uint64_t, void*, int))GetExport("lemon_rng_fill");
    lemonRngFloat01 =
        (void (*)(uint64_t, uint64_t, void*, int))GetExport("lemon_rng_float01");
    lemonRngRange = (uint32_t (*)(uint32_t, uint32_t))GetExport("lemon_rng_range");
    lemonEventPacketLayout = (int (*)(uint16_t*, uint16_t*, uint16_t*, uint16_t*, uint16_t*,
                                      uint16_t*))GetExport("lemon_eventpacket_layout");
    Expect(lemonSdkLayout && lemonBlitCopy && lemonRoundtripTyped && lemonRngFill &&
               lemonRngFloat01 && lemonEventPacketLayout,
           "all M3-1 exports resolved");

    lemonDmLoad = (int (*)(const char*))GetExport("lemon_dm_load");
    lemonDmUnload = (int (*)())GetExport("lemon_dm_unload");
    lemonDmTick = (double (*)(float))GetExport("lemon_dm_tick");
    Expect(lemonDmLoad && lemonDmUnload && lemonDmTick, "dm exports resolved");

    TestLayoutAgainstRegistry();
    TestBlitCopy();
    TestRoundtripTyped();
    TestRngGolden();
    TestApiHandshake();
    TestEventPacketLayout();
    {
        auto sdkCopies = (int (*)(unsigned char*, int))GetExport("lemon_diag_sdk_copies");
        char info[512] = {};
        int n = sdkCopies((unsigned char*)info, (int)sizeof info - 1);
        std::printf("script-tests: [diag] Lemon.SDK copies=%d\n%s", n, info);
    }
    TestDomainManager();
    TestBatchSystem();
    TestEventBridge();
    TestBehaviourAndStructuralOps();
    TestTimeScaleAndUiChannel();
    TestWaveStartToUi();
    TestSaveChannelAndUi();
    TestPlayDomainReset();
    TestAwakeWindowAndDoubleAdd();
    TestSubscribeAutoUnsubscribe();
    TestCppDestroyNotify();
    TestSdkDualRoute();
    TestAnimFxSdk();
    TestTableChannel(); // M6a 批② T2：Lemon.Table 配置表通道端到端
    TestClipByName();   // M6a 批② T3c：动画集按名解析通道端到端
    TestAnimGraphProbe(); // M6a 批② T3d：状态机通道（绑定/参数/trigger/exitTime/帧事件）
    TestTweenSdk();     // A 档补间（2026-09-28 用户插入项）：Lemon.Tween 通道端到端
    TestSaveChannels(); // M6a 批② T5：Lemon.Save × Chan 分档通道端到端
    TestUiSdk();        // M6b 批③c：Lemon.UI 线格式对拍 + 事件反向直灌
    TestUiBulk();       // M9 批⑧：500 条 SetItems 预算场（arena 硬闸 + 行块对拍）
    TestUiBind();       // M10 批②：绑定注册表八相位（去重/park/resume/Reloaded/重绑）
    TestAudioSdk();     // M6c 批②：Lemon.Audio 全 API 面 + 哈希免疫反例
    TestFxSdk();        // M7c 批①：Lemon.Fx 表现升级面 + 哈希免疫反例
    TestSceneSdk();     // M7c 批⑦：SceneManager 全链（四跳/事件序/DDOL/红字拒）
    TestSceneAsyncSdk(); // M7c 批⑧：LoadSceneAsync 全链（契约/门控/await/取代取消）
    TestStaleHandleSdk(); // 批⑪ H1：失效句柄三闸（write/op2/op4）+ 无幽灵注入
    TestMultiSlotDestroyOrder(); // 批⑪ R-a1：多槽销毁序 = 槽注册序升序（M12 索引化防回归）
    TestLightSdk();     // M8 批①：Light2D/BlobShadow2D 数据面 + 哈希入流证据
    TestAnimEventBridge(); // M8 批⑬：帧事件注册表桥（Define 对账 + OnFrame 双路径）
    TestAnimFinishedSdk(); // M8 ⑮c：Anim.IsFinished 直读 ended 镜像三分支
    TestScriptFields();   // M8.5 批①：字段元数据协议（manifest/attach_ex/get-set/等价）
    TestFieldBagAttach(); // M8.5 批②：影子值袋 → scripts[].fields 档 → attach_ex 端到端
    TestOp4AttachFields(); // M8.5 批⑫ #63：op4 运行期挂载携带袋内字段（ADR-020 M5 收口）
    TestAssetRefSdk();    // M8.5 批④：AssetRef 类型 + SDK 重载守卫
    TestHotReloadFieldPreservation(); // M8.5 批⑤：热重载自动保值（__f: 前缀）
    TestSdkGuards();      // M8.5 批⑪：SDK 入口护栏（StateBag enum/事件界/hex/Anim0/UI null+去重键）
    TestBatchDisableReset(); // M8.5 批⑪ #23：异常禁用随域清（冻结→reload 复活）
    TestAsyncRetireAndSingleFire(); // M8.5 批⑪ #82+#24：同步换场代收清退 + 换场事件单发
    TestTilemapChannel(); // M9 批②：Lemon.Tilemap 查询三槽 + 场景作用域 + 无图降级
    TestYSortSdk();       // M12 批②：SpriteRenderer.YSort → flags → 提取 order 端到端

    // M4.6 探针（编辑器切项目场景）：同进程二次 ScriptHost 生命周期。CoreCLR 运行时
    // 进程单例——第二次 Initialize 的真实行为必须钉板（成功/失败都合法，崩 = 缺陷）。
    // 编辑器侧对策 = 复用宿主走 A 线换装（InitScriptHostFrom 不再二次建宿主）。
    {
        lemon::scripting::ScriptHost second;
        const bool init2 =
            second.Initialize(nullptr, LEMON_SCRIPT_DIR "/Lemon.Entry.runtimeconfig.json",
                              LEMON_SCRIPT_DIR "/Lemon.Entry.dll");
        std::printf("script-tests: [diag] second-host init=%d（进程单例事实钉板）\n",
                    init2 ? 1 : 0);
        if (init2) {
            const bool load2 = second.LoadUserAssembly(LEMON_SCRIPT_DIR "/TestScript.dll");
            std::printf("script-tests: [diag] second-host load=%d（旧域在时幂等语义）\n",
                        load2 ? 1 : 0);
        }
        auto gcFn = (unsigned long long (*)())GetExport("lemon_gc_allocated");
        (void)gcFn;
    } // 析构路径也不许崩（探针跑完 = 全程存活）

    std::printf("script-tests: %d checks OK (bootstrap + layout + domain + batch)\n", g_checks);
    return 0;
}

