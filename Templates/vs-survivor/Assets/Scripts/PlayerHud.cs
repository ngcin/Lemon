using Lemon;
using Lemon.Interop;

/// <summary>HUD（M10 批②绑定式重写，ADR-023 D1——消逐字段 SetText 胶水）：
/// hud.rml 文档侧 data-lemon-bind(-attr) 声明 key，本类内嵌 HudModel 读组件态推值
/// （UI.Apply 每帧一次批量提交——模型级逐 key 去重，稳态帧零 op）。进度条 = RmlUi
/// 原生 &lt;progress&gt;：value/max 走属性绑定（语义数据非样式，C# 不做百分比数学；
/// attr 名在文档声明侧——模型不持 DOM 知识）。配色/字号/间距全在 theme.rcss
/// token；RtUi 通道（Lemon.Ui）本屏退役——RmlUi 文档即编辑器 GameView 与 M8 打包
/// 的同一呈现者。读 GameMain.Run 共享态；死亡相位冻结末帧（Update 早退 = 不
/// Apply，模型缓存保持——结算标题由战斗侧写入卡片屏）。组合形态：LemonBehaviour
/// 单继承，UiModel 内嵌类持宿主引用。</summary>
public sealed class PlayerHud : LemonBehaviour
{
    private const string kDoc = "Assets/UI/hud.rml";
    // M6c 批④：波次横幅音（Assets/Audio/wave.ogg）
    private const string kSfxWave = "7e57400000000006";

    private readonly HudModel _model = new();

    /// <summary>绑定模型（key 面 = hud.rml 声明：hp/hpv/hpmax/xp/xpv/xpmax/time/
    /// kills/best/wave）。组件态经 Owner 每帧读（Health/XpProgress = 值类型，
    /// GetComponent 与旧直写同成本；无生命周期特判）。Wave 由 WaveStart 事件
    /// 写入、横幅常驻至局终。</summary>
    private sealed class HudModel : UiModel
    {
        public PlayerHud Owner = null!;
        public string Wave = "";

        // 跨程序集覆写规则：protected internal 成员在声明程序集外只能 protected 覆写
        protected override void OnFill(UiBindBuffer b)
        {
            var hp = Owner.gameObject.GetComponent<Health>();
            var xp = Owner.gameObject.GetComponent<XpProgress>();
            b.Text("hp", $"HP {(int)hp.Cur}/{(int)hp.Max}");
            b.Attr("hpv", ((int)hp.Cur).ToString(IC));
            b.Attr("hpmax", ((int)hp.Max).ToString(IC));
            b.Text("xp", $"LV {xp.Level} {(int)xp.Xp}/{(int)xp.XpToNext}");
            b.Attr("xpv", ((int)xp.Xp).ToString(IC));
            b.Attr("xpmax", ((int)xp.XpToNext).ToString(IC));
            int t = (int)GameMain.Run.Time;
            b.Text("time", $"{t / 60}:{t % 60:00}");
            b.Text("kills", $"击杀 {GameMain.Run.Kills}");
            b.Text("best", $"最高纪录 {GameMain.Run.Best}");
            if (Wave != "") b.Text("wave", Wave);
        }

        /// (int) 舍入与文本行同口径（"0" 格式会四舍五入 → 两行数字不一致）。
        internal static readonly System.Globalization.CultureInfo IC =
            System.Globalization.CultureInfo.InvariantCulture;
    }

    public PlayerHud()
    {
        _model.Owner = this;
        Subscribe(GameEvent.WaveStart, m => {
            _model.Wave = $"—— 第 {(int)m.P0 + 1} 波 ——";
            Audio.PlayOneShot(kSfxWave, 0.6f); // M6c 批④：波次横幅音
            UI.Apply(); // 离散推送：fill 仅 wave 一 op 可达（其余 key 同值早退）
        });
    }

    protected override void Start()
    {
        // 批⑨：HUD 文档 code-mount（通道 B 现载）——本实体随战斗场景装载，
        // Start = 开局时机（原场景声明 showOnStart 装载退役；origin=CSharp
        // 跨场幸存，GameFlow.ReturnToMenu 显式收屏）。M10 批②：Bind 与 Show
        // 同批先于首 Apply（staging FIFO——Show 先落引擎建表，绑定后到即可施加；
        // 绑定 op 自身不触发通道 B 兜底装载）
        UI.Show(kDoc);
        UI.Bind(kDoc, _model);
        UI.Apply();
    }

    protected override void Update()
    {
        if (GameMain.Run.Dead) return; // 死亡冻结：不 Apply = 末帧保持
        UI.Apply();
    }
}
