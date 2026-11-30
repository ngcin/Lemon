# M15 批④ 图标管线（SVG 源 + 自写光栅化 · 64px）—— 实施与实测（2026-11-30）

## 结论先行

- 用户拍板「**用自写光栅化器**」（不引 lunasvg）：批④a spike 核心迁入 [`Editor/Tooling/IconRaster.h`](../../Editor/Tooling/IconRaster.h) 作为生产代码；图标源 = 原型 `ui.mjs` `ICONS`（**84 键** = 原 72 + 批④ 补画 12），启动时烘 **55 槽 × 64px**（ss=4 / sw=1.5），本机 **24.8 ms / 55 枚**、零失败。
- `IconKind` **55 枚**（52 + Eye / Lock / LockOpen，原 LayerIcons 手画并入图集）；三套封装合一：`Icons.h` 的 `DrawIcon` / `DrawIconAt` / `IconButton` 为唯一绘制出口，`av::DrawIconAt` 与 Hierarchy 直取纹理退役。
- 机器面：l0 quick **9/9**（smoke-ui 一次已知负载型抖动，retry 后绿）· l1 **47/48**（唯一红 = nsi makensis 环境，0.1s 即败，既有口径）· 金回放三档 **mismatches=0** · 单测 **36,158（+57）** · ctest 4/4 · 冷启动受控 fresh cwd 首/二启 **759 / 754 ms**（before 二启 742 ms）。视觉验收 = 用户统一窗口。

## 1. 实现

| 面 | 内容 |
|---|---|
| 图标源（T1） | `docs/EditorUI/ui.mjs` `ICONS` 追加批④ 补画 12 枚（`entity` / `styleSheet` / `sidebar` / `star` / `sort` / `home` / `import` / `folderPlus` / `stateMachine` / `table` / `font` / `assetScene`），16 栅格 / 1.5 描边 / 自闭合片段；`build-prototypes.mjs` 重生成 8 张 SVG **零 diff**（页面未引用新键） |
| 生成表（T2） | `tools/iconraster/export-icons.mjs` 增 `--header`：由 `ui.mjs` 生成 checked-in 的 `Editor/Tooling/IconMarkup.gen.h`（84 条 raw string + `kIconMarkupCount`，文件头写 regen 命令）；重生成哈希稳定 |
| 光栅化核心（T2） | `git mv tools/iconraster/iconraster.h Editor/Tooling/IconRaster.h`（单份真源，namespace 不变）；spike 编译改 `-I Editor/Tooling`、include `"IconRaster.h"`；重跑 selftest **16/16**、全量 **84/84 ok**、ss4 35 ms |
| 图标目录（T3） | `Editor/Tooling/IconKind.h`（枚举抽头 + 3 新种 + 烘焙常量 `kIconPx=64/kIconStrokeWidth=1.5/kIconSupersample=4`）；`IconCatalog.{h,cpp}`（editor-core，ImGui-free）：`IconKey` 55 项映射 + `IconMarkup` 生成表查找 + `IconCatalogSelfCheck`（逐枚 RenderMarkup + 墨迹非空） |
| 烘焙（T4） | `ViewportRenderer.cpp BuildIconPage` 重写：删 `IconCanvas` 与 52 段手绘（−476 行），逐枚 `iconraster::RenderMarkup` → 白 RGBA 64px 单横条；失败槽留空 + `LEMON_ERROR` 点名；启动日志 `editor icons: n=55 px=64 baked=…ms failed=0` |
| 封装合一（T5） | `Icons.h` 新增 `IconUV`（含 flipX）+ `DrawIconAt`（drawlist），`DrawIcon` / `IconButton` 同源；`AssetView` 删除 `av::DrawIconAt`（AssetBrowser 6 处 / FilePicker 5 处改 `ui::DrawIconAt`）；HierarchyPanel 直取 `IconTex/IconUV` 的块改走封装；`LayerIcons.h` 改图集（Eye/EyeOff/Lock/LockOpen），4 调用点传 `app` |
| 单测防线（T3） | `EditorTests.cpp TestIconPipeline`：全目录自检 + 每枚举有键 + `kIconCount == 55` 钉板；checks **36,101 → 36,158（+57）** |
| 文档（T6/T7） | [icon-map.md](../EditorUI/icon-map.md) 全表回填键名 / 55 枚 / 84 键 / 32 未用键；[05 §2](../EngineDesign/05-Editor.md) 图标管线转已实施 + 实测；[ADR-024](../ADR/ADR-024-AssetBrowser-And-FilePicker-Redesign.md) 图标差异条勾销注记；[批④a](../Plans/M15/2026-11-30-b4a-icon-raster-spike.md) 迁移注记 |

