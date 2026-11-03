# M8.5 评审批⑬ 模板与演示脚本（8 条，三源同步）

Status: closed（2026-11-03 机器面收口；条目号 =
[评审报告](../../Reports/2026-11-03-m85-code-review.md) §三 编号；排期见
[总排期](./2026-11-03-m85-review-remediation-schedule.md) 批⑬ 节）

> 范围：中 #25·26·27 / 低 #87·88·89·90·91。
> 三源同步纪律：模板真源 = `Editor/Templates/VsTemplateGen.cpp` raw string
>（改它，落盘 `Templates/vs-survivor/` 随 `--gen-vs-template` 重生成对拍）+
> demo 同形副本（`demo/ui-test/Game/PlayerCombat.cs`、`demo/svr-test/Assets/Scripts/`）。
> 门禁：template-chain / script-chain / td-author-path / final acceptance /
> `--gen-vs-template` 重生成 diff 复核（guid 漂移除外）。
> [DevLog](../../DevLog/2026-11-03-m85-b13-templates-demo-scripts.md)。

## 逐条清单（全部勾销）

| # | 条目 | 落法 | 状态 |
|---|---|---|---|
| 25 | _blades 不入包，热重载后旧刃常驻 + 每帧补新刃（数量/伤害区随重载叠加） | **刃句柄逐槽入包**（`bn` 计数 + `b<i>` ulong 键——报告两建议案均需引擎新面（Meta 反查 API/常驻系统），改用项目内 `_ally` 既定先例「实体跨域存活只迁句柄」，效果等价：OnHotReloadIn Alive 校验认领、UpdateBlades 只补差）；三源 = 模板 PlayerCombat + VsTemplateGen + ui-test PlayerCombat + svr-test PlayerBehaviour（同病顺手收） | ✅ |
| 26 | Start→LoadTables 热重载后重跑，覆盖 _bladeCount 与 Shooter.Interval（射速升级被吞） | LoadTables 只装载缓存（_upgrades/_weapons 新实例空表必须重填——报告建议的整函数跳过不可行）+ 表默认值拆存快照（`_bladeDefaultCount`/`_shootDefaultInterval`）→ `ApplyTableDefaults()` 仅首局落运行态（`_defaultsApplied` 旗标随包走）；Interval 是引擎组件跨域自存活，跳过重写即保值；三源同 #25 | ✅ |
| 27 | LoadingScreenDriver 只写 staging 不 Apply——加载屏装载期不显示（holdGate 形态永不出现） | 三写口全补 `UI.Apply()`（Begin Show 后 / Update 写后 / isDone Hide 后）；两份（模板 + svr-test）同形；script-tests 钉板 = TestScript `LoadingApplyProbeBehaviour`（typeId 33 表尾）帧1 只写不 Apply（阴性）→ 帧2 写+Apply 冲刷积压（阳性 SetAttr(load-bar,73) 恰 2 条） | ✅ |
| 87 | 自愈循环不查 Alive：prefab guid 坏 → 每帧 N 次失败实例化 + N 条 warn 刷屏 | `!g.Alive` → warn-once（实例旗标 `_bladeWarned`）+ break；三处同形（模板/ui-test PlayerCombat + svr-test PlayerBehaviour——后者文案类名随改） | ✅ |
| 88 | _reviveUsed 不入包：热重载白送一条命 | `revive` 键入包（与模板版同口径）；Die 分叉过时注释（「随新实例自然归零」）顺正 | ✅ |
| 89 | DayNightCycle Start 重跑把 Global 灯硬重置回晨帧（与「无视觉跳变」注释相反） | `_seeded` 旗标门控初始落帧 + 入包 | ✅ |
| 90 | AnyStateProbe 热重载重挂打回 WaitIdle，Animator2D 驻留 Death → 1s 误判 FAIL 污染 anytest.verdict | 探针自愈：Start 里 `Cur() != kIdle` 先 `Anim.Play(gameObject, kIdle)` 重置回 entry 从头验收（首次 Play cur 已 Idle 不重放）；比 _phase/_t 入包更符合「验收重跑」语义 | ✅ |
| 91 | 边沿位 prevPause/prevConfirm 不入包（重载后按住键凭空触发）+ 结算文案重灌空白 | `pPause`/`pConfirm`（svr-test 加 `pAttack`）入包 + OnDocReloaded Results 分支空串闸（`resTitle.Length > 0` 才重灌——string 白名单外，空 = 无可重灌）；三源 = 模板 GameFlow + VsTemplateGen + svr-test GameFlow | ✅ |

## 选型记录

- **#25 句柄入包 vs Meta.PrefabId 反查/IForEachSystem 登记表**：报告两建议案均
  需新引擎面（SDK 无按组件反查 API——DayNightCycle 类注既示；IForEachSystem =
  每帧常驻系统，教学模板过重）。`bag.Set("ally", _ally)` 是 M7c 批⑨ 以来的既定
  先例，刃数 ≤10 键开销可忽略，热重载不换 World ⇒ id 稳定，Alive 校验足矣。
- **#26 快照拆分 vs 整函数跳过**：报告建议 `_tablesLoaded` 跳过 LoadTables——
  但 `_upgrades`/`_weapons` 是实例 List，热重载换新实例即空表，跳过装载 =
  三选一/换弹种永久哑火。拆「装载（每次）/ 默认值写运行态（仅首局）」两段，
  语义面完整保值（表缓存重建 + 升级态不吞）。

## 验收记录（2026-11-03）

- 构建 ✅ 零警告 / ctest 4/4：script-tests **2,049**（+3 = #27 阴/阳 + Apply
  冲刷计数；两处精确名单断言随 typeId 33 更新 33→34）· engine-tests 35,252 持平
  （引擎零改动）。
- 三源一致性：`--gen-vs-template` 重生成 → 6 个 .cs 逐字节一致，余 diff 全为
  guid 漂移（.meta/.prefab/.scene/manifest——生成期随机，已知噪声）。
- 回归 full **29/29**：template-chain（模板向导拷贝→build→Play 全流程态）/
  script-chain / td-author-path / final acceptance 全绿；金回放三档零重录。
- dotnet 三项目（TestScript/svr-test/ui-test）构建零错；svr-test 产物直落
  `.lemon/bin/`，ui-test 手拷（既有装配口径）。
- 真人面：#27 加载屏装载期可见性 / #25·26 热重载升级保值 / #89 天色不跳变——
  归 M8.5 段末真人走查窗（与既有待办合并，不单独设期）。
