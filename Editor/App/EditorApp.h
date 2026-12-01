// Lemon 编辑器 — 应用壳（M4.md §3.1：EditorEntry/主循环/帧节奏/布局持久化）
// 主循环 = anim-smoke 全链基线外层套 ImGui 帧节奏（M4.0 壳 + UI；World/场景 M4.1 起）。
#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <tuple>
#include <unordered_map>
#include <vector>

#include "Audio/AudioEngine.h"
#include "Audio/AudioMount.h" // audioMount_（M7a 批③ 下沉引擎件）
#include "Assets/AssetGpuCache.h"
#include "Renderer/CameraFollow.h" // gameCamFollow_（M7a 批③ 下沉引擎件）
#include "Assets/FileWatcher.h"
#include "Assets/PackageRunner.h" // pkgRunner_（S2 批② 打包编排轮询面）
#include "EditorContext.h"
#include "App/CommandTable.h" // 命令表/菜单树（ADR-031 D3/D4，M15 批⑮）
#include "Panels/Panel.h"
#include "Tooling/EditorLog.h"
#include "Tooling/FilePicker.h"

namespace lemon {
class Window;
namespace rhi {
class Device;
class CommandList;
}
namespace scripting {
class ScriptHost;
}
namespace ui {
class UiSubsystem;
}
namespace ecs {
struct InputState;
}
}

namespace lemon::editor {

class ImGuiBackend;
class ViewportRenderer;
class SceneViewPanel;
class AssetBrowserPanel;
class TilePalettePanel;
class HierarchyPanel;

struct EditorLaunch {
    int frames = 0;          // 0 = 无限；>0 = 跑 N 帧退出（冒烟）
    bool validate = false;   // Vulkan 验证层（编辑器改动默认开，AGENTS 纪律）
    bool smoke = false;      // 退出前自检断言 + 汇总打印（M4.md §6 #13 提案）
    bool demoWindow = false; // 叠加 Dear ImGui Demo（冒烟画面丰富度/手动排障）
    std::string screenshot;  // 非空 = 末帧截屏写 PNG（stb_image_write）
    std::string smokeLang;   // --smoke-lang <code>：冒烟语言显式覆写（非空优先于
                             // zh-CN 钉定——回归 en 态宽度锚用，M7c 收官批）
    std::string projectDir;  // --project（M4.4 生效：AssetDatabase 根；空 = cwd 当项目）
    std::string openScene;   // --scene：启动即打开的 .scene（冒烟/CLI 用）
    std::string saveScene;   // --save-scene：场景就绪后保存并退出（CLI roundtrip 验收）
    bool playTest = false;   // --play：冒烟内进/出 Play 往返（逐字节断言 + 计时，验收 #4/#5）
    std::string script;      // --script：用户脚本程序集（C# 装配通路；空 = 无脚本宿主）
    bool finalTest = false;  // --final：M4.5 终验（向导建项目→判据场景→Play/热重载量化）
    bool noReopen = false;   // --no-reopen：跳过"自动重开上次项目"（M4.6 §4-4）
    std::string smokeClose;  // --smoke-close clean|dirty：关闭状态机交互冒烟（M4.6 §4-9）
    bool smokeDrag = false;  // --smoke-drag：视口拖拽注入冒烟（M4.7c 交互回归）
    bool smokeUi = false;    // --smoke-ui：真人会话注入冒烟（快捷键/Undo/保存/Play/重命名/
                             // 挂父子/目录导航/命名布局；M4.7d 收尾轮）
    bool smokeAnim = false;  // --smoke-anim：切片+clip+Animator 帧映射链冒烟（M5 批③；
                             // 隐含 --smoke --play：程序化 4 帧表必验，yami 表在场即验）
    bool benchSurvivor = false; // --bench-survivor：M5 压测基线（临时项目 + 1 万怪刷怪
                                // 场景 + Immediate 呈现 + 帧时统计；08 §3 判据 ≥45fps）
    bool benchScene = false;    // --bench-scene：任意 --project/--scene 场景跑同款测量
                                //（Immediate + 帧八段 + 逐系统分解；不播种无判据，只报数
                                //——用户压测场景的瓶颈检测器，2026-09-25 随 Battle 场加）
    std::string genVsTemplate;  // --gen-vs-template <dir>：M5 批④ 开发工具——生成
                                // vs-survivor 模板项目文件后退出（不开窗；跑一次入库）
    std::string genTdTemplate;  // --gen-td-template <dir>：M9 批⑦ 开发工具——生成
                                // tower-defense 模板（纯文件生成器，零运行时依赖）
    std::string uiDumpDoc;      // --ui-dump <doc>：M10 批⑤ 调试观察口（b0 §3.5）——
                                // f40/f140 两拍 DumpDocument + 绑定诊断汇总进引擎
                                // 日志（Console 面板/终端）；verdict 无关（未装载
                                // = warn 响亮；不做编辑器面板——ADR-014 砍单规避）
    bool smokeTemplate = false; // --smoke-template：M5 批④ 模板链冒烟（向导复制 →
                                // build → Play → HUD/波次/击杀/升级/卡片断言）
    bool smokeUikit = false;    // --smoke-uikit：M10 批③ UiKit 零手写冒烟（向导 blank+
                                // UiKit 勾选 → Play → 菜单/暂停/HUD 闭环 + 绑定稳态
                                // 零 op + kit 资产直驱；ADR-023 D7 出口判据机器面）
    bool smokeGuid = false;     // --smoke-guid：M6a 批⓪ T5 sprite 引用稳定性链冒烟
    bool smokeAudio = false;    // --smoke-audio：M6c 音频全链冒烟（批① 资产链 +
                                // 批③ playOnStart 逻辑声部断言；须配 --project——
                                // 空目录夹具自播种；真项目 Game/ 会装配运行脚本，
                                // ExitPlay 兜底回写 .lemon/saves/ 三档）
    bool smokeUirml = false;    // --smoke-uirml：M6b 批③a RmlUi 呈现地基冒烟（隐含
                                // --play；gameRT 像素断言 + 独立裁决链，不并 editor-smoke 门）
    bool smokeUibind = false;   // --smoke-uibind：M10 批② 绑定引擎面冒烟（ADR-023；
                                // 内存夹具 + C++ 直驱 ApplyOps + DOM 探针，无 Play 无像素）
    bool smokeUiloc = false;    // --smoke-uiloc：M10 批④ 本地化引擎面冒烟（ADR-023 D6；
                                // 内存夹具 + locale 表直喂 + SetLocale op 重灌正向
                                // 断言 + 缺 key 恰一次，无 Play 无像素）
    bool smokeUipreview = false; // --smoke-uipreview：M10 批① 非 Play Ui 预览冒烟
                                 //（ADR-023 D5：uirml 夹具复用 + 预览截帧→改盘热重载→
                                 // diff→非 Play 点击事件队列→Play 往返 T3 逐位同+归位；
                                 // 独立裁决链，不隐含 smoke/playTest）
    bool smokeLight = false;    // --smoke-light：M8 批② 光贴图冒烟（隐含 --smoke：
                                // 三段式开灯帧 + 关灯帧逐位同 + SceneView gizmo + 三档 lightRT）
    bool smokeHidpi = false;    // --smoke-hidpi：HiDPI 密度路径冒烟（review 2026-11-02
                                // F12；隐含 --smoke：交换链像素=逻辑×密度 + 设计行高
                                // （M15 批③ 起按字体度量，PingFang 栈 22）——批⑧ 双
                                // 修复点的机器防回归位；1× 显示器上
                                // 退化恒真，防线密度随显示器走，4K/Retina 本机即有效）
    bool smokePrefs = false;    // --smoke-prefs：首选项模态冒烟（M15 批⑭：f5 打开
                                // File > 首选项…，模态可见 + 缩放/字号生效断言；
                                // 设置档经 LEMON_EDITOR_SETTINGS_PATH 显式注入）
    bool smokeTilemap = false;  // --smoke-tilemap：M9 批② tilemap 竖切冒烟（隐含 --smoke：
                                // 夹具项目自播种 → .scene 装载截图 vs Play 截图逐位同 +
                                // 地/墙/标记三像素 + ExitPlay 复原比对）
    bool smokeTile = false;     // --smoke-tile：M9 批④ 编辑器链冒烟（夹具自播种 →
                                // 五工具真实输入画图 → Undo/Redo/存读场景串逐字节 + Edit/Play
                                // 逐位同 + 碰撞翻转；不设 launch.smoke = 独立裁决）
    bool smokeTd = false;       // --smoke-td：M9 批⑦ ⑦b TD 模板 10 波自动通关冒烟
                                //（向导复制 tower-defense → Play → 直灌点击摆塔 ×3 +
                                // 金币不足拒绝 → 波 3 掐火验漏怪扣血 → 胜利屏 + 失败屏注入）
    bool benchLights = false;   // --bench-lights：M8 批② 64 灯场 fps 压测（BenchVerdict 聚合）
    bool smokeFx = false;       // --smoke-fx：M8 批④ 后处理链冒烟（隐含 --smoke：bloom/
                                // 色调/冲击波三断言 + 关链帧逐位同 + 档位切换）
    bool benchSurvivorLit = false; // --bench-survivor-lit：M8 批④ 压测 A 干跑（survivor
                                   // 全链 + 64 灯 + 8 blob + FX 链；fps≥60 门禁，终验归批⑥）
    bool smokePackage = false;  // --smoke-package：S2 批② 打包面板冒烟（须配 --project；
                                // 开面板 + dry-run 同链自证 + RESULT 行裁决）
    bool smokeAssets = false;   // --smoke-assets：资源面板 v2 真人操作链冒烟（ADR-024 批④；
                                // 须配 --project 空目录——夹具自播种；独立裁决链）
    bool smokeYsort = false;    // --smoke-ysort：M12 批② 按 Y 排序冒烟（夹具项目自播种 →
                                // 跨图集页 Player/Mob 前后随 Y 翻转像素断言 + Edit/Play
                                // 逐位同 + 检查器勾选行注入 + Undo 复原 + 同 Y 密集场两帧
                                // 逐位同；不设 launch.smoke = 独立裁决）
    bool smokeViewport = false; // --smoke-viewport：M13 批② 编辑器设计分辨率消费面冒烟
                                //（夹具项目自播种 viewport=960×720 keep → Aspect 默认
                                // Project / 画布比 / GameCam 半高 / gameUi dp / SceneView
                                // 参考半高五项探针；不设 launch.smoke = 独立裁决）

