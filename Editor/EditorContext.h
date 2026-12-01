// Lemon 编辑器 — 共享状态模型（M4.md §3.3 的 M4.1 形态）
// 唯一跨面板共享状态：面板间不互相 include，一律经 EditorApp 拿到这里。
// M4.3 增 playWorld/editSnapshot（Play 沙盒）；M4.4 增 assets（AssetDatabase）。
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "Assets/AssetDatabase.h"
#include "Assets/PrefabCache.h" // playPrefabs_（M7a 批③ 下沉引擎件）
#include "ECS/Entity.h"
#include "ECS/Scene.h"
#include "ECS/World.h"
#include "Interaction/TileBrush.h" // M9 批④：瓦片笔刷共享态/笔画变更集
#include "Renderer/ViewportFit.h"  // M13 批②：项目设计分辨率（ADR-028 D7）
#include "Scripting/ScriptFieldMeta.h" // 批③：字段描述表（ScriptFieldTypes 返回值）
#include "Tooling/UndoStack.h"

namespace lemon::scripting {
class ScriptHost;
}

namespace lemon::editor {

/// sprite 引用解析统计（M6a 批⓪ T2；OpenScene 聚合告警用）
struct SpriteRefStats {
    uint32_t danglingGuid = 0; // guid≠0 查无/missing（spriteId 保留旧值渲染）
    uint32_t backfilled = 0;   // 存量 guid=0 → 补写（保存后升级 guid 主键）
};

class EditorContext {
public:
    EditorContext();
    ~EditorContext();

    ecs::World& World() { return *world_; }
    /// 编辑数据（.scene 内容）；IO 一律走它
    ecs::Scene& EditScene() { return *scene_; }

    // ---- 资产库（M4.4；DB 归此处，GPU 缓存/导入器在 EditorApp——设备态不入 ctx）----
    AssetDatabase& Assets() { return assets_; }

    // ---- 项目设计分辨率（M13 批②；ADR-028 D7）----
    /// OpenProjectPipeline 装载 project.lemon viewport 写入；换/关项目回落默认
    ///（hasViewport=false = 旧行为：GameView 16:9、参考半高 360、dp 720）
    const renderer::ViewportSettings& ProjectViewport() const { return projectViewport_; }
    void SetProjectViewport(const renderer::ViewportSettings& vp) { projectViewport_ = vp; }

    // ---- C# 脚本装配通路（M4.4 内核 #7；host 由 EditorApp 装配后注入）----
    void SetScriptHost(scripting::ScriptHost* host) { scripts_ = host; }
    scripting::ScriptHost* Scripts() const { return scripts_; }
    /// 已注册脚本类型名（无 host/未加载 = 空）
    const std::vector<std::string>& ScriptTypeNames() const;
    /// 脚本字段描述表（M8.5 批③：manifest 结构化；无 host/未装载 = 空）
    const std::vector<scripting::ScriptTypeDesc>& ScriptFieldTypes() const;
    /// 袋内该类字段 JSON 原文（M8.5 批③ Undo 快照用；无袋/无条目 = 空串）
    std::string SnapshotScriptFields(ecs::Entity e, const char* className);
    /// 写回袋内该类字段 JSON 原文（空串 = 删条目；Undo 恢复用）
    void RestoreScriptFields(ecs::Entity e, const char* className, const std::string& json);
    int ResolveScriptTypeId(const char* className) const;
    /// 挂脚本（M6a 批⓪ 多槽：追加槽；同类型唯一入口闸——已有同类拒绝 + 告警；
    /// className 持久键，typeId 即时解析（无 host = -1））
    void AttachScript(ecs::Entity e, uint64_t assetGuid, const char* className);
    /// 换槽类型（Inspector 逐槽 combo）：与其他槽撞类型 = 拒绝返回 false
    bool SetSlotScript(ecs::Entity e, uint32_t slotIdx, uint64_t assetGuid,
                       const char* className);
    /// 移除槽（保序；count 归零 = 移除整个 ScriptBox 组件）
    void RemoveScriptSlot(ecs::Entity e, uint32_t slotIdx);
    /// 热重载换装后重装配（M4.5）：Edit 世界刷新 ScriptBox.typeId；Play 世界原位
    /// 换实例（AttachBehaviour → 新域 Awake/OnEnable + StateBag OnHotReloadIn）。
    /// 返回 Play 世界重装配实例数（未在 Play = 0）。
    int RefreshScriptsAfterReload();

