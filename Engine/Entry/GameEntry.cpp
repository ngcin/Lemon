// Lemon 引擎 — 独立游戏入口 lemon-game（M7a 批④；ADR-016 M2 / ADR-005 同源双入口兑现）
// 编辑器与游戏共用同一套引擎装配件（批②③④ 下沉：AssetIndex/TextureStore/
// PrefabCache/PlayCaches/SaveStore/UiMount/AudioMount/CameraFollow/SceneExtractor/
// RenderExtractSystem/GameFx），本文件只做"宿主"：CLI 解析、装配序列、主循环、
// 退出收尾。不链 editor-core/ImGui（CMake 层不可违）。
//
// 装配序列（ADR-016 M2，对标 anim-smoke 最小循环 + 编辑器 EnterPlay 装配清单；
// #61 与代码实况对齐——ScriptHost 在设备之后、资产链之前）：
//   Window → Device/Swapchain（pipeline cache 显式传 <root>/.lemon/game/，cwd 相对
//   默认不再触发）→ ScriptHost（**设备须先于 ScriptHost**——CoreCLR 装载扰
//   dyld 回退搜索，后建设备会使验证层 dlopen 失败（--validate 实抓的本机坑，
//   AGENTS.md「本机坑」段同款纪律；entry dll = exe 旁 runtime/ → LEMON_SCRIPT_DIR
//   构建树回退；用户程序集 = <root>/.lemon/bin/Game.dll——构建归编辑器/packager，
//   lemon-game 只消费）→ 程序化页（白精灵 + 位图字体）→ AssetIndex →
//   TextureStore/LAT1 → Fx 字体页 → AudioEngine → UiSubsystem（字体链：<root>/
//   Fonts/ → 引擎源树回退）→ hooks 三族 + UI 贴图/文档解析器 → World（默认 20
//   系统 + RenderExtractSystem）→ SceneArchive::Load(entryScene) + GUID 归一 →
//   四缓存 → 存档三通道 → 脚本解析 → UiMount/AudioMount → 主循环。
//
// 主循环（编辑器 Play 路径同款纪律）：InputState（WASD/箭头/空格/R/Esc|P；UI
// WantsKeyboard/AnyModalShown 让出）→ audio tick + 监听器 → 固定步累加器（1/60，
// 追帧上限 5 步；--frames/--smoke 自动化 = 每渲染帧恰一步 + alpha=1）→ 相机跟随
// → UI 喂入/Update → 直渲染（D8 A 案：sprite pass + RmlUi pass 同一动态渲染块内
// 直画 swapchain，spike-04 先例）→ present。
//
// CLI：lemon-game [--project <dir>] [--scene <rel>] [--frames N] [--smoke]
//                 [--smoke-scene] [--smoke-light] [--smoke-fx] [--smoke-viewport]
//                 [--vsync] [--validate] [--screenshot <png>]
//   --project     项目根（含 project.lemon）；缺省 = exe 旁 data/（包形态零参
//                 启动——存档走 OS 用户目录，M7b 批① D2；dev 形态存档恒项目内
//                 .lemon/saves）
//   --scene       相对路径覆盖入口场景（缺省 = entryScene → 回退链）
//   --frames      跑 N 帧退出（自动化；smoke 族要求 N≥240——帧机在 f200 后收尾）
//   --screenshot  末帧交换链存 PNG（调试判据；须配 --frames N——#62 补记，
//                 实现 2026-10-12 已有，文档面缺）
//   --smoke       机器判据：终帧 RESULT 行（回归口径，与编辑器各 smoke 链同款）
//   --smoke-scene 换场编排冒烟（M7c 批⑥b）；--smoke-light 光贴图冒烟（M8 批③）；
//   --smoke-fx 后处理链冒烟（M8 批④：bloom/色调/冲击波 + 关链逐位同）；
//   --smoke-viewport 视口/letterbox 冒烟（M13 批①：设计 960×720 keep × 窗口
//                 1280×720；黑边纯黑 / 中心红块 / 设计右缘白条三像素闸）
//                 ——smoke 族旗标互斥使用（组合态未定义，装载期 WARN）
//   --vsync       自动化模式强制 FIFO 呈现（M8 批⑥ soak 实证 2026-10-12：
//                 IMMEDIATE 不限速灌帧在 macOS 触发合成器 drawable 节流 →
//                 nextDrawable 长阻塞，画面冻结且事件停轮询——四轮 sample 同栈；
//                 bench 默认 IMMEDIATE 不受影响）
//   --validate    Vulkan 验证层（开发自测）
#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

#include "Assets/AssetIndex.h"
#include "Assets/AnimEventRegistry.h" // M8 批⑬：帧事件注册表启动注入
#include "Assets/PlayCaches.h"
#include "Assets/PrefabCache.h"
#include "Assets/ProjectFile.h"
#include "Assets/SaveStore.h"
#include "Assets/SpriteRefs.h"
#include "Assets/TableAsset.h" // M10 批④：locale 表解析（ParseTableJson 单源）
#include "Assets/TextureStore.h"
#include "Assets/AtlasStore.h"
#include "Audio/AudioEngine.h"
#include "Audio/AudioMount.h"
#include "Audio/Spatial2D.h"
#include "Components/CoreComponents.h" // Meta（smoke-scene DDOL 定位）
#include "Components/LightComponents.h" // Light2D/BlobShadow2D（M8 批③ smoke-light 播种）
#include "Core/Log.h"
#include "Core/Math.h"
#include "ECS/Scene.h"
#include "ECS/SceneMembership.h" // MarkDontDestroyOnLoadTree/CountSceneGroup（smoke-scene）
#include "ECS/StateHash.h"       // ComputeStateHash（批⑧ async 跳：staging 零可见性断言）
#include "ECS/World.h"
#include "Platform/UserDirs.h" // M7b 批①：包形态 OS 用户目录（D2）
#include "Platform/Window.h"
#include "Renderer/Atlas.h"
#include "Renderer/BitmapFont.h"
#include "Renderer/Camera2D.h"
#include "Renderer/CameraFollow.h"
#include "Renderer/GameFx.h"
#include "Renderer/LightCompositor.h" // M8 批③ 光贴图三段式（游戏壳装配）
#include "Renderer/PostFx.h"          // M8 批④ 后处理链（游戏壳装配）
#include "Renderer/Quality.h"         // M8 批③ QualityManager 游戏壳首接
#include "Renderer/Renderable.h"
#include "Renderer/RHI.h"
#include "Renderer/SceneExtractor.h"
#include "Renderer/SpriteBatcher.h"
#include "Renderer/ViewportFit.h" // M13 批①：FitViewport（keep/expand/fill）
#include "Scripting/ScriptBox.h"
#include "Scripting/ScriptFieldBag.h"
#include "Scripting/ScriptHost.h"
#include "Serialization/SceneArchive.h"
#include "Ui/UiMount.h"
#include "Ui/UiSubsystem.h"

// --screenshot（M8 批⑤）：stbi_write_png 符号在 lemon-engine（Assets/StbImage.cpp
// 实现 TU）——stb 头包含域不外扩（CMake 纪律"只供实现 TU"），此处前向声明
extern "C" int stbi_write_png(char const* filename, int w, int h, int comp,
                              const void* data, int stride_in_bytes);

#if defined(__APPLE__)
#include <mach-o/dyld.h> // _NSGetExecutablePath
#elif defined(_WIN32)
#include <windows.h> // GetModuleFileNameA（ExeDir 批⑦：win 分支首次真编）
#endif

namespace fs = std::filesystem;
using namespace lemon;
using namespace lemon::ecs;
using lemon::renderer::SpritePacket;

namespace {

constexpr float kFixedDt = 1.0f / 60.0f;
constexpr float kMaxAcc = kFixedDt * 5.0f; // 追帧上限（死亡螺旋钳；编辑器 Play 同款）
constexpr int kMaxSteps = 5;
constexpr uint32_t kWhiteCellPx = 64;
// review 2026-10-04 #1：uiKeyWasDown[64] 按 (int)UiKey 裸索引——枚举无 Count 哨兵，
// 扩键越过 64 时是静默越界写。编译期锁当前域（Tab=48），扩键即红。
static_assert((int)ui::UiKey::Tab < 64, "uiKeyWasDown 表与新 UiKey 域同步扩容");

// ---- 可执行文件目录（exe 旁 runtime/ 与缺省 data/ 定位；mac/Win 双实现）----
std::string ExeDir() {
    char buf[4096] = {};
#if defined(__APPLE__)
    uint32_t size = sizeof(buf);
    if (_NSGetExecutablePath(buf, &size) != 0) return ".";
    if (char real[4096]; realpath(buf, real)) return fs::path(real).parent_path().string();
    return fs::path(buf).parent_path().string();
#elif defined(_WIN32)
    DWORD n = GetModuleFileNameA(nullptr, buf, (DWORD)sizeof(buf));
    if (n == 0 || n >= sizeof(buf)) return ".";
    return fs::path(std::string(buf, (size_t)n)).parent_path().string();
#else
    ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n <= 0) return ".";
    return fs::path(std::string(buf, (size_t)n)).parent_path().string();
#endif
}

bool ReadFileText(const fs::path& p, std::string& out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    out.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return true;
}

// ---- 输入采集（SDL 事件观察者：键盘/鼠标/文本输入单源表）----
// UiKey 边沿（差分）与 InputState（当帧快照）都吃这张表——lemon-game 无 ImGui
// 中间层，窗口即画布。指针坐标 = 窗口点（Retina 下与 swapchain 像素差 scale，
// 主循环换算）。鼠标按键边沿归主循环差分（观察者只记电平）。
struct InputCollector {
    bool keyDown[SDL_SCANCODE_COUNT] = {};
    bool uiKeyWasDown[64] = {}; // (int)ui::UiKey 索引（枚举值 < 64）
    bool leftDown = false;
    float mx = 0, my = 0; // 窗口点坐标
    bool inside = false;
    std::string textInput; // 本帧 SDL_TEXT_INPUT 累积（UTF-8 片段）
    struct {
        std::string text;
        int start = 0, len = 0;
        bool has = false;
    } editing;

    // SDL_Scancode → UiKey（波1 集合：字母/数字/方向/编辑键；编辑器 FeedGameUiInput
    // 的键位映射同源）
    static int UiKeyOf(SDL_Scancode sc) {
        using UK = ui::UiKey;
        if (sc >= SDL_SCANCODE_A && sc <= SDL_SCANCODE_Z)
            return (int)UK::A + (int)(sc - SDL_SCANCODE_A);
        if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_9)
            return (int)UK::Num1 + (int)(sc - SDL_SCANCODE_1);
        if (sc == SDL_SCANCODE_0) return (int)UK::Num0;
        switch (sc) {
            case SDL_SCANCODE_UP: return (int)UK::Up;
            case SDL_SCANCODE_DOWN: return (int)UK::Down;
            case SDL_SCANCODE_LEFT: return (int)UK::Left;
            case SDL_SCANCODE_RIGHT: return (int)UK::Right;
            case SDL_SCANCODE_BACKSPACE: return (int)UK::Backspace;
            case SDL_SCANCODE_RETURN:
            case SDL_SCANCODE_KP_ENTER: return (int)UK::Return;
            case SDL_SCANCODE_ESCAPE: return (int)UK::Escape;
            case SDL_SCANCODE_SPACE: return (int)UK::Space;
            case SDL_SCANCODE_HOME: return (int)UK::Home;
            case SDL_SCANCODE_END: return (int)UK::End;
            case SDL_SCANCODE_DELETE: return (int)UK::Delete;
            case SDL_SCANCODE_TAB: return (int)UK::Tab;
            default: return -1;
        }
    }

    static void OnEvent(const void* raw, void* ud) {
        auto* self = static_cast<InputCollector*>(ud);
        const SDL_Event* e = static_cast<const SDL_Event*>(raw);
        switch (e->type) {
            case SDL_EVENT_MOUSE_MOTION:
                self->mx = e->motion.x;
                self->my = e->motion.y;
                self->inside = true;
                break;
            case SDL_EVENT_WINDOW_MOUSE_ENTER: self->inside = true; break;
            case SDL_EVENT_WINDOW_MOUSE_LEAVE: self->inside = false; break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
                self->mx = e->button.x;
                self->my = e->button.y;
                if (e->button.button == SDL_BUTTON_LEFT) self->leftDown = true;
                break;
            case SDL_EVENT_MOUSE_BUTTON_UP:
                if (e->button.button == SDL_BUTTON_LEFT) self->leftDown = false;
                break;
            case SDL_EVENT_KEY_DOWN:
                if (!e->key.repeat) self->keyDown[e->key.scancode] = true;
                break;
            case SDL_EVENT_KEY_UP: self->keyDown[e->key.scancode] = false; break;
            case SDL_EVENT_WINDOW_FOCUS_LOST:
            case SDL_EVENT_WINDOW_MINIMIZED:
                // M22（review 2026-10-09）：失焦瞬间按住的键不会再收到 KEY_UP（去了
                // 新焦点应用）——gameplay 输入直读本表，不清 = 卡键（Play 态角色持续
                // 单向移动）。Window.cpp 同款修复只清 m->keys（IsKeyDown 面），本表
                // 原先无分支清键 = 修复落在不读的路径上
                std::memset(self->keyDown, 0, sizeof(self->keyDown));
                self->leftDown = false; // 按住左键失焦同理（拖拽粘滞）
                break;
            case SDL_EVENT_TEXT_INPUT: self->textInput += e->text.text; break;
            case SDL_EVENT_TEXT_EDITING:
                self->editing.text = e->edit.text;
                self->editing.start = e->edit.start;
                self->editing.len = e->edit.length;
                self->editing.has = true;
                break;
            default: break;
        }
    }
};

// ---- C 函数指针钩子的宿主静态位（ScriptHost.h:132-146——hooks 不装 = C# 侧静默
// 返回 0；编辑器同款"静态指针镜像生命周期"纪律）----
struct GameHost {
    assets::AssetIndex* index = nullptr;
    scripting::ScriptHost* scripts = nullptr;
    ecs::World* world = nullptr;
    ui::UiSubsystem* ui = nullptr;
    std::string projectRoot;
    std::string saveDir; // M7b 批①：存档根双根决策后的落点（HookSaveFlush 消费）
    assets::ProjectFile pf; // 批⑦：HookResolveScene 的 entryScene 声明链
};
GameHost* g_host = nullptr;

// AssetIndex → SpriteRefSource 适配器（装载期整场归一与 td-render-fix 孵化子树
// 归一（HookInstantiate/SetSpawnFn 桥）共用；单槽 scratch——编辑器侧同口径）
class IdxSpriteRefSource final : public assets::SpriteRefSource {
public:
    explicit IdxSpriteRefSource(const assets::AssetIndex& idx) : idx_(idx) {}
    const assets::SpriteEntryView* SpriteByGuid(uint64_t guid) const override {
        const assets::IndexedEntry* e = idx_.FindByGuid(guid);
        if (!e || e->type != assets::AssetType::Sprite) return nullptr;
        return Fill(*e);
    }
    const assets::SpriteEntryView* SpriteByWholeId(uint32_t spriteId) const override {
        const assets::IndexedEntry* e = idx_.FindByWholeSpriteId(spriteId);
        return e ? Fill(*e) : nullptr;
    }
    uint32_t SpriteIdBase() const override { return idx_.SpriteIdBase(); }

private:
    const assets::SpriteEntryView* Fill(const assets::IndexedEntry& e) const {
        view_ = {};
        view_.guid = e.guid;
        view_.spriteId = e.spriteId;
        view_.sliceBase = e.sliceBase;
        view_.sliceCount = e.sliceCount;
        return &view_;
    }
    const assets::AssetIndex& idx_;
    mutable assets::SpriteEntryView view_; // 单槽 scratch（编辑器侧同口径）
};

uint32_t HookSpriteOf(const char* hex) {
    if (!g_host || !hex) return 0;
    const assets::IndexedEntry* e = g_host->index->FindByGuid(assets::HexToGuid(hex));
    return e ? e->spriteId : 0;
}

uint64_t HookInstantiate(const char* hex, float x, float y) {
    // 编辑器 InstantiatePrefabAsset 的 Play 态等价：guid → json 快照 →
    // InstantiateJson + ResolveTreeScripts（批③d-2 运行时补挂路径）
    if (!g_host || !hex || !g_host->world || !g_host->world->ActiveScene()) return 0;
    const uint64_t guid = assets::HexToGuid(hex);
    const assets::IndexedEntry* entry = g_host->index->FindByGuid(guid);
    if (!entry || entry->type != assets::AssetType::Prefab) {
        LEMON_WARN("Prefab 实例化失败：资产不存在（guid %016llx）",
                   (unsigned long long)guid);
        return 0;
    }
    std::string json;
    if (!ReadFileText(g_host->index->AbsolutePath(*entry), json)) return 0;
    ecs::Scene& s = *g_host->world->ActiveScene();
    const uint32_t aliveBefore = s.AliveCount();
    ecs::Entity root = assets::PrefabCache::InstantiateJson(s, json, guid, Vec2{x, y});
    if (root.IsNull()) return 0;
    if (g_host->scripts)
        assets::PrefabCache::ResolveTreeScripts(*g_host->world, s, root, *g_host->scripts);
    // td-render-fix 2026-11-16：孵化子树 guid→id 归一（SetSpawnFn 桥同款——
    // C# Instantiate.Prefab 与原生工厂两条孵化路径同语义）
    {
        const IdxSpriteRefSource spriteSrc(*g_host->index);
        assets::ResolveTreeSpriteRefs(s, spriteSrc, root);
    }
    // 批⑦ 前置②兑现：子树打标 active（Instantiate 落点 = active 场景，ADR-017 D1；
    // World::SpawnPrefab 的 StampTreeMembership 同款责任边界）
    ecs::StampTreeMembership(s, root, g_host->world->ActiveSceneHandle());
    LEMON_LOG("Prefab 实例化：%s（%u 实体）", entry->relPath.c_str(),
              s.AliveCount() - aliveBefore);
    return root.id;
}

