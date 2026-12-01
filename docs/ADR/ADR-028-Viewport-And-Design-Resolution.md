# ADR-028：项目视口与设计分辨率——project.lemon viewport 配置 + letterbox 适配

- 日期：2026-11-28（用户当日「按推荐」整批追认；规划设计 = [M13 批⓪](../Plans/M13/2026-11-28-b0-viewport-design.md)）
- 状态：**已采纳，已实施**（M13 批①–③ ✅ 机器面 2026-12-01；实施注记见文末）
- 影响：[06-Asset §1](../EngineDesign/06-Asset-Pipeline-Out-of-Box.md)（`project.lemon` schema）· [02-Rendering §3.5](../EngineDesign/02-Rendering-Vulkan.md)（相机/视口/letterbox）· [05-Editor](../EngineDesign/05-Editor.md)（GameView Aspect 与 SceneView 基准）· [08 路线图 §0/§2](../EngineDesign/08-Development-Roadmap.md)（M13 行）· Manual 03-editor（Aspect 下拉）
- 前置：[M13 批⓪ 规划设计](../Plans/M13/2026-11-28-b0-viewport-design.md)（现状盘点、方案草图、测试计划）

## 背景

1. **现状**：`project.lemon` 只有 `name/guid/engineVersion/entryScene/fxFont`（`Engine/Assets/ProjectFile.h:13-20`），没有视口/分辨率字段。
2. **写死面**：游戏壳窗口 1280×720（`Engine/Entry/GameEntry.cpp:606`）、相机半高 360（`Engine/Renderer/Camera2D.h:13` 默认值；编辑器 `Editor/Interaction/ViewportRenderer.cpp:590-593`）、UI dp 参考高 720（`GameEntry.cpp:772`、`Editor/App/EditorApp.cpp:274`）。
3. **后果**：实际可见世界尺寸完全由窗口像素尺寸 × 宽高比决定——窗口拉宽即多看到世界，没有设计分辨率/画布概念；编辑器 GameView 虽有 Aspect 下拉（Free/16:9/4:3/1:1，`Editor/Panels/ViewportPanels.cpp:1226-1273`），但与项目配置无关，进入运行时后观感不一致。
4. **用户诉求**（2026-11-28）：像其他引擎一样可配置「场景宽高」。语义选定 = **项目级设计分辨率**（Godot 项目设置 viewport 宽高一类），并默认 **letterbox** 适配。

## 决策（D1–D10，2026-11-28 追认）

### D1 配置语义 = 项目级设计分辨率

- `project.lemon` 声明一个项目级设计分辨率（宽 × 高）与适配模式；同一配置驱动窗口默认尺寸、相机参考视口、UI dp 参考高、letterbox 矩形、编辑器 GameView 与 SceneView 基准。
- 设计单位 = **世界单位 / UI dp 单位**（1:1 对应窗口逻辑点）；设计分辨率是坐标与视野参考，**不强制渲染像素**（见 D5）。
- 备选（不取）：每场景画布尺寸（GameMaker room 一类）——语义分层更多、与运行时窗口/UI 的关系需要另一套规则；本轮不做。

### D2 Schema 形态与默认/非法语义（冻结）

```json
"viewport": { "width": 1280, "height": 720, "stretch": "keep" }
```

- 位置：`project.lemon` 顶层可选对象；不升 `schemaVersion`（纯可选增量，未知键忽略的既有口径不变）。
- `width` / `height`：JSON 正整数，范围 **64–16384**。
- `stretch`：`"keep"`（默认）| `"expand"` | `"fill"`；缺省 = `keep`。
- **缺省整块 = 旧行为**（D4）。
- **非法语义**：块存在但宽/高缺失、非整数、非正、越界，或 `stretch` 未知 → **整块忽略 + 单次 WARN**，回落旧行为；不阻断打开项目（与 fxFont 坏值宽松口径一致）。

### D3 适配模式 = keep / expand / fill，keep 为默认

- `keep`：相机宽高比 = width/height；交换链内居中 letterbox 矩形；矩形外黑边；UI 画布 = 矩形。
- `expand`：相机半高 = height/2，宽高比 = 交换链宽高比（可见宽度随窗口变）；无黑边。**等价于现行为的「设计高固定」形态**。
- `fill`：相机宽高比 = width/height，画面拉伸铺满整窗；无黑边（非等比，文档注明）。
- 备选（不取）：只做 keep——后续要「扩展视野」需再改 schema；三档分支成本低。

### D4 缺字段老项目保持旧行为

- 无 `viewport` 字段 → `hasViewport=false`：窗口 1280×720、相机半高 360、宽高比随交换链、无黑边。
- 既有 `demo/*`、外部工程《妖潮渡劫》等零行为变化（不配置即旧路径）。
- 模板与 blank 新项目会显式写入默认块（D8），新项目从第一天走新语义。

