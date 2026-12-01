// battle-test 表现层（M9 S6）：受击闪红（list 到期桶 / batch 批量系统 / naive 三个 A/B 档）、
// 地面血迹环形池、受击火花、伤害飘字、命中分类计数。
//
// 热路径纪律：OnHit / ForEach / BeginFrame / RestoreList 里零托管分配（无 new、无插值
// 字符串、无 LINQ、无闭包）。表现层抽样一律走 BattleConfig.RandFx()（独立随机流）——
// FX 开关不改变模拟轨迹，A/B 才是同一个战场。静态寄存器跨局存活 → ResetStatics() 挂
// Events.PlayResetHook（时序：lemon_play_reset 清待发队列与计数后逐订阅广播，新局实例
// 尚未装配）。
using System;
using System.Collections.Generic;
using Lemon;
using Lemon.Interop;

namespace Game;

public static class BattleFx
{
    // ---- 命中分类（Hit.P0 = 本拍伤害；Hazard 路径 payload[1..2] = 0，命中位置
    // 只能读受击者 Transform2D——只在抽样命中的那几次读）----
    public static int Hits;
    public static int HitPoison, HitFire, HitCyclone, HitSpark, HitArrow, HitBullet,
                      HitFireball, HitSword, HitOther;

    // ---- 闪红峰值（batch = 本帧在闪数峰值；naive = 列表长度峰值；list = 窗口期在闪单位数峰值）----
    public static int FlashPeak;

    // ---- 批量系统开关（GameMain.Configure 仅在 FLASH=batch 时注册 BattleFlashSystem；
    // 批量系统的查询每帧都要付原生 gather——6 万实体约 1 ms/系统，回调体再轻也免不了，
    // 所以「关」必须是不注册，不能靠标志早退）----
    public static bool FlashBatchActive;

    private const uint kTextTint = 0xFF50F0FFu; // 飘字暖黄

    // 闪红开地址哈希表（batch / list 两档共用）：容量 1<<19（SYNC_TICK 齐爆 = 一帧 25 万条
    // 标记，1<<18 的装载率会到 0.95、线性探测退化）；槽号 = id × 混合常量的高 FlashBits
    // 位，keys 0 = 空槽。阵亡实体的键不主动删除 → 表只增不减：每帧清 1/60 段（每 60 帧
    // 整表轮一遍），被清到的在闪键最多提前几帧还原（batch：系统对「不在表但已是闪红色」
    // 的实体回写队色；list：到期桶发现不在表即还原）。
    private const int FlashBits = 19;
    private const int FlashSize = 1 << FlashBits;
    private const int FlashMask = FlashSize - 1;
    private const int FlashSweepSeg = 60;              // 清扫分段数（每帧 1/60）
    private const ulong FlashMix = 0x9E3779B97F4A7C15ul;
    private static readonly ulong[] s_flashKeys = new ulong[FlashSize];
    private static readonly int[] s_flashUntil = new int[FlashSize];
    private static int _flashNow; // 本帧 batch 在闪数（跨 chunk 累计）

    // naive 对照：到期列表（预分配 65,536；swap-remove 还原）
    private struct NaiveFlash
    {
        public GameObject G;
        public uint Base;
        public int Until;
    }
    private static readonly List<NaiveFlash> s_naive = new(BattleConfig.NaiveFlashCap);

    // list 档（默认）：事件驱动 + 到期桶——命中时只记表 + 首次入桶（读一次写一次），
    // 到期帧逐条还原（写一次）；没有批量系统、没有全表扫描。窗口数 = 新开始闪的单位数
    //（≤ 每帧命中数），与实体总数无关——这是它比 batch 便宜的原因（每帧命中 ~2.4k，
    // 实体 ~8 万）。桶按到期帧 & 15 取（闪红 6 帧 < 16 桶），每桶预分配、稳态零分配。
    private struct FlashEntry
    {
        public ulong Id;
        public GameObject G;
        public uint Base;
    }
    private const int FlashBucketCount = 16;
    private const int FlashBucketMask = FlashBucketCount - 1;
    private const int FlashBucketCap = 16384;          // 单桶上限（齐爆帧溢出 = 超出部分不写色）
    private static readonly List<FlashEntry>[] s_flashBuckets = NewBuckets();
    private static int _flashWindows;                  // 在桶里的窗口数（= 当前在闪单位数）

