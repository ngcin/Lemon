// Lemon 编辑器 — EditorContext 实现（场景 IO / 实体操作 / 选择集）
#include <functional>
#include "EditorContext.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <unordered_set>

#include <nlohmann/json.hpp>

#include "Assets/PlayCaches.h" // assets::Build*Cache（Play 三缓存引擎本体；M7a 批④）
#include "Assets/AnimEventRegistry.h" // M8 批⑬：帧事件注册表注入（RefreshAnimEventRegistry）
#include "Assets/SpriteRefs.h" // assets::ResolveSpriteRefs（guid 归一引擎本体；M7a 批②）
#include "Assets/SaveStore.h"  // assets::SaveStore（Play 存档三通道；M7a 批③ 下沉件）
#include "Components/CoreComponents.h"
#include "Components/RenderComponents.h"
#include "ECS/SceneMembership.h" // StampSceneMembership（EnterPlay 初始打标，批⑥b F2）
#include "Core/Guid.h"
#include "Core/Log.h"
#include "ECS/ComponentRegistry.h"
#include "ECS/Hierarchy.h"
#include "Layers/TilemapLayerOps.h" // M12 批⑤a：图层结构操作单一入口
#include "Serialization/SceneArchive.h"
#include "Scripting/ScriptBox.h"
#include "Scripting/ScriptFieldBag.h"
#include "Scripting/ScriptHost.h"
#include "Systems/Systems.h"

namespace lemon::editor {
using ecs::RegisterAllComponents;
using ecs::SceneArchive;

namespace {
/// 路径规范化（2026-09-24 用户报告：最近场景同名重复——相对/绝对、冗余 ./ 段、
/// 符号链接等不同拼写在字符串精确去重下各成条目）。weakly_canonical 折叠上述
/// 形态；指向不存在文件的路径（最近档悬空）按最长存在前缀 + 词法归一，不失败。
/// 失败/空串兜底原串（调用方语义不变）。场景路径与最近记录统一走此口。
std::string CanonicalPath(const std::string& path) {
    if (path.empty()) return path;
    std::error_code ec;
    auto c = std::filesystem::weakly_canonical(path, ec);
    return ec ? path : c.string();
}
} // namespace

EditorContext::EditorContext() {
    RegisterAllComponents(); // 编辑器宿主进程内的注册表初始化（幂等）
    world_ = std::make_unique<ecs::World>(ecs::WorldDesc{.seed = 20260919ull});
    // 编辑世界只装 Essential（销毁提交）；Play 世界 M4.3 独立构建全量管线
    world_->Pipeline().AddSystem(std::make_unique<ecs::DestroyCommitSystem>());
    world_->Pipeline().ResolveOrder();
    scene_ = &world_->CreateScene("edit");
    world_->SetActiveScene(scene_);
}

EditorContext::~EditorContext() = default;

void EditorContext::NewScene() {
    // 清空重建经 SceneArchive 空档（Load 语义 = 清空目标 Scene 后重建；World 不动）
    static const char* kEmpty = R"({"schemaVersion":3,"name":"untitled","entities":[]})";
    SceneArchive::Load(*scene_, kEmpty);
    scenePath_.clear();
    selection_.clear();
    selectedLayerId_ = 0;
    lockedLayers_.clear();
    dirty = false;
    // 场景已换：结构轨快照都是旧场景的 JSON，Ctrl+Z 会把旧场景整体灌进新场景
    // （与 EnterPlay 的清栈同款；2026-09-24 审查发现 OpenScene/NewScene 漏配）
    undo_.Clear();
}

bool EditorContext::OpenScene(const std::string& path) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) {
        LEMON_WARN("打开场景失败：文件不存在 %s", path.c_str());
        return false;
    }
    std::string text((size_t)f.tellg(), '\0');
    f.seekg(0);
    f.read(text.data(), (std::streamsize)text.size());
    if (!SceneArchive::Load(*scene_, text)) {
        LEMON_WARN("打开场景失败：解析失败 %s", path.c_str());
        return false;
    }
    scenePath_ = CanonicalPath(path);
    selection_.clear();
    selectedLayerId_ = 0;
    lockedLayers_.clear();
    // 场景已换：旧场景的结构轨快照不得残留（Ctrl+Z 会把旧场景灌进当前场景）
    undo_.Clear();
    BackfillGuids();
    // M6a 批⓪ T2：guid → spriteId 归一（改名/移位/重开 id 重排不断链）+ 存量回填
    const SpriteRefStats st = ResolveSpriteRefs();
    ResolveTilemap(*scene_); // M9 批②：tilemap 派生重解析（装载全链同点）
    // 悬空引用聚合告警（2026-09-22 测试报告观察 6）：guid 悬空（资产被删/manifest
    // 丢失）∪ 存量数字号未登记 = 渲染静默缺失（"sprite 不显示"排查半天的第一案
    // 发现场）。装载期一次性列出计数，不逐实体刷屏。合法域 = 程序化页（< 基号）
    // ∪ DB 记账号（含切片区间与墓碑——源文件缺失走 Inspector ⚠，不在此重复报）。
    if (!assets_.ProjectRoot().empty()) {
        uint32_t dangling = 0;
        scene_->Each([&](ecs::Entity e) {
            if (const ecs::SpriteRenderer* sr = scene_->TryGet<ecs::SpriteRenderer>(e)) {
                if (sr->spriteGuid != 0) return; // guid 路径已由 st.danglingGuid 计
                const uint32_t id = sr->spriteId;
                if (id != 0 && id >= assets_.SpriteIdBase() &&
                    !assets_.SpriteIdRegistered(id)) // M5 批④：含切片区间（模板场景
                    ++dangling;                      // 引用 cell 号是常态，勿误报）
            }
        });
        if (st.danglingGuid || dangling)
            LEMON_WARN("场景装载：%u 个 spriteGuid 失效 + %u 个存量 spriteId 未登记"
                       "（渲染将缺失；Inspector sprite 槽重指可修）",
                       st.danglingGuid, dangling);
    }
    // 回填过 guid = 档内容已升级，保持 dirty 提示保存（下次装载不再回填）
    dirty = st.backfilled > 0;
    RecordRecentScene(scenePath_);
    LEMON_LOG("场景已打开：%s（%u 实体）", scenePath_.c_str(), scene_->AliveCount());
    return true;
}

// ------------------------------------------------ 最近场景（M4.8-b）----
void EditorContext::LoadRecentScenes() {
    recentScenes_.clear();
    const std::string& root = assets_.ProjectRoot();
    if (root.empty()) return;
    std::ifstream f(root + "/.lemon/recent-scenes.json", std::ios::binary);
    if (!f) return;
    try {
        nlohmann::json j = nlohmann::json::parse(f);
        for (const auto& e : j.at("scenes")) {
            if (!e.is_string()) continue;
            const std::string raw = e.get<std::string>();
            if (raw.empty()) continue; // 脏档清洗：自别名 UAF 曾写入空串
            const std::string p = CanonicalPath(raw); // 存量异形拼写折叠（相对/./.. 段）
            if (std::find(recentScenes_.begin(), recentScenes_.end(), p) != recentScenes_.end())
                continue; // 脏档清洗：重复条目保序留首见
            recentScenes_.push_back(p);
        }
    } catch (const std::exception&) {
        recentScenes_.clear(); // 坏档丢弃（下次保存重建）
    }
    if (recentScenes_.size() > 5) recentScenes_.resize(5);
}

void EditorContext::RecordRecentScene(const std::string& path) {
    if (path.empty() || assets_.ProjectRoot().empty()) return;
    // path 可能别名 recentScenes_ 自身元素（File→最近场景菜单直传引用）；
    // 下方 erase/insert 会毁掉该元素，必须先拷贝再动容器（否则 UAF：2026-09-22 崩溃案）
    const std::string p = path;
    recentScenes_.erase(std::remove_if(recentScenes_.begin(), recentScenes_.end(),
                                       [&](const std::string& e) { return e == p; }),
                        recentScenes_.end());
    recentScenes_.insert(recentScenes_.begin(), p); // 置顶
    if (recentScenes_.size() > 5) recentScenes_.resize(5);
    nlohmann::json j;
    j["scenes"] = recentScenes_;
    std::error_code ec;
    std::filesystem::create_directories(assets_.ProjectRoot() + "/.lemon", ec);
    std::ofstream f(assets_.ProjectRoot() + "/.lemon/recent-scenes.json",
                    std::ios::binary | std::ios::trunc);
    if (f) f << j.dump(2) << '\n';
}

