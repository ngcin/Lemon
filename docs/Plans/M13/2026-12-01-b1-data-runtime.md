# M13 批① —— 数据 + 运行时（viewport 配置 / FitViewport / letterbox）

Status: **✅ 机器面 2026-12-01**（开工令 = 用户当日「开工」；单测 36,793 / l0 10/10 / l1–l2 51 绿 + 仅 nsi makensis 环境红 / 金回放三档零重录 / `--smoke-viewport --validate` 三闸绿；DevLog = [2026-12-01-m13-b1-data-runtime](../../DevLog/2026-12-01-m13-b1-data-runtime.md)）。范围与判据 = [M13.md §2 批①](./M13.md)；设计基准 = [ADR-028](../../ADR/ADR-028-Viewport-And-Design-Resolution.md) D1–D6 / S1–S3；本批只碰 `Engine/` + 回归接线，编辑器消费面归批②、向导/模板归批③。

## 1. 范围（批① 定界）

- `project.lemon` 可选 `viewport {width,height,stretch}` 解析/校验（缺省/非法整块回落旧行为）。
- `renderer::FitViewport` 纯函数（keep/expand/fill → 矩形 + 相机宽高比）。
- `lemon-game` 运行时消费：窗口默认尺寸、相机中心/半高、UI dp 参考高、宽高比（渲染/音频）、keep letterbox（黑边清屏 + 视口裁剪）、指针/IME 换算。
- RHI `ClearRegion` / `SetViewportScissorRect`；RmlUi 后端偏移视口。
- 新 `lemon-game --smoke-viewport` 夹具（黑边 + 中心 + 设计边缘三闸）并入回归。

**不做**（批②③ 或 ADR-028 D9）：编辑器 GameView/SceneView、向导/模板写入、项目设置 UI、整数缩放。

## 2. T0 现状核对（2026-12-01 复核，行号证据）

| # | 事实 | 佐证（复核后行号） | 处置 |
|---|---|---|---|
| 1 | `ProjectFile` 无视口字段，解析纯增量面 | `Engine/Assets/ProjectFile.h:13-20`、`.cpp:18-40` | T1 |
| 2 | 游戏壳窗口写死 1280×720 | `Engine/Entry/GameEntry.cpp:606` | T5 |
| 3 | `Camera2D.halfHeight` 默认 360 | `Engine/Renderer/Camera2D.h:13` | 不改默认值，使用侧重设 |
| 4 | 游戏壳相机中心 640,360 | `GameEntry.cpp:1190` | T5 |
| 5 | 游戏壳 UI dp 参考高 720 | `GameEntry.cpp:772` | T5 |
| 6 | 宽高比消费点（渲染/音频/冒烟） | `GameEntry.cpp:1288`（smoke-light）、`1358`（smoke-fx worldToPx）、`1490`（波 UV）、`1590-1592`（音频监听器）、`1688`（渲染 aspect） | T5：keep/fill 改用 `FitViewport.cameraAspect`；无配置时 = 交换链比（逐位不变） |
| 7 | RHI 仅全幅 `SetViewportScissor` | `Engine/Renderer/RHI.h:159`、`RHI.cpp:1848-1853` | T3 增原点版 + `ClearRegion` |
| 8 | RmlUi 后端帧首钉全幅视口 | `Engine/Renderer/RmlUiBackend.cpp:701-715`；scissor 629-645 | T4 偏移视口参数（默认 0 = 旧行为） |
| 9 | `UiSubsystem::Render(cl,rtW,rtH)`（画布 = 全幅） | `Engine/UI/UiSubsystem.cpp:1456-1474`；dp 比 1464-1470 | T4 增可选原点参数；`SetDpReferenceHeight` 调用点改设计高 |
| 10 | 指针/IME = 窗口点→交换链像素 | `GameEntry.cpp:1610-1621` | T5：再减矩形原点；IME 原点偏移 |
| 11 | 单测落点 | `tests/engine/AssetsTests.cpp:105`（TestProjectFile）、`RendererTests.cpp` | T7 |
| 12 | 回归/门禁接线 | `tools/editor-regression.sh:348-379`（game 族 fixture + grep_step）、`tools/gate.sh:115-135`（AREA_TABLE） | T6 |
| 13 | `ResetCameraFollow` 硬编码中心 640,360 | `Engine/Renderer/CameraFollow.cpp:84-86` | **不改**（编辑器/批② 消费面；运行时入口不调它） |

## 3. 文件级分解

