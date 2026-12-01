// Lemon 引擎 — 脚本宿主桥后端（04 §2.2 / ADR-010 D1 域线程模型）
// 职责：CoreCLR 引导 + 用户程序集装载 + 批量帧缓冲构造（管线线程）→ lemon_scripts_tick
// （域线程执行，池化投递）。头文件零 hostfxr 类型（CoreCLRHost 自有句柄）。
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "ECS/Scene.h"
#include "ECS/SceneSwitcher.h" // SceneSwitchRequest（SceneSourceHooks 载荷，批⑦）
#include "ECS/World.h"
#include "Scripting/CoreCLRHost.h"
#include "Scripting/ScriptBox.h"
#include "Scripting/ScriptFieldMeta.h"   // 批③：manifest 结构化表（ScriptFieldTypes）
#include "Scripting/ScriptFieldValue.h"  // 批③：值类型族（原内联定义搬家）
#include "Ui/UiBridge.h"

namespace lemon::scripting {

// 与 Lemon.Entry/Batch.cs 逐字节一致（改动 = 破回放，两侧同步）
struct BatchBlock {
    ecs::Entity* entities; // length 个
    void** comps;          // [slot * stride + i] = 实例指针
    int32_t length;
    int32_t stride;
};
struct BatchSystemFrame {
    int32_t systemIndex;
    BatchBlock* blocks;
    int32_t blockCount;
    uint64_t rngSeed;      // 世界种子（C# 侧 Lemon.Scripting.Rng 派生子流）
    float dt;
    int32_t disabled;      // C# 回写：异常禁用后 C++ 侧跳过后续帧构造
    // D5 护栏（M7a 批③；评审 §D5）：native 置位 = 托管 tick 窗口内结构操作触发池
    // 重分配，已收集组件指针悬垂——C# 块循环头查此位，本帧剩余块跳过（fail-stop，
    // 异常隔离同款语义；native 置位时红字指路 SceneOps/晚生成）。**尾加字段**，
    // 帧瞬态结构不入 StateHash/回放档（容量余量内 spawn 指针不动 = 零置位零漂移）
    int32_t stale;
};
static_assert(sizeof(BatchBlock) == 24);
static_assert(sizeof(BatchSystemFrame) == 48); // stale 尾加后按 8 对齐（C# 逐字节镜像同规则）

/// 场景档案快照（批⑦ Scene 查询通道载荷；与 Lemon.SDK/NativeApi.cs SceneInfoC
/// 逐字节一致——两侧同步改）
struct SceneInfoC {
    uint32_t handle;
    uint8_t isLoaded;
    uint32_t rootCount; // 组内根实体数（CountSceneRoots——O(N) 低频查询面）
    char name[64];      // NUL 结尾（档案名）
    char path[256];     // NUL 结尾（项目相对路径）
};
static_assert(sizeof(SceneInfoC) == 332, "SceneInfoC 布局钉（C# Sequential 同构）");

/// ---- M8.5 批①（字段元数据协议，ADR-020）：脚本字段值 POD 变体 ----
/// 批③ 拆到 Scripting/ScriptFieldValue.h（编辑器/数据面共用，免拖 CoreCLR 头）；
/// 类型名与语义不变：kind 4 + aux 4 + 8B union = 16B，与 C# 侧逐字节一致。

/// native 函数表（低频语法糖通道；与 Lemon.SDK/NativeApi.cs 逐字节一致。注册走
/// lemon_api_register2 尺寸握手——宿主传 sizeof(NativeApiVtable)，SDK 侧 min 拷贝 +
/// 尾零；旧 Entry 回落单参 lemon_api_register，2026-09-29 复审 4b）
struct NativeApiVtable {
    int (*isAlive)(uint64_t);
    int (*hasComponent)(uint64_t, uint8_t);
    int (*readComponent)(uint64_t, uint8_t, void*, uint32_t);
    int (*writeComponent)(uint64_t, uint8_t, const void*, uint32_t);
    // ---- M4.4 SDK 最小增量（M4.md §4-8；表尾追加 = 旧宿主零扰动）----
    void (*getInput)(uint64_t* buttons, float* ax, float* ay);      // 当前 InputState 快照
    uint32_t (*spriteOfGuid)(const char*);                          // 资产 GUID → spriteId（0=无）
    uint64_t (*spawnSprite)(uint32_t, float, float);                // Instantiate.Spawn → 实体句柄
    uint64_t (*instantiatePrefab)(const char*, float, float);       // Prefab 实例化 → 句柄（0=失败）
    // ---- M5 批①（timeScale ↔ Time.Scale；表尾追加同上约定）----
    float (*getTimescale)();                                        // World::TimeScale
    void (*setTimescale)(float);                                    // World::SetTimeScale（clamp [0,8]）
    void (*rtUiSet)(const char* key, const char* text, float frac); // Lemon.Ui.Set → World::RtUi
    // ---- M5 批④（存档通道 + HUD 完整版；表尾追加同上约定）----
    int32_t (*saveSet)(const char* key, const void* bytes, uint32_t len); // Lemon.Save.Set → World::Saves
    int32_t (*saveGetLen)(const char* key);                              // -1 = 无此键
    int32_t (*saveGet)(const char* key, void* out, uint32_t cap);        // 返回拷贝数（-2 = cap 不足）
    void (*saveFlush)();                                                 // ScriptIoHooks 落盘（C# Save.Flush）
    void (*rtUiClear)(const char* key);                                  // Lemon.Ui.Clear → RtUi 删单行
    void (*rtUiSetEx)(const char* key, const char* text, float frac,
                      uint32_t color);                                   // Lemon.Ui.Set 着色版（0 = 默认）
    // （uiCards/uiCardPick 两槽已退役——M10 批⑤ ADR-023 D8：RtUiCards 卡片通道
    // 全退役，呈现归 RmlUi 文档线；中段删槽 = vtable 63→61，NativeApi.cs 镜像
    // 同批同步）
    // ---- M6a 批①（世界空间表现通道：飘字/血条 → World.Fx；表尾追加同上约定）----
    void (*fxPopup)(const char* text, float x, float y, uint32_t color);
    void (*fxBar)(uint64_t entity, float frac, uint32_t color, float width);
    // ---- 2026-09-26 调参下放批（分离力参数场景侧化：Lemon.Physics.Separation →
    // World::Separation()；表尾追加同上约定。改运行时参数不入 StateHash，基准场
    // 零调用 = 零漂移）----
    void (*setSeparation)(float radius, float strength, int32_t maxNeighbors,
                          int32_t densityCap, int32_t scanBudget); // 各参 <0 = 保持现值
    // ---- M6a 批②（配置表读取：Lemon.Table → World.Tables；表尾追加同上约定。
    // guidHex 16 位 hex → 低 32 位查表；空宿主/无表 = -1 降级（SDK 侧自查）。
    // 表通道不入 StateHash，基准场零调用 = 零漂移）----
    int32_t (*tableRows)(const char* guidHex);                       // 行数（含列头行）；-1 = 无表
    int32_t (*tableCols)(const char* guidHex);                       // 列数；-1 = 无表
    int32_t (*tableCell)(const char* guidHex, int32_t row, int32_t col,
                         char* out, uint32_t cap); // 拷贝数（不含 NUL）；-1 越界/无表；-2 cap 不足
    // ---- M6a 批② T3c（动画集按名解析：Lemon.Anim 字符串重载 → 实体当前段所在
    // .ani 集内查段名；表尾追加同上约定。空宿主/无段/不属集/集内无名 = -1。
    // 按名通道不入 StateHash，基准场零调用 = 零漂移。T3d 批①起作用域优先实体
    // AnimGraph.setGuid 显式绑定，回退 T3c 当前段口径）----
    int64_t (*clipByName)(uint64_t entity, const char* name);        // clipId；-1 = 解析失败
    // ---- M6a 批② T3d（动画参数槽解析：Lemon.Anim SetParam/GetParam/Trigger →
    // 实体所绑 .controller 参数表定序槽位；表尾追加同上约定。空宿主/未绑
    // controller/表未登记/参数表无名 = -1。低频桥，基准场零调用 = 零漂移）----
    int32_t (*animParamSlot)(uint64_t entity, const char* name);     // 槽位 0..7；-1 = 解析失败
    // ---- A 档运行时补间（2026-09-28：Lemon.Tween → World.Tweens；表尾追加同上
    // 约定。tweenTo 失败（空宿主/实体亡/组件缺/字段名未命中/类型不可插值）= 0
    // 句柄 + warn-once；基准场零调用 = 零漂移。ease/mode 取值 = TweenEase/
    // TweenMode 枚举（引擎侧防御钳）----
    uint64_t (*tweenTo)(uint64_t entity, uint8_t compId, const char* field,
                        const float* to4, float duration, uint8_t ease,
                        uint8_t mode); // 补间句柄（0 = 失败；Alive/TweenFinished userArg 用）
    int32_t (*tweenKill)(uint64_t entity, uint8_t compId,
                         const char* field); // 删同实体同字段（field 空 = 该组件全部）；返回移除数
    int32_t (*tweenKillEntity)(uint64_t entity); // 删该实体全部；返回移除数
    int32_t (*tweenAlive)(uint64_t handle);      // 0/1（低频轮询）
    // ---- M6a 批② T4（XP 曲线参数：Lemon.Balance.XpCurveK → World；表尾追加
    // 同上约定。ADR-012 D3：默认 1.25 不变 = 基准场零漂移；空宿主读默认写丢弃）----
    float (*getXpCurveK)();                      // World::XpCurveK
    void (*setXpCurveK)(float);                  // World::SetXpCurveK（不 clamp）
    // ---- M6a 批② T5（存档分档：Lemon.Save × Chan → World::Saves(ch)；表尾追加
    // 同上约定。ch 越界红字一次 + 落 slot；空宿主与既有四指针同款降级。旧宿主无
    // Ex = SDK 判空回落单档语义（chan 忽略）。saveFlush 不加 Ex——语义 = 全档落盘 ----
    int32_t (*saveSetEx)(const char* key, const void* bytes, uint32_t len,
                         uint8_t ch); // Lemon.Save.Set(…, Chan) → World::Saves(ch)
    int32_t (*saveGetLenEx)(const char* key, uint8_t ch); // -1 = 无此键
    int32_t (*saveGetEx)(const char* key, void* out, uint32_t cap,
                         uint8_t ch); // 返回拷贝数（-2 = cap 不足）
    // ---- M6c 批②（音频命令通道正式化，ADR-015 M3/M6：Lemon.Audio → g_world->Audio()
    // 当帧 staging（Save 同款域 tick 窗口约定），AudioSystem #20 统一提交。guid→clipId
    // 在桥内经 World::ResolveAudioClip 解析（staging 期），0 = 未注册即失败。逻辑
    // voiceId 单调不回收（Stop 亦为保序命令）。音频状态不入 StateHash——基准场零
    // 调用 = 零漂移、金回放零重录（M5 批④ vtable 尾追同款口径）。竖切四槽签名
    // 不变、语义原位升级；AudioHooks 退役（World::SetAudioBackend 取代）----
    uint32_t (*audioPlay)(uint64_t clipGuid, int32_t group, float volume, float pan,
                          int32_t loop);
    uint32_t (*audioPlayAt)(uint64_t clipGuid, float x, float y, float volume,
                            int32_t group, float refDist, float maxDist,
                            int32_t loop); // D7：提交期按当帧监听器快照定衰减/声像
    int32_t (*audioStop)(uint32_t voiceId);        // 0/1
    int32_t (*audioBgm)(uint64_t clipGuid, float volume, float fadeSec); // 1=受理 0=clip 无效
    void (*audioBgmStop)(float fadeSec);           // D4：淡出后停（<=0 硬切）
    void (*audioSetGroupVolume)(int32_t group, float volume);
    void (*audioStopAll)(void);                    // 场景切换/退 Play 清场
    void (*audioMasterVol)(float volume);
    float (*audioMasterVolGet)(void);              // D6：get/set 对称（引擎态直读）
    void (*audioSetPaused)(int32_t on);            // D5：显式暂停（引擎不自动映射 TimeScale）
    uint8_t (*audioPausedGet)(void);               // review 2026-10-02 #71：Paused get/set 对称
                                                   //（引擎态直读，MasterVolGet 同款口径；表尾追加
                                                   // 零重录——基准场零调用零漂移）
    // ---- M7c 批①（Fx 表现升级：飘字动效 FxStyle / 贴图血条+延迟条 FxBarSkin；
    // 表尾追加同上约定。参数全默认 = M6a 现状行为——基准场零漂移；表现层通道
    // 不入 StateHash（M6a 批① 口径，FxChannel 头注记）----
    void (*fxPopupEx)(const char* text, float x, float y, uint32_t color, float scale,
                      float life, float driftX, uint8_t curve); // curve = FxCurve 枚举
    void (*fxBarEx)(uint64_t entity, float frac, uint32_t color, float width,
                    const char* bgGuidHex, const char* fgGuidHex, uint32_t lagColor,
                    float height, float anchorDy); // bg/fg guid hex → spriteId（解析失败 0 =
                                                   // 白精灵路径）；anchorDy = 头顶锚定修正
    // ---- M7c 批⑦（SDK 门面：SceneManager → World/Switcher/SceneRecord；表尾追加
    // 同上约定。**首个结构性 vtable 通道**——LoadScene 改世界状态，回放保障 = C#
    // 确定性执行 + StateHash 哈希流捕获后果（ADR-017/b6 查② 口径，op 不显式入流）；
    // 基准场零调用 = 零漂移。查询通道（sceneCount/InfoAt/InfoByHandle/Active/
    // SetActive）只读档案面；markDontDestroyOnLoad 只置位（三者均不入哈希流）----
    int32_t (*sceneLoadRequest)(const char* nameOrPath, uint8_t mode); // 1=已入队
                                                                        //（下一帧 Essential
                                                                        // 执行 = Unity 下帧
                                                                        // 装载语义）；0=失败
                                                                        //（寻址红字在先）
    uint32_t (*sceneCount)();                        // isLoaded 档案数（DDOL 不建模伪档案）
    int32_t (*sceneInfoAt)(uint32_t index, SceneInfoC* out);            // 1/-1（isLoaded 序）
    int32_t (*sceneInfoByHandle)(uint32_t handle, SceneInfoC* out);     // 1/-1
    uint32_t (*activeSceneHandle)();                  // 0 = 无活动档案
    int32_t (*setActiveScene)(uint32_t handle);       // v1：仅当前 active 合法（Single
                                                      // 唯一装载），他值 = WARN + 0
    int32_t (*markDontDestroyOnLoad)(uint64_t entity); // C++ 找根（非根 WARN 作用于
                                                       // 根树，D5）+ 根位标记（D1）
    // ---- M7c 批⑧（LoadSceneAsync：AsyncSceneLoader → World/Switcher 异步面；表尾
    // 追加同上约定。**结构性通道族**（批⑦ sceneLoadRequest 同款口径）——异步装载
    // 改世界状态，回放保障 = C# 确定性执行 + StateHash 哈希流捕获后果（激活帧 =
    // 回放流记录的确定性事件，ADR-017 D3 契约）；基准场零调用 = 零漂移。查询/门
    // 通道只读异步机状态面，不入哈希流 ----
    uint32_t (*sceneLoadAsyncRequest)(const char* nameOrPath, uint8_t mode); // opId
                                                                            //（1 起；
                                                                            // 0=失败：
                                                                            // mode 拒/
                                                                            // 寻址红字在先/
                                                                            // 空宿主）
    int32_t (*sceneAsyncSetActivation)(uint32_t opId, int32_t allow);       // 1=受理
                                                                            //（在途 op）；
                                                                            // 0=终态
                                                                            // 不可改门/
                                                                            // 未知 op
    int32_t (*sceneAsyncQuery)(uint32_t opId, float* progress,
                               uint8_t* isDone); // 1=命中（在途或终态缓存）；
                                                // 0=未知 op。progress 0..1（门关
                                                // 封顶 0.9；终态 1.0=成功）
    // ---- M8 批⑬（帧事件注册表按名解析：Lemon.AnimEvents/Anim.OnFrame →
    // assets::AnimEventRegistry；表尾追加同上约定。装载期低频桥（ClipByName 同款
    // 药方——ADR-013 段名按名解析先例）：订阅/Define 期一次解析后 C# 自缓存
    //（id 永不变更），热路径仍 GameEvent.AnimFrame 队列 u16 逐位比较 = 零新通道；
    // 按名通道不入 StateHash，基准场零调用 = 零漂移。空宿主/无表/未注册 = -1）----
    int32_t (*animEventIdByName)(const char* name); // id 1..65535；-1 = 解析失败
    // ---- M9 批②（Lemon.Tilemap 查询门面：ADR-021 S4 查询合并批量口）；M12 批③
    // （ADR-027 D9/S4 多层扩展：tilemapInfo 增 layerCount 出参、tilemapGetTile 增
    // layerId（0 = 数组首层）、新增 tilemapLayerId（新槽，61 → 62）。表尾追加同
    // 上约定；只读通道不入 StateHash，基准场零调用 = 零漂移。作用域 = 脚本所在
    // 场景；空宿主/无图/未解析/无此层降级逐槽注释）----
    int32_t (*tilemapInfo)(int32_t* w, int32_t* h, int32_t* cell,
                           int32_t* layerCount); // 1=至少一层已解析（四参出）；0=无图/全失败/空宿主
    int32_t (*tilemapGetTile)(int32_t x, int32_t y,
                              uint32_t layerId); // 瓦片号（tileset 下标）；-1=无图/未解析/未画/越界/无此层
    int32_t (*tilemapIsWalkable)(int32_t x, int32_t y); // 1=可走/0=墙·图外；无图/全失败=1（引擎钳制旁路口径）
    int32_t (*tilemapLayerId)(const char* name);        // 稳定 layerId（1 起）；0=无此层/空名/空宿主
    // ---- M14 批②a（ADR-029 D3/D10：地形查询槽，62 → 63；表尾追加同上约定。
    //      只读通道不入 StateHash，基准场零调用 = 零漂移）----
    int32_t (*tilemapGetTerrain)(int32_t x, int32_t y,
                                 uint32_t layerId); // 地形 id（≥1）；0=未设置/无图/未解析/越界/无地形层；layerId 0 = 首个地形层
    // ---- M14 批②b（ADR-029 D11 / D-②-8：运行时阻挡成批写槽，63 → 64；表尾追加
    //      同上约定。写通道同步落地——写后同帧 IsWalkable 即见新值；基准场零调用 =
    //      StateHash 零漂移）----
    int32_t (*tilemapSetBlocked)(const int32_t* cells,
                                 int32_t count, int32_t set); // 运行时阻挡成批写（ADR-029 D11）：cells = 行主序格下标，set 1=置/0=清 kBlockRuntime；返回 walkable 真变格数；空宿主/无图/未合并 = 0；越界下标跳过；同步落地
};
/// D-②-10 机器钉：C# NativeApi 同尺寸检查在 HandshakeSelfTest；加槽必须双侧同改
static_assert(sizeof(NativeApiVtable) == 64 * sizeof(void*),
              "NativeApiVtable slot count drift (M14 b2: 64)");

/// 编辑器资产钩子（M4.4：编辑器宿主装配期经 SetEditorAssetHooks 注入；
/// 纯运行时（打包游戏）不装 = 相关 native 入口返回 0，脚本侧无编辑器依赖）
struct EditorAssetHooks {
    uint32_t (*spriteOfGuid)(const char* guidHex);
    uint64_t (*instantiatePrefab)(const char* guidHex, float x, float y);
};
/// 进程级单份（宿主装配期一次；thread-safe 之前 = 引导期约定）
void SetEditorAssetHooks(const EditorAssetHooks& hooks);

/// 存档 IO 钩子（M5 批④ D1：编辑器注入项目路径实现；独立运行时自带版归
/// M7a（D5 便携位）；OS 用户目录（%APPDATA%）归 M8）。未注入 = C# Save.Flush 红字一次后 no-op（内存态照常）。
struct ScriptIoHooks {
    void (*saveFlush)(ecs::World& world); // 全量落盘（幂等）
};
void SetScriptIoHooks(const ScriptIoHooks& hooks);

/// D5 批量帧护栏探针（M7a 批③）：累计 stale 置位次数（每 tick 去重计一）——
/// script-tests 阴性验证读（窗口内爆量 Spawn → >0；容量余量内 → 恒 0）
uint64_t BatchStaleMarkCount();
void ResetBatchStaleMarkCount();

/// UI 桥钩子（M6b 批③c，ADR-014 D2 M2/M3）：ops 应用方与事件抽干方。编辑器装配期
/// 经 SetUiHooks 注入（applyOps → UiSubsystem::ApplyOps / drainEvents → DrainEvents）；
/// 纯运行时/测试宿主不装 = ops 丢弃 warn-once（同 EditorAssetHooks 降级语义）。
/// UI 状态不入 StateHash、UI 交互不入输入快照——基准场零调用零漂移、金回放零重录。
struct UiHooks {
    void (*applyOps)(const ui::UiOpC* ops, uint32_t count, const char* arena,
                     uint32_t arenaBytes);
    uint32_t (*drainEvents)(ui::UiEventC* dst, uint32_t cap);
};
void SetUiHooks(const UiHooks& hooks);

/// 场景源钩子（M7c 批⑦，ADR-017 D4）：SceneManager.LoadScene 的寻址方（路径 >
/// 唯一 stem > false 响亮失败）——引擎层不碰 IO，宿主注入（lemon-game = AssetIndex
/// + 文件系统；编辑器 = AssetDatabase；script-tests = 内存夹具）。进程级单份，
/// 装配期一次（EditorAssetHooks 同款纪律）；未注入 = LoadScene 红字 + 0。
struct SceneSourceHooks {
    /// 寻址并填充请求（name/path/jsonText；jsonText 含 ValidateParse 同款迁移链
    /// ——宿主读原文即可）。返回 false = 未命中/不唯一（宿主负责红字交底）。
    bool (*resolveScene)(const char* nameOrPath, ecs::SceneSwitchRequest& out);
};
void SetSceneSourceHooks(const SceneSourceHooks& hooks);

/// 结构命令（与 Lemon.SDK/SceneOps.cs SceneOp 一致，16B）
struct SceneOpC {
    uint8_t type;
    uint8_t compId;
    uint16_t reserved;
    uint64_t entity;
};
static_assert(sizeof(SceneOpC) == 16);

class ScriptHost final : public ecs::IScriptBackend {
public:
    /// CoreCLR 引导（进程一次）。路径为空时由测试/宿主传入 LEMON_SCRIPT_DIR 下产物。
    bool Initialize(const char* dotnetRoot, const char* runtimeConfigPath,
                    const char* entryAssemblyPath);

