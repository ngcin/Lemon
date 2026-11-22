using Lemon;
using System.Collections.Generic;

/// <summary>UiKit 组件⑤ 控制器：通用条目网格（图鉴/背包双用法）。
/// 档面 = uikit-items.rml：标题/计数走声明式绑定（grid-title/grid-count 键）；
/// 条目集 = grid-list 容器 + ui-template "grid-row"（UI.SetItems 全量重灌 = ADR-023
/// D4 口径——行内绑定 v1 不做，重灌是列表的指定形态）。行字段（data-field）：icon
/// （img，值 = 16 位 GUID hex → "guid:" 资产协议，或相对路径）/ label / desc；行
/// 点击 data-event="grid-pick" → OnPick(key)（key = "grid-list/&lt;行key&gt>"，M2 稳定
/// key 契约——稳定 key 建议用资产 guid hex 或业务 id，增删重灌后不漂移）。
/// 显示面：Show(title, items)（模态 Show + 计数行自算）/ Hide。</summary>
public class UiKitItems : LemonBehaviour
{
    /// <summary>网格文档（资产 relPath 约定；子类按自有落位改写）。</summary>
    public string Doc = "Assets/UI/uikit-items.rml";

    /// <summary>标题/计数行（Show 赋值；模型每次 Apply 推送——热重载重灌面）。</summary>
    public string Title = "", CountText = "";

    private readonly GridModel _model = new();

    protected sealed class GridModel : UiModel
    {
        public UiKitItems Owner = null!;
        protected override void OnFill(UiBindBuffer b)
        {
            b.Text("grid-title", Owner.Title);
            b.Text("grid-count", Owner.CountText);
        }
    }

    public UiKitItems() => _model.Owner = this;

    protected override void Start()
    {
        // 预装即隐（通道 B 语义同 UiKitDialog——首显时绑定值已在位）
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

    /// <summary>显示网格（模态；SetItems 全量重灌 + 计数行自算）。</summary>
    public void Show(string title, IEnumerable<UiItem>? items)
    {
        var list = items == null ? new List<UiItem>() : new List<UiItem>(items);
        Title = title;
        CountText = $"{list.Count} 条";
        UI.Show(Doc, modal: true);
        UI.SetItems(Doc, "grid-list", "grid-row", list);
        UI.Apply();
    }

    /// <summary>收屏。</summary>
    public void Hide() { UI.Hide(Doc); UI.Apply(); }

    /// <summary>条目点击钩子（key = "grid-list/&lt;行key&gt>"；缺省选后收屏——图鉴
    /// 等只读面可覆写后自行驻留）。</summary>
    protected virtual void OnPick(string key) { }

    private void OnUi(Lemon.UiEvent e)
    {
        if (e.DocStr != Doc || e.Kind != (byte)Lemon.UiEventKind.Click) return;
        if (e.EvStr == "grid-pick") {
            OnPick(e.KeyStr);
            Hide();
        }
    }
}