bool EditorContext::SaveScene(std::string path) {
    if (path.empty()) {
        if (scenePath_.empty()) return false; // 无路径 = 需另存为
        path = scenePath_;
    }
    PruneSelection(); // 序列化前清死引用选中项
    std::string json = SceneArchive::Save(*scene_);
    if (!WriteFileAtomic(path, json.data(), json.size())) {
        LEMON_WARN("保存场景失败：写入中断 %s", path.c_str());
        return false;
    }
    scenePath_ = path;
    dirty = false;
    // 正常落盘后清掉同场景 autosave（避免下次启动误报"有较新快照"）
    std::error_code ec;
    std::filesystem::remove(AutosavePathFor(SceneName()), ec);
    LEMON_LOG("场景已保存：%s（%zu 字节）", path.c_str(), json.size());
    return true;
}

// ------------------------------------------------ 自动备份/崩溃恢复（§3.8）----
std::string EditorContext::AutosavePathFor(const std::string& sceneName) const {
    return assets_.ProjectRoot() + "/.lemon/autosave/" + sceneName;
}

void EditorContext::TickAutosave(double nowSec, double intervalSec) {
    if (nowSec - lastAutosaveSec_ < intervalSec) return;
    lastAutosaveSec_ = nowSec;
    if (!dirty || Playing()) return;       // §3.8：dirty 且非 Play 才写
    if (assets_.ProjectRoot().empty()) return; // 无项目根 = 无 .lemon/（临时场景）
    if (scene_->AliveCount() == 0) return; // 空场景无快照价值
    AutoSaveNow();
}