    /// 用户程序集装载（可回收 ALC + GameMain.Configure）+ 拉取批量系统注册表。
    bool LoadUserAssembly(const char* path);

    // ---- M4.5 热重载（ADR-010 A 线整域重建；M4.md §3.7）----
    struct HotReloadInfo {
        bool ok = false;       // 新域可用
        int reloadCount = 0;   // 累计换装次数
        int leakCount = 0;     // 累计旧域未回收次数（已知 runtime 限制，红字告警口径）
        bool lastCollected = false; // 本次旧域确认回收（runtime 修复 → B 线信号）
    };
    /// 整域换装：StateBag 捕获 → 旧域尽力卸载 → 新 ALC 装载。成功后类型名表/
    /// 批量注册表惰性重拉；场景侧 ScriptBox 重装配由编辑器驱动（Edit 刷新 typeId、
    /// Play 经 AttachBehaviour 原位换实例 + 状态恢复）。
    HotReloadInfo HotReloadAssembly(const char* path);
    int HotReloadCount() const { return hrCount_; }
    int HotReloadLeakCount() const { return hrLeaks_; }

    bool IsUserLoaded() const { return userLoaded_; }
    uint32_t BatchSystemCount() const {
        return batchPulled_ ? (uint32_t)batch_.size()
                            : (uint32_t)(batchCountFn_ ? batchCountFn_() : 0);
    }

