// 玩家：输入→移动、普攻（近战）、技能（飞剑/环身火球）、血量/受击闪白/死亡。
using System;
using Lemon;
using Lemon.Interop;

public sealed class PlayerBrain : LemonBehaviour
{
    private const float MoveSpeed = 110f;
    private const float MeleeRange = 46f;
    private const float MeleeDamage = 24f;
    private const float SkillDamage = 36f;

    private PlayerBrain _self = null!;
    private Vec2 _facing = new(1f, 0f);
    private uint _curClip;
    private bool _dead;
    private int _reviveAt;
    private int _nextMelee, _nextSkill, _nextOrbit;
    private float _lastHp; // E4a：原生 Swarm 直写 Health → C# 按 diff 出受击反馈

    protected override void Awake() { _self = this; }

    protected override void Start()
    {
        CombatDirector.Player = _self;
        var hp = gameObject.GetComponent<Health>();
        // 怪海下玩家需存活才能演示飞剑；容量测量模式给超大 HP，避免死亡/复活噪声
        if (CombatDirector.BenchActive > 0) hp.Max = hp.Cur = 1e9f;
        else hp.Max = hp.Cur = 300f;
        gameObject.SetComponent(hp);
        _lastHp = hp.Cur;
        // M12 批②：诊断夹具（LEMON_COMBAT_YSORT=1）连玩家一起勾选——直接读环境变量
        //（Start 顺序在 PlayerBrain / CombatDirector 之间无保证）；Update 的翻面位
        // 重写保留其它位，bit3 不会丢。
        if ((Environment.GetEnvironmentVariable("LEMON_COMBAT_YSORT") ?? "") == "1")
        {
            var sr = gameObject.GetComponent<SpriteRenderer>();
            sr.Flags |= CombatConfig.SrYSort;
            gameObject.SetComponent(sr);
        }
        _curClip = CombatConfig.PIdleId;
        Anim.Play(gameObject, _curClip, true);
        _nextMelee = Time.FrameCount + 90;
        // Flying Sword CD = 30000ms（TestDemo 原值）@60Hz
        _nextSkill = Time.FrameCount + 60;   // 首卦提前，怪海下也能尽早看到飞剑
        _nextOrbit = Time.FrameCount + 90;   // 环身火球错开 0.5s，便于截图/观察
    }

    private void SetClip(uint id, bool loop)
    {
        if (_curClip == id) return;
        _curClip = id;
        Anim.Play(gameObject, id, loop);
    }

