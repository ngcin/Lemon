# M15 批① 评审修订 DevLog —— 字面色 lint 加固（r4）

- 日期：2026-11-30
- 状态：**✅ 机器面**（已提交 `9ea2180` test(editor) + 本条 docs 提交）
- 评审对象：`5814c85` / `a9ddf51` / `5750b28` / `15c4f8f`（批① 三提交 + 收口文档）
- 批文件：[2026-11-29-b1-design-tokens.md](../Plans/M15/2026-11-29-b1-design-tokens.md)（r4）

## 1. 评审结论

代码面独立复核**无缺陷**：

- 令牌值：9 处匿名色收编 + 8 项尺寸字面量与原值逐一相等，现有 16 色零改动；
- 15 处面板映射的 hex 差与批文件 §5 一致（13 处 Δ≤1；`:349` 3/14/14、`:795` 23/9/30 为登记色差）；
- 原型审计隔离副本 rc=0，8 张 SVG 与仓库逐字节一致；
- 字号占位 16 / 13 = 当时现状。

缺陷集中在 T5b 这条新防线（`tests/editor_theme_literals.cmake`）——对原版做 22 个探针用例：真命中 3 / 漏检 16 / 误报 1 / 正确放行 2。逐条实测成立，全部修复。

## 2. 落地面

| 面 | 改动 |
|---|---|
| `tests/editor_theme_literals.cmake` | 扫描器函数化 `lemon_theme_literals_scan(<root> <out>)`；`file(STRINGS … ENCODING UTF-8)`；命中即报 `路径:行号`；实参续行并成逻辑行；剥行注释 / 单行块注释；规则扩到 `ImColor` / `IM_COL32` / `= {…}` / 三参 / 科学计数法 / cast，前三个通道任一数字即命中；豁免 = 主题定义面（完整相对路径）+ 全透明哨兵（四通道全零）+ `IM_COL32(255,255,255,255)`；`.mm` 入扫描范围；文末先自检再实扫 |
| `tests/fixtures/theme-literals/` | 自检夹具（非编译单元）：`Probe.cpp` 17 处应命中（含中文注释 / 空行 / 续行 / 同一行既有哨兵又有违规）、`Ok.cpp` 不得命中、`Tooling/Theme.h` 路径豁免、`Foo/Theme.cpp` 同名必命中、`AssetBrowserPanel.cpp` 逐行判、`ObjC.mm` 入范围 |
| `Editor/Tooling/Theme.h` | 新增 `kAssetRmlTint` / `kAssetRcssTint` / `kAssetAudioTint`（#9D88E6 / #D685C1 / #5CCDC4，等色）；订正两处过期注释 |
| `Editor/Panels/AssetBrowserPanel.cpp` | `TypeTint()` 三枚局部 static 字面量 → theme token（等色） |

## 3. 证据

| 项 | 结果 |
|---|---|
| lint 实扫（`ef2579d` + 本改动） | rc=0，耗时与原版持平（约 1s 级） |
| 实扫 A/B | 撤销整文件豁免、tint 尚未收编时：先咬住 `AssetBrowserPanel.cpp:101 / :102 / :103`（行号正确）；收编后复绿 |
| 自检 | 20 条期望「文件:行号」逐行相等（顺序无关） |
| 变异验证（7 组，各自应被自检咬住） | 去 `ENCODING UTF-8` ✓ · 恢复按文件名豁免 `Theme.*` ✓ · 恢复 `AssetBrowserPanel` 整文件豁免 ✓ · 透明豁免放宽（不查 alpha）✓ · 不拼实参续行 ✓ · `IM_COL32` 不入范围 ✓ · 不剥注释 ✓ |
| 原型审计（隔离副本） | rc=0：23 项色审计（22 ✓ + `textDim` 登记差异）+ 8 项间距 + 13 组对比度；8 张 SVG 逐字节一致 |
| gate l1（00:47:40–00:59:54，基线 `ef2579d`） | 构建 OK（24/25 步，link lemon-editor）· quick 9/9（ctest 4/4，7.2s）· 回归 full **48/48**（6m54s；`nsi-template` 本次也绿）· bench-survivor gate fps=71 · 金回放 sim-st 163s / sim-mt 87s / script 32s，mismatches=0；`GATE_EXIT=0` |

**门禁口径两条注记（如实）**：

- 选步：l1 改动面含批④a 会话未跟踪的 `tools/iconraster/*`（未入表 → full + 金回放三档）。本改动自身只需 quick + ed-all；金回放是超集。
- 并发：批③（字体栈）会话与本次门禁共用工作树。其编辑最早 00:51:19，晚于本门禁构建（00:47:40–00:48:15）——本提交的二进制 = HEAD + 本改动；回归末尾约 46 秒（≈ `smoke-tilemap` → `bench-survivor gate`）跑在它 00:54:26 重建的编辑器上（含其 WIP），其余各步跑在本提交的二进制上；其 `gate.sh l1` 自 00:58 起与本次金回放并发。与 lint / 资产面板最相关的 ctest、`smoke-assets`、`asset-chain-smoke` 均在本提交的二进制上跑。

## 4. 决策与偏差

- **提交内容 = 仅本会话 hunk**：`Theme.h` / `AssetBrowserPanel.cpp` 与批③改动同文件共存，索引用 `git hash-object` + `update-index` 写「HEAD + 本会话编辑」，工作树未动（批③ hunk 原样保留）。
- **lint 范围取舍**：裸 u32 / 十六进制色不入范围（现存 35 处均为游戏内容色：FX / 灯光 / 模板，语法上分不开）；多行块注释不入；首通道为表达式（如 `kAccent.x * 1.15f`）不命中。
- **`IM_COL32(255,255,255,255)` 按哨兵豁免**：`AddImage` 无着色的惯用写法（`FilePicker.cpp:1007`、`AssetBrowserPanel.cpp:1071`），不是主题色；其余数字 `IM_COL32` 一律判。
- **`.mm` 入范围**：Editor 树仅 `ScrollWheelTap.mm` 一份，顺手关掉扩展名缺口。
- **只报 `路径:行号`、不回显源码行**：CMake 4.5 会把超 80 列的 message 折行，路径放行首才不被拆。
- **未动共享指针文件**（WIP.md / AGENTS.md / M15.md）：三个会话并发在改；r4 与本条为权威记录，冷启动经批文件可达。`user-windows.md` 只在批①条目补了一句滑块亮度观察项。

## 5. 残留 / 后续

- 明确推迟（评审 P3）：`build-prototypes.mjs:255` SVG 内嵌文案（改即动 SVG 字节，随下次原型修订）；`FilePicker.cpp:37` 本地 `kRowH = 24`（批⑤ / ⑧ / ⑨ 消费 token 时合并）；两个 `style(editor)` 提交类型不追溯。
- 统一人工窗口两条观察项（非缺陷，已登记批文件 r4 / ADR-030 批① 注记）：滚动条滑块亮度（实现 `kBgMid` 压 `kBgDeep` ≈1.16:1；原型 `scrollThumb` 为 textDim 45% 透明度 ≈2.3:1 + 3% 白轨道、宽 4）——R3「实看太裸」的回退触发点；`:795` 成功绿的等色 `kMsgOk` 备选。

## 6. 关联

[批文件](../Plans/M15/2026-11-29-b1-design-tokens.md) · [ADR-030](../ADR/ADR-030-EditorUI-v3-Design-Baseline.md) · [lint](../../tests/editor_theme_literals.cmake) · [夹具](../../tests/fixtures/theme-literals/) · [批① DevLog](2026-11-29-m15-b1-design-tokens.md)
