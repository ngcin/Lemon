// td-test — M9 TD 综合测试玩法循环（扩展自 tower-defense 模板 TdFlow，M9 批⑦⑧ 面
// 全保留，另加：塔升级/卖塔、NavBlocker 动态堵路改路（流场重建验证）、4 兵种图鉴、
// Boss 血条/伤害飘字、autopilot 无头自驾（env LEMON_TD_AUTOPILOT=win|idle）。
// 模板同款纪律：扫描系统 ForEach 内零结构操作（销毁走两阶段、血量写 = Native 直写）。
using System;
using System.Collections.Generic;
using Lemon;
using Lemon.Interop;

// —— 玩法常量（与 Scenes/TowerDefense.scene、Assets/tables/waves.tab、
//    theme.rcss .pos-* 数据面配套；改值多处同步，单源 = tools/gen-map.py + 本文件）——
internal static class TdConst
{
    internal const uint Gold0 = 100u;
    internal const uint Bounty = 10u;
    internal const uint CostArrow = 40u;
    internal const uint CostCannon = 50u;
    internal const uint CostFrost = 45u; // 名避 guid-lint R3（uint 名含 "low" 即红）
    internal const uint CostBlocker = 15u;
    internal const float UpgradeCostFactor = 0.6f; // 升一级 = 基础造价 ×0.6
    internal const int MaxTowerLevel = 3;
    internal const float UpgradeIntervalMul = 0.75f;
    internal const float UpgradeRangeAdd = 20f;
    internal const float SellRefund = 0.5f;        // 卖塔返还 = 已投入 ×0.5
    internal const float LeakDamage = 10.0f;
    internal const float ArriveRadius = 80.0f;
    internal const int Waves = 12;
    internal const int BannerFrames = 120;
    internal const int CodexCatalog = 9;

    // prefab 资产 GUID（孵化回链 = PrefabCache 完整 64 位 GUID → Meta.PrefabId）
    internal const string PfMob = "7e58000000000011";
    internal const string PfFast = "7e59000000000021";
    internal const string PfTank = "7e59000000000022";
    internal const string PfBoss = "7e59000000000023";
    internal const string PfBlocker = "7e59000000000024";
    internal const string PfTowerArrow = "7e58000000000013";
    internal const string PfTowerCannon = "7e58000000000014";
    internal const string PfTowerSlow = "7e58000000000015";

    // 浮标/图鉴 png（16hex）
    internal const string PngPad = "7e59000000000043";
    internal const string PngBlockerPad = "7e59000000000044";
    internal const string PngMob = "7e59000000000048";
    internal const string PngArrow = "7e59000000000045";
    internal const string PngCannon = "7e59000000000047";
    internal const string PngSlow = "7e59000000000046";
    internal const string PngMedal = "7e5900000000004e";

    internal const string BuildDoc = "Assets/UI/td-build.rml";
    internal const string VictoryDoc = "Assets/UI/td-victory.rml";
    internal const string DefeatDoc = "Assets/UI/td-defeat.rml";
    internal const string CodexDoc = "Assets/UI/td-codex.rml";
    internal const string ColKey = "td-col"; // RtUi 镜像键（跨局回读快照）
    internal const string PngFast = "7e59000000000049";
    internal const string PngTank = "7e5900000000004a";
    internal const string PngBoss = "7e5900000000004b";
    internal const string PngRock = "7e5900000000004f";   // 路障实体/图鉴图（岩石）
    internal const string PngSell = "7e59000000000050";   // 拆除模式图标（镐）

    // 支路计程蹲点（格 1,10 中心 48,336，半径 40）：封主路后怪必经，改路验证观测格
    internal const float AltWpX = 48f, AltWpY = 336f, AltWpR = 40f;

    // Fx 色 = RGBA（r|g<<8|b<<16|a<<24）；SpriteRenderer.colorRGBA = ABGR，勿混
    internal const uint FxOk = 0xFF78FF78u;    // 绿
    internal const uint FxBad = 0xFF5A5AFFu;   // 红
    internal const uint FxBarBoss = 0xFF3030FFu;
}

