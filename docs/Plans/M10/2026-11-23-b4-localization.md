# M10 批④ —— 游戏文本本地化（{{tr:key}} 装载期替换 + .tab locale 表 + SetLocale op + SDK Localization）

Status: done（**机器面收官 2026-11-23 当日**——回归 full **45→46/46**（+smoke-uiloc 31 断言）/
smoke-uikit 27→28 断言（btn-start 走表联动）/ ctest 4/4 / script-tests **2122 持平** /
单测 **35,903 持平** / **vtable 63 零新增**（NativeApiVtable 指针 grep 实证）/
金回放三档零重录（sim-st/mt mismatches=0 + script PASS）/ bench-survivor fps=87 /
构建零新增警告。既有断言迁移清单 = **空**（zh 行 = 现役文本逐字——模板冒烟零探针漂移；
唯一文本探针动作 = smoke-uikit 新增 1 条正向断言）。实现期四坑见 §7 与
[DevLog](../../DevLog/2026-11-23-m10-b4-localization.md)）

> D6（ADR-023 权威文本）：UiSubsystem **装载期**对文本节点做 `{{tr:key}}` token 替换
> （装载期一次，不逐帧）；语言切换 = `SetLocale` op → 全文档重灌（ReloadAllDocuments
> 现成机制消费）。数据源 = .tab locale 表（ADR-012 表轨同 guid 寻址）；SDK
> `Localization.Tr(key)` 镜像同一张表（动态 SetText 用）。失败语义：缺 key → warn 恰
> 一次 + 回退原文（编辑器 i18n 回退链先例，Editor/Localization/Localization.h）；表缺
> 列 → 响亮红字。op 尾加样板照抄批②（UiBridge.h / UiSubsystem.cpp / GameUI.cs 五处
> 点位）；**vtable 63 零新增**为段级门禁（预估 0——Tr 数据通路复用既有 Lemon.Table 面）。

## 1. 设计基线

- **D6（ADR-023）**：装载期 token + .tab 同轨 + SetLocale op 尾加 + ReloadAllDocuments 重灌；
  本 ADR 只锁形状，精确列名/加载通路本批 D-点定形。
- **批② 机制面（op 尾加样板）**：UiOpType 尾加 + ApplyOps case + GameUI.cs 镜像 +
  Apply strCount switch + 去重缓存点位（s_lastSent DedupSkip 族）——五处点位照抄。
- **既有通路（只消费）**：ReloadAllDocuments（层序 RestoreDocumentOrder 保持）；ParseTableJson
  （Engine/Assets/TableAsset 单源解析）；Lemon.Table 既有导出面（tableRows/Cols/Cell，
  vtable 既有三槽）；Editor RefreshAnimEventRegistry（hash 门喂表先例）。
- **回退链先例**：编辑器 i18n（Localization.h）= 当前语言 → en → key 本身、缺 key 进程内
  warn 恰一次；本批游戏面 = 当前 locale 列 → 原文（token 保留）+ 进程内 warn 恰一次。

## 2. 文件级分解

