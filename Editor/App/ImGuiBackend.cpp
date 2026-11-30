// Lemon 编辑器 — ImGui 后端胶水实现。
// 本文件是 Editor/ 内唯一含 Vulkan 头的 TU（见 ImGuiBackend.h 纪律注释）：
// 只做 Vulkan 句柄的取得与传递，不创建/销毁任何引擎资源。
#include "App/ImGuiBackend.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <vector>

#include "App/EditorSettings.h" // M15 批⑭：启动读 appearance（字体族 + 全局缩放）
#include "App/FontStack.h"

#include <SDL3/SDL.h>
#include <vulkan/vulkan.h>

#include "imgui.h"
#include "backends/imgui_impl_sdl3.h"
#include "backends/imgui_impl_vulkan.h"

#include "Core/Log.h"
#include "Tooling/Theme.h"
#include "Platform/Window.h"
#include "Renderer/RHI.h"

#include <unordered_set>

namespace lemon::editor {

// ------------------------------------------------------------- 字体来源 ----
// M15 批③ / ADR-030 K2：系统字体栈，不内嵌字体（M4 规划 §2.3 的 OFL 子集条已关闭）。
//   macOS = PingFang SC（中文主源）+ SFNS.ttf（拉丁 / 数字，merge 并入；
//           主源用 GlyphExcludeRanges 让出 Basic Latin + Latin-1，见 imgui 1.92 合并机制）
//   Windows = 微软雅黑；Linux 维持原有候选表。
// 字号按行高换算：ImGui 1.92 的 FontSize = 行高，字面 N px 需 size = N × factor；
// factor 由 FontStack 运行时实测（与 imgui_draw.cpp 的 stbtt 后端同源）。
// stb_truetype 不支持 CFF —— FontStack 预检失败即换下一候选。
static const char* kCjkFallbackCandidates[] = {
#if defined(__APPLE__)
    "/System/Library/Fonts/STHeiti Light.ttc",   // 华文黑体（TrueType，Apple 系统）
    "/System/Library/Fonts/STHeiti Medium.ttc",
    "/System/Library/Fonts/Supplemental/Songti.ttc",
    "/System/Library/Fonts/Supplemental/Arial Unicode.ttf",
#elif defined(_WIN32)
    "C:\\Windows\\Fonts\\msyh.ttc",              // 微软雅黑（TrueType）
    "C:\\Windows\\Fonts\\simhei.ttf",
#else
    "/usr/share/fonts/truetype/wqy/wqy-microhei.ttc",
    "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc", // 可能 CFF，预检失败自动跳过
#endif
};

#if defined(__APPLE__)
// PingFang 不在 /System/Library/Fonts/，而在按需资产的哈希目录：
// com_apple_MobileAsset_Font7/<sha>.asset/AssetData/PingFang.ttc（枚举 + 排序保证确定性）。
static bool FindPingFangPath(std::string& out) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path base("/System/Library/AssetsV2/com_apple_MobileAsset_Font7");
    std::vector<fs::path> dirs;
    for (fs::directory_iterator it(base, ec), end; !ec && it != end; it.increment(ec))
        dirs.push_back(it->path());
    std::sort(dirs.begin(), dirs.end());
    for (const fs::path& d : dirs) {
        const fs::path p = d / "AssetData" / "PingFang.ttc";
        std::error_code fec;
        if (fs::is_regular_file(p, fec)) {
            out = p.string();
            return true;
        }
    }
    return false;
}
#endif

// M15 批⑭：用户指定字体优先（face 0；TTC 不做族名选择，v1 简化）；失败回自动链。
// 返回 true = 已装载（preferred 或自动）；失败原因只记日志，不阻断启动。
static bool LoadPrimaryFont(const std::string& preferredPath, fontstack::Face& face,
                            bool& preferredUsed) {
    preferredUsed = false;
    if (!preferredPath.empty()) {
        if (fontstack::LoadFace(preferredPath, {}, {}, /*face0Fallback=*/true, face)) {
            preferredUsed = true; // 用户字体自带拉丁字形：不再 merge 系统拉丁
            LEMON_LOG("editor font: 使用首选项字体 %s face=0", preferredPath.c_str());
            return true;
        }
        LEMON_WARN("editor font: 首选项字体不可用（读取/解析失败），回退自动字体栈：%s",
                   preferredPath.c_str());
    }
#if defined(__APPLE__)
    std::string pingFang;
    // SC Regular 之外不取（误取 HK / TC face 不如直接换下一候选）
    if (FindPingFangPath(pingFang) &&
        fontstack::LoadFace(pingFang, "PingFang SC", "Regular", /*face0Fallback=*/false, face))
        return true;
#endif
#if defined(_WIN32)
    if (fontstack::LoadFace("C:\\Windows\\Fonts\\msyh.ttc", "Microsoft YaHei", "Regular",
                            /*face0Fallback=*/true, face))
        return true;
#endif
    for (const char* path : kCjkFallbackCandidates) {
        if (fontstack::LoadFace(path, {}, {}, /*face0Fallback=*/true, face)) return true;
    }
    return false;
}

