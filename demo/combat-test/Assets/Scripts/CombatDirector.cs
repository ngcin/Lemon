// 战斗验证总控：分波刷怪、Flying Sword 环射、Fire Orbit 环身火球、
// autopilot 裁决行、每帧托管分配采样。
// 静态字段跨 PlayReset 存活，故 Awake 必须全部复位（SDK 纪律）。
using System;
using System.Collections.Generic;
using Lemon;
using Lemon.Interop;

public sealed class CombatDirector : LemonBehaviour
{
    public static CombatDirector? Current;
    public static string Tier = "S";
    public static int TargetMobs = 50;
    public static int MaxMobs = 200000;      // 用户拍板：20 波 × 10000 只
    public static bool Manual;
    public static Vec2 PlayerPos;
    public static Vec2 PlayerFacing = new(1f, 0f);
    public static PlayerBrain? Player;
    public static readonly List<GameObject> Mobs = new();
    public static int Spawned, Kills, Hits, Flashes, Waves, Swords, SwordHits;
    public static int OrbCasts, OrbHits;
    // 诊断：每帧孵化/死亡/命中突发计数（用于与 bench 尖刺帧对齐）
    public static int FrameSpawned, FrameKills, FrameHits, FrameNativeKills;
    // 死亡销毁预算：500 剑扫过万人怪群会同帧产生数千次 Destroy 请求，
    // 集中到下一帧 DestroyCommit 会尖刺；改为隐藏尸体后 ≤100/帧分批销毁。
    private static readonly List<GameObject> s_pendingDestroy = new();
    private const int DestroyPerFrame = 100;

    private readonly List<(GameObject g, int until)> _flashes = new();
    private uint _mobSprite, _hitSprite, _swordSprite, _orbSprite;
    private long _rng = 0x5DEECE66DL;
    private int _mapW, _mapH;
    private int _waveIndex, _waveRemaining, _nextWaveFrame;
    private bool _spawnStopped;
    private static int _volleyPending;
    private static float _volleyBaseDeg, _volleyStepDeg;
    private long _gcStart;
    private bool _gcSampled;

    protected override void Awake()
    {
        Current = this;
        Mobs.Clear();
        _flashes.Clear();
        s_pendingDestroy.Clear();
        Tier = "S";
        TargetMobs = 50;
        Manual = false;
        PlayerPos = new Vec2(0f, 0f);
        PlayerFacing = new Vec2(1f, 0f);
        Player = null;
        Spawned = Kills = Hits = Flashes = Waves = Swords = SwordHits = 0;
        OrbCasts = OrbHits = 0;
        _rng = 0x5DEECE66DL;
        _waveIndex = _waveRemaining = 0;
        _spawnStopped = false;
        _volleyPending = 0;
        MaxMobs = 200000;
        _gcSampled = false;
    }

    protected override void Start()
    {
        string scale = (Environment.GetEnvironmentVariable("LEMON_COMBAT_SCALE") ?? "S").Trim();
        if (scale.Length > 0) scale = scale.Substring(0, 1).ToUpperInvariant();
        Tier = scale == "M" ? "M" : scale == "L" ? "L" : "S";
        // 用户拍板：每 5s 一波，50→100→200→400…累计到 1000 停刷（不再按 tier 给初始量）
        TargetMobs = MaxMobs;
        _nextWaveFrame = Time.FrameCount + 30;   // 首波 0.5s 后
        Manual = (Environment.GetEnvironmentVariable("LEMON_COMBAT_MANUAL") ?? "") == "1";

        _mobSprite = Assets.SpriteOf(CombatConfig.MobSheet);
        _hitSprite = Assets.SpriteOf(CombatConfig.HitSheet);
        _swordSprite = Assets.SpriteOf(CombatConfig.SwordSprite);
        _orbSprite = Assets.SpriteOf(CombatConfig.OrbSheet);
        if (!Tilemap.TryGetInfo(out _mapW, out _mapH, out int cell))
            Console.Error.WriteLine("[lemon][warn] [combat] 无 tilemap：碰撞/刷点退化为世界坐标");
        Console.Error.WriteLine(
            $"[combat] ready tier={Tier} map={_mapW}x{_mapH} waves=20x10000 every10s " +
            $"cap={MaxMobs} swordSprite={_swordSprite} => OK");
        _gcStart = GC.GetTotalAllocatedBytes(true);
    }

