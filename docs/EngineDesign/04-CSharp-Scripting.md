# Lemon 引擎设计 — 04 C# 脚本层

> 目标：C# 写玩法像 Unity 一样顺手，同时引擎内核保持 C++ 性能。
> **基调（ADR-009）：API 表面像 Unity/Prowl2D，底层实现永远性能优先（C++ 内核、批量边界、热路径零托管分配）。**
> 方案：CoreCLR 经 hostfxr 宿主进引擎进程（**直接移植 Luma `Scripting/CoreCLRHost.h/.cpp` + `Luma.SDK` 的 ScriptLoadContext，MIT**），混合模型三档 API，边界只有"批量 API + 事件队列"两条通道。C# 门面与 Unity **命名级对齐**（GameObject 正名 / LemonBehaviour / Unity 生命周期，ADR-009）。

---

## 1. 宿主架构（CoreCLR Hosting）

```mermaid
flowchart LR
    subgraph Cpp["C++ 引擎进程"]
        Host[CoreCLRHost<br/>nethost→hostfxr→runtime]
        FT[GCHandle 函数指针表<br/>Create/Start/Update/SetProp/Invoke/Destroy]
        BQ[批量 API 导出(C ABI)]
        EQ[事件队列导出]
    end
    subgraph Cs["托管侧（.NET 10）"]
        Sdk[Lemon.SDK<br/>GameObject/Scene/Input/Asset 门面]
        ALC[ScriptLoadContext<br/>可卸载域 + 影子复制]
        Usr[用户程序集<br/>Game.Script.dll]
    end
    Host -->|loadbyte[]| ALC --> Usr
    FT <--> Usr
    Sdk -->|P/Invoke| BQ & EQ
```

启动流程（hostfxr 标准路径，Luma CoreCLRHost 同款）：

1. `nethost` 定位 `hostfxr`（Windows `LoadLibrary` / POSIX `dlopen` 双路径）；
2. `hostfxr_initialize_for_runtime_config`（SDK 的 `runtimeconfig.json`）→ 取 `get_runtime_delegate` 加载 `hostpolicy`；
3. `load_assembly_and_get_function_pointer` 拿到托管入口（`Lemon.SDK.Bootstrap`）；
4. Bootstrap 反向把 C# 侧函数表注册回 C++（GCHandle 固定委托），C++ 从此经函数表调用托管对象，**无 COM/无反射热路径**。

关键配置：ServerGC=false（工作站 GC，低延迟并发模式）+ `System.GC.RetainVM` 调优；SDK 目标 `net10.0`，随引擎分发确切版本的运行时（不做系统依赖）。

## 2. 混合模型三档 API（核心设计）

| 档 | 形态 | 适用 | 性能 |
|---|---|---|---|
| **① 脚本组件** | C# 类（`LemonBehaviour`）挂实体，Unity 命名生命周期（ADR-009） | 玩家、Boss、门、剧情触发器等"少量而复杂"的逻辑 | 中（每脚本实例每帧一次托管调用，量 ≤ 数百） |
| **② 批量系统** | C# `IForEachSystem`，C++ 遍历、按块回调 | "中量实体 + 自定义逻辑"（特殊弹幕、自定义怪 AI 变体） | 高（每块一次调用，块 ≥ 64 实体） |
| **③ 原生系统** | C++ 系统 + 数据组件，C# 只**配置/订阅事件** | 万级怪海/弹幕/粒子的热路径 | 峰值（零跨语言） |

**心智模型**："像 Unity 一样挂脚本起步；哪里慢，就把哪里降档为批量系统或原生配置。"三档共享同一组件数据（C# 经 slice 读写 C++ 组件），迁移是搬代码不是改架构。

### 2.1 脚本组件（档①）——LemonBehaviour，Unity 命名级对齐（ADR-009）

```csharp
public abstract class LemonBehaviour        // ≈ Unity / Prowl2D 的 MonoBehaviour
{
    public GameObject gameObject { get; }   // 挂载宿主（Entity 句柄的门面正名）
    public Transform transform { get; }     // 变换视图（见 §3）

    // 生命周期：Unity 原名（语义差异见 §3.2 对齐清单）
    protected virtual void Awake()      {}  // 池取用后重置（≙ Unity Awake + Prowl2D OnAddedToScene）
    protected virtual void OnEnable()   {}
    protected virtual void Start()      {}  // 所有 Awake 之后统一跑（查找依赖安全）
    protected virtual void Update()     {}  // 每逻辑帧 60Hz 固定步长（≙ Unity FixedUpdate 语义，§3.2）
    protected virtual void LateUpdate() {}  // 同一 tick 末尾（相机跟随等脚本间收尾）
    protected virtual void OnDisable()  {}
    protected virtual void OnDestroy()  {}
    // 触发器与事件（来自事件队列，批量派发）
    protected virtual void OnTriggerEnter(GameObject other) {}
    protected virtual void OnTriggerExit(GameObject other)  {}
    protected internal virtual void OnGameEvent(in GameEvent e) {}
}
```

