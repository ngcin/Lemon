# M15 批③ —— 字体栈与行高换算

Status: **✅ 机器面 2026-11-30（T1–T8 全落：字体栈 PingFang SC + SFNS 实测装配、字号 22/18、FramePadding 联动、textDim 提亮、hidpi 新口径、en/窄窗规则页；l0 quick 9/9 · l2 full 47/48（唯一红 = nsi makensis 环境，既有）· 金回放三档 mismatches=0 · 冷启动受控对照首/二启 785/784 ms；视觉验收并入统一窗口；已提交 `8af0a6a`（代码）/ `2afc94c`（文档））**——依据 [M15.md](./M15.md) §1 ③ / §5 ③ · [ADR-030](../../ADR/ADR-030-EditorUI-v3-Design-Baseline.md) K2 / S2 / S3 / D-② / D-⑫ / P1 / P3 / P13（已追认 2026-11-29）· [批⓪ 方案](./2026-11-29-b0-plan-and-schedule.md) §5 ③ · [批③a 探针](./2026-11-29-b3a-font-metrics-probe.md) §8（度量已实测）。关键链位置：⓪ ✅ → ① ✅ → ② ✅ → **③ ✅** → ④。

## 1. 目标与范围

**目标**（M15.md ③ + ADR-030 K2 / S2）：

- **字体栈**：macOS = 系统 UI 拉丁 / 数字（`SFNS.ttf`）+ PingFang SC（中文，按名定位 + 回退表）；Windows = 微软雅黑；Linux 维持现有候选表；全部按行高系数实测换算字号（不写死平台系数，运行时用同源 stb_truetype 度量）；找不到 → 回退现有系统 CJK 候选表 → `AddFontDefault`。
- **字号 token 回填**：主 16px / 次级 13px 字面，按行高换算（PingFang 1.400 → 行高 22 / 18，ImGui 1.92 取整口径）；`FramePadding.y` 联动把控件高度拉回 24。
- **消费面合流**：`ScaleK()` 两份定义（`FilePicker.cpp:59` / `AssetView.cpp:59`）+ `AssetBrowserPanel.cpp:262,1515` 的 `GetFontSize()/16` → 单一 `theme::UiScale()`；`av::kFontSecondary` / `SecondaryFontScope` / `SecondaryText` → theme 全局 token / 运行时度量。
- **13px 次级灰提亮**：`kTextDim` #838588 → #9EA0A4（ADR-030 S3 / D-②；原型 `T.textDim` 已是 #9EA0A4，审计改为强比对）。
- **en / 窄窗规则页**（2026-11-29 自 ⓪b 挪入）：`docs/EditorUI/layout-en-narrow.md`——每面板最小宽 + 省略号截断规则（数值按本批字体度量登记；en 冒烟扩面仍归批⑫）。
- **M4 规划「内嵌 OFL 字体子集」关闭注记**：刷新 `ImGuiBackend.cpp` 头注 + [05-Editor](../../EngineDesign/05-Editor.md) §10「待实施」→ 已实施。

**不做**：图标（批④）；面板布局重排 / 字号第三档；工具栏 / 状态栏尺寸（批⑤）；en 冒烟扩面（批⑫）；自绘图标 / 滚动条；新第三方依赖（stb_truetype 为 ImGui 现有 vendored 源，非新增库）；`Engine/` 改动。

## 2. T0 预检（2026-11-30 实读；HEAD `ef2579d`）

