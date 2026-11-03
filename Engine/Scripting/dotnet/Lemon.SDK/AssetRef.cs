// Lemon.SDK — M8.5 批④（ADR-020 D7）：资产引用类型
//
// 为什么值里带 Kind：运行时路由需要它——`Instantiate.Prefab(AssetRef)` 无法从裸 guid
// 判断资产类目；`[Asset(Kind)]` 只锁**编辑器选择器**的过滤类别（双保险不一致时以
// manifest 为准，装载侧 warn）。
//
// 与旧口径的关系：C++ 组件的 prefabId/projectileId 是 u32（guid 低 32 位约定），
// 本类型持 u64 全量 guid；低 32 位换算收在 SDK 内部（`GuidLow32`），用户代码不再
// 手写 `(uint)guid` 拷贝——这正是 M8.5 ③ 立项的痛点收口。
using System;

namespace Lemon;

/// <summary>资产引用（0 guid = 空）。值语义、可空（default = None）。</summary>
public readonly struct AssetRef : IEquatable<AssetRef>
{
    /// <summary>资产 GUID 全量（u64；.meta 真源，与 .scene 的 scripts[].fields 同值）。</summary>
    public readonly ulong Guid;
    /// <summary>资产类目（运行时路由用；编辑器选择器按 [Asset(Kind)] 过滤）。</summary>
    public readonly AssetKind Kind;

    public AssetRef(ulong guid, AssetKind kind = AssetKind.Prefab)
    {
        Guid = guid;
        Kind = kind;
    }

    /// <summary>空引用（Guid == 0）。</summary>
    public static AssetRef None => default;
    public bool IsNone => Guid == 0;

    /// <summary>16 位 hex（与 .meta / Inspector 槽显示同形态）。</summary>
    public string Hex => Guid.ToString("x16");

    /// <summary>由 16 位 hex 构造（非法串 = 空引用，响亮不崩——SDK 各入口同口径）。
    /// 可选 `0x` 前缀（批⑪ #77：与 GuidLow32.TryOfHex 收敛同一实现，不再口径分裂）。</summary>
    public static AssetRef FromHex(string? hex, AssetKind kind = AssetKind.Prefab)
    {
        if (hex != null && ulong.TryParse(GuidLow32.StripHexPrefix(hex),
                                          System.Globalization.NumberStyles.HexNumber,
                                          System.Globalization.CultureInfo.InvariantCulture,
                                          out ulong g))
            return new AssetRef(g, kind);
        return new AssetRef(0, kind);
    }

    public bool Equals(AssetRef other) => Guid == other.Guid && Kind == other.Kind;
    public override bool Equals(object? obj) => obj is AssetRef o && Equals(o);
    public override int GetHashCode() => HashCode.Combine(Guid, Kind);
    public static bool operator ==(AssetRef a, AssetRef b) => a.Equals(b);
    public static bool operator !=(AssetRef a, AssetRef b) => !a.Equals(b);
    public override string ToString() => Guid == 0 ? "(none)" : Hex;
}

/// <summary>GUID 低 32 位换算（C++ 组件 prefabId/projectileId 口径的唯一实现）。
/// 旧代码在 PlayerBehaviour / WaveTableLoader / PlayerCombat×2 各抄一份且实现不同
/// （一份 16 位严格且坏串裸抛、一份接受 ≥8 位）——M8.5 批⑤ 收口在此。</summary>
public static class GuidLow32
{
    public static uint Of(ulong guid) => (uint)guid;
    public static uint Of(AssetRef r) => (uint)r.Guid;

    /// <summary>剥可选 `0x`/`0X` 前缀（批⑪ #77：FromHex 与 TryOfHex 前缀口径收敛
    /// 的单点实现——"0x" 后无内容不剥，交解析器判非法）。</summary>
    internal static string StripHexPrefix(string s)
        => s.Length > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X') ? s.Substring(2) : s;

    /// <summary>hex 串 → 低 32 位（表列/常量走这里，别再手抄）。
    /// 容错口径 = 空/坏/短于 8 位 → 0，**绝不抛**：表数据是手写资产，坏一行不该炸
    /// Play（旧两份拷贝一份会抛）。可选 `0x` 前缀；长于 8 位取末 8 位（= 全量 hex
    /// 的低 32 位，与 `Of(ulong)` 同值）。</summary>
    public static uint OfHex(string? hex) => TryOfHex(hex, out uint v) ? v : 0;

    /// <summary>同 `OfHex` 但区分"合法且低 32 位恰为 0"与"串不合法"（需要告警的调用方用）。</summary>
    public static bool TryOfHex(string? hex, out uint value)
    {
        value = 0;
        if (string.IsNullOrEmpty(hex)) return false;
        var s = StripHexPrefix(hex);
        if (s.Length < 8) return false;
        if (s.Length > 8) s = s.Substring(s.Length - 8);
        return uint.TryParse(s, System.Globalization.NumberStyles.HexNumber,
                             System.Globalization.CultureInfo.InvariantCulture, out value);
    }

    /// <summary>全量宽严格口径（批⑪ #83）：与 TryOfHex 同判定（剥 0x、短于 8 位拒；
    /// >16 位 ulong 溢出自然拒）——GuidOf/ResolveClip/Audio 的 hex 入口统一收口到
    /// GuidLow32 单源（批⑤ 目标完整兑现；旧裸 ulong.TryParse 任意长都收，同串
    /// ClipId 红字 no-op 而 GuidOf 静默查不到的分裂面消除）。</summary>
    internal static bool TryOfHex64(string? hex, out ulong value)
    {
        value = 0;
        if (string.IsNullOrEmpty(hex)) return false;
        var s = StripHexPrefix(hex);
        if (s.Length < 8) return false; // 与 TryOfHex 同判定（短 hex = 手误，拒比静默按值收好）
        return ulong.TryParse(s,
                              System.Globalization.NumberStyles.HexNumber,
                              System.Globalization.CultureInfo.InvariantCulture, out value);
    }
}
