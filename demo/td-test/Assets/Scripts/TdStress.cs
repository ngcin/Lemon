// td-test — 千怪流场压测场驾驶（svr-test Battle.scene/RedVsBlue 的 TD 类比）。
// 只做统计与打印：不接逐击 C# 重活（RedVsBlue 先例）；TdState.StressMode =
// TdMobScan 减负开关（压测场跳过蹲点/漏怪细算外的表现面）。
// 真 nav ≤2ms 门以 Samples/bench-td-flow 为准；本场景验证「真项目上下文不崩 +
// 端到端帧耗」。无头：--smoke --play --frames 1800 → stderr [td-stress] ... => OK，
// 键落 game.sav（tds.*）。人类模式 = 挂场景直接看怪流与塔火。
using System;
using Lemon;
using Lemon.Interop;

public sealed class TdStress : LemonBehaviour
{
    internal const int ReportEvery = 300;
    internal const int FinalAt = 1500;
    internal const ulong MobPf = 0x7e58000000000011ul;

    int kills, peak;
    float dtMax, dtSum;
    int dtN;
    bool done;

    protected override void Start()
    {
        TdState.Reset();
        TdState.StressMode = true; // 必须在 Start（首波 startTime 1s 前生效）
        Events.Subscribe(GameEvent.Death, OnDeath);
        Console.Error.WriteLine("[td-stress] ready followers=1000 => OK");
    }

    protected override void OnDestroy() => Events.Unsubscribe(GameEvent.Death, OnDeath);

    void OnDeath(GameEventMsg m)
    {
        var go = GameObject.From(m.Src);
        if (go.TryGetComponent<Meta>(out var meta) && meta.PrefabId == MobPf) kills++;
    }

    protected override void Update()
    {
        int alive = TdState.Alive; // 上帧末存量（批量系统本帧未跑）
        TdState.Alive = 0;
        if (alive > peak) peak = alive;
        float dt = Time.DeltaTime;
        dtSum += dt;
        dtN++;
        if (dt > dtMax) dtMax = dt;
        int f = Time.FrameCount;
        if (f % ReportEvery == 0 && f > 0)
            Console.Error.WriteLine("[td-stress] f=" + f + " alive=" + alive +
                                    " peak=" + peak + " kills=" + kills +
                                    " leaks=" + TdState.Leaks);
        if (f >= FinalAt && !done) Finish(alive);
    }

    void Finish(int alive)
    {
        done = true;
        float avgMs = dtN > 0 ? dtSum / dtN * 1000f : 0f;
        Save.SetString("tds.kills", kills.ToString());
        Save.SetString("tds.leaks", TdState.Leaks.ToString());
        Save.SetString("tds.peak", peak.ToString());
        Save.SetString("tds.alive", alive.ToString());
        Save.SetString("tds.maxdt_ms", (dtMax * 1000f).ToString("F2"));
        Save.SetString("tds.avgdt_ms", avgMs.ToString("F2"));
        Save.SetString("tds.done", "1");
        Save.Flush();
        Console.Error.WriteLine("[td-stress] f=" + Time.FrameCount +
                                " alive=" + alive + " peak=" + peak +
                                " kills=" + kills + " leaks=" + TdState.Leaks +
                                " maxdt=" + (dtMax * 1000f).ToString("F2") + "ms" +
                                " avgdt=" + avgMs.ToString("F2") + "ms => OK");
    }
}
