# M13 批① —— 数据 + 运行时（viewport 配置 / FitViewport / letterbox）

- 日期：2026-12-01（开工令 = 用户当日「开工」）
- 批文件：[2026-12-01-b1-data-runtime.md](../Plans/M13/2026-12-01-b1-data-runtime.md) · 设计：[ADR-028](../ADR/ADR-028-Viewport-And-Design-Resolution.md)（D1–D6 / S1–S3）· 枢纽：[M13.md](../Plans/M13/M13.md)
- 范围：`project.lemon` viewport 解析 + `renderer::FitViewport` + `lemon-game` 运行时消费（窗口/相机/UI dp/宽高比/letterbox/指针/IME/音频）+ RHI `ClearRegion`/`SetViewportScissorRect` + RmlUi 偏移视口 + `--smoke-viewport` 回归步。

## 1. 落地清单

| 面 | 文件 | 内容 |
|---|---|---|
| 配置类型 | `Engine/Renderer/ViewportFit.h`（新） | `StretchMode{Keep,Expand,Fill}` / `ViewportSettings` / `ViewportFit` / `FitViewport` 声明（纯数据 + 纯数学，零渲染依赖） |
| 纯函数 | `Engine/Renderer/ViewportFit.cpp`（新，入 `engine/CMakeLists.txt`） | keep：`scale=min` → `round(design×scale)` 居中，尺寸钳 `[8,swap]`（swap<8 时 = swap 本身，避免 clamp UB）；expand/fill：全幅 + 各自相机比；退化参数回落全幅 |
| 解析 | `Engine/Assets/ProjectFile.h/.cpp` | 可选 `viewport{width,height,stretch}`：width/height 64–16384 正整数、stretch 缺省 keep/三选一；任一非法 = 整块忽略 + 单次 WARN 回落旧行为；不升 schemaVersion |
| RHI | `Engine/Renderer/RHI.h/.cpp` | `SetViewportScissorRect(x,y,w,h)`（原点版）+ `ClearRegion(x,y,w,h,color)`（`vkCmdClearAttachments`，pass 内 attachment 0；Vulkan 类型仍只在 .cpp） |
| UI 后端 | `Engine/Renderer/RmlUiBackend.h/.cpp` | `BeginFrame(cl,rtW,rtH,vpX=0,vpY=0)`：viewport/scissor（全幅复位 + 区域 clamp 后）带画布原点偏移；缺省 0 = 旧行为 |
| UI 子系统 | `Engine/UI/UiSubsystem.h/.cpp` | `Render(cl,rtW,rtH,vpX=0,vpY=0)` 透传；画布尺寸 = 矩形像素、dp 比 = rectH/dpRefH（keep 下 dp 画布 = 设计宽高） |
| 运行时 | `Engine/Entry/GameEntry.cpp` | 窗口默认 = 设计尺寸（smoke 夹具覆盖 1280×720）；相机中心/半高 = 设计/2；dp 参考高 = 设计高；`FrameFit` 统一五点宽高比（渲染/音频/smoke-light/smoke-fx 波与采样）；keep：交换链块全幅清黑 + `ClearRegion(矩形, clear)` + 矩形视口，场景/光/FX RT 尺寸 = 矩形；指针减矩形原点 + keep 才做矩形内判（expand/fill/无配置逐字旧义）；IME 原点偏移 |
| 冒烟 | `GameEntry.cpp` `--smoke-viewport` | 引擎侧项目无关夹具：设计 960×720 keep × 窗口 1280×720；f20/f40 隐菜单 UI → f30 按当帧相机播位（中心 512² 红块 + C+445 白竖条）→ f60 交换链捕获三闸：矩形外左右纯黑 / 中心红 / 设计右缘白（相机比行为探针）；RESULT 行进回归 |
| 回归/门禁 | `tools/editor-regression.sh` · `tools/gate.sh` | fixture_gate 增 `viewport-smoke` + grep_step（120 帧）；AREA_TABLE 含 game-smoke 的各域行同加（sim/renderer/ui/script/assets/audio/serial/entry/userdirs/ed-template/ed-scripts/tmpl-*） |
| 单测 | `tests/engine/AssetsTests.cpp` · `RendererTests.cpp` | ProjectFile viewport 族（缺省/三档/stretch 缺省/8 类非法/缺块）+ `TestViewportFit`（全幅/4:3 于 16:9/1600×1000@y=50/超宽/竖窗/奇数像素/极小窗/expand/fill/退化） |

## 2. 门禁读数（2026-12-01）

- 单测 **36,793** checks（下限绊线 36,300；本批 +28）。
- ctest 4/4；l0 **10/10**。
- `--smoke-viewport`（本机 Retina 2×）：`rect=320,0 1920x1440`（设计 960×720 keep × 窗口 1280×720）、`bars(max=0)` 纯黑、`center=(255,0,0)`、`edge=(255,255,255)`、`viewAspect=1.333` → **OK**；`--validate` 验证层干净（`DYLD_FALLBACK_LIBRARY_PATH=/usr/local/lib` 绕本机层解析坑）。
- 既有 lemon-game 四步无回归：game-smoke OK / scene-smoke OK / light-smoke OK / **fx-smoke `offIdentical=1`**（FX 关链帧仍与基线逐位同——渲染分支重构未动旧路径像素）。
- l1（full，含新步）：**PASS=51 / FAIL=1（52 步）**——唯一红 = `nsi-template`：本机 makensis 3.13 环境坑复现（最小 ASCII 脚本亦 `std::bad_alloc` 实测佐证，非本批代码面；2026-11-30 批⑬⑭ 两跑曾 51/51，改口仍待复核）；`viewport-smoke` 步 2.0s 绿。
- l2（ci-daily）：同 51/1（仅 nsi 环境红）· bench-survivor **85fps≥65** / bench-lights **139≥55** / bench-td-flow 多 0.033ms·单 0.041ms（≤2）· **金回放三档 mismatches=0**（sim-st 158s / sim-mt 88s / script 32s，零重录）。
- 最终树复确认：l1/l2 构建快照其后仅注释尾空格清理（行为面零差），最终树重建 + l0 **10/10** 复跑绿。

## 3. 过程教训

- **门禁开跑后不得再改代码**：首轮 l1 开跑后补了一处指针边界收紧（keep 才做矩形内判）——l1 构建的是开跑时快照，只能停跑重来。门禁 = 对某棵树的判定，树变了旧跑作废。
- **zsh 未加引号 `$mode` 不分词**（WIP 旧坑复现）：`for mode in "--smoke --frames 900"; do ... $mode ...` 会被当成单个参数 → 未知参数退出。逐条写或 `${=mode}`。
- FitViewport 的 `std::clamp` 需防 `swap < 8` 时 `lo > hi`（UB）——尺寸下限在小窗退化为「矩形 = 交换链」。
- 冒烟夹具的菜单态相机实测落 0,0（既有 smoke-light/fx 同款观察）——像素闸素材必须按当帧相机播位，不可用设计中心常量。

## 4. 待办（批②/③）

- 批② 编辑器：`EditorContext` viewport + GameView `Project (W×H)` + SceneView 参考高 + gameUi dp + 编辑器 `--smoke-viewport` 四项探针。
- 批③ 向导/模板默认块 + Manual/02/05/06/08 落地注 + 走查清单。
- 视觉走查项（用户窗口）：真机窗口默认尺寸 = 设计分辨率观感、黑边配色（纯黑）接受度。
