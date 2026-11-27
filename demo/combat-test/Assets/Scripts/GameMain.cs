// combat-test 脚本域入口：全部玩法在 C# 脚本域（数据-only 工程，不改引擎）。
using System;
using Lemon;
using Lemon.Interop;

public static class GameMain
{
    public static void Configure()
    {
        Behaviours.Register<CombatDirector>();
        Behaviours.Register<PlayerBrain>();
        Behaviours.Register<EffectBrain>();
        // MobBrain 退役（2026-11-27）：怪物 AI = 原生 SwarmAgent/SwarmSystem（ADR-025 D1）；
        // LEMON_COMBAT_MOBDRIVE=1 回退到 C# MobDrive A/B（其顺手填剑网格）。
        CombatDirector.UseMobDrive =
            (Environment.GetEnvironmentVariable("LEMON_COMBAT_MOBDRIVE") ?? "") == "1";
        bool benchActive =
            int.TryParse(Environment.GetEnvironmentVariable("LEMON_COMBAT_ACTIVE"), out int act)
            && act > 0;
        if (CombatDirector.UseMobDrive) Scripting.Register(new MobDriveSystem());
        else if (!benchActive) Scripting.Register(new MobGridSystem()); // 飞剑目标网格（容量档无剑）
        // 容量档无技能：剑/火球批量系统不注册（省 50k Transform gather ~1.8ms）
        if (!benchActive)
        {
            Scripting.Register(new SwordDriveSystem());
            Scripting.Register(new OrbitDriveSystem());
        }
        Events.Subscribe(GameEvent.Hit, CombatDirector.OnNativeHit);
        Events.Subscribe(GameEvent.Death, CombatDirector.OnNativeDeath);
    }
}
