// battle-test 配置单源（M9 S6）：LEMON_BSK_* 开关、布阵几何、单位表、配色、技能参数、
// 预算常量、共享 LCG，以及运行时解析出的 spriteId / clipId（资产单源 =
// BattleAssetIds.g.cs 生成物）。
//
// 静态字段跨局存活（SDK 纪律）：Load() 在 BattleSkills.Start() 首行按环境变量重解析；
// Reset() 由 BattleFx.ResetStatics()（Events.PlayResetHook）调用，回默认并复位 LCG。
// 例外：Sepr 的静态初值按环境变量取——Awake()（早于 Start）就要用它调分离力。
using System;
using System.Globalization;
using Lemon;

namespace Game;

internal static class BattleConfig
{
    public const string EnvPrefix = "LEMON_BSK_";

    // ---- 开关（LEMON_BSK_*；非法值回落默认并照实打印）----
    public static int PerSide = 30000;        // 兵力/边（PER_SIDE，钳 1000–60000）
    public static float Fire = 2f;            // 射手间隔秒（FIRE，> 0）
    public static int Skills = SkillsTypical; // SKILLS：0 off / 1 typical / 2 extreme
    public static int Zones = 10;             // 常驻区域数（ZONES）
    public static int Burst = 30;             // 极限档同帧连放区域数（BURST）
    public static int BurstPeriod = 360;      // 连放周期帧（BURST_PERIOD）
    public static int SyncTick;               // 1 = 区域 tick 同相（SYNC_TICK）
    public static int Flash = FlashList;      // FLASH：0 off / 1 naive / 2 batch / 3 list（默认）
    public static int Fx = 1;                 // FX：0 关血迹/火花/飘字
    public static int Frames = 1800;          // 总帧数（FRAMES；裁决 = FRAMES-30）
    public static int Sepr = ReadSepr();      // 分离半径（SEPR，Awake 用；Reset 再读）

    public const int SkillsOff = 0, SkillsTypical = 1, SkillsExtreme = 2;
    public const int FlashOff = 0, FlashNaive = 1, FlashBatch = 2, FlashList = 3;

    // ---- 阵营与配色（RGBA 组包：r | g<<8 | b<<16 | a<<24）----
    public const uint RedTeam = 1, BlueTeam = 3; // 默认势力表敌对对 = 1↔3
    public const uint RedTint = 0xFF6E6EFFu;     // 红队队色
    public const uint BlueTint = 0xFFFF8C6Eu;    // 蓝队队色
    public const uint FlashTint = 0xFF4040FFu;   // 受击闪红

    // ---- 布阵几何（180 行 × 167 列 = 30000；占满 1280×720 视野）----
    public const int Rows = 180;               // 阵高行数
    public const float PitchY = 4.0f;          // 行距
    public const float PitchX = 3.8f;          // 列距
    public const float FrontGap = 4.0f;        // 前排距中线（两军前沿隔 8 px）

    // ---- 单位表 ----
    public const int SeedPerFrame = 350;       // 开局分帧播种/边（700/帧 < 批量结构余量 1024；86 帧铺满 3 万）
    public const int RefillPerFrame = 300;     // 稳态补充/边/帧（含施法者重生）
    public const int CastersPerSide = 12;      // 施法者数/边（最前 12 个位）
    public const float UnitScale = 0.25f;      // 单位缩放（16×32 格 → 4×8 px）
    public const float CasterScale = 0.4f;     // 施法者缩放
    public const float MonsterHp = 45f;        // 怪物行（t 0..5）
    public const float HeroHp = 70f;           // 英雄行（t 6..10）
    public const float CasterHp = 400f;        // 施法者
    public const float ShooterRange = 320f;    // 射手视距
    public const float RefillXMin = 560f;      // 补充兵 |x| 下限（后半屏）
    public const float RefillXSpan = 76f;      // 补充兵 |x| 抖动跨度
    public const float RefillYHalf = 360f;     // 补充兵 y 半幅

    // ---- 通用组件位 ----
    public const byte SrEnabled = 0x04;        // SpriteRenderer.Flags bit2 启用
    public const byte SrKeepMask = 0xF8;       // 其余位（flipX/flipY/ySort）保留

