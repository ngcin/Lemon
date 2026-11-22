// Lemon.SDK — 游戏 UI 通道（M6b 批③c，ADR-014 D2：M1/M2/M3 波1 + D4 提交制）----
// 形态与既有纪律同构：ops 命令缓冲（SceneOps 先例）+ 事件队列（无回调跨边界）。
// 数据流：UI.* 入 staging → UI.Apply() 序列化（UTF-8 arena + 行块）→ ready 队列
// → 宿主每帧拉取（lemon_ui_ops_pull，TickBatch 尾 → UiSubsystem::ApplyOps 当帧可见）。
// 事件反向：引擎文档监听器产 UiEvent → 宿主 #16 头派发（lemon_ui_events_dispatch）
// → UI.Events 订阅者。
// 纪律：UI 状态不入 StateHash、UI 交互不入输入快照（基准场零调用零漂移）。
// 与既有 Lemon.Ui（RtUi 通道，ADR-014 D5 兼容层）并存——迁移完成后 ③d 起模板转 UI。
// 注：文件名 GameUI.cs 因 macOS 大小写不敏感（与 Ui.cs 撞名），类名 = UI。
// 典型用法（纸面验证 ⓪）：
//   UI.Show("upgrade_cards", modal: true);
//   UI.SetText("upgrade_cards", "title", "升级！三选一");
//   UI.SetItems("upgrade_cards", "cards", "card", rolls);
//   UI.Apply();
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;

namespace Lemon;

public enum UiOpType : byte
{
    Show = 0, Hide, SetText, SetAttr, SetClass, SetStyle, SetInnerRml, SetItems,
    // M10 批②（ADR-023 D1）：声明式绑定 push op——attr 名在文档侧声明，
    // 引擎按绑定表施加；未命中 = 响亮失败。与 Engine/Ui/UiBridge.h 尾加同步。
    BindText, BindAttr,
    // M10 批④（ADR-023 D6）：locale 切换（全局 op 无 doc 目标，s0=locale 名）——
    // 引擎同值 no-op + 变值全文档重灌。与 Engine/Ui/UiBridge.h 尾加同步。
    SetLocale,
}

public enum UiEventKind : byte
{
    Click = 0, Change, Submit, Hover, DocumentReloaded,
    // M10 批②（ADR-023 D3）：绑定注册表 park/resume 信号（Unloaded = 停推送防
    // 卸载后逐帧响亮；Loaded = resume + 缓存作废；Hide 不解绑）。
    DocumentUnloaded, DocumentLoaded,
}

/// <summary>UiEventC 镜像（172B，与 Engine/Ui/UiBridge.h 逐字节一致）。</summary>
[StructLayout(LayoutKind.Sequential)]
public unsafe struct UiEvent
{
    public byte Kind;
    public byte Modal;
    public ushort Reserved;
    public fixed byte Doc[32];
    public fixed byte Key[48];
    public fixed byte Ev[16];
    public fixed byte Payload[64];
    public float Wx, Wy;

    /// <summary>托管视图字段（dispatch 时惰性取串；低频点击级，取串分配可接受）。</summary>
    public string DocStr { get { fixed (byte* p = Doc) return Str(p); } }
    public string KeyStr { get { fixed (byte* p = Key) return Str(p); } }
    public string EvStr { get { fixed (byte* p = Ev) return Str(p); } }
    public string PayloadStr { get { fixed (byte* p = Payload) return Str(p); } }
    private static string Str(byte* p) => *p == 0 ? "" : new string((sbyte*)p);
}

/// <summary>UiOpC 镜像（32B，与 Engine/Ui/UiBridge.h 逐字节一致；宿主拉取用）。</summary>
[StructLayout(LayoutKind.Sequential)]
public struct UiOp
{
    public UiOpType Type;
    public byte Flags, StrCount, Reserved;
    public uint S0, S1, S2, S3;
    public uint I0, I1, Reserved2;
}

/// <summary>SetItems 条目：稳定 key（事件回传认它，不认下标）+ 字段集（模板
/// data-field / class {{}} 占位的填充值；字段不在模板集 = 引擎响亮失败）。</summary>
public sealed class UiItem
{
    public string Key = "";
    public Dictionary<string, string> Fields = new();
}

