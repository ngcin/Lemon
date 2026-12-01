// battle-test 编队代理模式导演（M9 S6 squad A/B）：视觉仍是 6 万兵（每边 300 队 × 100
// 名成员），但逻辑侧只有 600 个编队——伤害 / 死亡 / 索敌都按队结算。成员只有
// SpriteRenderer + Animator2D + Hierarchy（无 Meta / Health / Velocity / Shooter），
// 不进命中候选、分离与 AI；技能 / 闪红 / 血迹全部复用（BattleCasts、SquadFx）。
// 与 BattleSkills（逐单位模式）做同负载 A/B：差异只在"逻辑降维"，布阵出生即列阵不行军。
//
// 四处最容易踩的坑（都按引擎语义处理）：
//   * 每队 100 个成员句柄在播种时沿 Hierarchy 链缓存（成员没有 Meta，只能这么找）；
//   * Animator2D.clipId 是运行时派生值，prefab 档里是 0——出生后按成员类型补写 walk clip；
//   * 单 tick 结构余量 1024（D5）：每队 = 101 实体创建，播种/重生预算 ≤ 6 队/帧；
//   * Scene Destroy 不递归：阵亡要逐个销毁 100 个成员再销毁根。
//
// 纪律：Update 稳态零托管分配（无 new / 插值 / LINQ / 闭包）——HUD 与裁决行是 30 帧一次 /
// 一局一次的有意分配；玩法随机 = BattleConfig.Rand()，表现随机 = RandFx()。
using System;
using System.Diagnostics;
using System.Globalization;
using Lemon;
using Lemon.Interop;

namespace Game;

public sealed class SquadBattle : LemonBehaviour
{
    private const int Sides = 2;

    // 每边运行态（下标 0 = 红，1 = 蓝）
    private readonly int[] _alive = new int[Sides];       // 活队数
    private readonly int[] _aliveMin = new int[Sides];
    private readonly int[] _memberMin = new int[Sides];   // 成员数最小值（= 活队 × 每队成员）

    // 槽位（队）状态：下标 = side * _squadsPerSide + slot
    private int _squadsPerSide, _memberPerSquad, _squadTotal;
    private GameObject[] _roots = Array.Empty<GameObject>();
    private EntityHandle[] _members = Array.Empty<EntityHandle>(); // = SquadFx.Members（平铺）
    private byte[] _memberVis = Array.Empty<byte>();  // 成员当前是否显形（P0：渐进补员/伤亡）
    private int[] _shown = Array.Empty<int>();        // 每队当前显形成员数
    private float[] _phase = Array.Empty<float>();    // 每队摆动相位
    private int _hideStride = 37;                     // 伤亡/补员的显示顺序步长（与队成员数互质）
    private float _marchX;                            // 开局两军向中线推进的剩余距离（px，随时间归零）
    private byte[] _live = Array.Empty<byte>();       // 1 = 该槽有活队
    private int[] _readyFrame = Array.Empty<int>();   // 该槽下次可播种帧（阵亡 = f + 重生延迟）
    private float[] _interval = Array.Empty<float>(); // 齐射间隔（Fire × 0.9–1.1）
    private float[] _cooldown = Array.Empty<float>();
    private Vec2[] _pos = Array.Empty<Vec2>();        // 槽位中心（出生即固定）
    private int[] _queue = Array.Empty<int>();        // 每边待播种 FIFO（槽号，环形）
    private readonly int[] _queueHead = new int[Sides];
    private readonly int[] _queueCount = new int[Sides];
    private readonly int[] _casterSlot = new int[Sides * BattleConfig.SquadCastersPerSide];
    private int _nextSide;                            // 播种交替（红蓝均匀）

    private AssetRef _redPrefab, _bluePrefab;

    // 区域存活记账环（同 BattleSkills：释放 n 个时 zoneExpire[(f + 寿命) & 1023] += n）
    private readonly int[] _zoneExpire = new int[BattleConfig.ZoneExpireRing];
    private int _zoneSeq, _zoneSide, _zonesAlive, _zonesAliveMax, _burstMax;

    // 箭雨待发（每边一份：120 支分 3 帧 × 40 支）
    private readonly int[] _arrowPending = new int[Sides];
    private readonly Vec2[] _arrowTarget = new Vec2[Sides];