    // ---- 场景 IO（M4.md §3.8）----
    /// 新建空场景（untitled；dirty=false）。清空当前 Scene 重建（World 不重建）。
    void NewScene();
    /// 打开 .scene；失败（文件缺失/解析失败）返回 false 且场景不动
    bool OpenScene(const std::string& path);
    /// 保存；path 为空 = 写 scenePath（无路径返回 false）。成功后 dirty=false。
    bool SaveScene(std::string path = "");
    const std::string& ScenePath() const { return scenePath_; }
    std::string SceneName() const; // 文件名或 "untitled"

    // ---- 最近场景（M4.8-b：File 菜单一键切回；.lemon/recent-scenes.json，≤5 去重）----
    const std::vector<std::string>& RecentScenes() const { return recentScenes_; }
    void LoadRecentScenes();                        // 开项目时调（OpenProjectPipeline）
    void RecordRecentScene(const std::string& path); // OpenScene 成功路径集中记

    // ---- 自动备份与崩溃恢复（§3.8 M4.5：5 分钟快照 + 启动 mtime 比对提示）----
    /// 每帧驱动：interval 秒且 dirty 且非 Play → 写 .lemon/autosave/<名>.scene（单份滚动）
    void TickAutosave(double nowSec, double intervalSec = 300.0);
    /// 立即快照（测试/手动触发共用；无项目根/空场景返回 false）
    bool AutoSaveNow();
    /// 恢复检测：autosave 新于磁盘 .scene（或 .scene 缺失而 autosave 在）→ 返回其路径
    std::string DetectAutosaveRecovery() const;
    /// 恢复 = 载入 autosave 内容但 scenePath 指向原 .scene、dirty 置位（用户决定落盘）
    bool OpenSceneRecovery(const std::string& autosavePath);
    /// 忽略并删除 = 丢弃该备份（只删 autosave 目录内的路径——防误删任意文件）。
    /// 普通忽略只关本会话弹窗不动文件：untitled 无盘档永新，下次启动仍会提示
    bool DiscardAutosave(const std::string& autosavePath);

    // ---- 实体操作（编辑器创建的实体恒带 guid + Meta + Transform2D）----
    ecs::Entity CreateEntity(const char* tag);
    ecs::Entity CreateSpriteEntity(const char* tag, uint32_t spriteId = 4); // 默认柠檬黄
    /// guid 版（生成器/模板链）：guid → 查表 spriteId 双写（查无 = id 0 + 告警，
    /// 实体仍建——比 FromAsset 宽容：模板链断资不炸，Inspector ⚠ 可见）
    ecs::Entity CreateSpriteEntityByGuid(const char* tag, uint64_t spriteGuid);
    /// 资产落地版：sprite 资产 GUID → spriteId（找不到/悬空 = Null + 红字）
    ecs::Entity CreateSpriteEntityFromAsset(const char* tag, uint64_t assetGuid, Vec2 pos);
    /// 深拷贝组件（注册表驱动 POD 复制）；副本 = 新根 + 新 guid；
    /// EntityRef 字段指向自身集合内的 → 置空（跨副本引用不猜）。子树不复制（M4.2 伴生）。
    ecs::Entity DuplicateEntity(ecs::Entity e);
    /// 删除实体树（含后代），清选择集中成员，dirty 置位
    void DestroyEntityTree(ecs::Entity e);

    // ---- Prefab 最小集（M4.md §3.9；.prefab = 实体子树 JSON，06 §4）----
    /// 选中实体导出为 Assets/Prefabs/<tag>.prefab + 挂 prefabId 回链；返回资产 GUID（0=败）
    uint64_t MakePrefabFrom(ecs::Entity e);
    /// .prefab 实例化（新 guid 集合 + prefabId 回链；pos 覆盖 root 本地位置）。
    /// Play 态（钩子/交互路径）含 scripts[] 树解析（引擎 PrefabCache::ResolveTreeScripts）
    ecs::Entity InstantiatePrefabAsset(uint64_t prefabGuid, Vec2 pos);
    /// 实例改动写回源资产
    bool ApplyPrefabInstance(ecs::Entity e);
    /// 回到源资产态（整体：destroy + 重建于原父之下）
    bool RevertPrefabInstance(ecs::Entity e);
    /// 断链成普通实体（仅 root prefabId 清零）
    void BreakPrefabInstance(ecs::Entity e);

