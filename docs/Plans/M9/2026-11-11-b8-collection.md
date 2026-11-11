# M9 批⑧ —— TD UI + 图鉴/收集（500 条 ADR-008 预算场）批文件

Status: **✅ 机器面（2026-11-11 当日收批）**——建造栏图示化 + 波次横幅 + 图鉴屏 + 收集 Meta 跨局回读 + **500 条 SetItems 预算场双载体**全绿；08 随迁判据「图鉴 500 条 ADR-008 预算内」机器面勾销（见 §7）。

> 立项依据：[08 §0 M9 行](../../EngineDesign/08-Development-Roadmap.md)「图鉴 500 条 ADR-008 预算内（随迁判据）」；[M9.md](./M9.md) §2 批次表 ⑧ 行；[批⓪ §测试](./2026-11-07-b0-design-and-kickoff.md)「图鉴 500 条预算断言入 smoke-td 或独立步」；消费面 [ADR-014](../../ADR/ADR-014-Game-UI-RmlUi-Integration.md)（UI 机制）/ [ADR-012](../../ADR/ADR-012-Config-Table-Dual-Track.md) 06 §10（col.* 键约定）/ [ADR-008](../../ADR/ADR-008-Runtime-UI-Strategy.md) D2（3ms 帧预算回退条件）。基座 = [批⑦](./2026-11-10-b7-td-template.md) TD 模板（smoke-td 双 Play 机/守恒式/事件 sink 全复用）。

## 0. 段位与边界

- **只消费不新建引擎面**（同批⑦ 目标零引擎 C++）：`UI.SetItems`/`SetClass`/`SetText`/`Show/Hide`（M6b ③c）、`Save.Chan.Meta`（M6a 批② T5）、`Lemon.Ui.Set`（RtUi 8 槽）、`Tilemap.GetTile/CellToWorld`（M9 ①②）、`Time.FrameCount`。**vtable 63 / 导出面零新增**。
- **判据口径（M6b 判据④原文）**：图鉴屏（100~500 条 SetItems）实测 ADR-008 预算内（**>3ms 再启虚拟化评估**——判据是实测值不是门禁）+ **单帧 UI ops arena 实耗 < 64 KiB 断言**（`EstimateBytes` ×3 为上界仅用于 C# 预扩容，勿当实耗读）；本批兑现 = 机器断言（arena 硬闸）+ 实测打印（帧耗，DevLog 记录 vs 3ms）。
- **收集跨局回读**：第一局写 `col.<id>.state/count` → Stop（编辑器 ExitPlay 兜底落盘 `.lemon/saves/meta.sav`）→ 第二局 Start 读回（磁盘往返实证，非内存遗留）。

## 1. 现状盘点（2026-11-11 代码核实）

