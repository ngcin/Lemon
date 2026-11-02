# 批⑤ —— 消费迁移（手填 GUID 收口）+ 热重载自动保值

Status: done ✅（2026-11-02 机器面收口——门禁见 §4）

> 主题：ADR-020 M6"真实工程消费"——批④ 只给了 `AssetRef` 类型，工程里还在手抄
> `GuidLow32` 与硬编码低 32 位常量；同时 `[ShowInInspector]` 字段在热重载后仍会被
> 重置为声明初值（值袋只覆盖 EnterPlay 与 .scene 路径）。本批把这两件事收口：
> **换算只有一处实现**、**编辑过的值跨换装不丢**。

## 1. 文件级分解

| # | 文件 | 动作 |
|---|---|---|
| T1 | `Lemon.SDK/AssetRef.cs` | `GuidLow32.OfHex(string?)`——空/坏/短于 8 位 = 0，**不抛**（旧两份拷贝一份会抛、一份接受 ≥8 位，语义在此统一并写清） |
| T2 | `Lemon.SDK/StateBag.cs` | 迁移白名单补 `Color`/`AssetRef`（SDK 常驻 ALC 值类型）；`Keys` 枚举（对账用）；`__f:` 前缀保留声明 |
| T3 | `Lemon.SDK/ScriptFields.cs` | `CaptureForHotReload`（`[ShowInInspector]` 逐字段入包，键 `__f:<字段>`；enum 转 `long` 入包——**绝不装箱旧域 enum 类型**；string 不入包，计丢弃）+ `RestoreForHotReload`（按声明 kind 取回；类型不符 = 丢 + warn） |
| T4 | `Lemon.SDK/Behaviours.cs` | `CaptureForHotReload` 里先自动捕获再 `OnHotReloadOut`（用户包不覆盖自动键）；`AttachEx` 里自动恢复**先于** `OnHotReloadIn`（用户 In 可覆盖）；对账 warn（档内有键无字段 / 字段无键）+ 去重表；计数拆 `HotReloadDroppedFields` / `HotReloadRestoredFields` / `HotReloadDroppedBags` |
| T5 | `Lemon.Entry/Exports.cs` | `lemon_hr_fields(int* restored, int* dropped)`——测试与 Profiler 的机器可读出口 |
| T6 | `demo/svr-test/Assets/Scripts/{PlayerBehaviour,WaveTableLoader,RedVsBlue,AllyBehaviour}.cs` | 手填 GUID 族收口：删本地 `GuidLow32` 拷贝、硬编码低 32 位常量改 `AssetRef`/`Anim.ClipId` 全量 hex + `GuidLow32.Of` |
| T7 | `Templates/vs-survivor/Assets/Scripts/PlayerCombat.cs` + `demo/ui-test/Game/PlayerCombat.cs` | 同上（模板与 demo 同源，双份清零） |
| T8 | `tools/guid-lint.sh`（新） | grep 防线：`demo/` `Templates/` 下不得出现本地 hex→u32 换算（`GuidLow32(string` / `Convert.ToUInt64(hex` / `Substring(hex.Length - 8)`）；接入回归脚本 |
| T9 | `tests/script/main.cpp` | `TestHotReloadFieldPreservation`：改值 → 换装 → 重挂（带 scene 默认值）→ 断言活值覆盖 scene 值、string 丢弃计数 = 1、`lemon_hr_fields` 读数一致 |
| T10 | `docs/Manual/05-scripting.md` | 脚本作者章：`[ShowInInspector]` 字段表 / `AssetRef` 绑定 / 热重载保值语义与边界 |

## 2. 设计取舍

- **自动保值只在"有值"时写键**：字段值 = 声明初值也照样入包（无法区分"用户没动"与
  "用户改成初值"；后者必须保住）。包只在实例存在期间存活，无膨胀风险。
- **string 不入包**（计数丢弃）：`StateBag` 的契约是"仅值类型可入包"（`where T : struct`），
  string 是托管引用；放开它等于给保值面开一个引用通道，与"不 pin 旧域"的原始纪律冲突。
  丢弃是**可见的**（`HotReloadDroppedFields` + warn），不是静默。
- **enum 转 `long`**：`t.IsEnum` 让 `Set<MyEnum>` 通过白名单，但装箱值类型来自旧域 ⇒ 既
  pin 旧 ALC，又在新域 `raw is not T` 必失败（类型身份不同）。转 `long` 后两侧都是 corelib
  基元，恢复时 `Enum.ToObject(新域字段类型, v)` 语义正确。
- **恢复先于 `OnHotReloadIn`**：自动保值 = 默认行为，用户显式 In 可覆盖/修正；反之用户
  读字段会读到 scene 旧值，违反"保值"直觉。
- **对账 warn 去重**：按 `(类名, 字段)` 记一次，换装期 N 个实例不刷屏。

## 3. 不在本批（防蔓延）

- 袋（`ScriptFieldBag`）与热重载包的合并/优先级仲裁 → 不做：袋是**编辑态**真源，热包是
  **运行态**快照，两者在 EnterPlay 边界天然分离（Play 中改值不入 .scene，Stop 弃 playWorld）。
- WaveTableLoader 表列 hex 格式 → ADR-012 数据面，只收换算拷贝不收表格式。
- 编辑器侧"热重载后字段表刷新"观感 → 随 M8 走查窗口。

## 4. 门禁与实测（2026-11-02）

- 构建：C++ 零编译警告（仅 ld 既有 duplicate libraries 提示）；三个托管工程（SDK/Entry/TestScript）
  零警告——顺手修 `ScriptFields.cs` 一处 CS8600（`ValidateAndMap` 返回 `string?` 却赋给 `string`）。
- engine-tests **35,120**（持平）/ script-tests **2,028**（+30）/ ctest **4/4**。
- **金回放三档 mismatches=0 零重录** ✅：m8b5 sim st `avg=6.490ms` / mt `avg=2.949ms` + m8b1
  script 双线程 PASS（本批零 sim 路径：SDK 类型 + 编辑器外脚本 + 换装期低频反射）。
- 回归 full **27/27 PASS**（新增 `guid-lint` 一步）；bench-survivor **fps=79 ≥ 76.5**（load 5.6）。
  `template-chain` + `game-smoke` 同轮绿 = svr-test/模板改 `AssetRef` 后玩法面行为未变。
- `guid-lint` 双向验证：HEAD 旧文件 **6 条红**（R1×1 / R2×1 / R3×1 / R4×2 / R5×1）/ 当前树**绿**。
- 模板产物同步：`--gen-vs-template` 重生成后 `Templates/vs-survivor/Assets/Scripts/PlayerCombat.cs`
  与仓库版本**逐字节相同**（其余 scene/prefab/meta 差异 = 生成期随机 entity guid，非语义，不入库）。
- 真人观感项（随 M8 走查窗口）：热重载后字段表刷新、Play 中调参手感。