- C++ 侧每个含脚本的实体挂一个 `ScriptBox {int32_t typeId; GCHandle token;}` 组件；`ScriptRegistry` 维护 typeId → C# 工厂。**ScriptBox 不入 ComponentRegistry**（M3 落地决策：桥运行时态入注册表会进 StateHash/序列化，破坏回放与 .scene 语义——作为普通组件挂 Scene 层）。
  > **M4.4 落地（脚本序列化格式定稿）**：ScriptBox 扩为 `{typeId, flags, scriptGuid,
  > className[24]}`（Scripting/ScriptBox.h，从 ScriptHost.h 拆出轻量包含）；`.scene`
  > 实体附加 `"script": {"guid": <u64>, "class": "<TypeName>"}` 成员——**typeId 注册序
  > 不持久**（代码增删即漂移），className 是持久键，装载后由宿主按名解析（编辑器
  > `lemon_behaviours_list` 导出类型名表；`--script` 装配，EnterPlay 统一 Attach）。
  > scriptGuid 供资产侧追踪/热重载目标（0 = 未关联 .cs 资产，仅类名装配）。
  >
  > **M6a 批⓪ 落地（多脚本）**：ScriptBox 扩为内嵌定长槽数组 `ScriptBox{uint32 notified
  > （实体级销毁通知位）; uint8 count; ScriptSlot slots[8];}`，槽 = 旧单槽同构
  > `{typeId, flags, scriptGuid, className[24]}`（40B/槽，disabled 位槽级、销毁通知
  > 位实体级——恰好一次语义 F-08.2 不变）。`.scene` schemaVersion 1→2：实体附加复数
  > `"scripts": [{"guid", "class"}, ...]`；读侧双读（复数优先/旧单数兼容，旧 prefab
  > 不走迁移链靠双读隐式升级）；`.scene` Load 走迁移链 v1→v2（03 §13 首例）。
  > **同实体同类型唯一**（批⓪ 决策 4：入口禁止、格式宽容——加载遇同名重复保序留
  > 首见 + 告警；每实例参数落地时再评估放开）。
  >
  > **M8.5 批⓪ 协议定形（2026-10-18，[ADR-020](../ADR/ADR-020-Script-Field-Metadata-Protocol.md)）**：
  > `scripts[]` 条目增量可选 `"fields": {<字段名>: <值>, ...}`——C# 脚本字段的持久化
  > 形态（schemaVersion 维持 2，旧档无键 = 全默认零漂移）。协议 = 三层数据模型：
  > 声明（`[ShowInInspector]` opt-in + `[Range]/[Tooltip]/[Asset]` 特性族，仅 public
  > 实例字段，类型族封闭 10 kind）/ 元数据（注册期反射 → manifest JSON 一次性拉取，
  > C++ 按 className 缓存）/ 值（**编辑态 = C++ 影子值袋**（编辑态本无 C# 实例——
  > 袋为序列化事实源，JSON 原文持有 + 惰性解析）；Play 态 = 活体实例经
  > field_get/set 桥）。装载 = `lemon_scripts_attach_ex`（**Awake 前落值**，Unity
  > 语义；空 fields 与旧槽逐位等价 = 金回放零重录机械证）；热重载保值 = StateBag
  > 保留键前缀自动捕获（白名单 kind + AssetRef struct）。**通道 = UCO 导出族 +4**
  > （manifest/attach_ex/field_get/field_set——`lemon_behaviours_list` 同款先例；
  > vtable 槽位维持 60 不变，ADR-018 余量不减。批① 实现期勘误见 ADR-020 追记）。
  > 资产引用字段 = `Lemon.AssetRef{Guid,Kind}` +
  > 选择器 + SDK GUID 重载（③，手填 `GuidLow32` 收口）。**D1–D8 已追认**（用户
  > 2026-10-18 开工令 + D3/D5 复核按原案）。
- **调度（SceneDispatcher 位掩码方案，Prowl2D 已验证，ADR-009）**：
  - 注册期反射**一次**算出每类型 override 集 → 位掩码（Awake/Update/… 各占一位）；**未 override 的生命周期零成本**（整类实例直接跳过）；
  - dense 数组：活动 ScriptBox 按 typeId 分桶连续存放（挂载即池），同类型委托连续调用（icache 友好）；增删只入队，**每帧至多一次重排**；
  - `[ExecutionOrder]`（Prowl2D/Unity 同名特性）映射为管线内排序标签（同类型实例间排序用）；
  - **一帧固定序（M3 落地，ADR-010 D1）：Start/Update（档①）→ 档② 批量 → LateUpdate**——域线程单线程执行，序即确定性；每帧一次往返实测 ~66µs（macOS，05 §预算内）；
  - spike-03 的 `MethodInfo.Invoke`（0.057µs/call，最差情况基线）在 M3 换为按位掩码缓存的强类型委托直调。

### 2.2 批量系统（档②）

```csharp
public interface IForEachSystem
{
    Query Query { get; }                        // 声明读/写组件集
    void ForEach(ref readonly Chunk chunk);     // C++ 一次遍历，按块回调；chunk 提供组件 span
}
// 用户示例：自定义"环绕玩家的回旋镖"
public sealed class BoomerangSystem : IForEachSystem
{
    public Query Query => Query.With<Projectile, Transform2D>().Write<Transform2D>();
    public void ForEach(ref readonly Chunk c)
    {
        var pos = c.Span<Transform2D>();  var pr = c.Span<Projectile>();
        for (int i = 0; i < c.Length; i++)     // 块内纯托管循环，无逐次 P/Invoke
            pos[i].pos = Orbit(playerPos, pr[i].angle);
    }
}
```

- 执行点 = 系统管线 #14（`CSharpBatchSystem`），Query 在注册时翻译为 EnTT 视图条件。
- **组件数 1–8**（2026-11-27 容量批把 SDK 从 3 扩到 8；C++ 批量层原已支持 8）。
  热路径应把同一实体的读写合并到一遍（如 Transform+Velocity+Animator+SpriteRenderer
  单遍驱动），避免一个系统一遍 O(n) 的多次 gather/遍历。
- 预算护栏：单系统超 1.5 ms 连续 30 帧在 Console 警告并建议降档③。

### 2.3 原生系统（档③）

用户不改 C++：把行为表达为**数据**（Behavior 组件配置 + Team 表 + 导演波次表），仅订阅事件：

```csharp
Director.OnWaveStart += w => Hud.ShowBanner(w.Name);
Events.Subscribe<EntityHit>(e => { if (e.Target == player) Cam.Shake(0.2f); });
```

## 3. Lemon.SDK 门面（C# API 草案，Unity 命名级对齐 ADR-009）

