# M12 批⑤ —— 编辑器图层面（⑤a/⑤b）：选择模型 + 层级组/拖序 + 图层条 + 检查器页

- 日期：2026-11-28
- 批文件：[⑤a](../Plans/M12/2026-11-28-b5a-layer-hierarchy.md) · [⑤b](../Plans/M12/2026-11-28-b5b-palette-inspector-smoke.md)
- 设计基准：[ADR-027](../ADR/ADR-027-Tilemap-Layers.md) D2/D3/D10/D11
- 状态：**机器面完成 ✅**；D-⑤a/b 裁决点已追认（2026-11-28，零翻案；[追认条目](./2026-11-28-m12-b5-d5ab-ratify.md)），真人观感 = 用户窗口。

## 1. 交付

- **图层选择模型**：`EditorContext` 新增 `selectedLayerId_`（选中 = 活动 = 笔刷目标；未选中回落首层）、会话锁 `lockedLayers_`（不落盘/不入 Undo/不进 StateHash）、与实体选中互斥；换场景/New/Open 清选择与锁。
- **图层纯逻辑**：`Editor/Layers/TilemapLayerOps.h/.cpp`（editor-core）——建/复/删/重命名/拖序/段内上下移/改 tileset 越界回落/清空；order 按 D3 重算（线上 32767−i、线下自下而上 −32768+j）；名字非空唯一 ≤63 UTF-8 字节；UTF-8 安全唯一名。
- **结构操作单一入口**：`EditorContext` 的 `Create/Duplicate/Delete/Rename/Move*/Clear/SetEnabled/SetCollision/SetTileset` 全部走结构轨（场景 JSON 前后快照）；眼睛在 Play 可切（随 Stop 丢弃、不落盘），锁恒为会话态。
- **层级 UI**：树顶「瓦片地图（N）」合成组（无图/搜索态隐藏）；每层一行（名称、眼睛、锁、「活动」徽标）；单击选中、F2/双击重命名、Ctrl+D 复制、Del 删除；右键菜单（新建图层…/全部显示/全部解锁/重命名/复制/移到实体之上/之下/删除）；行拖序 + 「实体」分隔线上/下半区跨段；新建图层对话框；非空删除确认（报格数）；Play 只读（眼睛/锁除外）。
- **瓦片编辑面**：活动层笔刷 + 擦除恒写 `kNoTile`；瓦片 Undo 记录 layerId（多图层不再错层回写）；取色自顶向下跳过停用/未解析层并切到命中层；TilePalette 顶部图层条（下拉 + 眼睛 + 锁）、窄面板工具行 3×2、锁定/停用黄字、瓦格随活动层 tileset；新建图整层哨兵；`empty` 键只留解析兼容、UI 入口移除。
- **检查器图层页**：名称/只读信息行/位置（实体之上/之下）/顺序（上移下移）/tileset（下拉 + 拖入；越界回落未画并 Console 报数）/参与碰撞/启用/锁定/统计/清空/删除确认；Play 中除启用/锁定外全部禁用。
- **冒烟**：`--smoke-tile` 扩十项（建层 / 拖序跨分隔线（真实输入注入）/ 删除 / 复制 / Play 只读 / 锁定挡笔刷 / 取色跨层 / 越界回落 / 无图隐藏 / ID 冲突轮询 0 冲突）；帧数 140 → 200，回归脚本描述同步。

## 2. 实测门禁

| 门禁 | 结果 |
|---|---|
| 构建 | 零新增警告（仅既有测试 TU 警告） |
| 单测 | **36,095** checks（基线 36,047，+48：图层 ops / 选择模型 / 锁不入档 / 删层回落） |
| ctest | 4/4 |
| i18n | `check_alignment` **686/686**（hierarchy 43 / inspector 77 / panels 60） |
| `--smoke-tile` | 十项 + 既有 21 项全 1；最终二进制三连 **PASS**；`--validate` 干净、ID 冲突 0 |
| `--smoke-tilemap` | **PASS**（三层叠放 / 合并碰撞 / 流场门控不回归） |
| 金回放 | 三档 **mismatches=0**（m7b-p1 sim-st / sim-mt / m8b1 script） |
| final acceptance | 隔离复跑 **PASS**（Play 热重载 1540ms / Edit 1477ms ≤2000；fps 53≥45；stateBag 66/66） |
| 回归 full | 最终二进制 **47/48 PASS**（唯一红 = `nsi-template` 本机 makensis 3.13 环境坏；首跑 45/48 的 final hr 负载抖动与 noMapHidden 帧时序均已分别隔离绿/改谓词） |
| `Engine/` | 零 diff |