    private static List<FlashEntry>[] NewBuckets()
    {
        var buckets = new List<FlashEntry>[FlashBucketCount];
        for (int i = 0; i < buckets.Length; ++i) buckets[i] = new List<FlashEntry>(FlashBucketCap);
        return buckets;
    }

    // 血迹环形池（Slot i 的 clip = BloodClips[i % 16]；隐藏 → Splat 复用）
    private static readonly GameObject[] s_blood = new GameObject[BattleConfig.BloodPoolCap];
    private static readonly uint[] kBloodTints = { 0xFF2020B0u, 0xFF303090u, 0xFF1818A0u };
    private static int _bloodCount, _bloodNext, _bloodTintIndex;

    // 每帧抽样预算（Update 首复位；命中与阵亡事件同帧共享）
    private static int _bloodBudget, _sparkBudget, _textBudget;

    // 整数伤害标签表（"0".."99"，免每次 ToString 分配）
    private static readonly string[] s_labels = BuildLabels();

    static BattleFx()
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

    /// <summary>每局 Start 调用一次：清血迹池索引与 naive 表（表/数组静态已分配）。</summary>
    public static void Prepare()
    {
        for (int i = 0; i < s_blood.Length; ++i) s_blood[i] = default;
        _bloodCount = 0;
        _bloodNext = 0;
        _bloodTintIndex = 0;
        s_naive.Clear();
        for (int i = 0; i < s_flashBuckets.Length; ++i) s_flashBuckets[i].Clear();
        _flashWindows = 0;
    }

    /// <summary>每帧 Update 首行：复位抽样预算、折算上一帧 flashPeak、清扫闪红表陈旧键、
    /// 到期闪红还原（list / naive 档）。</summary>
    public static void BeginFrame(int frame)
    {
        _bloodBudget = BattleConfig.BloodBudgetPerFrame;
        _sparkBudget = BattleConfig.SparkBudgetPerFrame;
        _textBudget = BattleConfig.TextBudgetPerFrame;

        if (_flashNow > FlashPeak) FlashPeak = _flashNow;
        _flashNow = 0;

        // 陈旧键清扫（batch / list 档）：每帧清 1/60 段 ≈ 100 KB memset，表占用只与
        // 最近 1 秒内闪过的实体数有关（否则阵亡/补充兵的新 id 会在一分钟内填满整表）
        if (BattleConfig.Flash == BattleConfig.FlashBatch ||
            BattleConfig.Flash == BattleConfig.FlashList) {
            int seg = FlashSize / FlashSweepSeg;
            int from = (frame % FlashSweepSeg) * seg;
            Array.Clear(s_flashKeys, from, seg);
            Array.Clear(s_flashUntil, from, seg);
        }

        if (BattleConfig.Flash == BattleConfig.FlashNaive) RestoreNaive(frame);
        else if (BattleConfig.Flash == BattleConfig.FlashList) RestoreList(frame);
    }

    /// <summary>测量窗起点重置所有计数器（BattleSkills 第 240 帧调）。</summary>
    public static void BeginWindow()
    {
        Hits = 0;
        HitPoison = HitFire = HitCyclone = HitSpark = HitArrow = HitBullet = 0;
        HitFireball = HitSword = HitOther = 0;
        FlashPeak = 0;
        _flashNow = 0;
        BattleCasts.ResetStatics();
    }

    /// <summary>批量系统注册后的每局激活（BattleSkills.Start 按开关置位）。</summary>
    public static void Activate()
    {
        FlashBatchActive = BattleConfig.Flash == BattleConfig.FlashBatch;
    }

