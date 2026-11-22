# M10 批① —— 非 Play UI 实时预览（GameView Ui 预览卡片 + 热重载可见 + 点击通路）

Status: done（**机器面收官 2026-11-23 当日**——预览卡片 + 渲染门控扩展 + 输入解门控 +
`--smoke-uipreview` 全链；回归 full **44→45/45**（+smoke-uipreview 17 断言）/ ctest 4/4 /
script-tests **2122 持平** / 单测 **35,903 持平** / **vtable 63 零新增**（`Engine/` 零
diff 实证）/ 金回放三档零重录（三档实跑 PASS mismatches=0）/ bench-survivor fps=91 /
构建零警告。**T3 微验证钉板**：预览帧 vs Play 帧 gameRT 771×434 逐位 memcmp 同 =
渲染无分叉实证。实现期一坑（裁决行 `=> OK` 前 ASCII 空格——grep 双判口径）见 §7 与
[DevLog](../../DevLog/2026-11-23-m10-b1-ui-preview.md)）

> D5（ADR-023 权威文本）：GameView 加"Ui 预览"卡片（只渲 origin=Edit 文档）+ 输入注入
> 复用 Play 通路解门控；"GameView = Play 时即游戏画面"语义不动（05 修订注记随本批）。
> 热重载双档机制（rml 全量 / rcss 保 DOM，EditorAppActions.cpp:174-200）已齐——
> 本批只补"非 Play 可见"，零新增装载语义。
> 出口判据（M10.md §2 ① 行 + b0 §5）：`--smoke-uipreview` 回归步（full 44→45）：
> 装载 Edit 文档→截帧→改盘热重载→二次截帧 diff（正向像素闸）；非 Play 点击命中元素
> （事件到 C# 队列）；进/退 Play 归位语义不变（ExitPlay 逐字节复用断言）；T3 微验证
> （预览帧 vs Play 帧 gameRT 逐位同 = 同一 RenderInterface 无分叉的机器证）。

## 1. 设计基线（全部既有机制的消费者，零新机制）

- **D5（ADR-023）**：预览通道 = GameView 卡片；"GameView = Play 时即游戏画面"语义不动；
  05-Editor 修订注记（"Ui 预览为编辑器特权视图，独立于 GameView Play 语义"）随批落账。
- **渲染锚点（b0 §2 #2）**：`ViewportRenderer.cpp:610/634/648` 三处 `ctx.Playing()` 门控
  gameUi_ 叠画 → 补"预览卡片选中"分支。**红线（T3）：同一 gameUi_ 钩同一 RenderInterface，
  禁双路径渲染实现**——预览分支 = 门控条件扩展，渲染本体逐字节复用。
- **装载锚点**：非 Play 双击 .rml = `EditorAppUiBridge.cpp:31-44`（LoadUiDocument →
  LoadDocumentFromFile(origin=Edit) + Show）——预览装载即现有 Edit 期装载，同一路径。
- **输入锚点（b0 §2 #9）**：`EditorAppUiBridge.cpp:51-80` 指针 RT 像素换算 + 点击边沿 +
  `EditorApp.cpp` FeedGameUiInput 调用点——解 Play 门控改卡片态门控；**键盘不注入**
  （预览以视觉验收为主，提交制文本输入属 Play）。
- **dp 缩放**：`SetDpReferenceHeight(720)` 现值（EditorApp.cpp Init 期已装），预览与
  Play 同 ratio 源（DpRatio 随 rtH 走）——零新增。

## 2. 文件级分解