    // ---- 区域技能（技能 1/2）----
    public const int ZoneExpireRing = 1024;    // 区域存活记账环（帧 & 1023）
    public const int ZoneExpireMask = ZoneExpireRing - 1;
    public const int FireWallLifeFrames = 240; // 火墙 4 s
    public const int PoisonLifeFrames = 480;   // 毒沼 8 s
    public const int ZoneBurstStartFrame = 420; // 极限档连放起点帧
    public const int ZoneTickPhaseCycle = 30;  // tick 相位序号模（< 一个 tick 周期）
    public const float TickPhaseStep = 0.013f; // 区域 tick 相位错开步长秒
    public const float ZoneRadius = 200f;      // 区域半径
    public const float FireWallDps = 10f;      // 火墙 10 × 0.4 = 4 / tick
    public const float FireWallTick = 0.4f;
    public const float PoisonDps = 4f;         // 毒沼 4 × 0.5 = 2 / tick
    public const float PoisonTick = 0.5f;
    public const float CycloneDps = 12.5f;     // 旋风 12.5 × 0.4 = 5 / tick
    public const float CycloneTick = 0.4f;
    public const float CycloneRadius = 80f;
    public const float CycloneSpeed = 120f;
    public const float CycloneLife = 5f;
    public const float SwordDps = 75f;         // 飞剑 75 × 0.4 = 30 / tick
    public const float SwordTick = 0.4f;
    public const float SwordPhaseStep = 0.011f;
    public const float SwordRadius = 14f;
    public const float SwordSpeed = 256f;
    public const int SwordCount = 36;

    // ---- 弹体技能（技能 3–7：每边节拍帧）----
    public const int CyclonePeriod = 180, CycloneCount = 2;
    public const int SparkPeriod = 150, SparkCount = 18;
    public const int ArrowPeriod = 300, ArrowCount = 120, ArrowBatch = 40;
    public const float ArrowSpeed = 420f, ArrowLife = 1.2f;   // 箭雨：下落箭
    public const float SparkSpeed = 320f, SparkLife = 3f;     // 冲击波：朝敌方 120° 扇面
    public const float SparkArcDeg = 120f;
    public const int SwordPeriod = 300;
    public const int FireballPeriod = 120, FireballCount = 8;
    public const float FireballSpeed = 200f, FireballLife = 4f; // 火球：800 px 射程

    // ---- 特效预算 ----
    public const int BloodPoolCap = 2048;      // 血迹环形池
    public const int BloodPrewarmPerFrame = 256; // 预热/帧（8 帧铺满）
    public const int BloodPrewarmStartFrame = 30;
    public const int BloodBudgetPerFrame = 48; // 血迹/帧（小渍与阵亡大渍共享）
    public const int SparkBudgetPerFrame = 6;  // 火花/帧
    public const int TextBudgetPerFrame = 12;  // 飘字/帧
    public const int BloodSample = 8;          // 每 8 次命中取样一次小渍
    public const int SparkSample = 32;         // 每 32 次命中取样一次火花
    public const int TextSample = 16;          // 每 16 次命中取样一次飘字
    public const int NaiveFlashCap = 1 << 16;  // naive 闪红列表上限
    public const int FlashFrameSpan = 6;       // 闪红持续帧
    public const int CensusInterval = 30;      // 抽样普查间隔帧
    public const int IdRingBits = 17;
    public const int IdRingCap = 1 << IdRingBits;      // 单位 id 环容量（13 万 ≥ 2 × 兵力）
    public const uint IdRingMask = IdRingCap - 1;
    public const int CensusSample = 2048;              // 抽样数（步长 = 容量 / 抽样数 = 64）
    public const float OnscreenFracFloor = 0.6f;       // 裁决：窗内屏内占比最小值下限
    // 裁决：窗内兵力最低值占 perSide 的下限（按技能档）
    public const float AliveMinFracOff = 0.9f, AliveMinFracTypical = 0.8f, AliveMinFracExtreme = 0.5f;
    public static float AliveMinFrac => Skills == SkillsOff ? AliveMinFracOff
        : Skills == SkillsExtreme ? AliveMinFracExtreme : AliveMinFracTypical;
    public const int WindowStartFrame = 240;   // 测量窗起点
    public const int HudIntervalFrames = 30;   // HUD/存档节拍

