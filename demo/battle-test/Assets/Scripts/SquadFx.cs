// battle-test 编队代理模式表现层（M9 S6 squad A/B）：订阅 GameEvent.Hit，只认"编队根"——
// 从该队缓存的 100 个成员里抽 ≤8 个做受击闪红（到期桶还原，list 档默认）、血迹贴花、
// 受击火花、伤害飘字。逐单位模式的 BattleFx 一行未动（两模式共用 BattleCasts.SpawnSpark
// 与同款环形血迹池写法）。
//
// 为什么按队：成员没有 Meta / Health（不进命中候选），引擎的 Hit 事件只会落在队根上；
// 成员句柄由 SquadBattle 播种时缓存并在这里登记（根 id → 队号，开地址哈希 + 墓碑删除）。
//
// 热路径纪律同 BattleFx：OnHit / BeginFrame / 还原路径零托管分配（无 new、无插值字符串、
// 无 LINQ、无闭包）；表现层抽样一律 BattleConfig.RandFx()（玩法随机流不因 FX 开关漂移）。
// 静态寄存器跨局存活 → ResetStatics() 挂 Events.PlayResetHook（时序同 BattleFx）。
using System;
using System.Collections.Generic;
using Lemon;
using Lemon.Interop;

namespace Game;

public static class SquadFx
{
    // ---- 命中分类（Hit.P0 = 本拍伤害；齐射伤害由 SquadBattle 直接结算，不走事件）----
    public static int Hits;
    public static int HitPoison, HitFire, HitCyclone, HitSpark, HitArrow, HitFireball, HitSword,
                      HitOther;

    // ---- 闪红峰值（list = 窗口期在闪成员数峰值；naive = 列表长度峰值）----
    public static int FlashPeak;

    private const uint kTextTint = 0xFF50F0FFu; // 飘字暖黄（同 BattleFx）

    // 闪红 · list 档：命中时抽 ≤8 个成员读改写 + 入到期桶（闪 6 帧 < 16 桶）
    private struct FlashEntry
    {
        public GameObject G;
        public uint Base;
    }
    private const int FlashBucketCount = 16;
    private const int FlashBucketMask = FlashBucketCount - 1;
    private const int FlashBucketCap = 4096;           // 单桶上限（溢出 = 超出部分不写色）
    private static readonly List<FlashEntry>[] s_buckets = NewBuckets();
    private static int _flashWindows;                  // 在桶里的窗口数（= 当前在闪成员数）

    private static List<FlashEntry>[] NewBuckets()
    {
        var buckets = new List<FlashEntry>[FlashBucketCount];
        for (int i = 0; i < buckets.Length; ++i)
            buckets[i] = new List<FlashEntry>(FlashBucketCap);
        return buckets;
    }

    // 闪红 · naive 档（A/B 对照：逐事件读改写 + 到期列表，swap-remove 还原）
    private struct NaiveEntry
    {
        public GameObject G;
        public uint Base;
        public int Until;
    }
    private static readonly List<NaiveEntry> s_naive = new(BattleConfig.NaiveFlashCap);

    // ---- 队登记表：根实体 id → 队号（成员句柄平铺在 Members[idx * per + i]）----
    private static EntityHandle[] s_members = Array.Empty<EntityHandle>();
    private static int[] s_counts = Array.Empty<int>();     // 每队实际缓存的成员数
    private static int s_per;                           // 每队成员数（配置值）
    private static int s_squads;                        // 队数（红蓝合计）
    private static ulong[] s_rootOf = Array.Empty<ulong>(); // 队号 → 当前根 id（0 = 队已阵亡）
    private const ulong Tomb = ulong.MaxValue;          // 墓碑（删除后的探测占位）
    private const ulong MapMix = 0x9E3779B97F4A7C15ul;
    private static ulong[] s_mapKeys = Array.Empty<ulong>();
    private static int[] s_mapVals = Array.Empty<int>();
    private static int s_mapMask;

    /// <summary>成员句柄平铺表（SquadBattle 播种时填 [idx * per + i]，链序 = 生成器成员序号）。</summary>
    public static EntityHandle[] Members => s_members;