| 文件 | 改动 | 出口判据 | 坑预警 |
|---|---|---|---|
| `Editor/Interaction/ViewportRenderer.h/.cpp` | `uiPreview_` 位 + `SetUiPreviewMode`；三处门控 `ctx.Playing()` → `ctx.Playing() \|\| uiPreview_`（610/634 无 idx 判——lightsOn/fxOn 块本就 idx==1 专属；648 保 `idx==1 &&`） | 预览选中帧 gameRT 动态块叠画 gameUi_（与 Play 同一钩） | **T3 红线**：渲染本体零改动——只动门控谓词；动 Engine/ 机制面 = 停 |
| `Editor/App/EditorApp.h` | `EditorLaunch.smokeUipreview` + AnySmokeMode + persistLayout 排除族；`gvUiPreview_` + Set/Get；--smoke-uipreview 族六挂点声明（SeedProject/Frame/Capture/Sample/Verdict/PointerHold） | 声明面齐 | 挂点命名对齐 SmokeUikit 族先例 |
| `Editor/App/EditorApp.cpp` | ① 顶部帧号门（<130 红字）；② SeedSmokeUiRmlProject/SeedSmokeUiDocument 门控 \|= smokeUipreview；③ 非 Play 分支预览喂入（FeedGameUiInput + gameUi_->Update()，卡片态门控 + 消费后画布失效）；④ Run 渲染前 `SetUiPreviewMode(gvUiPreview_)`；⑤ 帧循环四挂点调用（Frame 于 SmokeUirmlFrame 后、Capture 于 SmokeTileCapture 后、Sample 于 SmokeTileSample 后、Verdict 于 uibind 裁决后）；⑥ 18ms 帧下限族 +smokeUipreview | 挂点原位时序对齐 tilemap 先例 | FeedGameUiInput 复用（预览不复制函数体）；Update() 仅卡片帧调（卡片关 = Edit 态零成本——基准护栏） |
| `Editor/App/EditorAppUiBridge.cpp` | ① FeedGameUiInput 键盘段门控 `gameViewFocused_` → `ctx_.Playing() && gameViewFocused_`（Play 态逐位不变；预览态键盘不注入）；② 指针保持链 +SmokeUipreviewPointerHold | Play 侧行为零漂移（uiHoldsInput/WantsKeyboard/SDL tap 三口不动） | 键盘差分表不进预览路径 |
| `Editor/App/EditorAppSmokeUipreview.cpp`（新） | --smoke-uipreview 全链（§4 断言链）：夹具复用 uirml 播种（editprev.rml = Edit-origin 预览代表）+ 相位机 + 捕获机 + 点击机 + Play 往返 | §4 全绿 + VERDICT `=> OK` | 捕获仅 capFrame 帧录制（fetch 帧重录 = 晚一帧——tilemap 同款）；指针钉角保捕获确定性 |
| `Editor/CMakeLists.txt` | +App/EditorAppSmokeUipreview.cpp | 构建零警告 | — |
| `Editor/EditorEntry.cpp` | +`--smoke-uipreview` 解析（独立裁决模式——不隐含 smoke/playTest） | usage 行更新 | — |
| `Editor/Panels/ViewportPanels.cpp` | GameView 工具栏（Aspect 下拉旁）+Ui 预览 Checkbox（读写 app 状态；`###uipreview` 稳定 ID） | 卡片可视 + 状态翻转生效 | 复选框 ID 随语言切换不稳 → ### 后缀锚定 |
| `Editor/Strings/zh-CN/viewport.json`、`Editor/Strings/en/viewport.json` | +vp.ui_preview、vp.ui_preview_tooltip（两 locale 同步） | i18n 键数对齐防线绿 | 双 locale 键数纪律 |
| `tools/editor-regression.sh` | +smoke-uipreview 步（smoke-uikit 后、td-template regen 前——UI 域聚簇；--validate = 渲染分支纪律） | full **44→45** | grep_step 双判（输出锚 + rc） |
| `docs/EngineDesign/05-Editor.md` | 修订注记：Ui 预览为编辑器特权视图，独立于 GameView Play 语义 | 落账 | 只增不改原则 |
| `docs/Plans/M10/M10.md` / `WIP.md` / 本文件 | Status 勾销 / 当前态改写 / 实现期补记 | — | — |
| `docs/DevLog/2026-11-23-m10-b1-ui-preview.md`（新） | 事件流水 + 实测数字 | — | — |

## 3. D-点（本批定形，记录选择理由）

- **D-1 卡片挂载位置与现有 GameView 卡片机制的关系**："卡片" = GameView 工具栏显示模式
  开关（Aspect 下拉旁 Checkbox），**与 RtUiCards（Play 升级三选一浮层）无关**——b0 3.1
  "现有卡片（三选一）扩为第四选"按实际代码面修正：GameView 无视图模式卡组，新卡片 =
  工具栏开关形态（Aspect 下拉同族）。状态存 EditorApp（`gvUiPreview_`）而非面板成员：
  冒烟可程序化置位（与人工点击同一路径）、Run 每帧推给 ViewportRenderer（无面板关闭
  残值问题）、关闭 GameView 再开状态保留（面板本地态会丢）。