void HookSaveFlush(ecs::World& w) {
    if (!g_host) return;
    for (uint8_t ch = 0; ch < kSaveChannelCount; ++ch)
        assets::SaveStore::Write(g_host->saveDir, ch, w.Saves(ch));
}

void HookUiApplyOps(const ui::UiOpC* ops, uint32_t n, const char* arena, uint32_t bytes) {
    if (g_host && g_host->ui) g_host->ui->ApplyOps(ops, n, arena, bytes);
}
uint32_t HookUiDrainEvents(ui::UiEventC* dst, uint32_t cap) {
    return g_host && g_host->ui ? g_host->ui->DrainEvents(dst, cap) : 0;
}

bool HookResolveScene(const char* nameOrPath, ecs::SceneSwitchRequest& out) {
    // 批⑦ D4 寻址宿主侧：路径 > 唯一 stem > 响亮失败（ADR-017 D4；引擎层不碰 IO，
    // SceneSourceHooks 注入纪律）。jsonText 交原文——迁移链在 ValidateParse 内。
    if (!g_host || !nameOrPath) return false;
    const std::string rel =
        assets::ResolveScene(g_host->projectRoot, g_host->pf, nameOrPath);
    if (rel.empty()) {
        LEMON_ERROR("SceneManager.LoadScene：场景不可解析（路径/唯一名未命中或不唯一）"
                    "'%s'",
                    nameOrPath);
        return false;
    }
    std::string json;
    if (!ReadFileText(std::filesystem::path(g_host->projectRoot) / rel, json)) {
        LEMON_ERROR("SceneManager.LoadScene：场景文件不可读：%s", rel.c_str());
        return false;
    }
    if (!ecs::SceneArchive::SceneDocName(json, out.name)) {
        LEMON_ERROR("SceneManager.LoadScene：场景档解析失败：%s", rel.c_str());
        return false;
    }
    if (out.name.empty()) out.name = std::filesystem::path(rel).stem().string();
    out.path = rel;
    out.jsonText = std::move(json);
    return true;
}

// ---- AssetIndex 侧源适配器族（SpriteRefSource 同款纪律：编辑器 AssetDatabase
// 双实现的运行时半边；批③移交清单兑现）----

class IdxPrefabSource final : public assets::PrefabSource {
public:
    explicit IdxPrefabSource(const assets::AssetIndex& idx) : idx_(idx) {}
    void EachPrefab(const std::function<bool(uint64_t guid, const std::string& absPath)>& fn)
        const override {
        for (const assets::IndexedEntry& e : idx_.Entries()) {
            if (e.type != assets::AssetType::Prefab) continue;
            if (!fn(e.guid, idx_.AbsolutePath(e))) return;
        }
    }

private:
    const assets::AssetIndex& idx_;
};

class IdxPlayCacheSource final : public assets::PlayCacheSource {
public:
    explicit IdxPlayCacheSource(const assets::AssetIndex& idx) : idx_(idx) {}
    void Each(assets::AssetType type,
              const std::function<void(uint64_t guid, const std::string& relPath,
                                       const std::string& absPath)>& fn) const override {
        for (const assets::IndexedEntry& e : idx_.Entries()) {
            if (e.type != type) continue; // 条目在场 = 文件健康（无 missing 语义）
            fn(e.guid, e.relPath, idx_.AbsolutePath(e));
        }
    }
    const assets::IndexedEntry* FindSprite(uint64_t guid) const override {
        const assets::IndexedEntry* e = idx_.FindByGuid(guid);
        return e && e->type == assets::AssetType::Sprite ? e : nullptr;
    }
    bool HasClip(uint64_t guid) const override {
        const assets::IndexedEntry* e = idx_.FindByGuid(guid);
        return e && e->type == assets::AssetType::Clip;
    }

private:
    const assets::AssetIndex& idx_;
};

class IdxUiDocSource final : public ui::UiDocSource {
public:
    explicit IdxUiDocSource(const assets::AssetIndex& idx) : idx_(idx) {}
    bool ResolveRml(uint64_t guid, std::string& relPath, std::string& absPath) const override {
        const assets::IndexedEntry* e = idx_.FindByGuid(guid);
        if (!e || e->type != assets::AssetType::Rml) return false;
        relPath = e->relPath;
        absPath = idx_.AbsolutePath(*e);
        return true;
    }
    bool IsHealthyRml(const std::string& relPath) const override {
        const assets::IndexedEntry* e = idx_.FindByPath(relPath);
        return e && e->type == assets::AssetType::Rml;
    }

private:
    const assets::AssetIndex& idx_;
};

class IdxAudioSource final : public audio::AudioSource {
public:
    explicit IdxAudioSource(const assets::AssetIndex& idx) : idx_(idx) {}
    std::string ProjectRoot() const override { return idx_.ProjectRoot(); }
    void EachAudio(const std::function<void(const audio::AudioItem&)>& fn) const override {
        for (const assets::IndexedEntry& e : idx_.Entries()) {
            if (e.type != assets::AssetType::Audio) continue;
            audio::AudioItem item;
            item.guid = e.guid;
            item.srcAbs = idx_.AbsolutePath(e);
            item.loopStart = e.audioLoopStart;
            item.loopEnd = e.audioLoopEnd;
            item.preload = e.audioPreload;
            item.fx.retriggerCdSec = e.audioRetriggerCd;
            item.fx.voiceCap = e.audioVoiceCap;
            item.fx.pitchJitter = e.audioPitchJitter;
            fn(item);
        }
    }

private:
    const assets::AssetIndex& idx_;
};

// ---- --smoke-scene 夹具（M7c 批⑥b 换场编排单跳）------------------------
// 第二场景 = 内嵌最小档（3 实体；cards.rml 声明 showOnStart=1——批⑨ 起模板流程
// 文档 code-mount（菜单态 cards 未挂），每跳 sweep 卸旧 origin=Scene + afterBuild
// 装新声明显式 Show，断言区分度）。guid 取固定段避开模板已用值；DDOL 目标 =
// MainMenu.scene 的 GameFlow 实体（tag Flow，guid 钉死 = kFlowEntityGuid 镜像）。
constexpr const char* kSceneSmokeSceneB = R"({"schemaVersion":2,"name":"SceneB","entities":[
  {"components":{"Meta":{"guid":4700000000000000001,"layer":0,"prefabId":0,"tag":"","team":0},"Transform2D":{"pos":[64.0,64.0],"rot":0.0,"scale":[1.0,1.0]}}},
  {"components":{"Meta":{"guid":4700000000000000002,"layer":0,"prefabId":0,"tag":"","team":0},"Transform2D":{"pos":[128.0,128.0],"rot":0.0,"scale":[1.0,1.0]}}},
  {"components":{"Meta":{"guid":4700000000000000003,"layer":0,"prefabId":0,"tag":"UI_HUD","team":0},"Transform2D":{"pos":[0.0,0.0],"rot":0.0,"scale":[1.0,1.0]},"UIDocument":{"modal":0,"reserved":0,"showOnStart":1,"sourceAssetGuid":9103797948311928834}}}
]})";
// 四跳第 2/4 站（批⑦）：同构异 guid（实体 guid 段 4710/4720 避撞；UIDocument
// 同指 cards.rml——每跳 sweep 卸旧 + afterBuild 声明装载 + 显式 Show，断言稳定）
constexpr const char* kSceneSmokeSceneC = R"({"schemaVersion":2,"name":"SceneC","entities":[
  {"components":{"Meta":{"guid":4710000000000000001,"layer":0,"prefabId":0,"tag":"","team":0},"Transform2D":{"pos":[64.0,64.0],"rot":0.0,"scale":[1.0,1.0]}}},
  {"components":{"Meta":{"guid":4710000000000000002,"layer":0,"prefabId":0,"tag":"","team":0},"Transform2D":{"pos":[128.0,128.0],"rot":0.0,"scale":[1.0,1.0]}}},
  {"components":{"Meta":{"guid":4710000000000000003,"layer":0,"prefabId":0,"tag":"UI_HUD","team":0},"Transform2D":{"pos":[0.0,0.0],"rot":0.0,"scale":[1.0,1.0]},"UIDocument":{"modal":0,"reserved":0,"showOnStart":1,"sourceAssetGuid":9103797948311928834}}}
]})";
constexpr const char* kSceneSmokeSceneD = R"({"schemaVersion":2,"name":"SceneD","entities":[
  {"components":{"Meta":{"guid":4720000000000000001,"layer":0,"prefabId":0,"tag":"","team":0},"Transform2D":{"pos":[64.0,64.0],"rot":0.0,"scale":[1.0,1.0]}}},
  {"components":{"Meta":{"guid":4720000000000000002,"layer":0,"prefabId":0,"tag":"","team":0},"Transform2D":{"pos":[128.0,128.0],"rot":0.0,"scale":[1.0,1.0]}}},
  {"components":{"Meta":{"guid":4720000000000000003,"layer":0,"prefabId":0,"tag":"UI_HUD","team":0},"Transform2D":{"pos":[0.0,0.0],"rot":0.0,"scale":[1.0,1.0]},"UIDocument":{"modal":0,"reserved":0,"showOnStart":1,"sourceAssetGuid":9103797948311928834}}}
]})";
constexpr uint64_t kSceneSmokeDdolGuid = 10963355455248361612ull;

} // namespace

int main(int argc, char** argv) {
    std::string projectArg, sceneArg, screenshotArg;
    long frames = 0;
    bool smoke = false, smokeScene = false, smokeLight = false, smokeFx = false,
         smokeViewport = false, validate = false, vsync = false;
    // L31（review 2026-10-09）：未知/残缺参数原静默落空——`--frames abc` 经 atoi→0
    // 使 paced 反转为 true，自动化调用变交互模式无限挂住。未知/非数字 = 响亮退出。
    const auto usage = [] {
        std::fprintf(stderr,
                     "用法：lemon-game [--project <dir>] [--scene <name>] [--frames N] "
                     "[--smoke] [--smoke-scene] [--smoke-light] [--smoke-fx] "
                     "[--smoke-viewport] [--vsync] [--validate] "
                     "[--screenshot <png>（须配 --frames N）]\n");
    };
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--project") && i + 1 < argc) projectArg = argv[++i];
        else if (!std::strcmp(argv[i], "--scene") && i + 1 < argc) sceneArg = argv[++i];
        else if (!std::strcmp(argv[i], "--frames") && i + 1 < argc) {
            char* end = nullptr;
            frames = std::strtol(argv[++i], &end, 10);
            if (end == argv[i] || *end != '\0' || frames < 0 || frames > 100000000) {
                LEMON_ERROR("lemon-game：--frames 需为非负整数（0 = 交互模式）：'%s'", argv[i]);
                usage();
                return 2;
            }
        } else if (!std::strcmp(argv[i], "--smoke")) smoke = true;
        else if (!std::strcmp(argv[i], "--smoke-scene")) smokeScene = true;
        else if (!std::strcmp(argv[i], "--smoke-light")) smokeLight = true;
        else if (!std::strcmp(argv[i], "--smoke-fx")) smokeFx = true;
        else if (!std::strcmp(argv[i], "--smoke-viewport")) smokeViewport = true;
        else if (!std::strcmp(argv[i], "--vsync")) vsync = true;
        else if (!std::strcmp(argv[i], "--validate")) validate = true;
        else if (!std::strcmp(argv[i], "--screenshot") && i + 1 < argc)
            screenshotArg = argv[++i]; // 末帧交换链 PNG（调试判据；须配 --frames N）
        else {
            LEMON_ERROR("lemon-game：未知/残缺参数：'%s'", argv[i]);
            usage();
            return 2;
        }
    }
    const std::string exeDir = ExeDir();
    // 交互 = 墙钟累加；自动化 = 每帧恰一步
    const bool paced =
        frames == 0 && !smoke && !smokeScene && !smokeLight && !smokeFx && !smokeViewport;

    // ---- 项目根与入口场景（--project 缺省 = exe 旁 data/，包形态零参启动）----
    // 形态判定（M7b 批①，ADR-022 D2 加严）：包形态 = --project 缺省 ∧ exe 旁
    // data/project.lemon 在场（防 cwd 误触——判定只看 exe 布局，cwd 内同名目录
    // 不认；build 树零参启动照旧 LoadProjectFile 红字退出）。包形态存档走 OS
    // 用户目录（安装器硬前置：Program Files/包体不可写与便携式互斥）
    std::error_code pkgEc;
    const bool packaged =
        projectArg.empty() &&
        fs::is_regular_file(fs::path(exeDir) / "data" / "project.lemon", pkgEc);
    std::string root = projectArg.empty() ? (exeDir + "/data") : projectArg;
    {
        std::error_code ec;
        root = fs::absolute(fs::path(root), ec).generic_string();
    }
    const assets::ProjectFile pf = assets::LoadProjectFile(root);
    if (!pf.ok) {
        LEMON_ERROR("lemon-game：project.lemon 不可用（路径 %s——--project <dir> 指定项目根）",
                    root.c_str());
        return 1;
    }
    // ---- M13 批①：项目视口配置（ADR-028 D1–D6/S1）——缺省/非法 = 旧行为 ----
    // --smoke-viewport = 引擎侧夹具（项目无关）：设计 960×720 keep × 窗口 1280×720
    // = 左右黑边；窗口尺寸在下方 create 处同样覆盖
    renderer::ViewportSettings vset = pf.viewport;
    if (smokeViewport) vset = {true, 960, 720, renderer::StretchMode::Keep};
    // 包形态启动全量校验（M7b 批②；ADR-022 D5）：manifest.pkg.json files[] 逐件
    // FNV1a64 对账（意外损坏/坏拷贝/非恶意篡改检测——无签名边界见 D11）。清单
    // 缺失/不可解析 = 包不完整（packager 自检关键件口径）红字拒启；任一失配件
    // 逐行红字 + 拒启（不静默跳过）。插在存档根决策前 = 坏包最快路径退出，
    // GPU/窗口零初始化（批① 同源纪律）。dev 形态不校验（回退扫描既有）。
    if (packaged) {
        const assets::PkgIntegrity v = assets::VerifyPkgIntegrity(root);
        if (!v.present) {
            LEMON_ERROR("lemon-game：包完整性清单缺失/不可解析（%s/.lemon/manifest.pkg.json"
                        "——包不完整，重新出包）",
                        root.c_str());
            return 1;
        }
        if (!v.ok) {
            for (const std::string& problem : v.problems)
                LEMON_ERROR("lemon-game：包完整性：%s", problem.c_str());
            LEMON_ERROR("lemon-game：包完整性校验失败：%u/%u 件异常——拒绝启动"
                        "（意外损坏/坏拷贝：重新出包或重装）",
                        v.failures, v.files);
            return 1;
        }
        LEMON_LOG("lemon-game：包完整性校验过：%u 件 %.2f MiB %.1f ms", v.files,
                  (double)v.bytes / 1048576.0, v.ms);
    }
    // 存档根（D2 双根）：dev = <root>/.lemon/saves（demo/测试零迁移负担——显式
    // root 的既有口径逐位不变）；包形态 = OS 用户目录 <base>/<name>/saves——
    // 不可建/不可写 = 红字退出（不静默回退安装目录：本就不可写；entryScene
    // 红字纪律同源）。name 单段目录钉死（将来 Auto-Cloud 云档路径稳定性）
    std::string savesDir;
    if (packaged) {
        const platform::UserSaveDir ud = platform::ResolveUserSaveDir(pf.name);
        if (!ud.ok) {
            LEMON_ERROR("lemon-game：包形态存档目录不可用（项目名 '%s'——详见上方红字）",
                        pf.name.c_str());
            return 1;
        }
        savesDir = ud.path + "/saves";
        LEMON_LOG("lemon-game：包形态存档 → %s", savesDir.c_str());
    } else {
        savesDir = assets::SaveStore::ProjectSavesDir(root);
    }
    std::string entryScene = sceneArg.empty() ? assets::ResolveEntryScene(root, pf) : sceneArg;
    if (entryScene.empty()) {
        LEMON_ERROR("lemon-game：入口场景不可解析（entryScene 未声明且场景不唯一/为零——"
                    "编辑器内 project.lemon 写入 entryScene）");
        return 1;
    }
    if (!fs::is_regular_file(fs::path(root) / entryScene)) {
        LEMON_ERROR("lemon-game：入口场景文件缺失：%s/%s", root.c_str(), entryScene.c_str());
        return 1;
    }

    // ---- 窗口 / 设备（pipeline cache 显式传项目内可写位——cwd 相对默认不触发）----
    // 顺序纪律（实测坑）：设备须先于 ScriptHost——CoreCLR 装载会重写
    // DYLD_FALLBACK_LIBRARY_PATH（.NET 自持路径替换 dyld 默认回退表），此后
    // vkCreateInstance 对裸文件名 library_path 的验证层 dlopen 找不到 brew 层
    // （VK_ERROR_LAYER_NOT_PRESENT，--validate 实抓；编辑器同为设备先行故无此症）
    InputCollector input;
    // 包形态 ICD 自举（M7a 批⑤；mac 专属——Windows 侧 Vulkan ICD 由显卡驱动
    // 注册表发现，无注册位问题）：Vulkan loader 的 ICD 发现默认走系统注册位
    // （brew /usr/local/etc/vulkan/icd.d）——干净机无注册位则 libMoltenVK 永不
    // 装载。exe 旁 MoltenVK_icd.json 在场 = packager 产物，显式指包内清单
    // （library_path 相对清单自身解析，随包可搬迁）；不覆写用户显式设置（调试态
    // 注入系统 MoltenVK 仍优先）。须在 Device::Create（vkCreateInstance）前。