    // 计数
    private int _volleys, _volleyHits, _squadDeaths;
    private int _onscreenMembers;
    private int _visibleMin = int.MaxValue;   // 窗口内最小实际显形成员数（血量渐进伤亡后）
    private float _onscreenFracMin = 1f;
    private int _aliveSamples, _censusCount;          // 普查累加（齐射期望率用）

    private readonly Stopwatch _wall = Stopwatch.StartNew();
    private int _stepsSinceHud, _hitsAtLastHud;
    private double _wallLast;
    private long _gcStart;
    private int _gcFrames;
    private bool _verdictPrinted;

    public SquadBattle()
    {
        // 阵亡（Hazard / 弹体在引擎系统里结算，根先被引擎排销毁）→ 补销毁 100 个成员
        Subscribe(GameEvent.Death, OnDeath);
    }

    protected override void Start()
    {
        BattleConfig.Load();
        _memberPerSquad = BattleConfig.SquadMembersPerSquad;
        _squadsPerSide = Math.Max(1, BattleConfig.PerSide / _memberPerSquad);
        _squadTotal = _squadsPerSide * Sides;

        _roots = new GameObject[_squadTotal];
        _live = new byte[_squadTotal];
        _readyFrame = new int[_squadTotal];
        _interval = new float[_squadTotal];
        _cooldown = new float[_squadTotal];
        _pos = new Vec2[_squadTotal];
        _queue = new int[_squadTotal];
        _memberVis = new byte[_squadTotal * _memberPerSquad];
        _shown = new int[_squadTotal];
        _phase = new float[_squadTotal];
        _hideStride = Gcd(37, _memberPerSquad) == 1 ? 37
                    : (Gcd(31, _memberPerSquad) == 1 ? 31 : 1);
        SquadFx.Prepare(_squadTotal, _memberPerSquad);
        _members = SquadFx.Members;

        int stride = Math.Max(1, _squadsPerSide / BattleConfig.SquadCastersPerSide);
        for (int s = 0; s < Sides; ++s) {
            int b = s * _squadsPerSide;
            for (int slot = 0; slot < _squadsPerSide; ++slot) {
                _pos[b + slot] = FormationPos(s, slot);
                _queue[b + slot] = slot;              // 初始播种队列 = 槽号顺序
            }
            _queueCount[s] = _squadsPerSide;
            // 施法者 = 每边 12 个按 stride 分散的编队（小兵力下钳到末槽，不越界）
            for (int k = 0; k < BattleConfig.SquadCastersPerSide; ++k)
                _casterSlot[s * BattleConfig.SquadCastersPerSide + k] =
                    Math.Min(k * stride, _squadsPerSide - 1);
            _aliveMin[s] = int.MaxValue;
        }
        // 每队摆动相位（表现流；不影响模拟轨迹）
        for (int i = 0; i < _squadTotal; ++i)
            _phase[i] = (float)BattleConfig.RandFx() * 6.2831853f;
        _marchX = BattleConfig.SquadMarchDist;

        _redPrefab = AssetRef.FromHex(BattleAssetIds.SquadRedPrefab, AssetKind.Prefab);
        _bluePrefab = AssetRef.FromHex(BattleAssetIds.SquadBluePrefab, AssetKind.Prefab);
        _wall.Restart();
        _wallLast = 0.0;
        _gcStart = GC.GetTotalAllocatedBytes(true);

        var inv = CultureInfo.InvariantCulture;
        Console.Error.WriteLine(
            $"[bsk] squad ready perSide={BattleConfig.PerSide} " +
            $"members={_memberPerSquad} squads={_squadsPerSide} " +
            $"hp={BattleConfig.SquadHp.ToString("0.###", inv)} " +
            $"fire={BattleConfig.Fire.ToString("0.###", inv)} skills={BattleConfig.SkillsName} " +
            $"flash={BattleConfig.FlashName} fx={BattleConfig.Fx} seed={BattleConfig.Seed} => OK");
    }

