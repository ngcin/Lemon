// Lemon.SDK — M8.5 批① 字段元数据协议（ADR-020）：声明面 + manifest 导出 + 值读写。
// 三层数据模型的 C# 半边：[ShowInInspector] 声明（注册期反射一次）→ manifest JSON
// （C++ 惰性拉取缓存）→ 值（Play 态活体实例经 get/set 桥；attach_ex 在 Awake 前
// 落值——Unity 序列化语义）。反射全部发生在注册期/编辑器频率，热路径零涉及。
using System;
using System.Collections.Generic;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text;

namespace Lemon;

/// <summary>资产类别（[Asset] 特性与批④ AssetRef 共用；对齐编辑器 AssetType 族）。</summary>
public enum AssetKind : byte
{
    Prefab = 0, Sprite, Clip, AnimSet, Controller, Rml, Audio, Table,
}

/// <summary>颜色值（u32 ABGR 打包——引擎 FieldHint::ColorHex 同口径；Vec2 同款
/// 类型驱动：字段类型即 kind，免第 5 个 attribute）。</summary>
[StructLayout(LayoutKind.Sequential)]
public struct Color
{
    public uint Abgr;
    public Color(uint abgr) { Abgr = abgr; }
}

/// <summary>Inspector 可见字段（opt-in，ADR-020 D1）：仅 public 可写实例字段；
/// 类型族外的字段 = 注册期红字拒该字段（游戏照跑、错误响亮）。</summary>
[AttributeUsage(AttributeTargets.Field)]
public sealed class ShowInInspectorAttribute : Attribute { }

/// <summary>数值夹取（Drag 控件；仅数值 kind）。</summary>
[AttributeUsage(AttributeTargets.Field)]
public sealed class RangeAttribute : Attribute
{
    public float Min { get; }
    public float Max { get; }
    public RangeAttribute(float min, float max) { Min = min; Max = max; }
}

/// <summary>悬浮提示。</summary>
[AttributeUsage(AttributeTargets.Field)]
public sealed class TooltipAttribute : Attribute
{
    public string Text { get; }
    public TooltipAttribute(string text) { Text = text; }
}

/// <summary>资产引用字段（批④ AssetRef 落地后生效；本批对非 AssetRef 字段红字拒）。</summary>
[AttributeUsage(AttributeTargets.Field)]
public sealed class AssetAttribute : Attribute
{
    public AssetKind Kind { get; }
    public AssetAttribute(AssetKind kind) { Kind = kind; }
}

/// <summary>字段值 POD 变体（16B；与 C++ Scripting/ScriptHost.h ScriptFieldValueC
/// 逐字节一致——kind 4 + aux 4 + 8B union。string 不走本结构：get 两段式/set 裸 UTF-8）。</summary>
[StructLayout(LayoutKind.Explicit)]
internal struct ScriptFieldValueC
{
    [FieldOffset(0)] public int Kind;
    [FieldOffset(4)] public uint Aux;
    [FieldOffset(8)] public double Num; // Float/Double；Int 族经 U 精确传递
    [FieldOffset(8)] public ulong U;    // Bool/Int32/UInt32/Enum/Color/AssetRef(guid)
    [FieldOffset(8)] public float X;    // Vec2.x
    [FieldOffset(12)] public float Y;   // Vec2.y
}

/// <summary>字段类型族（封闭集，ADR-020 M2；int 值跨边界稳定——C++ ScriptFieldKind 镜像）。</summary>
internal enum FieldKind : int
{
    None = 0, Bool = 1, Int32 = 2, UInt32 = 3, Float = 4, Double = 5,
    String = 6, Enum = 7, Vec2 = 8, Color = 9, AssetRef = 10,
}

/// <summary>单字段描述符（注册期构建；manifest 导出与 get/set/ApplyJson 共用）。</summary>
internal sealed class ScriptFieldDesc
{
    public required string Name;
    public FieldKind Kind;
    public required FieldInfo Info;
    public float? RangeMin, RangeMax;      // [Range]
    public string? Tip;                    // [Tooltip]
    public string[]? EnumNames;            // Enum kind（值 = 下标，C++ FieldHint::Enum 同约定）
    public AssetKind AssetKind;            // [Asset]（批④ 生效）
}