| 文件 | 改动 | 出口判据 | 坑预警 |
|---|---|---|---|
| `Engine/Ui/UiBridge.h` | `UiOpType` 尾加 `SetLocale`（=10，s0=locale 名，strCount=1——**全局 op 无 doc 目标**） | 与 GameUI.cs 镜像同步 | 尾加保序（枚举序 = 线格式契约） |
| `Engine/Ui/UiSubsystem.h` | 探针/装载钩子声明：`SetLocaleTable(rows)`（bool）/ `SetLocale(locale)` / `Locale()` / `TrMissCount()` | 头注释交代列契约/回退语义/去重语义 | 头零 RmlUi 类型 |
| `Engine/Ui/UiSubsystem.cpp` | ① Impl locale 态（网格 + 当前 locale 列映射 + trWarned 恰一次闸 + trMisses）；② `ApplyTranslations`（DOM 单遍走 `#text` 节点，`{{tr:key}}` → 查表替换；缺 key warn 恰一次 + token 保留）；③ Load{FromMemory,FromFile}/ReloadDoc 三钩点（BuildBinds 后）；④ `SetLocaleTable`（列契约校验/重复 key warn/成功后全文档重灌）；⑤ `SetLocale`（同值 no-op + 未知语言 WARN 保持 + 切换重灌）；⑥ ApplyOps 循环头 SetLocale 拦截（先于 doc 解析）；⑦ TrMissCount 探针 | smoke-uiloc 全链 | ElementText::SetText 收 raw 文本（免转义）；`{{` 无 `tr:` 前缀不碰（SetItems class 占位不相交） |
| `Engine/Scripting/dotnet/Lemon.SDK/GameUI.cs` | UiOpType 镜像 +SetLocale；`UI.SetLocale(locale)` 写口（DedupSkip 同值跳过）；Apply strCount switch +1（SetLocale=>1） | 与 UiBridge.h 逐字节同步 | 去重缓存五处失效点位族已含（载荷未达即作废——SetLocale 同族） |
| `Engine/Scripting/dotnet/Lemon.SDK/Localization.cs`（新） | `Localization.SetTable(guidHex)`（Lemon.Table 既有面拉全表进托管字典）/ `SetLocale(l)`（托管换列 + UI.SetLocale op）/ `Tr(key)`（缺 key warn 恰一次 + 回退 key）/ `Locale` | Tr 数据通路零新导出（vtable 63） | Tr 回退 = key 本身（动态面无"原文"，编辑器先例）；ResetWarnTables 随局清（Table 同款） |
| `Engine/Entry/GameEntry.cpp` | 启动期喂表：盘上直读 `Assets/tables/locale.tab`（两大小写变体折迭容忍）→ ParseTableJson → ui.SetLocaleTable（缺表 = 零翻译直通红字不阻） | lemon-game 装配清单同序（四缓存邻位） | 缺表 = WARN 不阻断（kit 零表语义）；**不经 AssetIndex**（manifest 快照面，坑④-4） |
| `Editor/App/EditorApp.h` | `RefreshLocaleRegistry()` 声明 + localeGuid_/localeHash_ 变更门成员 | 声明面齐 | — |
| `Editor/App/EditorAppScripts.cpp` | OpenProjectPipeline 尾（RefreshAnimEventRegistry 邻位）+ RefreshLocaleRegistry 实现（FindByPathFold + hash 门 + ParseTableJson + gameUi_->SetLocaleTable；Playing() 快照门） | Edit 期装载即翻译 | 坏表 = 整表拒 + 红字（AnimEventRegistry 先例） |
| `Editor/App/EditorAppActions.cpp` | 重扫尾 +RefreshLocaleRegistry（203 行邻位——locale.tab 变更热喂） | 改表即生效（Edit 态） | — |
| `Templates/Shared/UiKit/uikit-main.rml` | 静态文本 token 化：开始游戏/继续/设置/退出/hint → `{{tr:kit.*}}`（main-title "LEMON" 品牌名保留） | smoke-uikit S2 增断言 btn-start=开始游戏 | 头注/绑定约定注释不动 |
| `Templates/Shared/UiKit/uikit-pause.rml` | 暂停/继续/设置/回主菜单 → `{{tr:kit.*}}` | vs pause.rml 逐字节 = kit 约束保持（regen 拷贝） | 同上 |
| `Templates/Shared/UiKit/uikit-dialog.rml` / `uikit-items.rml` | "提交"/"点击条目选择 · Esc 关闭" → `{{tr:kit.*}}` | smoke-uikit S8 装载走表 | 同上 |
| `Templates/Shared/UiKit/uikit.rcss` | **顺手收（批③ 遗留）**：token 区 +`--c-hover: #2d4056dd` +`--c-active: #35507add`；`.btn-lg:hover/:active`、`.card:hover/:active` 4 处裸 hex → var() | 组件区零裸值（头注释纪律一致） | 坑③-1：不动头注释结构、token 区行内注释 |
| `Templates/Shared/UiKit/Tables/locale.tab`（新）+ `.meta` | kit.* 键行（zh/en 两列；guid 固定 0x7e57200000200001 段） | 向导 blank+kit 零表态消除 | meta 随行（guid 手填入库纪律） |
| `Editor/Assets/ProjectWizard.cpp` | InstallUiKit +Tables/ 目录拷贝（Shared/UiKit/Tables → Assets/Tables） | smoke-uikit 播种项目 locale.tab 在盘 | 目录迭代器只拷顶层——Tables 子目录须显式拷 |
| `Editor/Templates/VsTemplateGen.h` | +`kLocaleTab = 0x7e57200000100004ull`（7e572 表段续） | smoke-template/生成器单源 | — |
| `Editor/Templates/VsTemplateGen.cpp` | WriteTableAssets +locale.tab 行（key,text_zh,text_en；kit.* + vs.* 合并键面）；WriteUiAssets 五文档静态文本 token 化（main/cards/settings/results/loading） | **同轮 regen**（坑④）——`--gen-vs-template` 产物入库 | raw string 区 CJK 密集——grep 定位小锚点编辑 |
| `Editor/Templates/TdTemplateGen.h` / `.cpp` | +kLocaleTab（0x7e58 段）；locale.tab（td.* 键面）；td-build/td-codex/td-defeat/td-victory 四文档静态文本 token 化（动态三 span 波/金币/漏怪不走表） | td-template regen 全树 diff 逐字节（确定性拷贝纪律） | regen 断言 diff -r——生成器零时间戳零 RNG |
| `Templates/vs-survivor/**`（regen 产物） | main/cards/settings/results/loading .rml + tables/locale.tab(+meta) + uikit.rcss（token 化拷贝）+ pause.rml（kit 拷贝随 token 化） | 与生成器同源 | 坑④：生成物滞后 = template-chain/game-smoke 连锁假红；GUID churn 文件 checkout 回退 |
| `Templates/tower-defense/**`（regen 产物） | 同上（td 四文档 + locale.tab + uikit.rcss） | 同上 | — |
| `Editor/App/EditorAppSmokeUiloc.cpp`（新）+ `EditorApp.h/.cpp`/`EditorEntry.cpp`/`Editor/CMakeLists.txt` | `--smoke-uiloc`（C++ 直驱夹具，SmokeUibind 样板）：表装载/列契约拒收/token 替换/SetLocale op 正向重灌/缺 key 恰一次/坏表拒/空表回退/同值去重/层序保持 → VERDICT | §4 断言全绿 + 回归步入册（full 45→46） | 裁决行 `=> OK` 前 ASCII 空格（坑①-1——结论前置行款） |
| `Editor/App/EditorAppSmokeUikit.cpp` | S2 +btn-start 精确文本断言（"开始游戏"）= 编辑器喂表 + kit 走表联动正向探针 | 防假 PASS（模板走表机器证） | 文本探针精确匹配（zh 缺省 locale） |
| `tools/editor-regression.sh` | +smoke-uiloc 步（smoke-uipreview 后、td-template regen 前——UI 域聚簇） | full **45→46** | grep_step 双判 |
| `docs/EngineDesign/06-Asset-Pipeline-Out-of-Box.md` | .tab locale 列约定登记（b0 §7 义务）：路径约定/列契约/回退语义/kit 零表语义 | 落账 | — |
| `docs/Plans/M10/M10.md` / `WIP.md` / 本文件 | Status 勾销 / 当前态改写 / 实现期补记 | — | — |
| `docs/DevLog/2026-11-23-m10-b4-localization.md`（新） | 事件流水 + 实测数字 | — | — |

