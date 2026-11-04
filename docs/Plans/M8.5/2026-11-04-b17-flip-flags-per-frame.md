# M8.5 批⑰：翻面位每帧随推（游戏侧 G-21 报告微批）

Status: 机器面收口 ✅（2026-11-04；真人终验待用户——运行时翻面活体验证）
**回归实录**：构建零警告（mac preset 增编）/ ctest 4/4（engine + script 全绿）。

## 缺陷（游戏侧实报 + 静态归因）

运行时改朝向（玩家翻面 `kSrFlipX/Y`）不生效：`SceneExtractor` 只在
`freshSlot` 的 Create 帧采样一次 flags（SceneExtractor.cpp Create 处），
此后每帧整包推送 `SetAll` **不含 flags**——首帧之后翻面位被冻结在初始值。

结构性危害在时序：脚本附加晚于提取首见（同帧竞速）时首帧采样到的是缺省
0，此后永无修正口——运行时翻面恒失效（真人局全输的方向性缺陷）。

## 改动（Renderer 三文件 ~10 行，不触内核）

1. `Renderer/Renderable.h/.cpp`：`SetAll` 增 `uint8_t flags` 形参（desc
   五字段整包）——签名收紧无默认值，唯一调用方同批更新。
2. `Renderer/SceneExtractor.cpp`：`SetAll` 实参补
   `(uint8_t)(sr.flags & ecs::kSrFlipMask)`，与 Create 路径同掩码同口径；
   `SetSprite`（Animator 换帧）不动 flags，每帧 Extract 全量覆写无冲突写者。

## 回归口径（分级门禁：受影响面自测）

- 构建：mac preset 增编零警告。
- ctest 4/4：engine-tests（含 Renderer 断言面）/ script-tests——签名改动
  调用面闭合的机器直证（无第二调用方，编译即证）。
- 金回放/编辑器回归：不触（提取路径 flags 值域不变——非翻面实体恒 0，
  与原冻结缺省值逐位一致；翻面实体只有游戏侧脚本在写）。

## 红线对照

- ECS/脚本/导出面零改动——分级门禁 L0 口径，受影响面自测为准。
- 真人终验：游戏侧运行时翻面活体（左/右朝向切换即时生效）。
