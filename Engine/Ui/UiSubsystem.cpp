// Lemon 引擎 — 游戏 UI 子系统实现（M6b 批③a/③b/③c，ADR-014）
// RmlUi 类型只准出现在本 .cpp（头文件零泄漏，同 Vulkan 纪律形状）。
#include "Ui/UiSubsystem.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstring>
#include <deque>
#include <filesystem>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include <RmlUi/Core.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/ElementText.h>
#include <RmlUi/Core/Elements/ElementFormControl.h>
#include <RmlUi/Core/TextInputContext.h>
#include <RmlUi/Core/TextInputHandler.h>

#include "Core/Log.h"
#include "Renderer/RmlUiBackend.h"
#include "Ui/SdlTextInputHandler.h"

namespace lemon::ui {
namespace {

// ---- 供本文件的小工具 ----------------------------------------------------------

// RmlUi inner-RML 语境的文本转义（SetText 走 SetInnerRML——&<> 必须实体化）
std::string EscapeText(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else out += c;
    }
    return out;
}

// "{{field}}" 占位提取（模板 class 插值契约，纸面验证 ⓪/① 形态）
void CollectPlaceholderTokens(const std::string& text, std::set<std::string>& out) {
    size_t at = 0;
    while ((at = text.find("{{", at)) != std::string::npos) {
        const size_t end = text.find("}}", at + 2);
        if (end == std::string::npos) break;
        const std::string token = text.substr(at + 2, end - at - 2);
        if (!token.empty()) out.insert(token);
        at = end + 2;
    }
}

std::string InterpolatePlaceholders(const std::string& text,
                                    const std::vector<std::pair<std::string, std::string>>& kv) {
    std::string out = text;
    for (const auto& [name, value] : kv) {
        std::string needle = "{{" + name + "}}";
        size_t at = 0;
        while ((at = out.find(needle, at)) != std::string::npos) {
            out.replace(at, needle.size(), value);
            at += value.size();
        }
    }
    return out;
}

bool IsHex16(const std::string& s) {
    if (s.size() != 16) return false;
    for (char c : s)
        if (!std::isxdigit((unsigned char)c)) return false;
    return true;
}

// UiKey → RmlUi KI（M7 波1 集合：字母/数字/方向/编辑键）
Rml::Input::KeyIdentifier MapKey(UiKey k) {
    using K = UiKey;
    using R = Rml::Input::KeyIdentifier;
    switch (k) {
    case K::A: case K::B: case K::C: case K::D: case K::E: case K::F: case K::G:
    case K::H: case K::I: case K::J: case K::K: case K::L: case K::M: case K::N:
    case K::O: case K::P: case K::Q: case K::R: case K::S: case K::T: case K::U:
    case K::V: case K::W: case K::X: case K::Y: case K::Z:
        return (R)((int)Rml::Input::KI_A + ((int)k - (int)K::A));
    case K::Num0: case K::Num1: case K::Num2: case K::Num3: case K::Num4:
    case K::Num5: case K::Num6: case K::Num7: case K::Num8: case K::Num9:
        return (R)((int)Rml::Input::KI_0 + ((int)k - (int)K::Num0));
    case K::Up: return Rml::Input::KI_UP;
    case K::Down: return Rml::Input::KI_DOWN;
    case K::Left: return Rml::Input::KI_LEFT;
    case K::Right: return Rml::Input::KI_RIGHT;
    case K::Backspace: return Rml::Input::KI_BACK;
    case K::Return: return Rml::Input::KI_RETURN;
    case K::Escape: return Rml::Input::KI_ESCAPE;
    case K::Space: return Rml::Input::KI_SPACE;
    case K::Home: return Rml::Input::KI_HOME;
    case K::End: return Rml::Input::KI_END;
    case K::Delete: return Rml::Input::KI_DELETE;
    case K::Tab: return Rml::Input::KI_TAB;
    default: return Rml::Input::KI_UNKNOWN;
    }
}

} // namespace

namespace {

struct LemonSystemInterface final : Rml::SystemInterface {
    std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
    void* sdlWindow = nullptr;        // SDL_Window*（文本输入候选窗定位；空 = 降级）
    float imeOx = 0, imeOy = 0, imeSx = 1, imeSy = 1; // 画布像素 → 窗口点换算（EditorApp 喂）
    std::string mouseCursor;          // RmlUi cursor 属性名（M9 S8：编辑器/运行时映射 OS 光标）

    // M9 S8：RmlUi 在 hover 元素 cursor 变化时回调；引擎只存名，宿主决定 OS 表现
    // （编辑器 GameView → 宿主 UI 光标；独立运行时 → SDL_SetCursor）。
    void SetMouseCursor(const Rml::String& cursor_name) override {
        mouseCursor = cursor_name.c_str();
    }

    double GetElapsedTime() override {
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    }

    bool LogMessage(Rml::Log::Type type, const Rml::String& message) override {
        switch (type) {
        case Rml::Log::LT_ERROR:
        case Rml::Log::LT_ASSERT:
            LEMON_ERROR("[rmlui] %s", message.c_str());
            break;
        case Rml::Log::LT_WARNING:
            LEMON_WARN("[rmlui] %s", message.c_str());
            break;
        default:
            LEMON_LOG("[rmlui] %s", message.c_str());
            break;
        }
        return true; // 截断 RmlUi 默认 stdout 输出（引擎 Console 为唯一汇聚）
    }

    // 批③b：POSIX 路径语义。上游默认把前导 '/' 剥掉按 cwd 解（RmlUi 的"根 = 数据
    // 根"约定）——本引擎以绝对路径装载文档，必须直通绝对路径；相对路径按文档目录
    // 拼接 + lexically_normal 吃 ".."。<link href> 与贴图 src 两路均经此口
    // （XMLNodeHandlerHead / RenderManager 摸底 2026-09-28）。
    void JoinPath(Rml::String& translated_path, const Rml::String& document_path,
                  const Rml::String& path) override {
        namespace fs = std::filesystem;
        if (!path.empty() && (path[0] == '/' || path.find(':') != Rml::String::npos)) {
            translated_path = path; // 绝对（POSIX / Windows 盘符 / "guid:" 协议）直通
            return;
        }
        if (document_path.empty()) {
            translated_path = path;
            return;
        }
        const fs::path joined = fs::path(document_path.c_str()).parent_path() / path.c_str();
        translated_path = joined.lexically_normal().generic_string();
    }

    // 批③c（M7/ADR-014 D4）：<input> 聚焦/光标移动 → RmlUi 自动回调（T7 实证每移
    // 随发）——候选窗贴光标 = SDL_SetTextInputArea(窗口点换算后的 caret 矩形)
    void ActivateKeyboard(Rml::Vector2f caret_position, float line_height) override {
        if (!sdlWindow) return;
        const SDL_Rect rect = {
            (int)(imeOx + caret_position.x * imeSx),
            (int)(imeOy + caret_position.y * imeSy),
            1, (int)(line_height * imeSy)};
        SDL_SetTextInputArea((SDL_Window*)sdlWindow, &rect, 0);
        SDL_StartTextInput((SDL_Window*)sdlWindow);
    }

    void DeactivateKeyboard() override {
        if (sdlWindow) SDL_StopTextInput((SDL_Window*)sdlWindow);
    }
};

// ③a 开发机字体链（spike-04 同款降级链；③b 换 Noto Sans CJK 随引擎/模板带，
// ADR-008 D2——正式版不依赖系统字体）
struct FontCandidate {
    const char* path;
    const char* family;
};
constexpr FontCandidate kFontChain[] = {
    {"/System/Library/Fonts/Hiragino Sans GB.ttc", "Hiragino Sans GB"},
    {"/System/Library/Fonts/STHeiti Medium.ttc", "Heiti SC"},
    {"/System/Library/Fonts/Songti.ttc", "Songti SC"},
};

} // namespace

struct UiSubsystem::Impl {
    std::unique_ptr<renderer::RmlUiBackend> backend = std::make_unique<renderer::RmlUiBackend>();
    LemonSystemInterface sys;
    SdlTextInputHandler ime;
    Rml::Context* ctx = nullptr;
    rhi::Device* device = nullptr;
    rhi::Device::RecreateCallbackId recreateCb = 0;
    uint32_t ctxW = 0, ctxH = 0;
    // 批③d-1（B1 dp 坐标系）：参考高（px；0 = 不缩放，ratio 恒 1——px=dp，既有
    // 文档零影响）。ratio = rtH/refH 只作用于 dp 单位属性；变化才喂 ctx（其
    // OnDpRatioChangeRecursive 原生触发全文档 DP_SCALABLE_LENGTH 重排——已核
    // RmlUi 源码，无需 ReloadStyleSheets 兜底）。
    uint32_t dpRefH = 0;
    float dpRatio = 1.0f;
    std::string fontFamily;
    bool reloadDocsNextUpdate = false; // 设备丢失 → 延迟到 Update 重载（见 Init 注记）

    // ---- 批③c：M2/M3 机制态 ----
    std::deque<UiEventC> events;      // 事件出队（Update 期由文档监听器产入）
    uint32_t contractErrors = 0;      // 响亮失败计数（smoke 断言零）
    bool pointerInside = false;
    // M9 S8：Hover 边沿（GetHoverElement 每帧 diff，不挂 mouseover/out 监听——
    // 后者父子切换会重复 enter/leave；Context 的 hover 元素是唯一真值）。
    std::string hoverKey, hoverDoc, hoverEv;
    // M10 批②（ADR-023 D1）：绑定 op 累计（应用数 / 未命中数——分离计数，
    // 稳态 Δop=0 与"未命中恰 N 例"两断言源）
    uint32_t bindOps = 0;
    uint32_t bindMisses = 0;

    // ---- M10 批④：locale 表镜像（ADR-023 D6；host 喂，UiSubsystem 不依赖 ECS/
    // 资产层——ParseTableJson 产物直接入口）。装载期 {{tr:key}} 替换与 SetLocale
    // 切换重灌共用此态；缺表 = 零翻译直通（token 原样保留——kit 零表语义）。
    std::vector<std::vector<std::string>> localeRows;        // 原始网格（含列头）
    std::unordered_map<std::string, std::string> tr;         // key → 当前 locale 文本
    std::string locale = "zh";                               // 当前语言（列后缀）
    std::set<std::string> trWarned;                          // 缺 key warn 恰一次闸（进程内）
    uint32_t trMisses = 0;                                   // 唯一缺 key 累计（与 warn 同闸）

