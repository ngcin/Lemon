// battle-test 总导演（M9 S6 六万同屏战役性能场）：分帧播种 / 兵力保持 / 施法者 /
// 7 技能调度（区域常驻 + 极限连放 + 每边节拍）/ 抽样普查 / 计数裁决 / HUD 与存档。
//
// 战斗链全引擎侧（Shooter 对射、Projectile 命中、Hazard 持续伤害），本脚本只管
// 骨架与节拍。纪律：Update 稳态零托管分配（无 new / 插值 / LINQ / 闭包）——HUD 与
// 裁决行是 30 帧一次 / 一局一次的有意分配；RNG 只用 BattleConfig.Rand()。
using System;
using System.Diagnostics;
using Lemon;
using Lemon.Interop;

namespace Game;

public sealed class BattleSkills : LemonBehaviour
{
    // 每边运行态（下标 0 = 红，1 = 蓝）
    private readonly GameObject[][] _casters = new GameObject[2][];
    private readonly int[] _alive = new int[2];        // 事件记账的兵力
    private readonly int[] _aliveMin = new int[2];
    private readonly int[] _refill = new int[2];       // 待补充量（阵亡 +1，补回 -1）
    private readonly int[] _casterPending = new int[2]; // 待重生施法者
    private readonly int[] _deployed = new int[2];      // 已播种数

    // 区域存活记账环：释放 n 个时 zoneExpire[(f + 寿命) & 1023] += n
    private readonly int[] _zoneExpire = new int[BattleConfig.ZoneExpireRing];

    // 箭雨待发（每边一份：120 支分 3 帧 × 40 支）
    private readonly int[] _arrowPending = new int[2];
    private readonly Vec2[] _arrowTarget = new Vec2[2];

    private readonly Stopwatch _wall = Stopwatch.StartNew();

    private uint _bulletLow;      // Bullet.prefab guid 低 32 位（Start 解析一次）
    private int _zoneSeq;         // 累计释放序号（类型 % 4 + tick 相位）
    private int _zoneSide;        // 区域释放方交替（0 红 / 1 蓝）
    private int _zonesAlive, _zonesAliveMax, _burstMax;
    private int _unitDeaths;

    // 单位 id 环（最近出生的 13 万个单位）+ 抽样普查结果（红蓝合计的估算值）
    private readonly ulong[] _unitIds = new ulong[BattleConfig.IdRingCap];
    private uint _idSeq;
    private int _aliveEst, _onscreenEst, _onscreenMinEst;
    private float _onscreenFracMin;

    private int _stepsSinceHud, _hitsAtLastHud;
    private double _wallLast;
    private long _gcStart;
    private int _gcFrames;
    private bool _verdictPrinted;

    public BattleSkills()
    {
        // 死亡计数（弹体被消耗时也发 Death 事件——必须用 Health 过滤）
        Subscribe(GameEvent.Death, OnDeath);
    }

    protected override void Awake()
    {
        // 分离力调参：3.8×4 px 间距的高密度阵用 12 px 半径（Battle.scene 的 32 是
        // 10 px 间距场口径）；maxNeighbors/densityCap 收紧换近线性省时。
        Lemon.Physics.Separation(radius: BattleConfig.Sepr, maxNeighbors: 2, densityCap: 6);
    }

    protected override void Start()
    {
        BattleConfig.Load();
        _casters[0] = new GameObject[BattleConfig.CastersPerSide];
        _casters[1] = new GameObject[BattleConfig.CastersPerSide];
        _bulletLow = GuidLow32.Of(
            AssetRef.FromHex(BattleAssetIds.BulletPrefab, AssetKind.Prefab));
        BattleFx.Prepare();
        BattleFx.Activate();
        for (int s = 0; s < 2; ++s) _aliveMin[s] = int.MaxValue;
        _idSeq = 0;
        _aliveEst = _onscreenEst = _onscreenMinEst = 0;
        _onscreenFracMin = 1f;
        _wall.Restart();
        _wallLast = 0.0;
        _gcStart = GC.GetTotalAllocatedBytes(true);
    }

