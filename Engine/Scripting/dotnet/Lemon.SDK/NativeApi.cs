// Lemon.SDK — native 函数表（04 §1：Bootstrap 期 C++ 注册给 C# 的低频语法糖通道）
// 高频数据访问走 Chunk（零跨界）；本表只服务档① 的低频组件读写。
// 线程约定：仅在域线程 tick 期间调用（C++ 侧活动 World/Scene 上下文仅此时有效）。
using System;
using System.Runtime.InteropServices;

namespace Lemon;

/// <summary>与 C++ lemon::scripting::NativeApiVtable 逐字节一致（两侧同步改；
/// M4.4 表尾追加 4 项、M5 批① 追加 2 项）。宿主表短于本表时未覆盖槽 = null，
/// SDK 侧判空调用——该语义自 lemon_api_register2 尺寸握手（2026-09-29 复审 4b）
/// 起才真正成立：宿主传入表字节数，本侧 min 拷贝 + 尾零，不再整拷越界读。</summary>
[StructLayout(LayoutKind.Sequential)]
public unsafe struct NativeApi
{
    public delegate* unmanaged<ulong, int> IsAlive;
    public delegate* unmanaged<ulong, byte, int> HasComponent;
    public delegate* unmanaged<ulong, byte, void*, uint, int> ReadComponent;   // 拷贝，返回字节数
    public delegate* unmanaged<ulong, byte, void*, uint, int> WriteComponent;  // 写回，返回字节数
    public delegate* unmanaged<ulong*, float*, float*, void> GetInput;         // M4.4：InputState 快照
    public delegate* unmanaged<byte*, uint> SpriteOfGuid;                      // M4.4：资产 GUID → spriteId
    public delegate* unmanaged<uint, float, float, ulong> SpawnSprite;         // M4.4：Instantiate.Spawn
    public delegate* unmanaged<byte*, float, float, ulong> InstantiatePrefab;  // M4.4：Prefab 实例化
    public delegate* unmanaged<float> GetTimescale;                            // M5 批①：World.TimeScale
    public delegate* unmanaged<float, void> SetTimescale;                      // M5 批①：World.SetTimeScale
    public delegate* unmanaged<byte*, byte*, float, void> RtUiSet;             // M5 批①：Lemon.Ui.Set → World.RtUi
    public delegate* unmanaged<byte*, void*, uint, int> SaveSet;               // M5 批④：Lemon.Save.Set → World.Saves
    public delegate* unmanaged<byte*, int> SaveGetLen;                         // M5 批④：-1 = 无此键
    public delegate* unmanaged<byte*, void*, uint, int> SaveGet;               // M5 批④：返回拷贝数（-2 = cap 不足）
    public delegate* unmanaged<void> SaveFlush;                                // M5 批④：ScriptIoHooks 落盘
    public delegate* unmanaged<byte*, void> RtUiClear;                         // M5 批④：Lemon.Ui.Clear → RtUi 删单行
    public delegate* unmanaged<byte*, byte*, float, uint, void> RtUiSetEx;     // M5 批④：Ui.Set 着色版（0 = 默认）
    // （UiCards/UiCardPick 两槽已退役——M10 批⑤ ADR-023 D8：RtUiCards 卡片通道全
    // 退役，卡片/对话框呈现归 RmlUi 文档线；中段删槽 = vtable 63→61，两侧同批同步）
    public delegate* unmanaged<byte*, float, float, uint, void> FxPopup;       // M6a 批①：飘字 → World.Fx
    public delegate* unmanaged<ulong, float, uint, float, void> FxBar;         // M6a 批①：世界血条 → World.Fx
    public delegate* unmanaged<float, float, int, int, int, void> SetSeparation;    // 调参下放批：Lemon.Physics.Separation（<0 = 保持；末参 scanBudget）
    public delegate* unmanaged<byte*, int> TableRows;                          // M6a 批②：行数（含列头行）；-1 = 无表/空宿主
    public delegate* unmanaged<byte*, int> TableCols;                          // M6a 批②：列数；-1 = 无表/空宿主
    public delegate* unmanaged<byte*, int, int, byte*, uint, int> TableCell;   // M6a 批②：-1 越界/无表 -2 cap 不足；返回拷贝数
    public delegate* unmanaged<ulong, byte*, long> ClipByName;                 // M6a 批② T3c：集内按名 → clipId；-1 = 失败（T3d 起优先 AnimGraph 绑定集）
    public delegate* unmanaged<ulong, byte*, int> AnimParamSlot;               // T3d 批②：实体所绑 controller 参数名 → 槽位 0..7；-1 = 失败
    public delegate* unmanaged<ulong, byte, byte*, float*, float, byte, byte, ulong> TweenTo; // A 档：建补间 → 句柄（0 = 失败）
    public delegate* unmanaged<ulong, byte, byte*, int> TweenKill;             // A 档：删同实体同字段（field 空 = 该组件全部）；返回移除数
    public delegate* unmanaged<ulong, int> TweenKillEntity;                    // A 档：删该实体全部；返回移除数
    public delegate* unmanaged<ulong, int> TweenAlive;                         // A 档：句柄存活 0/1
    public delegate* unmanaged<float> GetXpCurveK;                             // M6a 批② T4：World.XpCurveK（旧宿主默认 1.25）
    public delegate* unmanaged<float, void> SetXpCurveK;                       // M6a 批② T4：World.SetXpCurveK（ADR-012 D3）
    public delegate* unmanaged<byte*, void*, uint, byte, int> SaveSetEx;       // M6a 批② T5：分档 Set（ch 见 Save.Chan；旧宿主 = null 走单档）
    public delegate* unmanaged<byte*, byte, int> SaveGetLenEx;                 // M6a 批② T5：分档长度；-1 = 无此键
    public delegate* unmanaged<byte*, void*, uint, byte, int> SaveGetEx;       // M6a 批② T5：分档读；返回拷贝数（-2 = cap 不足）
    public delegate* unmanaged<ulong, int, float, float, int, uint> AudioPlay; // M6c 竖切批：clip GUID → 逻辑 voiceId（0 = 失败）
    public delegate* unmanaged<ulong, float, float, float, int, float, float, int, uint> AudioPlayAt; // M6c 批②：空间一次性/循环（D7 提交期快照）
    public delegate* unmanaged<uint, int> AudioStop;                           // 停逻辑声部；0/1
    public delegate* unmanaged<ulong, float, float, int> AudioBgm;             // M6c 批②：BGM 单槽换曲（D4 fadeSec）；1=受理 0=clip 无效
    public delegate* unmanaged<float, void> AudioBgmStop;                      // M6c 批②：停 BGM（D4 淡出；<=0 硬切）
    public delegate* unmanaged<int, float, void> AudioSetGroupVolume;          // 组音量（group 见 Lemon.AudioGroup）
    public delegate* unmanaged<void> AudioStopAll;                             // 全停（场景清场）
    public delegate* unmanaged<float, void> AudioMasterVol;                    // M6c 批②：主音量
    public delegate* unmanaged<float> AudioMasterVolGet;                       // M6c 批②（D6）：主音量读（引擎态直读）
    public delegate* unmanaged<int, void> AudioSetPaused;                      // M6c 批②（D5）：显式暂停（引擎不自动映射 TimeScale）
    public delegate* unmanaged<byte> AudioPausedGet;                          // review 2026-10-02 #71：暂停态读（引擎态直读；表尾追加，旧宿主 = null 判空降级）
    public delegate* unmanaged<byte*, float, float, uint, float, float, float, byte, void> FxPopupEx; // M7c 批①：飘字动效全参（scale/life/driftX/curve）
    public delegate* unmanaged<ulong, float, uint, float, byte*, byte*, uint, float, float, void> FxBarEx;   // M7c 批①：贴图血条（bg/fg guid + 延迟条 + 高度 + 锚点修正）
    // ---- M7c 批⑦（SceneManager 门面；表尾追加同上约定。**首个结构性通道**——
    // LoadScene 改世界状态，回放保障 = 确定性执行 + 哈希流捕获（ADR-017/b6 查②）；
    // 查询通道只读档案面，均不入 StateHash，基准场零调用零漂移 ----
    public delegate* unmanaged<byte*, byte, int> SceneLoadRequest;             // 1=已入队（下一帧装载）；0=失败（寻址红字在先）
    public delegate* unmanaged<uint> SceneCount;                               // isLoaded 档案数
    public delegate* unmanaged<uint, SceneInfoC*, int> SceneInfoAt;            // 1/-1（isLoaded 序）
    public delegate* unmanaged<uint, SceneInfoC*, int> SceneInfoByHandle;      // 1/-1
    public delegate* unmanaged<uint> ActiveSceneHandle;                        // 0 = 无活动档案
    public delegate* unmanaged<uint, int> SetActiveScene;                      // v1：仅当前 active 合法
    public delegate* unmanaged<ulong, int> MarkDontDestroyOnLoad;              // C++ 找根（非根 WARN）+ 根位标记
    // ---- M7c 批⑧（LoadSceneAsync；表尾追加同上约定。结构性通道族——异步装载改
    // 世界状态，回放保障 = 确定性执行 + 哈希流捕获（激活帧 = 记录的确定性事件）；
    // 查询/门通道只读异步机状态面，均不入 StateHash ----
    public delegate* unmanaged<byte*, byte, uint> SceneLoadAsyncRequest;       // opId（1 起；0=失败）
    public delegate* unmanaged<uint, int, int> SceneAsyncSetActivation;        // 1=受理（在途）；0=终态/未知
    public delegate* unmanaged<uint, float*, byte*, int> SceneAsyncQuery;      // 1=命中；progress 0..1（门关封顶 0.9）
    // ---- M8 批⑬（帧事件注册表按名解析；表尾追加同上约定。装载期低频桥——
    // ClipByName 同款药方（ADR-013 先例）：Define/OnFrame 订阅期一次解析后
    // AnimEvents 自缓存（id 永不变更），热路径仍是 AnimFrame 队列 u16 逐位比较。
    // 旧宿主 = null → -1 降级（红字 + 订阅挂空）----
    public delegate* unmanaged<byte*, int> AnimEventIdByName;                  // id 1..65535；-1 = 未注册/无表/空宿主
    // ---- M9 批②（Lemon.Tilemap 查询门面：ADR-021 S4 查询合并批量口）；M12 批③
    // （ADR-027 D9/S4 多层扩展：Info 增 layerCount 出参、GetTile 增 layerId
    // （0 = 数组首层）、新增 LayerId 槽。表尾追加同上约定。只读通道不入 StateHash，
    // 基准场零调用零漂移；旧宿主 = null 判空降级。作用域 = 脚本所在场景）----
    public delegate* unmanaged<int*, int*, int*, int*, int> TilemapInfo;       // 1=至少一层已解析（四参出）；0=无图/全失败/空宿主
    public delegate* unmanaged<int, int, uint, int> TilemapGetTile;            // 瓦片号（tileset 下标）；-1=无图/未解析/未画/越界/无此层
    public delegate* unmanaged<int, int, int> TilemapIsWalkable;               // 1=可走/0=墙·图外；无图/全失败=1（引擎钳制旁路口径）
    public delegate* unmanaged<byte*, int> TilemapLayerId;                     // 稳定 layerId（1 起）；0=无此层/空名/空宿主
    // ---- M14 批②a（ADR-029 D3/D10：地形查询槽，62 → 63。表尾追加同上约定；
    // 只读通道不入 StateHash，旧宿主 = null 判空降级）----
    public delegate* unmanaged<int, int, uint, int> TilemapGetTerrain;         // 地形 id（≥1）；0=未设置/无图/未解析/越界/无地形层；layerId 0 = 首个地形层
    // ---- M14 批②b（ADR-029 D11 / D-②-8：运行时阻挡成批写槽，63 → 64。表尾追加
    // 同上约定；写通道同步落地（写后同帧 IsWalkable 即见新值）；旧宿主 = null 判空降级）----
    public delegate* unmanaged<int*, int, int, int> TilemapSetBlocked;         // 运行时阻挡成批写：cells = 行主序格下标，set 1=置/0=清；返回 walkable 真变格数；空宿主/无图/未合并 = 0；越界下标跳过
}