    /// 运行时挂新脚本（op4/C# AddComponent 路径）：ScriptBox 追加槽 + 托管实例/
    /// Awake。同类型唯一由 Behaviours.Attach 断言兜底（真双挂 = 红字跳过）。
    /// Awake/OnEnable 在此同步执行，native 窗口（g_world/g_scene）由内部就位（M11）。
    void AttachBehaviour(ecs::World& world, ecs::Scene& scene, ecs::Entity e, int typeId);

    /// 运行时卸单槽脚本（op5/C# RemoveComponent 脚本分路，M6a 批⓪ T3）：
    /// 托管侧单实例 OnDestroy + 实例级订阅退订 → ScriptBox 槽移除（保序；
    /// 空盒随卸）。未挂/已卸 = 幂等 no-op。旧 Entry 无 lemon_scripts_detach
    /// 导出 = 只卸槽不通知托管（挂空安全）。
    void DetachBehaviour(ecs::World& world, ecs::Scene& scene, ecs::Entity e, int typeId);

    /// ---- 批⑪ #M11 连续段批量半边（槽管理就地做、托管通知段尾单次投递）----
    /// AttachBehaviour 的槽管理半边（Alive 闸 + 槽幂等/追加）；false = 拒绝
    ///（句柄失效/槽满），入批方据此跳过。批量指针不可用时走整函数单发。
    bool PrepareAttach(ecs::Scene& scene, ecs::Entity e, int typeId);
    /// DetachBehaviour 的查槽半边；false = 无槽（幂等跳过）。
    static int FindBehaviourSlot(ecs::Scene& scene, ecs::Entity e, int typeId);