    // ---- 选择集（末位 = 主选中；M4.md §3.3 双记 guid 在 Undo 接入时补）----
    std::vector<ecs::Entity>& Selection() { return selection_; }
    bool IsSelected(ecs::Entity e) const;
    void Select(ecs::Entity e, bool additive);
    void ClearSelection();
    /// 主选中（空选择 = Null）
    ecs::Entity Primary() const { return selection_.empty() ? ecs::Entity::Null() : selection_.back(); }
    /// 选择集裁剪（实体死亡后调用；按 Scene 当前代校验）
    void PruneSelection();

    // ---- 图层选中态（M12 批⑤a；ADR-027 D10）----
    /// 选中图层 = 活动图层 = 笔刷目标；与实体选中互斥（选层清实体，选实体清层）
    void SelectLayer(uint32_t layerId);
    uint32_t SelectedLayerId() const { return selectedLayerId_; }
    /// 有效活动层：选中层存活则用它，未选中/已失效回落首层；无图 = nullptr
    ecs::TilemapLayer* ActiveLayer();
    const ecs::TilemapLayer* ActiveLayer() const;
    uint32_t ActiveLayerId() const;
    /// 锁 = 会话态（不落盘、不入 Undo、不进 StateHash）；禁笔刷不禁选中/改名/排序
    bool LayerLocked(uint32_t layerId) const;
    void SetLayerLocked(uint32_t layerId, bool locked);

    // ---- 图层结构操作（M12 批⑤a/b；层级与检查器共用单一入口）----
    /// 建层（插线下段顶、整层哨兵、自动选中）；Play 中 false
    bool CreateTilemapLayer(const std::string& name, uint64_t tilesetGuid,
                            uint32_t* newId = nullptr);
    /// 复制层（源上方同段、新 id、名字自动唯一）；Play 中 false
    bool DuplicateTilemapLayer(uint32_t layerId, uint32_t* newId = nullptr);
    /// 删除层（非空/空都由调用方先确认；末层删除 = 清空 tilemap）；Play 中 false
    bool DeleteTilemapLayer(uint32_t layerId);
    bool RenameTilemapLayer(uint32_t layerId, const std::string& name);
    bool MoveTilemapLayerToSide(uint32_t layerId, bool above);
    bool MoveTilemapLayerWithin(uint32_t layerId, int delta);
    /// 拖序插到 beforeId 之前（0 = 表尾），沿用目标段（targetAbove）
    bool MoveTilemapLayerBefore(uint32_t layerId, uint32_t beforeId, bool targetAbove);
    /// 清空层（整层哨兵 + 合并碰撞面重导）；Play 中 false；已画 0 = false
    bool ClearTilemapLayer(uint32_t layerId);
    /// 启用（眼睛）：Play 中也生效（随 Stop 丢弃），Edit 中走结构轨
    bool SetTilemapLayerEnabled(uint32_t layerId, bool enabled);
    /// 参与碰撞：Play 中 false（检查器全部字段禁用）
    bool SetTilemapLayerCollision(uint32_t layerId, bool collision);
    /// 改 tileset：越界格回落未画并报数（R5）；Play 中 false
    bool SetTilemapLayerTileset(uint32_t layerId, uint64_t tilesetGuid, size_t tileCount);

    // ---- 帧节奏（非 Play：仅 Essential——销毁提交等；§3.3）----
    void TickEditor(float dt);
    /// Play 帧节奏：激活 World 完整 Step（固定步长；Pause 由调用方跳过本调用）
    void TickPlay(float dt);

    // ---- Play 沙盒（M4.md §3.4；进出 checklist 全项）----
    bool EnterPlay();          // 快照固化 → 建 playWorld/Load → 清 Undo/存选中（计时 t0）
    bool ExitPlay();           // 弃 playWorld → editScene ← Load(快照) 整体重建 → 恢复选中
    bool Playing() const { return playWorld_ != nullptr; }
    /// 激活视图（面板/提取统一读它：Play 中 = Play World，否则 = 编辑世界；§2.4）
    ecs::World& ActiveWorld() { return Playing() ? *playWorld_ : *world_; }
    ecs::Scene& ActiveScene() { return Playing() ? *playScene_ : *scene_; }
    /// 上次 Stop 校验：editScene 序列化 == 进 Play 前快照（逐字节；§3.4 验收 #5）
    bool LastExitVerified() const { return lastExitVerified_; }
    /// M8 ⑮d：Play 中动画族资产（.controller/.clip/.ani）磁盘变更被 watcher 捕获
    /// → 置位（RescanAssets 三条件过滤：Play 态 + IsAnimFamily + 本轮变更集）。
    /// 快照语义保留——当局不生效，AnimControllerPanel 顶部横幅提示"退 Play 后
    /// 生效"；EnterPlay/ExitPlay 清位（退 Play 快照重建自然消）。
    bool AnimHotChanged() const { return animHotChanged_; }
    void SetAnimHotChanged() { animHotChanged_ = true; }
    double LastEnterPlayMs() const { return lastEnterMs_; }
    double LastExitPlayMs() const { return lastExitMs_; }
    /// Play 中编辑落 Play World（决议 #5）—— dirty 不置位（Stop 即丢，不动编辑侧）

