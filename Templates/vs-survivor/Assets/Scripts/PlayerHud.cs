using Lemon;
using Lemon.Interop;

/// <summary>HUD（M10 批③ UiKit 换用——UiKitHud 子类，批② 绑定式重写的继承形态）：
/// hud.rml = UiKit 件（uikit-hud.rml 改名落地，bind key 面同批②：hp/hpv/hpmax/xp/
/// xpv/xpmax/time/kills/best/wave）。基类（UiKitHud）管装载/绑定/Apply 与模型级
/// 逐 key 去重（稳态帧零 op）；本类覆写 OnFillHud 推模板数据面：组件态
///（Health/XpProgress 值类型，GetComponent 与旧直写同成本）+ GameMain.Run 共享态
/// + WaveStart 横幅（文本格式与批② 冒烟 sscanf 契约逐字保持）。死亡相位冻结末帧
///（Update 早退 = 不 Apply，模型缓存保持——结算标题由战斗侧写入卡片屏）。</summary>
public sealed class PlayerHud : UiKitHud
{
    // M6c 批④：波次横幅音（Assets/Audio/wave.ogg）
    private const string kSfxWave = "7e57400000000006";

    private string _wave = "";

    public PlayerHud()
    {
        Doc = "Assets/UI/hud.rml"; // kit 件在模板内的落位（uikit-hud.rml 改名拷贝）
        Subscribe(GameEvent.WaveStart, m => {
            _wave = $"—— 第 {(int)m.P0 + 1} 波 ——";
            Audio.PlayOneShot(kSfxWave, 0.6f); // M6c 批④：波次横幅音
            UI.Apply(); // 离散推送：fill 仅 wave 一 op 可达（其余 key 同值早退）
        });
    }

    /// <summary>模板数据面（基类缺省推值被本覆写整替——key 面与 hud.rml 声明对齐；
    /// 文本格式与批② 冒烟 sscanf 契约一致："HP x/y" / "LV n a/b"）。</summary>
    protected override void OnFillHud(UiBindBuffer b)
    {
        var hp = gameObject.GetComponent<Health>();
        var xp = gameObject.GetComponent<XpProgress>();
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
        if (_wave != "") b.Text("wave", _wave);
    }

    protected override void Update()
    {
        if (GameMain.Run.Dead) return; // 死亡冻结：不 Apply = 末帧保持
        UI.Apply(); // 基类同款批量提交（模型级去重——稳态帧零 op）
    }
}
