// TestScript — 用户脚本程序集样例（M3-2b 域生命周期 + M3-3 批量系统档②）。
// 装配入口约定：public static class GameMain.Configure()（DomainManager 加载后调用）。
using System.Collections.Generic;
using Lemon;
using Lemon.Interop;

public static class GameMain
{
    public static void Configure()
    {
        Lemon.Scripting.Register(new AddVelocitySystem());
        Lemon.Scripting.Register(new AgingSystem());
        // D5 护栏负例（M7a 批③）：批量遍历内爆量 Spawn → stale fail-stop（表尾
        // 注册——既有系统序/RNG 子流零扰动）
        Lemon.Scripting.Register(new BurstSpawnSystem());
        // M3-4：事件订阅 → 收到 Hit 时回推 Custom（验收事件双向）
        Lemon.Events.Subscribe(Lemon.Interop.GameEvent.Hit, m =>
            Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, 42, m.Src, m.Dst));
        // M3-5：档① 注册
        Lemon.Behaviours.Register<CountingBehaviour>();
        // M4.4 SDK 增量验收（编辑器 --script 冒烟专用；此处仅注册不装配，
        // 对既有 script-tests 断言零影响）
        Lemon.Behaviours.Register<SpawnerBehaviour>();
        Lemon.Behaviours.Register<InputMoverBehaviour>();
        // M5 清障①：Time API 验收（表尾追加——既有 typeId 零扰动）
        Lemon.Behaviours.Register<TimeProbeBehaviour>();
        // M5 批①：Time.Scale × Lemon.Ui.Set 验收（typeId 4，表尾注册同上约定）
        Lemon.Behaviours.Register<ScaleUiProbeBehaviour>();
        // M5 批②：WaveStart 订阅 → Ui.Set 波次行（typeId 5，表尾注册同上约定）
        Lemon.Behaviours.Register<WaveBannerBehaviour>();
        // M5 批④：存档 + HUD 完整版 + Confirm 位（typeId 6，表尾注册同上约定；
        // M10 批⑤ D8：卡片面退役——更名 SaveUiProbe，注册序/typeId 不变）
        Lemon.Behaviours.Register<SaveUiProbeBehaviour>();
        // M11：Awake/OnDestroy 内 native 调用（typeId 7，表尾注册同上约定）
        Lemon.Behaviours.Register<AwakeUiProbeBehaviour>();
        // M15：Subscribe 助手 + Detach 自动退订（typeId 8，表尾注册同上约定）
        Lemon.Behaviours.Register<SubProbeBehaviour>();
        // F-08.2（2026-09-24）：C++ 路径销毁的 OnDestroy（typeId 9，表尾注册同上约定）
        Lemon.Behaviours.Register<CppDestroyProbeBehaviour>();
        // M6a 批⓪ T3：GameObject 统一门面双路由（typeId 10，表尾注册同上约定）
        Lemon.Behaviours.Register<DualRouteProbeBehaviour>();
        // M6a 批①：Anim 状态控制 + Fx 通道（typeId 11，表尾注册同上约定）
        Lemon.Behaviours.Register<AnimFxProbeBehaviour>();
        // M6a 批② T2：Lemon.Table 配置表读取（typeId 12，表尾注册同上约定）
        Lemon.Behaviours.Register<TableProbeBehaviour>();
        // M6a 批② T3c：动画集按名解析（typeId 13，表尾注册同上约定）
        Lemon.Behaviours.Register<ClipByNameProbeBehaviour>();
        // M6a 批② T3d：状态机通道（AnimGraph 绑定 + SetParam/Trigger + exitTime，
        // typeId 14，表尾注册同上约定）
        Lemon.Behaviours.Register<AnimGraphProbeBehaviour>();
        // A 档补间（2026-09-28 用户插入项）：Lemon.Tween 全 API 面（typeId 15，
        // 表尾注册同上约定）
        Lemon.Behaviours.Register<TweenProbeBehaviour>();
        // M6a 批② T5：存档分档（typeId 16，表尾注册同上约定）
        Lemon.Behaviours.Register<SaveChanProbeBehaviour>();
        // M6b 批③c：Lemon.UI 全链（typeId 17，表尾注册同上约定）
        Lemon.Behaviours.Register<UiProbeBehaviour>();
        // M6c 批②：Lemon.Audio 全 API 面（typeId 18，表尾注册同上约定——
        // script-tests TestAudioSdk 消费：staging 返回值/Stop 真值序/主音量往返/
        // 坏 guid 降级；引擎侧对拍 bgm 槽与活跃声部计数）
        Lemon.Behaviours.Register<AudioProbeBehaviour>();
        // M7c 批①：Lemon.Fx 表现升级全 API 面（typeId 19，表尾注册同上约定——
        // script-tests TestFxSdk 消费：新参数全开调用后 ComputeStateHash 跨帧
        // 逐位不变——"表现层永不入回放"的机械反例；引擎侧对拍 Fx 通道计数）
        Lemon.Behaviours.Register<FxProbeBehaviour>();
        // M7c 批⑦：SceneManager 全 API 面（typeId 20，表尾注册同上约定——
        // script-tests TestSceneSdk 消费：四跳（含同名重装）+ 事件序/时序 +
        // DDOL 幸存 + Additive/坏名红字拒 + Scene 查询面）
        Lemon.Behaviours.Register<SceneProbeBehaviour>();
        // M7c 批⑧：LoadSceneAsync 全 API 面（typeId 21，表尾注册同上约定——
        // script-tests TestSceneAsyncSdk 消费：progress 单调/0.9 封顶/门控/completed
        // 恰一次/await 域线程续跑/事件序（completed 晚于 sceneLoaded）/取代取消）
        Lemon.Behaviours.Register<AsyncSceneProbeBehaviour>();
        // 批⑪ H1（review 2026-10-09）：失效句柄边界三闸验收（typeId 22，表尾注册
        // 同上约定——script-tests TestStaleHandleSdk 消费：stale SetComponent/
        // AddComponent/AttachScript 全部红字丢弃，无幽灵注入）
        Lemon.Behaviours.Register<StaleHandleProbeBehaviour>();
        // 批⑪ R-a1（b11c review）：多槽实体销毁序对拍（typeId 23/24/25 表尾注册
        // 同上约定）——M12 Detach 索引化执行序必须 = 槽注册序升序；曾因 Sort 方向
        // 叠加返转破坏回放确定性。script-tests TestMultiSlotDestroyOrder 消费
        Lemon.Behaviours.Register<MultiSlotOrderProbeA>();
        Lemon.Behaviours.Register<MultiSlotOrderProbeB>();
        Lemon.Behaviours.Register<MultiSlotOrderDriver>();
        // M8 批①：Light2D/BlobShadow2D 数据面全链（typeId 26，表尾注册同上约定
        // ——script-tests TestLightSdk 消费：门面 Add/Get/Set/Remove + C++ emplace
        // 默认值对拍 + 镜像默认值坑实证（Type/Color/Flags 三连））
        Lemon.Behaviours.Register<LightProbeBehaviour>();
        // M8 批⑬：帧事件注册表桥（typeId 27，表尾注册同上约定——script-tests
        // TestAnimEventBridge 消费：AnimEvents.Define 对账红字面 + OnFrame 实例/
        // 静态双路径订阅 + AnimFrame 队列命中/错 id/错实体三分支）
        Lemon.Behaviours.Register<AnimEventProbeBehaviour>();
        // M8 ⑮c：播放状态查询补齐（typeId 28，表尾注册同上约定——script-tests
        // TestAnimFinishedSdk 消费：IsFinished 直读 ended 镜像三分支——loop 恒
        // false / 引擎段末置位 true / Play 切段归零）
        Lemon.Behaviours.Register<AnimFinishedProbeBehaviour>();
        // M8.5 批①（ADR-020）：字段元数据协议探针（typeId 29，表尾注册同上约定——
        // script-tests TestScriptFields 消费：manifest 对账 / attach_ex Awake 前落值 /
        // 空 fields 与旧槽等价 / field get-set roundtrip）
        Lemon.Behaviours.Register<FieldMetaProbeBehaviour>();
        // M8.5 批④（ADR-020 D7）：AssetRef 类型 + SDK 重载守卫（typeId 30，表尾注册
        // 同上约定——script-tests TestAssetRefSdk 消费：FromHex/Hex/GuidLow32 往返 +
        // 空/错类目 = 不实例化不播的守卫面）
        Lemon.Behaviours.Register<AssetRefProbeBehaviour>();
        // M8.5 评审批⑪：SDK 入口护栏探针（typeId 31/32，表尾注册同上约定——
        // script-tests TestSdkGuards/TestAsyncRetireAndSingleFire 消费）
        Lemon.Behaviours.Register<SdkGuardProbeBehaviour>();
        Lemon.Behaviours.Register<AsyncRetireProbeBehaviour>();
        // M8.5 评审批⑬ #27 钉板（typeId 33，表尾注册同上约定）：LoadingScreen
        // 驱动面语义——staging 写 ≠ 生效（帧1 阴性对照），Apply 冲刷积压（帧2）。
        // script-tests TestUiSdk 段⑦ 消费。
        Lemon.Behaviours.Register<LoadingApplyProbeBehaviour>();
        // M9 批②：Lemon.Tilemap 查询门面（typeId 34，表尾注册同上约定——script-tests
        // TestTilemapChannel 消费：有图全 API 面 / 无图降级口径）
        Lemon.Behaviours.Register<TilemapProbeBehaviour>();
        // M9 批⑧：500 条 SetItems 预算探针（typeId 35，表尾注册同上约定——
        // script-tests TestUiBulk 消费：arena 实耗 <64KiB 硬闸 ×5 帧 + 行块
        // 首尾对拍 + 编码计时；08 随迁判据的通道机器面）
        Lemon.Behaviours.Register<UiBulkProbeBehaviour>();
        // M10 批②：声明式绑定注册表探针（typeId 36，表尾注册同上约定——
        // script-tests TestUiBind 消费：首推/同值零 op/变值/park/resume/Reloaded
        // 作废重推/Unbind/重绑 八相位，park 面由 C++ drain 注入引擎事件驱动）
        Lemon.Behaviours.Register<UiBindProbeBehaviour>();
        // M12 批②（ADR-026 D3）：SpriteRenderer.YSort 属性探针（typeId 37，表尾注册同上
        // 约定——script-tests TestYSortSdk 消费：属性默认/置位/清位 + 引擎侧 flags 对拍 +
        // SceneExtractor order = 世界 Y 端到端）
        Lemon.Behaviours.Register<YSortProbeBehaviour>();
        // 批⑪（M8.5 评审 #23）：异常自动禁用→热重载复活系统（表尾注册——既有
        // 系统序/RNG 子流零扰动，BurstSpawnSystem 同款约定）。Custom 2250 =
        // C++ 注入的 Throw 开关（事件驱动，native 无法直写托管静态）。
        Lemon.Scripting.Register(new FlakyBatchSystem());
        // E3（2026-11-27 容量批）：4 组件查询探针（表尾——既有系统序/RNG 零扰动）
        Lemon.Scripting.Register(new QuadSystem());
        Lemon.Events.Subscribe(Lemon.Interop.GameEvent.Custom, m => {
            if (m.User == 2250) FlakyBatchSystem.Throw = true;
        });
        // 批⑦：换场三事件订阅（Configure 期静态订阅，跨局存活）——事件序记录
        // "U:<name>:<valid>:<loaded>" / "L:<name>:<path>:<mode>" / "A:<old>><new>"
        Lemon.SceneManager.sceneUnloaded += st => SceneLog.Add(
            "U:" + st.name + ":" + (st.isValid ? 1 : 0) + ":" + (st.isLoaded ? 1 : 0));
        Lemon.SceneManager.sceneLoaded += (st, m) => {
            SceneLog.Add("L:" + st.name + ":" + st.path + ":" + m);
            // 批⑪ #24 钉板：换域残留订阅会使本推送 ×N（每次重载 +1）——
            // C++ 侧按"每次换场恰 1 条 2200"断言单发
            Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, 2200, default, default);
        };
        Lemon.SceneManager.activeSceneChanged += (o, n) => SceneLog.Add(
            "A:" + o.name + ">" + n.name);
        // 批③c 静态订阅（Configure 期一次，跨局存活）：UI 事件计数经 RtUi 回读
        // （编辑器 --smoke-uirml --script 断言链）；DocumentReloaded → Refill
        // （M2 契约：热重载后 C# 重灌——不灌则屏幕空回夹具初值）
        Lemon.UI.Events.Subscribe(OnUiEvent);
    }

    // ---- 批③c：UI 全链探针态（静态——Configure 订阅不持实例）----
    internal static int UiClicks, UiReloads;
    internal const string UiDoc = "Assets/UI/uirml.rml";
    // 批③d 前置 T5：通道 B 动态屏（场景不声明——UI.Show 落空 → resolver 现载；
    // 同批 SetText 证明"装载在 Show op 处完成，后续 op 同批可达"顺序契约）
    internal const string UiDocDyn = "Assets/UI/dyn.rml";

    private static void OnUiEvent(Lemon.UiEvent e)
    {
        if (e.Kind == (byte)Lemon.UiEventKind.Click) ++UiClicks;
        else if (e.Kind == (byte)Lemon.UiEventKind.DocumentReloaded) {
            ++UiReloads;
            UiRefill(); // 热重载重灌（帧 100/140 两段都会触发）
        }
        Lemon.Ui.Set("uiev", $"c{UiClicks}r{UiReloads}", -1f); // RtUi 回读（零新探针）
    }

    /// <summary>正面 op 全家（Show/SetText/SetItems×2/SetClass + Apply）——编辑器
    /// 冒烟断言 ContainerItemCount==2 与 title 文本；负面契约 op 由 C++ 侧直灌
    /// （field 'nope' 反例 → 契约错误恰 1）。</summary>
    internal static void UiRefill()
    {
        Lemon.UI.Show(UiDoc);
        Lemon.UI.SetText(UiDoc, "title", "升级！三选一");
        // 行块非 ASCII 机器覆盖（批① #22/#60 回归锁，2026-10-03）：key 与值均以
        // 多字节字符结尾——PutStr8/PutBytes 的编码回退若误剪完整码点（或留悬空
        // 导引字节），script-tests 行块字节级对拍必红。opt0 保留（smoke-uirml 点击
        // 注入/SetClass 寻址依赖）；第二行 key 换 CJK（引擎侧 data-key 原样透传）。
        Lemon.UI.SetItems(UiDoc, "cards", "card", new List<Lemon.UiItem> {
            new() { Key = "opt0", Fields = { ["label"] = "移速加成" } },
            new() { Key = "选项乙", Fields = { ["label"] = "磁力提升" } },
        });
        Lemon.UI.SetClass(UiDoc, "cards/opt0", "rare", true);
        // 批③d 前置 T5：通道 B——dyn 未装载，Show 落空兜底现载；SetText 同批到达
        // （终帧 dyntitle 文本断言）。Show 在 A 之后 = B 在上层（层序断言段①）
        Lemon.UI.Show(UiDocDyn);
        Lemon.UI.SetText(UiDocDyn, "dyntitle", "通道B已装载");
        Lemon.UI.Apply();
    }

    /// <summary>批③c-2 去重探针（帧 2，script-tests ② 段断言恰 2 op）：
    /// 首写 A（缓存空 → 过）→ 同值 A（跳）→ 异值 B（过）。靶 = body 行
    /// （夹具静态行，两侧冒烟无内容断言——不碰 title，避开 smoke-uirml 终帧
    /// 契约位）。DocumentReloaded 复位由 smoke-uirml 重灌链端到端覆盖。</summary>
    internal static void UiDedupProbe()
    {
        Lemon.UI.SetText(UiDoc, "body", "dedupA");
        Lemon.UI.SetText(UiDoc, "body", "dedupA"); // 同值 → 跳
        Lemon.UI.SetText(UiDoc, "body", "dedupB"); // 异值 → 应过
        Lemon.UI.Apply();
    }

    // ---- 批⑦：SceneManager 探针态（静态——Configure 订阅不持实例）----
    internal static readonly List<string> SceneLog = new();
}