    protected override void Update()
    {
        int f = Time.FrameCount;
        ++_stepsSinceHud;
        SquadFx.BeginFrame(f);

        // 测量窗：第 240 帧清零；第 FRAMES-30 帧打一次裁决行
        if (f == BattleConfig.WindowStartFrame) BeginWindow(f);
        else if (f == BattleConfig.Frames - 30 && !_verdictPrinted) {
            _verdictPrinted = true;
            PrintVerdict();
        }

        // aliveMin / memberMin 每帧刷新；普查每 30 帧一次（第 60 帧起）
        for (int s = 0; s < Sides; ++s) {
            int members = _alive[s] * _memberPerSquad;
            if (_alive[s] < _aliveMin[s]) _aliveMin[s] = _alive[s];
            if (members < _memberMin[s]) _memberMin[s] = members;
        }
        if (f >= BattleConfig.CensusInterval * 2 && f % BattleConfig.CensusInterval == 0)
            Census();

        SeedAndRespawn(f);          // ≤ SquadSpawnPerFrame 队/帧（结构预算）
        if (_marchX > 0f)           // 开局推进：两军从中线后 SquadMarchDist 向中线压上
            _marchX = MathF.Max(0f, _marchX - BattleConfig.SquadMarchSpeed * Time.DeltaTime);
        if (BattleConfig.Skills != BattleConfig.SkillsOff) DispatchSkills(f);
        if (BattleConfig.Fx != 0) SquadFx.PrewarmBlood(f);
        Fire();
        UpdateSquads(f);
        UpdateHud(f);
    }

    // ---- 布阵 ----

    /// <summary>槽位中心：18 行（y 向 40 px 间距合 720 高居中）× 17 列（x 向 38 px
    /// 间距，20..628 —— 17 列按 40 px 会到 660，最外列落在 1280 视野外，裁决行的
    /// 屏内占比会掉到 0.94；x 收 38 px 保证 6 万全在屏内）。</summary>
    private static Vec2 FormationPos(int side, int slot)
    {
        int row = slot % BattleConfig.SquadRows;
        int col = slot / BattleConfig.SquadRows;
        float y = (row - BattleConfig.SquadRows * 0.5f + 0.5f) * BattleConfig.SquadPitchY;
        float sign = side == 0 ? -1f : 1f;
        float x = sign * (BattleConfig.SquadFrontGap + col * BattleConfig.SquadPitchX);
        return new Vec2(x, y);
    }

    /// <summary>成员 i 的单位类型（0..10 = units 图集行号）。与 tools/gen-project.py
    /// 的 squad_member_type() 逐位一致（生成器写成员分布，运行时按它补写 walk clip）。</summary>
    private static int MemberType(int i)
    {
        int k = (i * 3 + i / 7) % 5;
        return k switch { 0 => 0, 1 => 2, 2 => 4, 3 => 6, _ => 8 };
    }

    // ---- 播种 / 重生（分帧预算；初始播种与阵亡重生共用同一条 FIFO）----

    private void SeedAndRespawn(int f)
    {
        for (int i = 0; i < BattleConfig.SquadSpawnPerFrame; ++i) {
            int s = _nextSide;
            _nextSide ^= 1;
            if (TrySeedSide(s, f)) continue;
            if (TrySeedSide(s ^ 1, f)) continue;
            break; // 两边队首都未到可播种帧（重生延迟）
        }
    }

    private bool TrySeedSide(int s, int f)
    {
        if (_queueCount[s] == 0) return false;
        int baseSlot = s * _squadsPerSide;
        int slot = _queue[baseSlot + _queueHead[s]];
        if (_readyFrame[baseSlot + slot] > f) return false;
        if (!SpawnSquad(s, slot)) return false; // 失败不消耗预算：下一帧再试
        _queueHead[s] = _queueHead[s] + 1 == _squadsPerSide ? 0 : _queueHead[s] + 1;
        --_queueCount[s];
        return true;
    }

    private void EnqueueRespawn(int s, int slot)
    {
        if (_queueCount[s] >= _squadsPerSide) return; // 每槽同时在队 ≤ 1，正常不会满
        int at = _queueHead[s] + _queueCount[s];
        if (at >= _squadsPerSide) at -= _squadsPerSide;
        _queue[s * _squadsPerSide + at] = slot;
        ++_queueCount[s];
    }

