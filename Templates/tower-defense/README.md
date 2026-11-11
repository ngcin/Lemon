# tower-defense 模板（M9 批⑦/⑧）

程序化生成的 40×24 单层 tilemap 塔防：S 形通道（三道竖墙交替门洞）+ 固定建造
台瓦 + 10 波 WaveDirector + 基地 NavGoal + 6 座预摆塔 + 三塔型 prefab + 摆塔/
经济/胜负闭环（⑦b）+ 建造栏浮标/波次横幅/图鉴收集（⑧）。

- 入口场景 `Scenes/TowerDefense.scene`（无菜单，直接进战斗）。
- 玩法：漏怪扣基地血（基地破 = 败）；塔击杀得金币；地图浮标（建造台上的 48dp
  按钮）选格摆塔，顶栏三塔型按钮切换（三塔型：箭塔 40 / 炮塔 50 / 缓塔 45）；第 10 波清空 = 胜。浮标坐标按 **16:9 视口** 契约
  （UI dp = world px，`halfHeight=360` 固定相机）；非 16:9 视口下视口外建造台
  的浮标不可及（投影仍正确，X 随 aspect 平移）。
- 图鉴（⑧）：顶栏「图鉴」按钮开模态屏；目录 = 3 塔型 + 怪 + 通关徽记，建成/
  击杀/通关即解锁并计数；收集落 `Save.Chan.Meta`（`col.<id>.state/count`，
  06 §10 键约定），跨局回读（ExitPlay 落盘 → 下一局 Start 载入）。
- 回归压测钩子（⑧）：env `LEMON_TD_CODEX_STRESS=500` = 图鉴重灌追加 500 条
  合成行（08 随迁判据「500 条 ADR-008 预算内」真 DOM 场；arena 64KiB/帧上限，
  超限整批丢弃 = 行数上不去即红；目录 5 + 合成 500 = 505 行）。unset 时图鉴
  恒 5 条目录，零开销。
- 素材全部程序化 16×16 PNG（D10 hermetic），`.tileset` 三瓦：地面/墙/建造台。
- 脚本域 `Assets/Scripts/`：`TdFlow`（流程/摆塔/经济/图鉴）+ `TdBaseScan`/
  `TdMobScan` 批量系统（基地发现/到达判定——引擎侧无到达信号，脚本补齐）。
- 机器面：进 Play 打 `[td] ready ... => OK`；10 波全清打 `[td] 10 waves cleared
  => OK`；压测局图鉴另打 `[td] codex rows=505 enc_us=... => OK`；`--smoke-td`
  无头自动摆塔通关 + 图鉴/回读/横幅断言进回归链。
- 重生成：`lemon-editor --gen-td-template <dir>`，与 `Templates/tower-defense/`
  逐字节同源（回归链 diff -r 步钉板）。
