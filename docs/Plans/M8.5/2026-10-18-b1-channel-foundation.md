# 批① —— 通道底座：manifest 导出 + field get/set + attach_ex（UCO 导出族）

Status: done ✅（2026-10-18 当日机器面收口——门禁与实测数字见 §6；ADR-020 勘误注同日回写）

> 主题：ADR-020 M2/M3/M5 的落地——C# 侧 attribute 族 + 注册期字段反射 + manifest JSON 导出 + `lemon_script_field_get/set`（Play 态读写桥）+ `lemon_scripts_attach_ex`（Awake 前落值）；C++ 侧导出解析 + manifest 惰性拉取缓存（behaviourNames_ 同点位失效）+ AttachBehaviourEx 装配包装。批②（影子值袋 + 序列化）不在本批。

## 0. 追认与勘误登记（开工前置）

- **D1–D8 追认生效**：用户 2026-10-18"继续开工批①"（批① 开工门 = 追认）+ 点名复核 D3/D5，两案按 ADR 原案继续（D3 编辑态影子值袋 / D5 attach_ex Awake 前落值——本批 attach_ex 的分段构造即 D5 落地点；D3 的值袋本体归批②）。
- **勘误 1（机制向，批① 实现期发现）**：ADR-020 M5/D8 所写"vtable 尾加 4 槽（60→64）"**方向标反**——vtable（`NativeApiVtable`）是 C#→C++ 调用方向的表；C++ 调 C# 的既有机制 = **UCO 导出**（`Lemon.Entry/Exports.cs` 导出 + ScriptHost 经 `GetExport` 解析 fn 指针，`lemon_behaviours_list`/`lemon_scripts_attach` 同款先例）。本批 4 个新函数全部走 UCO 导出，**vtable 槽位维持 60 不变**（对 ADR-018 触发线 72 更宽裕）。ADR-020 已加追记勘误；04/08/M8.5.md 的"60→64"表述同步修正。
- **勘误 2（规格微调）**：ADR-020 M5 所写"24B 定宽 POD 变体"实为 **16B**（kind 4 + aux 4 + 8B union；ScriptInfoC 同族定宽 blittable）。契约语义不变。
- **实现口径细化（非勘误）**：①"类型族外字段红字拒"= 拒该字段（红字 + 不入 manifest），不拒类型注册——游戏仍可跑、错误可见，Unity"静默不显示"的响亮版；② manifest 字段序 = MetadataToken（声明序，GetFields 无序的确定化）；③ C# 枚举显式值非 0..n-1 连续 = 注册期红字拒该字段（C++ FieldHint::Enum 值 = 下标约定对齐）；④ color 的 C# 表示 = 新增 `Lemon.Color`（u32 ABGR 包装 struct，Vec2 同款类型驱动，不加第 5 个 attribute）；⑤ attach_ex 的 fields JSON 解析失败/未知字段/类型错 = warn + 丢字段计数 + 实例照常挂载（StateBag 容错同款，响亮不阻断）。

## 1. 文件级分解（探查预填，完工勾销）