    // 血迹环形池（≤1024：Slot i 的 clip = BloodClips[i % 16]；隐藏 → Splat 复用）
    private static readonly GameObject[] s_blood = new GameObject[BattleConfig.SquadBloodPoolCap];
    private static readonly uint[] kBloodTints = { 0xFF2020B0u, 0xFF303090u, 0xFF1818A0u };
    private static int _bloodCount, _bloodNext, _bloodTintIndex;

    // 每帧抽样预算（BeginFrame 复位；命中与阵亡事件同帧共享）
    private static int _bloodBudget, _sparkBudget, _textBudget;

    // 整数伤害标签表（"0".."99"，免每次 ToString 分配）
    private static readonly string[] s_labels = BuildLabels();

    static SquadFx()
    {
        // 域级静态订阅（跨局存活；Events.Reset 换域时清表 + 清钩子，新域静态构造重订）
        Events.Subscribe(GameEvent.Hit, OnHit);
        Events.PlayResetHook += ResetStatics;
    }

    private static string[] BuildLabels()
    {
        var labels = new string[100];
        for (int i = 0; i < labels.Length; ++i)
            labels[i] = i.ToString(System.Globalization.CultureInfo.InvariantCulture);
        return labels;
    }

    /// <summary>每局 Start 调用一次（SquadBattle.Start）：重分配登记表与成员平铺表、
    /// 清血迹池与闪红桶、计数回零。分配只发生在这里（不在 Update 热路径）。</summary>
    public static void Prepare(int squads, int membersPerSquad)
    {
        s_squads = squads;
        s_per = membersPerSquad;
        s_members = new EntityHandle[squads * membersPerSquad];
        s_counts = new int[squads];
        s_rootOf = new ulong[squads];
        int size = 16;
        while (size < squads * 2) size <<= 1;           // 装载率 ≤ 0.5（墓碑同池）
        s_mapKeys = new ulong[size];
        s_mapVals = new int[size];
        s_mapMask = size - 1;

        for (int i = 0; i < s_blood.Length; ++i) s_blood[i] = default;
        _bloodCount = _bloodNext = _bloodTintIndex = 0;
        s_naive.Clear();
        for (int i = 0; i < s_buckets.Length; ++i) s_buckets[i].Clear();
        _flashWindows = 0;
        Hits = 0;
        HitPoison = HitFire = HitCyclone = HitSpark = HitArrow = HitFireball = HitSword =
            HitOther = 0;
        FlashPeak = 0;
        _bloodBudget = _sparkBudget = _textBudget = 0;
    }

    /// <summary>测量窗起点重置全部计数器（SquadBattle 第 240 帧调）；在闪窗口与血迹池
    /// 不动（它们是常驻表现状态，不是本窗计数）。</summary>
    public static void BeginWindow()
    {
        Hits = 0;
        HitPoison = HitFire = HitCyclone = HitSpark = HitArrow = HitFireball = HitSword =
            HitOther = 0;
        FlashPeak = 0;
    }

    /// <summary>每帧 Update 首行：复位抽样预算、到期闪红还原。</summary>
    public static void BeginFrame(int frame)
    {
        _bloodBudget = BattleConfig.BloodBudgetPerFrame;
        _sparkBudget = BattleConfig.SparkBudgetPerFrame;
        _textBudget = BattleConfig.TextBudgetPerFrame;
        if (BattleConfig.Flash == BattleConfig.FlashNaive) RestoreNaive(frame);
        else if (BattleConfig.Flash != BattleConfig.FlashOff) RestoreList(frame);
        // FLASH=batch 在 squad 模式按 list 写法落地：批量系统扫的是 SpriteRenderer+Meta，
        // 成员没有 Meta（按设计不进候选）——把 batch 归到事件驱动的到期桶，语义最接近。
    }

    // ---- 队登记（开地址哈希；墓碑删除，表内键数 ≤ 2×队数，装载率 ≤ 0.5）----

    private static int MapSlot(ulong id) => (int)((id * MapMix) >> 40) & s_mapMask;

    /// <summary>登记一队的实际成员数（SquadBattle 播种后调一次；Prefab 链异常时按实数记）。</summary>
    public static void SetMemberCount(int idx, int n)
    {
        if ((uint)idx >= (uint)s_counts.Length) return;
        s_counts[idx] = n;
    }

