// Lemon 引擎 — Play 三缓存构建实现（M7a 批④；见 PlayCaches.h 契约注记）。
// clip 帧解析沿用装载期口径（sheet GUID + cell → spriteId 的解析需要资产源；
// JSON 解析全部下沉 AnimAsset/TableAsset/ControllerAsset 的 Parse*Json 唯一实现
// ——批⑪ H2（review 2026-10-09）：本件原内联 clip 解析器是弱拷贝，坏字段类型
// 抛 type_error 穿透 = terminate，违反「坏档红字跳过不炸 Play」契约，已删除）。
#include "Assets/PlayCaches.h"

#include <algorithm>
#include <fstream>
#include <iterator> // make_move_iterator（批⑪ any 边前置编译）
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "Assets/AnimAsset.h"
#include "Assets/ControllerAsset.h"
#include "Assets/TableAsset.h"
#include "Assets/TilesetAsset.h" // M9 批②：ParseTilesetJson
#include "Core/Log.h"
#include "ECS/Scene.h"
#include "ECS/TerrainDerive.h" // M14 批②a：地形显示瓦全量派生
#include "ECS/Tilemap.h"
#include "ECS/World.h"

namespace lemon::assets {
namespace {

bool ReadFileText(const std::string& absPath, std::string& out) {
    std::ifstream f(absPath, std::ios::binary);
    if (!f) return false;
    out.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return true;
}
} // namespace

// ---- M5 批③：Play 世界 clip 表（.clip JSON → ClipTable；06 §2.2 / 03 §5）----
// 格式（M5.md §16.2 D2）：
//   { "schemaVersion": 1, "fps": 8, "loop": true,
//     "frames": [ {"sheet": "<guidHex>", "cell": 0}, ... ] }
// 帧引用 = 精灵表资产 GUID + 切片序号（行优先）——不直接存 spriteId（manifest 重排
// 不断链）。进 Play 时刻快照（同 PrefabCache 语义）。坏 clip 红字跳过：
// 实体 Animator2D.clipId 未命中表 → M2 纯计时回退（不炸）。
void BuildClipCache(ecs::World& world, const PlayCacheSource& src) {
    world.Clips().Clear();
    // 低 32 位碰撞告警（2026-09-29 复审 3b/3c）：ClipTable::Add 为 insert_or_assign
    // 静默后者胜——先在本侧去重告警（prefab 映射同款纪律），命中即提示作者
    // 改用手写模板外的生成 GUID 或等 M7 dense id 烘焙。
    std::unordered_set<uint32_t> seenClipIds;
    src.Each(AssetType::Clip, [&](uint64_t guid, const std::string& relPath,
                                  const std::string& absPath) {
        std::string text;
        if (!ReadFileText(absPath, text)) return;
        // 批⑪ H2（review 2026-10-09）：解析走 AnimAsset::ParseClipJson 唯一实现
        //（review 2026-10-02 #30 加固的类型预检版）——坏字段类型红字跳过不炸
        // Play。语义收紧两处随源解析器：坏 events 帧号越界 = 拒整 clip（原内联
        // 静默跳过该事件）；sheet 非 hex GUID = 拒（原由 FindSprite miss 兜住）。
        const ClipData clip = ParseClipJson(text);
        if (!clip.ok) {
            LEMON_WARN("clip 解析失败（%s）：%s——跳过", relPath.c_str(),
                       clip.error.c_str());
            return;
        }
        const float fps = clip.fps;
        const bool loop = clip.loopMode != 0; // ClipTable::Add 是 bool 面（PingPong
                                               // 档面按循环收；运行时权威在实体）
        std::vector<uint32_t> frames;
        bool ok = true;
        for (const ClipFrame& fr : clip.frames) {
            const IndexedEntry* sheet = src.FindSprite(fr.sheetGuid);
            // M6a 批② T3b-1：整图引用——未切片 sheet 的 cell 0 = 本体号（文件夹
            // 多单图动画，一帧一图）；切片表照旧 cell 界内连号
            uint32_t spriteId = 0;
            if (sheet && sheet->type == AssetType::Sprite) {
                if (sheet->Sliced())
                    spriteId = sheet->SliceSpriteId(fr.cell);
                else if (fr.cell == 0)
                    spriteId = sheet->spriteId;
            }
            if (spriteId == 0) {
                LEMON_WARN("clip 帧悬空（sheet 缺失/未切片且 cell≠0/cell 越界 %u）：%s 帧 %zu——跳过该 clip",
                           fr.cell, relPath.c_str(), frames.size());
                ok = false;
                break;
            }
            frames.push_back(spriteId);
        }
        if (!ok) return;
        // T3d 批③：帧事件表（ParseClipJson 已保证帧号界内、id 数值合法）
        std::vector<ecs::ClipEventDef> events;
        events.reserve(clip.events.size());
        for (const ClipEventEdit& ev : clip.events) {
            ecs::ClipEventDef d;
            d.frame = (uint16_t)ev.frame;
            d.id = (uint16_t)ev.id;
            d.val = ev.hasVal ? ev.val : 0.0f; // ⑬c：数值载荷（无 val 旧档 = 0）
            events.push_back(d);
        }
        const uint32_t clipId = (uint32_t)guid; // 低 32 位（映射约定同 prefabId）
        if (!seenClipIds.insert(clipId).second)
            LEMON_WARN("Play clip 表低 32 位碰撞：%s（guid %016llx）与先登记 clip 同 id "
                       "%08x——后者胜，先登记档被覆盖",
                       relPath.c_str(), (unsigned long long)guid, clipId);
        if (!world.Clips().Add(clipId, std::move(frames), fps, loop, std::move(events)))
            LEMON_WARN("clip 登记失败（空帧/fps 非法）：%s", relPath.c_str());
        else
            LEMON_LOG("Play clip 表：'%s' → id %08x（%zu 帧 @%.1ffps）", relPath.c_str(),
                      clipId, world.Clips().Find(clipId)->frames.size(), fps);
    });

    // ---- T3c 动画集（.ani → 集按名索引；EnterPlay 快照同语义，Play 中改不生效）。
    // Each() = relPath 升序 → 同段入多集/同集重名一律"路径序先到先得"，可复现。
    // 悬空段（clip 缺失/未登记）跳过不炸 Play；空集合法（脚本按名 miss = 报错）。
    std::unordered_set<uint32_t> seenSetIds; // F33：低 32 位碰撞告警（clip/controller
    // 同款纪律——RegisterSet 对碰撞集是静默段并入，两集内容无声混合）
    src.Each(AssetType::AnimSet, [&](uint64_t guid, const std::string& relPath,
                                     const std::string& absPath) {
        std::string text;
        if (!ReadFileText(absPath, text)) return;
        const AnimSetData set = ParseAnimSetJson(text);
        if (!set.ok) {
            LEMON_WARN("animset 解析失败：%s——%s", relPath.c_str(), set.error.c_str());
            return;
        }
        const uint32_t setId = (uint32_t)guid; // 低 32 位（clipId/prefabId 同款映射）
        if (!seenSetIds.insert(setId).second) {
            LEMON_WARN("Play 动画集低 32 位碰撞：%s（guid %016llx）与先登记集同 id "
                       "%08x——跳过后者（并入会两集段无声混合）",
                       relPath.c_str(), (unsigned long long)guid, setId);
            return;
        }
        std::vector<std::pair<std::string, uint32_t>> segs;
        std::unordered_set<std::string> seenNames;
        for (const AnimSetSeg& sg : set.segments) {
            if (!seenNames.insert(sg.name).second) {
                LEMON_WARN("animset 重名段（按名解析取先者）：%s「%s」", relPath.c_str(),
                           sg.name.c_str());
                continue;
            }
            if (!src.HasClip(sg.clipGuid)) {
                LEMON_WARN("animset 段悬空（clip 缺失/非 clip）：%s「%s」", relPath.c_str(),
                           sg.name.c_str());
                continue;
            }
            const uint32_t cid = (uint32_t)sg.clipGuid;
            if (!world.Clips().Find(cid)) {
                LEMON_WARN("animset 段未登记（clip 内容坏/空帧）：%s「%s」", relPath.c_str(),
                           sg.name.c_str());
                continue;
            }
            if (const uint32_t prevSet = world.Clips().SetOfClip(cid); prevSet != 0) {
                LEMON_WARN("animset 段已属其他集（按名归先集）：%s「%s」", relPath.c_str(),
                           sg.name.c_str());
                continue;
            }
            segs.emplace_back(sg.name, cid);
        }
        const size_t n = world.Clips().RegisterSet(setId, segs);
        LEMON_LOG("Play 动画集：'%s' → id %08x（%zu/%zu 段）", relPath.c_str(), setId, n,
                  set.segments.size());
    });
}

// ---- M6a 批② T3d：Play 世界状态机表（.controller JSON → ControllerTable；
// ADR-013 D1 决策层。进 Play 时刻快照（同 BuildClipCache 语义，Play 中改
// .controller 不生效）。坏 controller 红字跳过不炸 Play——实体 AnimGraph 绑定
// 未命中表 = AnimGraphSystem 旁路（不绑图的纯集绑定不受影响）。字符串形态
//（assets::ControllerData）编译为下标形态（ControllerDef：from/to/param 全部定序槽位，
// 运行时零字符串查找）。
void BuildControllerCache(ecs::World& world, const PlayCacheSource& src) {
    world.Controllers().Clear();
    std::unordered_set<uint32_t> seenControllerIds; // 低 32 位碰撞告警（复审 3b/3c）
    src.Each(AssetType::Controller, [&](uint64_t guid, const std::string& relPath,
                                        const std::string& absPath) {
        std::string text;
        if (!ReadFileText(absPath, text)) return;
        const ControllerData c = ParseControllerJson(text);
        if (!c.ok) {
            LEMON_WARN("controller 解析失败：%s——%s", relPath.c_str(), c.error.c_str());
            return;
        }
        ecs::ControllerDef def;
        def.states = c.states;
        def.entry = c.entry.empty() ? 0 : def.StateIndex(c.entry);
        if (def.entry < 0) def.entry = 0; // 解析已拦，防御手改档
        // 终态位图（批⑮a）：terminal 白名单 → states 序位图（缺省空 = 全非终态，
        // 旧行为逐位不变）
        def.terminal.assign(c.states.size(), 0);
        for (const std::string& term : c.terminal)
            if (const int32_t ti = def.StateIndex(term); ti >= 0)
                def.terminal[(size_t)ti] = 1; // 解析已拦悬空，防御手改档
        for (const ControllerParamEdit& p : c.params)
            def.params.push_back({p.name, (ecs::AnimParamKind)p.kind, p.def});
        // 批⑪ 求值序 = any 边（from="*"）先于状态边、组内保持文件序——编译期稳定
        // 前置（两遍收集）；无 any 边的档序与文件序逐位一致，AnimGraphSystem 单遍
        // 扫描即得"any 先评、首条命中即切"（ADR-013 D4 修订口径）
        std::vector<ecs::AnimTransitionDef> stateEdges;
        for (const ControllerTransitionEdit& t : c.transitions) {
            ecs::AnimTransitionDef td;
            td.from = t.from == kControllerAnyFrom
                          ? ecs::kAnimAnyFrom
                          : (uint16_t)def.StateIndex(t.from);
            td.to = (uint16_t)def.StateIndex(t.to);
            td.exitTime = t.exitTime;
            for (const ControllerCondEdit& cd : t.conds)
                td.conds.push_back({(uint16_t)def.ParamIndex(cd.param),
                                    (ecs::AnimCondOp)cd.op, cd.value});
            (t.from == kControllerAnyFrom ? def.transitions : stateEdges)
                .push_back(std::move(td));
        }
        def.transitions.insert(def.transitions.end(),
                               std::make_move_iterator(stateEdges.begin()),
                               std::make_move_iterator(stateEdges.end()));
        const uint32_t controllerId = (uint32_t)guid; // 低 32 位（同款映射约定）
        if (!seenControllerIds.insert(controllerId).second)
            LEMON_WARN("Play 状态机表低 32 位碰撞：%s（guid %016llx）与先登记 controller "
                       "同 id %08x——后者胜，先登记档被覆盖",
                       relPath.c_str(), (unsigned long long)guid, controllerId);
        if (!world.Controllers().Add(controllerId, std::move(def)))
            LEMON_WARN("controller 登记失败（空 states）：%s", relPath.c_str());
        else
            LEMON_LOG("Play 状态机：'%s' → id %08x（%zu 状态/%zu 过渡/%zu 参数）",
                      relPath.c_str(), controllerId,
                      world.Controllers().Find(controllerId)->states.size(),
                      world.Controllers().Find(controllerId)->transitions.size(),
                      world.Controllers().Find(controllerId)->params.size());
    });
}

// ---- M6a 批② T2：Play 世界配置表（.tab JSON → TableStore；ADR-012 D1）----
// 格式（Assets/TableAsset.h）：{ schemaVersion:1, name, rows[[]...] 全字符串格，第 0 行 =
// 列头 }。键 = 资产 GUID 低 32 位（clipId/prefabId 同款映射约定）。进 Play 时刻
// 快照（BuildClipCache 同语义）；坏表红字跳过不炸 Play（行×列×格字符上限归
// assets::ParseTableJson——超限即坏表）。Play 中改 .tab 不生效（表格区提示行已交代）。
void BuildTableCache(ecs::World& world, const PlayCacheSource& src) {
    world.Tables().Clear();
    std::unordered_set<uint32_t> seenTableIds; // 低 32 位碰撞告警（复审 3b/3c）
    src.Each(AssetType::Table, [&](uint64_t guid, const std::string& relPath,
                                   const std::string& absPath) {
        std::string text;
        if (!ReadFileText(absPath, text)) return;
        TableData t = ParseTableJson(text);
        if (!t.ok) {
            LEMON_WARN("表解析失败（%s）：%s——跳过", t.error.c_str(), relPath.c_str());
            return;
        }
        const uint32_t id = (uint32_t)guid; // 低 32 位（映射约定同 clipId）
        if (!seenTableIds.insert(id).second)
            LEMON_WARN("Play 表低 32 位碰撞：%s（guid %016llx）与先登记表同 id %08x"
                       "——后者胜，先登记档被覆盖",
                       relPath.c_str(), (unsigned long long)guid, id);
        const size_t rowCount = t.rows.size();
        const uint32_t colCount = t.Cols();
        if (!world.Tables().Add(id, std::move(t.rows))) {
            LEMON_WARN("表登记失败（空网格）：%s", relPath.c_str());
            return;
        }
        LEMON_LOG("Play 表：'%s' → id %08x（%zu 行 × %u 列）", relPath.c_str(), id,
                  rowCount, colCount);
    });
}

// ---- M9 批②：tilemap tileset 解析 + walkable/chunk 派生（ADR-021 D1/D5/S3）----
// M12 批③（ADR-027 D1/D5/D6）：逐层解析——每层独立 tileset / 快照 / chunk 代数；
// 单层失败只降级该层（红字带层名），合并 walkable 只算「碰撞 ∧ 启用 ∧ 已解析」层。
// 值域二级校验（批① D-①b 兑现）：场景 tiles 值 < tileset.tiles 数，哨兵 kNoTile
// 例外（ADR-027 D4）——档装载期只做结构校验，本函数 = 解析期第二级；越域 = 该层
// 拒载（原整图拒载）。瓦级 sprite 悬空 = 该层 resolved=true（该瓦不渲染，碰撞仍依
// solid——SpriteRefs 悬空不静默清零同款）。
// M14 批①：图集瓦片集走 sliceBase + i 连号（ADR-029 D7），越界 = 悬空降级。
// M14 批②a（ADR-029 D3）：层种类二分——普通层值域 / wedge 派生照旧；地形层断言
// terrains 尺寸、地形 id 越定义域即该层拒载（与瓦片越域同款），terrainDefs 按
// (level,id) 序快照 + displayLevels 全量派生（显示 chunk 代数按 DisplayChunkCounts）。
TilemapResolveStats ResolveTilemap(ecs::Scene& scene, const PlayCacheSource& src) {
    TilemapResolveStats st;
    ecs::TilemapData* tm = scene.Tilemap();
    if (!tm) return st;
    const size_t n = (size_t)tm->w * tm->h;
    tm->chunksX = (tm->w + ecs::kTilemapChunk - 1) / ecs::kTilemapChunk;
    tm->chunksY = (tm->h + ecs::kTilemapChunk - 1) / ecs::kTilemapChunk;
    const size_t chunkCount = (size_t)tm->chunksX * tm->chunksY;
    ++tm->resolveEpoch;

    // 资产路径表一次扫（逐层查 tileset；层数通常 <10，避免每层全量 Each）
    std::unordered_map<uint64_t, std::string> tilesetPaths;
    src.Each(AssetType::Tileset, [&](uint64_t guid, const std::string&,
                                     const std::string& abs) {
        tilesetPaths.emplace(guid, abs);
    });

    for (ecs::TilemapLayer& layer : tm->layers) {
        // M14 批②a：格数组按 kind 断言（地形层真值 = terrains；tiles 恒空）
        if (layer.kind == ecs::TilemapLayerKind::Terrain)
            LEMON_ASSERT(layer.terrains.size() == n,
                         "tilemap terrain grid must be sized by archive decode");
        else
            LEMON_ASSERT(layer.tiles.size() == n,
                         "tilemap layer grid must be sized by archive decode");
        // 重解析先落闸（失败不留旧解析态——派生快照全清，防旧 tileGroups 误用）
        layer.resolved = false;
        layer.tileSpriteIds.clear();
        layer.tileSolid.clear();
        layer.tileGroups.clear();
        layer.hasAutotile = false;
        layer.autotileGroup = 0;
        layer.maskToTile.clear();
        layer.emptyTile = UINT32_MAX;
        layer.chunkEpoch.clear();
        layer.terrainDefs.clear();
        layer.displayLevels.clear();

        const auto it = tilesetPaths.find(layer.tilesetGuid);
        std::string text;
        if (it == tilesetPaths.end() || !ReadFileText(it->second, text)) {
            ++st.danglingTileset;
            LEMON_WARN("tilemap 层 '%s'：tileset 资产查无/不可读（guid %016llx）——"
                       "该层不渲染不碰撞",
                       layer.name.c_str(), (unsigned long long)layer.tilesetGuid);
            continue;
        }
        const TilesetData ts = ParseTilesetJson(text);
        if (!ts.ok) {
            ++st.danglingTileset;
            LEMON_WARN("tilemap 层 '%s'：tileset 解析失败（guid %016llx）：%s——"
                       "该层不渲染不碰撞",
                       layer.name.c_str(), (unsigned long long)layer.tilesetGuid,
                       ts.error.c_str());
            continue;
        }
        bool outOfDomain = false;
        if (layer.kind == ecs::TilemapLayerKind::Terrain) {
            // M14 批②a：地形 id 值域（0 = 未设置，跳过）；按 id 升序下标表 + 二分
            //（D4 禁哈希表）——id 不在 ts.terrains 定义域 = 该层拒载（同瓦片越域）
            std::vector<std::pair<uint32_t, size_t>> defsById;
            defsById.reserve(ts.terrains.size());
            for (size_t i = 0; i < ts.terrains.size(); ++i)
                defsById.emplace_back(ts.terrains[i].id, i);
            std::sort(defsById.begin(), defsById.end(),
                      [](const std::pair<uint32_t, size_t>& a,
                         const std::pair<uint32_t, size_t>& b) { return a.first < b.first; });
            for (uint32_t id : layer.terrains) {
                if (id == 0) continue; // 未设置（D-②-11：空显示）
                const auto hit = std::lower_bound(
                    defsById.begin(), defsById.end(), id,
                    [](const std::pair<uint32_t, size_t>& e, uint32_t v) {
                        return e.first < v;
                    });
                if (hit != defsById.end() && hit->first == id) continue;
                outOfDomain = true;
                ++st.outOfDomain;
                LEMON_WARN("tilemap 层 '%s'：地形 id %u 越地形定义域——该层拒载",
                           layer.name.c_str(), id);
                break;
            }
        } else {
            for (uint32_t t : layer.tiles) {
                if (t == ecs::kNoTile) continue; // 哨兵 = 未画（D4）
                if (t >= ts.tiles.size()) {
                    outOfDomain = true;
                    ++st.outOfDomain;
                    LEMON_WARN("tilemap 层 '%s'：瓦片号 %u 越 tileset 值域（%zu tiles）——"
                               "该层拒载",
                               layer.name.c_str(), t, ts.tiles.size());
                    break;
                }
            }
        }
        if (outOfDomain) continue;

        // tileset 快照（scratch 单槽纪律：逐瓦拷贝后才可下次 FindSprite 调用）
        layer.tileSpriteIds.resize(ts.tiles.size());
        if (ts.hasSheet) {
            // M14 批①（ADR-029 D7）：整图瓦片集——瓦 i ≡ 图集第 i 格 → 切片连号
            // sliceBase + i；图集缺失 / i ≥ sliceCount = 该瓦悬空（走下方聚合计数降级）
            const IndexedEntry* sheet = src.FindSprite(ts.sheetGuid);
            if (sheet && (sheet->cellW != ts.cellW || sheet->cellH != ts.cellH))
                LEMON_WARN("tilemap 层 '%s'：tileset cell [%u,%u] ≠ 图集切片 [%u,%u]（手改档）——"
                           "渲染按 tilemap cell 缩放",
                           layer.name.c_str(), ts.cellW, ts.cellH, (uint32_t)sheet->cellW,
                           (uint32_t)sheet->cellH);
            for (size_t i = 0; i < ts.tiles.size(); ++i) {
                const uint32_t id = sheet ? sheet->SliceSpriteId((uint32_t)i) : 0;
                layer.tileSpriteIds[i] = id;
                if (id == 0) ++st.danglingSprites;
            }
        } else {
            for (size_t i = 0; i < ts.tiles.size(); ++i) {
                const IndexedEntry* e = src.FindSprite(ts.tiles[i].spriteGuid);
                layer.tileSpriteIds[i] = e ? e->spriteId : 0;
                if (!e) ++st.danglingSprites;
            }
        }
        if (layer.kind == ecs::TilemapLayerKind::Terrain) {
            // M14 批②a（ADR-029 D3）：地形定义快照按 (level 升序, id 升序)；显示瓦
            // 全量派生后逐级分配显示 chunk 代数（resolveEpoch 同源，消费侧 epoch 差
            // 判脏）；tileSolid/tileGroups/autotile/emptyTile 保持清空（仅普通层）
            std::vector<uint32_t> orderIdx(ts.terrains.size());
            for (size_t i = 0; i < orderIdx.size(); ++i) orderIdx[i] = (uint32_t)i;
            std::sort(orderIdx.begin(), orderIdx.end(), [&ts](uint32_t a, uint32_t b) {
                if (ts.terrains[a].level != ts.terrains[b].level)
                    return ts.terrains[a].level < ts.terrains[b].level;
                return ts.terrains[a].id < ts.terrains[b].id;
            });
            layer.terrainDefs.reserve(orderIdx.size());
            for (uint32_t i : orderIdx) {
                const TilesetTerrain& tr = ts.terrains[i];
                ecs::TerrainDefSnapshot snap;
                snap.id = tr.id;
                snap.level = tr.level;
                snap.blocking = tr.blocking;
                for (uint32_t c = 0; c < kTilesetTerrainCodes; ++c)
                    snap.tiles[c] = tr.tiles[c];
                layer.terrainDefs.push_back(snap);
            }
            ecs::DeriveTerrainDisplay(*tm, layer);
            uint32_t dcx = 0, dcy = 0;
            tm->DisplayChunkCounts(layer, dcx, dcy);
            const size_t dChunks = (size_t)dcx * dcy;
            for (ecs::TerrainDisplayLevel& dl : layer.displayLevels)
                dl.chunkEpoch.assign(dChunks, tm->resolveEpoch);
            layer.resolved = true;
            continue;
        }
        // 自动瓦片快照（落笔重算消费；tileGroups = 缺失邻居的连通判据）
        layer.tileSolid.resize(ts.tiles.size());
        layer.tileGroups.resize(ts.tiles.size());
        for (size_t i = 0; i < ts.tiles.size(); ++i) {
            layer.tileSolid[i] = ts.tiles[i].solid ? 1 : 0;
            layer.tileGroups[i] = ts.tiles[i].group;
        }
        layer.hasAutotile = ts.hasAutotile;
        layer.autotileGroup = ts.autotileGroup;
        layer.maskToTile = ts.maskToTile;
        layer.emptyTile = ts.hasEmpty ? ts.emptyTile : UINT32_MAX; // 遗留键快照
        layer.chunkEpoch.assign(chunkCount, tm->resolveEpoch);
        layer.resolved = true;
    }

    // 合并碰撞面（D5）。NavField 只在碰撞面真变时清（D5：改非碰撞层/拖序/重命名
    // 不重建流场）；首次解析 / 降级 / 恢复都走真变分支。
    const bool collisionChanged = tm->RebuildMergedWalkable();
    if (collisionChanged) tm->nav = ecs::NavField{};

    if (st.danglingSprites)
        LEMON_WARN("tilemap：%u 个瓦 sprite 引用悬空（该瓦不渲染，碰撞仍依 solid）",
                   st.danglingSprites);
    return st;
}

} // namespace lemon::assets
