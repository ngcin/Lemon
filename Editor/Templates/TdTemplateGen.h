// Lemon 编辑器 — tower-defense 模板生成器（M9 批⑦ ⑦a）
// 契约：纯文本/程序化产物生成器，不依赖 EditorContext / 运行时 spriteIdBase——
// 所有资产 GUID 固定（下方常量区单源），所有输出无时间戳/无 RNG，因此
// `--gen-td-template <dir>` 重生成与入库产物逐字节同源（回归链 diff -r 钉板）。
//
// GUID 段位 0x7e58...（与 vs-survivor 的 0x7e57... 分族）；**低 32 位唯一**，
// 因为 WaveEntry.prefabId / Shooter.projectileId 走 prefab guid 低 32 位索引
// （Engine/Assets/PrefabCache.cpp:47）。
#pragma once

#include <cstdint>
#include <string>

namespace lemon::editor {
namespace td_template {

// ---- 程序化 PNG（16×16 纯色，hermetic；D10 程序化兜底）----
constexpr uint64_t kGroundPng = 0x7e58000000000001ull;
constexpr uint64_t kWallPng = 0x7e58000000000002ull;
constexpr uint64_t kPadPng = 0x7e58000000000003ull;
constexpr uint64_t kMobPng = 0x7e58000000000004ull;
constexpr uint64_t kBulletPng = 0x7e58000000000005ull;
constexpr uint64_t kTowerArrowPng = 0x7e58000000000006ull;
constexpr uint64_t kTowerCannonPng = 0x7e58000000000007ull;
constexpr uint64_t kTowerSlowPng = 0x7e58000000000008ull;
constexpr uint64_t kTileset = 0x7e58000000000009ull;
constexpr uint64_t kMedalPng = 0x7e5800000000000aull; // ⑧ 图鉴通关徽记（UI 专用，不入 tileset）

// ---- prefab（低 32 位 0x11..0x15，避免与 sprite 族/彼此碰撞）----
constexpr uint64_t kMobPf = 0x7e58000000000011ull;
constexpr uint64_t kBulletPf = 0x7e58000000000012ull;
constexpr uint64_t kTowerArrowPf = 0x7e58000000000013ull;
constexpr uint64_t kTowerCannonPf = 0x7e58000000000014ull;
constexpr uint64_t kTowerSlowPf = 0x7e58000000000015ull;

// ---- UI 文档（⑦b：建造栏格子按钮 + 胜负屏；⑧：图鉴屏）----
constexpr uint64_t kBuildRml = 0x7e58000000000021ull;
constexpr uint64_t kVictoryRml = 0x7e58000000000022ull;
constexpr uint64_t kDefeatRml = 0x7e58000000000023ull;
constexpr uint64_t kThemeRcss = 0x7e58000000000024ull;
constexpr uint64_t kCodexRml = 0x7e58000000000025ull;
constexpr uint64_t kLocaleTab = 0x7e58000000000026ull; // M10 批④：locale.tab（{{tr:}} 列约定）

// ---- ⑦b 玩法常量（生成器单源：场景 JSON / C# TdFlow / README / smoke 断言同源；
// --smoke-td 的金币守恒式直接 include 本头，C# 侧漂移 = 守恒断言当场红）----
constexpr uint32_t kGold0 = 100;       // Flow 实体 Inventory.gold 初值
constexpr uint32_t kMobBounty = 10;    // 塔击杀赏金（Death 事件 + FlowFollower 过滤）
constexpr uint32_t kCostArrow = 40;    // 三塔型建造费（按钮文案同源注入）
constexpr uint32_t kCostCannon = 50;
constexpr uint32_t kCostSlow = 45;
constexpr float kLeakDamage = 10.0f;   // 漏怪对基地的伤血
constexpr float kArriveRadius = 80.0f; // C# 到达判定半径（> BaseGuard hazard 64 ——
                                       // 正常局引擎光环零发威，仅脚本缺席时兜底）

// ---- ⑧ 图鉴/收集（smoke 断言与 C# 注入单源；回归步 env LEMON_TD_CODEX_STRESS
// 的值必须等于 kCodexStressRows，行数断言两侧对账）----
constexpr int kCodexCatalog = 5;      // 目录 = 3 塔型 + mob + medal（模板语义自洽）
constexpr int kCodexStressRows = 500; // env 压测合成行数（08 随迁判据 500 条口径）
constexpr int kCollectedTypes = 5;    // 胜利局满收集类数（RtUi frac 断言）
constexpr int kBannerFrames = 120;    // 波次横幅驻留（2s @60Hz 帧数窗）

// ---- 场景实体 guid（固定，保重生成与金档口径稳定）----
constexpr uint64_t kDirectorEnt = 0x7e58000000000101ull;
constexpr uint64_t kBaseEnt = 0x7e58000000000102ull;
constexpr uint64_t kFlowEnt = 0x7e58000000000103ull;
constexpr uint64_t kTower0Ent = 0x7e58000000000200ull; // 6 座预摆塔，依次 +1
constexpr uint64_t kPrefabRootEnt = 0x7e58000000000300ull; // 各 prefab 根实体（+pf 序号）

constexpr int kMapW = 40;
constexpr int kMapH = 24;
constexpr int kCellPx = 32;
constexpr int kWaveCount = 10;
constexpr int kPreplacedTowers = 6; // ⑦a 预摆塔数（WriteScene towers 表行数单源；
                                    // smoke-td 场景精灵断言下限 = 此值）

} // namespace td_template

/// 生成 tower-defense 模板工程到 outRoot（存在时按 lemon 工程守卫整目录重建）。
/// 返回 false = 写盘失败或目标不是 lemon 工程（绝不误删用户目录）。
bool GenerateTdTemplate(const std::string& outRoot);

constexpr const char* kTdBuildDoc = "Assets/UI/td-build.rml"; // C#/smoke 共用文档路径
constexpr const char* kTdCodexDoc = "Assets/UI/td-codex.rml"; // ⑧ 图鉴（C#/smoke 共用）
constexpr const char* kTdColKey = "td-col"; // ⑧ RtUi 回读键（Start 读回镜像，smoke 断言）

} // namespace lemon::editor