    /// <summary>队 idx 实际缓存的成员数（闪红抽样上界 / 阵亡销毁用）。</summary>
    public static int MemberCount(int idx)
        => idx >= 0 && idx < s_squads ? s_counts[idx] : 0;

    /// <summary>登记（播种/重生后调）：写根 id → 队号映射。</summary>
    public static void RegisterSquad(ulong rootId, int idx)
    {
        if (rootId == 0 || s_mapKeys.Length == 0 || (uint)idx >= (uint)s_rootOf.Length) return;
        s_rootOf[idx] = rootId;
        int slot = MapSlot(rootId);
        int tomb = -1;
        for (int probe = 0; probe < s_mapKeys.Length; ++probe) {
            ulong key = s_mapKeys[slot];
            if (key == rootId) { s_mapVals[slot] = idx; return; }
            if (key == 0) {
                if (tomb >= 0) slot = tomb;
                s_mapKeys[slot] = rootId;
                s_mapVals[slot] = idx;
                return;
            }
            if (key == Tomb && tomb < 0) tomb = slot;
            slot = (slot + 1) & s_mapMask;
        }
        // 表满（容量 2×队数、装载率 ≤ 0.5，正常永不发生）：覆写起始槽
        int start = MapSlot(rootId);
        s_mapKeys[start] = rootId;
        s_mapVals[start] = idx;
    }

    /// <summary>注销（阵亡时调）：删映射键 + 清根 id（同 id 被别的实体回收复用时不会被
    /// 误认成队根）。</summary>
    public static void UnregisterSquad(int idx)
    {
        if ((uint)idx >= (uint)s_rootOf.Length) return;
        ulong id = s_rootOf[idx];
        s_rootOf[idx] = 0;
        if (id == 0 || s_mapKeys.Length == 0) return;
        int slot = MapSlot(id);
        for (int probe = 0; probe < s_mapKeys.Length; ++probe) {
            ulong key = s_mapKeys[slot];
            if (key == 0) return;
            if (key == id) {
                s_mapKeys[slot] = Tomb;
                s_mapVals[slot] = 0;
                return;
            }
            slot = (slot + 1) & s_mapMask;
        }
    }

    /// <summary>根 id → 队号（Hit / Death 事件过滤的唯一入口）。</summary>
    public static bool TrySquad(ulong rootId, out int idx)
    {
        idx = -1;
        if (rootId == 0 || s_mapKeys.Length == 0) return false;
        int slot = MapSlot(rootId);
        for (int probe = 0; probe < s_mapKeys.Length; ++probe) {
            ulong key = s_mapKeys[slot];
            if (key == 0) return false;
            if (key == rootId) {
                int i = s_mapVals[slot];
                if ((uint)i >= (uint)s_rootOf.Length || s_rootOf[i] != rootId) return false;
                idx = i;
                return true;
            }
            slot = (slot + 1) & s_mapMask;
        }
        return false;
    }

    // ---- 命中事件（分类全量；闪红按根 → 成员抽样；FX 抽样 + 预算）----

    private static void OnHit(GameEventMsg m)
    {
        ++Hits;
        int dmg = (int)MathF.Round(m.P0);
        switch (dmg) {
        case 2: ++HitPoison; break;
        case 4: ++HitFire; break;
        case 5: ++HitCyclone; break;
        case 6: ++HitSpark; break;
        case 7: ++HitArrow; break;
        case 15: ++HitFireball; break;
        case 30: ++HitSword; break;
        default: ++HitOther; break;
        }

        int frame = Time.FrameCount;
        if (!TrySquad(m.Dst.Id, out int idx)) return; // 受害者不是编队根（本模式无其他 Health）

        if (BattleConfig.Flash == BattleConfig.FlashNaive) NaiveMembers(idx, frame);
        else if (BattleConfig.Flash != BattleConfig.FlashOff) FlashMembers(idx, frame);

        if (BattleConfig.Fx == 0) return;
        bool wantBlood = Hits % BattleConfig.BloodSample == 0;
        bool wantSpark = Hits % BattleConfig.SparkSample == 0;
        bool wantText = Hits % BattleConfig.TextSample == 0;
        if (!wantBlood && !wantSpark && !wantText) return; // 3/4 以上命中到此为止

        var victim = GameObject.From(m.Dst);
        if (!victim.Alive) return;
        if (!victim.TryGetComponent<Transform2D>(out var tf)) return;
        Vec2 pos = tf.Pos;
        if (wantBlood && _bloodBudget > 0) {
            --_bloodBudget;
            Splat(pos, 0.35f + BattleConfig.RandFx() * 0.15f, NextBloodTint());
        }
        if (wantSpark && _sparkBudget > 0) {
            --_sparkBudget;
            BattleCasts.SpawnSpark(pos);
        }
        if (wantText && _textBudget > 0 && (uint)dmg < (uint)s_labels.Length) {
            --_textBudget;
            Fx.Text(s_labels[dmg], pos + new Vec2(0f, -8f), kTextTint);
        }
    }

