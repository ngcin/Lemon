// Lemon 编辑器 — --smoke-td 冒烟（M9 批⑦ ⑦b：TD 模板 10 波自动通关）
// 复用 --smoke-template 的机器件（EditorAppSmokeTpl.cpp 先例）：向导复制播种 →
// 标准 OpenProjectPipeline → 开入口场景 → playTest 进 Play → 帧尾状态机驱动。
// 与 smoke-template 的差异面：
//   * 摆塔输入 = 引擎直灌点击三帧（SetPointer→down→up）打 build 文档的格子
//     按钮（TryGetItemCenter 寻条目 / TryGetElementBox 寻塔型按钮）——正是
//     批文件 §3.3 定案的玩家真实输入路径（UiEvent → #16 → C# → 落塔）；
//   * 漏怪路径 = 波 3 起掐全部 Shooter（interval→3600，ArmDeathPressure 同款
//     夹具手法）→ 怪必然走到基地 → TdMobScan 扣血销毁 → 见血即恢复火力；
//   * 失败分支 = 胜利后 C# 侧写基地 Health=0 → TdBaseScan 见 0 → 失败屏。
// 断言（§7 ⑦b 清单 + ⑧）：三塔型真建 ×3 + 金币不足拒绝 + 10 波 WaveStart + 胜利屏
// 在场 + 基地见血未破（漏怪路径实证）+ 金币守恒（kGold0+赏金×击杀 == 余+费，
// 常量与生成器单源）+ 失败屏 + 火力恢复；⑧ = 波次横幅元素盒 + 图鉴 506 行
//（5 目录 + 500 env 合成——08 随迁判据真 DOM 面）+ 第二局 RtUi "td-col" 跨局
// 回读对账 + codex 帧耗帧差记录（DevLog 判读，非门禁）；td-render-fix =
// 实体精灵可见性双闸（场景基数 ≥ kPreplacedTowers + 漏怪窗 prefab 孵化峰值）。
#include "App/EditorApp.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <utility>
#include <vector>

#include "Assets/AssetDatabase.h"
#include "Assets/ProjectWizard.h"
#include "Components/BehaviorComponents.h"
#include "Components/CoreComponents.h"
#include "Components/GameplayComponents.h"
#include "Components/RenderComponents.h" // ecs::kSrEnabled（启用精灵计数断言）
#include "Core/Log.h"
#include "Core/Process.h" // CurrentProcessId（tempdir 唯一名；Windows 阻断项①）
#include "EditorContext.h"
#include "Templates/TdTemplateGen.h" // 经济常量（守恒式与生成器单源）
#include "Ui/UiSubsystem.h"

namespace lemon::editor {

namespace {
using namespace td_template;

struct TdSmokeState {
    // 事件计数 sink（Death 按 FlowFollower 过滤 = 怪死；弹体寿终不入账——与
    // C# TdFlow.OnDeath 同口径，守恒式两侧数同一个集合）
    int waveStarts = 0, mobDeaths = 0;

    // 直灌点击三帧机（smoke-template 卡片机器同款：定位帧建悬停 → down → up）
    int clickPhase = 0, clickCooldown = 0;
    bool pointerHold = false;
    char clickItem[40] = "";      // 待发：建造台条目（TryGetItemCenter 寻中心）
    char wantPick[40] = "";       // 待发：静态按钮（TryGetElementBox 寻盒心）
    char wantPickItem[40] = "";   // ⑧ 待发：选塔容器条目（TryGetItemCenter 寻中心）
    char wantPickDoc[48] = "";    // ⑧ wantPick 目标文档（空 = 主建造栏）

    // 阶段机（stage 注见 Sample 内；奇偶 = 请求/验证 交替）
    int stage = 0;
    int towers0 = -1;          // 进 Play 时 Shooter 基数（= 6 预摆塔）
    uint32_t gold0 = 0;        // 建造前 Inventory.gold（与 kGold0 对账）
    float baseHpFull = 0;
    bool padsSeen = false;     // 建造台容器 12 条（tile==2 全量入列）
    bool builtArrow = false, builtCannon = false, blockedSlow = false,
         builtSlow = false;

    // 漏怪路径（波 3 掐火 → 基地见血 → 恢复）
    std::vector<std::pair<ecs::Entity, float>> muted; // (实体, 原 interval)
    bool shootersMuted = false, shootersRestored = false;

