# M7b 打包强化段收官（批⑨）——三门禁终测 + 金回放三档 + Manual 17 发行章 + 08 落账 + D6-2/D6-3 追认

- 日期：2026-11-27（用户开工令当日收段；机器面 + 文档面同日全落，真人走查 = 用户窗口）
- 关联：[批⑨ 批文件](../Plans/M7b/2026-11-27-b9-closeout.md) · [M7b.md](../Plans/M7b/M7b.md) · [ADR-022](../ADR/ADR-022-M7b-Packaging-Local-First-Steam-Deferred.md) · [08 §2 M7b 段](../EngineDesign/08-Development-Roadmap.md) · [批⑥ 追认 DevLog](./2026-11-27-m7b-b6-d61-ratify-close.md) · 先例 [M9 收官](./2026-11-13-m9-closeout.md)
- 性质：段收官批——门禁终测复跑 + 落账 + 手册 + 走查面，**零引擎面改动**（唯一代码面 = `tools/ci-daily.sh` 金档名顺手修，见 §3）。

## 1. 门禁终测（`tools/ci-daily.sh` 一把跑，报告 `build/ci-reports/2026-11-27.log`，HEAD `7d02eba`）

| 载体 | 实测 |
|---|---|
| 回归 full | **47/47 口径成立**——首跑 PASS=46 FAIL=1（final acceptance `hr=1` 单点）→ final 步隔离复跑全绿（`final-hotreload … => OK` / `editor-smoke PASS` rc=0，09 §9 flake 隔离归因；并行会话 capacity 测量在场属噪声谱系） |
| ctest / guid-lint | **4/4** / clean |
| engine-tests | **36,060**（floor 35,800；AGENTS 记录 36,058 → +2 = M11 S1+S2 合并提交未逐项登记面，非本段增量） |
| script-tests | **2,119**（+3 归属并行 q2/combat 线；工作树含其未提交 demo 面，`Engine/` 零 diff） |
| bench-survivor / lights / td-flow 双档 | **87**（≥65）/ **176**（软门 55）/ **0.068ms（多）/ 0.045ms（单）**（≤2ms，满员+moved 达标） |
| 金回放三档 | **mismatches=0**（script 档 ci-daily 链内绿；sim-st/mt 直验 PASS——档名修正后，见 §3） |
| vtable | **61**（`NativeApi.cs` `delegate*` 计数；M10 批⑤ D8 退役后口径，本段零新增） |
| build-manual | **17 页 rc=0**（新增 17-distribution；GROUPS `^1[0-3]-|^17-` 互斥不破，批⑮ #101 检查过） |

## 2. 段收官落账

- **08 落账**：§0 M7 行 + §2 M7b 段尾收官注——**判据"干净机安装即玩"勾销**（④⑤ 承接：NSIS 真安装器 + Parallels 快照回滚安装轮 ×2 一致）；**"depot 上传成功 / 云档冲突策略生效"转后续段注记**（⑦⑧ 维持挂起，重排条件 = P1 账号 ∧ 真实可玩游戏；steamcmd/depot vdf 配方留批⓪ 备查）。
- **Manual 发行章**：[17-distribution](../Manual/17-distribution.md)（本地单机口径：分发三形态 / NSIS 安装器 / 存档落位 `%APPDATA%`·`~/Library/Application Support` / 包完整性红字 / 卸载与存档保留 / SmartScreen·Gatekeeper 实感 / 编辑器打包入口）；Manual README 页清单 16→17 页。
- **D6-2/D6-3 随开工令追认**（批⑥ 拟定案零翻案）：D6-2 = ICD 兜底三级探测失败红字 + 保守 `1.1.0` **不阻塞出包**；D6-3 = 包复现**以内容级为准**（目录包/.app/NSIS 实测字节级全同；zip 容器 mtime 判不做归一）——口径落 [09 §9 尾注](../EngineDesign/09-Testing.md)，批⑥ 批文件 §0 两行转 ✅，07 §3.5.1 行同步。
- **真人走查清单**：[Plans/M7b/2026-11-27-walkthrough-m7b.md](../Plans/M7b/2026-11-27-walkthrough-m7b.md)（A NSIS 安装 / B 存档迁移 / C 卸载保留 / D SmartScreen 实感 / E zip 对照 / F mac .app 可选）——交付即收段出口，走查实报按支持期修复先例，不回滚段状态。

## 3. 顺手修（本批唯一代码面）

- **`tools/ci-daily.sh` 金回放档名换代漏改**：sim-st/mt 两行仍指 `m8b5-sim-*.rpl`，而金档 2026-11-22 已随 m7b-p1 五万场性能批换代为 `m7b-p1-sim-*.rpl`（[金档 README 换代登记](../../tests/replay-golden/README.md)有记录、脚本漏改）——首跑三档中 script 绿、sim 双档 `cannot open replay file` 红。本批修正档名（参数不动）→ 直验双档 `replay=PASS mismatches=0`。**非本段回归**，属工具链既有断裂本批暴露本批收。

## 4. 段账（收段后）

- **M7b 打包强化段 = 批⓪①②③④⑤⑥⑨ 全 ✅（段后支持 S2 批①② 亦 ✅）——机器面闭段**；段后敞口仅真人走查（M7b 清单 + M9/M8/M8.5/M10/M11 诸窗口）。
- ⑦⑧（Steam 底座/成就云档）挂起不动；P2（签名/公证）、W5/#M4（物理机窗口）维持账号/物理机窗口口径。
- 下一段待用户令：机器面当前无排队批（M9 S3 实体容量测量由并行会话执行中，待用户拍板引擎改动范围）。
