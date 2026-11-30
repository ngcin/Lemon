# M15 批④ —— 图标管线（SVG 源 + 自写光栅化 · 贴图 64px）

Status: **✅ 机器面 2026-11-30**（T1–T8 全落：自写光栅化器接产 / ICONS 84 键 / `IconKind` 55 枚 64px / 三套封装合一 / LayerIcons 并入图集 / 单测 +57；l0 **9/9** · l1 / l2 **47/48**（唯一红 = nsi makensis 环境，既有）· 金回放三档零漂移 · 冷启动二启 **754 ms**；视觉验收并入统一窗口；**代码已提交 `584504b`**）——开工令 = 用户「开批④，用自写光栅化器」；依据 [M15.md](./M15.md) §1 ④ / §5 · [批⓪ 方案](./2026-11-29-b0-plan-and-schedule.md) §5 ④ · [ADR-030](../../ADR/ADR-030-EditorUI-v3-Design-Baseline.md) K3 / D11 · [icon-map.md](../../EditorUI/icon-map.md) · [批④a spike](./2026-11-30-b4a-icon-raster-spike.md) §9。关键链：⓪ ✅ → ① ✅ → ② ✅ → ③ ✅ → **④ ✅** → ⑤。

## 1. 目标与范围

**目标**（M15.md ④ + ADR-030 K3）：

- **图标源 = 原型 SVG 路径**：`docs/EditorUI/ui.mjs` `ICONS`（16 栅格 / 1.5 描边 / 圆头圆角）为唯一真源；40 枚重画用对应键路径；12 枚补画按同风格新增进 `ICONS`（Entity、AssetRcss、Sidebar、Star、Sort、Home、Import、FolderAdd、AssetController、AssetTable、AssetFont、AssetScene）。
- **自写光栅化器接产**：批④a spike 的 `iconraster.h` 迁入 `Editor/Tooling/IconRaster.h` 作为生产代码（header-only、仅标准库），启动时以 ss=4 烘 64px 覆盖率页；不引 lunasvg，不登记 THIRD_PARTY / 07。
- **贴图 32 → 64**：形状页由 `kIconPx = 32` 升 64（单横条，槽位 = `IconKind` 枚举序）；白形状 + alpha 覆盖，绘制端 tint 不变。
- **三套封装合一**：`DrawIcon`（ImGui 项）/ `DrawIconAt`（drawlist）/ 直接取纹理 → 统一收口到 `Editor/Tooling/Icons.h`；`HierarchyPanel` 直取 `IconTex`/`IconUV` 的块改走 `DrawIconAt`；`av::DrawIconAt` 退役。
- **LayerIcons 并入图集**（icon-map 批④ 范围决策）：眼睛 / 锁由 ImDrawList 手画改为图集图标（新增 `IconKind::Eye / Lock / LockOpen`，对应 `ICONS` 的 `eye / lock / lockOpen`）；`LayerIcons` 保留函数名与调用形态，内部走统一封装。
- **单测防线**：新增图标目录自检（每个 `IconKind` 有键、键在生成表内、全部 markup 在 64px/ss=4 下可渲染且非空墨迹）——图标是全局资产，坏一枚不应靠肉眼发现。

**不做**：菜单行内图标（ADR-030 P7，批⑤）；35 个暂未消费的原型键不补 `IconKind`（批⑤⑥⑦⑩⑪ 按需）；图标描边宽多变体（编辑器调用点不传描边宽；统一 1.5 设计权重，后续按需）；`Engine/` 改动；面板布局重排；新第三方依赖；`docs/EditorUI` 原型页面视觉变更（仅 ICONS 增键，8 张 SVG 应零 diff）。

## 2. T0 预检（2026-11-30 实读；HEAD `a55e586`，工作树干净）

