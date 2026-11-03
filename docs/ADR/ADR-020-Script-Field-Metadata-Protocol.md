# ADR-020：M8.5 C# 脚本字段元数据协议——影子值袋 + manifest 导出 + 双态读写

- 日期：2026-10-18（M8.5 批⓪ 设计定形）
- 状态：已定形（机器面，随 M8.5 批⓪ 落账）；**拍板项 D1–D8 待用户追认**——追认点 = 批①（代码批）开工前，纯文档批不阻塞。立项与执行序 = 用户拍板（2026-10-14 立项 / 2026-10-17 排序 / 2026-10-18 开工，[DevLog](../DevLog/2026-10-14-new-script-flow-and-m85-registration.md)）。
- 影响：[04-CSharp-Scripting](../EngineDesign/04-CSharp-Scripting.md) §2.1（注记）、[05-Editor](../EngineDesign/05-Editor.md) §5（C# 脚本 Inspector 行）、[06-Asset-Pipeline](../EngineDesign/06-Asset-Pipeline-Out-of-Box.md) §1（③ 注记）、[08-Development-Roadmap](../EngineDesign/08-Development-Roadmap.md) §0 M8.5 行、[M8.5.md](../Plans/M8.5/M8.5.md)（批次拆解总览）、[ADR-018](./ADR-018-Script-Boundary-Vtable-Split-Placeholder.md)（槽位记账对表）

## 背景

1. **M8.5 立项口径**（2026-10-14 用户实报"脚本不能引用 prefab 等资源"→ 三分法 A/②/③）：② 脚本字段 Inspector 化（`[ShowInInspector]` 元数据通道 + vtable 扩展 + 类型族双向 marshal + 场景 `scripts[].fields` 序列化 + Undo 属性轨 + 热重载保值——05 §5 既定设计文字，当前零实现）＋ ③ 资产引用字段（AssetRef + 对象选择器 + 手填 GUID 收口）。**字段元数据协议 = 协议级拍板需 ADR**（立项 DevLog §3 原文）。
2. **C# 字段今天对 C++ 完全不可见**：Inspector 脚本段 = 手绘槽数组（类型 combo / guid tooltip / × 移除，`Editor/Panels/InspectorPanel.cpp:905-980`），无任何实例字段编辑面；场景 `scripts[]` 条目只有 `{"guid": <u64>, "class": "<类名>"}`（`Engine/Serialization/SceneArchive.cpp:184-192`）。ADR-011 D1"Play 改动不回灌"三条理由之首即"ScriptBox 托管态（C# 字段无法序列化）"——本协议直接拆掉该前提的数据面一半（另一半 = 回灌决策本身，维持 Non-goal）。
3. **实例生命周期事实（本协议的定形支点）**：C# 活体实例只存在于 Play 世界（编辑器 `EnterPlay` → `ResolvePlayScripts` 按名装配，`Editor/EditorContext.cpp:403-420`；`ExitPlay` 整世界丢弃，:849-886），**编辑态没有任何 C# 实例**。⇒ 编辑态的"脚本字段值"无处安放在托管侧，必须有 C++ 侧宿主——这决定了协议的核心形态（M4 影子值袋）。
4. **边界纪律与余量**：vtable 60 槽（`Engine/Scripting/ScriptHost.h:56-203` ↔ `Lemon.SDK/NativeApi.cs:13-86` 逐字节镜像）；新槽三件套惯例 = 表尾追加 + register2 尺寸握手 + SDK 判空降级（`NativeApi.cs:104-136`，`LegacyFrozenBytes=288` 冻结区）；ADR-018 拆表触发线 = 槽位 ≥72，**余量 12**。UCO 导出可从编辑器主线程直调（`dmReload_`/`behavioursListFn_` 先例，`ScriptHost.cpp:871/:1156-1168`）；域内执行统一经 `DomainManager.Post` 投递域线程（`DomainManager.cs:76-83`）；UCO 未捕获异常 = 整进程 abort，全部导出必须 try/catch（`Exports.cs:52-54` 纪律）。
5. **三份现成药方先例**：① 自报表拉取 = `lemon_behaviours_list`（UTF-8 '\n' 分隔，cap 不足倍增重试，`ScriptHost.cpp:1151-1178` / `Exports.cs:252-266`）；② 按名寻址 = `tweenTo` 把 C# 传来的字段名字符串在 C++ 注册表上解析（`TweenTable.cpp:93-108`）；③ 跨域值迁移 = StateBag（键 `(类名, 实体id)`，值白名单 = 基元/enum/Vec2，string 只能当键，`Behaviours.cs:68-69` / `StateBag.cs:34-39`）。
6. **注册契约（不可破坏）**：typeId = `GameMain.Configure` 注册序、跨帧稳定（`Behaviours.cs:107-144`）；className = 持久键（24B 截断，`ScriptBox.h:28-33`）；同实体同类型唯一（04 §3.2 三入口闸）；装配 = `lemon_scripts_attach` 内"构造 + Awake/OnEnable"一次完成——字段值要在 Awake 可见就必须进装配通路（M5）。
7. **GUID 体系事实**：guid = u64 全宽唯一、`.meta` 随文件走 = 真源（`AssetDatabase.cpp:292-343`）；运行时按低 32 位建表的五类 = Prefab/Clip/AnimSet/Controller/Table（`AssetDatabase.cpp:261-274`）；spriteId 是 manifest 独立稳定号**非**位截断（`SpriteRefs.h` 解析映射）。手填痛点实证 = svr-test `GuidLow32` 两份实现不同的拷贝（`PlayerBehaviour.cs:368-370` / `WaveTableLoader.cs:62-66`）+ RedVsBlue 硬编码低 32 位常量（`RedVsBlue.cs:42-44`）——③ 的直接收口对象。
8. **编辑器设施现状**：字段控件分派 = hint 优先、FieldType 兜底（`InspectorPanel.cpp:479-762`，FieldType 14 值 `ComponentRegistry.h:18-33` + FieldHint 位集 :47-62 + FieldEditorMeta 平行表 :70-76）；u64 资产槽家族 = `DrawGuidSlot`（combo/拖入/清空三口，`InspectorPanel.cpp:361-413`）+ sprite 双写槽（:224-296）；Undo 属性轨 = 组件级字节快照 + `IsItemDeactivated` 合并（:1493-1512），Play 中禁用（`EditorContext.cpp:918`）。prefab 字段级 override 蓝标未实现（M4 砍单候补 #1 遗留）——本协议不依赖它。
9. **ScriptBox 不入 ComponentRegistry 的先例理由**（`ScriptBox.h:3-8`）：桥运行时态入注册表会进 StateHash/序列化，破坏回放与 `.scene` 语义。影子值袋沿用同一判定（M4）。