    /// 任一注入/冒烟族模式（语言钉定等「回归可复现」口径；不含 bench——纯性能
    /// 测量无 UI 文案断言，M7c 批④ §4 登记项随收官批收口）
    bool AnySmokeMode() const {
        return smoke || smokeUi || smokeDrag || smokeAnim || smokeTemplate ||
               smokeGuid || smokeAudio || smokeUirml || smokeUibind || smokeUipreview ||
               smokeUiloc || smokeLight ||
               smokeFx || playTest ||
               finalTest || smokeHidpi || smokePrefs || smokeTilemap || smokeTile || smokeTd ||
               smokePackage || smokeAssets || smokeYsort || smokeViewport ||
               !smokeClose.empty();
    }
};

/// 工具标识（Q 选择 / W 移动 / E 旋转 / R 缩放；Godot 式 Select 模式 = 8 向手柄）
enum class EditTool : uint8_t { Select = 0, Move, Rotate, Scale };

class EditorApp {
public:
    EditorApp();
    ~EditorApp();
    int Run(const EditorLaunch& launch); // 返回进程退出码（smoke 断言失败 = 1）

    // ---- 面板可读的共享状态（EditorContext = §3.3 状态模型）----
    EditorContext& Ctx() { return ctx_; }
    audio::AudioEngine& Audio() { return audio_; } // M6c 竖切批：混音面板/调音消费
    /// M6c 批②：guid→clipId 只读查表（World::SetAudioBackend 解析壳消费）
    uint32_t AudioClipOfGuid(uint64_t guid) const;
    /// M6c 批②：Play World 音频后端装配（TryEnterPlay 与 --play 双挂点）
    void WirePlayAudioBackend();
    /// M6c 竖切批：guid 查表 + Play（文件内音频钩子消费；未装载 clip = 0）
    uint32_t AudioPlayByGuid(uint64_t guid, int32_t group, float volume, float pan,
                             int32_t loop);
    /// M6c 批①：Edit 态试听切换（同 guid 再点 = 停；换 guid 顶停旧曲）
    void TogglePreviewAudio(uint64_t guid);
    /// M6c 批①：按需装载单 clip（试听/兜底用；缺烤/陈旧现烤——同步路径）。
    /// 批①b：outStreamed 出参 = 本次是否走流式（装载日志/验收证据）。
    bool EnsureClipLoaded(const AssetEntry& e, bool* outStreamed = nullptr);
    /// M6c 批①：后台烤制入队（Rescan 增量 / 开项目预热；线程惰性起）
    void EnqueueAudioBake(const AssetEntry& e);
    /// 开项目一次性预热全部音频（批①：导入期烤制——EnterPlay 命中缓存）
    void WarmAudioBakes();
    void StopAudioBaker(); // 幂等（Run 尾 + 析构双保险——早退路径靠析构收线程）
    /// M7c 批①：字体后台烤制（音频 worker 同款三件套；EnqueueFontBake 入队
    /// guid+源+产物路径+参数，Rescan 增量 / 开项目预热，EnterPlay 装载侧兜缺漏）
    void EnqueueFontBake(const AssetEntry& e);
    void WarmFontBakes();
    void StopFontBaker();
    /// M7c 批①：Fx 字体页装载（project.lemon fxFont → 烘焙页 → GameView 飘字
    /// 字体；BakeStale 兜底同步烤一次。触发 = 开项目 / 字体资产 Rescan 变更 /
    /// 进 Play；无 fxFont / 失败 = 内置 5×7 页降级）
    void LoadFxFontPage();
    /// M6c 批①：--smoke-audio 资产链冒烟（导入→meta→后台烤→Peek→试听；须 --project）
    bool RunSmokeAudioChain();
    EditorLogRing& Log() { return log_; }
    PackageRunner& Pkg() { return pkgRunner_; } // S2 批②：打包编排（Package 面板/冒烟消费）
    ImGuiBackend& Ui() { return *ui_; }
    rhi::Device& Device() { return *device_; }
    ViewportRenderer& Viewport() { return *viewport_; }
    AssetGpuCache& AssetGpu() { return gpuAssets_; }
    bool Playing() const { return playing_; } // Play 沙盒 M4.3 接入
    /// Game/ 工程查询：csproj 路径 + 输出 dll（项目根/.lemon/bin/<名>.dll）。
    /// 原 private（换装判定辅助）；2026-10-14 A 件新建脚本路径消费，提公共
    bool FindGameProject(std::string& csproj, std::string& dll);
    /// 脚本工程目录（2026-10-14 布局归一）：Assets/Scripts 优先，顶层 Game/ 兜底
    std::string ScriptProjectDir();
    // project.lemon 入口场景声明（M7a 批⓪，ADR-016 M8/D6）：空 = 未声明（消费方走
    // 唯一 .scene 回退链）。编辑器侧只解析回显；正式消费 = 批② ProjectFile / 批④
    // lemon-game / 批⑤ packager。
    const std::string& EntryScene() const { return entryScene_; }
    EditTool Tool() const { return tool_; }
    bool GridVisible() const { return gridVisible_; } // 网格显示（纯视觉）
    bool SnapEnabled() const { return snapEnabled_; } // 拖拽吸附（默认关；Ctrl 临时取反）
    // 工具/网格/吸附的按钮 2026-11-25 起画在 Scene 画布悬浮胶囊里（SceneViewPanel::
    // DrawToolPill）；状态仍归 App（Gizmo/快捷键/冒烟同读）——面板经这三写入口回写
    void SetTool(EditTool t) { tool_ = t; }
    void SetGridVisible(bool v) { gridVisible_ = v; }
    void SetSnapEnabled(bool v) { snapEnabled_ = v; }
    void RequestExit() { exitRequested_ = true; }
    void SetGameViewFocused(bool f) { gameViewFocused_ = f; }
    /// M10 批①（ADR-023 D5）：GameView "Ui 预览"卡片态（工具栏开关读写 + 冒烟程序化
    /// 置位同一路径；Run 每帧渲染前推给 ViewportRenderer::SetUiPreviewMode）
    void SetGameViewUiPreview(bool on) { gvUiPreview_ = on; }
    bool GameViewUiPreview() const { return gvUiPreview_; }
    /// 批③c（M7）：GameView 画布矩形上报（GameViewPanel 每帧；ImGui 屏幕点 + RT
    /// 像素——鼠标→画布坐标换算与 IME 候选窗锚点换算的底座）
    void SetGameViewCanvas(float x, float y, float w, float h, uint32_t rtW, uint32_t rtH,
                           bool hovered) {
        gvCanvasX_ = x; gvCanvasY_ = y; gvCanvasW_ = w; gvCanvasH_ = h;
        gvRtW_ = rtW; gvRtH_ = rtH;
        gvCanvasValid_ = w >= 1.0f && h >= 1.0f && rtW > 0 && rtH > 0;
        gvCanvasHovered_ = hovered && gvCanvasValid_;
    }
    const EditorLaunch& Launch() const { return *launch_; }

    // 脏场景确认后的续操作（M4.2 欠账 2026-09-21 补齐：此前 SceneOp 复用退出模态，
    // 按钮"保存并退出/丢弃并退出"硬编码 forceExit_ —— 打开/新建场景、切项目直接把
    // 整个编辑器关了）
    enum class PendingSceneOp { None, OpenScene, NewScene, OpenProject, RecentScene };
    // ---- 场景 IO 动作（菜单/快捷键共用；File 状态机内聚于此）----
    void MenuNewScene();
    void MenuOpenScene();
    /// M4.8-b：最近场景一键切回（脏场景确认后继续走 pendingScenePath_）
    /// 按值收：菜单调用点直传 RecentScenes() 元素引用，OpenScene→RecordRecentScene 会改该 vector
    void MenuOpenRecentScene(std::string path);
    void MenuSaveScene();    // 无路径 → 转 SaveAs
    void MenuSaveSceneAs();
    bool ConfirmUnsaved(PendingSceneOp after); // 脏场景确认（SceneOp 分流：确认后做 after）   // dirty 时弹确认框；返回 false = 用户取消

