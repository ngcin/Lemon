// td-test 脚本域入口（扩展自 tower-defense 模板 M9 批⑦）
using Lemon;

public static class GameMain
{
    public static void Configure()
    {
        Lemon.Behaviours.Register<TdFlow>();
        Lemon.Behaviours.Register<TdWaveTable>();
        Lemon.Behaviours.Register<TdStress>();
        Lemon.Scripting.Register(new TdBaseScan()); // 注册序 = 帧执行序：基地先就位
        Lemon.Scripting.Register(new TdMobScan());
        Lemon.Scripting.Register(new TdProjScan()); // 诊断：弹体存量
    }
}
