# M8.5 批⑤ DevLog —— 消费迁移（手填 GUID 收口）+ 热重载自动保值

日期：2026-11-02　批次：M8.5 ⑤（[批文件](../Plans/M8.5/2026-11-02-b5-consumer-migration-hotreload.md)）

## 1. 为什么这批存在

批④ 给了 `AssetRef` 类型，但**没人用**：工程里还有四份 `GuidLow32(string hex)` 拷贝
（`PlayerBehaviour` / `WaveTableLoader` / 模板与 ui-test 的 `PlayerCombat`）和三处硬编码
低 32 位常量（`kFlySwordLow = 0x000000A1` / `kBulletLow` / `kHeroWalkClip = 536870913u`）。
两份拷贝语义还不一样：一份 `hex.Length == 16` 严格且坏串**裸抛**，一份接受 ≥8 位并取末 8 位。
改 guid 忘改常量 = 静默错位（打错弹种、播错动画，零报错）——这是 ③ 立项时点名的痛点形态。

另一半是热重载：`[ShowInInspector]` 字段的编辑态真源是 `.scene` 的 `scripts[].fields`，
Play 中调参改的是活体实例；换装后实例重建 ⇒ **值退回 scene 快照**。批③ 做出了字段表，
不解决这个就等于"调参一改代码就白调"。

## 2. 落地

### 2.1 换算收口（唯一实现）

- `GuidLow32.OfHex(string?)` + `TryOfHex`（区分"合法但低 32 位为 0"与"串不合法"，供
  `Anim.ClipId` 的告警用）：空/坏/短于 8 位 = 0，**绝不抛**；可选 `0x` 前缀；长于 8 位取末 8 位
  （= 全量 hex 的低 32 位，与 `Of(ulong)` 同值）。
- `Anim.ClipId` 改为委托（原先自带一份 `ulong.TryParse` + `(uint)`）——clip 与 prefab 走同一条
  换算，告警语义保留（去重表 + 非法串才报）。
- 四处本地拷贝清零；`RedVsBlue`/`AllyBehaviour` 的常量改持 `AssetRef`（全量 guid + 类目），
  `kHeroWalkClip` 改 `Anim.ClipId("5bd31a7c20000001")`（对 `.meta` 真源，不再是手算十进制）。
- `PlayerBehaviour._scatterPrefab` 从 `string + uint` 双份副本收敛成单个 `AssetRef`——低 32 位
  只在写 `Shooter.ProjectileId` 那一刻换算。

### 2.2 grep 防线

`tools/guid-lint.sh`（已接入回归链，`step "guid-lint ..."`）：

| 规则 | 拦什么 |
|---|---|
| R1 | 本地 `static uint GuidLow32(` 拷贝 |
| R2 | `Convert.ToUInt32/64(...hex...)` 绕过 SDK |
| R3 | 手取末 8 位（`Substring(hex.Length - 8)`） |
| R4 | `const uint ...Low... = 0x…` 硬编码低 32 位 |
| R5 | 十进制形态（`= 536870913u; // …低 32 位`，靠行尾语义注释识别） |

扫描面 = `demo/` + `Templates/` 的 `*.cs` **加** `Editor/Templates/VsTemplateGen.cpp`——后者是
模板 C# 源码的**真源**（raw string 内嵌），只改生成产物会被下次 `--gen-vs-template` 覆盖回去。
豁免标记 `// guid-lint: allow`。正/负双向验证过：拿 HEAD 版本的旧文件跑 = 6 条红，当前树 = 绿。

### 2.3 热重载自动保值

- 捕获（`Behaviours.CaptureForHotReload`）：先按 `slot.Fields` 逐字段入包（键 `__f:<字段>`），
  再让用户 `OnHotReloadOut` 追加自有键。
- 恢复（`AttachEx`）：`fieldsJson`（scene 快照）→ `Awake/OnEnable` → **自动保值覆盖** →
  `OnHotReloadIn`。自动 = 默认行为，用户 In 可覆盖。
