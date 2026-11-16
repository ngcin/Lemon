# td-test —— M9 TD 综合测试项目

以 `Templates/tower-defense`（`--gen-td-template` 生成）为起点的**数据-only 工作项目**
（不改引擎，与 `demo/svr-test` 同演化路径），用于综合测试 M9 Tilemap/塔防功能是否
可用，并可作为 M9 真人走查清单
（[docs/Plans/M9/2026-11-13-walkthrough-m9.md](../../docs/Plans/M9/2026-11-13-walkthrough-m9.md)）
的载体。

## 玩法

40×24 双路线地图（cell 32，世界 1280×768；16:9 视口契约下有效区 rows 0..21）：

- **主路**（54 步）：row3 横廊 → col30 竖廊 → row21 底廊 → 基地 (37,21)。
- **支路**（60 步，非单调折返）：col1 纵廊 → row18 → col6 北折 → row15 → col10
  → row21。正常情况下流场梯度使怪走主路。
- **路障台**（瓦 3，黄黑斜纹 ×4）嵌在主路横廊上：摆 **路障（NavBlocker，15 金）**
  封死主路 ⇒ 流场重建（≤4 次/s 摊销）⇒ 怪改走支路；拆除路障则改回。这是模板
  未覆盖的 M9 关键用例（动态 NavBlocker → `GatherNavInputs` 每 tick 签名 → 重建）。
- **建造台**（瓦 2，×8，嵌在廊线上）摆塔：箭塔 40 / 炮塔 50 / 缓塔 45；**点已建塔 = 升级**
  （每级 = 基础造价 ×0.6，interval ×0.75 / range +20，上限 L3）；**拆除模式**点塔
  = 卖塔（返还已投入 ×0.5）。
- 12 波表驱动（`Assets/tables/waves.tab`，M6a 链 + ADR-012）：普通/疾行/重甲/
  首领 4 兵种混编，第 6/10/12 波出 Boss（血条 = Fx.Bar）。漏怪扣基地血（10/只，
  血尽 = 败）；第 12 波清空 = 胜。
- 图鉴 9 条（3 塔 + 路障 + 4 兵种 + 徽记），`Save.Chan.Meta` 跨局回读。

场景清单（`Scenes/`）：

| 场景 | 用途 |
|---|---|
| `TowerDefense.scene` | 主战场（入口场景）：摆塔/升级/卖塔/路障改路/12 波胜负 |
| `Stress.scene` | 千怪流场压测（row12 直线走廊 + 1000 FlowFollower + 8 塔） |
| `AutotileLab.scene` | 自动瓦片画板：绑 `td-autotile.tileset`（47 变体），TilePalette 五工具自由画 |

脚本域（`Assets/Scripts/`）：`TdFlow`（玩法循环 + autopilot）、`TdWaveTable`
（表载入，挂 Director 实体）、`TdStress`（压测统计）、`TdBaseScan`/`TdMobScan`
（批量扫描：基地发现/破防、到达漏怪、支路蹲点计程）。工具：`tools/gen-map.py`
（地图 RLE/坐标/.pos-* 单源）、`tools/gen-png.py`（路障台 + 47 变体 PNG，D10 hermetic）。

## 无头验证（命令行）

**场景路径必须绝对路径**；`--smoke --play` 组合才进 Play（`--play` 单独不给进）。

```bash
# 0) 构建（若 build/mac 未最新）
cmake --build --preset mac

# 1) 启动烟囱（60 帧，期望 stderr：[td-table] waves=12 cap=120 … => OK
#    与 [td] ready pads=8 bpads=4 towers=6 waves=12 … => OK）
./build/mac/Editor/lemon-editor --project demo/td-test \
  --scene "$PWD/Scenes/TowerDefense.scene" --smoke --play --frames 120 --no-reopen

# 2) autopilot 胜利局（自驾摆塔/升级/第 3 波封主路验改路；~12 波 ≈3 分钟）
LEMON_TD_AUTOPILOT=win ./build/mac/Editor/lemon-editor --project demo/td-test \
  --scene "$PWD/Scenes/TowerDefense.scene" --smoke --play --frames 12000 --no-reopen
# 期望：[td] blocked main path at wave 3 …、[td] reroute alt before=… after=… => OK、
#       [td] 12 waves cleared kills=… => OK

# 3) 失败分支（不摆塔，漏怪到基地破防）
LEMON_TD_AUTOPILOT=idle ./build/mac/Editor/lemon-editor --project demo/td-test \
  --scene "$PWD/Scenes/TowerDefense.scene" --smoke --play --frames 9000 --no-reopen
# 期望：[td] base destroyed after wave …（基地 100 血 / 漏怪 10 伤）

# 4) 千怪压测（1000 FlowFollower 直线走廊；~30 秒）
./build/mac/Editor/lemon-editor --project demo/td-test \
  --scene "$PWD/Scenes/Stress.scene" --smoke --play --frames 1800 --no-reopen
# 期望：[td-stress] f=1500 … maxdt=…ms avgdt=…ms => OK
#       （真 nav ≤2ms 门以 Samples/bench-td-flow 为准，此处验证真项目端到端）

# 5) 独立运行时 + 截图
./build/mac/Engine/Entry/lemon-game --project demo/td-test --frames 240 \
  --screenshot /tmp/td-test.png
```