```csharp
namespace Lemon;
public static class Engine   { public static Version Version; public static void Quit(); }
public static class Time     { public static float Delta { get; }  // 当前逻辑步 dt（固定 1/60）
                               public static float Scale { get; set; } }  // ≈ timeScale
public static class Input    { public static bool Down(Key k); public static Vec2 Axis(string name);
                               public static bool Pressed(ActionId a); }        // 虚拟轴/动作映射
public static class Audio    { public static SoundHandle Play(string asset, in AudioOpts o); }
public static class Assets   { public static AssetRef<T> Load<T>(Guid id) where T : class, IAsset; }
public static class Scene    { public static void Load(string name);
                               public static GameObject Instantiate(string prefab, in Vec2 pos);  // ≈ Unity Instantiate（内部走池）
                               public static GameObject FindWithTag(string tag);
                               public static int FindGameObjectsWithTag(string tag, Span<GameObject> out_); } // 零分配重载
public static class Events   { public static void Subscribe<T>(Action<T> h) where T : struct, IGameEvent; }
public static class Profiler { public static void Begin(string zone); public static void End(); } // Tracy 联动

public interface IComponent {}               // 数据组件（struct）与 LemonBehaviour 的共同标记（双路由用）

public readonly struct GameObject : IEquatable<GameObject>   // 门面正名（ADR-009）；底层即 EntityHandle(uint64) 的别名
{
    public bool Alive { get; }
    public Transform transform { get; }              // 读写经 Hierarchy/Transform2D 合成（03 §2）
    public string Tag { get; set; }  public int Layer { get; set; }
    public bool CompareTag(string tag);
    public void SetParent(GameObject parent, bool worldPositionStays = true);
    public int childCount { get; }   public GameObject GetChild(int i);

    // 双路由（ADR-009；M6a 批⓪ 已落地）：数据组件与脚本组件同一个 API 面。C# 不允许
    // 仅按泛型约束重载 → 门面统一 where T : notnull，运行时按 typeof(T) 是否
    // LemonBehaviour 分路（值组件经 ComponentTable.Type→id 反查 + 开放泛型策略类
    // 反射绑定一次的强类型读——零装箱；低频 API，热路径仍推 TryGetComponent/Chunk）
    public void AddComponent<T>() where T : notnull;    // T:IComponent struct → op2 命令；T:LemonBehaviour → op4（幂等 get-or-add）
    public bool TryGetComponent<T>(out T c) where T : unmanaged;   // 值组件快路径（无装箱）
    public T? GetComponent<T>() where T : notnull;      // T:LemonBehaviour → 实例引用（未挂 = null）；值组件 → 拷贝（缺 = throw）
    public bool RemoveComponent<T>() where T : notnull; // T:IComponent → op3；T:LemonBehaviour → op5（单实例 OnDestroy + 退订）
    // public T GetComponentInChildren<T>() —— 仍缓：无消费者，不扩面（批⓪ 决策）
    // 警告文化：文档标注"GetComponent 系列是语法糖，逐帧调用违反性能文化（与 Unity 官方'缓存 GetComponent'建议同理），
    // 热路径请用 Chunk span（§2.2）"
}

public readonly struct Transform               // 视图结构：逐属性访问是语法糖，热路径用 Chunk span
{
    public Vec2 position { get; set; }         // 世界坐标（写 = 自动换算本地）
    public Vec2 localPosition { get; set; }
    public float rotation { get; set; }        // 弧度；rotationDeg 提供度数版（Unity 心智）
    public Vec2 localScale { get; set; }
    public Transform parent { get; }
}
```

> **事件订阅掩码（2026-11-27 容量批）**：C# `Events` 维护订阅类型掩码，Entry 导出
> `lemon_events_mask`；`ScriptHost::DispatchEvents` 对「批内没有任何已订阅类型」的事件
> 整批跳过 C# 派发。50k 场景实测：72,874 个无订阅 `AnimFinished` 的派发 8ms → 0；
> 旧 Entry 缺导出 = 全派发回退；**vtable 不变**（走 Entry 函数指针，不占原生表槽）。
> 订阅表仍逐事件生效（Hit/Death 等有订阅的类型照常派发）。

> **多脚本/实体（M6a 批⓪ 已落地，2026-09-24；原 M5 条目 2026-09-22 登记）**：每实体
> `ScriptBox` 内嵌 8 槽 `ScriptSlot` 数组（同类型唯一——见 §3.2 不对齐清单）；`.scene`
> schema v2 `scripts: []`（旧单数读侧兼容）；Inspector Script 段列表化（逐槽 combo/
> 移除）；SDK 门面 `AddComponent<LemonBehaviour>` 双路由已通（op4 幂等 get-or-add）。
> 调度侧零改动（dense 按 typeId 分桶本按活动实例遍历）。跨类型 Update 执行序 =
> **注册序**（`GameMain.Configure` 内 `Register<T>` 顺序；`[ExecutionOrder]` 桶间
> 排序，同 Order 按注册序），槽序只影响 Inspector 展示与序列化键序。

> **SceneManager 门面（M7c 批⑦ 已落地 2026-10-08；[ADR-017](../ADR/ADR-017-Scene-Management-And-LoadScene.md) C# API 面）**：
> `Lemon.SceneManager`（flat 命名，D8）+ `Scene` readonly struct + `LoadSceneMode` 枚举
> + `LemonBehaviour.DontDestroyOnLoad(GameObject)` 静态（D7）。`LoadScene(nameOrPath)`
> 寻址 = 项目相对路径 > 唯一文件名 stem > 红字响亮失败（D4，无 build index 清单）；
> 当帧照常跑完、下一帧 Essential 换场（Unity 下帧装载语义）。三事件
> `sceneUnloaded → sceneLoaded → activeSceneChanged` 换场帧内同步直推（D3——
> `IScriptBackend::SceneEventNotify`，非帧末 #16 队列），**sceneLoaded 先于新场脚本
> 同帧 Start/Update**（协议⑤ 时序契约，script-tests TestSceneSdk 断言面）。DDOL =
> 根位式（D1 批⑦ 修订）：位只落根、清场判据祖先链——后挂子实体随根幸存、移出随新
> 归属清场（Unity 全对齐）。v1 口径：Single 唯一装载（Additive = 红字，D2 预留）；
> `sceneCount` = isLoaded 档案数（DDOL 不建模伪场景——Unity 差异）；`SetActiveScene`
> 仅当前 active 合法。桥面 = vtable 尾加 7 槽（49→56，全部
> 低频；LoadScene 为首个结构性通道——回放保障 = C# 确定性执行 + 哈希流捕获，op 不
> 显式入流，b6 查② 口径）。已知敞口：UI 点击触发的换场不可回放（鼠标位不入
> InputState，既有敞口；批⑨ svr-test 迁移时处理）。

