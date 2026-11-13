# tower-defense 模板

`Templates/tower-defense/` 是一个开箱可玩的塔防项目：40×24 单层 tilemap（S 形通道）+
三塔型 + 建造台摆塔 + 金币经济 + 10 波波次 + 基地血量 + 胜负屏 + 图鉴收集。
设计依据见 [ADR-021](../ADR/ADR-021-Tilemap-Data-Rendering-Navigation.md)（Tilemap/流场）、
[ADR-012](../ADR/ADR-012-Config-Table-Dual-Track.md)（波次组件）、
[ADR-020](../ADR/ADR-020-Script-Field-Metadata-Protocol.md)（塔作者路径）。

## 获取与运行

- **向导新建**（做游戏）：菜单 **文件 → 新建项目...** → 模板下拉选
  **tower-defense（塔防骨架 10 波）** → 名称/父目录 → **创建并打开**。
- **直接跑仓库模板**：

```sh
./build/mac/Engine/Entry/lemon-game --project Templates/tower-defense --frames 60
```

期望控制台出现 `[td] ready ...` 与 `=> OK`。

- **重生成**（开发工具）：改生成器或模板玩法后，一条命令重生成产物——产物与仓库
  逐字节同源；不要手改生成物再期望重生成保留：

```sh
./build/mac/Editor/lemon-editor --gen-td-template Templates/tower-defense
```

## 玩法构成

| 项 | 内容 |
|---|---|
| 地图 | 40×24 格，32px 单层 tilemap；S 形通道 + 三道竖墙门洞 |
| 建造台 | 12 格棕色台面（tile 索引 2）；只有台面可摆塔 |
| 预摆塔 | 基地旁 6 座（保证不操作也能看战斗） |
| 塔型 | 箭塔 40 金币 / 炮塔 50 / 缓塔 45（弹道与效果不同） |
| 经济 | 初始金币 100；塔击杀怪 +10；漏怪扣基地血 10 |
| 波次 | 10 波，`WaveDirector` 组件驱动（Inspector 可逐格编辑） |
| 胜负 | 第 10 波清空 = 胜利；基地血尽 = 失败；两屏均可重开 |

- 怪走 **FlowFollower** 流场（见 [地形与 tilemap](15-tilemap.md)），基地 = NavGoal。
- 塔/怪/弹 = prefab；塔属性 = prefab + C# 脚本字段（改数值不用改引擎）。
- 到达判定由 `TdBaseScan` / `TdMobScan` 两个脚本批量系统补齐（引擎侧无到达信号）。

## 操作

1. 工具栏 ▶ 或 **Ctrl+P** 进 Play。
2. 顶栏选塔型；点地图上的建造台浮标就地建塔，金币扣减；金币不足时会拒绝建造。
3. 每波开始出现波次横幅（约 2s 自隐）；第 10 波清空见胜利屏。
4. 顶栏「图鉴」按钮开收集屏。

## 图鉴与收集

- 目录 5 条：3 塔型 + 怪 + 通关徽记；建成 / 击杀 / 通关即解锁并计数。
- 持久化走 `Save.Chan.Meta`：`col.<id>.state` / `col.<id>.count`（键约定见
  [06 §10](../EngineDesign/06-Asset-Pipeline-Out-of-Box.md)）。
- ExitPlay 兜底落盘 `.lemon/saves/meta.sav`，下一局 Start 读回——**跨局回读 = 磁盘往返**，
  不是内存遗留。
- 未解锁条目显示 `？？？` 并置灰；已解锁显示名称与计数。

## 改造路径

- **地图**：双击 `.tileset` 开 TilePalette，按 [地形与 tilemap](15-tilemap.md) 绘制；
  保留建造台瓦与 S 形通道，别把 12 个台面擦掉。
- **塔**：改 prefab + 脚本字段即可调属性；新增塔型 = prefab + 建造栏目录 + 费用常量。
  作者路径示例见 [demo/td-author-path](../../demo/td-author-path/README.md)。
- **波次**：选中导演实体，在 Inspector 里编辑 `WaveDirector.waves`（16 条内联表）。
- **流程/经济**：`Assets/Scripts/TdFlow.cs`（摆塔、金币、收集、胜负、横幅）；
  数值常量在生成器头单源，C# 侧漂移会被回归守恒式当场抓住。

## 压测钩子与已知边界

- env `LEMON_TD_CODEX_STRESS=500` 只给 CI/压测：图鉴追加 500 条合成行，验证
  500 条预算；默认未设置时零开销。
- **浮标 16:9 契约**：浮标只在 16:9 视口与建造台精确对位；非 16:9 下视口外台面的
  浮标不可及（投影仍正确，属已登记敞口）。
- **胜负后局内点击被忽略**：`ended` 守卫保证「End 恰一次」；看结算屏请重开一局。
- 无塔升级树 / 续局 / 中途存档回读；无 A* 与 `Lemon.Nav`（怪全走流场）。

## 验收

- 机器面：`[td] ready`；回归链 `smoke-td` 自动摆塔 10 波通关 + 图鉴 505 行 + 跨局回读 +
  横幅断言（`=> PASS`）。
- 真人面：走查清单见 [M9 走查](../Plans/M9/2026-11-13-walkthrough-m9.md)。
- 模板细节以 [模板 README](../../Templates/tower-defense/README.md) 为准。