    /// 既有槽解析（编辑器 EnterPlay/热重载路径）：场景档槽 typeId=-1 待解析时按名
    /// 映射并原位落 typeId（不追加槽），再挂托管实例（M6a 批⓪ 与 AttachBehaviour
    /// 拆分——原 get-or-create 覆写语义在多槽下会错删兄弟槽）。
    void ResolveSlotBehaviour(ecs::World& world, ecs::Scene& scene, ecs::Entity e,
                              uint32_t slotIdx, int typeId);

    /// 同上 + 字段透传（M8.5 批② / ADR-020 M5）：fieldsJson = 影子值袋内该类原文
    /// （null/空 = 与 ResolveSlotBehaviour 逐位等价——旧档零漂移，`ResolveSlotBehaviour`
    /// 本即本函数的 nullptr 特例）。装载期一律走本入口（EnterPlay / prefab / lemon-game
    /// / 异步换场集成后解析）。
    void ResolveSlotBehaviourEx(ecs::World& world, ecs::Scene& scene, ecs::Entity e,
                                uint32_t slotIdx, int typeId, const char* fieldsJson);

    /// 已注册脚本类型名表（M4.4 编辑器装配通路：Inspector 列表/className→typeId 解析；
    /// 未加载用户程序集返回空）。惰性拉取缓存。
    const std::vector<std::string>& BehaviourTypeNames();

