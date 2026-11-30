// Lemon 编辑器 — ImGui 后端胶水（M4.md §3.1/§3.2）
// 职责：ImGui context 生命周期、SDL3 事件桥接、Vulkan 后端初始化（经 RHI interop
// 豁免口）、DPI 缩放（1.92 密度自动栅格 + 设计字号）、系统字体栈加载
// （M15 批③ / ADR-030 K2：PingFang SC + 系统 UI 拉丁 / 微软雅黑，字号按行高换算）。
// M15 批⑭：启动读 editor-settings.json 的 appearance（用户字体族 + 全局缩放
// 1.0/1.25/1.5/2.0），字体度量与 style 同乘；v1 仅启动生效。
//
// 纪律（本目录唯一例外 TU）：
//   * ImGuiBackend.cpp 是 Editor/ 内唯一允许包含 Vulkan 头的编译单元（后端 glue，
//     纯粘合零引擎逻辑）；对应引擎侧豁免口 = rhi::VulkanInteropHandles /
//     rhi::CommandList::NativeCommandBuffer（07 例外登记，2026-09-19）。
//   * lemon-engine 不出现任何 ImGui 引用（tests/imgui_isolation.cmake 编译期断言）。
#pragma once

#include <functional>
#include <memory>
#include <string>

#include "App/ScrollWheelTap.h"

namespace lemon {
class Window;
namespace rhi {
class Device;
class CommandList;
}
}

namespace lemon::editor {

class ImGuiBackend {
public:
    ImGuiBackend();
    ~ImGuiBackend();

    /// iniDir：布局持久化目录（如 ".lemon/editor"），内部创建；布局文件 imgui.ini。
    /// persistLayout=false（注入/冒烟模式）：IniFilename = nullptr，不读写布局
    /// （M4.8-c：冒烟与用户会话共享 cwd 下 ini 曾互相污染 → smoke-drag 间歇失败）。
    bool Init(Window& window, rhi::Device& device, const char* iniDir,
              bool persistLayout = true);
    void Shutdown();

    /// 每帧开头：DPI 自检（变化则重建字体/缩放 style）+ 三段 NewFrame。
    /// 事件泵由 Window 事件观察者在 Init 时挂好，无需手工喂。
    void BeginFrame(Window& window);

    /// 帧录制段：ImGui::Render + 在"当前渲染块内"录制 draw data。
    /// 必须在 cl.BeginPass() 与 cl.EndPass() 之间调用（动态渲染约定）。
    void Render(rhi::CommandList& cl);

    /// 弃帧（评审 D2 修复配套）：BeginFrame 之后因交换链重建等原因本帧不渲染时，
    /// 用 EndFrame 干净收掉已开的 ImGui 帧——否则下一轮 NewFrame 撞
    /// "Forgot to call Render() or EndFrame()"（Release 无断言则状态损坏）
    void SkipFrame();

    /// 当前显示缩放（= SDL 窗口像素密度；1.0 = 标准 DPI，2.0 = Retina）
    float DisplayScale() const;
    /// CJK 字体是否加载成功（冒烟断言项：失败 = 回退 ProggyClean，中文显示为问号）
    bool CjkFontLoaded() const;

    /// 本帧滚轮"整格"数（2026-10-14 A+B 缩放改造）：SDL 3.2.12+ wheel.integer_y
    /// 自带残差累积，连续设备（触控板/妙控鼠标/自由滚轮）的分数增量在 SDL 侧即
    /// 量化成格——事件振幅与缩放幅度解耦（此前 SceneView 直接 exp(io.MouseWheel)，
    /// 连续设备单帧 ±30 单位 = "稍微一滚就打到 64/0.05" 的根因）。发布点 =
    /// BeginFrame；冒烟注入（SetInputOverride wheel=±N）同路叠加。
    int WheelTicks() const;

    /// 本帧精密滚动像素量（2026-11-23：macOS NSEvent scrollingDeltaY 之和——Logitech
    /// MagSpeed/触控板/妙控鼠标等 hasPreciseScrollingDeltas 设备；非 Apple 或整格滚轮
    /// = events 0）。SDL wheel.y 在 mac 是 legacy deltaY，与真实滚动量不同量纲，
    /// SceneView 缩放对精密设备改以本值为输入（量纲对照见 ScrollWheelTap.h）。
    /// 发布点同 WheelTicks（BeginFrame）。
    ScrollWheelFrame WheelFrame() const;