## 决策

### M1 三层数据模型：声明 / 元数据 / 值（协议总纲）

```
L1 声明（C# 源码）   [ShowInInspector] + 特性族（[Range]/[Tooltip]/[Asset]）——只认 public 实例字段
L2 元数据（导出缓存） 注册期反射 → manifest JSON blob 一次性拉取 → C++ 按 className 缓存
L3 值（双态两份）     Edit 态 = C++ 影子值袋（Scene 侧，序列化事实源）
                      Play 态 = C# 活体实例（经 get/set 桥读写）
                      EnterPlay = 袋 --attach_ex--> 实例（Awake 前落值）
```

- C++ 侧对 C# 字段的全部知识 = L2 manifest（反射永远留在 C# 侧，C++ 不解析 .cs、不做托管反射）——"批量 API + 事件队列"两通道纪律不破：manifest 是一次性批量拉取，get/set 是编辑器特权低频通道。
- L3 双态是背景 3 的直接推论：编辑态没有实例，值只能住 C++；Play 态值住实例，编辑走桥。两份值以 EnterPlay 灌装 + ExitPlay 丢弃为唯一同步点（ADR-011 语义不变）。

### M2 声明面与类型族

- **`[ShowInInspector]`（opt-in）**：仅 public 实例字段（可写）；static/const/property/只读字段 = 注册期红字拒绝（响亮文化）。修饰特性族 v1 = `[Range(min,max)]` / `[Tooltip(string)]` / `[Asset(AssetKind.X)]`（锁资产选择器类别）——命名与 Unity 同名同义（ADR-009 心智对齐）。
- **类型族封闭 10 kind**（v1）：`bool / int32 / uint32 / float / double / string / enum / vec2 / color / assetRef`。与 C++ 侧控件表的对位：bool↔Bool、int32↔Int32、uint32↔UInt32、float↔Float、double↔Double、vec2↔Vec2、color↔UInt32+ColorHex、enum↔Int32+Enum（enumNames 来自 manifest）、string↔Blob24 同类（宽度不封顶）、assetRef↔u64 槽家族。**类型族外字段带 `[ShowInInspector]` = 注册期红字拒**（如 List/自定义 class/Vec3）——封闭集是 marshal 与序列化的契约面，静默跳过会制造"改了没存上"的暗坑。
- 字段名上限 63 字节（超长红字拒）——`className[24]` 截断教训（`ScriptBox.h:3-8` 注）的前置防线。