## 3. D-点（本批定形，记录选择理由）

- **D-1 列名约定与多语言扩展**：列头第 0 行 = `key,text_zh,text_en`（b0 固定原文钉板）；
  多语言 = 尾加列 `text_<locale>`（locale 名 = 列后缀，`text_ja` → SetLocale("ja")）。
  缺 `key` 列或零 `text_*` 列 = **整表拒 + 红字**（响亮）；重复 key 行 = warn + 首行胜；
  key 空行 = warn 跳过。单元格空 = 视同缺 key（回退原文 + 恰一次 warn——列间补齐是
  作者义务，不做跨列 pivot）。表路径约定 = `Assets/tables/locale.tab`（单项目一张；
  **小写 = vs 既有 tracked 约定单源**——验收修正：TD 初稿大写 Tables/ 已统一回小写；
  AnimEventRegistry kAnimEventTableRelPath 先例——宿主喂表零寻址歧义）。
- **D-2 数据通路（两侧）**：C++ 侧 = **UiSubsystem 自持 locale 镜像**（`SetLocaleTable(rows)`
  host 喂——编辑器 OpenProjectPipeline + 重扫 hash 门（RefreshAnimEventRegistry 同款三拍
  位）+ lemon-game 启动期一次；ParseTableJson 单源解析）。不走 World::Tables()：Edit 期
  预览无 play cache（快照面），且 UiSubsystem 不依赖 ECS（引擎分层）。C# 侧 =
  **复用既有 Lemon.Table 导出面**（tableRows/Cols/Cell 既有三槽）——`Localization.SetTable
  (guidHex)` 一次拉全表进托管字典，guid 寻址同 ADR-012 表轨；**vtable 63 零新增**。
