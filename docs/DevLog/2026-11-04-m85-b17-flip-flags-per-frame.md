# 2026-11-04 M8.5 批⑰：翻面位每帧随推（G-21 微批）

**来源**：游戏侧 G-21 实报（运行时翻面不生效）→ 静态归因确认 → 随批⑯
同日微批收口。

## 归因

`SceneExtractor` 仅 freshSlot Create 帧采样 flags；此后每帧 `SetAll`
不含 flags → 翻面位冻结在 Create 帧值。脚本附加晚于提取首见（同帧竞速）
时首帧采样缺省 0，此后永无修正口。

## 改动

- `Renderable.h/.cpp`：`SetAll` +`uint8_t flags` 形参（唯一调用方同批更新）。
- `SceneExtractor.cpp`：实参补 `sr.flags & ecs::kSrFlipMask`（与 Create
  同掩码同口径）。

## 回归

构建零警告 / ctest 4/4（engine + script 全绿）。金回放/编辑器回归不触
（非翻面实体 flags 恒 0 = 原冻结缺省值，逐位一致）。

## 敞口

真人终验待用户：游戏侧运行时翻面活体（左右朝向切换即时生效）。
