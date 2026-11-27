// Lemon 编辑器 — --smoke-ysort 按 Y 排序冒烟（M12 批②；ADR-026 D3 / D4；G5 夹具）
// 夹具 = 程序化播种项目（空目录自足，真项目零污染——smoke-tilemap 同纪律）：
// project.lemon + player.png（红 32×48）/ mob.png（蓝 32×32）两张图集页 + Scenes/YSort.scene：
//   · G5 对 PairPlayer(260,200) / PairMob(260,212)：档内已勾选（flags 12）。怪在屏幕更
//     下方 → 在前；Player.y 改 224 → 玩家在前。手填 order（7 / 3）不参与。
//   · 勾选行对 ManualMob(420,400, order 5) / ManualPlayer(420,412, order 1)：档内未勾
//    （flags 4）→ 手填 order 决定前后（怪在前，虽在屏幕更上方）= 默认不勾与批① 同契约。
//     注入点击检查器「按 Y 排序」勾选 ManualPlayer → order 412 > 5 → 玩家在前；Undo 复原。
//   · 同 Y 密集场：240 只（两页交替）全部 y=600、x 步进 1 重叠、半透明——同 order
//     并列按页成段；首帧 / 往返帧 / Play 帧 / Undo 帧逐位同 = D4 并列防线（无闪烁）。
// 帧链状态机（N≥200，回归 --frames 220）：
//   f30  首帧捕获 A → f31：怪在前 + 勾选行对手填序 + 密集场在画 → 存基线
//   f40  Player.y → 224；f60 捕获 B → f61：玩家在前（翻转）
//   f70  Player.y → 200；f90 捕获 C → f91：与 A 逐位同（往返可逆 + 密集场并列同序）
//   f100 EnterPlayProgrammatic；f120 捕获 D → f121：与 A 逐位同（Play 同链）
//   f122 Play 态 Player.y → 224；f140 捕获 E → f141：玩家在前
//   f150 StopPlay
//   f160 选中 ManualPlayer + 检查器全部展开；f162 起步进注入（移动 / 按下 / 抬起，
//        矩形未登记则逐帧重试到 f165）；f169 读 flags bit3 + 「图层顺序」灰显路径
//   f170 捕获 F → f171：玩家在前；f172 Undo；f174 捕获 G → f176：bit3 清 + 与 A 逐位同
// 质量档钉 Low（无灯无 FX 无脚本）。读回口 = Viewport().GameRenderTarget() +
// DebugRecordTextureCapture（smoke-tilemap 同款）。截帧：LEMON_SMOKE_YSORT_SHOT_DIR=<dir>
// 时各捕获落 PNG（纯观察项，不进裁决——供真人走查对照）。
#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "App/EditorApp.h"
#include "App/ImGuiBackend.h"
#include "Assets/AssetDatabase.h"
#include "Assets/AssetTypes.h"
#include "Components/CoreComponents.h"
#include "Components/RenderComponents.h"
#include "Core/Log.h"
#include "Interaction/ViewportRenderer.h"
#include "Panels/BuiltInPanels.h"
#include "Tooling/TestHooks.h"
#include "stb_image_write.h"

