// Lemon 编辑器 — --smoke-uiloc 冒烟（M10 批④，ADR-023 D6 引擎面）：
// locale 表直喂（SetLocaleTable）+ 内存夹具文档（{{tr:key}} token 族）→ 装载期
// 替换断言 → SetLocale op（ApplyOps 直驱）全文档重灌**正向断言**（DOM 文本确实
// 变了）→ 缺 key 回退原文 + warn 恰一次（TrMissCount 同闸）→ 同值去重/未知语言
// 保持 → 坏表整表拒/空表全回退 → 切回 zh 闭环。无 Play 无像素——DOM 探针即断言
// 源（TryGetElementText 同族，批③c/批② 先例）。C# 镜像面（Localization.Tr/+
// UI.SetLocale 编码）= D-7 改道说明：复用 Lemon.Table 既有导出（script-tests 既有
// 覆盖），本冒烟承载引擎全链机器证 + smoke-uikit 增断言承载编辑器喂表联动。
#include "App/EditorApp.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "Core/Log.h"
#include "Ui/UiBridge.h"
#include "Ui/UiSubsystem.h"

namespace lemon::editor {
namespace {

constexpr const char* kDoc = "Assets/UI/loc-fixture.rml";

// 夹具（token 族齐全）：
//   * t1 = 纯 token；t2 = 前缀+token+后缀混排（token 级替换正证）；
//   * t3 = 缺 key（回退原文 token + warn 恰一次）；
//   * t4 = 无 token（零接触）；t5 = {{x}} 无 tr: 前缀反例（SetItems class 占位
//     不相交面——b0"两机制不重叠"反例钉板）。
constexpr const char* kRml = R"RML(<rml>
<head><title>loc-fixture</title>
<style>
#root { position: absolute; display: block; left: 0dp; top: 0dp; }
.loc-row { display: block; }
</style>
</head>
<body>
<div id="root">
  <span id="t1" class="loc-row">{{tr:ui.start}}</span>
  <span id="t2" class="loc-row">前缀 {{tr:ui.start}} 后缀</span>
  <span id="t3" class="loc-row">{{tr:ui.missing}}</span>
  <span id="t4" class="loc-row">无 token 原文</span>
  <span id="t5" class="loc-row">{{x}} 保持</span>
</div>
</body>
</rml>)RML";

// locale 表（列约定 key,text_zh,text_en——D-1；好表/坏表/空表三档）
std::vector<std::vector<std::string>> GoodTable() {
    return {{"key", "text_zh", "text_en"},
            {"ui.start", "开始", "Start"},
            {"ui.extra", "备用", "Extra"}};
}
std::vector<std::vector<std::string>> BadTable() { // 缺 text_* 列族（整表拒）
    return {{"key", "label"}, {"a", "b"}};
}
std::vector<std::vector<std::string>> EmptyTable() { // 仅列头（合法零翻译）
    return {{"key", "text_zh", "text_en"}};
}

struct UilocState {
    bool ran = false;
    std::string fail;
    int stage = 0;
};
UilocState g_uiloc;

#define UILOC_EXPECT(cond, msg)                                                      \
    do {                                                                             \
        ++g_uiloc.stage;                                                             \
        if (!(cond)) {                                                               \
            if (!g_uiloc.fail.empty()) g_uiloc.fail += "; ";                         \
            g_uiloc.fail += "[" + std::to_string(g_uiloc.stage) + "] " msg;         \
            LEMON_ERROR("smoke-uiloc: 断言 %d 失败：%s", g_uiloc.stage, msg);        \
        }                                                                            \
    } while (0)

// SetLocale op 直驱（全局 op——s0=locale、strCount=1；doc 位放 locale 串）
void ApplySetLocale(ui::UiSubsystem& ui, const char* locale) {
    char arena[64];
    uint32_t len = 0;
    const uint32_t at = len;
    const size_t n = std::strlen(locale) + 1;
    std::memcpy(arena + len, locale, n);
    len += (uint32_t)n;
    ui::UiOpC op{};
    op.type = (uint8_t)ui::UiOpType::SetLocale;
    op.strCount = 1;
    op.s0 = at;
    ui.ApplyOps(&op, 1, arena, len);
}

// 事件 kinds 排空断言（重灌三连 Unloaded→Loaded→Reloaded——批② S6 口径）
bool DrainKinds(ui::UiSubsystem& ui, std::initializer_list<int> want) {
    ui::UiEventC evs[16] = {};
    const uint32_t n = ui.DrainEvents(evs, 16);
    if (n != want.size()) return false;
    uint32_t i = 0;
    for (int w : want)
        if (evs[i++].kind != (uint8_t)w) return false;
    return true;
}

bool TextIs(ui::UiSubsystem& ui, const char* id, const char* want) {
    char buf[96] = {};
    return ui.TryGetElementText(kDoc, id, buf, sizeof buf) &&
           std::strcmp(buf, want) == 0;
}

} // namespace