    protected override void Update()
    {
        int f = Time.FrameCount;
        ++_stepsSinceHud;
        BattleFx.BeginFrame(f);

        // 测量窗：第 240 帧清零；第 FRAMES-30 帧打一次裁决行
        if (f == BattleConfig.WindowStartFrame) BeginWindow(f);
        else if (f == BattleConfig.Frames - 30 && !_verdictPrinted) {
            _verdictPrinted = true;
            PrintVerdict();
        }

        // aliveMin 每帧刷新；抽样普查每 30 帧一次（第 60 帧起）
        for (int s = 0; s < 2; ++s)
            if (_alive[s] < _aliveMin[s]) _aliveMin[s] = _alive[s];
        if (f >= BattleConfig.CensusInterval * 2 && f % BattleConfig.CensusInterval == 0)
            SampleCensus();

        // 施法者阵亡探测（每 15 帧一次；重生走补充兵通道）
        if (f % 15 == 0) ScanCasters();

        // 分帧播种 → 稳态补充
        for (int s = 0; s < 2; ++s) {
            if (_deployed[s] < BattleConfig.PerSide) SeedSide(s);
            else RefillSide(s);
        }

        if (BattleConfig.Skills != BattleConfig.SkillsOff) DispatchSkills(f);
        if (BattleConfig.Fx != 0) BattleFx.PrewarmBlood(f);
        UpdateHud(f);
    }

    // ---- 单位搭建（照 RedVsBlue.SpawnUnit；差异见批文件 §1.2）----

    /// <summary>列阵播种：idx 每边独立递增，行 = idx % 180、列 = idx / 180；
    /// 施法者按等间隔散布在纵深里（idx = 槽位 × 步长，英雄型、缩放 0.4、HP 400）
    /// ——全挤在最前排会让区域落点（= 敌方施法者位置）过度集中。</summary>
    private void SeedSide(int s)
    {
        int remaining = BattleConfig.PerSide - _deployed[s];
        if (remaining <= 0) return;
        int wave = Math.Min(BattleConfig.SeedPerFrame, remaining);
        uint team = BattleConfig.TeamOf(s);
        float sign = BattleConfig.SideSign(team);
        int stride = CasterStride();
        int made = 0;
        for (int i = 0; i < wave; ++i) {
            int idx = _deployed[s] + i;
            int slot = idx / stride;
            bool caster = idx % stride == 0 && slot < BattleConfig.CastersPerSide;
            var g = SpawnUnit(team, FormationPos(sign, idx), sign, caster);
            if (!g.Alive) break;
            if (caster) _casters[s][slot] = g;
            ++made;
        }
        _deployed[s] += made;
        _alive[s] += made;
    }

    /// <summary>施法者步长（= 兵力 / 施法者数；3 万 ÷ 12 = 2500 → 散布在 12 个纵深层）。</summary>
    private static int CasterStride()
        => Math.Max(1, BattleConfig.PerSide / BattleConfig.CastersPerSide);

    private static Vec2 FormationPos(float sign, int idx)
    {
        int row = idx % BattleConfig.Rows;
        int col = idx / BattleConfig.Rows;
        float y = (row - BattleConfig.Rows * 0.5f) * BattleConfig.PitchY;
        float x = sign * (BattleConfig.FrontGap + col * BattleConfig.PitchX);
        return new Vec2(x, y);
    }

    /// <summary>稳态补充：每边每帧 ≤ 300，且只补 Death 事件累计的缺口（refill 计数）。
    /// 先重生待重生施法者（占同一预算；死亡时已减员，重生照常 +1），再补普通单位。
    /// 位置 = 后半屏 |x| ∈ [560, 636]、y 全高 LCG 抖动。</summary>
    private void RefillSide(int s)
    {
        int budget = BattleConfig.RefillPerFrame;
        uint team = BattleConfig.TeamOf(s);
        float sign = BattleConfig.SideSign(team);
        for (int i = 0; i < BattleConfig.CastersPerSide && _casterPending[s] > 0 && budget > 0;
             ++i) {
            if (_casters[s][i].Entity.Id != 0) continue;
            var g = SpawnRefillUnit(team, sign, true);
            if (!g.Alive) return;
            _casters[s][i] = g;
            --_casterPending[s];
            --budget;
            ++_alive[s];
            if (_refill[s] > 0) --_refill[s];
        }
        while (budget > 0 && _refill[s] > 0) {
            var g = SpawnRefillUnit(team, sign, false);
            if (!g.Alive) break;
            --budget;
            --_refill[s];
            ++_alive[s];
        }
    }

