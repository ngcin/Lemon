// Lemon 引擎单测 — EditorTests —
// 编辑器域（资产库/剪辑与状态机/表格导入/工程向导/可用性/自动存档/场景档案）（M7c 批⓪ T2 自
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
#include <memory>
#include <thread>
#include <unordered_set>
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
#include "ECS/TerrainDerive.h" // M14 批②a：地形层清空夹具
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
#include "Interaction/TileBrush.h" // M9 批④：瓦片五件/差分/Undo 回写
#include "Interaction/WheelZoom.h" // 滚轮缩放纯逻辑回放（2026-11-23 量纲返工）
#include "Layers/TilemapLayerOps.h" // M12 批⑤a：图层建/删/复制/排序/重命名
#include "App/EditorSettings.h" // M15 批⑭：首选项持久化（appearance）
#include "App/FontStack.h"      // M15 批⑭：字体解析负例
#include "App/CommandTable.h"         // M15 批⑮：菜单命令表（结构快照/不变量）
#include "Localization/Localization.h" // M15 批⑮：headless tr()（下沉 core 后可入测）
#include <span>
#include <cstring>
#include "Tooling/ItemModel.h" // M11 批①：条目模型（选择 / 排序 / 文件名，资源面板与对话框共用）
#include "Tooling/IconCatalog.h" // M15 批④：IconKind ↔ 原型 ICONS 键 + 光栅化自检
#include "Panels/ConsoleFilter.h" // M15 批⑦：控制台过滤 / 折叠分组纯逻辑
#include "ECS/AutotileRule.h"       // 47 类表生成（笔刷自动瓦夹具）
#include "SnapshotStack.h" // M8 批⑩b：面板本地撤销栈（纯逻辑，直测）
#include "Serialization/SceneArchive.h"
#include "ECS/World.h"
#include "Scripting/ScriptBox.h"
#include "Scripting/ScriptFieldBag.h" // M8.5 批③：脚本字段袋 + 字段轨 Undo
#endif

using namespace lemon;
using namespace lemon::math;
using namespace lemon::renderer;
using namespace lemon::ecs;
using namespace lemon::physics2d;