| # | 文件 | 动作 | 状态 |
|---|---|---|---|
| T1 | `Engine/Scripting/dotnet/Lemon.SDK/ScriptFields.cs`（新） | attribute 族（`ShowInInspector`/`Range`/`Tooltip`/`Asset` + `AssetKind` 枚举）+ `Lemon.Color` struct + `FieldKind`（封闭 10 kind，跨边界 int 值）+ `FieldDesc` 描述符 + `ScriptFields` 静态核心（`Describe` 注册期反射 / `ManifestJson` 导出与缓存失效 / `GetSize`+`Get`+`Set` 值读写 / `ApplyJson` 装载期落值）+ `ScriptFieldValueC`（16B 显式布局，与 C++ 逐字节一致） | ✅ |
| T2 | `Engine/Scripting/dotnet/Lemon.SDK/Behaviours.cs` | TypeSlot 增 `Fields` 表；`Register<T>` 接 `ScriptFields.Describe`；`Attach` 重构为 `AttachEx(typeId, e, fieldsJson?)` 的 null 特例（旧路径逐位等价——fields 应用点 = 构造注册后、Awake 前） | ✅ |
| T3 | `Engine/Scripting/dotnet/Lemon.Entry/Exports.cs` | 4 个 UCO 导出：`lemon_script_fields_manifest`（cap 不足 -1 倍增重试 / 异常 -2）/ `lemon_script_field_get`（cap==0 返回需求字节数；>0 返回 kind；-1 未命中 -2 cap 不足）/ `lemon_script_field_set`（按字段声明 kind 解解释缓冲：POD=16B 变体 / string=裸 UTF-8 ≤4096；1/0）/ `lemon_scripts_attach_ex`（1 挂载 0 拒绝；空/null JSON = 与旧槽逐位等价）；get/set/attach_ex 全走 `DomainManager.PostBatch` 域线程 + UCO try/catch 纪律 | ✅ |
| T4 | `Engine/Scripting/ScriptHost.h` | `ScriptFieldValueC`（16B static_assert）+ `ScriptFieldKind` 枚举 + 4 个 fn 指针成员 + 公有面（`ScriptFieldsManifest` 惰性缓存 / `ScriptFieldGetRaw`/`ScriptFieldSetRaw` / `AttachBehaviourEx` 带窗口装配）+ 缓存成员 | ✅ |
| T5 | `Engine/Scripting/ScriptHost.cpp` | Initialize 解析 4 导出（null 挂空）；`LoadUserAssembly`/`HotReloadAssembly` 失效点位与 `behaviourNames_` 同行；manifest 拉取（4KB→1MB 倍增重试）；AttachBehaviourEx（NativeApiWindow + 旧导出降级） | ✅ |
| T6 | `Engine/Scripting/dotnet/TestScript/TestScript.cs` | `FieldMetaProbeBehaviour`（typeId 29，表尾注册序）：9 kind 全字段 + 无特性对照字段；Awake 报字段值（事件号 2100–2108 + 载荷/userArg 精确值）；FNV 校验和自算（SDK internal 不可见） | ✅ |
| T7 | `tests/script/main.cpp` | `TestScriptFields()`：导出对账（manifest 子串断言：kind/range/enum 名表/tip/无特性字段缺席 + ScriptHost 缓存同源）→ attach_ex 带值（Awake 报值逐项精确断言，含 CJK UTF-8）→ 空 fields 与旧槽可观察等价（双实体对拍：默认值 + 生命周期各恰一次）→ get/set roundtrip（全 POD kind + string 两段式 + 未命中码 + 错 kind 拒绝） | ✅ |

## 2. 协议契约快照（实现基准）

- **manifest JSON**：`{"schemaVersion":1,"types":[{"name":"<类名>","fields":[{"name","kind","range":[min,max]?,"tip"?,"enum":[...]?,"assetKind"?}]}]}`；kind 串 = `bool/int32/uint32/float/double/string/enum/vec2/color/assetRef`；UTF-8、NUL 结尾写出。
- **get 契约**：`cap==0` → 返回需求字节数（POD 16 / string UTF-8 字节数+1）；`cap>0` → 写缓冲返回 kind（POD 缓冲 = ScriptFieldValueC；string 缓冲 = UTF-8+NUL）；-1 = 实例/类/字段未命中，-2 = cap 不足。
- **set 契约**：缓冲解释 = **字段声明 kind**（编辑器持 manifest，无需带类型标签）：POD → 16B 变体（内部 kind 校验不符 = 0）；string → 裸 UTF-8（无 NUL，size = 字节数，≤4096）。返回 1/0。
- **attach_ex 契约**：`(int typeId, u64 entity, const char* fieldsJson)` → 1/0；null 或空串 = 旧 attach 逐位等价；JSON 容错（未知字段/类型错/解析失败 = warn + 丢字段，实例照常挂载）。
- **寻址**：`(entity u64, className, fieldName)` 三元组——tweenTo 按名寻址先例；className 持久键口径不变。

## 3. 线程与护栏

- get/set/attach_ex 触碰托管实例态 → `DomainManager.PostBatch`（投递域线程 + 阻塞取果，dmReload_ 同款）；manifest 只读类型表（Configure 后不变）→ 编辑器线程直读。
- UCO 全 try/catch（Exports.cs:52-54 纪律）；调用频率 = 编辑器特权低频（Inspector 绘制/Undo/装载），sim 热路径零涉及。
- 旧 SDK 配新宿主：4 导出解析失败 = null 挂空（manifest 空、get/set 返回失败码、attach_ex 降级旧 attach）——`timeResetFn_` 同款降级纪律。

## 4. 与 ADR-020 的偏差对照

| ADR 原文 | 实际落地 | 处置 |
|---|---|---|
| M5/D8 "vtable 尾加 4 槽（60→64）" | 4 个 UCO 导出；vtable 不变（60） | 勘误 1：机制向修正（更优——ADR-018 余量不减） |
| M5 "24B 定宽 POD 变体" | 16B（kind+aux+8B union） | 勘误 2：规格修正，语义不变 |
| M2 "类型族外 = 注册期红字拒" | 拒字段不拒类型 | 细化（§0-⑤） |
| M3 manifest 槽名 `lemon_script_fields_manifest` | 同名 UCO 导出 | 机制向修正，命名不变 |

## 5. 不在本批（防蔓延）

