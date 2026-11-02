// M8.5 批⑥ 样例：脚本域入口（每个项目一份；域装载时跑一次）
//
// 两件事：① 注册脚本类型（注册序 = 跨类型 Update 执行序，单脚本样例无所谓顺序，
// 但真实项目要按"状态闸 → 玩法 → 表现"排）；② 需要的话在 Configure 里挂静态订阅
// （Configure 期订阅随域重建，不走 StateBag）。
using Lemon;

public static class GameMain
{
    public static void Configure()
    {
        Lemon.Behaviours.Register<TowerBrain>();
    }
}