namespace {

void TestMetaGuidRoundtrip() {
    using namespace lemon::ecs;
    RegisterAllComponents();
    Scene src("g1");
    Entity e1 = src.Create();
    src.Emplace<Transform2D>(e1);
    Meta& m1 = src.Emplace<Meta>(e1);
    m1.guid = lemon::GenerateGuid();
    Entity e2 = src.Create();
    src.Emplace<Transform2D>(e2);
    Meta& m2 = src.Emplace<Meta>(e2);
    m2.guid = lemon::GenerateGuid();
    Expect(m1.guid != 0 && m2.guid != 0 && m1.guid != m2.guid, "guids generated distinct");

    std::string text = SceneArchive::Save(src);
    Scene dst("g2");
    Expect(SceneArchive::Load(dst, text), "guid scene load");
    // 按 guid 找回实体（编辑器选中找回语义）
    bool found1 = false, found2 = false;
    dst.Each([&](Entity e) {
        if (const Meta* m = dst.TryGet<Meta>(e)) {
            if (m->guid == m1.guid) found1 = true;
            if (m->guid == m2.guid) found2 = true;
        }
    });
    Expect(found1 && found2, "guids survive save/load");

    // 无 guid 旧档：加载后 guid 默认 0（backfill 是编辑器职责，引擎不做隐式改写）
    const char* legacy =
        R"({"schemaVersion":1,"name":"old","entities":[{"components":{"Transform2D":{"pos":[1,2],"rot":0.0,"scale":[1,1]},"Meta":{"prefabId":0,"team":0,"layer":0,"tag":"veteran"}}}]})";
    Scene s3("g3");
    Expect(SceneArchive::Load(s3, legacy), "legacy scene loads");
    bool legacyZero = true;
    s3.Each([&](Entity e) {
        if (const Meta* m = s3.TryGet<Meta>(e))
            if (m->guid != 0) legacyZero = false;
    });
    Expect(legacyZero, "legacy guid stays 0 (no implicit rewrite)");

    // 生成器：连续 1000 个两两互异、非全零（此前只与首个比较 = 空心断言）
    std::unordered_set<uint64_t> seen;
    bool allDistinct = true;
    for (int i = 0; i < 1000; ++i) {
        const uint64_t g = lemon::GenerateGuid();
        if (g == 0 || !seen.insert(g).second) allDistinct = false;
    }
    Expect(allDistinct && seen.size() == 1000, "guid generator 1000 pairwise distinct");
}

// ---- M4.1：编辑器元数据健全性（内核 #6；Inspector 控件渲染的前提）----

void TestEditorMetaSanity() {
    using namespace lemon::ecs;
    RegisterAllComponents();
    auto& reg = ComponentRegistry::Instance();
    bool allOk = true;
    for (uint16_t id = 0; id < reg.Count(); ++id) {
        const ComponentMeta& meta = reg.At(id);
        if (!meta.editorMeta) continue;
        for (uint16_t f = 0; f < meta.fieldCount; ++f) {
            const FieldEditorMeta& ed = meta.editorMeta[f];
            const FieldMeta& fm = meta.fields[f];
            if (HasHint(ed.hints, FieldHint::Range) && !(ed.rangeMin < ed.rangeMax)) {
                LEMON_LOG("BAD RANGE: %s.%s [%f,%f]", meta.name, fm.name, ed.rangeMin, ed.rangeMax);
                allOk = false;
            }
            if (HasHint(ed.hints, FieldHint::Enum) &&
                (!ed.enumNames || ed.enumCount == 0 || ed.enumCount > 256)) {
                LEMON_LOG("BAD ENUM: %s.%s", meta.name, fm.name);
                allOk = false;
            }
            if (HasHint(ed.hints, FieldHint::ColorHex) && fm.type != FieldType::UInt32) {
                LEMON_LOG("BAD COLOR TYPE: %s.%s", meta.name, fm.name);
                allOk = false;
            }
            if (HasHint(ed.hints, FieldHint::Bool8) &&
                !(fm.type == FieldType::UInt8 || fm.type == FieldType::Int8)) {
                LEMON_LOG("BAD BOOL8 TYPE: %s.%s", meta.name, fm.name);
                allOk = false;
            }
        }
    }
    // 既有特性抽查：Collectible.kind 枚举 3 项、SpriteRenderer.colorRGBA 颜色、rot 角度
    const ComponentMeta& col = *reg.Find("Collectible");
    Expect(col.editorMeta && HasHint(col.editorMeta[0].hints, FieldHint::Enum) &&
               col.editorMeta[0].enumCount == 3,
           "Collectible.kind enum meta");
    const ComponentMeta& sr = *reg.Find("SpriteRenderer");
    Expect(sr.editorMeta && HasHint(sr.editorMeta[1].hints, FieldHint::ColorHex),
           "SpriteRenderer.colorRGBA color meta");
    const ComponentMeta& tf = *reg.Find("Transform2D");
    Expect(tf.editorMeta && HasHint(tf.editorMeta[1].hints, FieldHint::Degree),
           "Transform2D.rot degree meta");
    // M6c 批③：AudioSource 抽查——clipGuid AudioRef 槽 + group 三名枚举
    // （Inspector 槽控件的前提；hint 位回归锁）
    const ComponentMeta& aus = *reg.Find("AudioSource");
    Expect(aus.editorMeta && HasHint(aus.editorMeta[0].hints, FieldHint::AudioRef) &&
               aus.fields[0].type == FieldType::UInt64 &&
               HasHint(aus.editorMeta[5].hints, FieldHint::Enum) &&
               aus.editorMeta[5].enumCount == 3,
           "AudioSource clipGuid/group meta");
    // M4.8 字段级重置：Reset 提示的字段必须 constructFn 可用且组件可入 Inspector 栈缓冲（128B）
    for (uint16_t id2 = 0; id2 < reg.Count(); ++id2) {
        const ComponentMeta& m = reg.At(id2);
        if (!m.editorMeta) continue;
        for (uint16_t fi = 0; fi < m.fieldCount; ++fi) {
            if (HasHint(m.editorMeta[fi].hints, FieldHint::Reset) &&
                (!m.constructFn || m.sizeOf > 128)) {
                LEMON_LOG("BAD RESET META: %s.%s", m.name, m.fields[fi].name);
                allOk = false;
            }
        }
    }
    Expect(tf.editorMeta && HasHint(tf.editorMeta[0].hints, FieldHint::Reset) && tf.constructFn,
           "Transform2D.pos reset meta");
    // 默认值口径（重置按钮目标值）：pos(0,0) rot 0 scale(1,1)——scale 归 1 非归 0
    alignas(16) uint8_t def[128];
    tf.constructFn(def);
    const Transform2D& td = *(const Transform2D*)def;
    Expect(td.pos == Vec2(0, 0) && td.rot == 0.0f && td.scale == Vec2(1, 1),
           "Transform2D default = pos0/rot0/scale1");
    Expect(allOk, "editor metadata sanity");
}

// ---- M6a 批② T1：CSV 解析 + .tab 表格资产序列化（ADR-012 D1）----

#ifdef LEMON_EDITOR_CORE
void TestCsvTable() {
    using lemon::assets::ParseCsv;
    using lemon::assets::ParseTableJson;
    using lemon::assets::TableData;
    using lemon::assets::TableToJson;

    // 基本 + BOM 剥除 + CRLF 归一 + 中文表头
    assets::TableData t = assets::ParseCsv("\xEF\xBB\xBFid,label\r\nshoot,直射\r\n");
    Expect(t.ok && t.rows.size() == 2 && t.rows[0][0] == "id" && t.rows[1][1] == "直射",
           "csv basic + BOM + CRLF");
    // 引号包裹（格内逗号）+ "" 转义引号
    t = assets::ParseCsv("a,\"b,c\",\"d\"\"e\"\n");
    Expect(t.ok && t.rows[0].size() == 3 && t.rows[0][1] == "b,c" && t.rows[0][2] == "d\"e",
           "csv quotes/escape");
    // 引号内换行原样入格
    t = assets::ParseCsv("a,\"line1\nline2\",b\n");
    Expect(t.ok && t.rows.size() == 1 && t.rows[0][1] == "line1\nline2", "quoted newline");
    // 空行跳过（尾换行不产生幽灵行）；无尾换行的末行
    t = assets::ParseCsv("a,b\n\nc,d\n");
    Expect(t.ok && t.rows.size() == 2, "blank line skipped");
    t = assets::ParseCsv("a,b");
    Expect(t.ok && t.rows.size() == 1 && t.rows[0][1] == "b", "no trailing newline");
    // 参差行 → 补空矩形化（以最长行为准）
    t = assets::ParseCsv("a\nb,c\n");
    Expect(t.ok && t.rows.size() == 2 && t.rows[0].size() == 2 && t.rows[0][1].empty(),
           "ragged rows padded");

    // 非 UTF-8（GBK "中" = D6 D0）拒入
    t = assets::ParseCsv(std::string_view("a,\xD6\xD0\n", 6));
    Expect(!t.ok && t.error.find("UTF-8") != std::string::npos, "non-utf8 rejected");
    // 上限拒入：65 列 / 1025 行 / 129 码点格（128 汉字恰过线）
    std::string wide;
    for (int i = 0; i < 65; ++i) {
        if (i) wide += ',';
        wide += 'c';
    }
    t = assets::ParseCsv(wide);
    Expect(!t.ok, "cols over limit rejected");
    std::string tall;
    for (int i = 0; i < 1025; ++i) tall += "r\n";
    t = assets::ParseCsv(tall);
    Expect(!t.ok, "rows over limit rejected");
    t = assets::ParseCsv(std::string(129, 'x') + "\n");
    Expect(!t.ok, "cell over limit rejected");
    std::string cjk;
    for (int i = 0; i < 129; ++i) cjk += "\xE4\xB8\xAD";
    t = assets::ParseCsv(cjk + "\n");
    Expect(!t.ok, "129 CJK codepoints rejected");
    cjk.resize(128 * 3); // 128 码点恰在上限内
    Expect(assets::ParseCsv(cjk + "\n").ok, "128 CJK codepoints within limit");

    // assets::TableToJson → assets::ParseTableJson roundtrip
    t = assets::ParseCsv("id,label,note\nshoot,直射,\"a,b\"\npierce,穿透,x\n");
    Expect(t.ok, "parse for roundtrip");
    const std::string json = assets::TableToJson("weapons", t.rows);
    Expect(!json.empty(), "table to json");
    const assets::TableData back = assets::ParseTableJson(json);
    Expect(back.ok && back.rows == t.rows, "table json roundtrip equal");

    // .tab 宽松归一：裸数值/布尔格转字符串（ADR-012 示例形态）
    t = assets::ParseTableJson(
        "{\"schemaVersion\":1,\"name\":\"w\",\"rows\":[[\"id\",\"v\",\"on\"],"
        "[\"a\",0.12,true]]}");
    Expect(t.ok && t.rows[1][1] == "0.12" && t.rows[1][2] == "true",
           "json bare number/bool coerced");
    // 坏档拒入：语法错 / schemaVersion 不符 / 空 rows / 嵌套对象格
    Expect(!assets::ParseTableJson("{").ok, "bad json rejected");
    Expect(!assets::ParseTableJson("{\"schemaVersion\":2,\"rows\":[[\"a\"]]}").ok,
           "bad schemaVersion rejected");
    Expect(!assets::ParseTableJson("{\"rows\":[]}").ok, "empty rows rejected");
    Expect(!assets::ParseTableJson("{\"rows\":[[{\"x\":1}]]}").ok, "object cell rejected");
    // 非法网格过不了 assets::TableToJson（超限 → 空串）
    Expect(assets::TableToJson("x", std::vector<std::vector<std::string>>(1025, {"a"})).empty(),
           "to json rejects oversized grid");
}
#endif // LEMON_EDITOR_CORE

// ---- M6a 批② T3：.clip 解析/序列化（AnimationPanel 数据面；验收② roundtrip）----

#ifdef LEMON_EDITOR_CORE
void TestClipEdit() {
    using lemon::assets::ClipData;
    using lemon::assets::ClipToJson;
    using lemon::assets::ParseClipJson;

    // 规范档（Samples/yami 同型多行格式）
    const char* doc = "{\n  \"schemaVersion\": 1,\n  \"name\": \"hero-walk\",\n  \"fps\": 8,\n"
                      "  \"loop\": true,\n  \"frames\": [\n"
                      "    {\n      \"sheet\": \"5bd31a7c10000001\",\n      \"cell\": 0\n    },\n"
                      "    {\n      \"sheet\": \"5bd31a7c10000001\",\n      \"cell\": 8\n    }\n"
                      "  ]\n}";
    assets::ClipData c = assets::ParseClipJson(doc);
    Expect(c.ok && c.name == "hero-walk" && c.fps == 8.0f && c.loopMode == 1 &&
               c.frames.size() == 2 && c.frames[0].sheetGuid == 0x5bd31a7c10000001ull &&
               c.frames[0].cell == 0 && c.frames[1].cell == 8,
           "clip parse canonical");

    // 定版格式：序列化与规范档逐字符同型（AnimationPanel 保存后旧档 diff 只见
    // 被改字段——验收②"打开 hero-walk → 改字段 → 保存 → diff 仅预期"的依据）
    c.ok = true;
    Expect(assets::ClipToJson(c) == doc, "clip golden format stable");

    // roundtrip：改 fps/loop/增删帧/换 sheet → 序列化 → 再解析等值
    c.fps = 13.0f;
    c.loopMode = 0;
    c.frames.push_back({0x5bd31a7c10000005ull, 7});
    c.frames.erase(c.frames.begin());
    const assets::ClipData back = assets::ParseClipJson(assets::ClipToJson(c));
    Expect(back.ok && back.name == c.name && back.fps == c.fps && back.loopMode == c.loopMode &&
               back.frames == c.frames,
           "clip roundtrip after edit");

    // 缺省：loop 缺省 true / name 缺省空（面板补文件名）/ 小数 fps 往返
    c = assets::ParseClipJson(
        "{\"schemaVersion\":1,\"fps\":7.5,\"frames\":[{\"sheet\":\"000000000000000f\","
        "\"cell\":3}]}");
    Expect(c.ok && c.loopMode == 1 && c.name.empty() && std::fabs(c.fps - 7.5f) < 1e-6f,
           "clip defaults + fractional fps");
    Expect(assets::ParseClipJson(assets::ClipToJson(c)).fps == c.fps,
           "clip fractional fps roundtrip");

    // ⑬c：打点数值载荷——val 可选（缺省 hasVal=false）；带 val 解析/落盘/
    // roundtrip；no-edit 往返（无 val 档序列化不出现 "val"）；val 非数值拒
    c = assets::ParseClipJson(
        "{\"fps\":8,\"frames\":[{\"sheet\":\"000000000000000f\",\"cell\":0}],"
        "\"events\":[{\"frame\":0,\"id\":3,\"val\":12.5}]}");
    Expect(c.ok && c.events.size() == 1 && c.events[0].hasVal &&
               std::fabs(c.events[0].val - 12.5f) < 1e-6f,
           "clip event val parsed");
    {
        const std::string j = assets::ClipToJson(c);
        Expect(j.find("\"val\": 12.5") != std::string::npos,
               "clip event val serialized (fractional one-decimal)");
        const assets::ClipData back = assets::ParseClipJson(j);
        Expect(back.ok && back.events.size() == 1 && back.events[0].hasVal &&
                   std::fabs(back.events[0].val - 12.5f) < 1e-6f,
               "clip event val roundtrip");
    }
    // review F25：非整值 to_chars 最短往返——0.15 保存后不再漂成 0.1/0.2，
    // 7 位精度值严格 == 往返（旧 %.1f/%g(6 位) 双拒）
    {
        c.events[0].hasVal = true;
        c.events[0].val = 0.15f;
        const std::string j1 = assets::ClipToJson(c);
        Expect(assets::ParseClipJson(j1).events[0].val == 0.15f,
               "clip event val 0.15 exact roundtrip (to_chars shortest)");
        c.events[0].val = 12345.678f;
        const std::string j2 = assets::ClipToJson(c);
        Expect(assets::ParseClipJson(j2).events[0].val == 12345.678f,
               "clip event val 7-digit exact roundtrip");
        Expect(j2.find("\"val\": 12345.678") != std::string::npos,
               "clip event val shortest text form");
    }
    c.events[0].hasVal = false; // 去 val → 序列化不出现 val 字段（旧档语义）
    Expect(assets::ClipToJson(c).find("\"val\"") == std::string::npos,
           "clip event val omitted when hasVal=false");
    c = assets::ParseClipJson(
        "{\"fps\":8,\"frames\":[{\"sheet\":\"000000000000000f\",\"cell\":0}],"
        "\"events\":[{\"frame\":0,\"id\":3}]}");
    Expect(c.ok && c.events.size() == 1 && !c.events[0].hasVal && c.events[0].val == 0.0f,
           "clip event without val parses hasVal=false");
    Expect(assets::ClipToJson(c).find("\"val\"") == std::string::npos,
           "clip no-edit roundtrip stays val-free");
    Expect(!assets::ParseClipJson(
                "{\"fps\":8,\"frames\":[{\"sheet\":\"000000000000000f\",\"cell\":0}],"
                "\"events\":[{\"frame\":0,\"id\":3,\"val\":\"x\"}]}")
                .ok,
           "clip event non-numeric val rejected");
    c = assets::ParseClipJson(
        "{\"fps\":8,\"frames\":[{\"sheet\":\"000000000000000f\",\"cell\":0}],"
        "\"events\":[{\"frame\":0,\"id\":3,\"val\":7}]}");
    {
        const std::string j = assets::ClipToJson(c);
        Expect(j.find("\"val\": 7 }") != std::string::npos,
               "clip event integral val serialized without decimals");
    }

    // 空帧表合法（新建 clip 起步态；保存侧 ≥1 帧校验归面板）
    c = assets::ParseClipJson("{\"fps\":8,\"frames\":[]}");
    Expect(c.ok && c.frames.empty(), "clip empty frames parse");
    Expect(assets::ClipToJson(c).find("\"frames\": []") != std::string::npos,
           "clip empty frames serialize");

    // 坏档拒入（不炸面板）：非 JSON / 缺 frames / 缺 fps / 帧缺字段 /
    // sheet 非 hex / cell 负数 / cell 类型错
    Expect(!assets::ParseClipJson("{").ok, "clip bad json rejected");
    Expect(!assets::ParseClipJson("{\"fps\":8}").ok, "clip missing frames rejected");
    Expect(!assets::ParseClipJson("{\"frames\":[]}").ok, "clip missing fps rejected");
    Expect(!assets::ParseClipJson("{\"fps\":8,\"frames\":[{\"sheet\":\"000000000000000f\"}]}").ok,
           "clip frame missing cell rejected");
    Expect(!assets::ParseClipJson("{\"fps\":8,\"frames\":[{\"sheet\":\"zz\",\"cell\":0}]}").ok,
           "clip non-hex sheet rejected");
    Expect(!assets::ParseClipJson(
                "{\"fps\":8,\"frames\":[{\"sheet\":\"000000000000000f\",\"cell\":-1}]}")
                .ok,
           "clip negative cell rejected");
    Expect(!assets::ParseClipJson(
                "{\"fps\":8,\"frames\":[{\"sheet\":\"000000000000000f\",\"cell\":\"0\"}]}")
                .ok,
           "clip string cell rejected");
    // ok=false 输入 → assets::ClipToJson 空串（门卫）
    assets::ClipData bad;
    Expect(assets::ClipToJson(bad).empty(), "clip tojson rejects !ok");

    // T3b-2：loopMode——legacy loop 派生 / pingpong 落盘加字段 / 越界防御 /
    // 旧档 no-edit 往返不含 loopMode（golden 已证；此处锁字段策略）
    c = assets::ParseClipJson(
        "{\"fps\":8,\"loop\":true,\"loopMode\":2,\"frames\":[{\"sheet\":\"000000000000000f\","
        "\"cell\":0}]}");
    Expect(c.ok && c.loopMode == 2, "clip loopMode field parsed");
    const std::string pp = assets::ClipToJson(c);
    Expect(pp.find("\"loop\": true") != std::string::npos &&
               pp.find("\"loopMode\": 2") != std::string::npos,
           "clip pingpong serializes loop+loopMode");
    Expect(assets::ParseClipJson(pp).loopMode == 2, "clip pingpong roundtrip");
    c = assets::ParseClipJson(
        "{\"fps\":8,\"loop\":false,\"frames\":[{\"sheet\":\"000000000000000f\",\"cell\":0}]}");
    Expect(c.ok && c.loopMode == 0 && assets::ClipToJson(c).find("loopMode") == std::string::npos,
           "clip legacy once stays field-free");
    c = assets::ParseClipJson(
        "{\"fps\":8,\"loopMode\":5,\"frames\":[{\"sheet\":\"000000000000000f\",\"cell\":0}]}");
    Expect(c.ok && c.loopMode == 1, "clip loopMode out of range falls back to Loop");

    // review 2026-10-02 #30：legacy loop 非布尔（手写档 "loop":1）预检拒绝——
    // 原裸 get<bool>() 抛 nlohmann type_error 穿透调用链（无 try/catch）=
    // std::terminate，违背"坏档不炸编辑器"契约
    c = assets::ParseClipJson(
        "{\"fps\":8,\"loop\":1,\"frames\":[{\"sheet\":\"000000000000000f\",\"cell\":0}]}");
    Expect(!c.ok, "clip non-bool loop rejected (no throw)");

    // review 2026-10-02 #5：名字含引号/反斜杠转义 roundtrip——原样样拼接写出
    // 非法 JSON，面板保存覆写原档 = 数据丢失；长名不再经定长缓冲
    c = assets::ParseClipJson(doc);
    c.name = "atk\"idle\\v2";
    {
        const std::string esc = assets::ClipToJson(c);
        const assets::ClipData rt = assets::ParseClipJson(esc);
        Expect(rt.ok && rt.name == c.name, "clip quoted/backslash name roundtrip");
    }
    c.name = std::string(200, 'n'); // 超一切定长缓冲
    {
        const assets::ClipData rt = assets::ParseClipJson(assets::ClipToJson(c));
        Expect(rt.ok && rt.name == c.name, "clip 200-char name roundtrip");
    }

    // ---- mutation 体检钉板（2026-11-08，Reports/2026-11-08-mutation-audit.md）----
    // 显式 loopMode:0 走字段路径（legacy "loop":false→0 是另一分支；字段路径此前
    // 无 0 值测试——`m >= 0` 边界变异幸存）
    c = assets::ParseClipJson(
        "{\"fps\":8,\"loopMode\":0,\"frames\":[{\"sheet\":\"000000000000000f\",\"cell\":0}]}");
    Expect(c.ok && c.loopMode == 0, "clip loopMode explicit 0 (field path, not legacy)");
    // 事件帧号恰等帧表长：越界必拒（打点必须落在实帧——off-by-one 边界）
    Expect(!assets::ParseClipJson(
                "{\"fps\":8,\"frames\":[{\"sheet\":\"000000000000000f\",\"cell\":0}],"
                "\"events\":[{\"frame\":1,\"id\":1}]}")
                .ok,
           "clip event frame == frames.size() rejected (off-by-one boundary)");
    // 帧缺 sheet / 事件缺 frame / 事件非对象：解析期 Fail，不得 at() 异常穿透
    //（"坏档不炸调用方"契约，#30 同族）
    Expect(!assets::ParseClipJson("{\"fps\":8,\"frames\":[{\"cell\":0}]}").ok,
           "clip frame missing sheet -> Fail not throw");
    Expect(!assets::ParseClipJson(
                "{\"fps\":8,\"frames\":[{\"sheet\":\"000000000000000f\",\"cell\":0}],"
                "\"events\":[{\"id\":1}]}")
                .ok,
           "clip event missing frame -> Fail not throw");
    Expect(!assets::ParseClipJson(
                "{\"fps\":8,\"frames\":[{\"sheet\":\"000000000000000f\",\"cell\":0}],"
                "\"events\":[5]}")
                .ok,
           "clip event non-object -> Fail not throw");
    // id 上边界恰 65535 合法（1..65535；65536 拒已有钉板——防"过严化"回归）
    c = assets::ParseClipJson(
        "{\"fps\":8,\"frames\":[{\"sheet\":\"000000000000000f\",\"cell\":0}],"
        "\"events\":[{\"frame\":0,\"id\":65535}]}");
    Expect(c.ok && c.events.size() == 1 && c.events[0].id == 65535u,
           "clip event id 65535 exactly legal (anti-over-tightening)");
    // cell "-0"（signed zero 走 int 分支；"cell":0 恒走 unsigned 分支——边界缺席）
    c = assets::ParseClipJson(
        "{\"fps\":8,\"frames\":[{\"sheet\":\"000000000000000f\",\"cell\":-0}]}");
    Expect(c.ok && c.frames.size() == 1 && c.frames[0].cell == 0u,
           "clip cell -0 accepted as 0 (signed zero boundary)");
    // sheet 大写 hex GUID（HexToGuid 'A'..'F' 边界 + 进位算术；小写已有钉板）
    c = assets::ParseClipJson(
        "{\"fps\":8,\"frames\":[{\"sheet\":\"5BD31A7C10000001\",\"cell\":0}]}");
    Expect(c.ok && c.frames[0].sheetGuid == 0x5bd31a7c10000001ull,
           "clip sheet GUID uppercase hex accepted");
}
#endif // LEMON_EDITOR_CORE

// ---- M7a 批① D7 残余：动画资产名校验硬化（assets::ValidateAssetName 单源）----
// 旧校验只拒空/`/`/`\`/`..`——引号/控制字符/超长放行（写侧 assets::JsonEscape 兜底不毁
// 档，但名字 = 文件名母体 + 集内按名解析键，怪字符把问题推迟到运行时）。

#ifdef LEMON_EDITOR_CORE
void TestValidateAssetName() {
    using lemon::assets::ValidateAssetName;
    std::string why;

    Expect(assets::ValidateAssetName("idle", &why), "name: plain accepted");
    Expect(assets::ValidateAssetName("跑-02", &why), "name: CJK accepted");
    Expect(assets::ValidateAssetName(std::string(64, 'a'), &why), "name: 64B boundary accepted");

    Expect(!assets::ValidateAssetName("", &why) && why.find("空") != std::string::npos,
           "name: empty rejected with reason");
    Expect(!assets::ValidateAssetName("a/b", &why), "name: slash rejected");
    Expect(!assets::ValidateAssetName("a\\b", &why), "name: backslash rejected");
    Expect(!assets::ValidateAssetName("a..b", &why), "name: dotdot rejected");
    Expect(!assets::ValidateAssetName("we\"ird", &why) && why.find("引号") != std::string::npos,
           "name: quote rejected（D7 报告原场景）");
    Expect(!assets::ValidateAssetName("a\nb", &why), "name: control char rejected");
    // mutation 体检钉板（2026-11-08）：0x20 恰等边界——空格是合法名字符
    //（控制字符判据 `< 0x20` 的等号变异会把空格误拒）
    Expect(assets::ValidateAssetName("a b", &why), "name: space accepted (0x20 boundary)");
    Expect(!assets::ValidateAssetName(std::string(65, 'a'), &why) &&
               why.find("64") != std::string::npos,
           "name: over-64B rejected（D7 报告第二场景：截断/超长）");
    Expect(assets::ValidateAssetName("normal"), "name: null-why pointer tolerated");
}
#endif // LEMON_EDITOR_CORE

// ---- M7a 批① M22：删帧后帧事件越界清理（assets::SanitizeClipEvents）----
// 阴性内置：越界事件的 clip 序列化 → 解析必拒（assets::ParseClipJson 硬拒 frame≥帧表）
// ——即缺陷本体（保存链自锁）作为反例先行证明，再证 sanitize 后 roundtrip 过。

#ifdef LEMON_EDITOR_CORE
void TestClipEventBounds() {
    using lemon::assets::ClipData;
    using lemon::assets::ClipEventEdit;
    using lemon::assets::ClipToJson;
    using lemon::assets::ParseClipJson;
    using lemon::assets::SanitizeClipEvents;

    assets::ClipData c;
    c.ok = true;
    c.name = "duel";
    c.fps = 12.0f;
    c.frames = {{0x5bd31a7c10000001ull, 0},
                {0x5bd31a7c10000001ull, 1},
                {0x5bd31a7c10000001ull, 2},
                {0x5bd31a7c10000001ull, 3}};
    c.events = {{1, 0}, {3, 7}};

    // 带事件的合法档 roundtrip 过（正例基线）
    {
        const assets::ClipData rt = assets::ParseClipJson(assets::ClipToJson(c));
        Expect(rt.ok && rt.events == c.events, "events: in-bounds roundtrip");
    }

    // 缺陷本体（阴性）：删掉帧 2..3 后事件 {3,7} 越界——不清则序列化产物解析必拒
    c.frames.resize(2);
    {
        const assets::ClipData rt = assets::ParseClipJson(assets::ClipToJson(c));
        Expect(!rt.ok, "events: out-of-range serialize-parse rejected（M22 自锁本体）");
    }

    // 修复：assets::SanitizeClipEvents 清越界 → roundtrip 过、界内事件保真
    const size_t dropped = assets::SanitizeClipEvents(c);
    Expect(dropped == 1 && c.events.size() == 1 && c.events[0].frame == 1,
           "events: sanitize drops exactly the out-of-range event");
    {
        const assets::ClipData rt = assets::ParseClipJson(assets::ClipToJson(c));
        Expect(rt.ok && rt.events == c.events, "events: post-sanitize roundtrip ok");
    }

    // 幂等/边界：空事件、全越界、帧表空
    c.events.clear();
    Expect(assets::SanitizeClipEvents(c) == 0, "events: sanitize no-op when empty");
    c.events = {{0, 1}};
    c.frames.clear();
    Expect(assets::SanitizeClipEvents(c) == 1 && c.events.empty(),
           "events: empty frame table clears all events");
}

// ---- M8 批⑫：帧序变更 → 事件帧重映射（assets::RemapClipEvents）----
// 缺陷本体：事件绑定帧下标，插帧/删帧/换位/拖拽重排若不动 events 即漂移——
// 删帧 3 后原帧 6 事件仍挂下标 6。各映射语义与 AnimationPanel 五个调用点同源。
// （与 TestClipEventBounds 同宿一个 LEMON_EDITOR_CORE 块）

void TestClipEventRemap() {
    using lemon::assets::ClipData;
    using lemon::assets::ClipEventEdit;
    using lemon::assets::RemapClipEvents;

    const auto ev = [](std::vector<ClipEventEdit> v) { return v; };
    const auto framesOf = [](size_t n) {
        return std::vector<lemon::assets::ClipFrame>(n, {0x5bd31a7c10000001ull, 0});
    };

    // 插入位 p（InsertFrameAfter：f >= p 后移 +1；副本不携带事件——原帧事件留原地）
    {
        auto e = ev({{2, 1}, {5, 2}});
        RemapClipEvents(e, [](uint32_t f) -> int64_t { return f >= 3 ? f + 1 : f; });
        Expect((e == ev({{2, 1}, {6, 2}})), "remap: insert-at shifts tail by one");
    }
    // 删除单帧 i（f==i 随删、f>i 前缩）
    {
        auto e = ev({{1, 1}, {3, 2}, {6, 3}});
        RemapClipEvents(e, [](uint32_t f) -> int64_t {
            return f == 3 ? -1 : (f > 3 ? (int64_t)f - 1 : f);
        });
        Expect((e == ev({{1, 1}, {5, 3}})), "remap: delete-one drops and compacts");
    }
    // 删除集合 D（多选批量：f∈D 随删，其余按前缀删除量前缩）
    {
        auto e = ev({{0, 1}, {2, 2}, {3, 3}, {5, 4}, {7, 5}});
        const uint32_t D[] = {2, 3, 6};
        RemapClipEvents(e, [&](uint32_t f) -> int64_t {
            size_t below = 0;
            for (uint32_t d : D) {
                if (d == f) return -1;
                if (d < f) ++below;
            }
            return (int64_t)f - (int64_t)below;
        });
        Expect((e == ev({{0, 1}, {3, 4}, {4, 5}})), "remap: delete-set compacts by prefix count");
    }
    // 相邻换位（Ctrl+←/→：内容互换 ⇒ 两帧事件位互换）
    {
        auto e = ev({{3, 1}, {4, 2}, {6, 3}});
        RemapClipEvents(e, [](uint32_t f) -> int64_t {
            return f == 3 ? 4 : (f == 4 ? 3 : f);
        });
        Expect((e == ev({{3, 2}, {4, 1}, {6, 3}})), "remap: adjacent swap exchanges event slots");
    }
    // 拖拽重排 = 段旋转（与 DrawFilmstrip 落靶同款数学：erase src 后插到目标前）
    {
        // src < i：f==src → i-1；src<f<i → f-1；其余不动
        auto e = ev({{0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 5}});
        const uint32_t src = 1, i = 3;
        RemapClipEvents(e, [&](uint32_t f) -> int64_t {
            if (f == src) return i - 1;
            return (f > src && f < i) ? (int64_t)f - 1 : f;
        });
        Expect((e == ev({{0, 1}, {1, 3}, {2, 2}, {3, 4}, {4, 5}})),
               "remap: drag rotation (src<i)");
    }
    {
        // src > i：f==src → i；i≤f<src → f+1；其余不动
        auto e = ev({{0, 1}, {1, 2}, {2, 3}, {3, 4}});
        const uint32_t src = 3, i = 1;
        RemapClipEvents(e, [&](uint32_t f) -> int64_t {
            if (f == src) return i;
            return (f >= i && f < src) ? (int64_t)f + 1 : f;
        });
        Expect((e == ev({{0, 1}, {1, 4}, {2, 2}, {3, 3}})),
               "remap: drag rotation (src>i)");
    }
    // 载荷存留（review 2026-11-02 F1）：⑬c 起 val/hasVal 是事件的一部分——
    // remap 只改 frame，任何映射下载荷必须原样跟随（重建丢 val = 帧序操作后
    // 保存即从 .clip 静默消失，roundtrip 预验放行）
    {
        ClipEventEdit withVal;
        withVal.frame = 4;
        withVal.id = 7;
        withVal.val = 12.5f;
        withVal.hasVal = true;
        auto e = ev({{1, 1}, withVal});
        RemapClipEvents(e, [](uint32_t f) -> int64_t { return f >= 2 ? f + 1 : f; });
        Expect(e.size() == 2 && e[1].frame == 5 && e[1].id == 7 && e[1].val == 12.5f &&
                   e[1].hasVal,
               "remap: val payload survives insert shift");
        RemapClipEvents(e, [](uint32_t f) -> int64_t {
            return f == 1 ? -1 : (int64_t)f - 1;
        });
        Expect(e.size() == 1 && e[0].frame == 4 && e[0].val == 12.5f && e[0].hasVal,
               "remap: val payload survives delete compact");
        RemapClipEvents(e, [](uint32_t) -> int64_t { return 0; });
        Expect(e.size() == 1 && e[0].frame == 0 && e[0].val == 12.5f && e[0].hasVal,
               "remap: val payload survives collapse-to-zero");
        // hasVal=false（写了 0 与未写的区分位）同样存留
        ClipEventEdit noVal{2, 3, 0.0f, false};
        auto e2 = ev({noVal});
        RemapClipEvents(e2, [](uint32_t f) -> int64_t { return f + 9; });
        Expect(e2.size() == 1 && e2[0].frame == 11 && !e2[0].hasVal && e2[0].val == 0.0f,
               "remap: hasVal=false stays false");
    }
    // 空事件表 no-op；全删清空
    {
        auto e = ev({});
        RemapClipEvents(e, [](uint32_t) -> int64_t { return -1; });
        Expect(e.empty(), "remap: empty table stays empty");
        e = ev({{0, 1}, {1, 2}});
        RemapClipEvents(e, [](uint32_t) -> int64_t { return -1; });
        Expect(e.empty(), "remap: drop-all clears");
    }
    // Monster01 同型真实档（demo/svr-test Attack.clip 形态）：no-edit 往返稳定 +
    // 事件行 golden 字面（真实档 13 帧 frame=6 id=1，同构缩样）
    {
        ClipData c;
        c.ok = true;
        c.name = "Monster01-Attack";
        c.fps = 14;
        c.loopMode = 0;
        c.frames = framesOf(13);
        c.events = {{6, 1}};
        const std::string out = lemon::assets::ClipToJson(c);
        const ClipData back = lemon::assets::ParseClipJson(out);
        Expect(back.ok && back.events == c.events && back.frames == c.frames,
               "remap: events clip no-edit roundtrip stable");
        Expect(out.find("    { \"frame\": 6, \"id\": 1 }\n  ]\n}") != std::string::npos,
               "remap: events golden literal shape");
    }
    // id=0 合法（序列化省略 id 字段，解析回读 0）——与运行时 (clipId,id) 分发兼容
    {
        ClipData c;
        c.ok = true;
        c.name = "z";
        c.fps = 8;
        c.frames = framesOf(4);
        c.events = {{1, 0}, {2, 9}};
        const ClipData back = lemon::assets::ParseClipJson(lemon::assets::ClipToJson(c));
        Expect(back.ok && back.events == c.events, "remap: id=0 omitted-then-restored");
    }
}
#endif // LEMON_EDITOR_CORE

// ---- M6a 批② T3c：.ani 动画集解析/序列化 + ClipTable 集按名索引 ----

#ifdef LEMON_EDITOR_CORE
void TestAnimSetAndClipIndex() {
    using lemon::assets::AnimSetData;
    using lemon::assets::AnimSetToJson;
    using lemon::assets::ParseAnimSetJson;
    using lemon::ecs::ClipTable;

    // 规范档（ClipEdit 同款多行格式）+ 定版格式逐字符同型
    const char* doc =
        "{\n  \"schemaVersion\": 1,\n  \"name\": \"player\",\n  \"segments\": [\n"
        "    {\n      \"name\": \"idle\",\n      \"clip\": \"5bd31a7c30000004\"\n    },\n"
        "    {\n      \"name\": \"walk\",\n      \"clip\": \"5bd31a7c30000005\"\n    }\n"
        "  ]\n}";
    assets::AnimSetData s = assets::ParseAnimSetJson(doc);
    Expect(s.ok && s.name == "player" && s.segments.size() == 2 && s.segments[0].name == "idle" &&
               s.segments[0].clipGuid == 0x5bd31a7c30000004ull &&
               s.segments[1].clipGuid == 0x5bd31a7c30000005ull,
           "animset parse canonical");
    s.ok = true;
    Expect(assets::AnimSetToJson(s) == doc, "animset golden format stable");

    // roundtrip：改名/增删段
    s.name = "enemy";
    s.segments.push_back({"hit", 0x5bd31a7c30000006ull});
    s.segments.erase(s.segments.begin());
    const assets::AnimSetData back = assets::ParseAnimSetJson(assets::AnimSetToJson(s));
    Expect(back.ok && back.name == s.name && back.segments == s.segments,
           "animset roundtrip after edit");

    // review 2026-10-02 #5：段名引号/反斜杠转义 + 超长段名（原 char[128] 定长
    // snprintf >约 63 字符静默截断；转义缺失写坏档覆写即数据丢失）
    s.segments.push_back({"atk\"x\\y", 0x5bd31a7c30000007ull});
    s.segments.push_back({std::string(100, 's'), 0x5bd31a7c30000008ull});
    {
        const assets::AnimSetData rt = assets::ParseAnimSetJson(assets::AnimSetToJson(s));
        Expect(rt.ok && rt.segments == s.segments, "animset escaped/long segment names roundtrip");
    }

    // 空集合法（新建起步态）+ name 缺省空（面板补文件名）
    s = assets::ParseAnimSetJson("{\"schemaVersion\":1,\"segments\":[]}");
    Expect(s.ok && s.name.empty() && s.segments.empty(), "animset empty parses");
    Expect(assets::AnimSetToJson(s).find("\"segments\": []") != std::string::npos,
           "animset empty serializes");

    // 坏档拒入：非 JSON / 缺 segments / 段缺字段 / 空段名 / clip 非 hex
    Expect(!assets::ParseAnimSetJson("{").ok, "animset bad json rejected");
    Expect(!assets::ParseAnimSetJson("{\"name\":\"x\"}").ok, "animset missing segments rejected");
    Expect(!assets::ParseAnimSetJson("{\"segments\":[{\"name\":\"a\"}]}").ok,
           "animset segment missing clip rejected");
    Expect(
        !assets::ParseAnimSetJson("{\"segments\":[{\"name\":\"\",\"clip\":\"000000000000000f\"}]}")
             .ok,
        "animset empty segment name rejected");
    Expect(!assets::ParseAnimSetJson("{\"segments\":[{\"name\":\"a\",\"clip\":\"zz\"}]}").ok,
           "animset non-hex clip rejected");
    assets::AnimSetData bad;
    Expect(assets::AnimSetToJson(bad).empty(), "animset tojson rejects !ok");

    // 集索引：登记 / 集内按名 / 跨集同名互不扰 / 反查 / 重名先到先得 / 防御 / Clear
    ClipTable t;
    Expect(t.Add(0x11, {1u, 2u, 3u}, 8.f, true) && t.Add(0x22, {4u}, 8.f, true) &&
               t.Add(0x33, {5u}, 8.f, true) && t.Add(0x44, {6u}, 8.f, true),
           "clips added for set index");
    Expect(t.RegisterSet(0xAB, {{"idle", 0x11u}, {"walk", 0x22u}}) == 2, "register set A");
    Expect(t.RegisterSet(0xCD, {{"idle", 0x33u}}) == 1, "register set B (cross-set same name)");
    Expect(t.FindByName(0xAB, "walk") == 0x22, "by name in set A");
    Expect(t.FindByName(0xCD, "idle") == 0x33, "same name resolves in own set");
    Expect(t.FindByName(0xAB, "idle") == 0x11, "set A idle unaffected by set B");
    Expect(t.FindByName(0xAB, "nope") == 0, "missing name → 0");
    Expect(t.FindByName(0xEE, "idle") == 0, "missing set → 0");
    Expect(t.SetOfClip(0x22) == 0xAB && t.SetOfClip(0x33) == 0xCD, "reverse lookup");
    Expect(t.SetOfClip(0x44) == 0, "non-member → 0");
    Expect(t.RegisterSet(0xEF, {{"idle", 0x44u}, {"idle", 0x33u}}) == 1, "dup name first wins");
    Expect(t.FindByName(0xEF, "idle") == 0x44, "dup name resolves to first");
    Expect(t.SetOfClip(0x33) == 0xCD, "multi-set segment keeps first set");
    Expect(t.RegisterSet(0, {{"x", 0x11u}}) == 0, "setId 0 rejected");
    Expect(t.RegisterSet(0x99, {{"", 0x11u}, {"ok", 0x11u}}) == 1, "empty name skipped");
    t.Clear();
    Expect(t.FindByName(0xAB, "walk") == 0 && t.SetOfClip(0x22) == 0 && t.Count() == 0,
           "clear wipes set index");
}
#endif // LEMON_EDITOR_CORE

// ---- M6a 批② T3d：.controller 解析/序列化 + ControllerTable + 条件评估 +
// ClipTable 事件表/集内反查（ADR-013 D1/D2/D4）---------------------------

#ifdef LEMON_EDITOR_CORE
void TestControllerAndGraph() {
    using ecs::AnimCondOp;
    using ecs::AnimParamKind;
    // -- ControllerTable：登记/索引/条件评估（引擎域纯逻辑）--
    ecs::ControllerTable ct;
    ecs::ControllerDef def;
    def.states = {"Idle", "Walk", "Attack"};
    def.params = {{"speed", AnimParamKind::Float, 0.0f}, {"atk", AnimParamKind::Trigger, 0.0f}};
    ecs::AnimTransitionDef walk;
    walk.from = 0;
    walk.to = 1;
    walk.conds.push_back({0, AnimCondOp::Gt, 0.1f});
    ecs::AnimTransitionDef back; // Attack → Idle 段末过渡（exitTime = Queue 图化）
    back.from = 2;
    back.to = 0;
    back.exitTime = true;
    def.transitions = {walk, back};
    Expect(ct.Add(0x77, std::move(def)), "controller add");
    const ecs::ControllerDef* d = ct.Find(0x77);
    Expect(d && d->states.size() == 3 && d->transitions.size() == 2, "controller find");
    Expect(d->StateIndex("Walk") == 1 && d->StateIndex("nope") == -1, "state index");
    Expect(d->ParamIndex("atk") == 1 && d->ParamIndex("nope") == -1, "param index");
    ecs::ControllerDef empty;
    Expect(!ct.Add(0, std::move(empty)), "id 0 rejected");
    ecs::ControllerDef noStates;
    Expect(!ct.Add(0x88, std::move(noStates)), "empty states rejected");
    float p[8] = {};
    Expect(!ecs::AnimCondsHold(*d, d->transitions[0], p), "speed 0 → 不切");
    p[0] = 1.0f;
    Expect(ecs::AnimCondsHold(*d, d->transitions[0], p), "speed>0.1 → 切");
    p[1] = 1.0f; // trigger 槽非 0
    ecs::AnimCondDef tg{1, AnimCondOp::Trigger, 0.0f};
    Expect(ecs::AnimCondHolds(tg, p[1]) && !ecs::AnimCondHolds(tg, 0.0f), "trigger 语义");
    ct.Clear();
    Expect(ct.Count() == 0 && ct.Find(0x77) == nullptr, "controller clear");

    // -- ClipTable：事件表 + 集内反查 NameOfClip + 同集同 clip 换名去重 --
    ecs::ClipTable t2;
    t2.Add(0x10, {1, 2, 3}, 10.0f, true, {{1, 5}});
    t2.Add(0x20, {9}, 10.0f, false);
    Expect(t2.Find(0x10) && t2.Find(0x10)->events.size() == 1 &&
               t2.Find(0x10)->events[0].frame == 1 && t2.Find(0x10)->events[0].id == 5,
           "events stored");
    Expect(t2.Find(0x20)->events.empty(), "no events default");
    t2.RegisterSet(0xAB, {{"Idle", 0x10u}, {"Walk", 0x20u}});
    const std::string* n = t2.NameOfClip(0xAB, 0x10);
    Expect(n && *n == "Idle", "集内反查段名");
    Expect(t2.NameOfClip(0xAB, 0x99) == nullptr, "反查 miss");
    t2.RegisterSet(0xCD, {{"X", 0x10u}});
    n = t2.NameOfClip(0xCD, 0x10);
    Expect(n && *n == "X", "跨集复用段各有名（反查按集）");
    t2.RegisterSet(0xAB, {{"Alias", 0x10u}}); // 同集同 clip 换名 → 撤名（首名胜）
    n = t2.NameOfClip(0xAB, 0x10);
    Expect(n && *n == "Idle", "同集同 clip 换名被撤（NameOfClip 确定性）");
    Expect(t2.FindByName(0xAB, "Alias") == 0, "撤名后按名不可达");

    // -- ControllerEdit：解析/roundtrip/坏档拒绝 --
    const char* golden =
        "{\n  \"schemaVersion\": 1,\n  \"name\": \"Basic\",\n  \"params\": [\n"
        "    { \"name\": \"speed\", \"kind\": \"float\" },\n"
        "    { \"name\": \"attack\", \"kind\": \"trigger\" }\n  ],\n"
        "  \"entry\": \"Idle\",\n  \"states\": [\"Idle\", \"Walk\", \"Attack\"],\n"
        "  \"transitions\": [\n"
        "    { \"from\": \"Idle\", \"to\": \"Walk\", \"when\": [{ \"param\": \"speed\", \">\": 0.1 "
        "}] },\n"
        "    { \"from\": \"Attack\", \"to\": \"Idle\", \"on\": \"exitTime\" }\n  ]\n}";
    assets::ControllerData c = assets::ParseControllerJson(golden);
    Expect(c.ok, "controller golden 解析");
    Expect(c.states.size() == 3 && c.params.size() == 2 && c.transitions.size() == 2,
           "controller 结构");
    Expect(c.params[1].kind == 2 && c.transitions[1].exitTime, "kind/exitTime");
    Expect(c.transitions[0].conds[0].op == 2 && c.transitions[0].conds[0].value > 0.09f,
           "条件算子/阈值");
    Expect(assets::ControllerToJson(c) == golden, "controller roundtrip 逐字节");
    // review F25：高精度阈值（%g 6 位 → 往返 != 拒保存）to_chars 最短往返修复
    {
        assets::ControllerData hc = assets::ParseControllerJson(
            R"({ "name":"H", "params":[{"name":"speed","kind":"float"}],)"
            R"( "entry":"A", "states":["A","B"], "transitions":[)"
            R"({"from":"A","to":"B","when":[{"param":"speed",">":12345.678}]}] })");
        Expect(hc.ok && hc.transitions[0].conds[0].value == 12345.678f,
               "controller high-precision threshold parsed");
        const assets::ControllerData back = assets::ParseControllerJson(
            assets::ControllerToJson(hc));
        Expect(back.ok && back.transitions[0].conds[0].value == 12345.678f,
               "controller high-precision roundtrip exact (to_chars)");
    }
    Expect(!assets::ParseControllerJson("{ \"states\": [] }").ok, "空 states 拒绝");
    Expect(!assets::ParseControllerJson(
                R"({ "states": ["A"], "transitions": [{"from":"A","to":"B"}] })")
                .ok,
           "to 引用未列状态拒绝");
    Expect(!assets::ParseControllerJson(
                R"({ "states": ["A","B"], "transitions": [{"from":"A","to":"B"}] })")
                .ok,
           "空条件非 exitTime 拒绝");
    std::string nine;
    for (int i = 0; i < 9; ++i)
        nine += (i ? "," : "") + std::string("{\"name\":\"p") + std::to_string(i) + "\"}";
    Expect(!assets::ParseControllerJson("{ \"states\": [\"A\"], \"params\": [" + nine + "] }").ok,
           "参数 >8 拒绝");
    Expect(!assets::ParseControllerJson(R"({ "states": ["A","A"] })").ok, "状态重名拒绝");
    // M8.5 #48：非有限 def/条件阈值解析期拒（F20 同口径；"1e999" 被 nlohmann
    // 扫成 inf，序列化点 (long long) 转换 UB 的源头上游封死）
    Expect(!assets::ParseControllerJson(
                R"({ "states": ["A"], "params": [{"name":"p","def":1e999}] })")
                .ok,
           "非有限 def 拒绝");
    Expect(!assets::ParseControllerJson(
                R"({ "states": ["A","B"], "params": [{"name":"p"}], ")"
                R"("transitions": [{"from":"A","to":"B",)"
                R"("when": [{"param":"p",">":1e999}]}] })")
                .ok,
           "非有限条件阈值拒绝");
    // 坏档 ok=false → ToJson 空串（assets::ClipToJson 同款约定）；好档无 error
    Expect(c.error.empty(), "好档无 error");
    assets::ControllerData bad = assets::ParseControllerJson("{ \"states\": [] }");
    Expect(!bad.ok && assets::ControllerToJson(bad).empty(), "坏档 ToJson 空串");

