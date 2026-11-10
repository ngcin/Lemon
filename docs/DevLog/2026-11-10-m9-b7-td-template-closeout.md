# M9 批⑦ 收官（⑦b TD 10 波通关）——2026-11-10

⑦a 同日上午收批（[⑦a DevLog](./2026-11-10-m9-b7a-td-template.md)），⑦b 当日续作收口。**08 出口判据「TD 模板 10 波通关」机器面兑现**：`--smoke-td` 无头自动摆塔 10 波通关 PASS 进回归链（full 33→34 步）。

## ⑦b 交付面（零引擎内核改动兑现）

| 件 | 落点 | 说明 |
|---|---|---|
| 生成器全量 | `Editor/Templates/TdTemplateGen.{h,cpp}` | 玩法常量区单源（经济/半径/波数；C# 场景 JSON / smoke 守恒式三面对账）+ `td-build/td-victory/td-defeat.rml` + `theme.rcss`（vs-survivor 同源裁剪）+ `TdFlow.cs` 全量（raw string = C# 唯一真源）+ README 玩法说明 |
| C# 摆塔状态机 | `TdFlow`（生成器注入） | §3.3 定案落地：建造栏 = `UI.SetItems` 格子按钮（12 建造台瓦 → 条目 key `"gx,gy"`）+ `data-event="build"` → `KeyStr` 解析 → `Tilemap.CellToWorld` → `Instantiate.Prefab`；塔型 = 顶栏三按钮（`data-event="pick"` + `.sel` 高亮）；金币不足静默拒绝；建过的格子置「塔」 |
| 到达/扣血/销毁 | `TdBaseScan` + `TdMobScan`（`IForEachSystem`） | §5 缺口 1 补法：入半径 80（> BaseGuard hazard 64，正常局引擎光环零发威）→ 扣基地 `Health`（LeakDamage 10）+ `GameObject.Destroy`（SceneOps 帧首应用，ForEach 内零结构操作 = D5 护栏口径）；`NavGoal` 为 tag 组件，each 零参形态 |
| 金币经济 | `TdFlow` 字段记账 | §5 缺口 2 补法：`Death` 事件 + `FlowFollower` 过滤（弹体寿终不入账）+ 赏金 10/只；`LateUpdate` 单点写回 `Inventory.gold`（同帧多杀读改写互踩规避）；守恒式 `kGold0 + kMobBounty×击杀 == 余额 + 135` 进 smoke（常量与生成器单源） |
| 胜负闭环 | `TdFlow.End` | 胜 = 10 波 WaveStart 且场上无怪 → `[td] 10 waves cleared => OK`；败 = 基地 `Health<=0`（TdBaseScan 置 `BaseDown`）→ `[td] base destroyed ...`；胜负屏 = scrim + 统计行 |
| smoke | `Editor/App/EditorAppSmokeTd.cpp`（新 TU）+ `--smoke-td` 旗标 | 五挂点（SeedProject/SeedScene/PlaySetup/Sample/Verdict）+ 指针保持窗（UiBridge 让位，smoke-template 同款）；帧预算看门狗 ≥6000 |

## 实跑与平衡

- **lemon-game 5600 帧长跑**：`[td] ready` → `[td] 10 waves cleared => OK` 一发即中（6 预摆塔火力即可全清）；胜利帧界二分 ≈3400–3800 → 预算 6000 富余（批文件 §5 时长约束口径兑现）。
- **smoke-td 全链断言**（`=> PASS`）：建造台 12 条就位 → 三塔型真建（塔 6→9 + 金币逐笔对账）→ 缓塔金币不足被拒（塔数/金币纹丝不动）→ 击杀攒金重试落成 → 波 3 掐火 → 基地见血（50/100，漏怪路径实证）→ 恢复火力 → 10 波 80 杀 → 胜利屏快照（守恒式 OK）→ **双 Play 失败分支**（Stop→再进 Play→基地清零→失败屏）。

## 实现期三坑（WIP 已记）

1. **掐火恢复只还 interval 不清 cooldown**：掐火期塔开最后一炮把 cooldown 推到 3600，恢复 interval 后塔要 3597s（≈6 万帧）再战——首轮"恢复了火力却败北"的真因。修 = 恢复时 `cooldown=0` 立即战备。
2. **`ended` 位挡住失败注入**（正确行为非缺陷）：一局内胜利后 `Update` 直 return，End-恰一次语义。失败分支改走**双 Play**（批⑩ replayStage 先例）：第二局 `TdState.Reset` + `ended=false`，基地清零注入即生效（~200 帧）。状态机必须住 `Playing()` 守卫外（批⑩ 坑注原样适用）。
3. **guid-lint R3 误伤 `CostSlow`**：规则 `[A-Za-z_]*(Low|low)` 匹配了 "S**low**" 的子串 "low"。C# 常量改名 `CostFrost`（缓塔=冰霜减速系，语义无损）；字典键 `"slow"` 是字符串不撞规则。

## 门禁（2026-11-10 实测）

| 项 | 结果 |
|---|---|
| 引擎单测 | **35,851 checks OK**（绊线 35,800；引擎内核零改动逐位持平） |
| ctest | 4/4（含 script-tests 2,085） |
| 金回放三档 | `mismatches=0` ×3 零重录（bench-sim st/mt + bench-script） |
| guid-lint | clean（27 个 C# 文件 + 模板生成器嵌入源） |
| 重生成幂等 | `diff -r -q` 全等 ×2 |
| smoke-td validate | 验证层零报错 |
| 回归 full | **34 步**（+smoke-td；本日实跑记录见下） |
| vtable / 组件 id | 63 / 36 不变 |

## 移交

- **真人走查**：TD 模板可玩性（摆塔手感/建造栏 UI/胜负屏观感/波次节奏）随 M9 批⑨ 走查清单移交用户窗口（D9 并行不阻塞）。
- **下一批 = ⑧**：TD UI 打磨 + 图鉴屏 + 收集 Meta 持久化 + 500 条预算场（08 随迁判据最后一条）。
- 敞口不变：批⑥ 防封路预检（按需）、M8/M8.5 真人走查窗口、#34 进程抽象。