/// <summary>M4.4：Instantiate.Spawn + Assets.SpriteOf（GUID→导入 sprite）刷怪验收。
/// 编辑器冒烟播种实体的 ScriptBox.className = "SpawnerBehaviour"。</summary>
public sealed class SpawnerBehaviour : Lemon.LemonBehaviour
{
    private const string kSpriteGuid = "5bd31a7c10e9f2c8"; // 冒烟项目预置 .meta 固定 GUID
    private int _tick;
    private uint _spriteId;

    protected override void Start()
        => _spriteId = Lemon.Assets.SpriteOf(kSpriteGuid);

    protected override void Update()
    {
        if (++_tick < 5 || _tick > 40) return; // 第 5..40 帧每帧 1 只（冒烟断言 36 只）
        var t = gameObject.GetComponent<Lemon.Interop.Transform2D>();
        var at = new Lemon.Vec2(t.Pos.X + 40 + _tick * 2, t.Pos.Y - 20);
        Lemon.Instantiate.Spawn(_spriteId, at);
    }

    // M4.5 热重载状态迁移验收：_tick 入包 → 换装后续跑（总刷怪数不翻倍）
    protected override void OnHotReloadOut(Lemon.StateBag bag)
    {
        bag.Set("tick", _tick);
        bag.Set("spriteId", _spriteId);
    }

    protected override void OnHotReloadIn(Lemon.StateBag bag)
    {
        if (bag.TryGet("tick", out int t)) _tick = t;
        if (bag.TryGet("spriteId", out uint s)) _spriteId = s;
    }
}

/// <summary>M4.4：Input 语义读取验收（GameView 聚焦时 WASD 播放进 Play World）。</summary>
public sealed class InputMoverBehaviour : Lemon.LemonBehaviour
{
    public const float Speed = 240f;

    protected override void Update()
    {
        var v = gameObject.GetComponent<Lemon.Interop.Transform2D>();
        v.Pos = v.Pos + Lemon.Input.Axis * (Speed * (1f / 60f));
        gameObject.SetComponent(v);
    }
}

/// <summary>每实体速度 X += dt*60（dt=0.25 时每步恰好 +15，验收断言用精确值）。</summary>
public sealed class AddVelocitySystem : IForEachSystem
{
    public string Name => "AddVelocity";
    public Query Query => Query.With<Velocity>();
    public unsafe void ForEach(ref readonly Chunk chunk)
    {
        var v = chunk.Span<Velocity>();
        for (int i = 0; i < chunk.Length; i++) v[i].V.X += 60f * 0.25f;
    }
}

/// <summary>双组件查询（Velocity AND Projectile）：投射物 age += dt。</summary>
public sealed class AgingSystem : IForEachSystem
{
    public string Name => "Aging";
    public Query Query => Query.With<Projectile, Velocity>();
    public unsafe void ForEach(ref readonly Chunk chunk)
    {
        var p = chunk.Span<Projectile>();
        for (int i = 0; i < chunk.Length; i++) p[i].Age += 0.25f;
    }
}

/// <summary>E3：4 组件查询（Projectile AND Velocity AND Transform2D AND Meta）——
/// 只对四件实体写 Meta.Layer，验证 SDK `Query.With&lt;4&gt;` + C++ gather 单遍。</summary>
public sealed class QuadSystem : IForEachSystem
{
    public string Name => "Quad";
    public Query Query => Query.With<Projectile, Velocity, Transform2D, Meta>();
    public unsafe void ForEach(ref readonly Chunk chunk)
    {
        var meta = chunk.Span<Meta>();
        for (int i = 0; i < chunk.Length; i++) meta[i].Layer += 1;
    }
}

/// <summary>D5 护栏负例（M7a 批③；评审 §D5）：批量遍历内爆量 Spawn——首次
/// ForEach 触发 1000 只，必然越过 Transform2D 池容量（重分配 → 已收集组件指针
/// 悬垂）。native 侧应置 BatchSystemFrame.stale、跳过本帧剩余块并红字指路；
/// 进程不崩、后续帧照常。查询带 StatusEffects 标记 = 既有 script-tests/编辑器
/// --script 冒烟场景（无此组件）零波及。</summary>
public sealed class BurstSpawnSystem : IForEachSystem
{
    private static bool _fired; // 进程（域）一次：后续帧照常 tick 的阴性对照

    public string Name => "BurstSpawn";
    public Query Query => Query.With<Transform2D, StatusEffects>();

    public unsafe void ForEach(ref readonly Chunk chunk)
    {
        if (_fired) return;
        _fired = true;
        // 3000 > 结构余量 1024：第二层兜底必触发（第一层预留内 = 合法零触发）
        for (int i = 0; i < 3000; i++)
            Lemon.Instantiate.Spawn(0, new Lemon.Vec2(i * 4f, 0f));
    }
}

/// <summary>档① 验收：生命周期计数经事件回报（Custom user 100+n）。</summary>
public sealed class CountingBehaviour : Lemon.LemonBehaviour
{
    private int _updates;

    protected override void Awake()
        => Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, 100, default, default);

    protected override void Start()
        => Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, 101, default, default);

    protected override void Update()
    {
        if (++_updates == 2) {
            // 第 2 帧：读 Transform2D（NativeApi 语法糖）+ 自毁（结构命令）
            var t = gameObject.GetComponent<Lemon.Interop.Transform2D>();
            Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, (ushort)(200 + (int)t.Scale.X),
                              default, default);
            gameObject.Destroy();
        }
    }

    protected override void OnDestroy()
        => Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, 102, default, default);
}

/// <summary>F-08.2（2026-09-24）验收：C++ 路径销毁（系统直接 scene.Destroy）也必须
/// 触发 OnDestroy——旧链只有脚本命令路径通知，托管实例/实例级订阅残留到换域。
/// 回报 Custom 177；由 script-tests 从 C++ 侧 Destroy 后对拍恰好一次。</summary>
public sealed class CppDestroyProbeBehaviour : Lemon.LemonBehaviour
{
    protected override void OnDestroy()
        => Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, 177, default, default);
}

/// <summary>M5 清障①：Time API 验收。固定步长 dt=0.25 下三帧回报
/// Custom 250（DeltaTime×1000）/ 500（Time×1000，帧 2）/ 3（FrameCount），
/// 第 3 帧自毁（复用 CountingBehaviour 的"测完即走"模式，不留活实体）。</summary>
public sealed class TimeProbeBehaviour : Lemon.LemonBehaviour
{
    protected override void Update()
    {
        // 0.25f 二进制精确 → ×1000 无舍入，C++ 侧可精确断言
        if (Lemon.Time.FrameCount == 1)
            Lemon.Events.Push(Lemon.Interop.GameEvent.Custom,
                              (ushort)(Lemon.Time.DeltaTime * 1000f), default, default);
        else if (Lemon.Time.FrameCount == 2)
            Lemon.Events.Push(Lemon.Interop.GameEvent.Custom,
                              (ushort)(Lemon.Time.Elapsed * 1000f), default, default);
        else if (Lemon.Time.FrameCount == 3) {
            Lemon.Events.Push(Lemon.Interop.GameEvent.Custom,
                              (ushort)Lemon.Time.FrameCount, default, default);
            gameObject.Destroy();
        }
    }
}

// ---- M3-2b 域生命周期入口（保留）----
public static class TestScript
{
    private static double s_accum;

    public static double Tick(float dt)
    {
        s_accum += dt;
        return s_accum;
    }
}

/// <summary>M5 批①：Time.Scale（native 表往返）× 缩放 dt 链 × Lemon.Ui.Set 验收。
/// Custom user 编码 = 段标签 + 精确值（二进制可精确表示，C++ 侧精确断言）：
/// 帧1 置 Scale=0.5 → 报 300+5；帧2 缩放 DeltaTime 0.25×0.5=0.125 → 报 400+125，
/// 同帧 Ui.Set("xp","LV3 45/120",0.45)；帧3 复位 Scale=1 → 报 600+10 后自毁。</summary>
public sealed class ScaleUiProbeBehaviour : Lemon.LemonBehaviour
{
    protected override void Update()
    {
        if (Lemon.Time.FrameCount == 1) {
            Lemon.Time.Scale = 0.5f;
            Lemon.Events.Push(Lemon.Interop.GameEvent.Custom,
                              (ushort)(300 + Lemon.Time.Scale * 10f), default, default);
        } else if (Lemon.Time.FrameCount == 2) {
            Lemon.Events.Push(Lemon.Interop.GameEvent.Custom,
                              (ushort)(400 + Lemon.Time.DeltaTime * 1000f), default, default);
            Lemon.Ui.Set("xp", "LV3 45/120", 0.45f);
        } else if (Lemon.Time.FrameCount == 3) {
            Lemon.Time.Scale = 1f;
            Lemon.Events.Push(Lemon.Interop.GameEvent.Custom,
                              (ushort)(600 + Lemon.Time.Scale * 10f), default, default);
            gameObject.Destroy();
        }
    }
}

/// <summary>M5 批②：WaveStart 订阅样例（引擎事件 → Game RT UI 的最小闭环）。
/// 收到 WaveStart（P0=波序号 0 起、P1=本波计划总数）→ Ui.Set 波次横幅行；
/// C++ 侧（script-tests TestWaveStartToUi）人工推包后断言 RtUi 槽。
/// Medium 轮 M15 迁移：裸 Events.Subscribe → Subscribe 助手（实例销毁自动退订，
/// 反复挂载不再累积订阅）。</summary>
public sealed class WaveBannerBehaviour : Lemon.LemonBehaviour
{
    public WaveBannerBehaviour()
    {
        Subscribe(Lemon.Interop.GameEvent.WaveStart, m =>
        {
            int index = (int)m.P0;
            int planned = (int)m.P1;
            Lemon.Ui.Set("wave", $"WAVE {index + 1} x{planned}", -1f);
        });
    }
}

/// <summary>M5 批④：存档通道 + HUD 着色槽/Clear + InputButton.Confirm 验收
/// （typeId 6，表尾注册同上约定；M10 批⑤ D8 更名——卡片/CardPick 消费语义随
/// RtUiCards 通道退役，卡片/对话框呈现归 RmlUi 文档线）。
/// 帧1 Save.SetString + Ui.Set 着色 + Ui.Set/Clear；帧2 读回（含原始字节档与
/// HasKey）；帧3 Input.Confirm + Save.Flush（无钩子宿主 = 安全 no-op）+ 自毁。</summary>
public sealed class SaveUiProbeBehaviour : Lemon.LemonBehaviour
{
    protected override void Update()
    {
        var fc = Lemon.Time.FrameCount;
        if (fc == 1) {
            Lemon.Save.SetString("probe", "hello-4");
            Lemon.Save.Set("raw", new byte[] { 1, 2, 3, 255 });
            Lemon.Ui.Set("hp", "68/100", 0.68f, 0xFF30B0F0u);
            Lemon.Ui.Set("tmp", "erase-me");
            Lemon.Ui.Clear("tmp");
            Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, 700, default, default);
        } else if (fc == 2) {
            string? s = Lemon.Save.GetString("probe");
            byte[]? b = Lemon.Save.Get("raw");
            bool ok = s == "hello-4" && Lemon.Save.HasKey("probe") &&
                      !Lemon.Save.HasKey("nope") && b != null && b.Length == 4 && b[3] == 255;
            Lemon.Events.Push(Lemon.Interop.GameEvent.Custom,
                              (ushort)(800 + (ok ? 1 : 0)), default, default);
        } else if (fc == 3) {
            Lemon.Events.Push(Lemon.Interop.GameEvent.Custom,
                              (ushort)(960 + (Lemon.Input.Confirm ? 5 : 0)), default, default);
            Lemon.Save.Flush(); // 无 IO 钩子宿主：红字一次后 no-op（不炸即验收）
            gameObject.Destroy();
        }
    }
}

