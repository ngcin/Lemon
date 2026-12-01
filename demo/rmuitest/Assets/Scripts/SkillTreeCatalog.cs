using System;
using System.Collections.Generic;
using System.Globalization;

/// <summary>M9 S8：技能树数据面（节点定义 / 数值表 / 事件总线）。
/// 节点 id 与 SkillTreeGraph.g.cs（布局生成器同源）一一对应；费用/效果只在本文件。
/// 纯 C# 模型——UI 由 SkillTreeController 推，未来战斗系统订阅 SkillTreeEvents 或
/// 读 SkillTreeStats.Total 即可。</summary>
public enum SkillEffectKind
{
    Stat,
    Event,
}

public sealed class SkillDef
{
    public string Id = "";
    public string Name = "";       // 节点名（日志 / Toast）
    public string CardTitle = "";  // 详情卡标题（数值名 / 事件名）
    public int Cost;
    public int MaxRank = 1;
    public SkillEffectKind Kind = SkillEffectKind.Stat;
    public string Payload = "";    // Stat = 数值键 / Event = 事件名
    public float PerRank;          // Stat 每级增量
    public bool Starter;
}

public sealed class StatMeta
{
    public string Title = "";
    public string Unit = ""; // "%" / "s" / ""
    public float Base;
    public StatMeta(string title, string unit, float baseValue)
    {
        Title = title;
        Unit = unit;
        Base = baseValue;
    }
}

public static class SkillTreeStats
{
    public static readonly Dictionary<string, StatMeta> Meta = new()
    {
        ["missile_damage"]   = new("导弹伤害", "%", 0f),
        ["fire_damage"]      = new("燃烧伤害", "%", 0f),
        ["lightning_damage"] = new("闪电伤害", "%", 0f),
        ["crit_chance"]      = new("暴击率", "%", 5f),
        ["crit_damage"]      = new("暴击伤害", "%", 150f),
        ["attack_speed"]     = new("攻击速度", "%", 0f),
        ["area"]             = new("爆炸范围", "%", 0f),
        ["move_speed"]       = new("移动速度", "%", 100f),
        ["pickup_bonus"]     = new("拾取范围", "%", 0f),
        ["missile_speed"]    = new("导弹速度", "%", 100f),
        ["max_hp"]           = new("最大生命", "", 100f),
        ["regen"]            = new("每秒回复", "", 0f),
        ["armor"]            = new("护甲", "", 0f),
        ["projectiles"]      = new("弹丸数量", "", 1f),
        ["missile_count"]    = new("导弹数量", "", 1f),
        ["chain"]            = new("连锁数量", "", 0f),
        ["burn_duration"]    = new("燃烧持续", "s", 0f),
        ["revives"]          = new("复活次数", "", 0f),
    };

    public static float Total(string key, IReadOnlyDictionary<string, int> ranks)
    {
        float value = Meta.TryGetValue(key, out StatMeta? meta) ? meta.Base : 0f;
        foreach (SkillDef def in SkillTreeCatalog.Defs.Values)
        {
            if (def.Kind != SkillEffectKind.Stat || def.Payload != key) continue;
            if (!ranks.TryGetValue(def.Id, out int rank) || rank <= 0) continue;
            value += def.PerRank * rank;
        }
        return value;
    }

    public static string Format(string key, float value)
    {
        if (!Meta.TryGetValue(key, out StatMeta? meta)) return value.ToString("0.#", CultureInfo.InvariantCulture);
        if (meta.Unit == "%") return value.ToString("0.#", CultureInfo.InvariantCulture) + "%";
        if (meta.Unit == "s") return value.ToString("0.0", CultureInfo.InvariantCulture) + "s";
        return value.ToString("0.#", CultureInfo.InvariantCulture);
    }

    public static string Title(string key)
        => Meta.TryGetValue(key, out StatMeta? meta) ? meta.Title : key;
}

public static class SkillTreeCatalog
{
    public const string StarterId = "n-hub";

    public static readonly Dictionary<string, SkillDef> Defs = new();
    public static readonly Dictionary<string, List<string>> Neighbors = new();