    // ---- 编队代理模式（SquadBattle / Scenes/BattleSquad.scene；逐单位模式零影响）----
    // 视觉仍是 PerSide 名成员/边；逻辑侧只有 SquadsPerSide 个编队。成员数由
    // LEMON_BSK_SQUAD_MEMBERS 定（10–500），每队 HP 由 LEMON_BSK_SQUAD_HP 定。
    public static int SquadMembersPerSquad = 100; // SQUAD_MEMBERS（钳 10–500）
    public static float SquadHp = 90f;            // SQUAD_HP（钳 10–5000；90 ≈ 阵亡 45 队/s）
    public const int SquadSpawnPerFrame = 6;      // 播种/重生预算（队/帧；101 实体/队 < D5 余量 1024）
    public const int SquadRespawnDelay = 45;      // 阵亡 → 同槽重生延迟帧（0.75s，阵线不留大空档）
    public const float VolleyDamage = 8f;         // 每发齐射伤害
    public const int SquadRows = 18;              // 队阵行数（列数 = 17；取前 300 队）
    public const float SquadPitchY = 40f;         // 队行距（18 行合 720 高居中）
    public const float SquadPitchX = 38f;         // 队列距（17 列 20..628 全在屏内；40 会到 660）
    public const float SquadFrontGap = 20f;       // 前排距中线
    public const int SquadCastersPerSide = 12;    // 施法编队数/边（按 stride 分散）
    public const int SquadFlashMembers = 8;       // 每次命中抽多少个成员闪红
    public const int SquadBloodPoolCap = 1024;    // 血迹环形池
    public const int SquadBloodPrewarmPerFrame = 128;
    public const float SquadOnscreenFracFloor = 0.95f; // 裁决：屏内占比下限
    // P0 观感：成员局部间距（与生成器 prefab 一致）、队根低频摆动、前排推挤、补员显形速率
    public const float SquadMemberPitchX = 3.8f;
    public const float SquadMemberPitchY = 4.0f;
    public const float SquadSwayX = 2.5f;             // 队根横向摆动幅度（px）
    public const float SquadSwayY = 4.0f;             // 队根纵向摆动幅度（px）
    public const float SquadFrontPush = 8.0f;         // 前排向敌推挤幅度（px）
    public const int SquadGrowPerFrame = 6;           // 补员/重生时每帧显形的成员数
    public const int SquadTargetColumns = 3;          // 齐射只在前 N 列（N×18 队）里取最近，避免集中点名
    public const float SquadMarchDist = 200f;         // 开局后撤距离（两军向中线推进 px）
    public const float SquadMarchSpeed = 90f;         // 推进速度（px/s；200px ≈ 2.2s 接敌）
    public static int SquadsPerSide => Math.Max(1, PerSide / SquadMembersPerSquad);

    // ---- 共享 LCG（零 RNG；续战也同序列）----
    public const ulong LcgSeed = 0x9E3779B97F4A7C15ul;
    public static ulong Seed = LcgSeed;   // 玩法流种子（LEMON_BSK_SEED；换种子 = 换一条战场轨迹）
    public static ulong Lcg = LcgSeed;

    // 表现层专用 LCG（血迹 / 火花 / 区域火焰旋转 / 诊断抽样——不影响模拟的抽样）：
    // 与玩法流分开，FX 开关才不改变模拟轨迹（A/B 才是同一个战场；首版共用一条流，
    // 实测 FX=0 与 FX=1 的区域命中数差 38%）。
    public const ulong LcgFxSeed = 0x2545F4914F6CDD1Dul;
    public static ulong LcgFx = LcgFxSeed;

    // ---- 运行时解析（Load 内重解析；spriteId 0 = 资产没加载，启动行照实打印）----
    public static uint UnitsSprite, ZonesSprite;
    public static uint RingClip, FireLoopClip, SmokeLoopClip, HitOnceClip;
    public static readonly uint[] WalkClipIds = new uint[11];
    public static readonly uint[] BloodClipIds = new uint[16];
    public static readonly uint[] ProjClipIds = new uint[8];

    private static readonly string[] s_skillNames = { "off", "typical", "extreme" };
    private static readonly string[] s_flashNames = { "off", "naive", "batch", "list" };

    public static string SkillsName => Skills == SkillsOff ? "off"
        : Skills == SkillsExtreme ? "extreme" : "typical";
    public static string FlashName => Flash == FlashOff ? "off"
        : Flash == FlashNaive ? "naive" : Flash == FlashBatch ? "batch" : "list";

    public static float Rand()
    {
        Lcg = Lcg * 6364136223846793005ul + 1442695040888963407ul;
        return ((Lcg >> 33) & 0xFFFFFF) / (float)0x1000000;
    }

    public static float RandFx()
    {
        LcgFx = LcgFx * 6364136223846793005ul + 1442695040888963407ul;
        return ((LcgFx >> 33) & 0xFFFFFF) / (float)0x1000000;
    }