static bool LoadLatinFont(fontstack::Face& face) {
#if defined(__APPLE__)
    return fontstack::LoadFace("/System/Library/Fonts/SFNS.ttf", {}, {}, true, face);
#else
    (void)face;
    return false;
#endif
}

// F32：VkFormat 单源映射经 rhi::VulkanFormatValue（原本地复制件删除——M8 实付
// 过三处同步成本）；Undefined 防御见 InitVulkanBackend（漏补 = 静默坏格式进管线）

// 批③c（M7）：SDL 事件旁听 tap（主线程约定——Window::PollEvents 与主循环同线）
static std::function<void(const void*)> s_eventTap;
void ImGuiBackend::SetSdlEventTap(std::function<void(const void*)> tap) { s_eventTap = std::move(tap); }

// 滚轮整格累积（2026-10-14 A+B 缩放改造）：EventThunk 收 SDL wheel.integer_y
// （SDL 3.2.12+ 侧残差量化，逐事件 0/±1/±2 格），BeginFrame 发布后清零
static int s_wheelTicks = 0;

struct ImGuiBackend::Impl {
    Window* window = nullptr;
    rhi::Device* device = nullptr;
    fontstack::Face primaryFont; // 中文主源（ImGui 首个非 merge 源；字节由本 Impl 持有）
    fontstack::Face latinFont;   // 拉丁 / 数字 merge 源（macOS = SFNS；可缺省）
    bool cjkLoaded = false;
    float scale = 1.0f;    // 显示密度记账（DPI，1.92 自动栅格）
    float uiScale = 1.0f;  // 用户全局缩放（M15 批⑭：1.0/1.25/1.5/2.0）
    std::string iniFilename;      // io.IniFilename 指向本串，须长寿

    // 设备丢失恢复链（review 2026-10-02 #24）：pre-destroy 窗口内 Shutdown（释放
    // 后端自有 descriptor pool/管线/字体纹理——设备已丢失但句柄未销毁，规范允许），
    // 重建回调内重新 Init（拿新句柄）。此前两头都不挂 → 重建后全在死句柄上跑
    rhi::Device::RecreateCallbackId preDestroyCb = 0;
    rhi::Device::RecreateCallbackId recreateCb = 0;
    bool vulkanInited = false;
    int frameWheelTicks_ = 0; // 本帧滚轮整格数（发布点 = BeginFrame，见 s_wheelTicks 注）
    ScrollWheelFrame frameWheel_{}; // 本帧精密滚动像素量（NSEvent 旁听，同拍发布）
    // 经 RegisterViewportTexture 发出的描述符集记账：1.92.9b 的 AddTexture/RemoveTexture
    // 是无注册表的旧式 API——RemoveTexture 盲目 vkFreeDescriptorSets(当前池)。设备
    // 重建后旧调用方手里的旧代集若直接释放 = 外来集 UB，须跳过（集已随旧池销毁）
    std::unordered_set<void*> liveViewportSets;

    void SetupStyle(float scale) {
        // M4.7a：主题单点（Tooling/Theme——Unity 深色系；本函数不再自写色值）
        theme::ApplyTheme(scale);
    }

