# M8.5 批①：字段元数据通道底座（manifest / get-set / attach_ex）

- 日期：2026-10-18
- 事件：用户开工令"继续开工批①"+ D3/D5 点名复核——**D1–D8 追认生效**（开工门 = 追认；D3 编辑态影子值袋 / D5 attach_ex Awake 前落值均按 ADR 原案，D3 的值袋本体归批②、本批落 D5 的装配分段）。
- 结论先行：**机器面全绿收口**——4 个 UCO 导出（manifest/attach_ex/field_get/field_set）+ SDK attribute 族 + 注册期字段反射 + C++ 拉取缓存；script-tests **1,979**（+61）/ 回归 **26/26** / **金回放三档零重录**；vtable 维持 60。

## 1. 勘误（实现期发现，ADR-020 追记已回写）

- **机制向**：ADR-020 原文"vtable 尾加 4 槽（60→64）"方向标反——vtable 是 C#→C++ 表；C++ 调 C# 走 **UCO 导出**（`lemon_behaviours_list` 先例）。四函数全按 UCO 落地，**vtable 槽位不变**（ADR-018 余量 12 不减）。
- **规格**："24B POD 变体"实为 **16B**（kind+aux+8B union；`ScriptFieldValueC` 两侧布局钉死）。
- 细化：类型族外 = 拒字段不拒类型（红字 + 不入 manifest）；manifest 字段序 = MetadataToken；枚举显式值须 0..n-1 连续；color = `Lemon.Color` struct（u32 ABGR，类型驱动）；attach_ex JSON 容错 = warn + 丢字段 + 实例照常挂载。

## 2. 实现面

- **C#**：`Lemon.SDK/ScriptFields.cs`（新，attribute 族 + AssetKind/Color + FieldKind 封闭 10 kind + ScriptFieldValueC + Describe/ManifestJson/Get/Set/ApplyJson）；`Behaviours.cs`（TypeSlot.Fields + Register 接反射 + Attach→AttachEx 分段——**fields 在 Awake 前落值**，null/空 JSON 与旧路径逐位等价）；`Exports.cs`（4 UCO 导出，get/set/attach_ex 走 PostBatch 域线程 + 全 try/catch；manifest cap 倍增重试）。
- **C++**：`ScriptHost.h/.cpp`（ScriptFieldValueC + 4 fn 指针 null 挂空 + manifest 惰性缓存（4KB→1MB 重试）+ 失效点位随 behaviourNames_ 两处 + `AttachBehaviourEx` NativeApiWindow 包装 + 旧导出降级）。
- **测试**：`FieldMetaProbeBehaviour`（typeId 29 表尾；9 kind 全字段 + opt-in 对照字段；Awake 报值事件号 2100–2108 含 UTF-8 FNV）+ `TestScriptFields()`（manifest 对账 / attach_ex 带值 Awake 前落值 / 空 JSON ≡ 旧 Attach 可观察等价 / 全 kind roundtrip + string 两段式 + 失败码 + 错 kind 拒）。

## 3. 门禁（2026-10-18）

构建零警告；script-tests **1,979 checks OK**（+61；随批修 TestDomainManager 热重载类型数 29→30）；ctest 4/4；engine-tests 35,045（本批零新增引擎单测，+33 为批⑭/⑮ 登记滞后）；回归 **full 26/26 PASS**（bench-survivor fps=81 ≥ 76.5）；**金回放三档 mismatches=0 零重录**（m8b5 sim-st/sim-mt + m8b1 script threads 1/4 双放——旧档原样放）；vtable 60 / 组件 33 / 系统 21 / typeId 0–28 不变。

## 4. 下一步

批②（影子值袋 + `scripts[].fields` 序列化 + EnterPlay/lemon-game 装载接线）按 [M8.5.md](../Plans/M8.5/M8.5.md) §2 开工；开工输入 = 本批 `AttachBehaviourEx`（装配点）与 manifest 缓存（批③ 数据源）。
