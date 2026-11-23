# 编辑器 SceneView 滚轮缩放 v2 —— Defold 式连续目标 + 指数趋近（用户二轮实报返工）

- 日期：2026-11-23（用户实报："限速后滚动手感还是太差，Defold editor 的滚动就很舒适"——指名对照 `/Users/ngcin/GameProjects/defold` 本地检出，只对照行为不拷代码）
- 结论先行：**v1（同日早前条目 2026-11-23-editor-wheel-zoom-rate-limit.md）的"档位表 + 时间域限速"方向判错——手感差的根因是离散跳变本身，惯性无论怎么限速，逐档瞬移依旧机械。v2 = Defold editor `camera.clj` dolly 同构：滚轮原始连续增量乘性累加进目标 zoom（每滚轮单位 ×1.10），相机在 log 空间以 1-exp(-dt/τ)（τ=40ms，= Defold dolly-inertia）指数趋近，center 按锚定不变量 c = Wa − D/z 同步（锚点屏位任意时刻精确不动，强于 Defold 的 position/focus 笛卡尔插值——那条 mid-chase 有微漂），0.8%（log 相对差）内吸附清靶。无档位、无节流，任何滚动融为一段连续滑行。SceneView 档位表/节流整体退役；WheelStepFilter 节流器保留服务动画面板两处（v1 条目交付面）。**

## 1. Defold 机制提取（editor/src/clj/editor/camera.clj）

| 环节 | Defold 实现 | Lemon v2 对应 |
|---|---|---|
| 输入 | `:scroll` 事件 → `delta = dolly-delta-scale(0.0015) × delta-y`（原始连续振幅，不量化） | `io.MouseWheel` 连续浮点，单帧钳 ±4（极端洪峰防御，非节流） |
| 靶 | `set-dolly-target!`：对**目标相机**做乘性 dolly（ortho fov ×= 1+delta），经 `pan-at-pointer-position` 预平移保锚点 | `zoomTargetLog_ += wheel × ln(1.10)`，量程钳 [0.25,16]；锚点世界点 Wa 与不变量 D = (Wa−c)·z 建靶时刻定格 |
| 趋近 | 每帧 `factor = 1 − exp(−dt/0.04)`，position 与 focus-point 同 factor 插值 | log 空间同构：`ln z ← ln z + (ln z_t − ln z)·k`；`c = Wa − D/z` 精确锚定 |
| 吸附 | ortho 阈值 0.008（相对差），perspective 0.002 | 0.008（log 相对差），吸附后清靶 |
| 作废 | `cancel-dolly!/reset-dolly!`：鼠标按下、其他相机动画起 | 起拖（panning_ = true）、F 聚焦直落 |

## 2. 实现（引擎内核零改动）

- **ViewportPanels.cpp**：档位表 `kZoomLadder`/`NearestZoomIndex`/`ZoomLadderStep`/`kZoomTicksPerFrame` 删除；新常量组 `kZoomMin/kZoomMax = 0.25/16`（量程沿用 10-14 二轮手试口径）、`kZoomStepPerUnit = 1.10`、`kZoomChaseTau = 0.04`、`kZoomChaseSnap = 0.008`、`kZoomWheelClamp = 4.0`。滚轮段 = 建靶/重建靶 + 锚定不变量；趋近步每帧无条件走（滚轮停/光标离场都收敛到靶）。
- **BuiltInPanels.h** SceneViewPanel：`wheelZoom_`（节流器）换成 chase 态 `zoomChaseActive_ / zoomTargetLog_ / zoomAnchorWorld_ / zoomAnchorD_`；新增测试口 `ZoomTargetForTest()` / `FinishZoomChaseForTest()`（滑行一步收敛到靶）。
- **F 聚焦**：吸附最近档改 `clamp(zoom, 量程)` 直落；起拖/F 均作废滑行靶（Defold cancel 语义）。
- **EditorAppSmoke.cpp**：缩放断言 f63 → f68 + 断言前 `FinishZoomChaseForTest`——**断言终态而非中间态**（mid-chase 读 cam.zoom/屏锚随帧节奏漂移：改前三跑 zoom 1.30/1.32、selΔ 4~15px 误红实证；f68 留 ≥2 帧收敛余量且在 f70 极缩小诊断之前）；f70 直写相机前亦收敛清靶（残靶会反向拉扯相机：改前 slingΔ=(252,135) 实证）。