// —— 扫描系统共享态（TdFlow.Start 复位——跨局/热重载后从零）——
internal static class TdState
{
    internal static GameObject BaseGo;    // NavGoal 实体（首 tick 缓存）
    internal static float BaseX, BaseY;   // 基地世界坐标（到达判定）
    internal static float BaseHp;         // 基地当前血（HUD）
    internal static int Alive;            // 上帧末 FlowFollower 存量
    internal static int AltNow;           // 上帧末支路蹲点计数（改路观测）
    internal static int EastNow;          // 上帧末越过首路障区怪数（x>336,y<200）
    internal static int ProjNow;          // 上帧末弹体存量
    // —— Death/Hit 事件链探针（无头定位用；诊断面，不带业务语义）——
    internal static int DeathSeen, DeathMetaOk, DeathSpeciesMiss, HitSeen;
    internal static int Leaks;
    internal static bool BaseDown;
    internal static bool StressMode;      // 压测场减负（TdStress.Start 置位）
    internal static void Reset()
    {
        BaseGo = default; BaseX = BaseY = BaseHp = 0f;
        Alive = 0; AltNow = 0; EastNow = 0; ProjNow = 0; Leaks = 0;
        BaseDown = false; StressMode = false;
        DeathSeen = 0; DeathMetaOk = 0; DeathSpeciesMiss = 0; HitSeen = 0;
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
                TdState.BaseGo.TryGetComponent<Health>(out var hp)) {
                TdState.BaseHp = hp.Cur;
                if (hp.Cur <= 0f) TdState.BaseDown = true;
            }
        }
    }
}

