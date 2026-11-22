// Lemon 编辑器 — --smoke-uipreview 冒烟（M10 批①，ADR-023 D5 非 Play Ui 预览出口判据）：
// uirml 夹具复用（editprev.rml = Edit-origin 预览代表）→ 相位机（帧号锚定，tilemap 族）：
//   S1 夹具装载 = editprev 在册 ∧ shown（Edit 期装载同一路径，非 Play"备好"）；
//   S2 预览渲染正向闸 = A 帧（改盘前）#604080 #editpanel 像素 >100——本批前非 Play
//      gameRT 无 UI 该带恒 0（防退化锚）；
//   S3 热重载正向双闸 = B 帧（改盘后）#208040 prevbtn >200 ∧ A 帧同带 <5 ∧ B 帧
//      #604080 仍 >100（"改了文件画面确实变了"——禁"没报错"式断言）；
//   S4 非 Play 点击 = 直灌三帧点击机（TplSmoke/uikit 同款）→ UiEvent 队列（C# 消费的
//      同一通道；Edit 态 ScriptHost 不 tick 事件零流失真）Click 恰 1 + DocumentReloaded
//      恰 1（批② 绑定表重建挂钩通路顺带证明）；
//   S5 进 Play 归位 = editprev 跨 Play 保持 shown（Edit 豁免既有语义不回归）；
//   S6 T3 微验证 = Play 帧 vs 预览 B 帧 gameRT **逐位 memcmp 同**（同一 RenderInterface
//      无分叉——红线机器证；夹具空场景 + 质量档 Low + 指针钉角 = 唯一变量是渲染门控）；
//   S7 退 Play = StopPlay()==true（ExitPlay 逐字节复用断言——ctx_.ExitPlay
//      lastExitVerified_ 机制）；
//   S8 归位闭环 = 退 Play 后预览恢复帧 vs B 帧逐位同（卡片两态显示职责定形，D-2）。
// 捕获 = GameRenderTarget 回读（smoke-light/fx/tilemap 同款，仅 capFrame 帧录制）。
#include "App/EditorApp.h"
#include "App/EditorAppSmoke.h" // CountPixelsNear（跨 TU 共享面）

#include "Core/Log.h"
#include "Interaction/ViewportRenderer.h" // GameRenderTarget（EditorApp.h 只前向声明）
#include "Renderer/RHI.h"
#include "Ui/UiSubsystem.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace lemon::editor {