    // 模板容器状态（key = docName + "/" + containerId）。Doc 重载/卸载时整体失效。
    struct ContainerState {
        Rml::Element* container = nullptr;
        Rml::Element* tpl = nullptr;  // <template> 元素（display:none 持续压制）
        Rml::Element* proto = nullptr;// 行根原型（template 首个元素子）
        std::string templateName;     // 定型模板名（#72：复用携带不同名 = 契约错）
        std::set<std::string> fields; // 模板字段集（data-field + class {{}} 占位）
        std::unordered_map<std::string, Rml::Element*> itemRoots; // 稳定 key → 克隆根
    };
    std::unordered_map<std::string, ContainerState> containers;

    struct Doc {
        std::string sourceText;         // 内存底稿（③a；两者互斥，file 优先）
        std::string sourcePath;         // 文件底稿（③b 资产通道；重读盘即热重载）
        Rml::ElementDocument* doc = nullptr;
        bool shown = false;
        bool modal = false;             // M1 模态标记（事件携带 + 让出面）
        // （原 stale 位 shownDuringPlay 已删——清场判据 2026-09-29 升级为 origin，
        // 该位遗留后只写不读，#74）
        uint8_t origin = (uint8_t)UiDocOrigin::Scene; // 装载来源（R10 启用——
                                        // ResetDynamicDocuments/HideNonEditDocuments
                                        // 判据；装载时定，重载不变）
        uint32_t showSeq = 0;           // D1 层序序号（最近 Show 序；0 = 未 Show 过）
        // M10 批②（ADR-023 D3）：装载期绑定表（bindKey → 目标集）。生命周期 =
        // 装载/重载重建（BuildBinds）+ 卸载随 Doc 条目 + #H3 同构前置失效
        // （InvalidateBindingsUnder——绑定目标被破坏性 op 杀死前摘除，防悬挂 UAF）。
        // 目标 = 裸元素指针（RmlUi 句柄），attr 仅属性目标持有。
        struct BindTarget {
            Rml::Element* el = nullptr;
            bool text = false;          // true = data-lemon-bind 文本目标
            std::string attr;           // 属性目标的 DOM 属性名（文档侧声明）
        };
        std::unordered_map<std::string, std::vector<BindTarget>> binds;
    };
    std::unordered_map<std::string, Doc> docs;
    uint32_t showSeqNext = 0;           // D1 层序发号器（Show 时 ++）

    // D1 甲-轻量的补全（实现期发现）：文档重载 = 从 context 根重挂 → 隐式提层，
    // "最近 Show 序"被装载序覆写。重载路径尾部按 showSeq 升序对 shown 文档逐个
    // PullToFront 复排——纯文本文档/多屏叠放跨热重载保持声明层序。
    void RestoreDocumentOrder() {
        std::vector<std::pair<uint32_t, Rml::ElementDocument*>> order;
        for (auto& [n, d] : docs)
            if (d.doc && d.shown && d.showSeq) order.emplace_back(d.showSeq, d.doc);
        std::sort(order.begin(), order.end(),
                  [](const auto& a, const auto& b) { return a.first < b.first; });
        for (auto& [seq, doc] : order) doc->PullToFront();
    }

    // 批③d 前置（通道 B）：Show 落空兜底解析器（编辑器装配：relPath→absPath）
    UiDocumentResolver docResolver;
    uint32_t docLoads = 0;              // 装载调用累计（冒烟探针；基准护栏断言源）

    // ---- 文档级事件监听（M3：无回调跨边界——监听器是引擎内部件）----
    struct DocListener final : Rml::EventListener {
        Impl* impl = nullptr;
        void ProcessEvent(Rml::Event& e) override { impl->OnRmlEvent(e); }
    };
    DocListener listener; // Impl 持有；attach 不转移所有权，Unload 时逐 doc detach

    void AttachListener(Doc& d) {
        if (!d.doc || !ctx) return;
        d.doc->AddEventListener(Rml::EventId::Click, &listener);
        d.doc->AddEventListener(Rml::EventId::Change, &listener);
        d.doc->AddEventListener(Rml::EventId::Submit, &listener);
    }
    void DetachListener(Doc& d) {
        if (!d.doc) return;
        d.doc->RemoveEventListener(Rml::EventId::Click, &listener);
        d.doc->RemoveEventListener(Rml::EventId::Change, &listener);
        d.doc->RemoveEventListener(Rml::EventId::Submit, &listener);
    }

    // 文档名反查（docs <10 线性足够；监听器统一挂各 doc，事件时定位源文档）
    Doc* DocByPtr(Rml::ElementDocument* p, std::string* nameOut = nullptr) {
        for (auto& [name, d] : docs)
            if (d.doc == p) {
                if (nameOut) *nameOut = name;
                return &d;
            }
        return nullptr;
    }

    // 事件身份解析（M9 S8 提取——Click/Change/Submit 与 Hover 共用）：
    //   data-event → 语义名；data-template 容器 → "容器id/条目data-key"；否则首个
    //   非空 id。Change 另带控件值（payload，调用侧填）。
    bool BuildEventIdentity(Rml::Element* target, Doc*& d, std::string& docName,
                            std::string& evName, std::string& key) {
        d = nullptr;
        docName.clear();
        evName.clear();
        key.clear();
        if (!target) return false;
        Rml::ElementDocument* ownerDoc = target->GetOwnerDocument();
        d = DocByPtr(ownerDoc, &docName);
        if (!d) return false; // 非托管文档（编辑器侧另建）不进队列

        Rml::Element* container = nullptr;
        Rml::Element* p = target;
        while (p && p != ownerDoc) {
            if (evName.empty()) {
                const Rml::String de = p->GetAttribute<Rml::String>("data-event", "");
                if (!de.empty()) evName = de;
            }
            const Rml::String dt = p->GetAttribute<Rml::String>("data-template", "");
            if (!dt.empty()) { container = p; break; }
            p = p->GetParentNode();
        }
        if (container) {
            // 条目行：target 上行到容器直接子（克隆根，挂 data-key）
            Rml::Element* row = target;
            while (row && row->GetParentNode() != container) row = row->GetParentNode();
            const Rml::String rowKey = row ? row->GetAttribute<Rml::String>("data-key", "")
                                           : Rml::String();
            key = container->GetId().c_str();
            key += "/";
            key += rowKey.c_str();
        } else {
            p = target;
            while (p && p != ownerDoc && p->GetId().empty()) p = p->GetParentNode();
            if (p && p != ownerDoc) key = p->GetId().c_str();
        }
        return true;
    }

    void OnRmlEvent(Rml::Event& e) {
        UiEventKind kind;
        switch (e.GetId()) {
        case Rml::EventId::Click: kind = UiEventKind::Click; break;
        case Rml::EventId::Change: kind = UiEventKind::Change; break;
        case Rml::EventId::Submit: kind = UiEventKind::Submit; break;
        default: return; // Hover 走 UpdateHover（GetHoverElement diff，非监听器）
        }
        Rml::Element* target = e.GetTargetElement();
        Doc* d = nullptr;
        std::string docName, evName, key;
        if (!BuildEventIdentity(target, d, docName, evName, key)) return;

        UiEventC ev{};
        ev.kind = (uint8_t)kind;
        ev.modal = d->modal ? 1 : 0;
        std::snprintf(ev.doc, sizeof(ev.doc), "%s", docName.c_str());
        std::snprintf(ev.key, sizeof(ev.key), "%s", key.c_str());
        std::snprintf(ev.ev, sizeof(ev.ev), "%s",
                      kind == UiEventKind::Submit ? "submit" : evName.c_str());
        if (kind == UiEventKind::Change) {
            if (Rml::ElementFormControl* fc =
                    dynamic_cast<Rml::ElementFormControl*>(target))
                std::snprintf(ev.payload, sizeof(ev.payload), "%s", fc->GetValue().c_str());
        }
        if (events.size() < 256) events.push_back(ev); // 低频点击级；溢出丢弃防洪水
    }

    // M9 S8：Hover 边沿。RmlUi 的 Context::GetHoverElement 是 hover 真值——每帧
    // diff 一次，只在 data-event/id 身份变化时产 enter/leave；父子切换（icon/ring
    // 继承同一 data-event）不会重复。payload = "enter"/"leave"，ev = data-event。
    void UpdateHover() {
        if (!ctx) return;
        Rml::Element* h = pointerInside ? ctx->GetHoverElement() : nullptr;
        Doc* hd = nullptr;
        std::string docName, evName, key;
        if (h && !BuildEventIdentity(h, hd, docName, evName, key)) {
            docName.clear();
            evName.clear();
            key.clear();
        }
        if (key == hoverKey && docName == hoverDoc) return;

        auto push = [&](const std::string& dn, const std::string& evn,
                        const std::string& k, const char* payload) {
            Doc* d = LookupDoc(dn.c_str());
            if (!d || k.empty()) return;
            UiEventC ev{};
            ev.kind = (uint8_t)UiEventKind::Hover;
            ev.modal = d->modal ? 1 : 0;
            std::snprintf(ev.doc, sizeof(ev.doc), "%s", dn.c_str());
            std::snprintf(ev.key, sizeof(ev.key), "%s", k.c_str());
            std::snprintf(ev.ev, sizeof(ev.ev), "%s", evn.c_str());
            std::snprintf(ev.payload, sizeof(ev.payload), "%s", payload);
            if (events.size() < 256) events.push_back(ev);
        };
        if (!hoverKey.empty()) push(hoverDoc, hoverEv, hoverKey, "leave");
        if (!key.empty()) push(docName, evName, key, "enter");
        hoverKey = key;
        hoverDoc = docName;
        hoverEv = evName;
    }

    // ---- M2 应用面 ----
    void ContractFail(const char* fmt, ...) {
        ++contractErrors;
        // LEMON_ERROR 变参宏不通用——组装后单参调用
        char buf[256];
        va_list args;
        va_start(args, fmt);
        std::vsnprintf(buf, sizeof(buf), fmt, args);
        va_end(args);
        LEMON_ERROR("ui-contract: %s", buf);
    }

    const char* ArenaStr(const char* arena, uint32_t bytes, uint32_t off, const char* what) {
        if (off >= bytes) {
            ContractFail("arena 偏移越界（%s off=%u bytes=%u）", what, off, bytes);
            return "";
        }
        return arena + off; // NUL 终止契约（UiBridge.h）
    }