**截帧自检**（本机，默认布局）：层级「瓦片地图（2）」组 + Decor/Ground 行（活动徽标/眼睛/锁）+ 「实体」分隔线；TilePalette 图层条 + 3×2 工具行 + 活动层 tileset/已画统计；检查器图层页 → 名称/信息行/位置/顺序/tileset/碰撞/启用/锁/统计/清空/删除。信息行过长时已改 `TextWrapped`。

## 3. 错误与抖动

- **noMapHidden 首跑红**：早期实现读「本帧组是否绘制」的跨帧标志，回归长链后偶发陈旧（面板帧未及时刷新）；改为纯谓词 `HierarchyPanel::TilemapGroupVisibleForTest(scene, filter)`（面板绘制与冒烟同源），隔离三连绿。
- **smoke-tile 注入抖动**：在快速连跑/多窗口抢焦点时，早期五工具注入偶发漏帧（brush/rect/flood/erase 链式红）；隔离复跑绿，属既有 smoke-tile 抖动族（批④ 收口已登记）。最终二进制三连 PASS。
- **final acceptance hr 首跑红**：与编辑器改动正交；隔离复跑热重载 1540ms（≤2000）通过，判为全量回归负载下的编译窗口抖动。

## 4. 文件

`Editor/Layers/TilemapLayerOps.h/.cpp`（新）· `Editor/Tooling/LayerIcons.h`（新）· `Editor/EditorContext.h/.cpp` · `Editor/Interaction/TileBrush.h/.cpp` · `Editor/Panels/{HierarchyPanel,InspectorPanel,TilePalettePanel,ViewportPanels,BuiltInPanels.h}` · `Editor/App/{EditorApp.h,EditorApp.cpp,EditorAppChrome.cpp,EditorAppSmokeTile.cpp}` · `Editor/Strings/{zh-CN,en}/{hierarchy,inspector,panels}.json` · `tests/engine/EditorTests.cpp` · `Editor/CMakeLists.txt` · `tools/editor-regression.sh` · `docs/EngineDesign/05-Editor.md`。

## 5. 复现

```bash
cmake --preset mac && cmake --build --preset mac
./build/mac/tests/lemon-tests
python3 Editor/Strings/check_alignment.py
./build/mac/Editor/lemon-editor --project "$(mktemp -d)" --smoke-tile --frames 200 --validate --no-reopen
./build/mac/Editor/lemon-editor --project "$(mktemp -d)" --smoke-tilemap --frames 240 --validate --no-reopen
build/mac/Samples/bench-sim/lemon-bench-sim --n 10000 --frames 18000 --threads 1 --replay tests/replay-golden/m7b-p1-sim-st.rpl
build/mac/Samples/bench-sim/lemon-bench-sim --n 10000 --frames 18000 --threads 8 --replay tests/replay-golden/m7b-p1-sim-mt.rpl
build/mac/Samples/bench-script/lemon-bench-script --n 5000 --frames 18000 --threads 1 --replay tests/replay-golden/m8b1-script.rp
tools/editor-regression.sh full
```

## 6. 追记（最终二进制全量回归）

- 最终二进制 `tools/editor-regression.sh full`：**PASS=47 / FAIL=1**——唯一红 = `nsi-template`（本机 makensis 3.13 `std::bad_alloc` 环境坏，见 AGENTS「本机坑」）；`final acceptance`（hr 1540ms/1477ms ≤2000、fps 53≥45、stateBag 66/66）与 `smoke-tile`（十项全 1）均绿；`bench-survivor` 85fps ≥65。
- 首跑 45/48 的另外两红：`final acceptance` hr 在长链负载下超过 2s 阈值（隔离复跑绿）；`smoke-tile` noMapHidden 读跨帧绘制标志偶发陈旧（改纯谓词 `TilemapGroupVisibleForTest` 后最终回归绿）。
