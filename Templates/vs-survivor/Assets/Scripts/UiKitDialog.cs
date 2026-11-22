using Lemon;
using System.Collections.Generic;

/// <summary>UiKit 组件④ 控制器：通用对话框（提交制文本输入档 + 选项列表双模态）。
/// 档面 = uikit-dialog.rml：
///   * 标题/正文走声明式绑定（dlg-title/dlg-body 键，内嵌 UiModel 推值——批② 通路）；
///   * 选项列表 = dlg-options 容器 + ui-template "dlg-row"（UI.SetItems 全量重灌，
///     M2 模板克隆；行点击 data-event="dlg-pick"，key = "dlg-options/&lt;行key&gt;"）；
///   * 提交制输入 = dlg-input（input type=text）+ btn-dlg-send：Change 事件随输入
///     上报 payload（引擎文档级监听——M6b 通路），kit 缓存末次值；提交按钮点击或
///     输入框 Enter（Submit 事件，引擎固定 ev="submit"）→ OnSubmit(缓存值)。
/// 显示面：ShowOptions（选项档）/ ShowInput（输入档）/ Hide；模态 Show（M7 让出面）
/// ——kit 不接管 Time.Scale（调用方决定冻结）。选/交后缺省自动 Hide（OnPick/
/// OnSubmit 返回后；覆写方需要驻留可自行再 Show）。</summary>
public class UiKitDialog : LemonBehaviour
{
    /// <summary>对话框文档（资产 relPath 约定；子类按自有落位改写）。</summary>
    public string Doc = "Assets/UI/uikit-dialog.rml";

    /// <summary>标题/正文（ShowOptions/ShowInput 赋值；模型每次 Apply 推送）。</summary>
    public string Title = "", Body = "";

    private readonly DialogModel _model = new();
    private string _pendingInput = "";

    protected sealed class DialogModel : UiModel
    {
        public UiKitDialog Owner = null!;
        protected override void OnFill(UiBindBuffer b)
        {
            b.Text("dlg-title", Owner.Title);
            b.Text("dlg-body", Owner.Body);
        }
    }

    public UiKitDialog() => _model.Owner = this;

    protected override void Start()
    {
        // 预装即隐（通道 B：Show 现载 + Hide；之后隐藏态可写——③d-2 先例语义），
        // 首次 Show 时绑定值已在位
        UI.Show(Doc, modal: true);
        UI.Hide(Doc);
        UI.Bind(Doc, _model);
        UI.Apply();
        UI.Events.Subscribe(OnUi);
    }

    protected override void OnDestroy()
    {
        UI.Events.Unsubscribe(OnUi);
    }

    /// <summary>选项档：标题/正文 + 选项行（SetItems 全量重灌；UiItem.Key = 稳定
    /// key——事件回传认它不认下标；UiItem.Fields["label"] = 行文本）。</summary>
    public void ShowOptions(string title, string body, IEnumerable<UiItem>? options)
    {
        Title = title; Body = body;
        UI.Show(Doc, modal: true);
        UI.SetItems(Doc, "dlg-options", "dlg-row", options);
        UI.Apply();
    }

    /// <summary>输入档：标题/提示 + 初始值（value 属性——RmlUi 文本控件初值）。</summary>
    public void ShowInput(string title, string body, string initial = "")
    {
        Title = title; Body = body;
        _pendingInput = initial;
        UI.Show(Doc, modal: true);
        UI.SetAttr(Doc, "dlg-input", "value", initial);
        UI.Apply();
    }

    /// <summary>收屏（选项/输入共用）。</summary>
    public void Hide() { UI.Hide(Doc); UI.Apply(); }

    /// <summary>选项点击钩子（key = "dlg-options/&lt;行key&gt>" 全串；缺省选后收屏）。</summary>
    protected virtual void OnPick(string key) { }

    /// <summary>提交钩子（payload = 末次 Change 上报的输入框值；Enter 与提交按钮
    /// 两路同到；缺省交后收屏）。</summary>
    protected virtual void OnSubmit(string text) { }

    private void OnUi(Lemon.UiEvent e)
    {
        if (e.DocStr != Doc) return;
        if (e.Kind == (byte)Lemon.UiEventKind.Change && e.KeyStr == "dlg-input") {
            _pendingInput = e.PayloadStr; // 打字上报（文档级 Change——M6b 通路）
            return;
        }
        if (e.Kind != (byte)Lemon.UiEventKind.Click && e.Kind != (byte)Lemon.UiEventKind.Submit)
            return;
        if (e.Kind == (byte)Lemon.UiEventKind.Submit) {
            OnSubmit(_pendingInput);
            Hide();
        } else if (e.EvStr == "dlg-pick") {
            OnPick(e.KeyStr);
            Hide();
        } else if (e.EvStr == "dlg-submit") {
            OnSubmit(_pendingInput);
            Hide();
        }
    }
}