    private GameObject SpawnRefillUnit(uint team, float sign, bool caster)
    {
        float x = sign * (BattleConfig.RefillXMin + BattleConfig.Rand() * BattleConfig.RefillXSpan);
        float y = (BattleConfig.Rand() - 0.5f) * (BattleConfig.RefillYHalf * 2f);
        return SpawnUnit(team, new Vec2(x, y), sign, caster);
    }

    /// <summary>单位 = 无脚本实体（HP 归零当帧引擎排销毁，Death 回调里仍可读组件）。</summary>
    private GameObject SpawnUnit(uint team, Vec2 pos, float sign, bool caster)
    {
        // 出生当帧不可见（SpriteId 归零），Animator2D 下一帧写正确切片格
        var g = BattleCasts.SpawnEntity(BattleConfig.UnitsSprite, pos);
        if (!g.Alive) return g;
        _unitIds[_idSeq++ & BattleConfig.IdRingMask] = g.Entity.Id;

        int t = caster ? 6 + (int)(BattleConfig.Rand() * 5) : (int)(BattleConfig.Rand() * 11);
        if (t > 10) t = 10;
        float r1 = BattleConfig.Rand();
        float r2 = BattleConfig.Rand();
        float r3 = BattleConfig.Rand();

        var meta = g.GetComponent<Meta>();
        meta.Team = team;
        g.SetComponent(meta);

        var sr = g.GetComponent<SpriteRenderer>();
        sr.ColorRGBA = BattleConfig.TeamTint(team);
        g.SetComponent(sr);

        float scale = caster ? BattleConfig.CasterScale : BattleConfig.UnitScale;
        var tf = g.GetComponent<Transform2D>();
        tf.Scale = new Vec2(scale, scale);
        g.SetComponent(tf);

        // 行军：初速朝中线 + Patrol 镜像穿中（a = 出生位、b = 对侧镜像位）
        g.SetComponent(new Velocity { V = new Vec2(-sign * 60f, 0f) });
        g.SetComponent(new Patrol { A = pos, B = new Vec2(-pos.X, pos.Y) });
        g.SetComponent(new Knockback { Decay = 8f });

        float hp = caster ? BattleConfig.CasterHp
            : (t < 6 ? BattleConfig.MonsterHp : BattleConfig.HeroHp);
        g.SetComponent(new Health { Max = hp, Cur = hp });
        g.SetComponent(new Animator2D {
            ClipId = BattleConfig.WalkClipIds[t],
            Speed = 0.9f + r1 * 0.3f,
            Loop = 1,
            PlayOnStart = 1,
        });
        float interval = BattleConfig.Fire * (0.9f + r2 * 0.2f);
        g.SetComponent(new Shooter {
            ProjectileId = _bulletLow,
            Interval = interval,
            Range = BattleConfig.ShooterRange,
            TargetTeam = BattleConfig.EnemyOf(team),
            TargetPolicy = 1, // 开火窗索敌（lazy）
            Cooldown = r3 * interval,
        });
        return g;
    }

    // ---- 死亡事件（Death 也发弹体消耗——Health 过滤；Hazard 命中位置读 Transform2D）----

    private void OnDeath(GameEventMsg m)
    {
        var g = GameObject.From(m.Src);
        if (!g.TryGetComponent<Health>(out _)) return;
        if (!g.TryGetComponent<Meta>(out var meta)) return;
        if (meta.Team != BattleConfig.RedTeam && meta.Team != BattleConfig.BlueTeam) return;
        int s = BattleConfig.SideOf(meta.Team);
        --_alive[s];
        ++_refill[s];
        ++_unitDeaths;
        if (BattleConfig.Fx != 0 && g.TryGetComponent<Transform2D>(out var tf))
            BattleFx.BloodPool(tf.Pos);
    }

