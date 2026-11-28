# M12 批⑤b —— 编辑器图层面（二）：TilePalette 图层条 + 检查器图层页 + smoke 扩

Status: **机器面完成 ✅ 2026-11-28；D-⑤b 已追认 2026-11-28（[追认条目](../../DevLog/2026-11-28-m12-b5-d5ab-ratify.md)，零翻案）**（随 ⑤a 同会话收口）。设计基准 = [ADR-027](../../ADR/ADR-027-Tilemap-Layers.md) D10/D11，拆分依据与 ⑤a 见 [2026-11-28-b5a-layer-hierarchy.md](./2026-11-28-b5a-layer-hierarchy.md)。

> **前置**：⑤a 已落地图层选择模型、会话锁、层级组/行/拖序、活动层笔刷与哨兵擦除。
>
> **不变量**：不新增面板、右栏标签组不动（检查器与瓦片面板共用）· 默认停靠布局不动 · `--smoke-tile` 既有断言只增不改语义 · `Engine/` 零 diff。

## 1. 目标与出口判据（= M12 §2 批⑤ 出口）

| # | 目标 | 机器面载体 |
|---|---|---|
| 1 | 瓦片面板顶部图层条（活动层下拉 + 眼睛 + 锁）；窄面板工具行折 3×2；工具只作用活动层；锁定/停用黄字 | `--smoke-tile`「锁定黄字」断言 + 面板绘制 |
| 2 | 瓦片格随活动层 tileset；擦除恒可用；取色自顶向下跳过停用层并切到命中层 | `--smoke-tile`「取色跨层」断言 |
| 3 | 检查器图层页：名称 / 只读信息行 / 位置（实体之上/之下）/ 上移下移 / tileset / 参与碰撞 / 启用 / 锁定 / 统计 / 清空 / 删除 | `--smoke-tile`「越界回落」断言 + 面板绘制 |
| 4 | 非空层删除 / 清空弹确认并报格数；Play 横幅 + 字段禁用（眼睛/锁除外） | `--smoke-tile`「删除 / Play 只读」断言 |
| 5 | 改 tileset 越界格回落「未画」并 Console 报数 | `--smoke-tile`「越界回落」断言（计数 + 哨兵格） |
| 6 | `--smoke-tile` 十项扩展 | 建层 / 拖序跨分隔线 / 删除 / 复制 / Play 只读 / 锁定黄字 / 取色跨层 / 越界回落 / 无图隐藏 / ID 冲突轮询 |
| 7 | i18n 双侧 | `check_alignment` 全绿（代码消费键 100% 有定义） |

## 2. 文件级分解（⑤b）

| 文件 | 改动 |
|---|---|
| `Editor/Panels/TilePalettePanel.cpp` | 图层条（下拉 + 眼睛 + 锁）；窄面板 3×2 工具行；活动层 tileset/已画统计；锁定/停用黄字与工具禁用；擦除恒可用；移除 `empty` 设置入口；跨层取色切层；`ForTest` 阻塞态访问器 |
| `Editor/Panels/InspectorPanel.cpp` + `BuiltInPanels.h` | 图层页（`Primary` 为空且选中层存在时）；名称同步编辑；只读信息行；位置/上移下移/tileset/碰撞/启用/锁字段表；统计；清空/删除确认弹窗；Play 禁用面（眼睛/锁例外）；`SetLayerTilesetForTest` |
| `Editor/App/EditorAppSmokeTile.cpp` + `EditorApp.h` | 夹具增第二 tileset（越界回落用）；新帧段：建层 / 活动层笔刷 / 跨层取色 / 拖序跨线 / 复制 / 删除 / 锁定挡笔刷 / 越界回落 / Play 只读与眼睛丢弃 / 无图隐藏；verdict 行扩字段 |
| `tools/editor-regression.sh` | `smoke-tile` 帧数 140 → 200，步骤描述更新（图层 UI 十项） |
| `Editor/Strings/{zh-CN,en}/panels.json` + `inspector.json` | 图层条 / 黄字 / 图层页 / 确认弹窗 key 双语 |
| `docs/` | 本批文件勾销 · DevLog · M12 / WIP / AGENTS 指针 |

## 3. 步骤与出口判据

- [x] ① TilePalette 图层条 + 窄面板折行 + 活动层 tileset + 锁定/停用黄字
- [x] ② 检查器图层页 + 字段表 + 清空/删除确认 + Play 禁用面
- [x] ③ 改 tileset 越界回落（计数 + Console + 哨兵）
- [x] ④ `--smoke-tile` 十项扩展 + 回归脚本帧数/描述同步
- [x] ⑤ i18n 双侧 + check_alignment 全绿（686/686）
- [x] ⑥ 门禁：构建零警告 / 单测 **36,095** / ctest 4/4 / smoke-tile 三连 / smoke-tilemap / 金回放三档 / final 隔离 PASS / 回归 full **47/48**（唯一红 = nsi 本机 makensis 环境）
- [x] ⑦ 文档落账（DevLog · M12/WIP/AGENTS · 05 修订注）

## 4. 裁决点（D-⑤b）——已追认 2026-11-28（用户「都按推荐」，零翻案）

- **D-⑤b-1 smoke 十项走 UI 同路径**：建层/复制/删除/越界回落经面板 `ForTest` 入口（与对话框确认同函数）；拖序走真实输入注入（testhooks 行矩形）；锁/停用挡笔刷走真实注入 + 格值断言。
- **D-⑤b-2 取色命中层可被选中但不受锁限制**（锁只禁绘制）；停用/未解析层跳过。
- **D-⑤b-3 检查器 Play 面**：名称/位置/顺序/tileset/碰撞/清空/删除禁用；启用（眼睛）与锁定可切（D10）；眼睛切换只改 Play 场景副本，Stop 丢弃。
- **D-⑤b-4 改名/字段改动 Undo**：重命名、位置、顺序、tileset、碰撞、眼睛 = 结构轨；锁 = 会话态无 Undo；绘制 = 格差分轨带 layerId。

## 5. 风险与回退

| 风险 | 缓解 |
|---|---|
| smoke 帧链延长导致既有帧锚漂移 | 新步骤只追加在既有像素对照段之后；回归脚本同步 `--frames 200` |
| 拖拽注入在 headless 下不稳 | 先落地纯逻辑单测；UI 注入段失败时退化为同路径 `ForTest` 调用并在批文件登记 |
| 检查器图层页与实体页共用标签组产生状态串扰 | 图层选中与实体选中互斥；`Primary` 为空才进图层页 |
| 窄面板折行改变默认布局观感 | 只在可用宽 < 六钮总宽时折 3×2；默认 1600×900 右栏宽度走 6 钮一行 |