/// <summary>场景档案快照（与 C++ lemon::scripting::SceneInfoC 逐字节一致；
/// sizeof = 332，两侧同步改）。</summary>
[StructLayout(LayoutKind.Sequential)]
public unsafe struct SceneInfoC
{
    public uint Handle;
    public byte IsLoaded;
    public uint RootCount;
    public fixed byte Name[64];
    public fixed byte Path[256];
}

internal static unsafe class Native
{
    internal static NativeApi Api;

    /// <summary>旧单参注册（lemon_api_register）的冻结表宽 = 引入 register2 时的
    /// 36 槽布局。旧宿主只会调单参导出——按此宽度拷贝恰好不越界；宿主表更宽时
    /// 多出的尾部槽在本侧 = null（判空降级）。表再增长只走 register2，此值不再动。</summary>
    private const uint LegacyFrozenBytes = 288;

    internal static void Register(NativeApi* api) => RegisterSized(api, LegacyFrozenBytes);

    /// <summary>尺寸握手注册（lemon_api_register2）：min(bytes, sizeof) 拷贝 + 尾部
    /// 清零——宿主表短于 SDK 表时未覆盖槽 = null。2026-09-29 复审 4b：原整拷
    /// （Api = *api）在"新 SDK 配旧宿主"方向越界读宿主 .rodata，!=null 守卫反去调
    /// 垃圾指针；这是各槽"旧宿主 = null 判空"注释真正成立的前提。</summary>
    internal static unsafe void RegisterSized(NativeApi* api, uint hostBytes)
    {
        NativeApi tmp = default; // 先清零：未覆盖槽 = null
        uint n = System.Math.Min(hostBytes, (uint)sizeof(NativeApi));
        Buffer.MemoryCopy(api, &tmp, n, n);
        Api = tmp;
    }