| # | 事实 | 证据 |
|---|---|---|
| 1 | 现状图标 = 程序化形状页：52 枚 `IconKind`，逐枚 `IconCanvas` 4× 超采样画在 32px 坐标系，box 降采样为 **32px** 白 RGBA 单横条（槽位 = 枚举序），纹理注册图集槽 2 | `Editor/Interaction/ViewportRenderer.h:36-56,102,104,113-115,124`；`ViewportRenderer.cpp:32-100,103-492,473-490,552-554,566-573` |
| 2 | ImGui 纹理与重绑：`IconTex()` 经 `RegisterViewportTexture`；设备丢失 / 换项目走 `RebindProceduralIcons` | `ViewportRenderer.cpp:581,616-624`；`ViewportRenderer.h:196-197`；`ImGuiBackend.cpp:422-431` |
| 3 | 三套封装调用面：`ui::DrawIcon`（ImGui 项）/ `ui::IconButton`（`Icons.h`）；`av::DrawIconAt`（drawlist，AssetBrowser 6 处 + FilePicker 5 处 + AssetView 内部 2 处）；`HierarchyPanel.cpp:502-515` 直取纹理；`LayerIcons.h` 手画眼睛/锁（HierarchyPanel 2 处、TilePalettePanel 2 处） | `Icons.h:13,30`；`AssetView.h:55`；`AssetView.cpp:62-73,89,125`；`AssetBrowserPanel.cpp:818,951,953,1049,1072,1095`；`FilePicker.cpp:815,914,993,1012,1042`；`HierarchyPanel.cpp:501-516,949,962`；`TilePalettePanel.cpp:675,689` |
| 4 | 映射表已定形：52 枚 = 重画 40（用到 37 个不同键）+ 补画 12；原型 72 键中 35 键暂无 `IconKind`；LayerIcons「批④ 若并入形状页可换——属批④ 范围决策」 | `docs/EditorUI/icon-map.md:11-67,68-92,94-103` |
| 5 | 原型 ICONS：72 键自闭合片段；渲染语境 = 组 `fill=none stroke=currentColor round caps/joins`，默认 sw=1.5（按 16 栅格归一） | `docs/EditorUI/ui.mjs:89-164,165-168` |
| 6 | 光栅化器已验收：72/72 零 unsupported、selftest 16/16、MAE 0.435/255、72 键 @64px ss=4 ≈ 30–35 ms、确定性五图哈希稳定、ASan/UBSan 全净 | `tools/iconraster/iconraster.h:556`（`RenderMarkup` 签名）；`tools/iconraster/spike.cpp`；[批④a §9](./2026-11-30-b4a-icon-raster-spike.md) |
| 7 | 调用点显示尺寸 12–36px、描边宽过普 1.2–2.2（原型调用面）；编辑器封装不传描边宽 → 单 64px 图集按线性缩放可覆盖 | [批④a §9](./2026-11-30-b4a-icon-raster-spike.md)「批④ 要知道的事」第 1 条；`Icons.h` / `AssetView.h` 签名 |
| 8 | CMake 显式源列表、无 glob：`lemon-editor-core`（ImGui-free）/ `lemon-editor` 两级；头文件不入列表；`Editor/` 为公共 include 根 | `Editor/CMakeLists.txt:21-38,62-112` |
| 9 | 启动链：`EditorApp.cpp:223-224` → `ViewportRenderer::Init` → `ProceduralAtlas::Build` → `BuildIconPage`；冷启动计时 = 主循环首帧；红线 < 2000 ms | `EditorApp.cpp:223-224,658-661,1271,1380`；`ViewportRenderer.cpp:519-564`；[05 §开销纪律](../../EngineDesign/05-Editor.md) |
| 10 | 现状无图标单测、无图标回归步；通用 ImGui ID 冲突门在冒烟内 | `tests/engine/EditorTests.cpp`（零 icon 断言）；`EditorApp.cpp:59-62,219-221,1041-1050,1262` |
| 11 | 原型生成器输出 8 张 SVG（`build-prototypes.mjs` 尾部 writeFileSync）+ 令牌/间距审计；ICONS 增未被页面引用的键 → 输出应零 diff | `docs/EditorUI/build-prototypes.mjs` 尾部；本批 T3 实测 |
| 12 | `EditorTests` 仅 `LEMON_BUILD_EDITOR` 时编译编辑域（link `lemon-editor-core`） | `tests/CMakeLists.txt:8-38` |
| 13 | 设计文档已预置落地点：05 §2「图标管线（落地 = 批④）」；ADR-024 可预见差异「程序化位图图标比线性 SVG 略软」随批④ 勾销 | `docs/EngineDesign/05-Editor.md:57`；`docs/ADR/ADR-024-AssetBrowser-And-FilePicker-Redesign.md:56`；[M15.md](./M15.md) §5 债表 |
| 14 | 批④a 核心 `iconraster.h` 在 `tools/`（不进 CMake），生产消费需迁入 `Editor/`；spike 编译命令 `-I tools/iconraster` 需随迁改 | 批④a §5；`tools/iconraster/spike.cpp:6` |