    Doc* LookupDoc(const char* name) {
        auto it = docs.find(name);
        return (it == docs.end() || !it->second.doc) ? nullptr : &it->second;
    }

    // key 双形解析：文档内元素 id ∥ "容器id/条目key"（SetItems 稳定 key 寻址）
    Rml::Element* ResolveKey(Doc& d, const std::string& docName, const std::string& key) {
        const size_t slash = key.find('/');
        if (slash == std::string::npos) {
            Rml::Element* el = d.doc->GetElementById(Rml::String(key));
            if (!el) ContractFail("element '%s' not found in '%s'", key.c_str(), docName.c_str());
            return el;
        }
        const std::string containerId = key.substr(0, slash);
        const std::string itemKey = key.substr(slash + 1);
        auto it = containers.find(docName + "/" + containerId);
        if (it == containers.end()) {
            ContractFail("container '%s' 未建立（先 SetItems）", key.c_str());
            return nullptr;
        }
        auto row = it->second.itemRoots.find(itemKey);
        if (row == it->second.itemRoots.end()) {
            ContractFail("item key '%s' not in container '%s'", itemKey.c_str(),
                         containerId.c_str());
            return nullptr;
        }
        return row->second;
    }

    // 模板容器解析（惰性建态：首条 SetItems 定型；Doc 重载即失效重建）
    ContainerState* ResolveContainer(Doc& d, const std::string& docName,
                                     const std::string& containerId,
                                     const std::string& templateName) {
        const std::string ck = docName + "/" + containerId;
        auto it = containers.find(ck);
        if (it != containers.end()) {
            if (it->second.container && it->second.container->GetOwnerDocument() == d.doc) {
                // #72：容器态首条 SetItems 定型——后续携带不同 templateName 被静默
                // 忽略、沿用首模板克隆，违背响亮失败纪律 → 记契约错
                if (it->second.templateName != templateName) {
                    ContractFail("container '%s' 已定型模板 '%s'，SetItems 携带 '%s' 被拒"
                                 "（容器模板不可换；需换 = 文档侧重命名容器）",
                                 ck.c_str(), it->second.templateName.c_str(),
                                 templateName.c_str());
                    return nullptr;
                }
                return &it->second;
            }
            containers.erase(it); // 文档已换实例（重载）——旧元素句柄全死，重建
        }
        Rml::Element* container = d.doc->GetElementById(Rml::String(containerId));
        if (!container) {
            ContractFail("container '%s' not found in '%s'（SetItems 目标缺）",
                         containerId.c_str(), docName.c_str());
            return nullptr;
        }
        // 原型载体 = <ui-template data-name="X">（自有约定标签）。RmlUi 原生
        // <template> 被其模板注入机制占用（XMLNodeHandlerTemplate：无 src 属性时
        // 子元素直接漏进父容器——原型根本不进 DOM），不可用（实现期发现，ADR 注记）
        Rml::Element* tpl = nullptr;
        for (int i = 0; i < container->GetNumChildren(); ++i) {
            Rml::Element* c = container->GetChild(i);
            if (c->GetTagName() == "ui-template" &&
                c->GetAttribute<Rml::String>("data-name", "") == Rml::String(templateName)) {
                tpl = c;
                break;
            }
        }
        if (!tpl) {
            ContractFail("template '%s' not in container '%s'（has data-name：见文档）",
                         templateName.c_str(), containerId.c_str());
            return nullptr;
        }
        Rml::Element* proto = nullptr;
        for (int i = 0; i < tpl->GetNumChildren(); ++i)
            if (!tpl->GetChild(i)->GetTagName().empty()) { proto = tpl->GetChild(i); break; }
        if (!proto) {
            ContractFail("template '%s' 无行根原型（首个元素子）", templateName.c_str());
            return nullptr;
        }
        tpl->SetProperty("display", "none"); // 原型不渲染（引擎压制，文档零约定负担）

        ContainerState cs;
        cs.container = container;
        cs.tpl = tpl;
        cs.proto = proto;
        cs.templateName = templateName;
        // 字段集：data-field 名 + 全子树 class {{}} 占位（响亮失败的 "has:" 集合）
        std::vector<Rml::Element*> stack{proto};
        while (!stack.empty()) {
            Rml::Element* el = stack.back();
            stack.pop_back();
            const Rml::String f = el->GetAttribute<Rml::String>("data-field", "");
            if (!f.empty()) cs.fields.insert(f.c_str());
            const Rml::String cls = el->GetClassNames();
            if (cls.find("{{") != Rml::String::npos)
                CollectPlaceholderTokens(cls.c_str(), cs.fields);
            for (int i = 0; i < el->GetNumChildren(); ++i) stack.push_back(el->GetChild(i));
        }
        return &containers.emplace(ck, std::move(cs)).first->second;
    }

    void SetItems(Doc& d, const std::string& docName, const std::string& containerId,
                  const std::string& templateName, const uint8_t* rowsBlock, uint32_t rows,
                  uint32_t arenaBytes) {
        ContainerState* cs = ResolveContainer(d, docName, containerId, templateName);
        if (!cs) return;
        // M10 批②：行清空 = DOM 破坏性 op——容器直接子内若有绑定目标（非模板原型，
        // 作者误绑容器直子）同构失效防悬挂（原型子树本就不入表，D4）
        InvalidateBindingsUnder(docName, cs->container);
        // 全量语义：清旧克隆行（template 元素保留）
        for (int i = cs->container->GetNumChildren() - 1; i >= 0; --i) {
            Rml::Element* c = cs->container->GetChild(i);
            if (c != cs->tpl) cs->container->RemoveChild(c);
        }
        cs->itemRoots.clear();

        const uint8_t* p = rowsBlock;
        const uint8_t* arenaEnd = rowsBlock + arenaBytes;
        for (uint32_t r = 0; r < rows; ++r) {
            // 行块解码：u8 keyLen | key | u16 字段数 | (u8 名长 | u16 值长 | 字节)*
            auto need = [&](size_t n) -> bool {
                if (p + n > arenaEnd) {
                    ContractFail("SetItems 行块越界（row %u/%s）", r, containerId.c_str());
                    return false;
                }
                return true;
            };
            if (!need(1)) return;
            const uint8_t keyLen = *p++;
            if (!need(keyLen + 2)) return;
            const std::string key((const char*)p, keyLen);
            p += keyLen;
            uint16_t fieldCount;
            std::memcpy(&fieldCount, p, 2);
            p += 2;
            std::vector<std::pair<std::string, std::string>> kv;
            kv.reserve(fieldCount);
            for (uint16_t f = 0; f < fieldCount; ++f) {
                if (!need(1)) return;
                const uint8_t nameLen = *p++;
                if (!need(nameLen + 2)) return;
                const std::string fname((const char*)p, nameLen);
                p += nameLen;
                uint16_t valLen;
                std::memcpy(&valLen, p, 2);
                p += 2;
                if (!need(valLen)) return;
                const std::string fval((const char*)p, valLen);
                p += valLen;
                // 响亮失败：字段不在模板集（"has:" 提示，纸面验证 ⓪ 原案）——跳过该
                // 字段继续（半成品行可见 = 排错线索）
                if (!cs->fields.count(fname)) {
                    std::string has;
                    for (const auto& x : cs->fields) {
                        if (!has.empty()) has += ",";
                        has += x;
                    }
                    ContractFail("field '%s' not in template '%s' (has: %s)", fname.c_str(),
                                 templateName.c_str(), has.c_str());
                    continue;
                }
                kv.emplace_back(fname, fval);
            }
            // 克隆 + 填充
            Rml::Element* appended =
                cs->container->AppendChild(cs->proto->Clone());
            appended->SetAttribute("data-key", Rml::String(key));
            std::vector<Rml::Element*> stack{appended};
            while (!stack.empty()) {
                Rml::Element* el = stack.back();
                stack.pop_back();
                const Rml::String f = el->GetAttribute<Rml::String>("data-field", "");
                if (!f.empty()) {
                    const std::string* val = nullptr;
                    for (const auto& [n, v] : kv)
                        if (n == f.c_str()) { val = &v; break; }
                    if (val) {
                        if (el->GetTagName() == "img") {
                            // M6 资产源：GUID 直引（16hex → "guid:" 协议）∥ 相对路径
                            el->SetAttribute("src", Rml::String(
                                IsHex16(*val) ? "guid:" + *val : *val));
                        } else {
                            el->SetInnerRML(Rml::String(EscapeText(*val)));
                        }
                    }
                }
                const Rml::String cls = el->GetClassNames();
                if (cls.find("{{") != Rml::String::npos)
                    el->SetClassNames(
                        Rml::String(InterpolatePlaceholders(cls.c_str(), kv)));
                for (int i = 0; i < el->GetNumChildren(); ++i) stack.push_back(el->GetChild(i));
            }
            cs->itemRoots[key] = appended;
        }
    }

    void InvalidateContainers(const std::string& docName) {
        const std::string prefix = docName + "/";
        for (auto it = containers.begin(); it != containers.end();) {
            if (it->first.rfind(prefix, 0) == 0) it = containers.erase(it);
            else ++it;
        }
    }

    // 批⑪ H3（review 2026-10-09 #H3）：DOM 破坏性 op 前置失效。SetText/
    // SetInnerRml 可命中任意元素 id（含追踪容器自身/其祖先）——SetInnerRML 就地
    // RemoveChild 全部子元素并立即析构，ContainerState 缓存的 container/tpl/
    // proto/itemRoots 裸指针全部悬挂；原失效面只有文档装载/重载/卸载，DOM 内
    // 突变不失效 = 后续 SetItems/SetText 对死指针操作（use-after-free）。祖先
    // 判定必须在突变前做（改后指针已悬）；命中即整条失效（容器态惰性重建）。
    void InvalidateContainersUnder(const std::string& docName, Rml::Element* el) {
        const std::string prefix = docName + "/";
        for (auto it = containers.begin(); it != containers.end();) {
            bool under = false;
            if (it->first.rfind(prefix, 0) == 0) {
                // b11a review H3-1：命中 <ui-template> 自身（带 id 即可被 GetElementById
                // 寻址）同样失效——proto 是 tpl 的唯一元素子，销毁即克隆源悬挂；tpl 是
                // 容器直接子、不在容器祖先链上，须独立判。
                under = it->second.tpl == el;
                if (!under && it->second.container) {
                    for (Rml::Element* p = it->second.container; p; p = p->GetParentNode())
                        if (p == el) { under = true; break; }
                }
            }
            it = under ? containers.erase(it) : std::next(it);
        }
    }