    private uint Next()
    {
        _rng = _rng * 6364136223846793005L + 1442695040888963407L;
        return (uint)(_rng >> 33);
    }

    private Vec2 PickSpawn(bool nearPlayer)
    {
        if (_mapW <= 0 || _mapH <= 0)
            return new Vec2((Next() % 400) - 200f, (Next() % 300) - 150f);
        for (int tries = 0; tries < 64; tries++)
        {
            int cx = (int)(Next() % (uint)_mapW);
            int cy = (int)(Next() % (uint)_mapH);
            if (!Tilemap.IsWalkable(cx, cy)) continue;
            Tilemap.CellToWorld(cx, cy, out float wx, out float wy);
            float dx = wx - PlayerPos.X, dy = wy - PlayerPos.Y;
            float d2 = dx * dx + dy * dy;
            // 密度：近处 40..110px、其余 110..420px——保证视口内可见怪群，而非散布全图
            if (nearPlayer ? (d2 > 40f * 40f && d2 < 110f * 110f)
                           : (d2 > 110f * 110f && d2 < 420f * 420f))
                return new Vec2(wx, wy);
        }
        Tilemap.CellToWorld(_mapW / 2, _mapH / 2, out float fx, out float fy);
        return new Vec2(fx + (Next() % 60) - 30f, fy + (Next() % 60) - 30f);
    }

    private GameObject SpawnMob(bool nearPlayer)
    {
        var g = Instantiate.Spawn(_mobSprite, PickSpawn(nearPlayer));
        if (!g.Alive) return g;
        var sr = g.GetComponent<SpriteRenderer>();
        sr.ColorRGBA = CombatConfig.White;
        sr.Flags = CombatConfig.SrEnabled;
        sr.SortOrder = 10;
        g.SetComponent(sr);
        var mtf = g.GetComponent<Transform2D>();
        mtf.Scale = new Vec2(2f, 2f);        // 角色视觉放大 2×，与玩家/scene 一致
        g.SetComponent(mtf);
        g.SetComponent(new Velocity { V = new Vec2(0f, 0f) });
        g.SetComponent(new Health { Max = 40f, Cur = 40f, IFrames = 0f, IFrameWindow = 0f });
        g.SetComponent(new Animator2D {
            ClipId = CombatConfig.MIdleId, Time = 0f, Speed = 1f,
            Loop = 1, PlayOnStart = 1, CurFrame = 0,
        });
        var meta = g.GetComponent<Meta>();
        meta.Team = 1;
        g.SetComponent(meta);
        SceneOps.AttachScript(g.Entity, Behaviours.TypeIdOf<MobBrain>());
        Mobs.Add(g);
        Spawned++;
        FrameSpawned++;
        return g;
    }