    /// <summary>register2 回归自检（script-tests 经 lemon_api_handshake_selftest 消费）：
    /// 以仅含前 3 槽的截短缓冲注册 → 尾部槽必须为 null（判空降级而非野指针），
    /// 随后还原全表。测试串行独占域，Api 换装窗口无并发 tick。</summary>
    internal static unsafe int HandshakeSelfTest()
    {
        // D-②-10 机器钉：C++ NativeApiVtable 同尺寸 static_assert（ScriptHost.h）——
        // 加槽漏改一侧 = 该侧读位错乱，尺寸握手前先挡住（0 = 失败路径）
        if (sizeof(NativeApi) != 64 * IntPtr.Size) return 0;
        NativeApi saved = Api;
        var buf = stackalloc byte[24]; // 仅 isAlive/hasComponent/readComponent 三槽
        Buffer.MemoryCopy(&saved, buf, 24, 24);
        RegisterSized((NativeApi*)buf, 24);
        bool tailNull = Api.WriteComponent == null && Api.SpriteOfGuid == null &&
                        Api.TweenTo == null && Api.SaveGetEx == null;
        Api = saved; // 还原
        return tailNull ? 1 : 0;
    }

    internal static int IsAlive(ulong e) => Api.IsAlive != null ? Api.IsAlive(e) : 0;
    internal static int Has(ulong e, byte compId) => Api.HasComponent != null ? Api.HasComponent(e, compId) : 0;