    /// ---- M8.5 批①（ADR-020）：字段元数据通道（编辑器/装载消费，低频）----
    /// [ShowInInspector] 字段 manifest（UTF-8 JSON 原文；结构化解析归批③ 编辑器
    /// 消费）。惰性拉取缓存，失效点位与 BehaviourTypeNames 同处（装载/换装）。
    /// 旧 SDK 无导出 = 空串（null 挂空安全）。
    const std::string& ScriptFieldsManifest();
    /// manifest 的结构化表（批③ Inspector 消费）：按 className 查字段描述（kind/
    /// range/enum/tip/assetKind/def）。与 manifest 同点位失效（装载/换装）。
    /// 旧 SDK 无 "def" 键 = hasDefault=false（面板显示"未设置"）。
    const std::vector<ScriptTypeDesc>& ScriptFieldTypes();
    /// Play 态读实例字段：cap==0 → 返回需求字节数；cap>0 → 写 out 返回 kind。
    /// 失败码：-1 未命中 / -2 cap 不足 / -3 导出缺席或异常。POD 缓冲 = ScriptFieldValueC。
    int ScriptFieldGetRaw(uint64_t entity, const char* cls, const char* field, uint8_t* out,
                          uint32_t cap);
    /// Play 态写实例字段（缓冲解释 = 字段声明 kind；string = 裸 UTF-8）。false = 未命中/拒。
    bool ScriptFieldSetRaw(uint64_t entity, const char* cls, const char* field, const uint8_t* in,
                           uint32_t size);
    /// 带序列化字段的挂载（ADR-020 D5：fieldsJson 在 Awake 前落值——Unity 序列化
    /// 语义）。fieldsJson 为 null/空 = 与 AttachBehaviour 逐位等价（旧档零漂移）。
    /// 旧 SDK 无导出 = 降级旧 attach（字段不应用，挂空安全纪律）。
    void AttachBehaviourEx(ecs::World& world, ecs::Scene& scene, ecs::Entity e, int typeId,
                           const char* fieldsJson);

