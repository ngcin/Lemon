// battle-test 技能实体搭建（M9 S6）：7 个技能全部用原生件拼（Hazard / Projectile /
// Velocity / Animator2D），外加 SpawnVisual 小工具。伤害值按 tick 结算后互不相同
//（子弹 8 / 火墙 4 / 毒沼 2 / 旋风 5 / 冲击波 6 / 箭 7 / 飞剑 30 / 火球 15），
// 脚本侧按 Hit.P0 分类计数——各 Dps 已按 Dps × TickInterval 反推，勿改。
//
// 关键语义（B7）：
//   * 出生当帧不可见：引擎 NativeSpawnSprite 只在 spriteId != 0 时 emplace
//     SpriteRenderer（ScriptHost.cpp）——Spawn(0) 连渲染器都没有，Animator2D 的
//     写格路径（TryGet<SpriteRenderer>）会永远落空。故统一走 SpawnEntity：以有效
//     图集 id 建实体（拿到 SpriteRenderer），同帧把 SpriteId 归零（渲染提取在
//     模拟步末尾，IsValidSprite(0) = false → 当帧不画），下一帧动画系统写入正确
//     切片格——观感与批文件"Instantiate.Spawn(0)"的意图一致，且不会把整张图集
//     按缩放画出来（区域 3.125× 时是 1600² 像素的过度绘制）；
//   * SpriteRenderer 读改写（default(SpriteRenderer).Flags = 0 = 禁用）；
//   * 寿命载体 = Projectile{Speed, Lifetime, Damage = 0, Pierce = 0, HitRadius = 0,
//     Knockback = 0}（HitRadius = 0 保证载体自身不参与命中）；
//   * 每个实体 Meta.Team = 施法队（Hazard / 弹体只打敌对目标）。
using System;
using Lemon;
using Lemon.Interop;

namespace Game;

internal static class BattleCasts
{
    // 技能序号（Casts 下标）：区域按类型拆两项
    public const int CastFire = 0, CastPoison = 1, CastCyclone = 2, CastSpark = 3,
                     CastArrow = 4, CastSword = 5, CastFireball = 6;
    public static readonly int[] Casts = new int[7];

    private const uint kWhite = 0xFFFFFFFFu;
    private const uint kFallbackSprite = 1u; // hint 为 0（资产没加载）时的占位 id（随后归零）

    // 区域火焰/烟雾的四个固定偏移（整体按 Rand() * π 旋转）
    private static readonly Vec2[] kQuadOffsets = {
        new(60f, 60f), new(-60f, 60f), new(60f, -60f), new(-60f, -60f),
    };

    /// <summary>建实体并保证有 SpriteRenderer：以 hintSpriteId 为出生贴图，同帧把
    /// SpriteId 归零（见文件头 B7 说明——出生当帧不可见，下一帧动画写格）。</summary>
    public static GameObject SpawnEntity(uint hintSpriteId, Vec2 pos)
    {
        GameObject g = Instantiate.Spawn(hintSpriteId != 0 ? hintSpriteId : kFallbackSprite,
                                         pos);
        if (!g.Alive) return g;
        var sr = g.GetComponent<SpriteRenderer>();
        sr.SpriteId = 0;
        g.SetComponent(sr);
        return g;
    }

    /// <summary>通用表现实体：SpawnEntity → SpriteRenderer 读改写（tint/sort/保留位）
    /// → Transform2D → Animator2D → 寿命载体 → hz.Radius &gt; 0 时挂 Hazard。
    /// lifetime = 载体寿命唯一入口（写入 Projectile.Lifetime）。</summary>
    public static GameObject SpawnVisual(uint sheetSpriteId, uint clipId, Vec2 pos, float scale,
        float rot, uint tint, short sortOrder, bool loop, float lifetime,
        in Projectile proj, in Hazard hz)
    {
        GameObject g = SpawnEntity(sheetSpriteId, pos);
        if (!g.Alive) return g;

        var sr = g.GetComponent<SpriteRenderer>();
        sr.ColorRGBA = tint;
        sr.SortOrder = sortOrder;
        sr.Flags = (byte)((sr.Flags & BattleConfig.SrKeepMask) | BattleConfig.SrEnabled);
        g.SetComponent(sr);

        var tf = g.GetComponent<Transform2D>();
        tf.Pos = pos;
        tf.Rot = rot;
        tf.Scale = new Vec2(scale, scale);
        g.SetComponent(tf);

        g.SetComponent(new Animator2D {
            ClipId = clipId, Speed = 1f, Loop = loop ? (byte)1 : (byte)0, PlayOnStart = 1,
        });

        Projectile carrier = proj;
        carrier.Lifetime = lifetime;
        g.SetComponent(carrier);
        if (hz.Radius > 0f) g.SetComponent(hz);
        return g;
    }