    protected override void Update()
    {
        int f = Time.FrameCount;
        if (!gameObject.Alive) return;
        var hp = gameObject.GetComponent<Health>();
        CombatDirector.PlayerPos = gameObject.GetComponent<Transform2D>().Pos;
        // 玩家血条常驻（每帧刷新续命）；伤害飘字在受击入口按抽样触发
        Fx.Bar(gameObject, hp.Cur / hp.Max, 0xFF30B0F0u, 64f);

        if (_dead)
        {
            gameObject.SetComponent(new Velocity { V = new Vec2(0f, 0f) });
            if (f >= _reviveAt)
            {
                _dead = false;
                hp.Cur = hp.Max;
                gameObject.SetComponent(hp);
                _lastHp = hp.Cur;
                var psr = gameObject.GetComponent<SpriteRenderer>();
                psr.ColorRGBA = CombatConfig.White;
                gameObject.SetComponent(psr);
                SetClip(CombatConfig.PIdleId, true);
            }
            return;
        }
        if (hp.Cur <= 0f)
        {
            _dead = true;
            _reviveAt = f + 60;
            gameObject.SetComponent(new Velocity { V = new Vec2(0f, 0f) });
            Anim.Play(gameObject, CombatConfig.PDeathId, false);
            _curClip = CombatConfig.PDeathId;
            return;
        }

        // E4a：原生 Swarm 直写玩家 Health → 按 diff 出闪白/飘字/受击段。
        // C# MobDrive A/B 的 ApplyDamage 会同步 _lastHp，不会双发。
        if (hp.Cur < _lastHp)
        {
            float lost = _lastHp - hp.Cur;
            CombatDirector.Flash(gameObject);
            var ptf = gameObject.GetComponent<Transform2D>();
            Fx.Text("-" + lost.ToString("0"), ptf.Pos + new Vec2(0f, -44f),
                    CombatConfig.DmgPlayer, FxStyle.Pop(1.4f, 0.8f, 0f));
            Anim.Play(gameObject, CombatConfig.PHurtId, false);
            _lastHp = hp.Cur;
        }

        Vec2 axis = CombatDirector.Manual
            ? Input.Axis
            : new Vec2(MathF.Sin(Time.Elapsed * 0.7f), MathF.Cos(Time.Elapsed * 0.53f));
        gameObject.SetComponent(new Velocity { V = axis * MoveSpeed });
        if (MathF.Abs(axis.X) > 0.01f) _facing = new Vec2(MathF.Sign(axis.X), 0f);
        CombatDirector.PlayerFacing = _facing;

        var sr = gameObject.GetComponent<SpriteRenderer>();
        byte want = (byte)(sr.Flags & ~CombatConfig.SrFlipX);
        // 注意：_facing.X 是 ±1，阈值必须 < 0（原 < -1 永不成立 → 左右不翻转）
        if (_facing.X < -0.5f) want |= CombatConfig.SrFlipX;
        if (want != sr.Flags) { sr.Flags = want; gameObject.SetComponent(sr); }

        bool moving = MathF.Abs(axis.X) + MathF.Abs(axis.Y) > 0.05f;
        SetClip(moving ? CombatConfig.PWalkId : CombatConfig.PIdleId, true);

        bool attack = CombatDirector.Manual ? Input.Attack : f >= _nextMelee;
        bool skill = CombatDirector.Manual ? Input.Confirm : f >= _nextSkill;
        bool orbit = CombatDirector.Manual ? Input.Pause : f >= _nextOrbit;
        if (attack) { Melee(); _nextMelee = f + 42; }
        if (skill) { Cast(); _nextSkill = f + CombatConfig.SkillCooldownFrames; }
        if (orbit) { CastOrbit(); _nextOrbit = f + CombatConfig.OrbCooldownFrames; }
    }

    private void Melee()
    {
        Anim.Play(gameObject, CombatConfig.PAttackId, false);
        _curClip = CombatConfig.PAttackId;
        var p = gameObject.GetComponent<Transform2D>().Pos;
        // 用空间网格近邻，避免每 42 帧扫描 10 万怪的完整列表（曾致 55ms sim 尖刺）
        if (SwordGrid.Nearest(p, MeleeRange, out var best) && best.Alive)
            CombatDirector.ApplyDamage(best, MeleeDamage, best.GetComponent<Transform2D>().Pos);
    }

    private void Cast()
    {
        // TestDemo 104 - Flying Sword：36 把环射（0..350°，10° 步进），原点 = 施法者。
        CombatDirector.SpawnFlySwordVolley();
    }

    private void CastOrbit()
    {
        // 环身火球：8 颗绕玩家匀速旋转，持续 8s；命中走原生 Hazard。
        CombatDirector.SpawnFireOrbit();
    }

    public static void ApplyDamage(float dmg)
    {
        var p = CombatDirector.Player;
        if (p == null || !p.gameObject.Alive) return;
        var go = p.gameObject;
        var hp = go.GetComponent<Health>();
        if (hp.Cur <= 0f) return;
        float lost = MathF.Min(dmg, hp.Cur); // 溢出伤害不显示（1202 → 实际 300）
        hp.Cur -= lost;
        go.SetComponent(hp);
        p._lastHp = hp.Cur; // E4a：同步 diff 基线，避免与 Update 的 diff 双发
        CombatDirector.Flash(go);
        // 玩家受击飘字：批量近战已按帧聚合成一次调用 → 每帧最多一条，不必再抽样
        Fx.Text("-" + lost.ToString("0"), go.GetComponent<Transform2D>().Pos + new Vec2(0f, -44f),
                CombatConfig.DmgPlayer, FxStyle.Pop(1.4f, 0.8f, 0f));
        if (hp.Cur > 0f) Anim.Play(go, CombatConfig.PHurtId, false);
    }
}