internal static unsafe class ScriptFields
{
    private const int kMaxFieldNameBytes = 63; // ADR-020 M2（className[24] 截断教训前置）
    private const int kMaxStringSetBytes = 4096;

    private static string? s_manifestCache; // Slots 的函数；Register/Reset 失效

    // ---- 注册期反射（Behaviours.Register<T> 调；红字 = 拒字段不拒类型）----

    internal static ScriptFieldDesc[] Describe(System.Type t)
    {
        var fields = t.GetFields(BindingFlags.Instance | BindingFlags.Public);
        // GetFields 返回序不受 CLR 保证——MetadataToken 排序 = 声明序确定化（manifest 稳定）
        Array.Sort(fields, (a, b) => a.MetadataToken.CompareTo(b.MetadataToken));
        List<ScriptFieldDesc>? list = null;
        foreach (var f in fields) {
            if (f.GetCustomAttribute<ShowInInspectorAttribute>() == null) continue;
            string? err = ValidateAndMap(f, out var desc);
            if (err != null) {
                Console.Error.WriteLine(
                    $"[lemon][error] [{t.Name}.{f.Name}] [ShowInInspector] {err}——字段被拒（不入 manifest）");
                continue;
            }
            (list ??= new List<ScriptFieldDesc>(4)).Add(desc!);
        }
        s_manifestCache = null;
        return list?.ToArray() ?? Array.Empty<ScriptFieldDesc>();
    }

    /// <summary>字段合法性 + 类型映射；返回 null = 通过（desc 有效），否则红字文案。</summary>
    private static string? ValidateAndMap(FieldInfo f, out ScriptFieldDesc? desc)
    {
        desc = null;
        if (f.IsInitOnly) return "readonly 字段不可编辑";
        if (Encoding.UTF8.GetByteCount(f.Name) > kMaxFieldNameBytes)
            return $"字段名超 {kMaxFieldNameBytes} 字节";
        var ft = f.FieldType;
        FieldKind kind;
        string[]? enumNames = null;
        if (ft == typeof(bool)) kind = FieldKind.Bool;
        else if (ft == typeof(int)) kind = FieldKind.Int32;
        else if (ft == typeof(uint)) kind = FieldKind.UInt32;
        else if (ft == typeof(float)) kind = FieldKind.Float;
        else if (ft == typeof(double)) kind = FieldKind.Double;
        else if (ft == typeof(string)) kind = FieldKind.String;
        else if (ft == typeof(Vec2)) kind = FieldKind.Vec2;
        else if (ft == typeof(Color)) kind = FieldKind.Color;
        else if (ft == typeof(AssetRef)) kind = FieldKind.AssetRef;
        else if (ft.IsEnum) {
            // C++ FieldHint::Enum 约定"值 = 名表下标"——显式值非 0..n-1 连续会对不上
            var names = Enum.GetNames(ft);
            var values = (Array)Enum.GetValuesAsUnderlyingType(ft);
            for (int i = 0; i < names.Length; i++)
                if (Convert.ToInt64(values.GetValue(i)) != i)
                    return $"枚举显式值必须为 0..{names.Length - 1} 连续（值 = 名表下标约定）";
            kind = FieldKind.Enum;
            enumNames = names;
        } else
            return $"类型族外（{ft.Name}；封闭集 = bool/int/uint/float/double/string/enum/Vec2/Color/AssetRef）";

        var range = f.GetCustomAttribute<RangeAttribute>();
        if (range != null && kind is not (FieldKind.Float or FieldKind.Double or FieldKind.Int32
                                          or FieldKind.UInt32))
            return "[Range] 仅数值字段可用";
        var asset = f.GetCustomAttribute<AssetAttribute>();
        if (asset != null && kind != FieldKind.AssetRef)
            return "[Asset] 仅 AssetRef 字段可用";

        desc = new ScriptFieldDesc {
            Name = f.Name, Kind = kind, Info = f,
            RangeMin = range?.Min, RangeMax = range?.Max,
            Tip = f.GetCustomAttribute<TooltipAttribute>()?.Text,
            EnumNames = enumNames,
            AssetKind = asset?.Kind ?? AssetKind.Prefab,
        };
        return null;
    }