/// <summary>M11 验收（typeId 7）：Awake/OnDestroy 内 native 调用。修复前
/// AttachBehaviour/结构命令期 native 窗口（g_world/g_scene）未设，Ui.Set 静默
/// 空转——Awake 与 Attach 同步执行，托管调用返回后 C++ 侧应立即可见。</summary>
public sealed class AwakeUiProbeBehaviour : Lemon.LemonBehaviour
{
    protected override void Awake() => Lemon.Ui.Set("awake", "alive", 1.0f);

    protected override void OnDestroy() => Lemon.Ui.Set("awake", "dead", 0.0f);
}

/// <summary>M15 验收（typeId 8）：Subscribe 助手 + Detach 自动退订。挂载→销毁→
/// 再挂载后推一次 Custom 900：旧实例订阅不得残留（残留 = 一次推送两份 901 回执）。
/// 若用裸 Events.Subscribe 订阅（旧行为），首个已销毁实例的 handler 仍在静态表里，
/// 回执会翻倍。</summary>
public sealed class SubProbeBehaviour : Lemon.LemonBehaviour
{
    public SubProbeBehaviour()
        => Subscribe(Lemon.Interop.GameEvent.Custom, m => {
            if (m.User != 900) return;
            Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, 901, default, default);
        });
}

/// <summary>M6a 批⓪ T3 验收（typeId 10）：GameObject 统一门面双路由——
/// AddComponent/GetComponent/RemoveComponent&lt;T&gt; 值组件（IComponent → op2/3 +
/// 原生读）∪ 脚本组件（LemonBehaviour → op4/5 + 实例表）。订阅 Custom 相位驱动
///（C++ 注入 user 码），结果经事件回报（15xx = ok，25xx = 反例；帧边界断言：
/// AddComponent 同帧 GetComponent = null）。InputMover 无自毁副作用（Counting
/// 第 2 帧自毁会带走宿主实体，不选）。</summary>
public sealed class DualRouteProbeBehaviour : Lemon.LemonBehaviour
{
    protected override void Awake()
        => Subscribe(Lemon.Interop.GameEvent.Custom, OnPhase);

    private void OnPhase(Lemon.GameEventMsg m)
    {
        switch ((int)m.User) {
        case 1500: // 值组件 op2 + 脚本 op4 ×2（幂等 get-or-add：待决命令去重）
            gameObject.AddComponent<Lemon.Interop.Health>();
            gameObject.AddComponent<InputMoverBehaviour>();
            gameObject.AddComponent<InputMoverBehaviour>();
            Lemon.Events.Push(Lemon.Interop.GameEvent.Custom,
                gameObject.GetComponent<InputMoverBehaviour>() == null
                    ? (ushort)1541 : (ushort)2541, default, default);
            break;
        case 1501: // 脚本实例命中 + 值组件读回 → 卸双份（op5 + op3）
            Lemon.Events.Push(Lemon.Interop.GameEvent.Custom,
                gameObject.GetComponent<InputMoverBehaviour>() != null
                    ? (ushort)1542 : (ushort)2542, default, default);
            var h = gameObject.GetComponent<Lemon.Interop.Health>();
            // op2 默认构造 = C++ Health{max=100,cur=100}：值分路读回真字节（非零非垃圾）
            Lemon.Events.Push(Lemon.Interop.GameEvent.Custom,
                h.Max == 100f && h.Cur == 100f ? (ushort)1543 : (ushort)2543, default, default);
            gameObject.RemoveComponent<InputMoverBehaviour>();
            gameObject.RemoveComponent<Lemon.Interop.Health>();
            break;
        case 1502: // 自卸（合法：Unity Destroy(this) 同语义；帧首应用后本实例退场）
            gameObject.RemoveComponent<DualRouteProbeBehaviour>();
            break;
        }
    }

    protected override void OnDestroy()
        => Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, 1544, default, default);
}

/// <summary>M6a 批①：Lemon.Anim 状态控制 + Lemon.Fx 通道验收（typeId 11 表尾）。
/// C++ 侧（TestAnimFxSdk）：管线不含 AnimatorSystem——本测断言 SDK 字段契约
/// （写什么落什么，帧间无引擎消费扰动）；队列消费语义由 engine-tests
/// TestVerifyAnimatorQueue（全管线）覆盖。帧序（Custom user 编码）：
/// 帧1 Play(hit,loop:false)+Queue(walk) → 1100；帧2 Pause → 1200；
/// 帧3 Resume + Fx.Text/Fx.Bar → 1300；帧4 CrossFade(walk,0.5) → 1400；
/// 帧5 IsPlaying/Queued 轮询 → 1511 后自毁。</summary>
public sealed class AnimFxProbeBehaviour : Lemon.LemonBehaviour
{
    private const uint kWalk = 0x77, kHit = 0x88;

    protected override void Update()
    {
        var fc = Lemon.Time.FrameCount;
        if (fc == 1) {
            Lemon.Anim.Play(gameObject, kHit, false);
            Lemon.Anim.Queue(gameObject, kWalk, true);
            Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, 1100, default, default);
        } else if (fc == 2) {
            Lemon.Anim.Pause(gameObject);
            Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, 1200, default, default);
        } else if (fc == 3) {
            Lemon.Anim.Resume(gameObject);
            Lemon.Fx.Text("12", new Lemon.Vec2(10f, 20f), 0xFF5060F0u);
            Lemon.Fx.Bar(gameObject, 0.5f, 0xFF30B0F0u, 40f);
            Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, 1300, default, default);
        } else if (fc == 4) {
            Lemon.Anim.CrossFade(gameObject, kWalk, 0.5f, true);
            Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, 1400, default, default);
        } else if (fc == 5) {
            int code = (Lemon.Anim.IsPlaying(gameObject) ? 1 : 0) * 10
                     + (Lemon.Anim.Queued(gameObject) ? 1 : 0);
            Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, (ushort)(1500 + code),
                              default, default);
            gameObject.Destroy();
        }
    }
}

/// <summary>M6a 批② T2：Lemon.Table 配置表读取验收（typeId 12，表尾注册同上约定）。
/// C++ 侧（script-tests TestTableChannel）预登记表（guid "123456780000beef" 低 32 位
/// 0xbeef；列头行 + 中文章头格 + 数值格 + 非数值格）。帧1 读全 API 面
/// （Rows/Cols/Str/Int/Float/Has + 无表降级 + 越界格）→ 结果串 Ui.Set("tbl") +
/// Custom 1260 后自毁；"bad" 格 Float 容错 = 0 + warn 一次（stderr 可见）。
/// 批 Q1：尾段 X{n} = 坏 guid 族正确降级数（短/超长/尾垃圾/0x 前缀 → 全 API 无表）。</summary>
public sealed class TableProbeBehaviour : Lemon.LemonBehaviour
{
    const string kTbl = "123456780000beef";
    const string kMiss = "00000000deadbeef"; // 未登记 → 全 API -1/null/false

    protected override void Update()
    {
        if (Lemon.Time.FrameCount != 1) return;
        int rows = Lemon.Table.Rows(kTbl);
        int cols = Lemon.Table.Cols(kTbl);
        string label = Lemon.Table.Str(kTbl, 1, 1) ?? "?";       // 中文章头数据格
        int count = Lemon.Table.Int(kTbl, 1, 2);                 // "12" → 12
        int rate10 = (int)(Lemon.Table.Float(kTbl, 1, 3) * 10f); // "0.5" → 5（×10 避免插值文化漂移）
        int bad = (int)Lemon.Table.Float(kTbl, 2, 3);            // "bad" → 0（容错）
        int miss = Lemon.Table.Rows(kMiss);                      // 无表 → -1
        bool oob = Lemon.Table.Str(kTbl, 9, 9) != null;          // 越界 → null → false
        bool has = Lemon.Table.Has(kTbl) && !Lemon.Table.Has(kMiss);
        // 批 Q1：坏 guid 族须全降级。前三例截断后低 32 位恰 = 0xbeef（已登记真表），
        // 桥内若自持解析器就会静默错绑 → Has=true；收口单源后一律无表。
        string[] badGuids = { "beef", "123456780000beef0", "123456780000beefz",
                              "0x123456780000beef" };
        int degraded = 0;
        foreach (string g in badGuids)
            if (!Lemon.Table.Has(g) && Lemon.Table.Rows(g) == -1) ++degraded;
        // RtUi 槽 text 定长 48B——压缩编码：i=Int f=Float×10 b=坏格容错 m=无表
        // F=越界(False) T=Has(True) X=坏 guid 族降级数(满分 4)
        Lemon.Ui.Set("tbl",
            $"{rows}x{cols} {label} i{count} f{rate10} b{bad} m{miss} F{oob} T{has} X{degraded}",
            -1f);
        Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, 1260, default, default);
        gameObject.Destroy();
    }
}

/// <summary>M6a 批② T3c：动画集按名解析验收（typeId 13，表尾注册同上约定）。
/// C++ 侧（script-tests TestClipByName）预登记集 {idle:0x11, hit:0x22}，实体
/// clipId=0x11（集成员——作用域锚点）。帧1 Play("hit") 按名命中 → 1301；
/// 帧2 Play("nope") 集内无名 → 红字一次 + no-op → 1302；帧3
/// Play("0000000000000033") 非 16 段名 → GUID hex 回退（旧脚本兼容）→ 1303 后
/// 自毁。</summary>
public sealed class ClipByNameProbeBehaviour : Lemon.LemonBehaviour
{
    protected override void Update()
    {
        var fc = Lemon.Time.FrameCount;
        if (fc == 1) {
            Lemon.Anim.Play(gameObject, "hit");
            Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, 1301, default, default);
        } else if (fc == 2) {
            Lemon.Anim.Play(gameObject, "nope");
            Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, 1302, default, default);
        } else if (fc == 3) {
            Lemon.Anim.Play(gameObject, "0000000000000033");
            Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, 1303, default, default);
            gameObject.Destroy();
        }
    }
}

/// <summary>M6a 批② T3d：状态机通道端到端验收（typeId 14，表尾注册同上约定）。
/// C++ 侧（script-tests TestAnimGraphProbe）预登记集 {Idle:0x11, Walk:0x22,
/// Attack:0x33} + controller 0x77（speed/atk 参数；Idle↔Walk 条件边 + Walk→Attack
/// trigger 边 + Attack→Idle exitTime 边），实体带 AnimGraph/AnimParams 绑定。
/// 时序（图评估在脚本后）：帧1 仅标记（图初始化 tick 会播种默认值——该 tick 的
/// 脚本参数写被覆写，常态脚本每帧写无感）；帧2 SetParam(speed=5)；帧3 断言已切
/// Walk；帧4 Trigger(atk)；帧5 断言已切 Attack；帧6 GetParam 回读 + speed 归零；
/// 帧20 断言 exitTime 段末回 Idle（atk 非 loop 0.2s 收尾）。1403/1405/1406/1420 =
/// 通过，1493/1495/1496/1490 = 对应断言失败。</summary>
public sealed class AnimGraphProbeBehaviour : Lemon.LemonBehaviour
{
    private void Mark(ushort id)
        => Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, id, default, default);

    protected override void Update()
    {
        var fc = Lemon.Time.FrameCount;
        if (fc == 1) {
            Mark(1401);
        } else if (fc == 2) {
            Lemon.Anim.SetParam(gameObject, "speed", 5f);
            Mark(1402);
        } else if (fc == 3) {
            var an = gameObject.GetComponent<Lemon.Interop.Animator2D>();
            Mark(an.ClipId == 0x22 ? (ushort)1403 : (ushort)1493);
        } else if (fc == 4) {
            Lemon.Anim.Trigger(gameObject, "atk");
            Mark(1404);
        } else if (fc == 5) {
            var an = gameObject.GetComponent<Lemon.Interop.Animator2D>();
            Mark(an.ClipId == 0x33 ? (ushort)1405 : (ushort)1495);
        } else if (fc == 6) {
            float sp = Lemon.Anim.GetParam(gameObject, "speed");
            Mark(System.Math.Abs(sp - 5f) < 0.01f ? (ushort)1406 : (ushort)1496);
            Lemon.Anim.SetParam(gameObject, "speed", 0f);
        } else if (fc == 20) {
            var an = gameObject.GetComponent<Lemon.Interop.Animator2D>();
            Mark(an.ClipId == 0x11 ? (ushort)1420 : (ushort)1490);
            gameObject.Destroy();
        }
    }
}

/// <summary>A 档补间验收（typeId 15，表尾注册同上约定；2026-09-28 用户插入项）。
/// C++ 侧（script-tests TestTweenSdk）：管线含 TweenSystem（脚本批后推进）。
/// 实体初值：scale=(1,1)、pos=(0,0)、colorRGBA=红 0xFF0000FF。帧序（Custom user）：
/// 帧1 拒建双探（字段名未命中 / 类型白名单外 → 1611）+ 建 Scale(3f,1s,Linear) →
/// 1601 + 句柄存活 → 1701；帧5 Position Yoyo(10,0,1s) → 1620；帧9 Kill(pos)
/// （移除数 1 → 1631，pos 冻结在 Yoyo 峰值 10）+ Color(白,0.5s)；帧11 字段所有权
/// 反面：脚本每帧直写 pos=99（存活 tween 覆写）→ 1640；帧12 轮询（scale 句柄亡 /
/// pos 句柄活 → 1651）+ KillAll（移除数 1 → 1661）后自毁——Kill 后脚本终值 99 站住。</summary>
public sealed class TweenProbeBehaviour : Lemon.LemonBehaviour
{
    private long _h, _h2;
    private bool _conflict;

