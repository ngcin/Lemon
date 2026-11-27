// 怪物：追击 + 近战、血量/受击闪白/死亡（每怪一个 LemonBehaviour，验证脚本链路）。
// ⚠ 2026-11-27 性能批起停止挂载：怪物 AI 由 MobSystems.cs 的 MobDriveSystem 批量驱动
//   （1 万怪 × 每帧多次组件跨桥 = CSharpBatch 数十 ms 尖刺的根因）。
//   本文件保留作「逐怪脚本」对照实现，不再注册/Attach。
using System;
using Lemon;
using Lemon.Interop;

public sealed class MobBrain : LemonBehaviour
{
    private const float MoveSpeed = 62f;
    private const float AttackRange = 26f;
    private const float AttackDamage = 5f;   // 怪海密度上调后降低单伤，保玩家可演示技能

    private bool _dead;
    private int _destroyAt;
    private int _nextAttack;
    private uint _curClip;

    protected override void Awake()
    {
        _dead = false;
        _curClip = CombatConfig.MIdleId;
        _nextAttack = Time.FrameCount + 30 + (int)(gameObject.Entity.Id % 40UL);
    }

    protected override void Start()
    {
        Anim.Play(gameObject, CombatConfig.MIdleId, true);
        _curClip = CombatConfig.MIdleId;
    }

    private void SetClip(uint id, bool loop)
    {
        if (_curClip == id) return;
        _curClip = id;
        Anim.Play(gameObject, id, loop);
    }

    protected override void Update()
    {
        if (!gameObject.Alive) return;
        int f = Time.FrameCount;
        var hp = gameObject.GetComponent<Health>();

        if (!_dead && hp.Cur <= 0f)
        {
            _dead = true;
            _destroyAt = f + 30 + (int)(gameObject.Entity.Id % 31UL);
            gameObject.SetComponent(new Velocity { V = new Vec2(0f, 0f) });
            Anim.Play(gameObject, CombatConfig.MDeathId, false);
            _curClip = CombatConfig.MDeathId;
            return;
        }
        if (_dead)
        {
            if (f >= _destroyAt) CombatDirector.QueueDestroy(gameObject);
            return;
        }

        var tf = gameObject.GetComponent<Transform2D>();
        float dx = CombatDirector.PlayerPos.X - tf.Pos.X;
        float dy = CombatDirector.PlayerPos.Y - tf.Pos.Y;
        float dist = MathF.Sqrt(dx * dx + dy * dy);
        if (dist > 0.001f)
        {
            bool inRange = dist <= AttackRange;
            gameObject.SetComponent(new Velocity {
                V = inRange ? new Vec2(0f, 0f)
                            : new Vec2(dx / dist * MoveSpeed, dy / dist * MoveSpeed),
            });
            SetClip(inRange ? CombatConfig.MAttackId : CombatConfig.MWalkId, !inRange);
            if (inRange && f >= _nextAttack)
            {
                PlayerBrain.ApplyDamage(AttackDamage);
                _nextAttack = f + 60;
            }
            var sr = gameObject.GetComponent<SpriteRenderer>();
            byte want = (byte)(sr.Flags & ~CombatConfig.SrFlipX);
            if (dx < -1f) want |= CombatConfig.SrFlipX;
            if (want != sr.Flags) { sr.Flags = want; gameObject.SetComponent(sr); }
        }
    }
}
