// Lemon 编辑器 — --smoke-viewport 设计分辨率消费面冒烟（M13 批②；ADR-028 D7/D10）
// 夹具 = 空目录自播种项目（smoke-ysort 同纪律，真项目零污染）：
//   project.lemon：name/guid/entryScene + viewport{width:960,height:720,stretch:"keep"}
//   Scenes/Smoke.scene：单个标记实体（Meta + Transform2D；无像素断言）
// 五项探针（f20/f21，纯状态读数，无 GPU 捕获）：
//   ① Aspect 默认 = Project（有配置 → 首项且默认选中）
//   ② GameView 画布比 ≈ 960/720（4:3 letterbox —— 与默认布局面板比不同才有判别力）
//   ③ GameCam 半高 = 设计高/2/zoom（seed 置 zoom=2 → 期望 180；未重算则残留 360 红）
//   ④ gameUi dp 参考高 = 设计高（= 720）
//   ⑤ SceneView 参考半高 = 设计高/2/zoom（seed 置 zoom=2 → 期望 180；同上）
// 标签页：Scene|Game 同区标签页——f5 置 tabFocusPending_（BuildUI f6 起选 Game）→
// f20 采 Game 侧并切 Scene（BuildUI f21 绘 SceneView）→ f21 采 Scene 侧；采样挂点
// 在该帧 present 之后 → 两块视口都真实跑过 OnGui。960×720 夹具下高度类探针与旧
// 常量同值：判别力由 ①（Project 默认）与 ②（4:3 画布）承担，③④⑤ 钉 wiring
//（数值随配置/zoom 推导而非字面量）。
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

#include "App/EditorApp.h"
#include "Core/Log.h"
#include "EditorContext.h"
#include "Interaction/ViewportRenderer.h"
#include "Panels/BuiltInPanels.h"
#include "Ui/UiSubsystem.h"

namespace lemon::editor {

namespace {
constexpr uint64_t kfArmGame = 5;   // 选 Game 标签页（下一帧 BuildUI 生效）
constexpr uint64_t kfSampleGame = 20; // 采 Game 侧探针 + 切 Scene 标签页（下一帧生效）
constexpr uint64_t kfSampleScene = 21; // 采 Scene 侧探针（f21 BuildUI 已绘 SceneView）
constexpr uint64_t kFixtureGuid = 0x7e5b00000000000aull;
} // namespace

bool EditorApp::SeedSmokeViewportProject() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path root(launchCopy_.projectDir);
    if (root.empty() || fs::exists(root / "project.lemon", ec)) return true;
    fs::create_directories(root / "Assets", ec);
    fs::create_directories(root / "Scenes", ec);
    {
        std::ofstream f(root / "project.lemon", std::ios::trunc);
        if (!f) {
            LEMON_ERROR("smoke-viewport-editor：夹具播种失败（project.lemon 不可写——"
                        "磁盘满/权限）：%s",
                        root.string().c_str());
            return false;
        }
        f << "{\"schemaVersion\":1,\"name\":\"smoke-viewport-editor\","
             "\"engineVersion\":\"0.6.0-m13\",\"guid\":\"7e5b000000000001\","
             "\"entryScene\":\"Scenes/Smoke.scene\","
             "\"viewport\":{\"width\":960,\"height\":720,\"stretch\":\"keep\"}}\n";
    }
    {
        std::ofstream f(root / "Scenes" / "Smoke.scene", std::ios::trunc);
        if (!f) {
            LEMON_ERROR("smoke-viewport-editor：夹具播种失败（Smoke.scene 不可写）");
            return false;
        }
        f << "{\"schemaVersion\":2,\"name\":\"Smoke\",\"entities\":["
             "{\"components\":{\"Meta\":{\"guid\":" << kFixtureGuid <<
             ",\"layer\":0,\"prefabId\":0,\"tag\":\"Marker\",\"team\":2},"
             "\"Transform2D\":{\"pos\":[480.0,360.0],\"rot\":0.0,"
             "\"scale\":[1.0,1.0]}}}]}";
    }
    LEMON_LOG("smoke-viewport-editor：夹具项目已播种 → %s", root.string().c_str());
    return true;
}

