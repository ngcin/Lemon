// battle-test 脚本域入口：全部负载在 C# 脚本域（数据-only 工程，不改引擎）。
// GameMain 必须在全局命名空间——宿主按 "GameMain.Configure" 反射入口（放进
// namespace Game = 「类型 0 个」，场景空跑；svr-test / combat-test 同款）。
//
// 批量系统按开关注册（Configure 早于场景装载，但环境变量已可读——combat-test
// GameMain 同款）：批量系统的查询每帧都要付原生 gather（6 万实体约 1 ms/系统，
// 回调体再轻也免不了），所以只有 FLASH=batch 这个 A/B 档才注册 BattleFlashSystem
//（默认 list 档与 naive / off 都不走批量系统）。
using System;
using Lemon;
using Game;

public static class GameMain
{
    public static void Configure()
    {
        Behaviours.Register<BattleSkills>();
        // M9 S6 squad A/B：编队代理导演（Scenes/BattleSquad.scene 挂 SquadBattle）
        Behaviours.Register<SquadBattle>();
        string? flash = Environment.GetEnvironmentVariable("LEMON_BSK_FLASH")?.Trim();
        if (string.Equals(flash, "batch", StringComparison.OrdinalIgnoreCase))
            Scripting.Register(new BattleFlashSystem());
    }
}
