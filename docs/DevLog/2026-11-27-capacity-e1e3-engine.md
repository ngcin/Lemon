# 2026-11-27 — 50k 容量引擎批 E1+E2+E3（事件掩码 / 分离预算 / 4 组件查询）

Status: **机器面 done（2026-11-27）**；E1/E3 达成，E2 仅早退修正 + scanBudget 实测
对 50k 收敛无效（如实登记）。批文件：
[`Plans/M9/2026-11-27-s4-capacity-e1e3.md`](../Plans/M9/2026-11-27-s4-capacity-e1e3.md)；
前置测量：[`2026-11-27-entity-capacity-50k-measure.md`](./2026-11-27-entity-capacity-50k-measure.md)。

## 1. 范围与实现

按用户 2026-11-27 拍板（先做 E1+E2+E3，不改 ADR），全部落地：

| 项 | 实现 | 关键文件 |
|---|---|---|
| **E1 事件订阅掩码** | C# `Events` 维护 `s_mask`（Subscribe/Unsubscribe/Reset 同步）；新 Entry 导出 `lemon_events_mask`（UCO，**非 vtable 槽**）；`ScriptHost::DispatchEvents` 每批取掩码，事件类型全部无订阅时跳过 C# 派发；旧 Entry 缺导出 = 全派发回退 | `Events.cs` / `Exports.cs` / `ScriptHost.{h,cpp}` |
| **E2 分离预算/早退** | `SeparationSystem::scanBudget`（0 = 不限）+ `maxNeighbors==0` 整系统真早退；`NativeSetSeparation`/`NativeApi`/`Physics.Separation` 尾加第 5 参（-1 = 保持，旧调用零迁移） | `Systems.{h,cpp}` / `ScriptHost.{h,cpp}` / `NativeApi.cs` / `Physics.cs` |
| **E3 4–8 组件查询** | `Query.With<4..8>`（C++ 批量层原已支持 8）；combat-test `MobDrive` 合并 `SpriteRenderer`（flip 单遍），`MobSpriteSystem` 退役；TestScript 新增 `QuadSystem` 探针 | `Scripting.cs` / `MobSystems.cs` / `TestScript.cs` / `tests/script/main.cpp` |

## 2. 实测（50k，1800 帧；本机）

| 场景 | 基线（S3） | E1+E2+E3 | 结论 |
|---|---|---|---|
| 50k 活跃收敛 1800 | 40.73ms / 25fps | **43.18ms / 23fps** | 总帧在噪声带（Separation 19.2→22.0 波动）；E1/E3 项内改善被 Separation 噪声淹没 |
| ↳ CSharpBatch | 5.455ms | **4.825ms** | E3 单遍生效（-0.6ms） |
| ↳ ScriptEventDispatch | 0.059ms | **0.003ms** | E1 生效（稳态事件本来不多，价值在启动窗） |
| ↳ Separation | 19.242ms | 21.995ms | **E2 未达成 <8ms**；scanBudget 8/32 两档反而 21.9/20.1ms |
| 50k 活跃启动 600 | 51.20ms / 20fps | **32.12ms / 31fps** | E1 削掉启动窗 8ms + E3/CSharp 改善；提升明显 |
| ↳ ScriptEventDispatch（启动） | 7.971ms | **0.002ms** | 72,874 个无订阅 `AnimFinished` 全部跳过 |
| 50k 静态铺开 1800（FREEZE） | 16.73ms / 60fps | **16.97ms / 59fps** | 噪声带；`Separation=0.000`（E2 真早退） |
| 正常 20 波 smoke | `=> OK` | `=> OK`（kills 9995 / hits 20199 逐位不变） | E1 掩码未打断 Hit/Death |

**E2 的失败教训（写进引擎文档）**：`scanBudget` 限制的是候选扫描，但分离力本身是
维持怪堆铺开的手段；预算收紧 → 力变弱 → 堆更紧 → 空间哈希单格候选更多 → 查询反而更贵。
50k 收敛场景要降 Separation，需要**粗 LOD / 密度场**（E4/E5），不是逐实体预算。

## 3. 门禁

- `cmake --build --preset mac`：全绿。
- engine-tests：**36,060** checks OK（`maxNeighbors=0` 早退断言 +2）。
- script-tests：**2,119** checks OK（+3，`QuadSystem` 4 组件写入 `Meta.layer==4` 断言）；
  5 个批量系统注册计数更新。
- 金回放三档：`m7b-p1-sim-st` / `m7b-p1-sim-mt` / `m8b1-script` 全部
  `replay=PASS mismatches=0`。
- 正常 20 波：`[combat] smoke … => OK` + `editor-smoke PASS`（rc=0）。
- **vtable 61 不变**（E1 走 Entry 导出，E2 只扩既有 `setSeparation` 参数）。

## 4. 结论与下一步

E1/E3 是净收益（启动窗 20→31fps，稳态 CSharp -0.6ms，事件派发归零）；**E2 的逐实体
预算路线被数据否决**。50k 活跃收敛仍 23fps，Separation ~20ms + scene ~10ms 是主因，
必须进入 E4（原生 AI LOD/Swarm，ADR 级）与 E5（渲染提取早剔/LOD）才能冲 60fps。
→ **设计批已出（2026-11-27）**：[ADR-025](../ADR/ADR-025-Entity-Capacity-LOD.md) +
[S5 设计批](../Plans/M9/2026-11-27-s5-capacity-e4e5-design.md)（D1–D7 待用户追认）。