    private void Mark(ushort id)
        => Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, id, default, default);

    protected override void Update()
    {
        if (_conflict) {
            // 字段所有权反面：脚本持续直写 pos=99——存活 tween 每帧覆写（引擎侧后跑）
            var t = gameObject.GetComponent<Lemon.Interop.Transform2D>();
            t.Pos = new Lemon.Vec2(99f, 99f);
            gameObject.SetComponent(t);
        }
        var fc = Lemon.Time.FrameCount;
        if (fc == 1) {
            long badName = Lemon.Tween.To<Lemon.Interop.Transform2D>(gameObject, "nope", 1f, 1f);
            long badType = Lemon.Tween.To<Lemon.Interop.SpriteRenderer>(gameObject, "spriteGuid", 5u, 1f);
            Mark((ushort)(1600 + (badName == 0 ? 10 : 0) + (badType == 0 ? 1 : 0))); // 1611
            _h = Lemon.Tween.Scale(gameObject, 3f, 1.0f, Lemon.Tween.Ease.Linear);
            Mark(1601);
            Mark((ushort)(1700 + (Lemon.Tween.Alive(_h) ? 1 : 0))); // 1701
        } else if (fc == 5) {
            _h2 = Lemon.Tween.Position(gameObject, new Lemon.Vec2(10f, 0f), 1.0f,
                                       Lemon.Tween.Ease.Linear, Lemon.Tween.Mode.Yoyo);
            Mark(1620);
        } else if (fc == 9) {
            int killed = Lemon.Tween.Kill<Lemon.Interop.Transform2D>(gameObject, "pos");
            Mark((ushort)(1630 + killed)); // 1631
            Lemon.Tween.Color(gameObject, 0xFFFFFFFFu, 0.5f, Lemon.Tween.Ease.Linear);
        } else if (fc == 11) {
            _conflict = true; // 下一帧起脚本每帧写 99（本帧先让 tween 独写，断言 15）
            _h2 = Lemon.Tween.Position(gameObject, new Lemon.Vec2(30f, 0f), 1.0f,
                                       Lemon.Tween.Ease.Linear);
            Mark(1640);
        } else if (fc == 12) {
            Mark((ushort)(1650 + (Lemon.Tween.Alive(_h) ? 10 : 0)
                        + (Lemon.Tween.Alive(_h2) ? 1 : 0))); // 1651
            Mark((ushort)(1660 + Lemon.Tween.KillAll(gameObject))); // 1661
            gameObject.Destroy();
        }
    }
}

/// <summary>M6a 批② T5 验收（typeId 16）：存档分档全 API 面。帧1 三档写入（含
/// settings 版本键 + meta 收集条目键约定示范 + 越界 chan 落 slot）→ 1281；帧2
/// 档间隔离回读（同键不串/默认参 = Slot/越界写入落 slot 可见）→ 1290+ok；
/// 帧自毁。C++ 侧对拍 w.Saves(ch) 原生通道内容。</summary>
public sealed class SaveChanProbeBehaviour : Lemon.LemonBehaviour
{
    private void Mark(ushort id)
        => Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, id, default, default);

    protected override void Update()
    {
        var fc = Lemon.Time.FrameCount;
        if (fc == 1) {
            // settings：版本化 KV（首键 version = 键集结构版本，其余键自由增长）
            Lemon.Save.SetString("version", "1", Lemon.Save.Chan.Settings);
            Lemon.Save.SetString("volume", "0.8", Lemon.Save.Chan.Settings);
            // meta：收集条目约定（col.<条目id>.state / .count）+ 全局统计平键
            Lemon.Save.SetString("vs.best", "77", Lemon.Save.Chan.Meta);
            Lemon.Save.SetString("col.sword.count", "3", Lemon.Save.Chan.Meta);
            Lemon.Save.SetString("col.sword.state", "owned", Lemon.Save.Chan.Meta);
            // slot：局内进度（默认参同型）
            Lemon.Save.SetString("run.kills", "5");
            // 越界 chan：引擎红字一次 + 落 slot（ClampSaveChannel 钳位）
            Lemon.Save.SetString("bad.chan", "x", (Lemon.Save.Chan)99);
            Mark(1281);
        } else if (fc == 2) {
            bool ok = Lemon.Save.GetString("volume", Lemon.Save.Chan.Settings) == "0.8"
                   && Lemon.Save.GetString("version", Lemon.Save.Chan.Settings) == "1"
                   && Lemon.Save.GetString("vs.best", Lemon.Save.Chan.Meta) == "77"
                   && Lemon.Save.GetString("col.sword.count", Lemon.Save.Chan.Meta) == "3"
                   && Lemon.Save.GetString("run.kills") == "5" // 默认参 = Slot
                   && Lemon.Save.HasKey("bad.chan")           // 越界回落 slot 后可见
                   && !Lemon.Save.HasKey("volume")            // settings 键不漏进 slot
                   && !Lemon.Save.HasKey("volume", Lemon.Save.Chan.Meta)
                   && !Lemon.Save.HasKey("run.kills", Lemon.Save.Chan.Meta);
            Mark((ushort)(1290 + (ok ? 1 : 0)));
            Lemon.Ui.Set("svch", ok ? "ok" : "bad"); // RtUi 回读（C++ 侧第二证）
        } else if (fc == 3) {
            gameObject.Destroy();
        }
    }
}

/// <summary>M6b 批③c（typeId 17）：Lemon.UI ops 全链验收（编辑器 --smoke-uirml
/// --script 装配）。帧1 = UiRefill()（Show/SetText/SetItems×2/SetClass + Apply →
/// 引擎克隆渲染）；帧2 = UiDedupProbe()（批③c-2 同值去重——script-tests ② 恰
/// 2 op 断言）；此后常驻——帧 100/140 热重载触发 DocumentReloaded → 静态订阅
/// 重灌（M2 契约）。事件计数（合成点击 cards/opt0 → Click）经静态订阅写 RtUi
/// "uiev"（c点击数r重裝数），C++ 侧终帧断言 c≥1。</summary>
public sealed class UiProbeBehaviour : Lemon.LemonBehaviour
{
    protected override void Update()
    {
        if (Lemon.Time.FrameCount == 1) GameMain.UiRefill();
        else if (Lemon.Time.FrameCount == 2) GameMain.UiDedupProbe();
        // 常驻到会话尾（重灌回调依赖静态订阅，本体仅首两帧播种）
    }
}

/// <summary>M6c 批②（typeId 18）：Lemon.Audio 全 API 验收（script-tests TestAudioSdk
/// 装配——宿主注册静音引擎 + guid 0x1111 单 clip + resolver）。帧1 = Play/PlayAt
/// 返回非零 + 坏 guid 返 0 + PlayBgm 受理（引擎侧对拍 bgm 槽）；帧2 = Stop 真值 +
/// MasterVolume 写 + SetGroupVolume 写（#23 首覆盖）+ StopBgm(0) 硬切；帧3 = 二次
/// Stop 假 + MasterVolume 读回 + Paused 置真 + 全局暂停下 Bgm 循环挂起态出生
///（引擎侧对拍 pausedStaged/组音量/挂起占槽计数——#34：此前 true→false 连写净零
/// 效果无断言）；帧4 = Paused 复位 + StopAll 清场 + 自毁。事件号段 1500..1559
///（review 2026-10-02 #22：原 1300..1307 与 AnimFx 1300/1400 撞段且 mark3 无上界
///——迁 1500 段与 Tween 1600/Ui 1281 段互不重叠）。C++ 侧断言 ComputeStateHash
/// 跨帧不变（音频调用零哈希面反例——零重录纪律机械证据）。</summary>
public sealed class AudioProbeBehaviour : Lemon.LemonBehaviour
{
    private const string Clip = "0000000000001111"; // 宿主侧注册的 guid（16 位 hex）
    private uint played_;
    private uint pausedLoop_;

    private void Mark(ushort id)
        => Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, id, default, default);

    protected override void Update()
    {
        var fc = Lemon.Time.FrameCount;
        if (fc == 1) {
            played_ = Lemon.Audio.Play(Clip, 0.5f);
            var at = Lemon.Audio.PlayAt(Clip, new Lemon.Vec2(300f, 0f), 0.8f,
                                        Lemon.AudioGroup.Sfx, 256f, 1024f);
            var bad = Lemon.Audio.Play("nothex"); // 坏 guid：TryParse 失败 = 0，不崩
            Lemon.Audio.PlayBgm(Clip, 0.55f, 0.5f); // D4 交叉淡出参（受理经引擎侧槽位对拍）
            Mark((ushort)(1500 + (played_ != 0 ? 1 : 0) + (at != 0 ? 2 : 0)
                          + (bad == 0 ? 4 : 0)));
        } else if (fc == 2) {
            Lemon.Audio.MasterVolume = 0.5f; // D6 写（staging——当帧提交期落地引擎）
            Lemon.Audio.SetGroupVolume(Lemon.AudioGroup.Bgm, 0.25f); // #23：组音量桥首覆盖
            var stopped = Lemon.Audio.Stop(played_);     // 已提交声部：真
            Lemon.Audio.StopBgm(0f);                     // 硬切（D4 fadeSec=0）
            Mark((ushort)(1520 + (stopped ? 1 : 0)));
        } else if (fc == 3) {
            var mget = Lemon.Audio.MasterVolume == 0.5f; // 上帧提交已落地（set 异步
                                                         // 语义：同帧写读 = 旧值）
            var stoppedAgain = Lemon.Audio.Stop(played_); // 上帧已停：假（条目已回收）
            Lemon.Audio.Paused = true; // #34：留置可观测（C# staging→命令落地链）
            pausedLoop_ = Lemon.Audio.Play(Clip, 1f, Lemon.AudioGroup.Bgm, 0f,
                                           true); // Bgm 循环：全局暂停下挂起态出生
            Mark((ushort)(1540 + (stoppedAgain ? 0 : 1) + (mget ? 2 : 0)
                          + (pausedLoop_ != 0 ? 4 : 0)));
        } else if (fc == 4) {
            var pget = Lemon.Audio.Paused; // #71：getter 首覆盖——上帧提交已落地
                                           //（引擎 pausedAll = true；staging 语义同帧写读旧值）
            Mark((ushort)(1552 + (pget ? 1 : 0)));
            Lemon.Audio.Paused = false; // 复位（引擎侧对拍旗清 + 挂起声部可解）
            Lemon.Audio.StopAll();
            gameObject.Destroy();
        }
    }
}

/// <summary>M7c 批①（typeId 19）：Lemon.Fx 表现升级全 API 面（script-tests
/// TestFxSdk 装配——FxStyle 动效（scale/life/drift/Pop 曲线）、贴图血条
/// FxBarSkin（假 guid 走白精灵降级不炸）、Crit/Miss 糖。帧1 = 新参数全开
/// 全家桶；帧2 = 自毁。事件号段 1700..1719（Audio 1500 / Tween 1600 互不重叠）。
/// C++ 侧断言 ComputeStateHash 跨帧不变——"Fx 表现层永不入回放"机械反例
///（M6a 批① 通道语义在升级面扩张后仍锁死）。</summary>
public sealed class FxProbeBehaviour : Lemon.LemonBehaviour
{
    private void Mark(ushort id)
        => Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, id, default, default);

    protected override void Update()
    {
        var fc = Lemon.Time.FrameCount;
        if (fc == 1) {
            // 动效全参：Pop 曲线 + 缩放 + 寿命覆盖 + 漂移
            Lemon.Fx.Text("2333", new Lemon.Vec2(0f, 40f), 0xFF5060F0u,
                          new Lemon.FxStyle(1.2f, 1.0f, 20f, Lemon.FxCurve.Pop));
            Lemon.Fx.Crit("暴击 233", new Lemon.Vec2(0f, 60f));   // 中文 + Pop 糖
            Lemon.Fx.Miss(new Lemon.Vec2(0f, 20f));                // 闪避糖
            // 旧签名并存（向后兼容面；同实体先写——skin 版后写为最终态，通道
            // 键控覆写语义顺带被锁）
            Lemon.Fx.Text("legacy", new Lemon.Vec2(0f, 80f));
            Lemon.Fx.Bar(gameObject, 0.5f, 0xFF30B0F0u, 32f);
            // 贴图血条：假 guid → 桥内解析 0 = 白精灵路径（降级不炸）；延迟条 + 高度
            Lemon.Fx.Bar(gameObject, 0.6f, 0xFF30B0F0u, 40f,
                         new Lemon.FxBarSkin("0000000000000099", "0000000000000099",
                                             0xFFE0F0F0u, 6f));
            Mark(1701);
        } else if (fc == 2) {
            gameObject.Destroy();
        }
    }
}

/// <summary>M7c 批⑦：SceneManager 全链探针（typeId 20；script-tests TestSceneSdk
/// 消费）。帧分段：1 初始查询面 / 2 自标 DDOL / 3 路径式 LoadScene / 4 首跳断言
///（事件序 + 时序 = 事件先于本帧 Update 可见）+ stem 式二跳 / 5 二跳断言 + 同名
/// 重装 / 6 重装断言（新句柄）+ 坏名红字拒 / 7 拒后不变 + Additive 红字拒 / 8 拒后
/// 不变 + 四跳 / 9 终态（事件 12 条全序 + DDOL 幸存四跳）。Mark = 断言全过才推。</summary>
public sealed class SceneProbeBehaviour : Lemon.LemonBehaviour
{
    private int _handleA; // 首跳句柄缓存（同名重装 = 新句柄断言面）

