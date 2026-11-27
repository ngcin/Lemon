// Flying Sword 的可扩展实现：两个 IForEachSystem，单次 C++ 遍历 + 本地网格查询。
// 替代此前「每剑两个全表扫描」的 O(剑×怪)，复杂度降到 O(怪+剑×邻域)。
// 命中/死亡/寿命交给引擎原生 SpatialHash（Hazard + Projectile），本文件只做目标与位移。
using System;
using Lemon;
using Lemon.Interop;

// ---- 静态空间网格（64px 格，无逐帧分配）------------------------------------
public static class SwordGrid
{
    public const int Cell = 64;
    public const int GridW = 128, GridH = 128;          // 覆盖 8192×8192 世界像素
    public const int MaxMobs = 210000;                  // 与 CombatDirector.MaxMobs 对齐（20 波 × 10000 累计）
    private static readonly int[] s_head = new int[GridW * GridH];
    private static readonly int[] s_next = new int[MaxMobs];
    private static readonly Vec2[] s_pos = new Vec2[MaxMobs];
    private static readonly ulong[] s_id = new ulong[MaxMobs];
    private static readonly EntityHandle[] s_ent = new EntityHandle[MaxMobs];
    private static int s_count;
    private static int s_frame = -1;

    static SwordGrid() { System.Array.Fill(s_head, -1); } // 空网格必须全 -1（0 是合法条目下标）

    public static void Begin(int frame)
    {
        if (s_frame == frame) return;
        s_frame = frame;
        System.Array.Fill(s_head, -1);
        s_count = 0;
    }

    public static unsafe void Add(ulong id, Vec2 pos)
    {
        if (s_count >= MaxMobs) return;
        int cx = (int)(pos.X / Cell), cy = (int)(pos.Y / Cell);
        if (cx < 0 || cy < 0 || cx >= GridW || cy >= GridH) return;
        int cell = cy * GridW + cx;
        int i = s_count++;
        s_id[i] = id; s_pos[i] = pos; s_ent[i] = new EntityHandle { Id = id };
        s_next[i] = s_head[cell]; s_head[cell] = i;
    }

    /// <summary>半径内最近目标（供近战用，避免扫描完整怪物列表）。</summary>
    public static bool Nearest(Vec2 from, float radius, out GameObject target)
    {
        float best = radius * radius;
        target = default;
        bool found = false;
        int minX = System.Math.Max(0, (int)((from.X - radius) / Cell));
        int maxX = System.Math.Min(GridW - 1, (int)((from.X + radius) / Cell));
        int minY = System.Math.Max(0, (int)((from.Y - radius) / Cell));
        int maxY = System.Math.Min(GridH - 1, (int)((from.Y + radius) / Cell));
        for (int cy = minY; cy <= maxY; cy++)
        for (int cx = minX; cx <= maxX; cx++)
        {
            for (int i = s_head[cy * GridW + cx]; i != -1; i = s_next[i])
            {
                float dx = s_pos[i].X - from.X, dy = s_pos[i].Y - from.Y;
                float d2 = dx * dx + dy * dy;
                if (d2 < best) { best = d2; target = GameObject.From(s_ent[i]); found = true; }
            }
        }
        return found;
    }

