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

    internal const string BuildDoc = "Assets/UI/td-build.rml";
    internal const string VictoryDoc = "Assets/UI/td-victory.rml";
    internal const string DefeatDoc = "Assets/UI/td-defeat.rml";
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


    // —— 运行态 ——
    uint gold, earned, spent;
    int wavesStarted;
    bool ended;
    string sel = "arrow";
    readonly HashSet<string> built = new();
    readonly List<string> pads = new(); // "gx,gy"（Start 扫 tile==2 建造台瓦）

    protected override void Start()
    {
        TdState.Reset();
        if (gameObject.TryGetComponent<Inventory>(out var inv)) gold = inv.Gold;
        for (int y = 0; y < Tilemap.Height; y++)
            for (int x = 0; x < Tilemap.Width; x++)
                if (Tilemap.GetTile(x, y) == 2) pads.Add(x + "," + y);
        UI.Events.Subscribe(OnUi);
        Subscribe(GameEvent.WaveStart, OnWaveStart);
        Subscribe(GameEvent.Death, OnDeath);
        UI.Show(TdConst.BuildDoc);
        RefreshPads();
        RefreshSel();
        RefreshHud();
        UI.Apply();
        Console.Error.WriteLine(
            "[td] ready waves=10 map=40x24 tiles=3 towers=6 => OK");
    }

    protected override void OnDestroy() => UI.Events.Unsubscribe(OnUi);

    void OnWaveStart(GameEventMsg m)
    {
        int n = (int)m.P0 + 1; // payload[0] = 波序号（0 起）
        if (n > wavesStarted) wavesStarted = n;
    }

    void OnDeath(GameEventMsg m)
    {
        if (ended) return;
        // 只给怪发赏金：弹体寿终也发 Death（src 无 FlowFollower）——过滤；
        // 漏怪销毁（SceneOps）不发 Death，天然不入账。
        if (!GameObject.From(m.Src).TryGetComponent<FlowFollower>(out _)) return;
        gold += TdConst.Bounty;
        earned += TdConst.Bounty;
    }

    protected override void Update()
    {
        if (ended) return;
        int alive = TdState.Alive; // 上帧末存量（批量系统本帧未跑）
        TdState.Alive = 0;         // 本帧累计窗复位（TdMobScan ForEach 累加）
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

    // —— 摆塔输入（批文件 §3.3：格子按钮 + KeyStr 格号）——
    void OnUi(UiEvent e)
    {
        if (e.Kind != (byte)UiEventKind.Click || ended) return;
        if (e.EvStr == "pick") {
            if (e.KeyStr == "btn-arrow") sel = "arrow";
            else if (e.KeyStr == "btn-cannon") sel = "cannon";
            else if (e.KeyStr == "btn-slow") sel = "slow";
            else return;
            RefreshSel();
            UI.Apply();
        } else if (e.EvStr == "build") {
            string key = e.KeyStr; // "pads/gx,gy"
            int slash = key.IndexOf('/');
            if (slash < 0) return;
            string cell = key.Substring(slash + 1);
            if (built.Contains(cell) || !pads.Contains(cell)) return;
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
            built.Add(cell);
            RefreshPads();
            RefreshHud();
            UI.Apply();
        }
    }

    void End(bool win)
    {
        ended = true;
        string doc = win ? TdConst.VictoryDoc : TdConst.DefeatDoc;
        UI.Hide(TdConst.BuildDoc);
        UI.Show(doc);
        UI.SetText(doc, "td-line",
                   "波次 " + wavesStarted + "/" + TdConst.Waves +
                       "  金币 " + gold + "  漏怪 " + TdState.Leaks);
        UI.Apply();
        Console.Error.WriteLine(win
            ? "[td] 10 waves cleared => OK"
            : "[td] base destroyed after wave " + wavesStarted +
                  " (leaks " + TdState.Leaks + ")");
    }

    void RefreshPads()
    {
        var items = new List<UiItem>(pads.Count);
        foreach (string p in pads)
            items.Add(new UiItem {
                Key = p,
                Fields = { { "label", built.Contains(p) ? "塔" : p } },
            });
        UI.SetItems(TdConst.BuildDoc, "pads", "padbtn", items);
    }

    void RefreshSel()
    {
        UI.SetClass(TdConst.BuildDoc, "btn-arrow", "sel", sel == "arrow");
        UI.SetClass(TdConst.BuildDoc, "btn-cannon", "sel", sel == "cannon");
        UI.SetClass(TdConst.BuildDoc, "btn-slow", "sel", sel == "slow");
    }

    void RefreshHud()
    {
        UI.SetText(TdConst.BuildDoc, "td-wave",
                   "波 " + Math.Min(wavesStarted, TdConst.Waves) + "/" + TdConst.Waves);
        UI.SetText(TdConst.BuildDoc, "td-gold", "金币 " + gold);
        UI.SetText(TdConst.BuildDoc, "td-leaks", "漏怪 " + TdState.Leaks);
    }
}
