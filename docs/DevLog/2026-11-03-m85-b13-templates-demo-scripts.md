# M8.5 评审批⑬ 模板与演示脚本 8 条（三源同步）— DevLog

2026-11-03 · 批文件 [Plans/M8.5/2026-11-03-b13-templates-demo-scripts.md](../Plans/M8.5/2026-11-03-b13-templates-demo-scripts.md)
· 输入 [评审报告](../Reports/2026-11-03-m85-code-review.md) §三 #25·26·27·87·88·89·90·91

## 改动面（引擎内核零改动——纯脚本/模板/生成器/测试）

**模板真源三同步**（VsTemplateGen.cpp raw string → `--gen-vs-template` 重生成
→ 落盘 `Templates/vs-survivor/Assets/Scripts/` 对拍逐字节一致）：

- `PlayerCombat.cs`（#25·26·87）：刃句柄逐槽入包（`bn` + `b<i>` ulong）+
  LoadTables 装载/默认值两段拆分（`_bladeDefaultCount`/`_shootDefaultInterval`
  快照 + `_defaultsApplied` 随包）+ 自愈循环 `!g.Alive` warn-once break。
- `GameFlow.cs`（#91）：`pPause`/`pConfirm` 入包 + OnDocReloaded Results 空串闸。
- `LoadingScreen.cs`（#27）：Begin/Update/isDone 三写口补 `UI.Apply()`。

**demo 同形副本**：

- `demo/ui-test/Game/PlayerCombat.cs`：#25·26·87 同款（模板直接拷贝体）。
- `demo/svr-test`：`PlayerBehaviour.cs`（#87 文案类名随改 + #88 `revive` 入包 +
  #25 同病刃句柄入包）/ `GameFlow.cs`（#91 含 `pAttack`）/ `LoadingScreen.cs`
  （#27 三写口）/ `DayNightCycle.cs`（#89 `_seeded` + 入包）/
  `AnyStateProbeBehaviour.cs`（#90 Start 自愈重置回 entry）。

**钉板**：`TestScript.cs` 新增 `LoadingApplyProbeBehaviour`（typeId 33 表尾；
帧1 只写不 Apply = 修复前旧病阴性对照，帧2 写+Apply = 冲刷阳性）；
`tests/script/main.cpp` TestUiSdk 段⑦（帧1 零 SetAttr / 帧2 SetAttr×2 且末条
load-bar=73）+ 两处精确名单断言 33→34（behaviours list / BehaviourTypeNames
表尾序）。

## 过程记录

- **#25 选型**：报告建议「Meta.PrefabId 扫既有刃」或「IForEachSystem 登记表」
  ——前者需 SDK 新反查 API（DayNightCycle 类注已明示没有），后者 = 每帧常驻
  系统（教学模板过重）。改用 `_ally` 先例（M7c 批⑨「实体本体跨域存活，只迁
  句柄」）：热重载不换 World ⇒ id 稳定，OnHotReloadIn Alive 校验认领，
  UpdateBlades while 补差自然完成「缺的补上」。svr-test PlayerBehaviour 的
  UpdateBlades/#87 段与模板同族同病，顺手同款收口。
- **#26 选型**：报告建议 `_tablesLoaded` 整跳 LoadTables——实测不可行：新实例
  的 `_upgrades`/`_weapons` 是空 List，跳装载 = 三选一/换弹种永久哑火
  （ApplyOption case 3 依赖 `_weapons` 缓存）。拆两段：装载段每次跑（缓存
  重建），默认值段（`_bladeCount`/`Shooter.Interval` 写运行态）仅首局
  （`_defaultsApplied` 入包）。Interval 是引擎组件、跨域自存活——跳过重写
  即保值，无需入包。
- **#27 钉板设计**：UiHooks 捕获设施（TestUiSdk 既有）+ 中途挂载探针自计帧。
  阴性断言钉死「staging 隔离」语义（Manual 10-ui「忘了调 = 屏上不动」的机器
  化），阳性断言钉死 Apply 冲刷积压（帧1 两条 + 帧2 一条同键异值不去重 →
  SetAttr 恰 2、末条 73——顺带钉 DedupSkip 只跳同值）。
- **回归首跑无红**：anim-chain 等 29 步全绿（本批不触编辑器面板/Play 契约——
  与批⑫ 的时序重排教训相反，脚本面改动与冒烟契约正交）。
- script-tests 2,046 → **2,049**（+3）；typeId 表尾 33（LoadingApplyProbe）。

## 门禁与读数

- 构建（含 VsTemplateGen 重编）零警告；ctest 4/4。
- `--gen-vs-template /tmp/...` 重生成：6 .cs 逐字节一致；余 diff 全为 guid
  漂移（.meta/.prefab/.scene/manifest——已知生成期噪声）。
- dotnet：TestScript（cmake 内建）+ svr-test（直落 `.lemon/bin/`）+ ui-test
  （bin → `.lemon/bin/` 手拷）全零错。
- 回归 full 29/29（template-chain/script-chain/td-author-path/final acceptance
  重点步全绿）；金回放三档零重录。

## 遗留

- 真人面四项（#27 加载屏可见性 / #25·26 热重载保值 / #89 天色 / #90 探针）
  归 M8.5 段末真人走查窗，不单独设期。
- 批⑭（编辑器工具链 7 条）为下一批。