void EditorApp::SmokeViewportSeed() {
    if (!Launch().smokeViewport) return;
    auto& st = viewportSmoke_;
    Viewport().Quality().SetTier(renderer::QualityTier::Low);
    forceDefaultLayout_ = true; // Scene|Game 默认布局（面板由帧内标签页切换保证绘制）
    // zoom=2：半高探针 = 设计高/2/2 = 180——未走面板重算则残留初值 360，红得响亮
    Viewport().GameCam().zoom = 2.0f;
    Viewport().SceneCam().zoom = 2.0f;
    const std::string path = launchCopy_.projectDir + "/Scenes/Smoke.scene";
    if (!ctx_.OpenScene(path)) {
        LEMON_ERROR("smoke-viewport-editor：夹具场景打开失败：%s", path.c_str());
        st.seedOk = false;
        return;
    }
    const renderer::ViewportSettings& vp = ctx_.ProjectViewport();
    st.seedOk = vp.hasViewport && vp.width == 960 && vp.height == 720 &&
                vp.stretch == renderer::StretchMode::Keep;
    LEMON_LOG("smoke-viewport-editor：夹具装载 seed=%d（viewport=%ux%u stretch=%d）",
              st.seedOk ? 1 : 0, vp.width, vp.height, (int)vp.stretch);
}

void EditorApp::SmokeViewportSample(uint64_t frame) {
    if (!Launch().smokeViewport) return;
    auto& st = viewportSmoke_;
    const renderer::ViewportSettings& vp = ctx_.ProjectViewport();
    if (frame == kfArmGame) {
        tabFocusPending_ = 1; // 下一帧 BuildUI 选 Game 标签页（GameView 即绘）
    } else if (frame == kfSampleGame) {
        GameViewPanel* gv = nullptr;
        for (auto& e : panels_.Entries())
            if (std::strcmp(e.panel->Name(), "Game") == 0)
                gv = static_cast<GameViewPanel*>(e.panel);
        st.aspectDefaultOk = gv && gv->ProjectAspectSelectedForTest();
        const uint32_t w = gv ? gv->CanvasWForTest() : 0;
        const uint32_t h = gv ? gv->CanvasHForTest() : 0;
        st.canvasAspect = h > 0 ? (float)w / (float)h : 0.0f;
        const float designAspect = vp.hasViewport ? (float)vp.width / (float)vp.height : 0.0f;
        st.canvasRatioOk =
            w > 0 && h > 0 && vp.hasViewport && std::fabs(st.canvasAspect - designAspect) <= 0.02f;
        const Camera2D& gc = Viewport().GameCam();
        st.camHalf = gc.halfHeight;
        st.gameCamOk = vp.hasViewport &&
                       std::fabs(st.camHalf - (float)vp.height * 0.5f / std::max(gc.zoom, 1e-6f)) <=
                           0.5f;
        st.dp = gameUi_ ? gameUi_->DpReferenceHeight() : 0;
        st.dpOk = gameUi_ && vp.hasViewport && st.dp == vp.height;
        LEMON_LOG("smoke-viewport-editor：Game 侧 aspect=%d canvas=%ux%u(%.3f) camHalf=%.1f dp=%u",
                  st.aspectDefaultOk ? 1 : 0, w, h, st.canvasAspect, st.camHalf, st.dp);
        tabFocusPending_ = -1; // 下一帧 BuildUI 切 Scene 标签页（SceneView 即绘）
    } else if (frame == kfSampleScene) {
        const Camera2D& sc = Viewport().SceneCam();
        st.sceneHalf = sc.halfHeight;
        st.sceneRefOk =
            vp.hasViewport &&
            std::fabs(st.sceneHalf - (float)vp.height * 0.5f / std::max(sc.zoom, 1e-6f)) <= 0.5f;
        LEMON_LOG("smoke-viewport-editor：Scene 侧 refHalf=%.1f", st.sceneHalf);
    }
}

bool EditorApp::SmokeViewportVerdict() {
    const auto& st = viewportSmoke_;
    const bool pass = st.seedOk && st.aspectDefaultOk && st.canvasRatioOk && st.gameCamOk &&
                      st.dpOk && st.sceneRefOk;
    std::printf("smoke-viewport-editor: 夹具%s / Aspect默认Project%s / 画布比%.3f(4:3)%s / "
                "GameCam半高%.1f(=180)%s / dp=%u(=720)%s / SceneRef半高%.1f(=180)%s => %s\n",
                st.seedOk ? "OK" : "FAIL", st.aspectDefaultOk ? "OK" : "FAIL", st.canvasAspect,
                st.canvasRatioOk ? "OK" : "FAIL", st.camHalf, st.gameCamOk ? "OK" : "FAIL",
                st.dp, st.dpOk ? "OK" : "FAIL", st.sceneHalf, st.sceneRefOk ? "OK" : "FAIL",
                pass ? "PASS" : "FAIL");
    return pass;
}

} // namespace lemon::editor
