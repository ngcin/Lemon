using Lemon;

public static class GameMain
{
    /// <summary>设置态（批③d-2 D3：Settings 档持久化 version=1 + fx.text/fx.bar；
    /// M6c 批④ 音量四路 vol.*。GameFlow 载入/写回，PlayerBehaviour.OnHit 消费门控）。</summary>
    public static class Settings
    {
        public static bool FxText = true; // 伤害飘字
        public static bool FxBar = true;  // 世界血条
        // M6c 批④：音量四路（0..1；默认 0.8 = 滑条 value 80）
        public static float MasterVol = 0.8f;
        public static float BgmVol = 0.8f;
        public static float SfxVol = 0.8f;
        public static float UiVol = 0.8f;
    }

    // M6c 批④：UI 组按钮音（Assets/Audio/ui-click.ogg = Kenney CC0 click3；
    // 全体 Click 统一打点，暂停中仍可响 = Ui 组不挂起语义的消费实证）
    private const string kSfxUi = "6a6d100000000009";

    /// <summary>流程屏文档名（批③d-2；Assets/UI/ 下四屏 + theme，与用户既有
    /// main.rml（UiTest 观测面）不冲突）。UI 资产建后不挪不改名。
    /// M10 批⑤ D8：升级三选一/复活对话迁 cards.rml 文档（RtUi 卡片直画退役）。</summary>
    internal const string MainDoc = "Assets/UI/menu.rml";
    internal const string PauseDoc = "Assets/UI/pause.rml";
    internal const string SettingsDoc = "Assets/UI/settings.rml";
    internal const string ResultsDoc = "Assets/UI/results.rml";
    internal const string CardsDoc = "Assets/UI/cards.rml";

    /// <summary>待选卡片 key（"cards/&lt;列表序&gt;"/"cards/ok"；读后即清 = 消费式
    /// ——模板 GameMain.CardPickPending 同构）。</summary>
    internal static string? CardPickPending;
    internal static bool CardsShown;

    public static void Configure()
    {
        // 注册序 = 跨类型 Update 执行序：流程闸最先（批③d-2 GameFlow；批⑨ 起
        // 清场归引擎换场——RunSweeper 退役）
        Lemon.Behaviours.Register<GameFlow>();
        // UI 事件单点订阅 → GameFlow 路由（流程四屏 start/resume/settings/...）
        Lemon.UI.Events.Subscribe(OnUiEvent);
        // 批⑨：场景事件路由（与 UI.Events 同生命周期——Configure 随域重建重跑，
        // 订阅随之重订；热重载后换场回调不断链）
        SceneManager.sceneLoaded += GameFlow.OnSceneLoaded;
        Lemon.Behaviours.Register<PlayerBehaviour>();
        Lemon.Behaviours.Register<AllyBehaviour>();
        Lemon.Behaviours.Register<RedVsBlue>();
        Lemon.Behaviours.Register<WaveTableLoader>();
        Lemon.Behaviours.Register<VolcanoTableLoader>(); // 批⑨：火山场子类（场景脚本需注册才解析——火山 Director 挂它） // 波次表载入（M6a 批② 范例）
        Lemon.Behaviours.Register<DayNightCycle>(); // M8 批⑤：Grass 昼夜循环（Global 灯补间——Lighting.DayNight 首个消费者）
        Lemon.Behaviours.Register<DuelBehaviour>(); // T3d 终验：ani.scene 双怪对决（状态机全链）
        Lemon.Behaviours.Register<UiEcho>(); // UiTest.scene：UI 事件回显（③c 真人验收观测面）
        Lemon.Behaviours.Register<TweenDemo>(); // ani.scene：宝石 Tween.Scale OutBack 弹跳演示
        Lemon.Behaviours.Register<AnyStateProbeBehaviour>(); // 批⑪：anytest.scene any-state 运行时验收探针
        // M8 批⑬：帧事件对账——本游戏消费的命名事件集中声明（Assets/tables/
        // anim-events.tab 为 id 单一权威；拼错名字 = 此处启动红字，不再静默）
        Lemon.AnimEvents.Define("attack-hit");
        // 换装批⑪：怪物朝向翻面（fox 素材默认朝右）。走批量系统而非给每只怪挂
        // MonoBehaviour——怪物由引擎 PrefabCache::Spawn 原生工厂出生，该路径
        // 不解析 scripts[]（PrefabCache.h:52 明载），挂脚本的怪永远拿不到 Update。
        Game.MobFacingSystem.Register();
    }

    private static void OnUiEvent(Lemon.UiEvent e)
    {
        if (e.Kind == (byte)Lemon.UiEventKind.DocumentReloaded) {
            GameFlow.OnDocReloaded(e.DocStr);
            return;
        }
        // M6c 批④：音量滑条值落定（key = 滑条 id；非 vol-* 键忽略，不吞 UiEcho 面）
        if (e.Kind == (byte)Lemon.UiEventKind.Change) {
            GameFlow.OnVolumeChange(e.KeyStr, e.PayloadStr);
            return;
        }
        if (e.Kind == (byte)Lemon.UiEventKind.Click) {
            Audio.PlayOneShot(kSfxUi, 0.5f, AudioGroup.Ui); // 批④：UI 组按钮音
            if (e.DocStr == CardsDoc && e.EvStr == "pick") {
                CardPickPending = e.KeyStr; // 升级卡/复活对话回执（消费式读后即清）
                return;
            }
            GameFlow.HandleUiEvent(e);
        }
        // 其余事件（UiEcho 的 Submit 等）由 UiEcho 自身订阅面消费
    }
}