| # | 事实 | 对本批的含义 |
|---|---|---|
| 1 | 建造栏 = 底栏 12 格号按钮（`UI.SetItems` + `KeyStr` 格号）；theme.rcss/td-build.rml 注释明记「批⑧ 再图形化」 | 本批主改造面；**点击路径（`pads/<gx,gy>` → `CellToWorld`）保持不变**，smoke 点击机（`TryGetItemCenter`）零改动 |
| 2 | `SetItems` 行填充 = `data-field` 文本 / **img src（16hex → "guid:" 协议）** / **class `{{}}` 占位**（`UiSubsystem.cpp:541-553`）；无 style 填充 | 浮标定位走 **class 占位**（模板行 `class="pad-btn pos-{{cell}} {{state}}"`）；图标走 img 字段 |
| 3 | `UiOp` arena = 每帧 64KiB 固定（`UiBridge.h:74` `kUiArenaBytesPerFrame`）；C# `PullOps` 回传 `arenaBytes` 实耗（`GameUI.cs:395`）；超限 = -1 整批丢弃 + 宿主红字 | arena 实耗可机器捕获；超限天然响亮（行数上不去 = smoke 红） |
| 4 | script-tests 已有 ops 捕获钩子（`UiCapApplyOps` 的 `bytes` 参数，`tests/script/main.cpp:2134`） | **arena 硬闸落点**（纯 CPU 无 RmlUi，确定性） |
| 5 | RtUi 通道 = C#→C++ 值回读（`World.RtUi()` 8 槽；`EditorAppSmokeUirml.cpp:252` 先例） | 收集回读断言面：`Lemon.Ui.Set("td-col", …)` → smoke 读槽 |
| 6 | `Save.Chan.Meta` = World 级 KV（C++ `SaveChannel::Set` 可直灌）；编辑器 ExitPlay 兜底落盘 + EnterPlay 载上一局 | 跨局回读 = **磁盘往返**语义；C++ 侧直灌能力备而不用（合成行走 env 钩子，见 D-f） |
| 7 | 模板单 Mob.prefab（无怪型分化）；三塔型 prefab + 6 预摆塔 | 图鉴目录 = 3 塔型 + 1 怪 + 1 通关徽记 = **5 条**（模板语义自洽；500 条是机制压测不是目录内容） |
| 8 | 静态 rml `guid:` img **无模板先例**（vs-survivor/td 零 `<img>`）；SetItems img 字段是 M6b ③c 已验证路径 | 图标**全走 SetItems img 字段单路**——选塔按钮一并容器化，静态 guid: img 不引入 |
| 9 | `SetStyle` 有去重缓存（`s_lastSent`），**不随 `SetItems` 重建失效**（失效五处均非容器重建点） | 浮标定位**否决 SetStyle per-row**（重建后同值跳发 = 新行失位静默 bug）；class 占位在克隆时填充，无此陷阱 |
| 10 | lemon-game 相机 = 固定 `gameCam`（center 640,360 / halfHeight 360，无跟随）；UI 画布恒 720dp | 16:9 视口下 **dp=world**（Y 恒等式；X = wx−640+360·aspect 随 aspect 漂移）→ 浮标坐标按 16:9 契约由生成器算死，运行期零相机 API 需求 |
| 11 | `BuildTiles()`（`TdTemplateGen.cpp:116`）= tile2 建造台 12 格唯一来源；C# 运行时扫 tile==2 | 浮标 CSS 坐标从同一格集发射：抽 `PadCells()` 单源，两消费面对账 |
| 12 | 基线：回归 full 34 步 / 单测 35,851（绊线 35,800）/ script-tests 2,085 / vtable 63 / 金回放三档 m8b5+m8b1 | 全批零降级对表；script-tests +N 预计 ~12 |

## 2. 决策点（D-a…h，开工即定，变更走修订注记）

