# 编辑器滚轮缩放 —— 时间域限速（惯性封顶）+ 三面板节流统一（用户实报修复）

- 日期：2026-11-23（用户实报："放大缩小还是太灵敏，鼠标滚轮稍微一动就放到最大或最小，操作手感有点差"）
- 方案：讨论后用户拍板 = 只限速不缓动（保持逐档即时跳变，Unity 手感）+ 三处统一（SceneView / AnimationPanel / AnimControllerPanel）
- 结论先行：**2026-10-14 的"整格量化 + 35 档档位表 + 每帧 ±2 格钳制"解决了量纲问题，但帧域钳制 ≠ 时间域限速——触控板/妙控鼠标惯性在 60fps 下持续产生 1~2 格/帧，等效最高 ~120 档/秒，35 档全量程 ~0.3s 打穿，"轻扫窜到头"残留根因即此。修复 = `WheelStepFilter` 节流器（有界队列 ±4 + 连发头部 3 档即时 + 最小间隔 70ms ≈ 封顶 14 档/秒）；同批把仍裸消费 `io.MouseWheel`（SDL 连续设备单帧振幅无界，一帧打到端点）的 AnimationPanel pickZoom / AnimControllerPanel canvasZoom 两处统一接入（10-14 遗留可选项③销账）。引擎内核零改动。**

## 1. 根因链

| 环节 | 事实 |
|---|---|
| SceneView 残留 | 每帧钳 ±2 格只截单帧洪峰；惯性是跨帧持续流（60fps × 1~2 格/帧 = 120 档/秒），35 档量程 0.3~0.6s 打穿——档位表改造后"稍动到头"依旧 |
| 动画两面板未设防 | `pickZoom_`（×(1+0.1·wheel)）与 `canvasZoom_`（×1.15^wheel）直接消费裸 `io.MouseWheel`：连续设备单帧 ±30 → 一帧 ×4 / ×66，直接钳在量程端点（10-14 DevLog 遗留可选项③） |
| 离散滚轮不受影响 | 真滚轮单击自然节奏 ≥70ms/格 < 限速窗，1:1 即时移档不变——节流只惩罚跨帧洪峰（惯性/高速连滚） |
| 参照 | Godot/Unity 每格即档；本改造在其上补时间域限速（两家 macOS 触控板惯性同样窜），业界无现成范式，为 Lemon 首创刀口 |

## 2. 实现（引擎内核零改动，纯编辑器层，diff ~120 行）

- **`Editor/Panels/WheelStepFilter.h`**（新增）：`Step(ticks, active, nowMs) → -1/0/+1`。语义：`!active` 即弃滞留队列（重进视口不幽灵移档）；新输入重置连发额度 3（头部跟手）+ 队列钳 ±4（防松手长尾）；连发耗尽后 1 档/70ms（≈14 档/秒，全量程 ≥2.3s）。一帧至多一档（限速档间人眼不可分，多档合并无增益）。
- **SceneView**（`ViewportPanels.cpp`）：输入仍 = `WheelTicks()` 每帧钳 ±2；实际移档数改取节流器输出；锚点补偿 / `ZoomLadderStep` / `halfHeight` 重导逐行未动。时钟 = `SDL_GetTicks()`。
- **AnimationPanel** 两处：选帧预览 `pickZoom_`（Ctrl+滚轮）改节流整格 ×1.15/格（原 0.1 线性近似乘裸 wheel）；胶片带 `stripEdge_` ±6px/格原语义。门控（悬停 ∧ Ctrl）不变，作为 `active` 传入。
- **AnimControllerPanel** 画布：`canvasZoom_` 整格 ×1.15/格（原 1.15^裸wheel），量程 0.25..2、光标锚定、`textFocus` 门控全不动。
- 状态字段随面板（`BuiltInPanels.h`：`wheelZoom_` / `pickWheel_` / `stripWheel_` / `canvasWheel_`）；三处手感统一。

## 3. 冒烟兼容性论证（零改动全绿）

- 全仓仅两步冒烟注入滚轮（grep `SetInputOverride` wheel 核实）：
  - **smoke-drag** f59-61 三帧各 1 格（18ms/帧）→ 连发额度 3 = 三帧三档，与改造前逐位一致：实跑 `zoom 1.00→1.40`（> 断言下限 ×1.25）、锚点 selΔ=0.0px、甩飞 slingΔ=(-13,0) 容差内、聚焦 focusΔ=0 => **OK**。
  - **smoke-anim** f131 注单格 → f132 连发即时生效 → f133 Δ>1e-4 断言：实跑 `ctrl(... ro=YES zoom=YES ...)` => **OK**（全段 141 帧零错）。
- 惯性对比：60fps ×1.3 格/帧持续 1s → 改后 ≈17 档（连发 3 + 限速 14），改前 ≈78 档即端点。

## 4. 验证

- 构建：`cmake --build --preset mac` 零警告（补 `<SDL3/SDL.h>` / `<cmath>` / `App/ImGuiBackend.h` include ×2 面板）。
- 受影响冒烟两步全绿（见 §3）；`Engine/` 零 diff，单测/ctest 面不受影响。
- 常量口径：`kBurstSteps=3`、`kStepIntervalMs=70`、`kPendingMax=4`（`WheelStepFilter.h` 内单源，手感调参刀口集中一处）。
- **真人手测待用户窗口**：触控板轻扫不再窜到端点、单击滚轮 1:1、动画两面板 Ctrl+滚轮平滑不跳端。

## 5. 遗留

- 10-14 DevLog 可选项①（1× 区撤微档改 ~25%/档 Godot 密度）与②（方案 C 连续模拟量缩放）仍搁置——本次根因（时间域限速）与二者正交，且用户拍板保留逐档跳变手感；若限速后仍觉"档距太碎"再启①。