    // 终态快照（verdict 时已 ExitPlay 回编辑档——Play 态数值必须现场快照；
    // 波次/击杀在胜利时点快照，防第二局（失败分支）计数污染守恒式）
    bool victoryShown = false;
    uint64_t victoryAt = 0;
    float baseHpAtVictory = -1;
    int towersAtVictory = -1;
    uint32_t goldAtVictory = 0;
    int mobDeathsAtVictory = 0;
    int wavesAtVictory = 0;
    bool defeatShown = false;
    // 双 Play 段（批⑩ replayStage 先例：Stop→再进 Play 跑失败分支——第一局
    // 胜利后 TdFlow.ended 位挡掉注入，第二局 Reset + ended=false 才走得通）
    bool replayStopOk = false, replayEnterOk = false, secondReady = false;

    // ⑧ 批新增：横幅窗内机会采样 / 图鉴 505 行（env 压测）/ RtUi 跨局回读 /
    // 帧耗实测（present=FIFO 帧差被 vsync 量子化——重灌帧 vs 前帧双读数：
    // 重灌帧未跨量子 = 全帧工作量含 505 行 DOM 重建仍在单 vsync 预算内；
    // DevLog 记录判读，非门禁）
    bool bannerSeen = false;
    bool codexShown = false, codexClosedOk = false;
    int codexRows = -1;
    float codexFrameMs = -1, codexBaseMs = -1;
    float colFrac = -1;
    char colText[48] = "";
    std::chrono::steady_clock::time_point lastSample{};