### M3 元数据导出通道：manifest JSON blob 一次性拉取

- **vtable +1 槽** `lemon_script_fields_manifest(char* buf, uint32 cap) -> int32`：C# 侧在 `Behaviours.Register<T>` 时顺带反射 `[ShowInInspector]` 字段（注册期一次性，与 LifecycleBits 同点位 `Behaviours.cs:110-124`），导出 UTF-8 JSON；返回值 = 需求字节数（cap 不足时），宿主倍增重试（`lemon_behaviours_list` 同款，`ScriptHost.cpp:1159-1168`）。
- manifest 形态（v1，schemaVersion 字段在头）：

```json
{"schemaVersion":1,"types":[
  {"name":"TowerBrain","fields":[
    {"name":"damage","kind":"float","range":[0,5000]},
    {"name":"targetMode","kind":"enum","enum":["First","Strong","Close"]},
    {"name":"blade","kind":"assetRef","assetKind":"prefab"},
    {"name":"label","kind":"string","tip":"HUD 显示名"}]}]}
```

- **C++ 缓存键 = className**（持久键；typeId 注册序会漂移，只作交叉校验）。失效点位与 `behaviourNames_` 完全同处：`LoadUserAssembly`（`ScriptHost.cpp:834`）与热重载成功后（:880）——单点失效，杜绝双缓存漂移。
- 未知 kind（未来 SDK 配旧编辑器）= 该字段跳过 + warn once；旧编辑器配新 SDK = 槽位判空降级（既有模式）。

### M4 编辑态影子值袋（协议基石）

- **宿主 = `scripting::ScriptFieldBag`**：普通组件挂 Scene 层、**不入 ComponentRegistry**——ScriptBox 同款理由与先例（背景 9），不进 StateHash/不进注册表序列化，由 SceneArchive 手写段照护。键 = (实体, className)（同类型唯一 ⇒ 无歧义；槽序只影响展示）。
- **袋的存储形态 = `scripts[].fields` JSON 对象原文 + 惰性解析缓存**：单一事实源是 JSON 本身。装载零丢失（当前代码不认识的字段——改名期、未来版本字段——原文保留在档里，改名回来即复活）；lemon-game 纯穿透（不需要解析，见 M5）；编辑器按需解析成值缓存供 Inspector/Undo 消费，改值写穿回 JSON。
- **序列化**：`WriteEntity` 的 scripts 循环（`SceneArchive.cpp:184-192`）按袋追加 `"fields": {name: value, ...}`；值形态对齐 C++ 组件字段惯例（数字/bool/字符串/vec2 = `[x,y]`/color = u32；assetRef = `{"guid":"<16位hex>","kind":"prefab"}`，hex 形态与 .meta/`GuidToHex` 惯例一致，#88 恰 16 位校验同款）。读入存袋（原文保留）。**无 fields 键 = 全默认**（旧档零漂移）；schemaVersion 维持 2（纯增量键，读侧对未知键既有宽容度）；prefab 的 scripts[] 经 `SaveEntityTree` 共用 `WriteEntity` 自动同构。
- **EnterPlay**：`ResolvePlayScripts` 装配逐槽改走 attach_ex，fields 参数 = 袋内 JSON 原文；**ExitPlay**：Play 实例照旧整世界丢弃，袋原样——Stop 后编辑场景逐字节等值验收（`EditorContext.cpp:877`）不受影响（fields 序列化出自袋，与 Play 期实例改动无关）。

### M5 边界读写与装载应用