// ---- 帧挂点：f5 单帧跑全阶段（表契约/替换/重灌正向/恰一次/去重/回退链/闭环）----
void EditorApp::SmokeUilocFrame(uint64_t frame) {
    if (frame != 5 || g_uiloc.ran || !gameUi_) return;
    g_uiloc.ran = true;
    ui::UiSubsystem& ui = *gameUi_;

    const uint32_t contractBase = ui.ContractErrorCount();

    // ---- S1 表装载 + 列契约 ----
    UILOC_EXPECT(ui.SetLocaleTable(GoodTable()), "S1 好表装载");
    UILOC_EXPECT(std::strcmp(ui.Locale(), "zh") == 0, "S1 缺省 locale zh");
    UILOC_EXPECT(!ui.SetLocaleTable(BadTable()), "S1 缺 text_* 列整表拒");
    UILOC_EXPECT(ui.ContractErrorCount() == contractBase,
                 "S1 列契约红字不进契约错计数（warn 家族）");

    // ---- S2 装载 token 文档 + 替换（zh）----
    UILOC_EXPECT(ui.LoadDocumentFromMemory(kDoc, kRml), "S2 夹具文档装载");
    UILOC_EXPECT(ui.ShowDocument(kDoc, true, /*modal=*/true),
                 "S2 模态显示（重灌保持断言底座）");
    UILOC_EXPECT(TextIs(ui, "t1", "开始"), "S2 t1 纯 token 替换 zh");
    UILOC_EXPECT(TextIs(ui, "t2", "前缀 开始 后缀"), "S2 t2 前缀混排替换 zh");
    UILOC_EXPECT(TextIs(ui, "t3", "{{tr:ui.missing}}"),
                 "S2 t3 缺 key 回退原文（token 保留）");
    UILOC_EXPECT(TextIs(ui, "t4", "无 token 原文"), "S2 t4 无 token 零接触");
    UILOC_EXPECT(TextIs(ui, "t5", "{{x}} 保持"),
                 "S2 t5 无 tr: 前缀 {{}} 不碰（SetItems 占位不相交反例）");
    UILOC_EXPECT(ui.TrMissCount() == 1, "S2 缺 key 恰一次（TrMissCount 同闸）");
    UILOC_EXPECT(ui.PendingEventCount() == 1 && DrainKinds(ui, {6}),
                 "S2 DocumentLoaded 事件恰 1（装载信号——排空再断重灌三连）");

    // ---- S3 SetLocale op → 全文档重灌（正向断言：DOM 文本确实变了）----
    ApplySetLocale(ui, "en");
    UILOC_EXPECT(TextIs(ui, "t1", "Start"), "S3 t1 en 正向变更");
    UILOC_EXPECT(TextIs(ui, "t2", "前缀 Start 后缀"), "S3 t2 混排 en 正向变更");
    UILOC_EXPECT(ui.IsDocumentShown(kDoc) && ui.AnyModalShown(),
                 "S3 重灌后 shown/modal 保持（层序恢复语义）");
    UILOC_EXPECT(ui.TrMissCount() == 1, "S3 en 重解析同缺 key 不重计（恰一次）");
    UILOC_EXPECT(ui.PendingEventCount() == 3, "S3 重灌事件恰 3");
    UILOC_EXPECT(DrainKinds(ui, {5, 6, 4}),
                 "S3 重灌事件三连 Unloaded→Loaded→Reloaded 恰序");

    // ---- S4 同值去重 + 未知语言保持 ----
    const uint32_t ev2 = ui.PendingEventCount();
    ApplySetLocale(ui, "en");
    UILOC_EXPECT(ui.PendingEventCount() == ev2,
                 "S4 同值 SetLocale no-op（引擎侧去重防线）");
    ApplySetLocale(ui, "xx");
    UILOC_EXPECT(ui.PendingEventCount() == ev2 && TextIs(ui, "t1", "Start"),
                 "S4 未知语言 WARN 保持现值");

    // ---- S5 坏表拒收旧表保持 + 空表全回退 ----
    UILOC_EXPECT(!ui.SetLocaleTable(BadTable()), "S5 坏表整表拒");
    UILOC_EXPECT(TextIs(ui, "t1", "Start"), "S5 拒收后旧表保持");
    UILOC_EXPECT(ui.SetLocaleTable(EmptyTable()), "S5 空表（仅列头）合法装载");
    UILOC_EXPECT(TextIs(ui, "t1", "{{tr:ui.start}}") &&
                     TextIs(ui, "t3", "{{tr:ui.missing}}"),
                 "S5 零翻译直通（全 token 回退原文）");
    UILOC_EXPECT(ui.TrMissCount() == 2,
                 "S5 新表代重评估（ui.start/ui.missing 各恰一次重计）");

    // ---- S6 表回喂 + 切回 zh 闭环 ----
    UILOC_EXPECT(ui.SetLocaleTable(GoodTable()), "S6 好表回喂");
    UILOC_EXPECT(TextIs(ui, "t1", "Start"), "S6 回喂按当前 locale en 生效");
    ApplySetLocale(ui, "zh");
    UILOC_EXPECT(TextIs(ui, "t1", "开始"), "S6 切回 zh 闭环");
    UILOC_EXPECT(ui.IsDocumentShown(kDoc), "S6 闭环后 shown 保持");

    // ---- S7 清场 ----
    UILOC_EXPECT(ui.UnloadDocument(kDoc) && !ui.HasDocument(kDoc), "S7 夹具清场");
}

// ---- 裁决（Run 尾只读聚合）----
bool EditorApp::SmokeUilocVerdict() {
    if (!g_uiloc.ran) {
        LEMON_ERROR("smoke-uiloc: 阶段未执行（gameUi_ 缺席？）=> FAIL");
        return false;
    }
    if (!g_uiloc.fail.empty()) {
        LEMON_ERROR("smoke-uiloc: %d 项断言失败：%s", g_uiloc.stage,
                    g_uiloc.fail.c_str());
        std::printf("smoke-uiloc: %d assertions FAILED => FAIL\n", g_uiloc.stage);
        return false;
    }
    std::printf("smoke-uiloc: %d assertions => OK（列契约/token 替换/SetLocale 重灌"
                "正向/缺 key 恰一次/同值去重/回退链/zh 闭环——引擎面全链；C# 镜像 = "
                "Lemon.Table 既有面 + smoke-uikit 喂表联动断言）\n",
                g_uiloc.stage);
    return true;
}

} // namespace lemon::editor
