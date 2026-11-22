# M10 批④ —— 游戏文本本地化（{{tr:key}} + .tab locale 表 + SetLocale op）机器面收官

- 日期：2026-11-23（当日开批当日收官；[批文件](../Plans/M10/2026-11-23-b4-localization.md)）
- 段位：M10 UiDx 批④（D6 = [ADR-023](../ADR/ADR-023-M10-UiDx-Binding-Preview-Localization.md) 权威文本；b0 §3.4 提案 + §5 测试计划兑现）

## 1. 交付物

- **引擎面（op 尾加 + 装载钩子）**：`UiBridge.h` UiOpType 尾加 `SetLocale`（=10，全局 op
  无 doc 目标，strCount=1）；`UiSubsystem` locale 表镜像（`SetLocaleTable(rows)` 列契约
  校验/重复 key warn/成功重灌全文档）+ `SetLocale`（同值 no-op/未知语言 WARN 保持/切换
  重灌）+ `{{tr:key}}` 装载期替换（`ApplyTranslations`——与批② BuildBinds 同区两遍，
  Load{FromMemory,FromFile}/ReloadDoc 三钩点，只动 `#text` 节点、无 `tr:` 前缀不碰、
  ui-template 子树不跳过）+ 探针 `Locale()/TrMissCount()`（唯一缺 key 计数，与 warn
  恰一次同闸）。
- **SDK 面（vtable 63 零新增）**：`GameUI.cs` op 镜像 + `UI.SetLocale`（DedupSkip 族）+
  strCount switch；`Localization.cs`（新）——`SetTable(guidHex)` 复用 Lemon.Table 既有
  导出拉全表进托管镜像 / `SetLocale(l)` 换列重拉 + op / `Tr(key)` 缺 key warn 恰一次
  回退 key；`Lemon.Entry` Exports/DomainManager 两处 ResetWarnTables 随局/随域清。
- **宿主喂表**：编辑器 `RefreshLocaleRegistry`（hash 门 + Play 快照门；挂
  OpenProjectPipeline 尾 + RescanAssets 尾）；lemon-game 启动期盘上直读（两目录大小写
  变体；不经 AssetIndex——见坑④-4）。
- **模板走表**：kit 四文档（main/pause/dialog/items）+ vs 五文档（main/cards/settings/
  results/loading）+ TD 四文档（td-build/td-codex/td-defeat/td-victory）静态文本
  `{{tr:kit.*/vs.*/td.*}}`；vs/TD 生成器出 locale.tab（zh 行 = 现役文本逐字）+ 同轮
  regen 入库；向导 blank+kit 随装 `Shared/UiKit/Tables/locale.tab` → `Assets/tables/`。
- **顺手收（批③ 遗留）**：uikit.rcss token 区 +`--c-hover`/`--c-active`，组件区 4 处
  hover/active 裸 hex → var()（头注释结构不动——坑③-1 纪律）。
- **回归**：`--smoke-uiloc`（31 断言：列契约三档/token 替换/SetLocale 重灌正向/缺 key
  恰一次/同值去重/未知语言保持/零表回退/zh 闭环）；smoke-uikit 27→28（btn-start 走表
  正向探针 = 编辑器喂表 + kit 走表联动）；回归 full **45→46**（步序 smoke-uipreview 后、
  td-template regen 前——UI 域聚簇）。

## 2. 门禁实测数字

| 门禁 | 结果 |
|---|---|
| 构建 | 零新增警告（C# CS8604×4 = HEAD 既有——批② s_lastSent 传参形态，git 实证非本批引入；ld duplicate-lib = 既有） |
| 回归 full | **46/46**（+smoke-uiloc；template-chain/game-smoke/pkg 族/td-template regen 逐字节/smoke-td 全绿） |
| smoke-uiloc | **31 断言** => OK（无 Play 无像素——DOM 探针） |
| smoke-uikit | **28 断言** => OK（27→28，+btn-start 走表联动） |
| ctest | 4/4 |
| script-tests | **2122 持平**（D-7：不加探针行为体——Localization.Tr 验收 = smoke-uiloc 端到端 + smoke-uikit 联动） |
| 单测 | **35,903 持平**（floor 35800） |
| vtable | **63 零新增**（`NativeApiVtable` 函数指针 grep 实证 63；op 尾加走 arena 不触导出面） |
| 金回放三档 | sim-st `replay=PASS mismatches=0` / sim-mt `replay=PASS mismatches=0` / script `bench-script PASS`——零重录 |
| bench-survivor | fps=**87**（门禁 ≥65） |

