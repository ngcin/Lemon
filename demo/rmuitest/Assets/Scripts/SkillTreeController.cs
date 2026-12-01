using Lemon;
using System;
using System.Collections.Generic;
using System.Globalization;

/// <summary>M9 S8：技能树交互控制器（数据 = SkillTreeCatalog，图 = SkillTreeGraph.g.cs）。
///
/// 流程（2026-12-01 用户手感修订）：悬停 → 卡片预览（RmlUi cursor=pointer → 手型）；
/// 单击已显现节点 → 立即购买（金币够 + 未满级）；金不足/满级只选中+提示。
/// 中枢开局已选中，单击即激活。金环/光标跟随 hover（离开回落到选中节点）。
///
/// 状态回推 = diff（四态 / selected / affordable、连线三态、卡片、金币、Toast）；
/// 单次点击 < 40 ops。存档 = Save.Chan.Meta。自测 = LEMON_SKILLTREE_AUTOTEST=1。</summary>
public class SkillTreeController : LemonBehaviour
{
    public string Doc = "Assets/UI/skilltree.rml";

    private const int StartGold = 199;
    private const int SaveVersion = 1;
    private const string SaveVersionKey = "skilltree.v";
    private const string SaveGoldKey = "skilltree.gold";
    private const string SaveRankPrefix = "skilltree.rank.";
    private static readonly CultureInfo CI = CultureInfo.InvariantCulture;

    private readonly Dictionary<string, int> _ranks = new();
    private readonly HashSet<string> _revealed = new();

    private readonly Dictionary<string, string> _lastNodeState = new();
    private readonly Dictionary<string, bool> _lastNodeSelected = new();
    private readonly Dictionary<string, bool> _lastNodeAffordable = new();
    private readonly Dictionary<string, string> _lastEdgeState = new();

    private float _gold = StartGold;
    private string _selected = SkillTreeCatalog.StarterId;
    private string _hovered = "";
    private float _toastTimer;

    private bool _autotest;
    private int _autoFrame;
    private int _autoFails;
    private bool _autoEventSeen;

    protected override void Start()
    {
        _autotest = Environment.GetEnvironmentVariable("LEMON_SKILLTREE_AUTOTEST") == "1";
        if (_autotest)
        {
            ResetState(9999f);
            Console.WriteLine("[skill-autotest] start（忽略存档 / gold=9999）");
        }
        else
        {
            LoadState();
        }

        SkillTreeCatalog.Validate();
        UI.Show(Doc);
        UI.Events.Subscribe(OnUi);
        SeedLastFromRml();
        RefreshAll();
        Console.WriteLine($"[skilltree] ready doc={Doc} gold={(int)_gold} selected={_selected}");
    }

    protected override void OnDestroy()
    {
        UI.Events.Unsubscribe(OnUi);
    }

    protected override void Update()
    {
        if (_toastTimer > 0f)
        {
            _toastTimer -= Time.DeltaTime;
            if (_toastTimer <= 0f)
            {
                _toastTimer = 0f;
                UI.SetClass(Doc, "toast", "show", false);
                UI.Apply();
            }
        }

        if (_autotest) RunAutotestFrame();
    }

    // ------------------------------------------------------------------ 输入 --

    private void OnUi(UiEvent e)
    {
        if (e.DocStr != Doc) return;
        if (e.Kind == (byte)UiEventKind.Click && e.EvStr == "skill-pick")
        {
            HandleClick(e.KeyStr); // 事件派发段直接处理（少一帧排队延迟）
        }
        else if (e.Kind == (byte)UiEventKind.Hover && e.EvStr == "skill-pick")
        {
            if (e.PayloadStr == "enter")
            {
                if (_hovered != e.KeyStr)
                {
                    _hovered = e.KeyStr;
                    RefreshFocus();
                }
            }
            else if (e.PayloadStr == "leave" && _hovered == e.KeyStr)
            {
                _hovered = "";
                RefreshFocus();
            }
        }
    }

    private string FocusId() => _hovered.Length > 0 ? _hovered : _selected;

