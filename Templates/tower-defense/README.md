# tower-defense 模板（M9 批⑦ ⑦a）

程序化生成的 40×24 单层 tilemap 塔防骨架：S 形通道（三道竖墙交替门洞）+
固定建造台瓦 + 10 波 WaveDirector + 基地 NavGoal + 6 座预摆塔 + 三塔型 prefab。

- 入口场景 `Scenes/TowerDefense.scene`（无菜单，直接进战斗；UI/图鉴归批⑧）。
- 素材全部程序化 16×16 PNG（D10 hermetic），`.tileset` 三瓦：地面/墙/建造台。
- 脚本域 `Assets/Scripts/`：`GameMain.Configure` 注册 `TdFlow`，⑦a 只打印
  `[td] ready ... => OK`（回归链 grep 这一行 = 档/脚本/资产链全通）。
- 重生成：`lemon-editor --gen-td-template <dir>`，与 `Templates/tower-defense/`
  逐字节同源（回归链 diff -r 步钉板）。

**⑦b 待补**（见 `docs/Plans/M9/2026-11-10-b7-td-template.md` §5）：摆塔状态机、
怪到基地判定与销毁、基地扣血、金币经济、第 10 波胜利条件、`--smoke-td` 无头
自动通关。引擎侧当前没有到达/胜利/金币闭环信号，`UiEvent.Wx/Wy` 恒 0（不可
用来换算点击世界坐标），故 ⑦a 先交付可装载可玩骨架，不硬塞半成品。