| 任务 | 文件 | 内容 |
|---|---|---|
| T1 配置 | `Engine/Renderer/ViewportFit.h`（新）· `Engine/Assets/ProjectFile.h/.cpp` | `StretchMode`/`ViewportSettings` 定义（ViewportFit.h）；ProjectFile 增 `viewport` 字段 + 解析/校验（width/height 64–16384 正整数；stretch 缺省 keep、未知整块回落 + 单次 WARN） |
| T2 纯函数 | `Engine/Renderer/ViewportFit.cpp`（新）· `engine/CMakeLists.txt` | `FitViewport(swapW,swapH,designW,designH,mode)`：keep = `scale=min` 居中矩形（round，≥8px 钳位）+ `cameraAspect=designW/designH`；expand/fill = 全幅 + 各自比 |
| T3 RHI | `Engine/Renderer/RHI.h/.cpp` | `ClearRegion(x,y,w,h,color)`（`vkCmdClearAttachments`，pass 内）+ `SetViewportScissorRect(x,y,w,h)` |
| T4 UI | `Engine/Renderer/RmlUiBackend.h/.cpp` · `Engine/UI/UiSubsystem.h/.cpp` | `BeginFrame(cl,rtW,rtH,vpX=0,vpY=0)`；scissor 全幅/区域带偏移；`UiSubsystem::Render(cl,rtW,rtH,vpX=0,vpY=0)` 透传（编辑器旧调用零改） |
| T5 运行时 | `Engine/Entry/GameEntry.cpp` | 窗口默认 = 设计尺寸；相机中心/半高 = 设计/2；dp 参考高 = 设计高；aspect 五点收敛 `cameraAspect`；keep：交换链 pass 黑底 + `ClearRegion(rect, clear)` + `SetViewportScissorRect(rect)`，场景/光/FX RT 按矩形尺寸；指针/IME 减原点、矩形外 `inside=false` |
| T6 冒烟 | `GameEntry.cpp`（`--smoke-viewport`）· `tools/editor-regression.sh` · `tools/gate.sh` | 夹具 = 引擎侧设计 960×720 keep + 窗口强制 1280×720（项目无关，模板 fixture 复用）；f30 播种相对相机三块（中心红 / C+445 白竖条 / UI 隐藏）→ f60 交换链捕获断言：左右黑边纯黑、中心红、设计右缘白（aspect 回归探针）→ RESULT 行；回归新增步 + AREA_TABLE |
| T7 单测 | `tests/engine/AssetsTests.cpp` · `tests/engine/RendererTests.cpp` | ProjectFile：缺省/三档/stretch 缺省/非法族；FitViewport：1280×720→2560×1440 全幅 / 1600×1000→1600×900@y=50 / 4:3 于 16:9 窗 / 超宽 / 竖窗 / 奇数像素 / 极小窗 / expand·fill |
| T8 门禁落账 | `docs/DevLog/2026-12-01-m13-b1-data-runtime.md`（新）· WIP/AGENTS/M13.md | l0/l1（+l2 视时间）；既有 game-smoke 不回归；机器面数字落账；不提交 |

## 4. 验收判据映射（M13.md §4 批① 行）

| 判据 | 载体 |
|---|---|
| 配置可声明设计宽高与适配模式，非法值回落旧行为 | AssetsTests viewport 族 |
| keep 黑边 + 设计视野不变 | FitViewport 单测 + `--smoke-viewport` 黑边/中心/右缘三闸 |
| expand/fill 语义正确 | FitViewport 单测（相机比/矩形） |
| UI/指针/IME 与黑边矩形对齐 | 像素探针（UI 隐藏态场景像素）+ 代码面（canvas = 矩形、指针减原点） |
| 老项目零变化 | 既有 game-smoke/scene/light/fx 步 PASS（无配置 = 全幅旧路径逐位逻辑） |

## 5. 不变量与风险

- vtable 零新增；Vulkan 类型只在 `Engine/Renderer` .cpp（`ClearRegion` 实现在 RHI.cpp）。
- 无 `viewport` 工程：`FitViewport` 不参与 → rect = 全幅、aspect = 交换链比、指针/IME 原点 0——行为与现状逐字同。
- RmlUi scissor 偏移只影响 `keep` 帧（偏移 0 时与原全幅 clamp 等价）。
- 风险：`postFx.RenderFinal` / `RenderComposite` 依赖调用方 viewport——keep 分支先 `SetViewportScissorRect` 再调，序已核对（RHI.cpp / PostFx.cpp:217 / LightCompositor.cpp:138）。
- 黑边清屏 = 纯黑 `(0,0,0,1)`；矩形内 clear 色不变（ADR-028 D-⓪e）。