    static SkillTreeCatalog()
    {
        // ---- 中央 ----
        Event("n-hub", "指挥中枢", "指挥中枢", 0, "skill.tree.online", starter: true);

        // ---- 左上武器簇（红） ----
        Stat("n-cross", "精准瞄具", "暴击率", 50, 3, "crit_chance", 2f);
        Stat("n-ammo", "扩容弹匣", "弹丸数量", 80, 2, "projectiles", 1f);
        Stat("n-mplus", "导弹弹头", "导弹伤害", 100, 3, "missile_damage", 10f);
        Stat("n-missile", "推进器", "导弹速度", 60, 2, "missile_speed", 8f);
        Stat("n-orb", "锁定核心", "暴击伤害", 90, 2, "crit_damage", 15f);
        Stat("n-moct", "高爆装药", "爆炸范围", 110, 2, "area", 12f);
        Stat("n-missile2", "双联装", "导弹数量", 150, 2, "missile_count", 1f);
        Stat("n-grenade", "破片手雷", "爆炸范围", 100, 3, "area", 8f);
        Stat("n-burst", "过载", "攻击速度", 80, 3, "attack_speed", 6f);
        Event("n-mplus2", "追踪模块", "追踪导弹", 180, "unlock.missile.homing");
        Stat("n-ammo2", "弹药回收", "拾取范围", 60, 3, "pickup_bonus", 10f);
        Event("n-cannon", "主炮", "解锁主炮", 150, "unlock.weapon.cannon");

        // ---- 左下火焰簇（红 / 青芯） ----
        Stat("n-fire1", "燃烧弹", "燃烧伤害", 70, 3, "fire_damage", 10f);
        Stat("n-fire2", "助燃剂", "燃烧持续", 80, 2, "burn_duration", 0.5f);
        Stat("n-fire3", "烈焰", "爆炸范围", 90, 3, "area", 8f);
        Stat("n-fire4", "余烬", "燃烧伤害", 50, 3, "fire_damage", 5f);
        Stat("n-fire5", "火种", "燃烧持续", 60, 2, "burn_duration", 0.3f);
        Event("n-fireorb", "炽热核心", "火焰新星", 100, "unlock.fire.nova");
        Event("n-fireburst", "爆燃", "爆燃", 160, "unlock.fire.burst");

        // ---- 下中闪电簇（紫 / 青芯） ----
        Stat("n-ammo3", "导电弹", "闪电伤害", 70, 3, "lightning_damage", 10f);
        Stat("n-bolorb", "电弧球", "连锁数量", 120, 2, "chain", 1f);
        Stat("n-bolburst", "放电", "攻击速度", 90, 3, "attack_speed", 5f);
        Event("n-bolkey", "雷暴核心", "雷暴", 160, "unlock.lightning.storm");
        Stat("n-bolt1", "静电", "暴击率", 60, 3, "crit_chance", 1f);
        Stat("n-bolt2", "高压", "闪电伤害", 100, 3, "lightning_damage", 8f);
        Stat("n-bolt3", "传导", "连锁数量", 140, 1, "chain", 1f);
        Event("n-bolt4", "雷击", "落雷", 200, "unlock.lightning.strike");

        // ---- 右上植物簇（绿） ----
        Stat("n-boot", "疾行靴", "移动速度", 60, 3, "move_speed", 8f);
        Stat("n-plant1", "生命种子", "最大生命", 80, 3, "max_hp", 10f);
        Stat("n-plant2", "光合作用", "每秒回复", 100, 3, "regen", 0.5f);
        Event("n-plant3", "藤蔓", "减速藤蔓", 90, "unlock.plant.vine");
        Stat("n-plant4", "丰收", "拾取范围", 90, 2, "pickup_bonus", 15f);

        // ---- 右下生命/亡灵簇（粉 / 绿 / 金） ----
        Stat("n-heart1", "生命之心", "最大生命", 100, 3, "max_hp", 20f);
        Event("n-skull1", "亡灵契约", "骷髅伙伴", 180, "unlock.companion.skull");
        Stat("n-magnet", "磁石", "拾取范围", 120, 2, "pickup_bonus", 20f);
        Stat("n-idol", "旧神像", "护甲", 150, 3, "armor", 2f);
        Event("n-heart2", "备用心", "复活", 220, "unlock.revive");

        BuildGraph();
    }