    /// <summary>范围区域（技能 1/2）：1 个逻辑实体（ring clip + Hazard + 寿命载体）
    /// + 4 个火焰/烟雾循环实体。zoneSeq 驱动 tick 相位错开（SYNC_TICK=1 时同相）。</summary>
    public static void CastZone(uint team, Vec2 pos, bool poison, int zoneSeq)
    {
        float life = poison ? 8f : 4f;
        uint ringTint = poison
            ? 0x6090FF50u                                  // 毒沼：绿（alpha 0x60）
            : ((BattleConfig.TeamTint(team) & 0x00FFFFFFu) | 0x60000000u); // 队色 alpha 0x60
        var hazard = new Hazard {
            Dps = poison ? BattleConfig.PoisonDps : BattleConfig.FireWallDps,
            TickInterval = poison ? BattleConfig.PoisonTick : BattleConfig.FireWallTick,
            TickPhase = BattleConfig.SyncTick == 1
                ? 0f
                : (zoneSeq % BattleConfig.ZoneTickPhaseCycle) * BattleConfig.TickPhaseStep,
            Radius = BattleConfig.ZoneRadius,
        };
        var carrier = new Projectile {
            Speed = 0f, Damage = 0f, Pierce = 0, HitRadius = 0f, Knockback = 0f,
        };
        var ring = SpawnVisual(0, BattleConfig.RingClip, pos, 400f / 128f, 0f, ringTint,
                               -5, false, life, carrier, hazard);
        TagTeam(ring, team);

        uint clip = poison ? BattleConfig.SmokeLoopClip : BattleConfig.FireLoopClip;
        uint tint = poison ? 0xA0A0FF90u : 0xC0FFFFFFu;
        float rot = BattleConfig.RandFx() * MathF.PI; // 表现层抽样（火焰整体旋转）
        float cs = MathF.Cos(rot), sn = MathF.Sin(rot);
        for (int i = 0; i < kQuadOffsets.Length; ++i) {
            Vec2 o = kQuadOffsets[i];
            Vec2 p = pos + new Vec2(o.X * cs - o.Y * sn, o.X * sn + o.Y * cs);
            var v = SpawnVisual(0, clip, p, 1.6f, 0f, tint, 25, true, life, carrier, default);
            TagTeam(v, team);
        }
    }

    /// <summary>旋风（技能 3）：2 个移动区域——smoke_loop 视觉 + Hazard + 穿透寿命载体，
    /// 初速朝敌方（±20° 偏转）。</summary>
    public static void CastCyclones(uint team, Vec2 from)
    {
        float baseAngle = EnemyAngle(team);
        var carrier = new Projectile {
            Speed = BattleConfig.CycloneSpeed, Damage = 0f, Pierce = 255,
            HitRadius = 0f, Knockback = 0f,
        };
        for (int i = 0; i < BattleConfig.CycloneCount; ++i) {
            float angle = baseAngle + (BattleConfig.Rand() - 0.5f) * (40f * MathF.PI / 180f);
            var hazard = new Hazard {
                Dps = BattleConfig.CycloneDps,
                TickInterval = BattleConfig.CycloneTick,
                TickPhase = 0f,
                Radius = BattleConfig.CycloneRadius,
            };
            var g = SpawnVisual(0, BattleConfig.SmokeLoopClip, from, 2.0f, angle,
                                0xD0FFFFFFu, 26, true, BattleConfig.CycloneLife, carrier, hazard);
            TagTeam(g, team);
            if (!g.Alive) continue;
            g.SetComponent(new Velocity {
                V = new Vec2(MathF.Cos(angle), MathF.Sin(angle)) * BattleConfig.CycloneSpeed,
            });
        }
    }

    /// <summary>冲击波（技能 4）：18 发朝敌方的 120° 扇面（±60°），proj_00/01 交替，穿透 1。
    /// 初版全向放射：一半弹体飞向本方后方、够不到敌人（实测 7 次/秒命中），改扇面。</summary>
    public static void CastShockwave(uint team, Vec2 from)
    {
        var proj = new Projectile {
            Speed = BattleConfig.SparkSpeed, Damage = 6f, Pierce = 1, HitRadius = 6f,
            Knockback = 30f,
        };
        float arc = BattleConfig.SparkArcDeg * MathF.PI / 180f;
        float baseAngle = EnemyAngle(team) - arc * 0.5f;
        float step = arc / (BattleConfig.SparkCount - 1);
        for (int i = 0; i < BattleConfig.SparkCount; ++i) {
            float angle = baseAngle + i * step;
            uint clip = (i & 1) == 0 ? BattleConfig.ProjClipIds[0]
                                     : BattleConfig.ProjClipIds[1];
            var g = SpawnVisual(0, clip, from, 1f, angle, kWhite, 20, false,
                                BattleConfig.SparkLife, proj, default);
            TagTeam(g, team);
            if (!g.Alive) continue;
            g.SetComponent(new Velocity {
                V = new Vec2(MathF.Cos(angle), MathF.Sin(angle)) * BattleConfig.SparkSpeed,
            });
        }
    }

