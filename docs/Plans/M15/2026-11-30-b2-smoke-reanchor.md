# M15 批② —— 冒烟重锚基建（收窄版）

Status: **✅ 机器面 2026-11-30（D-① 收窄版：T1–T4 全落；smoke-ui 连跑 20/20 零飘忽 + quick 9/9 + l2 47/48（仅 nsi 环境红）+ 红字自证通过；已提交 `401d485` / `8410b03`）**——依据 [M15.md](./M15.md) §1 ② · [ADR-030](../../ADR/ADR-030-EditorUI-v3-Design-Baseline.md) D-①（已追认 2026-11-29）· [09 §8](../../EngineDesign/09-Testing.md) · [批⓪ 方案](./2026-11-29-b0-plan-and-schedule.md) §5 ②。关键链位置：⓪ ✅ → ① ✅ → **② ✅** → ③。

**范围修订（对批⓪ 原案收窄）**：原案「像素坐标注入改钩子矩形 + 命中断言」按 2026-11-30 侦察收窄——钩子矩形基建（`testhooks::Find` / `rectCenter`）已存在且 rename / scrub 段已在用，真实缺口 = ① miss 时静默跳过（`rectCenter` 哨兵值 → 调用处 `if` 吞掉，无点名）；② 位置帧与按下帧同帧（ImGui 输入队列节流下按键推迟，偶发 miss 的机制性诱因）；③ 无重试。本批只补这三处，不改造其余已走钩子的注入点（资产 / 瓦片 / 动画 / Ysort / 胶囊段维持原样）。用户拍板：选「收窄做工批②」。

## 1. 目标与范围

**目标**：

- `TestHooks` 增「悬停命中」通道：`Stash` 第 4 参 `hovered`（默认 false）+ `Hovered(key)`；登记面仅注入会话（`Enabled()`）。
- `--smoke-ui` **D 段（label-scrub, f44–60）** 与 **G 段（Hierarchy 点击 + F2 重命名, f75–90）** 改「位置帧 → hover 命中断言 → 按下」，miss 重试 1 帧，耗尽 = `LEMON_ERROR` 点名控件（rect 有无 / hovered 值），段跳步不注入垃圾坐标。
- 断言值面不变（14°±3 / Undo 精确回退 / Gate→Gate2→Gate）；既有帧锚下游不动（E 段 f62、H 段 f92、L 段 f152–159、总裁决 f160）。首试路径与旧锚逐帧一致（P=46 / P=76 时断言帧同为 56/58/60、79/80/82/84/86/88/90）。

**不做**：其余注入点改造；断言值 / 布局 / 文案改动；新依赖；`Engine/` 改动。

## 2. T0 预检（2026-11-30 实读；HEAD `15c4f8f`，工作树干净）