    // ---- manifest 导出（lemon_script_fields_manifest 消费）----

    /// <summary>Slots 快照（缓存；Register/Reset/Describe 失效）。字段序 = 声明序。</summary>
    internal static string ManifestJson()
    {
        if (s_manifestCache != null) return s_manifestCache;
        var sb = new StringBuilder(256);
        sb.Append("{\"schemaVersion\":1,\"types\":[");
        for (int i = 0; i < Behaviours.Slots.Count; i++) {
            var slot = Behaviours.Slots[i];
            if (i > 0) sb.Append(',');
            sb.Append("{\"name\":").Append(JsonStr(slot.Name)).Append(",\"fields\":[");
            var fs = slot.Fields;
            for (int k = 0; k < fs.Length; k++) {
                if (k > 0) sb.Append(',');
                var d = fs[k];
                sb.Append("{\"name\":").Append(JsonStr(d.Name))
                  .Append(",\"kind\":\"").Append(KindStr(d.Kind)).Append('"');
                if (d.RangeMin is float lo && d.RangeMax is float hi)
                    sb.Append(",\"range\":[").Append(lo.ToString(System.Globalization.CultureInfo.InvariantCulture))
                      .Append(',').Append(hi.ToString(System.Globalization.CultureInfo.InvariantCulture)).Append(']');
                if (d.Tip != null) sb.Append(",\"tip\":").Append(JsonStr(d.Tip));
                if (d.EnumNames is { } names) {
                    sb.Append(",\"enum\":[");
                    for (int e = 0; e < names.Length; e++) {
                        if (e > 0) sb.Append(',');
                        sb.Append(JsonStr(names[e]));
                    }
                    sb.Append(']');
                }
                if (d.Kind == FieldKind.AssetRef)
                    sb.Append(",\"assetKind\":\"").Append(d.AssetKind.ToString().ToLowerInvariant()).Append('"');
                sb.Append('}');
            }
            sb.Append("]}");
        }
        sb.Append("]}");
        return s_manifestCache = sb.ToString();
    }

    internal static void InvalidateManifest() => s_manifestCache = null;

    internal static string KindStr(FieldKind k) => k switch {
        FieldKind.Bool => "bool", FieldKind.Int32 => "int32", FieldKind.UInt32 => "uint32",
        FieldKind.Float => "float", FieldKind.Double => "double", FieldKind.String => "string",
        FieldKind.Enum => "enum", FieldKind.Vec2 => "vec2", FieldKind.Color => "color",
        FieldKind.AssetRef => "assetRef", _ => "none",
    };

    private static string JsonStr(string s)
    {
        var sb = new StringBuilder(s.Length + 2);
        sb.Append('"');
        foreach (char c in s) {
            switch (c) {
            case '"': sb.Append("\\\""); break;
            case '\\': sb.Append("\\\\"); break;
            case '\n': sb.Append("\\n"); break;
            case '\r': sb.Append("\\r"); break;
            case '\t': sb.Append("\\t"); break;
            default:
                if (c < 0x20) sb.Append("\\u").Append(((int)c).ToString("x4"));
                else sb.Append(c);
                break;
            }
        }
        sb.Append('"');
        return sb.ToString();
    }

    // ---- 值定位（get/set/ApplyJson 共用；线程契约 = 域线程内调用）----

    private static (LemonBehaviour? B, ScriptFieldDesc? D) Locate(ulong entity, string cls, string field)
    {
        int id = Behaviours.TypeIdOf(cls);
        if (id < 0) return (null, null);
        var slot = Behaviours.Slots[id];
        if (!slot.ByEntity.TryGetValue(entity, out int idx)) return (null, null);
        var fs = slot.Fields;
        for (int i = 0; i < fs.Length; i++)
            if (fs[i].Name == field) return (slot.Instances[idx], fs[i]);
        return (slot.Instances[idx], null);
    }

