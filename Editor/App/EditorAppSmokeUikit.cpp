// Lemon 编辑器 — --smoke-uikit 冒烟（M10 批③，ADR-023 D7 零代码组件库出口判据）：
// 向导播种 blank+UiKit 勾选项目（零手写）→ Play → 断言链：
//   S1 播种面 = kit 文件在盘 + GameMain 五注册 + Main.scene 三槽种子实体；
//   S2 菜单态 = 主菜单现显 + HUD 绑定默认值落 DOM（批② 通路在 kit 上生效）；
//   S3 点击 start = 菜单隐（UiKitMenu 事件路由 → UiKitFlow.StartRun）；
//   S4 稳态 = BindOpCount 两采样相等（模型级逐 key 去重——批② 判据的 kit 消费面）；
//   S5-S7 Esc 暂停/resume/tomenu 闭环（UiKitPause 边沿 + UiKitFlow 复位）；
//   S8 kit 资产直驱 = 对话框/网格真资产字节装载 + 绑定 + SetItems 行克隆 +
//      输入档元素几何（选项/网格拾取路由与 Menu/Pause 同构——不重复断言，D-7 口径）。
// 点击 = 三帧直灌（定位→down→up，TplSmoke 先例）；Esc = steer 挂点 bit6 单帧边沿。
#include "App/EditorApp.h"
#include "Assets/ProjectWizard.h"

#include "Core/Process.h" // CurrentProcessId（tempdir 唯一名；Tpl 同款）

#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

#include "Core/Log.h"
#include "Ui/UiSubsystem.h"