    private static void Stat(string id, string name, string card, int cost, int maxRank,
                             string statKey, float perRank)
        => Defs[id] = new SkillDef
        {
            Id = id, Name = name, CardTitle = card, Cost = cost, MaxRank = maxRank,
            Kind = SkillEffectKind.Stat, Payload = statKey, PerRank = perRank,
        };

    private static void Event(string id, string name, string card, int cost, string eventName,
                              bool starter = false)
        => Defs[id] = new SkillDef
        {
            Id = id, Name = name, CardTitle = card, Cost = cost, MaxRank = 1,
            Kind = SkillEffectKind.Event, Payload = eventName, Starter = starter,
        };

    private static void BuildGraph()
    {
        foreach (string id in SkillTreeGraph.NodeIds)
            Neighbors[id] = new List<string>();
        foreach ((string a, string b) in SkillTreeGraph.Edges)
        {
            Neighbors[a].Add(b);
            Neighbors[b].Add(a);
        }
    }

    public static string EdgeId(string a, string b) => $"e-{a}-{b}";

    /// <summary>图 / 定义一致性自检（启动日志；失败不阻断演示）。</summary>
    public static bool Validate()
    {
        int errors = 0;
        void Fail(string msg)
        {
            errors++;
            Console.WriteLine("[skilltree] VALIDATE FAIL: " + msg);
        }

        foreach (string id in SkillTreeGraph.NodeIds)
            if (!Defs.ContainsKey(id)) Fail($"graph node '{id}' 无 SkillDef");
        foreach (string id in Defs.Keys)
            if (Array.IndexOf(SkillTreeGraph.NodeIds, id) < 0) Fail($"SkillDef '{id}' 不在图内");

        foreach ((string a, string b) in SkillTreeGraph.Edges)
        {
            if (!Defs.ContainsKey(a)) Fail($"edge '{a}->{b}' 起点无定义");
            if (!Defs.ContainsKey(b)) Fail($"edge '{a}->{b}' 终点无定义");
        }

        int starters = 0;
        foreach (SkillDef def in Defs.Values)
        {
            if (def.Cost < 0) Fail($"{def.Id} 费用 < 0");
            if (def.MaxRank < 1) Fail($"{def.Id} MaxRank < 1");
            if (def.Kind == SkillEffectKind.Event && def.MaxRank != 1)
                Fail($"{def.Id} 事件节点 MaxRank 必须为 1");
            if (def.Kind == SkillEffectKind.Stat && !SkillTreeStats.Meta.ContainsKey(def.Payload))
                Fail($"{def.Id} 未知数值键 '{def.Payload}'");
            if (def.Starter) starters++;
        }
        if (starters != 1) Fail($"Starter 数量 = {starters}（应为 1）");
        if (!Defs.TryGetValue(StarterId, out SkillDef? starter) || !starter.Starter)
            Fail($"StarterId '{StarterId}' 未标记 Starter");

        if (errors == 0)
            Console.WriteLine($"[skilltree] validate OK（{Defs.Count} 节点 / {SkillTreeGraph.Edges.Length} 连线）");
        return errors == 0;
    }
}

/// <summary>技能事件总线（本 demo 自己记录 + Toast；未来战斗系统可订阅）。</summary>
public static class SkillTreeEvents
{
    public static event Action<string, string>? Triggered;

    internal static void Raise(string name, string nodeId)
    {
        Console.WriteLine($"[skill-event] {name} ({nodeId})");
        try
        {
            Triggered?.Invoke(name, nodeId);
        }
        catch (Exception e)
        {
            Console.WriteLine($"[skill-event] handler 异常：{e.Message}");
        }
    }
}