    // ---- 游戏存档 IO：实现已下沉 Engine/Assets/SaveStore（M7a 批③，编辑器与
    // lemon-game 共用）；EnterPlay/ExitPlay/ScriptHost saveFlush 钩子直调 ----

    // ---- 帧事件注册表注入（M8 批⑬）：DB → assets::AnimEventRegistry（进程级）。
    // 变更门 = 条目 guid+hash；Play 中冻结返回（BuildPlayTableCache 快照同语义
    // ——Play 期改表不生效，域线程只读 = 无并发写；Play 中漏掉的变更由 ExitPlay
    // 补注——冻结期不推进变更门记忆）----
    void RefreshAnimEventRegistry();
    /// 注册表变更门读数（批⑬b lint 缓存戳用：guid/hash 组合，未装载 = 0）
    uint64_t AnimEventTableStamp() const { return animEventsGuid_ * 0x9E3779B97F4A7C15ull ^ animEventsHash_; }

    // ---- Undo 双轨（§3.5；Play 中禁用）----
    UndoStack& Undo() { return undo_; }
    /// 组件字节快照（属性轨原料；guid 定位）
    std::vector<uint8_t> SnapshotComponent(ecs::Entity e, uint16_t compId);
    /// 按 guid 找实体（当前激活场景；找不到 = Null）
    ecs::Entity FindByGuid(uint64_t guid) const;
    /// 属性轨记录提交（before/after 组件字节；Undo/Redo 按 guid 找回）
    void PushPropertyUndo(const char* name, uint64_t guid, uint16_t compId,
                          std::vector<uint8_t> before, std::vector<uint8_t> after);
    /// 结构轨：op 前抓 before 快照 → 执行 op → 本调用抓 after 并入栈（场景 JSON 双快照）
    void PushStructuralUndo(const char* name, const std::string& beforeJson);
    /// 脚本字段轨（M8.5 批③）：袋条目 JSON 前后快照（比场景 JSON 轻——Inspector
    /// 拖拽类交互每字段一次，不走全场景序列化）；Play 中禁用
    void PushScriptFieldUndo(const char* name, uint64_t guid, const char* className,
                             std::string beforeJson, std::string afterJson);
    /// 结构轨辅助：当前激活场景 JSON（SceneArchive::Save）
    std::string SnapshotSceneJson();
    /// M9 批④：瓦片笔画轨——一次按下→松开 = 一条记录（净变化格集；D-④e）。
    /// Play 中禁用；应用时按当前 tileSolid 重导 walkable + 受影响 chunk 升序
    /// bump（不重解析 tileset，逐位还原）。M12 批⑤a：记录 layerId（多图层
    /// 不再错层回写；0 = 首层兼容）。
    void PushTilemapUndo(const char* name, uint32_t layerId,
                         std::vector<TileCellChange> changes);
    /// M14 批①（D-①-5，推翻 M9 S2 D-④f）：瓦片集资产轨——闭包持 guid + 前后两份
    /// 文件文本；apply = 写回对应文本 + 刷新资产库（钩子）+ ResolveTilemap。
    /// 资产级「写入即落盘」：不置场景 dirty；Play 中禁用；换场景 / EnterPlay 清栈
    /// 时记录随之丢弃（文件已是最新）。
    void PushTilesetUndo(const char* name, uint64_t tilesetGuid, std::string beforeText,
                         std::string afterText);
    /// 资产落盘后的刷新钩子（EditorApp 构造时装 RescanAssets——Undo 闭包在
    /// EditorContext 内写盘后须经它刷新 DB hash，面板缓存键才会失效重读）
    void SetAssetRescanHook(std::function<void()> hook) { assetRescanHook_ = std::move(hook); }
    /// M9 批④：TilePalette/SceneView 共享笔刷态（工具/选中瓦/目标/可见帧戳）
    TileBrushState& TileBrush() { return tileBrush_; }