    // ---- 闪红 · list（默认档：抽成员 + 到期桶）----

    private static void FlashMembers(int idx, int frame)
    {
        int n = MemberCount(idx);
        if (n <= 0) return;
        int pick = Math.Min(BattleConfig.SquadFlashMembers, n);
        int baseIdx = idx * s_per;
        int until = frame + BattleConfig.FlashFrameSpan;
        var bucket = s_buckets[until & FlashBucketMask];
        for (int k = 0; k < pick; ++k) {
            int i = (int)(BattleConfig.RandFx() * n);
            if (i >= n) i = n - 1;
            var g = GameObject.From(s_members[baseIdx + i]);
            if (!g.TryGetComponent<SpriteRenderer>(out var sr)) continue;
            if (sr.ColorRGBA == BattleConfig.FlashTint) continue; // 已在闪：不叠条目
            if (bucket.Count >= FlashBucketCap) continue;
            bucket.Add(new FlashEntry { G = g, Base = sr.ColorRGBA });
            ++_flashWindows;
            if (_flashWindows > FlashPeak) FlashPeak = _flashWindows;
            sr.ColorRGBA = BattleConfig.FlashTint;
            g.SetComponent(sr);
        }
    }

    /// <summary>到期帧：桶内逐条还原队色（写一次）并清桶（闪 6 帧 &lt; 16 桶，无跨桶顺延）。</summary>
    private static void RestoreList(int frame)
    {
        var bucket = s_buckets[frame & FlashBucketMask];
        if (bucket.Count == 0) return;
        for (int i = 0; i < bucket.Count; ++i) {
            FlashEntry e = bucket[i];
            --_flashWindows;
            if (!e.G.Alive) continue;
            if (!e.G.TryGetComponent<SpriteRenderer>(out var sr)) continue;
            sr.ColorRGBA = e.Base;
            e.G.SetComponent(sr);
        }
        bucket.Clear();
    }

    // ---- 闪红 · naive（读改写 + 到期列表，A/B 对照）----

    private static void NaiveMembers(int idx, int frame)
    {
        int n = MemberCount(idx);
        if (n <= 0) return;
        int pick = Math.Min(BattleConfig.SquadFlashMembers, n);
        int baseIdx = idx * s_per;
        int until = frame + BattleConfig.FlashFrameSpan;
        for (int k = 0; k < pick; ++k) {
            int i = (int)(BattleConfig.RandFx() * n);
            if (i >= n) i = n - 1;
            var g = GameObject.From(s_members[baseIdx + i]);
            if (!g.TryGetComponent<SpriteRenderer>(out var sr)) continue;
            if (sr.ColorRGBA == BattleConfig.FlashTint) continue; // 已在闪：不叠条目
            if (s_naive.Count >= BattleConfig.NaiveFlashCap) continue; // 满 = 不写色
            s_naive.Add(new NaiveEntry { G = g, Base = sr.ColorRGBA, Until = until });
            sr.ColorRGBA = BattleConfig.FlashTint;
            g.SetComponent(sr);
        }
        if (s_naive.Count > FlashPeak) FlashPeak = s_naive.Count;
    }