public static unsafe class UI
{
    // ---- staging（UI.* 写；Apply 前跨帧滞留合法——屏幕切换类低频操作建议当帧 Apply）----
    private sealed class RawOp
    {
        public UiOpType Type;
        public byte Flags;
        public string A = "", B = "", C = "", D = ""; // 依类型：doc/key/value/attr/…
        public uint I0;
        public List<UiItem>? Items;                    // SetItems
    }
    private static readonly List<RawOp> s_staging = new();
    private static readonly object s_lock = new();

    // ---- ready（Apply() 产物；宿主拉取）----
    private static readonly List<UiOp> s_ready = new();
    private static byte[] s_arena = new byte[4096];
    private static int s_arenaLen;

    // ---- staging 同值去重（批③c-2）：幂等 op 的 setter 级等值早退 ----
    // 主流 retained GUI 同位标配（UGUI Text / Godot Label / cocos setString 的
    // if(same) return）——RmlUi SetInnerRML/SetAttribute 无此早退（源码双证），
    // 每帧同值写全量拆建文本元素。键 = 类型前缀|doc|key|限定名，值 = 载荷串
    // （原始串比较——引擎侧 EscapeText/GUID 转换是纯函数，同原始串同转换结果）。
    // 只收幂等值 op：Show/Hide/SetItems 不入表（Show 重复 = D1 层序提顶语义，
    // SetItems 全量替换非幂等）。失效五处 = 各 s_lastSent.Clear() 点——漏一处
    // = 静默丢写。
    private static readonly Dictionary<string, string> s_lastSent = new();

    // ---- 绑定注册表（M10 批②，ADR-023 D3）----
    // UI.Bind(doc, model) 注册 → 每次 Apply() 先对未 park 模型 OnFill（C# 内部
    // fill，无跨界回调）→ 模型级逐 key 去重后产 BindText/BindAttr op 入 staging。
    // park/resume 由引擎 DocumentUnloaded/Loaded 事件驱动（Hide 不解绑）；换域
    // Reset 清表（模型随域死亡）；弃批/换局路径全量缓存作废。
    private sealed class BindReg
    {
        public string Doc = "";
        public UiModel Model = null!;
        public bool Parked;
    }
    private static readonly List<BindReg> s_binds = new();
    private static readonly UiBindBuffer s_buffer = new();

    /// <summary>同值跳过判定（调用方须持 s_lock）：与上次实际入列载荷相同 → true
    /// （跳过本次入列）；否则记新值返回 false。缓存记的是"已入列"而非"已应用"——
    /// 凡载荷可能未达引擎的路径（拉取丢弃/重装载）必须整表失效。</summary>
    private static bool DedupSkip(string cacheKey, string payload)
    {
        if (s_lastSent.TryGetValue(cacheKey, out var v) && v == payload) return true;
        s_lastSent[cacheKey] = payload;
        return false;
    }

    /// <summary>去重键（批⑪ #81）：类型标签 + 逐段长度前缀编码——裸 "|" 拼接下
    /// ("a","b|c") 与 ("a|b","c") 撞同键 = 合法写被静默吞；长度前缀使编码单射。</summary>
    private static string DedupKey(string tag, string a, string b, string? c = null)
    {
        var sb = new System.Text.StringBuilder(tag);
        AppendPart(sb, a);
        AppendPart(sb, b);
        if (c != null) AppendPart(sb, c);
        return sb.ToString();
    }
    private static void AppendPart(System.Text.StringBuilder sb, string? s)
    {
        s ??= "";
        sb.Append(s.Length).Append(':').Append(s).Append('|');
    }

    // ---- 事件订阅（GC 纪律：静态表；实例订阅用 LemonBehaviour.Subscribe 退订）----
    private static readonly List<Action<UiEvent>> s_handlers = new();
    private static readonly object s_evLock = new();
    internal static int ReceivedCount;

    // ------------------------------------------------------------ M1/M2 写口 ----
    // null 归一（批⑪ #31）：string 参数一律 ?? "" 落值——写口存原样 null 会让
    // Apply() 的 EstimateBytes NRE 整批 staging 丢失、60 帧后行为体被自动禁用；
    // 同库其余跨界入口（NativeApi/Audio）均判空，本面收敛同口径。
    /// <summary>显示屏幕文档（doc = 文档名/资产 relPath）。modal = true：模态标记
    /// （事件携带 + 引擎键盘让出面扩大——"菜单打开时脚本让出输入"）。</summary>
    public static void Show(string? doc, bool modal = false)
    { lock (s_lock) s_staging.Add(new RawOp { Type = UiOpType.Show, A = doc ?? "",
                                              Flags = (byte)(modal ? 1 : 0) }); }