    private void Mark(ushort id)
        => Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, id, default, default);

    private static string LogAt(int i) => i < GameMain.SceneLog.Count ? GameMain.SceneLog[i] : "";

    protected override void Update()
    {
        var fc = Lemon.Time.FrameCount;
        var log = GameMain.SceneLog;
        if (fc == 1) {
            log.Clear(); // 进程内多测试共域——本测试起点清零
            var act = Lemon.SceneManager.GetActiveScene();
            bool ok = Lemon.SceneManager.sceneCount == 1 && act.isValid && act.name == "Main" &&
                      act.path == "Scenes/Main.scene" && act.isLoaded &&
                      Lemon.SceneManager.GetSceneByName("Main").isValid &&
                      !Lemon.SceneManager.GetSceneByName("Nope").isValid &&
                      !Lemon.SceneManager.GetSceneByPath("Scenes/Nope.scene").isValid &&
                      Lemon.SceneManager.GetSceneAt(0).isValid &&
                      !Lemon.SceneManager.GetSceneAt(1).isValid;
            if (ok) Mark(1801);
        } else if (fc == 2) {
            Lemon.LemonBehaviour.DontDestroyOnLoad(gameObject); // D7 静态落点 + 根位标记
            Mark(1802);
        } else if (fc == 3) {
            Lemon.SceneManager.LoadScene("Scenes/Grass.scene"); // D4 ① 路径式
            Mark(1803);
        } else if (fc == 4) {
            // 首跳已执行（协议⑤：Unloaded → Loaded → ActiveChanged 三条在本帧
            // Essential 内推毕——Update 此刻可见 = 时序断言本体）
            var act = Lemon.SceneManager.GetActiveScene();
            _handleA = act.Handle;
            bool ok = log.Count == 3 && LogAt(0) == "U:Main:1:1" &&
                      LogAt(1) == "L:Grass:Scenes/Grass.scene:Single" &&
                      LogAt(2) == "A:Main>Grass" &&
                      Lemon.SceneManager.sceneCount == 1 && act.name == "Grass";
            if (ok) Mark(1804);
            Lemon.SceneManager.LoadScene("Volcano"); // D4 ② 唯一 stem 式
        } else if (fc == 5) {
            var act = Lemon.SceneManager.GetActiveScene();
            bool ok = log.Count == 6 && LogAt(3) == "U:Grass:1:1" &&
                      LogAt(4) == "L:Volcano:Scenes/Volcano.scene:Single" &&
                      LogAt(5) == "A:Grass>Volcano" && act.name == "Volcano" &&
                      act.Handle != _handleA; // 每载一档新句柄
            if (ok) Mark(1805);
            Lemon.SceneManager.LoadScene("Grass"); // 同名重装
        } else if (fc == 6) {
            var act = Lemon.SceneManager.GetActiveScene();
            bool ok = log.Count == 9 && LogAt(8) == "A:Volcano>Grass" &&
                      act.name == "Grass" && act.Handle != _handleA; // 重装不发旧句柄
            if (ok) Mark(1806);
            Lemon.SceneManager.LoadScene("Nowhere"); // 响亮失败：不应入队
        } else if (fc == 7) {
            bool ok = log.Count == 9 &&
                      Lemon.SceneManager.GetActiveScene().name == "Grass"; // 世界不动
            if (ok) Mark(1807);
            Lemon.SceneManager.LoadScene("Cave", Lemon.LoadSceneMode.Additive); // 红字拒
        } else if (fc == 8) {
            bool ok = log.Count == 9 &&
                      Lemon.SceneManager.GetActiveScene().name == "Grass"; // 仍不动
            if (ok) Mark(1808);
            Lemon.SceneManager.LoadScene("Cave"); // 四跳
        } else if (fc == 9) {
            var act = Lemon.SceneManager.GetActiveScene();
            bool ok = log.Count == 12 && LogAt(9) == "U:Grass:1:1" &&
                      LogAt(10) == "L:Cave:Scenes/Cave.scene:Single" &&
                      LogAt(11) == "A:Grass>Cave" && act.name == "Cave" &&
                      Lemon.SceneManager.sceneCount == 1 &&
                      Lemon.SceneManager.GetSceneAt(0).name == "Cave" &&
                      Lemon.SceneManager.GetSceneByName("Cave").rootCount >= 1;
            // DDOL 自身跨四跳存活：Update 仍在跑 + gameObject 句柄非零
            if (ok && gameObject.Entity.Id != 0) Mark(1809);
        }
    }
}

// M7c 批⑧：LoadSceneAsync 全 API 面探针（typeId 21，表尾注册）。分段断言（按
// Time.FrameCount，Mark 1851..1861）：默认直通激活 + progress 契约 + 门控 0.9
// 封顶/开门激活 + await 域线程续跑（completed 晚于 sceneLoaded 的全序）+ 单槽
// 取代（被取代 op completed 不推）+ Additive/坏名无效 op。引擎面对拍在 C++ 侧
//（TestSceneAsyncSdk：档案数/零孤组/终态 active）。
public sealed class AsyncSceneProbeBehaviour : Lemon.LemonBehaviour
{
    private int _c1, _c2, _c4, _c5;          // 各 op completed 计数（恰一次断言面）
    private Lemon.AsyncSceneLoad _gateOp;     // 门控跳句柄（跨帧开门/查询）
    private Lemon.AsyncSceneLoad _replOp;     // 被取代跳句柄（completed 恒 0 断言面）
    private bool _awaitResumed;
    private int _awaitResumedFc = -1;

    private void Mark(ushort id)
        => Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, id, default, default);

    private static string LogAt(int i) => i < GameMain.SceneLog.Count ? GameMain.SceneLog[i] : "";

    private async void AwaitLoad(string scene)
    {
        await Lemon.SceneManager.LoadSceneAsync(scene); // 自定义 awaiter：域线程
        _awaitResumed = true;                           // 同步续跑（激活 Essential 内）
        _awaitResumedFc = Lemon.Time.FrameCount;        //（= 上一帧号——Advance 后于此）
        GameMain.SceneLog.Add("C:" + scene);            // 续跑先于 completed 订阅族
    }

    protected override void Update()
    {
        var fc = Lemon.Time.FrameCount;
        var log = GameMain.SceneLog;
        const float eps = 1e-5f;
        if (fc == 1) {
            log.Clear(); // 进程内多测试共域——本测试起点清零
            Lemon.LemonBehaviour.DontDestroyOnLoad(gameObject); // 探针跨场幸存
            var op = Lemon.SceneManager.LoadSceneAsync("Volcano");
            op.completed += _ => { _c1++; GameMain.SceneLog.Add("C:Volcano"); };
            bool ok = op.isValid && !op.isDone && op.progress < eps &&
                      op.allowSceneActivation; // 默认开门
            if (ok) Mark(1851);
        } else if (fc == 2) {
            // fc2 Essential 已激活（小档一帧效）——契约四件套 + completed 晚于
            // sceneLoaded/activeSceneChanged 的全序（log 尾 = C:）
            var act = Lemon.SceneManager.GetActiveScene();
            bool ok = act.name == "Volcano" && log.Count == 4 &&
                      LogAt(0) == "U:Main:1:1" &&
                      LogAt(1) == "L:Volcano:Scenes/Volcano.scene:Single" &&
                      LogAt(2) == "A:Main>Volcano" &&
                      LogAt(3) == "C:Volcano" && _c1 == 1;
            if (ok) Mark(1852);
        } else if (fc == 3) {
            _gateOp = Lemon.SceneManager.LoadSceneAsync("Grass");
            _gateOp.allowSceneActivation = false; // 门控变体（setter → native + 镜像）
            _gateOp.completed += _ => { _c2++; GameMain.SceneLog.Add("C:Grass"); };
            if (_gateOp.isValid && !_gateOp.allowSceneActivation) Mark(1853);
        } else if (fc == 4) {
            // 门关：预备毕停 0.9、isDone 未置、世界不动（log 无新增）、completed 未推
            var act = Lemon.SceneManager.GetActiveScene();
            bool ok = act.name == "Volcano" && log.Count == 4 && _c2 == 0 &&
                      !_gateOp.isDone && _gateOp.progress >= 0.9f - eps &&
                      _gateOp.progress <= 0.9f + eps;
            if (ok) Mark(1854);
        } else if (fc == 5) {
            _gateOp.allowSceneActivation = true; // 开门 → 下一 Essential 激活
            if (_gateOp.allowSceneActivation) Mark(1855);
        } else if (fc == 6) {
            // 开门后终态：isDone/1.0/completed 恰一次 + await 变体发起
            var act = Lemon.SceneManager.GetActiveScene();
            bool ok = act.name == "Grass" && _gateOp.isDone &&
                      _gateOp.progress >= 1.0f - eps && _c2 == 1 &&
                      log.Count == 8 && LogAt(7) == "C:Grass";
            if (ok) Mark(1856);
            AwaitLoad("Cave");
        } else if (fc == 7) {
            // await 续跑点：fc7 Essential（SceneSwitch #18）激活内联续跑——先于
            // 本帧 #15 Time.Advance ⇒ 续跑点读到的 FrameCount 仍是 6（上一帧号）。
            // "== 6" 即"激活帧内、Update 前续跑"的时序证明（无线程池跳 Hop）
            var act = Lemon.SceneManager.GetActiveScene();
            bool ok = _awaitResumed && _awaitResumedFc == 6 && act.name == "Cave" &&
                      log.Count == 12 && LogAt(11) == "C:Cave";
            if (ok) Mark(1857);
        } else if (fc == 8) {
            _replOp = Lemon.SceneManager.LoadSceneAsync("Volcano");
            _replOp.allowSceneActivation = false; // 卡门——给取代语义制造在途
            _replOp.completed += _ => { _c4++; GameMain.SceneLog.Add("C:Volcano"); };
            if (_replOp.isValid) Mark(1858);
        } else if (fc == 9) {
            var op5 = Lemon.SceneManager.LoadSceneAsync("Cave"); // 取代 _replOp（引擎 WARN）
            op5.completed += _ => { _c5++; GameMain.SceneLog.Add("C:Cave"); };
            if (op5.isValid) Mark(1859);
        } else if (fc == 10) {
            // 取代语义：被取代 op 的 completed 不推（_c4 恒 0——订阅挂在被取代
            // opId 的注册表项上，取消即弃）；胜者正常终态恰一次
            var act = Lemon.SceneManager.GetActiveScene();
            bool ok = act.name == "Cave" && _c4 == 0 && _c5 == 1 && log.Count == 16 &&
                      LogAt(15) == "C:Cave";
            if (ok) Mark(1860);
        } else if (fc == 11) {
            // 红字面：Additive = 无效 op；坏名 = 无效 op（世界不动、零事件）
            var opAdd = Lemon.SceneManager.LoadSceneAsync("Volcano", Lemon.LoadSceneMode.Additive);
            var opBad = Lemon.SceneManager.LoadSceneAsync("Nowhere");
            var act = Lemon.SceneManager.GetActiveScene();
            bool ok = !opAdd.isValid && !opBad.isValid && act.name == "Cave" &&
                      log.Count == 16;
            if (ok) Mark(1861);
        }
    }
}

/// <summary>批⑪ H1（review 2026-10-09 #H1）：失效实体句柄边界验收（typeId 22，表尾
/// 注册同上约定）。帧1 Spawn target（真实句柄）；帧2 Destroy（op1）；帧3 起 target
/// 已死（帧3 Essential 应用 op1 + #17 提交，版本即失效）——对 stale 句柄三连：
/// SetComponent&lt;Velocity&gt;（vtable write 闸 #1）/ AddComponent&lt;Velocity&gt;（op2 闸
/// #2）/ AddComponent 脚本分路（op4 → AttachBehaviour 闸 #3）——D1 口径 = 红字
/// WARN + 默认值/丢弃，不炸不注幽灵；次帧（帧4）报健康标记后自毁。C++ 侧
/// （TestStaleHandleSdk）断言标记序 + 场景无幽灵（Velocity/ScriptBox/
/// Transform2D 视图计数终局全零——无闸时幽灵恰好卡在这三处且永不清除）。
/// 事件号 1871-1874（b11a review F1：原 1801-1804 与 SceneProbe 1800-1819 段
/// 撞号——main.cpp 既有区间汇 1800≤user&lt;1820 会串号）。</summary>
public sealed class StaleHandleProbeBehaviour : Lemon.LemonBehaviour
{
    private Lemon.GameObject _target;
    private int _staleAt;

    private void Mark(ushort id)
        => Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, id, default, default);

    protected override void Update()
    {
        var fc = Lemon.Time.FrameCount;
        if (fc == 1) {
            _target = Lemon.Instantiate.Spawn(0, new Lemon.Vec2(3f, 3f));
            if (_target.Entity.Id != 0) Mark(1871); // b11a review F3：Spawn 破产 = 无标记 = 红
        } else if (fc == 2) {
            _target.Destroy(); // op1（真实句柄）→ 帧首 Essential 应用 + #17 提交
            Mark(1872);
        } else if (_staleAt == 0 && !_target.Alive) {
            var v = new Lemon.Interop.Velocity();
            v.V = new Lemon.Vec2(7f, 0f);
            _target.SetComponent(v); // 闸 #1：NativeWrite（vtable 直写路径）
            _target.AddComponent<Lemon.Interop.Velocity>(); // 闸 #2：op2 AddComponent
            _target.AddComponent<StaleHandleProbeBehaviour>(); // 闸 #3：op4 AttachScript
            _staleAt = (int)fc;
            Mark(1873);
        } else if (_staleAt != 0) {
            Mark(1874); // 三连后仍健康（无异常穿透/无崩溃）
            gameObject.Destroy();
        }
    }
}