    /// 托管累计分配字节数（GC 纪律验收；两次读数差 = 期间分配）。
    uint64_t GcAllocated() const;

    /// Time 归零（编辑器进 Play = 新的一局；M5 清障①）。Play↔Edit 不换脚本域，
    /// Time 属于"局"——必须显式归零。旧 Entry 程序集无该导出时 = 安全 no-op。
    void ResetScriptTime();

    /// 进 Play 域复位（M5 批④后修）：硬清 behaviour 实例/事件订阅（Unity
    /// "Enter Play = 新域"的实例面）。根因：Stop 弃 playWorld 时 C# 侧无人
    /// Detach，同实体 id 再 Attach = 双实例双 tick（VS 模板实测每局 +2 刃）。
    /// bench/回放不经此路径 = 金档零扰动；旧 Entry 无导出 = 安全 no-op。
    void ResetPlayDomain();

    /// 直接取导出（测试/扩展用；勿在热路径调用——启动期一次取全的同一纪律）。
    CoreCLRHost& RawHost() { return host_; }

    // ---- IScriptBackend（World 注入；#14/#15 调用）----
    void TickBatch(ecs::World& world, ecs::Scene& scene, float dt) override;
    void PullPendingEvents(ecs::World& world) override; // #16 头部：pending → Events()
    void DispatchEvents(ecs::World& world, ecs::Scene& scene, const ecs::EventPacket* events,
                        uint32_t count) override; // #16 主体：快照 → C# 订阅者
    void ApplyStructural(ecs::World& world, ecs::Scene& scene) override; // 帧首 Essential
    /// CommitDestroys 前遍历待销毁队列：带 ScriptBox 且未通知过的实体补发
    /// OnDestroy（F-08.2——C++ 系统销毁与脚本命令销毁统一在此汇合，恰好一次）
    void NotifyPendingDestroys(ecs::World& world, ecs::Scene& scene) override;
    /// 换场事件同步直推（M7c 批⑦ D3）：换场 Essential 窗口内经 lemon_scene_event
    /// 导出分发到 C# SceneManager 事件。NativeApiWindow 包裹——事件订阅方回调内
    /// 可调 native（GetActiveScene 等，Awake 窗口同款纪律）。旧 Entry 无导出 =
    /// 挂空安全（事件静默不达，scriptsDetachFn_ 同款口径）。
    void SceneEventNotify(ecs::World& world, ecs::Scene& scene, ecs::SceneEventKind kind,
                          uint32_t oldHandle, uint32_t newHandle, uint8_t mode) override;

private:
    struct BatchSys {
        uint16_t comps[8];
        uint8_t compCount;
        bool disabled = false; // C# 回写（异常禁用）
    };
    void PullBatchRegistry(); // 惰性：首次 TickBatch 时拉（World 已构造、注册表就绪）