    public static void Hide(string? doc)
    { lock (s_lock) s_staging.Add(new RawOp { Type = UiOpType.Hide, A = doc ?? "" }); }

    /// <summary>纯文本填充（key = 元素 id 或 "容器id/条目key" 路径；文本自动转义）。
    /// 同值跳过（批③c-2）：与上次同串不再入列——HUD 每帧直写即标准姿势。</summary>
    public static void SetText(string? doc, string? key, string? text)
    { lock (s_lock) {
          if (DedupSkip(DedupKey("t", doc ?? "", key ?? ""), text)) return;
          s_staging.Add(new RawOp { Type = UiOpType.SetText, A = doc ?? "", B = key ?? "",
                                    C = text ?? "" });
      } }

    /// <summary>属性直写（attr = "src" 时 16 位 GUID hex 自动转 "guid:" 资产协议）。
    /// 同值跳过（progress value/max 每帧驱动的稳态吸收）。</summary>
    public static void SetAttr(string? doc, string? key, string? attr, string? value)
    { lock (s_lock) {
          if (DedupSkip(DedupKey("a", doc ?? "", key ?? "", attr), value)) return;
          s_staging.Add(new RawOp { Type = UiOpType.SetAttr, A = doc ?? "", B = key ?? "",
                                    C = attr ?? "", D = value ?? "" });
      } }

    /// <summary>样式类增删（on = true 加 / false 删；品级色/置灰等状态类）。同态跳过。</summary>
    public static void SetClass(string? doc, string? key, string? cls, bool on)
    { lock (s_lock) {
          if (DedupSkip(DedupKey("c", doc ?? "", key ?? "", cls), on ? "1" : "0")) return;
          s_staging.Add(new RawOp { Type = UiOpType.SetClass, A = doc ?? "", B = key ?? "",
                                    C = cls ?? "", Flags = (byte)(on ? 1 : 0) });
      } }

    /// <summary>单条内联样式（prop/value = RCSS 属性名/值）。同值跳过。</summary>
    public static void SetStyle(string? doc, string? key, string? prop, string? value)
    { lock (s_lock) {
          if (DedupSkip(DedupKey("s", doc ?? "", key ?? "", prop), value)) return;
          s_staging.Add(new RawOp { Type = UiOpType.SetStyle, A = doc ?? "", B = key ?? "",
                                    C = prop ?? "", D = value ?? "" });
      } }

    /// <summary>富文本内嵌（RML 片段——彩色段/内嵌图标；不转义，文档作者负责）。
    /// 同值跳过。</summary>
    public static void SetInnerRml(string? doc, string? key, string? rml)
    { lock (s_lock) {
          if (DedupSkip(DedupKey("r", doc ?? "", key ?? ""), rml)) return;
          s_staging.Add(new RawOp { Type = UiOpType.SetInnerRml, A = doc ?? "", B = key ?? "",
                                    C = rml ?? "" });
      } }

    /// <summary>locale 切换（M10 批④，ADR-023 D6）：引擎同值 no-op（去重双保险），
    /// 变值 = locale 表重映射 + 全文档重灌（{{tr:}} 装载期替换按新 locale 重解析）。
    /// locale = .tab 列后缀（"zh" ↔ text_zh 列）；未知语言 = 引擎 WARN + 保持现值。
    /// 托管镜像（动态 SetText 用）见 Lemon.Localization.SetLocale。</summary>
    public static void SetLocale(string? locale)
    { lock (s_lock) {
          if (DedupSkip(DedupKey("locale", "", ""), locale ?? "")) return;
          s_staging.Add(new RawOp { Type = UiOpType.SetLocale, A = locale ?? "" });
      } }