    // ---- 资产动作（M4.4）----
    /// 文件选择器 → 导入。destDir = 落点（项目相对目录；空 = 资源面板当前目录——
    /// M11 批③ ADR-024 D2：此前恒落 Assets 根）；同目录重名自动编号，不覆盖
    void MenuImportAsset(const std::string& destDir = std::string());
    /// 外部文件导入资产库（菜单导入 / 系统拖入共用出口）。落点同上；Assets 之外的
    /// 目录（Prefabs/ 等根级）归 Assets 根。返回新条目（失败 nullptr）
    const AssetEntry* ImportExternalFile(const std::string& absPath,
                                         const std::string& destDir = std::string());
    /// 新建脚本模态（资源面板「新建 ▾」与「资源」菜单共用；可用性问 CanNewScript）
    void MenuNewScript();
    bool CanNewScript();
    /// 打开（若关着）并聚焦一个已注册面板——资源面板状态行「体检红字」→ 控制台
    void FocusPanel(const char* name);
    void RescanAssets();     // FileWatcher/手动重扫 → DB + GPU 增量导入
    void MenuSweepOrphanMetas(); // Assets 菜单：手动清扫孤儿 .meta（同 Rescan 自动判定）
    /// 双击 .clip/.ani 资产 → 打开 Animation 面板（M6a 批② T3——首个"资产 →
    /// 专用编辑面板"通道）。T3c 集归并：.clip 若已属某 .ani 集 → 开集工作台并
    /// 选中该段；否则裸 clip 传统模式；.ani 直接开集。
    void OpenAnimationEditor(uint64_t guid);
    /// 文件夹右键「从此文件夹创建动画…」（T3-UX7：唯一创建入口）——开极简
    /// 创建框；保存位置 = AssetBrowser 当前浏览目录（只读展示）
    void OpenAnimationCreateFromFolder(const std::string& relDir);
    /// 空白区右键"新建动画集…"（M6a 批② T3c）：开新建集弹窗（源目录非空 =
    /// 显示"并建首段"勾选）；落点 = AssetBrowser 当前浏览目录
    void OpenAnimationCreateSet(const std::string& relDir);
    /// 双击 .controller → 打开 AnimController 状态机工作台（M8 批⑨——
    /// Animation 通道同款：open 置位 + 设目标；装载惰性在面板 OnGui）
    void OpenAnimControllerEditor(uint64_t guid);
    /// 空白区右键"新建动画状态机…"（M8 批⑨）：开面板并进入空态新建表单
    ///（落点 = AssetBrowser 当前浏览目录，空则 ADR-013 D3 的 Assets/Controllers）
    void OpenAnimControllerCreate(const std::string& relDir);
    /// M9 批④：双击 .tileset / Window 菜单 → TilePalette 面板（按需窗；目标
    /// 置位、装载惰性在面板 OnGui）。场景无 tilemap 时目标同步到笔刷态
    ///（新建默认 tileset）；有图恒随场景图（D-④b）。
    void OpenTilePaletteEditor(uint64_t guid);
    /// 双击 .rml → 装载到游戏 UI（M6b 批③b，ADR-014）：文档名 = relPath（热重载
    /// 对账键）；Play 中 GameView 即显，非 Play 提示。③c C# 装载通道落地前的手动通道
    void LoadUiDocument(uint64_t guid);
    /// 面板 × 关闭按钮的落点（T3b-8）：同步 PanelRegistry 开关（Window 菜单可重开）
    void ClosePanel(const char* name);
    /// AssetBrowser 当前浏览目录（"" = 根 → 归一 "Assets"；向导落点默认值用）
    const char* AssetBrowserDir() const;

    // ---- 项目/脚本动作（M4.5）----
    /// 打开项目全管线（DB/GPU 导入/watcher/Game 编译 + 脚本宿主）；向导与 --project 共用
    bool OpenProjectPipeline(const std::string& projectRoot);
    /// 装配脚本宿主（dll 绝对路径；失败清 host 并告警）。--script 与项目 Game/ 共用
    bool InitScriptHostFrom(const std::string& dllAbs);
    /// 编译 Game/ + 整域换装 + 双世界重装配 + 计时/泄漏红字（M4.md §3.7）
    bool TryHotReloadScripts(const char* reason);
    /// 手动触发（菜单"重新编译脚本"）
    void MenuRebuildScripts();
    /// 新建项目向导模态（名字 + 父目录 → blank 模板 → 直接打开）
    void MenuNewProject();
    /// 会话内打开项目（选 project.lemon → 全管线切换 + 新建场景）
    void MenuOpenProject();
    /// 切项目落地（管线 + 新场景；Play/脏场景守卫在调用方）——选择器/最近项目共用
    bool OpenProjectInSession(const std::string& root);
    double LastHotReloadMs() const { return hotReloadMs_; }
    int HotReloadCount() const;

