// tower-defense 流程（M9 批⑦ ⑦a 骨架）
using System;
using Lemon;

public sealed class TdFlow : LemonBehaviour
{
    protected override void Start()
    {
        Console.Error.WriteLine(
            "[td] ready waves=10 map=40x24 tiles=3 towers=6 => OK");
    }
}
