# M13 批⓪ —— 项目视口与设计分辨率：规划设计

Status: done ✅ 2026-11-28（文档面）—— 用户「按推荐」整批追认：[ADR-028](../../ADR/ADR-028-Viewport-And-Design-Resolution.md) D1–D10 落账 + [M13.md](./M13.md) 立项 + 02/05/06/08 修订注记 + [立项 DevLog](../../DevLog/2026-11-28-m13-kickoff.md)。批①–③ 待开工令；引擎代码零入库。三项方案 check-in：**项目级设计分辨率** / **缺字段保持旧行为** / **keep·expand·fill 三档**。

## 1. 目标与范围

**起因**：用户发现引擎没有「场景宽高」配置——`project.lemon` 无视口字段，游戏壳窗口 1280×720、相机半高 360、UI dp 参考高 720 均写死；实际可见世界尺寸完全由窗口像素尺寸 × 宽高比决定，没有设计分辨率/画布概念，也没有窗口比例不匹配时的统一适配。

**目标**

1. `project.lemon` 可声明项目设计分辨率（宽 × 高）与适配模式。
2. `lemon-game` 用同一配置驱动：窗口默认尺寸、相机参考视口、UI dp 参考高、letterbox 矩形、指针/IME 换算。
3. 编辑器 GameView 用同一配置：Aspect 增「Project (W×H)」、Play 相机参考高、Ui 预览 dp 参考高；SceneView 的 1:1 基准随项目高走。
4. 无配置的老项目行为逐位不变。

**范围**：`project.lemon` 解析、`Engine/Entry/GameEntry.cpp` 运行时装配与主循环、`Camera2D` 使用侧、`UiSubsystem`/`RmlUiBackend` 视口接口、`rhi::CommandList` 区域清屏、编辑器 `OpenProjectPipeline`/GameView/SceneView、项目向导与模板、相关文档。

**不做清单**

- 项目设置 UI（File → 项目设置弹窗）：本轮配置手改 `project.lemon`，UI 单独立下一批（用户已选）。
- 每场景画布尺寸 / 世界边界 / 相机钳制配置（项目级设计分辨率之外的另一语义，本轮不做）。
- 整数缩放 / pixel-perfect 适配模式、渲染分辨率缩放（resolution scale）。
- 全屏/窗口模式、显示器选择、运行中改分辨率。
- SceneView 设计画布参考框叠层。
- C# `Screen.Width/Height` 等新 SDK 面。
- 装饰性黑边（可配置底纹/颜色）。

**一页纸**

| | 现状 | 新设计 |
|---|---|---|
| 配置 | 无 | `project.lemon` 可选 `viewport{width,height,stretch}` |
| 游戏壳窗口 | 写死 1280×720 | 默认 = 设计分辨率（逻辑点） |
| 相机参考 | 半高写死 360 | 半高 = 设计高/2；宽高比按模式 |
| 窗口比例不匹配 | 扩展视野（宽度随窗口变） | `keep` 默认 letterbox；`expand` 现行为；`fill` 拉伸 |
| UI dp 参考高 | 写死 720 | = 设计高 |
| 编辑器 GameView | Free/16:9/4:3/1:1 | 增 `Project (W×H)`（有配置时默认） |
| 老项目（无配置） | — | 逐位保持旧行为 |

## 2. 现状盘点（2026-11-28 代码核实）

