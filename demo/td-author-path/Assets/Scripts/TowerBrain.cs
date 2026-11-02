// M8.5 批⑥（ADR-020 出口验收载体）：TD 作者路径预演 —— 塔属性 = prefab + 脚本字段
//
// 这个文件就是"作者写什么"的全部：一个普通 LemonBehaviour，属性用 [ShowInInspector]
// 暴露。加完标注 → 编辑器里点一次编译 → Inspector 的脚本槽下就长出字段表，
// 改值 → Ctrl+S 落 .scene 的 scripts[].fields → Play 生效 → 改代码热重载值不丢。
//
// 与 C++ 组件（Health/Shooter/SpriteRenderer…）的体验对齐：同样的 hint 出同样的控件
// （Range → 拖拽夹取、enum → 下拉、Color → 色块、AssetRef → 资产槽）。
using System;
using System.Globalization;
using Lemon;
using Lemon.Interop;

/// <summary>索敌策略（enum 字段在 Inspector 里是下拉；存档写名字，改枚举序不破档）。</summary>
public enum TowerTarget
{
    First = 0,     // 最先进入射程
    Strongest = 1, // 血量最高
    Closest = 2,   // 距离最近
}

/// <summary>塔的配置面（全部来自 .scene 的 scripts[].fields，不是代码默认值）。</summary>
public sealed class TowerBrain : LemonBehaviour
{
    [ShowInInspector, Range(40f, 800f), Tooltip("索敌半径（像素）")]
    public float Range = 240f;

    [ShowInInspector, Range(1f, 200f), Tooltip("单发伤害")]
    public float Damage = 12f;

    [ShowInInspector, Range(0.1f, 5f), Tooltip("射击间隔（秒）")]
    public float Interval = 0.8f;

    [ShowInInspector] public TowerTarget Target = TowerTarget.First;

    // string 字段：Inspector 可编辑、可存档，但**不参与热重载保值**（StateBag 只收值
    // 类型）——换装后回落到 .scene 快照值。作者要跨换装保住文本就自己写 OnHotReloadOut/In。
    [ShowInInspector, Tooltip("显示名（热重载不保值，回落档值）")]
    public string Label = "塔";

    [ShowInInspector, Tooltip("染色（u32 ABGR）")]
    public Color Tint = new(0xFF6FA8FFu);

    [ShowInInspector, Asset(AssetKind.Prefab), Tooltip("弹丸 prefab（选择器绑定，零手填 GUID）")]
    public AssetRef Bullet = AssetRef.None;

    [ShowInInspector, Tooltip("炮口相对偏移")]
    public Vec2 Muzzle = new(0f, -18f);

    protected override void Start()
    {
        // 作者路径的机器可读出口（回归链 grep 这一行 = 档内字段真的到了脚本里）
        Console.Error.WriteLine(
            $"[tower] ready label={Label} range={F(Range)} dmg={F(Damage)} " +
            $"interval={F(Interval)} target={Target} bullet={Hex(Bullet)} " +
            $"tint={Tint.Abgr:x8} muzzle=({F(Muzzle.X)},{F(Muzzle.Y)})");

        // 字段 → C++ 组件：塔用引擎 Shooter 开火，脚本只做配置与策略（"脚本配表、
        // 引擎执行"的分工；ProjectileId 口径 = guid 低 32 位，换算走 SDK）
        var sh = gameObject.GetComponent<Shooter>();
        sh.Range = Range;
        sh.Interval = Interval;
        sh.ProjectileId = GuidLow32.Of(Bullet);
        gameObject.SetComponent(sh);
    }

    protected override void Update()
    {
        // 帧 3 再报一次：热重载剧本里"改代码 → 换装 → 值还在"就靠这行对表
        if (Time.FrameCount == 3)
            Console.Error.WriteLine($"[tower] tick3 range={F(Range)} dmg={F(Damage)} " +
                                    $"target={Target} label={Label}");
    }

    private static string F(float v) => v.ToString("0.###", CultureInfo.InvariantCulture);
    private static string Hex(AssetRef a) => a.IsNone ? "(none)" : a.Hex;
}