- **vtable +1 槽 `lemon_scripts_attach_ex(entity, className, fieldsJson) -> int32`**：分段构造 = 实例化 → JSON 反序列化落值（未知字段/类型错 = warn + 丢弃计数，StateBag 容错同款）→ Awake/OnEnable。**旧 `lemon_scripts_attach` 冻结不动**（既有消费者零扰动）；空/null fieldsJson = 与旧槽逐位等价（no-op 断言进 script-tests——装载序行为不变的机械证）。消费者 = 编辑器 EnterPlay（袋）、lemon-game 场景装载（scene JSON 原文穿透——引擎侧零 C# 字段知识）、Play 中新挂脚本（manifest 默认值）、`PrefabCache` 树装载（prefab JSON，覆盖"塔属性 = prefab + 脚本字段"作者路径）。
- **vtable +2 槽（Play 态读写）**：`lemon_script_field_get(entity, cls, field, uint8* out, uint32 cap) -> int32` 与 `lemon_script_field_set(entity, cls, field, const uint8* in, uint32 size) -> bool`。寻址 = (entity, className, fieldName) 三元组（tweenTo 按名寻址先例，背景 5-②）；不用 typeId（漂移）、不用 GCHandle（桥私有态）。
- **值形态 = 24B 定宽 POD 变体** `ScriptFieldValueC{ int32 kind; uint32 aux; union { double num; struct{float x,y;} v2; uint64_t u; } }`（`SceneInfoC` 同款固定 blittable 先例，C# 侧镜像 + 布局自报可选）。string 走两段式：get 传 cap=0 返回需求字节数再取缓冲（`saveGet/saveGetLen` 语义折叠进同槽）；set 入参指针+长度，4096B 钳制。
- **执行模型**：UCO 导出全 try/catch + `DomainManager.Post` 投递域线程 + 阻塞取果（`dmReload_` 同款）；仅编辑器帧间调用（ImGui 绘制天然在 tick 后，与 TickBatch 窗口无交叠）。频率护栏 = 选中实体 Inspector 绘制 + Undo 恢复（Play 禁用）+ Play 态编辑——编辑器特权低频通道，万级实体场景零触发，与 sim 热路径无关。

### M6 编辑器集成面（② 的消费端 + ③ 的收口）

- **Inspector 绘制 = 值穿梭 + DrawField 分派复用**：脚本槽下展开字段表（05 §5"C# 组件与 C++ 组件体验一致"承诺的兑现形态）——每字段 get 进本地变体（Edit = 袋值缓存，Play = field_get 桥）→ 按 manifest kind/hint 走 `DrawField` 同族分派（Range/Enum/ColorHex/Degree 等 hint 全部直接复用）→ `IsItemDeactivated` 结束沿写回（Edit 写袋 + dirty，Play 调 field_set）。控件结束沿语义与 C++ 组件完全同构（`InspectorPanel.cpp:1493-1512` 采集机制原样接入）。
- **Undo**：脚本槽级 before/after（袋 JSON 原文快照，idleSnaps_ 同机制），apply = 写回袋 + 重解析；Play 中禁用照旧（`PushPropertyUndo` 首行守卫不变）。
- **assetRef 字段 = `DrawGuidSlot` 家族 kind 过滤版**：combo（按 assetKind 过滤全列 + relPath 反查）/ AssetBrowser 拖入（`AssetDragPayload.kind` 按类目匹配）/ 右键清空三口；值 = u64 全量 guid（16-hex 显示）。
- **热重载保值**：Edit 态 = 袋按 className 存活（typeId 刷新既有）+ manifest 重导后字段对账 warn（漂移字段保留在 JSON 原文里）；Play 态 = `CaptureForHotReload` 反射扫 `[ShowInInspector]` 字段自动入 StateBag 保留键前缀 `__f:<name>`（白名单 kind：bool/int32/uint32/float/double/enum/vec2/assetRef——AssetRef 是 SDK 常驻 ALC struct，Vec2 同款可迁移；string 不可迁移维持 StateBag 限制，文档红字）；用户 `OnHotReloadOut` 显式键优先，自动捕获不覆盖。
- **③ SDK 消费面**：`Lemon.AssetRef{ ulong Guid; AssetKind Kind }`（readonly struct，0 = 空）+ `Instantiate.Prefab(in AssetRef, …)` / `Audio.Play(in AssetRef, …)` GUID 重载（低 32 位换算收进 SDK，用户代码零 `GuidLow32` 拷贝）；svr-test 手填族迁移 = 消费批（`PlayerBehaviour.cs:99-104/:368-370`、`RedVsBlue.cs:42-44`）。C++ 组件侧同族（Spawner.prefabId/Shooter.projectileId 的槽控件化 = DrawClipSlot 同构的 prefab 槽，字段仍是 u32 低 32 位口径）为纯编辑器件，随批④ 落地、协议无新决策。