    // ---- M10 批②：绑定表（ADR-023 D2/D3/D4）----

    // 绑定表条目登记（建表期；同 (key,kind,attr) 重复 = 响亮失败、全部目标仍生效）
    void AddBind(Doc& d, const std::string& name, std::string_view key, Rml::Element* el,
                 bool text, std::string_view attr) {
        if (key.empty()) {
            ContractFail("bind key 空（data-lemon-bind(-attr) 值坏）@'%s'", name.c_str());
            return;
        }
        auto& vec = d.binds[std::string(key)];
        for (const auto& t : vec)
            if (t.text == text && t.attr == attr) {
                ContractFail("bind key '%.*s' 重复声明（%s）@'%s'——全部目标仍生效",
                             (int)key.size(), key.data(),
                             text ? "text" : attr.data(), name.c_str());
                break;
            }
        vec.push_back({el, text, std::string(attr)});
    }

    // 装载期建表：DOM 单遍走查（T2 预算：<1ms/<64KiB @500 元素级——批② smoke 实测
    // 钉 09）。`<ui-template>` 子树跳过（D4：原型/克隆行是 data-field 管辖面，克隆
    // 携带的 bind 属性 = inert）。属性语法 "attr|key[, attr|key]*"（同元素多对 =
    // 逗号分隔——进度条 value/max 双绑同元素；attr/key 不含逗号），坏段响亮。
    void BuildBinds(Doc& d, const std::string& name) {
        d.binds.clear();
        if (!d.doc) return;
        auto trim = [](std::string_view s) {
            while (!s.empty() && (s.front() == ' ' || s.front() == '\t'))
                s.remove_prefix(1);
            while (!s.empty() && (s.back() == ' ' || s.back() == '\t'))
                s.remove_suffix(1);
            return s;
        };
        std::vector<Rml::Element*> stack{d.doc};
        while (!stack.empty()) {
            Rml::Element* el = stack.back();
            stack.pop_back();
            if (el->GetTagName() == "ui-template") continue; // D4
            const Rml::String tb = el->GetAttribute<Rml::String>("data-lemon-bind", "");
            if (!trim(tb).empty()) AddBind(d, name, trim(tb), el, true, {});
            const Rml::String ta =
                el->GetAttribute<Rml::String>("data-lemon-bind-attr", "");
            if (!ta.empty()) {
                // 多对拆段（无逗号 = 单对；空段/缺 '|' 响亮；段内空白 trim——
                // "value|hpv, max|hpmax" 逗号后空格不进 attr/key 名）
                size_t seg = 0;
                while (seg < ta.size()) {
                    const size_t comma = ta.find(',', seg);
                    const size_t segEnd =
                        comma == Rml::String::npos ? ta.size() : comma;
                    const std::string_view pair =
                        trim(std::string_view(ta.data() + seg, segEnd - seg));
                    const size_t bar = pair.find('|');
                    if (bar == std::string_view::npos || bar == 0 ||
                        bar + 1 >= pair.size())
                        ContractFail("data-lemon-bind-attr 语法坏（需 \"attr|key\"）：%.*s"
                                     " @'%s'", (int)pair.size(), pair.data(),
                                     name.c_str());
                    else
                        AddBind(d, name, trim(pair.substr(bar + 1)), el, false,
                                trim(pair.substr(0, bar)));
                    seg = segEnd + 1;
                }
            }
            for (int i = 0; i < el->GetNumChildren(); ++i)
                stack.push_back(el->GetChild(i));
        }
    }

    // #H3 同构（b11a H3 容器表同款纪律）：绑定目标被破坏性 op 杀死前摘除——
    // 只摘**严格后代**（entry.el == el 本尊在 SetInnerRML 下存活：SetInnerRML
    // 替换子元素不替换元素自身）。判据 = entry.el 沿父链上行命中 el。空键回收
    // （防稳态 binds 表慢性膨胀 + ApplyOps 快路径 miss 语义正确）。
    void InvalidateBindingsUnder(const std::string& docName, Rml::Element* el) {
        auto it = docs.find(docName);
        if (it == docs.end()) return;
        for (auto& [key, vec] : it->second.binds) {
            vec.erase(std::remove_if(vec.begin(), vec.end(),
                                     [&](const Doc::BindTarget& t) {
                                         for (Rml::Element* p = t.el
                                                                  ? t.el->GetParentNode()
                                                                  : nullptr;
                                              p; p = p->GetParentNode())
                                             if (p == el) return true;
                                         return false;
                                     }),
                      vec.end());
        }
        for (auto b = it->second.binds.begin(); b != it->second.binds.end();) {
            if (b->second.empty()) b = it->second.binds.erase(b);
            else ++b;
        }
    }

    // ---- M10 批④：locale 表（ADR-023 D6）----

    // 列下标扫描（localeRows 列头；-1 = 无表/无该列）
    int KeyColumn() const {
        if (localeRows.empty()) return -1;
        const std::vector<std::string>& head = localeRows[0];
        for (size_t c = 0; c < head.size(); ++c)
            if (head[c] == "key") return (int)c;
        return -1;
    }
    int LocaleColumn(const std::string& loc) const {
        if (localeRows.empty()) return -1;
        const std::string want = "text_" + loc;
        const std::vector<std::string>& head = localeRows[0];
        for (size_t c = 0; c < head.size(); ++c)
            if (head[c] == want) return (int)c;
        return -1;
    }

    // 按 locale 列重映射 tr（SetLocaleTable/SetLocale 成功路径共用；重复 key 行
    // 已在装载期 warn——此处首行胜）
    void RebuildTr() {
        tr.clear();
        const int kc = KeyColumn(), lc = LocaleColumn(locale);
        if (kc < 0 || lc < 0) return;
        for (size_t r = 1; r < localeRows.size(); ++r) {
            const auto& row = localeRows[r];
            if (kc >= (int)row.size()) continue;
            const std::string& key = row[kc];
            if (key.empty()) continue;
            const std::string val = lc < (int)row.size() ? row[lc] : std::string();
            tr.emplace(key, val);
        }
    }

    // 查表：命中非空格 → 文本；否则 warn 恰一次（进程内每 key；表重装载重置）
    // + false（调用方回退原文 token）。回退链 = 当前 locale 列 → 原文（D-1）。
    bool TrLookup(const std::string& key, std::string& out) {
        auto it = tr.find(key);
        if (it != tr.end() && !it->second.empty()) {
            out = it->second;
            return true;
        }
        if (trWarned.insert(key).second) {
            ++trMisses;
            LEMON_WARN("ui-locale: 缺 key '%s'（locale '%s'）——回退原文（每 key 恰告警一次）",
                       key.c_str(), locale.c_str());
        }
        return false;
    }

    // 装载期 {{tr:key}} 替换（D-3：与 BuildBinds 同区两遍——tr 只动 #text 节点、
    // bind 只动属性，节点面不相交）。ui-template 子树不跳过（原型静态文本翻译
    // 随克隆行生效，字段填充仍归 data-field 管辖）。替换 = token 级（同文本节点
    // 多 token 逐个换；无 tr: 前缀的 {{x}} 不碰——SetItems class 占位不相交面）；
    // 缺 key = token 保留（回退原文）。ElementText::SetText 收 raw 文本（免转义）。
    void ApplyTranslations(Doc& d) {
        if (!d.doc) return;
        std::vector<Rml::Element*> stack{d.doc};
        while (!stack.empty()) {
            Rml::Element* el = stack.back();
            stack.pop_back();
            for (int i = 0; i < el->GetNumChildren(); ++i) {
                Rml::Element* c = el->GetChild(i);
                if (c->GetTagName() != "#text") {
                    stack.push_back(c);
                    continue;
                }
                Rml::ElementText* t = rmlui_dynamic_cast<Rml::ElementText*>(c);
                if (!t) continue;
                const std::string raw(t->GetText().c_str(), t->GetText().size());
                if (raw.find("{{tr:") == std::string::npos) continue;
                std::string out;
                size_t at = 0;
                while (true) {
                    const size_t b = raw.find("{{tr:", at);
                    if (b == std::string::npos) {
                        out += raw.substr(at);
                        break;
                    }
                    const size_t e = raw.find("}}", b + 5);
                    if (e == std::string::npos) { // 尾残 token 非完整——原样保留
                        out += raw.substr(at);
                        break;
                    }
                    out += raw.substr(at, b - at);
                    const std::string key = raw.substr(b + 5, e - b - 5);
                    std::string val;
                    out += TrLookup(key, val) ? std::move(val)
                                              : raw.substr(b, e + 2 - b);
                    at = e + 2;
                }
                if (out != raw) t->SetText(Rml::String(out));
            }
        }
    }

    void PushReloadedEvent(const std::string& docName) {
        UiEventC ev{};
        ev.kind = (uint8_t)UiEventKind::DocumentReloaded;
        std::snprintf(ev.doc, sizeof(ev.doc), "%s", docName.c_str());
        if (events.size() < 256) events.push_back(ev);
    }

    // M10 批②（ADR-023 D3）：装载/卸载信号（C# 绑定注册表 park/resume 驱动）。
    // Loaded = resume + 绑定缓存作废；Unloaded = park（停推送防卸载后逐帧响亮噪声）。
    // Hide 不发（隐藏文档照常推送，Show 即现值）。
    void PushLoadedEvent(const std::string& docName) {
        UiEventC ev{};
        ev.kind = (uint8_t)UiEventKind::DocumentLoaded;
        std::snprintf(ev.doc, sizeof(ev.doc), "%s", docName.c_str());
        if (events.size() < 256) events.push_back(ev);
    }
    void PushUnloadedEvent(const std::string& docName) {
        UiEventC ev{};
        ev.kind = (uint8_t)UiEventKind::DocumentUnloaded;
        std::snprintf(ev.doc, sizeof(ev.doc), "%s", docName.c_str());
        if (events.size() < 256) events.push_back(ev);
    }