    internal static bool Read<T>(ulong e, out T comp) where T : unmanaged
    {
        comp = default;
        if (Api.ReadComponent == null) return false;
        T* buf = stackalloc T[1];
        if (Api.ReadComponent(e, ComponentTable.Id<T>(), buf, (uint)sizeof(T)) != sizeof(T))
            return false;
        comp = buf[0];
        return true;
    }

    internal static bool Write<T>(ulong e, in T comp) where T : unmanaged
    {
        if (Api.WriteComponent == null) return false;
        T* buf = stackalloc T[1];
        buf[0] = comp;
        return Api.WriteComponent(e, ComponentTable.Id<T>(), buf, (uint)sizeof(T)) == sizeof(T);
    }

    // ---- M4.4 SDK 增量（宿主未注册新表项时安全降级：零输入/0/句柄 0）----

    internal static (ulong buttons, float ax, float ay) Input()
    {
        if (Api.GetInput == null) return (0, 0, 0);
        ulong b; float ax = 0, ay = 0;
        Api.GetInput(&b, &ax, &ay);
        return (b, ax, ay);
    }

    internal static uint SpriteOfGuid(string guidHex)
    {
        if (Api.SpriteOfGuid == null || guidHex == null) return 0;
        byte* p = stackalloc byte[64];
        int n = System.Math.Min(guidHex.Length, 63);
        for (int i = 0; i < n; i++) p[i] = (byte)guidHex[i];
        p[n] = 0;
        return Api.SpriteOfGuid(p);
    }