### 拍板项 D1–D8（待追认）

| # | 决策 | 取舍理由（被否方案） |
|---|---|---|
| D1 | **opt-in `[ShowInInspector]`**（05 §5 既定文字确认） | C# 字段多为运行态（累加器/计时器），Unity 式 public 全收会把状态漏进场景档；opt-in 逼作者声明"这是配置" |
| D2 | **manifest = 一次性 JSON blob 拉取** | 批量精神 + 反射留 C#；否掉逐字段描述槽（N×P/Invoke）、C++ 解析 .cs（脆）、Source Generator 生成静态表（后续优化，同 JSON 形态前向兼容） |
| D3 | **编辑态值宿主 = C++ 影子值袋** | 编辑态无实例（背景 3）；否掉编辑态养休眠实例（改 Awake 时序、破"实例每局全新"语义） |
| D4 | **序列化全量写**（manifest 全字段都写，非差分默认） | 与 C++ 组件全量口径一致（`SceneArchive.cpp:166-182`）；差分优化留 v2 且届时需新决策（缺键语义会变） |
| D5 | **attach_ex = Awake 前落值**（Unity 语义） | 否掉 attach 后补写（Awake 读到默认值 = 作者面暗坑，TD 塔属性首当其冲） |
| D6 | **string 字段 v1 支持**（get 两段式） | 消费者可见（塔名/HUD 文案）；热重载不保 string（StateBag 限制维持，红字文档） |
| D7 | **AssetRef = {Guid, Kind} 双字段**（值内含 kind） | 运行时 SDK 路由需要 kind（`Instantiate.Prefab(AssetRef)` 无法从裸 guid 判类目）；`[Asset(Kind)]` 只锁编辑器选择器过滤，双保险不一致 = 装载 warn 采 manifest |
| D8 | **vtable 预算 +4 槽（60→64），弹性上限 +2** | manifest/attach_ex/get/set 四槽够闭协议；≤66 距 ADR-018 触发线 72 仍余 6；实现期若超预算 = 回本 ADR 勘误注，不静默加槽 |

## 后果与风险

- **正面**：C#/C++ 组件 Inspector 体验一致（05 §5 承诺兑现）；`scripts[].fields` 让脚本组件第一次有了数据面持久化；ADR-011 D1"无法序列化"前提失效——回灌（Play 改动回写袋）未来可低成本重评（本 ADR 不动 ADR-011 结论）；TD 模板"塔属性 = prefab + 脚本字段"作者路径（M8.5 出口验收载体）数据面铺通。
- **金回放预期**：旧档无 fields = attach_ex 空参数与旧槽逐位等价（M5 no-op 断言）⇒ **三档零重录**；编辑器侧袋写入不进 sim 输入面。若 script 档（m8b1）出现行为漂移 = 实现缺陷回查，不是预期变更。
- **风险与防线**：manifest/袋双缓存漂移 → 单点失效（与 behaviourNames_ 同点位）+ 装载期字段对账 warn（script-tests 断言）；attach_ex 的 JSON 解析进 Awake 关键路径 → 装载期一次性低频，预算 = 场景装载耗时不增可感（批② 回归计时）；槽位逼近触发线 → D8 记账 + 超预算回 ADR；字段改名丢值 → JSON 原文保留策略（M4）+ 对账 warn，作者可改名回来。
- **测试面**（09 §6 script-tests 扩展，批① 起逐批落）：manifest 导出对账 / POD roundtrip / attach_ex 时序探针（Awake 读到已落值）/ 空 fields 等价 / 旧档兼容（无 fields 档装载哈希不变）/ 热重载保值（白名单内全 kind + string 丢弃计数）/ Undo roundtrip。vtable 镜像 = `HandshakeSelfTest` 既有自检覆盖。