bool EditorContext::AutoSaveNow() {
    if (assets_.ProjectRoot().empty()) return false;
    std::error_code ec;
    std::filesystem::path dst = AutosavePathFor(SceneName());
    std::filesystem::create_directories(dst.parent_path(), ec);
    PruneSelection();
    std::string json = SceneArchive::Save(*scene_);
    std::ofstream f(dst, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(json.data(), (std::streamsize)json.size());
    LEMON_LOG("自动备份：%s（%zu 字节）", dst.string().c_str(), json.size());
    return true;
}

std::string EditorContext::DetectAutosaveRecovery() const {
    if (assets_.ProjectRoot().empty()) return {};
    const std::string as = AutosavePathFor(SceneName());
    std::error_code ec;
    if (!std::filesystem::exists(as, ec)) return {};
    // untitled 场景：autosave 在即有可恢复内容（无对照盘档）
    if (scenePath_.empty()) return as;
    const auto asT = std::filesystem::last_write_time(as, ec);
    if (ec) return {};
    const auto scT = std::filesystem::last_write_time(scenePath_, ec);
    if (ec || asT > scT) return as; // .scene 缺失（被删）也算可恢复
    return {};
}

bool EditorContext::OpenSceneRecovery(const std::string& autosavePath) {
    std::ifstream f(autosavePath, std::ios::binary | std::ios::ate);
    if (!f) return false;
    std::string text((size_t)f.tellg(), '\0');
    f.seekg(0);
    f.read(text.data(), (std::streamsize)text.size());
    if (!SceneArchive::Load(*scene_, text)) return false;
    // scenePath_ 保持指向原 .scene（untitled 则保持空）——落盘与否由用户决定
    selection_.clear();
    undo_.Clear(); // #77：整体替换场景 = 与 OpenScene/NewScene 同款清栈（旧栈指向
                   // 已被替换掉的实体集，Ctrl+Z 会把恢复前场景"复活"成残影混合态）
    BackfillGuids();
    ResolveSpriteRefs(); // M6a 批⓪ T2：autosave 可能来自旧进程（id 口径漂移）
    ResolveTilemap(*scene_); // M9 批②：恢复链重解析
    dirty = true;
    LEMON_LOG("已恢复自动备份（未落盘，Ctrl+S 保存 / 关闭确认丢弃）：%s", autosavePath.c_str());
    return true;
}

bool EditorContext::DiscardAutosave(const std::string& autosavePath) {
    // 只删 autosave 目录内的路径（弹窗路径由 DetectAutosaveRecovery 产出，但
    // 防御性收口：外部传入任意路径不得成为删除原语）
    const std::string dir = assets_.ProjectRoot() + "/.lemon/autosave/";
    if (autosavePath.rfind(dir, 0) != 0) return false;
    std::error_code ec;
    const bool removed = std::filesystem::remove(std::filesystem::path(autosavePath), ec);
    if (removed) LEMON_LOG("已丢弃自动备份（不再提示）：%s", autosavePath.c_str());
    return removed;
}

std::string EditorContext::SceneName() const {
    if (scenePath_.empty()) return "untitled.scene";
    size_t slash = scenePath_.find_last_of("/\\");
    return slash == std::string::npos ? scenePath_ : scenePath_.substr(slash + 1);
}

ecs::Entity EditorContext::CreateEntity(const char* tag) {
    // Play 态创建 = 落 play 世界（可见、随 Stop 丢弃，ADR-011 横幅口径）；原恒走
    // scene_（edit 世界）= Play 态创建不可见且 Stop 后残留
    ecs::Scene& s = ActiveScene();
    ecs::Entity e = s.Create();
    s.Emplace<ecs::Transform2D>(e);
    ecs::Meta& m = s.Emplace<ecs::Meta>(e);
    m.guid = GenerateGuid();
    ecs::CopyTag24(m.tag, tag); // UTF-8 边界对齐（长中文名半字符 = 存档期 316 崩）
    dirty = true;
    return e;
}

ecs::Entity EditorContext::CreateSpriteEntity(const char* tag, uint32_t spriteId) {
    ecs::Entity e = CreateEntity(tag);
    ecs::SpriteRenderer& sr = ActiveScene().Emplace<ecs::SpriteRenderer>(e); // 默认启用
    sr.spriteId = spriteId;
    return e;
}

ecs::Entity EditorContext::CreateSpriteEntityByGuid(const char* tag, uint64_t spriteGuid) {
    // guid/id 双写（M6a 批⓪ T2）：查无/悬空不炸——id=0 + guid 留底，Inspector ⚠ 可见
    const AssetEntry* entry = assets_.FindByGuid(spriteGuid);
    if (!entry || entry->missing || entry->type != AssetType::Sprite || entry->spriteId == 0) {
        LEMON_WARN("创建精灵：guid %016llx 未命中 sprite 资产（引用留底，重开项目后重解析）",
                   (unsigned long long)spriteGuid);
        entry = nullptr;
    }
    ecs::Entity e = CreateEntity(tag);
    ecs::SpriteRenderer& sr = ActiveScene().Emplace<ecs::SpriteRenderer>(e); // 默认启用
    sr.spriteGuid = spriteGuid;
    // 切片表默认 0 号 cell（T4 生成器惯例：首帧 = cell 0）；整图 = 本体号
    sr.spriteId = entry ? (entry->sliceCount > 0 ? entry->sliceBase : entry->spriteId) : 0;
    return e;
}

ecs::Entity EditorContext::CreateSpriteEntityFromAsset(const char* tag, uint64_t assetGuid,
                                                       Vec2 pos) {
    const AssetEntry* entry = assets_.FindByGuid(assetGuid);
    if (!entry || entry->missing || entry->type != AssetType::Sprite || entry->spriteId == 0) {
        LEMON_WARN("创建精灵失败：资产不存在或非 sprite（guid %016llx）",
                   (unsigned long long)assetGuid);
        return ecs::Entity::Null();
    }
    ecs::Entity e = CreateSpriteEntity(tag, entry->spriteId);
    ecs::Scene& s = ActiveScene();
    s.Get<ecs::Transform2D>(e).pos = pos;
    s.Get<ecs::SpriteRenderer>(e).spriteGuid = assetGuid; // M6a 批⓪ T2：双写
    return e;
}

// ------------------------------------------------------ 脚本装配（#7）----
const std::vector<std::string>& EditorContext::ScriptTypeNames() const {
    static const std::vector<std::string> kEmpty;
    return scripts_ ? scripts_->BehaviourTypeNames() : kEmpty;
}

const std::vector<scripting::ScriptTypeDesc>& EditorContext::ScriptFieldTypes() const {
    // M8.5 批③：manifest 结构化表（ScriptHost 侧惰性解析 + 同点位失效）；无宿主 =
    // 空表（Inspector 退化为"只有脚本槽，无字段面"）
    static const std::vector<scripting::ScriptTypeDesc> kEmpty;
    return scripts_ ? scripts_->ScriptFieldTypes() : kEmpty;
}

std::string EditorContext::SnapshotScriptFields(ecs::Entity e, const char* className) {
    const scripting::ScriptFieldBag* bag =
        ActiveScene().TryGet<scripting::ScriptFieldBag>(e);
    const char* j = scripting::FieldsJsonOf(bag, className);
    return j ? std::string(j) : std::string();
}

void EditorContext::RestoreScriptFields(ecs::Entity e, const char* className,
                                        const std::string& json) {
    ecs::Scene& s = ActiveScene();
    if (e.IsNull() || !s.Alive(e) || !className || !className[0]) return;
    scripting::ScriptFieldBag* bag = s.TryGet<scripting::ScriptFieldBag>(e);
    if (json.empty()) {
        if (!bag) return;
        scripting::RemoveEntry(*bag, className);
        if (bag->count == 0) s.Remove<scripting::ScriptFieldBag>(e);
    } else {
        if (!bag) bag = &s.Emplace<scripting::ScriptFieldBag>(e);
        if (!scripting::SetFieldsJson(*bag, className, json))
            LEMON_WARN("脚本字段 Undo 恢复失败（袋槽满）：'%s'", className);
    }
    dirty = true;
}

int EditorContext::ResolveScriptTypeId(const char* className) const {
    if (!scripts_ || !className || !className[0]) return -1;
    const auto& names = scripts_->BehaviourTypeNames();
    for (size_t i = 0; i < names.size(); ++i)
        if (names[i] == className) return (int)i;
    return -1;
}

void EditorContext::AttachScript(ecs::Entity e, uint64_t assetGuid, const char* className) {
    // Play 中经 Inspector 调用时句柄属 play 世界——恒走 scene_ = 拿 play 句柄戳
    // edit 世界（no-op 或 id 撞车暗改编辑侧；review 2026-10-02 #4，与
    // CreateEntity/DuplicateEntity 同一已修 bug 模式补齐）
    ecs::Scene& s = ActiveScene();
    if (e.IsNull() || !s.Alive(e)) return;
    const char* cls = className ? className : "";
    // M6a 批⓪ 决策 4：同类型唯一入口闸（Inspector 菜单已置灰，此处兜底 combo/
    // 程序化调用）；槽满拒绝。先查后建——不留空 count=0 组件。
    if (scripting::ScriptBox* box = s.TryGet<scripting::ScriptBox>(e)) {
        if (scripting::FindSlot(*box, cls) >= 0) {
            LEMON_WARN("同实体同类型脚本唯一：'%s' 已挂载，拒绝重复追加", cls);
            return;
        }
        if (!scripting::AppendSlot(*box, assetGuid, cls)) {
            LEMON_WARN("脚本槽满（%u）：拒绝追加 '%s'", scripting::kMaxScriptsPerEntity,
                       cls);
            return;
        }
    } else {
        scripting::ScriptBox& fresh = s.Emplace<scripting::ScriptBox>(e);
        scripting::AppendSlot(fresh, assetGuid, cls);
    }
    scripting::ScriptBox& sb = s.Get<scripting::ScriptBox>(e);
    sb.slots[sb.count - 1].typeId = ResolveScriptTypeId(cls);
    // Play 中挂载 = 落 play 世界并当帧挂活实例（05 §4"Play 中允许编辑、改动只落
    // Play World"；ResolvePlayScripts 只在 EnterPlay 跑一次，此处补挂与
    // RefreshScriptsAfterReload 同款解析）
    if (Playing() && scripts_ && sb.slots[sb.count - 1].typeId >= 0)
        scripts_->ResolveSlotBehaviour(ActiveWorld(), s, e, sb.count - 1,
                                       sb.slots[sb.count - 1].typeId);
    dirty = !Playing(); // Play 中编辑不动编辑侧脏标记（EditorContext.h 约定）
}

bool EditorContext::SetSlotScript(ecs::Entity e, uint32_t slotIdx, uint64_t assetGuid,
                                  const char* className) {
    // 同 AttachScript：句柄属 ActiveScene（review 2026-10-02 #4）
    ecs::Scene& s = ActiveScene();
    scripting::ScriptBox* sb =
        (e.IsNull() || !s.Alive(e)) ? nullptr : s.TryGet<scripting::ScriptBox>(e);
    if (!sb || slotIdx >= sb->count) return false;
    const char* cls = className ? className : "";
    for (uint32_t i = 0; i < sb->count; ++i) {
        if (i == slotIdx) continue;
        if (std::strcmp(sb->slots[i].className, cls) == 0) {
            LEMON_WARN("同实体同类型脚本唯一：'%s' 已在槽 %u，换类型拒绝", cls, i);
            return false;
        }
    }
    scripting::ScriptSlot& sl = sb->slots[slotIdx];
    sl.scriptGuid = assetGuid;
    std::memset(sl.className, 0, sizeof(sl.className));
    std::snprintf(sl.className, sizeof(sl.className), "%s", cls);
    sl.typeId = ResolveScriptTypeId(cls);
    sl.flags &= ~scripting::kScriptFlagDisabled;
    // Play 中换绑 = 换活实例（同 AttachScript 批挂；typeId 未注册则保持挂起，
    // 下次热重载再解析）
    if (Playing() && scripts_ && sl.typeId >= 0)
        scripts_->ResolveSlotBehaviour(ActiveWorld(), s, e, slotIdx, sl.typeId);
    dirty = !Playing();
    return true;
}

void EditorContext::RemoveScriptSlot(ecs::Entity e, uint32_t slotIdx) {
    // 同 AttachScript：句柄属 ActiveScene（review 2026-10-02 #4）
    ecs::Scene& s = ActiveScene();
    if (e.IsNull() || !s.Alive(e)) return;
    scripting::ScriptBox* sb = s.TryGet<scripting::ScriptBox>(e);
    if (!sb || slotIdx >= sb->count) return;
    // M8.5 批②：字段袋随槽走（删了脚本值还在 = 同名再挂复活旧值；改名期字段的
    // 原文保留是"同槽改类名"语义，不是"删槽"语义）
    if (scripting::ScriptFieldBag* bag = s.TryGet<scripting::ScriptFieldBag>(e)) {
        scripting::RemoveEntry(*bag, sb->slots[slotIdx].className);
        if (bag->count == 0) s.Remove<scripting::ScriptFieldBag>(e);
    }
    scripting::RemoveSlot(*sb, slotIdx);
    if (sb->count == 0) s.Remove<scripting::ScriptBox>(e);
    dirty = !Playing();
}

uint32_t EditorContext::SpriteIdOfGuidHex(const char* hex) const {
    const AssetEntry* e = assets_.FindByGuid(AssetDatabase::HexToGuid(hex));
    return e && !e->missing ? e->spriteId : 0;
}

void EditorContext::ResolvePlayScripts() {
    if (!scripts_ || !playScene_) return;
    // M6a 批⓪：逐槽解析（typeId=-1 待解析 → className 映射 → 原位落号挂实例）
    // M8.5 批②：袋内字段原文透传（快照已带 scripts[].fields，Awake 前落值）
    playScene_->Each([this](ecs::Entity e) {
        scripting::ScriptBox* sb = playScene_->TryGet<scripting::ScriptBox>(e);
        if (!sb) return;
        const scripting::ScriptFieldBag* bag =
            playScene_->TryGet<scripting::ScriptFieldBag>(e);
        for (uint32_t i = 0; i < sb->count; ++i) {
            scripting::ScriptSlot& s = sb->slots[i];
            if (s.typeId >= 0) continue;
            int id = ResolveScriptTypeId(s.className);
            if (id < 0) {
                LEMON_WARN("Play 装配：脚本类型未注册（跳过）'%s'", s.className);
                continue;
            }
            scripts_->ResolveSlotBehaviourEx(*playWorld_, *playScene_, e, i, id,
                                             scripting::FieldsJsonOf(bag, s.className));
        }
    });
}

int EditorContext::RefreshScriptsAfterReload() {
    if (!scripts_) return 0;
    // Edit 世界：只刷 typeId（编辑器不 tick；EnterPlay 时本就按 className 解析）
    scene_->Each([this](ecs::Entity e) {
        if (scripting::ScriptBox* sb = scene_->TryGet<scripting::ScriptBox>(e))
            for (uint32_t i = 0; i < sb->count; ++i)
                sb->slots[i].typeId = ResolveScriptTypeId(sb->slots[i].className);
    });
    if (!playScene_) return 0;
    // Play 世界：原位换实例——ResolveSlotBehaviour 走新域 scripts_attach
    //（Behaviours.Attach → Awake/OnEnable → 同 (类名,实体) StateBag → OnHotReloadIn）
    int n = 0;
    playScene_->Each([this, &n](ecs::Entity e) {
        scripting::ScriptBox* sb = playScene_->TryGet<scripting::ScriptBox>(e);
        if (!sb) return;
        const scripting::ScriptFieldBag* bag =
            playScene_->TryGet<scripting::ScriptFieldBag>(e);
        for (uint32_t i = 0; i < sb->count; ++i) {
            scripting::ScriptSlot& s = sb->slots[i];
            if (!s.className[0]) continue;
            int id = ResolveScriptTypeId(s.className);
            if (id < 0) {
                LEMON_WARN("热重载：脚本类型未注册（保持挂起）'%s'", s.className);
                continue;
            }
            // M8.5 批②：Play 世界重挂同样带袋内值（批⑤ 再叠 StateBag 保值，
            // 届时"实例现值 > 袋内编辑值"的优先级在 CaptureForHotReload 侧定）
            scripts_->ResolveSlotBehaviourEx(*playWorld_, *playScene_, e, i, id,
                                             scripting::FieldsJsonOf(bag, s.className));
            ++n;
        }
    });
    return n;
}

// ------------------------------------------------------ Prefab（§3.9）----
uint64_t EditorContext::MakePrefabFrom(ecs::Entity e) {
    // 句柄属 ActiveScene（review 2026-10-02 #4；UI 入口在 Play 中置灰，此处为
    // 程序化调用的同款世界路由防线）
    ecs::Scene& s = ActiveScene();
    if (e.IsNull() || !s.Alive(e)) return 0;
    const ecs::Meta* m = s.TryGet<ecs::Meta>(e);
    const std::string tag = m && m->tag[0] ? m->tag : "entity";
    std::string json = SceneArchive::SaveEntityTree(s, e);
    if (json.empty()) return 0;

    // 落盘根级 Prefabs/<tag>.prefab（06 §1；M4.5 起随向导统一根级目录）重名自动 -2/-3…
    std::string rel = "Prefabs/" + tag + ".prefab";
    for (int i = 2; assets_.FindByPath(rel); ++i)
        rel = "Prefabs/" + tag + "-" + std::to_string(i) + ".prefab";
    std::string abs = assets_.ProjectRoot() + "/" + rel;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(abs).parent_path(), ec);
    std::ofstream f(abs, std::ios::binary | std::ios::trunc);
    if (!f) {
        LEMON_WARN("Prefab 导出失败：无法写入 %s", abs.c_str());
        return 0;
    }
    f << json;
    assets_.Rescan();
    assets_.SaveManifest();
    const AssetEntry* entry = assets_.FindByPath(rel);
    if (!entry) {
        LEMON_WARN("Prefab 导出后登记失败：%s", rel.c_str());
        return 0;
    }
    s.Get<ecs::Meta>(e).prefabId = entry->guid; // 回链（§3.9）
    dirty = !Playing();
    LEMON_LOG("Prefab 化：%s → %s（guid %016llx）", tag.c_str(), rel.c_str(),
              (unsigned long long)entry->guid);
    return entry->guid;
}

