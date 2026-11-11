# M9 批⑧ —— TD UI + 图鉴/收集 + 500 条预算场（机器面收批 2026-11-11）

**批文件**：[2026-11-11-b8-collection.md](../Plans/M9/2026-11-11-b8-collection.md)（D-a…h 决策点 + 文件级分解）。**判据兑现**：08 §0 M9 行随迁判据「**图鉴 500 条 ADR-008 预算内**」（M6b 出口判据④口径）机器面勾销 + M9.md ⑧ 行要点「收集跨局回读」。**引擎内核零改动**（单测 35,851 逐位 / vtable 63 / 金回放三档零重录构造性保持）。

## 交付面（全部落 `Editor/Templates/TdTemplateGen.*` 生成器单源 + smoke 夹具 + 测试基建）

- **建造栏图示化（D-a/D-b/D-c/D-h）**：底栏格号按钮退役 → `td-stage` 全画布浮标层（12 个 48dp marker 绝对定位叠在建造台上，`class="pad-btn pos-{{cell}} {{state}}"`，`.pos-*` CSS 由生成器从 `PadCells()` 抽取单源发射——与 `BuildTiles()` 铺瓦两面对账）；点击路径不变（条目 key 仍 `gx,gy` → `KeyStr` → `CellToWorld`）。选塔按钮容器化 `towers` 3 行（img 图标 + `{{sel}}` class 占位）。图标全走 `SetItems` img 字段（M6b ③c 已验证路径；静态 `guid:` img 无模板先例不引入）。**16:9 契约**：浮标 dp=world 仅 16:9 视口精确（Y 恒等式，X 随 aspect 投影平移）——README/批文件 D-b 登记，非 16:9 精确性挂「引擎视口/相机 SDK API」敞口不立项。层序 = 浮标 z1 < 顶栏 z2 < 横幅 z3（smoke 点击链兜底验证）。
- **波次横幅（D-g）**：`td-build` 内静态 `#td-banner`（`display:none` → `.show` class），`OnWaveStart` 逐波异值 SetText（天然过去重）+ `Time.FrameCount + 120` 帧自隐。零新文档。
- **图鉴屏（D-d）**：`td-codex.rml`（scrim + panel + `codex-list` 数据模板 + 关闭按钮）modal Show；目录 5 条 = 3 塔型/mob/medal（`medal.png` 新增程序化素材 `kMedalPng=0x7e58…0a`），锁定行 `？？？` 置灰 + `{{lock}}` class 占位；行结构 img/name/count。
- **收集 Meta 持久化（D-e）**：逐事件写 `Save.Chan.Meta` `col.<id>.state=1`/`col.<id>.count++`（塔建成/怪杀/通关徽记，06 §10 键约定）+ `End()` 收官 `Save.Flush()` 双保险 + `Start()` 读回 + **RtUi `td-col` 镜像仅 Start 单点写**（frac = 已收集类数，text = `m<击杀> t<塔型> v<徽记>`——回读快照语义，本局后续击杀不污染断言锚点）。
- **500 条预算场双载体（D-f）**：
  - **script-tests `TestUiBulk`**（`UiBulkProbeBehaviour` typeId 35）：500 富行（CJK ≈90B/行）×5 帧 `SetItems` 全量重灌；C++ 捕获钩子断言 **每帧 ops arena 实耗 <64KiB 硬闸** + 500 行 key 序列/字段数聚合核验（自描述行块漫步，越界 fail-fast 计入）+ 首尾行 `bulk-0`/`bulk-499` CJK 对拍 + 行块不越界闭合。
  - **smoke-td 真 DOM 场**：env `LEMON_TD_CODEX_STRESS=500`（模板压测钩子，默认 unset 零开销）→ 图鉴重灌 = 目录 5 + 合成 500 = **`ContainerItemCount == 505` 硬闸**（arena 超限 = PullOps -1 整批丢弃 = 行数上不去的结构性红）+ 图鉴开/关 + 第二局 RtUi 回读对账。

## 实测数字（帧耗 ≤3ms 判读材料）

