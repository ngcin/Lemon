// Lemon 编辑器 — --smoke-uibind 冒烟（M10 批②，ADR-023 D2/D3/D4 引擎面）：
// 内存夹具文档（绑定声明 + ui-template 反例 + 重复 key 反例）→ C++ 直驱 ApplyOps
// （BindText/BindAttr/SetText/SetItems）→ UiSubsystem 探针断言（建表目标数/文本/
// 属性施加/未命中响亮恰 N/#H3 失效/热重载重建/装载卸载事件）。无 Play/无像素
// 断言——DOM 探针即断言源（TryGetElementText/AttrF 同族，批③c 先例）。
// C# 注册表面（逐 key 去重/park/resume/重绑）= script-tests TestUiBind 捕获钩子
// 全链（九相位）——两层拼合 = 批② 全链机器证；"稳态帧 op=0"判据在 C# 模型级
// （引擎不设 Bind 去重——push 语义去重归产出者），TestUiBind f2 已证。
// 批⑤ 扩 S9：Dump 走查探针一致性（DumpDocument vs TryGetElementText 双源逐字节）
// + 绑定诊断汇总（DumpBindingDiagnostics 行内数字 vs stats 探针直读双源）——
// M10.md §2 ⑤ 行出口判据机器面（b0 §3.5）。
#include "App/EditorApp.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "Core/Log.h"
#include "Tooling/EditorLog.h"
#include "Ui/UiBridge.h"
#include "Ui/UiSubsystem.h"

namespace lemon::editor {
namespace {

constexpr const char* kDoc = "Assets/UI/bind-fixture.rml";

// 夹具（D2/D4 反例齐全）：
//   * hp-text（文本绑定 hp）+ hp-bar（属性绑定 value|hpv, max|hpmax——逗号分隔
//     多对 + 段前空格 trim 面）；
//   * sub 在 box 内（#H3 失效面：SetText 打 box 销毁子树 → sub 条目摘除）；
//   * rows 容器 + ui-template 原型带 data-lemon-bind（D4：模板子树不入表——
//     克隆行携带的 bind 属性 = inert）；
//   * dupA/dupB 同 key "dup"（建表期响亮反例——恰 1 契约错，③c"恰 N 已知反例"
//     口径，其余零容忍）。
constexpr const char* kRml = R"RML(<rml>
<head><title>bind-fixture</title>
<style>
#root { position: absolute; display: block; left: 0dp; top: 0dp; }
.hud-row { display: block; }
</style>
</head>
<body>
<div id="root">
  <span id="hp-text" data-lemon-bind="hp"/>
  <progress id="hp-bar" max="100" data-lemon-bind-attr="value|hpv, max|hpmax"/>
  <div id="box">
    <span id="sub" data-lemon-bind="sub"/>
  </div>
  <div id="rows" class="hud-row">
    <ui-template data-name="row"><div data-lemon-bind="tplbind" data-field="name"/></ui-template>
  </div>
  <span id="dupA" data-lemon-bind="dup"/>
  <span id="dupB" data-lemon-bind="dup"/>
</div>
</body>
</rml>)RML";

// C++ 直驱 op 装配（arena = NUL 终止串池，UiBridge.h 契约）
struct OpBuf {
    char arena[1024];
    uint32_t len = 0;
    uint32_t Put(const char* s) {
        const uint32_t at = len;
        const size_t n = std::strlen(s) + 1;
        std::memcpy(arena + len, s, n);
        len += (uint32_t)n;
        return at;
    }
    ui::UiOpC Make(ui::UiOpType t, uint8_t strCount, const char* doc, const char* a,
                   const char* b = nullptr, const char* c = nullptr) {
        ui::UiOpC op{};
        op.type = (uint8_t)t;
        op.strCount = strCount;
        op.s0 = Put(doc);
        op.s1 = a ? Put(a) : 0;
        op.s2 = b ? Put(b) : 0;
        op.s3 = c ? Put(c) : 0;
        return op;
    }
};

// T2 微验证重型夹具（500 元素级；withBinds = 每元素携带 data-lemon-bind）——
// 带绑定/不带绑定两文档同构互照，Δ 装载耗时 = 绑定建表走查上界（属性解析增量
// 占比小、且 Δ<1ms 过判则真建表必然更小——宁严勿松口径）
std::string GenHeavyRml(bool withBinds) {
    std::string s = "<rml><head><style>#h { display: block; }</style></head><body><div id=\"h\">";
    char row[128];
    for (int i = 0; i < 500; ++i) {
        if (withBinds)
            std::snprintf(row, sizeof row, "<span id=\"e%d\" data-lemon-bind=\"k%d\"/>", i, i);
        else
            std::snprintf(row, sizeof row, "<span id=\"e%d\"/>", i);
        s += row;
    }
    s += "</div></body></rml>";
    return s;
}

struct UibindState {
    bool ran = false;
    std::string fail;
    int stage = 0;
};
UibindState g_uibind;

#define UIBIND_EXPECT(cond, msg)                                                     \
    do {                                                                             \
        ++g_uibind.stage;                                                            \
        if (!(cond)) {                                                               \
            if (!g_uibind.fail.empty()) g_uibind.fail += "; ";                       \
            g_uibind.fail += "[" + std::to_string(g_uibind.stage) + "] " msg;        \
            LEMON_ERROR("smoke-uibind: 断言 %d 失败：%s", g_uibind.stage, msg);       \
        }                                                                            \
    } while (0)

// SetItems 行块（u8 keyLen|key|u16 fieldCount|(u8 nlen|u16 vlen|val)*，LE）
void PutRowBlock(char* dst, uint32_t cap, uint32_t& len) {
    auto put8 = [&](uint8_t v) { dst[len++] = (char)v; };
    auto put16 = [&](uint16_t v) {
        put8((uint8_t)(v & 0xFF));
        put8((uint8_t)(v >> 8));
    };
    auto putStr = [&](const char* s) {
        const uint8_t n = (uint8_t)std::strlen(s);
        put8(n);
        std::memcpy(dst + len, s, n);
        len += n;
    };
    auto putField = [&](const char* n, const char* v) {
        putStr(n);
        const uint16_t vl = (uint16_t)std::strlen(v);
        put16(vl);
        std::memcpy(dst + len, v, vl);
        len += vl;
    };
    putStr("r1");
    put16(1);
    putField("name", "行一");
    putStr("r2");
    put16(1);
    putField("name", "行二");
    (void)cap;
}

} // namespace