    /// <summary>get 契约半边：cap==0 语义——返回需求字节数（POD 16 / string UTF-8+1）；-1 未命中。</summary>
    internal static int GetSize(ulong entity, string cls, string field)
    {
        var (b, d) = Locate(entity, cls, field);
        if (b == null || d == null) return -1;
        if (d.Kind == FieldKind.String) {
            var s = (string?)d.Info.GetValue(b) ?? "";
            return Encoding.UTF8.GetByteCount(s) + 1;
        }
        return sizeof(ScriptFieldValueC);
    }

    /// <summary>get 契约主体：写缓冲返回 kind；-1 未命中；-2 cap 不足。</summary>
    internal static int Get(ulong entity, string cls, string field, byte* dst, int cap)
    {
        var (b, d) = Locate(entity, cls, field);
        if (b == null || d == null) return -1;
        if (d.Kind == FieldKind.String) {
            var s = (string?)d.Info.GetValue(b) ?? "";
            int need = Encoding.UTF8.GetByteCount(s) + 1;
            if (cap < need) return -2;
            Encoding.UTF8.GetBytes(s, new Span<byte>(dst, need - 1));
            dst[need - 1] = 0;
            return (int)FieldKind.String;
        }
        if (cap < sizeof(ScriptFieldValueC)) return -2;
        *(ScriptFieldValueC*)dst = ReadPod(b, d);
        return (int)d.Kind;
    }

    private static ScriptFieldValueC ReadPod(object b, ScriptFieldDesc d)
    {
        var v = new ScriptFieldValueC { Kind = (int)d.Kind };
        switch (d.Kind) {
        case FieldKind.Bool: v.U = (bool)d.Info.GetValue(b)! ? 1u : 0u; break;
        case FieldKind.Int32: v.U = (ulong)(long)(int)d.Info.GetValue(b)!; break;
        case FieldKind.UInt32: v.U = (uint)d.Info.GetValue(b)!; break;
        case FieldKind.Float: v.Num = (float)d.Info.GetValue(b)!; break; // float→double 精确展宽
        case FieldKind.Double: v.Num = (double)d.Info.GetValue(b)!; break;
        case FieldKind.Enum: v.U = (ulong)Convert.ToInt64(d.Info.GetValue(b), null); break;
        case FieldKind.Vec2: {
            var vec = (Vec2)d.Info.GetValue(b)!;
            v.X = vec.X; v.Y = vec.Y; break;
        }
        case FieldKind.Color: v.U = ((Color)d.Info.GetValue(b)!).Abgr; break;
        case FieldKind.AssetRef: { // 批④：U = guid 全量，Aux = kind（D7 值内含 kind）
            var r = (AssetRef)d.Info.GetValue(b)!;
            v.U = r.Guid;
            v.Aux = (uint)r.Kind;
            break;
        }
        default: v.U = 0; break;
        }
        return v;
    }

    /// <summary>set 契约：缓冲解释 = 字段声明 kind（编辑器持 manifest）。1 = 落值；0 = 未命中/校验拒。</summary>
    internal static int Set(ulong entity, string cls, string field, byte* src, int size)
    {
        var (b, d) = Locate(entity, cls, field);
        if (b == null || d == null) return 0;
        if (d.Kind == FieldKind.String) {
            if ((uint)size > kMaxStringSetBytes) return 0;
            d.Info.SetValue(b, Encoding.UTF8.GetString(src, size));
            return 1;
        }
        if (size != sizeof(ScriptFieldValueC)) return 0;
        var v = *(ScriptFieldValueC*)src;
        if (v.Kind != (int)d.Kind) return 0; // 变体内 kind 与声明不符 = 拒（防按错解释写坏字段）
        object? val = d.Kind switch {
            FieldKind.Bool => (object)(v.U != 0),
            FieldKind.Int32 => (object)(int)(long)v.U,
            FieldKind.UInt32 => (object)(uint)v.U,
            FieldKind.Float => (object)(float)v.Num,
            FieldKind.Double => (object)v.Num,
            FieldKind.Enum => Enum.ToObject(d.Info.FieldType, (long)v.U),
            FieldKind.Vec2 => (object)new Vec2(v.X, v.Y),
            FieldKind.Color => (object)new Color((uint)v.U),
            FieldKind.AssetRef => (object)new AssetRef(v.U, (AssetKind)v.Aux),
            _ => null, // 不可达（注册期已拒）
        };
        if (val == null) return 0;
        d.Info.SetValue(b, val);
        return 1;
    }