## 3. 设计 D-点落定摘要（批文件 §3 全文）

- **D-1 列约定**：`key,text_zh,text_en`（b0 钉板）；多语言 = 尾加列 `text_<locale>`；
  缺 key 列/零 text_* 列 = 整表拒红字；重复 key warn 首行胜；空格 = 视同缺 key（不跨列
  pivot）。表路径 = `Assets/tables/locale.tab`（小写 = vs 既有 tracked 约定单源；
  AnimEventRegistry 先例）。
- **D-2 数据通路**：C++ = UiSubsystem 自持镜像 host 喂（编辑器 hash 门两拍位 + lemon-game
  启动直读；不走 World::Tables()——Edit 期无 play cache 且 UiSubsystem 不依赖 ECS）；
  C# = 复用 Lemon.Table 既有导出（vtable 零新增）。
- **D-3 替换钩点**：BuildBinds 同区两遍（节点面不相交——tr 只动 #text、bind 只动属性）；
  ui-template 子树不跳过（原型静态文本随克隆行生效）；热重载/重灌 = ReloadDoc 从源重
  解析天然重替换，零额外钩点。
- **D-4 去重**：C# DedupSkip + 引擎同值 no-op 双保险；SetLocale = 全局 op 在 ApplyOps
  循环头先于 doc 解析拦截。
- **D-5 走表范围**：文档静态文本全量；动态值面（HUD 格式串/统计行/SetItems 行块/TD
  三 span）不走表（冒烟 sscanf 契约逐字钉定 + 运行时数据面）；品牌名不入表；
  key = `<命名空间>.<语义>`。
- **D-6 kit 走表 + 零表语义**：kit 文本 token 化（vs pause.rml = kit 逐字节约束保持）；
  零表回退 = token 原样保留；向导随 kit 拷 Tables/locale.tab（落 `Assets/tables/`）。
- **D-7 Localization.Tr 验收通路**：不加 script-tests 探针行为体（typeId 36 / 注册计数
  两处不动）——Tr = Lemon.Table 既有面字典包装；机器证 = smoke-uiloc 引擎全链 +
  smoke-uikit 喂表联动。
- **D-8 uikit.rcss token 化**：`--c-hover`/`--c-active` 并入既有色板板块，4 处 var()。
- **D-9 回归步位**：smoke-uipreview 后、td-template regen 前；full 45→46。

## 4. 实现期坑（全量归档）

- **坑④-1 smoke-uiloc 首版两条断言自身错**：① `DocumentLoadCount` 探针语义 =
  Load{FromMemory,FromFile} 调用数，ReloadDoc 重灌**不走该口**（+0）——"重灌装载 +1"
  断言删（事件三连已证重灌）；② 事件三连断言队列残留 S2 的 DocumentLoaded（装载信号
  恰 1）→ 排空先行（批⑧(85)"共享域残留断言按目标过滤"同族：**断言前清场**纪律）。
  防线 = 断言写法对齐批② S6 口径（排空 + 恰 N）。
- **坑④-2 批③ 坑③-4 操作面复踩**：手跑 `--smoke-td` 漏 `LEMON_TD_CODEX_STRESS=500`
  → sink 计数全零（waves n=0 假象）+ 游戏本体照常 → 假红；补 env 三步 A/B 全绿
  （批③ 已记"回归脚本内含"——本次为手跑漏 env，记录以警：**隔离手跑照抄回归步命令行**）。
