using Lemon;

/// <summary>UiKit 组件② 控制器：通用暂停模态（零代码暂停——Esc/P 边沿开关）。
/// 档面 = uikit-pause.rml（事件约定 resume/settings/tomenu；id 与 vs-survivor 现役
/// 契约一致——模板可逐字节换用）。行为：Start 预装载本档（Show+Hide——通道 B 只在
/// Show 现载，此后隐藏态可写，GameFlow 先例）；Update 消费 Input.Pause 边沿（bit6
/// Esc/P）：Run 态 → OnPauseOpen（缺省 = Time.Scale=0 + 显模态）、Paused 态 →
/// OnPauseClose（反向）。点击路由：resume → OnPauseClose、settings → OnSettings
/// （缺省日志）、tomenu → OnToMenu（缺省 = UiKitFlow.ToMenu 最小闭环复位）。
/// 边沿位 = 实例字段（热重载重建即复位——按住 Esc 热重载会判出假上升沿，kit v1
/// 不入 StateBag，登记敞口；游戏侧复杂流程自管暂停时勿用本类）。</summary>
public class UiKitPause : LemonBehaviour
{
    /// <summary>暂停文档（资产 relPath 约定；子类按自有落位改写）。</summary>
    public string Doc = "Assets/UI/uikit-pause.rml";

    private bool _prevPause;

    protected override void Start()
    {
        UiKitFlow.Pause = this;
        _prevPause = Input.Pause; // 建立期不追认历史态（防装载帧假边沿）
        UI.Show(Doc);
        UI.Hide(Doc); // 预装后即隐（显示由 Esc 边沿驱动）
        UI.Apply();
        UI.Events.Subscribe(OnUi);
    }

    protected override void Update()
    {
        bool edge = Input.Pause && !_prevPause;
        _prevPause = Input.Pause;
        if (!edge) return;
        if (UiKitFlow.State == UiKitFlow.AppState.Run) OnPauseOpen();
        else if (UiKitFlow.State == UiKitFlow.AppState.Paused) OnPauseClose();
    }

    protected override void OnDestroy()
    {
        UI.Events.Unsubscribe(OnUi);
        if (UiKitFlow.Pause == this) UiKitFlow.Pause = null;
    }

    private void OnUi(Lemon.UiEvent e)
    {
        if (e.DocStr != Doc || e.Kind != (byte)Lemon.UiEventKind.Click) return;
        if (e.EvStr == "resume") OnPauseClose();
        else if (e.EvStr == "settings") OnSettings();
        else if (e.EvStr == "tomenu") OnToMenu();
    }

    /// <summary>开暂停钩子（缺省 = UiKitFlow.PauseGame：冻结 + 显模态；游戏侧要加
    /// 音频挂起/存档等在此覆写——vs 模板此面归自有 GameFlow，不消费本类）。</summary>
    protected virtual void OnPauseOpen() => UiKitFlow.PauseGame();

    /// <summary>关暂停钩子（缺省 = UiKitFlow.ResumeGame）。</summary>
    protected virtual void OnPauseClose() => UiKitFlow.ResumeGame();

    /// <summary>「设置」钩子（缺省日志；子类覆写开自有设置屏）。</summary>
    protected virtual void OnSettings()
        => System.Console.WriteLine("[uikit] pause-settings: no handler (override OnSettings)");

    /// <summary>「回主菜单」钩子（缺省 = UiKitFlow.ToMenu 最小闭环复位）。</summary>
    protected virtual void OnToMenu() => UiKitFlow.ToMenu();
}
