// 环身火球（Fire Orbit）：一个 IForEachSystem 把 8 颗火球沿玩家周围匀速旋转。
// 命中/寿命仍由引擎原生 Hazard + Projectile 负责（与飞剑同架构）：
//   * Hazard 每 0.25s 对半径内 team1 造成 15 伤（Dps = 15 / 0.25）；
//   * Projectile.Lifetime = 8s，到时由 ProjectileLifetimeSystem 回收；
//   * 系统本身只写 Transform2D.Pos/Rot，穿墙（直写位置绕过地形钳制）。
using System;
using Lemon;
using Lemon.Interop;

public sealed class OrbitDriveSystem : IForEachSystem
{
    public string Name => "OrbitDrive";
    // 只有环身火球带 Animator2D；飞剑没有，不会进本系统。
    public Query Query => Query.With<Transform2D, Meta, Animator2D>();

    public unsafe void ForEach(ref readonly Chunk chunk)
    {
        var tf = chunk.Span<Transform2D>();
        var meta = chunk.Span<Meta>();
        var anim = chunk.Span<Animator2D>();
        Vec2 center = CombatDirector.PlayerPos;
        float step = CombatConfig.OrbAngularSpeedDeg * MathF.PI / 180f * Time.DeltaTime;
        for (int i = 0; i < chunk.Length; i++)
        {
            if (meta[i].Team != 3) continue;
            if (anim[i].ClipId != CombatConfig.OrbClipId) continue;
            Vec2 rel = tf[i].Pos - center;
            // 只取当前相对角，再按固定半径推进：玩家平移时整圈跟着平移，
            // 火球之间不需要各自的序号/相位状态。
            float ang = MathF.Atan2(rel.Y, rel.X) + step;
            tf[i].Pos = center + new Vec2(MathF.Cos(ang), MathF.Sin(ang)) * CombatConfig.OrbRadius;
            // 源图彗头朝左（-X），切线方向 = ang + 90° → 旋转角 = ang − 90°。
            tf[i].Rot = ang - MathF.PI / 2f;
        }
    }
}