    private void HandleClick(string id)
    {
        if (!SkillTreeCatalog.Defs.TryGetValue(id, out SkillDef? def)) return;
        if (!_revealed.Contains(id)) return;

        _selected = id;
        int rank = Rank(id);
        if (rank >= def.MaxRank)
        {
            RefreshAll();
            return;
        }
        if (_gold < def.Cost)
        {
            Toast($"金币不足：需要 {def.Cost}", true);
            RefreshAll();
            return;
        }
        Activate(def, rank);
    }

    private void Activate(SkillDef def, int rank)
    {
        int newRank = rank + 1;
        _gold -= def.Cost;
        _ranks[def.Id] = newRank;

        if (newRank == 1)
            foreach (string n in SkillTreeCatalog.Neighbors[def.Id]) _revealed.Add(n);

        if (def.Kind == SkillEffectKind.Event)
        {
            _autoEventSeen = true;
            SkillTreeEvents.Raise(def.Payload, def.Id);
            Toast($"事件：{def.CardTitle}", false);
        }
        else
        {
            float total = SkillTreeStats.Total(def.Payload, _ranks);
            Console.WriteLine($"[skill] {def.Id} rank={newRank}/{def.MaxRank} " +
                              $"{SkillTreeStats.Title(def.Payload)}={SkillTreeStats.Format(def.Payload, total)} " +
                              $"gold={(int)_gold}");
        }

        Console.WriteLine($"[skill] activate {def.Id} rank={newRank}/{def.MaxRank} " +
                          $"cost={def.Cost} gold={(int)_gold}");
        if (!_autotest) SaveState();
        RefreshAll();
    }

    // ------------------------------------------------------------ 状态/显现 --

    private int Rank(string id) => _ranks.TryGetValue(id, out int r) ? r : 0;

    private string ComputeState(string id)
    {
        if (!SkillTreeCatalog.Defs.TryGetValue(id, out SkillDef? def)) return "state-hidden";
        if (!_revealed.Contains(id)) return "state-hidden";
        int rank = Rank(id);
        if (rank <= 0) return "state-inactive";
        if (def.MaxRank > 1 && rank >= def.MaxRank) return "state-maxed";
        return "state-active";
    }

    private string ComputeEdgeState(string a, string b)
    {
        bool aActive = Rank(a) > 0, bActive = Rank(b) > 0;
        bool aRev = _revealed.Contains(a), bRev = _revealed.Contains(b);
        bool visible = (aActive && bRev) || (bActive && aRev);
        if (!visible) return "state-hidden";
        return (aActive && bActive) ? "state-active" : "state-dim";
    }

    private void SeedLastFromRml()
    {
        _lastNodeState.Clear();
        _lastNodeSelected.Clear();
        _lastNodeAffordable.Clear();
        _lastEdgeState.Clear();
        foreach (string id in SkillTreeGraph.NodeIds)
        {
            bool starter = id == SkillTreeCatalog.StarterId;
            _lastNodeState[id] = starter ? "state-inactive" : "state-hidden";
            _lastNodeSelected[id] = starter;
            _lastNodeAffordable[id] = starter;
        }
        foreach ((string a, string b) in SkillTreeGraph.Edges)
            _lastEdgeState[SkillTreeCatalog.EdgeId(a, b)] = "state-hidden";
    }

    private void RefreshAll()
    {
        string focus = FocusId();
        foreach (string id in SkillTreeGraph.NodeIds)
        {
            if (!SkillTreeCatalog.Defs.TryGetValue(id, out SkillDef? def)) continue;
            string state = ComputeState(id);
            SetNodeState(id, state);
            SetNodeFlag(_lastNodeSelected, id, "selected", id == focus);
            SetNodeFlag(_lastNodeAffordable, id, "affordable",
                        state == "state-inactive" && _gold >= def.Cost);
        }
        foreach ((string a, string b) in SkillTreeGraph.Edges)
            SetEdgeState(SkillTreeCatalog.EdgeId(a, b), ComputeEdgeState(a, b));

        PushCard();
        PushGold();
        UI.Apply();
    }

    /// <summary>Hover 只改金环/卡片（节点四态与金币不动；移动鼠标不开销）。</summary>
    private void RefreshFocus()
    {
        string focus = FocusId();
        foreach (string id in SkillTreeGraph.NodeIds)
            SetNodeFlag(_lastNodeSelected, id, "selected", id == focus);
        PushCard();
        UI.Apply();
    }

