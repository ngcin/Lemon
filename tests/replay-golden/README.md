# 金回放金档（review 2026-11-02 F44 入库）

跨版本「零重录 / 零漂移」判据的机器锚点：此前金档只存于本机 `build/` 目录且
`--replay` 不进任何自动链（跨机器/清 build 后即失锚）；现随仓库版本管理，
ci-daily 末尾逐步回放比对。

## 档案

| 文件 | 代际 | 场景 | 复放命令（仓库根相对） |
|---|---|---|---|
| `m7b-p1-sim-st.rpl` | m7b-p1（2026-11-22，五万场性能批 Shooter 加字段 targetPolicy 重录——A/B 计数零漂移实证） | bench-sim 单线程逻辑基准 | `build/mac/Samples/bench-sim/lemon-bench-sim --n 10000 --frames 18000 --threads 1 --replay tests/replay-golden/m7b-p1-sim-st.rpl` |
| `m7b-p1-sim-mt.rpl` | m7b-p1（同上） | bench-sim 多线程并行确定性 | 同上去 `--threads 8`（原表笔误，双档独立验收见 09 §6.8） |
| `m8b1-script.rp` | m8b1（2026-10-11 续用原样） | bench-script 脚本域（CoreCLR） | `build/mac/Samples/bench-script/lemon-bench-script --n 5000 --frames 18000 --threads 1 --replay tests/replay-golden/m8b1-script.rp` |
| `m14-b2-tilemap.rpl` | m14-b2（2026-12-02 首录——地形层 + 阻挡层引擎数据面，[M14 批②](../../docs/Plans/M14/2026-12-01-b2-terrain-blocking-layers.md)） | bench-td-flow：64×64 带墙场 + 地形层 blocking 区 + 固定帧序门格置清，1000 FlowFollower | `build/mac/Samples/bench-td-flow/lemon-bench-td-flow --followers 1000 --frames 600 --threads 1 --replay tests/replay-golden/m14-b2-tilemap.rpl`（seed 20261109 = bench-td-flow 自带，非 20260919） |

判读：`replay=PASS mismatches=0`（exit 0）；格式 `LREPLAY1` 文本可 diff。

参数面单源 = `tools/replay-golden.sh`（`[sim-st|sim-mt|script|tilemap|sim]…`，不带 = 四档全跑）：
`ci-daily.sh` 末段与分级门禁 `tools/gate.sh l1`（改到确定性核心才带）都调它，每档带耗时。

> **待裁决（2026-11-28）**：本表写 sim-mt「同上去 `--threads 8`」，而脚本口径一直是
> 不带 `--threads`（默认线程数）且全绿。两者本轮均未改动，见
> [DevLog](../../docs/DevLog/2026-11-28-tiered-gate.md) §5。

## 换代（重录）规程

判定口径 = [09-Testing §6.8](../../docs/EngineDesign/09-Testing.md) 先例族：
**加字段可零重录（基准场零实例即证），加组件/改哈希序必重录**。重录步骤：

1. 用与上表完全相同的参数跑 `--record` 落新档（seed 20260919 不变）；
2. 新档即时 `--replay` 自证 PASS；
3. 文件名代际段升级（`m8bX-…`），本表与 09 §6.8 同步登记换代原因；
4. 旧档删除不并存（金档唯一权威，防止误用旧锚）。

## 注意

- 改系统注册序 / RNG 实现 / StateHash 字段集 = 破坏回放兼容（属重录口径，
  先跑一次 `--replay` 分辨「破坏性改动」与「真行为漂移」）。
- bench-sim / bench-script 参数（`--n/--frames/--seed`）与录制不一致时哈希流
  不可比——复放命令以本表为准，勿改单边。