namespace {

// ---- 文档/颜色契约（uirml 夹具真源 = EditorAppSmoke.cpp SeedSmokeUiRmlProject）----
constexpr const char* kPrevDoc = "Assets/UI/editprev.rml";
constexpr int kPixPanelOld = 100; // S2/S3：#604080 #editpanel 下限
constexpr int kPixNewLow = 5;     // S3：A 帧 #208040 残留上限
constexpr int kPixNewHigh = 200;  // S3：B 帧 #208040 prevbtn 下限

// 帧号表（--frames >= 130 看门狗；帧锚定确定性——tilemap 族先例）
enum {
    kUfSettle = 14,     // 指针钉角（hold + SetPointer(0,0,true)——捕获确定性双保险）
    kUfACap = 18,       // capReq：A 帧（改盘前预览）
    kUfAFetch = 20,     // 取回 A + S1/S2
    kUfRewrite = 24,    // 改盘 editprev.rml（+prevbtn 样张）+ RescanAssets（Reload 路径）
    kUfBCap = 44,       // capReq：B 帧（改盘后预览；Reload 余量 20 帧）
    kUfBFetch = 46,     // 取回 B + S3
    kUfClickFrom = 50,  // 点击机开窗（Sample 相位：定位→down→up→cooldown）
    kUfClickUntil = 84, // 定位死线（超 = S4 失败记录）
    kUfDrain = 70,      // DrainEvents 探针 + S4
    kUfPlayIn = 76,     // 复指钉角 → TryEnterPlay
    kUfShown = 80,      // S5（Play 中）
    kUfPlayCap = 92,    // capReq：P 帧（Play 态，T3 对照）
    kUfPlayFetch = 94,  // 取回 P + S6
    kUfStop = 100,      // StopPlay（S7）
    kUfBackCap = 110,   // capReq：退 Play 后预览恢复帧
    kUfBackFetch = 112, // 取回 + S8
    kUfVerdict = 118,   // 断言汇总 LOG
};

struct UipreviewState {
    bool ran = false;             // seed 就绪（卡片置位 + gameUi_ 在场）
    bool seedOk = false;          // S1（editprev 装载 shown）
    bool capAOk = false;          // A 帧取回
    bool previewRenderOk = false; // S2（非 Play 预览渲染正向闸）
    bool hotDiffOk = false;       // S3（热重载正向双闸）
    bool clickOk = false;         // S4（点击命中 → 事件队列）
    bool shownOk = false;         // S5（Edit 装载跨 Play 保持）
    bool t3SameOk = false;        // S6（T3 逐位同）
    bool exitOk = false;          // S7（ExitPlay 逐字节复用）
    bool backSameOk = false;      // S8（归位闭环）
    std::string fail;             // 失败明细聚合（裁决红字）
    int stage = 0;                // 断言计数（verdict 行）
    // 捕获机（capReq/capFrame——仅请求帧录制，fetch 帧重录 = 晚一帧，tilemap 同款）
    int capReq = 0;
    uint64_t capFrame = 0;
    std::vector<uint8_t> frameA, frameB, frameP, frameBack;
    uint32_t aW = 0, aH = 0, bW = 0, bH = 0, pW = 0, pH = 0, bkW = 0, bkH = 0;
    int aNewPix = -1, bNewPix = -1, bPanelPix = -1; // 特征色计数（裁决行回显）
    // 点击机（uikit 三帧直灌同款；指针保持 = FeedGameUiInput 真鼠标让位）
    bool pointerHold = false;
    bool clickLocated = false, clickDone = false, clickDead = false;
    int clickPhase = 0, clickCooldown = 0;
    float clickCx = 0, clickCy = 0;
    uint32_t evClicks = 0, evReloaded = 0;
    bool evQueueSeen = false;
};
UipreviewState g_up;

#define UIPREVIEW_EXPECT(cond, msg)                                                  \
    do {                                                                             \
        if (!(cond)) {                                                               \
            LEMON_ERROR("smoke-uipreview: 断言失败：%s", msg);                       \
            g_up.fail += "; " msg;                                                   \
        } else {                                                                     \
            ++g_up.stage;                                                            \
        }                                                                            \
    } while (0)

// 改盘样张：#editpanel 逐字保留（B 帧 #604080 稳定的前提）；新增文档级 <style> 的
// #prevbtn（绝对定位避让既有色带）+ data-event 按钮（S3 像素样张 + S4 点击目标
// 一物两用，D-6）。单行规则——不踩批③ 坑③-1 的样式表头注断链面
bool UipreviewRewriteDoc(const std::string& projectDir) {
    namespace fs = std::filesystem;
    const fs::path p = fs::path(projectDir) / "Assets" / "UI" / "editprev.rml";
    std::ofstream f(p, std::ios::trunc);
    if (!f) return false;
    f << "<rml>\n<head><title>edit preview</title>\n"
         "<link type=\"text/rcss\" rel=\"stylesheet\" href=\"uirml.rcss\"/>\n"
         "<style>#prevbtn { position: absolute; left: 590px; top: 150px; width: 140px; "
         "height: 40px; background: #208040; color: #d0ffe0; font-size: 14px; }</style>\n"
         "</head>\n"
         "<body>\n<div id=\"editpanel\">Edit 预览</div>\n"
         "<button id=\"prevbtn\" data-event=\"prevclick\">预览点击</button>\n"
         "</body>\n</rml>\n";
    return true;
}

void UipreviewDumpFrame(const char* tag, const std::vector<uint8_t>& px, uint32_t w,
                        uint32_t h) {
    if (!std::getenv("LEMON_UIPREVIEW_DUMP") || px.empty()) return;
    const std::string path = std::string("/tmp/uipreview-") + tag + ".raw";
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    // 裸 RGBA 转储（排障口径：w/h 头 + RGBA8 原值——冒烟内不引 stb 写 PNG）
    std::fwrite(&w, sizeof(w), 1, f);
    std::fwrite(&h, sizeof(h), 1, f);
    std::fwrite(px.data(), 1, px.size(), f);
    std::fclose(f);
    LEMON_LOG("smoke-uipreview: %s 帧已转储 %s（%ux%u）", tag, path.c_str(), w, h);
}

} // namespace

