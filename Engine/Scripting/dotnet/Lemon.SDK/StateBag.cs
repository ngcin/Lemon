// Lemon.SDK — 热重载状态迁移包（04 §6 协议；M4.md §3.7）
// 跨域存活：StateBag 定义于 Lemon.SDK（常驻 ALC），旧域 OnHotReloadOut 写入、
// 新域 OnHotReloadIn 读取，字典本体在换装间由 Behaviours 静态持有。
// 值白名单（04 §6 回填口径）：基元值类型（int/uint/long/ulong/float/double/bool/byte）
// 与 Lemon.Vec2/Color/AssetRef（SDK 常驻 ALC 身份，跨域安全）；string 键。enum 不在
// 白名单（装箱值来自旧域 ⇒ pin）——用 Set<TEnum> 重载（内部转 long，读侧
// TryGet<int/long>，批⑪ #22）。托管对象引用不可迁移（会 pin 旧域）——类型不匹配/
// 缺失默认丢弃（TryGet 返回 false），不抛异常。
//
// M8.5 批⑤：`[ShowInInspector]` 字段自动保值占用保留前缀 `__f:`（键 = `__f:<字段名>`）。
// 用户自建键请避开该前缀——自动捕获/恢复会按前缀认领，撞名 = 自动值覆盖用户值。
using System;
using System.Collections.Generic;

namespace Lemon;

/// <summary>热重载状态迁移包（key = 字段名语义；仅值类型可入包）。</summary>
public sealed class StateBag
{
    /// <summary>自动保值键前缀（M8.5 批⑤；保留——用户键勿用）。</summary>
    internal const string kAutoPrefix = "__f:";

    private readonly Dictionary<string, object> _vals = new();

    public int Count => _vals.Count;

    /// <summary>已入包键名（对账/诊断用；顺序不保证）。</summary>
    public IEnumerable<string> Keys => _vals.Keys;

    public bool Contains(string key) => key != null && _vals.ContainsKey(key);

    public void Set<T>(string key, in T value) where T : struct
    {
        // 白名单外（含嵌套引用字段的 struct / enum——见下）不入包——装箱值自身
        // 会 pin 旧域类型。泛型转发面（M<T> 里 bag.Set(k,v) 且 T 仅 struct 约束）
        // 落到此重载，enum 在此被拒（Count 不变，静默——与其余白名单拒绝同口径）。
        if (!IsMigratable(typeof(T))) return;
        _vals[key] = value;
    }

    /// <summary>enum 专用写口（批⑪ #22）：内部 Convert.ToInt64 转 long 入包，
    /// 读侧用 <c>TryGet&lt;long&gt;</c>（装箱精确类型 = long，int 读不命中）。
    /// enum 装箱值类型来自
    /// 旧域 ⇒ pin 旧 ALC 且新域 `raw is not T` 必失败——禁止直存，本重载是唯一
    /// 正确通道（自动保值批⑤ 同款转 long 语义的用户面出口）。</summary>
    public void Set<TEnum>(string key, TEnum value) where TEnum : struct, Enum
        => Set(key, Convert.ToInt64(value));

    public bool TryGet<T>(string key, out T value) where T : struct
    {
        value = default;
        if (!_vals.TryGetValue(key, out var raw) || raw is not T) return false; // 类型不匹配 = 丢弃
        value = (T)raw;
        return true;
    }

    /// <summary>自动保值专用写入（值已由 ScriptFields 归一成跨域安全类型）。
    /// 与 `Set` 的差别：跳过白名单（调用方已按 kind 白名单筛过，且 enum 已转 long）。</summary>
    internal void SetRaw(string key, object boxed) => _vals[key] = boxed;

    private static bool IsMigratable(Type t)
    {
        // enum 不在白名单（批⑪ #22 剔除）：装箱值类型来自旧域 ⇒ pin 旧 ALC 且
        // 新域 `raw is not T` 必失败——用户面走 Set<TEnum>（转 long），自动保值
        // 批⑤ 走 SetRaw（值已转 long）。
        if (t.IsPrimitive || t == typeof(float) || t == typeof(double) ||
            t == typeof(decimal)) return true;
        // SDK 值类型（常驻 ALC 身份，安全）
        return t == typeof(Vec2) || t == typeof(Color) || t == typeof(AssetRef);
    }
}