namespace lemon::editor {

namespace {
// 帧号（见头注；改帧号同步回归脚本与批文件）
constexpr uint64_t kYfCapA = 30, kYfFetchA = 31;
constexpr uint64_t kYfFlip = 40, kYfCapB = 60, kYfFetchB = 61;
constexpr uint64_t kYfBack = 70, kYfCapC = 90, kYfFetchC = 91;
constexpr uint64_t kYfPlay = 100, kYfCapD = 120, kYfFetchD = 121;
constexpr uint64_t kYfPlayFlip = 122, kYfCapE = 140, kYfFetchE = 141;
constexpr uint64_t kYfStop = 150;
constexpr uint64_t kYfSelect = 160, kYfInject = 162, kYfInjectDeadline = 165;
constexpr uint64_t kYfCheck = 169, kYfCapF = 170, kYfFetchF = 171;
constexpr uint64_t kYfUndo = 172, kYfCapG = 174, kYfFetchG = 176;

// 夹具常量（guid 段 7e5a… 避开 4700/4710/4720/4730 smoke 族与 tilemap 的 7e59）
constexpr uint64_t kPlayerGuid = 0x7e5a00000000000aull; // player.png 红 32×48
constexpr uint64_t kMobGuid = 0x7e5a00000000000bull;    // mob.png 蓝 32×32
constexpr uint64_t kPairPlayerGuid = 0x7e5a000000001000ull;
constexpr uint64_t kPairMobGuid = 0x7e5a000000001001ull;
constexpr uint64_t kManualMobGuid = 0x7e5a000000002000ull;
constexpr uint64_t kManualPlayerGuid = 0x7e5a000000002001ull;
constexpr uint64_t kCrowdGuidBase = 0x7e5a000000003000ull;
constexpr uint32_t kCrowd = 240;
constexpr uint32_t kRgbaWhite = 0xFFFFFFFFu;
constexpr uint32_t kRgbaCrowd = 0x60FFFFFFu; // 半透明：叠放次序进像素
constexpr uint8_t kR = 220, kG = 60, kB = 60;    // 玩家红
constexpr uint8_t kMr = 60, kMg = 90, kMb = 220; // 怪蓝

// 采样点（世界坐标）。RT 像素换算走 Viewport().WorldToScreen（HiDPI 密度下 RT ≠ 世界坐标）
constexpr float kPairX = 260.0f, kPairOverlapY = 210.0f; // G5 对重叠区（两态都在重叠内）
constexpr float kPairPlayerY = 200.0f, kPairPlayerFlippedY = 224.0f;
constexpr float kManualX = 420.0f, kManualOverlapY = 400.0f; // 勾选行对重叠区
constexpr float kCrowdX = 620.0f, kCrowdY = 600.0f;         // 密集场带内
constexpr float kBgX = 900.0f, kBgY = 300.0f;               // 空白背景

inline uint32_t PxAt(const std::vector<uint8_t>& px, uint32_t w, uint32_t x, uint32_t y,
                     int c) {
    return px[((uint64_t)y * w + x) * 4 + (uint32_t)c];
}

bool Near(const std::vector<uint8_t>& px, uint32_t w, uint32_t x, uint32_t y, int r, int g,
          int b) {
    constexpr int kTol = 24;
    return std::abs((int)PxAt(px, w, x, y, 0) - r) <= kTol &&
           std::abs((int)PxAt(px, w, x, y, 1) - g) <= kTol &&
           std::abs((int)PxAt(px, w, x, y, 2) - b) <= kTol;
}
} // namespace

bool EditorApp::SeedSmokeYsortProject() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path root(launchCopy_.projectDir);
    if (root.empty() || fs::exists(root / "project.lemon", ec)) return true;
    fs::create_directories(root / "Assets", ec);
    fs::create_directories(root / "Scenes", ec);
    {
        std::ofstream f(root / "project.lemon", std::ios::trunc);
        if (!f) {
            LEMON_ERROR("smoke-ysort：夹具播种失败（project.lemon 不可写——磁盘满/"
                        "权限）：%s",
                        root.string().c_str());
            return false;
        }
        f << "{\"schemaVersion\":1,\"name\":\"smoke-ysort\","
             "\"engineVersion\":\"0.6.0-m9\",\"guid\":\"7e5a000000000001\","
             "\"entryScene\":\"Scenes/YSort.scene\"}\n";
    }
    auto writePng = [&](const char* name, uint8_t r, uint8_t g, uint8_t b, uint32_t w,
                        uint32_t h, uint64_t guid) -> bool {
        std::vector<uint8_t> px((size_t)w * h * 4);
        for (size_t i = 0; i < px.size(); i += 4) {
            px[i] = r;
            px[i + 1] = g;
            px[i + 2] = b;
            px[i + 3] = 255;
        }
        const fs::path png = root / "Assets" / name;
        if (!stbi_write_png(png.string().c_str(), (int)w, (int)h, 4, px.data(), (int)w * 4)) {
            LEMON_ERROR("smoke-ysort：夹具播种失败（PNG 写入）：%s", png.string().c_str());
            return false;
        }
        std::ofstream m(png.string() + ".meta", std::ios::trunc);
        m << "{\"guid\":\"" << assets::GuidToHex(guid)
          << "\",\"type\":\"sprite\",\"hash\":0,\"importedAt\":0}";
        return (bool)m;
    };
    if (!writePng("player.png", kR, kG, kB, 32, 48, kPlayerGuid)) return false;
    if (!writePng("mob.png", kMr, kMg, kMb, 32, 32, kMobGuid)) return false;