    public static uint Next()
    {
        Lcg = Lcg * 6364136223846793005ul + 1442695040888963407ul;
        return (uint)(Lcg >> 33);
    }

    public static uint TeamOf(int side) => side == 0 ? RedTeam : BlueTeam;
    public static int SideOf(uint team) => team == RedTeam ? 0 : 1;
    public static uint EnemyOf(uint team) => team == RedTeam ? BlueTeam : RedTeam;
    public static float SideSign(uint team) => team == RedTeam ? -1f : 1f;
    public static uint TeamTint(uint team) => team == RedTeam ? RedTint : BlueTint;

    /// <summary>解析开关 + 资产 id，并打印一行启动读数（units/zones 的 spriteId 为 0
    /// = 资产没加载，原样打出便于发现）。</summary>
    public static void Load()
    {
        PerSide = EnvInt("PER_SIDE", 30000, 1000, 60000);
        Fire = EnvFloat("FIRE", 2f);
        Skills = EnvChoice("SKILLS", SkillsTypical, "typical", s_skillNames);
        Zones = EnvInt("ZONES", 10, 0, 1024);
        Burst = EnvInt("BURST", 30, 0, 1024);
        BurstPeriod = EnvInt("BURST_PERIOD", 360, 1, 1000000);
        SyncTick = EnvInt("SYNC_TICK", 0, 0, 1);
        Flash = EnvChoice("FLASH", FlashList, "list", s_flashNames);
        Fx = EnvInt("FX", 1, 0, 1);
        Frames = EnvInt("FRAMES", 1800, 300, 1000000);
        SquadMembersPerSquad = EnvInt("SQUAD_MEMBERS", 100, 10, 500);
        SquadHp = EnvFloatRange("SQUAD_HP", 90f, 10f, 5000f);
        Sepr = ReadSepr();
        Seed = EnvUlong("SEED", LcgSeed);
        Lcg = Seed;
        LcgFx = LcgFxSeed;

        UnitsSprite = Assets.SpriteOf(BattleAssetIds.UnitsSheet);
        ZonesSprite = Assets.SpriteOf(BattleAssetIds.FxZones);
        for (int i = 0; i < WalkClipIds.Length; ++i)
            WalkClipIds[i] = Anim.ClipId(BattleAssetIds.WalkClips[i]);
        for (int i = 0; i < BloodClipIds.Length; ++i)
            BloodClipIds[i] = Anim.ClipId(BattleAssetIds.BloodClips[i]);
        for (int i = 0; i < ProjClipIds.Length; ++i)
            ProjClipIds[i] = Anim.ClipId(BattleAssetIds.ProjClips[i]);
        RingClip = Anim.ClipId(BattleAssetIds.Ring);
        FireLoopClip = Anim.ClipId(BattleAssetIds.FireLoop);
        SmokeLoopClip = Anim.ClipId(BattleAssetIds.SmokeLoop);
        HitOnceClip = Anim.ClipId(BattleAssetIds.HitOnce);

        // 小数先按 InvariantCulture 落串：裁决/启动行必须 ASCII（小数点不随系统区域变）
        string fireText = Fire.ToString("0.###", CultureInfo.InvariantCulture);
        Console.Error.WriteLine(
            $"[bsk] ready perSide={PerSide} fire={fireText} skills={SkillsName} " +
            $"flash={FlashName} fx={Fx} sepr={Sepr} seed={Seed} units={UnitsSprite} zones={ZonesSprite} => OK");
    }

    /// <summary>静态状态复位（PlayResetHook）：开关回默认、LCG 回种、资产 id 清零
    ///（下一局 Load 重解析）。Sepr 重读环境变量——下局 Awake 早于 Load。</summary>
    public static void Reset()
    {
        PerSide = 30000;
        Fire = 2f;
        Skills = SkillsTypical;
        Zones = 10;
        Burst = 30;
        BurstPeriod = 360;
        SyncTick = 0;
        Flash = FlashList;
        Fx = 1;
        Frames = 1800;
        SquadMembersPerSquad = 100;
        SquadHp = 90f;
        // Sepr 不在此重置：它是环境变量配置（静态初值已按 env 取，Load 每局再取），
        // 下局 Awake 早于 Load——回 12 反而错。本方法在 PlayResetHook（事件回调）里
        // 执行，避免重复读环境带来的托管分配。
        Seed = LcgSeed;
        Lcg = Seed;
        LcgFx = LcgFxSeed;
        UnitsSprite = ZonesSprite = 0;
        RingClip = FireLoopClip = SmokeLoopClip = HitOnceClip = 0;
        Array.Clear(WalkClipIds);
        Array.Clear(BloodClipIds);
        Array.Clear(ProjClipIds);
    }