    protected override void Update()
    {
        int f = Time.FrameCount;
        FrameSpawned = FrameKills = FrameHits = FrameNativeKills = 0;

        // 每帧最多销毁 100 具尸体（隐藏已由 QueueDestroy 完成）
        if (s_pendingDestroy.Count > 0)
        {
            int n = System.Math.Min(DestroyPerFrame, s_pendingDestroy.Count);
            for (int i = 0; i < n; i++)
                if (s_pendingDestroy[i].Alive) s_pendingDestroy[i].Destroy();
            s_pendingDestroy.RemoveRange(0, n);
        }
        // 用户拍板：20 波，每波 5000 只，每 15s 一波（累计 100000 只）。
        // 波内分批（50/帧，≈1.7s 孵完）避免单帧尖刺；前 8 只贴玩家保证近战可命中。
        const int waveInterval = 600;   // 10s @60Hz
        const int waveSize = 10000;
        const int totalWaves = 20;
        if (!_spawnStopped)
        {
            if (_waveRemaining == 0 && f >= _nextWaveFrame && _waveIndex < totalWaves)
            {
                _waveRemaining = waveSize;
                _waveIndex++;
                Waves++;
                _nextWaveFrame = f + waveInterval;
                Console.Error.WriteLine(
                    $"[combat] f={f} wave={Waves}/{totalWaves} size={waveSize} total={Spawned + waveSize}");
            }
            if (_waveRemaining > 0)
            {
                int batch = System.Math.Min(50, _waveRemaining);
                for (int i = 0; i < batch; i++, _waveRemaining--)
                    SpawnMob(Spawned < 8);
                if (_waveRemaining == 0 && _waveIndex >= totalWaves) _spawnStopped = true;
            }
        }

        // 齐射分批孵化：≤30/帧，避免 500 剑同帧结构命令尖刺（kBatchStructHeadroom=1024）
        if (_volleyPending > 0)
        {
            int batch = System.Math.Min(20, _volleyPending);
            for (int i = 0; i < batch; i++, _volleyPending--)
                SpawnOneSword(_volleyPending);
        }

        for (int i = _flashes.Count - 1; i >= 0; i--)
        {
            if (f < _flashes[i].until) continue;
            var g = _flashes[i].g;
            if (g.Alive && g.TryGetComponent<SpriteRenderer>(out var sr))
            {
                sr.ColorRGBA = CombatConfig.White;
                g.SetComponent(sr);
            }
            _flashes.RemoveAt(i);
        }

        if (FrameSpawned > 40 || FrameKills > 150 || FrameNativeKills > 100 || FrameHits > 250)
            Console.Error.WriteLine(
                $"[combat] f={f} BURST spawn={FrameSpawned} kills={FrameKills} " +
                $"nativeKills={FrameNativeKills} hits={FrameHits}");

        if (f == 480)
        {
            bool ok = Spawned >= 10000 && Waves >= 1 && Kills > 0 && Hits > 0 &&
                      Flashes > 0 && Swords > 0 && OrbCasts > 0 && OrbHits > 0;
            Console.Error.WriteLine(
                $"[combat] smoke tier={Tier} spawned={Spawned} waves={Waves} kills={Kills} " +
                $"hits={Hits} swordHits={SwordHits} swords={Swords} orbCasts={OrbCasts} " +
                $"orbHits={OrbHits} flashes={Flashes} => {(ok ? "OK" : "FAIL")}");
        }
        if (f == 540 && !_gcSampled) _gcStart = GC.GetTotalAllocatedBytes(true);
        if (f == 600 && !_gcSampled)
        {
            _gcSampled = true;
            long end = GC.GetTotalAllocatedBytes(true);
            double perFrame = (end - _gcStart) / 60.0;
            Console.Error.WriteLine(
                $"[combat-perf] tier={Tier} gcAllocPerFrame={perFrame:0}B " +
                $"(rawStart={_gcStart} rawEnd={end})");
        }
    }

    /// <summary>怪死亡入口：立刻隐藏尸体（关 SpriteRenderer），销毁排队按帧预算摊开。</summary>
    public static void QueueDestroy(GameObject g)
    {
        if (!g.Alive) return;
        if (g.TryGetComponent<SpriteRenderer>(out var sr))
        {
            sr.Flags = 0;
            g.SetComponent(sr);
        }
        if (s_pendingDestroy.Count < 5000)
            s_pendingDestroy.Add(g);
        else
            g.Destroy();
    }

    public static void Flash(GameObject g)
    {
        if (!g.Alive) return;
        var sr = g.GetComponent<SpriteRenderer>();
        sr.ColorRGBA = CombatConfig.Flash;
        g.SetComponent(sr);
        Flashes++;
        // 怪海命中量极大时限制闪白条目，避免 List 无限增长引发 GC 尖刺
        if (Current != null && Current._flashes.Count < 256)
            Current._flashes.Add((g, Time.FrameCount + 5));
    }

    public static void ApplyDamage(GameObject mob, float dmg, Vec2 hitPos)
    {
        if (!mob.Alive || !mob.TryGetComponent<Health>(out var hp)) return;
        if (hp.Cur <= 0f) return;
        hp.Cur -= dmg;
        mob.SetComponent(hp);
        Hits++;
        Flash(mob);
        SpawnImpact(hitPos);
        bool dead = hp.Cur <= 0f;
        Anim.Play(mob, dead ? CombatConfig.MDeathId : CombatConfig.MHurtId, false);
        if (dead)
        {
            mob.SetComponent(new Velocity { V = new Vec2(0f, 0f) });
            Kills++;
            FrameKills++;
        }
    }