    private static void RestoreNaive(int frame)
    {
        for (int i = s_naive.Count - 1; i >= 0; --i) {
            if (frame < s_naive[i].Until) continue;
            NaiveEntry item = s_naive[i];
            s_naive[i] = s_naive[s_naive.Count - 1]; // swap-remove（序无关）
            s_naive.RemoveAt(s_naive.Count - 1);
            if (!item.G.Alive) continue;
            if (!item.G.TryGetComponent<SpriteRenderer>(out var sr)) continue;
            sr.ColorRGBA = item.Base;
            item.G.SetComponent(sr);
        }
        if (s_naive.Count > FlashPeak) FlashPeak = s_naive.Count;
    }

    // ---- 血迹环形池（预热 / 贴花 / 阵亡大渍）----

    /// <summary>预热：第 30 帧起每帧 128 个，共 1024 个（隐藏 + 16 形血迹单帧 clip）。</summary>
    public static void PrewarmBlood(int frame)
    {
        if (frame < BattleConfig.BloodPrewarmStartFrame) return;
        if (_bloodCount >= s_blood.Length) return;
        int n = Math.Min(BattleConfig.SquadBloodPrewarmPerFrame, s_blood.Length - _bloodCount);
        for (int i = 0; i < n; ++i) {
            var g = BattleCasts.SpawnEntity(0, Vec2.Zero);
            if (!g.Alive) continue;
            var sr = g.GetComponent<SpriteRenderer>();
            sr.SortOrder = -10;
            sr.Flags = (byte)(sr.Flags & ~BattleConfig.SrEnabled); // 隐藏（清启用位）
            g.SetComponent(sr);
            g.SetComponent(new Animator2D {
                ClipId = BattleConfig.BloodClipIds[_bloodCount & 15],
                Loop = 0, PlayOnStart = 1,
            });
            s_blood[_bloodCount++] = g;
        }
    }

    /// <summary>阵亡大渍（每帧 48 预算内；由 SquadBattle 的阵亡处置调）。</summary>
    public static void BloodPool(Vec2 pos)
    {
        if (_bloodBudget <= 0) return;
        --_bloodBudget;
        Splat(pos, 0.8f + BattleConfig.RandFx() * 0.4f, NextBloodTint());
    }

    /// <summary>取环上下一槽复用：写 Transform2D（位置/旋转/缩放）+ SpriteRenderer
    ///（颜色 + 启用位）。</summary>
    public static void Splat(Vec2 pos, float size, uint tint)
    {
        if (_bloodCount <= 0) return;
        int i = _bloodNext;
        _bloodNext = _bloodNext + 1 == _bloodCount ? 0 : _bloodNext + 1;
        var g = s_blood[i];
        if (!g.Alive) return;
        var tf = g.GetComponent<Transform2D>();
        tf.Pos = pos;
        tf.Rot = BattleConfig.RandFx() * 6.2831853f;
        tf.Scale = new Vec2(size, size);
        g.SetComponent(tf);
        var sr = g.GetComponent<SpriteRenderer>();
        sr.ColorRGBA = tint;
        sr.Flags = (byte)((sr.Flags & BattleConfig.SrKeepMask) | BattleConfig.SrEnabled);
        g.SetComponent(sr);
    }

    private static uint NextBloodTint()
    {
        uint tint = kBloodTints[_bloodTintIndex];
        _bloodTintIndex = _bloodTintIndex + 1 == kBloodTints.Length ? 0 : _bloodTintIndex + 1;
        return tint;
    }

    /// <summary>PlayResetHook：全部静态可变状态回零（含配置与技能计数）。</summary>
    public static void ResetStatics()
    {
        Hits = 0;
        HitPoison = HitFire = HitCyclone = HitSpark = HitArrow = HitFireball = HitSword =
            HitOther = 0;
        FlashPeak = 0;
        _flashWindows = 0;
        _bloodBudget = _sparkBudget = _textBudget = 0;
        _bloodCount = _bloodNext = _bloodTintIndex = 0;
        for (int i = 0; i < s_blood.Length; ++i) s_blood[i] = default;
        s_naive.Clear();
        for (int i = 0; i < s_buckets.Length; ++i) s_buckets[i].Clear();
        Array.Clear(s_members);
        Array.Clear(s_rootOf);
        Array.Clear(s_counts);
        Array.Clear(s_mapKeys);
        Array.Clear(s_mapVals);
        s_per = s_squads = 0;
        BattleConfig.Reset();
        BattleCasts.ResetStatics();
    }
}