    // ---- attach_ex 落值（Awake 前；容错 = StateBag 同款：warn + 丢字段不阻断）----

    /// <summary>fields JSON 应用到实例（Behaviours.AttachEx 在 Awake 前调）。
    /// 返回落值字段数；未知字段/类型错/解析失败 = 红字 + 跳过（响亮不阻断挂载）。</summary>
    internal static int ApplyJson(LemonBehaviour b, ScriptFieldDesc[] fields, string json)
    {
        int applied = 0;
        System.Text.Json.JsonDocument doc;
        try {
            doc = System.Text.Json.JsonDocument.Parse(json);
        } catch (Exception e) {
            Console.Error.WriteLine(
                $"[lemon][error] scripts[].fields JSON 解析失败（字段未应用，实例照常挂载）: {e.Message}");
            return 0;
        }
        using (doc) {
            if (doc.RootElement.ValueKind != System.Text.Json.JsonValueKind.Object) {
                Console.Error.WriteLine("[lemon][error] scripts[].fields 顶层须为对象——字段未应用");
                return 0;
            }
            foreach (var prop in doc.RootElement.EnumerateObject()) {
                ScriptFieldDesc? d = null;
                foreach (var f in fields)
                    if (f.Name == prop.Name) { d = f; break; }
                if (d == null) {
                    Console.Error.WriteLine(
                        $"[lemon][error] fields 字段 '{prop.Name}' 未声明（[ShowInInspector]）——跳过");
                    continue;
                }
                if (!TryReadJson(prop.Value, d, out object? val) || val == null) {
                    Console.Error.WriteLine(
                        $"[lemon][error] fields 字段 '{prop.Name}' 值与 kind '{KindStr(d.Kind)}' 不符——跳过");
                    continue;
                }
                try {
                    d.Info.SetValue(b, val);
                    ++applied;
                } catch (Exception ex) { // 评审 R1：反射边缘异常不得中断挂载中段
                    Console.Error.WriteLine(   // （实例已入表、Awake 未跑 = 半挂载态）
                        $"[lemon][error] fields 字段 '{prop.Name}' 落值异常（跳过）: {ex.Message}");
                }
            }
        }
        return applied;
    }

    // ---- 热重载自动保值（M8.5 批⑤；ADR-020 M6）----
    //
    // 为什么需要：`[ShowInInspector]` 字段的**编辑态真源**是 .scene 的 scripts[].fields
    // （EnterPlay 时 attach_ex 落值）；Play 中调参改的是活体实例，换装后实例重建 ⇒
    // 值退回 .scene 快照。本组方法在换装边界把活值抄进 StateBag（键 `__f:<字段>`），
    // 新域挂载时抄回——**string 除外**（托管引用，见 StateBag 白名单纪律）。
    //
    // 归一化（关键）：enum 装箱值类型来自旧域 ⇒ 既 pin 旧 ALC 又在新域类型不匹配。
    // 因此 enum 一律转 long 入包、恢复时 Enum.ToObject(新字段类型, v)。其余 kind 的
    // 装箱类型都是 corelib 基元或 SDK 常驻结构体，跨域安全。