| # | 事实 | 证据 |
|---|---|---|
| 1 | 现状字体：macOS 候选表首项 `STHeiti Light.ttc`，`FontNo=0`，`AddFontFromMemoryTTF(..., 16.0f * scale, chineseSimplifiedCommon)`；`ApplyScale` 恒传 1.0（1.92 密度自动栅格） | `Editor/App/ImGuiBackend.cpp:32-45`、`:47-56`、`:144-163`、`:165-177`、`:211-222` |
| 2 | `ReadFileBytes` 上限 **64 MB**；PingFang.ttc 实测 **78,201,856 B** → 现状必被拒 | `ImGuiBackend.cpp:51`；`ls -l /System/Library/AssetsV2/com_apple_MobileAsset_Font7/3419f2.../AssetData/PingFang.ttc` |
| 3 | PingFang 不在 `/System/Library/Fonts/`；位于 AssetsV2 带哈希目录（`com_apple_MobileAsset_Font7/` 下 63 个 asset 目录，`AssetData/PingFang.ttc`）；`SFNS.ttf` = `/System/Library/Fonts/SFNS.ttf`（8.3 MB） | `find /System/Library/AssetsV2 -maxdepth 6 -name 'PingFang*.ttc'`（1 命中）；`ls /System/Library/Fonts/` |
| 4 | 1.92.9b 字号语义：`ScaleFactor = stbtt_ScaleForPixelHeight(info, 1.0)`；merge 源 `ScaleFactor *= SizePixels / ref_size`；`GetFontSize()` = `IM_ROUND(FontSizeBase × 全局因子)`（**整数取整**）；`LegacySize` = AddFont 传入 size；行高/上行/下行只取**非 merge 首源** | `imgui_draw.cpp:4708-4735`、`:4776-4805`、`:9853`；`imgui.cpp:9891-9910`、`:9726`；`imgui.h:4075-4106` |
| 5 | 1.92.9b 合并字体按 source 顺序取首个含该字形的源，且支持 `ImFontConfig::GlyphExcludeRanges` 从某源排除区间（合并重叠字形的官方机制） | `imgui_draw.cpp:4540-4547`、`:4596-4618`；`imgui.h:3757-3766` |
| 6 | 实测行高系数（批③a）：PingFang SC Regular **1.400**（face 3）、SFNS **1.178**、STHeiti 1.000；`lineGap` 不计入 | [批③a §8](./2026-11-29-b3a-font-metrics-probe.md) |
| 7 | `theme::kFontPrimary/kFontSecondary` 现为占位 16/13，注释明言「批③ 按行高实测回填」；`kFramePadY = 4`、`kCtrlH = 24` | `Editor/Tooling/Theme.h:54-67`、`:74`；`Theme.cpp:20` |
| 8 | `kTextDim` 现 #838588；原型 `T.textDim` 已 #9EA0A4；生成器 `allowed` 登记 textDim 差异待批③，`tmap` 已含 textDim（回填后自动强比对） | `Theme.h:38`；`docs/EditorUI/ui.mjs:8,14`；`docs/EditorUI/build-prototypes.mjs:35,81-98` |
| 9 | `ScaleK()` 两份定义 = `GetFontSize()/16`；另有 AssetBrowserPanel 两处同式直算（m.k / 局部 k） | `Editor/Tooling/FilePicker.cpp:59`；`AssetView.cpp:59`；`AssetBrowserPanel.cpp:262`、`:1515` |
| 10 | `av::kFontSecondary = 13` 被 `SecondaryFontScope`（PushFont）、AssetView 行/头居中算术、FilePicker 3 处、AssetBrowserPanel 2 处消费；`SecondaryText()` 颜色 = kTextDim→kText lerp | `AssetView.h:28-45,399,427`；`FilePicker.cpp:846-849,891-895,1215`；`AssetBrowserPanel.cpp:1011,1108-1111,1193-1198` |
| 11 | hidpi 冒烟钉 `font->LegacySize == 16.0`（16pt 设计值口径）；回归步描述同口径 | `Editor/App/EditorAppSmoke.cpp:2751-2801`；`EditorApp.cpp:1197`；`tools/editor-regression.sh:306` |
| 12 | 冷启动口径 = 主循环首帧（`editor-smoke: ... cold-start=%.0fms` / `editor exit: ...` / `--final` 的 `final-coldstart`），红线 < 2000 ms | `EditorApp.cpp:660,1271-1272,1380`；`EditorAppFinal.cpp:158` |
| 13 | 截帧通道：`--screenshot out.png` 拍末帧；`--smoke-lang en` 对任意模式生效（非冒烟默认走设置档）；主窗默认 1600×900；默认停靠 20% / 25% / 30% | `EditorEntry.cpp:58-59,87-88`；`EditorApp.cpp:171-173,193,1234-1247`；`EditorAppChrome.cpp:50-87` |
| 14 | 省略号截断现成件 = `av::DrawTextEllipsized`（退 UTF-8 字节 + 「…」，资产面板 / 文件对话框在用）；面板无最小宽约束（唯一 `SetNextWindowSizeConstraints` 在 FilePicker：680×440）；窄窗既有设计口径 = AnimController <640 画布/检查器堆叠、<520 顶栏折行 | `AssetView.h:49-53`；`FilePicker.cpp:596-598`；`docs/EditorUI/build-prototypes.mjs:1070-1082`；`docs/EditorUI/ondemand.mjs:231-240` |
| 15 | 工作树含并行未提交物：批① 评审收尾（`Theme.h` 资产 tint token + `AssetBrowserPanel.cpp` 改引 + `tests/editor_theme_literals.cmake` 重写 + `tests/fixtures/theme-literals/`）与批④a iconraster spike（`tools/iconraster/`、其批文件；另一会话正在 `build/iconraster/` 跑）。**本批不 stage / 不还原这些文件**；`Theme.h` / `AssetBrowserPanel.cpp` 为混合文件，提交时按 hunk 分离 | `git status --short`、`ps`（2026-11-30 00:48） |
| 16 | [05-Editor](../../EngineDesign/05-Editor.md) §10 已预置 ADR-030 K2 修订注记（标「待实施」）；ADR-030「实施注记」要求落地后回填实测数字 | `docs/EngineDesign/05-Editor.md:321`；ADR-030 144 行 |