    private void ScanCasters()
    {
        for (int s = 0; s < 2; ++s)
            for (int i = 0; i < BattleConfig.CastersPerSide; ++i) {
                var g = _casters[s][i];
                if (g.Entity.Id == 0 || g.Alive) continue;
                _casters[s][i] = default;
                ++_casterPending[s];
            }
    }

    // ---- 抽样普查（每 30 帧）----

    /// <summary>沿单位 id 环按步长取 2048 个句柄，各读一次 Health / Transform2D，估算
    /// 存活数与屏内数（红蓝合计）。不做全量扫描：批量系统的查询每帧都要付原生 gather
    ///（6 万实体约 1 ms/系统），不能为 30 帧一次的普查白付；这里每次普查 ≈ 0.1 ms。</summary>
    private void SampleCensus()
    {
        int step = BattleConfig.IdRingCap / BattleConfig.CensusSample;
        int start = (int)(BattleConfig.RandFx() * step); // 诊断抽样走表现层随机流
        int alive = 0, onscreen = 0;
        for (int k = 0; k < BattleConfig.CensusSample; ++k) {
            ulong id = _unitIds[(start + k * step) & (int)BattleConfig.IdRingMask];
            if (id == 0) continue;
            var g = GameObject.From(new EntityHandle { Id = id });
            if (!g.TryGetComponent<Health>(out var hp) || hp.Cur <= 0f) continue;
            ++alive;
            if (g.TryGetComponent<Transform2D>(out var tf) &&
                MathF.Abs(tf.Pos.X) <= 640f && MathF.Abs(tf.Pos.Y) <= 360f)
                ++onscreen;
        }
        _aliveEst = alive * step;
        _onscreenEst = onscreen * step;
        if (_onscreenEst < _onscreenMinEst) _onscreenMinEst = _onscreenEst;
        float frac = alive > 0 ? (float)onscreen / alive : 0f;
        if (frac < _onscreenFracMin) _onscreenFracMin = frac;
    }

    // ---- 技能调度（全部按 Time.FrameCount 节拍）----

    private void DispatchSkills(int f)
    {
        // 区域到期回收（先于释放：本帧到期的不占额度）
        _zonesAlive -= _zoneExpire[f & BattleConfig.ZoneExpireMask];
        _zoneExpire[f & BattleConfig.ZoneExpireMask] = 0;
        if (_zonesAlive > _zonesAliveMax) _zonesAliveMax = _zonesAlive;

        int released = 0;
        // typical：常驻 ZONES 个区域，单帧最多放 3 个（类型按累计序号 % 4）
        int want = Math.Min(BattleConfig.Zones - _zonesAlive, 3);
        for (int i = 0; i < want; ++i) {
            int seq = _zoneSeq++;
            bool poison = (seq & 3) == 3; // 0,1,2 = 火墙；3 = 毒沼
            uint team = NextZoneTeam();
            ReleaseZone(team, ZoneTarget(team), poison, seq, f);
            ++released;
        }
        // extreme：第 420 帧起每 BURST_PERIOD 帧同帧连放 BURST 个火墙（红蓝交替选目标）
        if (BattleConfig.Skills == BattleConfig.SkillsExtreme &&
            f >= BattleConfig.ZoneBurstStartFrame &&
            (f - BattleConfig.ZoneBurstStartFrame) % BattleConfig.BurstPeriod == 0) {
            for (int i = 0; i < BattleConfig.Burst; ++i) {
                uint team = (i & 1) == 0 ? BattleConfig.RedTeam : BattleConfig.BlueTeam;
                ReleaseZone(team, ZoneTarget(team), false, _zoneSeq++, f);
                ++released;
            }
        }
        if (released > _burstMax) _burstMax = released;

        // 技能 3–7：每边独立节拍（蓝方相位 + 半个周期）
        for (int s = 0; s < 2; ++s) {
            uint team = BattleConfig.TeamOf(s);
            if (Due(f, BattleConfig.CyclonePeriod, s) && PickCasterPos(s, out var p1)) {
                BattleCasts.CastCyclones(team, p1);
                ++BattleCasts.Casts[BattleCasts.CastCyclone];
            }
            if (Due(f, BattleConfig.SparkPeriod, s) && PickCasterPos(s, out var p2)) {
                BattleCasts.CastShockwave(team, p2);
                ++BattleCasts.Casts[BattleCasts.CastSpark];
            }
            if (Due(f, BattleConfig.ArrowPeriod, s) && PickCasterPos(s, out var p3) &&
                TryEnemyAnchor(team, out var target)) {
                _arrowTarget[s] = target;
                _arrowPending[s] = BattleConfig.ArrowCount;
                ++BattleCasts.Casts[BattleCasts.CastArrow];
            }
            if (Due(f, BattleConfig.SwordPeriod, s) && PickCasterPos(s, out var p4)) {
                BattleCasts.CastSwords(team, p4);
                ++BattleCasts.Casts[BattleCasts.CastSword];
            }
            if (Due(f, BattleConfig.FireballPeriod, s) && PickCasterPos(s, out var p5)) {
                BattleCasts.CastFireballs(team, p5);
                ++BattleCasts.Casts[BattleCasts.CastFireball];
            }
        }
        // 箭雨待发：每帧 ≤ 40 支/边（120 支分 3 帧落地）
        for (int s = 0; s < 2; ++s) {
            int n = Math.Min(BattleConfig.ArrowBatch, _arrowPending[s]);
            if (n <= 0) continue;
            BattleCasts.CastArrowRain(BattleConfig.TeamOf(s), _arrowTarget[s], n);
            _arrowPending[s] -= n;
        }
    }

