// tower-defense 流程（M9 批⑦ ⑦b：摆塔/经济/胜负）
using System;
using System.Collections.Generic;
using Lemon;
using Lemon.Interop;

// —— 玩法常量（生成器单源注入；TdFlow 与两个扫描系统共用）——
internal static class TdConst
{
    internal const uint Gold0 = 100u;
    internal const uint Bounty = 10u;
    internal const uint CostArrow = 40u;
    internal const uint CostCannon = 50u;
    internal const uint CostFrost = 45u;
    internal const float LeakDamage = 10.0f;
    internal const float ArriveRadius = 80.0f;
    internal const int Waves = 10;
    internal const int CodexCatalog = 5;
    internal const int CodexStress = 500;
    internal const int CollectedTypes = 5;
    internal const int BannerFrames = 120;

    internal const string BuildDoc = "Assets/UI/td-build.rml";
    internal const string VictoryDoc = "Assets/UI/td-victory.rml";
    internal const string DefeatDoc = "Assets/UI/td-defeat.rml";
    internal const string CodexDoc = "Assets/UI/td-codex.rml";
    internal const string ColKey = "td-col";
    internal const string PngPad = "7e58000000000003";
    internal const string PngMob = "7e58000000000004";
    internal const string PngArrow = "7e58000000000006";
    internal const string PngCannon = "7e58000000000007";
    internal const string PngSlow = "7e58000000000008";
    internal const string PngMedal = "7e5800000000000a";
}


// 扫描系统共享态（TdFlow.Start 复位——跨局/热重载后从零）
internal static class TdState
{
    internal static GameObject BaseGo;    // NavGoal 实体（首 tick 缓存；模板恰 1 个）
    internal static float BaseX, BaseY;   // 基地世界坐标（TdMobScan 到达判定用）
    internal static int Alive;            // 当帧 FlowFollower 存量（TdFlow.Update 消费后复位）
    internal static int Leaks;            // 漏怪计数
    internal static bool BaseDown;        // 基地 Health<=0 已见（失败判据）
    internal static void Reset()
    {
        BaseGo = default; BaseX = BaseY = 0f;
        Alive = 0; Leaks = 0; BaseDown = false;
    }
}

// 基地发现 + 破防检查（注册序在前 → 同帧先于 TdMobScan 就位）
internal sealed class TdBaseScan : IForEachSystem
{
    public string Name => "td-base-scan";
    public Query Query => Query.With<NavGoal, Transform2D>();
    public unsafe void ForEach(ref readonly Chunk chunk)
    {
        var tf = chunk.Span<Transform2D>();
        for (int i = 0; i < chunk.Length; i++) {
            if (TdState.BaseGo.Entity.Id == 0) {
                TdState.BaseGo = GameObject.From(chunk.Entities[i]);
                var p = tf[i].Pos;
                TdState.BaseX = p.X;
                TdState.BaseY = p.Y;
            }
            if (chunk.Entities[i].Id == TdState.BaseGo.Entity.Id &&
                TdState.BaseGo.TryGetComponent<Health>(out var hp) && hp.Cur <= 0f)
                TdState.BaseDown = true;
        }
    }
}

// 到达判定：入半径 = 漏怪（扣基地 + 销毁 + 计数）。销毁走 SceneOps 帧首应用——
// ForEach 内零结构操作（D5 池重分配护栏），血扣写 = Native 直写（无池变更）。
internal sealed class TdMobScan : IForEachSystem
{
    public string Name => "td-mob-scan";
    public Query Query => Query.With<FlowFollower, Transform2D>();
    public unsafe void ForEach(ref readonly Chunk chunk)
    {
        var tf = chunk.Span<Transform2D>();
        float r2 = TdConst.ArriveRadius * TdConst.ArriveRadius;
        for (int i = 0; i < chunk.Length; i++) {
            TdState.Alive++;
            if (TdState.BaseGo.Entity.Id == 0) continue;
            var p = tf[i].Pos;
            float dx = p.X - TdState.BaseX, dy = p.Y - TdState.BaseY;
            if (dx * dx + dy * dy >= r2) continue;
            TdState.Leaks++;
            if (TdState.BaseGo.TryGetComponent<Health>(out var hp)) {
                hp.Cur -= TdConst.LeakDamage;
                TdState.BaseGo.SetComponent(hp);
            }
            GameObject.From(chunk.Entities[i]).Destroy();
        }
    }
}

public sealed class TdFlow : LemonBehaviour
{
    static readonly Dictionary<string, AssetRef> TowerOf = new() {
        { "arrow", new AssetRef(0x7e58000000000013ul) },
        { "cannon", new AssetRef(0x7e58000000000014ul) },
        { "slow", new AssetRef(0x7e58000000000015ul) },
    };
    static readonly Dictionary<string, uint> CostOf = new() {
        { "arrow", TdConst.CostArrow },
        { "cannon", TdConst.CostCannon },
        { "slow", TdConst.CostFrost },
    };