**结论**：无阻塞未知项。三个实现要点 = ① 读文件上限必须抬到 >78 MB；② 拉丁 / 中文分源靠 `GlyphExcludeRanges` + merge；③ 1.92 字号是整数取整，token 取「行高」而不是「字面」（22 / 18），字面 16/13 由此误差 ≤1.8%，属预期。

## 3. 设计决定

- **D1 运行时度量，不写死平台系数**：新增 `Editor/App/FontStack.{h,cpp}`（纯 stb_truetype，无 ImGui / Vulkan）。启动时对加载文件算 `factor = (ascent − descent) / upem`（与 ImGui `imgui_draw.cpp` 同源；`lineGap` 不计），把 b3a 的实测表从「离线数字」升级为「运行时事实」——Windows 雅黑系数无需硬编码，真机日志即实测值。stb_truetype 用 `STBTT_STATIC + STB_TRUETYPE_IMPLEMENTATION` 单独 TU 引入（ImGui 自带同一 vendored 源，**非新增第三方库**，不登记 THIRD_PARTY）。
- **D2 字体栈**：
  - macOS 主字体 PingFang.ttc：在 `com_apple_MobileAsset_Font7/*/AssetData/` 下按名枚举候选，face 按 `family = "PingFang SC"` + `style = "Regular"` 选中（批③a 实测 = face 3；不硬编码序号），失败退 face 0；文件读不到 / 无可用 face → 现有 STHeiti / Songti / Arial Unicode 回退表（face 0），全失败 → `AddFontDefault`。
  - macOS 拉丁：`SFNS.ttf` 以 merge 模式并入；主源用 `GlyphExcludeRanges` 排除 Basic Latin + Latin-1 Supplement（0x20–0x7E、0xA0–0xFF），保证拉丁 / 数字取自系统 UI 字体、中文取自 PingFang（含 CJK 标点与省略号）。
  - Windows 主字体 `msyh.ttc`（face 按 family `Microsoft YaHei` + style `Regular`，退 face 0；回退 simhei.ttf）；拉丁同样出自雅黑，不 merge。
  - Linux 维持现有候选表（Noto CJK 若 CFF 由 stbtt 预检拦下，自动跳过）；不 merge。
  - 读文件上限 64 MB → **128 MB**（PingFang 78 MB；常驻内存 +23 MB，接受并记 DevLog）。
- **D3 字号换算**：`emPx = 16 / 13`（设计字面）；`AddFont size = round(emPx × factor)` → PingFang 栈 **22 / 18**（1.92 取整后实际字面 15.71 / 12.86，偏差 ≤1.8%，ADR-030 S2 已接受整数口径）。merge 源 size = `primarySize × f_latin / f_primary`（PingFang 栈 18.51），任意动态字号下两源字面同步缩放。
- **D4 令牌与运行时度量**：`Theme.h` 增 `kFontPrimaryEm/kFontSecondaryEm = 16/13`（设计口径）与 `kFontPrimary/kFontSecondary = 22/18`（参考栈行高）；新增运行时 `g_fontPrimaryPx/g_fontSecondaryPx` + `SetFontMetrics()`（`ImGuiBackend` 加载后写）与 `FontPrimaryPx()/FontSecondaryPx()/UiScale()`。`av::kFontSecondary` 退役，`SecondaryFontScope` 用 `FontSecondaryPx()`；`ScaleK()` 保留为本地薄封装 → `theme::UiScale()`；`AssetBrowserPanel` 两处直算同改。
- **D5 FramePadding 联动**：`Theme.cpp` 的 `FramePadding.y = max(0, (kCtrlH·k − FontPrimaryPx()) / 2)`（PingFang 栈 = (24−22)/2 = 1）——控件高度回到 24，菜单 / 行高不再被行高抬走；`ApplyScale` 调序为「先重建字体（写度量）→ 再铺样式」。
- **D6 次级灰提亮**：`Theme.h kTextDim` → #9EA0A4（0.620/0.627/0.643）；`av::SecondaryText()` 的 lerp 随之提亮；原型审计把 textDim 从 `allowed` 移入强比对并改注释（SVG 预期零 diff）。
- **D7 hidpi 冒烟重钉**：`fontOk = |LegacySize − FontPrimaryPx()| < 0.01 ∧ 16.0 ≤ LegacySize ≤ 24.0`（上界 = 16 × 1.5 覆盖平台字体系数；密度双重放大 ≥32 → 红）。描述与注释改「设计行高」口径。
- **D8 en / 窄窗规则页**：只出文档（数值登记 + 规则），不改面板代码；截断机制引用现成 `av::DrawTextEllipsized`，机器面强制执行（钩子矩形不超窗）归批⑫。