    internal static ulong Spawn(uint spriteId, float x, float y)
        => Api.SpawnSprite != null ? Api.SpawnSprite(spriteId, x, y) : 0;

    internal static ulong InstantiatePrefabGuid(string guidHex, float x, float y)
    {
        if (Api.InstantiatePrefab == null || guidHex == null) return 0;
        byte* p = stackalloc byte[64];
        int n = System.Math.Min(guidHex.Length, 63);
        for (int i = 0; i < n; i++) p[i] = (byte)guidHex[i];
        p[n] = 0;
        return Api.InstantiatePrefab(p, x, y);
    }

    // ---- M5 批①（timeScale ↔ Time.Scale；旧宿主未注册时：读 1 / 写丢弃）----

    internal static float TimeScale() => Api.GetTimescale != null ? Api.GetTimescale() : 1f;

    internal static void SetTimeScale(float s)
    {
        if (Api.SetTimescale != null) Api.SetTimescale(s);
    }

    // ---- M5 批①（RT UI ↔ Lemon.Ui.Set；旧宿主未注册时丢弃）----

    internal static unsafe void UiSet(string key, string text, float frac)
    {
        if (Api.RtUiSet == null || key == null || text == null) return;
        byte* k = stackalloc byte[16];
        byte* t = stackalloc byte[48];
        CopyUtf8(key, k, 15);
        CopyUtf8(text, t, 47);
        Api.RtUiSet(k, t, frac);
    }

    // ---- M5 批④（存档 + HUD 完整版；旧宿主未注册时安全降级）----

    internal static unsafe void UiClear(string key)
    {
        if (Api.RtUiClear == null || key == null) return;
        byte* k = stackalloc byte[16];
        CopyUtf8(key, k, 15);
        Api.RtUiClear(k);
    }

    internal static unsafe void UiSetColored(string key, string text, float frac, uint color)
    {
        if (Api.RtUiSetEx == null || key == null || text == null) return;
        byte* k = stackalloc byte[16];
        byte* t = stackalloc byte[48];
        CopyUtf8(key, k, 15);
        CopyUtf8(text, t, 47);
        Api.RtUiSetEx(k, t, frac, color);
    }

    // （UiCards/UiCardPick 包装已退役——M10 批⑤ ADR-023 D8：RtUiCards 卡片通道全
    // 退役，卡片/对话框呈现归 RmlUi 文档线）

    // ---- M6a 批①（世界空间表现通道；旧宿主未注册时安全降级丢弃）----

    internal static unsafe void FxPopup(string text, float x, float y, uint color)
    {
        if (Api.FxPopup == null || text == null) return;
        byte* t = stackalloc byte[16];
        CopyUtf8(text, t, 15); // 与通道 char[16] 同口径（中文约 5 字截断）
        Api.FxPopup(t, x, y, color);
    }

    internal static void FxBar(ulong entity, float frac, uint color, float width)
    {
        if (Api.FxBar != null) Api.FxBar(entity, frac, color, width);
    }

    // ---- M7c 批①（Fx 表现升级；旧宿主未注册时安全降级丢弃）----

    internal static unsafe void FxPopupEx(string text, float x, float y, uint color,
                                          float scale, float life, float driftX, byte curve)
    {
        if (Api.FxPopupEx == null || text == null) return;
        byte* t = stackalloc byte[16];
        CopyUtf8(text, t, 15); // 与通道 char[16] 同口径（中文约 5 字截断）
        Api.FxPopupEx(t, x, y, color, scale, life, driftX, curve);
    }

    internal static unsafe void FxBarEx(ulong entity, float frac, uint color, float width,
                                        string? bgGuid, string? fgGuid, uint lagColor,
                                        float height, float anchorDy)
    {
        if (Api.FxBarEx == null) return;
        byte* bg = stackalloc byte[17];
        byte* fg = stackalloc byte[17];
        GuidPtr(bgGuid, bg);
        GuidPtr(fgGuid, fg);
        Api.FxBarEx(entity, frac, color, width, bg, fg, lagColor, height, anchorDy);
    }

    /// guid hex（16 位）→ NUL 结尾窄串；null/空 = 空串（引擎侧 0 = 白精灵路径）
    private static unsafe void GuidPtr(string? guid, byte* dst)
    {
        dst[0] = 0;
        if (string.IsNullOrEmpty(guid)) return;
        int n = Math.Min(guid.Length, 16);
        for (int i = 0; i < n; ++i) dst[i] = (byte)guid[i];
        dst[n] = 0;
    }