- 影子值袋 / `scripts[].fields` 序列化 / SceneArchive 接线 → 批②。
- Inspector 编辑面 / Undo / i18n → 批③。
- `Lemon.AssetRef` 类型本体 + `[Asset]` 生效 + SDK GUID 重载 → 批④（本批 `[Asset]` 已定义但对非 AssetRef 字段红字拒——类型 ④ 才存在）。
- 热重载自动保值（`__f:` 前缀捕获）→ 批⑤。
- manifest 失效的**热重载端到端**断言：失效点位（LoadUserAssembly/HotReloadAssembly 两处 `scriptFieldsPulled_=false`）随换装链路走，编辑器侧消费在批③+；本批以代码位点 + 行为等价测试覆盖。

## 6. 门禁与实测（2026-10-18）

- 构建（mac Release）零警告 ✅。
- script-tests：新增 `TestScriptFields()`，**1,979 checks OK**（基线 1,918 → +61；覆盖 §1-T7 四面：manifest 对账 / attach_ex 带值 / 空 fields 等价 / roundtrip 与失败码）✅。随批修既有断言一处：TestDomainManager 热重载后类型数 29→30（探针表尾注册）。
- ctest 4/4 ✅；engine-tests **35,045 checks OK**（本批零新增引擎单测——较 AGENTS 登记基线 35,012 的 +33 为批⑭/⑮ 增量的登记滞后，非本批产物）✅。
- 回归 **full 26/26 PASS**（bench-survivor 门禁 fps=81 ≥ 76.5）✅。
- **金回放三档 mismatches=0 零重录**：m8b5 sim-st/sim-mt + m8b1 script（threads 1/4 双放）——探针 typeId 29 表尾注册 + Attach null-JSON 等价 + UCO 导出对既有行为零漂移的机械证 ✅。
- vtable 60 / 组件 33 / 系统 21 不变；typeId 0–28 不变（FieldMetaProbeBehaviour = 29 表尾）✅。

## 6b. 实现期修正记录（防回归知识点）

- C++ `ScriptFieldValueC` 成员小写（house 风格 SceneInfoC 同族）；C# 镜像 Explicit 布局大写——两侧命名各自惯例，布局 static_assert 钉死。
- `Scene::Each(Fn(Entity))` 是句柄面遍历正路（#50 口径）；`View<T>().each` 返回 entt 裸实体，取 u64 句柄须走 Each。
- UTF-8 字节算术：`塔` = 3 字节（"TD塔" = 5 字节非 4——测试断言首版即错在此，登记防再犯）。

## 6c. 提交前代码评审（2026-10-18，随批修全清）

| # | 级别 | 发现 | 处置 |
|---|---|---|---|
| R2 | 中高 | `lemon_script_field_get` 的 `cap==0` 路径在调用线程直跑 `GetSize`——读实例字段值（string 长度反射 `GetValue`）违反"实例态必须域线程"契约（与 tick 竞争） | 两分支统一挪进 `PostBatch` lambda（`Exports.cs`，注释钉 R2 口径） |
| R1 | 中 | `ApplyJson` 逐字段 `SetValue` 无护栏——反射边缘异常会在 `PostBatch` lambda 级被捕获，届时实例已入表、Awake 未跑 = 半挂载态，违背"响亮不阻断" | per-field try/catch → warn + 该字段丢弃（`ScriptFields.cs`） |
| C2 | 低 | `AttachEx` 条件带 `slot.Fields.Length > 0`——类型零声明字段却收到 fieldsJson 时静默跳过 | 条件收窄为非空即调（零字段表 = 逐键 warn"未声明"） |
| C1 | 卫生 | `ScriptFields.cs` `using Lemon.Interop;` 未使用 | 删 |

修复后复跑：构建零警告 / script-tests **1,979** 全绿（两轮）/ ctest 4/4 / **金回放 script 档双线程 mismatches=0** / 回归 full **26/26**。回归复跑过程记录：首跑 24/26（失败步名因输出截断未留存；同轮 bench fps=78 偏低提示机器负载），随即完整重跑 **26/26 全绿**——修复前 26/26 与修复后完整重跑 26/26 两轮全绿夹住，且评审修复面零编辑器消费路径（新导出无编辑器调用方、AttachEx null 路径逐位不变），按 09 §9 判环境噪声。

## 7. 遗留与移交

- 批② 开工输入：`ScriptHost::AttachBehaviourEx`（本批）= EnterPlay/装载接线点；manifest 缓存（本批）= 批③ Inspector 字段表面数据源。
- C++ 侧 manifest 解析（结构化 FieldDesc 表）归批③ 消费时落（本批缓存原文，测试用子串断言）。
- `[Asset]` 属性已就位但空转（AssetRef 类型批④）——TestScript 不引入用例，防 ④ 迁移噪音。