    // ---- 命令动作落点（ADR-031 D3 命令表运行时；跨 TU 定义在 EditorCommands.cpp。
    // 部分同时被工具栏复用（TogglePlay/TogglePause）或层级面板调用
    //（DrawCommandMenuItemById / OpenUiDocPick）——「实体」菜单 = 层级「+ 创建」
    // 弹窗 = 空区右键三处同源（P2 消重））----
    bool AboutOpen() const { return aboutOpen_; }
    bool Paused() const { return paused_; }
    bool ScriptHostReady() const { return host_ != nullptr; }
    void TogglePlay();          // Play↔Stop 切换（Ctrl+P / 编辑菜单 / 工具栏 Play 同源）
    void TogglePause();         // 暂停/继续（Pause 工具栏键同源；含 ADR-015 挂起联动）
    void RequestSingleStep();   // 单步一帧（Step 工具栏键同源）
    void DuplicateSelection();  // 复制实体（Ctrl+D 原语义：子树根过滤 + 结构轨 Undo）
    void DeleteSelection();     // 删除选中（Delete 原语义：先拷贝选择集 + 结构轨 Undo）
    void CommandCreateEmpty();  // 创建空实体（结构轨 Undo；菜单/层级弹窗/右键同源）
    void CommandCreateSprite(); // 创建精灵（同上）
    void OpenUiDocPick();       // UIDocument 选择模态开（模态本体已上移 EditorApp）
    /// M14 批①：命令 assets.new_tileset 的模态开（destDir 空 = AssetBrowserDir()）
    void OpenNewTilesetModal(const std::string& destDir);
    /// 带落点的命令入口（NewMenu 等）先设、CommandExecute 取走即清（ADR-031 D3）
    void SetCommandContextDir(std::string dir);
    /// M14 批①：新建图集瓦片集（模态「创建」与冒烟探针同一路径）。返回新 .tileset 的
    /// GUID（0 = 失败，err 带原因）；warn 非空指针时接收非致命警告（体检不过）
    uint64_t CreateTileset(const std::string& dir, const std::string& name, uint64_t sheetGuid,
                           int cellW, int cellH, bool recognize, std::string& err,
                           std::string* warn = nullptr);
    void OpenBuildPanel();      // 构建… = 打开并聚焦 Package 面板（不拆构建段，D2）
    void ToggleAboutWindow();   // 关于窗开合（原 bool* 勾选语义改命令 checked+action）
    /// 单条命令渲染成菜单行（图标/文案/快捷键列/灰显/勾选）+ 命中即执行。
    /// 「实体」菜单、层级「+ 创建」弹窗与空区右键的公共入口（P2 消重；层级侧
    /// 经 ById 版按 ID 调同一注册）
    void DrawCommandMenuItem(const commands::Command& c);
    void DrawCommandMenuItemById(const char* id); // 未知 ID LEMON_ASSERT（冒烟即炸）

private:
    void BuildUI();          // 菜单栏/工具栏/dockspace/状态栏/面板/模态
    void BuildMenuBar();
    void BuildToolbar();
    void BuildStatusBar();
    // ---- Layout 下拉（M4.7d：命名布局快照 .lemon/editor/layouts/*.ini）----
    void BuildLayoutDropdown();          // 工具栏右段：切换/保存/更新/删除
    bool SaveLayoutIni(const std::string& name); // 当前布局 → 命名 ini
    bool LoadLayoutIni(const std::string& name); // 命名 ini → 应用（帧内安全点）
    std::vector<std::string> ListSavedLayouts() const;
    void BuildShortcuts();   // Ctrl+S/O/D、Delete（输入框聚焦时屏蔽）
    // ---- 命令表运行时（ADR-031 D3/D4，M15 批⑮；实现 EditorCommands.cpp）----
    // 「查表 → 查可用 → 执行」：表 = CommandTable（纯数据），可用/勾选/动作 =
    // 本类三态 switch 单源接线（未知 ID LEMON_ASSERT 响亮）。WantTextInput /
    // picker 门 / CapturesGlobalKeys·CapturesUndoKeys 仲裁保留为分发前闸门。
    void DispatchCommandShortcuts();
    bool CommandEnabled(const commands::Command& c);
    bool CommandChecked(const commands::Command& c);
    void CommandExecute(const commands::Command& c);
    /// 菜单树渲染（ImGui 仍是唯一渲染器，D4）+ 最近场景/项目动态列表
    void DrawMenuNodes(std::span<const commands::MenuNode> nodes);
    void DrawRecentListMenu(commands::RecentListKind kind);
    /// Play 阻断判据（2026-09-22 测试报告 BUG-3 补程序化侧）：项目带 Game/ 工程
    /// 而宿主未装配（启动期编译失败）。交互侧 TryEnterPlay 弹模态；--play/--final
    /// 程序化侧红字退出——静默无脚本运行是难排查的隐性 bug（对齐 Unity/Godot）。
    bool PlayBlockedByScripts();
    /// 程序化进 Play 装配单源（review 2026-10-02 #82）：EnterPlay + paused_ 复位 +
    /// MountSceneUiDocuments + MountPlayAudio + WirePlayAudioBackend。原 TryEnterPlay
    /// 封装与 --play/--smoke-uirml/--bench-* 手动拼装并存且步骤面漂移（手动路径各漏
    /// 不同步骤）。守卫（PlayBlockedByScripts）由调用方决定——--play 显式红字退出、
    /// bench 系列无 Game/ 合法形态不设守卫
    bool EnterPlayProgrammatic();
    /// Play 入口守卫（2026-09-22）：项目带 Game/ 而宿主未装配（启动期编译失败）
    /// → 阻止进 Play 弹模态（对齐 Unity/Godot——静默降级 = "游戏在跑脚本没生效"
    /// 的隐性 bug）；修错保存经 watcher 自动首装解除。无 Game/ 会话直通。
    bool TryEnterPlay();
    /// Stop 出口聚合（2026-09-29 形态 D 收口）：ctx_.ExitPlay() 成功后做 UI 清场
    /// （HideNonEditDocuments——非 Edit 来源文档 Hide 装载保留，Edit 双击预览豁免）
    /// + 翻页标志复位。所有 Stop 路径（交互按钮 ×3 / smoke 程序化 / --play 收尾）
    /// 统一走此口——ExitPlay 本体在 EditorContext（无 gameUi_ 依赖，分层不动）。
    bool StopPlay();
    void BuildPickersAndModals();
    /// UIDocument 创建模态（M15 批⑮ 自 HierarchyPanel 上移）：列项目内 .rml 资产，
    /// 选中即建实体挂 UIDocument——「实体」顶层菜单与层级弹窗/右键同源命令的模态面
    void DrawUiDocPickModal();
    // ---- 首选项（M15 批⑭：字体族 + 全局缩放；v1 重启生效）----
    void OpenPreferences();     // File 菜单入口：载入 draft + 预探测字体
    void BuildPreferencesModal(); // 模态本体（BuildPickersAndModals 内调用）
    void ProbePrefsFont();      // draft 字体文件 → 可解析/族名（失败留警告位）
    std::string FontPickerStartDir() const; // 浏览起点：当前字体目录 → 系统字体目录
    /// Audio Mixer 按需工具窗（M6c 批③；05 §3 冻结旁路形态——不进面板注册表，
    /// Window 菜单进入）。Master/三组音量 + voice 计数 + 节流/微扰全局调参面；
    /// 无持久化（设置屏音量档 = 批④）。
    void DrawAudioMixerWindow();
    void DrawOrphanSweepReportWindow(); // 孤儿 .meta 清扫报告（随菜单动作开）
    /// 场景选择器起始目录：当前场景父目录 → 项目 Scenes/ → 项目根 → CWD（无项目）
    std::string PickerStartDir();
    void BuildNoProjectCard(); // 无项目引导（M4.6 §4-1：中央卡 + 两按钮直达）
    void SetupDefaultLayout();
    void SeedSmokeScene();   // 冒烟播种：父子链 + 常用组件（面板验收有内容）
    void SeedSmokeProject(); // 冒烟播种：临时项目 + 预置 PNG（固定 guid，M4.4 资产链验收）
    void SeedSmokeUiRmlProject(); // 批③b：--smoke-uirml 资产夹具（temp 项目 + .rml/.rcss/贴图）
    bool SeedSmokeAudioProject(); // 批③：--smoke-audio 资产夹具（temp 项目 + WAV；
                                  // 目标已是真项目则零播种——夹具纪律，smoke-anim 同款）
    void SeedSmokeUiDocument(); // 批③b：--smoke-uirml 文档装载（从夹具资产走 LoadDocumentFromFile）
    /// 批③b 贴图桥解析器（安装给 gameUi_）：RmlUi JoinPath 后的路径 → 项目精灵
    /// 资产 → 图集页纹理 + 尺寸（未命中 = false → ③a 告警语义）
    bool ResolveUiTexture(const std::string& source, rhi::Texture& tex, uint32_t& w, uint32_t& h);
    /// 批③d 前置（通道 B）文档解析器（安装给 gameUi_）：C# UI.Show 的 relPath →
    /// 项目 .rml 资产绝对路径（未命中 = false → ApplyOps 响亮失败维持）
    bool ResolveUiDocument(const std::string& relPath, std::string& absPath);
    /// 批③d 前置（通道 A + §3 归位）：EnterPlay 成功后、首帧 TickPlay 前调用——
    /// 扫 playWorld 的 UIDocument：GUID 解析（missing/非 Rml = 红字响亮 + 计数，
    /// 绝不静默空屏）→ 同 GUID 去重装载（WARN）→ 按声明态 showOnStart/modal 归位；
    /// 随后未声明且 stale 的文档 Hide + 清 stale。装载钩只认 EnterPlay 扫描——
    /// 运行时动态加 UIDocument 不生效（批文件 §5 登记）。返回装载成功数。
    uint32_t MountSceneUiDocuments();
    /// M6c 竖切批（ADR-015）：EnterPlay 成功后调用——扫全部 Audio 资产：缺烤/源
    /// 新于产物 → 烤制（.lemon/baked/audio/&lt;guidHex&gt;.baked）→ 装载注册 →
    /// guid→clipId 表。烤制/解码失败红字跳过（游戏无声不炸 Play）。返回装载成功数。
    uint32_t MountPlayAudio();
    /// 状态对账（2026-09-29 根因收口）：文件装载文档 ↔ 资产库健康度——relPath 不再
    /// 是健康 .rml 资产（墓碑/非 Rml/查无）即逐出。事件驱动逐出依赖 cs.removed 恰好
    /// 经过 RescanAssets 处理面，裸 Rescan() 调用方（ImportFile/MakePrefabFrom）会立
    /// 墓碑但吃掉事件 → 逐出永不发生（僵尸渲染，机器复现 pix=8176）。对账挂两处：
    /// RescanAssets 尾（watcher 每拍自愈）+ MountSceneUiDocuments 头（进 Play 不变量）
    void ReconcileUiDocuments();
    /// 批③c（M7）：鼠标/键盘/文本输入喂入游戏 UI + InputState 让出门（Play 段、
    /// gameUi_->Update() 前每帧）
    void FeedGameUiInput();
    /// M9 S8：GameView hover + RmlUi cursor 名 → ImGui 手型/I-beam（Update 后调用）
    void ApplyGameUiCursor();
    void LoadProjectFonts(); // 批③b：Assets/ 下字体文件 → RmlUi fallback 注册
    /// M10 批④（ADR-023 D6）：locale 表喂 gameUi_（Assets/tables/locale.tab →
    /// {{tr:}} 装载期替换数据源）。hash 变更门（RefreshAnimEventRegistry 同款）+
    /// Play 中快照门（当局不推进，退 Play 后下次重扫/重开生效）。坏表整表拒 +
    /// 红字（旧表保持）；无表 = 零翻译直通（kit 零表语义）。挂点 =
    /// OpenProjectPipeline 尾（Edit 期装载即翻译）+ RescanAssets 尾（改表热喂）。
    void RefreshLocaleRegistry();
    /// M4.5 终验判据场景（向导项目上零代码搭"走地图+刷怪"）：地图/角色/刷怪器
    void SeedJudgementScene(uint64_t spawnGuid);
    /// --smoke-drag 帧注入状态机（批③c-1 自 Run 外迁 EditorAppSmoke.cpp；
    /// Run 主循环原位调用——帧号锚定/执行时序逐位不变）
    void SmokeDragFrame(uint64_t frame);
    /// --smoke-drag 末帧裁决（分段计数 + 断言行打印；false = 退出码 1）
    bool SmokeDragVerdict();
    /// --smoke-ui 帧注入状态机（批③c-2 自 Run 外迁 EditorAppSmoke.cpp；
    /// Run 原位调用且须在 ui_->BeginFrame 前——注入先于 ImGui 帧消费）
    void SmokeUiFrame(uint64_t frame);
    /// --smoke-ui 工具胶囊段（2026-11-25）：占 K 段之后的空帧 f152-159，由
    /// SmokeUiFrame 首行调用——既有 A–K 段的帧号锚定不动（总裁决后移到 f160）
    void SmokeUiToolPillFrame(uint64_t frame);
    /// --smoke-ui 末帧裁决位（裁决行已在帧 160 块内打印；此处只回退出码）
    bool SmokeUiVerdict();
    /// --smoke-assets 族四挂点（ADR-024 批④ EditorAppSmokeAssets.cpp）：帧链（夹具加料 +
    /// 注入 + 判定；BuildUI 前）/ 渲染段截帧请求 / present 后取回落盘 / 末帧裁决
    void SmokeAssetsFrame(uint64_t frame);
    void SmokeAssetsCapture(rhi::CommandList& cl, uint64_t frame);
    void SmokeAssetsSample(uint64_t frame);
    bool SmokeAssetsVerdict();
    /// --smoke-assets 对话框段：探针轮次的结果只收不走业务（选目录 / 多选在 EditorApp 侧
    /// 没有业务分支，硬走会落进向导回填）。返回 true = 已消费
    bool SmokeAssetsPickerGate(const PickerResult& r);
    /// --smoke-anim 族五挂点（批③c-3 自 Run 外迁 EditorAppSmoke.cpp；挂点原位
    /// 逐位不变）：预循环播种 / EnterPlay 后快照断言 / 帧链 / 帧采样 / 末帧裁决
    void SmokeAnimSeed();
    void SmokeAnimPlaySetup();
    void SmokeAnimFrame(uint64_t frame);
    void SmokeAnimSample(uint64_t frame);
    bool SmokeAnimVerdict();
    /// --smoke-template 族六挂点（批③c-4 自 Run 外迁 EditorAppSmokeTpl.cpp；挂点
    /// 原位逐位不变）：向导复制播种 / 场景+预置存档播种（else-if 守卫留原位）/
    /// 事件 sink 装配 / 循环内转向注入（ApplyInput 前）/ 帧采样 / 末帧裁决
    bool SmokeTplSeedProject();
    bool SmokeTplSeedScene();
    void SmokeTplPlaySetup();
    void SmokeTplSteer(uint64_t frame, ecs::InputState& in);
    void SmokeTplSample(uint64_t frame);
    bool SmokeTplVerdict();
    /// --smoke-uikit 族四挂点（M10 批③，EditorAppSmokeUikit.cpp）：向导 blank+UiKit
    /// 勾选播种 / 入口场播种 / Esc 转向注入 / 帧相位机 + 末帧裁决 + 指针保持窗
    bool SmokeUikitSeedProject();
    bool SmokeUikitSeedScene();
    void SmokeUikitPlaySetup();
    void SmokeUikitSteer(uint64_t frame, ecs::InputState& in);
    void SmokeUikitFrame(uint64_t frame);
    bool SmokeUikitVerdict();
    bool SmokeUikitPointerHold() const;
    /// #28：第二项目检查（重副作用——OpenProjectPipeline 切走会话），压轴在
    /// 全部只读裁决（FinalVerdict/overlay/SmokeUirmlVerdict）之后调
    bool SmokeTplSecondProjectCheck();
    /// 批④ 收口（g_tplSmoke 单 TU 化——结构体退回 EditorAppSmokeTpl.cpp）：Run
    /// 渲染段层序捕获块挂点化（挂点原位、时序逐位不变）+ FeedGameUiInput 的
    /// 指针保持窗读点（随 UI 桥外迁后经此访问器读）
    void SmokeTplCapture(rhi::CommandList& cl);
    bool SmokeTplPointerHold() const;
    /// --smoke-td 族五挂点（M9 批⑦ ⑦b，EditorAppSmokeTd.cpp）：向导复制播种 /
    /// 入口场景播种（else-if 守卫留原位）/ 事件 sink / 帧采样（直灌点击摆塔 +
    /// 掐火验漏怪 + 失败屏注入）/ 末帧裁决 + 指针保持窗读点
    bool SmokeTdSeedProject();
    bool SmokeTdSeedScene();
    void SmokeTdPlaySetup();
    void SmokeTdSample(uint64_t frame);
    bool SmokeTdVerdict();
    bool SmokeTdPointerHold() const;
    /// --smoke-uirml 族三挂点（批③c-5 自 Run 外迁 EditorAppSmokeUirml.cpp；挂点
    /// 原位逐位不变）：独立进 Play（守卫留原位）/ 帧链 / 末帧裁决
    bool SmokeUirmlEnterPlay();
    void SmokeUirmlFrame(uint64_t frame);
    bool SmokeUirmlVerdict();
    /// --smoke-uiloc 两挂点（M10 批④ EditorAppSmokeUiloc.cpp）：帧链（f5 单帧
    /// 全阶段——表装载/替换/重灌/恰一次/去重/回退链）+ 末帧裁决
    void SmokeUilocFrame(uint64_t frame);
    bool SmokeUilocVerdict();
    /// --smoke-uibind 两挂点（M10 批② EditorAppSmokeUibind.cpp）：帧链（f5 单帧
    /// 全阶段）/ 末帧裁决（DOM 探针只读聚合）
    void SmokeUibindFrame(uint64_t frame);
    bool SmokeUibindVerdict();
    /// --smoke-uipreview 族五挂点（M10 批① EditorAppSmokeUipreview.cpp）：uirml 夹具
    /// 复用播种门控 / 帧相位机（改盘+捕获请求+Play 往返）/ 渲染段捕获请求 / present 后
    /// 采样（点击机+像素断言）/ 末帧裁决 + 指针保持窗读点
    void SmokeUipreviewSeedProject();
    void SmokeUipreviewFrame(uint64_t frame);
    void SmokeUipreviewCapture(rhi::CommandList& cl, uint64_t frame);
    void SmokeUipreviewSample(uint64_t frame);
    bool SmokeUipreviewVerdict();
    bool SmokeUipreviewPointerHold() const;
    /// --smoke-light 族五挂点（M8 批② 自 Run 外迁 EditorAppSmokeLight.cpp；挂点
    /// 原位）：预循环播种（灯实体 flags=0 基线态）/ 帧链状态机 / 渲染段捕获请求
    /// / present 后采样断言 / 末帧裁决
    void SmokeLightSeed();
    void SmokeLightFrame(uint64_t frame);
    void SmokeLightCapture(rhi::CommandList& cl, uint64_t frame);
    void SmokeLightSample(uint64_t frame);
    bool SmokeLightVerdict();
    /// --smoke-fx 族五挂点（M8 批④；EditorAppSmokeFx.cpp）：预循环播种（FX 断言
    /// 素材：暗背景 + 白亮块 + 棋盘条带 + Low 档落场）/ 帧链状态机（档位切换 +
    /// SpawnShockwave）/ 渲染段捕获请求 / present 后采样断言 / 末帧裁决
    void SmokeFxSeed();
    void SmokeFxFrame(uint64_t frame);
    void SmokeFxCapture(rhi::CommandList& cl, uint64_t frame);
    void SmokeFxSample(uint64_t frame);
    bool SmokeFxVerdict();
    /// --smoke-hidpi 两挂点（review 2026-11-02 F12；EditorAppSmoke.cpp）：稳态帧
    /// 采样（像素/逻辑尺寸 + 密度 + 字号设计值）/ 末帧裁决
    void SmokeHidpiSample(uint64_t frame);
    bool SmokeHidpiVerdict();
    /// --smoke-prefs 两挂点（M15 批⑭；EditorAppSmoke.cpp）：f5 打开首选项模态 /
    /// 末帧裁决（模态可见 + 用户缩放与字号生效）
    void SmokePrefsSample(uint64_t frame);
    bool SmokePrefsVerdict();
    /// --smoke-tilemap 族五挂点（M9 批②；EditorAppSmokeTilemap.cpp）：夹具项目播种
    /// （空目录自播种——project.lemon/程序化 PNG/.tileset/Map.scene）/ 场景打开+
    /// 质量档 Low 落场 / 帧链状态机（Edit 捕获 → Play → Play 捕获 → Stop → 复原捕获）/
    /// 渲染段捕获请求 / present 后采样断言 / 末帧裁决
    bool SeedSmokeTilemapProject();
    void SmokeTilemapSeed();
    void SmokeTilemapFrame(uint64_t frame);
    void SmokeTilemapCapture(rhi::CommandList& cl, uint64_t frame);
    void SmokeTilemapSample(uint64_t frame);
    bool SmokeTilemapVerdict();
    /// --smoke-ysort 族五挂点（M12 批②；EditorAppSmokeYsort.cpp）：夹具项目播种
    /// （空目录自播种——project.lemon/player.png/mob.png/YSort.scene）/ 场景打开 +
    /// 质量档 Low 落场 / 帧链状态机（Edit 翻转往返 → Play 同链 → 检查器勾选行注入
    /// → Undo 复原）/ 渲染段捕获请求 / present 后采样断言 / 末帧裁决
    bool SeedSmokeYsortProject();
    void SmokeYsortSeed();
    void SmokeYsortFrame(uint64_t frame);
    void SmokeYsortCapture(rhi::CommandList& cl, uint64_t frame);
    void SmokeYsortSample(uint64_t frame);
    bool SmokeYsortVerdict();
    /// --smoke-viewport（M13 批②；EditorAppSmokeViewport.cpp）：夹具项目空目录自
    /// 播种（project.lemon viewport=960×720 keep + Scenes/Smoke.scene）→ f20/f21
    /// 五项探针（Aspect 默认 Project / 画布比 / GameCam 半高 / gameUi dp / SceneView
    /// 参考半高）→ 末帧裁决（纯状态探针，无 GPU 捕获）
    bool SeedSmokeViewportProject();
    void SmokeViewportSeed();
    void SmokeViewportSample(uint64_t frame);
    bool SmokeViewportVerdict();
    /// --smoke-tile 族（M9 批④；EditorAppSmokeTile.cpp）：夹具播种（project/
    /// 3 瓦 tileset/scene）→ 场景打开 + TilePalette 新建图 + 相机落位 / 帧链
    ///（真实输入画五工具 → Undo/Redo/存读 → Edit vs Play → 碰撞翻转）/
    /// 捕获 / 采样 / 裁决
    bool SeedSmokeTileProject();
    void SmokeTileSeed();
    void SmokeTileFrame(uint64_t frame);
    void SmokeTileCapture(rhi::CommandList& cl, uint64_t frame);
    void SmokeTileSample(uint64_t frame);
    bool SmokeTileVerdict();
    Vec2 SmokeTilePoint(Vec2 world); // 世界 → ImGui 窗口点（SceneView 矩形换算）
    /// --smoke-package 两挂点（S2 批②；EditorAppSmokePackage.cpp）：面板开 +
    /// dry-run 即发（面板 OnGui 每帧 Poll）/ 末帧裁决（RESULT 行 + 状态）
    void SmokePackageSeed();
    bool SmokePackageVerdict();
    /// --bench-survivor/--bench-scene 族三挂点（批③c-6 自 Run 外迁 EditorAppBench.cpp；
    /// 挂点原位逐位不变）：帧段累计（段界戳 Run 帧局部、十参数直传——结构体化
    /// 会跨帧残留）/ 停跑证据采集（返回 playAliveAtStop 等价增量）/ 末帧裁决
    void BenchSample(uint64_t frame, std::chrono::steady_clock::time_point benchT0,
                     std::chrono::steady_clock::time_point bPump,
                     std::chrono::steady_clock::time_point bSim,
                     std::chrono::steady_clock::time_point bUi0,
                     std::chrono::steady_clock::time_point bUi1,
                     std::chrono::steady_clock::time_point bAcq,
                     std::chrono::steady_clock::time_point bScene,
                     std::chrono::steady_clock::time_point bUiDraw,
                     std::chrono::steady_clock::time_point bPresent);
    uint32_t BenchCaptureStop();
    bool BenchVerdict(uint64_t frame, uint32_t playAliveAtStop);
    /// --bench-lights 场景播种（M8 批②；EditorAppBench.cpp：64 灯 + 精灵底）
    void SeedBenchLightsScene();
    /// --bench-survivor-lit 灯场播种（M8 批④；EditorAppBench.cpp：64 灯 + 8 blob
    /// 进 Play 场景——压测 A 干跑的含光照场）
    void SeedBenchLitField();
    /// 两者共用的灯场本体（review F41：原两份逐字重复含 kBlendColors 两份——
    /// 单侧改参即基准形态静默分叉）：Global 1 + Point 63 三混合轮转 + 8 blob
    void SeedBenchLightField();
    /// --final 终验族五挂点（批③c-6 自 Run 外迁 EditorAppFinal.cpp；挂点原位
    /// 逐位不变）：向导播种 / 场景开+判据播种（守卫留原位）/ Play 中热重载播种 /
    /// fps 采样 / 末帧验收（play 往返四量以参数过桥——Run 跨族共享态）
    bool FinalSeedProject();
    bool FinalSeedScene();
    void FinalFrame(uint64_t frame);
    void FinalSample(uint64_t frame);
    bool FinalVerdict(uint32_t playAliveAtStop, double playEnterMs, double playExitMs,
                      bool playVerified, double firstFrameMs);
    /// Game/ 源码变更检测（FileWatcher 置脏后过滤 .cs，排除 obj/bin）
    bool ScriptSourceChanged();
    /// 崩溃恢复提示模态（启动检测 autosave 新于盘档 → 恢复/忽略）
    void DrawRecoveryModal();
    /// Play 中游戏相机跟随（M4.7 手测修复）：tag "Camera"（显式相机实体）>
    /// tag "Player" > 首个挂脚本实体；进 Play 首帧吸附、之后阻尼跟随；退出回默认位。
    void UpdateGameCameraFollow();