#if defined(__APPLE__)
    if (const char* prevIcd = getenv("VK_ICD_FILENAMES"); !prevIcd || !*prevIcd) {
        std::error_code icdEc;
        const fs::path bundledIcd = fs::path(exeDir) / "MoltenVK_icd.json";
        if (fs::is_regular_file(bundledIcd, icdEc))
            setenv("VK_ICD_FILENAMES", bundledIcd.string().c_str(), /*overwrite=*/0);
    }
#endif
    // 窗口默认尺寸 = 设计分辨率逻辑点（ADR-028 D-⓪h；无配置 = 1280×720 旧值）。
    // smoke-viewport 夹具固定 16:9 窗口 × 4:3 设计 = 黑边可见
    int winW = vset.hasViewport ? (int)vset.width : 1280;
    int winH = vset.hasViewport ? (int)vset.height : 720;
    if (smokeViewport) {
        winW = 1280;
        winH = 720;
    }
    auto window = Window::Create({.title = pf.name.c_str(), .width = winW, .height = winH});
    if (!window) return 1;
    window->SetEventObserver(&InputCollector::OnEvent, &input);

    rhi::DeviceDesc dd;
    dd.appName = "lemon-game";
    dd.debugLayer = validate;
    const std::string cachePath = (fs::path(root) / ".lemon" / "game" / "pipeline-cache.bin")
                                      .string(); // DeviceDesc 只持指针——串须长于 Create
    dd.pipelineCachePath = cachePath.c_str();
    auto device = rhi::Device::Create(dd);
    if (!device) return 1;
    rhi::SwapchainDesc sd;
    sd.nativeWindow = window->NativeHandle();
    // soak 姿势 = 自动化步进 + FIFO 呈现（--vsync）：每帧一步走 60Hz 真实节奏
    // （D2 判据 432k 帧 = 2h@60Hz 同口径）；自动化默认 IMMEDIATE 系 bench 口径，
    // 长跑灌帧会被 macOS 合成器节流至 drawable 池枯竭（2026-10-12 四轮 soak
    // sample 同栈实证：主线程阻塞于 nextDrawable，画面冻结 + 事件停轮询）。
    sd.present = (paced || vsync) ? rhi::PresentModePref::Fifo : rhi::PresentModePref::Immediate;
    if (!device->CreateSwapchain(sd)) return 1;

    // ---- C# 宿主（窗口/设备之后、World 装配之前：脚本即游戏，装配失败响亮退出；
    // entry dll 解析链：exe 旁 runtime/（pack 形态，CMake POST_BUILD 暂存）→
    // LEMON_SCRIPT_DIR（构建树回退）——替换编译期宏单源依赖（ADR-016 清障 #6））----
    std::string entryDir = exeDir + "/runtime";
#ifdef LEMON_SCRIPT_DIR
    if (!fs::is_regular_file(fs::path(entryDir) / "Lemon.Entry.dll")) entryDir = LEMON_SCRIPT_DIR;