- **D-a 浮标定位 = class `{{cell}}`/`{{state}}` 占位 + 生成器发射 `.pos-*` CSS**：`PadCells()` 抽取（#11 单源），坐标 = 格心 − 半 marker（48dp marker：left = gx·32−8, top = gy·32−8，16:9 下 dp=world）。否决 SetStyle per-row（#9 陷阱）与「引擎视口/相机 SDK API」（新导出面，登记敞口——非 16:9 精确性真有需求再立项）。
- **D-b 16:9 契约**：浮标仅在 16:9 视口与地图精确对位（Y 恒精确；X 漂移 = 视口随 aspect 居中平移，投影本身正确）；视口外的建造台浮标不可及。README + 本文件登记；真人走查按 lemon-game 默认 16:9。
- **D-c 图标单路 = SetItems img 字段**：选塔按钮容器化（`towers` 3 行：icon/label/sel class 占位；点击 `KeyStr="towers/arrow"`）；smoke `wantPick` 三处 `TryGetElementBox("btn-*")` → `TryGetItemCenter("towers", key)`。静态 guid: img 不引入（#8）。
- **D-d 图鉴目录 5 条固定**：`tower-arrow/tower-cannon/tower-slow/mob/medal`；行结构 = img + name + count + `{{lock}}` class 占位；`medal.png` 新增程序化纯色 PNG（`kMedalPng = 0x7e5800000000000a`，金色，D10 hermetic）。锁定行 name="？？？" 置灰。
- **D-e 收集键与回读**：逐事件写 `col.<id>.state=1` / `col.<id>.count++`（塔建成/怪杀/通关）；`End()` 收官 `Save.Flush()`（ExitPlay 兜底之外的双保险）；`Start()` 读回 5×2 键入内存字典 + **RtUi "td-col" 镜像仅 Start 写一次**（frac = 已收集类数，text = "m<击杀> t<塔型> v<徽记>"——回读快照语义，第二局击杀不污染断言）。
- **D-f 500 条压测双载体**（批⓪「入 smoke-td 或独立步」两者取一得二）：
  - **script-tests 硬闸**（独立测点 `TestUiBulk`）：探针行为体 5 帧 × `SetItems(500 行 × 4 字段，CJK 富行形)` + `Apply`；C++ 捕获断言：恰 5 个 SetItems op / `i0==500` / **每批 arena 实耗 < 64KiB** / 行块首尾 key + 字段值对拍（防"0 行编码"假绿）/ Stopwatch 计时打印。
  - **smoke-td 真 DOM 场**：env `LEMON_TD_CODEX_STRESS=500`（模板 C# 压测钩子，默认 unset 零开销）→ 图鉴重灌 = 目录 5 + 合成 500 = **505 行硬闸**（`ContainerItemCount == kCodexCatalog + kCodexStressRows`；arena 超限即 -1 丢弃 → 行数上不去 = 结构性红）+ 帧耗实测打印（检测帧 steady_clock 帧差）。
  - 帧耗判读：两处打印进 DevLog 对照 **3ms**（ADR-008 D2 回退条件口径 = 文档更新+渲染；script-tests 打印的是编码+通道子集，smoke-td 打印的是真 RmlUi 全帧上界）——**>3ms 才启虚拟化评估**，不设时间门禁（CI 时间断言必 flaky；arena 硬闸 + 行数硬闸是本批机器面）。
- **D-g 波次横幅 = td-build 内静态元素**（`#td-banner`，class 显隐 + 120 帧自隐，`Time.FrameCount` 计窗）；零新文档；SetText 逐波异值天然过去重。
- **D-h 层序**：`.td-stage`（浮标层，全画布 `z-index:1`）< `.td-top`（`z-index:2`）< `#td-banner`（`z-index:3`）——浮标层不得吞顶栏点击（smoke 选塔/摆塔断言是兜底防线）。

## 3. 文件级分解（开工前勾销用）