    /// <summary>捕获到包（`Behaviours.CaptureForHotReload` 在 OnHotReloadOut 之前调）。
    /// 返回丢弃字段数（string / 类型族外）——string 丢弃是设计（见 StateBag 白名单）。</summary>
    internal static int CaptureForHotReload(LemonBehaviour b, ScriptFieldDesc[] fields, StateBag bag)
    {
        int dropped = 0;
        foreach (var d in fields) {
            object? boxed;
            try {
                switch (d.Kind) {
                case FieldKind.Bool: boxed = (bool)d.Info.GetValue(b)!; break;
                case FieldKind.Int32: boxed = (int)d.Info.GetValue(b)!; break;
                case FieldKind.UInt32: boxed = (uint)d.Info.GetValue(b)!; break;
                case FieldKind.Float: boxed = (float)d.Info.GetValue(b)!; break;
                case FieldKind.Double: boxed = (double)d.Info.GetValue(b)!; break;
                case FieldKind.Enum: // 转 long（见上：不装箱旧域 enum 类型）
                    boxed = Convert.ToInt64(d.Info.GetValue(b), null); break;
                case FieldKind.Vec2: boxed = (Vec2)d.Info.GetValue(b)!; break;
                case FieldKind.Color: boxed = (Color)d.Info.GetValue(b)!; break;
                case FieldKind.AssetRef: boxed = (AssetRef)d.Info.GetValue(b)!; break;
                default: ++dropped; continue; // string：托管引用不入包
                }
            } catch (Exception) { // 反射边缘异常 = 丢该字段，不阻断换装
                ++dropped;
                continue;
            }
            bag.SetRaw(StateBag.kAutoPrefix + d.Name, boxed);
        }
        return dropped;
    }

    /// <summary>从包恢复（`Behaviours.AttachEx` 在 OnHotReloadIn 之前调——自动保值是
    /// 默认行为，用户显式 In 可覆盖）。返回恢复字段数；`dropped` = 类型不符/缺失计数。
    /// 对账 warn 走 `warn` 回调（Behaviours 带去重表，避免 N 实例刷屏）。</summary>
    internal static int RestoreForHotReload(LemonBehaviour b, ScriptFieldDesc[] fields, StateBag bag,
                                            string cls, out int dropped, Action<string> warn)
    {
        dropped = 0;
        int restored = 0;
        foreach (var d in fields) {
            string key = StateBag.kAutoPrefix + d.Name;
            if (d.Kind == FieldKind.String) {
                // string 从不入包：静默（不是对账事件，是协议边界）
                if (bag.Contains(key)) { ++dropped; warn($"{cls}.{d.Name}"); }
                continue;
            }
            object? val = null;
            bool ok;
            switch (d.Kind) {
            case FieldKind.Bool: ok = bag.TryGet(key, out bool vb); val = vb; break;
            case FieldKind.Int32: ok = bag.TryGet(key, out int vi); val = vi; break;
            case FieldKind.UInt32: ok = bag.TryGet(key, out uint vu); val = vu; break;
            case FieldKind.Float: ok = bag.TryGet(key, out float vf); val = vf; break;
            case FieldKind.Double: ok = bag.TryGet(key, out double vd); val = vd; break;
            case FieldKind.Enum: {
                ok = bag.TryGet(key, out long vl);
                if (ok) {
                    try { val = Enum.ToObject(d.Info.FieldType, vl); }
                    catch (Exception) { ok = false; }
                }
                break;
            }
            case FieldKind.Vec2: ok = bag.TryGet(key, out Vec2 v2); val = v2; break;
            case FieldKind.Color: ok = bag.TryGet(key, out Color vc); val = vc; break;
            case FieldKind.AssetRef: ok = bag.TryGet(key, out AssetRef vr); val = vr; break;
            default: ok = false; break;
            }
            if (!ok) {
                // 对账信号：包里有该实例但本字段无值 = 新加字段，或字段类型被改过
                ++dropped;
                warn($"{cls}.{d.Name}");
                continue;
            }
            try {
                d.Info.SetValue(b, val);
                ++restored;
            } catch (Exception) {
                ++dropped;
                warn($"{cls}.{d.Name}");
            }
        }
        // 反向对账：包里带前缀但类型已无该字段 = 字段被删（值丢弃）
        foreach (var key in bag.Keys)
            if (key.StartsWith(StateBag.kAutoPrefix, StringComparison.Ordinal)) {
                string name = key.Substring(StateBag.kAutoPrefix.Length);
                bool declared = false;
                foreach (var d in fields)
                    if (d.Name == name) { declared = true; break; }
                if (!declared) { ++dropped; warn($"{cls}.{name}"); }
            }
        return restored;
    }