    std::ostringstream s;
    auto ent = [&](uint64_t guid, const char* tag, float x, float y, uint64_t sprite,
                   int sortOrder, uint32_t color, bool ysort) {
        s << "{\"components\":{"
          << "\"Meta\":{\"guid\":" << guid
          << ",\"layer\":0,\"prefabId\":0,\"tag\":\"" << tag << "\",\"team\":2},"
          << "\"Transform2D\":{\"pos\":[" << x << ".0," << y << ".0],\"rot\":0.0,"
             "\"scale\":[1.0,1.0]},"
          << "\"SpriteRenderer\":{\"colorRGBA\":" << color << ",\"flags\":" << (ysort ? 12 : 4)
          << ",\"sortOrder\":" << sortOrder << ",\"sortingLayer\":0,\"spriteGuid\":" << sprite
          << ",\"spriteId\":0}}},";
    };
    s << "{\"schemaVersion\":2,\"name\":\"YSort\",\"entities\":[";
    // G5 对：两页都勾选；手填 order 7 / 3 反着写——勾选后不参与（怪 order 小却在前面）
    ent(kPairPlayerGuid, "PairPlayer", kPairX, kPairPlayerY, kPlayerGuid, 7, kRgbaWhite, true);
    ent(kPairMobGuid, "PairMob", kPairX, 212.0f, kMobGuid, 3, kRgbaWhite, true);
    // 勾选行对：未勾 → 手填 order 决定（怪 5 > 玩家 1，怪在屏幕更上方却在前）
    ent(kManualMobGuid, "ManualMob", kManualX, 400.0f, kMobGuid, 5, kRgbaWhite, false);
    ent(kManualPlayerGuid, "ManualPlayer", kManualX, 412.0f, kPlayerGuid, 1, kRgbaWhite, false);
    // 同 Y 密集场：全部 y=600、x 步进 1（32px 宽 → 每列约 32 只重叠）
    for (uint32_t i = 0; i < kCrowd; ++i)
        ent(kCrowdGuidBase + i, "Crowd", 500.0f + (float)i, kCrowdY,
            i % 2 ? kMobGuid : kPlayerGuid, 0, kRgbaCrowd, true);
    std::string text = s.str();
    text.pop_back(); // 末实体后的逗号
    text += "]}";
    {
        std::ofstream f(root / "Scenes" / "YSort.scene", std::ios::trunc);
        if (!f) {
            LEMON_ERROR("smoke-ysort：夹具播种失败（YSort.scene 不可写）");
            return false;
        }
        f << text;
    }
    LEMON_LOG("smoke-ysort：夹具项目已播种 → %s", root.string().c_str());
    return true;
}

void EditorApp::SmokeYsortSeed() {
    if (!Launch().smokeYsort) return;
    auto& st = ysort_;
    // 质量档钉 Low（fxChain 关 = 最简渲染路径）；注入吃默认布局（同 smoke-ui）
    Viewport().Quality().SetTier(renderer::QualityTier::Low);
    forceDefaultLayout_ = true;
    if (const char* dir = std::getenv("LEMON_SMOKE_YSORT_SHOT_DIR")) st.shotDir = dir;
    const std::string path = launchCopy_.projectDir + "/Scenes/YSort.scene";
    if (!ctx_.OpenScene(path)) {
        LEMON_ERROR("smoke-ysort：夹具场景打开失败：%s", path.c_str());
        st.seedOk = false;
        return;
    }
    uint32_t crowd = 0;
    ctx_.ActiveScene().Each([&](ecs::Entity e) {
        const ecs::Meta* m = ctx_.ActiveScene().TryGet<ecs::Meta>(e);
        if (!m) return;
        if (std::strcmp(m->tag, "PairPlayer") == 0) st.pairPlayer = e;
        else if (std::strcmp(m->tag, "PairMob") == 0) st.pairMob = e;
        else if (std::strcmp(m->tag, "ManualMob") == 0) st.manualMob = e;
        else if (std::strcmp(m->tag, "ManualPlayer") == 0) st.manualPlayer = e;
        else if (std::strcmp(m->tag, "Crowd") == 0) ++crowd;
    });
    // G5 前提：玩家与怪分属不同图集页（同页则本冒烟证明不了跨页插序）
    const AssetEntry* pe = ctx_.Assets().FindByGuid(kPlayerGuid);
    const AssetEntry* me = ctx_.Assets().FindByGuid(kMobGuid);
    const renderer::AtlasRegistry& reg = Viewport().Assets().Registry();
    const bool twoPages = pe && me && pe->spriteId && me->spriteId &&
                          reg.GetSprite(pe->spriteId).atlasIndex !=
                              reg.GetSprite(me->spriteId).atlasIndex;
    auto flagsOf = [&](ecs::Entity e) {
        const ecs::SpriteRenderer* sr = e.IsNull() ? nullptr
                                                   : ctx_.ActiveScene().TryGet<ecs::SpriteRenderer>(e);
        return sr ? sr->flags : 0;
    };
    st.seedOk = !st.pairPlayer.IsNull() && !st.pairMob.IsNull() && !st.manualPlayer.IsNull() &&
                !st.manualMob.IsNull() && crowd == kCrowd && twoPages &&
                flagsOf(st.pairPlayer) == (ecs::kSrEnabled | ecs::kSrYSort) &&
                flagsOf(st.pairMob) == (ecs::kSrEnabled | ecs::kSrYSort) &&
                flagsOf(st.manualPlayer) == ecs::kSrEnabled &&
                flagsOf(st.manualMob) == ecs::kSrEnabled;
    const uint32_t pagePlayer = pe && pe->spriteId ? reg.GetSprite(pe->spriteId).atlasIndex : ~0u;
    const uint32_t pageMob = me && me->spriteId ? reg.GetSprite(me->spriteId).atlasIndex : ~0u;
    LEMON_LOG("smoke-ysort：夹具装载 seed=%d（两页=%d pagePlayer=%u pageMob=%u 密集场=%u）",
              st.seedOk ? 1 : 0, twoPages ? 1 : 0, pagePlayer, pageMob, crowd);
}

