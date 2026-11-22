using Lemon;
using System.Globalization;

/// <summary>UiKit 组件③ 控制器：通用 HUD（绑定式——M10 批② ADR-023 通路）。
/// 档面 = uikit-hud.rml：文档侧 data-lemon-bind(-attr) 声明键面 hp/hpv/hpmax/xp/
/// xpv/xpmax/time/kills/best/wave，本类内嵌 UiModel 推值（模型级逐 key 去重——
/// 稳态帧零 op）。Start = Show + Bind + Apply；Update = Apply（绑定 push 每帧
/// 一次批量提交；同值早退）。推值走虚方法 OnFillHud(UiBindBuffer)：缺省推公开
/// 字段（Hp/HpMax/Xp/…——游戏可直接改字段或整覆写 OnFillHud 推自有格式；
/// vs-survivor PlayerHud 即覆写形态——组件态读宿主实体，格式与批② 冒烟 sscanf
/// 契约一致）。进度条 = 原生 &lt;progress&gt; value/max 属性绑定（语义数据非样式，
/// C# 不做百分比数学——attr 名在文档声明侧）。</summary>
public class UiKitHud : LemonBehaviour
{
    /// <summary>HUD 文档（资产 relPath 约定；子类按自有落位改写）。</summary>
    public string Doc = "Assets/UI/uikit-hud.rml";

    // 缺省推值字段（游戏可直写或覆写 OnFillHud 整体替换——二选一，混用以覆写为准）
    public float Hp = 100f, HpMax = 100f;
    public int Level = 0;
    public float Xp = 0f, XpMax = 60f;
    public float TimeSec = 0f;
    public int Kills = 0, Best = 0;
    public string Wave = "";

    private readonly HudModel _model = new();

    /// <summary>绑定模型（组合形态——LemonBehaviour 单继承；跨程序集覆写规则 =
    /// UiModel.OnFill 声明 protected internal，模型子类只能 protected override，
    /// CS0507 坑② 同源）。</summary>
    protected sealed class HudModel : UiModel
    {
        public UiKitHud Owner = null!;
        protected override void OnFill(UiBindBuffer b) => Owner.OnFillHud(b);
    }

    public UiKitHud() => _model.Owner = this;

    protected override void Start()
    {
        UiKitFlow.Hud = this;
        // 批② 顺序契约：Show 先行（装载建绑定表）→ Bind → Apply（绑定 op 不触发
        // 通道 B 兜底装载）；本实体随场景装载，Start = 显 HUD 时机（菜单态被
        // menu-bg 实底覆盖——kit 最小闭环不需要显式收发）
        UI.Show(Doc);
        UI.Bind(Doc, _model);
        UI.Apply();
    }

    protected override void Update() => UI.Apply();

    protected override void OnDestroy()
    {
        UI.Unbind(_model);
        if (UiKitFlow.Hud == this) UiKitFlow.Hud = null;
    }

    /// <summary>推值钩子（每次 Apply 调用；读游戏态 → b.Text/b.Attr）。缺省推
    /// 上方公开字段；子类覆写推自有格式（文本行格式保持 "HP x/y" / "LV n a/b" ——
    /// 冒烟探针 sscanf 契约）。</summary>
    protected virtual void OnFillHud(UiBindBuffer b)
    {
        b.Text("hp", $"HP {(int)Hp}/{(int)HpMax}");
        b.Attr("hpv", ((int)Hp).ToString(IC));
        b.Attr("hpmax", ((int)HpMax).ToString(IC));
        b.Text("xp", $"LV {Level} {(int)Xp}/{(int)XpMax}");
        b.Attr("xpv", ((int)Xp).ToString(IC));
        b.Attr("xpmax", ((int)XpMax).ToString(IC));
        int t = (int)TimeSec;
        b.Text("time", $"{t / 60}:{t % 60:00}");
        b.Text("kills", $"击杀 {Kills}");
        b.Text("best", $"最高纪录 {Best}");
        if (Wave != "") b.Text("wave", Wave);
    }

    /// <summary>(int) 舍入与文本行同口径（"0" 格式会四舍五入 → 两行数字不一致）。</summary>
    internal static readonly CultureInfo IC = CultureInfo.InvariantCulture;
}