| # | 事实 | 佐证 | 含义 |
|---|---|---|---|
| 1 | `ProjectFile` 只有 name/guid/engineVersion/entryScene/fxFont，无视口字段 | `Engine/Assets/ProjectFile.h:13-20`；`.cpp:18-40` | 新增可选块，纯增量 |
| 2 | 游戏壳窗口写死 1280×720 | `Engine/Entry/GameEntry.cpp:606` | 改为按配置取默认尺寸 |
| 3 | 相机半高默认 360 | `Engine/Renderer/Camera2D.h:13` | 使用侧按设计高重设，不改默认值 |
| 4 | 游戏壳相机中心/半高按 640,360 起 | `GameEntry.cpp:1190` | 中心按设计分辨率居中 |
| 5 | 游戏壳 UI dp 参考高写死 720 | `GameEntry.cpp:772` | = 设计高 |
| 6 | 游戏壳多处以交换链宽高比算视口/音频/冒烟换算 | `GameEntry.cpp:1288,1360,1490,1591,1614` | keep/fill 下改用相机视口宽高比 |
| 7 | 编辑器 GameView 已有 Aspect 下拉 + letterbox 显示矩形，RT 按显示矩形建 | `Editor/Panels/ViewportPanels.cpp:1226-1273` | 增 `Project` 项即可复用显示侧 letterbox |
| 8 | 编辑器 GameView 每帧把相机半高重设为 360/zoom | `ViewportPanels.cpp:1265` | 改为设计高/2/zoom |
| 9 | 编辑器 SceneView 参考半高 360（常量） | `ViewportPanels.cpp:38,191,268,927,962-969` | 改为项目设计高/2（无配置 = 360） |
| 10 | 编辑器初始相机半高 360 | `Editor/Interaction/ViewportRenderer.cpp:590-593` | 开项目后按配置重设 |
| 11 | 编辑器 gameUi dp 参考高写死 720 | `Editor/App/EditorApp.cpp:274` | 开项目后按设计高重设 |
| 12 | 编辑器音频监听器按 gameRT 宽高比算半宽 | `EditorApp.cpp:837` | GameRT 已按 Aspect 建，天然一致 |
| 13 | RmlUi 后端 BeginFrame 自设全幅 viewport/scissor | `Engine/Renderer/RmlUiBackend.cpp:701-715` | letterbox 需带偏移的视口参数 |
| 14 | 运行时指针 = 窗口点 → 交换链像素；IME 同源换算 | `GameEntry.cpp:1610-1621` | keep 下需再减矩形原点 |
| 15 | 向导重写模板 `project.lemon` 只带 entryScene | `Editor/Assets/ProjectWizard.cpp:202-226` | 增带 viewport；blank 写入默认块（`247-252`） |
| 16 | 编辑器目前 ad hoc 解析 `project.lemon`（开项目最小校验/entryScene、LoadScene 寻址、fxFont 装载） | `Editor/App/EditorAppScripts.cpp:100-125,53,524` | 开项目处接入 `ViewportSettings` 存入 `EditorContext` |
| 17 | 当前无项目设置面板/写入器 | 全库仅 ProjectWizard 写 `project.lemon` | 本轮不新增写盘 UI |

## 3. 方案设计

### 3.1 数据模型（schema 冻结）

`project.lemon` 可选块（缺省整块 = 旧行为）：

```json
"viewport": { "width": 1280, "height": 720, "stretch": "keep" }
```

- `width` / `height`：正整数，范围 64–16384；单位 = 设计单位（世界单位 / UI dp 的单位，1:1 对应窗口逻辑点）。
- `stretch`：`"keep"`（默认）| `"expand"` | `"fill"`。
- **缺省语义（用户已定）**：无 `viewport` 字段 = 旧行为——窗口 1280×720、相机半高 360、宽高比随交换链、无黑边；`hasViewport=false`。
- **非法语义**：块存在但宽/高缺失、非正整数、越界，或 `stretch` 未知 → 整块忽略 + 单次 WARN，回落旧行为（与 fxFont 坏值宽松口径一致；不阻断开项目）。
- 不升 `schemaVersion`（纯可选增量；未知键忽略的既有口径不变）。
- `stretch` 语义：
  - `keep`：相机宽高比 = width/height；交换链内居中 letterbox 矩形；矩形外黑边；UI 画布 = 矩形。
  - `expand`：相机半高 = height/2，宽高比 = 交换链（可见宽度随窗口变）；无黑边。
  - `fill`：相机宽高比 = width/height，画面拉伸铺满整窗；无黑边。

### 3.2 运行时 `lemon-game`

- **窗口**：默认尺寸 = 设计 width×height（SDL 逻辑点）；`resizable` 不变。
- **相机**：`gameCam.center = {width/2, height/2}`，`halfHeight = height/2`；`keep`/`fill` 用设计宽高比，`expand` 用交换链宽高比。
- **letterbox 矩形**：新增纯函数 `renderer::FitViewport(swapW, swapH, designW, designH, mode) -> {x,y,w,h, cameraAspect}`。
  - `keep`：`scale = min(swapW/designW, swapH/designH)`，矩形取 `round(design*scale)` 并居中；画布与相机的宽高比取设计值（整数取整误差 ≤1px 级）。
  - `expand` / `fill`：矩形 = 全交换链。
- **渲染**：
  - `keep`：`BeginPass` 全幅清黑 → `ClearRegion(rect, 场景清屏色)` → `SetViewportScissorRect(rect)` 后按现有分支画场景/光照/FX/UI；场景 RT、光 RT、FX RT 尺寸 = 矩形尺寸（沿用现有停稳节流）。
  - `expand`：逐字保留现有路径（视口 = 全交换链）。
  - `fill`：视口 = 全交换链，但相机用设计宽高比 → 拉伸。
  - 新增 RHI 小件：`CommandList::ClearRegion(x,y,w,h,color)`（`vkCmdClearAttachments`，render pass 内）与 `SetViewportScissorRect(x,y,w,h)`（现 `SetViewportScissor` 的原点版）。