    /// <summary>节拍：红方 f % period == 0；蓝方相位 + 半周期。</summary>
    private static bool Due(int f, int period, int side)
    {
        if (f <= 0) return false;
        int phase = side == 0 ? 0 : period / 2;
        return (f + phase) % period == 0;
    }

    private void ReleaseZone(uint team, Vec2 pos, bool poison, int seq, int f)
    {
        BattleCasts.CastZone(team, pos, poison, seq);
        int life = poison ? BattleConfig.PoisonLifeFrames : BattleConfig.FireWallLifeFrames;
        _zoneExpire[(f + life) & BattleConfig.ZoneExpireMask] += 1;
        ++_zonesAlive;
        if (_zonesAlive > _zonesAliveMax) _zonesAliveMax = _zonesAlive;
        ++BattleCasts.Casts[poison ? BattleCasts.CastPoison : BattleCasts.CastFire];
    }

    /// <summary>目标：敌方随机施法者位置 ± 40 px；该施法者已死 = (-side*300, 0)
    ///（side = 施法方符号 → 落点仍在敌方半屏）。</summary>
    private Vec2 ZoneTarget(uint team)
    {
        uint enemy = BattleConfig.EnemyOf(team);
        int es = BattleConfig.SideOf(enemy);
        var g = _casters[es][CasterIndex()];
        if (g.Alive && g.TryGetComponent<Transform2D>(out var tf))
            return new Vec2(tf.Pos.X + (BattleConfig.Rand() - 0.5f) * 80f,
                            tf.Pos.Y + (BattleConfig.Rand() - 0.5f) * 80f);
        return new Vec2(-BattleConfig.SideSign(team) * 300f, 0f);
    }

    /// <summary>敌方锚点（箭雨落点区中心；敌施法者全死时退回敌方半屏中线）。</summary>
    private bool TryEnemyAnchor(uint team, out Vec2 pos)
    {
        uint enemy = BattleConfig.EnemyOf(team);
        int es = BattleConfig.SideOf(enemy);
        var g = _casters[es][CasterIndex()];
        if (g.Alive && g.TryGetComponent<Transform2D>(out var tf)) {
            pos = tf.Pos;
            return true;
        }
        pos = new Vec2(-BattleConfig.SideSign(team) * 300f, 0f);
        return true;
    }

    private bool PickCasterPos(int side, out Vec2 pos)
    {
        pos = default;
        var g = _casters[side][CasterIndex()];
        if (!g.Alive) return false;
        if (!g.TryGetComponent<Transform2D>(out var tf)) return false;
        pos = tf.Pos;
        return true;
    }