**结论**：无阻塞未知项。三个实现要点 = ① 12 枚补画先入 `ui.mjs`（保持原型为唯一真源）并以脚本生成 C++ 表；② 光栅化器迁 `Editor/Tooling/`（生产代码不依赖 `tools/`）；③ 三套封装以 `Icons.h` 为单一出口，`LayerIcons` 换图集但保留函数名。

## 3. 设计决定

- **D1 自写光栅化器（用户拍板 2026-11-30）**：`tools/iconraster/iconraster.h` **迁移**为 `Editor/Tooling/IconRaster.h`（`git mv`，单份真源）；`tools/iconraster/spike.cpp` 改引新路径（编译命令 `-I Editor/Tooling`）；不引 lunasvg、不登记 THIRD_PARTY / 07。算法与语义原样保留（批④a 已机器验收）。
- **D2 图标源唯一真源 = `ui.mjs` ICONS**：12 枚补画按 16 栅格 / 1.5 描边 / 自闭合片段写进 `ICONS`（追加段注明「批④ 补画」）；`export-icons.mjs` 增 `--header` 输出 checked-in 生成表 `Editor/Tooling/IconMarkup.gen.h`（84 键；regen 命令写进文件头与批文件）。原型生成器因页面未引用新键 → 8 张 SVG 零 diff。
- **D3 烘焙口径**：槽位 = `IconKind` 枚举序（UV 公式不变），每枚 64px、ss=4、`strokeWidth = 1.5`（16 栅格单位，与原型 `icon()` 默认一致）；失败槽留空 + `LEMON_ERROR` 点名（启动日志），单测兜底「全部可渲染且 ink>0」。
- **D4 三套封装合一**：`Icons.h` 增加 `DrawIconAt`（drawlist 版）与共用 UV/flip 逻辑；`DrawIcon`（ImGui 项）与 `IconButton` 复用同一 UV 入口；`av::DrawIconAt` 退役（调用点改 `ui::DrawIconAt`）；`HierarchyPanel` 直取纹理块改 `ui::DrawIconAt`；此后 `IconTex/IconUV` 只允许出现在 `Icons.h`。
- **D5 IconKind 与目录分层**：枚举抽到 `Editor/Tooling/IconKind.h`（ImGui-free，`ViewportRenderer.h` 转引）+ 新增 `Eye / Lock / LockOpen`（52 → **55**）；新增 `Editor/Tooling/IconCatalog.{h,cpp}`（editor-core，ImGui-free）：`IconKey(IconKind)` 映射 + `IconMarkup(IconKind)` 查生成表 + `IconCatalogSelfCheck()`。
- **D6 LayerIcons 换图集**：保留 `DrawEyeIcon / DrawLockIcon` 函数名与 `(EditorApp&, center, r, state, col)` 形态；内部 `DrawIconAt(Eye/EyeOff/Lock/LockOpen)`（尺寸 = 2r，与现手画半径口径一致）；4 个调用点改签名。
- **D7 测试**：`EditorTests.cpp` 新增 `TestIconPipeline`（LEMON_EDITOR_CORE 域）：55 枚全部有键；生成表 84 条全部 `RenderMarkup(…, 1.5, 64, 4)` 成功且墨迹 bbox 落在画布内、ink>0；键无重复。checks 随批净增，绊线 35,800 不动。

## 4. 任务分解