    /// <summary>一队 = 1 个 prefab 实例（101 实体）+ 根上 Meta/Health + 100 个成员句柄
    /// 缓存 + 100 次 Animator2D clip 补写。</summary>
    private bool SpawnSquad(int s, int slot)
    {
        int idx = s * _squadsPerSide + slot;
        Vec2 pos = _pos[idx];
        var root = Instantiate.Prefab(s == 0 ? _redPrefab : _bluePrefab, pos);
        if (!root.Alive) return false;

        var meta = root.GetComponent<Meta>();
        meta.Team = BattleConfig.TeamOf(s);
        root.SetComponent(meta);
        // SetComponent = get-or-create（NativeWrite 语义）：等价 AddComponent + 写，
        // 但只发一条原生写、不留帧首结构命令（阵亡同帧也不会落成失效句柄告警）。
        float hp = BattleConfig.SquadHp;
        root.SetComponent(new Health { Max = hp, Cur = hp, IFrameWindow = 0.1f });

        // 成员句柄缓存：Hierarchy 链序 = 生成器成员序号（根 → firstChild → next…）
        if (!root.TryGetComponent<Hierarchy>(out var rh)) {
            root.Destroy();
            return false;
        }
        int baseIdx = idx * _memberPerSquad;
        EntityHandle child = rh.FirstChild;
        int n = 0;
        while (!child.IsNull && n < _memberPerSquad) {
            if (!GameObject.From(child).TryGetComponent<Hierarchy>(out var ch)) break;
            _members[baseIdx + n] = child;
            ++n;
            child = ch.Next;
        }
        SquadFx.SetMemberCount(idx, n);

        // 成员观感（P0）：clipId 运行时解析 + 动画相位/速度去同步 + 有机阵型偏移 + 初始隐藏
        int tmpl = idx % 3;
        for (int i = 0; i < n; ++i) {
            var mg = GameObject.From(_members[baseIdx + i]);
            if (mg.TryGetComponent<Animator2D>(out var an)) {
                an.ClipId = BattleConfig.WalkClipIds[MemberType(i)];
                an.Time = BattleConfig.RandFx() * 0.4f;      // walk clip = 4 帧 @10fps
                an.Speed = 0.9f + BattleConfig.RandFx() * 0.2f;
                mg.SetComponent(an);
            }
            if (mg.TryGetComponent<Transform2D>(out var mtf)) {
                mtf.Pos = MemberOffset(tmpl, i);
                mtf.Rot = (BattleConfig.RandFx() - 0.5f) * 0.16f;
                mg.SetComponent(mtf);
            }
            if (mg.TryGetComponent<SpriteRenderer>(out var msr)) {
                msr.Flags = (byte)(msr.Flags & BattleConfig.SrKeepMask); // 出生隐藏，逐帧补员
                mg.SetComponent(msr);
            }
            _memberVis[baseIdx + i] = 0;
        }
        _shown[idx] = 0;
        if (root.TryGetComponent<Transform2D>(out var rtf)) {
            rtf.Pos = pos;
            rtf.Rot = 0f;
            root.SetComponent(rtf);
        }

        _roots[idx] = root;
        _live[idx] = 1;
        float interval = BattleConfig.Fire * (0.9f + BattleConfig.Rand() * 0.2f);
        _interval[idx] = interval;
        _cooldown[idx] = BattleConfig.Rand() * interval;
        ++_alive[s];
        SquadFx.RegisterSquad(root.Entity.Id, idx);
        return true;
    }

    /// <summary>P0 观感：3 种模板（散兵/砖缝/楔形）+ 抖动，破掉 10×10 方格；纯表现流。</summary>
    private static Vec2 MemberOffset(int tmpl, int i)
    {
        int row = i / 10, col = i % 10;
        float ox = (col - 4.5f) * BattleConfig.SquadMemberPitchX;
        float oy = (row - 4.5f) * BattleConfig.SquadMemberPitchY;
        if (tmpl == 1) ox += (row & 1) * 1.9f;                            // 砖缝
        else if (tmpl == 2) ox -= (4.5f - MathF.Abs(row - 4.5f)) * 0.9f;  // 楔形
        return new Vec2(ox + (BattleConfig.RandFx() - 0.5f) * 5.2f,
                        oy + (BattleConfig.RandFx() - 0.5f) * 5.2f);
    }

