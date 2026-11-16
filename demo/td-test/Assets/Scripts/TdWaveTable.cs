// td-test — 波次表数据化载入器（M6a 批② 链路 + ADR-012 用户项目例外口径，
// 克隆 svr-test WaveTableLoader 列契约；挂 Scenes/TowerDefense.scene 的 Director 实体）。
//
// 作者路径（改波次 = 编辑表，不改代码）：
//   Assets/tables/waves.tab（JSON rows，首行 = 列头；GUID 7e59000000000031）
//   列序（与 svr-test waves.tab 一致）：startTime rampMult entryCount
//   e{i}prefab e{i}count e{i}interval e{i}range ×4；prefab 列填 16 位 GUID
//   （GuidLow32.OfHex 换算 → WaveEntry 低 32 位 prefab id）。
// 场景 WaveDirector 留 1 波兜底：表缺失/坏表时游戏仍可开局（降级可玩），
// 表成功载入则整表覆写（表为唯一权威）。
using System;
using Lemon;
using Lemon.Interop;

public sealed class TdWaveTable : LemonBehaviour
{
    internal const string TableGuid = "7e59000000000031";
    internal const int CapAlive = 120;

    protected override void Awake()
    {
        if (!gameObject.TryGetComponent<WaveDirector>(out var wd)) {
            Console.Error.WriteLine("[lemon][warn] TdWaveTable：实体无 WaveDirector 组件");
            return;
        }
        if (!Table.Has(TableGuid)) {
            Console.Error.WriteLine("[lemon][warn] TdWaveTable：波次表缺失"
                                    + "（TableGuid 对不对？）——用场景兜底波次");
            return;
        }
        // 数据行自 1 起（第 0 行 = 列头）；上限 16 = WaveDirector.waves 定长
        int n = Math.Min(Table.Rows(TableGuid) - 1, 16);
        for (int i = 0; i < n; i++) {
            int r = i + 1;
            var def = wd.GetWave(i);
            def.StartTime = Table.Float(TableGuid, r, 0);
            def.RampMult = Table.Float(TableGuid, r, 1);
            def.EntryCount = (byte)Math.Clamp(Table.Int(TableGuid, r, 2), 0, 4);
            for (int e = 0; e < 4; e++) {
                var en = def.GetEntry(e);
                en.PrefabId = GuidLow32.OfHex(Table.Str(TableGuid, r, 3 + e * 4));
                en.Count = (ushort)Table.Int(TableGuid, r, 4 + e * 4);
                en.Interval = Table.Float(TableGuid, r, 5 + e * 4);
                en.Range = Table.Float(TableGuid, r, 6 + e * 4);
                def.SetEntry(e, en);
            }
            wd.SetWave(i, def);
        }
        wd.WaveCount = (byte)n;
        wd.CapAlive = CapAlive;
        gameObject.SetComponent(wd);
        Save.SetString("td.table", n.ToString());
        Console.Error.WriteLine(
            "[td-table] waves=" + n + " cap=" + CapAlive +
            " first t=" + wd.GetWave(0).StartTime + " => OK");
    }
}