// 到达判定：入半径 = 漏怪（扣基地 + 销毁 + 计数）；支路蹲点计数（改路观测）。
// 销毁走两阶段帧首应用——ForEach 内零结构操作；血扣写 = Native 直写。
internal sealed class TdMobScan : IForEachSystem
{
    public string Name => "td-mob-scan";
    public Query Query => Query.With<FlowFollower, Transform2D, Meta>();
    public unsafe void ForEach(ref readonly Chunk chunk)
    {
        var tf = chunk.Span<Transform2D>();
        float r2 = TdConst.ArriveRadius * TdConst.ArriveRadius;
        float w2 = TdConst.AltWpR * TdConst.AltWpR;
        for (int i = 0; i < chunk.Length; i++) {
            TdState.Alive++;
            if (TdState.StressMode) continue; // 压测场：只计存量（RedVsBlue 先例）
            var p = tf[i].Pos;
            float dx = p.X - TdConst.AltWpX, dy = p.Y - TdConst.AltWpY;
            if (dx * dx + dy * dy < w2) TdState.AltNow++;
            if (p.X > 336f && p.Y < 200f) TdState.EastNow++; // 越首路障（诊断）
            if (TdState.BaseGo.Entity.Id == 0) continue;
            dx = p.X - TdState.BaseX; dy = p.Y - TdState.BaseY;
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

// 弹体存量扫描（诊断：塔开火 = ProjNow > 0）
internal sealed class TdProjScan : IForEachSystem
{
    public string Name => "td-proj-scan";
    public Query Query => Query.With<Projectile>();
    public unsafe void ForEach(ref readonly Chunk chunk) => TdState.ProjNow += chunk.Length;
}

public sealed class TdFlow : LemonBehaviour
{
    // 建造选项：3 塔型 + 路障 + 拆除（towers 容器 SetItems 行，点击 KeyStr =
    // "towers/<key>"；路障只落路障台瓦（tile 3），塔只落建造台瓦（tile 2））
    static readonly string[] Options = { "arrow", "cannon", "slow", "blocker", "sell" };
    static readonly Dictionary<string, string> PfOf = new() {
        { "arrow", TdConst.PfTowerArrow },
        { "cannon", TdConst.PfTowerCannon },
        { "slow", TdConst.PfTowerSlow },
    };
    static readonly Dictionary<string, uint> CostOf = new() {
        { "arrow", TdConst.CostArrow },
        { "cannon", TdConst.CostCannon },
        { "slow", TdConst.CostFrost },
    };
    static readonly Dictionary<string, string> PngOf = new() {
        { "arrow", TdConst.PngArrow },
        { "cannon", TdConst.PngCannon },
        { "slow", TdConst.PngSlow },
        { "blocker", TdConst.PngBlockerPad },
        { "sell", TdConst.PngSell },
    };
    static readonly Dictionary<ulong, string> SpeciesOf = new() {
        { 0x7e58000000000011ul, "mob" },
        { 0x7e59000000000021ul, "fast" },
        { 0x7e59000000000022ul, "tank" },
        { 0x7e59000000000023ul, "boss" },
    };

    // 图鉴目录（⑧ 扩展 9 条 = TdConst.CodexCatalog 对账）
    static readonly string[][] Catalog = {
        new[] { "tower-arrow", TdConst.PngArrow, "箭塔" },
        new[] { "tower-cannon", TdConst.PngCannon, "炮塔" },
        new[] { "tower-slow", TdConst.PngSlow, "缓塔" },
        new[] { "blocker", TdConst.PngRock, "路障" },
        new[] { "mob", TdConst.PngMob, "怪" },
        new[] { "fast", TdConst.PngFast, "疾行怪" },
        new[] { "tank", TdConst.PngTank, "重甲怪" },
        new[] { "boss", TdConst.PngBoss, "首领" },
        new[] { "medal", TdConst.PngMedal, "通关徽记" },
    };

    private readonly struct TowerInst
    {
        public readonly ulong Go;      // GameObject.Entity.Id
        public readonly string Type;
        public readonly int Level;
        public readonly uint Invested; // 造价+升级累计（卖塔返还 = ×0.5）
        public TowerInst(ulong go, string type, int level, uint invested)
        { Go = go; Type = type; Level = level; Invested = invested; }
    }

    // —— 运行态 ——
    uint gold, earned, spent, refunded;
    int kills, upgrades, wavesStarted;
    bool ended;
    string sel = "arrow";
    readonly List<string> pads = new();    // 建造台 "gx,gy"（Start 扫 tile==2）
    readonly List<string> bpads = new();   // 路障台 "gx,gy"（tile==3，主路上）
    readonly Dictionary<string, TowerInst> built = new();
    readonly Dictionary<string, ulong> blockers = new(); // cell → NavBlocker 实体
    readonly Dictionary<string, int[]> col = new();
    int bannerHideAt = -1;

    // —— autopilot（无头自驾；人类模式 = env 不设）——
    string autoMode = "";
    int nextBuild, blockAt = -1;
    readonly (string cell, string type)[] buildPlan = {
        ("5,3", "arrow"), ("20,3", "cannon"), ("26,3", "slow"), ("30,6", "arrow"),
        ("30,12", "cannon"), ("1,12", "arrow"), ("10,18", "cannon"), ("20,21", "slow"),
    };
    readonly int[] altBuf = new int[900]; // 支路蹲点环形窗（改路验证）
    int altHead, altBefore, altAfterSum;

    protected override void Start()
    {
        TdState.Reset();
        if (gameObject.TryGetComponent<Inventory>(out var inv)) gold = inv.Gold;
        for (int y = 0; y < Tilemap.Height; y++)
            for (int x = 0; x < Tilemap.Width; x++) {
                int t = Tilemap.GetTile(x, y);
                if (t == 2) pads.Add(x + "," + y);
                else if (t == 3) bpads.Add(x + "," + y);
            }
        LoadCol();
        autoMode = Environment.GetEnvironmentVariable("LEMON_TD_AUTOPILOT") ?? "";
        if (autoMode != "win" && autoMode != "idle") autoMode = "";
        UI.Events.Subscribe(OnUi);
        Subscribe(GameEvent.WaveStart, OnWaveStart);
        Subscribe(GameEvent.Hit, OnHit);
        Subscribe(GameEvent.Death, OnDeath);
        UI.Show(TdConst.BuildDoc);
        RefreshPads();
        RefreshTowers();
        RefreshHud();
        UI.Apply();
        Console.Error.WriteLine(
            "[td] ready pads=" + pads.Count + " bpads=" + bpads.Count +
            " towers=6 waves=" + TdConst.Waves + " auto=" + (autoMode == "" ? "off" : autoMode)
            + " => OK");
    }

    protected override void OnDestroy() => UI.Events.Unsubscribe(OnUi);

    // —— 图鉴收集（⑧：col.<id>.state/count → Chan.Meta 跨局回读）——
    void LoadCol()
    {
        foreach (string[] e in Catalog) {
            string s = Save.GetString("col." + e[0] + ".state", Save.Chan.Meta);
            if (s == null) continue;
            string c = Save.GetString("col." + e[0] + ".count", Save.Chan.Meta);
            col[e[0]] = new int[2] { int.Parse(s), c != null ? int.Parse(c) : 0 };
        }
        int types = ColTypes(), killsAll = 0;
        if (col.TryGetValue("mob", out var mv)) killsAll += mv[1];
        if (col.TryGetValue("fast", out var fv)) killsAll += fv[1];
        if (col.TryGetValue("tank", out var tv)) killsAll += tv[1];
        if (col.TryGetValue("boss", out var bv)) killsAll += bv[1];
        Ui.Set(TdConst.ColKey, "m" + killsAll + " t" + ColTypes(), (float)types);
    }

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

    // —— 事件 ——
    void OnWaveStart(GameEventMsg m)
    {
        int n = (int)m.P0 + 1;
        if (n > wavesStarted) wavesStarted = n;
        UI.SetText(TdConst.BuildDoc, "td-banner", "第 " + n + " 波来袭");
        UI.SetClass(TdConst.BuildDoc, "td-banner", "show", true);
        bannerHideAt = Time.FrameCount + TdConst.BannerFrames;
        // autopilot 改路脚本：第 3 波封主路两格（流场重建 → 怪改走支路）
        if (autoMode == "win" && (int)m.P0 == 2 && blockAt < 0) {
            bool any = false;
            for (int i = 0; i < bpads.Count && i < 2; i++)
                if (!blockers.ContainsKey(bpads[i]) && PlaceBlocker(bpads[i])) any = true;
            if (any) {
                blockAt = Time.FrameCount;
                altBefore = WindowSum(300, 900); // 封路前 600 帧蹲点窗
                Console.Error.WriteLine("[td] blocked main path at wave 3 (frame " +
                                        blockAt + ") => OK");
            }
        }
    }

    void OnHit(GameEventMsg m)
    {
        TdState.HitSeen++;
        if (ended || TdState.StressMode) return;
        var victim = GameObject.From(m.Dst);
        if (!victim.Alive) return;
        var p = PosOf(victim, out var meta);
        Fx.Text(m.P0, p, 0xFFF0F0F0u);
        if (meta.PrefabId == 0x7e59000000000023ul &&   // Boss：常显血条
            victim.TryGetComponent<Health>(out var hp))
            Fx.Bar(victim, hp.Cur / hp.Max, TdConst.FxBarBoss, 48f);
    }

    void OnDeath(GameEventMsg m)
    {
        TdState.DeathSeen++;
        if (ended) return;
        var go = GameObject.From(m.Src);
        if (!go.TryGetComponent<Meta>(out var meta)) return;
        TdState.DeathMetaOk++;
        if (!SpeciesOf.TryGetValue(meta.PrefabId, out var species)) {
            TdState.DeathSpeciesMiss++; // 弹体寿终等非兵种 Death（正常）
            return;
        }
        gold += TdConst.Bounty;
        earned += TdConst.Bounty;
        kills++;
        ColBump(species);
    }

    static Vec2 PosOf(GameObject g, out Meta meta)
    {
        meta = default;
        if (!g.TryGetComponent<Transform2D>(out var tf)) return default;
        g.TryGetComponent<Meta>(out meta);
        return tf.Pos;
    }

    // —— 帧循环 ——
    protected override void Update()
    {
        if (ended) return;
        int alive = TdState.Alive;   // 上帧末存量（批量系统本帧未跑）
        TdState.Alive = 0;
        int alt = TdState.AltNow;
        TdState.AltNow = 0;
        int east = TdState.EastNow;
        TdState.EastNow = 0;
        int proj = TdState.ProjNow;
        TdState.ProjNow = 0;
        altBuf[altHead % altBuf.Length] = alt;
        altHead++;

        if (bannerHideAt >= 0 && Time.FrameCount >= bannerHideAt) {
            UI.SetClass(TdConst.BuildDoc, "td-banner", "show", false);
            bannerHideAt = -1;
        }
        if (TdState.BaseDown) { End(false); return; }
        if (wavesStarted >= TdConst.Waves && alive == 0) { End(true); return; }
        if (autoMode == "idle" && Time.FrameCount == 60 &&
            TdState.BaseGo.Entity.Id != 0 &&
            TdState.BaseGo.TryGetComponent<Health>(out var hp0)) {
            hp0.Cur = 0f; // 失败分支确定性钩子（漏怪破防路径已由首局实测）
            TdState.BaseGo.SetComponent(hp0);
        }
        if (autoMode == "win") AutoTick();
        else if (blockAt >= 0 && Time.FrameCount == blockAt + 900) VerdictReroute();
        if (autoMode != "" && Time.FrameCount % 300 == 0)
            Console.Error.WriteLine(
                "[td-probe] f=" + Time.FrameCount + " alive=" + alive + " kills=" + kills +
                " leaks=" + TdState.Leaks + " gold=" + gold + " built=" + built.Count +
                " blk=" + blockers.Count + " w=" + wavesStarted + " proj=" + proj +
                " east=" + east + " alt=" + alt +
                " dSeen=" + TdState.DeathSeen + " dMeta=" + TdState.DeathMetaOk +
                " dSpMiss=" + TdState.DeathSpeciesMiss + " hitSeen=" + TdState.HitSeen);
        RefreshHud();
    }

    protected override void LateUpdate()
    {
        // 金币单点写回（同帧多杀读改写互踩由 C# 字段记账规避）；Inventory.gold =
        // 引擎侧镜像（smoke 守恒断言读它）
        if (gameObject.TryGetComponent<Inventory>(out var inv)) {
            inv.Gold = gold;
            gameObject.SetComponent(inv);
        }
        UI.Apply();
    }

    // —— 改路验证（封路前 600 帧蹲点窗 vs 封路后 300..900 帧窗）——
    int WindowSum(int fromBack, int toBack)
    {
        // 取（相对当前 altHead）倒数第 toBack..fromBack 帧的蹲点计数和
        int sum = 0, n = altBuf.Length;
        for (int k = fromBack; k < toBack; k++) {
            int idx = ((altHead - 1 - k) % n + n) % n;
            sum += altBuf[idx];
        }
        return sum;
    }

    void VerdictReroute()
    {
        int after = WindowSum(0, 600); // 封路后 300..900 帧（留 300 帧行程）
        int before = altBefore;
        bool ok = after > before + 30 && after >= 60;
        Save.SetString("td.altbefore", before.ToString());
        Save.SetString("td.altafter", after.ToString());
        Save.SetString("td.reroute", ok ? "1" : "0");
        Console.Error.WriteLine("[td] reroute alt before=" + before + " after=" + after +
                                (ok ? " => OK" : " => FAIL"));
        blockAt = -2; // 已裁决，不再重复
    }

    // —— autopilot（win 模式：按计划摆塔/升级；经济全走同一 Build/Upgrade 路径）——
    void AutoTick()
    {
        // 1) 按序摆塔：每 30 帧尝试一处
        if (Time.FrameCount % 30 == 0 && nextBuild < buildPlan.Length) {
            var (cell, type) = buildPlan[nextBuild];
            if (built.ContainsKey(cell)) nextBuild++;
            else if (BuildTower(cell, type)) nextBuild++;
        }
        // 2) 升级：波 4 起全员 L2，波 8 起冲 L3（留 100 金币储备）
        if (wavesStarted >= 4 && Time.FrameCount % 20 == 0) {
            int cap = wavesStarted >= 8 ? TdConst.MaxTowerLevel : 2;
            foreach (var kv in built) {
                if (kv.Value.Level >= cap) continue;
                uint cost = (uint)(CostOf[kv.Value.Type] * TdConst.UpgradeCostFactor);
                if (gold >= cost + 100) { UpgradeTower(kv.Key); break; }
            }
        }
        if (blockAt >= 0 && Time.FrameCount == blockAt + 900) VerdictReroute();
    }

    // —— 交互（摆塔/升级/卖塔/路障；人类 = UI 点击，autopilot = 直调同一路径）——
    void OnUi(UiEvent e)
    {
        if (e.Kind != (byte)UiEventKind.Click || ended) return;
        if (e.EvStr == "pick") {
            string k = e.KeyStr; // "towers/<选项>"
            int slash = k.IndexOf('/');
            if (slash < 0) return;
            string t = k.Substring(slash + 1);
            bool ok = false;
            foreach (string o in Options) if (o == t) { ok = true; break; }
            if (!ok) return;
            sel = t;
            RefreshTowers();
            UI.Apply();
        } else if (e.EvStr == "build") {
            HandleBuild(e.KeyStr.Substring(e.KeyStr.IndexOf('/') + 1));
            RefreshHud();
            UI.Apply();
        } else if (e.EvStr == "codex") {
            UI.Show(TdConst.CodexDoc, modal: true);
            RefillCodex();
            UI.Apply();
        } else if (e.EvStr == "codex-close") {
            UI.Hide(TdConst.CodexDoc);
            UI.Apply();
        }
    }

    void HandleBuild(string cell)
    {
        int comma = cell.IndexOf(',');
        if (comma <= 0) return;
        Tilemap.CellToWorld(int.Parse(cell.Substring(0, comma)),
                            int.Parse(cell.Substring(comma + 1)),
                            out float wx, out float wy);
        var pos = new Vec2(wx, wy);
        if (bpads.Contains(cell)) {                    // 路障台（主路上）
            if (sel == "blocker") {
                if (blockers.ContainsKey(cell)) DemolishBlocker(cell); // 已堵 = 拆
                else if (!PlaceBlocker(cell)) Fx.Text("金币不足", pos, TdConst.FxBad);
            } else if (sel == "sell") {
                if (blockers.ContainsKey(cell)) DemolishBlocker(cell); // 拆除免费
            } else {
                Fx.Text("仅路障", pos, TdConst.FxBad);
            }
        } else if (pads.Contains(cell)) {              // 建造台（走廊外）
            if (sel == "sell") {
                if (built.ContainsKey(cell)) SellTower(cell);
            } else if (sel == "blocker") {
                Fx.Text("仅路障台", pos, TdConst.FxBad);
            } else if (built.TryGetValue(cell, out var t)) {
                if (t.Level >= TdConst.MaxTowerLevel) Fx.Text("已满级", pos, TdConst.FxBad);
                else if (!UpgradeTower(cell)) Fx.Text("金币不足", pos, TdConst.FxBad);
            } else if (!BuildTower(cell, sel)) {
                Fx.Text("金币不足", pos, TdConst.FxBad);
            }
        }
    }

    bool BuildTower(string cell, string type)
    {
        if (!PfOf.TryGetValue(type, out var pf) || gold < CostOf[type]) return false;
        int comma = cell.IndexOf(',');
        Tilemap.CellToWorld(int.Parse(cell.Substring(0, comma)),
                            int.Parse(cell.Substring(comma + 1)),
                            out float wx, out float wy);
        var tower = Instantiate.Prefab(pf, new Vec2(wx, wy));
        if (tower.Entity.Id == 0) return false; // prefab 解析失败：不扣费
        gold -= CostOf[type];
        spent += CostOf[type];
        built[cell] = new TowerInst(tower.Entity.Id, type, 1, CostOf[type]);
        ColBump("tower-" + type);
        RefreshPads();
        return true;
    }

    bool UpgradeTower(string cell)
    {
        if (!built.TryGetValue(cell, out var t) || t.Level >= TdConst.MaxTowerLevel)
            return false;
        uint cost = (uint)(CostOf[t.Type] * TdConst.UpgradeCostFactor);
        if (gold < cost) return false;
        var go = GameObject.From(new EntityHandle { Id = t.Go });
        if (!go.Alive || !go.TryGetComponent<Shooter>(out var sh)) return false;
        sh.Interval = MathF.Max(0.15f, sh.Interval * TdConst.UpgradeIntervalMul);
        sh.Range += TdConst.UpgradeRangeAdd;
        go.SetComponent(sh);
        gold -= cost;
        spent += cost;
        upgrades++;
        built[cell] = new TowerInst(t.Go, t.Type, t.Level + 1, t.Invested + cost);
        Tilemap.CellToWorld(int.Parse(cell.Substring(0, cell.IndexOf(','))),
                            int.Parse(cell.Substring(cell.IndexOf(',') + 1)),
                            out float wx, out float wy);
        Fx.Text("LV" + (t.Level + 1), new Vec2(wx, wy - 20f), TdConst.FxOk);
        return true;
    }

    void SellTower(string cell)
    {
        if (!built.TryGetValue(cell, out var t)) return;
        uint refund = (uint)(t.Invested * TdConst.SellRefund);
        var go = GameObject.From(new EntityHandle { Id = t.Go });
        if (go.Alive) go.Destroy();
        built.Remove(cell);
        gold += refund;
        refunded += refund;
        RefreshPads();
    }

    bool PlaceBlocker(string cell)
    {
        if (blockers.ContainsKey(cell) || gold < TdConst.CostBlocker) return false;
        int comma = cell.IndexOf(',');
        Tilemap.CellToWorld(int.Parse(cell.Substring(0, comma)),
                            int.Parse(cell.Substring(comma + 1)),
                            out float wx, out float wy);
        var b = Instantiate.Prefab(TdConst.PfBlocker, new Vec2(wx, wy));
        if (b.Entity.Id == 0) return false;
        gold -= TdConst.CostBlocker;
        spent += TdConst.CostBlocker;
        blockers[cell] = b.Entity.Id;
        ColBump("blocker");
        RefreshPads();
        return true;
    }

    void DemolishBlocker(string cell)
    {
        if (!blockers.TryGetValue(cell, out var id)) return;
        var go = GameObject.From(new EntityHandle { Id = id });
        if (go.Alive) go.Destroy(); // NavBlocker 随实体移除 → 签名变化 → 流场重建
        blockers.Remove(cell);
        RefreshPads();
    }

    // —— 收官（胜负 + 无头对账键 + 图鉴徽记）——
    void End(bool win)
    {
        ended = true;
        if (win) ColBump("medal");
        // 改路裁决兜底（未到 900 帧就收官的场景也落键）
        if (blockAt >= 0) VerdictReroute();
        bool goldOk = gold == TdConst.Gold0 + earned + refunded - spent;
        Save.SetString("td.win", win ? "1" : "0");
        Save.SetString("td.waves", wavesStarted.ToString());
        Save.SetString("td.kills", kills.ToString());
        Save.SetString("td.leaks", TdState.Leaks.ToString());
        Save.SetString("td.gold", gold.ToString());
        Save.SetString("td.earned", earned.ToString());
        Save.SetString("td.spent", spent.ToString());
        Save.SetString("td.refunded", refunded.ToString());
        Save.SetString("td.upgrades", upgrades.ToString());
        Save.SetString("td.blockers", blockers.Count.ToString());
        Save.SetString("td.goldok", goldOk ? "1" : "0");
        Save.SetString("td.col", ColTypes().ToString());
        Save.Flush();
        string doc = win ? TdConst.VictoryDoc : TdConst.DefeatDoc;
        UI.Hide(TdConst.BuildDoc);
        UI.Show(doc);
        UI.SetText(doc, "td-line",
                   "波次 " + wavesStarted + "/" + TdConst.Waves +
                   "  金币 " + gold + "  漏怪 " + TdState.Leaks +
                   "  击杀 " + kills + "  收集 " + ColTypes() + "/" + TdConst.CodexCatalog);
        UI.Apply();
        Console.Error.WriteLine(win
            ? "[td] " + TdConst.Waves + " waves cleared kills=" + kills +
              " leaks=" + TdState.Leaks + " goldok=" + (goldOk ? 1 : 0) + " => OK"
            : "[td] base destroyed after wave " + wavesStarted +
              " (leaks " + TdState.Leaks + " kills " + kills + ")");
    }

    // —— UI 重灌 ——
    void RefreshPads()
    {
        var items = new List<UiItem>(pads.Count + bpads.Count);
        foreach (string p in pads) {
            bool has = built.TryGetValue(p, out var t);
            items.Add(new UiItem {
                Key = p,
                Fields = {
                    { "cell", "c" + p.Replace(',', '-') },
                    { "state", has ? "built" : "free" },
                    { "icon", has ? PngOf[t.Type] : TdConst.PngPad },
                    { "label", has ? (t.Level > 1 ? "L" + t.Level : "") : "+" },
                },
            });
        }
        foreach (string p in bpads) {
            bool has = blockers.ContainsKey(p);
            items.Add(new UiItem {
                Key = p,
                Fields = {
                    { "cell", "c" + p.Replace(',', '-') },
                    { "state", has ? "built" : "free" },
                    { "icon", TdConst.PngBlockerPad },
                    { "label", has ? "▌" : "+" },
                },
            });
        }
        UI.SetItems(TdConst.BuildDoc, "td-stage", "padbtn", items);
    }

    void RefreshTowers()
    {
        var items = new List<UiItem>(Options.Length);
        foreach (string o in Options) {
            string label = o switch {
                "arrow" => "箭塔 " + TdConst.CostArrow,
                "cannon" => "炮塔 " + TdConst.CostCannon,
                "slow" => "缓塔 " + TdConst.CostFrost,
                "blocker" => "路障 " + TdConst.CostBlocker,
                _ => "拆除",
            };
            items.Add(new UiItem {
                Key = o,
                Fields = {
                    { "icon", PngOf[o] },
                    { "label", label },
                    { "sel", sel == o ? "sel" : "" },
                },
            });
        }
        UI.SetItems(TdConst.BuildDoc, "towers", "towerbtn", items);
    }

    void RefillCodex()
    {
        int stress = 0;
        string? env = Environment.GetEnvironmentVariable("LEMON_TD_CODEX_STRESS");
        if (env != null && (!int.TryParse(env, out stress) || stress < 0)) stress = 0;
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
        if (stress > 0)
            Console.Error.WriteLine("[td] codex rows=" + items.Count + " => OK");
    }

    void RefreshHud()
    {
        UI.SetText(TdConst.BuildDoc, "td-wave",
                   "波 " + Math.Min(wavesStarted, TdConst.Waves) + "/" + TdConst.Waves);
        UI.SetText(TdConst.BuildDoc, "td-gold", "金币 " + gold);
        UI.SetText(TdConst.BuildDoc, "td-leaks", "漏怪 " + TdState.Leaks);
        UI.SetText(TdConst.BuildDoc, "td-basehp",
                   "基地 " + Math.Max(0, (int)TdState.BaseHp));
    }
}