    /// <summary>P0 观感（每帧 600 队，纯表现写）：队根低频摆动 + 前排向敌推挤；
    /// 成员数 ∝ 队血量（渐进伤亡），重生/补员按 SquadGrowPerFrame 渐进显形。</summary>
    private void UpdateSquads(int f)
    {
        float t = f;
        for (int s = 0; s < Sides; ++s) {
            int b = s * _squadsPerSide;
            float dir = s == 0 ? 1f : -1f; // 敌方方向
            float sign = s == 0 ? -1f : 1f; // 本方外侧方向（开局推进 = 从外侧压向中线）
            for (int k = 0; k < _squadsPerSide; ++k) {
                int idx = b + k;
                if (_live[idx] == 0) continue;
                var g = _roots[idx];
                if (!g.Alive) continue;
                if (!g.TryGetComponent<Transform2D>(out var tf)) continue;
                float ph = _phase[idx];
                Vec2 slot = _pos[idx];
                float swayX = MathF.Sin(t * 0.031f + ph) * BattleConfig.SquadSwayX;
                float swayY = MathF.Sin(t * 0.023f + ph * 1.7f) * BattleConfig.SquadSwayY;
                // col 0（slot 0..17）= 前排：向敌缓慢推挤再回收，让接触线有"顶"的感觉
                float push = (k / BattleConfig.SquadRows) == 0
                    ? BattleConfig.SquadFrontPush * (0.5f + 0.5f * MathF.Sin(t * 0.05f + ph))
                    : 0f;
                tf.Pos = new Vec2(slot.X + sign * _marchX + dir * push + swayX, slot.Y + swayY);
                tf.Rot = MathF.Sin(t * 0.017f + ph) * 0.06f;
                g.SetComponent(tf);

                if (!g.TryGetComponent<Health>(out var hp)) continue;
                int target = hp.Max > 0f
                    ? (int)MathF.Ceiling(hp.Cur / hp.Max * _memberPerSquad) : _memberPerSquad;
                if (target < 0) target = 0;
                if (target > _memberPerSquad) target = _memberPerSquad;
                int shown = _shown[idx];
                if (target < shown) {
                    for (int c = shown; c > target; --c)
                        SetMemberVisible(idx, ((c - 1) * _hideStride) % _memberPerSquad, false);
                    _shown[idx] = target;
                } else if (target > shown) {
                    int cap = Math.Min(BattleConfig.SquadGrowPerFrame, target - shown);
                    for (int c = 0; c < cap; ++c)
                        SetMemberVisible(idx, ((shown + c) * _hideStride) % _memberPerSquad, true);
                    _shown[idx] = shown + cap;
                }
            }
        }
    }

    /// <summary>成员显隐（SpriteRenderer.flags 的 Enabled 位）；只在状态变化时写。</summary>
    private void SetMemberVisible(int idx, int mi, bool visible)
    {
        int at = idx * _memberPerSquad + mi;
        if ((uint)at >= (uint)_memberVis.Length) return;
        if ((_memberVis[at] != 0) == visible) return;
        _memberVis[at] = visible ? (byte)1 : (byte)0;
        EntityHandle h = _members[at];
        if (h.IsNull) return;
        var mg = GameObject.From(h);
        if (!mg.Alive) return;
        if (!mg.TryGetComponent<SpriteRenderer>(out var sr)) return;
        sr.Flags = visible
            ? (byte)((sr.Flags & BattleConfig.SrKeepMask) | BattleConfig.SrEnabled)
            : (byte)(sr.Flags & BattleConfig.SrKeepMask);
        mg.SetComponent(sr);
    }

    private static int Gcd(int a, int b)
    {
        while (b != 0) { int t = a % b; a = b; b = t; }
        return a;
    }

    // ---- 齐射（每队按 Fire 秒打一发；开火帧扫敌方活队取最近）----

    private void Fire()
    {
        float dt = Time.DeltaTime;
        float dmg = BattleConfig.VolleyDamage;
        for (int s = 0; s < Sides; ++s) {
            int b = s * _squadsPerSide;
            int eb = (1 - s) * _squadsPerSide;
            for (int k = 0; k < _squadsPerSide; ++k) {
                int idx = b + k;
                if (_live[idx] == 0) continue;
                _cooldown[idx] -= dt;
                if (_cooldown[idx] > 0f) continue;
                _cooldown[idx] += _interval[idx];
                ++_volleys;
                int t = NearestEnemy(eb, _pos[idx]);
                if (t < 0) continue;
                var tg = _roots[t];
                if (!tg.Alive) continue; // 引擎系统本帧已排销毁（Death 事件帧末到）
                if (!tg.TryGetComponent<Health>(out var hp)) continue;
                hp.Cur -= dmg;
                tg.SetComponent(hp);
                ++_volleyHits;
                if (hp.Cur <= 0f) KillSquad(t, Time.FrameCount);
            }
        }
    }

    private int NearestEnemy(int first, Vec2 from)
    {
        // 前线优先：只在前 SquadTargetColumns 列（3×18=54 队）里取最近——300 发齐射
        // 不会把 18 个前排队一次点名打死；前线全灭才退回全表最近。
        int limit = BattleConfig.SquadTargetColumns * BattleConfig.SquadRows;
        if (limit > _squadsPerSide) limit = _squadsPerSide;
        int bestIdx = NearestInRange(first, limit, from);
        return bestIdx >= 0 ? bestIdx : NearestInRange(first, _squadsPerSide, from);
    }