## 4. 任务分解

| 任务 | 文件 | 内容 |
|---|---|---|
| T0.5 | — | 基线：构建当前树 → 二进制拷 `/tmp/m15-b3-baseline/`；`--smoke --frames 240` × zh / en `--screenshot`；冷启动（首启 / 二启 `--project` 新目录）读数留档 |
| T1 | `Editor/App/FontStack.h` / `.cpp`（新增）+ `Editor/CMakeLists.txt` | stbtt 封装：读文件（128 MB 上限）/ face 枚举 / family·style 名查找 / factor 计算；文件头注明度量公式来源 |
| T2 | `Editor/Tooling/Theme.h` / `Theme.cpp` | D4 令牌 + 运行时度量 + `UiScale()`；D5 FramePadding；D6 kTextDim；删 `kFramePadY`（改为推导） |
| T3 | `Editor/App/ImGuiBackend.cpp`（+ `.h` 注释） | D2 字体栈 + D3 换算 + merge / 排除区间 + 加载日志（path/face/family/factor/size）；`ApplyScale` 调序；头注按 ADR-030 K2 / M4 §2.3 关闭改写 |
| T4 | `Editor/Tooling/AssetView.h` / `.cpp`、`Editor/Tooling/FilePicker.cpp`、`Editor/Panels/AssetBrowserPanel.cpp` | `av::kFontSecondary` 退役 → `theme::FontSecondaryPx()`；`SecondaryFontScope` 改引；`ScaleK` 两处 + 直算两处 → `theme::UiScale()` |
| T5 | `Editor/App/EditorAppSmoke.cpp`、`EditorApp.cpp`、`EditorApp.h`、`EditorEntry.cpp`、`tools/editor-regression.sh` | D7 hidpi 断言与注释；「16pt 设计值」注释改口径（含三处头/入口注释）；回归步描述 |
| T6 | `docs/EditorUI/build-prototypes.mjs`、`ui.mjs` | textDim 移出 allowed → 强比对；注释同步；`node build-prototypes.mjs` rc=0 且 8 张 SVG 零 diff |
| T7 | `docs/EditorUI/layout-en-narrow.md`（新增） | en / 窄窗规则页：字体度量基线、每面板最小宽（8px 栅格）+ 截断次序、既有 640/520 阈值登记、批⑫ 机器面计划；`docs/README.md` 目录说明补一笔 |
| T8 | 文档 | 05 §10 注记转「已实施 + 实测」；ADR-030 实施注记；M15.md ③ 行；批文件 Status / §7 实测；WIP.md；AGENTS.md 状态；DevLog |
| T9 | 门禁 | 构建 → l0 quick 9/9 → l1（ed-all 面）→ l2（批收口）；冷启动首 / 二启；zh / en 截帧；check_alignment；单测持平；`Engine/` 零 diff |

**门禁节奏**：T1–T3 后构建 + `--smoke-hidpi` + `--smoke` 单跑；T4 后 quick；T5–T7 后 l1；收口 l2。

## 5. 验收（机器面）

- 构建绿；`--smoke-hidpi => PASS`（新口径）；`--smoke`（basic）`cjkFont=OK`、`cold-start < 2000ms`。
- 冷启动（首启 / 二启）< 2000 ms；对比 T0.5 基线读数记录增量。
- l0 quick 9/9；l1 通过；l2 全量（nsi 环境红按既有口径）。
- `node docs/EditorUI/build-prototypes.mjs` rc=0，8 张 SVG 零 diff；`python3 Editor/Strings/check_alignment.py` rc=0。
- 单测 **36,101** 持平；`Engine/` 零 diff；vtable 零新增；金回放三档零重录。
- zh / en 截帧入库（`/tmp` 留档 + DevLog 记录）；日志打印实际 face / factor / size，与批③a 实测一致（PingFang SC Regular 1.400 → size 22；SFNS 1.178 → merge size 18.51）。

## 6. 风险 / 待定