    // td-render-fix（2026-11-16 td-test 发现 1/3 防线）：实体精灵可见性双断言——
    // sprites0 = 进 Play 场景面基数（flags 启用 + guid 归一；模板 flags:0 缺陷即
    // 此处红）；maxSpritesLeak = 掐火漏怪窗峰值（怪/弹/摆塔皆 prefab 孵化，孵化
    // 子树不归一 spriteId=0 恒不渲染即此处红——峰值采样对怪群波动鲁棒）
    int sprites0 = -1;
    int maxSpritesLeak = -1;
};
TdSmokeState g_tdSmoke;

constexpr const char* kVictoryDoc = "Assets/UI/td-victory.rml";
constexpr const char* kDefeatDoc = "Assets/UI/td-defeat.rml";
static_assert(kCodexStressRows == 500,
              "回归步 env LEMON_TD_CODEX_STRESS 与本断言成对改（tools/editor-regression.sh）");

int CountShooters(EditorContext& ctx) {
    int n = 0;
    ctx.ActiveScene().View<ecs::Shooter>().each([&](auto, ecs::Shooter&) { ++n; });
    return n;
}

/// 启用且已归一的实体精灵数（渲染提取双闸的可见性代理：SceneExtractor 只画
/// flags&kSrEnabled 且 atlas.IsValidSprite 的 SpriteRenderer——id 0 恒无效，
/// 故 id≠0 + 启用 = 会进提取；不去 atlas 查悬空是留量：悬空 = 体检红字另案）
int CountEnabledSprites(EditorContext& ctx) {
    int n = 0;
    ctx.ActiveScene().View<ecs::SpriteRenderer>().each(
        [&](auto, ecs::SpriteRenderer& sr) {
            if ((sr.flags & ecs::kSrEnabled) && sr.spriteId != 0) ++n;
        });
    return n;
}

/// Flow 实体的 Inventory.gold（模板内唯一 Inventory 持有者；多持有者取小防御）
uint32_t ReadGold(EditorContext& ctx) {
    uint32_t g = 0;
    bool seen = false;
    ctx.ActiveScene().View<ecs::Inventory>().each(
        [&](auto, ecs::Inventory& inv) {
            if (!seen || inv.gold < g) g = inv.gold;
            seen = true;
        });
    return seen ? g : 0;
}

/// 基地（NavGoal 唯一持有者）当前血量。NavGoal 是零成员 tag——each 只收实体。
float ReadBaseHp(EditorContext& ctx) {
    float hp = -1;
    ctx.ActiveScene().View<ecs::NavGoal>().each([&](auto ent) {
        if (const ecs::Health* h = ctx.ActiveScene().TryGet<ecs::Health>(
                ecs::Scene::FromEntt(ent)))
            hp = h->cur;
    });
    return hp;
}
} // namespace

// ---- --smoke-td 向导复制播种（SmokeTplSeedProject 同款：tower-defense 分支）----
bool EditorApp::SmokeTdSeedProject() {
    if (!Launch().smokeTd) return true;
#ifndef LEMON_SCRIPT_DIR
    LEMON_ERROR("--smoke-td 需要 LEMON_BUILD_SCRIPTING=ON 构建");
    return false;
#else
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path tmp = fs::temp_directory_path() /
                         ("lemon-smoke-td-" + std::to_string(lemon::CurrentProcessId()));
    fs::remove_all(tmp, ec);
    ProjectDesc d;
    d.parentDir = tmp.string();
    d.name = "TdSmoke";
    d.sdkDir = LEMON_SCRIPT_DIR;
    d.engineVersion = "0.5.0-m9";
    d.templateName = "tower-defense";
    d.templateDir = std::string(LEMON_TEMPLATE_DIR) + "/tower-defense";
    const std::string root = ProjectWizard::Create(d);
    if (root.empty()) {
        LEMON_ERROR("smoke-td：向导复制失败（模板缺失/不可写）");
        return false;
    }
    launchCopy_.projectDir = root;
    launch_ = &launchCopy_;
    LEMON_LOG("smoke-td: 向导复制 OK %s", root.c_str());
    return true;
#endif
}

// ---- --smoke-td 场景播种（开入口场景；守恒断言基数 = 载入实体数）----
bool EditorApp::SmokeTdSeedScene() {
    if (!ctx_.OpenScene(launch_->projectDir + "/Scenes/TowerDefense.scene")) return false;
    smokeSeeded_ = ctx_.ActiveScene().AliveCount();
    forceDefaultLayout_ = true; // Scene 面板前台（通用裁决 overlay/grid 防线依赖）
    return true;
}

// ---- --smoke-td Play 前置：事件计数 sink ----
void EditorApp::SmokeTdPlaySetup() {
    if (Launch().smokeTd && ctx_.Playing()) {
        ctx_.ActiveWorld().SetEventSink(
            [](ecs::World& w, const ecs::EventPacket& p) {
                if (p.type == ecs::GameEvent::WaveStart) ++g_tdSmoke.waveStarts;
                else if (p.type == ecs::GameEvent::Death) {
                    // 只数怪死（弹体寿终的 Death 无 FlowFollower）
                    if (ecs::Scene* s = w.ActiveScene();
                        s && s->Has<ecs::FlowFollower>(p.src))
                        ++g_tdSmoke.mobDeaths;
                }
            });
    }
}

// ---- --smoke-td 帧采样（阶段机；帧尾钩子 = SmokeTplSample 同点位）----
// 阶段表：0 建造台就位+基数 → (1 请求选箭塔 / 2 请求落首格 / 3 验证) →
// (4/5/6 炮塔同型) → (7/8/9 缓塔：金币不足被拒——塔数金币纹丝不动）→
// (10 攒金重试 / 11 验证落成) → 12 波 3 掐火 → 13 见血恢复 → 14 胜利快照 →
// 15 驻留 90 帧注入失败 → 16 失败屏在场。
void EditorApp::SmokeTdSample(uint64_t frame) {
    if (!Launch().smokeTd) return;
    TdSmokeState& st = g_tdSmoke;

    // ---- 双 Play 段（住 Playing() 守卫外——Stop 后再进 Play 前的帧是编辑态，
    // 批⑩ replayStage 先例：帧尾钩子内直调 StopPlay/EnterPlayProgrammatic）----
    if (st.stage == 15) { // 胜利驻留 90 帧（快照稳定窗）→ Stop
        if (frame >= st.victoryAt + 90) {
            st.replayStopOk = StopPlay();
            st.stage = st.replayStopOk ? 16 : 20;
        }
        return;
    }
    if (st.stage == 16) { // 再进 Play（第二局 = 失败分支载体：新局 TdState.Reset
                          // + ended=false，第一局被 ended 位挡掉的注入才走得通）
        st.replayEnterOk = EnterPlayProgrammatic();
        if (st.replayEnterOk) SmokeTdPlaySetup(); // 新 Play World：sink 重挂
        st.stage = st.replayEnterOk ? 17 : 20;
        return;
    }
    if (st.stage == 17) { // 新局 ready（TdFlow.Start 已跑 = BuildDoc 再显）→
                          // ⑧ RtUi 回读快照（LoadCol 读盘镜像）→ 注入失败分支
        if (ctx_.Playing() && gameUi_ &&
            gameUi_->IsDocumentShown(kTdBuildDoc)) {
            const ecs::RtUiChannel& rt = ctx_.ActiveWorld().RtUi();
            for (uint32_t i = 0; i < rt.Count(); ++i) {
                const ecs::RtUiSlot& s = rt.At(i);
                if (std::strcmp(s.key, kTdColKey) == 0) {
                    st.colFrac = s.frac;
                    std::snprintf(st.colText, sizeof st.colText, "%s", s.text);
                }
            }
            st.secondReady = true;
            ctx_.ActiveScene().View<ecs::NavGoal>().each([&](auto ent) {
                if (ecs::Health* hp = ctx_.ActiveScene().TryGet<ecs::Health>(
                        ecs::Scene::FromEntt(ent)))
                    hp->cur = 0.f;
            });
            st.stage = 18;
        }
        return;
    }
    if (st.stage == 18) { // 失败屏在场（TdBaseScan 见 0 → Update End(false) 全链）
        if (ctx_.Playing() && gameUi_ && gameUi_->IsDocumentShown(kDefeatDoc)) {
            st.defeatShown = true;
            st.stage = 19; // 终态（预算余量帧空转）
        }
        return;
    }
    if (!ctx_.Playing() || !gameUi_) return;

    // ---- ⑧ 帧耗实测（重灌帧 + 前帧双帧差；FIFO 量子化口径见成员注）----
    const auto nowS = std::chrono::steady_clock::now();
    if (st.lastSample.time_since_epoch().count() != 0) {
        const double ms =
            std::chrono::duration<double, std::milli>(nowS - st.lastSample).count();
        if (ms > 0.0 && ms < 1000.0) {
            st.codexBaseMs = st.codexFrameMs;
            st.codexFrameMs = (float)ms;
        }
    }
    st.lastSample = nowS;

    // ---- ⑧ 横幅机会采样（波次窗内元素盒有效即置位；display:none 盒 = 0）----
    if (st.waveStarts >= 1 && !st.bannerSeen) {
        float bw = 0, bh = 0, bx = 0, by = 0;
        if (gameUi_->TryGetElementBox(kTdBuildDoc, "td-banner", &bw, &bh, &bx,
                                      &by) &&
            bh > 1.f)
            st.bannerSeen = true;
    }

    // ---- 直灌三帧机（idle = 无相位/无冷却/无待发）----
    if (st.clickCooldown > 0) --st.clickCooldown;
    if (st.clickPhase == 1) {
        gameUi_->ProcessMouseButton(0, true);
        st.clickPhase = 2;
    } else if (st.clickPhase == 2) {
        gameUi_->ProcessMouseButton(0, false);
        st.clickPhase = 0;
        st.pointerHold = false;
        st.clickCooldown = 20; // UiEvent → #16 → C# → 实体/写回 往返余量
    } else if (st.clickItem[0] != '\0') {
        float cx, cy;
        if (gameUi_->TryGetItemCenter(kTdBuildDoc, "td-stage", st.clickItem, &cx,
                                      &cy)) {
            gameUi_->SetPointer((int)cx, (int)cy, true);
            st.pointerHold = true;
            st.clickPhase = 1;
            st.clickItem[0] = '\0';
        }
    } else if (st.wantPick[0] != '\0') {
        const char* doc = st.wantPickDoc[0] != '\0' ? st.wantPickDoc : kTdBuildDoc;
        float w = 0, h = 0, x = 0, y = 0;
        if (gameUi_->TryGetElementBox(doc, st.wantPick, &w, &h, &x, &y) &&
            w > 1.f && h > 1.f) {
            gameUi_->SetPointer((int)(x + w * 0.5f), (int)(y + h * 0.5f), true);
            st.pointerHold = true;
            st.clickPhase = 1;
            st.wantPick[0] = '\0';
            st.wantPickDoc[0] = '\0';
        }
    } else if (st.wantPickItem[0] != '\0') {
        // ⑧ 选塔容器条目（图示化后三塔按钮 = towers 容器行，非静态 id）
        float cx = 0, cy = 0;
        if (gameUi_->TryGetItemCenter(kTdBuildDoc, "towers", st.wantPickItem, &cx,
                                      &cy)) {
            gameUi_->SetPointer((int)cx, (int)cy, true);
            st.pointerHold = true;
            st.clickPhase = 1;
            st.wantPickItem[0] = '\0';
        }
    }
    const bool idle = st.clickPhase == 0 && st.clickCooldown == 0 &&
                      st.clickItem[0] == '\0' && st.wantPick[0] == '\0' &&
                      st.wantPickItem[0] == '\0';

    switch (st.stage) {
    case 0: // 建造台容器就位（tile==2 → 12 条）+ 基数快照
        if (gameUi_->ContainerItemCount(kTdBuildDoc, "td-stage") == 12) {
            st.padsSeen = true;
            st.towers0 = CountShooters(ctx_);
            st.gold0 = ReadGold(ctx_);
            st.baseHpFull = ReadBaseHp(ctx_);
            st.sprites0 = CountEnabledSprites(ctx_); // 可见性断言基数（≥ 预摆塔数）
            st.stage = 1;
        }
        break;
    case 1: // 选「箭塔」（⑧ 容器化：towers 容器行 "arrow"）
        if (idle) {
            std::snprintf(st.wantPickItem, sizeof st.wantPickItem, "arrow");
            st.stage = 2;
        }
        break;
    case 2: // 落首格（5,6）
        if (idle) {
            std::snprintf(st.clickItem, sizeof st.clickItem, "5,6");
            st.stage = 3;
        }
        break;
    case 3: // 验证：塔 +1 且金币 = g0-40（真走 UiEvent→C#→Instantiate→扣费全链）
        if (idle && CountShooters(ctx_) == st.towers0 + 1 &&
            ReadGold(ctx_) == st.gold0 - kCostArrow) {
            st.builtArrow = true;
            st.stage = 4;
        }
        break;
    case 4:
        if (idle) {
            std::snprintf(st.wantPickItem, sizeof st.wantPickItem, "cannon");
            st.stage = 5;
        }
        break;
    case 5:
        if (idle) {
            std::snprintf(st.clickItem, sizeof st.clickItem, "7,10");
            st.stage = 6;
        }
        break;
    case 6: // 验证：塔 +2 且金币 = g0-90
        if (idle && CountShooters(ctx_) == st.towers0 + 2 &&
            ReadGold(ctx_) == st.gold0 - kCostArrow - kCostCannon) {
            st.builtCannon = true;
            st.stage = 7;
        }
        break;
    case 7:
        if (idle) {
            std::snprintf(st.wantPickItem, sizeof st.wantPickItem, "slow");
            st.stage = 8;
        }
        break;
    case 8: // 落第三格——金币余 10 < 45：C# 应拒绝
        if (idle) {
            std::snprintf(st.clickItem, sizeof st.clickItem, "5,14");
            st.stage = 9;
        }
        break;
    case 9: // 验证拒绝：塔数/金币纹丝不动（冷却 20 帧 = 事件往返余量）
        if (idle && CountShooters(ctx_) == st.towers0 + 2 &&
            ReadGold(ctx_) == st.gold0 - kCostArrow - kCostCannon) {
            st.blockedSlow = true;
            st.stage = 10;
        }
        break;
    case 10: // 击杀攒金（赏金 10/只）到 ≥45 → 重发缓塔
        if (idle && ReadGold(ctx_) >= kCostSlow) {
            std::snprintf(st.clickItem, sizeof st.clickItem, "5,14");
            st.stage = 11;
        }
        break;
    case 11: // 验证：塔 +3（缓塔落成——三塔型全建）→ ⑧ 图鉴开合链（局内窗——
             // End 后 ended 守卫拒点击，⑦b 双 Play 坑同款，图鉴必须在局内开）
        if (idle && CountShooters(ctx_) == st.towers0 + 3) {
            st.builtSlow = true;
            st.stage = 21;
        }
        break;
    case 12: // 波 3 起（首漏怪窗）：掐全部火力（interval→3600）
        if (st.waveStarts >= 3) {
            ctx_.ActiveScene().View<ecs::Shooter>().each([&](auto ent,
                                                             ecs::Shooter& sh) {
                st.muted.emplace_back(ecs::Scene::FromEntt(ent), sh.interval);
                sh.interval = 3600.0f;
            });
            st.shootersMuted = true;
            st.stage = 13;
        }
        break;
    case 13: // 基地见血（TdMobScan 漏怪扣血实证）→ 立即恢复火力
        // 掐火漏怪窗逐帧峰值采样（怪/弹皆 prefab 孵化——窗内恒有活怪流向基地，
        // 峰值对杀灭波动鲁棒；stage 12 采样不到 = 掐火前的正常火力量级，无意义）
        st.maxSpritesLeak = std::max(st.maxSpritesLeak, CountEnabledSprites(ctx_));
        if (ReadBaseHp(ctx_) < st.baseHpFull) {
            for (auto& [ent, interval] : st.muted)
                if (ctx_.ActiveScene().Alive(ent)) { // 防御面（塔不该死，纪律上安全）
                    ecs::Shooter& sh = ctx_.ActiveScene().Get<ecs::Shooter>(ent);
                    sh.interval = interval;
                    sh.cooldown = 0.f; // 掐火期开火会把冷却推到 3600——只还 interval
                                       // = 塔 6 万帧后再战（首轮实测败因）；恢复 =
                                       // 立即战备
                }
            st.shootersRestored = true;
            st.stage = 14;
        }
        break;
    case 14: // 胜利屏（10 波全清）→ 现场快照（计数快照防第二局污染守恒式）；
             // stage 15+ = 双 Play 段（函数头，Playing 守卫外）接管
        if (gameUi_->IsDocumentShown(kVictoryDoc)) {
            st.victoryShown = true;
            st.victoryAt = frame;
            st.baseHpAtVictory = ReadBaseHp(ctx_);
            st.towersAtVictory = CountShooters(ctx_);
            st.goldAtVictory = ReadGold(ctx_);
            st.mobDeathsAtVictory = st.mobDeaths;
            st.wavesAtVictory = st.waveStarts;
            st.stage = 15;
        }
        break;
    case 21: // ⑧ 点「图鉴」按钮（顶栏静态件）——C# modal Show + RefillCodex
        if (idle) {
            std::snprintf(st.wantPick, sizeof st.wantPick, "btn-codex");
            st.stage = 22;
        }
        break;
    case 22: // ⑧ 图鉴 505 行（5 目录 + 500 env 合成）在场 = 08 判据真 DOM 面；
             // 帧差双读数已采样（检测帧 = 重灌帧）
        if (gameUi_->IsDocumentShown(kTdCodexDoc) &&
            gameUi_->ContainerItemCount(kTdCodexDoc, "codex-list") ==
                kCodexCatalog + kCodexStressRows) {
            st.codexShown = true;
            st.codexRows =
                gameUi_->ContainerItemCount(kTdCodexDoc, "codex-list");
            st.stage = 23;
        }
        break;
    case 23: // ⑧ 点「关闭」（图鉴 doc 内静态件）——modal Hide 回局内
        if (idle) {
            std::snprintf(st.wantPick, sizeof st.wantPick, "btn-codex-close");
            std::snprintf(st.wantPickDoc, sizeof st.wantPickDoc, "%s", kTdCodexDoc);
            st.stage = 24;
        }
        break;
    case 24: // ⑧ 图鉴已关（Hide 生效）→ 回波 3 掐火链
        if (!gameUi_->IsDocumentShown(kTdCodexDoc)) {
            st.codexClosedOk = true;
            st.stage = 12;
        }
        break;
    default: break;
    }
}

// ---- --smoke-td 末帧裁决（§7 ⑦b：三建一拒 + 10 波 + 见血未破 + 守恒 + 双局）----
bool EditorApp::SmokeTdVerdict() {
    const TdSmokeState& st = g_tdSmoke;
    const uint32_t spent = kCostArrow + kCostCannon + kCostSlow;
    const bool buildOk = st.padsSeen && st.builtArrow && st.builtCannon &&
                         st.blockedSlow && st.builtSlow;
    const bool waveOk = st.wavesAtVictory == kWaveCount &&
                        st.mobDeathsAtVictory > 0;
    // 基地见血（漏怪路径实证）但未破（胜利时 > 0）
    const bool baseOk = st.victoryShown && st.baseHpAtVictory > 0.f &&
                        st.baseHpAtVictory < st.baseHpFull && st.shootersRestored;
    // 金币守恒：初值 + 赏金×怪死 == 余额 + 建造费（常量与生成器单源，C# 漂移即红）
    const bool econOk = st.goldAtVictory + spent ==
                        kGold0 + kMobBounty * (uint32_t)st.mobDeathsAtVictory;
    // 双 Play 段（批⑩ 同款收口）：Stop→再进 Play→失败屏全链
    const bool replayOk = st.replayStopOk && st.replayEnterOk &&
                          st.secondReady && st.defeatShown;
    const bool towersOk = st.towersAtVictory == st.towers0 + 3;
    // ⑧ 图鉴/收集：506 行真 DOM（env 压测，arena 超限 = 行数上不去）+ 横幅 +
    // RtUi 回读对账（frac = 满收集类数；text = "m<击杀> t3 v1" 与 C# 单源同构）
    const bool codexOk = st.codexShown && st.codexClosedOk &&
                         st.codexRows == kCodexCatalog + kCodexStressRows;
    char colExp[48];
    std::snprintf(colExp, sizeof colExp, "m%d t3 v1", st.mobDeathsAtVictory);
    const bool colOk = st.colFrac > (float)kCollectedTypes - 0.5f &&
                       st.colFrac < (float)kCollectedTypes + 0.5f &&
                       std::strcmp(st.colText, colExp) == 0;
    const bool ui8Ok = st.bannerSeen && codexOk && colOk;
    // td-render-fix 可见性双闸：场景面 ≥ 预摆塔数（模板 flags/spriteGuid 装载链）；
    // 漏怪窗峰值 > 基数+3 摆塔（+3 之外必有可见怪/弹 = prefab 孵化归一链——
    // 峰值采样窗 = 波 3 掐火全程，活怪恒在场，确定性不受杀灭波动影响）
    const bool spritesOk = st.sprites0 >= kPreplacedTowers &&
                           st.maxSpritesLeak > st.sprites0 + 3;
    const bool ok = buildOk && waveOk && baseOk && econOk && replayOk && towersOk &&
                    ui8Ok && spritesOk;
    std::printf("[lemon] smoke-td: build(pads=%s arrow=%s cannon=%s block=%s slow=%s)"
                " waves(n=%d mobDeaths=%d) base(hp=%.0f/%.0f restored=%s)"
                " econ(gold %u+%u == %u+%u = %s towers=%d/%d)"
                " victory=%s replay(stop=%s enter=%s ready2=%s defeat=%s)"
                " ui8(banner=%s codex=%d/%d open=%s closed=%s col=%s/%s)"
                " sprites(base=%d/%d leakMax=%d = %s)"
                " codexFrame=%.2fms base=%.2fms => %s\n",
                st.padsSeen ? "YES" : "NO", st.builtArrow ? "YES" : "NO",
                st.builtCannon ? "YES" : "NO", st.blockedSlow ? "YES" : "NO",
                st.builtSlow ? "YES" : "NO", st.wavesAtVictory, st.mobDeathsAtVictory,
                st.baseHpAtVictory, st.baseHpFull, st.shootersRestored ? "YES" : "NO",
                st.goldAtVictory, spent, kGold0, kMobBounty * (uint32_t)st.mobDeathsAtVictory,
                econOk ? "OK" : "FAIL", st.towersAtVictory, st.towers0 + 3,
                st.victoryShown ? "YES" : "NO",
                st.replayStopOk ? "YES" : "NO", st.replayEnterOk ? "YES" : "NO",
                st.secondReady ? "YES" : "NO", st.defeatShown ? "YES" : "NO",
                st.bannerSeen ? "YES" : "NO", st.codexRows,
                kCodexCatalog + kCodexStressRows, st.codexShown ? "YES" : "NO",
                st.codexClosedOk ? "YES" : "NO",
                colOk ? "OK" : "FAIL", st.colText,
                st.sprites0, kPreplacedTowers, st.maxSpritesLeak,
                spritesOk ? "OK" : "FAIL",
                st.codexFrameMs, st.codexBaseMs,
                ok ? "PASS" : "FAIL");
    return ok;
}

// ---- --smoke-td 指针保持窗读点（FeedGameUiInput 让位——smoke-template 同款）----
bool EditorApp::SmokeTdPointerHold() const { return g_tdSmoke.pointerHold; }

} // namespace lemon::editor