    private int NearestInRange(int first, int count, Vec2 from)
    {
        float best = float.MaxValue;
        int bestIdx = -1;
        for (int k = 0; k < count; ++k) {
            int idx = first + k;
            if (_live[idx] == 0) continue;
            Vec2 p = _pos[idx];
            float dx = p.X - from.X, dy = p.Y - from.Y;
            float d = dx * dx + dy * dy;
            if (d < best) {
                best = d;
                bestIdx = idx;
            }
        }
        return bestIdx;
    }

    // ---- 阵亡（齐射致死 / Hazard 致死两条路汇合；Scene Destroy 不递归）----

    private void OnDeath(GameEventMsg m)
    {
        if (!SquadFx.TrySquad(m.Src.Id, out int idx)) return; // 只认编队根
        KillSquad(idx, Time.FrameCount);
    }

    private void KillSquad(int idx, int f)
    {
        if (_live[idx] == 0) return;
        _live[idx] = 0;
        _shown[idx] = 0;
        int s = idx / _squadsPerSide;
        --_alive[s];

        int baseIdx = idx * _memberPerSquad;
        int n = SquadFx.MemberCount(idx);
        for (int i = 0; i < n; ++i) {
            EntityHandle h = _members[baseIdx + i];
            if (!h.IsNull) SceneOps.Destroy(h);
        }
        var root = _roots[idx];
        if (root.Entity.Id != 0) SceneOps.Destroy(root.Entity);
        SquadFx.UnregisterSquad(idx);
        if (BattleConfig.Fx != 0) SquadFx.BloodPool(_pos[idx]);
        ++_squadDeaths;
        _roots[idx] = default;
        _readyFrame[idx] = f + BattleConfig.SquadRespawnDelay;
        EnqueueRespawn(s, idx - s * _squadsPerSide);
    }

    // ---- 普查（每 30 帧；600 队全量比逐单位模式的 60 万句柄抽样便宜得多）----

    private void Census()
    {
        int aliveAll = 0, onscreenAll = 0, visAll = 0;
        for (int s = 0; s < Sides; ++s) {
            int b = s * _squadsPerSide;
            int alive = 0, onscreen = 0;
            for (int k = 0; k < _squadsPerSide; ++k) {
                if (_live[b + k] == 0) continue;
                ++alive;
                visAll += _shown[b + k];
                Vec2 p = _pos[b + k];
                if (MathF.Abs(p.X) <= 640f && MathF.Abs(p.Y) <= 360f) ++onscreen;
            }
            if (alive > 0) {
                float frac = (float)onscreen / alive;
                if (frac < _onscreenFracMin) _onscreenFracMin = frac;
            }
            aliveAll += alive;
            onscreenAll += onscreen;
        }
        if (visAll < _visibleMin) _visibleMin = visAll;
        _onscreenMembers = onscreenAll * _memberPerSquad;
        _aliveSamples += aliveAll;
        ++_censusCount;
    }