- **D-3 替换钩点与走查关系**：与批② BuildBinds **同区两遍**（装载/重载成功路径各三钩点：
  Load{FromMemory,FromFile}/ReloadDoc，BuildBinds 后 `ApplyTranslations`）。两遍理由：
  批② 走查零改动（diff 面最小、评审面最小），遍历成本同量级（批② T2 实测单遍
  0.284ms，两遍 <1ms 预算内）；tr 只动 `#text` 节点（ElementText::GetText/SetText）、
  bind 只动属性——节点面不相交。**ui-template 子树不跳过**（与 BuildBinds D4 跳过
  不同——原型静态文本翻译后随克隆行生效，字段填充仍归 data-field 管辖；两机制不重叠
  的 b0 反例由冒烟钉：无 `tr:` 前缀的 `{{x}}` 文本不碰）。热重载/重灌后 tr 重解析 =
  ReloadDoc 从源重解析（token 重现）→ 按当前 locale 重替换——零额外钩点。
- **D-4 SetLocale 去重语义**：C# `UI.SetLocale` 走 DedupSkip（s_lastSent 族，同值不入列）；
  引擎侧同值 no-op 双保险（防多脚本同值触发重灌风暴）；未知语言 = WARN + 保持现值
  （编辑器 SetLanguage 先例）；空串 = no-op。SetLocale = **全局 op**（无 doc 目标，
  s0=locale、strCount=1）——ApplyOps 循环头先于 doc 解析拦截（doc 解析把 s0 当文档名）。
- **D-5 模板走表范围**：模板 .rml **文档静态文本节点**全量走表（vs：main/cards/settings/
  results/loading；pause/hud = kit 件随 token 化；TD：td-build/td-codex/td-defeat/
  td-victory）。**动态值面不走表**——HUD 六键/横幅/统计行/设置开关值（C# SetText/
  Bind 推值）与 SetItems 行块插值（运行时数据面；且冒烟 sscanf "HP %d/%d"/"LV" 探针
  契约逐字钉定——动它们 = 探针迁移面扩大无收益）；TD 动态三 span（波/金币/漏怪）
  初值同属动态面。品牌名（LEMON / LEMON SURVIVORS）不入表。key 命名 =
  `<命名空间>.<语义>`（kit./vs./td. 各自命名空间；同文不同键 = 表行重复无害）。
- **D-6 kit 走表与零表语义**：kit 资产文本走表（vs pause.rml = kit 逐字节约束（批③
  D-3）⇒ kit 文本必须 token 化）；**零表回退原文 = token 原样保留**（响亮可见的开发期
  标记——编辑器"回退 key 本身"先例的游戏面变体；零表 = 文档可跑、文本面裸 token）。
  blank+kit 向导随 kit 拷 `Shared/UiKit/Tables/locale.tab` → Assets/tables/（零表态只在
  用户删表时出现）。kit 控制器缺省推值（"击杀 0" 等）= 动态面不走表。