- 白名单（kind 驱动，不是类型驱动）：

| kind | 入包形态 | 理由 |
|---|---|---|
| bool/int/uint/float/double | 原基元 | corelib，跨域安全 |
| enum | **转 `long`** | 装箱旧域 enum 类型 = pin 旧 ALC + 新域 `raw is not T` 必失败 |
| Vec2/Color/AssetRef | 原结构体 | Lemon.SDK 常驻 ALC 身份稳定 |
| string | **不入包**（计丢弃） | `StateBag` 契约 = 仅值类型；放开等于给保值面开引用通道 |

- 对账：恢复期"包里有实例但字段无值"（新加字段/类型变更）与"包里带前缀但类型已无该字段"
  （字段被删）各记一次 warn，`(类, 字段)` 去重（N 个实例不刷屏）；`Reset()` 清去重表。
- 计数：`HotReloadRestoredFields` / `HotReloadDroppedFields` / `HotReloadDroppedBags`，
  **每次换装重置**（读"上一次"）；`lemon_hr_fields(int* restored, int* dropped)` 导出给测试与 Profiler。
  `HotReloadDroppedFields` 原实现返回的是**包数**（名不副实），本批修正为字段级，包数另立。

## 3. 试过/否掉

- **`StateBag.Set<T>` 直接吃 enum**：`IsMigratable` 的 `t.IsEnum` 让它通过，但装箱值类型来自旧域
  ⇒ 既 pin 旧 ALC，新域 `raw is not T` 必失败（类型身份不同）。改走 `SetRaw` + `long` 归一。
- **恢复放在 `OnHotReloadIn` 之后**：用户 In 里读字段会读到 scene 旧值（与"保值"直觉相反），
  且自动值会覆盖用户的显式恢复。定序 = 自动先、用户后。
- **把 string 也保下来**（`SetRaw` 完全做得到）：会让 `StateBag` 从"值类型迁移包"变成引用通道，
  与 04 §6 的原始纪律冲突；且 string 不入包是**可见**的（计数 + warn），不是静默丢。

## 4. 门禁与实测

- 构建：C++ 零编译警告（仅 ld 既有 duplicate libraries 提示）；三个托管工程零警告
  （顺手修了 `ScriptFields.cs` 一处 CS8600——`ValidateAndMap` 返回 `string?` 却赋给 `string`）。
- engine-tests **35,120**（持平）/ script-tests **2,028**（+30）/ ctest **4/4**。
- **金回放三档 mismatches=0 零重录**：m8b5 sim st `avg=6.490ms` / mt `avg=2.949ms` + m8b1 script
  双线程 PASS。
- 回归 full **27/27 PASS**（新增 guid-lint 一步；bench-survivor **fps=79 ≥ 76.5**，机器 load 5.6）。
  模板链/游戏链/脚本链/终验/scene roundtrip 全绿——本轮 `PlayerBehaviour`/`RedVsBlue`/`AllyBehaviour`
  改了资产引用写法，`template-chain` 与 `game-smoke` 同时绿 = 玩法面行为未变（口径等价）。
- `guid-lint` 双向验证：HEAD 旧文件 6 红 / 当前树绿。
- 模板产物同步：`--gen-vs-template` 重生成后 `PlayerCombat.cs` 与仓库版本**逐字节相同**
  （其余 scene/prefab/meta 差异 = 每次生成随机 entity guid，非本批语义，不入库）。

## 5. 敞口 / 后续

- **string 不保值**：作者需要跨换装搬 string/数组时走 `OnHotReloadOut/In` 手工搬（Manual 已写）。
- **对账 warn 只有单侧实证**：新增/删除字段需要"改类型再换装"，测试装配里造不出来（同进程只有
  一份程序集），当前由代码路径 + 计数覆盖，真人走查时可验。
- 刷怪工厂 spawn 不解析脚本（批② 登记项）→ 批⑥ 拍板。