    /// <summary>模板克隆填充（M2 SetItems）：container = data-template 容器 id；
    /// template = template data-name。全量语义（先清旧行再建）。img 字段值 = 16 位
    /// GUID hex（→ "guid:" 资产协议）或相对路径。</summary>
    public static void SetItems(string? doc, string? container, string? template,
                                IEnumerable<UiItem>? items)
    {
        if (items == null) { // #31：null 行集 = 整批构造器异常面（List 拷贝即抛）
            if (!s_warnedNullItems) {
                s_warnedNullItems = true;
                Console.Error.WriteLine(
                    "[lemon][error] UI.SetItems: items 为 null → 丢弃（红字仅一次）");
            }
            return;
        }
        var list = items as List<UiItem> ?? new List<UiItem>(items);
        lock (s_lock) s_staging.Add(new RawOp { Type = UiOpType.SetItems, A = doc ?? "",
                                                B = container ?? "", C = template ?? "",
                                                Items = list, I0 = (uint)list.Count });
    }
    private static bool s_warnedNullItems;

    // ------------------------------------------------------------ 绑定注册 ----
    /// <summary>绑定模型（M10 批②，ADR-023）：模型 OnFill 产 BindText/BindAttr op
    /// （attr 名在文档侧 data-lemon-bind(-attr) 声明）。doc 须已装载（Show/声明装载
    /// 先于首 Apply——绑定 op 不触发通道 B 兜底装载）；同模型重复 Bind = 换绑替换；
    /// 卸载自动 park / 重装载自动 resume + 缓存作废（Hide 不解绑）。</summary>
    public static void Bind(string? doc, UiModel model)
    {
        if (model == null) return; // #31 归一口径：null = 无操作
        lock (s_lock) {
            s_binds.RemoveAll(r => ReferenceEquals(r.Model, model));
            s_binds.Add(new BindReg { Doc = doc ?? "", Model = model });
            model.InvalidateCache(); // 换绑/首绑作废（防旧 doc 缓存串味）
        }
    }

    /// <summary>解绑（行为体 OnDestroy 可选调用；不调 = 卸载 park 兜底）。</summary>
    public static void Unbind(UiModel model)
    {
        if (model == null) return;
        lock (s_lock) {
            s_binds.RemoveAll(r => ReferenceEquals(r.Model, model));
            model.InvalidateCache();
        }
    }

    /// <summary>全模型缓存作废（载荷可能未达引擎的路径——PullOps 丢弃/换局/弃批；
    /// 与 s_lastSent 五处失效点位对齐，漏一处 = 静默丢写）。</summary>
    private static void InvalidateAllBindCaches()
    {
        foreach (var reg in s_binds) reg.Model.InvalidateCache();
    }

    /// <summary>Apply 期 fill（持 s_lock 调用）：未 park 模型逐个 OnFill → 逐 key
    /// 去重 → Bind* op 入 staging。异常隔离同事件派发（红字一次、本模型本帧跳过）。</summary>
    private static void FillBindsLocked()
    {
        if (s_binds.Count == 0) return;
        foreach (var reg in s_binds) {
            if (reg.Parked) continue;
            s_buffer.Clear();
            try {
                reg.Model.OnFill(s_buffer);
            } catch (Exception ex) {
                Console.Error.WriteLine($"[lemon][error] ui bind fill: {ex.Message}");
                continue;
            }
            foreach (var kv in s_buffer.TextOps)
                if (reg.Model.Take("t|" + kv.Key, kv.Value))
                    s_staging.Add(new RawOp { Type = UiOpType.BindText, A = reg.Doc,
                                              B = kv.Key, C = kv.Value });
            foreach (var kv in s_buffer.AttrOps)
                if (reg.Model.Take("a|" + kv.Key, kv.Value))
                    s_staging.Add(new RawOp { Type = UiOpType.BindAttr, A = reg.Doc,
                                              B = kv.Key, C = kv.Value });
        }
    }

    /// <summary>提交（M2 单一批量口）：绑定模型 fill → staging → ready（UTF-8 arena
    /// + 行块编码）。不 Apply = 不生效（引擎拉取的是 ready）。</summary>
    public static void Apply()
    {
        lock (s_lock) {
            FillBindsLocked();
            if (s_staging.Count == 0) return;
            EnsureArena(s_arenaLen + EstimateBytes());
            foreach (var op in s_staging) {
                var o = new UiOp { Type = op.Type, Flags = op.Flags };
                if (op.Items != null) {
                    o.S0 = PutStr(op.A);
                    o.S1 = PutStr(op.B);
                    o.S2 = PutStr(op.C);
                    o.S3 = (uint)s_arenaLen; // 行块起点
                    o.I0 = op.I0;
                    PutRowBlock(op.Items);
                    o.StrCount = 4;
                } else {
                    // 恒 PutStr（空串也写独立 NUL）：取"当前 arenaLen 不写字节"的捷径会让
                    // 空串偏移别名到后续串/上一批残字节——引擎读出脏文本
                    o.S0 = PutStr(op.A);
                    o.S1 = PutStr(op.B);
                    o.S2 = PutStr(op.C);
                    o.S3 = PutStr(op.D);
                    o.StrCount = op.Type switch {
                        UiOpType.Show => 1, UiOpType.Hide => 1, UiOpType.SetText => 3,
                        UiOpType.SetAttr => 4, UiOpType.SetClass => 3, UiOpType.SetStyle => 4,
                        UiOpType.SetInnerRml => 3,
                        UiOpType.BindText => 3, UiOpType.BindAttr => 3, // M10 批②
                        UiOpType.SetLocale => 1,                        // M10 批④
                        _ => 0,
                    };
                }
                s_ready.Add(o);
            }
            s_staging.Clear();
        }
    }