- **D-7 Localization.Tr 验收通路**：不新增 script-tests 探针行为体（typeId 36 / 注册计数
  两处不动——TestScript 增面收益不成比例）——Tr = Lemon.Table 既有面上的纯字典包装
  （Table 面 script-tests 既有覆盖），C# SetLocale op 编码 = SetText 同族 PutStr 路径；
  验收 = smoke-uiloc 端到端（引擎面全链）+ smoke-uikit 增断言（btn-start 精确文本 =
  编辑器喂表 + kit 走表联动）。script-tests 2122 预期持平。
- **D-8 uikit.rcss token 化落法**：`--c-hover: #2d4056dd` / `--c-active: #35507add` 两
  token 进 body token 区色板板块（并入既有 token 表不新开段）；组件区 4 处
  （.btn-lg:hover/:active、.card:hover/:active）改 var() 引用。坑③-1 纪律：不动头注释
  结构（两行头注原样）、token 区行内注释。
- **D-9 回归步位**：+smoke-uiloc（full 45→46），步序 = smoke-uipreview 后、td-template
  regen 前（UI 域聚簇）；b0 D10 规划的 uiloc 步在此兑现（段总步数 46，与 M10.md §1
  预估 +uiloc 一致）。

## 4. smoke-uiloc 断言链（出口判据机器面）

```
S1  表装载 + 列契约：好表 SetLocaleTable → true；缺 text_* 列坏表 → false（整表拒，
    旧表保持）；Locale() 缺省 "zh"。
S2  装载带 token 文档（t1 纯 token / t2 前缀+token+后缀 / t3 缺 key / t4 无 token /
    t5 {{x}} 无 tr: 前缀反例）→ t1/t2 = zh 替换（前缀 token 混排正证）；t3 = 原文
    token 保留 + TrMissCount +1；t4/t5 逐字不变。
S3  SetLocale op（ApplyOps 直驱）→ 全文档重灌：t1/t2 = en（正向断言——DOM 文本确实
    变了）；shown/modal 保持（层序/模态不变——ReloadAllDocuments 语义）；事件三连
    Unloaded→Loaded→Reloaded。
S4  缺 key warn 恰一次：重灌后再查 t3 仍回退原文 ∧ TrMissCount 不变（同闸恰 1 机器证）。
S5  同值 SetLocale no-op：PendingEventCount 零增长（去重防线）；未知语言 "xx" → WARN
    + 文本保持 en。
S6  坏表拒收后旧表保持（en 文本不变）；合法空表（仅列头）→ 重灌 → 全 token 回退原文
    （零翻译直通）∧ TrMissCount 重置后重计（新表代 = 重评估）。
S7  夹具清场（Unload）。
VERDICT "smoke-uiloc: N assertions => OK（列契约/替换/重灌正向/恰一次/去重/回退链）"
```

防假 PASS：S3 = 正向文本变更断言（切换后 DOM 文本确实变了），禁"没报错"式；
S4 = 恰一次计数闸；S2/S6 = 回退链双向（有表翻译 / 无表保留）。

## 5. 出口判据（勾销口径）

- [x] 构建：C++ 零新增警告 + C# 零新增警告（CS8604×4 = HEAD 既有——批② s_lastSent
      传参形态，git 实证非本批引入；模板脚本 dotnet build 干净 = td-play/game-smoke 链实证）。
- [x] 回归 full **46/46**（+smoke-uiloc 31 断言；smoke-uikit 27→28 断言全绿——btn-start
      走表正向探针；template-chain/game-smoke/pkg 族/td-template regen 逐字节/smoke-td
      全绿；既有文本探针零迁移——zh 行 = 现役文本逐字）。
- [x] ctest 4/4；script-tests **2122 持平**（D-7）/ 单测 **35,903 持平**（floor 35800）。
- [x] vtable 63 零新增（NativeApiVtable 函数指针 grep 实证 63；op 尾加走 arena）。
- [x] 金回放三档零重录（sim-st/mt `replay=PASS mismatches=0` + script `PASS`）；
      bench-survivor fps=87（≥65 门禁）。