## 3. 验证

- 构建零警告。`--smoke-drag` ×4：3 绿（`zoom 1.00→1.33` 精确靶值 ×1.1³、`selΔ=0.0px` 锚点逐位不动、sling/focus 全过）+ 1 FAIL = **M7a §8 注入抖动家族，HEAD 同款实证**（同期 stash 对照：HEAD ×4 出现 `updates=24 scale 1.34 selΔ=18.1px` 同族退化 ×2，比 v2 样本更大；家族根因 = 真实物理输入窜入冒烟窗口与注入坐标打架，回归脚本 `retry_step` 口径覆盖，非本批缺陷）。
- `--smoke-anim` 全绿（`ctrl(... ro=YES zoom=YES ...)`——动画画布滚轮走 v1 节流面不受影响）。
- 中途插入 f56/f68 探针（已移除）定位退化归因：退化跑 `primaryNull=1`（resize 注入按压被真实输入干扰 → 释放点击清选 → 滚轮锚点回退鼠标 → selΔ 超差），与 HEAD 退化同链。

## 3.1 二轮标定修订（同日，用户复测实报"还是太灵敏，稍微一滚动就放到最大"）

- **根因 = 步距标定没对齐**：机制参数（τ=40ms/吸附 0.8%）v2 已与 Defold 一致，但每格步距取了 +10%/格 vs Defold 折算 +6.4%/格（`dolly-delta-scale 0.0015 × JavaFX 每格 40px = 视口 ×0.94`），叠加单帧钳 ±4 在 macOS 滚动加速下（单帧振幅可达 ±10-30）把轻扫放大成 ×2+/帧的窜动——两差相乘即"稍滚到头"。
- **修订**：`kZoomStepPerUnit 1.10 → 1.064`（Defold 同值）、`kZoomWheelClamp 4 → 3`（单帧最大 ×1.21）。量程 64× 全程 ≈ 66 格（原 43 格）。
- 冒烟断言阈值同步：3 注入格 = ×1.064³ ≈ 1.205，`zoomedIn` 阈值 1.25 → 1.15。复测 `--smoke-drag` ×3 全绿（`zoom 1.00→1.20` 精确靶值、selΔ=0.0px）。

## 3.2 三轮修订（同日，用户复测实报"稍微一滚动直接 1×→16×"）

- **根因升级 = 输入单位尺度不可控**：Defold 无钳却安全是因为它的标定天然小；SDL/macOS 侧同义手势的 `io.MouseWheel` 累计单位数因系统滚动速度/设备差 10 倍+，逐格标定（1.064/格）怎么调都兜不住持续 20~30 帧的洪峰——±3/帧的钳制只能截单帧，截不住总量。
- **修订 = 钳"靶的移动速率"而非输入振幅**：新增 `kZoomRateCap = 2.0`（log 单位/秒）——趋近步 log 步长 ≤ cap·dt；轻扫 0.3s 最多 ×e^0.6≈1.8、64× 全程 ≥2.3s（Defold 全程 ~66 格·~5s，本钳仍比它快但结构上不可能"稍滚到头"）；慢滚（≤12 格/秒）永不触顶，单击 1:1 不变。hitch 帧 dt 折 ≤50ms 防单帧大跳。逐格步距/τ/吸附标定保持 §3.1 Defold 同值。
- 复测 `--smoke-drag` ×3 全绿（`zoom 1.00→1.20` 精确、selΔ=0.0px、slingΔ=(-2,0) 更干净）+ smoke-anim 绿。

## 4. 遗留

- 动画面板两处（选帧预览/状态机画布）仍为 v1 节流整格缩放——若 v2 手测认可，下一刀把同构 chase 推广过去（10-14 条目遗留①②随档位表退役一并销账）。
- 手感参数单源 `ViewportPanels.cpp` 常量组：嫌慢/快调 `kZoomStepPerUnit`（格距），嫌肉/脆调 `kZoomChaseTau`（跟手度）。
- 真人手测待用户窗口（v2 二进制已就位，重启编辑器生效）。
