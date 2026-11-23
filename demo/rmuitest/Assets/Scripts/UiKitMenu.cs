using Lemon;

/// <summary>UiKit 组件① 控制器：通用主菜单（零代码菜单——向导勾选 UiKit 即得）。
/// 本类随 UiKit 组件库分发（Templates/Shared/UiKit，只消费 Lemon.SDK 面，可复用）：
/// Start 装载主菜单文档（通道 B 现载），UI.Events 订阅路由本档 data-event 点击。
/// 档面 = uikit-main.rml（事件约定 start/continue/settings/quit）。
/// 缺省行为 = 最小闭环：start/continue → 隐菜单+世界开跑（HUD 由 UiKitHud 自管）；
/// settings/quit → 空日志（游戏侧覆写 OnSettings/OnQuit 接自有流程——vs-survivor
/// 模板的主菜单为模板自有薄文档 + 本类子类驱动）。
/// 状态机 = UiKitFlow（kit 三控制器共享的 Menu/Run/Paused 最小流程态）。
/// 注意：UI.Events.Subscribe 是静态表（无实例自动退订）——OnDestroy 手动退订，
/// 否则换场/换域后静态表持死实例引用（泄漏 + 事件双投递）。</summary>
public class UiKitMenu : LemonBehaviour
{
    /// <summary>菜单文档（资产 relPath 约定；模板/游戏子类按自有落位改写）。</summary>
    public string Doc = "Assets/UI/uikit-main.rml";

    protected override void Start()
    {
        UiKitFlow.Menu = this;
        Time.Scale = 0f; // 菜单态冻结世界（最小流程闭环；游戏可覆写）
        UI.Show(Doc);
        UI.Apply();
        UI.Events.Subscribe(OnUi);
    }

    protected override void OnDestroy()
    {
        UI.Events.Unsubscribe(OnUi);
        if (UiKitFlow.Menu == this) UiKitFlow.Menu = null;
    }

    private void OnUi(Lemon.UiEvent e)
    {
        if (e.DocStr != Doc || e.Kind != (byte)Lemon.UiEventKind.Click) return;
        // 事件语义名 = data-event 声明（M3 通路；key = 元素 id——路由只认 ev）
        if (e.EvStr == "start") OnStart();
        else if (e.EvStr == "continue") OnContinue();
        else if (e.EvStr == "settings") OnSettings();
        else if (e.EvStr == "quit") OnQuit();
    }

    /// <summary>「开始」钩子（缺省 = 进 Run：隐菜单 + 世界开跑；子类覆写接开局流程，
    /// 如 LoadSceneAsync/加载屏）。之后 UiKitHud 显 HUD 由 UiKitHud.Start 自管。</summary>
    protected virtual void OnStart() => UiKitFlow.StartRun();

    /// <summary>「继续」钩子（无存档面时缺省同 OnStart；子类覆写读档恢复）。</summary>
    protected virtual void OnContinue() => UiKitFlow.StartRun();

    /// <summary>「设置」钩子（缺省日志；子类覆写开自有设置屏——kit 不内置设置档）。</summary>
    protected virtual void OnSettings()
        => System.Console.WriteLine("[uikit] settings: no handler (override OnSettings)");

    /// <summary>「退出」钩子（缺省日志——SDK 无进程退出面；打包壳/游戏侧覆写）。</summary>
    protected virtual void OnQuit()
        => System.Console.WriteLine("[uikit] quit: no handler (override OnQuit)");
}

/// <summary>UiKit 三控制器共享的最小流程态（Menu/Run/Paused）。静态随 C# 域存活
/// （换域重建清零回 Menu——与脚本域生命周期一致）；kit 缺省闭环全走本表：
/// StartRun = 隐菜单 + 开跑 / PauseGame = 冻结 + 显暂停模态 / ResumeGame = 反向 /
/// ToMenu = 回菜单 + 隐 HUD + 冻结。游戏自有流程状态机（如 vs GameFlow）可整体
/// 不消费本表——kit 控制器逐件独立可用。</summary>
public static class UiKitFlow
{
    public enum AppState { Menu, Run, Paused }

    public static AppState State = AppState.Menu;
    public static UiKitMenu? Menu;
    public static UiKitPause? Pause;
    public static UiKitHud? Hud;

    /// <summary>菜单 → 开跑（隐菜单 + Time.Scale=1）。</summary>
    internal static void StartRun()
    {
        State = AppState.Run;
        Time.Scale = 1f;
        if (Menu != null) { UI.Hide(Menu.Doc); UI.Apply(); }
    }

    /// <summary>开跑态进暂停（Time.Scale=0 + 显暂停模态；UiKitPause 边沿驱动）。</summary>
    internal static void PauseGame()
    {
        if (State != AppState.Run) return;
        State = AppState.Paused;
        Time.Scale = 0f;
        if (Pause != null) { UI.Show(Pause.Doc); UI.Apply(); }
    }

    /// <summary>暂停恢复（Time.Scale=1 + 收暂停模态）。</summary>
    internal static void ResumeGame()
    {
        if (State != AppState.Paused) return;
        State = AppState.Run;
        Time.Scale = 1f;
        if (Pause != null) { UI.Hide(Pause.Doc); UI.Apply(); }
    }

    /// <summary>回主菜单（收暂停/收 HUD + 显菜单 + 冻结——最小闭环的终态复位）。</summary>
    internal static void ToMenu()
    {
        State = AppState.Menu;
        Time.Scale = 0f;
        if (Pause != null) UI.Hide(Pause.Doc);
        if (Hud != null) UI.Hide(Hud.Doc);
        if (Menu != null) UI.Show(Menu.Doc);
        UI.Apply();
    }
}