// ---- 播种（SeedSmokeUiRmlProject 之后；Run 播种段调用）：预览卡片置位 + 布局钉定 ----
void EditorApp::SmokeUipreviewSeedProject() {
    if (!launchCopy_.smokeUipreview) return;
    g_up.ran = true;
    gvUiPreview_ = true;         // 卡片态 = 冒烟的全部输入（人工开关同一状态位，D-1）
    forceDefaultLayout_ = true;  // GameView 前台（gameRT 建立前提——tilemap 先例）
    tabFocusPending_ = 1;        // 中央区切 Game 标签
    if (!gameUi_) {
        LEMON_ERROR("smoke-uipreview：游戏 UI 层不可用（Init 失败红字见启动日志）");
        g_up.fail += "; gameUi 不可用";
    }
    LEMON_LOG("smoke-uipreview: 播种 OK（uirml 夹具 + Ui 预览卡片置位）");
}

// ---- 帧相位机（glue 相位，SmokeUirmlFrame 后原位）：改盘/捕获请求/Play 往返调度 ----
void EditorApp::SmokeUipreviewFrame(uint64_t frame) {
    if (!launchCopy_.smokeUipreview || !g_up.ran) return;
    if (frame == kUfSettle) {
        // 指针钉角：hold 挡真实鼠标喂入（FeedGameUiInput 让位链），(0,0) 悬停 =
        // body 无样式元素——夹具零 :hover 规则的双保险（捕获两态同指针态）
        g_up.pointerHold = true;
        if (gameUi_) gameUi_->SetPointer(0, 0, true);
    } else if (frame == kUfACap) {
        g_up.capReq = 1;
        g_up.capFrame = frame;
    } else if (frame == kUfRewrite) {
        if (UipreviewRewriteDoc(launchCopy_.projectDir)) {
            LEMON_LOG("smoke-uipreview: editprev.rml 改盘播种（+prevbtn 样张）→ 重扫");
            RescanAssets(); // 确定性 ReloadDocument 路径（watcher 二次重扫 hash 同 = no-op）
        } else {
            LEMON_ERROR("smoke-uipreview: 改盘失败（夹具缺失？）");
            g_up.fail += "; 改盘失败";
        }
    } else if (frame == kUfBCap) {
        g_up.capReq = 1;
        g_up.capFrame = frame;
    } else if (frame == kUfPlayIn) {
        if (gameUi_) gameUi_->SetPointer(0, 0, true); // 复指钉角（点击机移位后归位）
        // 夹具无 Game/ → PlayBlockedByScripts 恒 false（直通）；EnterPlay 单源装配
        if (!TryEnterPlay()) {
            LEMON_ERROR("smoke-uipreview: 进 Play 失败");
            g_up.fail += "; 进 Play 失败";
        }
    } else if (frame == kUfPlayCap) {
        g_up.capReq = 1;
        g_up.capFrame = frame;
    } else if (frame == kUfStop) {
        if (ctx_.Playing()) {
            g_up.exitOk = StopPlay(); // ExitPlay 逐字节复用断言（lastExitVerified_）
            if (!g_up.exitOk) LEMON_ERROR("smoke-uipreview: StopPlay 失败（快照不一致）");
        } else {
            g_up.fail += "; kUfStop 时不在 Play（进 Play 失败连锁）";
        }
    } else if (frame == kUfBackCap) {
        g_up.capReq = 1;
        g_up.capFrame = frame;
    } else if (frame == kUfVerdict) {
        LEMON_LOG("smoke-uipreview: seed=%d capA=%d preview=%d hotdiff=%d(%d/%d/%d) "
                  "click=%d(ev c=%u r=%d loc=%d) shown=%d t3=%d exit=%d back=%d",
                  g_up.seedOk ? 1 : 0, g_up.capAOk ? 1 : 0,
                  g_up.previewRenderOk ? 1 : 0, g_up.hotDiffOk ? 1 : 0, g_up.aNewPix,
                  g_up.bNewPix, g_up.bPanelPix, g_up.clickOk ? 1 : 0, g_up.evClicks,
                  (int)g_up.evReloaded, g_up.clickLocated ? 1 : 0,
                  g_up.shownOk ? 1 : 0, g_up.t3SameOk ? 1 : 0, g_up.exitOk ? 1 : 0,
                  g_up.backSameOk ? 1 : 0);
    }
}