> **LoadSceneAsync（M7c 批⑧ 已落地 2026-10-08；ADR-017 D3"一条管线两个门面"的
> async 面）**：`SceneManager.LoadSceneAsync(nameOrPath, mode = Single)` →
> `AsyncSceneLoad`（readonly struct 句柄，Unity AsyncOperation 同构）。分帧状态机
> = Parse → Build（**建进暂存 registry**——主世界逐位不动、旧场照常 tick）→
> Assets（占位 + DOM 分帧回收）→ Gate → 激活（**单个 Essential 窗口原子执行**：
> 清场原码 + 集成 + 事件，句柄与同步路径逐位一致）。**进度契约**：progress
> 0..1、门关（`allowSceneActivation=false`）封顶 0.9（Unity 同款）、激活跳 1.0、
> `completed` 恰一次（晚于 sceneLoaded/activeSceneChanged；订阅已终态 op = 立即
> 同步触发）。**响亮规则（回放契约）**：progress 是纯呈现量（分帧预算依赖、跨
> 机器不确定）——玩法分支**只许挂 sceneLoaded/isDone/completed，禁挂 progress
> 分支**；激活帧 = 回放流记录的确定性事件（同步路径在记录帧执行 = 逐位一致，
> SceneTests 孪生用例机械证明）。`await op`（自定义 awaiter）= 域线程同步续跑：
> 恢复点 = 激活 Essential 收口处（**先于当帧 Time.Advance/Update**——比 Unity
> SynchronizationContext 更紧的时序）。v1 口径：单在途（新请求 WARN 取代——被
> 取代 op 已取消、completed 不推）；失败契约 = 请求期拒（无效 op）/ Parse 段失败
> （世界逐位不动 + 终态 + kind3(newHandle=0)）/ 集成段极端失败（与同步路径同族
> 敞口）。completed 桥 = `SceneEventKind::AsyncCompleted`（kind3，oldHandle=opId）
> + vtable 尾加 3 槽（56→59：request/setActivation/query）。加载屏样例 =
> vs-survivor 模板 `Game/LoadingScreen.cs` + `Assets/UI/loading.rml`（code-mounted
> origin=CSharp 跨场幸存 + DDOL 驱动 + 引擎段×0.8/游戏自报段×0.2 权重混合 +
> holdGate 门控形态）。

> **Lighting 门面（M8 批③ 已落地 2026-10-11；[ADR-019](../ADR/ADR-019-Light2D-Lightmap-Component.md) M4 纯 C# sugar）**：
> `Lemon.Lighting`（flat static，Tween/Fx 同款）——**零 vtable 新槽、零引擎改动**：
> 全部走既有通道（Native.Read/Write 即时整写 + op2/op3 结构命令 + Native.TweenTo
> （Native.TweenTo）。API 面：`SetGlobalAmbient`（整写 Type=Global+Flags 启用+全
> 字段显式——镜像默认值坑三连的正面解法；组件缺失走 op2 暂存返回 false，**两拍
> 时序**：下一 tick 再调即落值）、`Enable/Disable/Toggle/IsEnabled`（返回**操作后
> 启用态**，幂等查询语义非成功布尔）、`SetColor/SetIntensity/SetRange`（读改写
> 整写）、`DayNight`（= `Tween.To<Light2D>("color"|"intensity")` 双补间，返回
> intensity 句柄；字段入 StateHash ⇒ 昼夜可回放）、`BlobShadow.Set/SetOpacity`
> （opacity=0 = 关，渲染侧提取滤除口径）、`Rgba` 色值打包助手 + `Kind/Blend`
> 枚举。定位灯实体 = 调用方职责（序列化引用/Query 扫描——SDK 无按组件反查 API，
> v1 不加，anchor 同款触发式纪律）。script-tests TestLightSdk 帧链实证（号段
> 1900..1919：op2 两拍/整写落地/开关翻转/昼夜双补间逐拍与终值）。

> **2026-11-27 修订（[ADR-027 D9](../ADR/ADR-027-Tilemap-Layers.md)，[批③](../Plans/M12/2026-11-28-b3-multilayer-data.md) 2026-11-28 已落地）**：`Lemon.Tilemap` 随多层瓦片扩展——`TryGetInfo` 增 `layerCount` 出参、`GetTile` 增 `layerId` 参数（两参重载保留 = 数组首层）、新增 `LayerId(name)`；native vtable 61 → 62（拆表线 72）。`IsWalkable` 签名与语义不变（多碰撞层合并）。另 `SpriteRenderer.YSort` 属性已实施（[ADR-026 D3](../ADR/ADR-026-Sprite-Sort-Exact-Order.md)，M12 批② 2026-11-28：读写 flags bit3，不进布局表；struct 属性取副本后须 `SetComponent` 写回）。

> **2026-12-02 修订（[ADR-029 D3/D10/D11](../ADR/ADR-029-Dual-Grid-Terrain-Layers-And-Sheet-Tilesets.md)，[M14 批②](../Plans/M14/2026-12-01-b2-terrain-blocking-layers.md) 已落地）**：`Lemon.Tilemap` 增两槽，native vtable **62 → 64**（拆表线 72，余 8）——`GetTerrain(x, y[, layerId])`（地形 id ≥ 1；0 = 未设置 / 无图 / 未解析 / 越界 / 非地形层；`layerId ≤ 0` = 首个地形层）与 `SetBlocked(ReadOnlySpan<int> cells, bool)` / `SetBlocked(x, y, bool)` / `SetBlockedRect(x, y, w, h, bool)`（运行时阻挡成批写 `kBlockRuntime` 来源位：同步落地——写后同帧 `IsWalkable` 即见新值；返回 walkable 真变格数；越界 / 溢出守卫；手绘 / prefab / 地形位不受影响）。**运行时写地形 / 瓦片仍不做**（ADR-029 Non-goals）。本批起槽数有机器钉：`ScriptHost.h` `static_assert` + `NativeApi.cs::HandshakeSelfTest` 同尺寸检查，加槽漏改一侧即红。

### 3.1 协程替代：async/await + C++ 定时器（ADR-009 基调——表面像 Unity，机器走 C++）

- Unity `StartCoroutine/WaitForSeconds` → C# `async/await` + **Lemon 主线程同步上下文**（Prowl2D `Tasks/MainThreadContext` 思想）：
  - `await LemonAwait.Delay(1.5f)` / `LemonAwait.NextFrame()` / `LemonAwait.WaitUntil(fn)`；
  - 底层是 **C++ 定时器队列**（03 §11 `TimerFire` 事件）经事件队列帧末回调续跑——托管侧只有状态机，无轮询、无每帧分配；
  - **限定低频胶水**（开场演出、对话时序、教学流程）；热路径禁用（异步状态机属托管分配，GC 纪律 §5 红字覆盖）。