    void UnloadDoc(Doc& d, const std::string& name) {
        PushUnloadedEvent(name); // 咽喉：单卸/全卸/装载替换/重载前置统一发（C# park）
        if (d.doc) {
            DetachListener(d);
            d.doc->Close(); // 从 context 移除并销毁（几何随后走 ReleaseGeometry 延迟回收）
            d.doc = nullptr;
        }
    }

    // 底稿 → 文档实例（file 优先；均空 = 坏条目防御返回 nullptr）。设备丢失与
    // 热重载共用的唯一重载路径——shown/modal 态由调用方恢复，监听器重挂。
    Rml::ElementDocument* ReloadDoc(Doc& d, const std::string& name) {
        UnloadDoc(d, name);
        Rml::ElementDocument* doc = nullptr;
        if (!d.sourcePath.empty()) doc = ctx->LoadDocument(Rml::String(d.sourcePath));
        else doc = ctx->LoadDocumentFromMemory(Rml::String(d.sourceText), Rml::String(name));
        d.doc = doc;
    if (doc) {
        AttachListener(d);
        BuildBinds(d, name);         // M10 批②：重载 = 绑定表重建（D3）
        ApplyTranslations(d);        // M10 批④：{{tr:}} 重解析（源重解析 → token
                                     // 重现 → 按当前 locale 重替换——零额外钩点）
        PushLoadedEvent(name);       // C# park→resume（调用方随后发 Reloaded 作废缓存）
    }
        InvalidateContainers(name);
        return doc;
    }
};

// ------------------------------------------------------------- 生命周期 ----
UiSubsystem::UiSubsystem() = default;
UiSubsystem::~UiSubsystem() {
    // Run() 的早退路径（--save-scene/--smoke-guid/看门狗 return 等）不经主收尾段——
    // 成员声明序保证此时 device/viewport 仍存活（gameUi_ 后声明先析构），防御性就地
    // 收尾（红字留痕；主路径仍应显式 Shutdown，序即契约）
    if (impl_) {
        LEMON_WARN("UiSubsystem 析构前未显式 Shutdown（早退路径）——就地收尾");
        Shutdown();
    }
}

bool UiSubsystem::Init(rhi::Device& device, rhi::Format rtFormat, void* sdlWindow) {
    impl_ = std::make_unique<Impl>();
    Impl& i = *impl_;
    i.device = &device;
    i.sys.sdlWindow = sdlWindow;
    if (!i.backend->Init(device, rtFormat)) { // #46：失败红字已落——空 RenderInterface
        // M20（review 2026-10-09）：失败就地拆 impl_——保留会让后续显式/析构防御
        // Shutdown 调从未 Initialise 的 Rml::Shutdown（debug 断言中止、release 空指针
        // UB），「UI 缺席降级运行」契约变崩溃。此路 Rml 未触、backend Init 失败已自清
        impl_.reset();
        return false;                          // 不得塞进 Rml（原静默 nullptr 直传）
    }
    Rml::SetSystemInterface(&i.sys);
    Rml::SetRenderInterface((Rml::RenderInterface*)i.backend->RenderInterfacePtr());
    if (!Rml::Initialise()) {
        LEMON_ERROR("ui-subsystem: Rml::Initialise 失败");
        // M20：Initialise 失败时 core 半初始化——Rml::Shutdown 不可调；backend 已
        // Init 成功须正规拆（WaitIdle/DestroyAll/反注册回调）
        i.backend->Shutdown();
        impl_.reset();
        return false;
    }
    i.listener.impl = &i;
    // IME handler 注册（T7 实证形态：Rml::CreateContext 第 4 参；handler 生命周期
    // 随 Impl 成员，活到 Rml::Shutdown）
    i.ctx = Rml::CreateContext("game", Rml::Vector2i(64, 64), nullptr,
                               (Rml::TextInputHandler*)i.ime.HandlerPtr());
    if (!i.ctx) {
        LEMON_ERROR("ui-subsystem: CreateContext 失败");
        // M20：Rml 已初始化——走完整 Shutdown 序（recreateCb 尚未注册，跳过无害）
        Shutdown();
        return false;
    }
    for (const auto& c : kFontChain) {
        if (Rml::LoadFontFace(c.path)) {
            i.fontFamily = c.family;
            break;
        }
    }
    if (i.fontFamily.empty()) {
        // #23：系统字体链（macOS 路径）只是兜底——THIRD_PARTY/③b 登记意图 = 引擎
        // Noto 主字、系统链降级。非 macOS 全链缺席时禁用整个 UI 层 = 主/兜底倒置：
        // 宿主（编辑器/独立运行时）Init 成功后即注册自带正字，此处只红字降级不失败。
        LEMON_WARN("ui-subsystem: 系统字体链缺席——UI 层照常初始化；宿主须在装载文档前"
                   " LoadFontFace 注册自带字体（编辑器 = 引擎 Noto Sans SC）");
    }
    // 设备丢失：后端先重建（注册序在前），本层随后重生字体图集 + 按底稿重载文档
    // （文档重载 → RmlUi 重编译几何——池是新的，旧几何句柄已随设备死）。
    // 批③b 修正：重载延迟到下一帧 Update——asset-gpu（图集页重建）的回调注册在
    // 本层之后（OpenProjectPipeline 时刻），立即重载会让贴图桥解析到未重建的死纹理。
    i.recreateCb = device.AddRecreateCallback("ui-subsystem", [this](rhi::Device&) {
        Rml::ReleaseFontResources();
        impl_->reloadDocsNextUpdate = true;
    });
    return true;
}

void UiSubsystem::Shutdown() {
    if (!impl_) return;
    Impl& i = *impl_;
    if (i.recreateCb) i.device->RemoveRecreateCallback(i.recreateCb);
    // 序：Rml 收尾期间仍会回调 backend（ReleaseGeometry/Texture）——backend 必须活到
    // Rml::Shutdown 之后；context/doc 由 Rml::Shutdown 统一销毁（句柄此后不可再碰）
    Rml::Shutdown();
    i.backend->Shutdown();
    impl_.reset();
}

// ---------------------------------------------------------------- 字体 ----
bool UiSubsystem::LoadFontFace(const char* absPath, const char* family, bool fallback) {
    if (!impl_) return false;
    if (!Rml::LoadFontFace(Rml::String(absPath), fallback)) {
        LEMON_WARN("ui-subsystem: 字体装载失败（fallback=%d）：%s", (int)fallback, absPath);
        return false;
    }
    if (fallback && family && family[0]) {
        impl_->fontFamily = family; // 引擎正字/最近装载的兜底字（冒烟探针读它）
    }
    return true;
}

void UiSubsystem::SetTextureResolver(UiTextureResolver fn) {
    if (impl_) impl_->backend->SetTextureResolver(std::move(fn));
}

void UiSubsystem::SetDocumentResolver(UiDocumentResolver fn) {
    if (impl_) impl_->docResolver = std::move(fn);
}

// ---------------------------------------------------------------- 文档 ----
bool UiSubsystem::LoadDocumentFromMemory(const char* name, const char* rmlText,
                                         UiDocOrigin origin) {
    if (!impl_ || !impl_->ctx) return false;
    Impl& i = *impl_;
    auto it = i.docs.find(name);
    if (it != i.docs.end()) i.UnloadDoc(it->second, name);
    Rml::ElementDocument* doc = i.ctx->LoadDocumentFromMemory(Rml::String(rmlText),
                                                              Rml::String(name));
    if (!doc) {
        LEMON_ERROR("ui-subsystem: LoadDocumentFromMemory('%s') 解析失败", name);
        // M7a 批① D8：装载失败回滚可见态——旧实例已卸（doc=nullptr）但 shown/
        // modal 残留真值时 AnyModalShown() 恒真 = 游戏输入永久让出（只能重启）。
        // 条目保留（底稿/路径还在，修好后可重载），让出面即刻释放。
        if (it != i.docs.end()) {
            it->second.shown = false;
            it->second.modal = false;
        }
        return false;
    }
    auto& entry = i.docs[name];
    entry.sourceText = rmlText;
    entry.sourcePath.clear(); // 底稿形态互斥（file → memory 覆盖）
    entry.doc = doc;
    entry.shown = false;
    entry.modal = false;
    entry.origin = (uint8_t)origin;
    entry.showSeq = 0;             // D1：层序从装载序起步
    i.AttachListener(entry);
    i.BuildBinds(entry, name);     // M10 批②：装载期建表（D3）
    i.ApplyTranslations(entry);    // M10 批④：{{tr:}} 装载期替换（D6）
    i.InvalidateContainers(name);
    i.PushLoadedEvent(name);       // C# 绑定注册表 resume + 缓存作废
    ++i.docLoads;
    return true;
}

bool UiSubsystem::LoadDocumentFromFile(const char* name, const char* absPath,
                                       UiDocOrigin origin) {
    if (!impl_ || !impl_->ctx) return false;
    Impl& i = *impl_;
    auto it = i.docs.find(name);
    if (it != i.docs.end()) i.UnloadDoc(it->second, name);
    // RmlUi 默认 FileInterface（fopen 绝对路径）；文档 source URL = absPath →
    // 相对 href/src 经 JoinPath 按文档目录解析（打包期自定义 IO 归 M8）
    Rml::ElementDocument* doc = i.ctx->LoadDocument(Rml::String(absPath));
    if (!doc) {
        LEMON_ERROR("ui-subsystem: LoadDocument('%s') 解析/读盘失败", absPath);
        // M7a 批① D8：同 LoadDocumentFromMemory——失败强制清 shown/modal，防
        // modal 残留卡死输入；条目保留待重载
        if (it != i.docs.end()) {
            it->second.shown = false;
            it->second.modal = false;
        }
        return false;
    }
    auto& entry = i.docs[name];
    entry.sourceText.clear();
    entry.sourcePath = absPath;
    entry.doc = doc;
    entry.shown = false;
    entry.modal = false;
    entry.origin = (uint8_t)origin;
    entry.showSeq = 0;             // D1：层序从装载序起步
    i.AttachListener(entry);
    i.BuildBinds(entry, name);     // M10 批②：装载期建表（D3）
    i.ApplyTranslations(entry);    // M10 批④：{{tr:}} 装载期替换（D6）
    i.InvalidateContainers(name);
    i.PushLoadedEvent(name);       // C# 绑定注册表 resume + 缓存作废
    ++i.docLoads;
    return true;
}