// ---- 渲染段捕获请求（SmokeTileCapture 后原位；仅请求帧录制 gameRT）----
void EditorApp::SmokeUipreviewCapture(rhi::CommandList& cl, uint64_t frame) {
    if (!launchCopy_.smokeUipreview || g_up.capReq == 0 || frame != g_up.capFrame) return;
    const rhi::Texture tex = Viewport().GameRenderTarget();
    if (tex.IsValid()) cl.DebugRecordTextureCapture(tex);
}

// ---- present 后采样（SmokeTileSample 后原位）：捕获取回 + 点击机 + 队列探针 ----
void EditorApp::SmokeUipreviewSample(uint64_t frame) {
    if (!launchCopy_.smokeUipreview || !g_up.ran) return;
    auto fetch = [&](std::vector<uint8_t>& px, uint32_t& w, uint32_t& h) {
        px.clear();
        return device_->DebugFetchTextureCapture(px, w, h) && !px.empty();
    };

    if (frame == kUfAFetch && g_up.capReq == 1) {
        g_up.capReq = 0;
        g_up.capAOk = fetch(g_up.frameA, g_up.aW, g_up.aH);
        UipreviewDumpFrame("A", g_up.frameA, g_up.aW, g_up.aH);
        // S1 夹具装载（Edit 期装载同一路径）+ S2 预览渲染正向闸
        const bool s1 = gameUi_ && gameUi_->HasDocument(kPrevDoc) &&
                        gameUi_->IsDocumentShown(kPrevDoc);
        UIPREVIEW_EXPECT(s1, "S1 editprev 在册且 shown（Edit 期装载）");
        g_up.seedOk = s1;
        UIPREVIEW_EXPECT(g_up.capAOk && g_up.aW > 64 && g_up.aH > 64,
                         "S2-pre A 帧回读非空（预览 gameRT 在渲）");
        if (g_up.capAOk) {
            const int panelPix =
                CountPixelsNear(g_up.frameA, g_up.aW, g_up.aH, 96, 64, 128, 30); // #604080
            const bool s2 = panelPix > kPixPanelOld;
            UIPREVIEW_EXPECT(s2,
                             "S2 非 Play 预览渲染正向闸（#604080>100——本批前恒 0）");
            g_up.previewRenderOk = s2;
        }
    } else if (frame == kUfBFetch && g_up.capReq == 1) {
        g_up.capReq = 0;
        const bool ok = fetch(g_up.frameB, g_up.bW, g_up.bH);
        UipreviewDumpFrame("B", g_up.frameB, g_up.bW, g_up.bH);
        g_up.aNewPix = g_up.capAOk
                           ? CountPixelsNear(g_up.frameA, g_up.aW, g_up.aH, 32, 128, 64, 24)
                           : -1;
        g_up.bNewPix =
            ok ? CountPixelsNear(g_up.frameB, g_up.bW, g_up.bH, 32, 128, 64, 24) : -1;
        g_up.bPanelPix =
            ok ? CountPixelsNear(g_up.frameB, g_up.bW, g_up.bH, 96, 64, 128, 30) : -1;
        // S3 热重载正向双闸（旧色残留 <5 + 新色 >200 + 既有面板不受扰——双闸禁
        // "没报错"式断言，b0 §5 防假 PASS 口径）
        const bool s3pre = ok && g_up.capAOk && g_up.bW == g_up.aW && g_up.bH == g_up.aH;
        UIPREVIEW_EXPECT(s3pre, "S3-pre B 帧回读（尺寸与 A 一致）");
        const bool s3a = g_up.aNewPix >= 0 && g_up.aNewPix < kPixNewLow;
        UIPREVIEW_EXPECT(s3a, "S3a A 帧无 prevbtn 绿（改盘前基线）");
        const bool s3b = g_up.bNewPix >= kPixNewHigh;
        UIPREVIEW_EXPECT(s3b, "S3b B 帧 prevbtn 绿 >200（热重载后新样张在画）");
        const bool s3c = g_up.bPanelPix > kPixPanelOld;
        UIPREVIEW_EXPECT(s3c, "S3c B 帧 #604080 面板保留（重载未破坏既有元素）");
        g_up.hotDiffOk = s3pre && s3a && s3b && s3c;
    } else if (frame == kUfDrain && gameUi_) {
        // S4 非 Play 点击 → UiEvent 队列（C# 消费的同一通道；批② 事件族同源）
        UIPREVIEW_EXPECT(g_up.evQueueSeen, "S4-pre 点击机已走完（up 已发）");
        UIPREVIEW_EXPECT(gameUi_->PendingEventCount() > 0, "S4-pre 队列非空");
        ui::UiEventC evs[16];
        const uint32_t n = gameUi_->DrainEvents(evs, 16);
        bool matched = false;
        for (uint32_t i = 0; i < n; ++i) {
            if (evs[i].kind == (uint8_t)ui::UiEventKind::Click) ++g_up.evClicks;
            if (evs[i].kind == (uint8_t)ui::UiEventKind::DocumentReloaded)
                ++g_up.evReloaded;
            if (evs[i].kind == (uint8_t)ui::UiEventKind::Click &&
                std::strcmp(evs[i].doc, kPrevDoc) == 0 &&
                std::strcmp(evs[i].ev, "prevclick") == 0 &&
                std::strcmp(evs[i].key, "prevbtn") == 0)
                matched = true;
        }
        UIPREVIEW_EXPECT(g_up.evClicks == 1, "S4 Click 恰 1（无杂散点击）");
        UIPREVIEW_EXPECT(matched, "S4 prevclick 命中 editprev/prevbtn（事件到 C# 队列）");
        UIPREVIEW_EXPECT(g_up.evReloaded == 1,
                         "S4 DocumentReloaded 恰 1（热重载信号同队列——批② 挂钩通路）");
        g_up.clickOk = g_up.evQueueSeen && matched && g_up.evClicks == 1 &&
                       g_up.evReloaded == 1;
    } else if (frame == kUfShown && ctx_.Playing()) {
        // S5 进 Play 归位：Edit 装载跨 Play 保持（StopPlay 清场豁免既有语义）
        const bool s5 = gameUi_ && gameUi_->IsDocumentShown(kPrevDoc);
        UIPREVIEW_EXPECT(s5, "S5 editprev 跨 Play 保持 shown（Edit 豁免）");
        g_up.shownOk = s5;
    } else if (frame == kUfPlayFetch && g_up.capReq == 1) {
        g_up.capReq = 0;
        const bool ok = fetch(g_up.frameP, g_up.pW, g_up.pH);
        UipreviewDumpFrame("play", g_up.frameP, g_up.pW, g_up.pH);
        // S6 T3 微验证：同一 RenderInterface 无分叉（逐位 memcmp——夹具空场景 + Low 档
        // + 指针钉角，唯一变量 = 渲染门控谓词；tilemap Edit-vs-Play 逐位同先例）
        const bool s6pre = ok && g_up.pW == g_up.bW && g_up.pH == g_up.bH &&
                           g_up.frameP.size() == g_up.frameB.size();
        UIPREVIEW_EXPECT(s6pre, "S6-pre Play 帧回读（尺寸与 B 一致）");
        if (s6pre) {
            const bool same = std::memcmp(g_up.frameP.data(), g_up.frameB.data(),
                                          g_up.frameP.size()) == 0;
            UIPREVIEW_EXPECT(same, "S6 T3：Play 帧 vs 预览帧逐位同（渲染无分叉）");
            g_up.t3SameOk = same;
        }
    } else if (frame == kUfBackFetch && g_up.capReq == 1) {
        g_up.capReq = 0;
        const bool ok = fetch(g_up.frameBack, g_up.bkW, g_up.bkH);
        UipreviewDumpFrame("back", g_up.frameBack, g_up.bkW, g_up.bkH);
        // S8 归位闭环：退 Play 后预览恢复帧与 B 帧逐位同（卡片两态显示职责，D-2）
        const bool s8pre = ok && g_up.bkW == g_up.bW && g_up.bkH == g_up.bH &&
                           g_up.frameBack.size() == g_up.frameB.size();
        UIPREVIEW_EXPECT(s8pre, "S8-pre 归位帧回读（尺寸与 B 一致）");
        if (s8pre) {
            const bool same = std::memcmp(g_up.frameBack.data(), g_up.frameB.data(),
                                          g_up.frameBack.size()) == 0;
            UIPREVIEW_EXPECT(same, "S8 归位帧 vs 预览 B 帧逐位同（卡片态恢复）");
            g_up.backSameOk = same;
        }
    }

    // ---- 点击机（三帧直灌：定位→down→up；uikit/Tpl 同款；hold 挡真实鼠标）----
    if (g_up.clickPhase == 1) { // down（前帧 Update 已按保持指针建好悬停）
        if (gameUi_) gameUi_->ProcessMouseButton(0, true);
        g_up.clickPhase = 2;
    } else if (g_up.clickPhase == 2) { // up（RmlUi click 边沿 → data-event → 队列）
        if (gameUi_) gameUi_->ProcessMouseButton(0, false);
        g_up.clickPhase = 0;
        g_up.clickDone = true;
        g_up.clickCooldown = 15; // 事件往返余量（Tpl/uikit 同款）
    } else if (!g_up.clickDone && frame >= kUfClickFrom && g_up.clickCooldown == 0) {
        float w = 0, h = 0, x = 0, y = 0;
        if (gameUi_ && gameUi_->TryGetElementBox(kPrevDoc, "prevbtn", &w, &h, &x, &y) &&
            w > 1.f && h > 1.f) {
            g_up.clickCx = x + w * 0.5f;
            g_up.clickCy = y + h * 0.5f;
            gameUi_->SetPointer((int)g_up.clickCx, (int)g_up.clickCy, true);
            g_up.clickLocated = true;
            g_up.clickPhase = 1;
        } else if (frame >= kUfClickUntil) {
            g_up.clickDead = true; // 定位死线（S4-pre 断言红——样张按钮未就位）
            g_up.clickDone = true;
        }
    }
    if (g_up.clickCooldown > 0) --g_up.clickCooldown;
    g_up.evQueueSeen = g_up.clickDone && g_up.clickLocated;
}