    // ---- LEMON_PLAY_DIAG=1：Play 相机手感诊断（手测第九轮）----
    /// 逐帧打印墙钟帧耗时/相机中心/跟随目标/gameRT 尺寸；f60-120 自动注入 D 键
    /// （走→停复现）。用于把"抖动"归因到 帧节奏/RT 重建/相机数学/写回时序 之一。
    bool playDiag_ = false;
    std::chrono::steady_clock::time_point playDiagPrev_{};
    Vec2 playDiagTarget_{};
    bool playDiagHasTarget_ = false;
    bool playDiagPlayingSeen_ = false;

    // ---- M4.6b（§5 日常编辑效率）----
    void CopySelection();    // §5-1：选中子树（多根）→ 内部剪贴板（树 JSON + 根位置）
    void PasteClipboard();   // §5-1：粘贴（结构完整；根 +24/+24 相对偏移；进 Undo）
    void QueueScriptRebuild(const char* reason);        // §5-5：编译排队（先画一帧"编译中…")
    void LogCompileErrors(const std::string& dotnetOutput); // §5-6：CSxxxx 红字

    enum class PickerMode { Open, Save, Import, OpenProject, WizardDir, FontFile };
    enum class ConfirmContext { Exit, SceneOp };

    EditorLaunch launchCopy_;
    EditorLaunch* launch_ = nullptr;
    EditorContext ctx_;
    EditorLogRing log_;
    PackageRunner pkgRunner_; // S2 批②：Windows 打包编排（Package 面板消费）
    FilePicker picker_;
    PickerMode pickerMode_ = PickerMode::Open;
    std::string importDestDir_; // 导入模式落点（MenuImportAsset 入参；空 = 资源面板当前目录）
    std::unique_ptr<Window> window_;
    std::unique_ptr<rhi::Device> device_;
    std::unique_ptr<ImGuiBackend> ui_;
    std::unique_ptr<class ViewportRenderer> viewport_;
    std::unique_ptr<::lemon::ui::UiSubsystem> gameUi_; // 游戏 UI 层（批③a ADR-014；null = 初始化失败降级）
    audio::AudioEngine audio_; // M6c 竖切批：设备/混音（静音降级一等公民，ADR-015 M4）
    // M7a 批③：装载/烤制/guid 表本体 = 引擎 audio::AudioMount（编辑器/lemon-game
    // 共用；音频成员序 = audio_ 先于 audioMount_（构造引用依赖））
    audio::AudioMount audioMount_{audio_};
    // M6c 批①：试听声部（Edit 态可响——EnsureClipLoaded 按需现烤现载）+ 后台烤制
    //（Rescan/开项目增量 → 工作线程；EnterPlay 只兜缺漏——消除竖切批 230ms 同步顿）
    uint64_t previewGuid_ = 0;
    uint32_t previewVoice_ = 0;
    std::thread audioBakeThread_;
    std::mutex audioBakeMtx_;
    std::condition_variable audioBakeCv_;
    std::deque<std::tuple<uint64_t, std::string, std::string, float, float>> audioBakeQueue_;
    bool audioBakeStop_ = false;
    std::atomic<int> audioBakePending_{0};
    // M7c 批①：字体后台烤制（音频 worker 同款；job = guid+源+产物+参数快照——
    // 参数在入队期抓取，meta 热改后 Rescan 的 modified 事件重新入队即重烘）
    std::thread fontBakeThread_;
    std::mutex fontBakeMtx_;
    std::condition_variable fontBakeCv_;
    struct FontBakeJob {
        uint64_t guid;
        std::string src, dst;
        assets::FontBakeParams params;
    };
    std::deque<FontBakeJob> fontBakeQueue_;
    bool fontBakeStop_ = false;
    std::atomic<int> fontBakePending_{0};
    std::unique_ptr<scripting::ScriptHost> host_; // C# 宿主（--script/项目 Game；null = 无）
    AssetGpuCache gpuAssets_;
    FileWatcher watcher_;
    FileWatcher scriptWatcher_;      // Game/ 源码（M4.5 热重载触发）
    std::vector<std::unique_ptr<IEditorPanel>> ownedPanels_;
    PanelRegistry panels_;