| 任务 | 文件 | 内容 |
|---|---|---|
| T0.5 | — | 基线：拷当前 `lemon-editor` 到 `/tmp/m15-b4-baseline/`；`--smoke --frames 240 --screenshot` × zh/en；冷启动（fresh cwd 首 / 二启）读数留档 |
| T1 | `docs/EditorUI/ui.mjs`、`docs/EditorUI/icon-map.md` | 12 枚补画写入 ICONS（批④ 段）；icon-map 主表回填键名、计数改 52+3 / 84 键、LayerIcons 处置改「并入图集」 |
| T2 | `tools/iconraster/export-icons.mjs`、`Editor/Tooling/IconMarkup.gen.h`（新增，生成物）、`Editor/Tooling/IconRaster.h`（迁移自 `tools/iconraster/iconraster.h`）、`tools/iconraster/spike.cpp` | `--header` 生成 C++ 表（84 键，raw string，文件头写 regen 命令）；核心迁移 + spike 改引；`node … --header` 与 spike 重编快跑自证 |
| T3 | `Editor/Tooling/IconKind.h`（新增）、`ViewportRenderer.h`、`Editor/Tooling/IconCatalog.{h,cpp}`（新增）、`Editor/CMakeLists.txt`、`tests/engine/EditorTests.cpp` | 枚举抽头 + 3 新种；目录映射 / 生成表查询 / 自检；core 源列表加 `IconCatalog.cpp`；单测 `TestIconPipeline` |
| T4 | `Editor/Interaction/ViewportRenderer.cpp/.h` | `BuildIconPage` 换 iconraster 烘 64px（删 IconCanvas 与 52 段手绘）；`kIconPx = 64`；启动日志 `editor icons: n=55 px=64 baked=…ms`（槽位数 + 耗时） |
| T5 | `Editor/Tooling/Icons.h`、`AssetView.h/.cpp`、`AssetBrowserPanel.cpp`、`FilePicker.cpp`、`HierarchyPanel.cpp`、`LayerIcons.h`、`TilePalettePanel.cpp` | D4/D6：`DrawIconAt` 收口 Icons.h；`av::` 调用点改 `ui::`；Hierarchy 直取纹理块改走封装；LayerIcons 换图集 + 4 调用点 |
| T6 | `docs/Plans/M15/2026-11-30-b4a-icon-raster-spike.md`（关联注记）、`docs/EngineDesign/05-Editor.md`、`docs/ADR/ADR-024-…md`、`docs/DevLog/2026-11-30-m15-b4-icon-pipeline.md`（新增） | 批④a 关联补「核心已迁」；05 §2 图标管线条转「已实施 + 实测」；ADR-024 图标差异条勾销注记；DevLog |
| T7 | 文档收口 | 本文件 Status / §7 实测；M15.md ④ 行；WIP.md；AGENTS.md 状态 + 待用户；里程碑状态（如格式适用） |
| T8 | 门禁 | 构建 → l0 quick → 受影响冒烟（basic / ui / assets / tile / tilemap）+ zh/en 截帧 → l1 → 冷启动 → l2（批收口） |

**门禁节奏**：T2 后重编 spike 自证；T3–T5 后构建 + ctest（新单测）+ quick；T5 后目检截帧；收口 l2。

## 5. 验收（机器面）

- 构建零告警；`ctest` 4/4；单测 checks 净增（新图标自检），下限绊线不动。
- `--smoke` / `--smoke-ui` / `--smoke-assets` / `--smoke-tile` / `--smoke-tilemap` 全绿；ImGui ID 冲突 0。
- 冷启动首 / 二启 < 2000 ms（对照 T0.5，增量记录）；启动日志含槽位数与烘焙耗时。
- l0 quick 9/9；l1 受影响步；l2 全量（nsi 环境红按既有口径）。
- `node docs/EditorUI/build-prototypes.mjs` rc=0、8 张 SVG 零 diff；`export-icons.mjs` 普查行与生成表键数一致（84）。
- 代码口径：`IconTex/IconUV` 仅出现在 `Icons.h`（grep 自证）；`Engine/` 零 diff；vtable 零新增；场景 / 资产 schema 不动。
- zh / en 截帧 before/after 留档（`/tmp/m15-b4-baseline/`），图标形状按原型路径、64px 页在 1× / Retina 下清晰度不劣于 32px 程序化页。

## 6. 风险 / 待定

| # | 风险 | 处置 |
|---|---|---|
| R1 | 12 枚补画风格不齐（自绘无原型参照） | 统一 16 栅格 / 1.5 描边 / 圆头；截帧目检；用户统一窗口可再调路径 |
| R2 | 64px 图集 + 55 槽 → 纹理 3520×64；冷启动烘焙耗时 | 单批实测（预计 ~20–30 ms）；日志读数对照 2 s 红线 |
| R3 | 图标视觉变化波及冒烟像素断言 | 冒烟断言面为视口 RT / 钩子矩形，非 ImGui 图标像素；quick 全量复核 |
| R4 | `LayerIcons` 换图集后尺寸/颜色语义漂移（如禁用半透明） | 调用点 col 原样透传；尺寸 = 2r 对齐；tile 层与层级层两处截帧目检 |
| R5 | `IconKind` 枚举中间插入影响持久化 | 无磁盘/网络序列化该枚举（仅 UI 绘制索引）；grep 自证无存档引用 |
| R6 | 原型 ICONS 增键触发 SVG diff | 生成器只渲染页面引用键；T1 后立即零 diff 实测，红则回退新键写法 |