    // ---- 调参下放批（分离力参数场景侧覆盖；旧宿主未注册时安全降级丢弃）----

    internal static void SetSeparationParams(float radius, float strength, int maxNeighbors, int densityCap,
                                             int scanBudget)
    {
        if (Api.SetSeparation != null)
            Api.SetSeparation(radius, strength, maxNeighbors, densityCap, scanBudget);
    }

    /// string → UTF-8 NUL 结尾（M5 批④：中文 HUD/卡片文本；此前逐 char 截字节
    /// 只对 ASCII 正确）。ASCII 快路径零分配；非 ASCII 走 UTF8.GetBytes（低频 UI
    /// 调用可容忍小分配）。截断回退到多字节边界（不切出半个字符）。
    private static unsafe void CopyUtf8(string? s, byte* dst, int maxBytes)
    {
        if (s == null || maxBytes <= 0) { dst[0] = 0; return; }
        bool ascii = true;
        for (int i = 0; i < s.Length; i++)
            if (s[i] >= 0x80) { ascii = false; break; }
        if (ascii) {
            int n = System.Math.Min(s.Length, maxBytes);
            for (int i = 0; i < n; i++) dst[i] = (byte)s[i];
            dst[n] = 0;
            return;
        }
        byte[] b = System.Text.Encoding.UTF8.GetBytes(s);
        int m = System.Math.Min(b.Length, maxBytes);
        if (m < b.Length) { // 仅真截断时回退到多字节边界。批④后修④：原无条件
            // 回退会吃掉 CJK 结尾完整串的最后一字，且停在孤立前导字节——
            // "复活"→"复"；ASCII 结尾串（"磁力 +25%"）不触发故潜伏至今。
            while (m > 0 && (b[m - 1] & 0xC0) == 0x80) m--; // 尾部 10xxxxxx 连续段
            if (m > 0 && (b[m - 1] & 0x80) != 0) m--;       // 孤立前导字节一并去
        }
        for (int i = 0; i < m; i++) dst[i] = b[i];
        dst[m] = 0;
    }

    internal static unsafe int SaveSet(string key, ReadOnlySpan<byte> bytes, byte chan = 0)
    {
        if (key == null) return -1;
        byte* k = stackalloc byte[256];
        CopyUtf8(key, k, 255);
        if (Api.SaveSetEx != null) {
            fixed (byte* p = bytes)
                return Api.SaveSetEx(k, p, (uint)bytes.Length, chan);
        }
        if (Api.SaveSet == null) return -1;
        fixed (byte* p = bytes) // 旧宿主：唯一档（chan 忽略，尽力而为）
            return Api.SaveSet(k, p, (uint)bytes.Length);
    }

    internal static unsafe int SaveGetLen(string key, byte chan = 0)
    {
        if (key == null) return -1;
        byte* k = stackalloc byte[256];
        CopyUtf8(key, k, 255);
        if (Api.SaveGetLenEx != null) return Api.SaveGetLenEx(k, chan);
        return Api.SaveGetLen != null ? Api.SaveGetLen(k) : -1; // 旧宿主：单档
    }

    internal static unsafe byte[]? SaveGet(string key, byte chan = 0)
    {
        int len = SaveGetLen(key, chan);
        if (len < 0) return null;
        var buf = new byte[len];
        if (len == 0) return buf;
        byte* k = stackalloc byte[256];
        CopyUtf8(key, k, 255);
        fixed (byte* p = buf) {
            if (Api.SaveGetEx != null) Api.SaveGetEx(k, p, (uint)len, chan);
            else if (Api.SaveGet != null) Api.SaveGet(k, p, (uint)len); // 旧宿主：单档
        }
        return buf;
    }

    internal static void SaveFlushCall()
    {
        if (Api.SaveFlush != null) Api.SaveFlush();
    }

    // ---- M6a 批②（配置表：Lemon.Table → World.Tables；旧宿主未注册 = -1 降级）----

    internal static unsafe int TableRows(string guidHex)
    {
        if (Api.TableRows == null || guidHex == null) return -1;
        byte* g = stackalloc byte[64];
        CopyUtf8(guidHex, g, 63);
        return Api.TableRows(g);
    }