### 3.2 对齐 / 不对齐清单（期望管理，写进 SDK 文档首页与智能提示）

**对齐（命名与形态一致）**：

- `GameObject` / `Transform`（position/rotation/scale/parent）/ `Tag/Layer/CompareTag` / `SetParent(worldPositionStays)` / `GetChild/childCount`；
- `AddComponent / GetComponent / TryGetComponent / GetComponentInChildren`（双路由）；
- 生命周期 `Awake/OnEnable/Start/Update/LateUpdate/OnDisable/OnDestroy/OnTriggerEnter/OnTriggerExit`；
- `Scene.Instantiate/Destroy`、`FindWithTag`、`Time.timeScale`、`SortingLayer/SortingOrder`（02 §3.1）；
- `Time.DeltaTime / Time.Elapsed / Time.FrameCount`（M5 清障① 已落地：固定步长 dt / 局累计秒 / 局帧号；域线程 TickBody 首行推进，档①②同帧同值，进 Play/换域归零）。`Time.Scale`（M5 批① 已落地：经 native 表 `get/setTimescale` 读写 `World::TimeScale`——C++ `Step` 内缩放 dt、clamp [0,8]，DeltaTime 拿到的即缩放值，=0 冻结暂停但 FrameCount 照推）。

**不对齐（语义差异，显式声明）**：

- **`Update` = 60Hz 固定步长**（≙ Unity FixedUpdate 语义）；**无 FixedUpdate、无变步长 Update**——渲染插值由引擎做（01 §2）；
- **无协程 / Invoke / SendMessage / BroadcastMessage** → `async/await`（§3.1）、`Events.Subscribe`、`OnGameEvent`；
- **Enter Play 不换域（与 Unity 默认相反），"局"边界由引擎显式清**：Play↔Edit 切换不重载程序集（热重载连续性），编辑器 EnterPlay 调 `lemon_play_reset` **硬清 behaviour 实例表 + `Events` 订阅/待发/计数 + 热重载待恢复包**（类型注册表保留；Time 同刻归零）。脚本侧含义：**构造器里的 `Events.Subscribe` 每局恰好一次**、实例字段每局全新——静态字段（`static`）仍跨局存活（刻意：换装/诊断计数用；勿存"局内"状态）。漏清的实测症状（批④后修）：同实体双实例双 tick、构造器订阅逐局累积（击杀掉落翻倍）。
- **无 ScriptableObject** → 资产即 JSON + `AssetRef<T>`（06）；
- **无刚体/关节物理回调** → 触发器与命中走查询层事件（03 §5/§6）；
- `GetComponent` 系列是语法糖（热路径用 Chunk span，§2.2）；
- **脚本结构变更当帧读旧、帧首生效**（M3 落地语义）：Create/Destroy/AddComponent/RemoveComponent 全走命令缓冲，在下一帧 Essential（DestroyCommit 同拍）应用——脚本当帧新建的实体下一帧可见，与两阶段销毁同语义（03 §2）；占位 id（高位标记）仅在本批命令内可解析。**帧边界推论（M6a 批⓪ 门面）**：`AddComponent<LemonBehaviour>` 同帧 `GetComponent` = null（命令未应用）；门面侧幂等 get-or-add 已含待决命令去重（重复调用不双挂）；
- **同实体同类型脚本唯一**（M6a 批⓪ 决策，与 Unity 相反）：同类型重复挂载在三个入口被拦——Inspector 同名置灰、`AddComponent<LemonBehaviour>` 幂等 get-or-add、`Behaviours.Attach` 红字断言（真泄漏响亮）；格式宽容（scripts[] 可存重复项，加载保序留首见 + 告警）。无每实例参数下重复表达力为零、StateBag 键 `(class, entity)` 会冲突——每实例字段（05 §5）落地时再评估放开；
- **`RemoveComponent<LemonBehaviour>` = 卸单槽单实例**（op5，M6a 批⓪）：OnDestroy + 实例级订阅退订 + 槽保序移除（区别于实体销毁时按实体清全量）；自卸（`RemoveComponent<自己的类型>`）合法，帧首生效（≈ Unity `Destroy(this)`）；
- **`Anim.CrossFade(fade)` 无姿态混合**（M6a 批①）：帧动画本质是换帧不是姿态——fade 语义 = 倒计时延迟切段（非 loop 当前段提前收尾立即切），不做双精灵 alpha 混合。`Anim.Play/Queue/Pause/Resume/IsPlaying/Queued` 为静态类方法（非 Unity `GetComponent<Animator>()` 实例面——Animator2D 是数据组件，切段 = 纯字段写零 C ABI）；Queue 是 Lemon 特有（受击段播完自动回行走的标准组合拳）；
- **终态语义在图侧不在脚本侧**（M8 批⑮a）：`.controller` 顶层 `terminal` 白名单声明终态后，any（全局中断）边在该状态不命中——"死亡中不受击/不被任何全局边打断"不必再写脚本 HP 门控（svr-test DuelBehaviour 已删门控实证；显式 from 复活边照常求值）。缺省空 = 旧行为；语义详见 ADR-013 D4 增补段；
- 脚本异常自动隔离禁用（§7），引擎永不崩。

### 3.3 Unity → Lemon 移植指南（一页）

1. `MonoBehaviour` → `LemonBehaviour`；2. `FixedUpdate` 代码并入 `Update`（同为固定步长）；3. `StartCoroutine/WaitForSeconds` → `async/await` + `LemonAwait.Delay`；4. `SendMessage/UnityEvent` → `Events.Subscribe<T>`；5. `Vector3` → `Vec2`（transform.position 直接同形）；6. Inspector 序列化字段 → 同为 public 字段（`[ShowInInspector]`，05 §5）；7. Prefab 概念一致（PrefabLink + override，03 §2）；8. `Physics2D.OverlapCircle/Raycast` → 查询层同款 API（03 §5）。

**预期**：典型脚本移植 ≈ 改基类名 + using + Vector3→Vec2。

