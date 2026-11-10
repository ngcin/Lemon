// tower-defense 模板脚本域入口（M9 批⑦）
using Lemon;

public static class GameMain
{
    public static void Configure()
    {
        Lemon.Behaviours.Register<TdFlow>();
        Lemon.Scripting.Register(new TdBaseScan()); // 注册序 = 帧执行序：基地先就位
        Lemon.Scripting.Register(new TdMobScan());
    }
}