    bool dirty = false; // 场景脏标记（Ctrl+S/关闭确认/状态栏 ●）
    /// 面板侧置脏唯一入口（批⑫ #30 收口）：规则 = Play 中编辑落 Play World
    ///（决议 #5），不动编辑侧脏标记（Stop 即丢）——面板一律调本函数，不得直写
    /// dirty = true（原散写点在 Play 可达路径上误报「有未保存更改」）
    void MarkSceneDirty() { dirty = !Playing(); }

    // ---- C# native 钩子入参形态（EditorApp 装进 SetEditorAssetHooks；M4.4 #8）----
    /// GUID hex（C# Assets.SpriteOf 参数）→ spriteId（0 = 无/悬空）
    uint32_t SpriteIdOfGuidHex(const char* hex) const;
    /// Play 世界 ScriptBox.className → typeId → AttachBehaviour（EnterPlay 装配；
    /// 批⑦ 起 Play 换场 afterBuild 钩子复用——单 registry，playScene_ 即目标场景）
    void ResolvePlayScripts();

    /// M9 批②：tilemap tileset 解析 + walkable/chunk 派生（引擎 ResolveTilemap
    /// 薄壳；一切场景全量装载后调用——OpenScene/EnterPlay/ExitPlay/Recovery/
    /// 结构Undo/换场 afterBuild。派生缓存不入档，快照重建必须重解析）
    void ResolveTilemap(ecs::Scene& s);

private:
    void BackfillGuids(); // 打开旧档（无 guid 字段）时补齐
    /// M6a 批⓪ T2：spriteGuid → spriteId 归一 + 存量回填（装载/恢复/Undo/Prefab 落地）
    SpriteRefStats ResolveSpriteRefs();
    std::string AutosavePathFor(const std::string& sceneStem) const; // .lemon/autosave/<stem>.scene
    // M5 批③：EnterPlay 建 clip 表（.clip JSON → (sheet guid, cell) 解析为 spriteId
    // 入 playWorld_->Clips()；进 Play 时刻快照——Play 中改 .clip 不生效）
    void BuildPlayClipCache();
    // M6a 批② T3d：EnterPlay 建状态机表（.controller JSON → 下标形态入
    // playWorld_->Controllers()；进 Play 时刻快照——Play 中改 .controller 不生效；
    // AnimGraphSystem 图评估消费，ADR-013 D1）
    void BuildPlayControllerCache();
    // M6a 批② T2：EnterPlay 建配置表（.tab JSON → 全字符串格网格入
    // playWorld_->Tables()，键 = 资产 GUID 低 32 位；进 Play 时刻快照——
    // Play 中改 .tab 不生效；C# Lemon.Table 读，ADR-012 D1）
    void BuildPlayTableCache();

    std::unique_ptr<ecs::World> world_;
    ecs::Scene* scene_ = nullptr;
    std::string scenePath_;
    renderer::ViewportSettings projectViewport_; // M13 批②：项目设计分辨率（默认无配置）
    std::vector<std::string> recentScenes_; // M4.8-b：最近场景（项目内记账）
    std::vector<ecs::Entity> selection_;
    uint32_t selectedLayerId_ = 0;              // 图层选中（0 = 无；与 selection_ 互斥）
    std::unordered_set<uint32_t> lockedLayers_; // 会话锁（不落盘；换场景清）
    AssetDatabase assets_;
    scripting::ScriptHost* scripts_ = nullptr;
    double lastAutosaveSec_ = 0.0; // 上次快照时刻（steady 秒；编辑动作不清零节拍）

    // Play 沙盒态
    std::unique_ptr<ecs::World> playWorld_;
    ecs::Scene* playScene_ = nullptr;
    std::string editSnapshot_;              // 进 Play 前全量快照（§3.4-1）
    std::vector<uint64_t> savedSelectionGuids_;
    assets::PrefabCache playPrefabs_; // M5 清障②（M7a 批③ 下沉引擎件；EnterPlay 建）
    bool lastExitVerified_ = false;
    double lastEnterMs_ = 0.0, lastExitMs_ = 0.0;
    // M8 批⑬：注册表注入变更门（条目 guid+hash；Play 冻结期不推进）
    uint64_t animEventsGuid_ = 0, animEventsHash_ = 0;
    bool animHotChanged_ = false; // M8 ⑮d：Play 态动画族热改横幅标志
    UndoStack undo_;
    std::function<void()> assetRescanHook_; // M14 批①：资产轨写盘后的 DB 刷新钩子
    TileBrushState tileBrush_; // M9 批④：瓦片笔刷态（面板写/SceneView 读）
};

} // namespace lemon::editor
