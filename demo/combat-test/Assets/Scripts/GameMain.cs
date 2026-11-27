// combat-test 脚本域入口：全部玩法在 C# 脚本域（数据-only 工程，不改引擎）。
using Lemon;
using Lemon.Interop;

public static class GameMain
{
    public static void Configure()
    {
        Behaviours.Register<CombatDirector>();
        Behaviours.Register<PlayerBrain>();
        Behaviours.Register<MobBrain>();
        Behaviours.Register<EffectBrain>();
        // 飞剑/环身火球不再逐个 behaviour：批量遍历 + 引擎原生命中/寿命
        Scripting.Register(new MobGridSystem());
        Scripting.Register(new SwordDriveSystem());
        Scripting.Register(new OrbitDriveSystem());
        Events.Subscribe(GameEvent.Hit, CombatDirector.OnNativeHit);
        Events.Subscribe(GameEvent.Death, CombatDirector.OnNativeDeath);
    }
}