| # | 事实 | 证据 |
|---|---|---|
| 1 | TestHooks = 矩形 map + `Enabled` 开关 + `Stash` / `Find` / `ClearAll`；**无 hover 通道** | `Editor/Tooling/TestHooks.h:14-47` |
| 2 | 登记开关仅注入会话开；`ClearAll` 在 BuildUI 帧首清 | `Editor/App/EditorAppChrome.cpp:628-633` |
| 3 | 时序：`SmokeUiFrame(N)` 在 `ui_->BeginFrame` / BuildUI 前；帧 N 注入 → 帧 N BuildUI 生效并登记 → **帧 N+1 驱动可读上帧 hover**；位置覆盖一次性 | `Editor/App/EditorApp.cpp:976-1000`；`Editor/App/ImGuiBackend.h:77-99` |
| 4 | 输入节流纪律（L 段成文）：位置帧与按键帧分开，逐帧重注位置（不注 = 跳回真实光标） | `Editor/App/EditorAppSmoke.cpp:873-877` |
| 5 | D 段现状：f44 选中 → **f46 取矩形与按下同帧** → f47–53 每帧 +4px×7=28px=14° → f54 抬起 → f56 值断言 / f58 Undo / f60 回退断言；miss = 哨兵值仍逐帧注入 | `Editor/App/EditorAppSmoke.cpp:1052-1073` |
| 6 | G 段现状：**f76 取矩形与按下同帧** → f77 抬起 → f79 选中断言 → f80 F2 / f82 文本 / f84 Enter / f86 命名断言 / f88 Undo / f90 回退断言 | `Editor/App/EditorAppSmoke.cpp:1103-1125` |
| 7 | 段跳步先例：L 段 `pillStep` 0 = 段不起步 + 几何 / 点击旗标判红 | `Editor/App/EditorAppSmoke.cpp:878-941` |
| 8 | 帧余量：D 段后 E 段 f62 起 → scrub 首试 press=46、重试 press=47（断言 57/59/61）；G 段后 H 段 f92 起 → rename press=76 / 重试 77（断言止于 91）；**f75 空闲可作 rename 位置帧，f45 空闲可作 scrub 位置帧** | `Editor/App/EditorAppSmoke.cpp:1074`（E f62）、`:1126`（H f92）、`:1329-1355`（f152–160 帧预算） |
| 9 | 抖动登记：smoke-ui = 注入抖动位，并发负载下 hier 行点击偶失；门禁 `retry_step` 两次取优 | `tools/editor-regression.sh:281-287` |
| 10 | 诊断 dump（`LEMON_SMOKE_UI_DEBUG`）含 f45 / f55 / f57 观察点——新分支会截胡，须并入段内 | `Editor/App/EditorAppSmoke.cpp:1169-1241` |
| 11 | 登记点：Hierarchy 行 `hier.<tag>`（`TreeNodeEx` 后）；检查器 label `组件.字段`（`TextUnformatted` 后，`hover` 已在下方算出） | `Editor/Panels/HierarchyPanel.cpp:495-500`；`Editor/Panels/InspectorPanel.cpp:569`、`:609-622` |
| 12 | 门禁：smoke-ui 在 quick 九步内；批收口必过 l2 | `tools/gate.sh`（批① T0 #11）；AGENTS.md |

**结论**：无阻塞未知项；改动面 = 4 文件（`TestHooks.h` + 2 登记点 + `EditorAppSmoke.cpp`），帧预算内可容纳 1 帧重试。

## 3. 设计决定

- **命中判据 = 上一帧登记时的 `ImGui::IsItemHovered()`**：注入位置在帧 N 由 BuildUI 消费 → 帧 N 登记 hover → 帧 N+1 驱动读取；hit = 矩形存在 ∧ hovered（位置帧确实落在目标控件上）。不在驱动侧重算几何（DPI / 窗口重叠 / 遮挡由 ImGui 自己判）。
- **位置帧与按下帧分离**（补 #4 纪律到 D/G 段）：按下前必须有一帧「只动位置」，hover 断言即其生效证明；按下后持续逐帧重注位置直到抬起（防光标跳回真实处）。
- **重试 1 帧**：D 段 press ∈ {46, 47}；G 段 press ∈ {76, 77}。耗尽即点名红字（`smoke-ui: 注入未命中 <key>（rect=有/无 hovered=0/1）`）+ 相关 Ok 旗标保持 false，段内不再注入（断言面照旧，失败可归因）。
- **断言按 press 相对偏移**（D：+1..+7 拖步 / +8 抬起 / +10 值 / +12 Undo / +14 回退；G：+2 抬起 / +3 选中 / +4 F2 / +6 文本 / +8 Enter / +10 命名 / +12 Undo / +14 回退）。首试路径与旧帧锚逐位一致，重试路径整体 +1 帧仍在预算内。
- **调试观察点随段迁移**：f45 / f55 / f57 的 dump 并入 D 段新分支（env 不变，输出格式不变）。

## 4. 任务分解