## 2. 实测

**启动日志（本机）**

```
editor icons: n=55 px=64 baked=24.8ms failed=0
```

批④a 预估 72 键 ≈ 30–35 ms；84 键全量 spike 实测 35.36 ms（含全部键），编辑器只烘 55 槽 → 24.8 ms，符合线性预估。

**冷启动**（`editor-smoke: cold-start=…`；`/tmp/m15-b4-baseline/`）

| 时点 | 首启（fresh cwd） | 二启（同 cwd） | 备注 |
|---|---|---|---|
| before（HEAD `a55e586`） | 2,641 ms | **742 ms** | 首启含管线缓存冷建（批③ 同族现象），二启为受控读数 |
| after（本批） | 759 ms | **754 ms** | 首启无回归（缓存已热）；二启 +12 ms ≈ 图标烘焙 24.8 ms 与噪声同量级 |

均远 < 2 s 红线；`--final` 冷启动门在 l2 内。

**截帧**：`/tmp/m15-b4-baseline/{before,after}-{zh,en}.png`（3200×1800 = 1600×900 @2×）。after 目检：层级行菱形（空实体）/ 图片（精灵）、工具胶囊（cursor/move/rotate/scale/grid/magnet）、资源面板工具条（sidebar/chevrons/搜索/新建/导入/重命名/删除）全部为原型字形，2× 下 64px 页清晰；`build/iconraster/preview16.png` 逐枚 16px 检视，12 枚补画可辨认（菱形 / 花括号样式表 / 左栏 / 星 / 双向箭头 / 房子 / 导入 / 文件夹+ / 双节点 / 表格 / A / 场记板）。

## 3. 门禁

| 项 | 结果 |
|---|---|
| 构建 | 绿（`cmake --build --preset mac`；`IconRaster.h` 进入生产 TU 后零告警） |
| 单测 | **36,158（+57）**，floor 35,800 不动；`TestIconPipeline` 全绿 |
| ctest | **4/4**（engine-tests / script-tests / imgui-isolation / pkg-pe-selftest） |
| l0 quick | **9/9**（视觉调校定稿后终跑；此前两跑分别撞 smoke-ui `pill` 段 / smoke-assets `picker` 段成批红，**隔离复跑各 3/3 绿**——[批②](../Plans/M15/2026-11-30-b2-smoke-reanchor.md) 登记的注入抖动类，非本批代码） |
| l1（full + 金回放） | **47/48**（唯一红 = **nsi-template**，`--only nsi-template` 隔离 0.1s 即败 = makensis 3.13 环境，既有）；金回放三档 **mismatches=0**；bench-survivor **84fps** ≥65 |
| 原型审计 | `node docs/EditorUI/build-prototypes.mjs` rc=0，8 张 SVG **零 diff**；ICONS 普查 84 键 / 228 标签，全部落在光栅化器支持子集 |
| 生成物确定性 | `export-icons.mjs --header` 两次哈希一致；spike 重编 rc=0、日志 0 字节 |
| i18n | `check_alignment.py` **687/687**（零文案改动） |
| 不变量 | `Engine/` 零 diff；vtable 零新增；场景 / 资产 schema 不动；默认停靠不变；ImGui ID 冲突 0（冒烟 `errors=0`） |
| 调校后复验 | 视觉调校 = 纯绘制改动（图标尺寸 / 标签前缀）：l0 终跑 **9/9** + smoke-ui / smoke-assets 隔离各 **3/3** 绿；l1 / l2 未重跑（用户指令「跑 l0 收尾」） |
| l2（ci-daily） | 见 §3.1 |

### 3.1 l2 实测（2026-11-30，`build/ci-reports/2026-11-30.log`）