    internal static unsafe int TableCols(string guidHex)
    {
        if (Api.TableCols == null || guidHex == null) return -1;
        byte* g = stackalloc byte[64];
        CopyUtf8(guidHex, g, 63);
        return Api.TableCols(g);
    }

    /// <summary>取格 UTF-8 串；null = 无表/越界。格上限 128 码点（≤512B），
    /// 640B 栈缓冲恒足够（-2 只可能是非法宿主表，按 null 降级）。</summary>
    internal static unsafe string? TableCell(string guidHex, int row, int col)
    {
        if (Api.TableCell == null || guidHex == null) return null;
        byte* g = stackalloc byte[64];
        CopyUtf8(guidHex, g, 63);
        byte* buf = stackalloc byte[640];
        int n = Api.TableCell(g, row, col, buf, 640);
        return n < 0 ? null : System.Text.Encoding.UTF8.GetString(buf, n);
    }

    // ---- M6a 批② T3c（动画集按名；旧宿主未注册 = -1 降级）----

    internal static unsafe long ClipByName(ulong entity, string name)
    {
        if (Api.ClipByName == null || name == null) return -1;
        byte* p = stackalloc byte[64];
        CopyUtf8(name, p, 63);
        return Api.ClipByName(entity, p);
    }

    // ---- T3d 批②（参数槽解析；旧宿主未注册 = -1 降级）----

    internal static unsafe int AnimParamSlot(ulong entity, string name)
    {
        if (Api.AnimParamSlot == null || name == null) return -1;
        byte* p = stackalloc byte[64];
        CopyUtf8(name, p, 63);
        return Api.AnimParamSlot(entity, p);
    }

    // ---- A 档补间（Lemon.Tween；旧宿主未注册 = 句柄 0 / 移除数 0 降级）----

    internal static unsafe ulong TweenTo(ulong entity, byte compId, string field, float* to4,
                                         float duration, byte ease, byte mode)
    {
        if (Api.TweenTo == null || field == null) return 0;
        byte* f = stackalloc byte[64];
        CopyUtf8(field, f, 63);
        return Api.TweenTo(entity, compId, f, to4, duration, ease, mode);
    }

    internal static unsafe int TweenKill(ulong entity, byte compId, string? field)
    {
        if (Api.TweenKill == null) return 0;
        if (field == null) return Api.TweenKill(entity, compId, null);
        byte* f = stackalloc byte[64];
        CopyUtf8(field, f, 63);
        return Api.TweenKill(entity, compId, f);
    }

    internal static int TweenKillEntity(ulong entity)
        => Api.TweenKillEntity != null ? Api.TweenKillEntity(entity) : 0;

    internal static int TweenAlive(ulong handle)
        => Api.TweenAlive != null ? Api.TweenAlive(handle) : 0;

    // ---- M6a 批② T4（XP 曲线 ↔ Lemon.Balance.XpCurveK；旧宿主未注册时：读 1.25 / 写丢弃）----

    internal static float XpCurveK() => Api.GetXpCurveK != null ? Api.GetXpCurveK() : 1.25f;

    internal static void SetXpCurveK(float k)
    {
        if (Api.SetXpCurveK != null) Api.SetXpCurveK(k);
    }

    // ---- M7c 批⑦（SceneManager；旧宿主未注册时安全降级：请求拒 / 查询回无效）----

    internal static int SceneLoadRequest(string nameOrPath, byte mode)
    {
        if (Api.SceneLoadRequest == null || string.IsNullOrEmpty(nameOrPath)) return 0;
        byte* p = stackalloc byte[300];
        CopyUtf8(nameOrPath, p, 299);
        return Api.SceneLoadRequest(p, mode);
    }

    internal static uint SceneCount() => Api.SceneCount != null ? Api.SceneCount() : 0;

    /// <summary>查询失败/旧宿主 = false（out 参数零初始化）。</summary>
    internal static bool SceneInfoAt(uint index, out SceneInfoC info)
    {
        info = default;
        if (Api.SceneInfoAt == null) return false;
        SceneInfoC tmp = default;
        if (Api.SceneInfoAt(index, &tmp) != 1) return false;
        info = tmp;
        return true;
    }