namespace lemon::editor {
namespace {

// ---- 文档/元素契约（kit 真源 = Templates/Shared/UiKit；blank 落位见 ProjectDesc）----
constexpr const char* kMenuDoc = "Assets/UI/uikit-main.rml";
constexpr const char* kPauseDoc = "Assets/UI/uikit-pause.rml";
constexpr const char* kHudDoc = "Assets/UI/uikit-hud.rml";
constexpr const char* kDlgDoc = "Assets/UI/uikit-dialog.rml";
constexpr const char* kGridDoc = "Assets/UI/uikit-items.rml";

struct UikitState {
    bool ran = false;
    std::string fail;
    int stage = 0;
    // 相位机：0 等菜单 → 1 点 start → 2 稳态采样 → 3 等 pause → 4 点 resume
    // → 5 等二次 pause → 6 点 tomenu → 7 kit 资产直驱 → 8 完成
    int phase = 0;
    int phaseWait = 0;              // 相位超时（帧）——超 240 = 红
    // 三帧点击机（TplSmoke 先例）：elDoc/elId 目标 → down → up + 冷却
    char clickDoc[64] = "", clickEl[48] = "";
    int clickPhase = 0, clickCooldown = 0;
    bool pointerHold = false;
    bool wantEsc = false;           // steer 挂点消费位（单帧 bit6）
    uint32_t bindOps0 = 0, bindOps1 = 0; // S4 稳态两采样
    bool escArmed = false;
    int escAfter = 0;               // 相位内 Esc 注入延迟（采样/冷却余量）
    bool dlgLoaded = false, gridLoaded = false;
    bool gridClick = false;         // S8 网格行点击机
    float gridCx = 0, gridCy = 0;
};
UikitState g_uikit;

#define UIKIT_EXPECT(cond, msg)                                                      \
    do {                                                                             \
        ++g_uikit.stage;                                                             \
        if (!(cond)) {                                                               \
            if (!g_uikit.fail.empty()) g_uikit.fail += "; ";                         \
            g_uikit.fail += "[" + std::to_string(g_uikit.stage) + "] " msg;          \
            LEMON_ERROR("smoke-uikit: 断言 %d 失败：%s", g_uikit.stage, msg);        \
        }                                                                            \
    } while (0)

// SetItems 行块（u8 keyLen|key|u16 fieldCount|(u8 nlen|u16 vlen|val)*，UiBridge.h 契约）
void UikitPutRowBlock(char* dst, uint32_t cap, uint32_t& len) {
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
    putStr("it1");
    put16(2);
    putField("label", "条目一");
    putField("desc", "kit 行一");
    putStr("it2");
    put16(2);
    putField("label", "条目二");
    putField("desc", "kit 行二");
    putStr("it3");
    put16(2);
    putField("label", "条目三");
    putField("desc", "kit 行三");
    (void)cap;
}

bool ReadFileBytes(const std::string& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    out.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return !out.empty();
}

void UikitFailPhase(const char* what) {
    if (!g_uikit.fail.empty()) g_uikit.fail += "; ";
    g_uikit.fail += std::string("[phase] ") + what + " 超时";
    LEMON_ERROR("smoke-uikit: 相位超时 %s（phase=%d wait=%d）", what, g_uikit.phase,
                g_uikit.phaseWait);
    g_uikit.phase = 9; // 终止态
}

} // namespace

// ---- 播种（OpenProjectPipeline 前）：向导 blank+UiKit 勾选创建（幂等清残留）----
bool EditorApp::SmokeUikitSeedProject() {
    if (!launchCopy_.smokeUikit) return true;
#ifndef LEMON_SCRIPT_DIR
    LEMON_ERROR("--smoke-uikit 需要 LEMON_BUILD_SCRIPTING=ON 构建");
    return false;
#else
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path tmp = fs::temp_directory_path(ec) /
                         ("lemon-smoke-uikit-" + std::to_string(lemon::CurrentProcessId()));
    fs::remove_all(tmp, ec);
    ProjectDesc d;
    d.parentDir = tmp.string();
    d.name = "UiKitSmoke";
    d.sdkDir = LEMON_SCRIPT_DIR;
    d.engineVersion = "0.5.0-m10";
    d.uikit = true; // 勾选 = 零手写闭环的全部输入（本冒烟的机器证语义）
    const std::string root = ProjectWizard::Create(d);
    if (root.empty()) {
        LEMON_ERROR("smoke-uikit：向导创建失败（blank+UiKit）");
        return false;
    }
    launchCopy_.projectDir = root;
    launch_ = &launchCopy_;
    LEMON_LOG("smoke-uikit: 向导创建 OK %s（blank+UiKit）", root.c_str());
    return true;
#endif
}

// ---- 场景播种（Run 场景开链，smoke-template 同位）：开向导项目入口场 ----
bool EditorApp::SmokeUikitSeedScene() {
    if (!launchCopy_.smokeUikit) return true;
    const std::string main = launchCopy_.projectDir + "/Scenes/Main.scene";
    if (!ctx_.OpenScene(main)) {
        LEMON_ERROR("smoke-uikit：入口场景打开失败 %s", main.c_str());
        return false;
    }
    smokeSeeded_ = ctx_.ActiveScene().AliveCount(); // 实体守恒断言基数（UiKit 种子=1）
    forceDefaultLayout_ = true; // GameView 前台（点击链盒定位依赖画布上报——Tpl 先例）
    return true;
}

// ---- Play 前置（PlayBlockedByScripts 守卫后；EnterPlayProgrammatic 已由 playTest 块完成）----
void EditorApp::SmokeUikitPlaySetup() {
    if (!launchCopy_.smokeUikit || !ctx_.Playing()) return;
    g_uikit.ran = true;
    LEMON_LOG("smoke-uikit: Play 就绪，相位机启动");
}

// ---- steer 挂点（ApplyInput 前）：Esc bit6 单帧边沿注入 ----
void EditorApp::SmokeUikitSteer(uint64_t frame, ecs::InputState& in) {
    (void)frame;
    if (!launchCopy_.smokeUikit) return;
    if (g_uikit.wantEsc) {
        in.buttons |= 1ull << 6; // InputButton.Pause（Esc/P——kit 边沿消费）
        g_uikit.wantEsc = false;
    }
}

// ---- FeedGameUiInput 指针保持窗（直灌点击期不被真实鼠标复位覆盖）----
bool EditorApp::SmokeUikitPointerHold() const { return g_uikit.pointerHold; }

// ---- 帧链：相位机 + 点击机 + 断言（Play 中每帧；TplSample 同位）----
void EditorApp::SmokeUikitFrame(uint64_t frame) {
    if (!launchCopy_.smokeUikit || !g_uikit.ran || !gameUi_ || g_uikit.phase >= 8)
        return;
    ui::UiSubsystem& ui = *gameUi_;
    namespace fs = std::filesystem;

    const bool menuShown = ui.IsDocumentShown(kMenuDoc);
    const bool pauseShown = ui.IsDocumentShown(kPauseDoc);
    const bool hudShown = ui.IsDocumentShown(kHudDoc);

    // ---- 三帧点击机（定位→down→up；目标未就位保持下帧重试）----
    if (g_uikit.clickPhase == 1) { // down（本帧 Update 已按保持指针建好悬停）
        ui.ProcessMouseButton(0, true);
        g_uikit.clickPhase = 2;
    } else if (g_uikit.clickPhase == 2) { // up（RmlUi click 边沿 → data-event）
        ui.ProcessMouseButton(0, false);
        g_uikit.clickPhase = 0;
        g_uikit.pointerHold = false;
        g_uikit.clickCooldown = 15; // 事件往返余量（Tpl 同款）
        g_uikit.clickEl[0] = '\0';
    } else if (g_uikit.clickEl[0] != '\0' && g_uikit.clickCooldown == 0) {
        float w = 0, h = 0, x = 0, y = 0;
        const bool boxed =
            ui.TryGetElementBox(g_uikit.clickDoc, g_uikit.clickEl, &w, &h, &x, &y);
        if (!boxed && g_uikit.phaseWait < 4) // 诊断（前 4 帧：找没找到都要看见）
            LEMON_LOG("smoke-uikit diag: box(%s,%s)=%d w=%.1f h=%.1f x=%.1f y=%.1f "
                      "menuShown=%d phaseWait=%d",
                      g_uikit.clickDoc, g_uikit.clickEl, (int)boxed, w, h, x, y,
                      (int)menuShown, g_uikit.phaseWait);
        if (boxed && w > 1.f && h > 1.f) {
            g_uikit.gridCx = x + w * 0.5f;
            g_uikit.gridCy = y + h * 0.5f;
            ui.SetPointer((int)g_uikit.gridCx, (int)g_uikit.gridCy, true);
            g_uikit.pointerHold = true;
            g_uikit.clickPhase = 1;
            g_uikit.clickDoc[0] = '\0';
        }
    }
    if (g_uikit.clickCooldown > 0) --g_uikit.clickCooldown;

    // ---- S8 网格行点击（TryGetItemCenter 寻行——克隆行无 id，key 寻址）----
    if (g_uikit.gridClick && g_uikit.clickCooldown == 0) {
        float cx = 0, cy = 0;
        if (ui.TryGetItemCenter(kGridDoc, "grid-list", "it2", &cx, &cy)) {
            ui.SetPointer((int)cx, (int)cy, true);
            g_uikit.pointerHold = true;
            g_uikit.clickPhase = 1;
            g_uikit.gridClick = false;
        }
    }

    // ---- 相位机 ----
    ++g_uikit.phaseWait;
    if (g_uikit.phaseWait > 300) {
        UikitFailPhase("相位等待");
        return;
    }
    switch (g_uikit.phase) {
    case 0: { // 等菜单现显 + S2 断言
        if (!menuShown) return;
        char t[64] = {};
        UIKIT_EXPECT(ui.TryGetElementText(kMenuDoc, "main-title", t, sizeof t) &&
                          t[0] != '\0', "S2 菜单标题文本在册");
        // M10 批④：kit 文本走表正向探针——向导随 kit 装 locale.tab + 编辑器喂表
        // + {{tr:kit.*}} 装载期替换三链联动（缺任何一环 = 裸 token 可见即红）
        UIKIT_EXPECT(ui.TryGetElementText(kMenuDoc, "btn-start", t, sizeof t) &&
                          std::strcmp(t, "开始游戏") == 0,
                      "S2 btn-start 走表翻译（kit locale 表联动——防裸 token）");
        // HUD 绑定默认值落 DOM（批② 通路在 kit 上的正向探针——非"没报错"式断言）
        char hp[64] = {}, tm[64] = {};
        UIKIT_EXPECT(hudShown, "S2 HUD 文档随 UiKitHud.Start 现显");
        UIKIT_EXPECT(ui.TryGetElementText(kHudDoc, "hp-text", hp, sizeof hp) &&
                          std::strcmp(hp, "HP 100/100") == 0,
                      "S2 绑定默认值 hp=HP 100/100");
        UIKIT_EXPECT(ui.TryGetElementText(kHudDoc, "time", tm, sizeof tm) &&
                          std::strcmp(tm, "0:00") == 0, "S2 绑定默认值 time=0:00");
        float bw = 0, bh = 0;
        UIKIT_EXPECT(ui.TryGetElementBox(kHudDoc, "hp-bar", &bw, &bh) && bw > 1.f &&
                          bh > 1.f, "S2 进度条轨道盒在场");
        g_uikit.clickDoc[0] = '\0';
        std::snprintf(g_uikit.clickDoc, sizeof g_uikit.clickDoc, "%s", kMenuDoc);
        std::snprintf(g_uikit.clickEl, sizeof g_uikit.clickEl, "btn-start");
        g_uikit.phase = 1;
        g_uikit.phaseWait = 0;
        break;
    }
    case 1: { // 点 start 后等菜单隐（事件路由 → StartRun → Hide）
        if (menuShown) return;
        UIKIT_EXPECT(hudShown, "S3 start 后 HUD 仍显（Run 态）");
        LEMON_LOG("smoke-uikit: 菜单隐 f=%llu（start 路由通）",
                  (unsigned long long)frame);
        g_uikit.bindOps0 = ui.BindOpCount();
        g_uikit.phase = 2;
        g_uikit.phaseWait = 0;
        break;
    }
    case 2: { // 稳态 60 帧后二采样（模型级去重 → 无新增 Bind op）
        if (g_uikit.phaseWait < 60) return;
        g_uikit.bindOps1 = ui.BindOpCount();
        UIKIT_EXPECT(g_uikit.bindOps1 == g_uikit.bindOps0,
                      "S4 稳态 60 帧 BindOpCount 零增长（模型级逐 key 去重）");
        g_uikit.wantEsc = true; // 边沿注入
        g_uikit.phase = 3;
        g_uikit.phaseWait = 0;
        break;
    }
    case 3: { // 等 pause 模态现显（UiKitPause 边沿 → PauseGame）
        if (!pauseShown) return;
        UIKIT_EXPECT(hudShown, "S5 暂停为叠加态（HUD 保留）");
        std::snprintf(g_uikit.clickDoc, sizeof g_uikit.clickDoc, "%s", kPauseDoc);
        std::snprintf(g_uikit.clickEl, sizeof g_uikit.clickEl, "btn-resume");
        g_uikit.phase = 4;
        g_uikit.phaseWait = 0;
        break;
    }
    case 4: { // 点 resume 后等 pause 隐
        if (pauseShown) return;
        g_uikit.wantEsc = true;
        g_uikit.phase = 5;
        g_uikit.phaseWait = 0;
        break;
    }
    case 5: { // 二次暂停 → 点 tomenu
        if (!pauseShown) return;
        std::snprintf(g_uikit.clickDoc, sizeof g_uikit.clickDoc, "%s", kPauseDoc);
        std::snprintf(g_uikit.clickEl, sizeof g_uikit.clickEl, "btn-tomenu");
        g_uikit.phase = 6;
        g_uikit.phaseWait = 0;
        break;
    }
    case 6: { // 回菜单闭环：菜单再现 + HUD 收 + pause 收
        if (!menuShown) return;
        UIKIT_EXPECT(!hudShown, "S7 回菜单后 HUD 收（UiKitFlow.ToMenu）");
        UIKIT_EXPECT(!pauseShown, "S7 回菜单后暂停收");
        g_uikit.phase = 7;
        g_uikit.phaseWait = 0;
        break;
    }
    case 7: { // S8 kit 资产直驱（真资产文件装载 + 绑定 + 克隆 + 输入档几何）
        if (g_uikit.phaseWait < 10) return; // 回菜单渲染稳定余量
        const std::string root = launchCopy_.projectDir;
        std::string dlg, grid;
        UIKIT_EXPECT(ReadFileBytes(root + "/Assets/UI/uikit-dialog.rml", dlg),
                      "S8 对话框 kit 资产在盘");
        UIKIT_EXPECT(ReadFileBytes(root + "/Assets/UI/uikit-items.rml", grid),
                      "S8 网格 kit 资产在盘");
        if (g_uikit.fail.empty()) {
            // 走 LoadDocumentFromFile（source URL = 绝对路径 → 相对 href 解析）——
            // LoadDocumentFromMemory 无基准 URL，kit 文档的外链 uikit.rcss 解析
            // 不到 = 全部类规则缺失（实现期实证），真资产装载必须走文件口
            UIKIT_EXPECT(ui.LoadDocumentFromFile(
                             kDlgDoc, (root + "/Assets/UI/uikit-dialog.rml").c_str(),
                             ui::UiDocOrigin::Edit),
                         "S8 对话框真资产装载（解析通）");
            UIKIT_EXPECT(ui.LoadDocumentFromFile(
                             kGridDoc, (root + "/Assets/UI/uikit-items.rml").c_str(),
                             ui::UiDocOrigin::Edit),
                         "S8 网格真资产装载（解析通）");
            g_uikit.dlgLoaded = g_uikit.gridLoaded = true;
            ui.ShowDocument(kDlgDoc, true);
            ui.ShowDocument(kGridDoc, true);
            // 绑定面：dlg-title 推值 → 文本落 DOM（kit 资产上批② 通路复证）
            char arena[512];
            uint32_t len = 0;
            auto put = [&](const char* s) {
                const uint32_t at = len;
                const size_t n = std::strlen(s) + 1;
                std::memcpy(arena + len, s, n);
                len += (uint32_t)n;
                return at;
            };
            ui::UiOpC op{};
            op.type = (uint8_t)ui::UiOpType::BindText;
            op.strCount = 3;
            op.s0 = put(kDlgDoc);
            op.s1 = put("dlg-title");
            op.s2 = put("kit 对话框");
            ui.ApplyOps(&op, 1, arena, len);
            char t[64] = {};
            UIKIT_EXPECT(ui.TryGetElementText(kDlgDoc, "dlg-title", t, sizeof t) &&
                              std::strcmp(t, "kit 对话框") == 0,
                          "S8 dlg-title 绑定推值落 DOM");
            // 网格 SetItems 3 行（M2 模板克隆契约在 kit 件上）
            char rows[256];
            uint32_t rlen = 0;
            UikitPutRowBlock(rows, sizeof rows, rlen);
            ui::UiOpC op2{};
            op2.type = (uint8_t)ui::UiOpType::SetItems;
            op2.strCount = 4;
            op2.s0 = put(kGridDoc);
            op2.s1 = put("grid-list");
            op2.s2 = put("grid-row");
            op2.i0 = 3;
            std::memcpy(arena + len, rows, rlen);
            op2.s3 = len;
            len += rlen;
            ui.ApplyOps(&op2, 1, arena, len);
            UIKIT_EXPECT(ui.ContainerItemCount(kGridDoc, "grid-list") == 3,
                         "S8 网格 SetItems 克隆 3 行");
            float iw = 0, ih = 0;
            UIKIT_EXPECT(ui.TryGetElementBox(kDlgDoc, "dlg-input", &iw, &ih) &&
                              iw > 1.f && ih > 1.f, "S8 提交制输入档元素几何在场");
            UIKIT_EXPECT(ui.TryGetElementBox(kHudDoc, "dlg-input", &iw, &ih) == false,
                          "S8 文档隔离（hud 无 dlg-input——探针寻址按 doc 限域）");
            g_uikit.phase = 8;
            LEMON_LOG("smoke-uikit: 相位机完成 f=%llu",
                      (unsigned long long)frame);
        }
        break;
    }
    default:
        break;
    }
}

// ---- 裁决（Run 尾只读聚合）----
bool EditorApp::SmokeUikitVerdict() {
    if (!g_uikit.ran) {
        LEMON_ERROR("smoke-uikit: Play 未进入（脚本装配失败？）=> FAIL");
        return false;
    }
    // 播种面断言（相位机外的一次性文件面—— kit 五件 + 注册 + 场景槽位）
    namespace fs = std::filesystem;
    const std::string root = launchCopy_.projectDir;
    auto exists = [&](const std::string& rel) {
        return fs::is_regular_file(fs::path(root) / rel);
    };
    UIKIT_EXPECT(exists("Assets/UI/uikit.rcss") && exists("Assets/UI/uikit.rcss.meta"),
                 "S1 uikit.rcss+.meta 在盘");
    UIKIT_EXPECT(exists("Assets/UI/uikit-main.rml") && exists("Assets/UI/uikit-pause.rml") &&
                     exists("Assets/UI/uikit-hud.rml"), "S1 kit 三屏文档在盘");
    UIKIT_EXPECT(exists("Assets/UI/uikit-dialog.rml") && exists("Assets/UI/uikit-items.rml"),
                 "S1 kit 对话框/网格在盘");
    UIKIT_EXPECT(exists("Assets/Scripts/UiKitMenu.cs") &&
                     exists("Assets/Scripts/UiKitHud.cs"), "S1 kit 控制器在盘");
    {
        std::string gm;
        UIKIT_EXPECT(ReadFileBytes(root + "/Assets/Scripts/GameMain.cs", gm),
                      "S1 GameMain.cs 在盘");
        UIKIT_EXPECT(gm.find("Register<UiKitMenu>()") != std::string::npos &&
                          gm.find("Register<UiKitItems>()") != std::string::npos,
                     "S1 GameMain 五件注册行");
        std::string scene;
        UIKIT_EXPECT(ReadFileBytes(root + "/Scenes/Main.scene", scene),
                     "S1 Main.scene 在盘");
        UIKIT_EXPECT(scene.find("UiKitMenu") != std::string::npos &&
                          scene.find("UiKitPause") != std::string::npos &&
                          scene.find("UiKitHud") != std::string::npos,
                     "S1 种子实体三槽（Menu/Pause/Hud）");
    }
    UIKIT_EXPECT(g_uikit.phase == 8, "相位机走完 8 段（零手写闭环）");
    if (g_uikit.dlgLoaded) {
        ui::UiSubsystem* ui = gameUi_.get();
        if (ui) {
            ui->UnloadDocument(kDlgDoc);
            ui->UnloadDocument(kGridDoc);
        }
    }
    if (!g_uikit.fail.empty()) {
        LEMON_ERROR("smoke-uikit: %d 项断言失败：%s", g_uikit.stage,
                    g_uikit.fail.c_str());
        std::printf("smoke-uikit: %d assertions FAILED => FAIL\n", g_uikit.stage);
        return false;
    }
    std::printf("smoke-uikit: %d assertions => OK（勾选零手写：菜单/暂停/HUD 闭环 + "
                "绑定稳态零 op + kit 资产直驱）\n",
                g_uikit.stage);
    return true;
}

} // namespace lemon::editor