    // 热重载状态（§3.7）
    double hotReloadMs_ = 0.0;       // 最近一次 编译+换装+重装配 总耗时（≤2s 判定）
    int64_t lastHandledCsWrite_ = 0; // 上次已处理的 .cs 新写时间戳（去重/防抖）
    DebounceGate reloadGate_;        // 防抖门（F-15：窗内脏事件转 pending 不再吞）
    bool imguiIdConflictSeen_ = false; // 悬停扫掠命中过 ID 冲突（一次性计数）

    // 编译状态（M4.6 §5-5）：排队 → 先画一帧"编译中…" → 下帧真构建（阻塞现状不动）
    bool compileQueued_ = false;
    std::string compileQueuedReason_;
    double lastBuildMs_ = -1.0;      // 最近一次成功 编译+换装 耗时（状态栏回显）

    // 新建脚本模态（M4.6 §5-4）
    bool newScriptOpen_ = false;
    char newScriptName_[64] = {};

    // 实体剪贴板（M4.6 §5-1）：树 JSON 多根 + 各根原位置（粘贴相对偏移用）
    std::vector<std::string> entityClip_;
    std::vector<Vec2> entityClipRootPos_;

    // 向导/恢复模态状态
    char wizName_[64] = {};
    char wizParent_[512] = ".";
    bool wizOpen_ = false;
    std::string entryScene_;        // 当前项目 project.lemon 的 entryScene（相对路径；开项目时解析）
    std::string recoveryPath_;       // 非空 = 检测到可恢复快照（DrawRecoveryModal 消费）
    bool recoveryAnswered_ = false;  // 冒烟终验：已自动答复
    uint64_t wizardSpawnGuid_ = 0;   // 终验：种子资产 guid（判据场景装配用）
    // M10 批④：locale 表变更门（RefreshAnimEventRegistry 同款——guid+hash 未变 =
    // 跳过重喂；Play 中快照门在 RefreshLocaleRegistry 内）
    uint64_t localeGuid_ = 0, localeHash_ = 0;

    // 终验计量（--final）
    double finalPlayMinFps_ = 1e9;
    double finalPlayReloadMs_ = 0.0;    // Play 中换装耗时（§6 #2 双态口径）
    uint32_t finalAliveAtReload_ = 0;
    uint64_t finalReloadFrame_ = ~0ull; // 换装帧（fps 统计剔除窗口）
    bool finalPlayReloadOk_ = false, finalEditReloadOk_ = false;
    int finalStateBagTotal_ = -1;