bool UiSubsystem::ReloadDocument(const char* name) {
    if (!impl_) return false;
    auto it = impl_->docs.find(name);
    if (it == impl_->docs.end()) return false;
    // <link> 样式表按路径缓存（Factory）——重载前先清，否则新文档仍配旧样式
    Rml::Factory::ClearStyleSheetCache();
    const bool shown = it->second.shown;
    const bool wasModal = it->second.modal;
    Rml::ElementDocument* doc = impl_->ReloadDoc(it->second, name);
    if (!doc) {
        // M7a 批① D8：重载失败不回写 shown（旧代码无条件恢复 = modal 残留卡死
        // 输入），强制清让出面 + 红字（此前失败路径零日志）；条目保留待修复重载
        it->second.shown = false;
        it->second.modal = false;
        impl_->RestoreDocumentOrder();
        LEMON_ERROR("ui-subsystem: 文档热重载失败（%s，shown=%d modal=%d 已让出）——"
                    "修复文件后再次改动或重开会重载",
                    it->second.sourcePath.empty() ? name : it->second.sourcePath.c_str(),
                    (int)shown, (int)wasModal);
        return false;
    }
    if (shown) doc->Show();
    it->second.shown = shown;
    impl_->RestoreDocumentOrder(); // D1：重挂隐式提层 → 按"最近 Show 序"复排
    impl_->PushReloadedEvent(name); // M2：C# 重灌信号
    LEMON_LOG("ui-subsystem: 文档热重载 %s（%s）", name,
              it->second.sourcePath.empty() ? "内存底稿" : it->second.sourcePath.c_str());
    return true;
}

void UiSubsystem::ReloadStyleSheets() {
    if (!impl_) return;
    // 逐文档 ReloadStyleSheet：内部清缓存 + 重解析文档头样式并原位替换——DOM 与
    // 元素状态保持（对齐 ADR-014 M2 "DocumentReloaded → C# 重灌" 的轻量前半段）
    for (auto& [name, d] : impl_->docs) {
        if (!d.doc) continue;
        d.doc->ReloadStyleSheet();
        impl_->PushReloadedEvent(name);
    }
    LEMON_LOG("ui-subsystem: 样式热重载（%zu 文档，DOM/状态保持）", impl_->docs.size());
}

void UiSubsystem::ReloadAllDocuments() {
    if (!impl_) return;
    for (auto& [name, d] : impl_->docs) {
        const bool shown = d.shown;
        Rml::ElementDocument* doc = impl_->ReloadDoc(d, name);
        if (!doc) { // M7a 批① D8：失败清让出面（单文档同款语义）
            d.shown = false;
            d.modal = false;
            LEMON_ERROR("ui-subsystem: 全量重载失败（%s）——shown/modal 已让出", name.c_str());
            continue;
        }
        if (shown) doc->Show();
        d.shown = shown;
        impl_->PushReloadedEvent(name);
    }
    impl_->RestoreDocumentOrder();
}

bool UiSubsystem::UnloadDocument(const char* name) {
    if (!impl_) return false;
    auto it = impl_->docs.find(name);
    if (it == impl_->docs.end()) return false;
    impl_->UnloadDoc(it->second, name);
    impl_->InvalidateContainers(name);
    impl_->docs.erase(it); // 绑定表随 Doc 条目销毁（D3）
    return true;
}

void UiSubsystem::UnloadAllDocuments() {
    if (!impl_) return;
    for (auto& [name, d] : impl_->docs) impl_->UnloadDoc(d, name);
    impl_->docs.clear();
    impl_->containers.clear();
}

uint32_t UiSubsystem::UnloadDocumentsByOrigin(UiDocOrigin origin) {
    if (!impl_) return 0;
    // 批⑥b 换场随行清扫（R10 兑现）：先收集再卸——UnloadDoc 可能回调进 RmlUi，
    // 遍历中直改 docs_ 迭代器不安全（UnloadDocument 单发同款路径复用）
    std::vector<const std::string*> victims;
    for (const auto& [name, d] : impl_->docs)
        if (d.origin == (uint8_t)origin) victims.push_back(&name);
    uint32_t n = 0;
    for (const std::string* name : victims) n += UnloadDocument(name->c_str()) ? 1 : 0;
    return n;
}

bool UiSubsystem::ShowDocument(const char* name, bool show, bool modal) {
    if (!impl_) return false;
    auto it = impl_->docs.find(name);
    if (it == impl_->docs.end() || !it->second.doc) return false;
    it->second.modal = modal; // 声明态归位（运行时 Show op 可覆写；Hide 也写 = 全量语义）
    if (show) {
        it->second.doc->Show();
        it->second.doc->PullToFront(); // D1 甲-轻量：层级序 = 最近 Show 序
        it->second.showSeq = ++impl_->showSeqNext;
    } else {
        it->second.doc->Hide();
        it->second.showSeq = 0;
    }
    it->second.shown = show;
    return true;
}

bool UiSubsystem::HasDocument(const char* name) const {
    return impl_ && impl_->docs.count(name) > 0;
}

std::vector<std::string> UiSubsystem::FileBackedDocumentNames() const {
    std::vector<std::string> out;
    if (!impl_) return out;
    for (const auto& [name, d] : impl_->docs)
        if (!d.sourcePath.empty()) out.push_back(name);
    return out;
}

bool UiSubsystem::IsDocumentShown(const char* name) const {
    if (!impl_) return false;
    auto it = impl_->docs.find(name);
    return it != impl_->docs.end() && it->second.shown;
}

void UiSubsystem::ResetDynamicDocuments(const std::vector<std::string>& declared) {
    if (!impl_) return;
    const std::set<std::string> decl(declared.begin(), declared.end());
    for (auto& [name, d] : impl_->docs) {
        if (decl.count(name)) continue;          // 声明集内：调用方已归位
        if (d.origin == (uint8_t)UiDocOrigin::Edit) continue; // Edit 期装载：
                                          // 保持现状（③b「跨 Play 保持」承诺）
        // Scene 声明装载但本局未声明（实体已删等）/ CSharp 动态屏：Hide（装载
        // 保留，下次 Show 免 IO）——"本屏无此界面"覆盖到画面层（形态 D：2026-09-29
        // 判据自 stale 位升级，原先 Scene 来源非 stale 会漏放行为僵尸）
        if (d.doc && d.shown) {
            LEMON_LOG("ui-subsystem: 归位隐藏未声明文档 %s（来源 %s，装载保留）",
                      name.c_str(),
                      d.origin == (uint8_t)UiDocOrigin::CSharp ? "CSharp" : "Scene");
            d.doc->Hide();
        }
        d.shown = false;
        d.showSeq = 0;
    }
}

uint32_t UiSubsystem::HideNonEditDocuments() {
    if (!impl_) return 0;
    uint32_t hidden = 0;
    for (auto& [name, d] : impl_->docs) {
        if (d.origin == (uint8_t)UiDocOrigin::Edit) continue; // 双击预览豁免（③b）
        if (d.doc && d.shown) {
            d.doc->Hide();
            ++hidden;
        }
        d.shown = false;
        d.showSeq = 0;
    }
    return hidden;
}