    /// <summary>箭雨（技能 5）：落点区域 = 敌方施法者位置 ± 200 的方阵；
    /// 分帧批次由调度侧计数（每批 ≤ 40 支）。</summary>
    public static void CastArrowRain(uint team, Vec2 target, int count)
    {
        var proj = new Projectile {
            Speed = BattleConfig.ArrowSpeed, Damage = 7f, Pierce = 2, HitRadius = 5f,
            Knockback = 20f,
        };
        for (int i = 0; i < count; ++i) {
            float x = target.X + (BattleConfig.Rand() - 0.5f) * 400f;
            float y = target.Y - 260f - BattleConfig.Rand() * 120f;
            var g = SpawnVisual(0, BattleConfig.ProjClipIds[5], new Vec2(x, y), 1f, 1.5708f,
                                kWhite, 20, false, BattleConfig.ArrowLife, proj, default);
            TagTeam(g, team);
            if (!g.Alive) continue;
            g.SetComponent(new Velocity { V = new Vec2(0f, BattleConfig.ArrowSpeed) });
        }
    }

    /// <summary>飞剑（技能 6）：36 把均分 360°，Hazard 半径 14 + 寿命 3–3.58 s 的载体。</summary>
    public static void CastSwords(uint team, Vec2 from)
    {
        const float step = MathF.PI * 2f / BattleConfig.SwordCount;
        for (int i = 0; i < BattleConfig.SwordCount; ++i) {
            float angle = i * step;
            var hazard = new Hazard {
                Dps = BattleConfig.SwordDps,
                TickInterval = BattleConfig.SwordTick,
                TickPhase = i * BattleConfig.SwordPhaseStep,
                Radius = BattleConfig.SwordRadius,
            };
            var proj = new Projectile {
                Speed = BattleConfig.SwordSpeed, Damage = 0f, Pierce = 255,
                HitRadius = 0f, Knockback = 0f,
            };
            float life = 3f + (i % 121) / 60f;
            var g = SpawnVisual(0, BattleConfig.ProjClipIds[4], from, 0.35f, angle, kWhite,
                                22, false, life, proj, hazard);
            TagTeam(g, team);
            if (!g.Alive) continue;
            g.SetComponent(new Velocity {
                V = new Vec2(MathF.Cos(angle), MathF.Sin(angle)) * BattleConfig.SwordSpeed,
            });
        }
    }

    /// <summary>火球（技能 7）：8 发扇形（朝敌方为中心 ±42° 均布）。初版 128 px/s × 3 s
    /// = 384 px 射程，后排施法者够不到敌人（实测 6 次/秒命中），提到 200 px/s × 4 s。</summary>
    public static void CastFireballs(uint team, Vec2 from)
    {
        float baseAngle = EnemyAngle(team);
        var proj = new Projectile {
            Speed = BattleConfig.FireballSpeed, Damage = 15f, Pierce = 0, HitRadius = 16f,
            Knockback = 60f,
        };
        const float spread = 84f * MathF.PI / 180f; // ±42°
        for (int i = 0; i < BattleConfig.FireballCount; ++i) {
            float angle = baseAngle - spread * 0.5f
                        + spread * i / (BattleConfig.FireballCount - 1);
            var g = SpawnVisual(0, BattleConfig.ProjClipIds[2], from, 1f, angle, kWhite,
                                21, false, BattleConfig.FireballLife, proj, default);
            TagTeam(g, team);
            if (!g.Alive) continue;
            g.SetComponent(new Velocity {
                V = new Vec2(MathF.Cos(angle), MathF.Sin(angle)) * BattleConfig.FireballSpeed,
            });
        }
    }

    /// <summary>受击火花（表现层）：hit_once 单次播放 0.3 s，无 Meta/Hazard。</summary>
    public static void SpawnSpark(Vec2 pos)
    {
        var carrier = new Projectile {
            Speed = 0f, Damage = 0f, Pierce = 0, HitRadius = 0f, Knockback = 0f,
        };
        SpawnVisual(0, BattleConfig.HitOnceClip, pos, 0.6f, BattleConfig.RandFx() * 6.2831853f,
                    kWhite, 28, false, 0.3f, carrier, default);
    }

    /// <summary>朝敌方的基准角（红队 +X = 0，蓝队 -X = π）。</summary>
    private static float EnemyAngle(uint team)
        => BattleConfig.SideSign(team) < 0f ? 0f : MathF.PI;

    /// <summary>写实体势力（Hazard / 弹体只打敌对目标）。</summary>
    private static void TagTeam(GameObject g, uint team)
    {
        if (!g.Alive) return;
        var meta = g.GetComponent<Meta>();
        meta.Team = team;
        g.SetComponent(meta);
    }

    /// <summary>技能计数清零（PlayResetHook）。</summary>
    public static void ResetStatics() => Array.Clear(Casts);
}