## Non-goals

- property/private/static 字段、字段数组/List、嵌套 `[Serializable]` 自定义 struct——封闭类型族的 v1 红线（M2），放开 = 新决策。
- 每实体同类型多实例（04 §3.2"落地时再评估放开"——本 ADR **维持同类型唯一**：值袋键 (实体, className) 与 StateBag 键 (类名, 实体) 都以唯一性为前提，放开需连带两处键设计，非顺手项）。
- prefab 字段级 override 蓝标（M4 砍单候补 #1 遗留，独立债，不随本段）。
- Play 改动回灌（ADR-011 维持；本 ADR 只拆数据面前提，决策面留待真需求）。
- Source Generator manifest（后续优化，D2 前向兼容）；`.asset` 数据资产绑定脚本类（ADR-012 配置表双轨已盖数据面）。
- 脚本资产（.cs）guid 化与拖拽挂载（06 §1 登记，随 M8.5 ③ 编辑器批，非本协议面）。

## 关联

- [ADR-009](./ADR-009-Prowl2D-Blueprint-and-Unity-API-Alignment.md)（Unity 心智对齐基调）/ [ADR-010](./ADR-010-M3-Scope-Thread-RNG.md)（域线程模型 + 热重载 A 线）/ [ADR-011](./ADR-011-Play-Mode-Tweak-Disposition.md)（Play 处置语义）/ [ADR-012](./ADR-012-Config-Table-Dual-Track.md)（数据面双轨边界）/ [ADR-013](./ADR-013-Anim-Control-Layer-And-Asset-Family.md)（资产族 guid 槽先例）/ [ADR-018](./ADR-018-Script-Boundary-Vtable-Split-Placeholder.md)（槽位触发线对表）
- 04 §2.1/§3.2/§3.3、05 §5、06 §1–§2、08 §0 M8.5 行；[M8.5.md](../Plans/M8.5/M8.5.md)（批次拆解）

## 追记（批① 实现期勘误，2026-10-18）

- **勘误 1（机制向，重要）**：M5/D8 原文"vtable 尾加 4 槽（60→64）"**方向标反**——`NativeApiVtable` 是 C#→C++ 调用方向的表（SDK 调引擎函数）；本协议四函数（manifest 导出 / field_get / field_set / attach_ex）均为 **C++ 调 C#**，正确机制 = **UCO 导出族**（`Lemon.Entry/Exports.cs` 导出 + ScriptHost 经 `GetExport` 解析函数指针，`lemon_behaviours_list`/`lemon_scripts_attach` 同款先例）。**vtable 槽数维持 60 不变**——ADR-018 触发线余量不减，D8 预算语义修订为"UCO 导出 +4"。已随批① 落地（[批文件](../Plans/M8.5/2026-10-18-b1-channel-foundation.md) §4 偏差对照）。
- **勘误 2（规格微调）**：M5 "24B 定宽 POD 变体"实为 **16B**（kind 4 + aux 4 + 8B union；`ScriptFieldValueC`，两侧 static_assert/显式布局钉死）。契约语义不变。
- **实现口径细化（非勘误）**："类型族外红字拒" = 拒**字段**不拒类型（红字 + 不入 manifest，游戏照跑）；manifest 字段序 = MetadataToken（声明序确定化）；C# 枚举显式值须 0..n-1 连续（值 = 名表下标约定）；color 的 C# 表示 = `Lemon.Color` struct（u32 ABGR，类型驱动免第 5 attribute）；attach_ex 的 JSON 容错 = warn + 丢字段计数 + 实例照常挂载。
- **D1–D8 追认**：用户 2026-10-18"继续开工批①"（开工门 = 追认）+ D3/D5 点名复核后按原案继续——追认生效。

## 追记（批② 实现期口径，2026-11-02）