    // ImGui_ImplVulkan_Init 与其 InitInfo 组装（Init 与设备重建回调共用）
    bool InitVulkanBackend() {
        rhi::VulkanInteropHandles vi = device->GetVulkanInterop();
        ImGui_ImplVulkan_InitInfo info{};
        info.ApiVersion = vi.apiVersion;
        info.Instance = (VkInstance)vi.instance;
        info.PhysicalDevice = (VkPhysicalDevice)vi.physicalDevice;
        info.Device = (VkDevice)vi.device;
        info.QueueFamily = vi.queueFamily;
        info.Queue = (VkQueue)vi.queue;
        info.DescriptorPoolSize = 512; // 后端自建池（FREE_DESCRIPTOR_SET 位由后端置位）。
        // T3d 64→256（资产缩略图逐张 AddTexture，svr-test 111 帧图曾 OUT_OF_POOL）→
        // T3-UX4 256→512：FilePicker 缩略图网格叠加（128 LRU + 资产页 + 视口句柄；
        // 描述符集轻量，宽给防 OUT_OF_POOL；与 kMaxTextureSlots 同批口径）
        info.MinImageCount = vi.swapchainImageCount;
        info.ImageCount = vi.swapchainImageCount;
        info.UseDynamicRendering = true; // 引擎动态渲染（无 renderPass 对象），RHI.cpp 同款约定
        info.MinAllocationSize = 1024 * 1024;
        info.CheckVkResultFn = [](VkResult err) {
            if (err != VK_SUCCESS)
                LEMON_WARN("imgui-vulkan: VkResult %d", (int)err);
        };
        const VkFormat colorFmt = (VkFormat)rhi::VulkanFormatValue(device->SwapchainFormat());
        if (colorFmt == VK_FORMAT_UNDEFINED) { // F32：消费侧防御（漏补映射 = 坏格式管线）
            LEMON_WARN("imgui-vulkan: swapchain format unmapped (%d), backend not inited",
                       (int)device->SwapchainFormat());
            return false;
        }
        VkPipelineRenderingCreateInfo prci{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
        prci.colorAttachmentCount = 1;
        prci.pColorAttachmentFormats = &colorFmt;
        info.PipelineInfoMain.PipelineRenderingCreateInfo = prci;
        info.PipelineInfoForViewports.PipelineRenderingCreateInfo = prci; // 多视口未启用，仅占位

        if (!ImGui_ImplVulkan_Init(&info)) {
            LEMON_WARN("ImGui_ImplVulkan_Init failed");
            return false;
        }
        vulkanInited = true;
        return true;
    }

    void ShutdownVulkanBackend() {
        if (!vulkanInited) return;
        vulkanInited = false;
        liveViewportSets.clear(); // 全部旧代集随后端 descriptor pool 一并销毁
        ImGui_ImplVulkan_Shutdown();
    }

    void RebuildFonts() {
        ImGuiIO& io = ImGui::GetIO();
        io.Fonts->Clear();

        // 拉丁 / 数字交给系统 UI 字体：主源排除这两段（ImGui 1.92 的合并重叠机制），
        // 其余（CJK 标点 / 中文 / 省略号）留在 PingFang 主源。
        static const ImWchar kLatinRanges[] = {0x0020, 0x00FF, 0};
        static const ImWchar kLatinExclude[] = {0x0020, 0x007E, 0x00A0, 0x00FF, 0};

        if (primaryFont.Valid()) {
            // 设计字面 16 / 13 → 行高（1.92 FontSize，只收整数）：size = 字面 × factor
            // × 用户全局缩放（M15 批⑭；行高与控件高同源派生）
            const float scale = uiScale > 0.0f ? uiScale : 1.0f;
            const float primaryPx =
                std::round(theme::kFontPrimaryEm * primaryFont.lineFactor * scale);
            const float secondaryPx =
                std::round(theme::kFontSecondaryEm * primaryFont.lineFactor * scale);
            ImFontConfig cfg;
            cfg.FontDataOwnedByAtlas = false; // 字节由本 Impl 持有，防双释放
            cfg.FontNo = (ImU32)primaryFont.index;
            cfg.GlyphExcludeRanges = latinFont.Valid() ? kLatinExclude : nullptr;
            // 显示密度由 1.92 核心自动栅格（NewFrame 按 FramebufferScale 置
            // FontRasterizerDensity，见 ApplyScale 批⑧ 注）；含 2500 常用简体（05 §10）
            io.Fonts->AddFontFromMemoryTTF(primaryFont.data.data(),
                                           (int)primaryFont.data.size(), primaryPx, &cfg,
                                           io.Fonts->GetGlyphRangesChineseSimplifiedCommon());
            LEMON_LOG("editor font: %s face=%d (%s %s, factor=%.3f) size=%.0f/%.0f scale=%.2f",
                      primaryFont.path.c_str(), primaryFont.index, primaryFont.family.c_str(),
                      primaryFont.style.c_str(), primaryFont.lineFactor, primaryPx, secondaryPx,
                      scale);
            if (latinFont.Valid()) {
                // merge 源按 SizePixels / ref_size 归一到主源：两源任意动态字号下字面一致
                const float mergePx = primaryPx * latinFont.lineFactor / primaryFont.lineFactor;
                ImFontConfig merge;
                merge.FontDataOwnedByAtlas = false;
                merge.FontNo = (ImU32)latinFont.index;
                merge.MergeMode = true;
                io.Fonts->AddFontFromMemoryTTF(latinFont.data.data(),
                                               (int)latinFont.data.size(), mergePx, &merge,
                                               kLatinRanges);
                LEMON_LOG("editor font latin: %s face=%d (%s %s, factor=%.3f) merge=%.2f",
                          latinFont.path.c_str(), latinFont.index, latinFont.family.c_str(),
                          latinFont.style.c_str(), latinFont.lineFactor, mergePx);
            }
            theme::SetFontMetrics(primaryPx, secondaryPx);
            cjkLoaded = true;
        } else {
            io.Fonts->AddFontDefault(); // 回退：中文将显示为 '?'
            // ProggyClean 13px：次级按 13/16 比例取整；同样受用户全局缩放
            const float scale = uiScale > 0.0f ? uiScale : 1.0f;
            theme::SetFontMetrics(13.0f * scale, 11.0f * scale);
            cjkLoaded = false;
        }
        // 1.92 纹理后端（RendererHasTextures）：不手工 Build，后端按需烘焙上传
    }

    void ApplyScale(float newScale) {
        scale = newScale;
        // 批⑧ 追修（2026-10-14 用户实报：界面整体放大操作空间减半）：1.92 自动
        // 密度接管——核心按 viewport FramebufferScale（= io.DisplayFramebufferScale，
        // SDL3 后端每帧喂 = SDL_GetWindowDisplayScale）自动置 FontRasterizerDensity
        //（NewFrame 的 RendererHasTextures 路径，Vulkan 后端在列）：设计字号物理
        // 大小不变、按密度点对点栅格化。#25 的 ScaleAllSizes + pointSize×density 是
        // 1.91 时代手工方案，1.92 下与自动机制叠加 = 界面双重放大。本函数只保留
        // scale 记账（DisplayScale() 消费方 = 视口 RT 尺寸 ×dpi 等）；style/字体按
        // 用户全局缩放（M15 批⑭）铺，密度不进乘；顺带消解密度 2→1 时 ScaleAllSizes
        // 不回缩的既有 quirk。
        // 顺序：先重建字体（写 theme 运行时行高度量）→ 再铺样式（FramePadding 由行高推导）
        RebuildFonts();
        SetupStyle(uiScale);
    }

    static void EventThunk(const void* sdlEvent, void* userData) {
        (void)userData;
        const SDL_Event* ev = (const SDL_Event*)sdlEvent;
        if (ev->type == SDL_EVENT_MOUSE_WHEEL) s_wheelTicks += ev->wheel.integer_y;
        ImGui_ImplSDL3_ProcessEvent(ev);
        // 批③c（M7）：旁听 tap（后喂——ImGui 先吃；TEXT_INPUT/TEXT_EDITING → 游戏 UI）
        if (s_eventTap) s_eventTap(sdlEvent);
    }
};

ImGuiBackend::ImGuiBackend() : m(std::make_unique<Impl>()) {}
ImGuiBackend::~ImGuiBackend() { Shutdown(); }

bool ImGuiBackend::Init(Window& window, rhi::Device& device, const char* iniDir,
                        bool persistLayout) {
    m->window = &window;
    m->device = &device;

    // 布局持久化目录（.lemon/editor/imgui.ini；M4.0 起，布局持久化 = M4.md §1.1）
    std::error_code ec;
    std::filesystem::create_directories(iniDir, ec);
    m->iniFilename = std::string(iniDir) + "/imgui.ini";

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable; // 单窗口 docking（决议 #7）
    // 注入/冒烟模式不持久化布局（M4.8-c）：ini 读写会把注入帧的瞬时窗口态带进
    // 后续会话（cwd 共享 .lemon/editor/imgui.ini 曾致 smoke-drag 间歇失败）
    io.IniFilename = persistLayout ? m->iniFilename.c_str() : nullptr;

    // M15 批⑭：外观偏好（字体族 + 全局缩放）在字体装配前就位；v1 仅启动生效
    const EditorSettings settings = LoadEditorSettings();
    m->uiScale = settings.appearance.uiScale;
    theme::SetUiScale(m->uiScale);

    // 系统字体栈（ADR-030 K2）：中文主源 + 可选拉丁 merge 源（加载结果冒烟断言）
    // 首选项字体优先；失败 → 自动栈（LoadPrimaryFont 内记 WARN）。用户字体自带
    // 拉丁字形 → 不 merge SFNS（所选字体对拉丁同样生效）。
    bool preferredUsed = false;
    if (!LoadPrimaryFont(settings.appearance.fontPath, m->primaryFont, preferredUsed))
        m->primaryFont = fontstack::Face{};
    if (m->primaryFont.Valid() && !preferredUsed) LoadLatinFont(m->latinFont);
    if (!m->primaryFont.Valid())
        LEMON_WARN("未找到可用 CJK 系统字体（中文将无法渲染；ADR-030 K2 已关闭内嵌字体）");

    m->ApplyScale(1.0f); // 首帧 BeginFrame 内按实际像素密度校正

    if (!ImGui_ImplSDL3_InitForVulkan((SDL_Window*)window.NativeHandle())) {
        LEMON_WARN("ImGui_ImplSDL3_InitForVulkan failed");
        return false;
    }
    window.SetEventObserver(&Impl::EventThunk, nullptr);
    ScrollWheelTapInstall(); // 进程内 NSEvent 滚轮旁听（主线程；macOS 以外空实现）

    if (!m->InitVulkanBackend()) return false;

    // 设备丢失恢复链（review 2026-10-02 #24）：本后端是全编辑器唯一持有原生
    // VkDevice 对象却不注册任何重建回调的持有者——丢失重建后 ImGui_ImplVulkan
    // 内部 descriptor pool/字体纹理/管线全绑旧死句柄。注册序：本 Init 先于
    // viewport_/gameUi_ 等 → 重建回调最先执行，后续持有者重注册视口纹理时
    // 后端已就绪
    Impl* impl = m.get();
    m->preDestroyCb = device.AddPreDestroyCallback("imgui-backend-predestroy", [impl](rhi::Device&) {
        impl->ShutdownVulkanBackend();
    });
    m->recreateCb = device.AddRecreateCallback("imgui-backend", [impl](rhi::Device&) {
        if (!impl->InitVulkanBackend())
            LEMON_ERROR("imgui-backend: 设备重建后 ImGui_ImplVulkan_Init 失败——"
                        "后续帧 UI 渲染将不可用");
    });
    return true;
}

void ImGuiBackend::Shutdown() {
    if (!ImGui::GetCurrentContext()) return;
    ScrollWheelTapRemove();
    if (m->device) { // 反注册先于 ShutdownVulkanBackend（回调捕获的是 Impl*，须防悬垂）
        m->device->RemovePreDestroyCallback(m->preDestroyCb);
        m->device->RemoveRecreateCallback(m->recreateCb);
    }
    m->ShutdownVulkanBackend();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    if (m->window) m->window->SetEventObserver(nullptr, nullptr);
    m->window = nullptr;
}

void ImGuiBackend::BeginFrame(Window& window) {
    // DPI 自检：像素密度变化（跨屏拖动）→ style + 字体重建
    float density = SDL_GetWindowPixelDensity((SDL_Window*)window.NativeHandle());
    if (density <= 0.0f) density = 1.0f;
    if (density != m->scale) m->ApplyScale(density);

    ImGui_ImplSDL3_NewFrame();
    // 精密滚动像素量定格：NSEvent 在本帧事件泵（Window::PollEvents / 上行排水）内已
    // 经旁听入账，此处取走——与下方滚轮整格发布同拍
    m->frameWheel_ = ScrollWheelTapTakeFrame();
    // 滚轮整格发布：事件泵在 NewFrame 排水侧已完成本帧累积（EventThunk），此处定格；
    // 冒烟注入在其后同路叠加（与 io.MouseWheel 注入同时序）
    m->frameWheelTicks_ = s_wheelTicks;
    s_wheelTicks = 0;
    if (mouseOverrideSet_) { // 冒烟扫掠：轮询后、排水前注入（顺序靠后生效）
        mouseOverrideSet_ = false;
        ImGuiIO& io = ImGui::GetIO();
        io.AddMousePosEvent(mouseOverrideX_, mouseOverrideY_);
        if (mouseBtnSet_) { // --smoke-drag：左键态跟随位置注入
            mouseBtnSet_ = false;
            io.AddMouseButtonEvent(ImGuiMouseButton_Left, mouseBtnLeft_);
        }
        if (rightBtnSet_) { // --smoke-assets：右键态跟随位置注入（右键菜单）
            rightBtnSet_ = false;
            io.AddMouseButtonEvent(ImGuiMouseButton_Right, rightBtn_);
        }
        if (wheelSet_) { // --smoke-drag：滚轮格数注入
            wheelSet_ = false;
            io.AddMouseWheelEvent(0.0f, mouseWheel_);
            m->frameWheelTicks_ += (int)mouseWheel_;
        }
    }
    if (chordSet_) { // --smoke-drag/ui：本帧 (mods+)key down，下一帧 key(+mods) up
        chordSet_ = false;
        ImGuiIO& io = ImGui::GetIO();
        // macOS：ConfigMacOSXBehaviors（默认开）在事件层交换 Ctrl↔Super——真键盘
        // Cmd 进来被换成 Ctrl；注入侧同理必须发 Super 才能点亮 KeyCtrl，
        // 否则 IsKeyChordPressed(Ctrl|X) 的 KeyMods 精确比对永假（组合键全失效）
        int mods = chordMods_;
#ifdef __APPLE__
        if (mods & (int)ImGuiMod_Ctrl) {
            mods &= ~(int)ImGuiMod_Ctrl;
            mods |= (int)ImGuiMod_Super;
        }
#endif
        if (mods) io.AddKeyEvent((ImGuiKey)mods, true);
        io.AddKeyEvent((ImGuiKey)chordKey_, true);
        chordUpPending_ = true;
    } else if (chordUpPending_) {
        chordUpPending_ = false;
        ImGuiIO& io = ImGui::GetIO();
        io.AddKeyEvent((ImGuiKey)chordKey_, false);
#ifdef __APPLE__
        if (chordMods_ & (int)ImGuiMod_Ctrl) {
            io.AddKeyEvent(ImGuiMod_Super, false);
        } else
#endif
        if (chordMods_) io.AddKeyEvent((ImGuiKey)chordMods_, false);
    }
    if (textSet_) { // --smoke-ui：文本上屏（InputText 活动时逐字符进）
        textSet_ = false;
        if (textIn_) ImGui::GetIO().AddInputCharactersUTF8(textIn_);
        textIn_ = nullptr;
    }
    if (m->vulkanInited) { // 重建回调 Init 失败的降级态：跳过后端 NewFrame 防断言中止
        ImGui_ImplVulkan_NewFrame();
    }
    ImGui::NewFrame();
}

void ImGuiBackend::Render(rhi::CommandList& cl) {
    ImGui::Render();
    if (!m->vulkanInited) return; // 降级态：draw data 已构建，跳过 Vulkan 录制
    ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(),
                                    (VkCommandBuffer)cl.NativeCommandBuffer());
}