// ---- 批⑪ R-a1（b11c review）：多槽销毁序对拍 ----------------------------------
// 实体挂 A(typeId 小)/B(typeId 大) 两脚本，销毁时 OnDestroy 事件到达序必须
// A→B（槽注册序升序，与 M12 索引化前的全扫实现逐位同构）。
public sealed class MultiSlotOrderProbeA : Lemon.LemonBehaviour
{
    protected override void OnDestroy()
        => Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, 1881, default, default);
}

public sealed class MultiSlotOrderProbeB : Lemon.LemonBehaviour
{
    protected override void OnDestroy()
        => Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, 1882, default, default);
}

public sealed class MultiSlotOrderDriver : Lemon.LemonBehaviour
{
    private Lemon.GameObject _target;
    private int _destroyAt;

    protected override void Update()
    {
        var fc = Lemon.Time.FrameCount;
        if (fc == 1) {
            _target = Lemon.Instantiate.Spawn(0, new Lemon.Vec2(5f, 5f));
            _target.AddComponent<MultiSlotOrderProbeA>(); // op4（typeId 小，槽 0）
            _target.AddComponent<MultiSlotOrderProbeB>(); // op4（typeId 大，槽 1）
        } else if (fc == 2 && _destroyAt == 0) {
            _target.Destroy(); // op1 → 批量销毁段 → DetachBatch → OnDestroy×2
            _destroyAt = (int)fc;
        } else if (_destroyAt != 0) {
            gameObject.Destroy();
        }
    }
}

/// <summary>M8 批①（typeId 26）：Light2D/BlobShadow2D 数据面全链（script-tests
/// TestLightSdk 装配——门面 Add/Get/Set/Remove + op2/op3 结构命令 + C++ emplace
/// 默认值对拍 + 镜像默认值坑实证）。帧1 = Add 两组件（结构命令，帧首应用）；
/// 帧2 = 读回 C++ 默认（Type=Point/Color 白/Flags 启用——C# default 零值三坑的
/// 反面证据）+ SetComponent 显式整写（Spot/染色/强度 + blob 四字段，坑规避示范）；
/// 帧3 = 读回持久化 + RemoveComponent&lt;Light2D&gt;；帧4 = TryGet 假 + 自毁。
/// 事件号段 1900..1919（Audio 1500 / Fx 1700 / Stale 1871 / MultiSlot 1881 互不
/// 重叠）。C++ 侧断言 ComputeStateHash 随光照数据入流出哈希（加组件必重录口径
/// 的桥侧证据，ADR-019 后果与风险）+ 引擎池对拍 + 销毁后回空场基准。
/// M8 批③ 扩（自毁挪帧11）：帧4 = Lighting.BlobShadow.SetOpacity（在场即时写）
/// + Lighting.SetGlobalAmbient 首拍 false（灯已被帧3 移除 → op2 暂存实证）；
/// 帧5 = SetGlobalAmbient 第二拍落地（Global/暖色/启用三坑正面解法）+ Enable/
/// Disable/Toggle/IsEnabled + DayNight 双补间发启；帧10 = 昼夜落地（intensity
/// 0.4→0.8 + color 补变——可回放流证据）。</summary>
public sealed class LightProbeBehaviour : Lemon.LemonBehaviour
{
    private void Mark(ushort id)
        => Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, id, default, default);

    protected override void Update()
    {
        var fc = Lemon.Time.FrameCount;
        if (fc == 1) {
            gameObject.AddComponent<Light2D>();
            gameObject.AddComponent<BlobShadow2D>();
            Mark(1900);
        } else if (fc == 2) {
            bool cppDefaults = gameObject.TryGetComponent(out Light2D l)
                && l.Type == 1 /*Point：C++ 默认，非 C# default 0(Global)*/
                && l.Color == 0xFFFFFFFFu
                && (l.Flags & 1) != 0;
            bool blobDefaults = gameObject.TryGetComponent(out BlobShadow2D b0)
                && b0.Radius == 32f && b0.Aspect == 1f && b0.Opacity == 0.5f;
            // 整写显式置 Type/Color/Flags——镜像默认值坑规避（漏置 = Global/透明黑/禁用）
            l.Type = 2; l.Blend = 1; l.Color = 0x66AAFFFFu;
            l.Intensity = 2.5f; l.Flags = 1;
            gameObject.SetComponent(l);
            b0.Radius = 48f; b0.Aspect = 1.5f; b0.Opacity = 0.75f;
            gameObject.SetComponent(b0);
            Mark((ushort)(1910 + (cppDefaults ? 1 : 0) + (blobDefaults ? 2 : 0)));
        } else if (fc == 3) {
            bool landed = gameObject.TryGetComponent(out Light2D l2)
                && l2.Type == 2 && l2.Color == 0x66AAFFFFu && l2.Intensity == 2.5f
                && gameObject.TryGetComponent(out BlobShadow2D b2) && b2.Radius == 48f;
            bool removed = gameObject.RemoveComponent<Light2D>(); // op3，帧首应用
            Mark((ushort)(1912 + (landed ? 1 : 0) + (removed ? 2 : 0)));
        } else if (fc == 4) {
            // 批③：BlobShadow.SetOpacity 在场即时写；SetGlobalAmbient 首拍 = false
            //（灯已被帧3 移除 → AddComponent 走 op2 暂存，值本 tick 不落——语义实证）
            bool blobSet = Lemon.Lighting.BlobShadow.SetOpacity(gameObject, 0.25f);
            bool firstBeatStaged = !Lemon.Lighting.SetGlobalAmbient(
                gameObject, Lemon.Lighting.Rgba(255, 244, 214), 0.4f);
            Mark((ushort)(1914 + (blobSet ? 1 : 0) + (firstBeatStaged ? 2 : 0)));
        } else if (fc == 5) {
            // 批③：第二拍整写落地 + 开关位翻转 + 昼夜双补间发启（1s = 帧6-9 各 0.25）
            bool secondBeat = Lemon.Lighting.SetGlobalAmbient(
                gameObject, Lemon.Lighting.Rgba(255, 244, 214), 0.4f);
            bool ambientLanded = secondBeat && gameObject.TryGetComponent(out Light2D ga)
                && ga.Type == 0 /*Global*/ && ga.Color == Lemon.Lighting.Rgba(255, 244, 214)
                && ga.Intensity == 0.4f && (ga.Flags & Lemon.Lighting.Enabled) != 0;
            // Disable 返回操作后启用态（false = 已禁用，幂等查询语义非成功布尔）
            bool toggled = !Lemon.Lighting.Disable(gameObject)
                           && !Lemon.Lighting.IsEnabled(gameObject)
                           && Lemon.Lighting.Toggle(gameObject)
                           && Lemon.Lighting.IsEnabled(gameObject);
            Lemon.Lighting.DayNight(gameObject, Lemon.Lighting.Rgba(120, 140, 255), 0.8f,
                                   1.0f);
            Mark((ushort)(1916 + (ambientLanded ? 1 : 0) + (toggled ? 2 : 0)));
        } else if (fc == 10) {
            // 昼夜落地：双补间完（发启帧5 起四拍 0.25s——TweenSystem 逐帧同拍推进，
            // 帧8 恰满 1.0s 终值写入，本帧读即到位——color 字节通道插值精确到值）
            bool dayNight = gameObject.TryGetComponent(out Light2D dn)
                            && dn.Intensity > 0.79f && dn.Intensity < 0.81f
                            && dn.Color == Lemon.Lighting.Rgba(120, 140, 255);
            Mark((ushort)(1918 + (dayNight ? 1 : 0)));
        } else if (fc == 11) {
            gameObject.Destroy();
        }
    }
}

/// <summary>M8 批⑬（typeId 27）：帧事件注册表桥验收（script-tests
/// TestAnimEventBridge）。C++ 侧预注入 anim-events.tab 夹具（probe-hit=7 /
/// probe-other=9）。帧1：Define 对账（命中 true / 未注册 false = 启动红字面，
/// stderr 可见）+ OnFrame 双路径订阅（实例助手 = 自动退订面；Anim.OnFrame 静态 =
/// 域级，本探针自毁后无后续 AnimFrame 推送 = 恒哑）；帧2 C++ 推
/// AnimFrame(user=7, src=本实体) → 双回调（分发在 Update 后——计数中报放帧3）；
/// 帧3 前推错 id/错实体 → 零触发；帧4 终报 + Custom 1360 + 自毁。</summary>
public sealed class AnimEventProbeBehaviour : Lemon.LemonBehaviour
{
    private int _inst;
    private static int _static;
    private int _msg;    // ⑬c：带载荷重载（OnFrame(name, Action<GameEventMsg>)）
    private float _p1;   // ⑬c：载荷值（payload[1]）

    protected override void Update()
    {
        var fc = Lemon.Time.FrameCount;
        if (fc == 1) {
            bool hit = Lemon.AnimEvents.Define("probe-hit");
            bool miss = Lemon.AnimEvents.Define("definitely-missing"); // 红字（stderr）
            Lemon.Ui.Set("animreg", $"d{(hit ? 1 : 0)} m{(miss ? 1 : 0)}", -1f);
            OnFrame("probe-hit", () => { _inst++; });                       // 实例级（推荐）
            Lemon.Anim.OnFrame(gameObject, "probe-hit", () => { _static++; }); // 静态
            OnFrame("probe-hit", m => { _msg++; _p1 = m.P1; });            // ⑬c 带 msg
            OnFrame("definitely-missing", () => { _inst += 100; }); // 挂空：永不触发
        } else if (fc == 3) {
            Lemon.Ui.Set("animreg-hits", $"{_inst}|{_static}", -1f);
        } else if (fc == 4) {
            Lemon.Ui.Set("animreg-final", $"{_inst}|{_static}", -1f);
            // ⑬c：带载荷重载命中 + P1 载荷读数（×10 整数化免文化漂移）
            Lemon.Ui.Set("animreg-msg", $"{_msg}|{(int)(_p1 * 10f)}", -1f);
            Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, 1360, default, default);
            gameObject.Destroy();
        }
    }
}

/// <summary>M8 ⑮c（typeId 28）：IsFinished 直读 ended 镜像验收（script-tests
/// TestAnimFinishedSdk）。管线不含 AnimatorSystem——C++ 帧间直接改 Animator2D.ended
/// 模拟引擎置位（Once 段钳 total = 1 / Play 切段归零 = 0）。帧1 loop 段 ended=0 →
/// IsFinished false → 1570；帧2（C++ 注入 ended=1）→ true → 1571；帧3
/// Anim.Play 切段 → SDK 写 ended=0 → false → 1572 后自毁。</summary>
public sealed class AnimFinishedProbeBehaviour : Lemon.LemonBehaviour
{
    private const uint kHit = 0x88;

    protected override void Update()
    {
        var fc = Lemon.Time.FrameCount;
        if (fc == 1) {
            // loop 段（ended 语义使然恒 false——C++ 初始 ended=0）
            Lemon.Events.Push(Lemon.Interop.GameEvent.Custom,
                (ushort)(1570 + (Lemon.Anim.IsFinished(gameObject) ? 1 : 0)),
                default, default);
        } else if (fc == 2) {
            // C++ 已注入 ended=1（模拟 Once 段钳 total 置位）；期望 true → 1571
            Lemon.Events.Push(Lemon.Interop.GameEvent.Custom,
                (ushort)(Lemon.Anim.IsFinished(gameObject) ? 1571 : 1573),
                default, default);
        } else if (fc == 3) {
            Lemon.Anim.Play(gameObject, kHit, false); // 切段 → SDK 写 ended=0（帧末落地）
        } else if (fc == 4) {
            // 写已落地（Native.Write 帧末应用——同帧读回是旧值，探针读挪一帧）；
            // 期望 false → 1572
            Lemon.Events.Push(Lemon.Interop.GameEvent.Custom,
                (ushort)(Lemon.Anim.IsFinished(gameObject) ? 1574 : 1572),
                default, default);
            gameObject.Destroy();
        }
    }
}

// ---- M8.5 批①（ADR-020）：字段元数据协议探针 ----
// 事件号段 2100..2108（Audio 1500 / AnimEvent 1570 / Fx 1700 / Scene 1800 / Stale
// 1871 / MultiSlot 1881 / Light 1900 互不撞段）。Awake 逐字段报值 = attach_ex
// 「Awake 前落值」时序契约（D5）的机械证——C++ 侧对带值/空值/旧路径三实例逐位断言：
//   2100 Speed(p0) / 2101 Mode 下标(p0) / 2102 Flag(p0) / 2103 Count(p0) /
//   2104 Id(userArg) / 2105 Eps(p0) / 2106 Label(UTF-8 字节数 p0 + FNV64 userArg) /
//   2107 Dir(p0,p1) / 2108 Tint(userArg)。值全取二进制精确表示。
// NotExposedField 无 [ShowInInspector] = opt-in（D1）的 manifest 缺席对照。
public enum ProbeTargetMode { First = 0, Strong = 1, Close = 2 }

public sealed class FieldMetaProbeBehaviour : Lemon.LemonBehaviour
{
    [ShowInInspector, Range(0f, 500f)] public float Speed = 7.5f;
    [ShowInInspector] public ProbeTargetMode Mode = ProbeTargetMode.Strong;
    [ShowInInspector] public bool Flag = true;
    [ShowInInspector] public int Count = -42;
    [ShowInInspector] public uint Id = 0x1234ABCD;
    [ShowInInspector] public double Eps = 0.25;
    [ShowInInspector, Tooltip("HUD 名")] public string Label = "夜战塔";
    [ShowInInspector] public Vec2 Dir = new(3f, -4f);
    [ShowInInspector] public Color Tint = new(0xFFCC8800u);
    // M8.5 批④：资产引用字段（值形态 {"guid":"hex","kind":"prefab"}；Awake 不报——
    // 报值面仍是 2100-2108 九项，AssetRef 经 field_get/attach_ex 在测试侧断言）
    [ShowInInspector, Asset(AssetKind.Prefab)] public AssetRef Blade =
        AssetRef.FromHex("0011223344556677", AssetKind.Prefab);
    public float NotExposedField = 99f; // 对照：不入 manifest、不受 fields JSON 影响