- 全部 API 落在两条通道上：低频控制类（Scene/Assets/Instantiate）走句柄 + GUID；数据类（Get/Set/Chunk）走 blittable slice。
- **不自动生成整套绑定**（排除 XPremo 式全家桶）：SDK 手写（API 面小而稳，~150 个导出），后期用 Source Generator 只生成"组件 struct ↔ 注册表"的镜像（Inspector/序列化共用，见 05 §5）。
  **分期落地（ADR-010 D4）**：M3 已交付 headless 核心子集（Chunk / 组件 CRUD / 事件 drain+push / RNG / Time / Log / SceneOps / LemonBehaviour 生命周期 / 异常隔离，实测 1264 checks）；Input / Assets / Instantiate(prefab) / LemonAwait / Profiler 随 M4/M5 消费者落地；**Audio 已随 M6c 落地**（`Lemon.Audio` 门面 + AudioSource 镜像，见下方 native 函数表 M6c 条目）。
- **native 函数表**（`NativeApiVtable` ↔ `NativeApi.cs` 逐字节一致；表尾追加 = 旧宿主零扰动，SDK 侧判空）：
  M4.4 追加 4 项（GetInput/SpriteOfGuid/SpawnSprite/InstantiatePrefab）；**M5 批① 追加 3 项**——
  `get/setTimescale`（Time.Scale ↔ World）+ `rtUiSet`（Lemon.Ui.Set → World.RtUi 定长 8 槽，
  GameView Play 叠加画，M8 打包 HUD 复用）；**M5 批④ 追加 8 项**——存档 4 项
  （`saveSet/saveGetLen/saveGet/saveFlush` → World.Saves 内存 KV + 宿主 IO 钩子落盘）+
  HUD 完整版 4 项（`rtUiClear` 删行 / `rtUiSetEx` 着色版（ABGR）/ `uiCards` 三选一
  显隐 / `uiCardPick` 消费式选择回读）。SDK 新面：`Lemon.Save`（Set/Get/
  SetString/GetString/HasKey/Flush，06 §10 形状裁剪）、`Lemon.Ui` 扩
  （着色 Set/Clear/ShowCards/HideCards/CardPick）、`GameObject.From(EntityHandle)`
  （事件回读 src/dst 组件）、`InputButton.Confirm`（bit5 = R 键）。
  **批④后修④（2026-09-24）**：`Ui.ShowDialog(title, okLabel)`——单按钮对话框
  （卡片通道复用，B/C 留空即不渲染按钮；死亡复活/结算重开等确认型交互首选，
  点击或数字键 1 → `CardPick() == 0`）；同批修复 `CopyUtf8` 无条件回退吃 CJK
  结尾串末字的潜伏 bug（改为仅真截断时回退，孤立前导字节一并去）；**脚本实体
  死亡不被引擎自动销毁**（03 销毁两阶段注记）——复活类逻辑在脚本侧自理。
  **M6a 批① 追加 2 项**：`fxPopup`（飘字 → World.Fx 飘字池）+ `fxBar`（世界
  血条 → World.Fx 键控槽；06 §8 恒定原则——恒走 sprite 管线不进 UI 框架）。
  SDK 新面：`Lemon.Anim`（T3d 批①②追加：SetSet/SetController 绑定写 +
  SetParam/GetParam/Trigger 参数黑板——trigger 消费即清在引擎图评估内；事件侧
  GameEvent 尾加 AnimFrame/AnimFinished 两值（帧打点/段末，m.User=事件 id、
  m.UserArg=clipId）。基础面 Play/Queue/CrossFade/Pause/Resume/IsPlaying/Queued/
  ClipId——纯 Animator2D 字段读写，clipId = clip 资产 GUID 低 32 位客户端自算，
  换段语义见 03 §8.1）、`Lemon.Fx`（Text 飘字/数字 + Bar 世界血条——呈现层专用
  不入 StateHash，池化上限飘字 256/血条 128 最老者淘汰）。
  **A 档补间（2026-09-28 用户插入项）追加 4 项**——`tweenTo`（建补间 → 单调
  句柄；0 = 失败：实体亡/组件缺/字段名未命中/类型白名单外，warn-once）/
  `tweenKill`（同实体同字段，field 空 = 该组件全部）/`tweenKillEntity`/
  `tweenAlive`（低频轮询）→ World.Tweens，TweenSystem 推进（语义见 03 §8.3：
  **存活补间拥有字段**——同帧脚本写被覆写、同字段新建顶替、Kill/完成后归还）。
  SDK 新面：`Lemon.Tween`（通用 `To<T>(g, 字段名, float/Vec2/uint, dur, ease,
  mode)` + Position/Scale(+uniform)/Rotation/Color/Alpha 糖 + Alive/Kill/KillAll；
  字段名 = Inspector/序列化同名，白名单 Float/Vec2/UInt32 颜色）；事件侧
  GameEvent 尾加 `TweenFinished`（Once 完成恰一次，userArg = 句柄）。
  **M6a 批②（内容生产批）追加**——T2 配置表 3 项（`tableRows/tableCols/
  tableCell` → World.Tables 全字符串格网格；ADR-012 D1）；T3c 动画集 1 项
  （`clipByName`：集内按名 → clipId）；T3d 状态机 1 项（`animParamSlot`：
  controller 参数名 → 槽位）；T4 数值曲线 2 项（`get/setXpCurveK` → World 单参，
  ADR-012 D3，SDK `Lemon.Balance.XpCurveK`）；**T5 存档分档 3 项**——
  `saveSetEx/saveGetLenEx/saveGetEx`（尾参 `uint8 ch` → `World::Saves(ch)` 三
  通道；越界 ch 红字 + 落 slot；旧宿主判空回落单档四指针）。
  SDK 新面：`Lemon.Table`（Rows/Cols/Str/Has/Int/Float，guidHex 16 位 → 低 32
  查表，Int/Float Invariant 容错 warn-once/格）、`Lemon.Anim` 按名重载
  （`Play(g, "attack1")` 集内解析）、**`Lemon.Save` 扩参**（Set/Get/HasKey/
  SetString/GetString 加可选 `Chan chan = Chan.Slot`（enum Slot/Settings/Meta
  ↔ 06 §10 三档三文件；Flush 全档；键约定见 06 §10 修订注——settings 版本化
  KV、meta 收集条目 `col.<id>.*`））。
  **M6c 音频批追加 10 项（36→46 槽，ADR-015）**——竖切批⓪.5 4 项（`audioPlay/
  audioPlayAt/audioStop/audioStopAll`：GUID 播放直连，**批② 已语义原位升级为
  命令表 staging**——`Lemon.Audio.Play/PlayAt` 走 `g_world->Audio()` 当帧
  staging、AudioSystem #20 统一提交，AudioHooks 退役归 `World::SetAudioBackend
  (engine, resolver, ctx)`）；批② 尾加 6 项（`audioBgm` BGM 单槽换曲（D4 交叉
  淡出）/ `audioBgmStop`（淡出停，0 = 硬切）/ `audioSetGroupVolume`（D3 三组）/
  `audioMasterVol` + `audioMasterVolGet`（D6 对称，get 引擎态直读）/
  `audioSetPaused`（D5 显式暂停——引擎不自动映射 TimeScale；ADR M4 口径：
  循环/BGM 挂起、Ui 组免疫））。SDK 新面：`Lemon.Audio` 门面（Play/PlayOneShot/
  PlayAt/PlayBgm/StopBgm/Stop/SetGroupVolume/MasterVolume/Paused/StopAll +
  `AudioGroup` enum Bgm/Sfx/Ui）+ `AudioSource` 组件 C# 镜像（id 31，24B 冻结
  ——镜像默认值坑：Flags C# default=0 而 C++ PlayOnStart、Group C# default=
  0(Bgm) 而 C++ 1(Sfx)，整写须显式设全字段）。逻辑 voiceId 单调不回收（Tween
  句柄同款；0 = 未装载/坏 GUID/旧宿主——池满/节流为提交期引擎拒绝，非零句柄
  即刻失效）。
  **字符串跨界一律 UTF-8**（SDK `CopyUtf8`：ASCII 快路径零分配 + 多字节不切断——
  批④ 前逐 char 截字节只对 ASCII 正确，中文 HUD 会乱码）。
  **M7 场景批追加 10 项（46→56→59 槽）**——批⑦ 7 项（SceneManager/Scene/
  LoadSceneMode/DontDestroyOnLoad 族，明细见 §… 场景桥段）+ 批⑧ 3 项
  （`sceneAsyncRequest/setActivation/query` 分帧异步装载状态机）。
  **M8 批⑬a 尾加 1 项（59→60，review F38 补记）**——`animEventIdByName`：
  帧事件注册表按名 → id（表 = `Assets/Tables/anim-events.tab`，ADR-013 ⑬；
  低频桥药方：表尾追加、旧宿主判空降级 -1、热路径零新通道——AnimFrame 队列
  照旧 u16 逐位比，名字不入模拟态 = 金回放零重录）。
  SDK 新面（批⑬/⑮b/c）：**`Lemon.AnimEvents` 门面**（`Define(name)` 启动声明
  （Configure 内，红字对账）+ 订阅期 `TryIdOf` 一次解析——未命中启动红字挂空、
  命中即缓存不重试（写入仅经域线程栅栏窗口，F16 口径））；**`Anim.OnFrame/
  IsFinished`**——OnFrame = 命名帧事件订阅（静态版 `Anim.OnFrame(g, name, cb)`
  与行为体实例版 `OnFrame(name, cb)` 双路径，实体限定 = `m.Src` 比对，构造器内
  调用 = Id 0 红字挂空（F36 守卫）；载荷版回调收 `GameEventMsg`（P0 = 帧号 /
  P1 = .clip `val` 打点数值，⑬c））；IsFinished = `Animator2D.ended` 读（Once
  段末判定，与 IsPlaying 互斥面组合完整）。

## 4. 事件队列桥（C++ → C# 批量派发）

- 帧末一次 `lemon_events_drain(ptr, capacity)`：C# 侧 `NativeQueue<EventPacket>` 拷走整段（`unsafe` 固定指针 memcpy），随后托管内分发到 `Events.Subscribe<T>` 与脚本组件 `OnGameEvent`。
- 数量护栏：单帧事件 > 50k（压测 A 死亡潮）时分批派发并跳过无订阅者类型（订阅表预筛）。
- **事件回调与 Update 同 native 窗口（M5 批②）**：`#16 ScriptEventDispatch` 派发期间 `g_world/g_scene` 照常置位——订阅方在回调内可调 `Ui.Set/Time.Scale/Instantiate`（此前窗口只盖 `TickBatch`，回调内 native 调用会静默空转）。落地样例：`TestScript.WaveBannerBehaviour`（`Events.Subscribe(GameEvent.WaveStart)` → `Ui.Set` 波次横幅，payload 约定见 03 §8/§11）。