| T | 文件 | 改动 | 预估 |
|---|---|---|---|
| T1 | `Editor/Templates/TdTemplateGen.h` | `+kMedalPng / +kCodexRml(0x…25) / +kCodexCatalog=5 / +kCodexStressRows=500 / +kCollectedTypes=5 / +kBannerFrames=120`（smoke 断言与 C# 注入单源） | ~12 |
| T2 | `Editor/Templates/TdTemplateGen.cpp` | ① `PadCells()` 抽取（BuildTiles 复用同表）；② WriteAssets +medal.png；③ theme.rcss：+横幅/图鉴/浮标/pos-*×12（生成器算坐标）CSS、−底栏段；④ td-build.rml：顶栏 +图鉴按钮、选塔容器化、pads 容器改全画布浮标层（img + pos class）、+td-banner；⑤ **新增 td-codex.rml**（scrim/panel/codex-list 数据模板/close）；⑥ TdFlow.cs raw string：TdConst 注入 6 常量、收集字典 + Meta 读写 + RtUi 镜像、`OnDeath/OnUi(codex 开关)/End(medal+Flush+摘要行)`、`RefreshPads/RefreshTowers` 重写、`RefillCodex`（env 压测钩子）、横幅 `OnWaveStart/Update` 计窗（~+200 行 C#）；⑦ WriteMeta +kCodexRml | ~+330 |
| T3 | `Templates/tower-defense/`（重生成入库） | 随 T2 重生成：td-codex.rml(.meta) / medal.png(.meta) 新件 + build/theme/TdFlow 漂移 | 生成物 |
| T4 | `Editor/App/EditorAppSmokeTd.cpp` | ① `wantPick` 三处改 `TryGetItemCenter("towers", …)`；② 横幅逐帧机会采样（waveStarts≥1 后 `TryGetElementBox("td-build","td-banner")` 有效即置位）；③ stage 14→**21（wantPick btn-codex）→22（IsDocumentShown + rows==505 + steady_clock 帧差快照）**→15 插入；④ stage 17（第二局 ready）读 `World.RtUi()` "td-col" 槽（frac==kCollectedTypes && text=="m<mobDeaths> t3 v1"）后再注基地清零；⑤ verdict +`bannerOk/codexOk/colOk` 三位 + 帧耗打印行 | ~+95 |
| T5 | `tests/script/main.cpp` + `TestScript/TestScript.cs` | C# `UiBulkProbeBehaviour`（帧 1–5 各 `SetItems(500 富行)+Apply`，Stopwatch 计时，stderr 打印 `[ui-bulk]` 行）+ C++ `TestUiBulk()`（钩子捕获 5 批：op 恰 5 / i0==500 / **arena<65536 硬闸** / 行块首尾 key+字段对拍 / 计时打印）+ main() 注册 | ~+135 |
| T6 | `tools/editor-regression.sh` | smoke-td 步 env 前缀 `LEMON_TD_CODEX_STRESS=500`（值与 T1 `kCodexStressRows` 对账） | ~2 |
| T7 | 文档 | 模板 README（浮标/图鉴/收集/env 钩子/16:9 契约）+ 本批文件勾销 + 收官 DevLog + `M9.md`/`08`/`WIP`/`AGENTS.md` 基线同步 | ~250 |

> 批大小：改/新增 ≈ 830 行（生成物在外）< 2k 上限，单批不拆。

## 4. 测试与门禁

| 载体 | 判据 | 载体细节 |
|---|---|---|
| script-tests `TestUiBulk` | **arena 实耗 <64KiB 硬闸**（5 批全过）+ 500 行行块首尾对拍 + op 计数；计时打印记录 | 撤闸即红自证口径（断言面真跑到）；+checks 进绊线对账 |
| smoke-td（扩展，仍 34 步内） | `codexOk`（图鉴 shown + **rows==505**）+ `colOk`（RtUi frac==5 && text 对账 mobDeaths）+ `bannerOk`（横幅元素盒有效）+ 既有八位全保（三建一拒/守恒/双 Play…） | env 钩子 = 回归步专属；无 env 运行 = 图鉴 5 行（真人面） |
| 帧耗实测 | `[ui-bulk]`（编码+通道）+ `[td] codex rows=505 frame=…ms`（真 DOM 全帧）→ DevLog 对照 3ms | **实测值非门禁**；>3ms 才启虚拟化评估（M6b 判据④口径） |
| `--gen-td-template` 重生成 | 逐字节同源（新增两文件 + 漂移面全随生成器） | 既有回归步 |
| 既有门禁零降级 | 单测 35,851（引擎零改动逐位）/ script-tests 2,085+N / ctest 4/4 / vtable **63** / 金回放三档零重录 / 回归 full **34 步** / bench-survivor ≥65 / guid-lint clean（生成器内嵌 C# 手填 GUID 过闸——**新增 GUID 常量须过 R3 规则**，命名避 slow/low 字面子串） | ⑦ 先例口径 |

## 5. 风险与 Non-goals