- **D-2 "只渲 origin=Edit 文档"的落法 = 状态不变量，非渲染期过滤**。理由：RmlUi 无
  per-document render 口，渲染期过滤必然 = 双路径渲染实现（T3 红线禁止）；而 Edit 态
  "shown 文档 ⊆ Edit origin"由既有清场链保证（StopPlay → HideNonEditDocuments 把
  Scene/CSharp 来源全 Hide；ResetDynamicDocuments 进 Play 兜底；ReconcileUiDocuments
  逐出墓碑）——预览渲 context 即渲 Edit 文档。ExitPlay 失败的降级态（清场被跳过）不
  在预览职责内（场景已损坏，渲染如实的 context）。**预览-Play 归位规则（D5 点）**：
  预览装载 = Edit 期装载同一路径（批⓪ 语义优先）→ 卡片零新增 Show/Hide/Unload 语义；
  文档显隐完全归既有规则管（Edit 跨 Play 保持豁免 / 非 Edit 退 Play 隐藏）；进 Play 时
  预览分支让位（`ctx.Playing()` 恒先真 = 游戏画面语义不动），退 Play 后卡片态自然恢复
  （Edit 文档仍在 shown 集）——EnterPlay/ExitPlay 逐字节复用零改动。Play 中卡片开关
  可翻转但显示挂起（退出即生效）。
- **D-3 截帧断言探针口径 = 现有 gameRT 回读基建**（DebugRecordTextureCapture +
  DebugFetchTextureCapture + CountPixelsNear 特征色计数 + memcmp 逐位对照——smoke-light/
  fx/tilemap 同款）。不引 framebuffer 新基建；热重载 diff = 特征色双计数正向闸
  （旧色 <5 + 新色 >200 = "改了文件画面确实变了"），T3 = 逐位 memcmp。
- **D-4 非 Play 点击的事件验收通路 = C++ 侧 DrainEvents 直读**（= C# 消费的同一条
  UiEventC 队列通道；Edit 态 ScriptHost 不 tick、事件零流失真）。不新增 script-tests
  探针行为体（typeId 36 / 注册计数不动，坑⑧）；C# 侧消费面已由批② smoke-uibind +
  script-tests 覆盖，本批机器证到"队列收到点击"为止。
- **D-5 键盘不注入的实现位**：FeedGameUiInput 键盘段门控加 `ctx_.Playing()` 前置
  （Play 态行为逐位不变）；SDL text-input tap（EditorApp.cpp SetSdlEventTap）维持
  Play 门控不动。IME rect 换算随指针通路进预览（恒等中性，无激活面）。
- **D-6 夹具复用 uirml 播种 + 改盘样张带按钮**：SeedSmokeUiRmlProject/SeedSmokeUiDocument
  门控 \|= smokeUipreview（夹具纪律 = 复用不复制）；热重载样张 = 重写 editprev.rml
  （#editpanel 不动 + 文档级 `<style>` 新增 #prevbtn 绿块 + `<button data-event=
  "prevclick">`）——单次改盘同时供 ①热重载像素 diff 样张 ②点击机目标 ③新旧色带
  隔离（新色 #208040 不与既有计数带相交）。

## 4. smoke-uipreview 断言链（出口判据机器面；帧号表）

```
kUfSettle=14   指针钉角（hold + SetPointer(0,0,true)——捕获确定性，夹具零 :hover 规则双保险）
kUfACap=18     capReq=1（A 帧 = 改盘前预览）
kUfAFetch=20   S1 夹具装载（editprev 在册∧shown）+ S2 预览渲染正向闸（#604080 #editpanel >100
               ——本批前非 Play gameRT 无 UI，该带恒 0 = 防退化锚）
kUfRewrite=24  改盘 editprev.rml（+prevbtn 样张）+ RescanAssets()（确定性 ReloadDocument 路径）
kUfBCap=44     capReq=1（B 帧 = 改盘后预览）
kUfBFetch=46   S3 热重载正向双闸：B 帧 #208040 >200 ∧ A 帧同带 <5 ∧ B 帧 #604080 仍 >100
kUfClick=50..  点击机（Sample 相位：50 定位+hold / 51 down / 52 up / cooldown 15）
kUfDrain=70    S4 事件队列：PendingEvent>0 ∧ DrainEvents 含 Click(doc=editprev,ev=prevclick,
               key=prevbtn) 恰 1 ∧ DocumentReloaded 恰 1（= C# 队列收到两信号；批② 绑定表
               重建挂钩该事件的通路顺带证明）