    // 退出/未保存确认状态机
    bool playing_ = false; // 冗余显示态（真值 = ctx_.Playing()）
    bool paused_ = false;
    bool singleStep_ = false;
    // 固定步长累加器（2026-09-29 复审 2a/2b）：交互 Play 墙钟进账 → N × 1/60 出账，
    // playAcc_ = 余账、playAlpha_ = 余账/步长 → 渲染插值。自动化链（smoke*/bench*/
    // --frames/playDiag）不走此路径（每渲染帧恰一步 + alpha=1，口径逐位不变）。
    float playAcc_ = 0.0f;
    float playAlpha_ = 1.0f;
    bool gameViewFocused_ = false; // GameView 输入门控（§3.6）
    // 批③c（M7）：GameView 画布（ImGui 屏幕点）+ RT 像素 + 键盘差分态
    float gvCanvasX_ = 0, gvCanvasY_ = 0, gvCanvasW_ = 0, gvCanvasH_ = 0;
    uint32_t gvRtW_ = 0, gvRtH_ = 0;
    bool gvCanvasValid_ = false;
    bool gvCanvasHovered_ = false; // 画布悬停（面板内 IsItemHovered——浮窗遮挡为假）
    bool gvKeyWasDown_[64] = {}; // UiKey 差分（边沿转发 RmlUi；枚举值 < 64）
    bool gvUiPreview_ = false;   // M10 批①：Ui 预览卡片态（GameView 工具栏开关/冒烟
                                 // 置位；Run 渲染前推 viewport->SetUiPreviewMode）
    char smokeUiEvText_[48] = {}; // 批③c：uiev 回读快照（Play 中的 RtUi 槽——退 Play
                                  // 后 play world 即毁，终帧前捕获）
    // #27 目标缓存 + 吸附位已随 renderer::CameraFollowState 下沉引擎（M7a 批③）
    renderer::CameraFollowState gameCamFollow_;
    EditTool tool_ = EditTool::Move;
    // 网格显示与吸附解耦（手测第五轮）：旧 gridSnap_ 一flag两用——想看网格就被迫
    // 吃 8px/15°/0.25 全套吸附台阶（= "8 向拖动不丝滑"主因）。Godot/Unity 语义：
    // 网格纯视觉默认开；吸附独立开关默认关，按住 Ctrl 拖拽临时取反。
    bool gridVisible_ = true;
    bool snapEnabled_ = false;
    // Layout 下拉状态（M4.7d）
    std::string activeLayout_;    // 当前命名布局（空 = 默认，imgui.ini 直管）
    std::string pendingLayout_;   // 待应用（与 forceDefaultLayout_ 同点帧内加载）
    bool layoutSaveOpen_ = false; // 保存命名模态请求
    std::string layoutNameBuf_;
    bool exitRequested_ = false;
    bool forceExit_ = false;       // 确认模态放行退出
    bool quitConfirmOpen_ = false; // 本帧打开模态
    bool quitConfirmArmed_ = false; // 模态已打开（防重复弹）
    bool escHeld_ = false;         // ESC 边沿检测（Play 中 = Stop）
    bool assetGpuCbRegistered_ = false; // 设备重建回调只注册一次（会话内切项目防叠加）
    std::vector<std::string> recentProjects_; // 最近项目（~/.lemon/recent.json；M4.6）
    std::string curTitle_;         // 窗口标题缓存（变更才调 SDL）
    bool smokeCloseArmedEver_ = false; // --smoke-close dirty：确认框出现过
    ConfirmContext confirmContext_ = ConfirmContext::Exit;
    PendingSceneOp pendingSceneOp_ = PendingSceneOp::None; // SceneOp 确认后要做的场景操作
    std::string pendingScenePath_; // RecentScene 的目标路径（确认模态期间持有）
    int8_t tabFocusPending_ = 0; // Play 进出自动切 Game/Scene 标签页（+1/-1；BuildUI 内消费）
    bool aboutOpen_ = false;
    // 首选项（M15 批⑭）：draft 在打开时载入、保存才落盘；浏览字体走 FilePicker
    //（模态互斥：关闭首选项 → 选文件 → 返回/取消后重开，向导父目录同款先例）
    struct PrefsDraft {
        std::string fontPath; // 空 = 自动系统栈
        float uiScale = 1.0f;
        bool fontProbed = false; // 非空路径已探测
        bool fontOk = false;
        std::string fontFamily, fontStyle;
    };
    bool prefsOpen_ = false;   // 下帧打开模态（稳定栈位 OpenPopup）
    bool prefsBrowse_ = false; // 浏览字体文件请求（模态关闭后开 Picker）
    bool prefsModalSeen_ = false; // --smoke-prefs：模态至少绘制过一帧
    PrefsDraft prefsDraft_;
    bool audioMixerOpen_ = false; // Audio Mixer 工具窗开态（M6c 批③；Window 菜单）
    bool uiDocPickOpen_ = false; // UIDocument 创建模态开态（M15 批⑮ 自 HierarchyPanel 上移）
    // 新建瓦片集模态（M14 批①；命令 assets.new_tileset）
    struct NewTilesetDraft {
        bool open = false;
        std::string dir;        // 落点（项目相对目录；打开时归一，空 = "Assets"）
        char name[64] = {};     // 名称（默认跟随图集文件名；用户手改后不再跟随）
        bool nameAuto = true;
        uint64_t sheetGuid = 0; // 图集（Sprite 资产 GUID）
        int cellW = 16, cellH = 16;
        bool recognize = true;  // 识别为标准 16 瓦布局（仅 4×4 可用）
        std::string err;        // 上次创建失败原因（红字；成功即关）
    } newTileset_;
    std::string commandCtxDir_; // 命令执行上下文目录（SetCommandContextDir → CommandExecute 取走即清）
    bool orphanSweepReportOpen_ = false;          // 清扫报告窗开态（Assets 菜单动作）
    AssetDatabase::OrphanSweepResult orphanSweepResult_; // 最近一次清扫报告
    uint32_t smokeSeeded_ = 0;     // 冒烟播种实体数（退出时守恒断言）
    bool smokeSpawnScript_ = false; // 播种挂上了 SpawnerBehaviour（--script 测试装置）——
                                    // script-spawn 断言随此成立；真项目 Game 程序集无此类
                                    // 不挂不断言（svr-test 实证 2026-10-01 前恒 FAIL）
    SceneViewPanel* scenePanel_ = nullptr; // --smoke-drag 注入定位（按名取，非所有权）
    AssetBrowserPanel* assetPanel_ = nullptr; // --smoke-ui 注入定位（按名取，非所有权）
    TilePalettePanel* tilePalettePanel_ = nullptr; // --smoke-tile（按名取，非所有权）
    HierarchyPanel* hierarchyPanel_ = nullptr;     // --smoke-tile 图层 UI（按名取）
    bool noProjectCardDismissed_ = false;  // 无项目中央卡已关（会话内；卡会截走视口点击）
    bool forceDefaultLayout_ = false;      // smoke-drag：下帧 BuildUI 强制默认布局
    bool playBlockedOpen_ = false;         // Play 阻断模态已请求开（脚本未装配）

    // --smoke-light 状态（M8 批②；EditorAppSmokeLight.cpp 单 TU 消费；批③ 增蒙版
    // 灯句柄与蒙版/暗斑两断言位）
    struct SmokeLightState {
        ecs::Entity global{}, pointAdd{}, pointScr{}, spotSub{}, blob{}, mask{}; // 灯实体句柄
        std::vector<uint8_t> baseline;   // 关灯基线帧（gameRT 逐位对照源）
        uint32_t baseW = 0, baseH = 0;
        int capReq = 0;                  // 0 无；1 gameRT；2 sceneRT（帧链置位）
        bool baseOk = false;             // 基线捕获已取回
        bool onDiffOk = false;           // 开灯帧：灯下 vs 灯外像素差
        bool onVsBaseOk = false;         // 开灯帧 vs 基线帧有差（三段式在跑）
        bool maskOk = false;             // 批③：蒙版光斑 g 通道 Δ（lightRT）
        bool blobOk = false;             // 批③：blob 椭圆暗斑 Δ（lightRT）
        bool planOk = false;             // drawLights==4 + drawBlobs==1 + ambient≠白
        bool tierOk = false;             // 三档 lightRT 尺寸实测（1/4·1/2·全）
        int gizmoN = 0;                  // gizmo 圈/楔形像素计数（sceneRT）
        bool offIdenticalOk = false;     // 关灯帧与基线逐位同（关灯零成本机器证——
                                         // 批③ 起 f200 连 blob opacity 归零：零灯零
                                         // blob 才走无光照原路径）
        uint64_t capFrame = 0;           // 捕获请求所属帧（仅该帧录制——fetch 帧重录 = 取回像素晚一帧）
    } light_;

    // --smoke-fx 状态（M8 批④；EditorAppSmokeFx.cpp 单 TU 消费）
    struct SmokeFxState {
        std::vector<uint8_t> baseline;   // Low 档基线帧（gameRT 逐位对照源——关链零成本）
        std::vector<uint8_t> chained;    // 链开无波帧（冲击波位移的差分对照）
        uint32_t baseW = 0, baseH = 0;
        int capReq = 0;                  // 0 无；1 gameRT（帧链置位）
        uint64_t capFrame = 0;
        bool sawWave = false;            // Spawn 已发（状态驱动寿终判据的前置）
        bool waveProbed = false;         // 波窗口帧已捕获（只捕一次）
        bool waveDiffDone = false;       // 波差分已断言（防通用 fetch 分支误吃后续捕获）
        bool baseOk = false;             // 基线捕获已取回
        bool chainOnOk = false;          // 链开帧 vs 基线有差（bloom/色调在跑）
        bool bloomOk = false;            // 白亮块邻域加亮（bloom 光晕单调）
        bool waveOk = false;             // 波环带内差分像素计数（位移可测）
        bool waveGoneOk = false;         // 波寿终（ActiveWaves 归零）
        bool chainPassOk = false;        // LastFrameInfo.chainPasses==5（全链五离屏块）
        bool offIdenticalOk = false;     // 关链帧与基线逐位同（关 FX 零成本机器证）
    } fx_;