    public static void SpawnImpact(Vec2 pos)
    {
        if (Current == null) return;
        var g = Instantiate.Spawn(Current._hitSprite, pos);
        if (!g.Alive) return;
        var sr = g.GetComponent<SpriteRenderer>();
        sr.Flags = CombatConfig.SrEnabled;
        sr.SortOrder = 20;
        g.SetComponent(sr);
        g.SetComponent(new Animator2D {
            ClipId = CombatConfig.ImpactId, Time = 0f, Speed = 1f,
            Loop = 0, PlayOnStart = 1, CurFrame = 0,
        });
        g.SetComponent(new Velocity { V = new Vec2(0f, 0f) });
        SceneOps.AttachScript(g.Entity, Behaviours.TypeIdOf<EffectBrain>());
    }

    // ---- Flying Sword：剑数 = 场上活怪数 / 2（用户拍板），全周均匀铺开 ----
    // 不在这里一次性 spawn：登记待孵化量，由 Update 每帧 ≤30 把分批落地。
    public static void SpawnFlySwordVolley()
    {
        if (Current == null) return;
        int count = CombatConfig.SwordCount;   // 用户拍板：固定 500 把
        _volleyStepDeg = 360f / count;
        _volleyBaseDeg = MathF.Atan2(PlayerFacing.Y, PlayerFacing.X) * 180f / MathF.PI;
        _volleyPending += count;
        Console.Error.WriteLine(
            $"[combat] f={Time.FrameCount} volley swords={count} step={_volleyStepDeg:F1}deg");
    }

    /// <summary>一把剑 = 原生实体：无脚本/无点光；命中与重复伤害走引擎 SpatialHash。</summary>
    private static void SpawnOneSword(int index)
    {
        if (Current == null) return;
        float rad = (_volleyBaseDeg + index * _volleyStepDeg) * MathF.PI / 180f;
        var g = Instantiate.Spawn(Current._swordSprite, PlayerPos);
        if (!g.Alive) return;
        var sr = g.GetComponent<SpriteRenderer>();
        sr.Flags = CombatConfig.SrEnabled;
        sr.ColorRGBA = CombatConfig.SwordTint;
        sr.SortOrder = 12;
        g.SetComponent(sr);
        var tf = g.GetComponent<Transform2D>();
        tf.Rot = rad;
        tf.Scale = new Vec2(CombatConfig.SwordScale, CombatConfig.SwordScale);
        g.SetComponent(tf);
        var meta = g.GetComponent<Meta>();
        meta.Team = 3;                                  // 玩家弹体 → 对 team1 敌对
        g.SetComponent(meta);
        // 引擎自动处理：Hazard 每 400ms 对半径内敌对目标造成 dps*interval=30 伤；
        // Projectile 仅作寿命载体（hitRadius=0 避免二次命中），到时自动销毁。
        g.SetComponent(new Hazard {
            Dps = (CombatConfig.PlayerAttack * 2f - CombatConfig.MobDefense) / 0.4f,
            TickInterval = CombatConfig.HitIntervalFrames / 60f,
            TickPhase = 0f,
            Radius = CombatConfig.SwordHitRadius,
        });
        g.SetComponent(new Projectile {
            Speed = CombatConfig.SwordSpeed,
            Lifetime = (CombatConfig.SwordLifeMinFrames + (g.Entity.Id % (ulong)CombatConfig.SwordLifeSpanFrames)) / 60f,
            Damage = 0f, Pierce = 255, HitRadius = 0f, Knockback = 0f,
        });
        // 剑体 sprite 已烘焙白刃 + 青色光束/光晕：每把剑完全一致，无点光/拖尾实体差异。
        Swords++;
        FrameSpawned++;
    }