    CoreCLRHost host_;
    bool userLoaded_ = false;
    std::vector<BatchSys> batch_;

    int (*dmLoad_)(const char*) = nullptr;
    // lemon_dm_unload 无任何调用点（卸载走 dmReload_ 整域重建）；lemon_batch_tick
    // 死导出已删（批⑪ #86，帧执行走 scriptsTickFn_ 档①+档②合一）——不解析也不
    // 作必需闸（#54）
    int (*dmReload_)(const char*, int*, int*) = nullptr; // M4.5（路径, *泄漏数, *本次回收）
    int (*hrReloadsFn_)() = nullptr;
    int (*hrLeaksFn_)() = nullptr;
    int (*batchCountFn_)() = nullptr;
    int (*batchQueryFn_)(int, uint8_t*, int) = nullptr;
    void (*eventsDispatchFn_)(const ecs::EventPacket*, int) = nullptr;
    uint32_t (*eventsMaskFn_)() = nullptr; // E1：已订阅类型掩码（旧 Entry = null → 全派发）
    int (*eventsPullFn_)(ecs::EventPacket*, int) = nullptr;
    void (*scriptsTickFn_)(BatchSystemFrame*, int, float) = nullptr;
    void (*timeResetFn_)() = nullptr; // M5 清障①：lemon_time_reset（旧 Entry = null）
    void (*playResetFn_)() = nullptr; // M5 批④后修：lemon_play_reset（旧 Entry = null）
    void (*scriptsAttachFn_)(int, uint64_t) = nullptr;
    void (*scriptsDestroyFn_)(uint64_t) = nullptr;
    void (*scriptsDetachFn_)(int, uint64_t) = nullptr; // M6a 批⓪ T3（旧 Entry = null 挂空安全）
    // ---- 批⑪ #M11：批量版（旧 Entry = null 挂空安全，回退逐实体导出）----
    void (*scriptsAttachBatchFn_)(const int*, const uint64_t*, int) = nullptr;
    void (*scriptsDestroyBatchFn_)(const uint64_t*, int) = nullptr;
    void (*scriptsDetachBatchFn_)(const int*, const uint64_t*, int) = nullptr;
    int (*opsPullFn_)(SceneOpC*, int) = nullptr;
    // ---- 批③c（旧 Entry 程序集缺两导出 = null 挂空安全，既定纪律）----
    int (*uiOpsPullFn_)(ui::UiOpC*, int, char*, int, int*) = nullptr; // n; *arenaBytes
    void (*uiEventsDispatchFn_)(const ui::UiEventC*, int) = nullptr;
    // ---- 批⑦（旧 Entry 无 lemon_scene_event = null 挂空安全，同上纪律）----
    void (*sceneEventFn_)(uint8_t, uint32_t, uint32_t, uint8_t) = nullptr;
    int (*behavioursListFn_)(char*, int) = nullptr; // 惰性解析一次（BehaviourTypeNames 用）
    // ---- M8.5 批①（ADR-020）：字段元数据四导出（旧 SDK 缺 = null 挂空安全）----
    int (*fieldsManifestFn_)(char*, int) = nullptr;        // 惰性解析（ScriptFieldsManifest 用）
    int (*fieldGetFn_)(uint64_t, const char*, const char*, uint8_t*, uint32_t) = nullptr;
    int (*fieldSetFn_)(uint64_t, const char*, const char*, const uint8_t*, uint32_t) = nullptr;
    int (*scriptsAttachExFn_)(int, uint64_t, const char*) = nullptr;
    std::string scriptFieldsManifest_; // 惰性缓存（manifest 原文）
    bool scriptFieldsPulled_ = false;  // 拉取标记（含"导出缺席 = 空表"终态）
    std::vector<ScriptTypeDesc> scriptFieldTypes_; // 批③：manifest 结构化表（惰性）
    bool scriptFieldTypesBuilt_ = false;           // 解析标记（随 manifest 同点位失效）
    mutable unsigned long long (*gcAllocFn_)() = nullptr; // 惰性解析一次（GetExport 每调
    // 一次会在托管侧分配——M3-7 GC 验收实测坑）

