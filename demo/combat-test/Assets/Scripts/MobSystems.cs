// 怪物 AI 的批量实现（2026-11-27 性能批）：
// 每只怪不再挂 LemonBehaviour（MobBrain）——1 万怪 × 每帧数次 C#↔C++ 组件读写
// 会把 CSharpBatch 推到数十 ms（bench 实测 avg 2.1ms / max 41ms）。
// 改为两个 IForEachSystem：C++ 一次遍历 + 块内纯托管循环原地写组件，
// 复杂度 O(怪)，零逐怪 P/Invoke。
//
// 识别口径：只处理 Animator2D.ClipId ∈ 怪物 clip 集（MIdle/MWalk/MAttack/MHurt）。
// 玩家（P 系 clip）、火球（OrbClip）、命中特效（ImpactClip）因此在同一遍历里自然跳过，
// 不需要 Meta/Health 进查询（Query.With 上限 3 组件）。
// 死亡由事件/近战入口打 MDeath 标记并隐藏，本系统看到 MDeath 即跳过。
using System;
using Lemon;
using Lemon.Interop;

/// <summary>怪物驱动：追击/停步、动画段切换、近战伤害累计。</summary>
public sealed class MobDriveSystem : IForEachSystem
{
    public string Name => "MobDrive";
    // 4 组件单遍（E3）：位移 + 速度 + 动画 + sprite（flip）；伤害走 CombatDirector
    // 的静态累计口，逐帧一次结算。
    public Query Query => Query.With<Transform2D, Velocity, Animator2D, SpriteRenderer>();

    private const float MoveSpeed = 62f;
    private const float AttackRange = 26f;
    private const float AttackDamage = 5f;

    public unsafe void ForEach(ref readonly Chunk chunk)
    {
        if (CombatDirector.FreezeMobs) return; // 容量 A/B 静态对照
        var tf = chunk.Span<Transform2D>();
        var vel = chunk.Span<Velocity>();
        var anim = chunk.Span<Animator2D>();
        var sr = chunk.Span<SpriteRenderer>();
        Vec2 player = CombatDirector.PlayerPos;
        float attackR2 = AttackRange * AttackRange;
        int inRangeCount = 0;

        // 顺手把活怪装进剑的本地空间网格（原 MobGridSystem 全量遍历退役）
        SwordGrid.Begin(Time.FrameCount);

        for (int i = 0; i < chunk.Length; i++)
        {
            uint clip = anim[i].ClipId;
            if (!IsMobClip(clip) || clip == CombatConfig.MDeathId) continue;
            SwordGrid.Add(chunk.Entities[i].Id, tf[i].Pos);

            float dx = player.X - tf[i].Pos.X;
            float dy = player.Y - tf[i].Pos.Y;
            float d2 = dx * dx + dy * dy;
            bool inRange = d2 <= attackR2;

            if (inRange)
            {
                vel[i].V = new Vec2(0f, 0f);
                inRangeCount++;
            }
            else
            {
                float dist = MathF.Sqrt(d2);
                if (dist > 0.001f)
                    vel[i].V = new Vec2(dx / dist * MoveSpeed, dy / dist * MoveSpeed);
                else
                    vel[i].V = new Vec2(0f, 0f);
            }

            uint want = inRange ? CombatConfig.MAttackId : CombatConfig.MWalkId;
            if (clip != want)
            {
                anim[i].ClipId = want;
                anim[i].Time = 0f;
                anim[i].Loop = inRange ? (byte)0 : (byte)1;
                anim[i].CurFrame = 0xFFFF;   // 段起点哨兵（同 Anim.Play 语义）
                anim[i].Ended = 0;
            }

            // 朝向（原 MobSpriteSystem 合并进本遍，省一次 O(怪) 遍历）
            byte flags = (byte)(sr[i].Flags & ~CombatConfig.SrFlipX);
            if (player.X - tf[i].Pos.X < -1f)
                flags |= CombatConfig.SrFlipX;
            if (flags != sr[i].Flags) sr[i].Flags = flags;
        }

        // 近战伤害按“每只怪每 60 帧 5 伤”折算为本帧应扣量：逐帧平滑，
        // 避免相位共振造成单帧数十只怪同时出手的假爆发（旧逐怪脚本同样是 60 帧节拍）。
        if (inRangeCount > 0)
            CombatDirector.QueueMeleeDamage(inRangeCount * AttackDamage / 60f, inRangeCount);
    }

    internal static bool IsMobClip(uint clip) =>
        clip == CombatConfig.MIdleId || clip == CombatConfig.MWalkId ||
        clip == CombatConfig.MAttackId || clip == CombatConfig.MHurtId ||
        clip == CombatConfig.MDeathId;
}