#endif
    if (!fs::is_regular_file(fs::path(entryDir) / "Lemon.Entry.dll")) {
        LEMON_ERROR("lemon-game：Lemon.Entry 运行时缺失（%s/runtime/ 与构建树均无——"
                    "cmake --build lemon-game 暂存或批⑤ packager 拷入）",
                    exeDir.c_str());
        return 1;
    }
    scripting::ScriptHost host;
    const std::string gameDll = (fs::path(root) / ".lemon" / "bin" / "Game.dll").string();
    // M8 批⑬：帧事件注册表注入（须先于 LoadUserAssembly——GameMain.Configure 的
    // AnimEvents.Define 在装载期解析名字）。寻址 = 固定契约路径 + tables 目录
    // 大小写折叠回退（项目拼写不一）；缺表 = 空注入（裸 id 模式保底）
    {
        std::string regPath = (fs::path(root) / assets::kAnimEventTableRelPath).string();
        if (!fs::is_regular_file(regPath))
            for (const char* spell : {"Tables", "tables"}) {
                const std::string cand =
                    (fs::path(root) / "Assets" / spell / "anim-events.tab").string();
                if (fs::is_regular_file(cand)) {
                    regPath = cand;
                    break;
                }
            }
        std::string regText;
        if (fs::is_regular_file(regPath)) {
            std::ifstream rf(regPath, std::ios::binary);
            regText.assign((std::istreambuf_iterator<char>(rf)),
                           std::istreambuf_iterator<char>());
        }
        std::string regErr;
        if (!assets::SetAnimEventTable(regText, &regErr) && !regErr.empty())
            LEMON_WARN("lemon-game：帧事件注册表拒绝（%s）：%s——裸 id 模式",
                       regPath.c_str(), regErr.c_str());
    }
    if (!fs::is_regular_file(gameDll)) {
        LEMON_ERROR("lemon-game：用户程序集缺失：%s（构建归编辑器/packager——先用编辑器"
                    "打开项目编译 Game/）",
                    gameDll.c_str());
        return 1;
    }
    // dotnetRoot 恒传 entryDir（M7a 批⑤ 包形态：self-contained 平铺 libhostfxr
    // 在场即命中;dev 形态该目录只有托管件——CoreCLRHost 落空后回退 env/brew 链，
    // 行为与批④的 nullptr 等价）
    if (!host.Initialize(entryDir.c_str(),
                         (entryDir + "/Lemon.Entry.runtimeconfig.json").c_str(),
                         (entryDir + "/Lemon.Entry.dll").c_str()) ||
        !host.LoadUserAssembly(gameDll.c_str())) {
        LEMON_ERROR("lemon-game：C# 宿主装配失败（%s）", gameDll.c_str());
        return 1;
    }

    // ---- 程序化页（白精灵槽 0 + 位图字体槽 1）+ 资产纹理（槽 2 起）----
    renderer::AtlasRegistry atlas;
    renderer::BitmapFont font;
    uint32_t whiteSprite = 0;
    uint32_t glowSprite = 0; // M8 批③：径向渐变蒙版页（SpriteMask 蒙版光夹具/模板复用）
    auto BuildProceduralPages = [&](rhi::Device& d) {
        std::vector<uint8_t> px((size_t)kWhiteCellPx * kWhiteCellPx * 4, 0xFF);
        rhi::Texture tex = d.CreateTexture(
            {.width = kWhiteCellPx, .height = kWhiteCellPx, .debugName = "gameWhite"});
        d.UploadTexture(tex, px.data(), px.size());
        d.BindTextureToSlot(tex, 0);
        atlas.RegisterAtlas(0, tex, kWhiteCellPx, kWhiteCellPx);
        whiteSprite = atlas.AddSprite(0, 0, 0, kWhiteCellPx, kWhiteCellPx);
        font.Init(d, atlas, 1); // 程序化 ASCII 字体页（fx 飘字渲染）
        d.BindSamplerToSlot(d.CreateSampler({}), 0);
        d.BindSamplerToSlot(d.CreateSampler({.min = rhi::FilterMode::Point,
                                             .mag = rhi::FilterMode::Point}),
                            1);
        // M8 批③ glow 页：白 RGB + alpha 径向渐变（LightRadialAttenuation 同式——
        // 蒙版因子 = rgb×a 的 alpha 造型类素材）。顶部槽段（资产页 2 起不冲突，
        // #L20 记账 +1 = 顶部段 249/250/251 三槽）
        constexpr uint32_t kGlowPx = 128;
        px.assign((size_t)kGlowPx * kGlowPx * 4, 0xFF);
        for (uint32_t y = 0; y < kGlowPx; ++y)
            for (uint32_t x = 0; x < kGlowPx; ++x) {
                const float dx = ((float)x + 0.5f) / (float)kGlowPx - 0.5f;
                const float dy = ((float)y + 0.5f) / (float)kGlowPx - 0.5f;
                const float dn = std::sqrt(dx * dx + dy * dy) * 2.0f; // 边缘半宽 = 0.5 → dn=1
                const float a = renderer::LightRadialAttenuation(dn);
                px[((size_t)y * kGlowPx + x) * 4 + 3] = (uint8_t)(a * 255.0f + 0.5f);
            }
        rhi::Texture glowTex = d.CreateTexture(
            {.width = kGlowPx, .height = kGlowPx, .debugName = "gameGlowMask"});
        d.UploadTexture(glowTex, px.data(), px.size());
        d.BindTextureToSlot(glowTex, renderer::kGlowTexSlot);
        atlas.RegisterAtlas(renderer::kGlowTexSlot, glowTex, kGlowPx, kGlowPx);
        glowSprite = atlas.AddSprite(renderer::kGlowTexSlot, 0, 0, kGlowPx, kGlowPx);
    };
    BuildProceduralPages(*device);

    assets::AssetIndex index;
    if (!index.Open(root, atlas.SpriteCount() + 1)) return 1;
    assets::TextureStore textures;
    assets::AtlasStore bakedAtlas;
    uint32_t atlasPages = 0;
    const std::string bakedAtlasPath = (fs::path(root) / assets::kBakedAtlasRelPath).string();
    std::error_code atlasEc;
    if (fs::is_regular_file(bakedAtlasPath, atlasEc)) {
        // 包形态（批⑥ LAT1）：sprite 源不入包、链路全走图集 .baked——装载失败 =
        // 包完整性事故，响亮退出不回退（manifest 号账与 LAT1 几何账 packager 同轮）
        bakedAtlas.Init(*device, &atlas, index, /*firstSlot=*/2);
        if (!bakedAtlas.Load(bakedAtlasPath)) return 1;
        atlasPages = bakedAtlas.PageCount();
    } else {
        textures.Init(*device, &atlas, index, /*firstSlot=*/2);
        textures.LoadAll();
    }

    // ---- M7c 批①：Fx 飘字字体页（project.lemon fxFont → 烘焙页；编辑器/
    // packager 烤好 .baked 在场才装载——运行时零 FreeType 零栅格化红线，缺档 =
    // 内置 5×7 页降级红字）----
    if (pf.fxFont != 0) {
        if (index.FindByGuid(pf.fxFont) != nullptr) { // 在场性判存（条目内容不用）
            const std::string dst = assets::FontBakedPath(root, pf.fxFont);
            std::error_code fontEc;
            if (fs::is_regular_file(dst, fontEc))
                font.LoadBaked(*device, atlas, renderer::BitmapFont::kDefaultBakedSlot,
                               dst.c_str());
            else
                LEMON_WARN("lemon-game：fxFont 烘焙产物缺失（编辑器打开项目后台烤制"
                           "后重试）：%s——飘字用内置 5×7 页",
                           dst.c_str());
        } else {
            LEMON_WARN("lemon-game：fxFont 指向的字体资产不存在（guid %016llx）——"
                       "飘字用内置 5×7 页",
                       (unsigned long long)pf.fxFont);
        }
    }

    // ---- 音频（静音降级一等公民：无设备 = 红字 Warn 不阻断）----
    audio::AudioEngine audio;
    audio.Init();
    audio::AudioMount audioMount(audio);

    // ---- 游戏 UI（RmlUi over RHI；直渲染 swapchain → rtFormat = 交换链格式）----
    ui::UiSubsystem ui;
    if (!ui.Init(*device, device->SwapchainFormat(), window->NativeHandle()))
        LEMON_WARN("lemon-game：UiSubsystem 初始化失败（UI 缺席降级运行）");
    // ③d-1 dp 坐标系（模板 RCSS 按 720 参考高）；M13 批①：dp 参考高 = 设计高
    ui.SetDpReferenceHeight(vset.hasViewport ? vset.height : 720);

    // ---- 装配：hooks 三族 + UI 解析器/贴图桥 + 字体链 ----
    GameHost hostState;
    g_host = &hostState;
    assets::PrefabCache prefabs;
    hostState.index = &index;
    hostState.scripts = &host;
    hostState.ui = &ui;
    hostState.projectRoot = root;
    hostState.saveDir = savesDir; // M7b 批①：双根决策落点（dev 项目内 / 包 OS 目录）
    hostState.pf = pf;
    scripting::SetEditorAssetHooks({HookSpriteOf, HookInstantiate});
    scripting::SetScriptIoHooks({HookSaveFlush});
    scripting::SetUiHooks({HookUiApplyOps, HookUiDrainEvents});
    scripting::SetSceneSourceHooks({HookResolveScene}); // 批⑦：SceneManager.LoadScene 寻址
    // 贴图桥（批③b 同款两协议）：guid:<16hex> 直引 | 相对路径 → 项目精灵页
    auto ResolveAtlasSprite = [&](uint32_t spriteId, rhi::Texture& tex, uint32_t& w,
                                  uint32_t& h) {
        if (!atlas.IsValidSprite(spriteId)) return false; // 未导入/空洞
        const renderer::SpriteInfo& si = atlas.GetSprite(spriteId);
        const rhi::Texture t = atlas.AtlasTexture(si.atlasIndex, w, h);
        if (!t.IsValid()) return false;
        tex = t;
        return true;
    };
    ui.SetTextureResolver([&](const std::string& source, rhi::Texture& tex, uint32_t& w,
                              uint32_t& h) {
        if (source.rfind("guid:", 0) == 0) {
            const assets::IndexedEntry* e =
                index.FindByGuid(assets::HexToGuid(source.substr(5)));
            if (!e || e->type != assets::AssetType::Sprite) return false;
            return ResolveAtlasSprite(e->spriteId, tex, w, h);
        }
        std::error_code ec;
        const fs::path rel = fs::relative(fs::path(source), fs::path(root), ec);
        if (ec) return false;
        const std::string relStr = rel.generic_string();
        if (relStr.empty() || relStr == "." || relStr.front() == '.') return false; // 越出根
        const assets::IndexedEntry* e = index.FindByPath(relStr);
        if (!e || e->type != assets::AssetType::Sprite) return false;
        return ResolveAtlasSprite(e->spriteId, tex, w, h);
    });
    // 通道 B 文档解析器（C# UI.Show 未装载文档名现载）
    ui.SetDocumentResolver([&](const std::string& relPath, std::string& absPath) {
        const assets::IndexedEntry* e = index.FindByPath(relPath);
        if (!e || e->type != assets::AssetType::Rml) return false;
        absPath = index.AbsolutePath(*e);
        return true;
    });
    // M10 批④（ADR-023 D6）：locale 表镜像（Assets/tables/locale.tab → {{tr:}}
    // 装载期替换数据源；缺表 = 零翻译直通——kit 零表语义，不阻断）。列契约/
    // 回退语义归 UiSubsystem（引擎单源），此处只读盘。**盘上直读不经 AssetIndex**
    //（lemon-game 消费模板拷贝时 .lemon/manifest.json 可能不含新文件——rcss/rml/
    // tab 文件面本就不依赖 manifest）。路径约定 = 小写 Assets/tables/（vs 既有
    // tracked 约定单源）；大写变体仅作折迭容忍（编辑器 FindByPathFold 同款口径）。
    {
        std::string tabText;
        const char* kTabPaths[] = {"Assets/tables/locale.tab",
                                   "Assets/Tables/locale.tab"};
        for (const char* rel : kTabPaths)
            if (ReadFileText(fs::path(root) / rel, tabText)) break;
        if (!tabText.empty()) {
            const assets::TableData tab = assets::ParseTableJson(tabText);
            if (tab.ok) {
                ui.SetLocaleTable(tab.rows);
            } else {
                LEMON_WARN("lemon-game：locale 表解析失败（%s）——零翻译直通",
                           tab.error.c_str());
            }
        } else {
            LEMON_LOG("lemon-game：无 locale 表（Assets/tables/locale.tab）——零翻译直通");
        }
    }
    // 字体链（ADR-016 清障 #6）：<root>/Fonts/（packager 拷入）→ 引擎源树 Noto 回退；
    // 项目字体（Assets 下 otf/ttf/ttc → fallback，编辑器 LoadProjectFonts 同款）
    {
        const fs::path packFont = fs::path(root) / "Fonts" / "NotoSansSC-Regular.otf";
        std::error_code ec;
        bool mainLoaded = false;
        if (fs::is_regular_file(packFont, ec)) {
            mainLoaded = ui.LoadFontFace(packFont.string().c_str(), "Noto Sans SC",
                                         /*fallback=*/true);
        }
#ifdef LEMON_ENGINE_FONT_DIR
        if (!mainLoaded)
            ui.LoadFontFace(LEMON_ENGINE_FONT_DIR "/NotoSansSC-Regular.otf", "Noto Sans SC",
                            /*fallback=*/true);
#endif
        for (const assets::IndexedEntry& e : index.Entries()) {
            std::string ext = fs::path(e.relPath).extension().string();
            for (char& c : ext) c = (char)std::tolower((unsigned char)c);
            if (ext != ".otf" && ext != ".ttf" && ext != ".ttc") continue;
            ui.LoadFontFace(index.AbsolutePath(e).c_str(), e.FileName().c_str(),
                            /*fallback=*/true);
        }
    }

    // ---- World（默认 20 系统全量管线 + RenderExtractSystem = Extract 阶段管线
    // 驱动形态——编辑器不装（插值时序契约），lemon-game 装配期消费＝批③移交件）----
    ecs::World world;
    world.InstallDefaultSystems();
    renderer::RenderableManager rm;
    world.Pipeline().AddSystem(std::make_unique<renderer::RenderExtractSystem>(atlas, rm));
    world.Pipeline().ResolveOrder();
    ecs::Scene& scene = world.CreateScene("game");
    world.SetActiveScene(&scene);

    // ---- 场景装载 + GUID 归一（spriteId 漂移后按 guid 复原——runtime/编辑器 id
    // 数值不同无害的落点）----
    {
        std::string sceneText;
        if (!ReadFileText(fs::path(root) / entryScene, sceneText) ||
            !ecs::SceneArchive::Load(scene, sceneText)) {
            LEMON_ERROR("lemon-game：入口场景装载失败：%s", entryScene.c_str());
            return 1;
        }
        const IdxSpriteRefSource spriteSrc(index);
        const assets::SpriteRefStats st = assets::ResolveSpriteRefs(scene, spriteSrc);
        if (st.danglingGuid)
            LEMON_WARN("lemon-game：场景 sprite 引用悬空 %u 处（渲染保留旧号）",
                       st.danglingGuid);
        { // M9 批②：tilemap tileset 解析（初装点；换场点 = afterBuild 同构）
            const IdxPlayCacheSource tilemapSrc(index);
            assets::ResolveTilemap(scene, tilemapSrc);
        }
        // 批⑥b F2：初始人口建档+打标——"零未打标"从第一帧成立（首次 LoadScene 的
        // 组清场才能收走初始实体；档案名 = "name" 段恢复值 = scene.Name()）。
        // 批⑦：isLoaded=true——入口场景即已装载（C# sceneCount/GetSceneAt 查询面）
        const uint32_t entryHandle =
            world.CreateSceneRecord(scene.Name(), entryScene.c_str());
        if (ecs::World::SceneRecord* r = world.FindSceneRecord(entryHandle))
            r->isLoaded = true;
        ecs::StampSceneMembership(scene, entryHandle);
        world.SetActiveSceneHandle(entryHandle);
    }

    // ---- --smoke-light 播种（M8 批③）：蒙版灯 + 点光 + blob 引擎侧夹具（项目
    // 无关——"干净包零 C++"口径的机器证：场景组件驱动光照，游戏代码零参与）。
    // guid 段 4730… 避开 4700/4710/4720（--smoke-scene 夹具段）。全禁用落场 =
    // 前段帧走关灯原路径；f70 使能（smoke-light 帧机见主循环）----
    ecs::Entity lightSmGlobal = ecs::Entity::Null(), lightSmMask = ecs::Entity::Null(),
                lightSmPoint = ecs::Entity::Null(), lightSmBlob = ecs::Entity::Null();
    if (smokeLight) {
        auto seedEnt = [&](const char* tag, uint64_t guid, Vec2 pos) {
            ecs::Entity e = scene.Create();
            ecs::Meta& m = scene.Emplace<ecs::Meta>(e);
            m.guid = guid;
            std::snprintf(m.tag, sizeof(m.tag), "%s", tag);
            scene.Emplace<ecs::Transform2D>(e).pos = pos;
            return e;
        };
        lightSmGlobal = seedEnt("SmLightGlobal", 4730000000000000001ull, Vec2{640, 360});
        {
            ecs::Light2D& lt = scene.Emplace<ecs::Light2D>(lightSmGlobal);
            lt.type = ecs::kLightTypeGlobal;
            lt.color = 0xFFD6F4FFu; // 暖白（编辑器 smoke-light 同款）
            lt.intensity = 0.35f;   // 留暗——ambient 不得饱和（LDR 钳 1，b2 观感轮教训）
            lt.flags = 0;
        }
        lightSmMask = seedEnt("SmLightMask", 4730000000000000002ull, Vec2{640, 360});
        {
            ecs::Light2D& lt = scene.Emplace<ecs::Light2D>(lightSmMask);
            lt.type = ecs::kLightTypeSpriteMask;
            lt.blend = ecs::kLightBlendAdditive;
            lt.color = 0xFF0000FFu; // 纯红（r|g<<8|b<<16|a<<24）
            lt.intensity = 1.0f;
            lt.range = 160.0f; // 蒙版四边形半边 = range（贴图即造型、无径向衰减）
            lt.maskSprite = glowSprite;
            lt.flags = 0;
        }
        lightSmPoint = seedEnt("SmLightPoint", 4730000000000000003ull, Vec2{980, 520});
        {
            ecs::Light2D& lt = scene.Emplace<ecs::Light2D>(lightSmPoint);
            lt.type = ecs::kLightTypePoint;
            lt.blend = ecs::kLightBlendAdditive;
            lt.color = 0xFFFF0000u; // 蓝
            lt.intensity = 1.2f;
            lt.range = 200.0f;
            lt.flags = 0;
        }
        lightSmBlob = seedEnt("SmBlob", 4730000000000000004ull, Vec2{900, 300});
        {
            ecs::BlobShadow2D& bs = scene.Emplace<ecs::BlobShadow2D>(lightSmBlob);
            bs.radius = 48.0f;
            bs.aspect = 1.4f;
            bs.opacity = 0.0f; // 关落场（opacity=0 = 不存在——提取侧滤除，批③口径）
        }
        // 盖章归并入场景组（评审 P2：播种于 StampSceneMembership 之后——补章防
        // kSceneHandleUnassigned 孤儿污染组合 smoke 态的组计数断言；幂等：已指派不动）
        ecs::StampSceneMembership(scene, world.ActiveSceneHandle());
        LEMON_LOG("lemon-game smoke-light: 播种 4 实体（Global/蒙版红/点光蓝/blob，全关）");
    }
    if (smokeLight && (smoke || smokeScene))
        LEMON_WARN("lemon-game：--smoke-light 与 --smoke/--smoke-scene 组合态未定义"
                   "（回归恒单旗标使用）");
    // ---- --smoke-fx 播种（M8 批④）：FX 断言素材（白亮块/暗对照/棋盘条带——
    // bloom/色调/冲击波的像素断言源，引擎侧夹具项目无关）。guid 段 4740… 避开
    // 4700/4710/4720/4730（smoke-scene/light 夹具段）。f30 按当帧相机布位
    //（smoke-light 同款教训——菜单态相机随挂靠点漂移）----
    ecs::Entity fxSmBright = ecs::Entity::Null(), fxSmDark = ecs::Entity::Null();
    ecs::Entity fxSmStripe[6] = {};
    ecs::Entity fxSmGamma = ecs::Entity::Null();
    if (smokeFx) {
        auto seedQuad = [&](const char* tag, uint64_t guid, uint32_t rgba) {
            ecs::Entity e = scene.Create();
            ecs::Meta& m = scene.Emplace<ecs::Meta>(e);
            m.guid = guid;
            std::snprintf(m.tag, sizeof(m.tag), "%s", tag);
            scene.Emplace<ecs::Transform2D>(e);
            ecs::SpriteRenderer& sr = scene.Emplace<ecs::SpriteRenderer>(e);
            sr.spriteId = whiteSprite;
            sr.colorRGBA = rgba;
            return e;
        };
        fxSmBright = seedQuad("SmFxBright", 4740000000000000001ull, 0xFFFFFFFFu);
        fxSmDark = seedQuad("SmFxDark", 4740000000000000002ull, 0x46403C3Cu);
        for (int i = 0; i < 6; ++i)
            fxSmStripe[i] = seedQuad("SmFxStripe", 4740000000000000010ull + (uint64_t)i,
                                     (i & 1) ? 0x46403C3Cu : 0xFFFFFFFFu);
        // gamma 直通锚（2026-10-14 交换链 UNORM 修复）：不透明授权色 (60,76,92)——
        // 双重编码出口会抬到 ~(133,146,158)，f60 基线捕获断言其逐通道直通
        fxSmGamma = seedQuad("SmFxGamma", 4740000000000000003ull, 0xFF5C4C3Cu);
        ecs::StampSceneMembership(scene, world.ActiveSceneHandle()); // 组合 smoke 态防孤儿
        LEMON_LOG("lemon-game smoke-fx: 播种 9 实体（白亮块/暗对照/棋盘×6/gamma 锚）");
    }
    if (smokeFx && (smoke || smokeScene || smokeLight))
        LEMON_WARN("lemon-game：--smoke-fx 与其他 smoke 族组合态未定义"
                   "（回归恒单旗标使用）");
    // ---- --smoke-viewport 播种（M13 批①）：像素闸素材（排序层置顶覆盖模板实体；
    // 与项目无关）。guid 段 4750… 避开 4700/4710/4720/4730/4740 既有夹具段 ----
    ecs::Entity vpSmCenter = ecs::Entity::Null(), vpSmEdge = ecs::Entity::Null();
    if (smokeViewport) {
        auto seedQuad = [&](const char* tag, uint64_t guid, uint32_t rgba) {
            ecs::Entity e = scene.Create();
            ecs::Meta& m = scene.Emplace<ecs::Meta>(e);
            m.guid = guid;
            std::snprintf(m.tag, sizeof(m.tag), "%s", tag);
            scene.Emplace<ecs::Transform2D>(e);
            ecs::SpriteRenderer& sr = scene.Emplace<ecs::SpriteRenderer>(e);
            sr.spriteId = whiteSprite;
            sr.colorRGBA = rgba;
            sr.sortingLayer = 250; // 像素闸素材置顶（覆盖模板场景内容）
            return e;
        };
        vpSmCenter = seedQuad("SmVpCenter", 4750000000000000001ull, 0xFF0000FFu); // 纯红
        vpSmEdge = seedQuad("SmVpEdge", 4750000000000000002ull, 0xFFFFFFFFu);     // 纯白
        ecs::StampSceneMembership(scene, world.ActiveSceneHandle());
        LEMON_LOG("lemon-game smoke-viewport: 播种 2 实体（中心红块 / 设计右缘白竖条）");
    }
    if (smokeViewport && (smoke || smokeScene || smokeLight || smokeFx))
        LEMON_WARN("lemon-game：--smoke-viewport 与其他 smoke 族组合态未定义"
                   "（回归恒单旗标使用）");
    hostState.world = &world;

    // ---- 四缓存 + 存档 + 脚本解析（编辑器 EnterPlay 装配清单同序）----
    {
        const IdxPrefabSource prefabSrc(index);
        prefabs.Build(prefabSrc);
    }
    world.SetSpawnFn([&prefabs, &index](ecs::Scene& s, uint32_t prefabId, Vec2 pos,
                                        uint32_t team) {
        const ecs::Entity e = prefabs.Spawn(s, prefabId, pos, team);
        // td-render-fix 2026-11-16：孵化子树 guid→id 归一（原生工厂路径；生成器
        // authored prefab id=0 恒不渲染 / 编辑器存档 prefab 跨进程 id 漂移自愈）
        if (!e.IsNull()) {
            const IdxSpriteRefSource spriteSrc(index);
            assets::ResolveTreeSpriteRefs(s, spriteSrc, e);
        }
        return e;
    });
    {
        const IdxPlayCacheSource cacheSrc(index);
        assets::BuildClipCache(world, cacheSrc);
        assets::BuildControllerCache(world, cacheSrc);
        assets::BuildTableCache(world, cacheSrc);
    }
    for (uint8_t ch = 0; ch < kSaveChannelCount; ++ch)
        assets::SaveStore::Load(savesDir, ch, world.Saves(ch));
    world.SetScriptBackend(&host);
    host.ResetScriptTime();
    host.ResetPlayDomain();
    // ScriptBox 槽解析（EditorContext::ResolvePlayScripts 同款；批⑥b 起 lambda 化——
    // 入口装配与换场 afterBuild 复用同一序列（F3 镜像））
    auto resolveSceneScripts = [&](ecs::Scene& s) {
        const auto& names = host.BehaviourTypeNames();
        auto typeIdOf = [&](const char* cls) {
            for (size_t i = 0; i < names.size(); ++i)
                if (names[i] == cls) return (int)i;
            return -1;
        };
        s.Each([&](ecs::Entity e) {
            scripting::ScriptBox* sb = s.TryGet<scripting::ScriptBox>(e);
            if (!sb) return;
            // M8.5 批②：场景档 scripts[].fields 已在 BuildInto/Load 装进袋——引擎
            // 侧零 C# 字段知识，原文透传给 attach_ex（Awake 前落值）
            const scripting::ScriptFieldBag* bag = s.TryGet<scripting::ScriptFieldBag>(e);
            for (uint32_t i = 0; i < sb->count; ++i) {
                scripting::ScriptSlot& sl = sb->slots[i];
                if (sl.typeId >= 0) continue;
                const int id = typeIdOf(sl.className);
                if (id < 0) {
                    LEMON_WARN("lemon-game：脚本类型未注册（跳过）'%s'", sl.className);
                    continue;
                }
                host.ResolveSlotBehaviourEx(world, s, e, i, id,
                                            scripting::FieldsJsonOf(bag, sl.className));
            }
        });
    };
    resolveSceneScripts(scene);

    // ---- UI/音频挂载（通道 A 声明装载 + 烤制/装载注册 + 后端接线）----
    uint32_t mountedAudio = 0;
    // 声明装载 lambda 化（换场 afterBuild 复用；ReconcileDocuments 随装载头调用
    // —— M6b 根因收口的不变量层口径）。批⑨ 起入口场景零声明文档 = 返回值恒 0
    //（装载链断言移 RESULT 侧 DocumentLoadCount——code-mount 口径），不再记账
    auto mountSceneUi = [&](ecs::Scene& s) -> uint32_t {
        const IdxUiDocSource uiSrc(index);
        const uint32_t n = ui::MountSceneDocuments(ui, s, uiSrc);
        ui::ReconcileDocuments(ui, uiSrc);
        return n;
    };
    mountSceneUi(scene);
    {
        const IdxAudioSource audioSrc(index);
        mountedAudio = audioMount.MountAll(audioSrc);
    }
    audioMount.WireBackend(world);

    // ---- 换场钩子（批⑥b；SceneSwitcher 编排的宿主件段——引擎件（Fx/Audio.Paused）
    // 编排直兑不经此。afterBuild = 入口装载同序列（F3：漏此段 = 首帧渲染与脚本全哑）----
    world.Switcher().SetHooks({
        .sweep = [&ui] { ui.UnloadDocumentsByOrigin(ui::UiDocOrigin::Scene); },
        .afterBuild = [&](ecs::Scene& s) {
            const IdxSpriteRefSource spriteSrc(index);
            const assets::SpriteRefStats st = assets::ResolveSpriteRefs(s, spriteSrc);
            if (st.danglingGuid)
                LEMON_WARN("lemon-game：换场 sprite 引用悬空 %u 处（渲染保留旧号）",
                           st.danglingGuid);
            const IdxPlayCacheSource tilemapSrc(index); // M9 批②：换场重解析
            assets::ResolveTilemap(s, tilemapSrc);
            resolveSceneScripts(s);
            mountSceneUi(s);
        },
    });

    // ---- M8 批③ 光贴图装配（ADR-019 M1；编辑器 ViewportRenderer 同件镜像，
    // 防第三套实现）。双格式管线：sceneBatcher = RGBA8Unorm 渲 sceneRT（场景段）；
    // batcher（交换链格式，下节）承担合成后豁免段与关灯帧——关灯帧零额外 pass、
    // 命令流与批③ 前逐字相同（08 M8"光照默认关闭零成本"机械口径）。合成目标 =
    // 交换链格式（LightCompositor 头注预留位兑现）。sceneRT/lightRT 懒建（首帧
    // 见灯才建）+ 按质量档重建——QualityManager 游戏壳首接（EMA 渲染帧钟，只降
    // 不升；Quality.h 头注兑现）。声明序先于 RecreateGuard：其回调引用 RT 句柄 ----
    renderer::SpriteBatcher sceneBatcher;
    sceneBatcher.Init(*device, 0, 1, rhi::Format::RGBA8Unorm, /*ringSlot=*/1);
    renderer::LightCompositor lightCompositor;
    lightCompositor.Init(*device, /*ringSlot=*/2, renderer::kSceneRtTexSlot,
                         renderer::kLightRtTexSlot, /*samplerLinear=*/0,
                         rhi::Format::RGBA8Unorm, device->SwapchainFormat());
    renderer::QualityManager quality;
    // review 2026-11-02 F42：smoke-light 同款钉 Low——默认 High 即 fxChain=true，
    // 关灯段混入 FX 成本且「关灯原路径」口径失真（与 smokeFx 同判）。
    // M13 批①：smoke-viewport 同钉 Low（像素闸要确定性色，不吃 tone/FX 链）
    if (smokeFx || smokeLight || smokeViewport) quality.SetTier(renderer::QualityTier::Low);
    // M8 批④ 后处理链（02 §4 FX Pass；编辑器 ViewportRenderer 同件镜像，防第三套
    // 实现）。显示终点 = 交换链（finalTargetFormat 参数化——批③ composite 直写
    // 同款语义）；RT 懒建（fxChain 开帧 EnsureTargets）+ 设备丢失回调自管
    renderer::PostFx postFx;
    postFx.Init(*device, /*samplerLinear=*/0, device->SwapchainFormat());
    std::chrono::steady_clock::time_point lastRenderTime{};
    struct GameLightRt {
        rhi::Texture tex;
        uint32_t w = 0, h = 0;
    } sceneRt, lightRt;
    // review F31：resize 停稳节流状态（编辑器 ViewportRenderer #98 kRtStableFrames
    // 同款上移游戏壳）——拖拽期交换链逐事件变，RT 族（sceneRT/lightRT/fx 四 RT）
    // 逐帧 WaitIdle 重建 = 命令录制期全帧停顿；连续 3 帧同尺寸才提交重建，漂移期
    // 旧尺寸 RT 继续服役（全幅拉伸采样，拖拽中轻微模糊可接受）。首建立即
    struct RtStable {
        uint32_t w = 0, h = 0; // 已提交（RT 服役）尺寸
        uint32_t pendW = 0, pendH = 0, pendFrames = 0;
    } rtStable;
    auto EnsureLightTargets = [&](uint32_t sw, uint32_t sh) {
        // sceneRT 全分辨率跟交换链（resize 后尺寸变 = 自然重建）；lightRT 按质量档
        // 缩放（ADR-019 M5/D8：Low=1/4·Med=1/2·High=全；档变 = 重建，≥8px 防极小）
        if (!sceneRt.tex.IsValid() || sceneRt.w != sw || sceneRt.h != sh) {
            if (sceneRt.tex.IsValid()) {
                device->WaitIdle(); // 低频重建停稳语义（编辑器 EnsureLightTargets 同款）
                device->DestroyTexture(sceneRt.tex);
            }
            sceneRt.w = sw;
            sceneRt.h = sh;
            sceneRt.tex = device->CreateTexture({.width = sw, .height = sh,
                                                 .renderTarget = true,
                                                 .debugName = "gameSceneRT"});
            device->BindTextureToSlot(sceneRt.tex, renderer::kSceneRtTexSlot);
        }
        const float scale = quality.Params().lightRtScale;
        const uint32_t lw = std::max(8u, (uint32_t)std::lroundf((float)sw * scale));
        const uint32_t lh = std::max(8u, (uint32_t)std::lroundf((float)sh * scale));
        if (!lightRt.tex.IsValid() || lightRt.w != lw || lightRt.h != lh) {
            if (lightRt.tex.IsValid()) {
                device->WaitIdle();
                device->DestroyTexture(lightRt.tex);
            }
            lightRt.w = lw;
            lightRt.h = lh;
            lightRt.tex = device->CreateTexture({.width = lw, .height = lh,
                                                 .renderTarget = true,
                                                 .debugName = "gameLightRT"});
            device->BindTextureToSlot(lightRt.tex, renderer::kLightRtTexSlot);
        }
    };

    // ---- 设备丢失重建（resize 触发整设备重建：程序化页 → 资产页 → UI 全量重载，
    // 编辑器 "editor-viewport"→"asset-gpu" 两段式同序）----
    // L37（review 2026-10-09）：token 持有 + 作用域尾反注册——回调按引用捕获
    // 本栈帧对象（atlas/textures/ui），RHI.h 自述契约「不摘除 = 设备丢失重建 UAF」；
    // guard 晚于被捕获对象声明 = 析构先于它们，token 生命期正确覆盖
    struct RecreateGuard {
        rhi::Device* device;
        rhi::Device::RecreateCallbackId id;
        ~RecreateGuard() {
            if (device) device->RemoveRecreateCallback(id);
        }
    } recreateGuard{device.get(), device->AddRecreateCallback("game-assets", [&](rhi::Device& d) {
        sceneRt.tex = {}; // 光贴图 RT 句柄随设备亡（懒建口径：下次开灯帧重建重绑）
        lightRt.tex = {};
        atlas.Reset();
        BuildProceduralPages(d);
        if (atlasPages) bakedAtlas.RebuildAll(d);
        else textures.RebuildAll(d);
        ui.ReloadAllDocuments();
    })};

    // ---- 渲器件（colorFormat = 交换链格式：动态渲染管线唯一格式依赖）----
    renderer::SpriteBatcher batcher;
    batcher.Init(*device, 0, 1, device->SwapchainFormat());
    device->SavePipelineCache();

    renderer::Camera2D gameCam;
    renderer::CameraFollowState camFollow; // 首帧吸附目标（默认位 = ResetCameraFollow 同款）
    gameCam.center = {640.0f, 360.0f};
    if (vset.hasViewport) { // M13 批①（ADR-028 D6）：相机中心/半高 = 设计分辨率
        gameCam.center = {vset.width * 0.5f, vset.height * 0.5f};
        gameCam.halfHeight = vset.height * 0.5f;
    }
    // M13 批①：每帧视口适配（无配置 = 全幅 + 交换链比——与旧路径逐字同义）
    auto FrameFit = [&](uint32_t sw, uint32_t sh) {
        return vset.hasViewport
                   ? renderer::FitViewport(sw, sh, vset.width, vset.height, vset.stretch)
                   : renderer::ViewportFit{0, 0, sw, sh, (float)sw / (float)sh};
    };

    // ---- 主循环 ----
    const auto NowS = []() {
        return std::chrono::duration<double>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    };
    uint64_t frame = 0;
    double frameSec = 0, prevS = NowS();
    uint32_t statFrames = 0;
    float acc = 0.0f, alpha = 1.0f;
    bool prevLeft = false;
    bool hudShown = false; // 进局观察位（smoke 点击驱动 → HUD 文档显示）
    bool cardsShown = false; // 动态文档观察位（升级三选一/死亡对话 = cards.rml：
                             // C# UI.Show 动态弹卡链——2026-10-04 真人验收发现回归
                             // 只断言 hud 后补；断言面 = 本 smoke 夹具（模板）——
                             // demo 卡片 2026-11-23 起同为文档线（M10 批⑤ D8））
    // --smoke 流程驱动（smoke-template 引擎直灌三帧机同款）：菜单就绪后点
    // 「开始游戏」→ 进局——UI 点击→UiEvent→C# 流程→prefab spawn→渲染提取的
    // 机器面端到端。150 定位（盒中心保持指针，Update 建悬停）→151 down→152 up
    float smokePtrX = 0, smokePtrY = 0;
    bool smokeHold = false;
    // --smoke-scene 换场四跳（批⑦：Main→B→C→B 同名重装→D）。每跳七面断言：
    // 旧组归零至 DDOL 来源基数 / DDOL 系精确清单句柄不变 / 零孤组 / 新组 3 实体
    // / origin=Scene 卸载 + 新声明装载 / Audio.Paused 强制清 / Fx 整场清 / 档案
    // isLoaded 翻转 / 每载一档新句柄。事件序断言归 script-tests TestSceneSdk（验收
    // 分工 D4）。
    struct SceneHopDoc { const char* name; const char* json; };
    const SceneHopDoc sceneHops[4] = {
        {"SceneB", kSceneSmokeSceneB}, {"SceneC", kSceneSmokeSceneC},
        {"SceneB", kSceneSmokeSceneB}, {"SceneD", kSceneSmokeSceneD}};
    int sceneHop = -1; // -1 未发起；0..3 进行中；4 完成
    uint32_t sceneHopPrev = 0, sceneHopEntry = 0, sceneHopHandles[4] = {0, 0, 0, 0};
    bool sceneHopOk[4] = {false, false, false, false};
    // 第 5 跳 async（批⑧）：-1 未发；0 门关观测中；1 已开门待激活；2 终态
    int sceneHopAsync = -1;
    uint32_t sceneAsyncOp = 0;
    bool sceneHopAsyncOk = false;
    bool asyncMonotonic = false, asyncHashStable = true, asyncCapped = true;
    uint64_t asyncHashBaseline = 0;
    float asyncLastProgress = 0.0f;
    int asyncGateHold = 0;
    ecs::Entity sceneSmokeDdol = ecs::Entity::Null();
    std::vector<ecs::Entity> sceneDdolBaseline; // 首跳前 DDOL 系快照（精确清单对照）
    std::vector<SpritePacket> textPackets, fxBarPackets;
    std::chrono::steady_clock::time_point lastFxTime{};
    // --smoke-light 帧机（M8 批③）：f70 使能（含 blob opacity=0.5）→ f100 捕获
    // lightRT → f102 取回断言（蒙版红光斑 r 通道 Δ / blob 椭圆暗斑 Δ / plan 计数）
    // → f110/126/142 三档 SetTier + f118/134/150 lightRT 尺寸 → f200 全关（blob
    // opacity=0——"opacity=0 = 关"口径，f200 后帧回关灯原路径）。帧尾驱动 → 下一帧
    // Step（RenderExtractSystem）生效。
    int lightCapReq = 0; // 3 = lightRT（编辑器 smoke-light 同编码）
    uint64_t lightCapFrame = 0;
    bool smPlanOk = false, smMaskOk = false, smBlobOk = false, smTierOk = false;
    uint32_t smTierW[3] = {0, 0, 0}, smTierH[3] = {0, 0, 0};
    auto lightSmokeFrame = [&](uint64_t f) {
        auto setLights = [&](uint16_t flags, float blobOpacity) {
            for (ecs::Entity e : {lightSmGlobal, lightSmMask, lightSmPoint})
                if (scene.Alive(e))
                    if (ecs::Light2D* lt = scene.TryGet<ecs::Light2D>(e)) lt->flags = flags;
            if (scene.Alive(lightSmBlob))
                if (ecs::BlobShadow2D* bs = scene.TryGet<ecs::BlobShadow2D>(lightSmBlob))
                    bs->opacity = blobOpacity;
        };
        if (f == 70) {
            // 布位跟随当帧相机（菜单态相机随场景挂靠点漂移——实测中心 0,0 而非
            // 初值 640,360；固定世界坐标会整体出视野）。布局：蒙版灯 = C；点光 =
            // C+(-340,160)；blob = C+(260,-60)；远角对照 = C+(560,-280)（三光源
            // 影响域全外——纯 ambient 底）
            const Vec2 c = gameCam.center;
            auto place = [&](ecs::Entity e, Vec2 pos) {
                if (scene.Alive(e)) scene.Get<ecs::Transform2D>(e).pos = pos;
            };
            place(lightSmMask, c + Vec2{0.0f, 0.0f});
            place(lightSmPoint, c + Vec2{-340.0f, 160.0f});
            place(lightSmBlob, c + Vec2{260.0f, -60.0f});
            setLights(ecs::kLightEnabled, 0.5f);
            LEMON_LOG("smoke-light: f%llu 使能全灯 + blob（三段式开跑，布位锚 %.0f,%.0f）",
                      (unsigned long long)f, c.x, c.y);
        } else if (f == 99) {
            // 帧尾驱动 → 预约下一帧（f100 渲染期录制；编辑器帧头驱动 vs 此处帧尾，
            // 差一帧对齐）
            lightCapReq = 3;
            lightCapFrame = f + 1;
        } else if (f == 102) {
            // lightRT 取回 + 断言（无场景内容——判据免疫场景污染，编辑器 b2 评审同款）。
            // planOk 独立于取回（计数与像素判据解耦——取回失败只红像素面）
            const auto& plan = lightCompositor.LastPlan();
            smPlanOk = plan.drawLights == 2 && plan.drawBlobs == 1 &&
                       plan.ambient[0] < 0.99f; // Global 生效（暖白 ×0.35 底）
            std::vector<uint8_t> px;
            uint32_t pw = 0, ph = 0;
            if (!device->DebugFetchTextureCapture(px, pw, ph) || px.empty() || pw == 0 ||
                ph == 0) {
                LEMON_WARN("smoke-light: lightRT 取回失败");
                return;
            }
            const float asp =
                FrameFit(device->SwapchainWidth(), device->SwapchainHeight()).cameraAspect;
            const Rect view = gameCam.ViewRect(asp);
            auto chan = [&](float wx, float wy, int c) {
                // review F22：世界坐标出视口 = 负浮点→u32 转换 UB（UBSan 红）——
                // 界判前置到浮点域（NaN 同拦），界外照旧返 0（黑）
                const float fx = ((wx - view.min.x) / (view.max.x - view.min.x)) * (float)pw;
                const float fy = ((wy - view.min.y) / (view.max.y - view.min.y)) * (float)ph;
                if (!(fx >= 0.0f && fx < (float)pw && fy >= 0.0f && fy < (float)ph))
                    return 0;
                const uint32_t x = (uint32_t)fx, y = (uint32_t)fy;
                return (int)px[((uint64_t)y * pw + x) * 4 + (uint32_t)c];
            };
            // 采样点取实体实际变换（布位锚 + f70 布局常量——相机漂移免疫）
            const Vec2 maskPos = scene.Alive(lightSmMask)
                                     ? scene.Get<ecs::Transform2D>(lightSmMask).pos
                                     : Vec2{0.0f, 0.0f};
            const Vec2 blobPos = scene.Alive(lightSmBlob)
                                     ? scene.Get<ecs::Transform2D>(lightSmBlob).pos
                                     : Vec2{0.0f, 0.0f};
            const Vec2 farCorner = maskPos + Vec2{560.0f, -280.0f};
            const Vec2 blobOut = blobPos + Vec2{0.0f, -90.0f}; // 椭圆外 90px（ay=48）
            // 蒙版红光斑：灯心（glow alpha 中心 1）Additive r 饱和 vs 远角纯 ambient
            const int maskD = (int)chan(maskPos.x, maskPos.y, 0) - (int)chan(farCorner.x, farCorner.y, 0);
            smMaskOk = maskD > 30;
            // blob 椭圆暗斑：心（Subtract 白×0.5 清到 ~0）vs 椭圆外（纯 ambient 底）
            const int blobD = (int)chan(blobOut.x, blobOut.y, 1) - (int)chan(blobPos.x, blobPos.y, 1);
            smBlobOk = blobD > 30;
            LEMON_LOG("smoke-light: f102 断言 maskD=%d blobD=%d drawLights=%u drawBlobs=%u "
                      "[dbg view=%.0f,%.0f-%.0f,%.0f pw=%u ph=%u mask=(%.0f,%.0f)]",
                      maskD, blobD, plan.drawLights, plan.drawBlobs, view.min.x, view.min.y,
                      view.max.x, view.max.y, pw, ph, maskPos.x, maskPos.y);
        } else if (f == 110) {
            quality.SetTier(renderer::QualityTier::Low);
        } else if (f == 118) {
            smTierW[0] = lightRt.w;
            smTierH[0] = lightRt.h;
        } else if (f == 126) {
            quality.SetTier(renderer::QualityTier::Med);
        } else if (f == 134) {
            smTierW[1] = lightRt.w;
            smTierH[1] = lightRt.h;
        } else if (f == 142) {
            quality.SetTier(renderer::QualityTier::High);
        } else if (f == 150) {
            smTierW[2] = lightRt.w;
            smTierH[2] = lightRt.h;
        } else if (f == 200) {
            setLights(0, 0.0f); // 全关：含 blob opacity=0（提取滤除 → Alive 双零）
        }
    };
    // --smoke-fx 帧机（M8 批④）：f30 布位锚当帧相机 → f59 预约 f60 基线捕获
    //（Low 档原路径）→ f60 帧尾取回 → f70 SetTier(High)（链开）→ f99 预约 f100
    // → f100 帧尾断言（全帧差 + chainPasses）存 chained → f104 bloomIntensity=0
    // → f105 预约 f106 → f106 帧尾 bloom 分离差分（同 tone 两帧 = 纯光晕信号）
    // + 参数恢复 → f120 SpawnShockwave（棋盘带中心）→ 波窗口状态驱动捕获
    //（radius 首入 [0.08,0.25]）→ 捕获帧尾差分（vs chained）→ 波寿终状态判
    // → f160 SetTier(Low)（链关）→ f219 预约 f220 → f220 帧尾**与基线逐位同**
    //（关链零成本——编辑器 --smoke-fx 同款口径）。断言源 = 交换链截屏
    //（DebugRecordCapture/DebugFetchCapture；BGRA→RGBA 已处理）。
    int fxCapReq = 0; // 0 无；1 交换链捕获（渲染期录制、帧尾取回）
    uint64_t fxCapFrame = 0;
    int fxStage = 0;  // 捕获所属阶段：1 基线 / 2 链开 / 3 无 bloom / 4 波 / 5 关链
    bool fxBaseOk = false, fxChainOnOk = false, fxBloomOk = false, fxWaveOk = false,
         fxWaveGoneOk = false, fxChainPassOk = false, fxOffIdenticalOk = false,
         fxGammaOk = false, fxSawWave = false, fxWaveProbed = false;
    std::vector<uint8_t> fxBaseline, fxChained;
    uint32_t fxBaseW = 0, fxBaseH = 0;
    Vec2 fxBrightPos{}, fxWaveWorld{}, fxGammaPos{}; // f30 布位后锚（相机漂移免疫的断言采样点）
    auto fxSmokeFrame = [&](uint64_t f) {
        auto worldToPx = [&](Vec2 world, uint32_t w, uint32_t h) {
            const float asp =
                FrameFit(device->SwapchainWidth(), device->SwapchainHeight()).cameraAspect;
            const Rect view = gameCam.ViewRect(asp);
            // review F22：同 smoke-light chan——界判前置浮点域，负坐标/NaN 不进
            // u32 转换（UB 面）；逐轴独立归零保旧语义
            const float fx = ((world.x - view.min.x) / (view.max.x - view.min.x)) * (float)w;
            const float fy = ((world.y - view.min.y) / (view.max.y - view.min.y)) * (float)h;
            const uint32_t x = (fx >= 0.0f && fx < (float)w) ? (uint32_t)fx : 0u;
            const uint32_t y = (fy >= 0.0f && fy < (float)h) ? (uint32_t)fy : 0u;
            return std::pair{x, y};
        };
        // 取回（本帧渲染期已录制的捕获；DebugFetchCapture 内部 WaitIdle）
        if (fxCapReq == 1 && f == fxCapFrame) {
            std::vector<uint8_t> px;
            uint32_t w = 0, h = 0;
            if (device->DebugFetchCapture(px, w, h) && !px.empty()) {
                if (fxStage == 1) {
                    fxBaseline = px;
                    fxBaseW = w;
                    fxBaseH = h;
                    fxBaseOk = !fxBaseline.empty();
                    // gamma 直通锚：授权色 (60,76,92) 经 sprite→交换链全程直通；
                    // 出口若多一次 linear→sRGB 编码会抬到 ~(133,146,158)——冒烟即红
                    const auto [gx, gy] = worldToPx(fxGammaPos, w, h);
                    int hits = 0;
                    for (int dy = -2; dy <= 2; ++dy)
                        for (int dx = -2; dx <= 2; ++dx) {
                            const int64_t x = (int64_t)gx + dx, y = (int64_t)gy + dy;
                            if (x < 0 || y < 0 || x >= (int64_t)w || y >= (int64_t)h)
                                continue;
                            const uint8_t* p =
                                &fxBaseline[((uint64_t)y * w + (uint64_t)x) * 4];
                            if (std::abs((int)p[0] - 60) <= 4 &&
                                std::abs((int)p[1] - 76) <= 4 &&
                                std::abs((int)p[2] - 92) <= 4)
                                ++hits;
                        }
                    fxGammaOk = hits >= 20; // 25 取 20：采样窗边缘容错
                    LEMON_LOG("smoke-fx: gamma 直通锚命中 %d/25 → %s", hits,
                              fxGammaOk ? "OK" : "FAIL");
                } else if (fxStage == 2 && px.size() == fxBaseline.size()) {
                    size_t diff = 0;
                    for (size_t i = 0; i < px.size(); ++i)
                        if (px[i] != fxBaseline[i]) ++diff;
                    fxChainOnOk = diff > 0; // tone S 曲线对非 0.5 值全动
                    fxChainPassOk = postFx.LastFrameInfo().chainPasses == 5;
                    fxChained = px; // 波差分对照（无波链开全效帧）
                } else if (fxStage == 3 && px.size() == fxChained.size()) {
                    // bloom 分离：全效 vs 无 bloom（同 tone）在白块右缘光晕点差分
                    const auto [px_, py_] = worldToPx(
                        fxBrightPos + Vec2{131.0f, 0.0f}, w, h); // 右缘外 3px
                    int maxOn = 0, maxOff = 0;
                    for (int c = 0; c < 3; ++c) {
                        maxOn = std::max(
                            maxOn, (int)fxChained[((uint64_t)py_ * w + px_) * 4 + c]);
                        maxOff =
                            std::max(maxOff, (int)px[((uint64_t)py_ * w + px_) * 4 + c]);
                    }
                    fxBloomOk = maxOn > maxOff + 8;
                    LEMON_LOG("smoke-fx: bloomProbe 全效=%d 无bloom=%d → %s", maxOn, maxOff,
                              fxBloomOk ? "OK" : "FAIL");
                    // 参数恢复（波/关链帧回全效默认）
                    renderer::PostFxParams p = postFx.Params();
                    p.bloomIntensity = renderer::PostFxParams{}.bloomIntensity;
                    postFx.SetParams(p);
                } else if (fxStage == 4 && px.size() == fxChained.size()) {
                    size_t diff = 0;
                    for (size_t i = 0; i < px.size(); ++i)
                        if (px[i] != fxChained[i]) ++diff;
                    fxWaveOk = diff > 200; // 波环扫过棋盘带 = 大面积位移
                    LEMON_LOG("smoke-fx: 波帧差分像素=%zu（阈值 200）→ %s", diff,
                              fxWaveOk ? "OK" : "FAIL");
                } else if (fxStage == 5 && px.size() == fxBaseline.size()) {
                    fxOffIdenticalOk =
                        std::memcmp(px.data(), fxBaseline.data(), px.size()) == 0;
                    LEMON_LOG("smoke-fx: 关链帧逐位同 → %s",
                              fxOffIdenticalOk ? "OK" : "FAIL");
                }
            } else {
                LEMON_WARN("smoke-fx: 交换链捕获取回失败（stage=%d f=%llu）", fxStage,
                           (unsigned long long)f);
            }
            fxCapReq = 0;
        }
        // 帧号动作（帧尾驱动 → 下一帧渲染生效；捕获预约 f+1）
        if (f == 20 || f == 40) {
            // 菜单 UI（main.rml 全屏背景）会盖住整个交换链——smoke-fx 的像素断言
            // 域要求场景可见。隐藏之（装载保留；f20/f40 双保险——装载时序兜底）
            if (ui.HasDocument("Assets/UI/main.rml") &&
                ui.IsDocumentShown("Assets/UI/main.rml"))
                ui.ShowDocument("Assets/UI/main.rml", false);
        } else if (f == 30) {
            const Vec2 c = gameCam.center;
            auto place = [&](ecs::Entity e, Vec2 pos, Vec2 scale) {
                if (scene.Alive(e)) {
                    auto& tf = scene.Get<ecs::Transform2D>(e);
                    tf.pos = pos;
                    tf.scale = scale;
                }
            };
            fxBrightPos = c + Vec2{-240.0f, -160.0f};
            place(fxSmBright, fxBrightPos, {4.0f, 4.0f});    // 256×256 白亮块
            place(fxSmDark, c + Vec2{240.0f, -160.0f}, {4.0f, 4.0f});
            for (int i = 0; i < 6; ++i) // 棋盘带：1280×32 横条 ×6（波位移对照）
                place(fxSmStripe[i], c + Vec2{0.0f, 60.0f + (float)i * 32.0f},
                      {20.0f, 0.5f});
            fxGammaPos = c + Vec2{-520.0f, 300.0f}; // 棋盘带下方左下角（64×64）
            place(fxSmGamma, fxGammaPos, {1.0f, 1.0f});
            fxWaveWorld = c + Vec2{0.0f, 140.0f}; // 棋盘带中心（波锚）
            LEMON_LOG("smoke-fx: f30 布位锚 %.0f,%.0f（Low 档基线态）", c.x, c.y);
        } else if (f == 59) {
            fxCapReq = 1;
            fxCapFrame = 60;
            fxStage = 1;
        } else if (f == 70) {
            quality.SetTier(renderer::QualityTier::High); // fxChain 开
        } else if (f == 99) {
            fxCapReq = 1;
            fxCapFrame = 100;
            fxStage = 2;
        } else if (f == 104) {
            renderer::PostFxParams p = postFx.Params();
            p.bloomIntensity = 0.0f;
            postFx.SetParams(p);
        } else if (f == 105) {
            fxCapReq = 1;
            fxCapFrame = 106;
            fxStage = 3;
        } else if (f == 110) {
            // 波中心 = 布位锚棋盘带中心的屏幕 UV（相机漂移免疫）。duration 0.1s
            //（自动化帧率 ~490fps：0.2ms/帧 × 0.1s = 49 帧寿面，自然寿终落在
            // f215 兜底前；60fps 机器 6 帧走完同样全链成立）
            const float asp =
                FrameFit(device->SwapchainWidth(), device->SwapchainHeight()).cameraAspect;
            const Rect view = gameCam.ViewRect(asp);
            const float u = (fxWaveWorld.x - view.min.x) / (view.max.x - view.min.x);
            const float v = (fxWaveWorld.y - view.min.y) / (view.max.y - view.min.y);
            postFx.SpawnShockwave(Vec2{u, v}, 0.35f, 0.025f, 0.1f);
            fxSawWave = true;
            LEMON_LOG("smoke-fx: f110 SpawnShockwave(%.2f,%.2f r=0.35)", u, v);
        } else if (f == 160) {
            quality.SetTier(renderer::QualityTier::Low); // 链关（关 FX 零成本）
        } else if (f == 215) {
            // 寿终兜底：自然寿终（高帧率下 0.1s 也可能未走完——帧率波动容忍）或
            // 显式清空（ClearWaves = 场景重置同款正当路径）——两者皆证"波不永生"
            if (fxSawWave && !fxWaveGoneOk) {
                postFx.ClearWaves();
                fxWaveGoneOk = postFx.ActiveWaves() == 0;
                LEMON_LOG("smoke-fx: f215 寿终兜底 ClearWaves → ActiveWaves=%u",
                          (unsigned)postFx.ActiveWaves());
            }
        } else if (f == 219) {
            fxCapReq = 1;
            fxCapFrame = 220;
            fxStage = 5;
        }
        // 波窗口（状态驱动：radius 首入 [0.04,0.30] → 预约下一帧捕获；下界放宽
        // = 高帧率机器（~400fps）波推进慢的窗口适配）
        if (fxSawWave && !fxWaveProbed && quality.Params().fxChain) {
            renderer::PostFx::WaveView waves[renderer::PostFx::kMaxWaves];
            const uint32_t n = postFx.WavesSnapshot(waves);
            for (uint32_t i = 0; i < n; ++i)
                if (waves[i].radius >= 0.04f && waves[i].radius <= 0.30f) {
                    fxCapReq = 1;
                    fxCapFrame = f + 1;
                    fxStage = 4;
                    fxWaveProbed = true;
                    break;
                }
        }
        // 波寿终（曾活跃 → 归零）
        if (fxSawWave && !fxWaveGoneOk && postFx.ActiveWaves() == 0) {
            fxWaveGoneOk = true;
            LEMON_LOG("smoke-fx: 波寿终回收（ActiveWaves=0）");
        }
    };
    // --smoke-viewport 帧机（M13 批①，ADR-028 D10 运行时冒烟）：f20/f40 隐菜单 UI
    //（像素闸要求场景可见）→ f30 以当帧相机播位（中心红块 + 设计右缘白竖条）→
    // f59 预约 → f60 交换链捕获 → f60 帧尾三闸：矩形外左右纯黑（黑边）/ 中心红
    //（矩形内渲场景）/ 设计右缘白（相机宽高比 = 设计比的行为探针——若错用交换链
    // 比，世界点落位会偏出采样点）。捕获源 = DebugRecordCapture（BGRA→RGBA 已理）。
    int vpCapReq = 0; // 1 = 交换链捕获（渲染期录制、帧尾取回）
    uint64_t vpCapFrame = 0;
    bool vpBarsOk = false, vpCenterOk = false, vpEdgeOk = false;
    Vec2 vpRedPos{}, vpBarPos{};
    uint32_t vpRectX = 0, vpRectY = 0, vpRectW = 0, vpRectH = 0;
    auto viewportSmokeFrame = [&](uint64_t f) {
        if (f == 20 || f == 40) {
            // 菜单 UI（main.rml 全屏背景）会盖住整个画布——像素闸域要求场景可见
            if (ui.HasDocument("Assets/UI/main.rml") &&
                ui.IsDocumentShown("Assets/UI/main.rml"))
                ui.ShowDocument("Assets/UI/main.rml", false);
        } else if (f == 30) {
            const Vec2 c = gameCam.center;
            auto place = [&](ecs::Entity e, Vec2 pos, Vec2 scale) {
                if (scene.Alive(e)) {
                    auto& tf = scene.Get<ecs::Transform2D>(e);
                    tf.pos = pos;
                    tf.scale = scale;
                }
            };
            vpRedPos = c;
            place(vpSmCenter, vpRedPos, {8.0f, 8.0f}); // 512×512 世界（覆盖中心采样点）
            vpBarPos = c + Vec2{445.0f, 0.0f};         // 设计半宽 480 → 近右缘（视内）
            place(vpSmEdge, vpBarPos, {0.5f, 12.0f}); // 32 宽 × 768 高 白竖条
            LEMON_LOG("smoke-viewport: f30 播位锚 %.0f,%.0f", c.x, c.y);
        } else if (f == 59) {
            vpCapReq = 1;
            vpCapFrame = 60;
        } else if (f == 60 && vpCapReq == 1 && f == vpCapFrame) {
            vpCapReq = 0;
            std::vector<uint8_t> px;
            uint32_t cw = 0, ch = 0;
            if (!device->DebugFetchCapture(px, cw, ch) || px.empty() || cw == 0 || ch == 0) {
                LEMON_WARN("smoke-viewport: 交换链捕获取回失败");
                return;
            }
            const renderer::ViewportFit vf =
                FrameFit(device->SwapchainWidth(), device->SwapchainHeight());
            vpRectX = vf.x;
            vpRectY = vf.y;
            vpRectW = vf.w;
            vpRectH = vf.h;
            auto at = [&](int64_t x, int64_t y, int c) {
                if (x < 0 || y < 0 || x >= (int64_t)cw || y >= (int64_t)ch) return 0;
                return (int)px[((uint64_t)y * cw + (uint64_t)x) * 4 + (uint32_t)c];
            };
            // 世界→交换链像素（当前相机 + 设计比——与渲染帧同源）
            auto worldToPx = [&](Vec2 world) {
                const Rect view = gameCam.ViewRect(vf.cameraAspect);
                const float fx = ((world.x - view.min.x) / (view.max.x - view.min.x)) *
                                     (float)vf.w +
                                 (float)vf.x;
                const float fy = ((world.y - view.min.y) / (view.max.y - view.min.y)) *
                                     (float)vf.h +
                                 (float)vf.y;
                return std::pair{(int64_t)std::lround(fx), (int64_t)std::lround(fy)};
            };
            // 闸1：左右黑边（矩形外）纯黑
            int barMax = 0;
            const std::pair<int64_t, int64_t> bars[2] = {
                {(int64_t)vf.x / 2, (int64_t)ch / 2},
                {(int64_t)(vf.x + vf.w + (cw - vf.x - vf.w) / 2), (int64_t)ch / 2}};
            for (const auto& [bx, by] : bars)
                for (int c = 0; c < 3; ++c) barMax = std::max(barMax, at(bx, by, c));
            vpBarsOk = barMax <= 2;
            // 闸2：中心 = 红块（矩形内场景确实渲出）
            const auto [rx, ry] = worldToPx(vpRedPos);
            const int rr = at(rx, ry, 0), rg = at(rx, ry, 1), rb = at(rx, ry, 2);
            vpCenterOk = rr >= 160 && rg <= 90 && rb <= 90;
            // 闸3：设计右缘白条（相机比探针）
            const auto [ex, ey] = worldToPx(vpBarPos);
            const int er = at(ex, ey, 0), eg = at(ex, ey, 1), eb = at(ex, ey, 2);
            vpEdgeOk = er >= 160 && eg >= 160 && eb >= 160;
            LEMON_LOG("smoke-viewport: f60 bars(max=%d) center=(%d,%d,%d) edge=(%d,%d,%d) "
                      "rect=%u,%u %ux%u px=%ux%u",
                      barMax, rr, rg, rb, er, eg, eb, vf.x, vf.y, vf.w, vf.h, cw, ch);
        }
    };
    bool running = true;
    while (running) {
        if (!window->PollEvents()) running = false; // 窗口关闭
        if (frames > 0 && (uint64_t)frame >= (uint64_t)frames) running = false;
        if (!running) break;
        if (window->TakeResized() && !device->RecreateSwapchain()) continue;

        const double t0 = NowS();
        const float dt = paced ? std::clamp((float)(t0 - prevS), 0.0f, 0.25f) : kFixedDt;
        prevS = t0;

        // 输入快照（编辑器 Play 输入路由同款：WASD/箭头 → 轴；Space/R/Esc|P 位键；
        // RmlUi 文本/模态让出——lemon-game 窗口恒聚焦，让出门只剩 UI 侧）
        InputState in;
        const bool uiHoldsInput = ui.WantsKeyboard() || ui.AnyModalShown();
        if (!uiHoldsInput) {
            float ax = 0, ay = 0;
            if (input.keyDown[SDL_SCANCODE_A] || input.keyDown[SDL_SCANCODE_LEFT]) ax -= 1;
            if (input.keyDown[SDL_SCANCODE_D] || input.keyDown[SDL_SCANCODE_RIGHT]) ax += 1;
            if (input.keyDown[SDL_SCANCODE_W] || input.keyDown[SDL_SCANCODE_UP]) ay -= 1;
            if (input.keyDown[SDL_SCANCODE_S] || input.keyDown[SDL_SCANCODE_DOWN]) ay += 1;
            in.ax = ax;
            in.ay = ay;
            if (input.keyDown[SDL_SCANCODE_SPACE]) in.buttons |= 1u << 4;
            if (input.keyDown[SDL_SCANCODE_R]) in.buttons |= 1u << 5;
            if (input.keyDown[SDL_SCANCODE_ESCAPE] || input.keyDown[SDL_SCANCODE_P])
                in.buttons |= 1u << 6;
        }
        world.ApplyInput(in);
        audio.Tick(dt);

        // 固定步进（交互 = 墙钟累加 + 追帧上限；自动化 = 每渲染帧恰一步 alpha=1——
        // 编辑器自动化链同口径；Extract 阶段随 Step 跑（RenderExtractSystem））
        if (!paced) {
            world.Step(kFixedDt);
            alpha = 1.0f;
        } else {
            acc = std::min(acc + dt, kMaxAcc);
            int steps = 0;
            while (acc >= kFixedDt && steps < kMaxSteps) {
                world.Step(kFixedDt);
                acc -= kFixedDt;
                ++steps;
            }
            if (steps == 0) world.Step(0.0f); // 空转帧：Essential 照跑（编辑器同款）
            alpha = acc / kFixedDt;
        }
        // 批⑦：帧尾裸 CommitDestroys 兜底已删（⑥b review 登记项）——Essential
        // #17/#18 双提交点已清空队列，此处恒 no-op；删裸 commit 防"绕通知提交"的
        // 错误先例（OnDestroy 补发在 DestroyCommitSystem 内，F1 红线）

        // 相机跟随（编辑器薄壳同款优先级：Camera tag → Player → 脚本实体）+
        // 音频监听器（一帧延迟口径 = 编辑器同款；空间化无感）
        renderer::UpdateCameraFollow(scene, gameCam, camFollow);
        {
            audio::AudioListener l;
            l.center = gameCam.center;
            // M13 批①：半宽按相机宽高比（keep/fill = 设计比；expand/无配置 = 交换链比）
            l.halfWidth = gameCam.HalfWidth(
                FrameFit(device->SwapchainWidth(), device->SwapchainHeight()).cameraAspect);
            world.SetAudioListener(l);
        }

        // UI 输入喂入（指针 = 窗口点 → swapchain 像素换算；键盘/鼠标差分出边沿；
        // IME 锚点 = 直渲染画布即窗口 → 像素→点换算）
        {
            if (smoke && !smokeScene && !smokeHold && frame == 150) {
                float w = 0, h = 0, x = 0, y = 0;
                if (ui.TryGetElementBox("Assets/UI/main.rml", "btn-start", &w, &h, &x, &y) &&
                    w > 1.0f && h > 1.0f) {
                    smokePtrX = x + w * 0.5f;
                    smokePtrY = y + h * 0.5f;
                    smokeHold = true;
                } else {
                    LEMON_WARN("lemon-game：smoke 菜单按钮定位失败（main.rml btn-start）");
                }
            }
            int pw = 1, ph = 1;
            window->GetPointSize(pw, ph); // 鼠标事件坐标 = 窗口点（M8.5 批⑯ G-20：
            // 原分母 GetPixelSize = 背衬像素，HiDPI 缩放屏差 backingScale 倍
            // → 指针恒落空；swapchain/点尺寸 才是 点→UI 画布像素 的正确系数）
            const float sx = pw > 0 ? (float)device->SwapchainWidth() / (float)pw : 1.0f;
            const float sy = ph > 0 ? (float)device->SwapchainHeight() / (float)ph : 1.0f;
            // M13 批①（ADR-028 D-⓪i）：keep 下指针换算到画布 = 减矩形原点，
            // 矩形外 inside=false（UI 不接收指针）；无配置/全幅时原点 0 逐字同旧
            const renderer::ViewportFit pfit =
                FrameFit(device->SwapchainWidth(), device->SwapchainHeight());
            const int uiPx = (int)(input.mx * sx) - (int)pfit.x;
            const int uiPy = (int)(input.my * sy) - (int)pfit.y;
            // 只有 keep（真有黑边）才做矩形内判——expand/fill/无配置 = 全幅，
            // 判据保持 input.inside 原义（老项目逐位不变）
            const bool clipToRect =
                vset.hasViewport && vset.stretch == renderer::StretchMode::Keep;
            const bool uiInside =
                input.inside &&
                (!clipToRect ||
                 (uiPx >= 0 && uiPy >= 0 && uiPx < (int)pfit.w && uiPy < (int)pfit.h));
            if (smokeHold)
                ui.SetPointer((int)smokePtrX, (int)smokePtrY, true);
            else
                ui.SetPointer(uiPx, uiPy, uiInside);
            // IME 候选窗：caret（画布像素）→ 窗口点 = (矩形原点 + caret) / 像素比
            ui.SetImeRectTransform(pfit.x / sx, pfit.y / sy, sx > 0 ? 1.0f / sx : 1.0f,
                                   sy > 0 ? 1.0f / sy : 1.0f);
            if (smokeHold && (frame == 151 || frame == 152)) { // 注入点击边沿
                ui.ProcessMouseButton(0, frame == 151);
                if (frame == 152) smokeHold = false;
            } else if (input.leftDown != prevLeft) {
                ui.ProcessMouseButton(0, input.leftDown);
            }
            prevLeft = input.leftDown;
            for (int sc = 0; sc < SDL_SCANCODE_COUNT; ++sc) {
                const int uk = InputCollector::UiKeyOf((SDL_Scancode)sc);
                if (uk < 0) continue;
                if (input.keyDown[sc] != input.uiKeyWasDown[uk])
                    ui.ProcessKey((ui::UiKey)uk, input.keyDown[sc]);
                input.uiKeyWasDown[uk] = input.keyDown[sc];
            }
            if (!input.textInput.empty()) {
                ui.ProcessTextInput(input.textInput.c_str());
                input.textInput.clear();
            }
            if (input.editing.has) {
                ui.ProcessTextEditing(input.editing.text.c_str(), input.editing.start,
                                      input.editing.len);
                input.editing = {};
            }
        }
        ui.Update();

        // M9 S8：游戏 UI cursor 名 → SDL 系统光标（pointer/text/default；对象缓存）。
        // 编辑器 GameView 走 ImGui 映射（ApplyGameUiCursor），两宿主共用引擎存名。
        {
            static SDL_Cursor* uiCursors[3] = {nullptr, nullptr, nullptr};
            static int uiCursorKind = -1;
            const char* cursorName = ui.MouseCursorName();
            int kind = 0;
            if (cursorName && std::strcmp(cursorName, "pointer") == 0) kind = 1;
            else if (cursorName && std::strcmp(cursorName, "text") == 0) kind = 2;
            if (kind != uiCursorKind) {
                if (!uiCursors[kind]) {
                    const SDL_SystemCursor id = kind == 1 ? SDL_SYSTEM_CURSOR_POINTER
                                               : kind == 2 ? SDL_SYSTEM_CURSOR_TEXT
                                                           : SDL_SYSTEM_CURSOR_DEFAULT;
                    uiCursors[kind] = SDL_CreateSystemCursor(id);
                }
                if (uiCursors[kind]) SDL_SetCursor(uiCursors[kind]);
                uiCursorKind = kind;
            }
        }

        // ---- 渲染（D8 A 案：sprite pass + RmlUi pass 同一动态渲染块直画 swapchain）----
        rhi::AcquireResult acq = device->AcquireNextImage();
        if (acq.deviceLost || acq.needsRecreate) {
            if (!acq.deviceLost) device->RecreateSwapchain();
            continue;
        }
        rhi::CommandList& cl = device->BeginFrame();
        // M8 批③：质量 EMA 按渲染帧钟推进（游戏壳首接，编辑器 ViewportRenderer
        // 同款；只降不升，降档联动 lightRT 缩放与光数上限——EnsureLightTargets 按档重建）
        // 批④ 起 Low 档同时关 FX 链（QualityParams.fxChain）+ 冲击波生命推进（渲染帧钟）
        {
            const auto now = std::chrono::steady_clock::now();
            if (lastRenderTime.time_since_epoch().count() != 0) {
                const float rdt = std::clamp(
                    std::chrono::duration<float>(now - lastRenderTime).count(), 0.0f, 0.1f);
                quality.Update(rdt * 1000.0, rdt);
                postFx.Simulate(rdt);
            }
            lastRenderTime = now;
        }
        const uint32_t w = device->SwapchainWidth(), h = device->SwapchainHeight();
        // M13 批①：视口适配（无配置 = 全幅 + 交换链比——旧路径逐字同）
        const renderer::ViewportFit vfit = FrameFit(w, h);
        const bool letterbox =
            vset.hasViewport && vset.stretch == renderer::StretchMode::Keep;
        // F31：停稳判（rtStable 状态见 EnsureLightTargets 声明处）
        auto StableRtSize = [&](uint32_t wantW, uint32_t wantH) {
            if (rtStable.w == wantW && rtStable.h == wantH)
                rtStable.pendFrames = 0; // 尺寸匹配：撤销待稳计数
            else {
                if (rtStable.pendW != wantW || rtStable.pendH != wantH) {
                    rtStable.pendW = wantW;
                    rtStable.pendH = wantH;
                    rtStable.pendFrames = 0;
                }
                if (rtStable.w == 0 || ++rtStable.pendFrames >= 3) { // 首建立即
                    rtStable.w = wantW;
                    rtStable.h = wantH;
                    rtStable.pendFrames = 0;
                }
            }
            return std::pair{rtStable.w, rtStable.h};
        };
        const auto [rw, rh] = StableRtSize(vfit.w, vfit.h); // F31 + M13：RT = 有效画布
        const float aspect = vfit.cameraAspect;             // keep/fill = 设计比
        const Rect view = gameCam.ViewRect(aspect);
        rm.SetViewport(gameCam.center, (view.max.x - view.min.x) * 0.5f,
                       (view.max.y - view.min.y) * 0.5f, 200.0f);
        rm.SetExtractView(view.Expanded(256.0f)); // E5：单视口提炼准备剔除
        auto packets = rm.Extract(atlas, alpha, &world.Jobs());

        textPackets.clear();
        fxBarPackets.clear();
        {
            const auto now = std::chrono::steady_clock::now();
            const float fxDt = lastFxTime.time_since_epoch().count() == 0
                                   ? 0.0f
                                   : std::clamp(
                                         std::chrono::duration<float>(now - lastFxTime).count(),
                                         0.0f, 0.1f);
            lastFxTime = now;
            renderer::AppendGameFx(world.Fx(), scene, view, whiteSprite, font, atlas,
                                   fxDt, fxBarPackets, textPackets);
        }
        const float clear[4] = {0.09f, 0.10f, 0.13f, 1.0f};
        // M8 批④ GameView 三分支（02 §4 FX Pass）：
        //   开灯 + fxOn：批③ 前段照旧（sceneRT/lightRT）→ 合成段 fxSceneRT
        //     （offscreen composite）→ FX 链（bloom 双滤波）→ 交换链块（fxFinal +
        //     豁免段 + RmlUi）——"合成终点 →FX 链→ 交换链"重构位
        //   关灯 + fxOn：场景段 fxSceneRT（sceneBatcher RGBA8Unorm 管线复用）→
        //     FX 链 → 交换链块（同构豁免段）
        //   Low 档（fxChain=false）：批③ 两分支逐字保留（关链零成本机械口径）
        const bool fxOn = quality.Params().fxChain;
        // M13 批①：交换链块起手——keep = 全幅清黑 + ClearRegion(矩形, 场景清屏色)
        // + 矩形视口；expand/fill/无配置 = 全幅旧路径逐字同（fill 只改相机比）
        const float letterboxBlack[4] = {0.0f, 0.0f, 0.0f, 1.0f};
        auto BeginSwapchain = [&](const float clearColor[4]) {
            if (letterbox) {
                cl.BeginPass(device->SwapchainFormat(), w, h, letterboxBlack);
                cl.ClearRegion(vfit.x, vfit.y, vfit.w, vfit.h, clearColor);
                cl.SetViewportScissorRect(vfit.x, vfit.y, vfit.w, vfit.h);
            } else {
                cl.BeginPass(device->SwapchainFormat(), w, h, clearColor);
                cl.SetViewportScissor(w, h);
            }
        };
        // F35：三分支共尾单点（原豁免段+UI 收尾在分支①② 逐字重复——叠加编辑器
        // 同构共四份相似块，改豁免段排布漏改任一份即两壳行为分叉。编辑器侧
        // 对齐点 = ViewportRenderer 同段；vp 由各分支自带（相机同款））
        auto FinishExemptAndUi = [&](const Mat3x2& vp) {
            // 豁免段（text/fxBar 层 252/251 与位图文本 254 不受光不吃 FX）+ UI
            batcher.Bake(atlas, {}, {}, textPackets,
                         std::span<const SpritePacket>(fxBarPackets));
            batcher.Record(cl, vp);
            // sprite 之后、EndPass 之前（动态块内唯一合法插入点）；画布 = 有效视口
            ui.Render(cl, vfit.w, vfit.h, vfit.x, vfit.y);
            cl.EndPass();
        };
        // FX 终段 = 交换链块开pass + fxFinal + 豁免段 + UI（分支①fxOn/分支② 共用）
        auto FinishFxAndUi = [&](const Mat3x2& vp) {
            BeginSwapchain(clear);
            postFx.RenderFinal(cl); // 交换链块内：扰动 + 加色 + 色调（视口内）
            FinishExemptAndUi(vp);
        };
        if (rm.AliveLightCount() > 0 || rm.AliveBlobCount() > 0) {
            EnsureLightTargets(rw, rh); // F31：停稳尺寸（漂移期旧 RT 服役）
            if (fxOn) postFx.EnsureTargets(rw, rh);
            const auto lightItems = rm.ExtractLights(alpha);
            const auto blobItems = rm.ExtractBlobs(alpha);
            lightCompositor.Prepare(lightItems, blobItems, quality.Params().lightBudget,
                                    &atlas);
            const Mat3x2 vp = gameCam.ViewProj(aspect);
            // 场景段：精灵/粒子（受光层 ≤250；text/fxBar 走豁免通道不在此段）
            sceneBatcher.Bake(atlas, packets);
            cl.BeginOffscreenPass(sceneRt.tex, clear);
            cl.SetViewportScissor(rw, rh); // F31：离屏段 viewport = RT 服役尺寸
            sceneBatcher.Record(cl, vp);
            cl.EndPass();
            // 光照段：lightRT CLEAR = ambient 底色，光源四边形 + blob 椭圆暗斑
            lightCompositor.RenderLightPass(cl, lightRt.tex, &atlas, vp, lightRt.w, lightRt.h);
            if (smokeLight && lightCapReq == 3 && frame == lightCapFrame)
                cl.DebugRecordTextureCapture(lightRt.tex); // 光斑断言源（下一帧取回）
            // 合成段 + FX 链（M8 批④）：终点 fxSceneRT；Low 档 = 批③ 原语义直写交换链
            if (fxOn) {
                cl.BeginOffscreenPass(postFx.SceneRt(), clear);
                cl.SetViewportScissor(rw, rh);
                lightCompositor.RenderComposite(cl, /*offscreen=*/true);
                cl.EndPass();
                postFx.RenderChain(cl); // bloom 五离屏块
                FinishFxAndUi(vp);
            } else {
                BeginSwapchain(clear);
                lightCompositor.RenderComposite(cl);
                FinishExemptAndUi(vp);
            }
        } else if (fxOn) {
            // FX 开 + 关灯帧（M8 批④）：场景段渲 fxSceneRT → FX 链 → 交换链块。
            // 双格式分工维持（sceneBatcher RGBA8Unorm / batcher 交换链格式——帧内
            // 各 Bake 一次无 append）
            postFx.EnsureTargets(rw, rh); // F31：停稳尺寸
            const Mat3x2 vp = gameCam.ViewProj(aspect);
            sceneBatcher.Bake(atlas, packets);
            cl.BeginOffscreenPass(postFx.SceneRt(), clear);
            cl.SetViewportScissor(rw, rh); // F31：离屏段 viewport = RT 服役尺寸
            sceneBatcher.Record(cl, vp);
            cl.EndPass();
            postFx.RenderChain(cl);
            FinishFxAndUi(vp);
        } else {
            // Low 档直渲（批③ 原语义）：场景精灵与豁免段同 pass（排布对齐
            // FinishExemptAndUi——差异点仅 bake 含 packets，F35 注记）
            batcher.Bake(atlas, packets, {}, textPackets,
                         std::span<const SpritePacket>(fxBarPackets));
            BeginSwapchain(clear);
            batcher.Record(cl, gameCam.ViewProj(aspect));
            // sprite 之后、EndPass 之前（动态块内唯一合法插入点）；画布 = 有效视口
            ui.Render(cl, vfit.w, vfit.h, vfit.x, vfit.y);
            cl.EndPass();
        }
        // --smoke-fx 交换链捕获（M8 批④：仅捕获请求所属帧——EndPass 后 present 前，
        // PRESENT_SRC 布局借道拷出；f61/f101/f107/f221 + 波窗口帧取回）
        if (smokeFx && fxCapReq != 0 && frame == fxCapFrame) cl.DebugRecordCapture();
        // --smoke-viewport 交换链捕获（M13 批①：同款借道；f60 帧尾三闸取回）
        if (smokeViewport && vpCapReq != 0 && frame == vpCapFrame) cl.DebugRecordCapture();
        // --screenshot：末帧捕获（同款借道；帧尾循环外取回落盘）
        if (!screenshotArg.empty() && frame + 1 == static_cast<uint64_t>(frames))
            cl.DebugRecordCapture();

        bool needRe = false, lost = false;
        device->EndFrameAndPresent(needRe, lost);
        if (lost || needRe) {
            if (lost || !device->RecreateSwapchain()) continue;
        }
        batcher.AdvanceFrame();
        sceneBatcher.AdvanceFrame();
        lightCompositor.AdvanceFrame();

        if (frame > 0) {
            frameSec += NowS() - t0;
            ++statFrames;
        }
        if (frame > 200 && !hudShown && ui.IsDocumentShown("Assets/UI/hud.rml"))
            hudShown = true; // 进局观察位（点击→流程→HUD 显示链）
        if (frame > 200 && !cardsShown && ui.IsDocumentShown("Assets/UI/cards.rml"))
            cardsShown = true; // 升级/死亡动态弹卡观察位（UI.Show 运行时装载链）
        // --smoke-light 帧机（状态区头注；帧尾驱动 → 下一帧 Step 生效）
        if (smokeLight) lightSmokeFrame(frame);
        if (smokeFx) fxSmokeFrame(frame);
        if (smokeViewport) viewportSmokeFrame(frame);
        // --smoke-scene：菜单态预置脏态 + DDOL 根位标记 + 首跳（帧尾 Request →
        // 下一帧 Essential #18 执行 = ADR-017"下一帧装载"时序）
        if (smokeScene && sceneHop == -1 && frame == 80) {
            sceneHop = 0;
            sceneHopPrev = world.ActiveSceneHandle();
            sceneHopEntry = sceneHopPrev;
            audio.SetPaused(true);          // D6 强制清的断言源（每跳重置）
            world.Fx().PopupText("stale", 0.0f, 0.0f); // Fx 整场清的断言源（每跳重置）
            scene.Each([&](ecs::Entity e) {
                if (const ecs::Meta* m = scene.TryGet<ecs::Meta>(e);
                    m && m->guid == kSceneSmokeDdolGuid)
                    sceneSmokeDdol = e;
            });
            if (!sceneSmokeDdol.IsNull())
                ecs::MarkDontDestroyOnLoad(scene, sceneSmokeDdol); // 批⑦ D1 根位式
            sceneDdolBaseline = ecs::CollectDontDestroyOnLoadLineage(scene);
            world.Switcher().Request({.name = sceneHops[0].name,
                                      .path = "Scenes/SceneB.scene",
                                      .jsonText = sceneHops[0].json});
        }
        // 本跳已执行（active 拨动）：收集七面断言；全过则脏态重置 + 下一跳请求
        if (smokeScene && sceneHop >= 0 && sceneHop < 4 &&
            world.ActiveSceneHandle() != sceneHopPrev) {
            const uint32_t newH = world.ActiveSceneHandle();
            sceneHopHandles[sceneHop] = newH;
            const uint32_t prevLeft = ecs::CountSceneGroup(scene, sceneHopPrev);
            // DDOL 系来源 = 入口组——旧组归零期望值 =（本跳旧组 == 入口组 ? 基数 : 0）
            const uint32_t expectLeft =
                sceneHopPrev == sceneHopEntry ? (uint32_t)sceneDdolBaseline.size() : 0;
            const uint32_t orphan =
                ecs::CountSceneGroup(scene, ecs::kSceneHandleUnassigned);
            const std::vector<ecs::Entity> survivors =
                ecs::CollectDontDestroyOnLoadLineage(scene);
            bool ddolStable = !sceneDdolBaseline.empty() &&
                              survivors.size() == sceneDdolBaseline.size();
            for (size_t i = 0; ddolStable && i < survivors.size(); ++i)
                ddolStable = survivors[i] == sceneDdolBaseline[i]; // 句柄不变
            bool freshHandle = newH != sceneHopPrev; // 每载一档（含同名重装发新句柄）
            for (int k = 0; k < sceneHop; ++k)
                if (sceneHopHandles[k] == newH) freshHandle = false;
            const ecs::World::SceneRecord* recPrev = world.FindSceneRecord(sceneHopPrev);
            const ecs::World::SceneRecord* recNew = world.FindSceneRecord(newH);
            sceneHopOk[sceneHop] =
                prevLeft == expectLeft && orphan == 0 && ddolStable && freshHandle &&
                ecs::CountSceneGroup(scene, newH) == 3 &&
                ui.HasDocument("Assets/UI/main.rml") && // 批⑨：CSharp 幸存者仍挂
                !ui.IsDocumentShown("Assets/UI/main.rml") && // 流程已隐（未知场不认领）
                ui.IsDocumentShown("Assets/UI/cards.rml") &&
                !audio.IsPaused() && world.Fx().TextCount() == 0 &&
                recPrev && !recPrev->isLoaded && recNew && recNew->isLoaded;
            if (++sceneHop < 4) {
                sceneHopPrev = newH;
                audio.SetPaused(true);
                world.Fx().PopupText("stale", 0.0f, 0.0f);
                world.Switcher().Request(
                    {.name = sceneHops[sceneHop].name,
                     .path = std::string("Scenes/") + sceneHops[sceneHop].name + ".scene",
                     .jsonText = sceneHops[sceneHop].json});
            }
        }
        // --smoke-scene 第 5 跳（批⑧ async，门控变体）：C++ 直发 RequestAsync +
        // allowSceneActivation=false——预备/门关期间世界逐帧哈希不变（staging 零
        // 可见性）+ progress 单调且封顶 0.9 → 稳定后开门 → 激活（七面 + isDone/
        // progress==1.0 终态）。预算默认 4ms（本夹具 3 实体一帧直抵门 = 0.9 停）；
        // 多帧分帧行为归 engine 单测（TestSceneAsyncMachineContract）
        if (smokeScene && sceneHop == 4 && sceneHopAsync == -1 && frame == 100) {
            sceneHopAsync = 0; // 0 = 门关观测中
            sceneHopPrev = world.ActiveSceneHandle();
            audio.SetPaused(true);      // D6 强制清断言源（本跳重置）
            world.Fx().PopupText("stale", 0.0f, 0.0f); // Fx 整场清断言源
            sceneAsyncOp = world.Switcher().RequestAsync(
                {.name = "SceneB", .path = "Scenes/SceneB.scene",
                 .jsonText = kSceneSmokeSceneB});
            world.Switcher().Async().SetActivation(sceneAsyncOp, false);
            asyncHashBaseline = ecs::ComputeStateHash(scene);
            asyncLastProgress = 0.0f;
            asyncGateHold = 0;
            asyncMonotonic = sceneAsyncOp != 0;
            asyncHashStable = true;
            asyncCapped = true;
        }
        if (smokeScene && sceneHopAsync == 0 && sceneAsyncOp != 0) {
            ecs::AsyncSceneQuery q;
            if (world.Switcher().Async().Query(sceneAsyncOp, q)) {
                asyncMonotonic = asyncMonotonic && q.progress >= asyncLastProgress - 1e-6f;
                asyncLastProgress = q.progress;
                if (!q.isDone) {
                    asyncHashStable = asyncHashStable &&
                                      ecs::ComputeStateHash(scene) == asyncHashBaseline;
                    asyncCapped = asyncCapped && q.progress <= 0.9f + 1e-6f;
                    if (q.progress >= 0.9f - 1e-6f && ++asyncGateHold >= 2) {
                        world.Switcher().Async().SetActivation(sceneAsyncOp, true);
                        sceneHopAsync = 1; // 1 = 已开门待激活
                    }
                }
            }
        }
        if (smokeScene && sceneHopAsync == 1 && world.ActiveSceneHandle() != sceneHopPrev) {
            // 激活落地：终态 + 七面（对照同步跳同款口径；SceneB 3 实体）
            const uint32_t newH = world.ActiveSceneHandle();
            const uint32_t orphan =
                ecs::CountSceneGroup(scene, ecs::kSceneHandleUnassigned);
            const std::vector<ecs::Entity> survivors =
                ecs::CollectDontDestroyOnLoadLineage(scene);
            bool ddolStable = survivors.size() == sceneDdolBaseline.size();
            for (size_t i = 0; ddolStable && i < survivors.size(); ++i)
                ddolStable = survivors[i] == sceneDdolBaseline[i];
            const ecs::World::SceneRecord* recPrev = world.FindSceneRecord(sceneHopPrev);
            const ecs::World::SceneRecord* recNew = world.FindSceneRecord(newH);
            ecs::AsyncSceneQuery q;
            const bool terminal = world.Switcher().Async().Query(sceneAsyncOp, q) &&
                                  q.isDone && q.progress >= 1.0f - 1e-6f;
            sceneHopAsync = 2; // 终态（RESULT 汇总）
            sceneHopAsyncOk = terminal && orphan == 0 && ddolStable &&
                              ecs::CountSceneGroup(scene, newH) == 3 &&
                              ui.HasDocument("Assets/UI/main.rml") && // 批⑨ 同步跳同款
                              !ui.IsDocumentShown("Assets/UI/main.rml") &&
                              ui.IsDocumentShown("Assets/UI/cards.rml") &&
                              !audio.IsPaused() && world.Fx().TextCount() == 0 &&
                              recPrev && !recPrev->isLoaded && recNew && recNew->isLoaded &&
                              asyncMonotonic && asyncHashStable && asyncCapped;
        }
        ++frame;
        if (paced && (frame % 120) == 0 && statFrames > 0 && frameSec > 0) {
            std::printf("[lemon-game] fps=%.1f alive=%u\n",
                        (double)statFrames / frameSec, scene.AliveCount());
            std::fflush(stdout); // 重定向/管道下块缓冲即时可见（日志采集面）
        }
    }

    // ---- 收尾：存档兜底落盘（脚本显式 Flush 之外的保险——编辑器 ExitPlay 同款；
    //      M7b 批① 起写位 = 双根决策的 savesDir：dev 项目内 / 包 OS 用户目录）----
    for (uint8_t ch = 0; ch < kSaveChannelCount; ++ch)
        assets::SaveStore::Write(savesDir, ch, world.Saves(ch));
    audio.StopAll();

    // --screenshot（M8 批⑤）：末帧交换链 PNG 落盘（走查调试判据——干净游戏画面）
    if (!screenshotArg.empty()) {
        std::vector<uint8_t> px;
        uint32_t sw = 0, sh = 0;
        if (device->DebugFetchCapture(px, sw, sh) && !px.empty()) {
            const int ok = stbi_write_png(screenshotArg.c_str(), (int)sw, (int)sh, 4,
                                          px.data(), (int)sw * 4);
            std::printf("[lemon-game] screenshot: %s %ux%u => %s\n",
                        screenshotArg.c_str(), sw, sh, ok ? "written" : "FAILED");
        } else {
            std::printf("[lemon-game] screenshot: capture FAILED（须配 --frames N）\n");
        }
    }

    if (smokeViewport) {
        // RESULT 行（回归口径，M13 批① / ADR-028 D10 运行时冒烟）：黑边纯黑 /
        // 中心渲场景（红块）/ 设计右缘白条（相机比探针）三闸全绿 => OK。
        // rect/viewAspect 为读数（来源 = FitViewport，与渲染同源——如实报告）
        const renderer::ViewportFit vf =
            FrameFit(device->SwapchainWidth(), device->SwapchainHeight());
        const bool ok = vpBarsOk && vpCenterOk && vpEdgeOk;
        std::printf(
            "[lemon-game] RESULT viewport-smoke: frames=%llu fps=%.1f design=%ux%u "
            "rect=%u,%u %ux%u viewAspect=%.3f bars=%d center=%d edge=%d => %s\n",
            (unsigned long long)frame, frameSec > 0 ? (double)statFrames / frameSec : 0.0,
            vset.width, vset.height, vpRectX, vpRectY, vpRectW, vpRectH,
            (double)vf.cameraAspect, vpBarsOk ? 1 : 0, vpCenterOk ? 1 : 0, vpEdgeOk ? 1 : 0,
            ok ? "OK" : "FAIL");
        std::fflush(stdout);
        g_host = nullptr;
        ui.Shutdown();
        return ok ? 0 : 1;
    }
    if (smoke) {
        // RESULT 行（回归口径）：装载链在场（uidoc/audio/脚本系统）+ 进局成功
        // （点击驱动 hudShown + 动态弹卡 cardsShown）+ 场景活体 + 可见精灵 + 零
        // UI 契约错误 => OK。纯 UI 入口场景（无 SpriteRenderer）跑 --frames 不带
        // 点击驱动的诊断形态会 FAIL visible——回归夹具恒用模板（点击进局后有
        // gameplay 精灵）；cards 断言限定本 smoke 夹具（模板）——demo 卡片
        // 2026-11-23 起同为 cards.rml 文档线（M10 批⑤ D8：RtUi 卡片直画退役）
        const bool ok = scene.AliveCount() > 0 && rm.LastStats().visible > 0 &&
                        batcher.LastBatchCount() > 0 && ui.ContractErrorCount() == 0 &&
                        ui.DocumentLoadCount() >= 4 && mountedAudio > 0 && // 批⑨：code-mount 装载链（四屏预装起）
                        hudShown && cardsShown; // 脚本链断言 = 行为面（hud/cards 由 C# 驱动）——
                                                // 批⑨ 起模板零批量系统（RunSweeper 退役）
        std::printf(
            "[lemon-game] RESULT game-smoke: frames=%llu fps=%.1f alive=%u visible=%u "
            "batches=%u ticks=%llu uidoc=%u audio=%u atlas=%u scriptSys=%u contractErr=%u "
            "hud=%d cards=%d => %s\n",
            (unsigned long long)frame, frameSec > 0 ? (double)statFrames / frameSec : 0.0,
            scene.AliveCount(), rm.LastStats().visible, batcher.LastBatchCount(),
            (unsigned long long)world.TickIndex(), ui.DocumentLoadCount(), mountedAudio, atlasPages,
            host.BatchSystemCount(), ui.ContractErrorCount(), hudShown ? 1 : 0,
            cardsShown ? 1 : 0, ok ? "OK" : "FAIL");
        std::fflush(stdout);
        g_host = nullptr;
        ui.Shutdown();
        return ok ? 0 : 1;
    }
    if (smokeScene) {
        // RESULT 行（回归口径）：四跳全断言（每跳七面）+ 第 5 跳 async 终态
        //（门控变体：单调/哈希不变/0.9 封顶/七面）+ 零 UI 契约错误 => OK。
        // sceneHop < 4 或 async 跳未终态 = 帧预算内未完成（红）。
        const uint32_t newH = world.ActiveSceneHandle();
        bool hopsAll = sceneHop == 4;
        for (int k = 0; k < 4; ++k) hopsAll = hopsAll && sceneHopOk[k];
        hopsAll = hopsAll && sceneHopAsync == 2 && sceneHopAsyncOk;
        const bool ok = hopsAll && ui.ContractErrorCount() == 0;
        std::printf(
            "[lemon-game] RESULT scene-smoke: frames=%llu hops=%d async=%d entry=%u final=%u "
            "finalGroup=%u orphan=%u ddolAlive=%d ddolLineage=%zu hopOk=%d%d%d%d "
            "asyncOk=%d(monotonic=%d hashStable=%d capped=%d prog=%.2f) "
            "uiMainIdle=%d uiCardsShown=%d unpaused=%d fxCleared=%d contractErr=%u "
            "=> %s\n",
            (unsigned long long)frame, sceneHop, sceneHopAsync == 2 ? 1 : 0, sceneHopEntry,
            newH, ecs::CountSceneGroup(scene, newH),
            ecs::CountSceneGroup(scene, ecs::kSceneHandleUnassigned),
            scene.Alive(sceneSmokeDdol) ? 1 : 0,
            ecs::CollectDontDestroyOnLoadLineage(scene).size(),
            sceneHopOk[0] ? 1 : 0, sceneHopOk[1] ? 1 : 0, sceneHopOk[2] ? 1 : 0,
            sceneHopOk[3] ? 1 : 0, sceneHopAsyncOk ? 1 : 0, asyncMonotonic ? 1 : 0,
            asyncHashStable ? 1 : 0, asyncCapped ? 1 : 0, (double)asyncLastProgress,
            ui.IsDocumentShown("Assets/UI/main.rml") ? 0 : 1,
            ui.IsDocumentShown("Assets/UI/cards.rml") ? 1 : 0,
            audio.IsPaused() ? 0 : 1, world.Fx().TextCount() == 0 ? 1 : 0,
            ui.ContractErrorCount(), ok ? "OK" : "FAIL");
        std::fflush(stdout);
        g_host = nullptr;
        ui.Shutdown();
        return ok ? 0 : 1;
    }
    if (smokeLight) {
        // RESULT 行（回归口径，M8 批③ 出口判据）：三段式在游戏壳渲染（蒙版光斑/
        // blob 暗斑 lightRT 断言）+ plan 计数 + 三档 lightRT 尺寸 + f200 后回关灯
        // 原路径（Alive 双零——"光照默认关闭零成本"游戏壳机械口径）+ fps≥60 门禁
        //（干净包开灯场景跑满 60fps 零 C++，镜像 pkg-smoke 口径）
        const double fps = frameSec > 0 ? (double)statFrames / frameSec : 0.0;
        // 期望值由 TierParams 派生（评审：勿复制档位常量——重调 TierParams 时免假红）
        const uint32_t sw = device->SwapchainWidth(), sh = device->SwapchainHeight();
        const float scale[3] = {
            renderer::TierParams(renderer::QualityTier::Low).lightRtScale,
            renderer::TierParams(renderer::QualityTier::Med).lightRtScale,
            renderer::TierParams(renderer::QualityTier::High).lightRtScale};
        uint32_t expW[3], expH[3];
        for (int i = 0; i < 3; ++i) {
            expW[i] = std::max(8u, (uint32_t)std::lroundf((float)sw * scale[i]));
            expH[i] = std::max(8u, (uint32_t)std::lroundf((float)sh * scale[i]));
        }
        smTierOk = smTierW[0] > 0 && smTierW[1] > 0;
        for (int i = 0; i < 3; ++i)
            smTierOk = smTierOk && std::abs((int)smTierW[i] - (int)expW[i]) <= 2 &&
                       std::abs((int)smTierH[i] - (int)expH[i]) <= 2;
        const bool offPath = rm.AliveLightCount() == 0 && rm.AliveBlobCount() == 0;
        const auto& plan = lightCompositor.LastPlan();
        const bool ok = smPlanOk && smMaskOk && smBlobOk && smTierOk && offPath && fps >= 60.0;
        std::printf(
            "[lemon-game] RESULT light-smoke: frames=%llu fps=%.1f drawLights=%u "
            "drawBlobs=%u maskOk=%d blobOk=%d planOk=%d tier=%ux%u/%ux%u/%ux%u "
            "offPath=%d => %s\n",
            (unsigned long long)frame, fps, plan.drawLights, plan.drawBlobs, smMaskOk ? 1 : 0,
            smBlobOk ? 1 : 0, smPlanOk ? 1 : 0, smTierW[0], smTierH[0], smTierW[1], smTierH[1],
            smTierW[2], smTierH[2], offPath ? 1 : 0, ok ? "OK" : "FAIL");
        std::fflush(stdout);
        g_host = nullptr;
        ui.Shutdown();
        return ok ? 0 : 1;
    }
    if (smokeFx) {
        // RESULT 行（回归口径，M8 批④ 出口判据）：三效果断言（bloom 分离差分/
        // tone 全帧差/冲击波位移 + 寿终）+ chainPasses 全链在场 + **关链帧与基线
        // 逐位同**（FX 关零成本——编辑器 --smoke-fx 同款口径）+ gamma 直通锚
        // （2026-10-14：交换链出口无二次编码）+ fps≥60 门禁
        const double fps = frameSec > 0 ? (double)statFrames / frameSec : 0.0;
        const bool ok = fxBaseOk && fxChainOnOk && fxBloomOk && fxChainPassOk && fxWaveOk &&
                        fxWaveGoneOk && fxOffIdenticalOk && fxGammaOk && fps >= 60.0;
        std::printf(
            "[lemon-game] RESULT fx-smoke: frames=%llu fps=%.1f chainOn=%d bloom=%d "
            "chainPass=%d wave=%d waveGone=%d offIdentical=%d gamma=%d => %s\n",
            (unsigned long long)frame, fps, fxChainOnOk ? 1 : 0, fxBloomOk ? 1 : 0,
            fxChainPassOk ? 1 : 0, fxWaveOk ? 1 : 0, fxWaveGoneOk ? 1 : 0,
            fxOffIdenticalOk ? 1 : 0, fxGammaOk ? 1 : 0, ok ? "OK" : "FAIL");
        std::fflush(stdout);
        g_host = nullptr;
        ui.Shutdown();
        return ok ? 0 : 1;
    }
    if (statFrames > 0 && frameSec > 0)
        std::printf("[lemon-game] exit: frames=%llu fps=%.1f\n", (unsigned long long)frame,
                    (double)statFrames / frameSec);
    g_host = nullptr;
    ui.Shutdown();
    device->SavePipelineCache();
    return 0;
}