// ---- 末帧裁决（只读聚合；exitCode 写改返回值——uikit/uirml 同款等值变换）----
bool EditorApp::SmokeUipreviewVerdict() {
    if (!g_up.ran) {
        LEMON_ERROR("smoke-uipreview: 播种未跑 => FAIL");
        return false;
    }
    const bool previewOk = g_up.capAOk && g_up.previewRenderOk;
    const bool pass = g_up.seedOk && previewOk && g_up.hotDiffOk && g_up.clickOk &&
                      g_up.shownOk && g_up.t3SameOk && g_up.exitOk && g_up.backSameOk &&
                      g_up.fail.empty();
    if (!pass) LEMON_ERROR("smoke-uipreview: %d 项断言未全过：%s", g_up.stage,
                           g_up.fail.c_str());
    std::printf("smoke-uipreview: %d assertions => %s（夹具%s / 预览渲%s / 热重载diff%s / "
                "点击队列%s / Play保持%s / T3%s / ExitPlay%s / 归位%s）\n",
                g_up.stage, pass ? "OK" : "FAIL", g_up.seedOk ? "OK" : "FAIL",
                previewOk ? "OK" : "FAIL", g_up.hotDiffOk ? "OK" : "FAIL",
                g_up.clickOk ? "OK" : "FAIL", g_up.shownOk ? "OK" : "FAIL",
                g_up.t3SameOk ? "逐位同" : "FAIL", g_up.exitOk ? "OK" : "FAIL",
                g_up.backSameOk ? "OK" : "FAIL");
    return pass;
}

bool EditorApp::SmokeUipreviewPointerHold() const { return g_up.pointerHold; }

} // namespace lemon::editor
