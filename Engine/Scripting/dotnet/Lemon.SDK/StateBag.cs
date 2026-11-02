// Lemon.SDK — 热重载状态迁移包（04 §6 协议；M4.md §3.7）
// 跨域存活：StateBag 定义于 Lemon.SDK（常驻 ALC），旧域 OnHotReloadOut 写入、
// 新域 OnHotReloadIn 读取，字典本体在换装间由 Behaviours 静态持有。
// 值白名单（04 §6 回填口径）：基元值类型（int/uint/long/ulong/float/double/bool/byte）
// 与 Lemon.Vec2/Color/AssetRef（SDK 常驻 ALC 身份，跨域安全）；string 键。托管对象
// 引用不可迁移（会 pin 旧域）——类型不匹配/缺失默认丢弃（TryGet 返回 false），不抛异常。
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
        // 白名单外（含嵌套引用字段的 struct）不入包——装箱值自身会 pin 旧域类型
        if (!IsMigratable(typeof(T))) return;
        _vals[key] = value;
    }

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
        if (t.IsPrimitive || t.IsEnum || t == typeof(float) || t == typeof(double) ||
            t == typeof(decimal)) return true;
        // SDK 值类型（常驻 ALC 身份，安全）。注意 enum 走 IsEnum 但**不**安全：装箱值
        // 类型来自旧域 ⇒ pin 旧 ALC 且新域 `raw is not T` 必失败——自动保值把 enum 转
        // long 入包，绕开这一坑（M8.5 批⑤）。
        return t == typeof(Vec2) || t == typeof(Color) || t == typeof(AssetRef);
    }
}