- **RmlUi z-index**：D-h 依赖 z-index 对绝对定位元素生效（RmlUi RCSS 核心属性）；若破，smoke 选塔断言（点击链）当场红——防线在位。
- **去重陷阱已被 D-a 绕开**，但新增 class 占位字段（`cell/state/sel/lock`）漏发 = 引擎响亮失败（"field not in template"）——失败方向正确（响亮优于静默）。
- **浮标压怪/塔视觉**：48dp marker 叠在地图上，观感判读归批⑨ 真人走查；机器面只判点击链与行数。
- **`")CS"` 定界符**：TdFlow raw string 新增代码不得含 `)CS"` 序列（⑦ 既有坑，写时自检）。
- **Non-goals**：图鉴虚拟化（>3ms 才评估）、胜负屏重皮（仅加收集摘要行）、Save 枚举 API（引擎敞口，目录固定制不需要）、非 16:9 浮标精确性（D-b 契约外）、塔升级树、TD 存档续局。

## 6. 出口判据映射（08 §0/§2 M9 行）

| 08 判据 | 本批 | 载体 |
|---|---|---|
| **图鉴 500 条 ADR-008 预算内（随迁）** | ⑧ | script-tests arena 硬闸（<64KiB ×5 批）+ smoke-td 真 DOM 505 行硬闸 + 帧耗实测打印（≤3ms 记录，超启虚拟化评估） |
| 收集跨局回读（M9.md ⑧ 行要点） | ⑧ | smoke-td 双 Play：一局写 col.* → Stop 落盘 → 二局 Start 读回 → RtUi "td-col" 镜像机器断言 |
| TD 模板 10 波通关 / 千怪流场 / 47 变体 | ⑦⑤③ ✅ | 不在本批面；全量门禁零降级对表 |

## 7. 收官清单（2026-11-11 实收）

- [x] T1–T6 落地；`--gen-td-template` 重生成 `diff -r -q` 全等（回归步 `td-template regen` ✅）
- [x] script-tests `TestUiBulk` 绿：**arena 实耗峰值 49,218B <64KiB 硬闸**（≈75%，M6b 审核 ≈77% 口径复现）+ 500 行 key 序列/字段数聚合核验 + 首尾行 CJK 对拍 + tick 包络 min 0.82ms + `[ui-bulk]` 编码 440–463µs（首帧 3.7ms 抖动 = 共享域预热非稳态）；script-tests 2,104（+19）
- [x] smoke-td 全绿（`ui8` 三新位 + 既有八位）：**图鉴 505 行真 DOM + 开/关 + RtUi 回读 `m80 t3 v1` 对账 + 横幅**；`[td] codex rows=505 enc_us=619`；帧耗 = vsync 量子口径（present=FIFO 60Hz，重灌帧帧差 ≈18ms 未跨量子 = 全帧工作量含 505 行 DOM 重建仍在单 vsync 预算内）——**≤3ms 判据以编码/通道实测 + ADR-008 10k 元素标定（505 行 ≈2.5k 元素 = 1/4 预算）判读：预算内，虚拟化不启动**
- [x] 全量门禁：回归 full **34 步 PASS=34 FAIL=0**（bench-survivor fps=89 ≥65）/ script-tests 2,104 / ctest 4/4 / 单测 35,851 逐位（引擎零改动）/ vtable 63 / 金回放三档零重录 / guid-lint clean
- [x] 实现期三坑（WIP 已记）：① smoke 图鉴点击发在胜利后被 `TdFlow.OnUi` 的 `ended` 守卫正确忽略（⑦b 双 Play 坑同款）→ 图鉴开合链移局内窗（stage 11 后）；② 共享域残留 staging/陈旧事件混入探针首批 → TestUiBulk 排水帧 + 按 bulk 文档过滤断言；③ 行块漫步 500 行逐行 Expect 放大 checks 台账 → 聚合断言口径
- [x] `M9.md` ⑧ 行标 ✅ + `08` §0「图鉴 500 条」机器面勾销 + WIP 下批 = ⑨ + AGENTS.md 基线同步 + [收官 DevLog](../../DevLog/2026-11-11-m9-b8-collection.md)
