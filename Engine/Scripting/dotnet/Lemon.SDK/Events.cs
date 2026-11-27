// Lemon.SDK — 事件桥（04 §4：帧末一次 drain，C# 批量拷走后托管内分发）
// 数据流：C++ #15 拉取脚本 pending（当帧入队）→ sink 派发全队列 → 两段零拷贝转发 C#。
// Push 语义：脚本 push 的事件经 #15 头部拉取，当帧派发（与 C++ 系统同帧同队列）。
// GC 纪律（04 §5）：事件全 struct 化，订阅走静态表（无每帧分配）。
using System;
using System.Collections.Generic;
using Lemon.Interop;

namespace Lemon;

/// <summary>事件托管视图（EventPacket 的只读门面；struct 零分配）。</summary>
public readonly unsafe struct GameEventMsg
{
    public readonly GameEvent Type;
    public readonly ushort User;
    public readonly EntityHandle Src, Dst;
    public readonly float P0, P1, P2, P3;
    public readonly ulong UserArg;

    internal GameEventMsg(in EventPacket p)
    {
        Type = p.Type; User = p.User; Src = p.Src; Dst = p.Dst;
        P0 = p.Payload[0]; P1 = p.Payload[1]; P2 = p.Payload[2]; P3 = p.Payload[3];
        UserArg = p.UserArg;
    }
}

public static unsafe class Events
{
    private static readonly List<Action<GameEventMsg>>[] s_handlers =
        new List<Action<GameEventMsg>>[16]; // GameEvent 上限（Custom 区往后扩按需）
    // E1（2026-11-27 容量批）：已订阅类型掩码（bit t = s_handlers[t] 非空）。
    // Entry 导出给 ScriptHost：无任何订阅类型的整批事件跳过 C# 派发（50k 场景的
    // AnimFinished 洪水实测 8ms -> 0）。
    private static uint s_mask;

    private static readonly List<EventPacket> s_pending = new(); // 脚本 push → #15 头部拉取
    private static readonly object s_pendingLock = new();
    private static readonly int[] s_received = new int[16];

    public static void Subscribe(GameEvent type, Action<GameEventMsg> handler)
    {
        int t = (int)type;
        if ((uint)t >= (uint)s_handlers.Length) { // 越界钳（批⑪ #75，与 DispatchPackets 同口径）
            Console.Error.WriteLine(
                $"[lemon][error] Events.Subscribe: type {t} 越界（数组 {s_handlers.Length}）→ 订阅被拒");
            return;
        }
        (s_handlers[t] ??= new List<Action<GameEventMsg>>(4)).Add(handler);
        s_mask |= 1u << t;
    }

    /// <summary>退订（M15：原只增不删——按实例订阅的行为体反复生成/销毁 =
    /// 订阅表无界增长 + 根住已毁实例。behaviour 内订阅优先用 LemonBehaviour.Subscribe
    /// 助手（OnDestroy 自动退订）；本方法供静态订阅/手动管理用）。越界 = 静默 no-op
    ///（批⑪ #75：Subscribe 拒过的类型本就不在表内）。</summary>
    public static void Unsubscribe(GameEvent type, Action<GameEventMsg> handler)
    {
        int t = (int)type;
        if ((uint)t >= (uint)s_handlers.Length) return;
        s_handlers[t]?.Remove(handler);
        if (s_handlers[t] == null || s_handlers[t]!.Count == 0) s_mask &= ~(1u << t);
    }

    /// <summary>E1：当前已订阅类型掩码（bit t = 类型 t 有订阅者；16 位域）。
    /// Entry `lemon_events_mask` 导出消费（ScriptHost 无订阅事件整批跳过 C# 派发）。</summary>
    public static uint SubscribedMask() => s_mask;

    /// <summary>脚本推事件（Custom 用户区：user = 资产注册 id）。当帧 #15 派发。</summary>
    public static void Push(GameEvent type, ushort user, EntityHandle src, EntityHandle dst,
                            float p0 = 0, float p1 = 0, float p2 = 0, float p3 = 0,
                            ulong userArg = 0)
    {
        EventPacket p = default;
        p.Type = type; p.User = user; p.Src = src; p.Dst = dst;
        p.Payload[0] = p0; p.Payload[1] = p1; p.Payload[2] = p2; p.Payload[3] = p3;
        p.UserArg = userArg;
        lock (s_pendingLock) s_pending.Add(p);
    }

