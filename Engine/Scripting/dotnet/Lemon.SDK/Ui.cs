// Lemon.SDK — Game RT UI 数据桥兼容层（M5 批① 建立最小形态；M5 批④ 完整版；
// M10 批⑤ ADR-023 D8 收口：RtUiCards 卡片通道退役、本类降级为数据桥兼容层）----
// C# 写、宿主读（World 级定长 8 槽；编辑器 GameView 叠画为过渡呈现面）。命中 key
// 覆写、空槽即占、满槽忽略；text 截断 47 字符。呈现层专用，不影响模拟状态哈希/
// 回放。呈现正道 = RmlUi 文档线（UI.SetText/Bind/UI.Show——ADR-014 M2/M1）；
// 本桥保留 = 断言读回兼容（ADR-023 D8：迁移面最小）。
// 典型用法：
//   Ui.Set("hp", "68/100", 0.68f, 0xFF30B0F0);     // 血条（着色 + 进度条）
//   Ui.Clear("over");                               // 结算后清行
namespace Lemon;

public static class Ui
{
    /// <summary>写一行 HUD。key 稳定即同行覆写（如 "xp"）；frac ∈ [0,1] 附进度条，<0 纯文本。
    /// 仅域线程 tick 期间有效（与 Native 表同窗口约定）。</summary>
    public static void Set(string key, string text, float frac = -1f)
        => Native.UiSet(key, text, frac);

    /// <summary>着色版（color = ABGR uint，0 = 默认色；文本与进度条同色）。
    /// 模板惯例：血条红 0xFF30B0F0 / 经验金 0xFF30D8F0 / 计时白 0xFFF0F0F0。</summary>
    public static void Set(string key, string text, float frac, uint color)
        => Native.UiSetColored(key, text, frac, color);

    /// <summary>删一行 HUD（结算后清屏）。key 不存在 = no-op。</summary>
    public static void Clear(string key)
        => Native.UiClear(key);
}