    private void SetNodeState(string id, string state)
    {
        if (_lastNodeState.TryGetValue(id, out string? old) && old == state) return;
        if (old != null) UI.SetClass(Doc, id, old, false);
        UI.SetClass(Doc, id, state, true);
        _lastNodeState[id] = state;
    }

    private void SetNodeFlag(Dictionary<string, bool> cache, string id, string flag, bool on)
    {
        if (cache.TryGetValue(id, out bool old) && old == on) return;
        cache[id] = on;
        UI.SetClass(Doc, id, flag, on);
    }

    private void SetEdgeState(string key, string state)
    {
        if (_lastEdgeState.TryGetValue(key, out string? old) && old == state) return;
        if (old != null) UI.SetClass(Doc, key, old, false);
        UI.SetClass(Doc, key, state, true);
        _lastEdgeState[key] = state;
    }

    // ---------------------------------------------------------------- 卡片 --

    private void PushCard()
    {
        if (!SkillTreeCatalog.Defs.TryGetValue(FocusId(), out SkillDef? def)) return;
        int rank = Rank(def.Id);
        bool maxed = rank >= def.MaxRank;
        bool poor = !maxed && _gold < def.Cost;

        UI.SetText(Doc, "d-title", def.CardTitle);

        string cur, arrow, next;
        if (def.Kind == SkillEffectKind.Event)
        {
            if (rank > 0)
            {
                cur = def.Starter ? "已启动" : "已解锁";
                arrow = "";
                next = "";
            }
            else
            {
                cur = def.Starter ? "未激活" : "未解锁";
                arrow = ">";
                next = def.Starter ? "激活" : "解锁";
            }
        }
        else if (maxed)
        {
            cur = "已满级";
            arrow = "";
            next = "";
        }
        else
        {
            float now = SkillTreeStats.Total(def.Payload, _ranks);
            cur = SkillTreeStats.Format(def.Payload, now);
            arrow = ">";
            next = SkillTreeStats.Format(def.Payload, now + def.PerRank);
        }
        UI.SetText(Doc, "v-cur", cur);
        UI.SetText(Doc, "v-arrow", arrow);
        UI.SetText(Doc, "v-next", next);

        UI.SetText(Doc, "d-cost", def.Cost.ToString(CI));
        UI.SetText(Doc, "d-rank", $"{rank} / {def.MaxRank}");

        string state;
        bool bad = false, good = false;
        if (maxed)
        {
            state = def.Kind == SkillEffectKind.Event
                ? (def.Starter ? "已启动" : "已解锁")
                : "已满级";
            good = true;
        }
        else if (poor)
        {
            state = "金币不足";
            bad = true;
        }
        else if (rank == 0)
        {
            state = def.Starter ? "点击激活" : "点击购买";
            good = true;
        }
        else
        {
            state = "点击升级";
            good = true;
        }
        UI.SetText(Doc, "d-state", state);
        UI.SetClass(Doc, "d-state", "bad", bad);
        UI.SetClass(Doc, "d-state", "good", good);
        UI.SetClass(Doc, "d-cost-cell", "bad", poor);
    }

    private void PushGold() => UI.SetText(Doc, "gold-num", ((int)_gold).ToString(CI));

    private void Toast(string text, bool bad)
    {
        _toastTimer = 1.5f;
        UI.SetText(Doc, "toast-text", text);
        UI.SetClass(Doc, "toast", "show", true);
        UI.SetClass(Doc, "toast", "bad", bad);
        UI.Apply();
    }

    // ---------------------------------------------------------------- 存档 --

    private void ResetState(float gold)
    {
        _ranks.Clear();
        _revealed.Clear();
        _revealed.Add(SkillTreeCatalog.StarterId);
        _gold = gold;
        _selected = SkillTreeCatalog.StarterId;
        _hovered = "";
    }