结果读 `.lemon/saves/game.sav`（`Save.Chan.Slot` 键，文本可读）：

| 键 | 胜利局期望 | 失败局期望 | 压测局（tds.*） |
|---|---|---|---|
| `td.win` | `1` | `0` | — |
| `td.waves` | `12` | `<10`（中途破防） | — |
| `td.table` | `12`（表驱动生效） | `12` | — |
| `td.reroute` | `1`（封路后支路蹲点窗暴涨） | `0`（未封路） | — |
| `td.altbefore` / `td.altafter` | 小 / 大（>before+30 且 ≥60） | — | — |
| `td.blockers` | `≥1` | `0` | — |
| `td.upgrades` | `>0` | `0` | — |
| `td.goldok` | `1`（金币守恒式：100+赏金+卖返 = 余额+已花） | — | — |
| `td.kills` / `td.leaks` | 286 全清 / `0` | — | — |
| `td.col` | `9`（图鉴全收集） | `<9` | — |
| `tds.done` / `tds.peak` / `tds.maxdt_ms` | — | — | `1` / 数百 / 帧耗参考 |

图鉴跨局（Chan.Meta → `.lemon/saves/meta.sav`，键 `col.<id>.state|count`）：
胜利局后再开一局（或第二次 `--smoke --play`）→ 图鉴计数保留且累加（D2/D3 口径）。

## M9 功能面 ↔ 测试点对照

| M9 面 | 载体/用例 | 机器可验 |
|---|---|---|
| Tilemap 数据 + RLE + .tileset | 双路线地图（40×24，4 瓦） | 烟囱 0) `[td] ready`（RLE 解码 + 台位扫描） |
| 分块渲染 + 地形碰撞钳制 | 走廊行进贴墙；编辑器 Play/Edit 一致 | 烟囱 0) entities/viewport 正常；走查 A10 |
| FlowField 导航（FlowFollower/NavGoal） | 主路/支路行进、到达漏怪 | 胜利局 `td.waves=12` + 漏怪计数 |
| **流场动态重建（签名变化 → 摊销重建）** | 路障台摆/拆 NavBlocker → 怪改道 | 胜利局 `td.reroute=1`（before/after 窗） |
| 摆塔/经济/胜负闭环（模板 ⑦） | 3 塔型 + 赏金 + 胜负屏 | 胜利/失败局 `td.win` + `td.goldok` |
| TD UI（浮标/横幅/胜负屏，模板 ⑧） | 建造栏 5 选项 + 波次横幅 + 总结行 | 人工观感（走查 C 段） |
| 图鉴收集 + 跨局回读（模板 ⑧） | 9 条目录；`col.*` → meta.sav | `td.col=9` + 第二局计数保留 |
| 500 条预算 arena | `LEMON_TD_CODEX_STRESS=500` 挂 env 跑胜利局 | `[td] codex rows=509 => OK` |
| 47 变体自动瓦片 | `AutotileLab.scene` + `td-autotile.tileset` | 真人走查 A7（画墙看接边） |
| TilePalette 五工具 + 笔画 Undo + solid | 本项目 tileset 直接双击进面板 | 真人走查 A2–A8/A11 |
| 流场箭头覆盖 | Play 中「显示流场箭头」开关；改墙/摆路障后箭头改道 | 真人走查 A9（封路改道肉眼可验） |
| WaveDirector 波次链（M5 面） | 12 波多 entry 混编 + capAlive 120 | 烟囱 0) `[td-table]` 行 + 波次横幅 |
| 配置表消费链（M6a/ADR-012） | `waves.tab` → `TdWaveTable` → `SetWave` | `td.table=12`；删表 → 兜底波可玩 |
| C# 批量系统（IForEachSystem） | `TdBaseScan`/`TdMobScan`（ForEach 零结构操作） | 各局成败判定本身就是其输出 |
| Fx 通道（M7c 面）：飘字/血条 | OnHit 伤害数字 + Boss 血条 + 反馈提示 | 人工观感；`td.*` 经济对账兜底 |
| 千怪性能（bench-td-flow 的项目侧） | `Stress.scene` 1000 follower | `tds.maxdt_ms`（参考值，门在 bench） |