    // ---- 环境变量解析（启动期一次性；插值/字符串只在此处）----

    private static string? Env(string name)
        => Environment.GetEnvironmentVariable(EnvPrefix + name);

    private static void WarnFallback(string name, string? raw, string def)
        => Console.Error.WriteLine($"[bsk] env {name}='{raw}' 非法 → 回落 {def}");

    private static int EnvInt(string name, int def, int lo, int hi)
    {
        string? raw = Env(name);
        if (string.IsNullOrEmpty(raw)) return def;
        if (!int.TryParse(raw.Trim(), NumberStyles.Integer, CultureInfo.InvariantCulture,
                          out int v)) {
            WarnFallback(name, raw, def.ToString(CultureInfo.InvariantCulture));
            return def;
        }
        if (v < lo || v > hi) {
            int clamped = v < lo ? lo : hi;
            Console.Error.WriteLine($"[bsk] env {name}={v} 越界 → 钳 {clamped}");
            return clamped;
        }
        return v;
    }

    private static float EnvFloat(string name, float def)
    {
        string? raw = Env(name);
        if (string.IsNullOrEmpty(raw)) return def;
        if (!float.TryParse(raw.Trim(), NumberStyles.Float, CultureInfo.InvariantCulture,
                            out float v) || !float.IsFinite(v) || v <= 0f) {
            WarnFallback(name, raw, def.ToString("0.###", CultureInfo.InvariantCulture));
            return def;
        }
        return v;
    }

    /// <summary>带上下限的浮点解析（SQUAD_HP：先判非法再钳，与 EnvInt 同口径）。</summary>
    private static float EnvFloatRange(string name, float def, float lo, float hi)
    {
        string? raw = Env(name);
        if (string.IsNullOrEmpty(raw)) return def;
        if (!float.TryParse(raw.Trim(), NumberStyles.Float, CultureInfo.InvariantCulture,
                            out float v) || !float.IsFinite(v)) {
            WarnFallback(name, raw, def.ToString("0.###", CultureInfo.InvariantCulture));
            return def;
        }
        if (v < lo || v > hi) {
            float clamped = v < lo ? lo : hi;
            Console.Error.WriteLine(
                $"[bsk] env {name}={v.ToString("0.###", CultureInfo.InvariantCulture)} " +
                $"越界 → 钳 {clamped.ToString("0.###", CultureInfo.InvariantCulture)}");
            return clamped;
        }
        return v;
    }

    private static ulong EnvUlong(string name, ulong def)
    {
        string? raw = Env(name);
        if (string.IsNullOrEmpty(raw)) return def;
        if (!ulong.TryParse(raw.Trim(), NumberStyles.Integer, CultureInfo.InvariantCulture,
                            out ulong v) || v == 0) {
            WarnFallback(name, raw, def.ToString(CultureInfo.InvariantCulture));
            return def;
        }
        return v;
    }

    private static int EnvChoice(string name, int def, string defName, string[] names)
    {
        string? raw = Env(name);
        if (string.IsNullOrEmpty(raw)) return def;
        string v = raw.Trim();
        for (int i = 0; i < names.Length; ++i)
            if (string.Equals(v, names[i], StringComparison.OrdinalIgnoreCase)) return i;
        WarnFallback(name, raw, defName);
        return def;
    }

    /// <summary>SEPR 专用读取（字面量键、不拼字符串）：静态初值 / Load / Reset 三处都要，
    /// 其中 Reset 在 PlayResetHook（事件回调）里执行——正常路径零托管分配。</summary>
    private static int ReadSepr()
    {
        string? raw = Environment.GetEnvironmentVariable("LEMON_BSK_SEPR");
        if (string.IsNullOrEmpty(raw)) return 12;
        if (!int.TryParse(raw, NumberStyles.Integer, CultureInfo.InvariantCulture, out int v)) {
            WarnFallback("SEPR", raw, "12");
            return 12;
        }
        if (v < 0) {
            Console.Error.WriteLine($"[bsk] env SEPR={v} 越界 → 钳 0");
            return 0;
        }
        if (v > 64) {
            Console.Error.WriteLine($"[bsk] env SEPR={v} 越界 → 钳 64");
            return 64;
        }
        return v;
    }
}