// ------------------------------------------------------- 批③c：M2/M3 ----
void UiSubsystem::ApplyOps(const UiOpC* ops, uint32_t count, const char* arena,
                           uint32_t arenaBytes) {
    if (!impl_ || !ops || !count) return;
    Impl& i = *impl_;
    for (uint32_t k = 0; k < count; ++k) {
        const UiOpC& op = ops[k];
        // M10 批④（ADR-023 D6）：SetLocale = 全局 op（s0=locale 非文档名）——
        // 先于 doc 解析拦截（doc 解析把 s0 当文档名会假报"未装载"）。
        if ((UiOpType)op.type == UiOpType::SetLocale) {
            SetLocale(i.ArenaStr(arena, arenaBytes, op.s0, "locale"));
            continue;
        }
        const std::string docName =
            i.ArenaStr(arena, arenaBytes, op.s0, "doc");
        Impl::Doc* d = i.LookupDoc(docName.c_str());
        if (!d) {
            // 批③d 前置（通道 B）：Show 落空兜底——解析器现载后重试；同批后续
            // SetText/SetItems 直接可达（装载在此完成，③c 顺序契约）。未装/未命中
            // 才记响亮失败（兜底成功不算契约错误）
            if ((UiOpType)op.type == UiOpType::Show && i.docResolver) {
                std::string abs;
                if (i.docResolver(docName, abs) &&
                    LoadDocumentFromFile(docName.c_str(), abs.c_str(),
                                         UiDocOrigin::CSharp))
                    d = i.LookupDoc(docName.c_str());
            }
            if (!d) {
                i.ContractFail("document '%s' 未装载（ops 目标缺）", docName.c_str());
                continue;
            }
        }
        switch ((UiOpType)op.type) {
        case UiOpType::Show:
            d->modal = (op.flags & 1) != 0; // M1 模态标记（让出面/事件携带）
            d->doc->Show();
            d->doc->PullToFront(); // D1 甲-轻量：层级序 = 最近 Show 序（装载序为初值）
            d->shown = true;
            d->showSeq = ++i.showSeqNext;
            break;
        case UiOpType::Hide:
            d->modal = false;
            d->doc->Hide();
            d->shown = false;
            d->showSeq = 0; // 隐藏文档退出层序（再 Show 重新发号）
            break;
        case UiOpType::SetText:
            if (Rml::Element* el = i.ResolveKey(*d, docName,
                    i.ArenaStr(arena, arenaBytes, op.s1, "key"))) {
                i.InvalidateContainersUnder(docName, el); // #H3：子树含追踪容器即先失效
                i.InvalidateBindingsUnder(docName, el);   // M10 批②：绑定目标同构失效
                el->SetInnerRML(Rml::String(EscapeText(
                    i.ArenaStr(arena, arenaBytes, op.s2, "text"))));
            }
            break;
        case UiOpType::SetAttr:
            if (Rml::Element* el = i.ResolveKey(*d, docName,
                    i.ArenaStr(arena, arenaBytes, op.s1, "key"))) {
                const char* attr = i.ArenaStr(arena, arenaBytes, op.s2, "attr");
                const std::string val = i.ArenaStr(arena, arenaBytes, op.s3, "value");
                // src 的 GUID 直引协议随 M6（同 SetItems img 字段路径）
                el->SetAttribute(Rml::String(attr), Rml::String(
                    std::string(attr) == "src" && IsHex16(val) ? "guid:" + val : val));
            }
            break;
        case UiOpType::SetClass:
            if (Rml::Element* el = i.ResolveKey(*d, docName,
                    i.ArenaStr(arena, arenaBytes, op.s1, "key")))
                el->SetClass(Rml::String(i.ArenaStr(arena, arenaBytes, op.s2, "class")),
                             (op.flags & 1) != 0);
            break;
        case UiOpType::SetStyle:
            if (Rml::Element* el = i.ResolveKey(*d, docName,
                    i.ArenaStr(arena, arenaBytes, op.s1, "key")))
                el->SetProperty(Rml::String(i.ArenaStr(arena, arenaBytes, op.s2, "prop")),
                                Rml::String(i.ArenaStr(arena, arenaBytes, op.s3, "value")));
            break;
        case UiOpType::SetInnerRml:
            if (Rml::Element* el = i.ResolveKey(*d, docName,
                    i.ArenaStr(arena, arenaBytes, op.s1, "key"))) {
                i.InvalidateContainersUnder(docName, el); // #H3：子树含追踪容器即先失效
                i.InvalidateBindingsUnder(docName, el);   // M10 批②：绑定目标同构失效
                el->SetInnerRML(Rml::String(i.ArenaStr(arena, arenaBytes, op.s2, "rml")));
            }
            break;
        // M10 批②（ADR-023 D1/D3）：声明式绑定施加。attr 名在文档侧声明——引擎按
        // 绑定表 key→目标集施加；未命中/无该 kind 目标 = 响亮失败（bindMisses 计数）。
        // 施加次序铁律：先对全部同 kind 目标预失效（祖先目标的 SetInnerRML 会杀
        // 后代目标——预失效后幸存目标间无祖先关系，施加循环零悬挂）。
        case UiOpType::BindText: {
            const char* key = i.ArenaStr(arena, arenaBytes, op.s1, "key");
            const std::string val = i.ArenaStr(arena, arenaBytes, op.s2, "value");
            auto bit = d->binds.find(key);
            if (bit == d->binds.end()) {
                ++i.bindMisses;
                i.ContractFail("bind key '%s' 未在 '%s' 声明（data-lemon-bind 缺？）",
                               key, docName.c_str());
                break;
            }
            // 快照后预失效（同 key 目标间可能存在祖先关系——失效会改本容器，
            // 边遍历边改 = UB；预失效后幸存目标间无祖先关系，施加循环零悬挂）
            std::vector<Rml::Element*> els;
            for (const auto& t : bit->second)
                if (t.text) els.push_back(t.el);
            for (Rml::Element* el : els) i.InvalidateBindingsUnder(docName, el);
            bit = d->binds.find(key); // 预失效可能整键回收——重查
            bool hit = false;
            if (bit != d->binds.end())
                for (auto& t : bit->second) {
                    if (!t.text) continue;
                    i.InvalidateContainersUnder(docName, t.el); // 目标子树可含容器（#H3）
                    t.el->SetInnerRML(Rml::String(EscapeText(val)));
                    hit = true;
                }
            if (!hit) {
                ++i.bindMisses;
                i.ContractFail("bind key '%s' 无文本目标 @'%s'", key, docName.c_str());
            } else
                ++i.bindOps;
            break;
        }
        case UiOpType::BindAttr: {
            const char* key = i.ArenaStr(arena, arenaBytes, op.s1, "key");
            const std::string val = i.ArenaStr(arena, arenaBytes, op.s2, "value");
            auto bit = d->binds.find(key);
            if (bit == d->binds.end()) {
                ++i.bindMisses;
                i.ContractFail("bind key '%s' 未在 '%s' 声明（data-lemon-bind-attr 缺？）",
                               key, docName.c_str());
                break;
            }
            bool hit = false;
            for (auto& t : bit->second) {
                if (t.text) continue;
                // src 的 GUID 直引协议随 M6（SetAttr/SetItems 同族）
                t.el->SetAttribute(Rml::String(t.attr),
                                   Rml::String(t.attr == "src" && IsHex16(val)
                                                   ? "guid:" + val : val));
                hit = true;
            }
            if (!hit) {
                ++i.bindMisses;
                i.ContractFail("bind key '%s' 无属性目标 @'%s'", key, docName.c_str());
            } else
                ++i.bindOps;
            break;
        }
        case UiOpType::SetItems: {
            const uint32_t off = op.s3;
            if (off >= arenaBytes) {
                i.ContractFail("SetItems 行块偏移越界（off=%u bytes=%u）", off, arenaBytes);
                break;
            }
            i.SetItems(*d, docName, i.ArenaStr(arena, arenaBytes, op.s1, "container"),
                       i.ArenaStr(arena, arenaBytes, op.s2, "template"),
                       (const uint8_t*)(arena + off), op.i0, arenaBytes - off);
            break;
        }
        default:
            i.ContractFail("未知 op 类型 %u（线格式两侧不同步？）", (unsigned)op.type);
            break;
        }
    }
}

uint32_t UiSubsystem::DrainEvents(UiEventC* dst, uint32_t cap) {
    if (!impl_ || !dst || !cap) return 0;
    Impl& i = *impl_;
    const uint32_t n = (uint32_t)std::min<size_t>(i.events.size(), cap);
    // review 2026-10-02 #3：原实现恒拷 front()——多事件排水时队首被拷 n 份、
    // 其余 n-1 条静默丢失（RmlUi 复选框单击即同时产 Click+Change 两条）
    for (uint32_t k = 0; k < n; ++k) dst[k] = i.events[k];
    i.events.erase(i.events.begin(), i.events.begin() + n);
    return n;
}

uint32_t UiSubsystem::ContractErrorCount() const {
    return impl_ ? impl_->contractErrors : 0;
}

uint32_t UiSubsystem::DocumentLoadCount() const {
    return impl_ ? impl_->docLoads : 0;
}

bool UiSubsystem::WantsKeyboard() const {
    if (!impl_ || !impl_->ctx) return false;
    Rml::Element* f = impl_->ctx->GetFocusElement();
    if (!f) return false;
    const Rml::String& tag = f->GetTagName();
    return tag == "input" || tag == "textarea"; // 文本控件持有键盘（M7 让出）
}

bool UiSubsystem::AnyModalShown() const {
    if (!impl_) return false;
    for (const auto& [name, d] : impl_->docs)
        if (d.shown && d.modal) return true;
    return false;
}

uint32_t UiSubsystem::PendingEventCount() const {
    return impl_ ? (uint32_t)impl_->events.size() : 0;
}

const char* UiSubsystem::MouseCursorName() const {
    return impl_ ? impl_->sys.mouseCursor.c_str() : "";
}

// ------------------------------------------------------- 批③c：M7 输入 ----
void UiSubsystem::SetPointer(int x, int y, bool inside) {
    if (!impl_ || !impl_->ctx) return;
    Impl& i = *impl_;
    if (inside) {
        impl_->ctx->ProcessMouseMove(x, y, 0);
        i.pointerInside = true;
    } else if (i.pointerInside) {
        impl_->ctx->ProcessMouseLeave();
        i.pointerInside = false;
    }
}

void UiSubsystem::ProcessMouseButton(int btn, bool down) {
    if (!impl_ || !impl_->ctx) return;
    if (down) impl_->ctx->ProcessMouseButtonDown(btn, 0);
    else impl_->ctx->ProcessMouseButtonUp(btn, 0);
}

void UiSubsystem::ProcessKey(UiKey key, bool down) {
    if (!impl_ || !impl_->ctx) return;
    const Rml::Input::KeyIdentifier ki = MapKey(key);
    if (ki == Rml::Input::KI_UNKNOWN) return;
    if (down) impl_->ctx->ProcessKeyDown(ki, 0);
    else impl_->ctx->ProcessKeyUp(ki, 0);
}

void UiSubsystem::ProcessTextInput(const char* utf8) {
    if (!impl_ || !impl_->ctx || !utf8) return;
    impl_->ctx->ProcessTextInput(Rml::String(utf8));
}

void UiSubsystem::ProcessTextEditing(const char* utf8, int start, int length) {
    if (!impl_ || !utf8) return;
    impl_->ime.HandleTextEditing(utf8, start, length);
}

void UiSubsystem::SetImeRectTransform(float originX, float originY, float scaleX,
                                      float scaleY) {
    if (!impl_) return;
    impl_->sys.imeOx = originX;
    impl_->sys.imeOy = originY;
    impl_->sys.imeSx = scaleX;
    impl_->sys.imeSy = scaleY;
}

// ----------------------------------------------------------------- 帧 ----
void UiSubsystem::Update() {
    if (!impl_ || !impl_->ctx) return;
    if (impl_->reloadDocsNextUpdate) { // 设备丢失翌帧：图集/字体均已重建（见 Init 注记）
        impl_->reloadDocsNextUpdate = false;
        ReloadAllDocuments();
    }
    impl_->ctx->Update();
    impl_->UpdateHover(); // M9 S8：hover 边沿（GetHoverElement diff）
}

void UiSubsystem::Render(rhi::CommandList& cl, uint32_t rtW, uint32_t rtH, uint32_t vpX,
                         uint32_t vpY) {
    if (!impl_ || !impl_->ctx) return;
    Impl& i = *impl_;
    if (rtW != i.ctxW || rtH != i.ctxH) {
        i.ctxW = rtW;
        i.ctxH = rtH;
        i.ctx->SetDimensions(Rml::Vector2i((int)rtW, (int)rtH));
    }
    if (i.dpRefH > 0 && rtH > 0) { // 批③d-1：dp 比率随画布高走（窗口缩放时 UI 物理比例恒定）
        const float ratio = (float)rtH / (float)i.dpRefH;
        if (ratio != i.dpRatio) {
            i.dpRatio = ratio;
            i.ctx->SetDensityIndependentPixelRatio(ratio);
        }
    }
    i.backend->BeginFrame(cl, rtW, rtH, vpX, vpY);
    i.ctx->Render();
    i.backend->EndFrame();
}

const char* UiSubsystem::LoadedFontFamily() const {
    return impl_ ? impl_->fontFamily.c_str() : "";
}