    /// <summary>本方随机施法者下标（LCG；Rand() &lt; 1 → 钳 12 内）。</summary>
    private static int CasterIndex()
    {
        int i = (int)(BattleConfig.Rand() * BattleConfig.CastersPerSide);
        return i >= BattleConfig.CastersPerSide ? BattleConfig.CastersPerSide - 1 : i;
    }

    /// <summary>区域释放方交替（红蓝均衡；与类型序号解耦，保证每边都有火/毒）。</summary>
    private uint NextZoneTeam()
    {
        _zoneSide ^= 1;
        return BattleConfig.TeamOf(_zoneSide);
    }

    // ---- 测量窗 / 裁决行 / HUD ----

    private void BeginWindow(int f)
    {
        BattleFx.BeginWindow();
        _hitsAtLastHud = BattleFx.Hits; // = 0
        _unitDeaths = 0;
        _zonesAliveMax = _zonesAlive;
        _burstMax = 0;
        for (int s = 0; s < 2; ++s) _aliveMin[s] = _alive[s];
        _onscreenMinEst = _onscreenEst;
        _onscreenFracMin = 1f;
        _gcStart = GC.GetTotalAllocatedBytes(true);
        _gcFrames = Math.Max(1, BattleConfig.Frames - 30 - f);
    }