## 7. 实测记录（2026-11-30 收口回填）

| 项 | 结果 |
|---|---|
| 源与映射 | ICONS **72 → 84 键**（补画 12：`entity` / `styleSheet` / `sidebar` / `star` / `sort` / `home` / `import` / `folderPlus` / `stateMachine` / `table` / `font` / `assetScene`）；`IconKind` **52 → 55**（+ Eye/Lock/LockOpen）；8 张原型 SVG **零 diff**；普查 84 键 / 228 标签全部落在光栅化器支持子集 |
| 烘焙 | 55 槽 × **64px**，ss=4 / sw=1.5；本机 **24.8 ms**、failed=0；纹理 3520×64；启动日志 `editor icons: n=55 px=64 baked=24.8ms failed=0` |
| 生成物 | `IconMarkup.gen.h` 84 条 raw string；两次生成 sha1 一致（`cad225ac…`） |
| i18n | `check_alignment.py` **687/687**（本批零文案改动） |
| 封装合一 | `IconTex/IconUV` 只经 `Icons.h` 消费（grep 自证）；`av::DrawIconAt` 与 Hierarchy 直取纹理块退役；LayerIcons 4 调用点走图集 |
| 单测 | **36,158（+57）**：`TestIconPipeline` 55 枚逐枚自检 + `kIconCount == 55` 钉板 |
| ctest | **4/4** |
| l0 quick | **9/9**（视觉调校定稿后终跑；此前两跑分别撞 smoke-ui `pill` / smoke-assets `picker` 成批红，**隔离各 3/3 绿** = 批② 登记的注入抖动类） |
| l1（full + 金回放） | **47/48**（唯一红 = nsi-template，隔离 0.1s 即败 = makensis 3.13 环境）；金回放三档 **mismatches=0**；bench-survivor **84fps** |
| l2（ci-daily） | **47/48**（同口径）；ctest 4/4；bench-survivor **87** / bench-lights **190** / bench-td-flow **0.032 · 0.041 ms**；金回放三档 **mismatches=0** |
| 冷启动 | fresh cwd 首 / 二启 **759 / 754 ms**（before 二启 742 ms；before 首启 2641 ms 含管线缓存冷建，不作对照）——均 < 2 s |
| 截帧 | `/tmp/m15-b4-baseline/{before,after}-{zh,en}.png`（1600×900 @2×）；`build/iconraster/preview16.png` 逐枚 16px 可辨 |
| 不变量 | `Engine/` 零 diff；vtable 零新增；场景 / 资产 schema 不动；ImGui ID 冲突 0 |
| 视觉调校（用户窗口首日） | 层级行图标 **0.85 × 行高（≈19px）+ 5 空格前缀**（≈8–10px 空隙）；`HierarchyPanel.cpp` 单点，其余面板维持；**用户复验「先这样吧」接受（2026-11-30）** |
| 批外归口（用户窗口） | 菜单对勾偏粗 = ImGui 内置画法 → **批⑤**；层级类型 tint / 行样式差距 → **批⑧**（D4） |
| 调校后复验 | 纯绘制改动（图标尺寸 / 标签前缀）：l0 终跑 **9/9**；smoke-ui / smoke-assets 隔离各 **3/3** 绿；l1 / l2 未重跑（按用户指令以 l0 收尾） |
| 判定 | 机器面收口；视觉 = 用户统一窗口（55 枚字形 / 12 枚补画 / 图层眼睛锁；层级行尺寸/间距已接受） |

## 8. 关联

[M15.md](./M15.md) · [批⓪ 方案](./2026-11-29-b0-plan-and-schedule.md) §5 ④ · [批④a spike](./2026-11-30-b4a-icon-raster-spike.md) · [icon-map.md](../../EditorUI/icon-map.md) · [原型 ui.mjs](../../EditorUI/ui.mjs) · [ADR-030](../../ADR/ADR-030-EditorUI-v3-Design-Baseline.md) · [05-Editor](../../EngineDesign/05-Editor.md) §2 · [WIP](../../../WIP.md)