# M15 批② DevLog —— 冒烟重锚基建（收窄版，机器面收口）

- 日期：2026-11-30
- 状态：**机器面 ✅（已提交 `401d485` 代码 / `8410b03` 文档）**
- 批文件：[2026-11-30-b2-smoke-reanchor.md](../Plans/M15/2026-11-30-b2-smoke-reanchor.md)
- 依据：[M15.md](../Plans/M15/M15.md) ② · [ADR-030](../ADR/ADR-030-EditorUI-v3-Design-Baseline.md) D-① · [09 §8](../EngineDesign/09-Testing.md) · [批⓪ 方案](../Plans/M15/2026-11-29-b0-plan-and-schedule.md) §5 ②；用户 2026-11-30 拍板「收窄做工批②」（侦察后范围修订：只治 `--smoke-ui` rename / scrub 两段 + TestHooks 命中通道）

## 1. 结论先行

- **侦察修正原案**：钩子矩形基建（`testhooks::Find` / `rectCenter`）已在用，真实缺口 = ① miss 时 `rectCenter` 返回哨兵、调用处静默跳过（无点名）；② 位置帧与按下帧同帧（ImGui 输入队列节流下按键推迟，机制性 miss 诱因）；③ 无重试。
- **落地**：TestHooks 增 hovered 命中通道（`Stash` 第 4 参 + `Hovered()`）；Hierarchy 行 / 检查器 label 两登记点传 `ImGui::IsItemHovered()`；D（scrub）/ G（rename）两段改「位置帧 → hover 命中断言 → 按下」，miss 重试 1 帧，耗尽 = `LEMON_ERROR` 点名红字（rect 有无 / hovered 值分列）。断言值面与下游帧锚不变（首试路径与旧锚逐位一致；重试路径整体 +1 帧，仍在 E f62 / H f92 预算内）。
- **出口**：smoke-ui 连跑 **20/20 零飘忽** · quick **9/9** · l2 **47/48**（仅 nsi-template = makensis 环境红）+ bench 全过 + 金回放三档 mismatches=0 · 红字自证（ablation）通过 · `Engine/` 零 diff。

## 2. 落地面

| 面 | 改动 |
|---|---|
| `Editor/Tooling/TestHooks.h` | `Rects()` 值改 `HookRect{rect, hovered}`；`Stash` 增第 4 参 `hovered=false`；新增 `Hovered(key)`；头注同步 |
| `Editor/Panels/HierarchyPanel.cpp` | `hier.<tag>` 登记传 `IsItemHovered()`；行侧补 `Enabled()` 前置守卫（与 Stash「关闭零成本」注释对齐） |
| `Editor/Panels/InspectorPanel.cpp` | `组件.字段` label 登记传 `hover`（计算前移，避免二次求值） |
| `Editor/App/EditorAppSmoke.cpp` | 抽 `hoverOk` / `hitMiss` / `dumpUiDebug` lambda；D 段（f44–61）与 G 段（f75–91）重写：位置帧（f45 / f75）→ 命中-按下（f46/47、f76/77，重试 1 帧）→ 相对偏移链；`UiSmokeState` 增 `scrubPress` / `renamePress`；调试 dump f45/55/57 观察点并入段内（输出格式不变） |
| docs | 批文件新增；[M15.md](../Plans/M15/M15.md) ② 行 + Status；[09 §8](../EngineDesign/09-Testing.md) 落地补记；[登记稿](../Plans/M15/2026-11-29-b0-adjacent-ui-registry.md) R36/R37 状态；[user-windows.md](../Agents/user-windows.md) + AGENTS.md 待用户指针 |

## 3. 命中时序（机制）

- 驱动在 `SmokeUiFrame(N)` 注入（`ui_->BeginFrame` 前）→ 帧 N BuildUI 消费位置并登记 rect + hovered → **帧 N+1 驱动可读**（`ClearAll` 在 BuildUI 首，读到的总是上一帧登记）。
- 因此按下前提 = 一帧「只动位置」+ 下一帧 hover 断言通过；按下后逐帧重注位置直至抬起（防光标跳回真实处，L 段纪律同款）。
- 帧预算：scrub press ∈ {46, 47}（重试路径断言 57/59/61，E 段 f62 前）；rename press ∈ {76, 77}（重试路径止于 91，H 段 f92 前）。

## 4. 门禁实测

| 门禁 | 结果 |
|---|---|
| 构建 | `cmake --build --preset mac` 绿（Editor 6 TU + link） |
| 出口判据 | smoke-ui **连跑 20/20** `=> OK`、rc=0（最终二进制；load 4.3–6.8）。rename / scrub 在全部 60+ 次运行中未见注入型 miss |
| 基线对照 | HEAD 同机同期 **20/20**（排除回归；负载尖峰轮详见 §5） |
| gate l0 | quick **9/9**（35.0s；ctest 4/4 / guid-lint / basic-smoke / smoke-close ×2 / smoke-drag / smoke-ui / smoke-assets / hidpi） |
| gate l2 | 回归 full **47/48**（唯一红 = nsi-template makensis 环境，既有）；ctest **4/4**；bench-lights **190fps**（floor 55）；bench-td-flow **0.033 / 0.040ms**（≤2.0）；**金回放三档 mismatches=0**（sim-st 157s / sim-mt 88s / script 33s）；rc=1 仅环境红 |
| 红字自证 | ablation：`hoverOk` 恒 false → 两条点名红字（`Transform2D.rot` rect=有 hovered=1 / `hier.Gate` rect=有 hovered=1）+ `scrub=0.0deg/0/0 gsel=0 rename=0/0 => FAIL`；恢复后复跑绿 |
| 引擎面 | `Engine/` 零 diff；金回放不重录 |
| 单测 / 格式 | 单测持平（36,101）；clang-format 未另跑（改动沿既有风格） |

## 5. 观察与遗留

- 负载尖峰（load ≈9+）下曾一轮出现 **pill（L 段）成簇红 12/20**（同轮 rename / scrub 全绿；非本批目标段）。更早一轮出现 A–F 段连坐的「整段输入掉线」（keys 与 hover 同时失效约 f14–66），rename/scrub 随全局掉线失败 1 次——两者均属 [09 §8](../EngineDesign/09-Testing.md) 已登记类（并发负载注入抖动），门禁口径仍为 `retry_step` 两次取优；批③ 起新 miss 按点名红字分流（rect 无 = 未画/未滚到；rect 有 hovered=0 = 遮挡/未 hover）。
- `LEMON_SMOKE_UI_DEBUG=1` 慢帧下 pill 段曾成簇红（诊断模式噪声，不进门禁链）；f45/55/57 观察点已随段迁移，dump 格式不变。
- 下一批 = M15 批③（字体栈与行高换算），开工令待用户。