    // ---- 命中事件（全量分类；闪红全量；FX 抽样 + 预算）----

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
        case 8: ++HitBullet; break;
        case 15: ++HitFireball; break;
        case 30: ++HitSword; break;
        default: ++HitOther; break;
        }

        int frame = Time.FrameCount;
        if (BattleConfig.Flash == BattleConfig.FlashBatch)
            FlashMark(m.Dst.Id, frame + BattleConfig.FlashFrameSpan, frame);
        else if (BattleConfig.Flash == BattleConfig.FlashNaive)
            NaiveMark(m, frame);
        else if (BattleConfig.Flash == BattleConfig.FlashList)
            ListMark(m, frame);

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

    // ---- 闪红 · batch（开地址哈希；探测有界）----

    private static void FlashMark(ulong id, int until, int frame)
    {
        int start = (int)(id * FlashMix >> (64 - FlashBits));
        int slot = start;
        for (int probe = 0; probe < FlashSize; ++probe) {
            ulong key = s_flashKeys[slot];
            if (key == id) { s_flashUntil[slot] = until; return; }
            // 空槽或已过期槽视为空（可覆盖；过期 = until <= 当前帧）
            if (key == 0 || s_flashUntil[slot] <= frame) {
                s_flashKeys[slot] = id;
                s_flashUntil[slot] = until;
                return;
            }
            slot = (slot + 1) & FlashMask;
        }
        // 表满（52 万槽 vs 同帧 25 万条齐爆标记）：覆盖起始槽，探测次数仍有界
        s_flashKeys[start] = id;
        s_flashUntil[start] = until;
    }

    /// <summary>是否在闪（逐实体一次；过期槽继续探测——键可能落在其后）。</summary>
    internal static bool FlashContains(ulong id, int frame)
    {
        int slot = (int)(id * FlashMix >> (64 - FlashBits));
        for (int probe = 0; probe < FlashSize; ++probe) {
            ulong key = s_flashKeys[slot];
            if (key == 0) return false;
            if (key == id) return s_flashUntil[slot] > frame;
            slot = (slot + 1) & FlashMask;
        }
        return false;
    }

    /// <summary>批量系统跨 chunk 累计本帧在闪数（BeginFrame 折算 flashPeak）。</summary>
    internal static void AddFlashing(int n) => _flashNow += n;

    /// <summary>表的到期帧（不在表 = 0）。</summary>
    private static int FlashUntil(ulong id, int frame)
    {
        int slot = (int)(id * FlashMix >> (64 - FlashBits));
        for (int probe = 0; probe < FlashSize; ++probe) {
            ulong key = s_flashKeys[slot];
            if (key == 0) return 0;
            if (key == id) return s_flashUntil[slot] > frame ? s_flashUntil[slot] : 0;
            slot = (slot + 1) & FlashMask;
        }
        return 0;
    }

    // ---- 闪红 · list（默认档：事件驱动 + 到期桶）----

    /// <summary>命中：已在表 = 续闪（只延表，桶里的条目到期时自会顺延）；否则记表 + 入桶
    /// + 读一次写一次（队色入桶，写闪红）。桶满 = 只记表不写色。</summary>
    private static void ListMark(GameEventMsg m, int frame)
    {
        ulong id = m.Dst.Id;
        int until = frame + BattleConfig.FlashFrameSpan;
        if (FlashContains(id, frame)) {
            FlashMark(id, until, frame);
            return;
        }
        var g = GameObject.From(m.Dst);
        if (!g.TryGetComponent<SpriteRenderer>(out var sr)) return;
        var bucket = s_flashBuckets[until & FlashBucketMask];
        if (bucket.Count >= FlashBucketCap) return;
        FlashMark(id, until, frame);
        bucket.Add(new FlashEntry { Id = id, G = g, Base = sr.ColorRGBA });
        ++_flashWindows;
        if (_flashWindows > FlashPeak) FlashPeak = _flashWindows;
        sr.ColorRGBA = BattleConfig.FlashTint;
        g.SetComponent(sr);
    }

    /// <summary>到期帧：桶内每条——表里已不在闪 = 还原队色（写一次）并出桶；仍被续闪 =
    /// 顺延到新的到期桶（零跨界；顺延桶满则立即还原——条目绝不丢，否则卡红）。</summary>
    private static void RestoreList(int frame)
    {
        var bucket = s_flashBuckets[frame & FlashBucketMask];
        int n = bucket.Count;
        for (int i = 0; i < n; ++i) {
            FlashEntry e = bucket[i];
            int until = FlashUntil(e.Id, frame);
            if (until > frame) {
                var next = s_flashBuckets[until & FlashBucketMask];
                if (next.Count < FlashBucketCap) {
                    next.Add(e);
                    continue;
                }
            }
            --_flashWindows;
            if (!e.G.Alive) continue;
            if (!e.G.TryGetComponent<SpriteRenderer>(out var sr)) continue;
            sr.ColorRGBA = e.Base;
            e.G.SetComponent(sr);
        }
        bucket.Clear();
    }

    // ---- 闪红 · naive（读改写 + 到期列表还原，A/B 对照）----

    private static void NaiveMark(GameEventMsg m, int frame)
    {
        var g = GameObject.From(m.Dst);
        if (!g.Alive) return;
        if (!g.TryGetComponent<SpriteRenderer>(out var sr)) return;
        if (!g.TryGetComponent<Meta>(out _)) return;
        if (sr.ColorRGBA == BattleConfig.FlashTint) return; // 已在闪：不叠条目
        if (s_naive.Count >= BattleConfig.NaiveFlashCap) return; // 满 = 不写色（不卡红）
        s_naive.Add(new NaiveFlash {
            G = g, Base = sr.ColorRGBA, Until = frame + BattleConfig.FlashFrameSpan,
        });
        sr.ColorRGBA = BattleConfig.FlashTint;
        g.SetComponent(sr);
    }

    private static void RestoreNaive(int frame)
    {
        for (int i = s_naive.Count - 1; i >= 0; --i) {
            if (frame < s_naive[i].Until) continue;
            NaiveFlash item = s_naive[i];
            s_naive[i] = s_naive[s_naive.Count - 1]; // swap-remove（序无关）
            s_naive.RemoveAt(s_naive.Count - 1);
            if (!item.G.Alive) continue;
            if (!item.G.TryGetComponent<SpriteRenderer>(out var sr)) continue;
            sr.ColorRGBA = item.Base;
            item.G.SetComponent(sr);
        }
        if (s_naive.Count > FlashPeak) FlashPeak = s_naive.Count;
    }

    // ---- 血迹环形池 ----

    /// <summary>预热：第 30 帧起每帧 256 个，共 2,048 个（隐藏 + 16 形血迹单帧 clip）。</summary>
    public static void PrewarmBlood(int frame)
    {
        if (frame < BattleConfig.BloodPrewarmStartFrame) return;
        if (_bloodCount >= s_blood.Length) return;
        int n = Math.Min(BattleConfig.BloodPrewarmPerFrame, s_blood.Length - _bloodCount);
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

    /// <summary>阵亡大渍（每帧 48 预算内；由 BattleSkills 的 Death 处理器调）。</summary>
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
        HitPoison = HitFire = HitCyclone = HitSpark = HitArrow = HitBullet = 0;
        HitFireball = HitSword = HitOther = 0;
        FlashPeak = 0;
        _flashNow = 0;
        _flashWindows = 0;
        _bloodBudget = _sparkBudget = _textBudget = 0;
        _bloodCount = _bloodNext = _bloodTintIndex = 0;
        for (int i = 0; i < s_blood.Length; ++i) s_blood[i] = default;
        Array.Clear(s_flashKeys);
        Array.Clear(s_flashUntil);
        s_naive.Clear();
        for (int i = 0; i < s_flashBuckets.Length; ++i) s_flashBuckets[i].Clear();
        FlashBatchActive = false;
        BattleConfig.Reset();
        BattleCasts.ResetStatics();
    }
}