// ------------------------------------------------------------- 冒烟探针 ----
bool UiSubsystem::TryGetElementText(const char* docName, const char* elementId, char* out,
                                    uint32_t cap) const {
    if (!impl_ || !out || !cap) return false;
    *out = '\0';
    auto it = impl_->docs.find(docName);
    if (it == impl_->docs.end() || !it->second.doc) return false;
    Rml::Element* el = it->second.doc->GetElementById(Rml::String(elementId));
    if (!el) return false;
    std::snprintf(out, cap, "%s", el->GetInnerRML().c_str());
    return true;
}

int UiSubsystem::ContainerItemCount(const char* docName, const char* containerId) const {
    if (!impl_) return -1;
    auto it = impl_->containers.find(std::string(docName) + "/" + containerId);
    return it == impl_->containers.end() ? -1 : (int)it->second.itemRoots.size();
}

bool UiSubsystem::TryGetItemCenter(const char* docName, const char* containerId,
                                   const char* itemKey, float* x, float* y) const {
    if (!impl_ || !x || !y) return false;
    auto it = impl_->containers.find(std::string(docName) + "/" + containerId);
    if (it == impl_->containers.end()) return false;
    auto row = it->second.itemRoots.find(itemKey);
    if (row == it->second.itemRoots.end()) return false;
    const Rml::Vector2f tl = row->second->GetAbsoluteOffset(Rml::BoxArea::Border);
    const Rml::Vector2f sz = row->second->GetBox().GetSize(Rml::BoxArea::Border);
    *x = tl.x + sz.x / 2;
    *y = tl.y + sz.y / 2;
    return true;
}

bool UiSubsystem::TryGetElementBox(const char* docName, const char* elementId, float* w,
                                   float* h, float* x, float* y) const {
    if (!impl_ || !w || !h) return false;
    auto it = impl_->docs.find(docName);
    if (it == impl_->docs.end() || !it->second.doc) return false;
    Rml::Element* el = it->second.doc->GetElementById(Rml::String(elementId));
    if (!el) return false;
    const Rml::Vector2f sz = el->GetBox().GetSize(Rml::BoxArea::Border);
    *w = sz.x;
    *h = sz.y;
    if (x || y) { // 批③d-2：绝对偏移（TryGetItemCenter 同款 idiom）
        const Rml::Vector2f tl = el->GetAbsoluteOffset(Rml::BoxArea::Border);
        if (x) *x = tl.x;
        if (y) *y = tl.y;
    }
    return true;
}

bool UiSubsystem::TryGetElementAttrF(const char* docName, const char* elementId,
                                     const char* attr, float* out) const {
    if (!impl_ || !out) return false;
    auto it = impl_->docs.find(docName);
    if (it == impl_->docs.end() || !it->second.doc) return false;
    Rml::Element* el = it->second.doc->GetElementById(Rml::String(elementId));
    if (!el) return false;
    // NaN 哨兵区分"属性缺席"（GetAttribute 缺席回默认值——0 会被误判）
    const float v = el->GetAttribute<float>(Rml::String(attr), NAN);
    if (std::isnan(v)) return false;
    *out = v;
    return true;
}

// ------------------------------------------------- 批②：绑定探针（ADR-023）----
uint32_t UiSubsystem::BindOpCount() const {
    return impl_ ? impl_->bindOps : 0;
}

uint32_t UiSubsystem::BindMissCount() const {
    return impl_ ? impl_->bindMisses : 0;
}

int UiSubsystem::BindingTargetCount(const char* docName) const {
    if (!impl_) return -1;
    auto it = impl_->docs.find(docName);
    if (it == impl_->docs.end()) return -1;
    int n = 0;
    for (const auto& [key, vec] : it->second.binds) n += (int)vec.size();
    return n;
}

// ---------------------------------------------- 批④：locale 表（ADR-023 D6）----
bool UiSubsystem::SetLocaleTable(std::vector<std::vector<std::string>> rows) {
    if (!impl_) return false;
    Impl& i = *impl_;
    if (rows.empty() || rows[0].empty()) {
        LEMON_ERROR("ui-locale: locale 表空（缺列头行）——整表拒（旧表保持）");
        return false;
    }
    // 列契约（D-1）：key 列 + ≥1 text_<locale> 列；缺 = 整表拒 + 红字（响亮）
    int kc = -1;
    uint32_t textCols = 0;
    const std::vector<std::string>& head = rows[0];
    for (size_t c = 0; c < head.size(); ++c) {
        if (head[c] == "key") kc = (int)c;
        else if (head[c].rfind("text_", 0) == 0) ++textCols;
    }
    if (kc < 0 || textCols == 0) {
        LEMON_ERROR("ui-locale: locale 表缺列（需 key 列 + text_<locale> 列族，实得 "
                    "%zu 列）——整表拒（旧表保持；约定见 06-Asset .tab locale 行）",
                    head.size());
        return false;
    }
    // 行级契约：重复 key = warn + 首行胜（RebuildTr emplace 语义）；key 空行 warn 跳过
    std::set<std::string> seen;
    for (size_t r = 1; r < rows.size(); ++r) {
        const auto& row = rows[r];
        const std::string& key = kc < (int)row.size() ? row[kc] : std::string();
        if (key.empty()) {
            LEMON_WARN("ui-locale: 表行 %zu key 空——跳过", r);
            continue;
        }
        if (!seen.insert(key).second)
            LEMON_WARN("ui-locale: 重复 key '%s'（行 %zu）——首行胜", key.c_str(), r);
    }
    i.localeRows = std::move(rows);
    i.trWarned.clear(); // 新表代 = 缺 key 重评估（恰一次闸按表代）
    i.trMisses = 0;
    i.RebuildTr();
    ReloadAllDocuments(); // 已装载文档按新表重翻译（无文档 = 零成本）
    return true;
}

void UiSubsystem::SetLocale(const char* localeName) {
    if (!impl_ || !localeName || !localeName[0]) return;
    Impl& i = *impl_;
    const std::string loc(localeName);
    if (loc == i.locale) return; // 同值 no-op（去重——C# 端 DedupSkip 外的引擎侧防线）
    if (i.LocaleColumn(loc) < 0) {
        // 未知语言 = WARN + 保持现值（编辑器 SetLanguage 先例，Localization.h）
        LEMON_WARN("ui-locale: 未知语言 '%s'（无 text_%s 列）——保持 '%s'", localeName,
                   localeName, i.locale.c_str());
        return;
    }
    i.locale = loc;
    i.RebuildTr();
    ReloadAllDocuments(); // 语言切换 = 全文档重灌（shown/modal/层序由恢复语义保持）
}

const char* UiSubsystem::Locale() const {
    return impl_ ? impl_->locale.c_str() : "";
}

uint32_t UiSubsystem::TrMissCount() const {
    return impl_ ? impl_->trMisses : 0;
}

// --------------------------------------------- 批⑤：调试走查探针（b0 §3.5）----
uint32_t UiSubsystem::DumpDocument(const char* docName) const {
    if (!impl_ || !docName || !docName[0]) {
        LEMON_WARN("ui-dump: 文档名空——走查拒绝");
        return 0;
    }
    auto it = impl_->docs.find(docName);
    if (it == impl_->docs.end() || !it->second.doc) {
        LEMON_WARN("ui-dump: 文档 '%s' 未装载——走查拒绝（响亮面）", docName);
        return 0;
    }
    // 深度优先走查（BuildBinds 同 idiom + 深度随行）。每元素一行 Info——
    // Console = 引擎日志（终端 + 编辑器 Console 面板双达；零渲染依赖）。
    std::vector<std::pair<Rml::Element*, int>> stack{{it->second.doc, 0}};
    uint32_t count = 0;
    std::string line, text;
    while (!stack.empty()) {
        auto [el, depth] = stack.back();
        stack.pop_back();
        ++count;
        line = "[ui-dump] ";
        line.append(static_cast<size_t>(depth) * 2, ' ');
        line += el->GetTagName().c_str();
        const Rml::String& id = el->GetId();
        if (!id.empty()) {
            line += "#";
            line += id.c_str();
        }
        const Rml::String classes = el->GetClassNames();
        if (!classes.empty()) {
            line += ".";
            line += classes.c_str();
        }
        text.clear();
        for (int ci = 0; ci < el->GetNumChildren(); ++ci) {
            Rml::Element* c = el->GetChild(ci);
            if (c->GetTagName() != "#text") continue;
            if (const auto* t = rmlui_dynamic_cast<Rml::ElementText*>(c))
                text += t->GetText().c_str();
        }
        if (!text.empty()) {
            line += " text='";
            line += text;
            line += "'";
        }
        LEMON_LOG("%s", line.c_str());
        for (int ci = 0; ci < el->GetNumChildren(); ++ci)
            if (el->GetChild(ci)->GetTagName() != "#text")
                stack.emplace_back(el->GetChild(ci), depth + 1);
    }
    LEMON_LOG("[ui-dump] doc='%s' elements=%u", docName, count);
    return count;
}

uint32_t UiSubsystem::DumpBindingDiagnostics() const {
    if (!impl_) return 0;
    // 逐在册文档行 + 全局计数行（数字 = 探针直读值——汇总与探针双源一致是
    // smoke-uibind S9 的机器断言口径）。
    uint32_t docs = 0;
    for (const auto& [name, d] : impl_->docs) {
        if (!d.doc) continue;
        ++docs;
        int n = 0;
        for (const auto& [key, vec] : d.binds) n += (int)vec.size();
        LEMON_LOG("[ui-binddiag] doc='%s' targets=%d", name.c_str(), n);
    }
    LEMON_LOG("[ui-binddiag] ops=%u miss=%u contract=%u trMiss=%u pending=%u loads=%u",
              impl_->bindOps, impl_->bindMisses, impl_->contractErrors,
              impl_->trMisses, (uint32_t)impl_->events.size(), impl_->docLoads);
    return docs;
}

void UiSubsystem::SetDpReferenceHeight(uint32_t refH) {
    if (!impl_) return;
    impl_->dpRefH = refH;
    if (refH == 0 && impl_->dpRatio != 1.0f) {
        // #73：改回 0 = 不缩放契约（px=dp）——旧比率须复位，否则 ctx 挂着旧缩放
        impl_->dpRatio = 1.0f;
        if (impl_->ctx) impl_->ctx->SetDensityIndependentPixelRatio(1.0f);
    }
}

uint32_t UiSubsystem::DpReferenceHeight() const {
    return impl_ ? impl_->dpRefH : 0;
}

float UiSubsystem::DpRatio() const {
    return impl_ ? impl_->dpRatio : 1.0f;
}

} // namespace lemon::ui