| 任务 | 文件 | 内容 |
|---|---|---|
| T1 | `Editor/Tooling/TestHooks.h` | `Rects()` 值改 `{rect, hovered}`；`Stash` 增第 4 参 `hovered=false`；新增 `Hovered(key)`；头注同步 |
| T2 | `Editor/Panels/HierarchyPanel.cpp` / `Editor/Panels/InspectorPanel.cpp` | 行登记传 `ImGui::IsItemHovered()`（行侧顺带补 `Enabled()` 前置守卫，与 Stash 注释「关闭零成本」对齐）；检查器 label 的 `hover` 计算前移到 `Stash` 前并传入 |
| T3 | `Editor/App/EditorAppSmoke.cpp` | 抽 `hoverOk` / `hitMiss` / dump lambda；D 段重写（f45 位置、f46/47 命中-按下-重试、相对偏移拖步与断言；dump 并入） |
| T4 | 同上 | G 段重写（f75 位置、f76/77 命中-按下-重试、相对偏移按键链）；诊断 dump 名单移除 45/55/57 |

**门禁节奏**：T1–T2 后 `cmake --build --preset mac` + `gate l0`；T3–T4 后 `editor-regression.sh --only smoke-ui` 单跑；收口 = **smoke-ui 连跑 20 次零飘忽** + quick 9/9 + l2（批收口，`ci-daily`）。

## 5. 验收

- smoke-ui rename / scrub 连跑 20 次全绿（退出码 0 + `=> OK`），`LEMON_ERROR` 点名红字零出现。
- quick 9/9；l2 47/48（nsi-template = makensis 环境红照旧）。
- 红字自证（ablation）：临时把 D 段注入点偏移 / `Hovered` 恒 false，确认红字点名 `Transform2D.rot` 且 `=> FAIL`；恢复后复跑绿。
- 首试路径帧行为与旧锚一致（gsel/rename/scrub 断言帧不变）。

## 6. 风险

- **20 连跑仍偶红**：按红字分流——`rect=无` = 面板未画/未滚动到（扩 retry 或加固夹具）；`rect=有 hovered=0` = 注入点被遮挡/窗口未 hover（扩 retry 无益，须查遮挡源）。帧预算上限 = 1 帧重试（rename 91→H 92 / scrub 61→E 62），超限须整体后移 H / E 段并同步裁决帧。
- **hover 语义边界**：`IsItemHovered()` 默认口径（窗口须 hovered）；若 dock / 模态遮挡造成系统性 false，会退化为「点名红字」而非假绿——符合本批「miss 必须可读」目标。

## 7. 实测记录（2026-11-30）

| 项 | 结果 |
|---|---|
| 出口判据 | smoke-ui 连跑 **20/20** `=> OK`、rc=0（最终二进制，load 4.3–6.8）；rename / scrub 全程未见注入型 miss |
| 基线对照 | HEAD 同机同期 **20/20**（排除回归） |
| gate l0 | quick **9/9**（35.0s） |
| gate l2 | 回归 full **47/48**（唯一红 = nsi-template makensis 环境，既有）/ ctest 4/4 / bench-lights 190fps / td-flow 0.033–0.040ms / 金回放三档 mismatches=0 / rc=1 仅环境红 |
| 红字自证 | `hoverOk` 恒 false → 点名 `Transform2D.rot` / `hier.Gate` + `=> FAIL`；恢复后复跑绿 |
| 负载观察 | 负载尖峰（load ≈9+）轮曾 pill（L 段）成簇红（非本批目标段）；早期一轮 A–F 连坐「整段输入掉线」（09 §8 登记类）。详见 [DevLog §5](../../DevLog/2026-11-30-m15-b2-smoke-reanchor.md) |
| 判定 | 目标段（rename / scrub）的 miss 从静默跳过改为可归因 + 自愈；残余抖动 = 全局输入管线在极端负载下的既有类，门禁口径 retry_step 不变 |