- **坑④-3 手跑 `--smoke-uirml` 传错 `--script` 程序集**：`Lemon.SDK.dll` ≠ `TestScript.dll`
  （UiProbeBehaviour 在 TestScript）→ "脚本类型未注册（跳过）" 全链假红（textBAD/
  ev=c-1r-1）；照抄回归脚本行（`SDK="${BUILD}/Scripting/dotnet/TestScript.dll"`）全绿。
  教训：手跑单步 = 复制脚本行，不手拼参数。
- **坑④-4 lemon-game locale 表寻址初版走 AssetIndex 假空**：模板拷贝的
  `.lemon/manifest.json` 不含新文件（索引 = manifest 快照面，game 不重扫）→"无 locale 表"
  → 全 token 回退 + 逐 key warn。修法 = **盘上直读**（`Assets/Tables|tables/locale.tab`
  两变体）——rcss/rml/tab 文件面本就不依赖 manifest（RmlUi JoinPath 直通文件系统）。
  同族教训：走 index 的前提是"资产已被 manifest 收录"。
- **kit zh 行 = 现役文本逐字**：模板冒烟（smoke-uikit/template/td）在 zh 缺省 locale 下
  零视觉漂移、零探针迁移——本批**既有断言迁移清单 = 空**（唯一文本探针动作 = smoke-uikit
  新增 1 条正向断言）。
- 首跑即绿：smoke-uiloc 修完断言后三连绿；--validate 验证层零报告（ui/渲染改动纪律）。

## 5. 文档落账

- 06-Asset §9 本地化落地注（.tab locale 列约定 + 回退语义 + kit 零表语义 + 分发三径）。
- M10.md Status 头补 ④ 收官；WIP.md 当前态改写；批文件勾销。

## 6. 敞口与建议

- `Localization.SetLocale` 托管镜像换列 = 全表重拉（Table 面逐格取）——低频操作可接受；
  批量面（TableRows 一次拉整块）若成热点另批。
- kit 控制器缺省推值（"击杀 0" 等）为动态值面未走表——kit 消费者要本地化 HUD 缺省值时
  在覆写侧用 `Localization.Tr` 组装（SDK 面已就位）。
- 手柄导航（D9）/行内绑定（D4 后置）维持登记不变。

## 7. 验收修正（2026-11-23，编排方 review 后回环）

- **TD 表目录统一小写**：初稿 TD 模板新建大写 `Assets/Tables/`（vs 既有 tracked 约定
  = 小写 `Assets/tables/`——balance/upgrades/weapons.tab 均在此）→ 跨模板目录命名
  统一回小写：`Templates/tower-defense/Assets/Tables/` 改名 `Assets/tables/`（locale.tab
  + meta 随迁）；`TdTemplateGen.cpp` 写盘路径同步（生成源改动同轮 regen，全树 diff
  逐字节复验）；向导 blank+kit 拷贝目的地同步 `Assets/tables/`（kit 源树内
  `Shared/UiKit/Tables/` 为 kit 自有子目录布局，保留原样）。
- **引用面 grep 对账**：`Engine/Entry/GameEntry.cpp` 双变体读序改小写优先（注释改
  "约定 = 小写单源，大写仅折迭容忍"）；`EditorAppUiBridge.cpp` FindByPathFold 实参、
  `EditorApp.h` 注释、06-Asset §9 约定/分发行、批文件（分解表 GameEntry 行 + D-1 +
  D-6）、本 DevLog 三处路径串——全部订正为小写口径。smoke 无路径串断言（smoke-uikit
  不钉 Tables 路径）。
- **修正后复跑（受影响面，最终二进制）**：td-template regen 逐字节 ✓（小写 tables/ 全树
  diff 同源）/ smoke-td `=> PASS`（LEMON_TD_CODEX_STRESS=500 契约带：waves n=10/
  towers 9/9/codex 505/505/victory YES，codexFrame=20.12ms）/ smoke-uiloc **31 断言**
  => OK / smoke-uikit **28 断言** => OK（向导安装日志随改小写）——四步全绿。
- 全量回归（full 46 步）由编排方提交前统一复跑（本修正面 = TD 目录命名 + 喂表路径串，
  四受影响步已单独复验绿）。
