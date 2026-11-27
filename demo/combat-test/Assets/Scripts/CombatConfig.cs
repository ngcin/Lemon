// 资产 GUID / clipId 单源（与 tools/gen-project.py 的 G 表逐项对应）。
// Flying Sword 参数逐项对齐 TestDemo 104 - Flying Sword.skill / .trigger
// （36 把环射 / 256px/s / 4s±1s / 160px 追踪 180°/s / 穿透 / 400ms 重复命中）。
using Lemon;

public static class CombatConfig
{
    public const string MobSheet   = "f9c7da426c2864a8";
    public const string HitSheet   = "f11be81921828203";
    public const string SwordSprite= "507bc4da5e96ac17";
    public const string OrbSheet   = "79b6fc8abcfbab7b";

    public const string PIdle   = "cce9a84077dd6564";
    public const string PWalk   = "6f853b041b24d30d";
    public const string PAttack = "105a2508b563bcfa";
    public const string PHurt   = "5586d3de51c27671";
    public const string PDeath  = "7cc0641ba4959170";
    public const string MIdle   = "d4bad8286dd88b7b";
    public const string MWalk   = "d515b23d450dfcd6";
    public const string MAttack = "f5fd0ed93e92ef39";
    public const string MHurt   = "372119d67d9944ba";
    public const string MDeath  = "35e45a7bc54f6ded";
    public const string ImpactClip= "5564b4e84c481a97";
    public const string OrbClip   = "7e6b8d9348fe1257";

    public static readonly uint PIdleId   = Anim.ClipId(PIdle);
    public static readonly uint PWalkId   = Anim.ClipId(PWalk);
    public static readonly uint PAttackId = Anim.ClipId(PAttack);
    public static readonly uint PHurtId   = Anim.ClipId(PHurt);
    public static readonly uint PDeathId  = Anim.ClipId(PDeath);
    public static readonly uint MIdleId   = Anim.ClipId(MIdle);
    public static readonly uint MWalkId   = Anim.ClipId(MWalk);
    public static readonly uint MAttackId = Anim.ClipId(MAttack);
    public static readonly uint MHurtId   = Anim.ClipId(MHurt);
    public static readonly uint MDeathId  = Anim.ClipId(MDeath);
    public static readonly uint ImpactId  = Anim.ClipId(ImpactClip);
    public static readonly uint OrbClipId = Anim.ClipId(OrbClip);

    public const uint White = 0xFFFFFFFFu;
    public const uint Flash = 0xFFB0F0FFu; // 受击闪白（偏冷白；RGBA）
    public const byte SrFlipX = 0x01;
    public const byte SrEnabled = 0x04;
    public const byte SrYSort = 0x08; // M12 批②（ADR-026 D3）：诊断夹具 LEMON_COMBAT_YSORT=1 用

    // ---- 伤害飘字配色（RGBA 序：r | g<<8 | b<<16 | a<<24）------------------
    public const uint DmgSword = 0xFF3CD0FFu; // 飞剑 30：暖黄
    public const uint DmgOrb   = 0xFF2080FFu; // 火球 15：橙
    public const uint DmgMelee = 0xFFFFFFFFu; // 近战直伤：白
    public const uint DmgPlayer= 0xFF3030FFu; // 玩家受击：红

    // ---- Flying Sword（TestDemo 原值）--------------------------------------
    // 用户拍板：每次释放固定 500 把飞剑
    public const int SwordCount = 500;
    public const float SwordSpeed = 256f;      // 16 tiles/s × 16px
    public const int SwordLifeMinFrames = 180; // duration 4000ms − 1000ms
    public const int SwordLifeSpanFrames = 121;// ….. +1000ms（3000..5000ms）
    public const float HomingRange = 160f;     // range 10 tiles × 16px（相对施法者）
    public const float TurnBaseDeg = 180f;     // angularSpeed 180°/s
    public const float TurnDevDeg = 90f;       // angularSpeedDev ±90°/s
    public const float SwordHitRadius = 4f;    // shape.radius 0.25 tile × 16px
    public const int HitIntervalFrames = 24;   // hitInterval 400ms @60Hz
    // 剑 sprite 已烘焙「白刃 + 青色光束/光晕」→ 每把剑视觉一致，无点光/拖尾实体差异
    public const float SwordScale = 0.11f;     // 剑身 ~84px、光束 ~99px（对照原作截图比例）
    public const uint SwordTint = 0xFFFFFFFFu; // 白刃 tint
    public const float PlayerAttack = 20f;     // Warrior 基础 Attack
    public const float MobDefense = 10f;       // 怪物 Defense（伤害 = Atk×2−Def = 30）
    public const int SkillCooldownFrames = 180; // 用户反馈：30s 太长 → 3s

    // ---- Fire Orbit（环身火球）--------------------------------------------
    // 8 颗火球绕玩家匀速旋转，每颗独立 Hazard 命中；持续 8s / CD 10s。
    public const int OrbCount = 8;
    public const float OrbRadius = 90f;          // 轨道半径（px，世界坐标；清出玩家身位）
    public const float OrbAngularSpeedDeg = 240f;// 240°/s ≈ 0.67 圈/秒
    public const int OrbLifeFrames = 480;        // 8s @60Hz
    public const int OrbCooldownFrames = 600;    // 10s @60Hz
    public const float OrbHitRadius = 16f;       // 单颗火球判定半径
    public const int OrbHitIntervalFrames = 15;  // 0.25s 重复命中节拍
    public const float OrbHitDamage = 15f;       // 每拍伤害（与飞剑 30 区分，便于统计）
    public const float OrbScale = 1.55f;         // 128×48 帧 → 198×74 世界像素（含光晕/彗尾）
    public const uint OrbTint = 0xFFFFFFFFu;
}