### D5 运行时渲染 = 原生分辨率 + viewport 矩形裁剪（不做整帧离屏缩放）

- `keep`：`BeginPass` 全幅清黑 → 新增 `CommandList::ClearRegion(rect, 场景清屏色)` → `CommandList::SetViewportScissorRect(rect)` → 现有场景/光照/FX/UI 分支照旧；场景 RT / 光 RT / FX RT 尺寸 = 矩形尺寸（沿用停稳节流）。
- `expand`：逐字保留现有全幅路径。
- `fill`：视口 = 全交换链，相机用设计宽高比（拉伸）。
- 设计分辨率不锁渲染像素：窗口更大时以更高物理分辨率渲染同一设计视野（更清晰），不是固定分辨率再放大。
- 备选（不取）：整帧渲染到设计分辨率离屏 RT 再缩放上屏——多一次全屏 pass、改变现有像素采样与 FX 语义，且不是本需求的必要条件；登记为后续「整数缩放 / resolution scale」触发项。

### D6 运行时消费面

- **窗口**：默认尺寸 = 设计 width×height（SDL 逻辑点）；`resizable` 不变。
- **相机**：`center = {width/2, height/2}`，`halfHeight = height/2`；`keep`/`fill` 用设计宽高比，`expand` 用交换链宽高比。
- **UI**：`UiSubsystem::Render` 增可选视口矩形；`RmlUiBackend::BeginFrame` 增偏移视口参数（ortho 仍按画布尺寸）。`keep` 下画布 = 矩形像素、dp 参考高 = 设计高（dp 画布 = width×height dp）；`expand`/`fill` 画布 = 交换链。
- **指针/IME**：窗口点 → 交换链像素 → 减矩形原点；矩形外 `inside=false`。
- **音频监听器**：半宽按相机宽高比（`keep`/`fill` = 设计比；`expand` = 交换链比）。
- **黑边**：纯黑 (0,0,0)；矩形内清屏色不变。
- **冒烟/截屏**：捕获保持全交换链（黑边可见）；16:9 下矩形 = 全幅，既有 smoke 像素断言逐位不变。

### D7 编辑器消费面

- `EditorContext` 增 `ViewportSettings { hasViewport, width, height, stretch }`，`OpenProjectPipeline` 装载 `ProjectFile` 时写入；关闭项目回落默认（无配置态）。
- **GameView**：Aspect 下拉增 `Project (W×H)`；有配置默认选它，无配置默认 `Free`（旧行为）。`Project` = 设计宽高比；相机半高恒 = 设计高/2/zoom；其余 Aspect 项也沿用设计高（只改宽高比）。
- **Ui 预览 / Play**：`gameUi_` dp 参考高 = 设计高（无配置 = 720）。
- **SceneView**：`kRefHalfHeight` 常量改为项目驱动参考半高（设计高/2；无配置 = 360）；zoom=1 即 100% 设计尺度。
- 编辑器 GameRT 仍按面板内显示矩形尺寸建（现机制）；设计分辨率是参考而非强制渲染像素，与 D5 同语义。

### D8 向导与模板默认值

- blank 项目 `project.lemon` 写入 `viewport {1280,720,keep}`。
- 模板 `project.lemon` 增同款默认块；`ProjectWizard` 模板重写时把 `viewport` 从模板档带到新项目（与 entryScene 同列携带字段）。
- `demo/*` 既有工程本轮不动（继续旧行为，作为回归锚）。

### D9 本轮不做

- 项目设置 UI（File → 项目设置弹窗）——配置手改 `project.lemon`；写入器仅向导/模板。UI 单独立下一批。
- 每场景画布尺寸 / 世界边界 / 相机钳制配置。
- 整数缩放 / pixel-perfect 适配模式、resolution scale。
- 全屏/窗口模式、显示器选择、运行中改分辨率。
- C# `Screen.Width/Height` 等新 SDK 面。
- SceneView 设计画布参考框叠层、装饰性黑边。

### D10 验收门禁

| 层 | 门 |
|---|---|
| 单测 | ProjectFile viewport 解析：缺省/三档/stretch 缺省/非法回落；`FitViewport` 纯函数：16:9、超宽、超高、竖窗、奇数像素、极小窗、1280×720→2560×1440 全幅、expand/fill 全幅 + 相机比 |
| 运行时冒烟 | 新 `lemon-game --smoke-viewport`：设计 4:3 夹具左右黑边纯黑 + 中心渲场景（双闸）；相机视口宽 = 设计宽 |
| 编辑器冒烟 | 新 `--smoke-viewport`：GameView 画布比、GameCam 半高、gameUi dp 比、SceneView 参考半高四项探针；Aspect 默认选 Project |
| 回归 | 老项目（无配置）逐位不变；模板 16:9 矩形 = 全幅，既有 smoke/金回放零重录；新增两步后 full 48 → 50 |
| 门禁 | `tools/gate.sh` l0/l1/l2 按改动面跑；金回放三档 mismatches=0 |