    private void LoadState()
    {
        ResetState(StartGold);
        if (Save.GetString(SaveVersionKey, Save.Chan.Meta) != SaveVersion.ToString(CI)) return;

        string? g = Save.GetString(SaveGoldKey, Save.Chan.Meta);
        if (float.TryParse(g, NumberStyles.Float, CI, out float gold))
            _gold = Math.Clamp(gold, 0f, 99999f);

        foreach (string id in SkillTreeGraph.NodeIds)
        {
            if (!SkillTreeCatalog.Defs.TryGetValue(id, out SkillDef? def)) continue;
            string? s = Save.GetString(SaveRankPrefix + id, Save.Chan.Meta);
            if (!int.TryParse(s, NumberStyles.Integer, CI, out int rank)) continue;
            rank = Math.Clamp(rank, 0, def.MaxRank);
            if (rank <= 0) continue;
            _ranks[id] = rank;
            foreach (string n in SkillTreeCatalog.Neighbors[id]) _revealed.Add(n);
        }
        _revealed.Add(SkillTreeCatalog.StarterId);
        Console.WriteLine($"[skilltree] load gold={(int)_gold} active={_ranks.Count}");
    }

    private void SaveState()
    {
        Save.SetString(SaveVersionKey, SaveVersion.ToString(CI), Save.Chan.Meta);
        Save.SetString(SaveGoldKey, ((int)_gold).ToString(CI), Save.Chan.Meta);
        foreach (string id in SkillTreeGraph.NodeIds)
            Save.SetString(SaveRankPrefix + id, Rank(id).ToString(CI), Save.Chan.Meta);
        Save.Flush();
    }

    // ------------------------------------------------------------- 确定性自测 --

    private void RunAutotestFrame()
    {
        _autoFrame++;
        switch (_autoFrame)
        {
            case 10:
                AutoClick("n-hub");
                Check(Rank("n-hub") == 1, "hub 激活");
                Check(_revealed.Contains("n-ammo3"), "hub 显现 n-ammo3");
                Check((int)_gold == 9999, "hub 免费");
                break;
            case 20:
                AutoClick("n-ammo3");
                Check(Rank("n-ammo3") == 1, "单击购买 n-ammo3");
                Check((int)_gold == 9929, "n-ammo3 扣 70");
                Check(_revealed.Contains("n-bolkey"), "n-ammo3 显现 n-bolkey");
                break;
            case 30:
                AutoClick("n-bolkey");
                Check(Rank("n-bolkey") == 1, "事件节点 n-bolkey 激活");
                Check(_autoEventSeen, "事件总线触发");
                Check((int)_gold == 9769, "n-bolkey 扣 160");
                break;
            case 40:
                AutoClick("n-ammo3");
                Check(Rank("n-ammo3") == 2, "n-ammo3 rank2");
                Check((int)_gold == 9699, "rank2 扣 70");
                break;
            case 44:
                AutoClick("n-ammo3");
                Check(Rank("n-ammo3") == 3, "n-ammo3 rank3");
                Check((int)_gold == 9629, "rank3 扣 70");
                Check(ComputeState("n-ammo3") == "state-maxed", "满级 state-maxed");
                break;
            case 48:
                AutoClick("n-ammo3");
                Check(Rank("n-ammo3") == 3, "满级连点不再加 rank");
                Check((int)_gold == 9629, "满级连点不扣费");
                break;
            case 60:
                _gold = 0f;
                AutoClick("n-bolburst");
                Check(_selected == "n-bolburst", "选中 n-bolburst（金 0）");
                Check(Rank("n-bolburst") == 0, "金币不足不购买");
                Check((int)_gold == 0, "金币不足不扣费");
                Check(_toastTimer > 0f, "金币不足 Toast 显示");
                break;
            case 70:
                Console.WriteLine(_autoFails == 0
                    ? "[skill-autotest] PASS（hub/单击购买/事件/满级/金币不足）"
                    : $"[skill-autotest] FAIL（{_autoFails} 项）");
                _autotest = false;
                break;
        }
    }

    private void AutoClick(string id)
    {
        Console.WriteLine($"[skill-autotest] click {id}");
        HandleClick(id);
    }

    private void Check(bool ok, string what)
    {
        if (ok)
        {
            Console.WriteLine("[skill-autotest] ok   " + what);
        }
        else
        {
            _autoFails++;
            Console.WriteLine("[skill-autotest] FAIL " + what);
        }
    }
}
