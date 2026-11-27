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
    public static int OrbCasts, OrbHits, NativeKills;
    // 容量测量模式（LEMON_COMBAT_ACTIVE=N）：一次性刷 N 只、无波次/技能，玩家站桩；
    // LEMON_COMBAT_FREEZE=1 = A/B 对照（跳过怪物驱动/分离，只留动画/空间哈希/渲染）。
    public static int BenchActive;
    public static bool FreezeMobs;
    // E4a：怪物 AI = 原生 Swarm（默认）/ C# MobDrive A/B（LEMON_COMBAT_MOBDRIVE=1）
    public static bool UseMobDrive;
    // M12 批②（ADR-026 D3）：诊断夹具（LEMON_COMBAT_YSORT=1）——刷出的精灵全体勾选
    // 「按 Y 排序」，用来量计数排序路径的 5 万门禁（≥55fps）。默认关，既有档零变化。
    public static bool YSort;
    // 诊断：每帧孵化/死亡/命中突发计数（用于与 bench 尖刺帧对齐）
    public static int FrameSpawned, FrameKills, FrameHits, FrameNativeKills;
    // 死亡销毁预算：500 剑扫过万人怪群会同帧产生数千次 Destroy 请求，
    // 集中到下一帧 DestroyCommit 会尖刺；改为隐藏尸体后 ≤100/帧分批销毁。
    private static readonly List<GameObject> s_pendingDestroy = new();
    private const int DestroyPerFrame = 100;
    // 死亡表现队列：死亡后播 30±id 帧死亡动画，到期再进入销毁预算队列。
    // MobBrain 退役（批量驱动）后由事件/近战入口统一登记，避免逐怪 Update。
    private static readonly List<(GameObject g, int due)> s_deaths = new();
    // 批量怪物系统累计的近战伤害（逐帧一次结算——避免逐怪 P/Invoke ApplyDamage）
    private static float s_pendingMelee;
    private static int s_meleeInRange, s_meleePeak;
    // 飘字每帧预算（池 512；万人同屏命中量远超呈现容量，抽样 + 预算双重限流）。
    // 可用 LEMON_COMBAT_FX_PER_FRAME 覆盖（0 = 关飘字，128 = 密集压测）。
    private const int kDefaultFxPerFrame = 16;
    private static int s_fxPerFrame = kDefaultFxPerFrame;
    private static int s_fxBudget;
    private static readonly string[] s_dmgLabels = BuildDmgLabels();

    private readonly List<(GameObject g, int until)> _flashes = new();
    private uint _mobSprite, _hitSprite, _swordSprite, _orbSprite;
    private long _rng = 0x5DEECE66DL;
    private int _mapW, _mapH;
    private int _waveIndex, _waveRemaining, _nextWaveFrame;
    private int _benchRemaining;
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
        s_deaths.Clear();
        s_pendingMelee = 0f;
        s_meleeInRange = s_meleePeak = 0;
        s_fxBudget = s_fxPerFrame;
        Tier = "S";
        TargetMobs = 50;
        Manual = false;
        PlayerPos = new Vec2(0f, 0f);
        PlayerFacing = new Vec2(1f, 0f);
        Player = null;
        Spawned = Kills = Hits = Flashes = Waves = Swords = SwordHits = 0;
        OrbCasts = OrbHits = NativeKills = 0;
        _rng = 0x5DEECE66DL;
        _waveIndex = _waveRemaining = 0;
        _benchRemaining = 0;
        BenchActive = 0;
        FreezeMobs = false;
        YSort = false;
        _spawnStopped = false;        _volleyPending = 0;
        MaxMobs = 200000;
        _gcSampled = false;
    }

    protected override void Start()
    {
        string scale = (Environment.GetEnvironmentVariable("LEMON_COMBAT_SCALE") ?? "S").Trim();
        if (scale.Length > 0) scale = scale.Substring(0, 1).ToUpperInvariant();
        Tier = scale == "M" ? "M" : scale == "L" ? "L" : "S";
        // 用户拍板（十三~十四轮）：20 波 × 10000 只 / 10s 一波，累计 200000 后停刷
        TargetMobs = MaxMobs;
        _nextWaveFrame = Time.FrameCount + 30;   // 首波 0.5s 后
        Manual = (Environment.GetEnvironmentVariable("LEMON_COMBAT_MANUAL") ?? "") == "1";
        // 飘字预算可调（用户"加上看看性能"的 A/B 口）：0 = 关，默认 16，压测可 128
        if (int.TryParse(Environment.GetEnvironmentVariable("LEMON_COMBAT_FX_PER_FRAME"),
                         out int fxPerFrame))
            s_fxPerFrame = System.Math.Clamp(fxPerFrame, 0, 512);
        // 50k 容量测量模式：一次刷满、关 autopilot 技能/移动、无波次；
        // 需配 CombatL 场景（4096×4096）让 5 万只铺开成「活跃但视口子集」形态。
        if (int.TryParse(Environment.GetEnvironmentVariable("LEMON_COMBAT_ACTIVE"), out int active)
            && active > 0)
        {
            BenchActive = System.Math.Clamp(active, 1000, 200000);
            MaxMobs = BenchActive;
            TargetMobs = BenchActive;
            Manual = true;
            _benchRemaining = BenchActive;
            _nextWaveFrame = int.MaxValue;
        }
        FreezeMobs = (Environment.GetEnvironmentVariable("LEMON_COMBAT_FREEZE") ?? "") == "1";
        // M12 批②：按 Y 排序诊断夹具（全体精灵勾选；默认关 = 与批① 逐位同）
        YSort = (Environment.GetEnvironmentVariable("LEMON_COMBAT_YSORT") ?? "") == "1";

        _mobSprite = Assets.SpriteOf(CombatConfig.MobSheet);
        _hitSprite = Assets.SpriteOf(CombatConfig.HitSheet);
        _swordSprite = Assets.SpriteOf(CombatConfig.SwordSprite);
        _orbSprite = Assets.SpriteOf(CombatConfig.OrbSheet);
        if (!Tilemap.TryGetInfo(out _mapW, out _mapH, out int cell))
            Console.Error.WriteLine("[lemon][warn] [combat] 无 tilemap：碰撞/刷点退化为世界坐标");
        Console.Error.WriteLine(
            $"[combat] ready tier={Tier} map={_mapW}x{_mapH} waves=20x10000 every10s " +
            $"cap={MaxMobs} swordSprite={_swordSprite} fxPerFrame={s_fxPerFrame} " +
            $"bench={BenchActive} freeze={(FreezeMobs ? 1 : 0)} " +
            $"ai={(UseMobDrive ? "mobdrive" : "swarm")} ysort={(YSort ? 1 : 0)} => OK");
        // 万人同屏：分离力是 CSharpBatch 之后的第二大头（默认 maxNeighbors=10，
        // 实测 Separation avg≈1ms / max≈47ms）。截断到 4——只影响堆叠紧度，不影响伤害。
        if (FreezeMobs)
            Physics.Separation(maxNeighbors: 0, densityCap: 0); // 静态对照：关分离（真早退）
        else
            Physics.Separation(radius: 32f, strength: 140f, maxNeighbors: 4, densityCap: 4);
            // 注：E2 scanBudget（候选预算）在 50k 收敛怪海实测反而更差（力变弱 → 堆更紧
            // → 查询更贵，8/32 两档 20~22ms vs 无限 19ms）；默认 0 不启用，留给稀疏场。
        _gcStart = GC.GetTotalAllocatedBytes(true);
    }

    /// <summary>M12 批②：刷出精灵的基础 flags（诊断夹具 YSort 时叠 bit3）。</summary>
    private static byte SrFlags =>
        (byte)(CombatConfig.SrEnabled | (YSort ? CombatConfig.SrYSort : 0));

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

    private Vec2 PickSpawnBench()
    {
        if (_mapW <= 0 || _mapH <= 0)
            return new Vec2((Next() % 1600) - 800f, (Next() % 1600) - 800f);
        // 地图中心（= 玩家出生点）为圆心的方格；L 档 240×240 格 ≈ 3840px 宽，
        // 视口 2560×1440 只覆盖其中约 1/4——满足「50k 活跃 + 视口子集」口径。
        int half = _mapW / 2 - 4;
        int r = System.Math.Min(half, 120);
        int cx0 = _mapW / 2, cy0 = _mapH / 2;
        for (int tries = 0; tries < 64; tries++)
        {
            int cx = cx0 + (int)(Next() % (uint)(2 * r + 1)) - r;
            int cy = cy0 + (int)(Next() % (uint)(2 * r + 1)) - r;
            if (cx < 0 || cy < 0 || cx >= _mapW || cy >= _mapH) continue;
            if (!Tilemap.IsWalkable(cx, cy)) continue;
            Tilemap.CellToWorld(cx, cy, out float wx, out float wy);
            return new Vec2(wx, wy);
        }
        return PickSpawn(false); // 兜底（异常贴图/全 solid）
    }

    private GameObject SpawnMob(bool nearPlayer)
    {
        Vec2 pos = BenchActive > 0 ? PickSpawnBench() : PickSpawn(nearPlayer);
        var g = Instantiate.Spawn(_mobSprite, pos);
        if (!g.Alive) return g;
        var sr = g.GetComponent<SpriteRenderer>();
        sr.ColorRGBA = CombatConfig.White;
        sr.Flags = SrFlags;
        sr.SortOrder = 10;
        g.SetComponent(sr);
        var mtf = g.GetComponent<Transform2D>();
        mtf.Scale = new Vec2(2f, 2f);        // 角色视觉放大 2×，与玩家/scene 一致
        g.SetComponent(mtf);
        // 静态 A/B：不加 Velocity → Separation/Movement/SpatialHash 都跳过该实体，
        // 只留 Animator + 渲染提取，用于拆分「AI/物理」与「渲染」成本。
        if (!FreezeMobs)
            g.SetComponent(new Velocity { V = new Vec2(0f, 0f) });
        g.SetComponent(new Health { Max = 40f, Cur = 40f, IFrames = 0f, IFrameWindow = 0f });
        g.SetComponent(new Animator2D {
            ClipId = CombatConfig.MIdleId, Time = 0f, Speed = 1f,
            Loop = 1, PlayOnStart = 1, CurFrame = 0,
        });
        var meta = g.GetComponent<Meta>();
        meta.Team = 1;
        g.SetComponent(meta);
        // E4a（ADR-025 D1）：默认走原生 Swarm；C# MobDrive A/B / 静态 FREEZE 不挂。
        if (!UseMobDrive && !FreezeMobs)
        {
            g.SetComponent(new SwarmAgent {
                Speed = 62f,
                AttackRange = 26f,
                AttackDamage = 5f,
                AttackInterval = 1f,
                WalkClip = CombatConfig.MWalkId,
                AttackClip = CombatConfig.MAttackId,
                Target = Player != null ? Player.gameObject.Entity.Id : 0UL,
            });
        }
        // 2026-11-27：怪物 AI 改 MobDriveSystem 批量驱动（MobBrain 退役）。
        // 每只怪每帧数次 C#↔C++ 组件读写 = CSharpBatch 数十 ms 尖刺的根因。
        Mobs.Add(g);
        Spawned++;
        FrameSpawned++;
        return g;
    }

    protected override void Update()
    {
        int f = Time.FrameCount;
        FrameSpawned = FrameKills = FrameHits = FrameNativeKills = 0;
        s_fxBudget = s_fxPerFrame;
        // 剑本地静态网格帧首复位：即使本帧 0 怪（无 batch 块），剑也不会读到上一帧
        // 的陈旧链/空表 0 值（静态构造已把空表填 -1，这里是每帧清链头）。
        SwordGrid.Begin(f);

        // 批量怪物系统当帧累计的近战伤害：逐帧一次结算（同帧玩家受击只闪一次）
        if (s_pendingMelee > 0f)
        {
            float dmg = s_pendingMelee;
            s_pendingMelee = 0f;
            PlayerBrain.ApplyDamage(dmg);
        }
        if (f % 300 == 0)
        {
            if (s_meleePeak > 0)
                Console.Error.WriteLine(
                    $"[combat] f={f} meleePeak={s_meleePeak} lastFrame={s_meleeInRange}");
            s_meleePeak = 0;
        }
        s_meleeInRange = 0;

        // 每帧最多销毁 100 具尸体（隐藏已由 QueueDestroy 完成）
        if (s_pendingDestroy.Count > 0)
        {
            int n = System.Math.Min(DestroyPerFrame, s_pendingDestroy.Count);
            for (int i = 0; i < n; i++)
                if (s_pendingDestroy[i].Alive) s_pendingDestroy[i].Destroy();
            s_pendingDestroy.RemoveRange(0, n);
        }
        // 死亡动画到期 → 隐藏 + 进入销毁预算队列（swap-remove 保持 O(1)）
        for (int i = s_deaths.Count - 1; i >= 0; i--)
        {
            if (f < s_deaths[i].due) continue;
            var g = s_deaths[i].g;
            s_deaths[i] = s_deaths[^1];
            s_deaths.RemoveAt(s_deaths.Count - 1);
            QueueDestroy(g);
        }
        // 用户拍板（十四轮）：20 波 × 10000 只，每 10s 一波（累计 200000 只）。
        // 波内分批（50/帧，≈3.3s 孵完）避免单帧尖刺；前 8 只贴玩家保证近战可命中。
        const int waveInterval = 600;   // 10s @60Hz
        const int waveSize = 10000;
        const int totalWaves = 20;
        if (BenchActive > 0)
        {
            // 容量测量：250/帧 × 200 帧 = 50k，赶在 bench 预热 240 帧前铺满
            if (_benchRemaining > 0)
            {
                int batch = System.Math.Min(250, _benchRemaining);
                for (int i = 0; i < batch; i++) SpawnMob(false);
                _benchRemaining -= batch;
                if (_benchRemaining == 0)
                    Console.Error.WriteLine($"[combat] f={f} bench-spawn done spawned={Spawned}");
            }
        }
        else if (!_spawnStopped)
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

        // 只在真正发生击杀/命中的帧打印（孵化帧不再刷屏：此前每波 200 行 spawn=50）
        if (FrameKills > 0 || FrameNativeKills > 0 || FrameHits > 0)
            Console.Error.WriteLine(
                $"[combat] f={f} BURST spawn={FrameSpawned} kills={FrameKills} " +
                $"nativeKills={FrameNativeKills} hits={FrameHits}");

        if (f == 480 && BenchActive > 0)
        {
            Console.Error.WriteLine(
                $"[combat] bench f={f} active={BenchActive} spawned={Spawned} " +
                $"freeze={(FreezeMobs ? 1 : 0)} " +
                $"animFinished={Events.ReceivedCount(GameEvent.AnimFinished)} => OK");
        }
        else if (f == 480)
        {
            bool ok = Spawned >= 10000 && Waves >= 1 && Kills > 0 && Hits > 0 &&
                      Flashes > 0 && Swords > 0 && OrbCasts > 0 && OrbHits > 0;
            Console.Error.WriteLine(
                $"[combat] smoke tier={Tier} spawned={Spawned} waves={Waves} kills={Kills} " +
                $"nativeKills={NativeKills} hits={Hits} swordHits={SwordHits} swords={Swords} " +
                $"orbCasts={OrbCasts} orbHits={OrbHits} flashes={Flashes} => {(ok ? "OK" : "FAIL")}");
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
        // 飘字：近战直伤（批量 AI 已经不再逐怪调用本函数，仅玩家普攻/未来直伤走这里）
        PopDamage(hitPos, dmg, CombatConfig.DmgMelee, 1.3f);
        bool dead = hp.Cur <= 0f;
        Anim.Play(mob, dead ? CombatConfig.MDeathId : CombatConfig.MHurtId, false);
        if (dead)
        {
            Kills++;
            FrameKills++;
            MarkDead(mob);
        }
    }

    /// <summary>死亡登记：死亡动画 30±id 帧后进销毁预算队列（替代 MobBrain 的逐怪计时）。</summary>
    public static void MarkDead(GameObject g)
    {
        if (!g.Alive) return;
        g.SetComponent(new Velocity { V = new Vec2(0f, 0f) });
        // 近战入口在调用前已置死亡段；仅在未置时补 Play（native 死亡路径）
        if (!g.TryGetComponent<Animator2D>(out var anim) ||
            anim.ClipId != CombatConfig.MDeathId)
            Anim.Play(g, CombatConfig.MDeathId, false);
        int due = Time.FrameCount + 30 + (int)(g.Entity.Id % 31UL);
        if (s_deaths.Count < 60000) s_deaths.Add((g, due));
        else QueueDestroy(g); // 溢出兜底：立即隐藏（动画让位，绝不漏销毁）
    }

    /// <summary>批量怪物系统累计近战伤害（逐帧一次结算，百万级命中也不逐怪跨桥）。
    /// inRange = 本帧贴身怪数（诊断用，观察怪海对玩家的 DPS 是否失控）。</summary>
    public static void QueueMeleeDamage(float dmg, int inRange)
    {
        if (dmg <= 0f) return;
        s_pendingMelee += dmg;
        s_meleeInRange += inRange;
        if (s_meleeInRange > s_meleePeak) s_meleePeak = s_meleeInRange;
    }

    private static string[] BuildDmgLabels()
    {
        var labels = new string[101];
        for (int i = 0; i < labels.Length; i++) labels[i] = i.ToString();
        return labels;   // 常用伤害值免逐次 ToString 分配
    }

    private static string DmgLabel(float dmg)
    {
        int n = (int)MathF.Round(dmg);
        return (uint)n < (uint)s_dmgLabels.Length ? s_dmgLabels[n] : dmg.ToString("0");
    }

    /// <summary>飘字限流：每帧预算 FxPerFrame；Pop 弹跳 + 颜色区分伤害来源。</summary>
    private static void PopDamage(Vec2 pos, float dmg, uint color, float scale)
    {
        if (s_fxBudget <= 0) return;
        s_fxBudget--;
        // 确定性水平漂移（不用 RNG；同屏多发不全叠成一条竖线）
        float drift = (MathF.Abs(pos.X * 0.37f + pos.Y * 0.61f) % 40f) - 20f;
        Fx.Text(DmgLabel(dmg), pos + new Vec2(0f, -32f), color,
                FxStyle.Pop(scale, 0.7f, drift));
    }

    public static void SpawnImpact(Vec2 pos)
    {
        if (Current == null) return;
        var g = Instantiate.Spawn(Current._hitSprite, pos);
        if (!g.Alive) return;
        var sr = g.GetComponent<SpriteRenderer>();
        sr.Flags = SrFlags;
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
        sr.Flags = SrFlags;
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
        sr.Flags = SrFlags;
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
        bool orb = MathF.Abs(m.P0 - CombatConfig.OrbHitDamage) < 0.5f;
        if (orb) OrbHits++;
        else SwordHits++;
        FrameHits++;

        // 1/4 抽样：3/4 的命中在进入任何原生组件调用前直接返回（事件量限流）。
        // 万人同屏一次齐射可有数万 Hit 事件——逐事件跨桥 + IsAlive 就是尖刺来源。
        if ((Hits & 3) != 0) return;

        var victim = GameObject.From(m.Dst);
        if (!victim.Alive) return;

        // 伤害飘字（用户走查反馈"看不到"）：Pop 弹跳 + 每帧预算，颜色按来源区分
        // （飞剑暖黄 / 火球橙），位置抬到怪物头顶。
        if (victim.TryGetComponent<Transform2D>(out var vt))
            PopDamage(vt.Pos, m.P0, orb ? CombatConfig.DmgOrb : CombatConfig.DmgSword, 1.25f);

        // 闪白/血条维持 1/8（组件读改写 + 事件量双重限流）
        if ((Hits & 7) != 0) return;
        Flash(victim);
        if (victim.TryGetComponent<Health>(out var vh) && vh.Max > 0f)
            Fx.Bar(victim, vh.Cur / vh.Max, 0xFF50F050u, 36f); // 怪物血条（3s 无刷新自隐）
    }

    public static void OnNativeDeath(GameEventMsg m)
    {
        Kills++;
        NativeKills++;
        FrameNativeKills++;
        MarkDead(GameObject.From(m.Src));
    }
}