## 已知边界（按引擎口径记录，非缺陷）

- 浮标按 **16:9 视口契约**（dp = world px，`halfHeight=360` 固定相机）；非 16:9
  窗口下视口外台面浮标不可及（走查 C2 已知 D-b 边界）。
- `UiEvent.Wx/Wy` 恒 0（引擎波 1 口径）→ 摆塔走浮标按钮，无世界坐标点击。
- **镜头**：两场景各含一枚 **Camera tag 实体**（主战场钉 (640,360)）：跟随优先级
  Camera → Player → 首个脚本实体，首脚本实体（Director）在出生点会把镜头拖偏、
  破坏浮标 dp=world 契约；Camera 钉 y=384（几何中心）会恒差 24dp——必须 360。
- **TD 模板渲染缺陷（已发现，引擎侧待决）**：`TdTemplateGen` 生成的场景/预制体
  `SpriteRenderer.flags: 0` 会清掉 `kSrEnabled` 位 → 实体精灵全不渲染（瓦片/Fx/UI
  正常、行为链正常）。本项目已自修（flags 0→4）；模板/向导项目侧待引擎支持期修复，
  详见 [DevLog 2026-11-16](../../docs/DevLog/2026-11-16-td-test.md)。
- **弹体受 M9 地形钳制**（MovementSystem 对一切 Velocity 实体轴分离滑墙，D-②e）：
  被墙包死格上的塔弹体出膛即卡死、寿终静默回收（无 Death 事件）——本项目因此把
  全部台位/预摆塔放在廊线格（`tools/gen-map.py` 自检第 3 条即此教训的防线）。
  弹体寿终不发 Death、命中毁弹发 Death（src=弹）——图鉴/赏金按兵种 Meta 过滤。
- Tilemap 对 C# **只读**（ADR-021 Non-goals）：运行时改图走 NavBlocker 实体
  （本项目路障即此用法），不改瓦。
- 无 A*/`Lemon.Nav`（M9 批⑥ 缩编）；无协程/定时器 SDK——autopilot 用帧窗。
- 素材：地形/实体/UI 图标 = **Kenney Tower Defense (top-down) Pack（CC0）**16 件
  （`Assets/kenney/`，来源 kenney.nl；CC0 无署名义务，项目仍致谢 Kenney）。
  自动瓦片画板 47 变体仍是程序化生成（`tools/gen-png.py`，真素材 blob 布局映射
  到引擎 canonical 47 序留作后续）。
- **prefab 渲染口径（重要）**：渲染提取只认 `SpriteRenderer.spriteId`；场景实体进
  Play 时按 spriteGuid 归一化，**prefab 孵化的实体不走该遍历**——spriteId 必须
  直接写进 prefab（svr-test 同款：编辑器保存写回）。manifest 重建会重排 id 分配，
  之后跑 `python3 -I tools/sync-prefab-sprites.py` 一次即可（按 spriteGuid 反查
  回写 9 个 prefab）。
- 引擎侧无"怪到达"信号，到达判定 = `TdMobScan` 半径检测（模板同口径）。

## 改数值

- 波次：编辑 `Assets/tables/waves.tab`（列契约见 `TdWaveTable.cs` 头注；
  prefab 列 = 16 位 GUID，兵种映射：`7e58000000000011`=怪 / `7e59…0021`=疾行 /
  `7e59…0022`=重甲 / `7e59…0023`=首领）。
- 地图/台位：改 `tools/gen-map.py`（自检：连通性、封路改道、**台位必须压廊线**、
  数量对账）→ 重跑 → 把输出的 RLE 与 `.pos-*` 段分别贴回
  `Scenes/TowerDefense.scene` 与 `theme.rcss`；预摆塔/基地坐标同步改场景。
- 塔参数：`TdFlow.cs` TdConst（造价/升级系数/赏金）与 `Prefabs/Tower*.prefab`
  （interval/range）；弹体 = `Prefabs/Bullet.prefab`。
- 工具清单：`gen-map.py`（地图）、`gen-png.py`（autotile 47 变体）、
  `sync-prefab-sprites.py`（prefab spriteId 同步）。