- [x] 模板 UI 全量走表机器证：smoke-uiloc（引擎面全链）+ smoke-uikit btn-start（编辑器
      喂表 + kit 走表联动）+ zh 缺省 = 现役文本逐字保持（模板冒烟零漂移）。
- [x] 06-Asset .tab locale 列约定登记（§9 落地注）；DevLog + WIP + M10.md Status。

## 6. 坑预警（开工前对表）

- 坑④（批②/③）：**生成源改动必须同轮 regen**——生成物滞后 = template-chain/game-smoke/
  pkg 族连锁假红（8 步同根因先例）；GUID churn 文件 checkout 回退；TD regen 全树 diff
  ——生成器改动零时间戳零 RNG 零绝对路径。
- 坑③-1：RmlUi 样式表头注释断链——uikit.rcss token 区改动不动头注释结构（两行头注
  原样），新增 token 行内注释。
- 坑①-1：新增裁决行 `=> OK` 前必须 ASCII 空格——结论前置行款（`N assertions => OK（…）`，
  uikit/tilemap 行款照抄）。
- 坑⑧：本批**不加** script-test 探针行为体（D-7）——typeId 36 / 注册计数两处不动。
- SetLocale op 拦截位：ApplyOps 循环头先于 doc 解析（s0=locale 非文档名——顺位错 =
  "document 'zh' 未装载" 假红）。
- ElementText::SetText = raw 文本（免 EscapeText——与 SetInnerRML 语境不同；探针读
  GetInnerRML 序列化态，CJK 无实体面）。`{{` 无 `tr:` 前缀不碰（SetItems class 占位
  与文本 token 不相交——b0 反例钉进 S2）。
- 重灌语义三连事件（Unloaded→Loaded→Reloaded）计数断言按批② S6 口径。
- 回归期间禁并行编译/基准（M7b③② 先例）；TD 隔离跑 env 契约脚本内含。
- 金回放零重录预期：locale 面不入 StateHash（UI 既有不变量）、基准场零 token 文档。

## 7. 实现期补记（收官勾销，全量坑账见 DevLog）

- **坑④-1 smoke-uiloc 首版两条断言自身错**：DocumentLoadCount 不计 ReloadDoc（探针
  = Load{FromMemory,FromFile} 调用数——重灌不走该口，改事件三连证）；事件断言队列残留
  S2 DocumentLoaded → 排空先行（批⑧(85) 同族纪律：断言前清场）。防线 = 对齐批② S6
  口径（排空 + 恰 N）。
- **坑④-2 批③ 坑③-4 操作面复踩**：手跑 --smoke-td 漏 LEMON_TD_CODEX_STRESS=500 →
  sink 恒零假红；补 env 全绿（隔离手跑照抄回归步命令行）。
- **坑④-3 手跑 uirml 传错 --script 程序集**：TestScript.dll 才含 UiProbeBehaviour
  （Lemon.SDK.dll = 纯 SDK 面）→ "脚本类型未注册" 全链假红；手跑单步 = 复制脚本行。
- **坑④-4 lemon-game locale 表寻址初版走 AssetIndex 假空**：模板拷贝 manifest 不含
  新文件（索引 = manifest 快照面）→ 改盘上直读（Tables/tables 两变体）——rcss/rml/
  tab 文件面本不依赖 manifest。
- **kit zh 行 = 现役文本逐字**：模板冒烟零漂移、既有断言零迁移（本批迁移清单 = 空）。
- smoke-uiloc 修完断言后三连绿；--validate 验证层零报告。
- **验收修正（编排方 review 回环）**：TD 表目录统一小写——初稿大写
  `Assets/Tables/` 改名 `Assets/tables/`（vs 既有 tracked 约定单源）；
  TdTemplateGen 写盘路径/向导拷贝目的地/喂表路径串（GameEntry 变体序 +
  FindByPathFold 实参）/文档四面（06-Asset/DevLog/批文件/WIP）同步订正；
  复跑受影响四步全绿（td regen 逐字节 / smoke-td 带 env / smoke-uiloc /
  smoke-uikit——见 DevLog §7）。
- 06-Asset §9 落地注落账；M10.md Status 勾销；DevLog 条目建。