    std::vector<ecs::EventPacket> pullBuf_; // 脚本 pending 拉取缓冲（复用）
    std::vector<SceneOpC> opBuf_;           // 结构命令拉取缓冲（复用）
    // ---- 批⑪ #M11：结构命令连续段批量缓冲（复用；attach/detach 成对、destroy 单列）----
    std::vector<int> batchTypes_;
    std::vector<uint64_t> batchEnts_;
    // ---- 批③c：UI ops/事件桥缓冲（复用；容量 = UiBridge.h 常量）----
    std::vector<ui::UiOpC> uiOpBuf_;
    std::vector<char> uiArenaBuf_;
    std::vector<ui::UiEventC> uiEventBuf_;
    bool warnedUiOpsDropped_ = false;       // 无钩子宿主 ops 丢弃告警只响一次
    std::vector<std::string> behaviourNames_; // 惰性缓存（BehaviourTypeNames）
    int hrCount_ = 0;                       // 换装计数（镜像托管侧；Profiler 显示）
    int hrLeaks_ = 0;                       // 泄漏计数（红字告警口径，ADR-010 A 线）
    // 恒跑 tick 说明：档① behaviours 可能存在而批量帧为空——C++ 观测不到托管实例数，
    // 跳过空帧的优化（原 scriptsNeedTick_ 设想的"无实例早退"）从未接线，删死标志
    // 保诚实（#55）；空场景每帧 ~66µs 托管往返登记 M7a 宿主抽象再收。
    bool batchPulled_ = false;              // 注册表惰性拉取标记（M3-7：装配可早于 World）
    bool warnedNoCountFn_ = false;          // 批量系统缺 countFn 告警只响一次（M13）

    // 帧缓冲（复用；块 stride 恒 64，末块 Length<64）。
    // 必须 vector + 每帧构造前 reserve 足量：C# 侧对 Blocks/Comps/Entities 做线性
    // 指针步进（fr->Blocks + b、Comps + slot*stride）——硬性要求连续；vector 容量
    // 足够时既连续又不搬移。曾用 deque 只看了"不搬移"，但 deque 分块不连续，
    // ≥170 块（24B 元素跨 4KB chunk）后 C# 步进踩出块外 = 野指针——M3-7 实测
    // 10k 弹过/15k+ 崩（AV in ForEach）的根因。
    std::vector<ecs::Entity> entBuf_;
    std::vector<void*> ptrBuf_;
    std::vector<BatchBlock> blockBuf_;
    std::vector<BatchSystemFrame> frameBuf_; // 帧只指向上面三者，本体可 vector
};

} // namespace lemon::scripting