## 形状（冻结；变更走修订注记）

### S1 `project.lemon`

- 顶层可选 `viewport` 对象；`width`/`height` 整数，`stretch` 字符串三选一。未知键忽略；非法整块回落（D2）。

### S2 `renderer::FitViewport`

- 纯函数（无平台依赖、可单测）：`FitViewport(swapW, swapH, designW, designH, mode) -> { x, y, w, h, cameraAspect }`。
- `keep`：`scale = min(swapW/designW, swapH/designH)`，矩形 `round(design*scale)` 居中；`cameraAspect = designW/designH`。
- `expand` / `fill`：矩形 = 全交换链；`cameraAspect` 依次 = swapW/swapH、designW/designH。
- 矩形尺寸下限 8px（与既有 RT 过小折叠口径一致）。

### S3 RHI / UI 接口

- `CommandList::ClearRegion(x,y,w,h,color)`（render pass 内 `vkCmdClearAttachments`）。
- `CommandList::SetViewportScissorRect(x,y,w,h)`（原点版，保留全幅 `SetViewportScissor`）。
- `RmlUiBackend::BeginFrame(cl, rtW, rtH, vpX, vpY, vpW, vpH)` 或等价重载；`UiSubsystem::Render` 透传可选矩形。

## 后果与风险

- **HiDPI**：设计单位 = 世界/UI 单位；窗口默认尺寸用逻辑点；swapchain 像素与矩形按物理像素算，dp 比吸收 Retina 倍数（与现有 720dp/2× 同源）。
- **非整数缩放**：`keep` 在任意窗口尺寸下用分数比例（矩形取整），像素风可能出现轻微采样差；整数缩放后续触发项。
- **外部消费者**：无 `viewport` 字段的工程零变化；本轮不需要扫外部工程。
- **默认窗口过大**：设计 4K 则开窗即 4K 逻辑点；按显示器钳制默认窗口留作后续体验项。
- **`fill` 误用**：保留档位，文档注明为拉伸；无自动警告。

## 实施注记

- 待批①–③ 落地后按批补：ProjectFile/FitViewport/运行时/编辑器/向导模板/文档 Manual 的落地注与门禁数字。
- **批①（2026-12-01）**：D1–D6 / S1–S3 落地（`ViewportFit` / `ProjectFile.viewport` / 运行时 letterbox / `--smoke-viewport` 运行时步）。
- **批②（2026-12-01）**：D7 编辑器面落地——`EditorContext::ProjectViewport()`（OpenProjectPipeline 装载）+ GameView `Project (W×H)` 项/画布比/半高 + SceneView 参考半高 + gameUi dp + 编辑器 `--smoke-viewport`（960×720 夹具五项探针）。**D7「无配置默认 `Free`（旧行为）」括注订正**：代码事实（`GameViewPanel::aspectIdx_ = 1`，M4.7 起默认 16:9）与本 ADR「老项目零变化」不变量 / 批② 出口「既有编辑器冒烟无漂移」冲突，开工 check-in（2026-12-01）拍板——**无配置保持 16:9 旧默认**，有配置默认 `Project (W×H)`；本批按此实施。
- **批③（2026-12-01）**：D8 落地——wizard blank 写默认 `viewport {1280,720,keep}`、模板复制携带（vs-survivor / tower-defense 两档 + 两生成器同源，`td-template regen` 逐字节）；`smoke-template` 增 `viewport(wiz/parse)` 双位锁 + `TestProjectWizard` blank/携带单测；D9 边界维持（无项目设置 UI）；Manual 02/03 与 02/05/06 落地注随批收口。
- 关联实施批：[批① 数据+运行时](../Plans/M13/M13.md) · [批② 编辑器](../Plans/M13/M13.md) · [批③ 向导/模板/文档/收口](../Plans/M13/M13.md)。
## 附录（2026-12-01 追记，原文不改——[ADR-031](./ADR-031-Editor-Menu-Architecture-And-Command-Table.md) D10 落位修订）

D9「项目设置 UI 单独立下一批」的菜单落位自此修订：原写法「File → 项目设置弹窗」→ **「项目 → 项目设置…」**（ADR-031 D1 新增「项目」顶层的直接后果）。菜单项已随 M15 批⑮ 建出并置灰；设置对话框本体仍依本 ADR D9 另立批，依赖 M13 批①（`project.lemon` 读写面 + `viewport` 字段）。