    /// <summary>诊断：某类型累计派发数（测试用）。越界 = 0（批⑪ #75——与 Subscribe
    /// 钳制同口径，公开 API 不抛 IndexOutOfRange）。</summary>
    public static int ReceivedCount(GameEvent type)
    {
        int t = (int)type;
        return (uint)t < (uint)s_received.Length ? s_received[t] : 0;
    }

    // ---- Lemon.Entry 域线程侧 ----
    internal static unsafe void DispatchPackets(EventPacket* pkts, int n)
    {
        for (int i = 0; i < n; i++) {
            EventPacket* p = pkts + i;
            int t = (int)p->Type;
            s_received[t < 16 ? t : 15]++;
            var list = t < 16 ? s_handlers[t] : null;
            if (list == null) continue; // 无订阅者类型跳过（04 §4 预筛）
            var msg = new GameEventMsg(*p);
            // for 索引迭代（M10 review 2026-10-09）：handler 内 Subscribe/Unsubscribe
            // （公开 API）改表会使 foreach 枚举器下一步抛 InvalidOperationException——
            // 不在 per-handler try 内，逃逸后被 RunPooled 静默吞掉且当批剩余事件全丢。
            // for + 容量重查容忍尾部增删（尾增同包可见/中途删顺移跳过一位——快照语义
            // 的可接受偏差），零分配（本文件 GC 纪律）；UI.DispatchEvents 快照先例对
            // 照。try 覆盖索引访问与调用体。
            for (int hi = 0; hi < list.Count; ++hi) {
                try { list[hi](msg); }
                catch (Exception e) { // 异常隔离（04 §7）：单订阅者异常不阻断派发
                    Console.Error.WriteLine($"[lemon][error] event handler {t}: {e.Message}");
                }
            }
        }
    }

    /// <summary>#15 头部拉取脚本 pending（拷入调用方缓冲后清空）。</summary>
    internal static unsafe int PullPending(EventPacket* dst, int cap)
    {
        lock (s_pendingLock) {
            int n = Math.Min(s_pending.Count, cap);
            for (int i = 0; i < n; i++) dst[i] = s_pending[i];
            if (n == s_pending.Count) s_pending.Clear();
            else s_pending.RemoveRange(0, n);
            return n;
        }
    }

    /// <summary>换域清空（DomainManager.LoadScript 调用）：订阅表/待发/计数全清
    /// ——新域 Configure 重跑，旧域静态订阅必须随域退役。PlayResetHook 一并清
    ///（批⑪ #84：用户域静态构造器订的复位钩子跨域残留 = 每次进/出 Play 连打已
    /// 冻结的旧域静态 + 钉旧 ALC；同域跨局存活面在 PlayReset，不受影响）。</summary>
    internal static void Reset()
    {
        lock (s_pendingLock) s_pending.Clear();
        for (int i = 0; i < s_handlers.Length; i++) s_handlers[i]?.Clear();
        s_mask = 0;
        for (int i = 0; i < s_received.Length; i++) s_received[i] = 0;
        PlayResetHook = null;
    }

    /// <summary>进 Play 域复位（lemon_play_reset 调）：只清待发队列与诊断计数，
    /// 保留订阅表——同域未换装，静态订阅（GameMain.Configure 期注册）须跨局存活
    /// （原误用 Reset：Stop→Play 后静态订阅全哑）。实例级订阅由
    /// Behaviours.ClearInstances 逐实例 ClearSubscriptions 退订，不依赖本方法。</summary>
    internal static void PlayReset()
    {
        lock (s_pendingLock) s_pending.Clear();
        for (int i = 0; i < s_received.Length; i++) s_received[i] = 0;
        // 批⑨ 后补：用户静态跨局复位通道。静态默认随域存活（Stop→Play 不清）——
        // 「每局一份」语义的静态（流程壳守卫/DDOL 驱动句柄等）没有自清时机
        // （ClearInstances 只清 SDK 实例表、OnDestroy 在 Stop 快拆不达），真机
        // 首例 = svr-test 二次 Play 全灭（批⑨ 真人走查）。订阅面 = Configure 期
        // 静态订阅（跨局存活，与事件订阅同生命周期）。逐订阅异常隔离（红字保进程）。
        var hook = PlayResetHook;
        if (hook == null) return;
        foreach (Action h in hook.GetInvocationList())
            try { h(); }
            catch (Exception ex) {
                Console.Error.WriteLine("[lemon][error] PlayResetHook 订阅异常（已拦）：" +
                                        ex);
            }
    }

    /// <summary>进 Play 域复位广播（每局一次，装配新实例前）。「每局一份」静态的
    /// 自清通道——订阅归 GameMain.Configure（跨局存活面）。批⑨ 后补。</summary>
    public static event Action? PlayResetHook;
}