ecs::Entity EditorContext::InstantiatePrefabAsset(uint64_t prefabGuid, Vec2 pos) {
    const AssetEntry* entry = assets_.FindByGuid(prefabGuid);
    if (!entry || entry->missing || entry->type != AssetType::Prefab) {
        LEMON_WARN("Prefab 实例化失败：资产不存在（guid %016llx）",
                   (unsigned long long)prefabGuid);
        return ecs::Entity::Null();
    }
    std::ifstream f(assets_.AbsolutePath(*entry), std::ios::binary);
    if (!f) return ecs::Entity::Null();
    std::string json((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    ecs::Scene& s = ActiveScene(); // Play 中脚本 Instantiate.Prefab 落 Play World
    const uint32_t aliveBefore = s.AliveCount(); // #79：日志记本次 spawn 数（非全场景）
    ecs::Entity root = assets::PrefabCache::InstantiateJson(s, json, prefabGuid, pos);
    if (root.IsNull()) return root;
    // 批③d-2：Play 态 spawn 的 prefab 若带 scripts[]，槽实例在此挂载——与
    // EnterPlay 装配同款解析（LoadEntityTree 只落槽不建实例；Unity Instantiate
    // 重放 behaviour 的等价路径。首例消费者 = vs 模板 Player.prefab 重开重挂；
    // 此前运行时 spawn 的 prefab 均无脚本，该路径从未被走过）。M7a 批③ 起
    // 引擎 PrefabCache::ResolveTreeScripts（编辑器/lemon-game 共用）
    if (Playing() && scripts_)
        assets::PrefabCache::ResolveTreeScripts(ActiveWorld(), s, root, *scripts_);
    // M6a 批⓪ T2：编辑态落地才解析（prefab 档可能带跨进程/改名后漂移 id）→
    // 整场归一（回填标 dirty）。Play 态 = 树域归一（td-render-fix 2026-11-16：
    // 「同进程 id 即真值」对生成器 authored prefab（guid 真源 id=0）与跨进程
    // 漂移档不成立——spawn 点子树归一，SetSpawnFn 桥同款）
    if (Playing())
        assets::ResolveTreeSpriteRefs(s, assets_, root);
    else
        ResolveSpriteRefs();
    dirty = !Playing(); // Play 中 = 落 Play World，不动编辑侧脏标记（决议 #5）
    LEMON_LOG("Prefab 实例化：%s（%u 实体）", entry->relPath.c_str(),
              s.AliveCount() - aliveBefore);
    return root;
}

// ---- M5 清障②：Play 世界 SpawnFn 桥（Spawner/Shooter 的 prefabId → 资产实例化）----
// 约定：Spawner.prefabId / Shooter.projectileId 的 uint32 = prefab 资产 GUID 低 32 位
// （03 §69 组件 schema 恒 uint32；M7 烘焙引入 dense id 表时同语义替换）。进 Play 时
// 一次性建映射 + 文本缓存（Play 世界 = 进 Play 时刻快照，资产变更不追——与
// editSnapshot_ 同语义）。性能边界：每次 spawn 仍 parse JSON（小树几十 µs 级），
// 怪海爆发期可用；物化模板 + 池拷贝是 03 §10 对象池的正式工作，bench-survivor
// 实测不及格再升级。M7a 批③ 起缓存本体 = 引擎 assets::PrefabCache（编辑器/
// lemon-game 共用；编辑态源适配器在下方 EnterPlay 现场）。
namespace {
// AssetDatabase → PrefabCache 的源适配器（SpriteRefSource 双实现同款纪律）
class DbPrefabSource final : public assets::PrefabSource {
public:
    explicit DbPrefabSource(const AssetDatabase& db) : db_(db) {}
    void EachPrefab(const std::function<bool(uint64_t guid, const std::string& absPath)>& fn)
        const override {
        for (const AssetEntry& e : db_.Entries()) {
            if (e.type != AssetType::Prefab || e.missing) continue;
            if (!fn(e.guid, db_.AbsolutePath(e))) return;
        }
    }

private:
    const AssetDatabase& db_;
};
} // namespace

// ---- Play 世界三缓存（M5 批③ / M6a 批② T3c·T3d·T2）----
// 本体 = 引擎 assets::{BuildClipCache,BuildControllerCache,BuildTableCache}（M7a 批④
// 下沉，lemon-game 共用——日志字符串与宽容度逐字节保留）；本文件只剩源适配器 +
// 三薄壳。格式与快照语义注记随本体迁 Engine/Assets/PlayCaches.cpp。
namespace {
// AssetDatabase → PlayCacheSource 适配器（DbPrefabSource 同款纪律；FindSprite 为
// scratch 单槽——SpriteRefSource 的 DbSpriteRefSource 实现同口径）
class DbPlayCacheSource final : public assets::PlayCacheSource {
public:
    explicit DbPlayCacheSource(const AssetDatabase& db) : db_(db) {}
    void Each(AssetType type,
              const std::function<void(uint64_t guid, const std::string& relPath,
                                       const std::string& absPath)>& fn) const override {
        for (const AssetEntry& e : db_.Entries()) {
            if (e.type != type || e.missing) continue;
            fn(e.guid, e.relPath, db_.AbsolutePath(e));
        }
    }
    const assets::IndexedEntry* FindSprite(uint64_t guid) const override {
        const AssetEntry* e = db_.FindByGuid(guid);
        if (!e || e->missing || e->type != AssetType::Sprite) return nullptr;
        assets::IndexedEntry& v = scratch_;
        v = {};
        v.guid = e->guid;
        v.relPath = e->relPath;
        v.type = AssetType::Sprite;
        v.spriteId = e->spriteId;
        v.cellW = e->cellW;
        v.cellH = e->cellH;
        v.gridCols = e->gridCols;
        v.gridRows = e->gridRows;
        v.sliceBase = e->sliceBase;
        v.sliceCount = e->sliceCount;
        return &v;
    }
    bool HasClip(uint64_t guid) const override {
        const AssetEntry* e = db_.FindByGuid(guid);
        return e && !e->missing && e->type == AssetType::Clip;
    }

private:
    const AssetDatabase& db_;
    mutable assets::IndexedEntry scratch_;
};
} // namespace

void EditorContext::BuildPlayClipCache() {
    const DbPlayCacheSource src(assets_);
    assets::BuildClipCache(*playWorld_, src);
}

void EditorContext::BuildPlayControllerCache() {
    const DbPlayCacheSource src(assets_);
    assets::BuildControllerCache(*playWorld_, src);
}

void EditorContext::BuildPlayTableCache() {
    const DbPlayCacheSource src(assets_);
    assets::BuildTableCache(*playWorld_, src);
}

// M9 批②：tilemap 解析薄壳（定义须在 DbPlayCacheSource 后——同三缓存薄壳位）。
// 无项目 = 无资产源可解析（ResolveSpriteRefs 同款守卫）；无 tilemap = 引擎 no-op。
void EditorContext::ResolveTilemap(ecs::Scene& s) {
    if (assets_.ProjectRoot().empty()) return;
    const DbPlayCacheSource src(assets_);
    assets::ResolveTilemap(s, src); // 分级红字归引擎（D-②b 聚合计数）
}

void EditorContext::RefreshAnimEventRegistry() {
    // M8 批⑬：Assets/Tables/anim-events.tab → assets::AnimEventRegistry（进程级，
    // ScriptHost 低频桥 + AnimationPanel 显示面共读）。列契约/行级冲突/id 漂移
    // 告警归引擎侧；此处只管寻址（折叠路径）+ 变更门 + Play 冻结。缺表 = 清空
    //（裸 id 模式保底）；坏表 = 引擎整表拒 + 红字（编辑器降级显 #N（未命名））。
    if (Playing()) return; // 快照语义：Play 中不推进（变更门记忆不消耗，ExitPlay 补注）
    const AssetEntry* e = assets_.FindByPathFold(assets::kAnimEventTableRelPath);
    const uint64_t guid = e && !e->missing ? e->guid : 0;
    const uint64_t hash = e && !e->missing ? e->hash : 0;
    if (guid == animEventsGuid_ && hash == animEventsHash_) return; // 未变
    animEventsGuid_ = guid;
    animEventsHash_ = hash;
    std::string text;
    if (e && !e->missing) {
        std::ifstream f(assets_.AbsolutePath(*e), std::ios::binary);
        text.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    }
    std::string err;
    if (!assets::SetAnimEventTable(text, &err) && !err.empty())
        LEMON_WARN("帧事件注册表拒绝（%s）：%s——裸 id 模式（打点显 #N（未命名））",
                   assets::kAnimEventTableRelPath, err.c_str());
}

bool EditorContext::ApplyPrefabInstance(ecs::Entity e) {
    // 句柄属 ActiveScene（review 2026-10-02 #4）：原恒走 scene_ = Play 中 Apply 拿
    // play 句柄戳 edit 世界，id 撞车时把撞号实体的子树写进 .prefab 资产文件
    //（Stop 重建无法回滚的持久数据丢失）
    ecs::Scene& s = ActiveScene();
    if (e.IsNull() || !s.Alive(e)) return false;
    const ecs::Meta* m = s.TryGet<ecs::Meta>(e);
    const AssetEntry* entry = m ? assets_.FindByGuid(m->prefabId) : nullptr;
    if (!entry || entry->missing) {
        LEMON_WARN("Apply 失败：prefab 资产缺失（guid %016llx）",
                   (unsigned long long)(m ? m->prefabId : 0));
        return false;
    }
    std::string json = SceneArchive::SaveEntityTree(s, e);
    if (!WriteFileAtomic(assets_.AbsolutePath(*entry), json.data(), json.size()))
        return false; // F-04：原子写——Apply 中断不再截断源 Prefab 资产
    LEMON_LOG("Prefab Apply：实例写回 %s", entry->relPath.c_str());
    return true;
}

bool EditorContext::RevertPrefabInstance(ecs::Entity e) {
    // 同 Apply：句柄属 ActiveScene（review 2026-10-02 #4）
    ecs::Scene& s = ActiveScene();
    if (e.IsNull() || !s.Alive(e)) return false;
    const ecs::Meta* m = s.TryGet<ecs::Meta>(e);
    const AssetEntry* entry = m ? assets_.FindByGuid(m->prefabId) : nullptr;
    if (!entry || entry->missing) return false;
    std::ifstream f(assets_.AbsolutePath(*entry), std::ios::binary);
    if (!f) return false;
    std::string json((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    // F-04：销毁旧树前先整档预验——坏 JSON/结构错直接拒绝，不再出现"旧树已毁、
    // 新树解析失败"的不可回滚中间态（LoadEntityTree 内部再解析一次，双验代价可忽略）
    {
        const nlohmann::json pre = nlohmann::json::parse(json, nullptr, false);
        if (pre.is_discarded() || !pre.contains("entities") || !pre.at("entities").is_array()) {
            LEMON_WARN("Prefab Revert 失败：源资产损坏 %s", entry->relPath.c_str());
            return false;
        }
    }

    const ecs::Hierarchy* h = s.TryGet<ecs::Hierarchy>(e);
    const ecs::Entity parent = h ? h->parent : ecs::Entity::Null();
    // guid/prefabId 都按值保存：下方销毁 + LoadEntityTree 都可能使 Meta 池扩容搬移，
    // 旧指针 m 在 rm->prefabId = m->prefabId 处即悬空（keepGuid 同理，2026-09-24 审查）
    const uint64_t keepGuid = m ? m->guid : 0; // Revert 保持实例自身 guid（选中集/引用找回）
    const uint64_t keepPrefabId = m ? m->prefabId : 0;
    SceneDestroyEntityTree(s, e);
    // 立即提交销毁（review 2026-10-02 #4/#10）：两阶段队列不清则①重建实体与待删
    // 实体并存到帧末（Hierarchy 闪烁）②调用方随后的结构轨 after 快照含待删实体
    // → Redo 复活（smoke-ui 实录事故的 Revert 路径漏修）
    s.CommitDestroys();
    ecs::Entity root = SceneArchive::LoadEntityTree(s, json);
    if (root.IsNull()) return false;
    if (ecs::Meta* rm = s.TryGet<ecs::Meta>(root)) {
        rm->prefabId = keepPrefabId;
        if (keepGuid) rm->guid = keepGuid;
    }
    if (!parent.IsNull()) SceneSetParent(s, root, parent);
    PruneSelection();
    Select(root, false);
    dirty = !Playing();
    LEMON_LOG("Prefab Revert：实例回到源资产态 %s", entry->relPath.c_str());
    return true;
}

void EditorContext::BreakPrefabInstance(ecs::Entity e) {
    // 同 Apply：句柄属 ActiveScene（review 2026-10-02 #4）
    ecs::Scene& s = ActiveScene();
    if (e.IsNull() || !s.Alive(e)) return;
    if (ecs::Meta* m = s.TryGet<ecs::Meta>(e); m && m->prefabId) {
        m->prefabId = 0;
        dirty = !Playing();
        LEMON_LOG("Prefab Break：断链成普通实体");
    }
}

ecs::Entity EditorContext::DuplicateEntity(ecs::Entity e) {
    // Play 态复制落 play 世界（与 Create 同口径；句柄 e 属 ActiveScene，经 edit 世界
    // 的 SaveEntityTree 轻 = 越池访问/错复制）
    ecs::Scene& s = ActiveScene();
    if (e.IsNull() || !s.Alive(e)) return ecs::Entity::Null();
    // C8：整子树复制——走 CopySelection/PasteClipboard 同一 SaveEntityTree/
    // LoadEntityTree 链（组件全量、子树内 EntityRef 重映射/跨树置空、guid 全换新）。
    // 此前只平移单实体组件表（"Hierarchy 不复制"），父子链 Ctrl+D 只得根。
    // 副本原位（对齐 Unity Ctrl+D；粘贴的 +24/+24 防叠偏移不在此路径）
    const std::string tree = ecs::SceneArchive::SaveEntityTree(s, e);
    ecs::Entity copy = ecs::SceneArchive::LoadEntityTree(s, tree);
    if (!copy.IsNull()) dirty = true;
    return copy;
}

void EditorContext::DestroyEntityTree(ecs::Entity e) {
    // Play 态删除作用于 play 世界（选中句柄来自 ActiveScene；原恒走 scene_ = 拿
    // play 句柄戳 edit 世界，no-op 或 id 撞车错删）
    ecs::Scene& s = ActiveScene();
    if (e.IsNull() || !s.Alive(e)) return;
    SceneDestroyEntityTree(s, e);
    // 立即提交销毁（默认帧末 DestroyCommit 系统做）——结构轨 PushStructuralUndo
    // 在调用方"销毁后"快照 after，若销毁仍在队列中，快照含待删实体 → Redo 会
    // 复活被删实体（smoke-ui 真人链路抓到；右键删除/Delete 键同路径）。
    s.CommitDestroys();
    PruneSelection();
    dirty = true;
}

bool EditorContext::IsSelected(ecs::Entity e) const {
    for (auto& s : selection_)
        if (s == e) return true;
    return false;
}

void EditorContext::Select(ecs::Entity e, bool additive) {
    if (!additive) {
        selection_.clear();
        selectedLayerId_ = 0; // 与图层选中互斥（ADR-027 D10）
    }
    if (!e.IsNull()) selectedLayerId_ = 0;
    // 已选则去重（Ctrl 点选已选项 = 取消，Unity 心智）
    for (auto it = selection_.begin(); it != selection_.end(); ++it) {
        if (*it == e) {
            if (additive) {
                selection_.erase(it);
                return;
            }
            selection_.clear();
            selection_.push_back(e); // 单击已选主对象 = 保持主选中
            return;
        }
    }
    selection_.push_back(e);
}

void EditorContext::ClearSelection() { selection_.clear(); }

void EditorContext::SelectLayer(uint32_t layerId) {
    ecs::TilemapData* tm = ActiveScene().Tilemap();
    ecs::TilemapLayer* l = tm ? tm->LayerById(layerId) : nullptr;
    selectedLayerId_ = l ? layerId : 0;
    if (selectedLayerId_ != 0) selection_.clear();
}

ecs::TilemapLayer* EditorContext::ActiveLayer() {
    ecs::TilemapData* tm = ActiveScene().Tilemap();
    if (!tm || tm->layers.empty()) {
        selectedLayerId_ = 0;
        return nullptr;
    }
    if (selectedLayerId_ != 0) {
        if (ecs::TilemapLayer* l = tm->LayerById(selectedLayerId_)) return l;
        selectedLayerId_ = 0; // 层已删 / 换场景：静默回落首层
    }
    return &tm->layers.front();
}

const ecs::TilemapLayer* EditorContext::ActiveLayer() const {
    const ecs::Scene& scene = Playing() ? *playScene_ : *scene_;
    const ecs::TilemapData* tm = scene.Tilemap();
    if (!tm || tm->layers.empty()) return nullptr;
    if (selectedLayerId_ != 0)
        if (const ecs::TilemapLayer* l = tm->LayerById(selectedLayerId_)) return l;
    return &tm->layers.front();
}

uint32_t EditorContext::ActiveLayerId() const {
    const ecs::TilemapLayer* l = ActiveLayer();
    return l ? l->id : 0;
}

bool EditorContext::LayerLocked(uint32_t layerId) const {
    return layerId != 0 && lockedLayers_.count(layerId) != 0;
}

void EditorContext::SetLayerLocked(uint32_t layerId, bool locked) {
    if (layerId == 0) return;
    if (locked)
        lockedLayers_.insert(layerId);
    else
        lockedLayers_.erase(layerId);
}

bool EditorContext::CreateTilemapLayer(const std::string& name, uint64_t tilesetGuid,
                                       uint32_t* newId) {
    if (Playing()) return false;
    ecs::TilemapData* tm = ActiveScene().Tilemap();
    if (!tm || !layers::NameValid(*tm, name, 0)) return false;
    const std::string before = SnapshotSceneJson();
    ecs::TilemapLayer* l = layers::CreateLayer(*tm, name, tilesetGuid);
    if (!l) return false;
    const uint32_t id = l->id;
    SelectLayer(id);
    ResolveTilemap(ActiveScene());
    MarkSceneDirty();
    PushStructuralUndo("新建图层", before);
    if (newId) *newId = id;
    return true;
}

bool EditorContext::DuplicateTilemapLayer(uint32_t layerId, uint32_t* newId) {
    if (Playing()) return false;
    ecs::TilemapData* tm = ActiveScene().Tilemap();
    if (!tm) return false;
    const std::string before = SnapshotSceneJson();
    ecs::TilemapLayer* copy = layers::DuplicateLayer(*tm, layerId);
    if (!copy) return false;
    const uint32_t id = copy->id;
    SelectLayer(id);
    tm->RebuildMergedWalkable();
    MarkSceneDirty();
    PushStructuralUndo("复制图层", before);
    if (newId) *newId = id;
    return true;
}

bool EditorContext::DeleteTilemapLayer(uint32_t layerId) {
    if (Playing()) return false;
    ecs::TilemapData* tm = ActiveScene().Tilemap();
    if (!tm) return false;
    const size_t idx = layers::IndexOf(*tm, layerId);
    if (idx == SIZE_MAX) return false;
    const std::string before = SnapshotSceneJson();
    if (!layers::DeleteLayer(*tm, layerId)) return false;
    SetLayerLocked(layerId, false);
    if (tm->layers.empty()) {
        ActiveScene().ClearTilemap(); // 空层集 = 无图（S2）
        SelectLayer(0);
    } else {
        if (SelectedLayerId() == layerId)
            SelectLayer(tm->layers[std::min(idx, tm->layers.size() - 1)].id);
        tm->RebuildMergedWalkable();
    }
    MarkSceneDirty();
    PushStructuralUndo("删除图层", before);
    return true;
}

bool EditorContext::RenameTilemapLayer(uint32_t layerId, const std::string& name) {
    if (Playing()) return false;
    ecs::TilemapData* tm = ActiveScene().Tilemap();
    if (!tm || !tm->LayerById(layerId)) return false;
    const std::string before = SnapshotSceneJson();
    if (!layers::RenameLayer(*tm, layerId, name)) return false;
    MarkSceneDirty();
    PushStructuralUndo("重命名图层", before);
    return true;
}

bool EditorContext::MoveTilemapLayerToSide(uint32_t layerId, bool above) {
    if (Playing()) return false;
    ecs::TilemapData* tm = ActiveScene().Tilemap();
    if (!tm) return false;
    const std::string before = SnapshotSceneJson();
    if (!layers::MoveLayerToSide(*tm, layerId, above)) return false;
    MarkSceneDirty();
    PushStructuralUndo("图层排序", before);
    return true;
}

bool EditorContext::MoveTilemapLayerWithin(uint32_t layerId, int delta) {
    if (Playing()) return false;
    ecs::TilemapData* tm = ActiveScene().Tilemap();
    if (!tm) return false;
    const std::string before = SnapshotSceneJson();
    if (!layers::MoveLayerWithinSegment(*tm, layerId, delta)) return false;
    MarkSceneDirty();
    PushStructuralUndo("图层排序", before);
    return true;
}

bool EditorContext::MoveTilemapLayerBefore(uint32_t layerId, uint32_t beforeId,
                                           bool targetAbove) {
    if (Playing()) return false;
    ecs::TilemapData* tm = ActiveScene().Tilemap();
    if (!tm) return false;
    const std::string before = SnapshotSceneJson();
    if (!layers::MoveLayerBefore(*tm, layerId, beforeId, targetAbove)) return false;
    MarkSceneDirty();
    PushStructuralUndo("图层排序", before);
    return true;
}

bool EditorContext::ClearTilemapLayer(uint32_t layerId) {
    if (Playing()) return false;
    ecs::TilemapData* tm = ActiveScene().Tilemap();
    ecs::TilemapLayer* l = tm ? tm->LayerById(layerId) : nullptr;
    if (!l || layers::CountPainted(*l) == 0) return false;
    const std::string before = SnapshotSceneJson();
    if (layers::ClearLayer(*tm, layerId) == 0) return false;
    MarkSceneDirty();
    PushStructuralUndo("清空图层", before);
    return true;
}

bool EditorContext::SetTilemapLayerEnabled(uint32_t layerId, bool enabled) {
    ecs::TilemapData* tm = ActiveScene().Tilemap();
    ecs::TilemapLayer* l = tm ? tm->LayerById(layerId) : nullptr;
    if (!l || l->enabled == enabled) return false;
    const std::string before = Playing() ? std::string() : SnapshotSceneJson();
    l->enabled = enabled;
    tm->RebuildMergedWalkable(); // 碰撞面变化 → NavSignature 代差自然重建
    MarkSceneDirty();
    if (!Playing()) PushStructuralUndo(enabled ? "显示图层" : "隐藏图层", before);
    return true;
}

bool EditorContext::SetTilemapLayerCollision(uint32_t layerId, bool collision) {
    if (Playing()) return false;
    ecs::TilemapData* tm = ActiveScene().Tilemap();
    ecs::TilemapLayer* l = tm ? tm->LayerById(layerId) : nullptr;
    if (!l || l->collision == collision) return false;
    const std::string before = SnapshotSceneJson();
    l->collision = collision;
    tm->RebuildMergedWalkable();
    MarkSceneDirty();
    PushStructuralUndo("图层碰撞", before);
    return true;
}

bool EditorContext::SetTilemapLayerTileset(uint32_t layerId, uint64_t tilesetGuid,
                                           size_t tileCount) {
    if (Playing()) return false;
    ecs::TilemapData* tm = ActiveScene().Tilemap();
    ecs::TilemapLayer* l = tm ? tm->LayerById(layerId) : nullptr;
    if (!l || l->tilesetGuid == tilesetGuid) return false;
    const std::string before = SnapshotSceneJson();
    const uint32_t changed = layers::SetLayerTileset(*tm, layerId, tilesetGuid, tileCount);
    ResolveTilemap(ActiveScene());
    MarkSceneDirty();
    PushStructuralUndo("图层 tileset", before);
    if (changed)
        LEMON_LOG("图层 '%s'：改 tileset 越界回落 %u 格为未画", l->name.c_str(), changed);
    return true;
}

void EditorContext::PruneSelection() {
    // 按当前可视场景校验（Play 期间 = Play 世界）：Inspector 每帧调用——若恒按编辑
    // 场景校验，Play 中的任何选中下一帧即被误清（Play 中无法选中/检视实体的根因）。
    // 编辑选区不会跨 Play 存活（EnterPlay 清空 + guid 恢复），无 id 撞车歧义。
    std::vector<ecs::Entity> keep;
    keep.reserve(selection_.size());
    for (auto e : selection_)
        if (ActiveScene().Alive(e)) keep.push_back(e);
    selection_.swap(keep);
}

// ------------------------------------------------------------- Play 沙盒 ----
// 游戏存档 IO 已下沉 Engine/Assets/SaveStore（M7a 批③ 搬家批）——本文件只保留
// 装配调用（EnterPlay 载入 / ExitPlay 兜底落盘）。

bool EditorContext::EnterPlay() {
    if (Playing()) return false;
    animHotChanged_ = false; // M8 ⑮d：新局横幅清位（上局热改残留不跨局）
    const auto t0 = std::chrono::steady_clock::now();
    // M8 批⑬：注册表快照点（BuildPlayTableCache 同语义——本 Play 会话的名字↔id
    // 固化于进 Play 时刻；漏掉的 watcher 变更在此补注）
    RefreshAnimEventRegistry();
    // §3.4-1：先固化快照（未保存改动进快照但不落盘，dirty 保持）
    editSnapshot_ = SceneArchive::Save(*scene_);
    // §3.4-3：playWorld ← Load(快照)；同 seed（确定性；编辑世界种子同源）
    playWorld_ = std::make_unique<ecs::World>(world_->Desc());
    playWorld_->InstallDefaultSystems(); // 16 系统全量管线（游戏语义）
    playScene_ = &playWorld_->CreateScene("play");
    playWorld_->SetActiveScene(playScene_);
    if (!SceneArchive::Load(*playScene_, editSnapshot_)) {
        LEMON_WARN("Play 沙盒装载失败（快照解析异常）");
        playWorld_.reset();
        playScene_ = nullptr;
        return false;
    }
    // M9 批②：快照重建后重解析（先于 ResolvePlayScripts——Awake/Start 可查
    // Lemon.Tilemap；派生缓存不入档，Load 出来的 tilemap 必为未解析态）
    ResolveTilemap(*playScene_);
    // M7c 批⑥b F2：初始人口建档+打标——"零未打标"不变量从进 Play 第一帧成立
    //（首次 LoadScene 的组清场才能收走初始实体；档案名 = 快照 name 段恢复值）。
    // 批⑦：isLoaded=true——入口场景即已装载（C# sceneCount/GetSceneAt 查询面）
    {
        const uint32_t h = playWorld_->CreateSceneRecord(playScene_->Name(),
                                                         scenePath_.c_str());
        if (ecs::World::SceneRecord* r = playWorld_->FindSceneRecord(h)) r->isLoaded = true;
        ecs::StampSceneMembership(*playScene_, h);
        playWorld_->SetActiveSceneHandle(h);
    }
    // M5 清障②：Play 世界刷怪工厂（Spawner/Shooter 的 prefabId 低 32 位 → prefab
    // 资产实例化；进 Play 时刻缓存——纯运行时 World 无此桥，SpawnSystem 原告警路径
    // 保留）。M7a 批③ 起走引擎 PrefabCache（DbPrefabSource 适配 AssetDatabase）
    {
        const DbPrefabSource src(assets_);
        playPrefabs_.Build(src);
    }
    playWorld_->SetSpawnFn([this](ecs::Scene& s, uint32_t prefabId, Vec2 pos, uint32_t team) {
        const ecs::Entity e = playPrefabs_.Spawn(s, prefabId, pos, team);
        // td-render-fix 2026-11-16：孵化子树 guid→id 归一（生成器 authored prefab
        // id=0 恒不渲染 / 编辑器存档 prefab 跨进程 id 漂移自愈——lemon-game
        // SetSpawnFn 桥同款）
        if (!e.IsNull()) assets::ResolveTreeSpriteRefs(s, assets_, e);
        return e;
    });
    // M5 批③：clip 表（.clip 资产 → 帧映射；AnimatorSystem #13 消费）
    BuildPlayClipCache();
    // M6a 批② T3d：状态机表（.controller 资产 → 出边评估；AnimGraphSystem 消费）
    BuildPlayControllerCache();
    // M6a 批② T2：配置表（.tab 资产 → 全字符串格网格；C# Lemon.Table 读）
    BuildPlayTableCache();
    // M5 批④：存档载入（进 Play 快照语义：上一局数据进通道，C# Save.Get 即读）；
    // M6a 批② T5：三档全载（slot 含旧 game.sav 惰性迁移）；M7a 批③ 起走引擎
    // SaveStore（搬家非复制）；M7b 批① 起参数 = 存档目录（编辑器恒 dev 形态
    // = 项目内 .lemon/saves，ProjectSavesDir 单源）
    for (uint8_t ch = 0; ch < ecs::kSaveChannelCount; ++ch)
        assets::SaveStore::Load(assets::SaveStore::ProjectSavesDir(assets_.ProjectRoot()),
                                ch, playWorld_->Saves(ch));
    // M4.4 装配通路（#7）：脚本后端接入 + 场景 ScriptBox 按 className 解析挂载
    if (scripts_) {
        playWorld_->SetScriptBackend(scripts_);
        scripts_->ResetScriptTime(); // M5 清障①：进 Play = 新的一局，Time 归零
        scripts_->ResetPlayDomain(); // M5 批④后修：清上局残留实例/事件订阅（防同
                                     // 实体双实例双 tick——Blade 每局递增的根因）
        ResolvePlayScripts();
    }
    // §3.4-4：清 Undo 并禁用；选中集快照后清空
    undo_.Clear();
    savedSelectionGuids_.clear();
    for (ecs::Entity e : selection_)
        if (const ecs::Meta* m = scene_->TryGet<ecs::Meta>(e); m && m->guid)
            savedSelectionGuids_.push_back(m->guid);
    selection_.clear();
    lastEnterMs_ = std::chrono::duration<double, std::milli>(
                       std::chrono::steady_clock::now() - t0)
                       .count();
    LEMON_LOG("进 Play（%.1fms）：快照 %zu 字节，%u 实体", lastEnterMs_, editSnapshot_.size(),
              playScene_->AliveCount());
    return true;
}

bool EditorContext::ExitPlay() {
    if (!Playing()) return false;
    animHotChanged_ = false; // M8 ⑮d：退 Play 快照重建，横幅自然消
    const auto t0 = std::chrono::steady_clock::now();
    // M5 批④：存档兜底落盘（脚本显式 Flush 之外的保险——中断退 Play 不丢局）；
    // M6a 批② T5：三档逐档独立落盘（空档跳过；一档失败不断链）；M7a 批③ 起走
    // 引擎 SaveStore；M7b 批① 起参数 = 存档目录（dev 形态 ProjectSavesDir 单源）
    for (uint8_t ch = 0; ch < ecs::kSaveChannelCount; ++ch)
        assets::SaveStore::Write(
            assets::SaveStore::ProjectSavesDir(assets_.ProjectRoot()), ch,
            playWorld_->Saves(ch));
    // §3.4-1：弃 playWorld（两阶段销毁随 World 析构；renderable 由视口提取差集释放）
    playWorld_.reset();
    playScene_ = nullptr;
    // §3.4-2：editScene ← Load(快照) 整体重建（零状态泄漏的结构保证）
    if (!SceneArchive::Load(*scene_, editSnapshot_)) {
        LEMON_WARN("Stop 恢复失败（快照解析异常）——编辑场景可能损坏");
        lastExitVerified_ = false;
        return false;
    }
    BackfillGuids();
    // M6a 批⓪ T2：Play 期资产可能被改名/移位（watcher 不因 Play 停摆）——按
    // guid 归一到新 id。放在逐字节比对前：无资产变动 = 幂等无写、比对照常成立；
    // 真有变动 = 比对如实报"与快照不一致"（引用升级，非 Play 状态泄漏）。
    ResolveSpriteRefs();
    ResolveTilemap(*scene_); // M9 批②：快照重建重解析（ExitPlay 复原链）
    // §3.4-3：恢复选中集（按 guid 找回）
    selection_.clear();
    for (uint64_t g : savedSelectionGuids_)
        if (ecs::Entity e = FindByGuid(g); !e.IsNull()) selection_.push_back(e);
    // 验收 #5：Stop 后序列化 == 进 Play 前快照（逐字节）
    lastExitVerified_ = SceneArchive::Save(*scene_) == editSnapshot_;
    // M8 批⑬：Play 冻结解除——期间漏掉的注册表变更在此补注（hash 门零成本）
    RefreshAnimEventRegistry();
    lastExitMs_ = std::chrono::duration<double, std::milli>(
                      std::chrono::steady_clock::now() - t0)
                      .count();
    LEMON_LOG("退 Play（%.1fms）：编辑场景重建 %s", lastExitMs_,
              lastExitVerified_ ? "逐字节一致 ✔" : "!! 与快照不一致");
    return lastExitVerified_;
}

void EditorContext::TickEditor(float dt) {
    world_->Step(dt);
    if (scene_->PendingDestroyCount() > 0) scene_->CommitDestroys();
}

void EditorContext::TickPlay(float dt) {
    playWorld_->Step(dt);
    if (playScene_->PendingDestroyCount() > 0) playScene_->CommitDestroys();
}

// ---------------------------------------------------------------- Undo ----
std::vector<uint8_t> EditorContext::SnapshotComponent(ecs::Entity e, uint16_t compId) {
    auto& reg = ecs::ComponentRegistry::Instance();
    const ecs::ComponentMeta& meta = reg.At(compId);
    void* comp = meta.getFn ? meta.getFn(ActiveScene(), e) : nullptr;
    if (!comp || meta.sizeOf == 0) return {};
    return std::vector<uint8_t>((uint8_t*)comp, (uint8_t*)comp + meta.sizeOf);
}

ecs::Entity EditorContext::FindByGuid(uint64_t guid) const {
    ecs::Entity found = ecs::Entity::Null();
    const_cast<EditorContext*>(this)->ActiveScene().Each([&](ecs::Entity e) {
        const ecs::Meta* m = const_cast<EditorContext*>(this)->ActiveScene().TryGet<ecs::Meta>(e);
        if (m && m->guid == guid) found = e;
    });
    return found;
}

void EditorContext::PushPropertyUndo(const char* name, uint64_t guid, uint16_t compId,
                                     std::vector<uint8_t> before, std::vector<uint8_t> after) {
    if (Playing()) return; // Play 中禁用（§2.4）
    undo_.Push({name, [this, guid, compId, b = std::move(before), a = std::move(after)](bool u) {
                    ecs::Entity e = FindByGuid(guid);
                    if (e.IsNull()) {
                        LEMON_WARN("Undo 目标实体不存在（guid %016llx 丢失）",
                                   (unsigned long long)guid);
                        return;
                    }
                    auto& reg = ecs::ComponentRegistry::Instance();
                    const ecs::ComponentMeta& meta = reg.At(compId);
                    void* comp = meta.getFn ? meta.getFn(ActiveScene(), e) : nullptr;
                    if (!comp) return;
                    const std::vector<uint8_t>& src = u ? b : a;
                    if (src.size() != meta.sizeOf) {
                        LEMON_WARN("Undo 组件尺寸漂移（%s）", meta.name);
                        return;
                    }
                    std::memcpy(comp, src.data(), meta.sizeOf);
                    dirty = true;
                }});
    dirty = true;
}

std::string EditorContext::SnapshotSceneJson() { return SceneArchive::Save(ActiveScene()); }

void EditorContext::PushScriptFieldUndo(const char* name, uint64_t guid, const char* className,
                                        std::string beforeJson, std::string afterJson) {
    // M8.5 批③：脚本字段轨——before/after = 袋条目 JSON 原文（无条目 = 空串）。
    // 比结构轨（整场景 JSON 双快照）轻：字段拖拽是高频交互，10k 实体场景存不起。
    if (Playing()) return; // Play 中禁用（§2.4 同款）
    const std::string cls = className ? className : "";
    undo_.Push({name, [this, guid, cls, b = std::move(beforeJson), a = std::move(afterJson)](
                          bool u) {
                    ecs::Entity e = FindByGuid(guid);
                    if (e.IsNull()) {
                        LEMON_WARN("Undo 目标实体不存在（guid %016llx 丢失）",
                                   (unsigned long long)guid);
                        return;
                    }
                    RestoreScriptFields(e, cls.c_str(), u ? b : a);
                }});
    dirty = true;
}

void EditorContext::PushTilemapUndo(const char* name, uint32_t layerId,
                                    std::vector<TileCellChange> changes) {
    if (Playing() || changes.empty()) return; // Play 中禁用（§2.4 同款）
    undo_.Push({name, [this, id = layerId, ch = std::move(changes)](bool u) {
                    ecs::TilemapData* tm = ActiveScene().Tilemap();
                    ecs::TilemapLayer* layer =
                        tm ? (id == 0 ? tm->FirstLayer() : tm->LayerById(id)) : nullptr;
                    if (!tm || !layer) { // 场景被换/图被删/层被删：栈应由结构操作清，防御性告警
                        LEMON_WARN("瓦片 Undo 目标图层不存在（layerId %u，%zu 格丢失）", id,
                                   ch.size());
                        return;
                    }
                    ApplyTileChanges(*tm, *layer, ch, u);
                    dirty = true;
                }});
    dirty = true;
}

void EditorContext::PushTilesetUndo(const char* name, uint64_t tilesetGuid,
                                    std::string beforeText, std::string afterText) {
    if (Playing()) return; // Play 中禁用（§2.4 同款）
    undo_.Push({name, [this, guid = tilesetGuid, b = std::move(beforeText),
                       a = std::move(afterText)](bool u) {
                    const AssetEntry* e = assets_.FindByGuid(guid);
                    if (!e || e->missing || e->type != AssetType::Tileset) {
                        LEMON_WARN("瓦片集 Undo 目标不存在（guid %016llx）",
                                   (unsigned long long)guid);
                        return;
                    }
                    const std::string& text = u ? b : a;
                    if (!WriteFileAtomic(assets_.AbsolutePath(*e), text.data(), text.size())) {
                        LEMON_WARN("瓦片集 Undo 写盘失败：%s", e->relPath.c_str());
                        return;
                    }
                    if (assetRescanHook_) assetRescanHook_();
                    ResolveTilemap(ActiveScene());
                    // 资产级：写入即落盘，不置 dirty
                }});
}

void EditorContext::PushStructuralUndo(const char* name, const std::string& beforeJson) {
    if (Playing()) return;
    const std::string afterJson = SceneArchive::Save(ActiveScene());
    undo_.Push({name, [this, b = beforeJson, a = afterJson](bool u) {
                    const std::string& json = u ? b : a;
                    if (!SceneArchive::Load(ActiveScene(), json)) {
                        LEMON_WARN("结构 Undo 恢复失败");
                        return;
                    }
                    BackfillGuids();
                    ResolveSpriteRefs(); // M6a 批⓪ T2：快照可能先于资产变动
                    ResolveTilemap(ActiveScene()); // M9 批②：Undo 快照重建重解析
                    PruneSelection();
                    dirty = true;
                }});
    dirty = true;
}

void EditorContext::BackfillGuids() {
    scene_->Each([this](ecs::Entity e) {
        if (!scene_->Has<ecs::Meta>(e)) return;
        ecs::Meta& m = scene_->Get<ecs::Meta>(e);
        if (m.guid == 0) m.guid = GenerateGuid();
    });
}

// ---- M6a 批⓪ T2：sprite 引用 GUID 主键化（M7a 批② 本体下沉引擎
// assets::ResolveSpriteRefs——编辑器/运行时两薄壳共用，语义注记见
// Engine/Assets/SpriteRefs.h；此处仅保留编辑器侧 dirty/日志位）----
// .scene 双写 {spriteGuid（真源，.meta 随文件走）, spriteId（AtlasRegistry 进程内
// 派生号）}。装载/恢复/Undo 重建/编辑态 Prefab 落地后调本函数归一。回填标
// dirty——存量档下次保存即升级 guid 主键。Play 期 spawn 工厂（InstantiateJson/
// Spawn）走引擎 ResolveTreeSpriteRefs 树域归一（td-render-fix 2026-11-16：
// 生成器 authored prefab id=0 / 跨进程 id 漂移档在 spawn 点归一）。
SpriteRefStats EditorContext::ResolveSpriteRefs() {
    if (assets_.ProjectRoot().empty()) return {};
    const assets::SpriteRefStats st = assets::ResolveSpriteRefs(*scene_, assets_);
    if (st.backfilled) {
        dirty = true;
        LEMON_LOG("sprite 引用：%u 个存量 spriteId 回填 guid（保存后生效）", st.backfilled);
    }
    return {st.danglingGuid, st.backfilled};
}

} // namespace lemon::editor