void EditorApp::SmokeYsortFrame(uint64_t frame) {
    if (!Launch().smokeYsort) return;
    auto& st = ysort_;
    auto request = [&](int kind) {
        st.capReq = 1;
        st.capFrame = frame;
        st.capKind = kind;
    };
    auto movePairPlayer = [&](float y) {
        if (!st.pairPlayer.IsNull())
            ctx_.ActiveScene().Get<ecs::Transform2D>(st.pairPlayer).pos.y = y; // Play 态 = Play 世界
    };
    if (frame == kYfCapA) {
        request(1);
    } else if (frame == kYfFlip) {
        movePairPlayer(kPairPlayerFlippedY);
    } else if (frame == kYfCapB) {
        request(2);
    } else if (frame == kYfBack) {
        movePairPlayer(kPairPlayerY);
    } else if (frame == kYfCapC) {
        request(3);
    } else if (frame == kYfPlay) {
        if (!EnterPlayProgrammatic()) {
            LEMON_ERROR("smoke-ysort：进入 Play 失败");
            st.seedOk = false;
        }
    } else if (frame == kYfCapD) {
        request(4);
    } else if (frame == kYfPlayFlip) {
        movePairPlayer(kPairPlayerFlippedY);
    } else if (frame == kYfCapE) {
        request(5);
    } else if (frame == kYfStop) {
        if (ctx_.Playing() && !StopPlay()) LEMON_ERROR("smoke-ysort：Stop 失败");
        // Stop 重建编辑场景（快照回放）→ 句柄换新代，按 tag 重解析后再注入
        ctx_.ActiveScene().Each([&](ecs::Entity e) {
            const ecs::Meta* m = ctx_.ActiveScene().TryGet<ecs::Meta>(e);
            if (!m) return;
            if (std::strcmp(m->tag, "PairPlayer") == 0) st.pairPlayer = e;
            else if (std::strcmp(m->tag, "PairMob") == 0) st.pairMob = e;
            else if (std::strcmp(m->tag, "ManualMob") == 0) st.manualMob = e;
            else if (std::strcmp(m->tag, "ManualPlayer") == 0) st.manualPlayer = e;
        });
    } else if (frame == kYfSelect) {
        // 勾选行真人路径：选中 → 组件头默认折叠 → 全部展开 → 点击复选框
        ctx_.Select(st.manualPlayer, false);
        for (auto& e : panels_.Entries())
            if (std::strcmp(e.panel->Name(), "Inspector") == 0)
                static_cast<InspectorPanel*>(e.panel)->RequestExpandAll();
        st.injectStep = 1;
    } else if (frame >= kYfInject && st.injectStep >= 1 && st.injectStep <= 3) {
        // 注入纪律（smoke-ui 坑①）：位置帧与按键帧分开（ImGui 输入队列节流——同帧
        // 「位置变 + 按键变」按键推迟一帧）；逐帧重注位置（否则跳回真实光标处）
        if (st.injectStep == 1) {
            ImVec2 mn, mx;
            if (testhooks::Find("SpriteRenderer.ysort", mn, mx)) {
                st.injectPt = Vec2{(mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f};
                ui_->SetInputOverride(st.injectPt.x, st.injectPt.y, -1); // 只动位置
                st.injectStep = 2;
            } else if (frame >= kYfInjectDeadline) {
                ImVec2 a, b;
                const ecs::Entity sel =
                    ctx_.Selection().empty() ? ecs::Entity{} : ctx_.Selection().front();
                const ecs::Meta* m = sel.IsNull() ? nullptr : ctx_.ActiveScene().TryGet<ecs::Meta>(sel);
                LEMON_ERROR("smoke-ysort：检查器「按 Y 排序」复选框矩形未登记（面板不可见？）"
                            " sel=%s manualPlayer=%s layerRect=%d",
                            m ? m->tag : "<null>", st.manualPlayer.IsNull() ? "<null>" : "set",
                            testhooks::Find("SpriteRenderer.sortingLayer", a, b) ? 1 : 0);
                st.injectStep = -1;
            }
        } else {
            ui_->SetInputOverride(st.injectPt.x, st.injectPt.y, st.injectStep == 2 ? 1 : 0);
            ++st.injectStep; // 2 按下 → 3 抬起（Checkbox 松手翻转 + Deactivated 入属性轨）
        }
    } else if (frame == kYfCheck) {
        const uint8_t flags =
            ctx_.ActiveScene().Get<ecs::SpriteRenderer>(st.manualPlayer).flags;
        ImVec2 mn, mx;
        st.grayOk = (flags & ecs::kSrYSort) != 0 &&
                    testhooks::Find("SpriteRenderer.sortOrder.gray", mn, mx);
        st.checkOk = (flags & ecs::kSrYSort) != 0 && (flags & ecs::kSrEnabled) != 0; // 像素位在 f171 补
        LEMON_LOG("smoke-ysort: 勾选行 flags=%u 灰显=%d（注入步 %d）", flags, st.grayOk ? 1 : 0,
                  st.injectStep);
    } else if (frame == kYfCapF) {
        request(6);
    } else if (frame == kYfUndo) {
        if (!ctx_.Undo().Undo()) LEMON_ERROR("smoke-ysort：Undo 栈空（勾选未入属性轨）");
    } else if (frame == kYfCapG) {
        request(7);
    }
}

void EditorApp::SmokeYsortCapture(rhi::CommandList& cl, uint64_t frame) {
    // 仅捕获请求所属帧录制（fetch 帧重录 = 取回像素晚一帧——smoke-light 同款）
    if (!Launch().smokeYsort || ysort_.capReq == 0 || frame != ysort_.capFrame) return;
    const rhi::Texture tex = Viewport().GameRenderTarget();
    if (tex.IsValid()) cl.DebugRecordTextureCapture(tex);
}

void EditorApp::SmokeYsortSample(uint64_t frame) {
    if (!Launch().smokeYsort) return;
    auto& st = ysort_;
    const uint64_t fetchAt[7] = {kYfFetchA, kYfFetchB, kYfFetchC, kYfFetchD,
                                 kYfFetchE, kYfFetchF, kYfFetchG};
    int kind = 0;
    for (int i = 0; i < 7; ++i)
        if (frame == fetchAt[i]) kind = i + 1;
    if (kind == 0 || st.capReq == 0 || st.capKind != kind) return;
    std::vector<uint8_t> px;
    uint32_t w = 0, h = 0;
    const bool ok = device_->DebugFetchTextureCapture(px, w, h) && !px.empty();
    st.capReq = 0;
    if (!ok) {
        LEMON_ERROR("smoke-ysort：捕获段 %d 取回失败", kind);
        return;
    }
    auto at = [&](float wx, float wy, int& x, int& y) {
        const Vec2 scr = Viewport().WorldToScreen(Viewport().GameCam(), Vec2{wx, wy}, w, h);
        x = std::clamp((int)scr.x, 0, (int)w - 1);
        y = std::clamp((int)scr.y, 0, (int)h - 1);
    };
    auto nearAt = [&](float wx, float wy, int r, int g, int b) {
        int x, y;
        at(wx, wy, x, y);
        return Near(px, w, (uint32_t)x, (uint32_t)y, r, g, b);
    };
    auto sameAsBase = [&]() {
        return st.baseOk && w == st.w && h == st.h && px.size() == st.basePx.size() &&
               std::memcmp(px.data(), st.basePx.data(), px.size()) == 0;
    };
    // 落盘口径 = 交换链回读（smoke-assets 同款：不翻转）
    if (!st.shotDir.empty()) {
        static const char* kNames[7] = {"1-base", "2-flip",   "3-back", "4-play",
                                        "5-play-flip", "6-checked", "7-undo"};
        std::error_code dirEc;
        std::filesystem::create_directories(st.shotDir, dirEc);
        const std::string p = st.shotDir + "/ysort-" + kNames[kind - 1] + ".png";
        stbi_write_png(p.c_str(), (int)w, (int)h, 4, px.data(), (int)w * 4);
    }
    switch (kind) {
        case 1: {
            st.baseOk = true;
            st.w = w;
            st.h = h;
            st.basePx = px;
            st.manualOk = nearAt(kManualX, kManualOverlapY, kMr, kMg, kMb); // 怪 order 5 在前
            st.flipOk = nearAt(kPairX, kPairOverlapY, kMr, kMg, kMb);       // 怪更靠下 → 在前
            int bx, by, cx, cy;
            at(kBgX, kBgY, bx, by);
            at(kCrowdX, kCrowdY, cx, cy);
            st.crowdOk = (PxAt(px, w, (uint32_t)cx, (uint32_t)cy, 0) != PxAt(px, w, (uint32_t)bx, (uint32_t)by, 0)) ||
                         (PxAt(px, w, (uint32_t)cx, (uint32_t)cy, 2) != PxAt(px, w, (uint32_t)bx, (uint32_t)by, 2));
            std::printf("smoke-ysort: 首帧 %ux%u 密集场像素 rgb=%u,%u,%u 背景 rgb=%u,%u,%u\n", w, h,
                        PxAt(px, w, (uint32_t)cx, (uint32_t)cy, 0), PxAt(px, w, (uint32_t)cx, (uint32_t)cy, 1),
                        PxAt(px, w, (uint32_t)cx, (uint32_t)cy, 2), PxAt(px, w, (uint32_t)bx, (uint32_t)by, 0),
                        PxAt(px, w, (uint32_t)bx, (uint32_t)by, 1), PxAt(px, w, (uint32_t)bx, (uint32_t)by, 2));
            break;
        }
        case 2: st.flipOk = st.flipOk && nearAt(kPairX, kPairOverlapY, kR, kG, kB); break;
        case 3: st.backSameOk = sameAsBase(); break;
        case 4: st.playSameOk = sameAsBase(); break;
        case 5: st.playFlipOk = nearAt(kPairX, kPairOverlapY, kR, kG, kB); break;
        case 6: st.checkOk = st.checkOk && nearAt(kManualX, kManualOverlapY, kR, kG, kB); break;
        case 7: {
            const uint8_t flags =
                ctx_.ActiveScene().Get<ecs::SpriteRenderer>(st.manualPlayer).flags;
            ImVec2 mn, mx;
            st.undoOk = flags == ecs::kSrEnabled &&
                        !testhooks::Find("SpriteRenderer.sortOrder.gray", mn, mx) && sameAsBase();
            break;
        }
        default: break;
    }
    LEMON_LOG("smoke-ysort: 捕获段 %d %s", kind, ok ? "OK" : "FAIL");
}

bool EditorApp::SmokeYsortVerdict() {
    const auto& st = ysort_;
    const bool pass = st.seedOk && st.baseOk && st.crowdOk && st.manualOk && st.flipOk &&
                      st.backSameOk && st.playSameOk && st.playFlipOk && st.checkOk &&
                      st.grayOk && st.undoOk;
    std::printf("smoke-ysort: 夹具装载%s / 默认排序(未勾)%s / 翻转 Edit%s Play%s / "
                "往复原%s Play同链%s / 勾选行%s 灰显%s Undo%s / 同Y密集场%s => %s\n",
                st.seedOk ? "OK" : "FAIL", st.manualOk ? "OK" : "FAIL",
                st.flipOk ? "OK" : "FAIL", st.playFlipOk ? "OK" : "FAIL",
                st.backSameOk ? "逐位同" : "FAIL", st.playSameOk ? "逐位同" : "FAIL",
                st.checkOk ? "OK" : "FAIL", st.grayOk ? "OK" : "FAIL",
                st.undoOk ? "OK" : "FAIL", st.crowdOk ? "在画" : "FAIL",
                pass ? "PASS" : "FAIL");
    return pass;
}

} // namespace lemon::editor