- **追记 3（M4"原文保留"的精确语义）**：袋内 `fields` 原文 = 读档时 `Json::dump()` 的**规范化**文本（键序 = nlohmann 默认 `std::map` 升序），不是文件字节原文。保留的是**键集合**（未知键/改名期键/未来 kind 全存），不保留空白与键序。收益 = `Save→Load→Save` 是不动点——`ExitPlay` 的"Stop 后逐字节等值"验收（`EditorContext.cpp:877`）直接依赖该性质；代价 = 手写档首次保存会被规范化（一次性 diff，非往返漂移）。
- **追记 4（非注册表组件的拷贝责任）**：异步换场 `SceneSwitcher::IntegrateStaged` 走注册表元数据 memcpy + ScriptBox 特例，**袋必须并列补一条特例**（否则异步换场丢字段而同步换场正常 = 双路径不一致，最难查的一类缺陷）。凡"非注册表组件"新增一件，此处即新增一条拷贝。
- **批② 敞口**：`World::SpawnPrefab`（Spawner/Shooter/WaveDirector 刷怪工厂）只实例化不解析脚本（`PrefabCache.h` 头注既有口径）——prefab 上的脚本槽 `typeId` 恒 -1，袋有值也无消费者。"塔属性 = prefab + 脚本字段"要跑通刷怪路径需"工厂出生即解析脚本"（= spawn 语义决策：引擎工厂是否持 ScriptHost），登记 M8.5 批⑥ TD 预演时拍板，批② 不改（改 = 既有行为与金回放面变动）。

## 追记（评审批⑪ 增订，2026-11-03）

M8.5 全面评审（[报告](../Reports/2026-11-03-m85-code-review.md) 批⑪，公共 API 变更批）对本协议面的增订：

- **StateBag enum 剔除（#22）**：本 ADR 背景第 3 条原记录"值白名单 = 基元/enum/Vec2"
  与批⑤ 自动保值口径（enum 转 long）矛盾——enum 装箱值类型来自旧域 ⇒ pin 旧 ALC
  且新域 `raw is not T` 必失败，`Set<T>` 直存 enum 原为静默丢失暗坑。修正 =
  IsMigratable 剔 `t.IsEnum` + 新增公开重载 `Set<TEnum>(string, TEnum) where
  TEnum : struct, Enum`（内部 `Convert.ToInt64` 转 long 入包，读侧
  `TryGet<long>`——装箱精确类型，`TryGet<int>` 不命中）。实测（独立工程验证）：
  枚举实参精确路由 `Set<TEnum>`、基元走 `Set<T>`、泛型转发（`M<T>: struct` 内
  `bag.Set(k, in v)`）走 `Set<T>` 并被白名单拒——三态零二义。04 §6 M4.5 注记与
  Manual 05 同批同步。
- **换域清场 F37 单点增项（#23/#24/#84）**：`DomainManager.ResetManagedStatics`
  清单补三处——`Lemon.SceneManager.Reset()`（三静态事件褪订 + async 注册表；
  不清 = 换场事件双发且每次重载累加一份）、`Batch.Reset()`（批量系统异常禁用态；
  不清 = 热重载后系统在新域静默哑火，"改错→禁用→修复→热重载"闭环断）、
  `Events.Reset()` 内补 `PlayResetHook = null`（用户域静态构造器订阅跨域残留）。
  Play 复位（lemon_play_reset）维持"保留现场"口径不清（跨域清 vs 跨局保的分界
  与 Events.Reset/PlayReset 原始分界同款）。
- **SDK 入口护栏（#75–#83）**：Events 越界钳（Subscribe 红字拒/ReceivedCount 0/
  Unsubscribe no-op）、AttachEx 判重 O(1)（ByEntity）、hex 解析单源收口
  （`GuidLow32.StripHexPrefix` + `TryOfHex64`：FromHex/GuidOf/ResolveClip/Audio
  统一"剥 0x/短于 8 位拒"口径——本 ADR 批⑤"低 32 位唯一实现"目标完整兑现）、
  Anim uint 重载 clipId 0 红字闸、`HasPendingAttach` 255 界检、无效 async op
  await 立即直跑（IsCompleted 口径）、同步 LoadScene 代收清退（RetireInFlight +
  诊断属性 `SceneManager.PendingAsyncCount`）、GameUI null 归一 + 去重键长度前缀。
- **Entry 导出纪律（#85/#86）**：lemon_batch_query/lemon_blit_copy 补界检 +
  try/catch（M4.6）；lemon_batch_tick 死导出删除（帧执行唯一入口 =
  lemon_scripts_tick 池化路径）。