    private static ulong Fnv64(byte[] bytes) // SDK internal 不可见（IVT 仅 Lemon.Entry）——自算
    {
        ulong h = 1469598103934665603ul;
        foreach (var b in bytes) { h ^= b; h *= 1099511628211ul; }
        return h;
    }

    protected override void Awake()
    {
        var t = Lemon.Interop.GameEvent.Custom;
        var none = default(Lemon.Interop.EntityHandle);
        Lemon.Events.Push(t, 2100, none, none, Speed);
        Lemon.Events.Push(t, 2101, none, none, (float)(int)Mode);
        Lemon.Events.Push(t, 2102, none, none, Flag ? 1f : 0f);
        Lemon.Events.Push(t, 2103, none, none, Count);
        Lemon.Events.Push(t, 2104, none, none, userArg: Id);
        Lemon.Events.Push(t, 2105, none, none, (float)Eps);
        var utf8 = System.Text.Encoding.UTF8.GetBytes(Label);
        Lemon.Events.Push(t, 2106, none, none, utf8.Length, userArg: Fnv64(utf8));
        Lemon.Events.Push(t, 2107, none, none, Dir.X, Dir.Y);
        Lemon.Events.Push(t, 2108, none, none, userArg: Tint.Abgr);
    }

    protected override void Update()
    {
        if (Lemon.Time.FrameCount == 2) gameObject.Destroy(); // 报值后自毁（两阶段销毁）
    }
}

/// <summary>M8.5 批④（ADR-020 D7）：AssetRef 类型 + SDK 重载守卫（typeId 30 表尾）。
/// Awake 跑一遍断言集，事件 2111 载荷 = 失败计数（0 = 全过）；随后自毁。守卫口径 =
/// "空/错类目不实例化不播"（运行时路由靠 Kind，静默降级不崩）。</summary>
public sealed class AssetRefProbeBehaviour : Lemon.LemonBehaviour
{
    protected override void Awake()
    {
        int fails = 0;

        // 1) 空引用语义
        AssetRef none = AssetRef.None;
        if (!none.IsNone || none.Guid != 0) fails++;

        // 2) hex 往返（16 位全宽，非截断）
        var blade = AssetRef.FromHex("0011223344556677", AssetKind.Prefab);
        if (blade.IsNone || blade.Guid != 0x0011223344556677ul) fails++;
        if (blade.Hex != "0011223344556677") fails++;
        if (blade.Kind != AssetKind.Prefab) fails++;

        // 3) 坏 hex = 空引用（不抛）
        if (!AssetRef.FromHex("zz").IsNone) fails++;
        if (!AssetRef.FromHex(null).IsNone) fails++;

        // 4) 低 32 位换算（C++ 组件 prefabId 口径的唯一实现）
        if (GuidLow32.Of(blade) != 0x44556677u) fails++;
        if (GuidLow32.Of(none) != 0u) fails++;

        // 5) 相等性（值语义）
        if (blade != AssetRef.FromHex("0011223344556677")) fails++;
        if (blade == new AssetRef(0x0011223344556677ul, AssetKind.Audio)) fails++;

        // 6) 重载守卫：空/错类目 = 无效句柄（不实例化）
        var p = Lemon.Instantiate.Prefab(none, default);
        if (p.Alive) fails++;
        var wrongKind = Lemon.Instantiate.Prefab(new AssetRef(0x1234, AssetKind.Audio), default);
        if (wrongKind.Alive) fails++;
        // 对类目但无资产库（script-tests 无项目）→ 原生返回 0 = 同样无效句柄
        var unbound = Lemon.Instantiate.Prefab(new AssetRef(0x1234, AssetKind.Prefab), default);
        if (unbound.Alive) fails++;

        // 7) 音频重载守卫：空/错类目 = 0（不播）
        if (Lemon.Audio.Play(none) != 0) fails++;
        if (Lemon.Audio.Play(new AssetRef(0x1234, AssetKind.Prefab)) != 0) fails++;

        var t = Lemon.Interop.GameEvent.Custom;
        var h = default(Lemon.Interop.EntityHandle);
        Lemon.Events.Push(t, 2111, h, h, fails);
    }

    protected override void Update()
    {
        if (Lemon.Time.FrameCount == 2) gameObject.Destroy();
    }
}

// ---------------------------------------------------------------------------
// M8.5 评审批⑪：SDK 入口护栏探针（typeId 31）
// 覆盖：#22 StateBag enum 三态（Set<TEnum> 路由/泛型间接白名单拒/基元正常）、
// #75 Events 越界闸（Subscribe 拒/Unsubscribe no-op/ReceivedCount 0/派发不达）、
// #77·83 hex 严格口径（0x 前缀一致/短 hex 拒/GuidOf 收口）、#80 Anim uint 0 闸
//（多帧 ClipId 保持）、#78 await 无效 op 直跑。UI null 归一 + 去重键防碰撞
//（#31/#81）在帧 4 段做（Apply 后由 C++ UiCap 钩子对拍 ops）。
// 终报 = Custom 2210 载荷失败计数（0 = 全过）。
// ---------------------------------------------------------------------------
public sealed class SdkGuardProbeBehaviour : Lemon.LemonBehaviour
{
    enum Mood { Sad = 1, Glad = 2 }

    static bool s_awaitRan;

    // #22 泛型间接面：T 仅 struct 约束 → 编译期绑定 Set<T>（运行期白名单拒 enum）
    static void IndirectSet<T>(Lemon.StateBag bag, string key, in T v) where T : struct
        => bag.Set(key, in v);

    static async void AwaitInvalidProbe()
    {
        await default(Lemon.AsyncSceneLoad); // #78：无效 op（opId=0）应立即直跑
        s_awaitRan = true;
    }

    int _fails;
    bool _badHandlerFired;

    protected override void Awake()
    {
        // ---- #22 StateBag enum 三态 ----
        var bag = new Lemon.StateBag();
        bag.Set("e", Mood.Glad); // 枚举实参 → Set<TEnum> → 转 long 入包
        if (!bag.TryGet("e", out long lv) || lv != 2L) _fails++;
        // 读侧 = 精确类型匹配（装箱 long）：TryGet<int> 不命中是既定语义，不算失败
        IndirectSet(bag, "e2", Mood.Sad); // 泛型间接 → Set<T> → 白名单拒（静默）
        if (bag.Contains("e2")) _fails++;
        bag.Set("i", 5);
        if (!bag.TryGet("i", out int i5) || i5 != 5) _fails++;

        // ---- #75 Events 越界闸 ----
        Lemon.Events.Subscribe((Lemon.Interop.GameEvent)777, _ => _badHandlerFired = true);
        Lemon.Events.Unsubscribe((Lemon.Interop.GameEvent)777, _ => { }); // 越界 no-op 不抛
        if (Lemon.Events.ReceivedCount((Lemon.Interop.GameEvent)999) != 0) _fails++;
        Lemon.Events.Push((Lemon.Interop.GameEvent)777, 0, default, default);
        // 派发后（Update 帧 3）_badHandlerFired 须仍为 false

        // ---- #77/#83 hex 严格口径 ----
        if (Lemon.AssetRef.FromHex("0x0011223344556677").Guid != 0x0011223344556677ul) _fails++;
        if (!Lemon.AssetRef.FromHex("0x").IsNone) _fails++; // "0x" 裸前缀 = 非法
        if (!Lemon.AssetRef.FromHex("0xZZ").IsNone) _fails++;
        if (Lemon.Anim.GuidOf("1A2B") != 0ul) _fails++; // 短 hex 拒（收口前按值收）
        if (Lemon.Anim.GuidOf("0011223344556677") != 0x0011223344556677ul) _fails++;
        if (Lemon.Anim.GuidOf("0xABCD000000001234") != 0xABCD000000001234ul) _fails++;
        if (Lemon.Audio.Play("1A2B") != 0) _fails++; // 短 hex 拒（Audio 同口径收口）

        // ---- #78 await 无效 op ----
        AwaitInvalidProbe();
        if (!s_awaitRan) _fails++; // IsCompleted 口径：同步直跑，调用返回前已置位

        // ---- #80 Anim uint 闸：帧 2 起多帧舞（AddComponent 缓冲 → 落地 → 写 → 验） ----
        gameObject.AddComponent<Lemon.Interop.Transform2D>();
        gameObject.AddComponent<Lemon.Interop.Animator2D>();
    }

    protected override void Update()
    {
        long f = Lemon.Time.FrameCount;
        if (f == 2) {
            Lemon.Anim.Play(gameObject, 0x64u); // 非零 clipId 落地
        } else if (f == 3) {
            if (!gameObject.TryGetComponent<Lemon.Interop.Animator2D>(out var an1) ||
                an1.ClipId != 0x64u) _fails++;
            Lemon.Anim.Play(gameObject, 0u); // 0 = 红字 no-op（闸）
            Lemon.Anim.Queue(gameObject, 0u);
            Lemon.Anim.CrossFade(gameObject, 0u, 0.5f);
            if (_badHandlerFired) _fails++; // 777 派发不达（越界订阅被拒）
        } else if (f == 4) {
            if (!gameObject.TryGetComponent<Lemon.Interop.Animator2D>(out var an2) ||
                an2.ClipId != 0x64u || an2.NextClipId != 0) _fails++; // 三闸全 no-op
            // ---- #31 UI null 归一 + #81 去重键防碰撞 ----
            Lemon.UI.Show(null);                      // A=""
            Lemon.UI.Hide(null);
            Lemon.UI.SetText(null, null, null);       // 不抛，产出空串 op
            Lemon.UI.SetAttr(null, null, null, null);
            Lemon.UI.SetStyle(null, null, null, null);
            Lemon.UI.SetInnerRml(null, null, null);
            Lemon.UI.SetItems(null, null, null, null); // items null → 红字一次 + 无 op
            // 碰撞对：("a","b|c") vs ("a|b","c") 同载荷 "dup"——修前撞键吞第二条
            Lemon.UI.SetText("a", "b|c", "dup");
            Lemon.UI.SetText("a|b", "c", "dup");
            Lemon.UI.Apply();
            Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, 2210,
                              gameObject.Entity, default, _fails);
        } else if (f >= 5) {
            gameObject.Destroy();
        }
    }
}

// ---------------------------------------------------------------------------
// M8.5 评审批⑪：#82 同步 LoadScene 代收清退 + #24 换场事件换域单发（typeId 32）
// Awake：LoadSceneAsync(Grass) 受理 + completed 订阅 + allow 镜像 → 同步
// LoadScene(Main) 受理（引擎取消在途 async）→ 终报 Custom 2211 载荷 =
// SceneManager.PendingAsyncCount（期望 0——修前 completed+镜像残留 = 2）。
// 换场本身触发 Configure 订阅的 sceneLoaded → Custom 2200（#24 钉板）。
// ---------------------------------------------------------------------------
public sealed class AsyncRetireProbeBehaviour : Lemon.LemonBehaviour
{
    protected override void Awake()
    {
        int fails = 0;
        var op = Lemon.SceneManager.LoadSceneAsync("Grass");
        if (!op.isValid) {
            fails = 1; // 未受理（场景源未注册）——测试世界 setup 错，直接报
        } else {
            op.completed += _ => { };        // 注册 completed 订阅（闭包）
            op.allowSceneActivation = false; // 注册 allow 镜像
            Lemon.SceneManager.LoadScene("Main"); // 同步赢 → 引擎取消在途 async
        }
        int residue = Lemon.SceneManager.PendingAsyncCount; // #82 断言面
        if (residue != 0) fails += residue << 4; // 残留数进高位（0 = 清退干净）
        Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, 2211,
                          gameObject.Entity, default, fails);
    }

    protected override void Update()
    {
        if (Lemon.Time.FrameCount >= 2) gameObject.Destroy();
    }
}

// ---------------------------------------------------------------------------
// M8.5 评审批⑬ #27：LoadingScreen 驱动面「写 staging ≠ 生效，Apply 才入列」。
// 帧1 = Show+SetAttr 后故意不 Apply（修复前 LoadingScreenDriver 的旧病形态）；
// 帧2 = SetAttr + Apply（修复形态——积压随批冲刷）。C++ 侧 TestUiSdk 段⑦ 对拍：
// 帧1 拉取零 SetAttr（staging 隔离）、帧2 恰含 SetAttr(load-bar, 73)。
// ---------------------------------------------------------------------------
public sealed class LoadingApplyProbeBehaviour : Lemon.LemonBehaviour
{
    private const string Doc = "Assets/UI/loading.rml";
    private int _frames; // 中途挂载探针——自计帧（全局 FrameCount 不匹配挂载点）

    protected override void Update()
    {
        ++_frames;
        if (_frames == 1) {
            Lemon.UI.Show(Doc);
            Lemon.UI.SetAttr(Doc, "load-bar", "value", "50");
            // 故意不 Apply——阴性对照（staging 不进 ready，宿主拉不到）
        } else if (_frames == 2) {
            Lemon.UI.SetAttr(Doc, "load-bar", "value", "73");
            Lemon.UI.Apply(); // 冲刷帧1 积压 + 本帧写（同键异值不去重，两条皆达）
        } else if (_frames >= 3) {
            gameObject.Destroy(); // 探针自清
        }
    }
}