    // --smoke-tilemap 状态（M9 批②；M12 批④ 三层叠放+流场门控；单 TU 消费）
    struct SmokeTilemapState {
        std::vector<uint8_t> editPx;     // Edit 装载态 gameRT 基线（逐位对照源）
        uint32_t editW = 0, editH = 0;
        int capReq = 0;                  // 0 无；1 gameRT（帧链置位）
        uint64_t capFrame = 0;           // 捕获请求所属帧（仅该帧录制——fetch 帧重录 = 晚一帧）
        bool seedOk = false;             // 夹具装载 + 四层 resolved + 合并 walkable
        bool editOk = false;             // 基线捕获已取回
        bool playSameOk = false;         // Play 帧与 Edit 基线逐位同（同一提取路径）
        bool groundOk = false;           // 地格像素 ≈ 绿（(2,2) 仅 Ground）
        bool decorOk = false;            // 装饰格像素 ≈ 蓝（(3,3) Ground + Decor）
        bool topOk = false;              // 顶层格像素 ≈ 橙（(4,4) Ground + Decor + Top）
        bool wallOk = false;             // 墙格像素 ≈ 白
        bool markerOk = false;           // 标记像素 ≈ 红（地形垫底 + 实体在上层）
        bool layerOk = false;            // Play 态四层 + 合并可走性（D5）
        bool navFlowOk = false;          // Play 态流场首建 + follower 采样 + 合并面入流
        bool decorEpochStable = false;   // 改非碰撞层：RecomputeWalkableAt=false 且 epoch 不变
        bool decorNoRebuildOk = false;   // 跨过摊销窗后 nav.rebuilds 不变（改非碰撞层）
        bool collisionEpochBumped = false; // 改碰撞层：RecomputeWalkableAt=true 且 epoch bump
        bool collisionRebuildOk = false;   // 下一窗重建 + nav.walkable 同步转 0
        uint32_t navBaseRebuilds = 0;    // Play 首建后的重建计数（门控基准）
        bool backSameOk = false;         // ExitPlay 复原帧与基线逐位同（恢复链重解析）
        // M14 批②a：地形层（ADR-029 D6）——派生四期望 + 平面数 + 采集前预算收敛
        bool terrainBudgetEdit = false;  // f60 采集前 LastTilemapChunkRebuilds==0（编辑态）
        bool terrainDerived = false;     // 四期望值 + resolved + TerrainPlaneCount==1 + 预算
        bool terrainPixels = false;      // P1–P4 地形探针（半格偏移判别）
        // M14 批②b：阻挡层（ADR-029 D11）——手绘位 → 合并 walkable → 流场快照
        bool blockedHandWalk = false;    // 编辑态手绘位存活 ∧ WalkableAt(20,18)==false
        bool blockedPlayMerge = false;   // Play 态同判 ∧ nav.walkable 同格 == 0（首建后）
    } tilemap_;

    // --smoke-ysort 状态（M12 批②；EditorAppSmokeYsort.cpp 单 TU 消费）
    struct SmokeYsortState {
        std::vector<uint8_t> basePx;     // 首帧 gameRT（逐位对照源：往返 / Play / Undo 复原）
        uint32_t w = 0, h = 0;
        int capReq = 0;                  // 0 无；1 gameRT（帧链置位）
        uint64_t capFrame = 0;           // 捕获请求所属帧（仅该帧录制——fetch 帧重录 = 晚一帧）
        int capKind = 0;                 // 本次捕获的段号（采样分发：1 首帧 2 翻转 3 往返
                                         // 4 Play 5 Play 翻转 6 勾选后 7 Undo 后）
        bool seedOk = false;             // 夹具装载 + 四组实体按 tag 就位
        bool baseOk = false;             // 首帧捕获已取回
        bool manualOk = false;           // 默认不勾：手填 order 决定前后（与 Y 无关）
        bool flipOk = false;             // Edit 态：前后关系随 Y 翻转
        bool backSameOk = false;         // 翻回后与首帧逐位同
        bool playSameOk = false;         // Play 首帧与 Edit 首帧逐位同（同 Y 密集场并列同序）
        bool playFlipOk = false;         // Play 态翻转成立
        bool checkOk = false;            // 勾选行注入：flags bit3 置位 + 前后翻转
        bool grayOk = false;             // 勾选后「图层顺序」行走灰显路径
        bool undoOk = false;             // Undo 复原：flags 回 4 + 帧与首帧逐位同
        bool crowdOk = false;            // 同 Y 密集场确实在画（像素 ≠ 背景——逐位同才有意义）
        std::string shotDir;             // LEMON_SMOKE_YSORT_SHOT_DIR（空 = 不截帧）
        ecs::Entity pairPlayer{};        // G5 对：Player / Mob（两图集页，档内已勾选）
        ecs::Entity pairMob{};
        ecs::Entity manualMob{};         // 勾选行对：档内未勾，手填 order Mob 5 > Player 1
        ecs::Entity manualPlayer{};
        int injectStep = 0;              // 勾选行注入步进（0 未起 / 1 选中展开 / 2 移动 /
                                         // 3 按下 / 4 抬起 / -1 失败）
        Vec2 injectPt{0, 0};             // 复选框矩形中心（testhooks 登记）
    } ysort_;

    // --smoke-viewport 状态（M13 批②；EditorAppSmokeViewport.cpp 单 TU 消费）
    struct SmokeViewportState {
        bool seedOk = false;          // 夹具装载 + viewport 解析入 ctx（960×720）
        bool aspectDefaultOk = false; // 有配置 → GameView Aspect 默认选 Project
        bool canvasRatioOk = false;   // 画布比 ≈ 设计比（960/720）
        bool gameCamOk = false;       // GameCam 半高 = 设计高/2/zoom（seed zoom=2 → 180）
        bool dpOk = false;            // gameUi dp 参考高 = 设计高（= 720）
        bool sceneRefOk = false;      // SceneView 参考半高 = 设计高/2/zoom（→ 180）
        float canvasAspect = 0.0f;    // 实测画布比（裁决行读数）
        float camHalf = 0.0f;         // 实测 GameCam 半高
        float sceneHalf = 0.0f;       // 实测 SceneCam 半高
        uint32_t dp = 0;              // 实测 dp 参考高
    } viewportSmoke_;

    // --smoke-tile 状态（M9 批④；EditorAppSmokeTile.cpp 单 TU 消费）
    struct SmokeTileState {
        std::vector<uint8_t> editPx;     // Edit 基线 gameRT（逐位对照源）
        uint32_t editW = 0, editH = 0;
        int capReq = 0;                  // 0 无；1 gameRT
        uint64_t capFrame = 0;
        bool seedOk = false;             // 夹具 + 新建 tilemap + 空瓦就位
        bool brushOk = false;            // 笔刷拖线图样
        bool rectOk = false;             // 矩形闭区间图样
        bool pickOk = false;             // 取色选中墙瓦
        bool floodOk = false;            // 洪水 4 邻域图样
        bool eraseOk = false;            // 擦除空瓦 + 邻格保留
        bool undoOk = false;             // Undo 后场景串逐字节同
        bool redoOk = false;             // Redo 后场景串逐字节同
        bool saveReopenOk = false;       // 存→重开场景串逐字节同
        bool editOk = false;             // 基线捕获已取回
        bool groundOk = false;           // 地面像素
        bool wallOk = false;             // 墙像素（洪水白区）
        bool playSameOk = false;         // Play gameRT 与 Edit 逐位同
        bool backSameOk = false;         // ExitPlay 复原逐位同
        bool solidOk = false;            // tileset.solid 翻转 → walkable 翻转
        bool addOk = false;              // 添加瓦片：append 落盘 + 选中切换（M9 S2）
        bool groupOk = false;            // 组编辑回写 → tileGroups 快照同步（M9 S2）
        bool spriteOk = false;           // 换贴图 → tileSpriteIds 与 ground 同槽（M9 S2）
        bool newSolidOk = false;         // 新瓦 solid 翻转同步（M9 S2）
        // M12 批⑤a/b：图层 UI 十项
        bool groupShownOk = false;       // 有图 → 层级「瓦片地图」组可见
        bool noMapHiddenOk = false;      // 无图 → 组隐藏
        bool createLayerOk = false;      // 建层（线下顶、哨兵、选中）
        bool activeBrushOk = false;      // 笔刷落活动层（首层不变）
        bool pickCrossOk = false;        // 跨层取色并切命中层
        bool dragCrossOk = false;        // 拖序跨分隔线（真实输入注入）
        bool duplicateOk = false;        // 复制层（新 id/唯一名/tiles 拷贝）
        bool deleteLayerOk = false;      // 删除层 + 活动层回落
        bool lockBlockOk = false;        // 锁定挡笔刷 + 黄字门控态
        bool outOfDomainOk = false;      // 改 tileset 越界回落未画
        bool playReadonlyOk = false;     // Play 中改名/删除/拖序禁用
        bool eyeDiscardOk = false;       // Play 中切眼睛随 Stop 丢弃
        uint32_t groundLayerId = 0, decorLayerId = 0, dupLayerId = 0;
        uint32_t lockCellBefore = 0;     // 锁定挡笔刷前的格值
        std::string jsonBeforeErase, jsonAfterErase, jsonAfterSave;
        // M14 批①：整图瓦片集扩段（图集创建 / 调色板列数 / 选格 / 切片解析 / 识别 / 瓦片集 Undo·Redo）
        bool sheetCreateOk = false, paletteColsOk = false, pickCellOk = false;
        bool sheetResolveOk = false, recognizeOk = false, tilesetUndoOk = false, tilesetRedoOk = false;
        uint64_t sheetTilesetGuid = 0;
        std::string sheetTextBefore, sheetTextAfter;
    } tile_;
};

} // namespace lemon::editor
