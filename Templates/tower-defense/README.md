# tower-defense 模板（M9 批⑦）

程序化生成的 40×24 单层 tilemap 塔防：S 形通道（三道竖墙交替门洞）+ 固定建造
台瓦 + 10 波 WaveDirector + 基地 NavGoal + 6 座预摆塔 + 三塔型 prefab + 摆塔/
经济/胜负闭环（⑦b）。

- 入口场景 `Scenes/TowerDefense.scene`（无菜单，直接进战斗；UI 打磨/图鉴归批⑧）。
- 玩法：漏怪扣基地血（基地破 = 败）；塔击杀得金币；底栏建造台按钮选格摆塔
  （三塔型：箭塔 40 / 炮塔 50 / 缓塔 45）；第 10 波清空 = 胜。
- 素材全部程序化 16×16 PNG（D10 hermetic），`.tileset` 三瓦：地面/墙/建造台。
- 脚本域 `Assets/Scripts/`：`TdFlow`（流程/摆塔/经济）+ `TdBaseScan`/`TdMobScan`
  批量系统（基地发现/到达判定——引擎侧无到达信号，脚本补齐，见批文件 §5）。
- 机器面：进 Play 打 `[td] ready ... => OK`；10 波全清打 `[td] 10 waves cleared
  => OK`；`--smoke-td` 无头自动摆塔通关进回归链。
- 重生成：`lemon-editor --gen-td-template <dir>`，与 `Templates/tower-defense/`
  逐字节同源（回归链 diff -r 步钉板）。