// ---------------------------------------------------------------------------
// M8.5 评审批⑪ #23：批量系统异常自动禁用的换域复活。Throw 由 Custom 2250 事件
// 置位（C++ 注入）；Beats 每 10 拍推带外类型 40（Custom 计数面零扰动）心跳
//（user 2300，载荷 = Beats）——禁用后冻结、热重载后新域从 0 重涨 = 复活证据。
// 查询 = Transform2D（script-tests 各世界普遍存在——非 Throw 态零副作用：纯
// 计数不写组件不推其他事件）。
// ---------------------------------------------------------------------------
public sealed class FlakyBatchSystem : Lemon.IForEachSystem
{
    public static bool Throw;
    public static int Beats;

    public string Name => "flaky";
    public Lemon.Query Query => Lemon.Query.With<Lemon.Interop.Transform2D>();

    public unsafe void ForEach(ref readonly Lemon.Chunk chunk)
    {
        ++Beats;
        if (Beats % 10 == 0)
            // 带外类型 40（具名域 0..12 之外；DispatchPackets 越界钳安全）——不占
            // Custom 计数面：既有钉板（TestEventBridge 的 receivedFn/badUser 全量
            // 对拍）不被本心跳扰动
            Lemon.Events.Push((Lemon.Interop.GameEvent)40, 2300,
                              default, default, Beats);
        if (Throw) throw new System.InvalidOperationException("flaky#" + Beats);
    }
}

/// <summary>M9 批②：Lemon.Tilemap 查询门面验收（typeId 34，表尾注册同上约定）。
/// M12 批③（ADR-027 D9）：两层夹具——Ground（id 1，碰撞）+ Deco（id 2，装饰层，
/// (1,1) 有瓦 5、其余未画）；C++ 侧（script-tests TestTilemapChannel）预置。
/// M14 批②a（ADR-029 D3）：第三层 Terrain（id 3，地形层，(1,1) 地形 7）。
/// M14 批②b（ADR-029 D11）：C++ 侧预置手绘阻挡位 (1,1)，本探针跑运行时成批写。
/// 输出：has dims L层数 t五格（首层墙/首层地/越界/deco 首层墙格/deco (1,1)）
/// w三格 c格 p格 i三层名解析 g四格（地形已设/未设/越界/普通层 id）b九格（阻挡
/// 写返回值与即时可走性）。
/// 帧1 读全 API 面 → Ui.Set("tmap") + Ui.Set("tmapg") + Ui.Set("tmapb")（三段独立
/// 槽，RtUi 47 字符截断防线）压缩串后自毁；无图场景由同探针二次运行断言降级
///（Info=false / GetTile=-1 / IsWalkable=true 真空可走 / 转换 (-1,-1) 哨兵 / L0 /
/// i000 / 地形 0 / 阻挡写 0）。</summary>
public sealed class TilemapProbeBehaviour : Lemon.LemonBehaviour
{
    protected override void Update()
    {
        if (Lemon.Time.FrameCount != 1) return;
        bool has = Lemon.Tilemap.TryGetInfo(out int w, out int h, out int cell,
                                            out int layerCount);
        int tWall = Lemon.Tilemap.GetTile(2, 0);        // 1（首层）
        int tGround = Lemon.Tilemap.GetTile(0, 0);      // 0（首层）
        int tOob = Lemon.Tilemap.GetTile(-1, 0);        // -1（负格越界）
        int tDecoWall = Lemon.Tilemap.GetTile(2, 0, 2); // -1（Deco 未画哨兵）
        int tDeco = Lemon.Tilemap.GetTile(1, 1, 2);     // 5（Deco 层）
        bool wGround = Lemon.Tilemap.IsWalkable(0, 0);  // true
        bool wWall = Lemon.Tilemap.IsWalkable(2, 0);    // false（solid 合并）
        bool wOutside = Lemon.Tilemap.IsWalkable(4, 0); // false（图外=阻挡）
        Lemon.Tilemap.WorldToCell(80f, 16f, out int cx, out int cy);   // (2,0)
        Lemon.Tilemap.CellToWorld(2, 0, out float px, out float py);   // (80,16) 格中心
        int idGround = Lemon.Tilemap.LayerId("Ground"); // 1
        int idDeco = Lemon.Tilemap.LayerId("Deco");     // 2
        int idMissing = Lemon.Tilemap.LayerId("Nope");  // 0
        // M14 批②a：地形查询四格（已设 / 未设 / 越界 / 普通层 id）
        int gSet = Lemon.Tilemap.GetTerrain(1, 1);        // 7（首个地形层 Terrain）
        int gUnset = Lemon.Tilemap.GetTerrain(0, 0);      // 0（未设置）
        int gOob = Lemon.Tilemap.GetTerrain(-1, 0);       // 0（越界）
        int gPlain = Lemon.Tilemap.GetTerrain(1, 1, 1);   // 0（Ground 是普通瓦片层）
        Lemon.Ui.Set("tmap",
            $"{(has ? 'T' : 'F')} {w}x{h}c{cell} L{layerCount}" +
            $" t{tWall}{tGround}{tOob}{tDecoWall}{tDeco}" +
            $" w{(wGround ? 'T' : 'F')}{(wWall ? 'T' : 'F')}{(wOutside ? 'T' : 'F')}" +
            $" c{cx}{cy} p{(int)px}{(int)py}" +
            $" i{idGround}{idDeco}{idMissing}",
            -1f);
        // RtUi 文本槽 48B 截断（47 字符）——地形段独立一槽（紧凑无分隔：
        // g{已设}{未设}{越界}{普通层}），C++ 侧拼接两槽后对拍
        Lemon.Ui.Set("tmapg", $"g{gSet}{gUnset}{gOob}{gPlain}", -1f);
        // M14 批②b（ADR-029 D11）：运行时阻挡成批写——顺序执行，每步写后同帧读
        //（同步落地）。C++ 侧预置手绘位 (1,1)：运行时清不清它（来源位独立）。
        int bSet = Lemon.Tilemap.SetBlocked(0, 0, true);   // 1（真变）
        bool wbSet = Lemon.Tilemap.IsWalkable(0, 0);       // false
        int bClr = Lemon.Tilemap.SetBlocked(0, 0, false);  // 1
        bool wbClr = Lemon.Tilemap.IsWalkable(0, 0);       // true
        int bHand = Lemon.Tilemap.SetBlocked(1, 1, false); // 0（手绘位不受运行时清影响）
        bool wbHand = Lemon.Tilemap.IsWalkable(1, 1);      // false
        int bRectOn = Lemon.Tilemap.SetBlockedRect(0, 0, 2, 2, true);   // 3（(1,1) 已阻挡）
        int bRectOff = Lemon.Tilemap.SetBlockedRect(0, 0, 2, 2, false); // 3
        int bOob = Lemon.Tilemap.SetBlocked(9, 9, true);   // 0（越界）
        Lemon.Ui.Set("tmapb",
            $"b{bSet}{(wbSet ? 'T' : 'F')}{bClr}{(wbClr ? 'T' : 'F')}{bHand}" +
            $"{(wbHand ? 'T' : 'F')}{bRectOn}{bRectOff}{bOob}",
            -1f);
        Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, 1261, default, default);
        gameObject.Destroy();
    }
}

/// <summary>M9 批⑧：500 条 SetItems 预算探针（typeId 35，表尾注册同上约定）。
/// script-tests TestUiBulk 消费：帧 1–5 各一次全量重灌（CJK 富行形 ≈90B/行，
/// 逼 M6b 审核余值的 77% 贴边口径），Stopwatch 计时打 [ui-bulk] stderr 行。
/// doc 名任意——script-tests 走捕获钩子面，无真实文档。</summary>
public sealed class UiBulkProbeBehaviour : Lemon.LemonBehaviour
{
    private int _tick;
    protected override void Update()
    {
        if (++_tick > 5) return;
        var items = new System.Collections.Generic.List<Lemon.UiItem>(500);
        for (int i = 0; i < 500; i++)
            items.Add(new Lemon.UiItem {
                Key = "bulk-" + i,
                Fields = {
                    ["name"] = "条目" + i,
                    ["desc"] = "描述文字十二字整测arena容量",
                    ["state"] = i % 2 == 0 ? "locked" : "unlocked",
                    ["count"] = (i * 7).ToString(),
                },
            });
        var sw = System.Diagnostics.Stopwatch.StartNew();
        Lemon.UI.SetItems("Assets/UI/bulk.rml", "rows", "bulkrow", items);
        Lemon.UI.Apply();
        sw.Stop();
        System.Console.Error.WriteLine("[ui-bulk] frame=" + _tick +
            " rows=500 enc_us=" +
            (sw.Elapsed.TotalMilliseconds * 1000.0).ToString("F0"));
    }
}

/// <summary>M10 批②：声明式绑定注册表探针（typeId 36，表尾注册同上约定）。
/// script-tests TestUiBind 消费八相位：帧 1 首推（text+attr 2 op）/ 2 同值（0，
/// 模型级逐 key 去重）/ 3 变值（恰 1 text）/ 4 park（Unloaded 注入 → 0）/
/// 5 resume（Loaded 注入 + 缓存作废 → 全量 2）/ 6 Reloaded 作废重推（2）/
/// 7 Unbind（0）/ 8 重绑（全量 2）。doc 名任意——script-tests 走捕获钩子面，
/// 无真实文档（未命中响亮在引擎侧，归 smoke-uibind）。</summary>
public sealed class UiBindProbeBehaviour : Lemon.LemonBehaviour
{
    internal sealed class BindModel : Lemon.UiModel
    {
        public string TextVal = "";
        public string AttrVal = "";
        // 跨程序集覆写规则：protected internal 成员在声明程序集外只能 protected 覆写
        protected override void OnFill(Lemon.UiBindBuffer b)
        {
            if (TextVal != "") b.Text("hp", TextVal);
            if (AttrVal != "") b.Attr("hpv", AttrVal);
        }
    }

    private readonly BindModel _m = new();

    public UiBindProbeBehaviour() => Lemon.UI.Bind("Assets/UI/bind.rml", _m);

    // 事件派发 = #17 帧末（C# 批量 #15 之后）——注入事件下一帧 Apply 才生效：
    // f4 变值后 Unloaded 才 park（f4 仍推 1 op）、f5 变值被压 = park 真证、
    // f6 resume 全量重推、f7 Reloaded 重推。
    protected override void Update()
    {
        switch (Lemon.Time.FrameCount) {
        case 1: _m.TextVal = "hello"; _m.AttrVal = "10"; Lemon.UI.Apply(); break;
        case 2: Lemon.UI.Apply(); break;                       // 同值 → 零 bind op
        case 3: _m.TextVal = "world"; Lemon.UI.Apply(); break; // 恰 1 BindText
        case 4: _m.TextVal = "parked-check"; Lemon.UI.Apply(); break; // 1 op（Unloaded 本帧 #17 才 park）
        case 5: Lemon.UI.Apply(); break;                       // 已 park → 变值被压 = 零 op（park 真证）
        case 6: Lemon.UI.Apply(); break;                       // resume（缓存作废）→ 全量 2
        case 7: Lemon.UI.Apply(); break;                       // Reloaded 作废 → 2
        case 8: Lemon.UI.Unbind(_m); Lemon.UI.Apply(); break;  // 解绑 → 零 op
        case 9: Lemon.UI.Bind("Assets/UI/bind.rml", _m);
                Lemon.UI.Apply(); break;                       // 重绑 → 全量 2
        }
    }
}

/// <summary>M12 批②（ADR-026 D3）：SpriteRenderer.YSort 属性探针（typeId 37，表尾注册
/// 同上约定）。帧 1 AddComponent（结构命令帧首应用，落引擎 C++ 默认值）；帧 2 读回：
/// 属性默认 false → 置位（Flags 须为 0x0C：保留 enabled）→ 清位（0x04）→ 再置位，
/// 同时写 SortOrder=7 / SpriteId=1 / Transform.y=100.5 后写回。结果串经 Ui.Set("ysort")
/// 压缩上报 + Custom 1262；引擎侧对拍 flags 与 SceneExtractor 的 order（= 101，不是 7）。
/// doc 名任意——script-tests 走捕获钩子面。</summary>
public sealed class YSortProbeBehaviour : Lemon.LemonBehaviour
{
    private int _tick;

    protected override void Update()
    {
        switch (++_tick)
        {
            case 1:
                gameObject.AddComponent<Lemon.Interop.SpriteRenderer>();
                break;
            case 2:
            {
                if (!gameObject.TryGetComponent<Lemon.Interop.SpriteRenderer>(out var sr))
                {
                    Lemon.Ui.Set("ysort", "NOCOMP", -1f);
                    Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, 1262, default, default);
                    break;
                }
                bool def = sr.YSort;                // false（默认不勾）
                sr.YSort = true;
                bool on = sr.YSort, keptEnabled = sr.Flags == 0x0C;
                sr.YSort = false;
                bool cleared = sr.Flags == 0x04;
                sr.YSort = true;
                sr.SortOrder = 7;                   // 手填 order：勾选后引擎不再使用
                sr.SpriteId = 1;                    // 宿主夹具图集首号精灵
                gameObject.SetComponent(sr);
                var tf = gameObject.GetComponent<Lemon.Interop.Transform2D>();
                tf.Pos = new Lemon.Vec2(300f, 100.5f);
                gameObject.SetComponent(tf);
                Lemon.Ui.Set("ysort",
                    $"{(def ? 'T' : 'F')}{(on ? 'T' : 'F')}{(keptEnabled ? 'T' : 'F')}" +
                    $"{(cleared ? 'T' : 'F')} f{sr.Flags}", -1f);
                Lemon.Events.Push(Lemon.Interop.GameEvent.Custom, 1262, default, default);
                break;
            }
        }
    }
}
