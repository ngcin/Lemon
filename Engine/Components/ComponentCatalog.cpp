// Lemon 引擎 — 组件目录登记表（03 文档 §3 全量；单一可审计列表）
// 登记顺序即 id 顺序（只增不改序——序列化按 name 兼容，id 仅运行时索引）。
// M4.1 起：每组件可附 FieldEditorMeta 平行表（编辑器控件元数据，内核 #6；
// nullptr = 全默认。布局探针协议不受影响——探针只镜像运行时位）。
#include <cstddef>
#include <iterator>
#include <new>

#include "Components/AudioComponents.h"
#include "Components/BehaviorComponents.h"
#include "Components/CoreComponents.h"
#include "Components/GameplayComponents.h"
#include "Components/LightComponents.h"
#include "Components/RenderComponents.h"
#include "Components/UiComponents.h"
#include "ECS/ComponentRegistry.h"
#include "ECS/Scene.h"

namespace lemon::ecs {
namespace {

#define FIELD(C, f, t) { #f, FieldType::t, (uint16_t)offsetof(C, f), 0 }
#define FIELD_RT(C, f, t) { #f, FieldType::t, (uint16_t)offsetof(C, f), kFieldRuntime }

// 编辑器元数据行（FieldEditorMeta 平行表，与字段表等长）
#define ED {}
#define ED_DEG(tip) { FieldHint::Degree, 0, 0, nullptr, 0, tip }
#define ED_COLOR { FieldHint::ColorHex }
#define ED_BOOL8 { FieldHint::Bool8 }
#define ED_RANGE(lo, hi) { FieldHint::Range, lo, hi }
#define ED_HIDE { FieldHint::Hide }
#define ED_TIP(tip) { FieldHint::None, 0, 0, nullptr, 0, tip }
#define ED_RESET { FieldHint::Reset }
#define ED_ASSET(tip) { FieldHint::AssetRef, 0, 0, nullptr, 0, tip }
#define ED_CLIPREF(tip) { FieldHint::ClipRef, 0, 0, nullptr, 0, tip } // M5 批③
#define ED_RMLREF(tip) { FieldHint::RmlRef, 0, 0, nullptr, 0, tip } // M6b 批③d 前置
#define ED_AUDIOREF(tip) { FieldHint::AudioRef, 0, 0, nullptr, 0, tip } // M6c 批③
#define ED_PREFABREF(tip) { FieldHint::PrefabRef, 0, 0, nullptr, 0, tip } // M8.5 批④
#define ED_SETREF(tip) { FieldHint::AnimSetRef, 0, 0, nullptr, 0, tip } // T3d 批①（批⑪ 七轮接通）
#define ED_CTRLREF(tip) { FieldHint::ControllerRef, 0, 0, nullptr, 0, tip } // T3d 批①（批⑪ 七轮接通）

// ---- Core（id 0..4）----
constexpr FieldMeta kTransform2D[] = {
    FIELD(Transform2D, pos, Vec2), FIELD(Transform2D, rot, Float),
    FIELD(Transform2D, scale, Vec2)};
constexpr FieldEditorMeta kEdTransform2D[] = {
    ED_RESET, ED_DEG("旋转角（弧度存储，按角度编辑）"), ED};
constexpr FieldMeta kVelocity[] = {FIELD(Velocity, v, Vec2)};
constexpr FieldMeta kHierarchy[] = {
    FIELD(Hierarchy, parent, EntityRef), FIELD(Hierarchy, firstChild, EntityRef),
    FIELD(Hierarchy, next, EntityRef), FIELD(Hierarchy, prev, EntityRef)};
constexpr FieldEditorMeta kEdHierarchy[] = {
    ED_TIP("父实体（ECS/Hierarchy.h 维护，勿手改）"), ED_HIDE, ED_HIDE, ED_HIDE};
constexpr FieldMeta kMeta[] = {
    FIELD(Meta, prefabId, UInt64), FIELD(Meta, team, TeamRef),
    FIELD(Meta, layer, UInt16), FIELD(Meta, tag, Blob24),
    FIELD(Meta, guid, UInt64)};
constexpr FieldEditorMeta kEdMeta[] = {
    ED_TIP("Prefab 回链（0 = 非实例）"), ED, ED_TIP("碰撞/过滤层位索引 [0,16)"),
    ED_TIP("实体短名（Hierarchy 显示）"), ED_HIDE};
// 零字段标签组件不定义空数组（CI win 热修⑤）：`T x[] = {}` 零长数组是 GCC/clang
// 扩展，MSVC C2466 拒——改走 REGISTER_TAG（fields=nullptr, count=0）

// ---- Render（id 5..8）----
constexpr FieldMeta kSpriteRenderer[] = {
    FIELD(SpriteRenderer, spriteId, UInt32), FIELD(SpriteRenderer, colorRGBA, UInt32),
    FIELD(SpriteRenderer, sortOrder, Int16), FIELD(SpriteRenderer, sortingLayer, UInt8),
    FIELD(SpriteRenderer, flags, UInt8),
    // M6a 批⓪：引用真源（改名/移位后 spriteId 漂移，装载期按 guid 归一）。
    // 登记为普通字段 = 入档 + 入状态哈希（金档基准场零 SpriteRenderer 实例，
    // 哈希流只含空组件名 → 零重录，09 §6.8）。ED_HIDE 同 Meta.guid 手法：
    // 作者面双写走 spriteId 槽（DrawSpriteSlot），不另绘裸 guid 数。
    FIELD(SpriteRenderer, spriteGuid, UInt64)};
constexpr FieldEditorMeta kEdSpriteRenderer[] = {
    ED_ASSET("精灵资产槽（AssetBrowser 拖入 / 下拉选择；M4.4 接通）"), ED_COLOR, ED, ED,
    ED_TIP("bit2 enabled / bit0 flipX / bit1 flipY / bit3 按 Y 排序"),
    ED_HIDE};
static constexpr const char* kLoopModeNames[] = {"Once", "Loop", "PingPong"};
constexpr FieldMeta kAnimator2D[] = {
    FIELD(Animator2D, clipId, UInt32), FIELD(Animator2D, time, Float),
    FIELD(Animator2D, speed, Float), FIELD(Animator2D, loop, UInt8),
    FIELD(Animator2D, playOnStart, UInt8), FIELD(Animator2D, curFrame, UInt16),
    // M6a 批①：换段队列（运行时指令态，入哈希不入档；作者面经 Lemon.Anim API 写）
    FIELD_RT(Animator2D, nextClipId, UInt32),
    FIELD_RT(Animator2D, fadeRemain, Float),
    FIELD_RT(Animator2D, nextLoop, UInt16),
    // T3d 批③：段末边沿（借原 _pad 位，28B 布局不动；0→1 发 AnimFinished 事件）
    FIELD_RT(Animator2D, ended, UInt8)};
constexpr FieldEditorMeta kEdAnimator2D[] = {
    ED_CLIPREF("clip 资产槽（.clip GUID 低 32 位；下拉/拖入。0 = 无 clip，走 M2 纯计时）"),
    ED_RANGE(0.0f, 100.0f), ED_RANGE(0.0f, 100.0f),
    // T3b-2：LoopMode 下拉（0/1/2；旧档 0/1 语义不变，PingPong = 往返纯函数）
    {FieldHint::Enum, 0, 0, kLoopModeNames, 3,
     "循环模式：Once 钳末帧 / Loop 回绕 / PingPong 往返（运行时权威）"},
    ED_BOOL8, ED_TIP("运行时帧号（clip 帧映射自动写；playOnStart=0 = 暂停开关）"),
    ED_HIDE, ED_HIDE, ED_HIDE, ED_HIDE};
constexpr FieldMeta kParticleEmitterRef[] = {
    FIELD(ParticleEmitterRef, emitterId, UInt32),
    FIELD(ParticleEmitterRef, playing, UInt8)};
constexpr FieldEditorMeta kEdParticleEmitterRef[] = {ED, ED_BOOL8};
constexpr FieldMeta kSortingOverride[] = {FIELD(SortingOverride, order, Int16)};
// T3d 批①（ADR-013 D1/D2）：实体 ↔ controller/集 显式绑定（登记表尾 = id 28/29，
// 只增不改序）。GUID 全量存储（u64，非 clipId 的低 32 位截断——绑定是配置面，
// 无热路径消费）。inited = 图初始化边沿（FIELD_RT）。
constexpr FieldMeta kAnimGraph[] = {
    FIELD(AnimGraph, controllerGuid, UInt64), FIELD(AnimGraph, setGuid, UInt64),
    FIELD_RT(AnimGraph, inited, UInt8)};
constexpr FieldEditorMeta kEdAnimGraph[] = {
    // 批⑪ 七轮：接通 GUID 资产槽（原 ED_TIP 裸十进制直出——Inspector 读不懂；
    // hint 就位后走 DrawGuidSlot：路径名显示 + 下拉/拖入/右键清空）
    ED_CTRLREF("状态机资产槽（.controller；下拉全列 / AssetBrowser 拖入 / 右键清空；0 = 无图，仅集绑定用于按名解析）"),
    ED_SETREF("动画集资产槽（.ani 集；按名解析作用域 + 图状态绑定的集）"),
    ED_HIDE};
// T3d 批②：参数黑板 8 槽（数组无逐槽名，手动行——Projectile.hitMemory 同法；
// 全 FIELD_RT：入状态哈希不入档，每局由 controller 默认值重播种）
constexpr FieldMeta kAnimParams[] = {
    { "param0", FieldType::Float, (uint16_t)(offsetof(AnimParams, v) + 0 * sizeof(float)), kFieldRuntime },
    { "param1", FieldType::Float, (uint16_t)(offsetof(AnimParams, v) + 1 * sizeof(float)), kFieldRuntime },
    { "param2", FieldType::Float, (uint16_t)(offsetof(AnimParams, v) + 2 * sizeof(float)), kFieldRuntime },
    { "param3", FieldType::Float, (uint16_t)(offsetof(AnimParams, v) + 3 * sizeof(float)), kFieldRuntime },
    { "param4", FieldType::Float, (uint16_t)(offsetof(AnimParams, v) + 4 * sizeof(float)), kFieldRuntime },
    { "param5", FieldType::Float, (uint16_t)(offsetof(AnimParams, v) + 5 * sizeof(float)), kFieldRuntime },
    { "param6", FieldType::Float, (uint16_t)(offsetof(AnimParams, v) + 6 * sizeof(float)), kFieldRuntime },
    { "param7", FieldType::Float, (uint16_t)(offsetof(AnimParams, v) + 7 * sizeof(float)), kFieldRuntime }};

// ---- M6b 批③d 前置（id 30；表尾追加，只增不改序）----
// Unity UIDocument 同构：一组件 = 一 .rml 文档资产 = 一屏（ADR-014 M1）。布局
// sizeof=16/alignof=8（2026-09-29 审核修正原 8B 误写）；reserved = 布局余量不进
// 编辑面。Inspector：sourceAssetGuid = .rml 资产选择器（RmlRef）。
constexpr FieldMeta kUIDocument[] = {
    FIELD(UIDocument, sourceAssetGuid, UInt64),
    FIELD(UIDocument, showOnStart, UInt8),
    FIELD(UIDocument, modal, UInt8),
    FIELD(UIDocument, reserved, UInt16)};
constexpr FieldEditorMeta kEdUIDocument[] = {
    ED_RMLREF(".rml 文档资产槽（GUID 真源；进 Play 声明式装载，双击 AssetBrowser 可预览）"),
    ED_BOOL8,
    ED_BOOL8,
    ED_HIDE};

// ---- M6c 批②（id 31；表尾追加，只增不改序）----
// Unity AudioSource 同构：挂实体的循环/环境声，AudioSystem #20 监听器空间化。
// 24B 冻结（AudioComponents.h 布局注记——ADR-015 M3 字段序勘误后口径）。
// 批③：clipGuid 接 AudioRef 选择器（DrawGuidSlot）；group 走 Enum 下拉。
static constexpr const char* kAudioGroupNames[] = {"Bgm", "Sfx", "Ui"};
constexpr FieldMeta kAudioSource[] = {
    FIELD(AudioSource, clipGuid, UInt64),
    FIELD(AudioSource, volume, Float),
    FIELD(AudioSource, refDist, Float),
    FIELD(AudioSource, maxDist, Float),
    FIELD(AudioSource, flags, UInt16),
    FIELD(AudioSource, group, UInt8)};
constexpr FieldEditorMeta kEdAudioSource[] = {
    ED_AUDIOREF("音频资产槽（.wav/.ogg/.mp3/.flac GUID；0 = 无片静默）"),
    ED_RANGE(0.0f, 4.0f),
    {FieldHint::Range, 0.0f, 8192.0f, nullptr, 0, "全增益半径（≤此距离不衰减）"},
    {FieldHint::Range, 0.0f, 8192.0f, nullptr, 0, "衰减到 0 半径（线性）"},
    ED_TIP("bit0 循环 · bit1 进 Play 自动起播（默认开）"),
    {FieldHint::Enum, 0, 0, kAudioGroupNames, 3, "混音组（批② 起组音量引擎侧生效）"}};

// ---- M8 批①（id 32/33；表尾追加，只增不改序）----
// Unity Light2D 同构：光贴图合成的光源数据面（ADR-019 M2；渲染消费 = 批②
// LightCompositor）。Light2D 36B / BlobShadow2D 16B 冻结（LightComponents.h 布局
// 注记）。maskSprite 批② 起 ED_ASSET（蒙版选择器已接线：Light2D 分派走纯
// spriteId 写入，无 guid 双写面——与 SpriteRenderer.spriteId 同一 picker）
static constexpr const char* kLightTypeNames[] = {"Global", "Point", "Spot", "SpriteMask"};
static constexpr const char* kLightBlendNames[] = {"Additive", "Screen", "Subtract"};
constexpr FieldMeta kLight2D[] = {
    FIELD(Light2D, type, UInt32),
    FIELD(Light2D, blend, UInt32),
    FIELD(Light2D, color, UInt32),
    FIELD(Light2D, intensity, Float),
    FIELD(Light2D, range, Float),
    FIELD(Light2D, angle, Float),
    FIELD(Light2D, innerRatio, Float),
    FIELD(Light2D, maskSprite, UInt32),
    FIELD(Light2D, flags, UInt16)};
constexpr FieldEditorMeta kEdLight2D[] = {
    {FieldHint::Enum, 0, 0, kLightTypeNames, 4,
     "光源类型：Global 环境光（至多一个生效）/ Point 径向 / Spot 锥光（方向 = "
     "Transform 旋转）/ SpriteMask 蒙版光"},
    {FieldHint::Enum, 0, 0, kLightBlendNames, 3,
     "混合模式：Additive 叠加 / Screen 滤色 / Subtract 减光（blob 阴影同通道）"},
    ED_COLOR,
    {FieldHint::Range, 0.0f, 16.0f, nullptr, 0,
     "发光强度：Point/Spot/Mask = 叠加亮度（可 >1，光心超压）；Global = 环境亮度 0–1"
     "（渲染端 ambient = 颜色×强度逐通道钳 [0,1]，>1 饱和无效——滑条随灯型自动切 0–1）"},
    ED_RANGE(0.0f, 8192.0f),
    ED_DEG("锥光张角（Spot 用；弧度存储按角度编辑）"),
    ED_RANGE(0.0f, 1.0f),
    ED_ASSET("蒙版精灵槽（SpriteMask 用；渲染消费归批③）"),
    ED_TIP("启用此灯（禁用 = 不进光照段合成；C# 整写须显式置位 bit0——镜像默认值坑）")};
constexpr FieldMeta kBlobShadow2D[] = {
    FIELD(BlobShadow2D, radius, Float),
    FIELD(BlobShadow2D, aspect, Float),
    FIELD(BlobShadow2D, offsetY, Float),
    FIELD(BlobShadow2D, opacity, Float)};
constexpr FieldEditorMeta kEdBlobShadow2D[] = {
    ED_RANGE(0.0f, 4096.0f),
    ED_RANGE(0.0f, 10.0f),
    ED,
    ED_RANGE(0.0f, 1.0f)};

// ---- Behavior（id 9..20）----
constexpr FieldMeta kHealth[] = {FIELD(Health, max, Float), FIELD(Health, cur, Float),
                                 FIELD_RT(Health, iFrames, Float),
                                 FIELD(Health, iframeWindow, Float)};
constexpr FieldEditorMeta kEdHealth[] = {ED_RANGE(1.0f, 1e6f), ED_RANGE(0.0f, 1e6f), ED,
                                         ED_RANGE(0.0f, 2.0f)};
constexpr FieldMeta kMover[] = {FIELD(Mover, speed, Float)};
constexpr FieldEditorMeta kEdMover[] = {ED_RANGE(0.0f, 4096.0f)};
constexpr FieldMeta kPatrol[] = {FIELD(Patrol, a, Vec2), FIELD(Patrol, b, Vec2),
                                 FIELD(Patrol, pauseTime, Float),
                                 FIELD(Patrol, headingToB, UInt8)};
constexpr FieldEditorMeta kEdPatrol[] = {ED, ED, ED_RANGE(0.0f, 600.0f), ED_BOOL8};
constexpr FieldMeta kChase[] = {
    FIELD(Chase, speed, Float), FIELD(Chase, aggroRange, Float),
    FIELD(Chase, keepRange, Float), FIELD(Chase, targetTeam, TeamRef),
    FIELD_RT(Chase, target, EntityRef)};
constexpr FieldEditorMeta kEdChase[] = {ED_RANGE(0.0f, 4096.0f), ED_RANGE(0.0f, 4096.0f),
                                        ED_RANGE(0.0f, 4096.0f), ED, ED};
constexpr FieldMeta kSwarmAgent[] = {
    FIELD(SwarmAgent, speed, Float), FIELD(SwarmAgent, attackRange, Float),
    FIELD(SwarmAgent, attackDamage, Float), FIELD(SwarmAgent, attackInterval, Float),
    FIELD(SwarmAgent, walkClip, UInt32), FIELD(SwarmAgent, attackClip, UInt32),
    FIELD_RT(SwarmAgent, target, EntityRef)};
constexpr FieldMeta kFlee[] = {FIELD(Flee, speed, Float), FIELD(Flee, range, Float)};
constexpr FieldEditorMeta kEdFlee[] = {ED_RANGE(0.0f, 4096.0f), ED_RANGE(0.0f, 4096.0f)};
constexpr FieldMeta kShooter[] = {
    FIELD(Shooter, projectileId, UInt32), FIELD(Shooter, interval, Float),
    FIELD(Shooter, range, Float), FIELD(Shooter, targetTeam, TeamRef),
    FIELD_RT(Shooter, cooldown, Float), FIELD_RT(Shooter, target, EntityRef),
    FIELD(Shooter, targetPolicy, UInt8)};
constexpr FieldEditorMeta kEdShooter[] = {
    ED_PREFABREF("弹幕 prefab（值 = GUID 低 32 位；EnterPlay 建映射）"),
    ED_RANGE(0.0f, 600.0f), ED_RANGE(0.0f, 4096.0f), ED, ED, ED, ED_BOOL8};
constexpr FieldMeta kProjectile[] = {
    FIELD(Projectile, speed, Float), FIELD(Projectile, lifetime, Float),
    FIELD(Projectile, damage, Float), FIELD_RT(Projectile, age, Float),
    FIELD(Projectile, pierce, UInt8), FIELD(Projectile, homing, UInt8),
    FIELD_RT(Projectile, hits, UInt16),
    FIELD(Projectile, hitRadius, Float), FIELD(Projectile, knockback, Float),
    FIELD_RT(Projectile, hitHead, UInt8),
    // hitMemory[4]：数组无逐槽字段名，手动行（kStatusInst 同法；RT 不入档仅入状态哈希）
    { "hitMemory0", FieldType::UInt32,
      (uint16_t)(offsetof(Projectile, hitMemory) + 0 * sizeof(uint32_t)), kFieldRuntime },
    { "hitMemory1", FieldType::UInt32,
      (uint16_t)(offsetof(Projectile, hitMemory) + 1 * sizeof(uint32_t)), kFieldRuntime },
    { "hitMemory2", FieldType::UInt32,
      (uint16_t)(offsetof(Projectile, hitMemory) + 2 * sizeof(uint32_t)), kFieldRuntime },
    { "hitMemory3", FieldType::UInt32,
      (uint16_t)(offsetof(Projectile, hitMemory) + 3 * sizeof(uint32_t)), kFieldRuntime }};
constexpr FieldEditorMeta kEdProjectile[] = {ED_RANGE(0.0f, 8192.0f), ED_RANGE(0.0f, 600.0f),
                                             ED_RANGE(0.0f, 1e6f), ED, ED_BOOL8, ED_BOOL8, ED,
                                             ED_RANGE(0.0f, 256.0f), ED_RANGE(0.0f, 2048.0f),
                                             ED_HIDE, ED_HIDE, ED_HIDE, ED_HIDE, ED_HIDE};
constexpr FieldMeta kSpawner[] = {
    FIELD(Spawner, prefabId, UInt32), FIELD(Spawner, interval, Float),
    FIELD(Spawner, burst, UInt16), FIELD(Spawner, range, Float),
    FIELD(Spawner, maxAlive, UInt32), FIELD(Spawner, spawnTeam, TeamRef),
    FIELD_RT(Spawner, cooldown, Float)};
constexpr FieldEditorMeta kEdSpawner[] = {
    ED_PREFABREF("prefab 资产（值 = GUID 低 32 位；EnterPlay 建映射）"),
    ED_RANGE(0.0f, 600.0f), ED, ED_RANGE(0.0f, 4096.0f), ED, ED, ED};
constexpr FieldMeta kHazard[] = {FIELD(Hazard, dps, Float),
                                 FIELD(Hazard, tickInterval, Float),
                                 FIELD_RT(Hazard, tickPhase, Float),
                                 FIELD(Hazard, radius, Float)};
constexpr FieldEditorMeta kEdHazard[] = {ED_RANGE(0.0f, 1e6f), ED_RANGE(0.0f, 60.0f), ED,
                                         ED_RANGE(0.0f, 4096.0f)};
static constexpr const char* kCollectibleKindNames[] = {"Gem", "Coin", "Heart"};
constexpr FieldMeta kCollectible[] = {FIELD(Collectible, kind, UInt8),
                                      FIELD_RT(Collectible, state, UInt8),
                                      FIELD(Collectible, magnetRadius, Float),
                                      FIELD(Collectible, magnetSpeed, Float),
                                      FIELD(Collectible, value, Float),
                                      FIELD_RT(Collectible, target, EntityRef)};
constexpr FieldEditorMeta kEdCollectible[] = {
    {FieldHint::Enum, 0, 0, kCollectibleKindNames, 3, nullptr},
    ED_HIDE,
    ED_RANGE(0.0f, 4096.0f), ED_RANGE(0.0f, 2048.0f), ED_RANGE(0.0f, 1e6f),
    ED_HIDE};
constexpr FieldMeta kTrigger2D[] = {
    FIELD(Trigger2D, triggerId, UInt32), FIELD(Trigger2D, once, UInt8),
    FIELD_RT(Trigger2D, inside, UInt8), FIELD_RT(Trigger2D, fired, UInt8),
    FIELD(Trigger2D, radius, Float)};
constexpr FieldEditorMeta kEdTrigger2D[] = {ED, ED_BOOL8, ED, ED, ED_RANGE(0.0f, 4096.0f)};
constexpr FieldMeta kKnockback[] = {
    FIELD(Knockback, impulse, Vec2),
    FIELD(Knockback, decay, Float)};
constexpr FieldEditorMeta kEdKnockback[] = {ED, ED_RANGE(0.0f, 600.0f)};
// M9 批⑤：流场跟随（导航三件之一；NavGoal/NavBlocker 为零字段 tag，走 REGISTER_TAG_PRESENT）
constexpr FieldMeta kFlowFollower[] = {FIELD(FlowFollower, speed, Float)};
constexpr FieldEditorMeta kEdFlowFollower[] = {ED_RANGE(0.0f, 2000.0f)};

// ---- Gameplay（id 21..26）----
constexpr FieldMeta kStats[] = {
    FIELD(Stats, moveSpeed, Float), FIELD(Stats, attack, Float),
    FIELD(Stats, defense, Float),   FIELD(Stats, critRate, Float),
    FIELD(Stats, critDmg, Float),   FIELD(Stats, pickupRadius, Float),
    FIELD(Stats, luck, Float)};
constexpr FieldEditorMeta kEdStats[] = {ED_RANGE(0.0f, 4096.0f), ED_RANGE(0.0f, 1e6f),
                                        ED_RANGE(0.0f, 1e6f),   ED_RANGE(0.0f, 1.0f),
                                        ED_RANGE(0.0f, 100.0f), ED_RANGE(0.0f, 4096.0f),
                                        ED_RANGE(-100.0f, 100.0f)};
// StatusEffects/Inventory 的定长数组段由 codec 特判（按 count 截断），不逐槽登记
//（M8 批① 顺手清：kEdStatusEffects/kEdInventory 两平行表自 M5 段登记化后无引用
// ——注册走 REGISTER_SEG 无 ed 参——编译器 -Wunused-const-variable 实报，删）
constexpr FieldMeta kStatusEffects[] = {FIELD(StatusEffects, count, UInt8)};
constexpr FieldMeta kInventory[] = {FIELD(Inventory, count, UInt8),
                                    FIELD(Inventory, gold, UInt32)};
// relicIds 只由数组段 kEquipmentSeg 驱动（[ISSUE-8] 曾同时登记普通字段 →
// 同名键读档时字段循环对数组抛 type_error → 每次必发假告警）
constexpr FieldMeta kEquipment[] = {
    FIELD(Equipment, weaponId, UInt32), FIELD(Equipment, armorId, UInt32)};
constexpr FieldMeta kXpProgress[] = {
    FIELD(XpProgress, xp, Float),
    FIELD(XpProgress, xpToNext, Float),
    FIELD(XpProgress, level, UInt32)};
constexpr FieldEditorMeta kEdXpProgress[] = {ED_RANGE(0.0f, 1e9f), ED_RANGE(1.0f, 1e9f),
                                             ED_RANGE(1.0f, 1e6f)};
constexpr FieldMeta kIncrementalState[] = {
    FIELD(IncrementalState, rate, Double), FIELD(IncrementalState, multiplier, Double),
    FIELD(IncrementalState, cached, Double)};

// ---- M5 批②（id 27..；登记序=组件 id 只增不改序）----
// 波次表本体在数组段 kWaveDirectorSeg（16 波 × 76B 元素）；RT 行手工命名仿
// hitMem0..3 模式（数组无逐槽字段名）。字段顺序 = C# LayoutTables 1:1，禁重排。
constexpr FieldMeta kWaveDirector[] = {
    FIELD(WaveDirector, spawnTeam, TeamRef), FIELD(WaveDirector, capAlive, Int32),
    FIELD(WaveDirector, waveCount, UInt8),
    FIELD_RT(WaveDirector, time, Float), FIELD_RT(WaveDirector, waveIndex, UInt8),
    { "cd0", FieldType::Float, (uint16_t)(offsetof(WaveDirector, waveCooldown) + 0 * sizeof(float)), kFieldRuntime },
    { "cd1", FieldType::Float, (uint16_t)(offsetof(WaveDirector, waveCooldown) + 1 * sizeof(float)), kFieldRuntime },
    { "cd2", FieldType::Float, (uint16_t)(offsetof(WaveDirector, waveCooldown) + 2 * sizeof(float)), kFieldRuntime },
    { "cd3", FieldType::Float, (uint16_t)(offsetof(WaveDirector, waveCooldown) + 3 * sizeof(float)), kFieldRuntime },
    { "spawned0", FieldType::UInt16, (uint16_t)(offsetof(WaveDirector, waveSpawned) + 0 * sizeof(uint16_t)), kFieldRuntime },
    { "spawned1", FieldType::UInt16, (uint16_t)(offsetof(WaveDirector, waveSpawned) + 1 * sizeof(uint16_t)), kFieldRuntime },
    { "spawned2", FieldType::UInt16, (uint16_t)(offsetof(WaveDirector, waveSpawned) + 2 * sizeof(uint16_t)), kFieldRuntime },
    { "spawned3", FieldType::UInt16, (uint16_t)(offsetof(WaveDirector, waveSpawned) + 3 * sizeof(uint16_t)), kFieldRuntime }};
constexpr FieldEditorMeta kEdWaveDirector[] = {
    ED, ED_RANGE(0, 1000000.0f),
    ED_TIP("有效波数 0..16（表格见下方数组段；期望 startTime 升序）"),
    ED_HIDE, ED_HIDE,
    ED_HIDE, ED_HIDE, ED_HIDE, ED_HIDE,
    ED_HIDE, ED_HIDE, ED_HIDE, ED_HIDE};

#undef FIELD
#undef FIELD_RT
#undef ED
#undef ED_DEG
#undef ED_COLOR
#undef ED_BOOL8
#undef ED_RANGE
#undef ED_HIDE
#undef ED_TIP
#undef ED_ASSET

// ---- 定长数组段（元素字段表 + 段登记；序列化/状态哈希共用，见 ArraySegMeta）----
constexpr FieldMeta kStatusInst[] = {
    { "id", FieldType::UInt16, (uint16_t)offsetof(StatusInst, id), 0 },
    { "stacks", FieldType::UInt16, (uint16_t)offsetof(StatusInst, stacks), 0 },
    { "remain", FieldType::Float, (uint16_t)offsetof(StatusInst, remain), 0 },
    { "source", FieldType::UInt32, (uint16_t)offsetof(StatusInst, source), 0 }};
constexpr FieldMeta kItemStack[] = {
    { "itemId", FieldType::UInt32, (uint16_t)offsetof(ItemStack, itemId), 0 },
    { "count", FieldType::UInt16, (uint16_t)offsetof(ItemStack, count), 0 }};
#define SEG_OFF(C, f) (uint16_t)offsetof(C, f)
constexpr ArraySegMeta kStatusEffectsSeg = {
    "StatusEffects", "active", SEG_OFF(StatusEffects, active),
    (uint16_t)sizeof(StatusInst), SEG_OFF(StatusEffects, count), 4,
    kStatusInst, (uint16_t)(sizeof(kStatusInst) / sizeof(FieldMeta))};
constexpr ArraySegMeta kInventorySeg = {
    "Inventory", "items", SEG_OFF(Inventory, items),
    (uint16_t)sizeof(ItemStack), SEG_OFF(Inventory, count), 16,
    kItemStack, (uint16_t)(sizeof(kItemStack) / sizeof(FieldMeta))};
constexpr ArraySegMeta kEquipmentSeg = {
    "Equipment", "relicIds", SEG_OFF(Equipment, relicIds),
    (uint16_t)sizeof(uint32_t), 0xFFFF, 3, nullptr, 0}; // 定长标量数组
// M5 批②：波次表段（元素 = WaveDef；entries[4] 单层数组段不支持嵌套 → 扁平
// e{0..3}{prefab,count,interval,range} 行，一处定义 16 波共用）
constexpr FieldMeta kWaveDefElem[] = {
    { "startTime", FieldType::Float, (uint16_t)offsetof(WaveDef, startTime), 0 },
    { "rampMult", FieldType::Float, (uint16_t)offsetof(WaveDef, rampMult), 0 },
    { "entryCount", FieldType::UInt8, (uint16_t)offsetof(WaveDef, entryCount), 0 },
#define WAVE_E(i, sfx, mem, t) { "e" #i #sfx, FieldType::t, \
    (uint16_t)(offsetof(WaveDef, entries) + i * sizeof(WaveEntry) + offsetof(WaveEntry, mem)), 0 }
    WAVE_E(0, prefab, prefabId, UInt32), WAVE_E(0, count, count, UInt16),
    WAVE_E(0, interval, interval, Float), WAVE_E(0, range, range, Float),
    WAVE_E(1, prefab, prefabId, UInt32), WAVE_E(1, count, count, UInt16),
    WAVE_E(1, interval, interval, Float), WAVE_E(1, range, range, Float),
    WAVE_E(2, prefab, prefabId, UInt32), WAVE_E(2, count, count, UInt16),
    WAVE_E(2, interval, interval, Float), WAVE_E(2, range, range, Float),
    WAVE_E(3, prefab, prefabId, UInt32), WAVE_E(3, count, count, UInt16),
    WAVE_E(3, interval, interval, Float), WAVE_E(3, range, range, Float)};
#undef WAVE_E
constexpr ArraySegMeta kWaveDirectorSeg = {
    "WaveDirector", "waves", SEG_OFF(WaveDirector, waves),
    (uint16_t)sizeof(WaveDef), SEG_OFF(WaveDirector, waveCount), 16,
    kWaveDefElem, (uint16_t)(sizeof(kWaveDefElem) / sizeof(FieldMeta))};
#undef SEG_OFF

// 运行时构造钩子（模板自动生成；SceneArchive 按元数据访问组件）
template <typename C>
bool HasComponent(Scene& s, Entity e) {
    return s.Has<C>(e);
}
template <typename C>
void* EmplaceComponent(Scene& s, Entity e) {
    return (void*)&s.Emplace<C>(e);
}
template <typename C>
const void* ReadComponent(Scene& s, Entity e) {
    return (const void*)s.TryGet<C>(e);
}
template <typename C>
void* GetComponent(Scene& s, Entity e) {
    return (void*)s.TryGet<C>(e);
}
template <typename C>
void RemoveComponent(Scene& s, Entity e) {
    s.Remove<C>(e);
}
template <typename C>
void ConstructDefault(void* mem) {
    new (mem) C(); // 字段级重置的默认值来源（与 EmplaceComponent 同构造口径）
}
template <typename C>
uint32_t CountComponent(Scene& s) {
    return (uint32_t)s.View<C>().size();
}
template <typename C>
void ForEachComponentRange(Scene& s, uint32_t begin, uint32_t end,
                           void (*cb)(Entity, const void*, void*), void* ctx) {
    auto view = s.View<C>();
    if (end > view.size()) end = (uint32_t)view.size();
    if (begin >= view.size()) return; // L6（review 2026-10-09）：begin 越界 = advance 越 end() 的 UB
    auto it = view.begin();
    std::advance(it, begin);
    for (uint32_t i = begin; i < end; ++i, ++it) {
        auto ent = *it;
        if constexpr (std::is_empty_v<C>) cb(Scene::FromEntt(ent), nullptr, ctx);
        else cb(Scene::FromEntt(ent), (const void*)&view.template get<C>(ent), ctx);
    }
}
template <typename C>
void ForEachComponent(Scene& s, void (*cb)(Entity, const void*, void*), void* ctx) {
    auto view = s.View<C>();
    if constexpr (std::is_empty_v<C>) { // tag 组件：each() 只解构出实体
        for (auto ent : view) cb(Scene::FromEntt(ent), nullptr, ctx);
    } else {
        for (auto [ent, comp] : view.each())
            cb(Scene::FromEntt(ent), (const void*)&comp, ctx);
    }
}
// D5 批量帧护栏（M7a 批③；评审 §D5）：池 dense 实体数组基址——越容量重分配时
// 搬移 = gather 指针悬垂的精确判据（容量余量内 emplace 不动基址）。空池可能为
// nullptr（nullptr → 非 null 同样是搬移，判定成立）
template <typename C>
const void* PoolDataBase(Scene& s) {
    return s.Pool<C>().data();
}
// D5 护栏第一层：gather 前容量预留——窗口内结构操作在余量内零重分配（指针免疫）
template <typename C>
void ReservePool(Scene& s, uint32_t n) {
    s.Pool<C>().reserve(n);
}

// 登记即归类（M15 批⑯）：cat = ComponentCategory 枚举值，检查器「添加组件」弹层按
// 它分组折叠；登记序 = 组件 id 契约不动，分组不靠登记顺序
#define REGISTER(Name, fields, cat)                                                   \
    reg.Register({#Name, 0, (uint16_t)(sizeof(fields) / sizeof(FieldMeta)),           \
                  (uint32_t)sizeof(Name), fields, nullptr, nullptr,                   \
                  HasComponent<Name>, EmplaceComponent<Name>, ReadComponent<Name>,    \
                  GetComponent<Name>,                                                \
                  ForEachComponent<Name>, RemoveComponent<Name>,                      \
                  CountComponent<Name>, ForEachComponentRange<Name>,                  \
                  ConstructDefault<Name>, PoolDataBase<Name>, ReservePool<Name>,      \
                  true, cat});
// 零字段标签组件（批⑦ CI 热修⑤）：fields=nullptr + count=0——零长数组是
// GCC/clang 扩展（MSVC C2466），消费端一律按 count 循环，nullptr 不可达
#define REGISTER_TAG(Name, cat)                                                       \
    reg.Register({#Name, 0, 0, (uint32_t)sizeof(Name), nullptr, nullptr, nullptr,     \
                  HasComponent<Name>, EmplaceComponent<Name>, ReadComponent<Name>,    \
                  GetComponent<Name>,                                                \
                  ForEachComponent<Name>, RemoveComponent<Name>,                      \
                  CountComponent<Name>, ForEachComponentRange<Name>,                  \
                  ConstructDefault<Name>, PoolDataBase<Name>, ReservePool<Name>,      \
                  true, cat});
// 零字段 tag + 空池名不入哈希（M9 批⑤）：登记新组件不得改变既有场景哈希流
//（金档零重录，ADR-021「零重录结构性保证」的机制补全）；在场时名+实体 id 照常入流。
#define REGISTER_TAG_PRESENT(Name, cat)                                               \
    reg.Register({#Name, 0, 0, (uint32_t)sizeof(Name), nullptr, nullptr, nullptr,     \
                  HasComponent<Name>, EmplaceComponent<Name>, ReadComponent<Name>,    \
                  GetComponent<Name>,                                                \
                  ForEachComponent<Name>, RemoveComponent<Name>,                      \
                  CountComponent<Name>, ForEachComponentRange<Name>,                  \
                  ConstructDefault<Name>, PoolDataBase<Name>, ReservePool<Name>,      \
                  false, cat});
#define REGISTER_ED(Name, fields, ed, cat)                                            \
    reg.Register({#Name, 0, (uint16_t)(sizeof(fields) / sizeof(FieldMeta)),           \
                  (uint32_t)sizeof(Name), fields, ed, nullptr,                        \
                  HasComponent<Name>, EmplaceComponent<Name>, ReadComponent<Name>,    \
                  GetComponent<Name>,                                                \
                  ForEachComponent<Name>, RemoveComponent<Name>,                      \
                  CountComponent<Name>, ForEachComponentRange<Name>,                  \
                  ConstructDefault<Name>, PoolDataBase<Name>, ReservePool<Name>,      \
                  true, cat});
// 带字段 + 空池名不入哈希（M9 批⑤：FlowFollower 首例；语义同 REGISTER_TAG_PRESENT）
#define REGISTER_ED_PRESENT(Name, fields, ed, cat)                                    \
    reg.Register({#Name, 0, (uint16_t)(sizeof(fields) / sizeof(FieldMeta)),           \
                  (uint32_t)sizeof(Name), fields, ed, nullptr,                        \
                  HasComponent<Name>, EmplaceComponent<Name>, ReadComponent<Name>,    \
                  GetComponent<Name>,                                                \
                  ForEachComponent<Name>, RemoveComponent<Name>,                      \
                  CountComponent<Name>, ForEachComponentRange<Name>,                  \
                  ConstructDefault<Name>, PoolDataBase<Name>, ReservePool<Name>,      \
                  false, cat});
#define REGISTER_SEG(Name, fields, seg, cat)                                          \
    reg.Register({#Name, 0, (uint16_t)(sizeof(fields) / sizeof(FieldMeta)),           \
                  (uint32_t)sizeof(Name), fields, nullptr, &seg,                      \
                  HasComponent<Name>, EmplaceComponent<Name>, ReadComponent<Name>,    \
                  GetComponent<Name>,                                                \
                  ForEachComponent<Name>, RemoveComponent<Name>,                      \
                  CountComponent<Name>, ForEachComponentRange<Name>,                  \
                  ConstructDefault<Name>, PoolDataBase<Name>, ReservePool<Name>,      \
                  true, cat});
// M5 批②：编辑器元数据 + 数组段并持（WaveDirector 首例）
#define REGISTER_ED_SEG(Name, fields, ed, seg, cat)                                   \
    reg.Register({#Name, 0, (uint16_t)(sizeof(fields) / sizeof(FieldMeta)),           \
                  (uint32_t)sizeof(Name), fields, ed, &seg,                           \
                  HasComponent<Name>, EmplaceComponent<Name>, ReadComponent<Name>,    \
                  GetComponent<Name>,                                                \
                  ForEachComponent<Name>, RemoveComponent<Name>,                      \
                  CountComponent<Name>, ForEachComponentRange<Name>,                  \
                  ConstructDefault<Name>, PoolDataBase<Name>, ReservePool<Name>,      \
                  true, cat});

} // namespace