/// <summary>批量闪红（FLASH=batch，A/B 档）：每帧扫 SpriteRenderer + Meta，按哈希表把队色与
/// 闪红色互相改写（span 直写，零跨桥）。只在 batch 档被注册——查询每帧都要付原生 gather。</summary>
public sealed class BattleFlashSystem : IForEachSystem
{
    public string Name => "BattleFlash";
    public Query Query => Query.With<SpriteRenderer, Meta>();

    public unsafe void ForEach(ref readonly Chunk chunk)
    {
        if (!BattleFx.FlashBatchActive) return;
        var sr = chunk.Span<SpriteRenderer>();
        var meta = chunk.Span<Meta>();
        int frame = Time.FrameCount;
        int flashing = 0;
        for (int i = 0; i < chunk.Length; ++i) {
            uint team = meta[i].Team;
            if (team != BattleConfig.RedTeam && team != BattleConfig.BlueTeam) continue;
            if (BattleFx.FlashContains(chunk.Entities[i].Id, frame)) {
                ++flashing;
                if (sr[i].ColorRGBA != BattleConfig.FlashTint)
                    sr[i].ColorRGBA = BattleConfig.FlashTint;
            } else if (sr[i].ColorRGBA == BattleConfig.FlashTint) {
                sr[i].ColorRGBA = BattleConfig.TeamTint(team);
            }
        }
        BattleFx.AddFlashing(flashing);
    }
}