    /// <summary>裁决行 = 单行 ASCII，前缀 [bsk] verdict，结尾 => WORKLOAD OK|FAIL(原因)。
    /// 只判负载是否真的发生（不判帧率）。</summary>
    private void PrintVerdict()
    {
        float sec = (BattleConfig.Frames - 30 - BattleConfig.WindowStartFrame) / 60f;
        if (sec < 0.1f) sec = 0.1f;
        float hitsPerSec = BattleFx.Hits / sec;
        float zoneHitsPerSec = (BattleFx.HitFire + BattleFx.HitPoison + BattleFx.HitCyclone +
                                BattleFx.HitSword) / sec;
        float deathsPerSec = _unitDeaths / sec;
        float perFire = BattleFx.HitFire / sec;
        float perPoison = BattleFx.HitPoison / sec;
        float perCyclone = BattleFx.HitCyclone / sec;
        float perSpark = BattleFx.HitSpark / sec;
        float perArrow = BattleFx.HitArrow / sec;
        float perFireball = BattleFx.HitFireball / sec;
        float perSword = BattleFx.HitSword / sec;
        long gcEnd = GC.GetTotalAllocatedBytes(true);
        double gcBpf = (double)(gcEnd - _gcStart) / Math.Max(1, _gcFrames);

        bool ok = true;
        string reason = "";
        if (BattleConfig.Skills == BattleConfig.SkillsOff) {
            if (hitsPerSec < 2000f) {
                ok = false;
                reason += "hitsPerSec<2000 ";
            }
        } else if (zoneHitsPerSec < 2000f) {
            ok = false;
            reason += "zoneHitsPerSec<2000 ";
        }
        // 兵力保持判据：off 0.9 / typical 0.8 / extreme 0.5。极限档一波 30 个区域同帧落下
        // 会瞬间打掉上万单位（实测阵亡 2 万/秒 > 补充上限 1.8 万/秒），兵力必然下探——
        // 这是负载的结果而不是负载没发生，判据只防「战场已经打空」。
        float aliveMinFrac = BattleConfig.AliveMinFrac;
        float aliveMinReq = aliveMinFrac * BattleConfig.PerSide;
        if (_aliveMin[0] < aliveMinReq || _aliveMin[1] < aliveMinReq) {
            ok = false;
            reason += "aliveMin<" + aliveMinFrac.ToString("0.0", System.Globalization.CultureInfo.InvariantCulture)
                    + "perSide ";
        }
        if (BattleConfig.Skills == BattleConfig.SkillsExtreme &&
            _burstMax < BattleConfig.Burst) {
            ok = false;
            reason += "burstMax<" + BattleConfig.Burst + " ";
        }
        // 「六万同屏」前提：窗内屏内占比（抽样估算）不能掉到 6 成以下——掉下去说明
        // 分离力把军队摊出了视野，读数不再是同屏口径（调小 LEMON_BSK_SEPR）。
        if (_onscreenFracMin < BattleConfig.OnscreenFracFloor) {
            ok = false;
            reason += "onscreenFracMin<" +
                      BattleConfig.OnscreenFracFloor.ToString(
                          "0.0", System.Globalization.CultureInfo.InvariantCulture) + " ";
        }
        if (!ok && reason.Length > 0) reason = reason.Substring(0, reason.Length - 1);

        // 小数按 Invariant 先落串（ASCII 单行；小数点不随系统区域变）
        var inv = System.Globalization.CultureInfo.InvariantCulture;
        string fireText = BattleConfig.Fire.ToString("0.###", inv);
        string hpsText = hitsPerSec.ToString("0.0", inv);
        string zhpsText = zoneHitsPerSec.ToString("0.0", inv);
        string dpsText = deathsPerSec.ToString("0.0", inv);
        string perSkill = perFire.ToString("0.0", inv) + "," + perPoison.ToString("0.0", inv) +
                          "," + perCyclone.ToString("0.0", inv) + "," +
                          perSpark.ToString("0.0", inv) + "," + perArrow.ToString("0.0", inv) +
                          "," + perFireball.ToString("0.0", inv);
        string zoneHits = perFire.ToString("0.0", inv) + "," + perPoison.ToString("0.0", inv) +
                          "," + perCyclone.ToString("0.0", inv) + "," +
                          perSword.ToString("0.0", inv);
        string gcText = gcBpf.ToString("0", inv);
        string fracText = _onscreenFracMin.ToString("0.00", inv);
        Console.Error.WriteLine(
            $"[bsk] verdict perSide={BattleConfig.PerSide} fire={fireText} " +
            $"skills={BattleConfig.SkillsName} flash={BattleConfig.FlashName} " +
            $"fx={BattleConfig.Fx} alive={_alive[0]},{_alive[1]} " +
            $"aliveMin={_aliveMin[0]},{_aliveMin[1]} " +
            $"aliveEst={_aliveEst} onscreenMinEst={_onscreenMinEst} " +
            $"onscreenFracMin={fracText} hitsPerSec={hpsText} " +
            $"zoneHitsPerSec={zhpsText} deathsPerSec={dpsText} perSkill={perSkill} " +
            $"zoneHits={zoneHits} bulletHits={BattleFx.HitBullet} " +
            $"zonesAliveMax={_zonesAliveMax} burstMax={_burstMax} " +
            $"flashPeak={BattleFx.FlashPeak} gcBpf={gcText} => WORKLOAD " +
            (ok ? "OK" : "FAIL(" + reason + ")"));
    }

    private void UpdateHud(int f)
    {
        if (f % BattleConfig.HudIntervalFrames != 0) return;
        double wallNow = _wall.Elapsed.TotalSeconds;
        double dt = wallNow - _wallLast;
        float steps = dt > 0.0 ? (float)(_stepsSinceHud / dt) : 60f;
        float hps = dt > 0.0 ? (float)((BattleFx.Hits - _hitsAtLastHud) / dt) : 0f;
        _wallLast = wallNow;
        _stepsSinceHud = 0;
        _hitsAtLastHud = BattleFx.Hits;

        int red = _alive[0], blue = _alive[1];
        int total = Math.Max(1, red + blue);
        int onscreen = _onscreenEst;
        Ui.Set("battle", $"红 {red}  蓝 {blue}", (float)red / total);
        Ui.Set("perf", $"模拟 {steps:F0}步/s  屏内 {onscreen}  命中/s {hps:F0}  区域 {_zonesAlive}");
        Save.SetString("bsk.steps", steps.ToString("F1"));
        Save.SetString("bsk.red", red.ToString());
        Save.SetString("bsk.blue", blue.ToString());
        Save.SetString("bsk.onscreen", onscreen.ToString());
        Save.SetString("bsk.hitsPerSec", hps.ToString("F0"));
        Save.Flush();
    }
}