- full 回归 **PASS=47 FAIL=1**——唯一红 = **nsi-template**（makensis 3.13 环境，隔离 0.1s 即败，既有口径）。
- ctest **4/4**；bench-survivor **87fps**（≥65）、bench-lights **190fps**（≥55）、bench-td-flow **0.032 / 0.041 ms**（≤2.0）。
- 金回放三档 **mismatches=0**（sim-st 160s / sim-mt 88s / script 33s）。

## 4. 观察 / 登记

1. **图标视觉换源**：64px 线性缩放到 12–36px 显示尺寸；与 32px 程序化页相比，细节（如 prefab 深色点 = 透明孔、eye 杏仁形）按原型语义呈现。逐像素级目检并入 M15 统一窗口。
2. **描边宽单值 1.5**：编辑器现有调用点不传描边宽；原型调用面 1.2–2.2 的差异化留待需要时按（键, 描边宽）现算（批④a §9 已证 0.4 ms/枚可行），本批不做变体烘焙。
3. **32 个原型键未消费**：菜单行内图标（P7）归批⑤；控制台 / 状态机 / 构建面板键按批⑦⑩⑪ 补 `IconKind` 时随烘。
4. **LayerIcons 形状变化**：眼睛/锁由手画圆+斜线改为原型字形（eye/eyeOff/lock/lockOpen），尺寸口径 = 2r 与原半径一致；smoke-tile / smoke-ui 机器面绿，观感并入统一窗口。
5. **用户窗口首日调校（层级行图标尺寸与间距）**：首版 0.9×行高（≈20px）无显式间距 → 图标压字、观感偏大；收到 ≈16px 后与正文贴合 → 定稿 = **0.85×行高（≈19px）+ 标签前缀 5 空格**（≈8–10px 空隙），`HierarchyPanel.cpp` 单点改动；**用户复验「先这样吧」接受（2026-11-30）**；其余面板图标尺寸维持，观感继续随统一窗口走。
6. **用户窗口反馈的批外归口（勿丢）**：① 菜单对勾偏粗 = ImGui 内置 `RenderCheckMark` 随 22px 字号变粗（**不是图标页**），归**批⑤ 菜单 shell**（P7 菜单图标一并处理）；② 层级设计稿差距（类型彩色 tint / 行缩进与选中样式）= **批⑧ 层级自绘**（D4）；本批只负责图标源/尺寸/间距。

## 5. 待用户

- **视觉验收**（并入 M15 统一窗口）：55 枚图标字形与原型一致性（尤其 12 枚补画）、12–36px 各尺寸清晰度（1× / Retina）、prefab 深色点挖孔、图层行眼睛/锁新字形。**已部分**：层级行图标尺寸/间距 2026-11-30 用户复验接受（「先这样吧」，0.85×行高 + 5 空格）。

## 6. 文件

- 新增：`Editor/Tooling/IconKind.h` · `Editor/Tooling/IconCatalog.{h,cpp}` · `Editor/Tooling/IconMarkup.gen.h`（生成物）· `docs/Plans/M15/2026-11-30-b4-icon-pipeline.md` · 本文件
- 迁移：`tools/iconraster/iconraster.h` → `Editor/Tooling/IconRaster.h`
- 修改：`ViewportRenderer.{h,cpp}` · `Icons.h` · `LayerIcons.h` · `AssetView.{h,cpp}` · `AssetBrowserPanel.cpp` · `FilePicker.cpp` · `HierarchyPanel.cpp` · `TilePalettePanel.cpp` · `Editor/CMakeLists.txt` · `tests/engine/EditorTests.cpp` · `tools/iconraster/{export-icons.mjs,spike.cpp}` · `docs/EditorUI/{ui.mjs,icon-map.md}` · `docs/EngineDesign/05-Editor.md` · `docs/ADR/ADR-024-…md` · `docs/Plans/M15/2026-11-30-b4a-icon-raster-spike.md`

## 7. 关联

[批文件](../Plans/M15/2026-11-30-b4-icon-pipeline.md) · [M15.md](../Plans/M15/M15.md) · [批④a spike](../Plans/M15/2026-11-30-b4a-icon-raster-spike.md) · [icon-map.md](../EditorUI/icon-map.md) · [ADR-030](../ADR/ADR-030-EditorUI-v3-Design-Baseline.md) · [05 §2](../EngineDesign/05-Editor.md)