    // ---- Fire Orbit：8 颗火球绕玩家匀速旋转（用户新技能）-------------------
    // 火球本体 = 无脚本原生实体：Hazard 负责命中，Projectile 负责寿命回收，
    // OrbitDriveSystem 每帧把位置绕玩家旋转。位置在生成时就铺满全周。
    public static void SpawnFireOrbit()
    {
        if (Current == null) return;
        int count = CombatConfig.OrbCount;
        for (int i = 0; i < count; i++)
        {
            float ang = MathF.Tau * i / count;
            var p = PlayerPos + new Vec2(MathF.Cos(ang), MathF.Sin(ang)) * CombatConfig.OrbRadius;
            SpawnOneOrb(p, ang, i);
        }
        OrbCasts++;
        Console.Error.WriteLine(
            $"[combat] f={Time.FrameCount} fireOrbit orbs={count} " +
            $"r={CombatConfig.OrbRadius:0} speed={CombatConfig.OrbAngularSpeedDeg:0}deg/s " +
            $"life={CombatConfig.OrbLifeFrames / 60f:0.#}s");
    }

    private static void SpawnOneOrb(Vec2 pos, float ang, int index)
    {
        if (Current == null) return;
        var g = Instantiate.Spawn(Current._orbSprite, pos);
        if (!g.Alive) return;
        var sr = g.GetComponent<SpriteRenderer>();
        sr.Flags = CombatConfig.SrEnabled;
        sr.ColorRGBA = CombatConfig.OrbTint;
        sr.SortOrder = 14;                       // 飞剑 12 之上，怪/玩家 10 之上
        g.SetComponent(sr);
        var tf = g.GetComponent<Transform2D>();
        tf.Pos = pos;
        // 源图彗头朝左（本征朝向 = -X = 180°），切线方向 = ang + 90°；
        // 旋转角 = (ang + 90°) − 180° = ang − 90°，让彗头朝运动方向。
        tf.Rot = ang - MathF.PI / 2f;
        tf.Scale = new Vec2(CombatConfig.OrbScale, CombatConfig.OrbScale);
        g.SetComponent(tf);
        var meta = g.GetComponent<Meta>();
        meta.Team = 3;                           // 玩家弹体 → 对 team1 敌对
        g.SetComponent(meta);
        g.SetComponent(new Animator2D {
            ClipId = CombatConfig.OrbClipId, Time = 0f, Speed = 1f,
            Loop = 1, PlayOnStart = 1, CurFrame = 0,
        });
        // 每颗火球独立 tick，相位错开避免 8 颗同帧齐爆事件。
        float interval = CombatConfig.OrbHitIntervalFrames / 60f;
        g.SetComponent(new Hazard {
            Dps = CombatConfig.OrbHitDamage / interval,
            TickInterval = interval,
            TickPhase = 0.02f * index,
            Radius = CombatConfig.OrbHitRadius,
        });
        g.SetComponent(new Projectile {
            Speed = 0f,
            Lifetime = CombatConfig.OrbLifeFrames / 60f,
            Damage = 0f, Pierce = 255, HitRadius = 0f, Knockback = 0f,
        });
        FrameSpawned++;
    }

    // 原生命中/死亡反馈（Hazard 发 Hit{src=剑/火球, dst=怪}；Death{src=怪}）
    public static void OnNativeHit(GameEventMsg m)
    {
        Hits++;
        // Hazard 命中携带本拍伤害（P0）：火球 15 / 飞剑 30，据此分别计数。
        if (MathF.Abs(m.P0 - CombatConfig.OrbHitDamage) < 0.5f) OrbHits++;
        else SwordHits++;
        FrameHits++;
        // 10000 怪 × 500 剑同帧命中量极大：反馈按 1/8 抽样，
        // 避免每次命中都做组件读改写/字符串分配造成 ScriptEventDispatch 尖刺。
        if ((Hits & 7) != 0) return;
        var victim = GameObject.From(m.Dst);
        Flash(victim);
        if (victim.Alive)
        {
            if (victim.TryGetComponent<Health>(out var vh0) && vh0.Cur <= 0f)
                FrameNativeKills++;
            if (victim.TryGetComponent<Transform2D>(out var vt))
                Fx.Text("30", vt.Pos, 0xFFFF7060u);            // 掉血飘字（呈现层，不入回放）
            if (victim.TryGetComponent<Health>(out var vh) && vh.Max > 0f)
                Fx.Bar(victim, vh.Cur / vh.Max, 0xFF50F050u, 36f); // 怪物血条（3s 无刷新自隐）
        }
    }

    public static void OnNativeDeath(GameEventMsg m) { Kills++; }
}