| # | 风险 | 处置 |
|---|---|---|
| R1 | PingFang 78 MB 读入 + TTC 解析拉冷启动 | T0.5 / T9 实测；超预算则只在找不到更小文件时降级 STHeiti 并记 ADR 修订注记 |
| R2 | 1.92 整数取整 → 字面 15.71 而非 16 | 已接受（ADR-030 S2「行高定字号」；偏差 ≤1.8%）；若用户实看偏小，回退方案 = size+1（23/19）并重跑冒烟 |
| R3 | 全局行高 16 → 22，首个全局布局变批 | 批② 钩子重锚先行；l0 quick 的 smoke-ui / drag / close 全覆盖；红先按 `--only` 隔离 |
| R4 | 混合文件（`Theme.h` / `AssetBrowserPanel.cpp`）与并行未提交改动重叠 | 只叠加、不 stage 并行改动；提交时 hunk 级分离（批① 收尾工作树行） |
| R5 | SFNS 为可变字体，stbtt 取默认实例 | 批③a 已实测可加载（factor 1.178）；渲染质量以截帧目检 |
| R6 | 次级 13px 在 1× 屏可读性（ADR-024 D13 兜底） | 提亮到 #9EA0A4 后实测；不可读则按 ADR-024 D13 回退 16px（另记 ADR 修订） |
| R7 | 并行会话（批④a iconraster）占用 CPU / 构建 | 只碰 `build/iconraster`，不碰 `build/mac`；回归 / 冷启动测前 `pgrep` 复核并看负载 |

## 7. 实测记录（2026-11-30 收口回填）

| 项 | 结果 |
|---|---|
| 字体日志 | PingFang.ttc **face=3（PingFang SC Regular, factor=1.400）size=22/18**；SFNS.ttf face=0（System Font Regular, factor=1.178）**merge=18.51** —— 与批③a 探针表一致 |
| 冷启动（受控：各自 fresh cwd，前后同机同负载 ≈4–5） | after **首启 785 ms / 二启 784 ms**；before 802 / 759 ms —— 无回归，均 < 2 s；早前 3.6 s 首跑读数 = 管线缓存冷 + 负载 ≈10 的非受控旁证（基线同状） |
| hidpi | `density=2.00 font=22.0px (designed=1 sane=1) => PASS` |
| l0 quick | **9/9**（首跑负载 ≈9.5 时 smoke-ui scrub 一次 10.0° 红；隔离 5/5=14.0° 绿 + full 重跑绿——负载型注入抖动，批② 同族） |
| full 回归 / l2 | **47/48**（唯一红 = nsi-template makensis 3.13 环境，既有口径）；早前一次 46/48 的另一红 = engine-tests `staged frames respect budget`（20k 场墙钟 12ms sanity，负载下超；**隔离 3/3 绿 + ctest 4/4 绿**，`Engine/` 零 diff 判负载噪声） |
| ctest / 单测 | ctest **4/4**；单测 **36,101** 持平（本批不加测试） |
| 金回放 | sim-st / sim-mt / script 三档 **mismatches=0** |
| check_alignment | **687/687** |
| 原型审计 | `node docs/EditorUI/build-prototypes.mjs` rc=0；8 张 SVG **零 diff**；对比度 13 配对全绿（textDim 最低 4.61:1） |
| 截帧 | `/tmp/m15-b3-baseline/{before,after}-{zh,en}.png`（1600×900）：PingFang / SFNS 字形、行高 22、控件高 24、13px 提亮；en 无项目卡提示句裁切 = 基线同状既有缺陷（[规则页](../../EditorUI/layout-en-narrow.md) §4 登记） |
| 不变量 | `Engine/` 零 diff；vtable 零新增；场景 / 资产 schema 不动；默认停靠不变；ImGui ID 冲突 0（冒烟日志） |
| 判定 | 机器面收口；视觉验收 = 用户统一窗口（zh / en × 1× / Retina） |

## 8. 关联

[M15.md](./M15.md) · [批⓪ 方案](./2026-11-29-b0-plan-and-schedule.md) §5 ③ · [批③a 探针](./2026-11-29-b3a-font-metrics-probe.md) · [ADR-030](../../ADR/ADR-030-EditorUI-v3-Design-Baseline.md) · [05-Editor](../../EngineDesign/05-Editor.md) §10 · [原型 ui.mjs](../../EditorUI/ui.mjs) · [生成器](../../EditorUI/build-prototypes.mjs) · [ImGuiBackend.cpp](../../../Editor/App/ImGuiBackend.cpp) · [Theme.h](../../../Editor/Tooling/Theme.h) · [WIP](../../../WIP.md)