    /// 视口纹理注册（M4.2）：引擎纹理 → ImTextureID（ImGui Image 显示）。
    /// 纹理重建（resize）时 Unregister 旧的再注册新的。返回 nullptr = 失败。
    void* RegisterViewportTexture(uint32_t rhiTextureId);
    void UnregisterViewportTexture(void* imguiTexId);

    /// 冒烟扫掠用（M4.5）：强制下一帧鼠标位置。注入时机 = SDL 后端轮询之后、
    /// NewFrame 事件排水之前（事件序靠后者生效——普通 AddMousePosEvent 在轮询前
    /// 注入会被真实位置盖掉）。一次性：BeginFrame 消费即清。仅测试/冒烟使用。
    void SetMouseOverride(float x, float y) {
        mouseOverrideX_ = x;
        mouseOverrideY_ = y;
        mouseOverrideSet_ = true;
    }

    /// --smoke-drag（M4.7c 交互回归）：位置 + 左键态一并注入（模拟按下/拖动/释放）。
    /// leftDown：-1 = 本帧不改按键，1 = 按下，0 = 释放；wheel：0 = 无，±N = 滚轮格数。
    /// 同样一次性、排水前生效。
    void SetInputOverride(float x, float y, int leftDown, int wheel = 0) {
        SetMouseOverride(x, y);
        if (leftDown >= 0) {
            mouseBtnLeft_ = leftDown != 0;
            mouseBtnSet_ = true;
        }
        if (wheel != 0) {
            mouseWheel_ = (float)wheel;
            wheelSet_ = true;
        }
    }

    /// --smoke-assets：右键态注入（右键菜单冒烟）。与 SetInputOverride 同帧调用——位置
    /// 仍由它注入；rightDown 同 leftDown 语义（-1 = 不改，1 = 按下，0 = 释放）
    void SetRightButtonOverride(int rightDown) {
        if (rightDown >= 0) {
            rightBtn_ = rightDown != 0;
            rightBtnSet_ = true;
        }
    }

    /// --smoke-drag 段 5（F 聚焦回归）：按键注入。注入帧下发 down、下一帧补 up
    /// （同帧 down+up 会在 NewFrame 排水中合并，IsKeyPressed 采样不到按下沿）。
    /// key = ImGuiKey_* 的 int 值（后端头不引 imgui.h）。
    void SetKeyTapOverride(int key) {
        SetKeyChordOverride(0, key);
    }

    /// --smoke-ui：组合键注入（如 Ctrl+S = SetKeyChordOverride(ImGuiMod_Ctrl, ImGuiKey_S)）。
    /// 时序同 tap：注入帧 mods+key 先后 down，下一帧 key+mods 先后 up。
    /// mods = ImGuiMod_* 的 int（0 = 无修饰，等价 tap）。
    void SetKeyChordOverride(int mods, int key) {
        chordMods_ = mods;
        chordKey_ = key;
        chordSet_ = true;
    }

    /// --smoke-ui：文本注入（UTF-8，本帧 AddInputCharactersUTF8；InputText 活动时
    /// 逐字符上屏）。一次性：BeginFrame 消费即清。
    void SetTextOverride(const char* utf8) {
        textIn_ = utf8;
        textSet_ = true;
    }

    /// 批③c（ADR-014 M7）：SDL 事件旁听 tap——EventThunk 喂完 ImGui 后转发原始
    /// SDL_Event*（TEXT_INPUT/TEXT_EDITING → 游戏 UI 文本输入；不夺 ImGui 事件流）。
    /// std::function（捕捉 lambda 携 EditorApp this）；Init 前/Shutdown 后安全空。
    void SetSdlEventTap(std::function<void(const void*)> tap);

private:
    struct Impl;
    std::unique_ptr<Impl> m;
    float mouseOverrideX_ = 0.0f, mouseOverrideY_ = 0.0f;
    bool mouseOverrideSet_ = false;
    bool mouseBtnSet_ = false;
    bool mouseBtnLeft_ = false;
    bool rightBtnSet_ = false, rightBtn_ = false;
    float mouseWheel_ = 0.0f;
    bool wheelSet_ = false;
    int chordMods_ = 0, chordKey_ = -1;
    bool chordSet_ = false, chordUpPending_ = false;
    const char* textIn_ = nullptr;
    bool textSet_ = false;
};

} // namespace lemon::editor