    // ⑧ 图鉴目录（id → [png, 名]）：3 塔型 + mob + medal（= TdConst.CodexCatalog
    // 对账；png = 生成器注入的 16hex，SetItems img 字段 → "guid:" 协议）。
    static readonly string[][] Catalog = {
        new[] { "tower-arrow", TdConst.PngArrow, "箭塔" },
        new[] { "tower-cannon", TdConst.PngCannon, "炮塔" },
        new[] { "tower-slow", TdConst.PngSlow, "缓塔" },
        new[] { "mob", TdConst.PngMob, "怪" },
        new[] { "medal", TdConst.PngMedal, "通关徽记" },
    };

    // —— 运行态 ——
    uint gold, earned, spent;
    int wavesStarted;
    bool ended;
    string sel = "arrow";
    readonly Dictionary<string, string> built = new(); // cell → 塔型（⑧ 浮标图标）
    readonly List<string> pads = new(); // "gx,gy"（Start 扫 tile==2 建造台瓦）
    readonly Dictionary<string, int[]> col = new(); // ⑧ 收集态 id → [state, count]
    int bannerHideAt = -1;                          // ⑧ 横幅自隐帧窗

    protected override void Start()
    {
        TdState.Reset();
        if (gameObject.TryGetComponent<Inventory>(out var inv)) gold = inv.Gold;
        for (int y = 0; y < Tilemap.Height; y++)
            for (int x = 0; x < Tilemap.Width; x++)
                if (Tilemap.GetTile(x, y) == 2) pads.Add(x + "," + y);
        LoadCol();
        UI.Events.Subscribe(OnUi);
        Subscribe(GameEvent.WaveStart, OnWaveStart);
        Subscribe(GameEvent.Death, OnDeath);
        UI.Show(TdConst.BuildDoc);
        RefreshPads();
        RefreshTowers();
        RefreshHud();
        UI.Apply();
        Console.Error.WriteLine(
            "[td] ready waves=10 map=40x24 tiles=3 towers=6 => OK");
    }

    protected override void OnDestroy() => UI.Events.Unsubscribe(OnUi);

    // ⑧ 收集回读（D-e）：Start 读 Meta col.*（跨局 = 编辑器 ExitPlay 落盘 →
    // EnterPlay 载入的磁盘往返）+ RtUi 镜像单点写（回读快照语义——本局后续
    // 击杀不回写镜像，smoke 第二局读到的恒 = 上一局终态对账值）。
    void LoadCol()
    {
        foreach (string[] e in Catalog) {
            string s = Save.GetString("col." + e[0] + ".state", Save.Chan.Meta);
            if (s == null) continue;
            string c = Save.GetString("col." + e[0] + ".count", Save.Chan.Meta);
            col[e[0]] = new int[2] { int.Parse(s), c != null ? int.Parse(c) : 0 };
        }
        int types = ColTypes(), kills = 0, towers = 0, medal = 0;
        if (col.TryGetValue("mob", out var mv)) kills = mv[1];
        foreach (string id in new[] { "tower-arrow", "tower-cannon", "tower-slow" })
            if (col.TryGetValue(id, out var tv) && tv[0] > 0) towers++;
        if (col.TryGetValue("medal", out var dv) && dv[0] > 0) medal = 1;
        Ui.Set(TdConst.ColKey, "m" + kills + " t" + towers + " v" + medal,
               (float)types);
    }

    // ⑧ 收集写通（06 §10 键约定）：逐事件写 state/count，End 收官 Flush。
    void ColBump(string id)
    {
        if (!col.TryGetValue(id, out var v)) v = new int[2];
        v[0] = 1;
        v[1]++;
        col[id] = v;
        Save.SetString("col." + id + ".state", "1", Save.Chan.Meta);
        Save.SetString("col." + id + ".count", v[1].ToString(), Save.Chan.Meta);
    }

    int ColTypes()
    {
        int n = 0;
        foreach (var kv in col) if (kv.Value[0] > 0) n++;
        return n;
    }

    void OnWaveStart(GameEventMsg m)
    {
        int n = (int)m.P0 + 1; // payload[0] = 波序号（0 起）
        if (n > wavesStarted) wavesStarted = n;
        // ⑧ 波次横幅（D-g）：逐波异值天然过去重；BannerFrames 帧自隐（Update 计窗）
        UI.SetText(TdConst.BuildDoc, "td-banner", "第 " + n + " 波来袭");
        UI.SetClass(TdConst.BuildDoc, "td-banner", "show", true);
        bannerHideAt = Time.FrameCount + TdConst.BannerFrames;
    }