void RegisterAllComponents() {
    static bool registered = false;
    if (registered) return;
    registered = true;

    auto& reg = ComponentRegistry::Instance();
    // 分类归属（M15 批⑯；检查器「添加组件」弹层分组，枚举序见 ComponentRegistry.h）
    REGISTER_ED(Transform2D, kTransform2D, kEdTransform2D, ComponentCategory::Core)
    REGISTER(Velocity, kVelocity, ComponentCategory::Core)
    REGISTER_ED(Hierarchy, kHierarchy, kEdHierarchy, ComponentCategory::Core)
    REGISTER_ED(Meta, kMeta, kEdMeta, ComponentCategory::Core)
    REGISTER_TAG(DestroyQueueTag, ComponentCategory::Core)
    REGISTER_ED(SpriteRenderer, kSpriteRenderer, kEdSpriteRenderer, ComponentCategory::Rendering)
    REGISTER_ED(Animator2D, kAnimator2D, kEdAnimator2D, ComponentCategory::Animation)
    REGISTER_ED(ParticleEmitterRef, kParticleEmitterRef, kEdParticleEmitterRef,
                ComponentCategory::Rendering)
    REGISTER(SortingOverride, kSortingOverride, ComponentCategory::Rendering)
    REGISTER_ED(Health, kHealth, kEdHealth, ComponentCategory::Combat)
    REGISTER_ED(Mover, kMover, kEdMover, ComponentCategory::AiMovement)
    REGISTER_ED(Patrol, kPatrol, kEdPatrol, ComponentCategory::AiMovement)
    REGISTER_ED(Chase, kChase, kEdChase, ComponentCategory::AiMovement)
    REGISTER_ED(Flee, kFlee, kEdFlee, ComponentCategory::AiMovement)
    REGISTER_ED(Shooter, kShooter, kEdShooter, ComponentCategory::Combat)
    REGISTER_ED(Projectile, kProjectile, kEdProjectile, ComponentCategory::Combat)
    REGISTER_ED(Spawner, kSpawner, kEdSpawner, ComponentCategory::LevelFlow)
    REGISTER_ED(Hazard, kHazard, kEdHazard, ComponentCategory::Combat)
    REGISTER_ED(Collectible, kCollectible, kEdCollectible, ComponentCategory::Progression)
    REGISTER_ED(Trigger2D, kTrigger2D, kEdTrigger2D, ComponentCategory::Combat)
    REGISTER_ED(Knockback, kKnockback, kEdKnockback, ComponentCategory::Combat)
    REGISTER_ED(Stats, kStats, kEdStats, ComponentCategory::Combat)
    REGISTER_SEG(StatusEffects, kStatusEffects, kStatusEffectsSeg, ComponentCategory::Progression)
    REGISTER_SEG(Inventory, kInventory, kInventorySeg, ComponentCategory::Progression)
    REGISTER_SEG(Equipment, kEquipment, kEquipmentSeg, ComponentCategory::Progression)
    REGISTER_ED(XpProgress, kXpProgress, kEdXpProgress, ComponentCategory::Progression)
    REGISTER(IncrementalState, kIncrementalState, ComponentCategory::Progression)
    REGISTER_ED_SEG(WaveDirector, kWaveDirector, kEdWaveDirector, kWaveDirectorSeg,
                    ComponentCategory::LevelFlow)
    // T3d 批①：id 28（表尾追加）
    REGISTER_ED(AnimGraph, kAnimGraph, kEdAnimGraph, ComponentCategory::Animation)
    // T3d 批②：id 29（全 RT 槽，无编辑面）
    REGISTER(AnimParams, kAnimParams, ComponentCategory::Animation)
    // M6b 批③d 前置：id 30（表尾追加）
    REGISTER_ED(UIDocument, kUIDocument, kEdUIDocument, ComponentCategory::UiAudio)
    // M6c 批②：id 31（表尾追加）
    REGISTER_ED(AudioSource, kAudioSource, kEdAudioSource, ComponentCategory::UiAudio)
    // M8 批①：id 32 / 33（表尾追加）
    REGISTER_ED(Light2D, kLight2D, kEdLight2D, ComponentCategory::Rendering)
    REGISTER_ED(BlobShadow2D, kBlobShadow2D, kEdBlobShadow2D, ComponentCategory::Rendering)
    // M9 批⑤：导航三件（id 34–36 表尾追加；空池免哈希变体 = 金档零重录）
    REGISTER_ED_PRESENT(FlowFollower, kFlowFollower, kEdFlowFollower,
                        ComponentCategory::AiMovement) // id 34
    REGISTER_TAG_PRESENT(NavGoal, ComponentCategory::AiMovement) // id 35
    REGISTER_TAG_PRESENT(NavBlocker, ComponentCategory::AiMovement) // id 36
    // ADR-025 D1：SwarmAgent 空池不入哈希（既有场/金档零重录；在场时名+字段照常入流）
    REGISTER_ED_PRESENT(SwarmAgent, kSwarmAgent, nullptr, ComponentCategory::AiMovement) // id 37
}

} // namespace lemon::ecs