    /// <summary>
    /// 半径内确定性「伪随机」选目标——对应原版 Trigger_Tracker 的 Math.random 选敌：
    /// 原版从一个就近候选集合里随机挑一个，故剑会拐向不同方向形成弧线；
    /// 这里用 (目标 id × 剑 id) 的哈希打分代替随机，保 Lemon 回放零 RNG 纪律。
    /// </summary>
    public static bool Pick(Vec2 from, float radius, ulong swordKey, out Vec2 target)
    {
        target = default;
        ulong bestScore = ulong.MaxValue;
        bool found = false;
        float r2 = radius * radius;
        ulong mix = swordKey * 0x9E3779B97F4A7C15UL;
        int minX = System.Math.Max(0, (int)((from.X - radius) / Cell));
        int maxX = System.Math.Min(GridW - 1, (int)((from.X + radius) / Cell));
        int minY = System.Math.Max(0, (int)((from.Y - radius) / Cell));
        int maxY = System.Math.Min(GridH - 1, (int)((from.Y + radius) / Cell));
        // 全体候选打分（不设预算）：48 候选版实测会因目标漂移导致命中率下降、
        // 存活怪堆到 2 万+（尖刺反增）；网格合并后单遍历成本已足够低。
        for (int cy = minY; cy <= maxY; cy++)
        for (int cx = minX; cx <= maxX; cx++)
        {
            for (int i = s_head[cy * GridW + cx]; i != -1; i = s_next[i])
            {
                float dx = s_pos[i].X - from.X, dy = s_pos[i].Y - from.Y;
                if (dx * dx + dy * dy > r2) continue;
                ulong score = ((s_id[i] * 2654435761UL) ^ mix) % 1000003UL;
                if (score < bestScore) { bestScore = score; target = s_pos[i]; found = true; }
            }
        }
        return found;
    }
}

/// <summary>剑目标网格填充（2026-11-27 E4a 起独立于 MobDrive）：仅供飞剑/近战
/// 的 C# 本地网格；Swarm 原生系统不消费它。E4a 的 50k 容量档跳过注册（无剑），
/// 正常 20 波注册（C# MobDrive A/B 时由 MobDrive 顺手填，避免双填重复）。</summary>
public sealed class MobGridSystem : IForEachSystem
{
    public string Name => "MobGrid";
    public Query Query => Query.With<Transform2D, Health, Meta>();

    public unsafe void ForEach(ref readonly Chunk chunk)
    {
        var tf = chunk.Span<Transform2D>();
        var hp = chunk.Span<Health>();
        var meta = chunk.Span<Meta>();
        for (int i = 0; i < chunk.Length; i++)
        {
            if (meta[i].Team != 1 || hp[i].Cur <= 0f) continue;
            SwordGrid.Add(chunk.Entities[i].Id, tf[i].Pos);
        }
    }
}

/// <summary>网格填充说明：2026-11-27 起由 MobDrive/MobGrid 在各自遍历中入格
/// （原 MobGridSystem 与 MobDrive 曾合并；E4a 原生 Swarm 不填 C# 网格，故独立版
/// 回归供正常 20 波飞剑使用）。</summary>
/// <summary>一遍历驱动全部飞剑：网格近邻转向 + 直写位置穿墙；伤害/寿命由引擎负责。</summary>
public sealed class SwordDriveSystem : IForEachSystem
{
    public string Name => "SwordDrive";
    public Query Query => Query.With<Transform2D, Meta, Projectile>();

    public unsafe void ForEach(ref readonly Chunk chunk)
    {
        var tf = chunk.Span<Transform2D>();
        var meta = chunk.Span<Meta>();
        for (int i = 0; i < chunk.Length; i++)
        {
            if (meta[i].Team != 3) continue;            // 玩家弹体 = 飞剑
            ulong id = chunk.Entities[i].Id;
            Vec2 p = tf[i].Pos;
            float heading = tf[i].Rot;

            if (SwordGrid.Pick(p, CombatConfig.HomingRange, id, out var target))
            {
                float desired = MathF.Atan2(target.Y - p.Y, target.X - p.X);
                float diff = desired - heading;
                while (diff > MathF.PI) diff -= 2f * MathF.PI;
                while (diff < -MathF.PI) diff += 2f * MathF.PI;
                int rate = (int)CombatConfig.TurnBaseDeg +
                           (int)(id % (ulong)(CombatConfig.TurnDevDeg * 2f + 1f)) -
                           (int)CombatConfig.TurnDevDeg;
                float step = MathF.Min(rate * MathF.PI / 180f * Time.DeltaTime, MathF.Abs(diff));
                heading += diff < 0f ? -step : step;
            }
            Vec2 dir = new(MathF.Cos(heading), MathF.Sin(heading));
            tf[i].Pos = p + dir * (CombatConfig.SwordSpeed * Time.DeltaTime);
            tf[i].Rot = heading;

        }
    }
}