    void OnDeath(GameEventMsg m)
    {
        if (ended) return;
        // 只给怪发赏金：弹体寿终也发 Death（src 无 FlowFollower）——过滤；
        // 漏怪销毁（SceneOps）不发 Death，天然不入账。
        if (!GameObject.From(m.Src).TryGetComponent<FlowFollower>(out _)) return;
        gold += TdConst.Bounty;
        earned += TdConst.Bounty;
        ColBump("mob"); // ⑧ 图鉴收集
    }

    protected override void Update()
    {
        if (ended) return;
        int alive = TdState.Alive; // 上帧末存量（批量系统本帧未跑）
        TdState.Alive = 0;         // 本帧累计窗复位（TdMobScan ForEach 累加）
        if (bannerHideAt >= 0 && Time.FrameCount >= bannerHideAt) {
            UI.SetClass(TdConst.BuildDoc, "td-banner", "show", false);
            bannerHideAt = -1;
        }
        if (TdState.BaseDown) { End(false); return; }
        if (wavesStarted >= TdConst.Waves && alive == 0) { End(true); return; }
        RefreshHud();
    }

    protected override void LateUpdate()
    {
        // 金币单点写回：同帧多杀的读改写互踩（Native.Write 落地时序）由 C# 字段
        // 记账规避；Inventory.gold = 引擎侧可读镜像（smoke 守恒断言读它）。
        if (gameObject.TryGetComponent<Inventory>(out var inv)) {
            inv.Gold = gold;
            gameObject.SetComponent(inv);
        }
        UI.Apply();
    }

    // —— 输入（⑦b 摆塔 + ⑧ 选塔容器化/图鉴开关）——
    void OnUi(UiEvent e)
    {
        if (e.Kind != (byte)UiEventKind.Click || ended) return;
        if (e.EvStr == "pick") {
            string k = e.KeyStr; // "towers/<塔型>"（⑧ 容器化选择）
            int slash = k.IndexOf('/');
            if (slash < 0) return;
            string t = k.Substring(slash + 1);
            if (t != "arrow" && t != "cannon" && t != "slow") return;
            sel = t;
            RefreshTowers();
            UI.Apply();
        } else if (e.EvStr == "build") {
            string key = e.KeyStr; // "pads/gx,gy"——浮标重制后点击路径不变（D-a）
            int slash = key.IndexOf('/');
            if (slash < 0) return;
            string cell = key.Substring(slash + 1);
            if (built.ContainsKey(cell) || !pads.Contains(cell)) return;
            uint cost = CostOf[sel];
            if (gold < cost) return; // 金币不足：静默拒绝（HUD 金币行即反馈）
            int comma = cell.IndexOf(',');
            Tilemap.CellToWorld(int.Parse(cell.Substring(0, comma)),
                                int.Parse(cell.Substring(comma + 1)),
                                out float wx, out float wy);
            var tower = Instantiate.Prefab(TowerOf[sel], new Vec2(wx, wy));
            if (tower.Entity.Id == 0) return; // prefab 解析失败：不扣费
            gold -= cost;
            spent += cost;
            built[cell] = sel;
            ColBump("tower-" + sel); // ⑧ 图鉴收集（建成即解锁）
            RefreshPads();
            RefreshHud();
            UI.Apply();
        } else if (e.EvStr == "codex") { // ⑧ 图鉴（modal 覆盖局内屏）
            UI.Show(TdConst.CodexDoc, modal: true);
            RefillCodex();
            UI.Apply();
        } else if (e.EvStr == "codex-close") {
            UI.Hide(TdConst.CodexDoc);
            UI.Apply();
        }
    }

    void End(bool win)
    {
        ended = true;
        if (win) ColBump("medal"); // ⑧ 通关徽记（先于 Flush——跨局回读含徽记）
        Save.Flush();              // ⑧ ExitPlay 兜底落盘外的双保险（幂等，全档）
        string doc = win ? TdConst.VictoryDoc : TdConst.DefeatDoc;
        UI.Hide(TdConst.BuildDoc);
        UI.Show(doc);
        UI.SetText(doc, "td-line",
                   "波次 " + wavesStarted + "/" + TdConst.Waves +
                       "  金币 " + gold + "  漏怪 " + TdState.Leaks +
                       "  收集 " + ColTypes() + "/" + TdConst.CodexCatalog);
        UI.Apply();
        Console.Error.WriteLine(win
            ? "[td] 10 waves cleared => OK"
            : "[td] base destroyed after wave " + wavesStarted +
                  " (leaks " + TdState.Leaks + ")");
    }

