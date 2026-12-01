// Lemon 编辑器 — 面板框架（M4.md §2.2/§3.1）
// IEditorPanel + 编译期注册表（反射注册降级为编译期版，对应 08 §4 砍单 #7）。
// 面板间不互相 include：共享状态一律经 EditorApp/EditorContext（§3.3）。
// 面板开合状态持久化随 ImGui ini（窗口折叠即不绘制，布局文件同时记录开关）。
#pragma once

#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "imgui.h"

namespace lemon::editor {

class EditorApp; // 前置：面板经 App 取共享状态（EditorContext 在 M4.1 成型前以此过渡）

// ---- 面板窗口样板（M15 批⑤）----
// 标题 = tr(PanelTitleKey(name)) + "###" + Name()：### 后段钉窗口身份，停靠 / ini /
// dock 匹配不随语言漂。11 个面板曾各自拼标题 + 两段式 × 关闭回传，统一走下面两个
// helper；Begin 失败 / × 关闭都由 BeginPanelWindow 收尾（调用方只判返回值）。
std::string PanelTitleKey(const char* panelName);
std::string PanelWindowTitle(const char* panelName);
/// Begin 面板窗口；false = 本帧不绘制（已 End；× 关闭已回传 ClosePanel）。
bool BeginPanelWindow(EditorApp& app, const char* panelName,
                      ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse);
/// 与 BeginPanelWindow 配对（仅 Begin 返回 true 时调用）。
void EndPanelWindow();

/// 窗口菜单分组（M15 批⑮ ADR-031 D2/D4）：核心 = 默认布局主力面板；工具 = 按
/// 需工作台。窗口菜单按组渲染（组头 + 组间分隔线），组内序 = 注册序。
enum class PanelGroup : uint8_t { Core, Tool };

class IEditorPanel {
public:
    virtual ~IEditorPanel() = default;
    /// 窗口标题（兼作 ImGui 窗口名 = DockBuilder 定位键；改名 = 布局失配，须谨慎）
    virtual const char* Name() const = 0;
    /// 每帧绘制（ImGui::Begin/End 由面板自理，便于各自控制窗口标志）
    virtual void OnGui(EditorApp& app) = 0;
    /// 默认布局中的开关（Window 菜单可切换；有 ini 时以 ini 恢复为准）
    virtual bool OpenByDefault() const { return true; }
    /// 窗口菜单分组（M15 批⑮；默认核心组，按需工作台覆写 Tool）
    virtual PanelGroup Group() const { return PanelGroup::Core; }
    /// 键盘捕获声明（动画工作台 v3）：返回 true = 本面板正持有键盘焦点，要消费
    /// Delete/Ctrl+D 等与全局实体操作同名的键——EditorApp 据此跳过实体级分发，
    /// 防"删帧顺手删实体"双触发。焦点 = 面板 OnGui 内记录的上一帧值（本帧
    /// 快捷键先行于面板绘制，滞后一帧无碍）。默认 false（既有面板零影响）。
    virtual bool CapturesGlobalKeys() const { return false; }
    /// 撤销键捕获声明（批⑩b）：返回 true = 面板持焦点且自持撤销栈（如
    /// AnimController 画布），EditorApp 跳过全局 Ctrl+Z/Ctrl+Y——独立于
    /// CapturesGlobalKeys（后者语义面更宽，逐步收口，不扩大既有面板影响）。
    virtual bool CapturesUndoKeys() const { return false; }
};

class PanelRegistry {
public:
    struct Entry {
        IEditorPanel* panel;
        bool open; // 运行时开合（Window 菜单驱动）
    };

    void Add(IEditorPanel* p) { entries_.push_back({p, p->OpenByDefault()}); }
    Entry* FindEntry(const char* name) {
        for (auto& e : entries_)
            if (std::strcmp(e.panel->Name(), name) == 0) return &e;
        return nullptr;
    }
    std::vector<Entry>& Entries() { return entries_; }

private:
    std::vector<Entry> entries_; // 面板为长寿命对象（EditorApp 持有），此处只存指针
};

/// 创建全部面板并入注册表（编译期注册表唯一登记点；新增面板在此追加）。
/// M4 面板集冻结为核心 7（决议 #2）：Hierarchy/Inspector/Scene/Game/Assets/Console/Profiler。
std::vector<std::unique_ptr<IEditorPanel>> CreateAllPanels();

} // namespace lemon::editor