## 5. 边界成本预算与 GC 纪律

| 操作 | 预算 | 措施 |
|---|---|---|
| 单次 P/Invoke（blittable 参数） | ~20–40 ns | 批量 API 把每帧调用次数压到两位数 |
| Chunk 回调（块 ≥ 64 实体） | 摊薄 < 1 ns/实体 | 块内托管循环零跨界 |
| 事件派发（万条） | ≤ 0.8 ms | 预筛 + struct 事件（无委托分配，订阅走静态表） |
| 脚本组件 Update（500 实例） | ≤ 0.5 ms | 位掩码跳过未 override；同类型委托连续调用；参数 struct 传 |

GC 纪律（引擎侧强制 + 面板验证）：

1. 脚本组件与批量系统内**禁 `new`（class）**——SDK 提供 `PooledList<T>`/`TempList<T>`（帧清空）；
2. 事件与组件访问全 struct 化（`readonly struct`/`in` 参数）；
3. F3 面板显示每帧托管分配字节数（GC 分配 API 采样），> 0 热路径直接红字；
4. Gen2 无增长纳入压测 A 验收（00 文档红线）。

## 6. 热重载（编辑器内改 C#，2 秒生效）

> **已由 [ADR-010](../ADR/ADR-010-M3-Scope-Thread-RNG.md) 修订（2026-09-19）**：完整热重载
> （本节全部内容）推迟至 **M4 编辑器**落地——热重载的真实消费者是编辑器 Play 循环，M3
> headless 无从验收。M3 实现 DomainManager 的 Load/Unload 命令并跑「装载→运行→卸载→
> WeakReference 确认回收」自检（§2 线程模型同样按 ADR-010 定稿：域线程统一执行）。

方案（Luma ScriptLoadContext 同款，补强状态迁移）：