    // -- M8 批⑨：结构 lint（可达性——编辑期校验的数据面，工作台每帧同源调用）--
    //（golden 档本身 Attack 无入边 = 不可达，不适合作"全可达"夹具——独立构造）
    assets::ControllerData l;
    l.ok = true;
    l.states = {"A", "B"};
    l.entry = "A";
    l.transitions = {{"A", "B", true, {}}};
    Expect(assets::ControllerStructuralWarnings(l).empty(), "全可达零告警");
    l.states.push_back("C"); // 孤岛状态（无入边）
    const std::vector<std::string> w = assets::ControllerStructuralWarnings(l);
    Expect(w.size() == 1 && w[0].find("C") != std::string::npos, "不可达状态点名");
    l.transitions.push_back({"B", "C", false, {}}); // 补入边（lint 只管可达性，
    // 不重复解析器的空条件判据）
    l.transitions.back().exitTime = true;
    Expect(assets::ControllerStructuralWarnings(l).empty(), "补入边后告警清");
    l.entry = "B"; // 换 entry：A 侧断源（A 无其他入边）
    const std::vector<std::string> w2 = assets::ControllerStructuralWarnings(l);
    Expect(w2.size() == 1 && w2[0].find("A") != std::string::npos, "换 entry 后旧入口不可达");
    Expect(assets::ControllerStructuralWarnings(bad).empty(), "坏档 lint 不炸（空返）");

    // -- M8 批⑩a：画布布局（editor.nodes 解析归一/容错/自动布局/量化/可达性位图）--
    // 带 editor 块：手写键序倒置 = 解析按 states 序归一（序列化同序 → roundtrip）
    const char* goldenEd =
        "{\n  \"schemaVersion\": 1,\n  \"name\": \"Basic\",\n  \"params\": [\n"
        "    { \"name\": \"speed\", \"kind\": \"float\" }\n  ],\n"
        "  \"entry\": \"Idle\",\n  \"states\": [\"Idle\", \"Walk\", \"Attack\"],\n"
        "  \"transitions\": [\n"
        "    { \"from\": \"Idle\", \"to\": \"Walk\", \"when\": [{ \"param\": \"speed\", \">\": 0.1 "
        "}] },\n"
        "    { \"from\": \"Attack\", \"to\": \"Idle\", \"on\": \"exitTime\" }\n  ],\n"
        "  \"editor\": {\n    \"nodes\": {\n      \"Attack\": [384, 96],\n"
        "      \"Idle\": [0, 0],\n      \"Walk\": [192, 0]\n    }\n  }\n}";
    const assets::ControllerData ce = assets::ParseControllerJson(goldenEd);
    Expect(ce.ok, "editor 块解析");
    Expect(ce.layout.size() == 3 && ce.layout[0].state == "Idle" && ce.layout[0].x == 0 &&
               ce.layout[0].y == 0 && ce.layout[1].state == "Walk" && ce.layout[1].x == 192 &&
               ce.layout[2].state == "Attack" && ce.layout[2].y == 96,
           "editor 键序归一（states 序）+ 坐标");
    { // roundtrip 逐字节（规范序）——序列化产物流回解析=布局等值
        const assets::ControllerData ce2 =
            assets::ParseControllerJson(assets::ControllerToJson(ce));
        Expect(ce2.ok && ce2.layout == ce.layout, "editor 块 roundtrip 等值");
    }
    // 容错：未列状态键/坏坐标（字符串/短数组）忽略单项，不拦解析
    const assets::ControllerData ctl = assets::ParseControllerJson(
        R"({ "states": ["A","B"], "entry": "A", "transitions": [{"from":"A","to":"B","on":"exitTime"}],
             "editor": { "nodes": { "Ghost": [8, 8], "A": [8, 16], "B": "bad", "C": [1] } } })");
    Expect(ctl.ok && ctl.layout.size() == 1 && ctl.layout[0].state == "A" &&
               ctl.layout[0].x == 8 && ctl.layout[0].y == 16,
           "editor 容错：坏项忽略单项");
    Expect(assets::ControllerToJson(ctl).find("Ghost") == std::string::npos,
           "editor 悬空键不序列化（保存即清洗）");
    // 自动布局：确定性 + BFS 分层坐标 + 不可达尾列 + 8px 网格对齐
    assets::ControllerData al;
    al.ok = true;
    al.states = {"A", "B", "C", "D", "E"};
    al.entry = "A";
    al.transitions = {{"A", "B", true, {}}, {"A", "C", true, {}}, {"C", "D", true, {}}};
    const std::vector<assets::ControllerNodePos> al1 = assets::ControllerAutoLayoutNodes(al);
    const std::vector<assets::ControllerNodePos> al2 = assets::ControllerAutoLayoutNodes(al);
    Expect(al1 == al2 && al1.size() == 5, "自动布局确定性");
    Expect(al1[0].x == 0 && al1[0].y == 0 && al1[1].x == 192 && al1[1].y == 0 &&
               al1[2].x == 192 && al1[2].y == 96 && al1[3].x == 384 && al1[3].y == 0 &&
               al1[4].x == 576 && al1[4].y == 0,
           "自动布局分层坐标/不可达尾列");
    bool onGrid = true;
    for (const assets::ControllerNodePos& np : al1)
        onGrid &= (np.x % 8 == 0) && (np.y % 8 == 0);
    Expect(onGrid, "自动布局 8px 网格对齐");
    const std::vector<uint8_t> rch = assets::ControllerReachability(al);
    Expect(rch.size() == 5 && rch[0] && rch[1] && rch[2] && rch[3] && !rch[4],
           "可达性位图（E 不可达；与 lint 同源）");
    Expect(assets::ControllerReachability(bad).empty(), "坏档可达性全 0 不炸");
    Expect(assets::ControllerSnapGrid(7) == 8 && assets::ControllerSnapGrid(-5) == -8 &&
               assets::ControllerSnapGrid(8) == 8 && assets::ControllerSnapGrid(3) == 0,
           "画布网格量化（8px 最近格）");

    // -- M8 批⑪：any-state（from="*"）解析/roundtrip/可达性/布局 + B16 自环拒 --
    Expect(!assets::ParseControllerJson(R"({ "states": ["*"] })").ok,
           "状态名 \"*\" 保留字拒绝");
    Expect(!assets::ParseControllerJson(
               R"({ "states": ["A","B"], "transitions": [{"from":"A","to":"A","on":"exitTime"}] })")
               .ok,
           "自环过渡拒绝（B16：图切换无重启语义）");
    assets::ControllerData anyC;
    anyC.ok = true;
    anyC.states = {"A", "B", "C"};
    anyC.entry = "A";
    anyC.params = {{"hit", 2, 0.0f}};
    anyC.transitions = {{"A", "B", true, {}}, {"*", "C", false, {{"hit", 5, 0.0f}}}};
    const std::string anyJson = assets::ControllerToJson(anyC);
    Expect(anyJson.find("\"from\": \"*\"") != std::string::npos, "any 边序列化字面");
    const assets::ControllerData anyBack = assets::ParseControllerJson(anyJson);
    Expect(anyBack.ok && anyBack.transitions == anyC.transitions, "any 边 roundtrip 等值");
    { // 批⑪ 五轮：Any 节点位置持久化——editor.nodes 保留键 "*"（解析 states 序
      // 归一 + any 恒居尾 = 规范序；与状态节点同通道量化/roundtrip）
        assets::ControllerData anyL;
        anyL.ok = true;
        anyL.states = {"A", "B"};
        anyL.entry = "A";
        anyL.params = {{"hit", 2, 0.0f}};
        anyL.transitions = {{"*", "B", false, {{"hit", 5, 0.0f}}}};
        anyL.layout = {{"*", -168, 0}, {"B", 192, 0}, {"A", 0, 0}}; // 乱序布局入
        const assets::ControllerData back =
            assets::ParseControllerJson(assets::ControllerToJson(anyL));
        Expect(back.ok && back.layout.size() == 3 && back.layout[0].state == "A" &&
                   back.layout[1].state == "B" && back.layout[2].state == "*" &&
                   back.layout[2].x == -168 && back.layout[2].y == 0,
               "any 布局键 \"*\" 解析（states 序归一 + any 恒居尾）");
        const std::string anyLJson = assets::ControllerToJson(back);
        Expect(anyLJson.find("\"*\": [-168, 0]") != std::string::npos,
               "any 布局键序列化字面");
        Expect(assets::ParseControllerJson(anyLJson).layout == back.layout,
               "any 布局键 roundtrip 等值（规范序不动点）");
        const assets::ControllerData anyBad = assets::ParseControllerJson(
            R"({ "states": ["A","B"], "entry": "A",
                 "transitions": [{"from":"A","to":"B","on":"exitTime"}],
                 "editor": { "nodes": { "*": "bad" } } })");
        Expect(anyBad.ok && assets::ControllerToJson(anyBad).find("\"*\"") ==
                                      std::string::npos,
               "any 布局键坏项容错（忽略单项不拦解析，保存即清洗）");
    }
    const std::vector<uint8_t> rchAny = assets::ControllerReachability(anyC);
    Expect(rchAny.size() == 3 && rchAny[0] && rchAny[1] && rchAny[2],
           "any 边目标恒可达（C 无普通入边）");
    assets::ControllerData alAny = al; // E 原 不可达尾列；补 any→E 后经任意态可达
    alAny.transitions.push_back({"*", "E", true, {}});
    const std::vector<assets::ControllerNodePos> alA1 =
        assets::ControllerAutoLayoutNodes(alAny);
    bool anyECol = false;
    for (const assets::ControllerNodePos& np : alA1)
        if (np.state == "E") anyECol = np.x == 192; // any 边跟随 → E 层 1（列 192）
    Expect(anyECol && alA1 == assets::ControllerAutoLayoutNodes(alAny),
           "any 边参与自动布局分层（E 不再尾列）+ 确定性保持");
    const std::vector<uint8_t> rchAny2 = assets::ControllerReachability(alAny);
    Expect(rchAny2[4], "any 边可达性位图（E 转可达）");
    // 求值序（表级模拟 AnimGraphSystem 单遍扫描）：any 边先于状态边命中即中断优先
    ecs::ControllerDef ad;
    ad.states = {"A", "B", "C"};
    ad.params = {{"hit", ecs::AnimParamKind::Trigger, 0.0f}};
    ecs::AnimTransitionDef anyE;
    anyE.from = ecs::kAnimAnyFrom;
    anyE.to = 2;
    anyE.conds.push_back({0, AnimCondOp::Trigger, 0.0f});
    ecs::AnimTransitionDef stateE;
    stateE.from = 0;
    stateE.to = 1;
    stateE.exitTime = true;
    ad.transitions = {anyE, stateE}; // any 前置 = 编译序（BuildControllerCache 两遍）
    float pv[8] = {};
    pv[0] = 1.0f; // hit 触发
    int32_t cur = 0, hitTo = -1;
    for (const ecs::AnimTransitionDef& t : ad.transitions) {
        if (t.from != ecs::kAnimAnyFrom && t.from != (uint16_t)cur) continue;
        if (!ecs::AnimCondsHold(ad, t, pv)) continue;
        if (t.exitTime) continue; // 模拟未收尾（an.ended = 0）
        hitTo = t.to;
        break;
    }
    Expect(hitTo == 2, "any 边先于状态边命中（全局中断优先，kAnimAnyFrom 匹配任意态）");

    // -- M8 批⑮a：terminal（终态）解析/roundtrip/lint/评估（any 边终态不命中）--
    Expect(!assets::ParseControllerJson(R"({ "states": ["A","B"], "terminal": ["C"] })")
                .ok,
           "terminal 引用未列状态拒绝");
    Expect(!assets::ParseControllerJson(R"({ "states": ["A","B"], "terminal": ["A","A"] })")
                .ok,
           "terminal 重名拒绝");
    Expect(assets::ControllerToJson(c).find("terminal") == std::string::npos,
           "缺省空不写 terminal 块（旧格式逐位不变——零重录前提）");
    assets::ControllerData term;
    term.ok = true;
    term.states = {"A", "C"};
    term.entry = "A";
    term.params = {{"hit", 2, 0.0f}};
    // any→C（C 经 any 可达——夹具不触死状态告警）+ C→A 复活边（显式 from）
    term.transitions = {{"*", "C", false, {{"hit", 5, 0.0f}}},
                        {"C", "A", false, {{"hit", 5, 0.0f}}}};
    term.terminal = {"C"};
    // lint：终态挂条件出边 → 黄字（info 级，复活流确认）；exitTime 出边不告警
    {
        const std::vector<std::string> tw = assets::ControllerStructuralWarnings(term);
        Expect(tw.size() == 1 && tw[0].find("C") != std::string::npos &&
                   tw[0].find("复活") != std::string::npos,
               "终态条件出边 lint 点名");
        assets::ControllerData termEt = term;
        termEt.transitions.back().conds.clear();
        termEt.transitions.back().exitTime = true; // 无条件 exitTime = 合法自动续
        Expect(assets::ControllerStructuralWarnings(termEt).empty(),
               "终态 exitTime 出边不告警");
        assets::ControllerData noTerm = term; // 非终态条件出边 = 常规图，零告警
        noTerm.terminal.clear();
        Expect(assets::ControllerStructuralWarnings(noTerm).empty(),
               "无 terminal 档 lint 逐位同（缺省零漂移）");
    }
    // 评估三例（表级模拟 AnimGraphSystem 单遍扫描 + ⑮a 守卫——与 Systems.cpp
    // 循环过滤同式）：①any 边终态不命中 ②显式 from 边终态照常 ③缺省空逐位同
    {
        // 编译态（BuildControllerCache 同构）：terminal 白名单 → states 序位图
        ecs::ControllerDef td;
        td.states = term.states;
        td.params = {{"hit", ecs::AnimParamKind::Trigger, 0.0f}};
        td.terminal.assign(td.states.size(), 0);
        for (const std::string& t : term.terminal)
            td.terminal[(size_t)td.StateIndex(t)] = 1;
        for (const assets::ControllerTransitionEdit& t : term.transitions) {
            ecs::AnimTransitionDef ed;
            ed.from = t.from == assets::kControllerAnyFrom
                          ? ecs::kAnimAnyFrom
                          : (uint16_t)td.StateIndex(t.from);
            ed.to = (uint16_t)td.StateIndex(t.to);
            for (const assets::ControllerCondEdit& cd : t.conds)
                ed.conds.push_back({(uint16_t)td.ParamIndex(cd.param),
                                    (ecs::AnimCondOp)cd.op, cd.value});
            td.transitions.push_back(ed);
        }
        auto evalFirst = [&td](int32_t cur, const float* pv, uint16_t skipGuard) -> int {
            for (const ecs::AnimTransitionDef& t : td.transitions) {
                if (t.from != ecs::kAnimAnyFrom && t.from != (uint16_t)cur) continue;
                if (t.from == ecs::kAnimAnyFrom && skipGuard == (uint16_t)cur) continue;
                if (!ecs::AnimCondsHold(td, t, pv)) continue;
                if (t.exitTime) continue;
                return (int)t.to;
            }
            return -1; // 无命中（驻留）
        };
        float pv[8] = {};
        pv[0] = 1.0f; // hit 触发
        // 对照组（守卫关）：any→C 文件序第一 → 命中 C（批⑪ 全局中断优先）
        Expect(evalFirst(1, pv, 0xFFFF) == 1, "无守卫时 any 边先命中（对照组）");
        // ① any 边在终态 C 不命中 → 复活显式边（C→A）胜出（核心断言）
        Expect(evalFirst(1, pv, 1) == 0, "any 边在终态不命中（⑮a 守卫）");
        // ② 显式 from 边在终态照常求值（复活流自决——①的胜出边即显式边）
        Expect(evalFirst(1, pv, 1) == 0 && td.transitions[1].from == 1,
               "显式 from 边在终态照常（复活流自决）");
        // ③ 缺省空位图 = 全非终态（无 terminal 档旧行为逐位同）
        Expect(td.IsTerminal(1) && !td.IsTerminal(0) && !td.IsTerminal(999),
               "IsTerminal 位图判定（越界 false）");
        Expect(evalFirst(0, pv, 0xFFFF) == 1, "非终态 any 边照常命中");
        ecs::ControllerDef noBitmap = td;
        noBitmap.terminal.clear();
        // 空位图 → IsTerminal 恒 false → 守卫永不激活（= 上方对照组行为）
        Expect(!noBitmap.IsTerminal(0) && !noBitmap.IsTerminal(1) &&
                   evalFirst(1, pv, 0xFFFF) == 1,
               "空位图 = 全非终态（无 terminal 档旧行为）");
    }
}
#endif // LEMON_EDITOR_CORE

// ---- M8 批⑩b：面板本地快照撤销栈（Push/Undo/Redo/容量封顶/重做分支）----

#ifdef LEMON_EDITOR_CORE
void TestSnapshotStack() {
    lemon::editor::SnapshotStack<int> s(3);
    int out = -1;
    Expect(!s.CanUndo() && !s.CanRedo(), "空栈不可撤销/重做");
    Expect(!s.Undo(0, out) && !s.Redo(0, out), "空栈 Undo/Redo false（当前态不动）");
    s.Push(1);
    s.Push(2);
    s.Push(3);
    Expect(s.UndoDepth() == 3 && s.RedoDepth() == 0, "Push 深度");
    int cur = 4;
    Expect(s.Undo(cur, out) && out == 3, "Undo 返回上一快照");
    cur = out;
    Expect(s.Undo(cur, out) && out == 2 && s.RedoDepth() == 2, "连续 Undo + 重做分支累积");
    cur = out;
    Expect(s.Redo(cur, out) && out == 3, "Redo 往返");
    s.Push(9); // 新变更落地 → 重做分支作废（分叉）
    Expect(!s.CanRedo(), "Push 清空重做分支");
    // 容量封顶：cap=3 压 4 条只留最近 3（丢最旧）
    lemon::editor::SnapshotStack<int> c(3);
    for (int i = 1; i <= 4; ++i) c.Push(i);
    Expect(c.UndoDepth() == 3, "容量封顶丢最旧");
    int o2 = 0;
    Expect(c.Undo(99, o2) && o2 == 4 && c.Undo(4, o2) && o2 == 3 && c.Undo(3, o2) && o2 == 2 &&
               !c.CanUndo(),
           "封顶后可见序列 = 2/3/4（1 已丢）");
    c.Clear();
    Expect(!c.CanUndo() && !c.CanRedo() && c.UndoDepth() == 0, "Clear 清双栈");
    lemon::editor::SnapshotStack<int> z(0); // 容量 0 兜底 = 1（不炸不无限）
    z.Push(7);
    Expect(z.UndoDepth() == 1 && z.Undo(8, o2) && o2 == 7, "容量 0 兜底为 1");
}
#endif // LEMON_EDITOR_CORE

// ---- M6a 批② T1：.csv → .tab 转换导入生命周期（csv 不拷入 / 覆盖重导 / guid 稳定）----