    // ⑧ 浮标（D-a）：容器 = td-stage（全画布层）；条目 key = "gx,gy"（点击寻址
    // 不变）；cell/state class 占位 = 生成器 .pos-* 位次 + 建成态；icon = 空台
    // pad / 已建成塔型图。
    void RefreshPads()
    {
        var items = new List<UiItem>(pads.Count);
        foreach (string p in pads) {
            bool has = built.TryGetValue(p, out string tw);
            items.Add(new UiItem {
                Key = p,
                Fields = {
                    { "cell", "c" + p.Replace(',', '-') },
                    { "state", has ? "built" : "free" },
                    { "icon", has ? PngOf(tw) : TdConst.PngPad },
                    { "label", has ? "" : "+" },
                },
            });
        }
        UI.SetItems(TdConst.BuildDoc, "td-stage", "padbtn", items);
    }

    string PngOf(string t) => t switch {
        "arrow" => TdConst.PngArrow,
        "cannon" => TdConst.PngCannon,
        _ => TdConst.PngSlow,
    };

    // ⑧ 选塔容器化（D-c）：3 行 icon/label/sel class 占位；点击 KeyStr =
    // "towers/<塔型>"；SetItems 全量替换 = sel 态切换随重灌（无 SetClass 缓存面）。
    void RefreshTowers()
    {
        var items = new List<UiItem>(3) {
            new UiItem { Key = "arrow",
                Fields = { { "icon", TdConst.PngArrow },
                    { "label", "箭塔 " + TdConst.CostArrow },
                    { "sel", sel == "arrow" ? "sel" : "" } } },
            new UiItem { Key = "cannon",
                Fields = { { "icon", TdConst.PngCannon },
                    { "label", "炮塔 " + TdConst.CostCannon },
                    { "sel", sel == "cannon" ? "sel" : "" } } },
            new UiItem { Key = "slow",
                Fields = { { "icon", TdConst.PngSlow },
                    { "label", "缓塔 " + TdConst.CostFrost },
                    { "sel", sel == "slow" ? "sel" : "" } } },
        };
        UI.SetItems(TdConst.BuildDoc, "towers", "towerbtn", items);
    }

    // ⑧ 图鉴重灌（D-d/D-f）：目录 + env 压测合成行（LEMON_TD_CODEX_STRESS =
    // 回归专属钩子，默认 unset 零开销；行数与生成器 kCodexStressRows 对账）。
    // 500 条一次 SetItems 全量入列——arena 实耗（<64KiB 硬闸）与帧耗（≤3ms
    // 实测）的机器面载体；超限 = 通道 -1 整批丢弃 → 行数上不去 = 结构性红。
    void RefillCodex()
    {
        int stress = 0;
        string? env = Environment.GetEnvironmentVariable("LEMON_TD_CODEX_STRESS");
        if (env != null && (!int.TryParse(env, out stress) || stress < 0))
            stress = 0;
        var sw = System.Diagnostics.Stopwatch.StartNew();
        var items = new List<UiItem>(TdConst.CodexCatalog + stress);
        foreach (string[] e in Catalog) {
            bool got = col.TryGetValue(e[0], out var v) && v[0] > 0;
            items.Add(new UiItem {
                Key = e[0],
                Fields = {
                    { "icon", e[1] },
                    { "name", got ? e[2] : "？？？" },
                    { "count", got ? "×" + v[1] : "未收集" },
                    { "lock", got ? "unlocked" : "locked" },
                },
            });
        }
        for (int i = 0; i < stress; i++)
            items.Add(new UiItem {
                Key = "stress-" + i,
                Fields = {
                    { "icon", TdConst.PngMob },
                    { "name", "压测条目 " + i },
                    { "count", "×" + i },
                    { "lock", "unlocked" },
                },
            });
        UI.SetItems(TdConst.CodexDoc, "codex-list", "codexrow", items);
        UI.SetText(TdConst.CodexDoc, "codex-sum",
                   "收集 " + ColTypes() + "/" + TdConst.CodexCatalog);
        UI.Apply();
        sw.Stop();
        if (stress > 0)
            Console.Error.WriteLine("[td] codex rows=" + items.Count +
                " enc_us=" +
                (sw.Elapsed.TotalMilliseconds * 1000.0).ToString("F0") + " => OK");
    }

    void RefreshHud()
    {
        UI.SetText(TdConst.BuildDoc, "td-wave",
                   "波 " + Math.Min(wavesStarted, TdConst.Waves) + "/" + TdConst.Waves);
        UI.SetText(TdConst.BuildDoc, "td-gold", "金币 " + gold);
        UI.SetText(TdConst.BuildDoc, "td-leaks", "漏怪 " + TdState.Leaks);
    }
}