    // ------------------------------------------------------------ 事件订阅 ----
    /// <summary>UI 事件订阅（M3：click/change/submit/DocumentReloaded；低频点击级）。
    /// Click：ev = data-event 语义名、key = 元素 id 或 "容器/条目key"；
    /// Change：payload = 控件值（提交制文本输入的值回传）；DocumentReloaded = 热重载
    /// 重灌信号（doc 定位，key 空）。</summary>
    public static class Events
    {
        public static void Subscribe(Action<UiEvent> handler)
        { lock (s_evLock) s_handlers.Add(handler); }

        public static void Unsubscribe(Action<UiEvent> handler)
        { lock (s_evLock) s_handlers.Remove(handler); }

        /// <summary>诊断：累计派发数（测试用）。</summary>
        public static int Received => ReceivedCount;
    }

    // ------------------------------------------------------------ 编码内部 ----
    /// <summary>arena 预分配估算。乘 3 是 UTF-8 每 UTF-16 char 的字节上界：BMP 内
    /// 单 char ≤ 3B；增补面字符（4B UTF-8）由一对代理表示 = 2 char → 仍 2B/char；
    /// 孤立代理经默认替换回退 ≤ 1B。PutStr/PutRowBlock 的实际写入恒 ≤ 本估算
    /// （+16/+8 冗余覆盖 NUL 与行块头），故编码期不会中途扩容/越界。</summary>
    private static int EstimateBytes()
    {
        int n = 0;
        foreach (var op in s_staging) {
            // ?. 二道防线（#31）：写口已归一 null，此处防未来新增路径漏归一时
            // NRE 整批丢失——估 0 只会让 arena 预算偏小，PutStr 侧 Ensure 兜底
            n += ((op.A?.Length ?? 0) + (op.B?.Length ?? 0) +
                  (op.C?.Length ?? 0) + (op.D?.Length ?? 0)) * 3 + 16;
            if (op.Items != null)
                foreach (var it in op.Items) {
                    n += (it.Key?.Length ?? 0) * 3 + 8;
                    foreach (var kv in it.Fields)
                        n += ((kv.Key?.Length ?? 0) + (kv.Value?.Length ?? 0)) * 3 + 8;
                }
        }
        return n;
    }

    private static void EnsureArena(int need)
    {
        if (need <= s_arena.Length) return;
        int cap = s_arena.Length;
        while (cap < need) cap *= 2;
        Array.Resize(ref s_arena, cap);
    }

    private static uint PutStr(string s)
    {
        uint at = (uint)s_arenaLen;
        if (!string.IsNullOrEmpty(s)) {
            int n = Encoding.UTF8.GetBytes(s.AsSpan(), s_arena.AsSpan(s_arenaLen));
            s_arenaLen += n;
        }
        s_arena[s_arenaLen++] = 0; // NUL 终止契约（UiBridge.h）
        return at;
    }

    // 行块：每行 = u8 keyLen | key | u16 字段数 | (u8 名长 | u16 值长 | 字节)*
    private static void PutRowBlock(List<UiItem> items)
    {
        foreach (var it in items) {
            PutStr8(it.Key ?? ""); // review 2026-10-02 #22：长度=字节数（原写 char 数）
            PutU16((ushort)Math.Min(it.Fields.Count, ushort.MaxValue));
            foreach (var kv in it.Fields) {
                PutStr8(kv.Key ?? ""); // UiItem 公开字段可空——归一防 NRE/非契约串
                PutU16(0); // 值长占位 → 写值后回填（值长理论 ≤64K，UI 语义远低）
                int lenAt = s_arenaLen - 2;
                PutBytes(kv.Value ?? "", ushort.MaxValue);
                ushort len = (ushort)(s_arenaLen - lenAt - 2);
                s_arena[lenAt] = (byte)(len & 0xFF);
                s_arena[lenAt + 1] = (byte)(len >> 8);
            }
        }
    }