- **UI**：`UiSubsystem::Render` 增可选视口矩形；`RmlUiBackend::BeginFrame` 增偏移视口参数（ortho 仍按画布尺寸）。`keep` 下画布尺寸 = 矩形像素、dp 参考高 = 设计高（dp 画布 = width×height dp）；`expand`/`fill` 画布 = 交换链。
- **输入**：指针 = 窗口点 → 交换链像素 → 减矩形原点；矩形外 `inside=false`。IME 矩形变换同步带偏移。
- **音频监听器**：半宽按相机宽高比（`keep`/`fill` = 设计比；`expand` = 交换链比）。
- **冒烟/截屏**：`--screenshot`/`DebugRecordCapture` 保持全交换链（黑边可见）；既有 smoke 夹具在 16:9 下矩形 = 全幅，逐位不变。

### 3.3 编辑器

- `EditorContext` 增 `ViewportSettings { hasViewport, width, height, stretch }`，`OpenProjectPipeline` 装载 `ProjectFile` 时写入；关闭项目回落默认（无配置态）。
- **GameView**：Aspect 下拉项 = `Project (W×H)` + 既有 Free/16:9/4:3/1:1。
  - 有配置 → 默认选 `Project`；无配置 → 默认 `Free`（旧行为）。
  - `Project` = 设计宽高比；相机半高恒 = 设计高/2/zoom（其余比例项也沿用设计高，只改宽高比）。
  - Ui 预览/Play 的 `gameUi_` dp 参考高 = 设计高（无配置 = 720）。
- **SceneView**：`kRefHalfHeight` 常量改为项目驱动的参考半高（设计高/2；无配置 = 360）；zoom=1 即 100% 设计尺度。
- **Play**：相机跟随/音频监听器沿用 GameRT 尺寸与上述参考高，无额外分支。
- 编辑器 GameRT 仍按面板内显示矩形尺寸建（现机制），设计分辨率是坐标/视野参考而非强制渲染像素——与运行时「原生分辨率渲染 + 矩形裁剪」同语义。

### 3.4 向导与模板

- blank 项目 `project.lemon` 写入 `viewport {1280,720,keep}`（新项目从第一天可见该配置）。
- 模板 `project.lemon` 增同款默认块；`ProjectWizard` 模板重写时把 `viewport` 从模板档带到新项目（与 entryScene 同列携带字段）。
- `demo/*` 既有工程本轮不动（继续走旧行为，作为回归锚）。

## 4. 决策点

| 编号 | 决策 | 结论/推荐 | 状态 |
|---|---|---|---|
| D-⓪a | 「场景宽高」语义 = 项目级设计分辨率 | 采纳 | 用户已定 2026-11-28 |
| D-⓪b | 缺字段老项目默认 | 保持旧行为、无黑边 | 用户已定 2026-11-28 |
| D-⓪c | 适配模式范围 | keep/expand/fill 三档，keep 默认 | 用户已定 2026-11-28 |
| D-⓪d | 渲染实现 | 原生分辨率渲染 + viewport 矩形裁剪（不做整帧离屏缩放）；设计分辨率 = 世界/UI 单位参考，不强制渲染像素 | 已追认 2026-11-28 |
| D-⓪e | 黑边颜色 | 纯黑 (0,0,0)；矩形内清屏色不变 | 已追认 2026-11-28 |
| D-⓪f | 编辑器 Aspect 集成 | 增 `Project (W×H)`；有配置默认选它，无配置默认 Free；其余比例项沿用设计高 | 已追认 2026-11-28 |
| D-⓪g | SceneView 1:1 基准 | 跟随项目设计高（无配置 360） | 已追认 2026-11-28 |
| D-⓪h | 窗口默认尺寸 | = 设计分辨率逻辑点；仍可缩放；不引入全屏 | 已追认 2026-11-28 |
| D-⓪i | 指针/IME | 按矩形换算；矩形外 UI 不接收指针 | 已追认 2026-11-28 |
| D-⓪j | 配置 UI | 本轮不做，手改 `project.lemon`；写盘仅向导/模板 | 用户已定 2026-11-28 |
| D-⓪k | 里程碑归属 | 立 M13「项目视口与设计分辨率」（3 批）；登记 08 §0 | 已拍板 2026-11-28 |

## 5. 测试计划（轻量）