1. 文件监视（资产库 FileWatcher）发现 `.cs` 变更 → 调 `dotnet watch build`（M4 前用外置 dotnet CLI；后期内嵌 Roslyn `CSharpCompilation`，Prowl `RoslynScriptBackend` 作参考实现）；
2. 新程序集经 `ScriptLoadContext`（Collectible ALB + 影子复制 DLL）加载；
3. **状态迁移协议**：旧脚本实例逐个调 `OnHotReloadOut(ref StateBag)`（用户把可保留状态写进 bag）→ 换类型注册 → `OnHotReloadIn(in StateBag)` 重建；无法迁移的状态默认丢弃并 Console 提示；
4. 旧 ALB `Unload()` + 强制 GC ×2 + 断言释放（泄漏检测：ALB 卸载失败红字，防"热重载十次后崩"）；
5. 编辑器 Play 中热重载可用（改完立刻看到效果，迭代核心体验）。

时间预算：编译 + 换装 ≤ 2 s（中型项目），超时提示走整域重建。

> **M4.5 落地注记（2026-09-20）**：本节按 ADR-010 A 线（整域重建）交付，实测
> 编译+换装+重装配 **1.22–1.24s**（Play/Edit 双态各一例，含外置 dotnet build 增量
> 编译）；旧 ALC 每次未回收计一次泄漏（红字告警 + Profiler 常驻计数，B 线探针转绿
> 后自然归零）。**StateBag 字段粒度白名单**（实现 = `Lemon.SDK/StateBag.cs`）：
> 可迁移 = 基元值类型 / `Lemon.Vec2`/`Color`/`AssetRef`（SDK 常驻 ALC 身份，装箱值
> 不携带旧域类型）；**枚举不在白名单**（M8.5 评审批⑪ 剔除——装箱 enum 类型来自
> 旧域 ⇒ pin 旧 ALC 且新域类型不匹配）：用户面走 `Set<TEnum>` 重载（内部转 long，
> 读侧 `TryGet<long>`），自动保值批⑤ 走 `SetRaw`（值已转 long）。不可迁移 =
> 用户自定义 struct（类型定义在旧域，装箱即 pin）与一切托管对象引用。`TryGet`
> 类型不匹配/缺失 = 丢弃（false），不抛异常不阻断换装。时机：
> `OnHotReloadOut` = 卸载前最后一次调用（旧域）；`OnHotReloadIn` = 新实例
> Awake/OnEnable 之后、首次 Start/Update 之前。触发链：Game/ 源码 FileWatcher
> （500ms 轮询 + 0.4s 防抖 + obj/bin 排除，防 build 自写自触发）→ dotnet build →
> `lemon_dm_reload` → 编辑器按 className 重装配（Play 世界原位换实例 + StateBag
> 恢复；Edit 世界刷新 typeId）。换装与上次帧间 pending 的 SceneOps 命令会被
> Reset 清弃（可接受：换装瞬间的排队结构命令丢失，不坏档）。

## 7. 调试与错误报告

- **断点调试**：CoreCLR 原生能力——编辑器以 debug 模式启动脚本域，Rider/VS 附加进程即可断点（Luma README 实证同路径）；SDK PDB 随引擎分发。
- **异常隔离**：每个脚本组件/批量系统的托管调用包 `try/catch`：首次异常 → 红字 Console + 该组件本帧跳过；同组件连续 60 帧异常 → 自动禁用（`ScriptBox.disabled`）并保留现场（暂停 Play 是可选项）。**引擎进程永不因脚本异常崩溃**。
- **崩溃转译**：托管未捕获异常 → 转结构化错误进日志（含脚本名/行号），不穿越 C ABI 抛 C++ 异常。

## 8. 脚本工程与发布

- 项目内 `Game/` 目录 = 标准 `csproj`（SDK 引用 `Lemon.SDK.dll`）；用户可用任意 IDE/编辑器。
- 发布时 `Tools/packager` 把用户 DLL + 依赖合并进数据包；**C# 程序集保护 = 默认不做**（D6-1，2026-11-27 拍板 = 案 C；评估报告 = [Reports/2026-11-26](../Reports/2026-11-26-m7b-b6-eval-registrations.md) §1——原"AOT 为发布选项"设想**证伪**：NativeAOT 产物无 IL，hostfxr 宿主链无法加载，且编辑器 Play/热重载必须 IL；Obfuscar 混淆可行但引擎持久化协议按名字做键（scene `scripts[].class` 持久键 / 值袋字段名 / 运行时类型名表），keep 规则压低保护上限，"防顺手抄不防有心人"）。**重排触发条件**：成规模商业分发 ∧ 项目主提出保护诉求 → 案 A（Obfuscar publish 后处理步，零引擎改动，随时可加）；独立发行形态专项立项 → 案 B（宿主 AOT 化）重评估。

## 9. 与参考实现的对照（本册）

| 项 | 来源 | 处置 |
|---|---|---|
| hostfxr 加载/GCHandle 函数表/ALB 卸载 | Luma `Scripting/CoreCLRHost.*`、`Scripting/binding/Luma.SDK/ScriptLoadContext.cs` | **直接移植**（MIT），函数表按我们三档模型裁剪 |
| YAML 属性桥 | Luma `SetPropertyFn/InvokeMethodFn` | **不采用**——我们用 blittable struct 直传，避免字符串序列化热路径 |
| 组件生命周期约定 | yami `event.ts:775 ScriptManager` + roadmap Phase 1 结论 | 借鉴接口形状（两阶段 start/update + 事件分发）——命名按 ADR-009 升级为 Unity 原名 |
| 脚本调度（位掩码零成本跳过 / dense 数组 / 每帧至多一次重建 / ExecutionOrder） | Prowl2D `Prowl.Runtime/GameObject/SceneDispatcher.cs`（自有，已验证） | 思想移植：C++ ScriptBox 池 + 注册期位掩码（§2.1） |
| C# API 命名面（GameObject 正名 / LemonBehaviour / Unity 生命周期 / AddComponent 双路由） | Prowl2D `Prowl.Runtime/GameObject/{GameObject,MonoBehaviour}.cs` + Unity | 命名级对齐（ADR-009），实现自有 |
| async/await 主线程上下文（协程替代） | Prowl2D `Prowl.Runtime/Tasks/MainThreadContext*` | 思想移植 + C++ 定时器队列底座（§3.1） |
| Roslyn 编译集成 | Prowl `Prowl.Editor/Projects/Scripting/RoslynScriptBackend.cs` | M3 后期内嵌编译时参考（MIT） |
| 调试/异常策略 | Luma（断点）+ 自研（异常隔离/禁用） | 混合 |