    /// <summary>UTF-8 编码写入 + 字节上限（码点边界截断），返回写入字节数。
    /// 两个实证约束（2026-10-03 探针）：① GetBytes 目标 span 不足是抛
    /// ArgumentException 而非截断（.NET 无"写满即止"语义）——常路径须先
    /// GetByteCount 判容再直写（零分配）；② 真截断只在截断发生时回退：先退
    /// 延续字节、若停在导引字节上连导引一并退（留导引 = 非法 UTF-8）。**无条件**
    /// 回退是错的——会把末尾完整多字节字符剪成悬空导引（批① #22/#60 引入的
    /// 回归：中文 key/label 末字损坏；script-tests 行块字节对拍锁定）。ASCII
    /// 输出与旧版逐字节相同。</summary>
    private static int PutUtf8Capped(string s, int cap)
    {
        if (Encoding.UTF8.GetByteCount(s) <= cap)
            return Encoding.UTF8.GetBytes(s.AsSpan(), s_arena.AsSpan(s_arenaLen, cap));
        byte[] enc = Encoding.UTF8.GetBytes(s); // 低频超限路径（key>255B/值>64KB）
        int n = Math.Min(enc.Length, cap);
        while (n > 0 && (enc[n - 1] & 0xC0) == 0x80) n--; // 退延续字节
        if (n > 0 && (enc[n - 1] & 0xC0) == 0xC0) n--; // 被劈序列的导引字节一并退
        enc.AsSpan(0, n).CopyTo(s_arena.AsSpan(s_arenaLen, n));
        return n;
    }

    /// <summary>行块 u8 长度前缀串（key/字段名）。长度 = 实际 UTF-8 **字节数**、
    /// 超 255B 截断退码点边界——原实现写 char 数而字节按 UTF-8 落盘：非 ASCII
    /// （如中文 key）时引擎按字节解码即失步 = 行块整体错位（review 2026-10-02
    /// #22；UiBridge.h 行块契约明文字节语义）。</summary>
    private static void PutStr8(string s)
    {
        PutU8(0); // 占位回填（字节长在截断边界定后才知道）
        int at = s_arenaLen;
        int n = PutUtf8Capped(s, Math.Min(255, s_arena.Length - at));
        s_arena[at - 1] = (byte)n;
        s_arenaLen = at + n;
    }

    private static void PutU8(byte v) { s_arena[s_arenaLen++] = v; }
    private static void PutU16(ushort v) { s_arena[s_arenaLen++] = (byte)(v & 0xFF);
                                           s_arena[s_arenaLen++] = (byte)(v >> 8); }
    private static void PutBytes(string s, int maxBytes)
    {
        // 短串直写（值 ≤64K）；越界截断退码点边界（不产非法 UTF-8 半串——
        // review 2026-10-02 #60；判容/回退语义见 PutUtf8Capped 头注）
        s_arenaLen += PutUtf8Capped(s, Math.Min(maxBytes, s_arena.Length - s_arenaLen));
    }