| 读数 | 值 | 口径 |
|---|---|---|
| **arena 实耗峰值（500 富行/帧）** | **49,218B = 64KiB 的 75.2%** | script-tests 4 帧纯净批捕获（M6b 审核「500 条实耗 ≈50KB ≈77% 贴边」口径复现） |
| C# 编码（SetItems+Apply） | 440–463µs 稳态（首帧 3.7ms = 共享域预热非稳态）；模板真跑 `enc_us=685`（505 行） | `[ui-bulk]` stderr + `[td] codex` Stopwatch |
| tick 包络（编码+拉取+捕获，无 DOM） | min 0.818ms | TestUiBulk min-of-4 steady_clock |
| 真 DOM 全帧（505 行克隆+布局+渲染） | 重灌帧 18.82ms / 前帧基线 19.87ms | smoke-td 帧差（**present=FIFO vsync 量子化**——重灌帧未越过邻帧基线 = 全帧工作量含 505 行 DOM 重建仍在单 vsync 预算内；帧差无法分辨量子内细值） |
| **3ms 判读** | **预算内，虚拟化不启动** | 编码/通道实测 ≪3ms + ADR-008 D2 标定（10k 元素 >3ms 才超）× 505 行 ≈2.5k 元素 = 1/4 预算；帧差量子界内作上界佐证 |

## 门禁（全绿）

- 回归 full **34 步 PASS=34 FAIL=0**（两次：本批实跑 + ci-daily 复跑；smoke-td 步 env 前缀入链，`--validate` 口径）/ bench-survivor fps=89 ≥65 / bench-lights fps=196 ≥55 / bench-td-flow nav_avg 0.042ms（多线程）/0.041ms（单线程）≤2ms
- ctest **4/4** / engine-tests **35,851**（floor 35,800，逐位 = 引擎零改动实证）/ script-tests **2,104**（+19）
- 金回放三档（m8b5-sim-st / m8b5-sim-mt / m8b1-script）**mismatches=0 零重录** / guid-lint clean（`kMedalPng`/`kCodexRml` 走生成器常量区；CSS `overflow` 不匹配 R3 `const uint …low…` 形）/ vtable 63（导出面零新增）
- 门禁报告：`build/ci-reports/2026-11-11.log`（ci-daily rc=0）

## 实现期三坑（已入 WIP 批⑧ 段）

1. **图鉴点击发在胜利后被 `ended` 守卫正确忽略**（⑦b 双 Play 坑同款二次踩）——首版 stage 21 挂在胜利快照后，`TdFlow.OnUi` 的 `if (… || ended) return` 拦截（End-恰一次语义，行为正确）；修 = 图鉴开合链移局内窗（stage 11 三塔全建后、波 3 掐火前），顺带把「关闭」链测掉。
2. **script-tests 共享域残留混入探针首批**——TestUiSdk 去重/重装载段的 staging 残留 + 陈旧 DocumentReloaded 事件经新测首个 `UI.Apply()` 全量冲刷（`PlayReset` 清去重缓存 → 同值重灌复活）；修 = 首帧排水不断言 + 断言按 `Assets/UI/bulk.rml` 文档过滤（对任何串扰鲁棒）。
3. **500 行漫步逐行 Expect 放大 checks 台账**（一次 +2,023）——聚合计数一次断言，覆盖不变、台账诚实（2,104 = +19）。
4. （顺手）**`pads`→`td-stage` 容器 id 改名三处同步**（rml id / C# SetItems / smoke 寻址）——失配即 `ui-contract` 红字，响亮方向正确。

## Non-goals 与敞口

- 图鉴虚拟化（>3ms 才评估——实测不触发）；胜负屏重皮（仅加收集摘要行）；Save 枚举 API（目录固定制不需要，登记引擎敞口）；非 16:9 浮标精确性（D-b 契约外，挂「引擎视口/相机 SDK API」候选）；塔升级树/续局。
- 真人走查（浮标/横幅/图鉴观感 + 收集回读）→ **批⑨ 清单交用户窗口**（D9 并行不阻塞）。

## 下一步

**M9 批⑨ 段收官**：三门禁复跑 + 真人走查清单 + Manual tilemap/TD 章 + `build-manual` 实跑 + 08/M9 段勾销收官 DevLog。