    internal static bool SceneInfoByHandle(uint handle, out SceneInfoC info)
    {
        info = default;
        if (Api.SceneInfoByHandle == null) return false;
        SceneInfoC tmp = default;
        if (Api.SceneInfoByHandle(handle, &tmp) != 1) return false;
        info = tmp;
        return true;
    }

    internal static uint ActiveSceneHandle() =>
        Api.ActiveSceneHandle != null ? Api.ActiveSceneHandle() : 0;

    internal static int SetActiveScene(uint handle) =>
        Api.SetActiveScene != null ? Api.SetActiveScene(handle) : 0;

    internal static int MarkDontDestroyOnLoad(ulong entity) =>
        Api.MarkDontDestroyOnLoad != null ? Api.MarkDontDestroyOnLoad(entity) : 0;

    // ---- M7c 批⑧（LoadSceneAsync；旧宿主未注册时安全降级：opId 0 / 门设丢弃 / 查询 false）----

    internal static uint SceneLoadAsyncRequest(string nameOrPath, byte mode)
    {
        if (Api.SceneLoadAsyncRequest == null || string.IsNullOrEmpty(nameOrPath)) return 0;
        byte* p = stackalloc byte[300];
        CopyUtf8(nameOrPath, p, 299);
        return Api.SceneLoadAsyncRequest(p, mode);
    }

    internal static bool SceneAsyncSetActivation(uint opId, bool allow)
    {
        if (Api.SceneAsyncSetActivation == null || opId == 0) return false;
        return Api.SceneAsyncSetActivation(opId, allow ? 1 : 0) == 1;
    }

    /// <summary>查询失败/旧宿主 = false（out 参数零初始化）。</summary>
    internal static bool SceneAsyncQuery(uint opId, out float progress, out bool isDone)
    {
        progress = 0f;
        isDone = false;
        if (Api.SceneAsyncQuery == null || opId == 0) return false;
        float p = 0f;
        byte d = 0;
        if (Api.SceneAsyncQuery(opId, &p, &d) != 1) return false;
        progress = p;
        isDone = d != 0;
        return true;
    }

    // ---- M8 批⑬（帧事件注册表按名；旧宿主未注册 = -1 降级）----

    internal static unsafe int AnimEventIdByName(string name)
    {
        if (Api.AnimEventIdByName == null || string.IsNullOrEmpty(name)) return -1;
        byte* p = stackalloc byte[64];
        CopyUtf8(name, p, 63);
        return Api.AnimEventIdByName(p);
    }

    // ---- M9 批②（Lemon.Tilemap；旧宿主未注册 = 判空降级，与 C++ 空宿主口径一致）；
    // M12 批③ 多层（ADR-027 D9）----

    internal static unsafe bool TilemapInfo(out int w, out int h, out int cell,
                                            out int layerCount)
    {
        w = 0;
        h = 0;
        cell = 0;
        layerCount = 0;
        if (Api.TilemapInfo == null) return false;
        int ww = 0, hh = 0, cc = 0, lc = 0;
        if (Api.TilemapInfo(&ww, &hh, &cc, &lc) != 1) return false;
        w = ww;
        h = hh;
        cell = cc;
        layerCount = lc;
        return true;
    }

    internal static int TilemapGetTile(int x, int y, uint layerId)
        => Api.TilemapGetTile != null ? Api.TilemapGetTile(x, y, layerId) : -1;

    internal static int TilemapIsWalkable(int x, int y)
        => Api.TilemapIsWalkable != null ? Api.TilemapIsWalkable(x, y) : 1;

    internal static int TilemapGetTerrain(int x, int y, uint layerId)
        => Api.TilemapGetTerrain != null ? Api.TilemapGetTerrain(x, y, layerId) : 0;

    // M14 批②b（ADR-029 D11）：运行时阻挡成批写；旧宿主 = null → 0（同步落地）
    internal static int TilemapSetBlocked(int* cells, int count, bool set)
        => Api.TilemapSetBlocked != null ? Api.TilemapSetBlocked(cells, count, set ? 1 : 0) : 0;

    internal static unsafe int TilemapLayerId(string name)
    {
        if (Api.TilemapLayerId == null || string.IsNullOrEmpty(name)) return 0;
        byte* p = stackalloc byte[64];
        CopyUtf8(name, p, 63);
        return Api.TilemapLayerId(p);
    }
}