// ---- 帧挂点：f5 单帧跑全阶段（装载/施加/未命中/#H3/SetItems/热重载/卸载事件）----
void EditorApp::SmokeUibindFrame(uint64_t frame) {
    if (frame != 5 || g_uibind.ran || !gameUi_) return;
    g_uibind.ran = true;
    ui::UiSubsystem& ui = *gameUi_;

    const uint32_t contractBase = ui.ContractErrorCount();
    const uint32_t opBase = ui.BindOpCount();
    const uint32_t missBase = ui.BindMissCount();
    const uint32_t evBase = ui.PendingEventCount();

    // ---- S1 装载 + 建表（D2/D3/D4）----
    UIBIND_EXPECT(ui.LoadDocumentFromMemory(kDoc, kRml), "S1 夹具文档装载");
    UIBIND_EXPECT(ui.HasDocument(kDoc), "S1 文档在册");
    // 目标集 = hp + hpv + hpmax + sub + dupA + dupB = 6；tplbind（模板子树）排除
    UIBIND_EXPECT(ui.BindingTargetCount(kDoc) == 6,
                  "S1 建表目标数 6（ui-template 子树排除 + dup 重复仍全录）");
    UIBIND_EXPECT(ui.ContractErrorCount() == contractBase + 1,
                  "S1 重复 key 建表期响亮恰 1（③c 恰 N 反例口径）");
    UIBIND_EXPECT(ui.PendingEventCount() == evBase + 1,
                  "S1 DocumentLoaded 事件恰 1");

    // ---- S2 施加（BindText/BindAttr）----
    OpBuf ob;
    ui::UiOpC ops2[5] = {
        ob.Make(ui::UiOpType::BindText, 3, kDoc, "hp", "42/100"),
        ob.Make(ui::UiOpType::BindAttr, 3, kDoc, "hpv", "42"),
        ob.Make(ui::UiOpType::BindAttr, 3, kDoc, "hpmax", "100"),
        ob.Make(ui::UiOpType::BindText, 3, kDoc, "sub", "ready"),
        ob.Make(ui::UiOpType::BindText, 3, kDoc, "dup", "dupval"),
    };
    ui.ApplyOps(ops2, 5, ob.arena, ob.len);
    char buf[64] = {};
    UIBIND_EXPECT(ui.TryGetElementText(kDoc, "hp-text", buf, sizeof buf) &&
                      std::strcmp(buf, "42/100") == 0,
                  "S2 BindText hp → hp-text 文本施加");
    float v = 0;
    UIBIND_EXPECT(ui.TryGetElementAttrF(kDoc, "hp-bar", "value", &v) && v == 42,
                  "S2 BindAttr hpv → progress value=42");
    UIBIND_EXPECT(ui.TryGetElementAttrF(kDoc, "hp-bar", "max", &v) && v == 100,
                  "S2 BindAttr hpmax → progress max=100（逗号多对第二段）");
    UIBIND_EXPECT(ui.TryGetElementText(kDoc, "dupA", buf, sizeof buf) &&
                      std::strcmp(buf, "dupval") == 0 &&
                      ui.TryGetElementText(kDoc, "dupB", buf, sizeof buf) &&
                      std::strcmp(buf, "dupval") == 0,
                  "S2 重复 key 双目标全施加（响亮不拦生效）");
    UIBIND_EXPECT(ui.BindOpCount() == opBase + 5, "S2 BindOpCount 累计 5");
    UIBIND_EXPECT(ui.BindMissCount() == missBase, "S2 尚未失手");

    // ---- S3 未命中反例（恰 2）----
    OpBuf ob3;
    ui::UiOpC ops3[2] = {
        ob3.Make(ui::UiOpType::BindText, 3, kDoc, "nosuch", "x"),
        ob3.Make(ui::UiOpType::BindAttr, 3, kDoc, "sub", "x"), // sub 仅 text 目标
    };
    ui.ApplyOps(ops3, 2, ob3.arena, ob3.len);
    UIBIND_EXPECT(ui.BindMissCount() == missBase + 2,
                  "S3 未命中响亮恰 2（key 无声明 / kind 不匹配）");
    UIBIND_EXPECT(ui.BindOpCount() == opBase + 5, "S3 失手不计入 BindOpCount");

    // ---- S4 #H3 同构失效：SetText 打 box → 子树内 sub 条目摘除 ----
    OpBuf ob4;
    ui::UiOpC ops4[1] = {ob4.Make(ui::UiOpType::SetText, 3, kDoc, "box", "gone")};
    ui.ApplyOps(ops4, 1, ob4.arena, ob4.len);
    UIBIND_EXPECT(ui.BindingTargetCount(kDoc) == 5,
                  "S4 SetText 破坏 box → sub 条目前置摘除（#H3 同构）");
    OpBuf ob4b;
    ui::UiOpC ops4b[1] = {ob4b.Make(ui::UiOpType::BindText, 3, kDoc, "sub", "x")};
    ui.ApplyOps(ops4b, 1, ob4b.arena, ob4b.len);
    UIBIND_EXPECT(ui.BindMissCount() == missBase + 3,
                  "S4 摘除后 re-bind = 未命中（悬 UAF 面关闭）");

    // ---- S5 SetItems 模板克隆（D4：克隆行 bind 属性 inert）----
    static char rows[256];
    uint32_t rowsLen = 0;
    PutRowBlock(rows, sizeof rows, rowsLen);
    OpBuf ob5;
    ui::UiOpC op5{};
    op5.type = (uint8_t)ui::UiOpType::SetItems;
    op5.strCount = 4;
    op5.s0 = ob5.Put(kDoc);
    op5.s1 = ob5.Put("rows");
    op5.s2 = ob5.Put("row");
    op5.i0 = 2;
    std::memcpy(ob5.arena + ob5.len, rows, rowsLen);
    op5.s3 = ob5.len; // 行块偏移（UiBridge.h 契约：arena 内自描述块）
    ob5.len += rowsLen;
    ui.ApplyOps(&op5, 1, ob5.arena, ob5.len);
    UIBIND_EXPECT(ui.ContainerItemCount(kDoc, "rows") == 2,
                  "S5 SetItems 克隆 2 行");
    UIBIND_EXPECT(ui.BindingTargetCount(kDoc) == 5,
                  "S5 克隆行 bind 属性 inert（不入表——D4）");

    // ---- S6 热重载：绑定表重建 + Reloaded/Loaded/Unloaded 事件 ----
    const uint32_t evBeforeReload = ui.PendingEventCount();
    UIBIND_EXPECT(ui.ReloadDocument(kDoc), "S6 热重载成功");
    UIBIND_EXPECT(ui.BindingTargetCount(kDoc) == 6, "S6 绑定表重建（6 目标）");
    UIBIND_EXPECT(ui.ContractErrorCount() == contractBase + 5,
                  "S6 重建期重复 key 响亮再现（累计 base+5：dup×2 建表 + miss×3 施加）");
    UIBIND_EXPECT(ui.PendingEventCount() == evBeforeReload + 3,
                  "S6 重载事件三连 Unloaded→Loaded→Reloaded（park/resume/作废驱动）");
    OpBuf ob6;
    ui::UiOpC op6[1] = {ob6.Make(ui::UiOpType::BindText, 3, kDoc, "hp",
                                 "after-reload")};
    ui.ApplyOps(op6, 1, ob6.arena, ob6.len);
    UIBIND_EXPECT(ui.TryGetElementText(kDoc, "hp-text", buf, sizeof buf) &&
                      std::strcmp(buf, "after-reload") == 0,
                  "S6 重建表上绑定照常生效");

    // ---- S7 卸载事件（C# park 面）----
    const uint32_t evBeforeUnload = ui.PendingEventCount();
    UIBIND_EXPECT(ui.UnloadDocument(kDoc), "S7 卸载");
    UIBIND_EXPECT(!ui.HasDocument(kDoc), "S7 文档逐出");
    UIBIND_EXPECT(ui.BindingTargetCount(kDoc) == -1, "S7 绑定表随文档销亡");
    UIBIND_EXPECT(ui.PendingEventCount() == evBeforeUnload + 1,
                  "S7 DocumentUnloaded 事件恰 1（park 驱动信号）");

    // ---- S8 T2 微验证（批⓪ §4 判据钉 09）：500 元素级建表成本 <1ms ----
    // 同构两文档（带/不带绑定声明）各装载计时，Δ = 建表走查上界（属性解析
    // 增量占比小——Δ 过判则真建表必然更小）。表内存算术面 = 500 键 ×（键串 +
    // 单目标）≈ 数十 KB <64KiB 硬闸（ADR-008 口径），随 DevLog 登记实测
    constexpr const char* kOn = "Assets/UI/bind-heavy-on.rml";
    constexpr const char* kOff = "Assets/UI/bind-heavy-off.rml";
    const std::string heavyOn = GenHeavyRml(true);
    const std::string heavyOff = GenHeavyRml(false);
    const auto t0 = std::chrono::steady_clock::now();
    UIBIND_EXPECT(ui.LoadDocumentFromMemory(kOn, heavyOn.c_str()), "S8 带绑定文档装载");
    const auto t1 = std::chrono::steady_clock::now();
    UIBIND_EXPECT(ui.LoadDocumentFromMemory(kOff, heavyOff.c_str()),
                  "S8 无绑定同构文档装载");
    const auto t2 = std::chrono::steady_clock::now();
    const double msOn =
        std::chrono::duration<double, std::milli>(t1 - t0).count();
    const double msOff =
        std::chrono::duration<double, std::milli>(t2 - t1).count();
    const double delta = msOn - msOff; // 上界口径（解析增量在 Δ 内）
    UIBIND_EXPECT(ui.BindingTargetCount(kOn) == 500,
                  "S8 建表目标数 500（逐元素一 key）");
    UIBIND_EXPECT(delta < 1.0, "S8 T2 建表走查 Δ <1ms（500 元素级，批⓪ 判据）");
    std::printf("[t2] 500el bind-build Δ=%.3fms (on=%.3f off=%.3f) —— 批⓪ T2 判据 "
                "<1ms；表内存 ≈500 键×(键串+单目标) 数十 KB <64KiB 算术面\n",
                delta, msOn, msOff);
    UIBIND_EXPECT(ui.UnloadDocument(kOn) && ui.UnloadDocument(kOff),
                  "S8 重型夹具清场");

    // ---- S9 Dump 一致性 + 绑定诊断汇总（批⑤ b0 §3.5——出口判据机器面）----
    // Dump 走查探针与 TryGetElementText 族双源对账（纯文本域 GetInnerRML 序列化态
    // == 原文，批④ 先例）；诊断汇总行与 stats 探针直读双源对账。
    constexpr const char* kDumpDoc = "Assets/UI/dump-fixture.rml";
    constexpr const char* kDumpRml =
        "<rml><head><style>#root { display: block; } .row { display: block; }"
        "</style></head><body>"
        "<div id=\"root\" class=\"treeroot\">"
        "<span id=\"a\">hp 42</span>"
        "<div id=\"b\" class=\"row\"><span id=\"c\">sub text</span></div>"
        "<span id=\"d\" data-lemon-bind=\"d1\"/>"
        "</div></body></rml>";
    UIBIND_EXPECT(ui.LoadDocumentFromMemory(kDumpDoc, kDumpRml), "S9 dump 夹具装载");
    // 捕获 sink（原装配 = EditorLogRing::SinkThunk + log_，EditorApp.cpp Init 期；
    // 还原漏 = 日志环哑火——先存参后还参，硬编码还原非读取还原：Log.h 无 getter）
    std::vector<std::pair<int, std::string>> capLines;
    constexpr LogSink kCapture = [](LogLevel lv, const char* msg, void* ud) {
        static_cast<std::vector<std::pair<int, std::string>>*>(ud)->emplace_back(
            (int)lv, msg);
    };
    auto findLine = [&](const char* needle) -> const std::string* {
        for (const auto& [lv, s] : capLines)
            if (s.find(needle) != std::string::npos) return &s;
        return nullptr;
    };
    auto textField = [&](const std::string& line) -> std::string {
        const size_t p = line.find(" text='");
        if (p == std::string::npos) return {};
        const size_t e = line.find('\'', p + 7);
        return e == std::string::npos ? std::string{} : line.substr(p + 7, e - p - 7);
    };

    SetLogSink(kCapture, &capLines);
    const uint32_t dumped = ui.DumpDocument(kDumpDoc);
    SetLogSink(&EditorLogRing::SinkThunk, &log_); // 还原（EditorApp 装配原参）
    // 元素计 6 = body（RmlUi 文档包裹层）+ root/a/b/c/d；#text 节点不入计数不入行
    UIBIND_EXPECT(dumped == 6, "S9.1 元素总数 6（body 包裹层 + root/a/b/c/d——#text 不计）");
    if (const std::string* h = findLine("doc='Assets/UI/dump-fixture.rml' elements=6"))
        UIBIND_EXPECT(h->rfind("[ui-dump] doc=", 0) == 0, "S9.1 头行计数与返回一致");
    else
        UIBIND_EXPECT(false, "S9.1 头行 elements=6 在输出中");
    // 9.2 逐 id 一致性（行内 text 字段 == 探针读回——出口判据本体；行串含缩进
    // = 深度断言合一：body 0 / root 2 / a·b·d 4 / c 6 空格）
    char probe[64] = {};
    const bool aOk = ui.TryGetElementText(kDumpDoc, "a", probe, sizeof probe);
    if (const std::string* la = findLine("span#a"))
        UIBIND_EXPECT(aOk && *la == "[ui-dump]     span#a text='hp 42'" &&
                          textField(*la) == probe,
                      "S9.2 #a 行 text == TryGetElementText 读回（逐字节）");
    else
        UIBIND_EXPECT(false, "S9.2 #a 行在输出中");
    const bool cOk = ui.TryGetElementText(kDumpDoc, "c", probe, sizeof probe);
    if (const std::string* lc = findLine("span#c"))
        UIBIND_EXPECT(cOk && *lc == "[ui-dump]       span#c text='sub text'" &&
                          textField(*lc) == probe,
                      "S9.2 #c 行 text == 探针读回 + 深度缩进 6 空格（嵌套面）");
    else
        UIBIND_EXPECT(false, "S9.2 #c 行在输出中");
    UIBIND_EXPECT(findLine("span#d") != nullptr && findLine("span#d")->find(" text=") ==
                                                   std::string::npos,
                  "S9.3 无文本元素行无 text 字段（#d 绑定声明行）");
    UIBIND_EXPECT(findLine("div#b.row") != nullptr, "S9.3 class 面入行（.row）");
    // 9.4 阴例：未装载文档 = 0 + warn（响亮面）
    capLines.clear();
    SetLogSink(kCapture, &capLines);
    const uint32_t missDump = ui.DumpDocument("no-such-doc");
    SetLogSink(&EditorLogRing::SinkThunk, &log_);
    UIBIND_EXPECT(missDump == 0 && findLine("ui-dump: 文档 'no-such-doc' 未装载") !=
                                       nullptr,
                  "S9.4 查无文档 = 0 + warn 响亮");

    // 9.5/9.6 诊断汇总（行内数字 == stats 探针直读——双源一致）
    const int targetsProbe = ui.BindingTargetCount(kDumpDoc);
    const uint32_t oProbe = ui.BindOpCount(), mProbe = ui.BindMissCount(),
                   cProbe = ui.ContractErrorCount(), tProbe = ui.TrMissCount(),
                   pProbe = ui.PendingEventCount(), lProbe = ui.DocumentLoadCount();
    capLines.clear();
    SetLogSink(kCapture, &capLines);
    const uint32_t docsDumped = ui.DumpBindingDiagnostics();
    SetLogSink(&EditorLogRing::SinkThunk, &log_);
    UIBIND_EXPECT(docsDumped >= 1, "S9.5 诊断汇总覆盖在册文档（≥1）");
    if (const std::string* dl = findLine("doc='Assets/UI/dump-fixture.rml' targets="))
        UIBIND_EXPECT(dl->find("targets=" + std::to_string(targetsProbe)) !=
                          std::string::npos &&
                          targetsProbe == 1,
                      "S9.5 逐文档 targets= == BindingTargetCount 直读（1）");
    else
        UIBIND_EXPECT(false, "S9.5 dump 夹具文档行在输出中");
    {
        unsigned o = 0, m = 0, c = 0, t = 0, p = 0, l = 0;
        const std::string* gl = findLine("[ui-binddiag] ops=");
        const bool parsed = gl && std::sscanf(gl->c_str(),
                                              "[ui-binddiag] ops=%u miss=%u contract=%u "
                                              "trMiss=%u pending=%u loads=%u",
                                              &o, &m, &c, &t, &p, &l) == 6;
        UIBIND_EXPECT(parsed && o == oProbe && m == mProbe && c == cProbe &&
                          t == tProbe && p == pProbe && l == lProbe,
                      "S9.6 全局行六计数 == 探针直读（ops/miss/contract/trMiss/"
                      "pending/loads）");
    }
    UIBIND_EXPECT(ui.UnloadDocument(kDumpDoc), "S9 dump 夹具清场");
}

// ---- 裁决（Run 尾只读聚合）----
bool EditorApp::SmokeUibindVerdict() {
    if (!g_uibind.ran) {
        LEMON_ERROR("smoke-uibind: 阶段未执行（gameUi_ 缺席？）=> FAIL");
        return false;
    }
    if (!g_uibind.fail.empty()) {
        LEMON_ERROR("smoke-uibind: %d 项断言失败：%s", g_uibind.stage,
                    g_uibind.fail.c_str());
        std::printf("smoke-uibind: %d assertions FAILED => FAIL\n", g_uibind.stage);
        return false;
    }
    std::printf("smoke-uibind: %d assertions => OK（建表/施加/未命中3/#H3摘除/"
                "克隆inert/热重载重建/装载卸载事件/Dump一致性/诊断汇总——引擎面全链；"
                "C# 注册表面 = script-tests TestUiBind）\n",
                g_uibind.stage);
    return true;
}

} // namespace lemon::editor