    private static bool TryReadJson(System.Text.Json.JsonElement e, ScriptFieldDesc d, out object? val)
    {
        val = null;
        try {
            switch (d.Kind) {
            case FieldKind.Bool:
                if (e.ValueKind == System.Text.Json.JsonValueKind.True) { val = true; return true; }
                if (e.ValueKind == System.Text.Json.JsonValueKind.False) { val = false; return true; }
                return false;
            case FieldKind.Int32:
                return e.ValueKind == System.Text.Json.JsonValueKind.Number && e.TryGetInt32(out int i)
                    && (val = i) != null;
            case FieldKind.UInt32:
                if (e.ValueKind != System.Text.Json.JsonValueKind.Number) return false;
                long l = e.GetInt64(); // u32 全域经 i64 中转（GetInt64 对 u32 上界安全）
                if (l < 0 || l > uint.MaxValue) return false;
                val = (uint)l; return true;
            case FieldKind.Float:
                if (e.ValueKind != System.Text.Json.JsonValueKind.Number || !e.TryGetDouble(out double df))
                    return false;
                val = (float)df; return true;
            case FieldKind.Double:
                if (e.ValueKind != System.Text.Json.JsonValueKind.Number || !e.TryGetDouble(out double dd))
                    return false;
                val = dd; return true;
            case FieldKind.String:
                if (e.ValueKind != System.Text.Json.JsonValueKind.String) return false;
                val = e.GetString(); return true;
            case FieldKind.Enum: {
                if (e.ValueKind == System.Text.Json.JsonValueKind.String) {
                    int idx = Array.IndexOf(d.EnumNames!, e.GetString());
                    if (idx < 0) return false;
                    val = Enum.ToObject(d.Info.FieldType, idx); return true;
                }
                if (e.ValueKind == System.Text.Json.JsonValueKind.Number && e.TryGetInt32(out int ev)
                    && (uint)ev < (uint)d.EnumNames!.Length) {
                    val = Enum.ToObject(d.Info.FieldType, ev); return true;
                }
                return false;
            }
            case FieldKind.Vec2:
                if (e.ValueKind != System.Text.Json.JsonValueKind.Array || e.GetArrayLength() != 2
                    || !e[0].TryGetDouble(out double x) || !e[1].TryGetDouble(out double y))
                    return false;
                val = new Vec2((float)x, (float)y); return true;
            case FieldKind.Color:
                if (e.ValueKind != System.Text.Json.JsonValueKind.Number) return false;
                long c = e.GetInt64();
                if (c < 0 || c > uint.MaxValue) return false;
                val = new Color((uint)c); return true;
            case FieldKind.AssetRef: {
                // 值形态与 .scene / C++ 编解码同口径：{"guid":"<16位hex>","kind":"prefab"}
                if (e.ValueKind != System.Text.Json.JsonValueKind.Object) return false;
                if (!e.TryGetProperty("guid", out var g) ||
                    g.ValueKind != System.Text.Json.JsonValueKind.String)
                    return false;
                if (!ulong.TryParse(g.GetString(), System.Globalization.NumberStyles.HexNumber,
                                    System.Globalization.CultureInfo.InvariantCulture, out ulong gv))
                    return false;
                var kind = AssetKind.Prefab;
                if (e.TryGetProperty("kind", out var k) &&
                    k.ValueKind == System.Text.Json.JsonValueKind.String &&
                    Enum.TryParse(k.GetString(), ignoreCase: true, out AssetKind pk))
                    kind = pk;
                val = new AssetRef(gv, kind);
                return true;
            }
            default:
                return false;
            }
        } catch (System.Text.Json.JsonException) {
            return false;
        }
    }
}
