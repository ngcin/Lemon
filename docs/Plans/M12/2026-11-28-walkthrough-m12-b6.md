# M12 批⑥ 真人走查清单 —— 跨页并列页稳定序 + 图层页信息行

Status: 待执行（用户窗口）。批⑥ 机器面已收口（[批文件](./2026-11-28-b6-closeout.md) ·
[DevLog](../../DevLog/2026-11-28-m12-b6-closeout.md)）；本清单 = 批①–④
[追认 §6](../../DevLog/2026-11-28-m12-b1-b4-ratify.md) 的「加看一项」落地后复核 + 批⑥
小项② 的观感确认。批①–⑤ 的主走查窗口清单仍见根 AGENTS.md「待用户」段，两窗可合并。
记录回写：`docs/DevLog/YYYY-MM-DD-acceptance-m12-b6.md`。

## 0. 准备

- [ ] **0.1 机器面自检**：

      cmake --build --preset mac
      ./build/mac/Editor/lemon-editor --project "$(mktemp -d)" --smoke-ysort --frames 260 --validate --no-reopen

  期望结尾 `=> PASS`。批⑥ 门禁报告 = `build/ci-reports/2026-11-28.log`。
  记录口径：每项 `通过 / 不通过 / 观察`；不通过写「操作 → 期望 → 实际 → 截图」。

## A. 跨页并列页稳定序（批⑥ 小项①）

| # | 操作 | 期望 | 记录 |
|---|---|---|---|
| A1 | `LEMON_COMBAT_YSORT=1` 跑 combat-test（编辑器打开 `demo/combat-test` 进 Play），把玩家移到整群怪的最上方、与同排怪**同像素行重叠** | 玩家与重叠怪的先后**恒定不翻面**（追认 §6 加看项——批⑥ 落地前此场景可能随帧翻面，落地后应消失） | |
| A2 | `LEMON_SMOKE_YSORT_SHOT_DIR=/tmp/ysort-shot` 重跑 `--smoke-ysort`，翻看七张 PNG | 同 Y 密集场的跨页并列先后在所有帧一致（页内成段、段间先后恒定） | |
| A3 | （观察，不判缺陷）自建混合 order 场景：两页精灵同层、各有不同 order，含一对同 order 跨页重叠 | 这对并列的先后 = 页哈希序，可能与批⑤ 前的观感不同——规则如此（[ADR-026 D4 范围注](../../ADR/ADR-026-Sprite-Sort-Exact-Order.md)），先后恒定即通过 | |

## B. 图层页信息行（批⑥ 小项②）

| # | 操作 | 期望 | 记录 |
|---|---|---|---|
| B1 | 打开任意多图层场景（td-test 迁移档或任意建过层的项目），层级树选中一个层 | 检查器图层页：名称/位置/顺序/启用/tileset + 信息行「图层 i / N · order · 实体上/下」（批⑤b 既有，回归确认） | |
| B2 | 场景里给 ≥1 个精灵勾「按 Y 排序」（Inspector 精灵渲染器页） | 图层页信息行下**多一行**「N 个精灵按 Y 排序（order = 世界 Y）」，N = 场景内启用且勾选的精灵数；把其中一只取消启用 → N 立即 −1（未启用不计） | |
| B3 | 把场景里所有按 Y 排序精灵取消勾选/停用 | 该行**消失**（计数 0 不画；其余检查器逐像素不变） | |
| B4 | （可选）切 en 语言重看 B1–B3 | 「{0} sprites sort by Y (order = world Y)」文案正常、不越窗 | |

## C. 记录与收口

- [ ] 记录表回写：每项结论 + 失败项截图；无失败 = 零缺陷实报。
- [ ] 新建 `docs/DevLog/YYYY-MM-DD-acceptance-m12-b6.md`；D-⑥-1/2/3 随走查追认
      （[批文件 §5](./2026-11-28-b6-closeout.md)）。
- [ ] M12 真人观感窗口（批①–⑤ 清单）若已过，本清单并入同一次窗口即可。