#ifdef LEMON_EDITOR_CORE
void TestTableAssetImport() {
    namespace fs = std::filesystem;
    using lemon::assets::ParseTableJson;
    using lemon::editor::AssetDatabase;
    using lemon::editor::AssetEntry;
    using lemon::editor::AssetType;

    const std::string tag = std::to_string(lemon::CurrentProcessId());
    const fs::path root = fs::temp_directory_path() / ("lemon-test-table-" + tag);
    const fs::path src = fs::temp_directory_path() / ("lemon-test-table-src-" + tag + ".csv");
    const fs::path badSrc = fs::temp_directory_path() / ("lemon-test-table-bad-" + tag + ".csv");
    std::error_code ec;
    fs::remove_all(root, ec);

    AssetDatabase db;
    Expect(db.OpenProject(root.string(), 100), "open project");

    {
        std::ofstream f(src, std::ios::binary);
        f << "id,label\nshoot,直射\n";
    }
    const AssetEntry* e = db.ImportFile(src.string(), "tables/weapons.csv");
    Expect(e && e->type == AssetType::Table, "csv imported as Table");
    Expect(e->relPath == "Assets/tables/weapons.tab", "tab dest path");
    Expect(!fs::exists(root / "Assets" / "tables" / "weapons.csv", ec), "csv not copied in");
    Expect(fs::exists(root / "Assets" / "tables" / "weapons.tab", ec), "tab file written");
    Expect(fs::exists(root / "Assets" / "tables" / "weapons.tab.meta", ec), "meta written");
    const uint64_t guid = e->guid;

    { // 落盘内容 = 全字符串格 JSON，roundtrip 与源一致
        std::ifstream f(root / "Assets" / "tables" / "weapons.tab", std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        const auto t = assets::ParseTableJson(text);
        Expect(t.ok && t.rows.size() == 2 && t.rows[0][0] == "id" && t.rows[1][1] == "直射",
               "tab content roundtrip");
    }

    // 重拖同名 csv = 覆盖再导入（ADR-012：批量再编辑回 Excel 改完重拖）→ guid 稳定
    {
        std::ofstream f(src, std::ios::binary | std::ios::trunc);
        f << "id,label\npierce,穿透\n";
    }
    const AssetEntry* e2 = db.ImportFile(src.string(), "tables/weapons.csv");
    Expect(e2 && e2->guid == guid && e2->relPath == "Assets/tables/weapons.tab",
           "re-import overwrites same guid");
    {
        std::ifstream f(root / "Assets" / "tables" / "weapons.tab", std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        const auto t = assets::ParseTableJson(text);
        Expect(t.ok && t.rows[1][0] == "pierce" && t.rows.size() == 2, "overwritten content");
    }

    // guid/type 跨会话稳定（manifest 记账走字符串名 "table"）
    {
        AssetDatabase db2;
        Expect(db2.OpenProject(root.string(), 100), "reopen project");
        const AssetEntry* w2 = db2.FindByPath("Assets/tables/weapons.tab");
        Expect(w2 && w2->guid == guid && w2->type == AssetType::Table,
               "table guid/type stable across sessions");
    }

    // 手写 .tab 放进 Assets/ 照常入库（不经 csv 的直接导入流）
    {
        std::ofstream f(root / "Assets" / "balance.tab", std::ios::binary);
        f << "{\"schemaVersion\":1,\"name\":\"balance\",\"rows\":[[\"k\"],[\"xpCurveK\"]]}";
    }
    db.Rescan();
    const AssetEntry* bal = db.FindByPath("Assets/balance.tab");
    Expect(bal && bal->type == AssetType::Table, "handwritten tab discovered as Table");

    // 坏 csv（非 UTF-8）拒入且不留半档
    {
        std::ofstream f(badSrc, std::ios::binary);
        f << "a,\xD6\xD0\n";
    }
    Expect(db.ImportFile(badSrc.string(), "tables/bad.csv") == nullptr, "bad csv rejected");
    Expect(!fs::exists(root / "Assets" / "tables" / "bad.tab", ec), "no half tab left");

    fs::remove_all(root, ec);
    fs::remove(src, ec);
    fs::remove(badSrc, ec);
}
#endif // LEMON_EDITOR_CORE

// ---- F-15（2026-09-24）：防抖门——窗口内取走的脏事件转 pending，不再吞 ----

#ifdef LEMON_EDITOR_CORE
void TestDebounceGatePending() {
    using lemon::editor::DebounceGate;
    DebounceGate g(0.4);

    // 窗外首脏：同帧即触发（与原"立即编译"节奏一致），触发点锚定新窗口
    g.OnDirty(5.0);
    Expect(g.Due(5.0), "first dirty fires immediately");
    Expect(!g.Due(5.01), "no refire without new dirty");

    // 窗内第二次保存（F-15 原吞点）：等窗，窗过后照常触发
    g.OnDirty(5.2);
    Expect(!g.Due(5.39), "in-window change waits");
    Expect(g.Due(5.45), "in-window change fires after window (F-15 no-swallow)");

    // 连续脏合并：窗内多次只触发一次
    g.OnDirty(7.0);
    Expect(g.Due(7.0), "window-anchored fire");
    g.OnDirty(7.1);
    g.OnDirty(7.2);
    g.OnDirty(7.3);
    Expect(g.Due(7.41), "coalesced in-window changes fire once");
    Expect(!g.Due(7.42), "and only once");
}
#endif // LEMON_EDITOR_CORE

// ---- M4.4-d：实体子树 IO（Prefab 最小集的档案层）----

#ifdef LEMON_EDITOR_CORE
void TestEntityTreeArchive() {
    using namespace lemon::ecs;
    RegisterAllComponents();
    World w;
    Scene& s = w.CreateScene("src");

    Entity parent = s.Create();
    s.Emplace<Transform2D>(parent, Transform2D{{10, 20}, 0.5f, {2, 1}});
    Meta& pm = s.Emplace<Meta>(parent);
    std::strcpy(pm.tag, "boss");
    pm.guid = 0xAAAABBBBCCCCDDDDull;
    Entity child = s.Create();
    s.Emplace<Transform2D>(child, Transform2D{{1, 2}});
    s.Emplace<SpriteRenderer>(child, SpriteRenderer{7, 0xFF00FF00u, 3, 2, 0x4});
    SceneSetParent(s, child, parent);
    Entity outsider = s.Create();
    s.Emplace<Transform2D>(outsider, Transform2D{{9, 9}});
    Chase& ch = s.Emplace<Chase>(parent);
    ch.target = outsider; // 跨树引用 → 导出应置 null

    const std::string json = SceneArchive::SaveEntityTree(s, parent);
    Expect(!json.empty(), "tree save produced json");
    Expect(json.find("boss") != std::string::npos, "tree json carries tag");
    Expect(json.find("outsider") == std::string::npos, "tree excludes outside entity");

    World w2;
    Scene& d = w2.CreateScene("dst");
    const uint32_t before = d.AliveCount();
    Entity root = SceneArchive::LoadEntityTree(d, json);
    Expect(!root.IsNull() && d.AliveCount() == before + 2, "tree instantiated 2 entities");
    Expect(d.Has<Chase>(root) && d.Get<Chase>(root).target.IsNull(),
           "cross-tree EntityRef nulled on instantiate");
    Expect(d.Get<Meta>(root).guid != 0xAAAABBBBCCCCDDDDull && d.Get<Meta>(root).guid != 0,
           "instance gets fresh guid");
    const Hierarchy* h = d.TryGet<Hierarchy>(d.Get<Hierarchy>(root).firstChild);
    Expect(h && h->parent == root, "child hierarchy remapped to new root");
    // 子实体组件 Spot check
    Entity c2 = d.Get<Hierarchy>(root).firstChild;
    Expect(d.Get<SpriteRenderer>(c2).spriteId == 7 &&
               d.Get<SpriteRenderer>(c2).colorRGBA == 0xFF00FF00u,
           "child sprite data roundtrip");
    // 树内二次导出/导入 = 内容保持（guid 每次实例化换新是语义，不做文本级比对）
    const std::string json2 = SceneArchive::SaveEntityTree(d, root);
    World w3;
    Scene& d3 = w3.CreateScene("again");
    Entity root3 = SceneArchive::LoadEntityTree(d3, json2);
    Expect(!root3.IsNull() && d3.AliveCount() == 2, "double roundtrip entity count");
    Expect(d3.Get<SpriteRenderer>(d3.Get<Hierarchy>(root3).firstChild).colorRGBA == 0xFF00FF00u,
           "double roundtrip keeps data");
}
#endif // LEMON_EDITOR_CORE

// ---- M4.4-e：ScriptBox 档案段（装配通路 #7）；M6a 批⓪：scripts[] 多槽 + v1 迁移 ----

#ifdef LEMON_EDITOR_CORE
void TestScriptBoxArchive() {
    using namespace lemon::ecs;
    RegisterAllComponents();
    World w;
    Scene& s = w.CreateScene("a");
    Entity e = s.Create();
    s.Emplace<Transform2D>(e);
    auto& sb = s.Emplace<scripting::ScriptBox>(e);
    scripting::AppendSlot(sb, 0x1234ABCDEF012345ull, "SpawnerBehaviour");
    scripting::AppendSlot(sb, 0x89ABCDEFFEDCBA98ull, "PlayerMovement");
    scripting::AppendSlot(sb, 0, "PlayerHud");
    sb.slots[0].typeId = 7; // 运行时解析号不持久：装载后应回 -1

    const std::string text = SceneArchive::Save(s);
    Expect(text.find("\"scripts\"") != std::string::npos, "scripts member serialized");
    Expect(text.find("SpawnerBehaviour") != std::string::npos, "className persisted");
    Expect(text.find("PlayerHud") != std::string::npos, "multi-script persisted");

    World w2;
    Scene& d = w2.CreateScene("b");
    Expect(SceneArchive::Load(d, text), "load with scripts member");
    bool found = false;
    d.Each([&](Entity en) {
        if (auto* b = d.TryGet<scripting::ScriptBox>(en); b) {
            found = true;
            Expect(b->count == 3, "three slots roundtrip");
            Expect(b->slots[0].scriptGuid == 0x1234ABCDEF012345ull, "slot0 guid roundtrip");
            Expect(std::string_view(b->slots[0].className) == "SpawnerBehaviour",
                   "slot0 className roundtrip");
            Expect(std::string_view(b->slots[1].className) == "PlayerMovement",
                   "slot1 className roundtrip（保序）");
            Expect(std::string_view(b->slots[2].className) == "PlayerHud",
                   "slot2 className roundtrip（guid=0 合法）");
            Expect(b->slots[0].typeId == -1, "typeId stays unresolved after load");
        }
    });
    Expect(found, "ScriptBox re-emplaced on load");
    // 无脚本实体的场景不受影响 + 二次往返不动点（scripts 段键序稳定；
    // 场景名是宿主属性——两次用同名场景排除干扰）
    const std::string text2 = SceneArchive::Save(d);
    World w3;
    Scene& d3 = w3.CreateScene("b"); // 与 d 同名
    SceneArchive::Load(d3, text2);
    Expect(SceneArchive::Save(d3) == text2, "scripts member roundtrip fixed point");

    // ---- v1→v2 迁移：单数 script 包成单元素 scripts[]（老档升级链首例）----
    const std::string v1 =
        "{\"schemaVersion\":1,\"name\":\"legacy\",\"entities\":["
        "{\"components\":{},\"script\":{\"guid\":4242,\"class\":\"OldBehaviour\"}}]}";
    World w4;
    Scene& d4 = w4.CreateScene("c");
    Expect(SceneArchive::Load(d4, v1), "v1 scene migrates");
    bool legacyOk = false;
    d4.Each([&](Entity en) {
        if (auto* b = d4.TryGet<scripting::ScriptBox>(en);
            b && b->count == 1 && b->slots[0].scriptGuid == 4242 &&
            std::string_view(b->slots[0].className) == "OldBehaviour")
            legacyOk = true;
    });
    Expect(legacyOk, "legacy singular script migrated to one slot");

    // ---- 旧单数 .prefab 双读（LoadEntityTree 不走迁移链，靠 ReadEntity 兼容）----
    const std::string prefab =
        "{\"schemaVersion\":1,\"name\":\"prefab\",\"entities\":["
        "{\"components\":{},\"script\":{\"guid\":7,\"class\":\"PBehaviour\"}}]}";
    Scene& d5 = w.CreateScene("d5");
    Entity root = SceneArchive::LoadEntityTree(d5, prefab);
    const scripting::ScriptBox* pb = d5.TryGet<scripting::ScriptBox>(root);
    Expect(pb && pb->count == 1 && std::string_view(pb->slots[0].className) == "PBehaviour",
           "legacy singular prefab dual-read");

    // ---- 同名重复项清洗（保序留首见）——同类型唯一不变量的加载侧防线 ----
    const std::string dup = "{\"schemaVersion\":2,\"name\":\"dup\",\"entities\":["
                            "{\"components\":{},\"scripts\":[{\"guid\":1,\"class\":\"A\"},"
                            "{\"guid\":2,\"class\":\"B\"},{\"guid\":3,\"class\":\"A\"}]}]}";
    World w6;
    Scene& d6 = w6.CreateScene("d6");
    Expect(SceneArchive::Load(d6, dup), "dup scene loads");
    bool dedupOk = false;
    d6.Each([&](Entity en) {
        if (auto* b = d6.TryGet<scripting::ScriptBox>(en); b) {
            dedupOk = b->count == 2 && std::string_view(b->slots[0].className) == "A" &&
                      b->slots[0].scriptGuid == 1 && // 首见保留（第二条 A 被清洗）
                      std::string_view(b->slots[1].className) == "B";
        }
    });
    Expect(dedupOk, "duplicate className deduped (first wins)");
}
#endif // LEMON_EDITOR_CORE

// ---- M6a 批⓪ T2：sprite 引用 GUID 化（存量回填 / id 漂移解析 / 悬空 / 程序化页）----
// 链路主角 = EditorContext::ResolveSpriteRefs（随 OpenScene 乘）。id 漂移用
// 「删 manifest + 字典序插队资产 + 新 ctx 重开项目」模拟跨进程重排（.meta 只带
// guid、guid 随文件走——T5 --smoke-guid 将在编辑器全链复证同一命题）。

#ifdef LEMON_EDITOR_CORE
void TestSpriteGuidResolve() {
    namespace fs = std::filesystem;
    using lemon::editor::AssetEntry;
    using lemon::editor::EditorContext;
    using namespace lemon::ecs;

    const fs::path root = fs::temp_directory_path() /
                          ("lemon-test-spriteguid-" + std::to_string(lemon::CurrentProcessId()));
    std::error_code ec;
    fs::remove_all(root, ec);

    EditorContext ctx;
    Expect(ctx.Assets().OpenProject(root.string(), /*spriteIdBase=*/100), "ctx open project");
    fs::create_directories(root / "Assets", ec);
    {
        std::ofstream f(root / "Assets" / "coin.png", std::ios::binary);
        f << "png-C";
    }
    {
        std::ofstream f(root / "Assets" / "coin.png.meta", std::ios::trunc);
        f << "{\"guid\":\"1122334455667788\",\"type\":\"sprite\"}";
    }
    {
        std::ofstream f(root / "Assets" / "hero.png", std::ios::binary);
        f << "png-H";
    }
    ctx.Assets().Rescan();
    const AssetEntry* coin = ctx.Assets().FindByPath("Assets/coin.png");
    const AssetEntry* hero = ctx.Assets().FindByPath("Assets/hero.png");
    Expect(coin && hero && coin->spriteId == 100 && hero->spriteId == 101,
           "ids allocated in path order");
    const uint64_t coinGuid = coin->guid;
    Expect(coinGuid == 0x1122334455667788ull, "preset meta guid honored");
    // 按 spriteId 找实体的 SpriteRenderer（多实体场景断言用）
    auto findSr = [](Scene& s, uint32_t id) {
        const SpriteRenderer* out = nullptr;
        s.Each([&](Entity e) {
            if (const SpriteRenderer* p = s.TryGet<SpriteRenderer>(e); p && p->spriteId == id)
                out = p;
        });
        return out;
    };

    // ① 存量回填：v2 档只写 spriteId（等价批⓪ 前全部存量档）→ 打开即回填 + 标
    //    dirty；程序化页号（< 基号）无 guid 语义，保持 0 不回填
    const fs::path sc = root / "Scenes" / "b.scene";
    fs::create_directories(sc.parent_path(), ec);
    {
        std::ofstream f(sc, std::ios::trunc);
        f << "{\"schemaVersion\":2,\"name\":\"b\",\"entities\":["
             "{\"components\":{\"SpriteRenderer\":{\"spriteId\":100,\"colorRGBA\":"
             "4294967295,\"sortOrder\":0,\"sortingLayer\":0,\"flags\":4}},"
             "\"scripts\":[]},"
             "{\"components\":{\"SpriteRenderer\":{\"spriteId\":4,\"colorRGBA\":"
             "4294967295,\"sortOrder\":0,\"sortingLayer\":0,\"flags\":4}},"
             "\"scripts\":[]}]}";
    }
    Expect(ctx.OpenScene(sc.string()), "legacy-id scene opens");
    const SpriteRenderer* sr = findSr(ctx.EditScene(), 100);
    Expect(sr && sr->spriteGuid == coinGuid, "legacy spriteId backfilled to guid");
    const SpriteRenderer* srProcedural = findSr(ctx.EditScene(), 4);
    Expect(srProcedural && srProcedural->spriteGuid == 0, "procedural page id not backfilled");
    Expect(ctx.dirty, "backfill marks dirty (save upgrades the file)");

    // ② 保存 → 跨进程 id 重排（删 manifest + aaa.png 字典序插队 + 新 ctx 重开）
    //    → coin 100→101；重开档 guid 不变、spriteId 归一到新号、不再回填
    Expect(ctx.SaveScene(), "scene saved with guid");
    {
        std::ifstream f(sc, std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(f)),
                               std::istreambuf_iterator<char>());
        Expect(text.find("spriteGuid") != std::string::npos &&
                   text.find(std::to_string(coinGuid)) != std::string::npos,
               "spriteGuid serialized (decimal)");
    }
    fs::remove(root / ".lemon" / "manifest.json", ec);
    {
        std::ofstream f(root / "Assets" / "aaa.png", std::ios::binary);
        f << "png-A";
    }
    EditorContext ctx2; // 新 ctx = 模拟重开进程（DB 空表、无 manifest 记账）
    Expect(ctx2.Assets().OpenProject(root.string(), 100), "reopen project (manifest gone)");
    const AssetEntry* coin2 = ctx2.Assets().FindByPath("Assets/coin.png");
    Expect(coin2 && coin2->spriteId == 101 && coin2->guid == coinGuid,
           "id drift as designed (aaa takes 100, guid rides .meta)");
    Expect(ctx2.OpenScene(sc.string()), "reopen saved scene");
    const SpriteRenderer* sr2 = findSr(ctx2.EditScene(), 101);
    Expect(sr2 && sr2->spriteGuid == coinGuid,
           "guid resolves to fresh id (rename/move/manifest-loss proof)");
    Expect(!ctx2.dirty, "guid-bearing scene opens clean (backfill is one-shot)");

    // ③ 悬空 guid：查无 → spriteId 保留旧号（不静默清零）、场景照常可用
    const fs::path sc3 = root / "Scenes" / "d.scene";
    {
        std::ofstream f(sc3, std::ios::trunc);
        f << "{\"schemaVersion\":2,\"name\":\"d\",\"entities\":["
             "{\"components\":{\"SpriteRenderer\":{\"spriteId\":101,\"colorRGBA\":"
             "4294967295,\"sortOrder\":0,\"sortingLayer\":0,\"flags\":4,"
             "\"spriteGuid\":999}},\"scripts\":[]}]}";
    }
    Expect(ctx2.OpenScene(sc3.string()), "dangling-guid scene opens");
    const SpriteRenderer* sr3 = findSr(ctx2.EditScene(), 101);
    Expect(sr3 && sr3->spriteGuid == 999, "dangling guid keeps legacy id rendering");

    fs::remove_all(root, ec);
}
#endif // LEMON_EDITOR_CORE

// ---- M4.4-d：EditorContext Prefab 操作端到端（导出/实例化/Break/Apply/Revert）----

#ifdef LEMON_EDITOR_CORE
void TestEditorContextPrefabOps() {
    namespace fs = std::filesystem;
    using namespace lemon::ecs;
    using lemon::editor::AssetType;
    using lemon::editor::EditorContext;

    const fs::path root = fs::temp_directory_path() /
                          ("lemon-test-prefab-" + std::to_string(lemon::CurrentProcessId()));
    std::error_code ec;
    fs::remove_all(root, ec);

    EditorContext ctx;
    Expect(ctx.Assets().OpenProject(root.string(), 100), "ctx open project");

    // 源实体：父 + 子（组件各一）
    Entity mob = ctx.CreateSpriteEntity("Mob", 3);
    ctx.EditScene().Get<Transform2D>(mob).pos = {100, 100};
    Entity hat = ctx.CreateSpriteEntity("Hat", 5);
    SceneSetParent(ctx.EditScene(), hat, mob);
    ctx.EditScene().Get<Transform2D>(hat).pos = {0, -20};

    const uint64_t pguid = ctx.MakePrefabFrom(mob);
    Expect(pguid != 0, "prefab exported");
    const auto* entry = ctx.Assets().FindByGuid(pguid);
    Expect(entry && entry->type == AssetType::Prefab && !entry->missing, "prefab in db");
    Expect(fs::exists(root / "Prefabs" / "Mob.prefab", ec),
           "prefab file on disk (root-level Prefabs/, 06 §1)");
    Expect(ctx.EditScene().Get<Meta>(mob).prefabId == pguid, "source linked back");

    // 实例化：新 guid 集 + prefabId 回链 + 位置覆盖
    const uint32_t before = ctx.EditScene().AliveCount();
    Entity inst = ctx.InstantiatePrefabAsset(pguid, {7, 9});
    Expect(!inst.IsNull() && ctx.EditScene().AliveCount() == before + 2, "instance tree created");
    Expect(ctx.EditScene().Get<Meta>(inst).prefabId == pguid, "instance linked");
    Expect(ctx.EditScene().Get<Meta>(inst).guid != ctx.EditScene().Get<Meta>(mob).guid,
           "instance has fresh guid");
    Expect(ctx.EditScene().Get<Transform2D>(inst).pos == Vec2(7, 9), "instance pos overridden");
    Expect(ctx.EditScene().Has<SpriteRenderer>(inst), "instance components copied");

    // Apply：实例改动写回源；Revert：新实例回到源态
    ctx.EditScene().Get<Transform2D>(inst).pos = {500, 250};
    ctx.EditScene().Get<SpriteRenderer>(inst).colorRGBA = 0x11223344u;
    Expect(ctx.ApplyPrefabInstance(inst), "apply writes back");
    // Break：断链（Apply 之后）
    ctx.BreakPrefabInstance(inst);
    Expect(ctx.EditScene().Get<Meta>(inst).prefabId == 0, "break clears link");
    // Revert 一个仍链接着的实例（重新实例化一个）
    Entity inst2 = ctx.InstantiatePrefabAsset(pguid, {0, 0});
    const uint64_t keepGuid = ctx.EditScene().Get<Meta>(inst2).guid;
    ctx.EditScene().Get<Transform2D>(inst2).pos = {999, 999}; // 偏离源
    Expect(ctx.RevertPrefabInstance(inst2), "revert ok");
    Entity reverted = ctx.Primary(); // Revert 选中重建后的根
    Expect(!reverted.IsNull() && ctx.EditScene().Get<Meta>(reverted).guid == keepGuid,
           "revert keeps instance guid");
    Expect(ctx.EditScene().Get<Transform2D>(reverted).pos == Vec2(500, 250),
           "revert restores applied source state");
    Expect(ctx.EditScene().Get<SpriteRenderer>(reverted).colorRGBA == 0x11223344u,
           "revert restores applied color");

    fs::remove_all(root, ec);
}
#endif // LEMON_EDITOR_CORE

// ---- M5 清障②：Play 世界 SpawnFn 桥（Spawner.prefabId 低 32 位 → prefab 实例化）----

#ifdef LEMON_EDITOR_CORE
void TestPlaySpawnPrefab() {
    namespace fs = std::filesystem;
    using namespace lemon::ecs;
    using lemon::editor::AssetType;
    using lemon::editor::EditorContext;

    const fs::path root = fs::temp_directory_path() /
                          ("lemon-test-playspawn-" + std::to_string(lemon::CurrentProcessId()));
    std::error_code ec;
    fs::remove_all(root, ec);

    EditorContext ctx;
    Expect(ctx.Assets().OpenProject(root.string(), 100), "ctx open project");

    // Mob prefab：父 + 子（同 TestEditorContextPrefabOps 手法；源保留在编辑场景）
    Entity mob = ctx.CreateSpriteEntity("Mob", 3);
    Entity hat = ctx.CreateSpriteEntity("Hat", 5);
    SceneSetParent(ctx.EditScene(), hat, mob);
    const uint64_t pguid = ctx.MakePrefabFrom(mob);
    Expect(pguid != 0, "prefab exported");

    // Spawner 实体（prefabId = GUID 低 32 位——M5 映射约定）
    Entity spawner = ctx.CreateEntity("Spawner");
    Spawner& sp = ctx.EditScene().Emplace<Spawner>(spawner);
    sp.prefabId = (uint32_t)pguid;
    sp.interval = 0.05f;
    sp.burst = 2;
    sp.spawnTeam = 1;
    sp.cooldown = 0.0f;
    const uint32_t editAlive = ctx.EditScene().AliveCount(); // Mob+Hat+Spawner = 3
    const uint64_t mobGuid =
        ctx.EditScene().Get<Meta>(mob).guid; // ExitPlay 后句柄失效，按 guid 重找

    Expect(ctx.EnterPlay(), "enter play");
    Expect(ctx.Playing() && ctx.ActiveWorld().GetSpawnFn(), "play spawn fn registered");
    const uint32_t playAlive0 = ctx.ActiveScene().AliveCount();
    Expect(playAlive0 == editAlive, "play world = edit snapshot (3 entities)");

    // 桥单测：直接调工厂（不走 SpawnSystem）
    {
        const World::SpawnFn& spawn = ctx.ActiveWorld().GetSpawnFn();
        Entity e = spawn(ctx.ActiveScene(), (uint32_t)pguid, {42, -7}, 5u);
        Expect(!e.IsNull(), "spawn factory instantiates");
        Expect(ctx.ActiveScene().Get<Meta>(e).prefabId == pguid, "spawn links prefab guid");
        Expect(ctx.ActiveScene().Get<Meta>(e).team == 5u, "spawn team overrides source");
        Expect(ctx.ActiveScene().Get<Transform2D>(e).pos == Vec2(42, -7), "spawn pos");
        // 无效 id：0 与未知低 32 位 → Null 不崩（Spawner 的 e.IsNull() break 语义）
        Expect(spawn(ctx.ActiveScene(), 0, {0, 0}, 1u).IsNull(), "spawn id 0 = null");
        Expect(spawn(ctx.ActiveScene(), 0xDEADBEEFu, {0, 0}, 1u).IsNull(),
               "spawn unknown id = null (no crash)");
    }

    // 系统集成：TickPlay 若干帧 → SpawnSystem 经工厂实际刷怪（树 = 2 实体/只）
    for (int i = 0; i < 12; i++) ctx.TickPlay(1.0f / 60.0f);
    uint32_t spawned = 0;
    ctx.ActiveScene().Each([&](Entity e) {
        if (ctx.ActiveScene().Get<Meta>(e).prefabId == pguid &&
            ctx.ActiveScene().Get<Meta>(e).guid != ctx.EditScene().Get<Meta>(mob).guid)
            ++spawned;
    });
    Expect(spawned >= 4, "Spawner ticking via factory (>= 2 bursts, tree roots)");
    Expect(ctx.ActiveScene().AliveCount() > playAlive0, "play alive grows");

    // Stop：编辑场景零状态泄漏（快照重建）。实体全部重建 = 进 Play 前的句柄
    // （含版本位）已失效——按 guid 重找再校验（Debug 档 EnTT 会断言拒绝死句柄）
    Expect(ctx.ExitPlay(), "exit play");
    Expect(ctx.EditScene().AliveCount() == editAlive, "edit scene restored");
    Entity mobRestored = Entity::Null();
    ctx.EditScene().Each([&](Entity e) {
        if (ctx.EditScene().Get<Meta>(e).guid == mobGuid) mobRestored = e;
    });
    bool editLinked =
        !mobRestored.IsNull() && ctx.EditScene().Get<Meta>(mobRestored).prefabId == pguid;
    Expect(editLinked, "edit scene prefab link intact");

    fs::remove_all(root, ec);
}
#endif // LEMON_EDITOR_CORE

// ---- M4.8-b 回归：RecordRecentScene 自别名安全 + 读档洗脏档 ----
// 2026-09-22 崩溃案：File→最近场景菜单把 recentScenes_ 元素引用直传
// MenuOpenRecentScene→OpenScene→RecordRecentScene，后者 erase/insert 同一 vector
// = UAF（段错误间歇发作；侥幸不崩时把 ""/重复条目写进 recent-scenes.json）。

#ifdef LEMON_EDITOR_CORE
void TestRecentScenesAliasSafety() {
    namespace fs = std::filesystem;
    using lemon::editor::EditorContext;

    const fs::path root = fs::temp_directory_path() /
                          ("lemon-test-recent-" + std::to_string(lemon::CurrentProcessId()));
    std::error_code ec;
    fs::remove_all(root, ec);

    EditorContext ctx;
    Expect(ctx.Assets().OpenProject(root.string(), 100), "ctx open project");

    const std::string a = (root / "Scenes" / "a.scene").string();
    const std::string b = (root / "Scenes" / "b.scene").string();
    ctx.RecordRecentScene(a);
    ctx.RecordRecentScene(b);
    Expect(ctx.RecentScenes().size() == 2 && ctx.RecentScenes().front() == b,
           "two entries, b on top");

    // 复现菜单点击：传 vector 元素自身的引用（此前 = UAF 案发现场）
    ctx.RecordRecentScene(ctx.RecentScenes().back()); // 末位别名
    Expect(ctx.RecentScenes().size() == 2 && ctx.RecentScenes().front() == a,
           "alias of back(): moves to top, no dup");
    ctx.RecordRecentScene(ctx.RecentScenes().front()); // 首位别名（曾确定性注入 ""）
    Expect(ctx.RecentScenes().size() == 2 && !ctx.RecentScenes().front().empty() &&
               ctx.RecentScenes().front() == a,
           "alias of front(): entry intact, no empty injected");

    // 读档洗脏档：预写含空串 + 重复条目的档 → 过滤空串、保序去重（首见留）。
    // Windows 绝对路径的反斜杠直接拼进 JSON 是非法转义（引擎侧会整档判坏），
    // 用 generic_string 正斜杠拼写；CanonicalPath 会折叠回规范形参与比较
    fs::create_directories(root / ".lemon", ec);
    {
        std::ofstream f(root / ".lemon" / "recent-scenes.json", std::ios::binary | std::ios::trunc);
        f << "{\"scenes\":[\"" << fs::path(a).generic_string() << "\", \"\", \"Scenes/b.scene\", \""
          << fs::path(a).generic_string() << "\"]}\n";
    }
    ctx.LoadRecentScenes();
    // CanonicalPath 落地后（2026-09-24）条目一律为规范形：期望值两侧同归一化
    std::error_code cec;
    const std::string aCanon = fs::weakly_canonical(fs::path(a), cec).string();
    const std::string bCanon = fs::weakly_canonical(fs::path("Scenes/b.scene"), cec).string();
    Expect(ctx.RecentScenes().size() == 2, "dirty file cleaned: empty + dup dropped");
    Expect(ctx.RecentScenes()[0] == aCanon && ctx.RecentScenes()[1] == bCanon,
           "order preserved, first occurrence wins (canonical forms)");

    fs::remove_all(root, ec);
}
#endif // LEMON_EDITOR_CORE

// ---- M4.5-a：项目向导（blank 模板 06 §1 布局 + 零配置脚本工程）----

#ifdef LEMON_EDITOR_CORE
void TestProjectWizard() {
    namespace fs = std::filesystem;
    using lemon::editor::ProjectDesc;
    using lemon::editor::ProjectWizard;

    const fs::path parent = fs::temp_directory_path() /
                            ("lemon-test-wizard-" + std::to_string(lemon::CurrentProcessId()));
    std::error_code ec;
    fs::remove_all(parent, ec);

    ProjectDesc d;
    d.parentDir = parent.string();
    d.name = "MyGame";
    d.sdkDir = "/nonexistent-sdk"; // 布局测试不解码 PNG/不编译——sdkDir 只进 HintPath
    d.engineVersion = "0.4.0-m4";
    uint64_t spawnGuid = 0;
    const std::string root = ProjectWizard::Create(d, &spawnGuid);
    Expect(!root.empty(), "wizard created project");
    Expect(spawnGuid != 0, "spawn asset guid returned");

    // 06 §1 布局全项（2026-10-14 布局归一 3d021e0：顶层 Game/ 并入 Assets/Scripts/
    //——本断言当时未随迁，存量红至 M8 批⑨ 顺手修齐；清单对齐 ProjectWizard 骨架）
    for (const char* dir : {"Assets", "Assets/anims", "Assets/sprites", "Assets/Scripts",
                            "Scenes", "Prefabs", "Data", "Builds"}) {
        const bool ok = fs::is_directory(fs::path(root) / dir, ec);
        Expect(ok, ok ? "wizard dir" : (std::string("wizard dir missing: ") + dir).c_str());
    }
    // project.lemon：名称/版本锚点可解析
    {
        std::ifstream f(fs::path(root) / "project.lemon");
        std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        Expect(text.find("\"MyGame\"") != std::string::npos, "project.lemon carries name");
        Expect(text.find("0.4.0-m4") != std::string::npos, "project.lemon anchors engineVersion");
        // M13 批③（ADR-028 D8）：blank 项目从第一天带默认设计分辨率 1280×720 keep
        const lemon::assets::ProjectFile pf = lemon::assets::ParseProjectFile(text);
        Expect(pf.ok, "blank project.lemon parses via ParseProjectFile");
        Expect(pf.viewport.hasViewport && pf.viewport.width == 1280 &&
                   pf.viewport.height == 720 &&
                   pf.viewport.stretch == lemon::renderer::StretchMode::Keep,
               "blank project.lemon carries default viewport 1280x720 keep");
    }
    // 种子资产 + 固定 guid .meta；脚本引用同 guid（零代码刷怪链）
    {
        std::ifstream m(fs::path(root) / "Assets" / "spawn.png.meta");
        std::string meta((std::istreambuf_iterator<char>(m)), std::istreambuf_iterator<char>());
        Expect(meta.find(lemon::editor::AssetDatabase::GuidToHex(spawnGuid)) != std::string::npos,
               "spawn meta carries returned guid");
        std::ifstream cs(fs::path(root) / "Assets" / "Scripts" / "SpawnerBehaviour.cs");
        std::string src((std::istreambuf_iterator<char>(cs)), std::istreambuf_iterator<char>());
        Expect(src.find(lemon::editor::AssetDatabase::GuidToHex(spawnGuid)) != std::string::npos,
               "SpawnerBehaviour.cs references spawn guid");
        Expect(src.find("OnHotReloadOut") != std::string::npos,
               "template ships StateBag migration pattern");
    }
    // csproj：HintPath 指向 sdkDir；Main.scene 可被 SceneArchive 解码
    {
        std::ifstream f(fs::path(root) / "Assets" / "Scripts" / "MyGame.csproj");
        std::string cs((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        Expect(cs.find("/nonexistent-sdk/Lemon.SDK.dll") != std::string::npos,
               "csproj HintPath points at sdkDir");
        std::ifstream sf(fs::path(root) / "Scenes" / "Main.scene");
        std::string scene((std::istreambuf_iterator<char>(sf)), std::istreambuf_iterator<char>());
        lemon::ecs::Scene probe("probe");
        Expect(lemon::ecs::SceneArchive::Load(probe, scene), "Main.scene parses via SceneArchive");
        Expect(probe.AliveCount() == 0, "Main.scene starts empty");
    }
    // 重复创建同名 = 拒绝（不覆盖用户目录）
    Expect(ProjectWizard::Create(d).empty(), "wizard refuses existing directory");

    fs::remove_all(parent, ec);
}

// M13 批③（ADR-028 D8）：模板复制分支携带 viewport（与 entryScene 同列）。
// 夹具 = 临时最小模板（Assets/ 目录 + project.lemon），Create 后新档解析同值。
void TestProjectWizardViewportCarry() {
    namespace fs = std::filesystem;
    using lemon::editor::ProjectDesc;
    using lemon::editor::ProjectWizard;

    const fs::path parent =
        fs::temp_directory_path() /
        ("lemon-test-wizard-vp-" + std::to_string(lemon::CurrentProcessId()));
    std::error_code ec;
    fs::remove_all(parent, ec);
    const fs::path tpl = parent / "tpl";
    fs::create_directories(tpl / "Assets", ec);
    {
        std::ofstream f(tpl / "project.lemon", std::ios::trunc);
        f << "{\n  \"schemaVersion\": 1,\n  \"name\": \"tpl\",\n"
             "  \"engineVersion\": \"0.0.0\",\n  \"guid\": \"tpl-placeholder\",\n"
             "  \"entryScene\": \"Scenes/Entry.scene\",\n"
             "  \"viewport\": { \"width\": 960, \"height\": 600, \"stretch\": \"expand\" }\n}\n";
    }
    ProjectDesc d;
    d.parentDir = parent.string();
    d.name = "Carried";
    d.engineVersion = "0.6.0-m13";
    d.templateName = "tpl";
    d.templateDir = tpl.string();
    const std::string root = ProjectWizard::Create(d);
    Expect(!root.empty(), "template copy created project");
    if (!root.empty()) {
        std::ifstream f(fs::path(root) / "project.lemon");
        std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        const lemon::assets::ProjectFile pf = lemon::assets::ParseProjectFile(text);
        Expect(pf.viewport.hasViewport && pf.viewport.width == 960 &&
                   pf.viewport.height == 600 &&
                   pf.viewport.stretch == lemon::renderer::StretchMode::Expand,
               "template viewport carried (960x600 expand)");
        Expect(pf.entryScene == "Scenes/Entry.scene", "template entryScene still carried");
    }
    fs::remove_all(parent, ec);
}
#endif // LEMON_EDITOR_CORE

// ---- M4.6-b：日常编辑效率件（编译错误解析 / 新建脚本模板）----

#ifdef LEMON_EDITOR_CORE
void TestEditorUsability() {
    namespace fs = std::filesystem;
    using lemon::editor::ProjectDesc;
    using lemon::editor::ProjectWizard;

    // ExtractCompileErrors：dotnet/MSBuild 错误行提取（file(l,c): error CSxxxx 去 csproj 尾巴）
    {
        const std::string out =
            "Microsoft (R) Build Engine version 17.x\n"
            "  Determining projects to restore...\n"
            "/tmp/proj/Game/SpawnerBehaviour.cs(13,31): error CS1002: ; expected "
            "[/tmp/proj/Game/MyGame.csproj]\n"
            "/tmp/proj/Game/GameMain.cs(5,1): error CS0116: A namespace cannot directly "
            "contain members [/tmp/proj/Game/MyGame.csproj]\n"
            "    2 Warning(s)\n    2 Error(s)\n";
        const std::vector<std::string> errs = ProjectWizard::ExtractCompileErrors(out);
        Expect(errs.size() == 2, "extract exactly error CS lines");
        if (errs.size() == 2) {
            Expect(errs[0].find("SpawnerBehaviour.cs(13,31): error CS1002: ; expected") !=
                           std::string::npos &&
                       errs[0].find(".csproj]") == std::string::npos,
                   "error line keeps file(line,col), drops csproj tail");
            Expect(errs[1].find("error CS0116") != std::string::npos, "second error extracted");
        }
        Expect(ProjectWizard::ExtractCompileErrors("no errors here\n").empty(),
               "clean output yields nothing");
        // 告警行（warning CS）不算错误
        Expect(ProjectWizard::ExtractCompileErrors("A.cs(1,1): warning CS0219: var unused "
                                                   "[x.csproj]\n")
                   .empty(),
               "warnings are not errors");
    }

    // 批⑭ #34：编译命令拼串元字符防线（BuildDotnetCommand 单源）——项目名白名单
    // 之外，父目录/派生路径的 `"`/`$`/反引号原可击穿 popen 双引号 = 命令注入
    {
#if !defined(_MSC_VER)
        // POSIX：sh 双引号内 \ " $ ` 四件反斜杠转义——$(…) 注入失效、引号不截断
        const std::string cmd = ProjectWizard::BuildDotnetCommand(
            R"(/tmp/a$b"c`d\e/Game.csproj)", R"(/tmp/o"ut)");
        Expect(cmd == R"(dotnet build "/tmp/a\$b\"c\`d\\e/Game.csproj" -c Release)"
                       R"( --nologo -v q -o "/tmp/o\"ut" 2>&1)",
               "posix command escapes \\ \" $ ` inside double quotes");
        // 命令替换注入形态：$ 被转义后 shell 不再展开
        const std::string inj =
            ProjectWizard::BuildDotnetCommand(R"(/tmp/$(touch /tmp/pwned)/x.csproj)", "/tmp/o");
        Expect(inj.find(R"(\$()") != std::string::npos, "command substitution defused");
#else
        // Windows（cmd /c 无字符级转义口）：含 " / % 的路径拒收（返回空 = 拒）
        Expect(ProjectWizard::BuildDotnetCommand(R"(/tmp/a"b/x.csproj)", "/tmp/o").empty(),
               "windows command rejects double quote in path");
        Expect(ProjectWizard::BuildDotnetCommand("/tmp/a%b/x.csproj", "/tmp/o").empty(),
               "windows command rejects percent in path");
#endif
        // 两平台同款：换行路径一律拒
        Expect(ProjectWizard::BuildDotnetCommand("/tmp/a\nb/x.csproj", "/tmp/o").empty(),
               "newline path rejected");
        Expect(ProjectWizard::BuildDotnetCommand("/tmp/ok.csproj", "/tmp/o").size() > 10,
               "clean path still builds command");
    }

    // AddBehaviourScript：模板落盘 + GameMain 注册锚点插入 + 非法名/重名拒绝
    const fs::path parent = fs::temp_directory_path() /
                            ("lemon-test-newscript-" + std::to_string(lemon::CurrentProcessId()));
    std::error_code ec;
    fs::remove_all(parent, ec);
    ProjectDesc d;
    d.parentDir = parent.string();
    d.name = "ScriptGame";
    d.sdkDir = "/nonexistent-sdk";
    d.engineVersion = "0.4.0-m4";
    const std::string root = ProjectWizard::Create(d);
    const std::string gameDir = root + "/Assets/Scripts"; // 2026-10-14 布局归一（原 /Game）
    Expect(!root.empty(), "wizard project for new-script test");

    Expect(ProjectWizard::AddBehaviourScript(gameDir, "ProbeBehaviour"), "script created");
    {
        std::ifstream f(fs::path(gameDir) / "ProbeBehaviour.cs");
        std::string src((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        Expect(src.find("public sealed class ProbeBehaviour : LemonBehaviour") != std::string::npos,
               "template declares class");
        Expect(src.find("protected override void Update()") != std::string::npos,
               "template has Update override");
        std::ifstream m(fs::path(gameDir) / "GameMain.cs");
        std::string main((std::istreambuf_iterator<char>(m)), std::istreambuf_iterator<char>());
        const size_t reg = main.find("Lemon.Behaviours.Register<ProbeBehaviour>();");
        const size_t anchor = main.find("Lemon.Behaviours.Register<InputMoverBehaviour>();");
        // review 2026-11-02 F14：尾插（typeId = 注册序契约——前插会平移既有 typeId）
        Expect(reg != std::string::npos && anchor != std::string::npos && anchor < reg,
               "register line appended after existing anchors (tail insert)");
    }
    // F14：短名查重（knownTypeNames 命中 = 拒建——菜单旧通道曾缺此判）
    Expect(!ProjectWizard::AddBehaviourScript(gameDir, "OtherScript",
                                              {"InputMoverBehaviour", "OtherScript"}),
           "known short-name collision refused");
    Expect(!ProjectWizard::AddBehaviourScript(gameDir, "ProbeBehaviour"),
           "duplicate class refused");
    Expect(!ProjectWizard::AddBehaviourScript(gameDir, "9BadName"), "digit-start refused");
    Expect(!ProjectWizard::AddBehaviourScript(gameDir, "Bad/Name"), "path-separator refused");
    Expect(!ProjectWizard::AddBehaviourScript(gameDir, ""), "empty name refused");

    fs::remove_all(parent, ec);
}
#endif // LEMON_EDITOR_CORE

// ---- M4.5-b：自动备份/崩溃恢复（§3.8 全链：快照→检出→恢复→落盘清）----

#ifdef LEMON_EDITOR_CORE
void TestAutosaveRecovery() {
    namespace fs = std::filesystem;
    using lemon::editor::EditorContext;

    const fs::path root = fs::temp_directory_path() /
                          ("lemon-test-autosave-" + std::to_string(lemon::CurrentProcessId()));
    std::error_code ec;
    fs::remove_all(root, ec);

    EditorContext ctx;
    Expect(ctx.Assets().OpenProject(root.string(), 100), "ctx open project");
    fs::create_directories(root / "Scenes", ec);
    const std::string scenePath = (root / "Scenes" / "A.scene").string();
    ctx.CreateSpriteEntity("Hero", 3);
    Expect(ctx.SaveScene(scenePath), "scene saved");
    Expect(ctx.DetectAutosaveRecovery().empty(), "no recovery right after clean save");

    // 编辑 → dirty → 立即快照 → 检出（mtime 新于盘档）
    ctx.CreateSpriteEntity("Mob", 5);
    Expect(ctx.dirty, "edit marks dirty");
    Expect(ctx.AutoSaveNow(), "autosave snapshot written");
    const std::string rec = ctx.DetectAutosaveRecovery();
    Expect(!rec.empty(), "recovery detected (autosave newer)");
    Expect(rec.find("autosave") != std::string::npos, "recovery path under .lemon/autosave/");

    // 崩溃模拟：新上下文重开同场景 → 检出 → 恢复（保持 dirty、实体含 Mob）
    {
        EditorContext ctx2;
        ctx2.Assets().OpenProject(root.string(), 100);
        Expect(ctx2.OpenScene(scenePath), "reopen scene (clean copy, Hero only)");
        const std::string rec2 = ctx2.DetectAutosaveRecovery();
        Expect(!rec2.empty(), "fresh context still detects recovery");
        Expect(ctx2.OpenSceneRecovery(rec2), "recovery loads autosave content");
        Expect(ctx2.dirty, "recovery keeps dirty (user decides)");
        // 符号链接鲁棒口径（2026-09-24 CanonicalPath 落地后 ScenePath 为规范形：
        // macOS /var → /private/var）——两侧都归一化再比，恢复"不改路径"语义不变
        std::error_code cec1, cec2;
        Expect(fs::weakly_canonical(fs::path(ctx2.ScenePath()), cec1) ==
                   fs::weakly_canonical(fs::path(scenePath), cec2),
               "recovery keeps original scene path");
        bool sawMob = false;
        ctx2.EditScene().Each([&](lemon::ecs::Entity e) {
            const auto* m = ctx2.EditScene().TryGet<lemon::ecs::Meta>(e);
            sawMob |= m && std::string(m->tag) == "Mob";
        });
        Expect(sawMob, "recovered scene contains autosaved entity");
        // 落盘 → autosave 清除 → 不再检出
        Expect(ctx2.SaveScene(), "save after recovery");
        Expect(ctx2.DetectAutosaveRecovery().empty(), "save clears autosave (no stale prompt)");
    }

    // 节拍门：未到 interval 不写；Play 中不写（§3.8）
    {
        // 批⑮ #96：原 `Expect(... || true, "baseline")` 恒真死断言（虚增 checks）
        // → 换阴性对照：到点前 autosave 文件不存在（2011 行只覆盖「到点后写」阳性侧）
        ctx.dirty = true; // dirty 态喂进去，未到 interval 仍不得写
        ctx.TickAutosave(1.0); // 未到 300s：即便 dirty 也不写
        ctx.TickAutosave(299.0);
        const fs::path asEarly = fs::path(ctx.Assets().ProjectRoot()) / ".lemon/autosave" / "A.scene";
        Expect(!fs::exists(asEarly, ec), "autosave NOT written before interval (negative side)");
        ctx.TickAutosave(301.0); // 到点：dirty 且非 Play → 写
        const fs::path as = fs::path(ctx.Assets().ProjectRoot()) / ".lemon/autosave" / "A.scene";
        Expect(fs::exists(as, ec), "autosave written at interval tick");
    }

    fs::remove_all(root, ec);
}
#endif // LEMON_EDITOR_CORE

} // namespace

// ---- M8.5 批③：脚本字段轨 Undo（袋 JSON 前后快照；比结构轨轻——不存整场景）----
#ifdef LEMON_EDITOR_CORE
namespace {

/// 笔刷夹具：manual = 0 地/1 墙(solid)/2 空瓦(solid)；autotile = 47 变体 + 47 空瓦
TilemapData MakeBrushMap(uint32_t w, uint32_t h, bool autotile) {
    TilemapData tm;
    tm.w = w;
    tm.h = h;
    tm.cell = 32;
    TilemapLayer layer;
    layer.id = 1;
    layer.name = "Ground";
    layer.order = -32768;
    layer.collision = true;
    layer.enabled = true;
    layer.resolved = true;
    layer.tiles.assign((size_t)w * h, autotile ? 47u : 0u);
    tm.layers.push_back(std::move(layer));
    tm.walkable.assign((size_t)w * h, autotile ? 0 : 1);
    tm.collisionActive = true;
    tm.chunksX = (w + kTilemapChunk - 1) / kTilemapChunk;
    tm.chunksY = (h + kTilemapChunk - 1) / kTilemapChunk;
    tm.resolveEpoch = 1;
    TilemapLayer& l = tm.layers.front();
    l.chunkEpoch.assign((size_t)tm.chunksX * tm.chunksY, 1);
    if (autotile) {
        l.tileGroups.assign(48, 1);
        l.tileSolid.assign(48, 0);
        l.tileGroups[47] = 0;
        l.tileSolid[47] = 1;
        l.hasAutotile = true;
        l.autotileGroup = 1;
        std::vector<uint32_t> identity(lemon::ecs::kAutotileVariantCount);
        for (size_t i = 0; i < identity.size(); ++i) identity[i] = (uint32_t)i;
        l.maskToTile = lemon::ecs::BuildAutotileTable(identity);
        l.emptyTile = 47;
    } else {
        l.tileGroups = {0, 0, 0};
        l.tileSolid = {0, 1, 1};
        l.emptyTile = 2;
    }
    return tm;
}

/// M12 批③：单层夹具首层（笔刷 API 显式带层）
TilemapLayer& TL(TilemapData& m) { return m.layers.front(); }
const TilemapLayer& TL(const TilemapData& m) { return m.layers.front(); }


} // namespace

// 滚轮缩放纯逻辑回放（2026-11-23 四轮量纲返工）：真实滚动手势的像素流按帧回放，
// 对照 Defold camera.clj 逐事件连乘与 Lemon 帧级聚合等价 + 量程不破 + 整格路径 1:1
void TestWheelZoom() {
    using lemon::editor::WheelZoom;
    // 精密路径单帧换算：Defold 同公式 × 手感增益 kPreciseGain（1.0 = Defold 精确值）
    ExpectNear(WheelZoom::PreciseLog(0.0f), 0.0f, 1e-6f, "wheelzoom: zero px zero log");
    ExpectNear(WheelZoom::PreciseLog(1.0f),
               WheelZoom::kPreciseGain *
                   -std::log1p(-WheelZoom::kDollyScale * WheelZoom::kPreciseUnits),
               1e-7f, "wheelzoom: 1px = defold per-pixel × gain");
    ExpectNear(std::exp(WheelZoom::PreciseLog(40.0f)),
               std::pow(1.0f / (1.0f - 0.006f), WheelZoom::kPreciseGain), 1e-4f,
               "wheelzoom: 40px = (defold ×1.0060)^gain (one notch equivalent)");
    Expect(std::exp(WheelZoom::PreciseLog(400.0f)) < 1.18f,
           "wheelzoom: 400px/帧 < 18% 倍率（增益后）");
    Expect(std::exp(WheelZoom::PreciseLog(1e4f)) <= 5.67f,
           "wheelzoom: 极端帧双称钳 ×gain 封顶");

    // 手势回放：一次"轻扫"的真实像素流（手测待 LEMON_ZOOM_TRACE 实测后以实值复核；
    // 先取保守量级 = 300px 总量 / 20 帧，模拟双指/自由滚轮惯性尾）逐帧喂 Request。
    // 语义断言：聚合等价 + 远离量程端（旧映射同样流 ×1.064^sdl-units 早已打穿 16×）。
    {
        const float px[20] = {10, 14, 18, 22, 26, 30, 26, 22, 18, 14,
                              10, 8,  6,  5,  4,  3,  2,  2,  1,  1};
        WheelZoom z;
        float zoom = 1.0f;
        for (float v : px) z.Request(zoom, WheelZoom::PreciseLog(v));
        // 帧级聚合 vs Defold 逐事件连乘（Π 1/(1−a·pxᵢ)）^增益：log 线性精确相等
        float defold = 1.0f;
        for (float v : px) defold /= (1.0f - WheelZoom::kDollyScale * WheelZoom::kPreciseUnits * v);
        ExpectNear(z.Target(), std::pow(defold, WheelZoom::kPreciseGain), defold * 5e-3f,
                   "wheelzoom: frame-aggregated == (defold per-event chain)^gain");
        // 300px 轻扫不顶量程端（Defold 同款体感）
        Expect(z.Target() < 2.0f, "wheelzoom: 300px 轻扫远未到量程端");
        (void)zoom;
        // 趋近收敛：每帧 τ 步进 + 吸附，恒不过冲、终值精确到靶
        const float target = std::pow(defold, WheelZoom::kPreciseGain);
        for (int i = 0; i < 600; ++i) zoom = z.Step(zoom, 1.0f / 60.0f);
        Expect(!z.active, "wheelzoom: chase settles (snap)");
        ExpectNear(zoom, target, target * 1e-4f, "wheelzoom: settled zoom == target");
        Expect(zoom < WheelZoom::kMax && zoom > WheelZoom::kMin, "wheelzoom: settled in range");
        // 反向同流 → 回到起点附近（对数对称）
        WheelZoom z2;
        float zoom2 = zoom;
        for (float v : px) z2.Request(zoom2, -WheelZoom::PreciseLog(v));
        for (int i = 0; i < 600; ++i) zoom2 = z2.Step(zoom2, 1.0f / 60.0f);
        ExpectNear(zoom2, 1.0f, 2e-2f, "wheelzoom: reverse gesture restores zoom");
    }
    // 量程钳：往端点方向滚到头不再越界
    {
        WheelZoom z;
        float zoom = 1.0f;
        for (int i = 0; i < 200; ++i) z.Request(zoom, WheelZoom::NotchLog(2.0f));
        ExpectNear(z.Target(), WheelZoom::kMax, 1e-4f, "wheelzoom: target clamped at kMax");
        float v = z.Settle();
        ExpectNear(v, WheelZoom::kMax, 1e-4f, "wheelzoom: settle returns clamp");
        Expect(!z.active, "wheelzoom: settle clears chase");
        ExpectNear(z.Step(v, 0.016f), v, 1e-6f, "wheelzoom: inactive step is no-op");
        z.Cancel();
        Expect(!z.active, "wheelzoom: cancel clears chase");
    }
    // 整格路径（SDL/冒烟注入）：×1.064/格，3 格 ≈ ×1.205（smoke-drag 断言锚同源）
    ExpectNear(std::exp(WheelZoom::NotchLog(3.0f)), 1.064f * 1.064f * 1.064f, 1e-5f,
               "wheelzoom: 3 notches = smoke-drag zoom anchor");
}

void TestTileBrush() {
    using namespace lemon::editor;
    // 手动瓦族：精确写 + walkable + 越界 + 空瓦
    TilemapData m = MakeBrushMap(8, 8, false);
    Expect(TilemapPaintReady(m, TL(m)), "brush: manual fixture ready");
    const uint32_t chunkEpoch0 = TL(m).chunkEpoch[0];
    auto r = PaintCell(m, TL(m), 1, 1, 1);
    Expect(r.writes == 1 && r.changed == 1 && TL(m).tiles[1 * 8 + 1] == 1,
           "brush: cell writes exact tile");
    Expect(m.walkable[1 * 8 + 1] == 0, "brush: solid tile clears walkable");
    Expect(TL(m).chunkEpoch[0] > chunkEpoch0, "brush: chunk epoch advances");
    Expect(PaintCell(m, TL(m), -1, 0, 1).writes == 0, "brush: negative coord no-op");
    Expect(PaintCell(m, TL(m), 0, 8, 1).writes == 0, "brush: out-of-bounds no-op");
    Expect(PaintCell(m, TL(m), 2, 2, 99).writes == 0, "brush: tile out of range no-op");
    r = PaintCell(m, TL(m), 2, 2, 2); // 空瓦（solid）
    Expect(r.changed == 1 && TL(m).tiles[2 * 8 + 2] == 2 && m.walkable[2 * 8 + 2] == 0,
           "brush: erase paints empty tile");
    // 直线插值
    TilemapData l = MakeBrushMap(8, 8, false);
    r = PaintLine(l, TL(l), 0, 0, 3, 3, 1);
    Expect(r.changed == 4 && TL(l).tiles[0] == 1 && TL(l).tiles[1 * 8 + 1] == 1 &&
               TL(l).tiles[2 * 8 + 2] == 1 && TL(l).tiles[3 * 8 + 3] == 1,
           "brush: line paints diagonal without gaps");
    // 矩形（反向拖 + 裁剪）
    TilemapData q = MakeBrushMap(5, 5, false);
    r = PaintRect(q, TL(q), 4, 4, 2, 2, 1);
    Expect(r.changed == 9, "brush: rect reverse drag fills inclusive");
    r = PaintRect(q, TL(q), -3, -3, 1, 1, 2);
    Expect(r.writes == 4, "brush: rect clips to map");
    // 洪水（4 邻域 + 同值 no-op；墙体阻断跨区）
    TilemapData f = MakeBrushMap(5, 5, false);
    for (uint32_t y = 0; y < 5; ++y) TL(f).tiles[y * 5 + 2] = 1; // 中央竖墙
    r = FloodFill(f, TL(f), 0, 0, 2);
    Expect(r.changed == 10, "brush: flood fills left region up to wall");
    Expect(TL(f).tiles[0 * 5 + 2] == 1 && TL(f).tiles[0 * 5 + 3] == 0,
           "brush: flood does not cross wall or visit right region");
    Expect(FloodFill(f, TL(f), 0, 0, 2).changed == 0, "brush: flood same target no-op");
    TilemapData fb = MakeBrushMap(5, 5, false);
    for (uint32_t x = 0; x < 5; ++x) {
        TL(fb).tiles[0 * 5 + x] = 1;
        TL(fb).tiles[4 * 5 + x] = 1;
    }
    for (uint32_t y = 0; y < 5; ++y) {
        TL(fb).tiles[y * 5 + 0] = 1;
        TL(fb).tiles[y * 5 + 4] = 1;
    }
    Expect(FloodFill(fb, TL(fb), 2, 2, 2).changed == 9, "brush: flood fills interior 3x3");
    // 取色
    TilemapData p = MakeBrushMap(4, 4, false);
    TL(p).tiles[1 * 4 + 2] = 1;
    Expect(PickTile(p, TL(p), 2, 1) == 1, "brush: eyedropper picks tile");
    Expect(PickTile(p, TL(p), -1, 0) == kNoTile, "brush: eyedropper out of map");
    // 哨兵落笔（批⑤ 擦除语义的数据面；未画 + 可走）
    TilemapData z = MakeBrushMap(4, 4, false);
    r = PaintCell(z, TL(z), 1, 1, kNoTile);
    Expect(r.changed == 1 && TL(z).tiles[1 * 4 + 1] == kNoTile &&
               z.walkable[1 * 4 + 1] == 1,
           "brush: sentinel paint = unwritten + walkable");
    // 自动瓦组：邻接变体 + 擦除回退
    TilemapData a = MakeBrushMap(5, 5, true);
    Expect(TilemapPaintReady(a, TL(a)), "brush: autotile fixture ready");
    r = PaintCell(a, TL(a), 2, 2, 0);
    Expect(r.changed == 1 && TL(a).tiles[2 * 5 + 2] == 0,
           "brush: autotile island variant 0");
    r = PaintCell(a, TL(a), 2, 3, 0);
    Expect(TL(a).tiles[2 * 5 + 2] == 5 && TL(a).tiles[3 * 5 + 2] == 1,
           "brush: autotile north/south adjacency variants");
    r = PaintCell(a, TL(a), 2, 3, 47);
    Expect(r.changed == 2 && TL(a).tiles[3 * 5 + 2] == 47 && TL(a).tiles[2 * 5 + 2] == 0,
           "brush: erase restores neighbor variant");
    // 差分 + Undo/Redo 精确回写（walkable + 多 chunk bump）
    TilemapData u = MakeBrushMap(40, 24, false);
    const std::vector<uint32_t> before = TL(u).tiles;
    PaintRect(u, TL(u), 0, 0, 39, 23, 1); // 全图跨 3×2 = 6 chunk
    const auto diff = DiffTiles(before, TL(u));
    Expect(diff.size() == 40u * 24u, "brush: diff collects all changed cells");
    const uint32_t epochAtPaint = u.resolveEpoch;
    Expect(ApplyTileChanges(u, TL(u), diff, /*undo=*/true) == 40u * 24u,
           "brush: undo applies all cells");
    Expect(TL(u).tiles == before, "brush: undo restores tiles bit-exact");
    Expect(u.resolveEpoch > epochAtPaint, "brush: undo bumps epochs");
    bool allWalk = true;
    for (uint8_t wv : u.walkable) allWalk = allWalk && wv == 1;
    Expect(allWalk, "brush: undo restores walkable");
    Expect(ApplyTileChanges(u, TL(u), diff, /*undo=*/false) == 40u * 24u,
           "brush: redo applies all cells");
    Expect(TL(u).tiles[0] == 1 && TL(u).tiles.back() == 1, "brush: redo restores painted tiles");
    Expect(DiffTiles(before, TL(u)).size() == diff.size(), "brush: redo diff size stable");
}
#endif

// M12 批⑤a：图层操作纯逻辑（order 真值表 / 插入落点 / 跨段 / 越界回落 / 清空）
#ifdef LEMON_EDITOR_CORE
namespace {
bool AllSentinel(const TilemapLayer& l) {
    for (uint32_t t : l.tiles)
        if (t != kNoTile) return false;
    return true;
}
} // namespace

void TestTilemapLayerOps() {
    using namespace lemon::editor::layers;
    // 建层：首层 Ground（整层哨兵，线下 −32768）；新层插到线下段顶部
    TilemapData tm;
    tm.w = 3;
    tm.h = 2;
    tm.cell = 16;
    TilemapLayer* ground = CreateLayer(tm, "Ground", 0x11);
    Expect(ground && ground->id == 1 && tm.layers.size() == 1 &&
               ground->order == -32768 && AllSentinel(*ground),
           "layers: first layer Ground sentinel at -32768");
    TilemapLayer* decor = CreateLayer(tm, "Decor", 0x22);
    Expect(decor && decor->id == 2 && tm.layers[0].id == 2 && tm.layers[1].id == 1,
           "layers: new layer inserted at top of below segment");
    Expect(tm.layers[0].order == -32767 && tm.layers[1].order == -32768,
           "layers: below orders grow upward from -32768");
    Expect(CreateLayer(tm, "Decor", 0) == nullptr, "layers: duplicate name rejected");
    Expect(!RenameLayer(tm, 1, "Decor"), "layers: rename to existing name rejected");
    Expect(!RenameLayer(tm, 1, ""), "layers: rename to empty rejected");
    Expect(RenameLayer(tm, 1, "Ground Base"), "layers: rename unique accepted");
    Expect(tm.layers[1].name == "Ground Base", "layers: rename applied");

    // 复制：插到源上方同段；新 id / 自动唯一名 / tiles 拷贝
    TilemapLayer* dup = DuplicateLayer(tm, 2);
    Expect(dup && dup->id == 3 && dup->name == "Decor 2", "layers: duplicate id + unique name");
    Expect(tm.layers.size() == 3 && tm.layers[0].id == 3 && tm.layers[1].id == 2 &&
               tm.layers[2].id == 1,
           "layers: duplicate inserted above source");
    Expect(tm.layers[0].tiles == tm.layers[1].tiles, "layers: duplicate copies tiles");
    Expect(tm.layers[0].order == -32766 && tm.layers[1].order == -32767 &&
               tm.layers[2].order == -32768,
           "layers: duplicate order table rebuild");

    // 跨分隔线：Decor（id2）移到实体之上
    Expect(MoveLayerToSide(tm, 2, true), "layers: move to above returns changed");
    Expect(tm.layers[0].id == 2 && tm.layers[0].order == 32767 &&
               tm.layers[1].order < 0 && tm.layers[2].order < 0,
           "layers: above order 32767, below stay negative");
    Expect(!MoveLayerToSide(tm, 2, true), "layers: already above edge no-op");

    // 行拖序：id1 放到 id3 之前（同段），段内相对序变化
    Expect(MoveLayerBefore(tm, 1, 3, /*targetAbove=*/false), "layers: move before row");
    Expect(tm.layers[1].id == 1 && tm.layers[2].id == 3,
           "layers: move-before inserts before target row");
    // 段内上下移 + 边界钳制
    Expect(MoveLayerWithinSegment(tm, 3, -1), "layers: within segment up");
    Expect(!MoveLayerWithinSegment(tm, 3, -1), "layers: segment top boundary no-op");
    // 跨段：id1 拖到 id2（线上行）之前 = 换到线上段
    Expect(MoveLayerBefore(tm, 1, 2, /*targetAbove=*/true), "layers: move across separator");
    Expect(tm.layers[0].id == 1 && tm.layers[0].order == 32767 && tm.layers[1].id == 2 &&
               tm.layers[1].order == 32766,
           "layers: cross-line order table correct");

    // 删除：重算 order，缺失 id = false
    Expect(DeleteLayer(tm, 2), "layers: delete existing");
    Expect(tm.layers.size() == 2 && tm.layers[0].id == 1 && tm.layers[0].order == 32767 &&
               tm.layers[1].id == 3 && tm.layers[1].order == -32768,
           "layers: delete rebuilds order");
    Expect(!DeleteLayer(tm, 99), "layers: delete missing false");

    // 改 tileset：越界格回落哨兵并计数（tileCount = 0 = 未知不回退）
    TilemapData st;
    st.w = 2;
    st.h = 2;
    st.cell = 8;
    TilemapLayer* l = CreateLayer(st, "Paint", 0x33);
    l->tiles = {0, 1, 2, kNoTile};
    Expect(SetLayerTileset(st, l->id, 0x44, 2) == 1,
           "layers: tileset clamps out-of-domain count (sentinel skipped)");
    Expect(st.layers[0].tilesetGuid == 0x44 && st.layers[0].tiles[0] == 0 &&
               st.layers[0].tiles[1] == 1 && st.layers[0].tiles[2] == kNoTile &&
               st.layers[0].tiles[3] == kNoTile,
           "layers: clamps to sentinel, keeps in-domain");
    Expect(SetLayerTileset(st, l->id, 0x55, 0) == 0 && st.layers[0].tiles[2] == kNoTile,
           "layers: unknown tileCount does not clamp");

    // 清空：整层哨兵 + chunk 代数 bump + 计数
    TilemapData cl;
    cl.w = 3;
    cl.h = 3;
    cl.cell = 8;
    cl.walkable.assign(9, 1);
    cl.chunksX = 1;
    cl.chunksY = 1;
    cl.resolveEpoch = 5;
    TilemapLayer* clLayer = CreateLayer(cl, "Clear", 0x66);
    clLayer->resolved = true;
    clLayer->tiles = {1, 1, kNoTile, 1, kNoTile, kNoTile, kNoTile, kNoTile, kNoTile};
    clLayer->chunkEpoch = {5};
    Expect(ClearLayer(cl, clLayer->id) == 3, "layers: clear counts painted cells");
    Expect(AllSentinel(cl.layers[0]), "layers: clear writes sentinel everywhere");
    Expect(cl.layers[0].chunkEpoch[0] > 5 && cl.resolveEpoch > 5,
           "layers: clear bumps chunk epoch");

    // 名字工具：UTF-8 截断不切半个字符；超长自动唯一名仍 ≤63 字节
    Expect(TruncateUtf8("地面", 4) == "地", "layers: utf8 truncate keeps whole char");
    Expect(TruncateUtf8("abc", 5) == "abc", "layers: utf8 truncate under limit unchanged");
    TilemapData nm;
    nm.w = 1;
    nm.h = 1;
    nm.cell = 8;
    std::string longName(63, 'x');
    Expect(CreateLayer(nm, longName, 0) != nullptr, "layers: 63-byte name accepted");
    const std::string uniq = UniqueName(nm, longName);
    Expect(uniq != longName && uniq.size() <= kTilemapMaxLayerName,
           "layers: unique long name fits max bytes");
    Expect(!NameValid(nm, std::string(64, 'y'), 0), "layers: 64-byte name rejected");

    // 取色跨层：自顶向下跳过停用层，命中首个非哨兵格
    TilemapData pick;
    pick.w = 1;
    pick.h = 1;
    pick.cell = 8;
    CreateLayer(pick, "Bottom", 0);
    CreateLayer(pick, "Top", 0);
    pick.layers[0].tiles[0] = kNoTile;
    pick.layers[1].tiles[0] = 7;
    pick.layers[0].resolved = true;
    pick.layers[1].resolved = true;
    pick.layers[0].enabled = true;
    pick.layers[1].enabled = true;
    uint32_t hitId = 0;
    const uint32_t picked = lemon::editor::PickTileAcrossLayers(pick, 0, 0, &hitId);
    Expect(picked == 7 && hitId == pick.layers[1].id,
           "layers: eyedropper falls through sentinel to lower layer");
    // 停用层跳过：顶层有瓦但停用 → 命中下层
    pick.layers[0].tiles[0] = 5;
    pick.layers[0].enabled = false;
    hitId = 0;
    Expect(lemon::editor::PickTileAcrossLayers(pick, 0, 0, &hitId) == 7 &&
               hitId == pick.layers[1].id,
           "layers: eyedropper skips disabled layers");

    // M12 批⑥（设计稿 3.3）：CountYSorted 计数口径 = kSrEnabled ∧ kSrYSort 同时
    // 置位（与提取可见口径一致——缺一即不计，与提取一样不数无精灵组件的实体）
    Scene ys("ysort-count");
    constexpr uint8_t kOn = kSrEnabled, kYS = kSrEnabled | kSrYSort;
    auto spawnSr = [&](uint8_t flags) {
        Entity e = ys.Create();
        ys.Emplace<Transform2D>(e, Transform2D{{0, 0}});
        SpriteRenderer& sr = ys.Emplace<SpriteRenderer>(e);
        sr.flags = flags;
    };
    Expect(CountYSorted(ys) == 0, "layers: empty scene counts zero y-sorted");
    spawnSr(kOn);      // 只启用未勾选 → 不计
    spawnSr(kYS);      // 启用 ∧ 勾选 → 计入
    spawnSr(kSrYSort); // 只勾选未启用 → 不计
    Entity bare = ys.Create();
    ys.Emplace<Transform2D>(bare, Transform2D{{0, 0}}); // 无 SpriteRenderer → 不计
    Expect(CountYSorted(ys) == 1, "layers: y-sorted count = enabled AND flagged only");
}

// M14 批②a（任务书 §2.9）：地形层上瓦片笔刷天然 no-op（tiles 恒空 →
// TilemapPaintReady 闸门不满足）；ClearLayer 按 kind 清 terrains + 全量重派生 +
// 各级显示 chunk 全 bump
void TestTerrainLayerBrushNoop() {
    using namespace lemon::editor;
    using namespace lemon::editor::layers;
    TilemapData tm;
    tm.w = 3;
    tm.h = 3;
    tm.cell = 8;
    tm.walkable.assign(9, 1);
    tm.chunksX = 1;
    tm.chunksY = 1;
    tm.resolveEpoch = 5;
    TilemapLayer layer;
    layer.id = 1;
    layer.name = "Terrain";
    layer.kind = TilemapLayerKind::Terrain;
    layer.order = 20;
    layer.collision = false;
    layer.enabled = true;
    layer.resolved = true;
    layer.terrains = {1, 0, 1, 0, 2, 0, 1, 0, 0};
    TerrainDefSnapshot def;
    def.id = 1;
    def.level = 0;
    for (uint32_t i = 0; i < 16; ++i) def.tiles[i] = i;
    layer.terrainDefs.push_back(def);
    tm.layers.push_back(std::move(layer));
    DeriveTerrainDisplay(tm, tm.layers[0]);
    uint32_t dcx = 0, dcy = 0;
    tm.DisplayChunkCounts(tm.layers[0], dcx, dcy);
    for (TerrainDisplayLevel& dl : tm.layers[0].displayLevels)
        dl.chunkEpoch.assign((size_t)dcx * dcy, 5);

    const std::vector<uint32_t> before = tm.layers[0].terrains;
    Expect(!TilemapPaintReady(tm, tm.layers[0]),
           "terrain brush: paint gate closed (tiles empty)");
    const TilePaintResult cell = PaintCell(tm, tm.layers[0], 1, 1, 0);
    Expect(cell.writes == 0 && cell.changed == 0, "terrain brush: PaintCell no-op");
    const TilePaintResult rect = PaintRect(tm, tm.layers[0], 0, 0, 2, 2, 0);
    Expect(rect.writes == 0 && rect.changed == 0, "terrain brush: PaintRect no-op");
    const TilePaintResult flood = FloodFill(tm, tm.layers[0], 0, 0, 0);
    Expect(flood.writes == 0 && flood.changed == 0, "terrain brush: FloodFill no-op");
    Expect(tm.layers[0].terrains == before,
           "terrain brush: terrains untouched by brushes");

    Expect(ClearLayer(tm, 1) == 4, "terrain clear: counts set terrain cells");
    bool allZero = true;
    for (uint32_t id : tm.layers[0].terrains) allZero = allZero && id == 0;
    Expect(allZero, "terrain clear: terrains all zero");
    Expect(tm.layers[0].displayLevels.size() == 1 &&
               tm.layers[0].displayLevels[0].chunkEpoch[0] > 5 && tm.resolveEpoch > 5,
           "terrain clear: display chunk epochs bumped");
    bool allEmpty = true;
    for (uint32_t t : tm.layers[0].displayLevels[0].displayTiles)
        allEmpty = allEmpty && t == kNoTile;
    Expect(allEmpty, "terrain clear: display tiles all kNoTile after re-derive");
}
#endif

// M12 批⑤a：图层选中与实体选中互斥 / 会话锁不落盘 / 未选中回落首层
#ifdef LEMON_EDITOR_CORE
void TestLayerSelectionModel() {
    using lemon::editor::EditorContext;
    EditorContext ctx;
    auto tm = std::make_unique<TilemapData>();
    tm->w = 2;
    tm->h = 2;
    tm->cell = 8;
    for (uint32_t id = 1; id <= 2; ++id) {
        TilemapLayer l;
        l.id = id;
        l.name = id == 1 ? "Ground" : "Decor";
        l.order = (int16_t)(-32768 + (int)(2 - id));
        l.tiles.assign(4, kNoTile);
        tm->layers.push_back(std::move(l));
    }
    tm->nextLayerId = 3;
    tm->walkable.assign(4, 1);
    ctx.EditScene().SetTilemap(std::move(tm));

    Expect(ctx.SelectedLayerId() == 0 && ctx.ActiveLayerId() == 1,
           "layersel: no selection falls back to first layer");
    ctx.SelectLayer(2);
    Expect(ctx.SelectedLayerId() == 2 && ctx.Primary().IsNull(),
           "layersel: select layer clears entity selection");
    Entity e = ctx.CreateEntity("Tester");
    ctx.Select(e, false);
    Expect(ctx.SelectedLayerId() == 0 && ctx.Primary() == e,
           "layersel: select entity clears layer selection");
    ctx.ClearSelection();
    Expect(ctx.SelectedLayerId() == 0, "layersel: clear selection keeps layer clear");
    ctx.SelectLayer(2);
    ctx.SetLayerLocked(2, true);
    Expect(ctx.LayerLocked(2) && !ctx.LayerLocked(1), "layersel: lock is per layer");
    Expect(ctx.SnapshotSceneJson().find("lock") == std::string::npos,
           "layersel: session lock not serialized");
    ctx.SetLayerLocked(2, false);
    Expect(!ctx.LayerLocked(2), "layersel: unlock clears lock");
    ctx.SetLayerLocked(2, true);
    ctx.SelectLayer(999);
    Expect(ctx.SelectedLayerId() == 0 && ctx.ActiveLayerId() == 1,
           "layersel: invalid id clears selection, fallback first");
    // 删除选中层 → 回落同索引；删末层 → 清空 tilemap
    ctx.SelectLayer(2);
    Expect(ctx.DeleteTilemapLayer(2) && ctx.SelectedLayerId() == 1 &&
               ctx.ActiveScene().Tilemap()->LayerCount() == 1 && !ctx.LayerLocked(2),
           "layersel: delete selected falls back + clears lock");
    Expect(ctx.DeleteTilemapLayer(1) && !ctx.ActiveScene().HasTilemap() &&
               ctx.SelectedLayerId() == 0,
           "layersel: deleting last layer clears tilemap");
    ctx.NewScene();
    Expect(ctx.SelectedLayerId() == 0 && !ctx.LayerLocked(2),
           "layersel: new scene clears selection + session locks");
}
#endif

#ifdef LEMON_EDITOR_CORE
void TestEditorScriptFieldUndo() {
    using namespace lemon::ecs;
    using lemon::editor::EditorContext;
    namespace sc = lemon::scripting;

    EditorContext ctx;
    Entity e = ctx.CreateSpriteEntity("Tower", 0);
    const uint64_t guid = ctx.EditScene().Get<Meta>(e).guid;
    sc::ScriptBox& sb = ctx.EditScene().Emplace<sc::ScriptBox>(e);
    sc::AppendSlot(sb, 0, "TowerBrain");

    // 未编辑：快照空（= 无袋条目）
    Expect(ctx.SnapshotScriptFields(e, "TowerBrain").empty(), "no fields before edit");

    // 首次编辑：袋写入 → 快照非空
    sc::ScriptFieldBag& bag = ctx.EditScene().Emplace<sc::ScriptFieldBag>(e);
    sc::ScriptFieldValue v;
    v.SetKind(sc::ScriptFieldKind::Float);
    v.pod.num = 42.5;
    Expect(sc::BagSetValue(bag, "TowerBrain", "damage", sc::ScriptFieldKind::Float, v),
           "bag write ok");
    const std::string after = ctx.SnapshotScriptFields(e, "TowerBrain");
    Expect(!after.empty(), "snapshot after edit");

    // 记录（before = 空 → 撤销应回到"未编辑"）
    ctx.PushScriptFieldUndo("脚本字段", guid, "TowerBrain", std::string(), after);
    Expect(ctx.Undo().CanUndo(), "undo record pushed");
    Expect(ctx.Undo().Undo(), "undo applied");
    Expect(ctx.SnapshotScriptFields(e, "TowerBrain").empty(), "undo restores 'unset'");
    Expect(!ctx.EditScene().Has<sc::ScriptFieldBag>(e), "empty bag component removed on undo");
    Expect(ctx.Undo().Redo(), "redo applied");
    {
        const sc::ScriptFieldBag* rb = ctx.EditScene().TryGet<sc::ScriptFieldBag>(e);
        sc::ScriptFieldValue got;
        Expect(rb && sc::BagGetValue(rb, "TowerBrain", "damage", sc::ScriptFieldKind::Float, got) &&
                   got.pod.num == 42.5,
               "redo restores value");
    }

    // 二次编辑的撤销（before 非空）：回到上一个显式值而非"未编辑"
    const std::string before2 = ctx.SnapshotScriptFields(e, "TowerBrain");
    v.pod.num = 7.25;
    sc::ScriptFieldBag* bag2 = ctx.EditScene().TryGet<sc::ScriptFieldBag>(e);
    Expect(bag2 && sc::BagSetValue(*bag2, "TowerBrain", "damage", sc::ScriptFieldKind::Float, v),
           "second edit ok");
    ctx.PushScriptFieldUndo("脚本字段", guid, "TowerBrain", before2,
                            ctx.SnapshotScriptFields(e, "TowerBrain"));
    Expect(ctx.Undo().Undo(), "second undo applied");
    {
        const sc::ScriptFieldBag* rb = ctx.EditScene().TryGet<sc::ScriptFieldBag>(e);
        sc::ScriptFieldValue got;
        Expect(rb && sc::BagGetValue(rb, "TowerBrain", "damage", sc::ScriptFieldKind::Float, got) &&
                   got.pod.num == 42.5,
               "undo restores previous explicit value");
    }

    // 落盘/读回：袋值随场景走（批② 序列化的编辑器侧闭环）
    const std::string sceneJson = ctx.SnapshotSceneJson();
    Expect(sceneJson.find("\"damage\":42.5") != std::string::npos, "bag value serialized");
    World w2;
    Scene& s2 = w2.CreateScene("reload");
    Expect(SceneArchive::Load(s2, sceneJson), "scene reload ok");
    bool found = false;
    s2.Each([&](Entity en) {
        const sc::ScriptFieldBag* rb = s2.TryGet<sc::ScriptFieldBag>(en);
        if (!rb) return;
        sc::ScriptFieldValue got;
        if (sc::BagGetValue(rb, "TowerBrain", "damage", sc::ScriptFieldKind::Float, got) &&
            got.pod.num == 42.5)
            found = true;
    });
    Expect(found, "bag value survives save/load");
}

// ---- M14 批①（D-①-5）：瓦片集 Undo 资产轨——闭包持 guid + 前后文件文本，
// apply = 写回 + 刷新资产库 + ResolveTilemap；不置场景 dirty；换场景清栈 ----
void TestTilesetUndoTrack() {
    namespace fs = std::filesystem;
    using lemon::editor::EditorContext;
    const fs::path root = fs::temp_directory_path() /
                          ("lemon-test-tilesetundo-" + std::to_string(lemon::CurrentProcessId()));
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root / "Assets", ec);
    const std::string textA =
        "{\"schemaVersion\":1,\"cell\":[16,16],\"tiles\":[{\"sprite\":\"7e5900000000000a\",\"solid\":false,\"group\":0}]}\n";
    const std::string textB =
        "{\"schemaVersion\":1,\"cell\":[16,16],\"tiles\":[{\"sprite\":\"7e5900000000000a\",\"solid\":true,\"group\":0}]}\n";
    auto writeFile = [&](const std::string& rel, const std::string& s) {
        std::ofstream f(root / rel, std::ios::trunc);
        f << s;
        return (bool)f;
    };
    Expect(writeFile("Assets/t.tileset", textA) &&
               writeFile("Assets/t.tileset.meta",
                         "{\"guid\":\"7e59000000000042\",\"type\":\"tileset\"}\n"),
           "tileset undo: fixture written");
    auto readBack = [&] {
        std::ifstream f(root / "Assets" / "t.tileset", std::ios::binary);
        return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    };
    EditorContext ctx;
    Expect(ctx.Assets().OpenProject(root.string(), /*spriteIdBase=*/100), "tileset undo: open project");
    ctx.Assets().Rescan();
    const lemon::editor::AssetEntry* e = ctx.Assets().FindByPath("Assets/t.tileset");
    Expect(e && !e->missing, "tileset undo: tileset indexed");
    const uint64_t guid = e ? e->guid : 0;
    // 前向写盘（面板 WriteTileset 的 after）+ 入栈；资产轨不置场景 dirty
    ctx.PushTilesetUndo("瓦片碰撞", guid, textA, textB);
    Expect(writeFile("Assets/t.tileset", textB), "tileset undo: after text on disk");
    Expect(ctx.Undo().CanUndo() && !ctx.dirty, "tileset undo: record pushed, scene not dirty");
    Expect(ctx.Undo().Undo() && readBack() == textA, "tileset undo: undo restores exact before bytes");
    Expect(ctx.Undo().Redo() && readBack() == textB, "tileset undo: redo restores exact after bytes");
    Expect(!ctx.dirty, "tileset undo: still not dirty after apply");
    // guid 查无：记录可应用（告警）但不写盘
    ctx.PushTilesetUndo("x", 0xdeadbeefdeadbeefull, std::string("a"), std::string("b"));
    Expect(ctx.Undo().Undo() && readBack() == textB, "tileset undo: unknown guid is a no-op");
    // 换场景清栈（资产记录随之丢弃）
    ctx.PushTilesetUndo("t", guid, textB, textA);
    ctx.NewScene();
    Expect(!ctx.Undo().CanUndo(), "tileset undo: scene switch clears asset records");
    fs::remove_all(root, ec);
}

// ---- M11 批①：条目模型（资源面板 / 文件对话框共用件，ADR-024 D16）——选择语义 /
// 键盘移动 / 排序 / 文件名校验与自动编号 ----
void TestItemModel() {
    using lemon::editor::av::CheckFileName;
    using lemon::editor::av::ContainsCI;
    using lemon::editor::av::FileNameIssue;
    using lemon::editor::av::NaturalLess;
    using lemon::editor::av::PathKey;
    using lemon::editor::av::SelectionModel;
    using lemon::editor::av::SortItems;
    using lemon::editor::av::SortKey;
    using lemon::editor::av::SortState;
    using lemon::editor::av::SplitExt;
    using lemon::editor::av::UniqueName;
    using lemon::editor::av::ViewItem;

    // 自然序：数字段按数值、ASCII 大小写不敏感、互为前缀短者在前
    Expect(NaturalLess("a2", "a10"), "natural: 2 < 10");
    Expect(!NaturalLess("a10", "a2"), "natural: 10 !< 2");
    Expect(NaturalLess("a", "B") && !NaturalLess("B", "a"), "natural: ASCII case-insensitive");
    Expect(NaturalLess("a02", "a10"), "natural: leading zeros ignored");
    Expect(!NaturalLess("a02", "a2") && !NaturalLess("a2", "a02"), "natural: a02 == a2");
    Expect(NaturalLess("abc", "abcd"), "natural: prefix first");
    Expect(!NaturalLess("Item12", "item9"), "natural: Item12 > item9");
    Expect(NaturalLess("x1y", "x1z"), "natural: non-digit tail");
    Expect(!NaturalLess("", "") && !NaturalLess("a", "a"), "natural: equal = not less");

    // 排序：文件夹恒在前；名称自然序；大小 / 时间键 + 升降
    std::vector<ViewItem> items;
    uint64_t key = 1;
    const auto add = [&](const char* name, bool dir, uintmax_t size, int64_t mt) {
        ViewItem v;
        v.key = key++;
        v.name = name;
        v.isDir = dir;
        v.size = size;
        v.mtime = mt;
        items.push_back(v);
    };
    add("run10.png", false, 300, 50);
    add("Zeta", true, 0, 0);
    add("run2.png", false, 100, 70);
    add("alpha", true, 0, 0);
    add("run1.png", false, 200, 60);
    SortState s;
    SortItems(items, s);
    Expect(items[0].name == "alpha" && items[1].name == "Zeta", "sort: folders first (name asc)");
    Expect(items[2].name == "run1.png" && items[3].name == "run2.png" &&
               items[4].name == "run10.png",
           "sort: natural name asc");
    s.ascending = false;
    SortItems(items, s);
    Expect(items[0].name == "Zeta" && items[1].name == "alpha",
           "sort: folders stay first when desc");
    Expect(items[2].name == "run10.png" && items[4].name == "run1.png", "sort: name desc");
    s.ClickHeader(SortKey::Size);
    Expect(!s.ascending, "sort: size header first click = descending");
    SortItems(items, s);
    Expect(items[2].name == "run10.png" && items[3].name == "run1.png" &&
               items[4].name == "run2.png",
           "sort: size desc (300/200/100)");
    s.ClickHeader(SortKey::Modified);
    SortItems(items, s);
    Expect(items[2].name == "run2.png" && items[3].name == "run1.png" &&
               items[4].name == "run10.png",
           "sort: modified desc (70/60/50)");
    s.ClickHeader(SortKey::Modified);
    Expect(s.ascending, "sort: same header second click toggles");
    s.ClickHeader(SortKey::Name);
    Expect(s.ascending, "sort: name header resets to ascending");

    // 文件名校验（就地重命名 / 新建文件夹共用；Windows 规则跨平台取交集）
    Expect(CheckFileName("") == FileNameIssue::Empty, "name: empty");
    Expect(CheckFileName("hero") == FileNameIssue::Ok, "name: plain ok");
    Expect(CheckFileName("英雄 2.png") == FileNameIssue::Ok, "name: CJK + space ok");
    Expect(CheckFileName("a/b") == FileNameIssue::IllegalChar, "name: slash");
    Expect(CheckFileName("a\\b") == FileNameIssue::IllegalChar, "name: backslash");
    Expect(CheckFileName("a:b") == FileNameIssue::IllegalChar, "name: colon");
    Expect(CheckFileName("a<b>c\"d|e?f*g") == FileNameIssue::IllegalChar, "name: windows set");
    Expect(CheckFileName("a\nb") == FileNameIssue::IllegalChar, "name: control char");
    Expect(CheckFileName(".") == FileNameIssue::IllegalChar &&
               CheckFileName("..") == FileNameIssue::IllegalChar,
           "name: dot names");
    Expect(CheckFileName("con") == FileNameIssue::Reserved &&
               CheckFileName("COM1.txt") == FileNameIssue::Reserved,
           "name: reserved device names");
    Expect(CheckFileName("console.txt") == FileNameIssue::Ok, "name: console != CON");
    Expect(CheckFileName("a.") == FileNameIssue::TrailingDotOrSpace &&
               CheckFileName("a ") == FileNameIssue::TrailingDotOrSpace,
           "name: trailing dot / space");
    Expect(CheckFileName(".gitignore") == FileNameIssue::Ok, "name: dotfile ok");

    std::string_view stem, ext;
    SplitExt("hero.png", stem, ext);
    Expect(stem == "hero" && ext == ".png", "split: ext");
    SplitExt(".gitignore", stem, ext);
    Expect(stem == ".gitignore" && ext.empty(), "split: dotfile has no ext");
    SplitExt("a.tar.gz", stem, ext);
    Expect(stem == "a.tar" && ext == ".gz", "split: last dot");

    const std::vector<std::string> existing{"New Folder", "hero.png", "HERO 2.png"};
    Expect(UniqueName("fresh", existing, false) == "fresh", "unique: untouched");
    Expect(UniqueName("New Folder", existing, false) == "New Folder 2", "unique: folder numbered");
    Expect(UniqueName("hero.png", existing, true) == "hero 3.png",
           "unique: file numbered before ext, case-insensitive");
    Expect(UniqueName("my.folder", existing, false) == "my.folder", "unique: folder keeps dots");

    Expect(ContainsCI("Sprites/Hero", "hERo"), "contains: case-insensitive");
    Expect(ContainsCI("abc", ""), "contains: empty needle");
    Expect(!ContainsCI("abc", "abcd") && !ContainsCI("", "a"), "contains: longer needle");
    Expect(PathKey("Assets/a") == PathKey("Assets/a") && PathKey("Assets/a") != PathKey("Assets/b"),
           "path key stable and distinct");

    // 列表列文本
    Expect(lemon::editor::av::FormatSize(0).empty() && lemon::editor::av::FormatSize(834) == "834 B",
           "fmt: size zero/bytes");
    Expect(lemon::editor::av::FormatSize(1536) == "1.5 KB" &&
               lemon::editor::av::FormatSize(1024u * 1024 * 3) == "3.0 MB" &&
               lemon::editor::av::FormatSize(1024ull * 1024 * 1024 * 2) == "2.0 GB" &&
               lemon::editor::av::FormatSize(1024ull * 1024 * 1024 * 1024 * 3) == "3.0 TB",
           "fmt: size units");
    Expect(lemon::editor::av::FormatSize(1024ull * 12) == "12 KB", "fmt: size >= 10 drops decimal");
    // 2026-11-26 12:00:00 UTC（取正午：UTC-12…+11 各时区都落在同一日）＝ 与 nowSec
    // 同年 → "11-26 HH:MM"；nowSec 推到下一年 → "2026-11-26"
    const int64_t kNov26 = 1795694400;
    const std::string sameYear = lemon::editor::av::FormatTime(kNov26, kNov26 + 60);
    Expect(sameYear.size() == 11 && sameYear.starts_with("11-26 "),
           "fmt: time same year = MM-DD HH:MM");
    const std::string nextYear = lemon::editor::av::FormatTime(kNov26, kNov26 + 366LL * 86400);
    Expect(nextYear == "2026-11-26", "fmt: time other year = YYYY-MM-DD");
    Expect(lemon::editor::av::FormatTime(0, kNov26).empty(), "fmt: time zero");

    // 选择模型：单击 / Ctrl 切换 / Shift 范围 / 松开收敛 / 全选 / 清空 / 剔除
    const std::vector<uint64_t> order{10, 20, 30, 40, 50};
    const auto selIs = [&](const SelectionModel& m, std::vector<uint64_t> want) {
        return m.SelectedInOrder(order) == want;
    };
    SelectionModel m;
    Expect(m.Empty() && m.Count() == 0 && m.Sole() == 0, "sel: initial empty");
    Expect(m.Press(20, order, false, false), "sel: plain press selects");
    Expect(selIs(m, {20}) && m.Focus() == 20 && m.Anchor() == 20 && m.Sole() == 20,
           "sel: single");
    m.Press(30, order, false, false);
    Expect(selIs(m, {30}), "sel: plain press clears the rest");
    m.Press(40, order, true, false);
    Expect(selIs(m, {30, 40}), "sel: ctrl adds");
    m.Press(30, order, true, false);
    Expect(selIs(m, {40}), "sel: ctrl removes");
    m.Press(20, order, false, false);
    m.Press(40, order, false, true);
    Expect(selIs(m, {20, 30, 40}) && m.Anchor() == 20 && m.Focus() == 40, "sel: shift range");
    m.Press(10, order, false, true);
    Expect(selIs(m, {10, 20}) && m.Anchor() == 20, "sel: shift range backwards keeps anchor");
    m.Press(20, order, false, false);
    m.Press(50, order, false, true);
    Expect(!m.Press(30, order, false, false) && selIs(m, {20, 30, 40, 50}),
           "sel: press on selected member keeps multi (drag moves the set)");
    Expect(m.ReleaseCollapse(30, false, false) && selIs(m, {30}) && m.Anchor() == 30,
           "sel: release without drag collapses to that item");
    m.SelectAll(order);
    Expect(selIs(m, {10, 20, 30, 40, 50}) && m.Count() == 5, "sel: select all");
    Expect(!m.ReleaseCollapse(30, false, false) && m.Count() == 5,
           "sel: collapse only when armed by a press");
    m.Press(30, order, false, false);
    Expect(!m.ReleaseCollapse(30, true, false) && m.Count() == 5,
           "sel: modifier release does not collapse");
    m.RetainOnly({20, 40, 50});
    Expect(selIs(m, {20, 40, 50}) && m.Anchor() == 0 && m.Focus() == 0,
           "sel: retain prunes and clears stale anchor/focus");
    m.Clear();
    Expect(m.Empty() && m.Anchor() == 0 && !m.Has(20), "sel: clear");
    m.Clear();
    m.Press(30, order, false, true); // 无锚点：首项当锚点
    Expect(selIs(m, {10, 20, 30}) && m.Anchor() == 10, "sel: shift with no anchor starts at first");

    // 键盘：无焦点进入方向 / 网格折行 / 到头不动 / Shift 以锚点扩选
    m.Clear();
    Expect(m.MoveGrid(1, 0, 3, order, false) == 10, "nav: no focus enters at first");
    m.Clear();
    Expect(m.MoveLinear(-1, order, false) == 50, "nav: no focus backward enters at last");
    m.SelectOnly(20);
    Expect(m.MoveGrid(1, 0, 3, order, false) == 30, "nav: right");
    Expect(m.MoveGrid(1, 0, 3, order, false) == 40, "nav: right wraps to next row");
    Expect(m.MoveGrid(-1, 0, 3, order, false) == 30, "nav: left wraps back");
    Expect(m.MoveGrid(-1, 0, 3, order, false) == 20, "nav: left");
    Expect(m.MoveGrid(0, -1, 3, order, false) == 20, "nav: up on top row stays");
    Expect(m.MoveGrid(0, 1, 3, order, false) == 50, "nav: down = +cols");
    Expect(m.MoveGrid(0, 1, 3, order, false) == 50, "nav: down at end stays");
    Expect(m.MoveGrid(0, -1, 3, order, false) == 20, "nav: up = -cols");
    Expect(selIs(m, {20}), "nav: without shift = single select");
    m.SelectOnly(20);
    m.MoveGrid(0, 1, 3, order, true);
    Expect(m.Focus() == 50 && m.Anchor() == 20 && selIs(m, {20, 30, 40, 50}),
           "nav: shift extends from anchor");
    m.MoveGrid(0, -1, 3, order, true);
    Expect(selIs(m, {20}), "nav: shift back shrinks range");
    Expect(m.MoveGrid(1, 1, 4, {}, false) == 0, "nav: empty order");
}

// ---- M11 批③：文件夹一等公民（ADR-024 D11）——目录 = 实盘枚举（空目录可见）+
// NewFolder / RenameFolder / RemoveFolder + 监视器目录快照 ----
void TestAssetFolderOps() {
    namespace fs = std::filesystem;
    using lemon::editor::AssetDatabase;
    using lemon::editor::AssetEntry;
    using lemon::editor::AssetType;
    using lemon::editor::FileWatcher;

    const std::string tag = std::to_string(lemon::CurrentProcessId());
    const fs::path root = fs::temp_directory_path() / ("lemon-test-folder-" + tag);
    std::error_code ec;
    fs::remove_all(root, ec);

    const auto has = [](const std::vector<std::string>& v, const std::string& s) {
        return std::find(v.begin(), v.end(), s) != v.end();
    };

    AssetDatabase db;
    Expect(db.OpenProject(root.string(), 100), "folder: open project");
    { // 实盘枚举：OpenProject 建的空 Assets / Prefabs 可见；"" 恒在首位
        const std::vector<std::string>& d = db.Directories();
        Expect(!d.empty() && d.front().empty(), "folder: root sentinel first");
        Expect(has(d, "Assets") && has(d, "Prefabs"), "folder: empty layout roots visible");
    }

    // 新建：自动编号、嵌套、即时入目录表、名字校验
    Expect(db.NewFolder("Assets", "新建文件夹") == "Assets/新建文件夹", "folder: create");
    Expect(has(db.Directories(), "Assets/新建文件夹"), "folder: visible before rescan");
    Expect(db.NewFolder("Assets", "新建文件夹") == "Assets/新建文件夹 2", "folder: numbered");
    Expect(db.NewFolder("Assets/新建文件夹/", "sub") == "Assets/新建文件夹/sub",
           "folder: nested (trailing slash tolerated)");
    Expect(db.NewFolder("Assets", "").empty() == false, "folder: empty base falls back");
    Expect(db.NewFolder("Assets", "a/b").empty(), "folder: illegal name rejected");
    Expect(db.NewFolder("../outside", "x").empty() && !fs::exists(root.parent_path() / "outside"),
           "folder: escaping parent rejected");
    Expect(db.NewFolder("Assets/missing", "x").empty(), "folder: missing parent rejected");
    Expect(fs::is_directory(root / "Assets" / "新建文件夹" / "sub"), "folder: on disk");

    // 目录里放两个文件后重扫 → 条目；随后整目录改名：路径随行、GUID 不变
    {
        std::ofstream(root / "Assets" / "新建文件夹" / "a.png", std::ios::binary) << "png-a";
        std::ofstream(root / "Assets" / "新建文件夹" / "sub" / "b.png", std::ios::binary)
            << "png-b";
    }
    db.Rescan();
    const AssetEntry* a = db.FindByPath("Assets/新建文件夹/a.png");
    const AssetEntry* b = db.FindByPath("Assets/新建文件夹/sub/b.png");
    Expect(a && b && a->type == AssetType::Sprite && b->type == AssetType::Sprite,
           "folder: files indexed");
    const uint64_t guidA = a ? a->guid : 0, guidB = b ? b->guid : 0;
    Expect(db.CountUnder("Assets/新建文件夹") == 2, "folder: count under");

    std::string moved;
    Expect(!db.RenameFolder("Assets", "Elsewhere", &moved) && moved.empty(),
           "folder: layout root rename rejected");
    Expect(!db.RenameFolder("Assets/新建文件夹", "新建文件夹 2", &moved),
           "folder: rename onto existing rejected");
    Expect(!db.RenameFolder("Assets/新建文件夹", "bad:name", &moved),
           "folder: rename illegal name rejected");
    Expect(!db.RenameFolder("Assets/nope", "x", &moved), "folder: rename missing dir rejected");
    Expect(db.RenameFolder("Assets/新建文件夹", "Renamed", &moved) && moved == "Assets/Renamed",
           "folder: rename ok");
    a = db.FindByPath("Assets/Renamed/a.png");
    b = db.FindByPath("Assets/Renamed/sub/b.png");
    Expect(a && b && a->guid == guidA && b->guid == guidB,
           "folder: entries follow rename with guid intact");
    Expect(!db.FindByPath("Assets/新建文件夹/a.png") || db.FindByPath("Assets/新建文件夹/a.png")->missing,
           "folder: old paths gone");
    {
        const std::vector<std::string>& d = db.Directories();
        Expect(has(d, "Assets/Renamed") && has(d, "Assets/Renamed/sub") &&
                   !has(d, "Assets/新建文件夹") && !has(d, "Assets/新建文件夹/sub") &&
                   has(d, "Assets/新建文件夹 2"),
               "folder: directory table follows rename");
    }
    Expect(fs::is_directory(root / "Assets" / "Renamed" / "sub") &&
               !fs::exists(root / "Assets" / "新建文件夹", ec),
           "folder: renamed on disk");

    // 仅改大小写
    Expect(db.RenameFolder("Assets/Renamed", "renamed", &moved) && moved == "Assets/renamed",
           "folder: case-only rename ok");
    Expect(db.FindByPath("Assets/renamed/a.png") != nullptr, "folder: case rename retargeted");
    Expect(db.RenameFolder("Assets/renamed", "Renamed", &moved) && moved == "Assets/Renamed",
           "folder: case restored");

    // 移动：条目随行、GUID 不变；移进自己的子目录 / 布局根 / 越界 / 目标同名 → 拒
    Expect(db.NewFolder("Assets", "Dest") == "Assets/Dest", "folder: create dest");
    Expect(db.MoveFolder("Assets/Renamed/sub", "Assets/Dest", &moved) && moved == "Assets/Dest/sub",
           "folder: move ok");
    b = db.FindByPath("Assets/Dest/sub/b.png");
    Expect(b && b->guid == guidB, "folder: moved entries follow with guid intact");
    Expect(has(db.Directories(), "Assets/Dest/sub") && !has(db.Directories(), "Assets/Renamed/sub"),
           "folder: directory table follows move");
    Expect(db.MoveFolder("Assets/Dest/sub", "Assets/Renamed", &moved) &&
               moved == "Assets/Renamed/sub",
           "folder: move back");
    Expect(!db.MoveFolder("Assets/Dest", "Assets/Dest/sub", &moved), "folder: into own descendant rejected");
    Expect(!db.MoveFolder("Assets/Dest/sub", "../x", &moved), "folder: move outside root rejected");
    Expect(!db.MoveFolder("Assets", "Assets/Dest", &moved), "folder: layout root move rejected");
    Expect(db.NewFolder("Assets", "Clash") == "Assets/Clash" &&
               db.NewFolder("Assets/Dest", "Renamed") == "Assets/Dest/Renamed",
           "folder: set up name clash");
    Expect(!db.MoveFolder("Assets/Renamed", "Assets/Dest", &moved),
           "folder: move onto existing name rejected");
    Expect(db.RemoveFolder("Assets/Dest/Renamed") == 0, "folder: clear clash");
    Expect(db.MoveFolder("Assets/Renamed", "Assets/Dest", &moved) &&
               moved == "Assets/Dest/Renamed" &&
               db.FindByPath("Assets/Dest/Renamed/a.png")->guid == guidA,
           "folder: move folder with files");
    Expect(db.MoveFolder("Assets/Dest/Renamed", "Assets", &moved) && moved == "Assets/Renamed" &&
               db.FindByPath("Assets/Renamed/a.png")->guid == guidA,
           "folder: move back to restore layout");

    // 跨会话：manifest 记账 = 改名后的路径 + 原 GUID
    {
        AssetDatabase db2;
        Expect(db2.OpenProject(root.string(), 100), "folder: reopen project");
        const AssetEntry* a2 = db2.FindByPath("Assets/Renamed/a.png");
        Expect(a2 && a2->guid == guidA, "folder: renamed path persists across sessions");
    }

    // 删除：整树、条目同帧隐藏、removed 事件推送、目录表更新；布局根 / 越界 / 缺失拒
    Expect(db.RemoveFolder("Assets") == 0 && fs::is_directory(root / "Assets"),
           "folder: layout root delete rejected");
    Expect(db.RemoveFolder("") == 0 && db.RemoveFolder("../x") == 0, "folder: bad target rejected");
    Expect(db.RemoveFolder("Assets/nope") == 0, "folder: missing dir delete = 0");
    db.ConsumeChange();
    Expect(db.RemoveFolder("Assets/Renamed") == 2, "folder: delete reports asset count");
    Expect(!fs::exists(root / "Assets" / "Renamed", ec), "folder: tree removed on disk");
    Expect(!db.FindByPath("Assets/Renamed/a.png") || db.FindByPath("Assets/Renamed/a.png")->missing,
           "folder: entries hidden same frame");
    {
        const std::vector<uint64_t>& rem = db.LastChange().removed;
        const auto had = [&](uint64_t g) {
            return std::find(rem.begin(), rem.end(), g) != rem.end();
        };
        Expect(had(guidA) && had(guidB), "folder: removed events pushed for both assets");
        const std::vector<std::string>& d = db.Directories();
        Expect(!has(d, "Assets/Renamed") && !has(d, "Assets/Renamed/sub"),
               "folder: directory table drops deleted tree");
    }
    db.Rescan();
    Expect(!db.FindByPath("Assets/Renamed/a.png") && db.CountUnder("Assets") == 0,
           "folder: entries out of table after rescan");
    Expect(db.RemoveFolder("Assets/新建文件夹 2") == 0 &&
               !fs::exists(root / "Assets" / "新建文件夹 2", ec),
           "folder: empty folder deleted (count 0)");

    // 监视器目录快照：空目录的增 / 删都置脏（此前只采样常规文件 → 永不触发）
    {
        const fs::path wroot = fs::temp_directory_path() / ("lemon-test-watch-" + tag);
        fs::remove_all(wroot, ec);
        fs::create_directories(wroot / "Assets");
        FileWatcher w;
        w.Start(wroot.string());
        const auto waitDirty = [&w](int maxMs) {
            for (int ms = 0; ms < maxMs; ms += 10) {
                if (w.ConsumeDirty()) return true;
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
            return false;
        };
        // 首拍立基线（线程起步即拍，约 100ms 内完成）；立好前不得误报
        const bool spurious = waitDirty(700);
        fs::create_directory(wroot / "Assets" / "Empty");
        const bool onCreate = waitDirty(2500);
        w.ConsumeDirty();
        fs::remove(wroot / "Assets" / "Empty", ec);
        const bool onRemove = waitDirty(2500);
        w.Stop();
        fs::remove_all(wroot, ec);
        Expect(!spurious, "watcher: baseline poll is not a change");
        Expect(onCreate, "watcher: empty dir creation sets dirty");
        Expect(onRemove, "watcher: empty dir removal sets dirty");
    }

    fs::remove_all(root, ec);
}
#endif

#ifdef LEMON_EDITOR_CORE
void TestIconPipeline() {
    std::string err;
    const bool ok = editor::IconCatalogSelfCheck(err);
    Expect(ok, ok ? "icon catalog self-check (all kinds render)" : err.c_str());
    for (uint32_t i = 0; i < editor::kIconCount; ++i)
        Expect(editor::IconKey((editor::IconKind)i) != nullptr, "icon kind mapped to ICONS key");
    Expect(editor::kIconCount == 71,
           "icon kind count 71 (67 + animctrl entry/branch/state/transition)");
}

// M15 批⑦：控制台过滤（级别掩码 + 大小写不敏感子串）/ 折叠分组
void TestConsoleFilter() {
    using editor::EditorLogLine;
    using editor::console::CollapseRunEnd;
    using editor::console::LineVisible;
    std::vector<EditorLogLine> lines;
    auto add = [&](LogLevel lv, const char* text) {
        EditorLogLine l{};
        l.level = lv;
        l.text = text;
        l.seq = lines.size() + 1;
        lines.push_back(l);
    };
    const LogLevel kInfo = LogLevel::Info, kWarn = LogLevel::Warn, kErr = LogLevel::Error;
    add(kInfo, "Resource scan done: 25 assets");
    add(kWarn, "Hot reload replaced 2 behaviours");
    add(kWarn, "Hot reload replaced 2 behaviours");
    add(kErr, "HeroController.cs:42 - NullReferenceException");
    const uint32_t all = 0b111u, warnOnly = 1u << (int)kWarn;
    Expect(LineVisible(lines[0], all, nullptr), "console: null needle shows all levels");
    Expect(LineVisible(lines[0], all, ""), "console: empty needle shows all levels");
    Expect(!LineVisible(lines[0], warnOnly, ""), "console: level mask hides other levels");
    Expect(LineVisible(lines[1], warnOnly, ""), "console: level mask keeps its own level");
    Expect(LineVisible(lines[0], all, "SCAN DONE"), "console: ASCII case-insensitive match");
    Expect(!LineVisible(lines[1], all, "scan done"), "console: non-matching needle hides line");
    Expect(LineVisible(lines[3], all, "NullReferenceException"), "console: exact substring");
    Expect(LineVisible(lines[3], all, "HeroController.cs:42"), "console: punctuation substring");
    Expect(CollapseRunEnd(lines, 0) == 0, "console: single-line group");
    Expect(CollapseRunEnd(lines, 1) == 2, "console: identical consecutive lines collapse");
    Expect(CollapseRunEnd(lines, 2) == 2, "console: run end from mid-run");
    Expect(CollapseRunEnd(lines, 3) == 3, "console: different level breaks run");
    Expect(CollapseRunEnd(lines, lines.size() - 1) == lines.size() - 1, "console: last line");
}

// M15 批⑭：首选项 appearance（字体族 + 全局缩放）——读写 / 非法值归一 / 缺字体负例
void TestEditorAppearancePrefs() {
    const std::filesystem::path p =
        std::filesystem::temp_directory_path() /
        ("lemon-test-editor-settings-" + std::to_string((long long)CurrentProcessId()) + ".json");
    std::error_code ec;
    std::filesystem::remove(p, ec);
    editor::SetEditorSettingsPathOverride(p.string());

    { // 缺文件 = 默认（空字体 = 自动；缩放 1.0）
        const editor::EditorSettings s = editor::LoadEditorSettings();
        Expect(s.appearance.fontPath.empty(), "appearance: default fontPath empty (auto)");
        Expect(s.appearance.uiScale == 1.0f, "appearance: default uiScale 1.0");
    }
    { // roundtrip
        editor::EditorSettings s;
        s.language = "en";
        s.appearance.fontPath = "/tmp/Example.ttc";
        s.appearance.uiScale = 1.5f;
        editor::SaveEditorSettings(s);
        const editor::EditorSettings r = editor::LoadEditorSettings();
        Expect(r.appearance.fontPath == "/tmp/Example.ttc", "appearance: fontPath roundtrip");
        Expect(r.appearance.uiScale == 1.5f, "appearance: uiScale roundtrip");
        Expect(r.language == "en", "appearance: language coexists with appearance");
    }
    { // 非法值：fontPath 非字符串忽略；uiScale 0.9（非四档）归一 1.0
        std::ofstream f(p, std::ios::binary | std::ios::trunc);
        f << R"({"version":2,"appearance":{"fontPath":42,"uiScale":0.9}})";
    }
    {
        const editor::EditorSettings r = editor::LoadEditorSettings();
        Expect(r.appearance.fontPath.empty(), "appearance: non-string fontPath ignored");
        Expect(r.appearance.uiScale == 1.0f, "appearance: off-preset uiScale normalizes to 1.0");
    }
    for (const float v : {1.0f, 1.25f, 1.5f, 2.0f}) {
        Expect(editor::ValidUiScale(v), "appearance: preset uiScale valid");
        Expect(editor::NormalizeUiScale(v) == v, "appearance: preset uiScale preserved");
    }
    Expect(!editor::ValidUiScale(1.1f), "appearance: arbitrary uiScale rejected");
    Expect(editor::NormalizeUiScale(std::nanf("")) == 1.0f,
           "appearance: NaN uiScale normalizes to 1.0");
    Expect(editor::NormalizeUiScale(-2.0f) == 1.0f,
           "appearance: negative uiScale normalizes to 1.0");

    std::filesystem::remove(p, ec);
    editor::SetEditorSettingsPathOverride("");
}

// M15 批⑭：字体解析负例（缺文件 / 坏字节必须干净失败——启动侧据此回退自动链）
void TestFontStackNegative() {
    editor::fontstack::Face face;
    Expect(!editor::fontstack::LoadFace("/nonexistent/lemon-no-such-font.ttf", {}, {},
                                        /*face0Fallback=*/true, face),
           "fontstack: missing file rejected");
    const std::filesystem::path bad =
        std::filesystem::temp_directory_path() /
        ("lemon-test-bad-font-" + std::to_string((long long)CurrentProcessId()) + ".ttf");
    {
        std::ofstream f(bad, std::ios::binary | std::ios::trunc);
        f << "this is not a font file";
    }
    Expect(!editor::fontstack::LoadFace(bad.string(), {}, {}, /*face0Fallback=*/true, face),
           "fontstack: garbage bytes rejected");
    std::error_code ec;
    std::filesystem::remove(bad, ec);
}
#endif

#ifdef LEMON_EDITOR_CORE
// ---- M15 批⑮（ADR-031）：菜单命令表 —— 结构快照 zh/en / 表不变量 / 创建消重 ----
// 验收 1：菜单树展开逐项比对 D2 目标结构（窗口菜单 = 开工追补：核心 6 含控制台，
// 追补登记见批文件 §Status）；验收 2：ID 唯一 + chord 不冲突 + 树命令 ∈ 表 +
// 既有绑定逐条在位；验收 4：创建三件「实体」子树 = 命令表 = 层级弹窗三处同源
//（层级侧经 DrawCommandMenuItemById 消费同表，代码面 grep 锚 EditorCommands.cpp）。
// 面板开关行以注册名（稳定不随语言）进快照；其余行 = tr() 本地化文本。
static void TestMenuCommandTable() {
    using namespace lemon::editor::commands;
    using namespace lemon::editor::loc;
    // ---- 验收 2：表不变量 ----
    const auto cmds = AllCommands();
    Expect(cmds.size() == 29, "menu cmds: 29 条（加命令 = kCommands/kRuntime 同步）");
    for (size_t i = 0; i < cmds.size(); ++i)
        for (size_t j = i + 1; j < cmds.size(); ++j) {
            Expect(std::strcmp(cmds[i].id, cmds[j].id) != 0, "menu cmd id 唯一");
            if (!cmds[i].chord.Empty() && !cmds[j].chord.Empty())
                Expect(!(cmds[i].chord == cmds[j].chord), "同一 chord 不被两个命令声明");
        }
    // 既有绑定逐条在位（不改任何现有快捷键绑定；链路等价由回归注入步兜底）
    struct ChordWant {
        const char* id;
        uint8_t mods;
        CmdKey key;
        KeyGate gate;
    };
    static constexpr ChordWant kChords[] = {
        {"file.open_scene", kModCtrl, CmdKey::O, KeyGate::None},
        {"file.save_scene", kModCtrl, CmdKey::S, KeyGate::None},
        {"edit.undo", kModCtrl, CmdKey::Z, KeyGate::UndoKeys},
        {"edit.redo", kModCtrl, CmdKey::Y, KeyGate::UndoKeys},
        {"edit.copy", kModCtrl, CmdKey::C, KeyGate::None},
        {"edit.paste", kModCtrl, CmdKey::V, KeyGate::None},
        {"edit.duplicate", kModCtrl, CmdKey::D, KeyGate::EntityKeys},
        {"edit.delete", kModNone, CmdKey::Delete, KeyGate::EntityKeys},
        {"edit.play", kModCtrl, CmdKey::P, KeyGate::None},
    };
    for (const ChordWant& w : kChords) {
        const Command* c = FindCommand(w.id);
        Expect(c != nullptr && c->chord.mods == w.mods && c->chord.key == w.key &&
                   c->gate == w.gate,
               (std::string("既有绑定在位：") + w.id).c_str());
    }
    size_t chorded = 0;
    for (const Command& c : cmds) chorded += !c.chord.Empty();
    Expect(chorded == 9, "带快捷键命令恰 9 条（无新增绑定）");

    // ---- 结构快照（headless tr；语言包只增装载一次）----
    static bool stringsLoaded = false;
    if (!stringsLoaded) {
        LoadStrings(std::string(LEMON_SOURCE_DIR) + "/Editor/Strings");
        stringsLoaded = true;
    }
    auto menuEntries = [](const char* menuKey, const char* lang) {
        SetLanguage(lang);
        std::vector<std::string> out;
        for (const MenuNode& top : MenuTree()) {
            if (std::strcmp(top.labelKey, menuKey) != 0) continue;
            for (const MenuNode& n : std::span{top.children, (size_t)top.childCount}) {
                switch (n.kind) {
                    case NodeKind::Command:
                        out.push_back(tr(FindCommand(n.commandId)->labelKey));
                        break;
                    case NodeKind::Submenu:
                    case NodeKind::Label:
                    case NodeKind::RecentList:
                        out.push_back(tr(n.labelKey));
                        break;
                    case NodeKind::Separator: out.push_back("──"); break;
                    case NodeKind::PanelToggle: // 注册名稳定（显示名经 PanelWindowTitle 在渲染端拼）
                        out.push_back(n.toggle == PanelToggleTarget::AudioMixer
                                          ? tr(n.labelKey)
                                          : std::string(n.panelName));
                        break;
                }
            }
        }
        return out;
    };
    auto expectRows = [](const char* tag, const std::vector<std::string>& got,
                         const std::vector<const char*>& want) {
        if (got.size() != want.size()) {
            std::string msg = std::string(tag) + " 条目数 " + std::to_string(got.size()) +
                              " != " + std::to_string(want.size());
            Expect(false, msg.c_str());
            return;
        }
        for (size_t i = 0; i < want.size(); ++i) {
            if (got[i] != want[i]) {
                std::string msg = std::string(tag) + " 第 " + std::to_string(i) + " 行: got[" +
                                  got[i] + "] want[" + want[i] + "]";
                Expect(false, msg.c_str());
            }
        }
        Expect(true, tag);
    };
    // 七顶层（D1 顺序固定）× 两语言
    {
        static constexpr const char* kTopKeys[] = {"menu.file",     "menu.edit",
                                                   "menu.assets",   "menu.gameobject",
                                                   "menu.project",  "menu.window",
                                                   "menu.help"};
        static constexpr const char* kTopZh[] = {"文件", "编辑", "资源", "实体",
                                                 "项目", "窗口", "帮助"};
        static constexpr const char* kTopEn[] = {"File", "Edit", "Assets", "Entity",
                                                 "Project", "Window", "Help"};
        SetLanguage("zh-CN");
        size_t i = 0;
        for (const MenuNode& top : MenuTree()) {
            Expect(std::strcmp(top.labelKey, kTopKeys[i]) == 0, "顶层顺序（D1）");
            Expect(std::string(tr(top.labelKey)) == kTopZh[i], "顶层 zh 文案");
            ++i;
        }
        Expect(i == 7, "恰七顶层");
        SetLanguage("en");
        i = 0;
        for (const MenuNode& top : MenuTree())
            Expect(std::string(tr(top.labelKey)) == kTopEn[i++], "顶层 en 文案");
    }
    // D2 目标结构（窗口 = 开工追补核心 6）
    expectRows("文件 zh", menuEntries("menu.file", "zh-CN"),
               {"新建场景", "打开场景...", "最近场景", "──", "保存场景", "另存为...", "──",
                "新建项目...", "打开项目...", "最近项目", "──", "首选项…", "──", "退出"});
    expectRows("文件 en", menuEntries("menu.file", "en"),
               {"New Scene", "Open Scene...", "Recent Scenes", "──", "Save Scene",
                "Save As...", "──", "New Project...", "Open Project...", "Recent Projects",
                "──", "Preferences...", "──", "Exit"});
    expectRows("编辑 zh", menuEntries("menu.edit", "zh-CN"),
               {"撤销", "重做", "──", "复制", "粘贴", "复制实体", "删除", "──", "播放",
                "暂停", "单步"});
    expectRows("编辑 en", menuEntries("menu.edit", "en"),
               {"Undo", "Redo", "──", "Copy", "Paste", "Duplicate", "Delete", "──", "Play",
                "Pause", "Step"});
    expectRows("资源 zh", menuEntries("menu.assets", "zh-CN"),
               {"导入文件...", "重扫资源库", "清理孤儿 .meta…", "──", "新建脚本...",
                "新建瓦片集..."});
    expectRows("资源 en", menuEntries("menu.assets", "en"),
               {"Import File...", "Rescan Asset Library", "Sweep Orphan .meta...", "──",
                "New Script...", "New Tileset..."});
    expectRows("实体 zh", menuEntries("menu.gameobject", "zh-CN"),
               {"创建空实体", "创建精灵", "创建 UI Document…"});
    expectRows("实体 en", menuEntries("menu.gameobject", "en"),
               {"Create Empty Entity", "Create Sprite", "Create UI Document…"});
    expectRows("项目 zh", menuEntries("menu.project", "zh-CN"),
               {"重新编译脚本（热重载）", "构建…", "──", "项目设置…"});
    expectRows("项目 en", menuEntries("menu.project", "en"),
               {"Recompile Scripts (Hot Reload)", "Build...", "──", "Project Settings..."});
    expectRows("窗口 zh（核心 6 开工追补）", menuEntries("menu.window", "zh-CN"),
               {"核心", "Hierarchy", "Scene", "Game", "Inspector", "Assets", "Console", "──",
                "工具", "Animation", "AnimController", "TilePalette", "音频混音器",
                "Profiler", "Package"});
    expectRows("窗口 en（核心 6 开工追补）", menuEntries("menu.window", "en"),
               {"Core", "Hierarchy", "Scene", "Game", "Inspector", "Assets", "Console", "──",
                "Tools", "Animation", "AnimController", "TilePalette", "Audio Mixer",
                "Profiler", "Package"});
    expectRows("帮助 zh", menuEntries("menu.help", "zh-CN"), {"关于"});
    expectRows("帮助 en", menuEntries("menu.help", "en"), {"About"});

    // ---- 验收 4：创建命令消重（三处同源）----
    for (const char* id : kCreateCommandIds) {
        Expect(FindCommand(id) != nullptr, (std::string("创建命令在表：") + id).c_str());
        const auto rows = menuEntries("menu.gameobject", "zh-CN");
        bool inEntityMenu = false;
        for (const std::string& r : rows)
            inEntityMenu |= (r == tr(FindCommand(id)->labelKey));
        Expect(inEntityMenu, (std::string("创建命令在实体子树：") + id).c_str());
    }

    // ---- D5：快捷键显示串（chord 生成，文案表零字面量）----
#if defined(__APPLE__)
    Expect(FormatShortcut({kModCtrl, CmdKey::S}) == "⌘S", "D5 mac ⌘S");
    Expect(FormatShortcut({kModNone, CmdKey::Delete}) == "⌫", "D5 mac ⌫");
#else
    Expect(FormatShortcut({kModCtrl, CmdKey::S}) == "Ctrl+S", "D5 win Ctrl+S");
    Expect(FormatShortcut({kModNone, CmdKey::Delete}) == "Del", "D5 win Del");
#endif
    Expect(FormatShortcut({}).empty(), "D5 空 chord → 空串");
}
#endif // LEMON_EDITOR_CORE

void RunEditorTests() {
    TestMetaGuidRoundtrip();
    TestEditorMetaSanity();
#ifdef LEMON_EDITOR_CORE
    TestCsvTable();
#endif
#ifdef LEMON_EDITOR_CORE
    TestClipEdit();
#endif
#ifdef LEMON_EDITOR_CORE
    TestValidateAssetName();
#endif
#ifdef LEMON_EDITOR_CORE
    TestClipEventBounds();
#endif
#ifdef LEMON_EDITOR_CORE
    TestClipEventRemap();
#endif
#ifdef LEMON_EDITOR_CORE
    TestAnimSetAndClipIndex();
#endif
#ifdef LEMON_EDITOR_CORE
    TestControllerAndGraph();
#endif
#ifdef LEMON_EDITOR_CORE
    TestSnapshotStack();
#endif
#ifdef LEMON_EDITOR_CORE
    TestTableAssetImport();
#endif
#ifdef LEMON_EDITOR_CORE
    TestDebounceGatePending();
#endif
#ifdef LEMON_EDITOR_CORE
    TestEntityTreeArchive();
#endif
#ifdef LEMON_EDITOR_CORE
    TestScriptBoxArchive();
#endif
#ifdef LEMON_EDITOR_CORE
    TestSpriteGuidResolve();
#endif
#ifdef LEMON_EDITOR_CORE
    TestEditorContextPrefabOps();
#endif
#ifdef LEMON_EDITOR_CORE
    TestPlaySpawnPrefab();
#endif
#ifdef LEMON_EDITOR_CORE
    TestRecentScenesAliasSafety();
#endif
#ifdef LEMON_EDITOR_CORE
    TestProjectWizard();
#endif
#ifdef LEMON_EDITOR_CORE
    TestProjectWizardViewportCarry();
#endif
#ifdef LEMON_EDITOR_CORE
    TestEditorUsability();
#endif
#ifdef LEMON_EDITOR_CORE
    TestAutosaveRecovery();
#endif
#ifdef LEMON_EDITOR_CORE
    TestEditorScriptFieldUndo();
#endif
#ifdef LEMON_EDITOR_CORE
    TestTilesetUndoTrack();
#endif
#ifdef LEMON_EDITOR_CORE
    TestWheelZoom();
#endif
#ifdef LEMON_EDITOR_CORE
    TestTileBrush();
#endif
#ifdef LEMON_EDITOR_CORE
    TestTilemapLayerOps();
#endif
#ifdef LEMON_EDITOR_CORE
    TestTerrainLayerBrushNoop(); // M14 批②a：地形层笔刷 no-op + ClearLayer 按 kind
#endif
#ifdef LEMON_EDITOR_CORE
    TestLayerSelectionModel();
#endif
#ifdef LEMON_EDITOR_CORE
    TestItemModel();
#endif
#ifdef LEMON_EDITOR_CORE
    TestAssetFolderOps();
#endif
#ifdef LEMON_EDITOR_CORE
    TestIconPipeline();
    TestConsoleFilter();
#endif
#ifdef LEMON_EDITOR_CORE
    TestEditorAppearancePrefs();
    TestFontStackNegative();
#endif
#ifdef LEMON_EDITOR_CORE
    TestMenuCommandTable();
#endif
}