    // ---- 技能调度（照抄 BattleSkills.DispatchSkills 的 7 技能节奏与 Due() 错相）----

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
        for (int s = 0; s < Sides; ++s) {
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
        for (int s = 0; s < Sides; ++s) {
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

    /// <summary>区域落点：敌方前排（|x| 最小的活队）位置 ± 40 px；全灭 = 敌方半屏中线。</summary>
    private Vec2 ZoneTarget(uint team)
    {
        int es = BattleConfig.SideOf(BattleConfig.EnemyOf(team));
        if (TryFrontSquad(es, out Vec2 p))
            return new Vec2(p.X + (BattleConfig.Rand() - 0.5f) * 80f,
                            p.Y + (BattleConfig.Rand() - 0.5f) * 80f);
        return new Vec2(-BattleConfig.SideSign(team) * 300f, 0f);
    }

    /// <summary>敌方锚点（箭雨落点区中心 = 前排活队位置；全灭时退回敌方半屏中线）。</summary>
    private bool TryEnemyAnchor(uint team, out Vec2 pos)
    {
        int es = BattleConfig.SideOf(BattleConfig.EnemyOf(team));
        if (TryFrontSquad(es, out pos)) return true;
        pos = new Vec2(-BattleConfig.SideSign(team) * 300f, 0f);
        return true;
    }

    private bool TryFrontSquad(int side, out Vec2 pos)
    {
        pos = default;
        int b = side * _squadsPerSide;
        float best = float.MaxValue;
        int bestIdx = -1;
        for (int k = 0; k < _squadsPerSide; ++k) {
            if (_live[b + k] == 0) continue;
            float ax = MathF.Abs(_pos[b + k].X);
            if (ax < best) {
                best = ax;
                bestIdx = b + k;
            }
        }
        if (bestIdx < 0) return false;
        pos = SlotWorld(bestIdx);
        return true;
    }

    /// <summary>槽位在推进中的世界位置（技能落点 / 表现用；_pos 本身保持最终阵位）。</summary>
    private Vec2 SlotWorld(int idx)
    {
        int s = idx / _squadsPerSide;
        Vec2 p = _pos[idx];
        p.X += (s == 0 ? -1f : 1f) * _marchX;
        return p;
    }

    private bool PickCasterPos(int side, out Vec2 pos)
    {
        pos = default;
        int slot = _casterSlot[side * BattleConfig.SquadCastersPerSide + CasterIndex()];
        int idx = side * _squadsPerSide + slot;
        if (_live[idx] == 0) return false;
        var g = _roots[idx];
        if (!g.Alive) return false;
        if (!g.TryGetComponent<Transform2D>(out var tf)) return false;
        pos = tf.Pos;
        return true;
    }

    /// <summary>本方随机施法者下标（LCG；Rand() &lt; 1 → 钳进 casters 数内）。</summary>
    private static int CasterIndex()
    {
        int i = (int)(BattleConfig.Rand() * BattleConfig.SquadCastersPerSide);
        return i >= BattleConfig.SquadCastersPerSide ? BattleConfig.SquadCastersPerSide - 1 : i;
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
        SquadFx.BeginWindow();
        BattleCasts.ResetStatics();
        _hitsAtLastHud = SquadFx.Hits; // = 0
        _volleys = _volleyHits = _squadDeaths = 0;
        _zonesAliveMax = _zonesAlive;
        _burstMax = 0;
        for (int s = 0; s < Sides; ++s) {
            _aliveMin[s] = _alive[s];
            _memberMin[s] = _alive[s] * _memberPerSquad;
        }
        _onscreenFracMin = 1f;
        _visibleMin = int.MaxValue;
        _aliveSamples = 0;
        _censusCount = 0;
        _gcStart = GC.GetTotalAllocatedBytes(true);
        _gcFrames = Math.Max(1, BattleConfig.Frames - 30 - f);
    }

    /// <summary>裁决行 = 单行 ASCII，前缀 [bsk] verdict，结尾 => WORKLOAD OK|FAIL(原因)。
    /// 只判负载是否真的发生（不判帧率）：成员保持 / 屏内占比 / 齐射率 / 技能是否在放。</summary>
    private void PrintVerdict()
    {
        var inv = CultureInfo.InvariantCulture;
        float sec = (BattleConfig.Frames - 30 - BattleConfig.WindowStartFrame) / 60f;
        if (sec < 0.1f) sec = 0.1f;
        float volleysPerSec = _volleys / sec;
        float volleyHitsPerSec = _volleyHits / sec;
        float zoneHitsPerSec = (SquadFx.HitFire + SquadFx.HitPoison + SquadFx.HitCyclone +
                                SquadFx.HitSword) / sec;
        float deathsPerSec = _squadDeaths / sec;
        float meanAlive = _censusCount > 0 ? (float)_aliveSamples / _censusCount
                                           : Sides * _squadsPerSide;
        float expectedVolleys = meanAlive / MathF.Max(0.01f, BattleConfig.Fire);
        int visNow = 0;
        for (int s = 0; s < Sides; ++s) {
            int vb = s * _squadsPerSide;
            for (int k = 0; k < _squadsPerSide; ++k)
                if (_live[vb + k] != 0) visNow += _shown[vb + k];
        }
        if (_visibleMin == int.MaxValue) _visibleMin = visNow;
        long gcEnd = GC.GetTotalAllocatedBytes(true);
        double gcBpf = (double)(gcEnd - _gcStart) / Math.Max(1, _gcFrames);

        bool ok = true;
        string reason = "";
        float aliveMinFrac = BattleConfig.AliveMinFrac;
        float aliveMinReq = aliveMinFrac * BattleConfig.PerSide;
        if (_memberMin[0] < aliveMinReq || _memberMin[1] < aliveMinReq) {
            ok = false;
            reason += "membersMin<" + aliveMinFrac.ToString("0.0", inv) + "perSide ";
        }
        if (_onscreenFracMin < BattleConfig.SquadOnscreenFracFloor) {
            ok = false;
            reason += "onscreenFracMin<" +
                      BattleConfig.SquadOnscreenFracFloor.ToString("0.00", inv) + " ";
        }
        if (volleysPerSec < 0.8f * expectedVolleys) {
            ok = false;
            reason += "volleysPerSec<80%expected ";
        }
        if (BattleConfig.Skills != BattleConfig.SkillsOff && SkillCasts() == 0) {
            ok = false;
            reason += "skillCasts=0 ";
        }
        if (!ok && reason.Length > 0) reason = reason.Substring(0, reason.Length - 1);

        float perFire = SquadFx.HitFire / sec;
        float perPoison = SquadFx.HitPoison / sec;
        float perCyclone = SquadFx.HitCyclone / sec;
        float perSpark = SquadFx.HitSpark / sec;
        float perArrow = SquadFx.HitArrow / sec;
        string perSkill = perFire.ToString("0.0", inv) + "," + perPoison.ToString("0.0", inv) +
                          "," + perCyclone.ToString("0.0", inv) + "," +
                          perSpark.ToString("0.0", inv) + "," + perArrow.ToString("0.0", inv) +
                          "," + SquadFx.HitSword.ToString("0.0", inv) + "," +
                          SquadFx.HitFireball.ToString("0.0", inv);
        Console.Error.WriteLine(
            $"[bsk] verdict mode=squad perSide={BattleConfig.PerSide} " +
            $"members={_alive[0] * _memberPerSquad},{_alive[1] * _memberPerSquad} " +
            $"membersMin={_memberMin[0]},{_memberMin[1]} " +
            $"visible={visNow} visibleMin={_visibleMin} " +
            $"squads={_alive[0]},{_alive[1]} squadsMin={_aliveMin[0]},{_aliveMin[1]} " +
            $"onscreenFracMin={_onscreenFracMin.ToString("0.00", inv)} " +
            $"volleysPerSec={volleysPerSec.ToString("0.0", inv)} " +
            $"volleyHitsPerSec={volleyHitsPerSec.ToString("0.0", inv)} " +
            $"zoneHitsPerSec={zoneHitsPerSec.ToString("0.0", inv)} " +
            $"deathsPerSec={deathsPerSec.ToString("0.0", inv)} " +
            $"burstMax={_burstMax} flashPeak={SquadFx.FlashPeak} " +
            $"gcBpf={gcBpf.ToString("0", inv)} perSkill={perSkill} => WORKLOAD " +
            (ok ? "OK" : "FAIL(" + reason + ")"));
    }

    private static int SkillCasts()
    {
        int sum = 0;
        for (int i = 0; i < BattleCasts.Casts.Length; ++i) sum += BattleCasts.Casts[i];
        return sum;
    }

    private void UpdateHud(int f)
    {
        if (f % BattleConfig.HudIntervalFrames != 0) return;
        double wallNow = _wall.Elapsed.TotalSeconds;
        double dt = wallNow - _wallLast;
        float steps = dt > 0.0 ? (float)(_stepsSinceHud / dt) : 60f;
        float hps = dt > 0.0 ? (float)((SquadFx.Hits - _hitsAtLastHud) / dt) : 0f;
        _wallLast = wallNow;
        _stepsSinceHud = 0;
        _hitsAtLastHud = SquadFx.Hits;

        int red = _alive[0], blue = _alive[1];
        int total = Math.Max(1, red + blue);
        int redMembers = red * _memberPerSquad, blueMembers = blue * _memberPerSquad;
        Ui.Set("battle", $"红 {red}队/{redMembers}人  蓝 {blue}队/{blueMembers}人",
               (float)red / total);
        Ui.Set("perf", $"模拟 {steps:F0}步/s  成员 {_onscreenMembers}  命中/s {hps:F0}  区域 {_zonesAlive}");
        Save.SetString("bsk.steps", steps.ToString("F1"));
        Save.SetString("bsk.red", redMembers.ToString());
        Save.SetString("bsk.blue", blueMembers.ToString());
        Save.SetString("bsk.onscreen", _onscreenMembers.ToString());
        Save.SetString("bsk.hitsPerSec", hps.ToString("F0"));
        Save.Flush();
    }
}