| 层 | 载体 | 断言要点 |
|---|---|---|
| 单测 | `AssetsTests`（ProjectFile） | 缺字段 → `hasViewport=false`；合法三档解析；stretch 缺省 = keep；宽/高 0、负数、字符串、越界 → 整块回落 + 非法不崩溃 |
| 单测 | `RendererTests`（`FitViewport`） | 16:9 设计 × 16:9/超宽/超高窗口的矩形与相机比；`1280×720`→`2560×1440` 全幅；`1600×1000`→`1600×900@y=50`；竖窗、奇数像素、极小窗（≥8px 下限）；expand/fill 全幅 + 对应相机比 |
| 运行时冒烟 | 新 `lemon-game --smoke-viewport` | 夹具设计 `960×720`（4:3）+ 窗口 1280×720：左右黑边像素 = 黑、中心 = 场景清屏色、相机视口宽 = 960 世界单位（种子实体近右缘可见/越界不可见）；RESULT 行进回归步 |
| 编辑器冒烟 | 新 `--smoke-viewport`（编辑器） | 夹具项目 viewport=960×720：GameView 画布宽高比、GameCam 半高 = 360、gameUi dp 比、SceneView 参考半高四项探针；Aspect 下拉默认选 Project |
| 回归 | 既有链 | 老项目（demo/* 无配置）逐位不变；模板 16:9 下矩形 = 全幅，既有 smoke/金回放零重录；新增两冒烟步后 full 48→50 |

防假 PASS：运行时断言必含「黑边确实黑 + 中心确实渲场景」双闸，禁止只断言没报错；编辑器断言钉具体探针值（半高/dp 比/画布比），不写「变了」。

## 6. 批次与验收（拟）

- **批① 数据 + 运行时**：ProjectFile viewport 解析/校验 + `FitViewport` 纯函数 + GameEntry 窗口/相机/letterbox/UI/输入/音频 + RHI `ClearRegion`/`SetViewportScissorRect` + RmlUi 后端偏移视口 + `--smoke-viewport` 运行时步。出口：单测/ctest/该冒烟 + 既有 game-smoke 逐位不变。
- **批② 编辑器**：EditorContext 配置 + GameView `Project` 项与参考高 + SceneView 参考高 + gameUi dp + 编辑器 `--smoke-viewport` 步。出口：回归 full 绿（新增步）、既有编辑器冒烟无漂移。
- **批③ 向导/模板/文档/收口**：向导携带与默认块 + 模板更新 + 02/05/06/08/Manual 注记 + 走查清单 + DevLog/收口。出口：门禁 l2 全量、金回放三档零重录。

（估计 3–5 个工作日；若批① 触及 RHI 的额外清屏路径超预算，拆 `ClearRegion` 为独立小步。）

## 7. 风险与开放问题

- **HiDPI 口径**：设计单位 = 世界/UI 单位，窗口默认尺寸用逻辑点；swapchain 像素与矩形按物理像素算，dp 比吸收倍数——与现有 720dp/Retina 2× 行为同源。
- **非整数缩放**：`keep` 在任意窗口尺寸下用分数比例（矩形取整），像素风可能出现轻微采样差；整数缩放/pixel-perfect 适配模式本轮不做，登记为后续触发项（用户实际使用后按需）。
- **外部消费者**：《妖潮渡劫》等无 `viewport` 字段 → 零行为变化；本轮不需要授权扫外部工程（模板新增配置只影响新建项目）。
- **GameView RT 尺寸**：仍随面板尺寸，设计分辨率不锁渲染像素；FX/AA 观感随面板大小变化属既有行为，不在本批改变。
- **超设计分辨率窗口**：默认窗口 = 设计尺寸，若设计 4K 则开窗即 4K 逻辑点（Retina 下更大像素）；是否按显示器钳制默认窗口留作后续体验项。
- **`fill` 误用**：保留档位但文档注明为拉伸（非等比）；无自动警告。

## 8. 本批落下的文件（2026-11-28）

- ADR：[ADR-028](../../ADR/ADR-028-Viewport-And-Design-Resolution.md)（D1–D10 / S1–S3 权威文本）
- 设计分册「待实施」修订注记：[02 §3.5](../../EngineDesign/02-Rendering-Vulkan.md)、[05](../../EngineDesign/05-Editor.md)、[06 §1](../../EngineDesign/06-Asset-Pipeline-Out-of-Box.md)、[08 §0/§2](../../EngineDesign/08-Development-Roadmap.md)
- 枢纽：[M13.md](./M13.md)
- 事件流水：[立项 DevLog](../../DevLog/2026-11-28-m13-kickoff.md)；每批机器面 DevLog + 收口走查清单待实施批补
- 待实施批补：Manual 03-editor（Aspect 下拉）、02/05/06「待实施」标记替换为落地注