kUfPlayIn=76   TryEnterPlay（复指钉角先于进 Play）
kUfShown=80    S5 editprev 跨 Play 保持 shown（Edit 豁免既有语义不回归）
kUfPlayCap=92  capReq=1（P 帧 = Play 态；T3 对照）
kUfPlayFetch=94 S6 T3 逐位同：P 帧 memcmp B 帧（同一 RenderInterface 无分叉——红线机器证）
kUfStop=100    S7 StopPlay()==true（ExitPlay 逐字节复用断言——ctx_.ExitPlay lastExitVerified_）
kUfBackCap=110 capReq=1（退 Play 后预览恢复帧）
kUfBackFetch=112 S8 归位闭环：Back 帧 memcmp B 帧逐位同（卡片两态显示职责定形）
kUfVerdict=118 断言汇总 LOG
--frames >= 130（看门狗）
```

防假 PASS：S2/S3 = 正向像素闸（数像素不数"没报错"）；S4 = 事件队列正向探针；
S6/S8 = 逐位对照。八段全绿 = 出口判据全链。

## 5. 出口判据（勾销口径）

- [x] 构建：C++ 零警告（存量 EcsTests onOrigin 警告与本批无关）。
- [x] 回归 full **45/45**（+smoke-uipreview 17 断言；bench-survivor fps=91 ≥65 门禁；
      金回放三档零重录三档实跑 PASS mismatches=0）。
- [x] ctest 4/4；script-tests **2122 持平**（D-4 不新增探针行为体——typeId 36 /
      注册计数不动）；单测 **35,903 持平**（Engine/ 零 diff——floor 35800 绊线上）。
- [x] vtable 63 零新增（`git diff --stat Engine/` 为空实证）。
- [x] T3 微验证钉板：预览帧 vs Play 帧 gameRT 771×434 逐位同（S6）= 无分叉实证
      （本批实现为门控扩展，S6 为机器证；转储帧 `cmp` 独立复证）。
- [x] 05-Editor 修订注记落账（§2 M10 批① 注）；DevLog + WIP 更新；M10.md Status 勾销。

## 6. 坑预警（开工前对表）

- **批③ 坑账回看**：RmlUi 样式表头注释断链（新 rml 的 `<style>` 块不踩头注——样张单行
  规则）；置顶透明文档吞点击（editprev 无透明全幅体——body 默认尺寸不遮，无需
  pointer-events 处理）；LoadDocumentFromMemory 无基准 URL（本批全走 LoadDocumentFromFile
  复用件）。
- **捕获仅 capFrame 帧录制**（fetch 帧重录 = 取回像素晚一帧——tilemap/light 同款）。
- **帧下限族**：smoke 会话 18ms 帧率下限必挂（帧数窗标定 vs 屏睡 500fps——2026-10-09
  机器级坑）；--frames 130 下限与脚本步同改。
- **回归期间禁并行编译/基准**（M7b③② 先例——CPU/GPU 双面）。
- **Play 态门控零漂移自证**：FeedGameUiInput 键盘门控改判后，uiHoldsInput/WantsKeyboard/
  SDL tap/ESC-Stop 四口语义逐一核对不动（S5/S7 即机器证）。
- **vtable 63**：本批零引擎改动预期；若实现中被迫动 Engine/（非尾加注记级）= 停下汇报
  （架构级偏离红线）。
- **i18n 双 locale 键数对齐**（viewport.json zh/en 同步加两键）。

## 7. 实现期补记（收官勾销，全量坑账见 DevLog）

- **首跑即绿（冒烟本体）**：--smoke-uipreview 三连跑全绿（--validate 验证层零报告）；
  T3/S8 两组逐位对照独立复证（转储帧 `cmp` 逐字节同）。gameRT 实测 771×434（默认
  布局 1×），样张元素（590..730 × 80..190）全程在幅内；像素计数 A 帧 #208040=0 /
  B 帧 5263 / B 帧 #604080=8176——S2/S3 阈值（>100/>200/<5）落带余量充足。
- **坑①-1 裁决行 `=> OK` 前必须留 ASCII 空格**（首轮回归 44/45 唯一红）：verdict
  printf 原样 `归位%s）=> %s`——全角右括号紧贴 `=>`，grep_step 锚 `xxx: .* => OK`
  要求 ` => ` 带空格 → 冒烟本体全绿（rc=0 且行内含结论）而回归步红（grep 双判
  NO MATCH）。A/B 归因 = 手跑同命令 rc=0 + grep -q 单测现形。修法 = 结论前置
  （`N assertions => OK（明细…）`，uikit 行款同构）。**防线口径：新增裁决行照抄
  uikit/tilemap 行款——`=> OK` 独立成段、前面是 ASCII 空格**。
- **实现零意外**：UiSubsystem/Engine 零改动（预览喂入复用 FeedGameUiInput + Update
  既有口；渲染门控只动谓词）——批⓪ §3.1 提案按字面落地，无机制面偏离。
- **Update() 的 Edit 态首例**：gameUi_->Update() 此前只在 Play 分支调用（布局推进/
  悬停/事件产生）；预览分支补上后，Edit-origin 文档的首次布局在卡片帧成立。卡片关
  = 分支不走 = Edit 态零成本（基准护栏维持）。
- 05-Editor §2 修订注记落账；M10.md Status 勾销；DevLog 条目建。