    // ------------------------------------------------- Lemon.Entry 域线程侧 ----
    /// <summary>宿主拉取 ready（拷入调用方缓冲后清空）。返回 op 数；缓冲不足 =
    /// **整批丢弃**返回 -1（宿主红字——256 op/64KB 上限按 UiBridge.h，超容量属
    /// 契约违规应响亮暴露）。capOps &lt;= 0 / dst = null = 弃置模式（无钩子宿主）。</summary>
    internal static int PullOps(UiOp* dst, int capOps, byte* dstArena, int capArena,
                                int* arenaBytes)
    {
        lock (s_lock) {
            if (capOps <= 0 || dst == null) {
                int dropped = s_ready.Count;
                s_ready.Clear();
                s_arenaLen = 0;
                s_lastSent.Clear(); // 载荷未达引擎（无钩子宿主）——"已入列"全数作废
                InvalidateAllBindCaches(); // M10 批②：模型缓存同口径作废
                if (arenaBytes != null) *arenaBytes = 0;
                return dropped;
            }
            if (s_ready.Count > capOps || s_arenaLen > capArena) {
                s_ready.Clear();
                s_arenaLen = 0;
                s_lastSent.Clear(); // 整批丢弃（-1 契约路径）——同上，缓存不得记谎言
                InvalidateAllBindCaches();
                if (arenaBytes != null) *arenaBytes = 0;
                return -1;
            }
            int n = s_ready.Count;
            for (int i = 0; i < n; i++) dst[i] = s_ready[i];
            if (s_arenaLen > 0) {
                // fixed 固定（GetArrayDataReference 裸 ref 转指针 = GC 可移动对象——
                // 拷贝窗口外无分配故"通常没事"，但契约上必须钉死）
                fixed (byte* src = &s_arena[0])
                    Buffer.MemoryCopy(src, dstArena, (ulong)capArena, (ulong)s_arenaLen);
            }
            if (arenaBytes != null) *arenaBytes = s_arenaLen;
            s_ready.Clear();
            s_arenaLen = 0;
            return n;
        }
    }

    /// <summary>宿主派发 UI 事件（#16 头部；异常隔离同 Events 派发纪律）。</summary>
    internal static void DispatchEvents(UiEvent* src, int n)
    {
        Action<UiEvent>[] handlers;
        lock (s_evLock) {
            ReceivedCount += n;
            handlers = s_handlers.ToArray();
        }
        for (int i = 0; i < n; i++) {
            var e = src[i];
            // 批③c-2：DOM 已重灌（热重载）——同值缓存全数作废，重灌写必须可达
            // （整表清：热重载为开发期低频事件，宁多送一拍；清在 handler 前，
            // 使 OnUiEvent → Refill 序列通过）。M10 批②：绑定模型按文档精确作废；
            // Unloaded = park（停推送）/ Loaded = resume + 作废（ADR-023 D3）
            lock (s_lock) {
                string bindDoc = e.DocStr;
                if (e.Kind == (byte)UiEventKind.DocumentReloaded) {
                    s_lastSent.Clear();
                    foreach (var reg in s_binds)
                        if (reg.Doc == bindDoc) reg.Model.InvalidateCache();
                } else if (e.Kind == (byte)UiEventKind.DocumentUnloaded) {
                    foreach (var reg in s_binds)
                        if (reg.Doc == bindDoc) reg.Parked = true;
                } else if (e.Kind == (byte)UiEventKind.DocumentLoaded) {
                    foreach (var reg in s_binds)
                        if (reg.Doc == bindDoc) {
                            reg.Parked = false;
                            reg.Model.InvalidateCache();
                        }
                }
            }
            foreach (var h in handlers) {
                try { h(e); }
                catch (Exception ex) {
                    Console.Error.WriteLine($"[lemon][error] ui event handler: {ex.Message}");
                }
            }
        }
    }

    /// <summary>换域清空（DomainManager 调，与 Events.Reset 同点位）。绑定注册表
    /// 一并清——模型随旧域死亡（新域须重新 Bind）。</summary>
    internal static void Reset()
    {
        lock (s_lock) { s_staging.Clear(); s_ready.Clear(); s_arenaLen = 0;
                        s_lastSent.Clear(); s_binds.Clear(); }
        lock (s_evLock) { s_handlers.Clear(); ReceivedCount = 0; }
    }

    /// <summary>导出异常路径的强制丢弃（lemon_ui_ops_pull catch：-1 语义 = 整批已
    /// 丢弃，把契约做实——防止毒 ready 批每帧重试）。</summary>
    internal static void DiscardPending()
    {
        lock (s_lock) { s_ready.Clear(); s_arenaLen = 0;
                        s_lastSent.Clear();
                        InvalidateAllBindCaches(); } // 载荷未达引擎，缓存作废
    }

    /// <summary>进 Play 域复位（lemon_play_reset）：清待发与计数，保留订阅表与绑定
    /// 注册表（静态注册跨局存活——Events.PlayReset 同语义），模型缓存作废
    /// （新局重灌从零）。</summary>
    internal static void PlayReset()
    {
        lock (s_lock) { s_staging.Clear(); s_ready.Clear(); s_arenaLen = 0;
                        s_lastSent.Clear();
                        InvalidateAllBindCaches(); }
        lock (s_evLock) ReceivedCount = 0;
    }
}