void ImGuiBackend::SkipFrame() { ImGui::EndFrame(); }

float ImGuiBackend::DisplayScale() const { return m->scale; }
bool ImGuiBackend::CjkFontLoaded() const { return m->cjkLoaded; }
int ImGuiBackend::WheelTicks() const { return m->frameWheelTicks_; }
ScrollWheelFrame ImGuiBackend::WheelFrame() const { return m->frameWheel_; }

void* ImGuiBackend::RegisterViewportTexture(uint32_t rhiTextureId) {
    void* view = m->device->GetVulkanTextureViewInterop(rhi::Texture{rhiTextureId});
    if (!view) return nullptr;
    // 描述符集句柄 = ImTextureID（1.92 Vulkan 后端纹理通道；SHADER_READ 布局与
    // EndPass 的离屏转换一致）
    void* set = (void*)ImGui_ImplVulkan_AddTexture((VkImageView)view,
                                                   VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    if (set) m->liveViewportSets.insert(set);
    return set;
}

void ImGuiBackend::UnregisterViewportTexture(void* imguiTexId) {
    if (!imguiTexId) return;
    // 只释放本代登记的集（review 2026-10-02 #24）：设备重建后调用方手里的旧代
    // 集已随旧池销毁——1.92 RemoveTexture 无注册表、盲目对当前池 vkFree，
    // 外来集 = UB，必须跳过
    if (m->liveViewportSets.erase(imguiTexId) == 0) return;
    ImGui_ImplVulkan_RemoveTexture((VkDescriptorSet)imguiTexId);
}

} // namespace lemon::editor
