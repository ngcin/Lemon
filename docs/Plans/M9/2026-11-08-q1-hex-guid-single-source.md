# 批 Q1 —— HexToGuid 体检误报订正 + TableIdOfHex 单源收口

Status: done ✅（2026-11-08 开批当日收官；用户拍板"按推荐执行，并成一批"——Q1a–Q1f 全勾销，门禁见 §6；[收官 DevLog](../../DevLog/2026-11-08-q1-hex-guid-single-source.md)。提交链：代码 `87f1e05`（fix，5 文件 +48/−27）→ 文档收官提交（docs，6 文件；用户拍板"先代码后文档"，禁混合携带））

> 主题：**插队质量批，不在 M9 tilemap 关键链上**——2026-11-08 覆盖/mutation 定点体检（[Reports 快照](../../Reports/2026-11-08-mutation-audit.md) §4）的后续收口。落位 M9 = 当前活跃里程碑（M8.5 ⑬/⑮ 插队先例）；批号取 Q1 避开批① 已预留的拆分名 ①a/①b。
> 两件并一批的理由：同一条 hex 解析口径链（引擎单源 + 桥内拷贝 + 其钉板），拆开会让"误报订正"与"真缺口修复"互相缺证据。
> 设计权威：无新 ADR——**不推翻既定设计，是补执行**（#88 恰 16 位契约 + M7a 批② HexToGuid 下沉单源 + M8.5 批⑤ GuidLow32 四拷贝清零先例）。

## 1. 背景：一条误报 + 一条真缺口

体检报告 §4 登记"HexToGuid 超长串（>16）截断放行前 16 位，与 #88 意图相悖，建议 `n != 16 || *p` 双条件拒收（行为变更，待裁决）"。**主 agent 复核推翻该条**：闸早已存在，报告描述的是 2026-11-02 之前的代码。

### 1.1 实测证据（探针编真实源码，三跑对照）

探针 = 临时 TU 调 `lemon::assets::HexToGuid`，`c++ -std=c++20 -O2 -I Engine` 直编 `Engine/Assets/AssetTypes.cpp`（纯逻辑零依赖，可独立编译）；靶文件全程只读，变异体写 `/tmp` 副本。

| 输入 | 真实代码（HEAD） | 变异体①循环帽 `<`→`<=` | 变异体②撤 F19 闸 |
|---|---|---|---|
| 16 位小写 / 大写 / 全 F / 前导零 | ACCEPT（值正确） | 同 | 同 |
| `5bd31a7c100000010`（17 位） | **reject** | **reject** | `ACCEPT 0x5bd31a7c10000001` |
| `000000000000000f0`（17 位） | **reject** | **reject** | `ACCEPT 0xf` |
| 18 位 / 16+`z` 尾 / 16+空格 | **reject** | **reject** | ACCEPT（截断） |
| `0x` 前缀 + 16 位 / 短串 / 空串 / nullptr | reject | reject | reject（`0x` 与短串）|

- **变异体①与真实代码 13 输入输出逐位一致 = 等价变异**（equivalent mutant），不是缺口。
- **变异体②精确复现报告描述的现象** ⇒ 报告 §4 属实于 F19 之前的代码，于 HEAD 为误报。
- 现场两道闸 = [AssetTypes.cpp:72-74](../../../Engine/Assets/AssetTypes.cpp)：`if (n != 16) return 0;`（#88，2026-10-02）+ `if (hex[16]) return 0;`（**F19**，commit `0962cdd`，2026-11-02，[DevLog 登记](../../DevLog/2026-11-02-m8-review-fixes.md) §Low 顺手清）。
- 报告建议的 `n != 16 || *p`：循环退出时 `p` 恰指向 `hex[16]`，与现有两道闸**逐字等价** ⇒ 空操作重构，非修复。

### 1.2 误报机理（值得登记的体检工具盲区）

工具算子集 = `<↔<=`、`==↔!=`、`&&↔||`、`+↔-`（报告 §2）。`if (hex[16])` **不含任何可变异算子** ⇒ F19 这道闸对工具**完全隐形**（既不被杀也不进幸存统计）；附近唯一可变异的是循环帽 `<`，而它是等价变异。"HexToGuid 零直测 + 循环帽变异幸存"两项叠加被推断成真缺口，未读 72–74 行。**教训：变异幸存 ≠ 缺口，下游守卫可吃掉差异；分诊必须读全函数体。**

### 1.3 复核过程挖出的真缺口（本批主体）

[ScriptHost.cpp:373 `TableIdOfHex`](../../../Engine/Scripting/ScriptHost.cpp) = 桥内**第二份** hex 解析：同款 16 帽循环，但**循环后零长度收口**，短串/超长串均按截断值放行后取低 32 位。

- **可达性**：`Lemon.Table` 全 API（[Table.cs:13-44](../../../Engine/Scripting/dotnet/Lemon.SDK/Table.cs)）把原串直透桥，C# 侧零校验 ⇒ 用户脚本可触发。
- **真实危害（不是理论）**：已登记表 guid = `123456780000beef`（低 32 = `0xbeef`）。`Table.Has("beef")`（4 位简写）与 `Table.Has("123456780000beef0")`（17 位）**都会截断命中同一张真表**返回 true——静默错绑，作者拿到另一份数据而毫无告警。
- **注释过期**：该函数注释自陈"AssetDatabase::HexToGuid 在编辑器层，桥内自持 mini 解析"——**自 M7a 批②（2026-10-04）起不成立**：HexToGuid 已下沉 [Engine/Assets/AssetTypes.h:36](../../../Engine/Assets/AssetTypes.h)（引擎内核最底层，纯逻辑零依赖）。即 2026-09-30 架构报告点名的"单一数据事实源"违背，至今存活。
- **口径分裂**：C# `GuidLow32.TryOfHex` = <8 位拒 + 剥 `0x`；桥 = ≥1 位全收。

## 2. 现状盘点（2026-11-08 代码核实）

| # | 事实 | 含义 |
|---|---|---|
| 1 | `ScriptHost.cpp:13` 已 include `Assets/AnimEventRegistry.h` | **Scripting→Assets 依赖边已存在** ⇒ 加 `Assets/AssetTypes.h` 不新增分层边、不触 #L34 |
| 2 | 全仓 12 个表 guid 常量全是恰 16 位 hex（模板三源 `7e5720000010000{1,2,3}` / svr-test `7e5710000010000{1,2,3,4}`+`…11` / ui-test 同模板 / TestScript `123456780000beef`+`00000000deadbeef`） | **现有调用面零影响**——行为变更只作用于"当前无人产出的坏串" |
| 3 | `TableIdOfHex` 仅 3 调用点（`NativeTableRows/Cols/TableCell`），全在同文件；且住匿名 namespace（151–707）= **内部链接** | 改动面收得住；**不能从测试直调** ⇒ 钉板必须走 C#→桥→TableStore 端到端 |
| 4 | `Table.cs:2` 文档契约已写"表资产按 16 位 hex GUID 定位（AssetBrowser「复制 GUID」同源）" | 严格拒收 = **兑现契约**，非改契约 |
| 5 | `RtUiSlot.text[48]`，截断 47 字符（`World.h:34-39`）；现探针串 `3x4 直射 i12 f5 b0 m-1 FFalse TTrue` = 37 字节 | 余 10 字节 ⇒ 坏串族结果可压缩编码进同槽（` X4` = 3 字节 → 40），**不必新增槽/改 Count 断言** |
| 6 | `AssetsTests.cpp:2188 TestHexToGuidBoundary`（体检新增）注释明写"超长串截断放行是实测现状…此处不钉" | 误报已固化进测试注释，且 **>16 拒收至今零钉板**——F19 只靠代码注释活着，删掉无测试会红 |
| 7 | `Reports/` 产出后不更新、`DevLog/` 勘误走「追记」小节（[docs/README.md](../../README.md) 生命周期） | 报告 §4 **不改写**；订正记本批 DevLog + 旧体检 DevLog 追记指针 |

## 3. 文件级分解

| # | 文件 | 动作 | 估行 |
|---|---|---|---|
| Q1a | `tests/engine/AssetsTests.cpp` | `TestHexToGuidBoundary` 删误报注释（改述 F19 已在 + 本批补钉）；补 4 条拒收断言：17 位 / 18 位 / 16+非 hex 尾 / 16+空格（`0x` 前缀已有间接覆盖，一并钉直测） | ~12 |
| Q1b | `Engine/Scripting/ScriptHost.cpp` | 加 `#include "Assets/AssetTypes.h"`；`TableIdOfHex` 函数体 → `return (uint32_t)assets::HexToGuid(guidHex);`；注释订正（删"在编辑器层"过期理由，改述单源 + 低 32 映射约定 + 恰 16 位契约） | 净 −12 |
| Q1c | `Engine/Scripting/dotnet/TestScript/TestScript.cs` | `TableProbeBehaviour` 加坏 guid 族 4 例（`beef` 短 / `123456780000beef0` 超长 / `123456780000beefz` 尾垃圾 / `0x123456780000beef` 前缀），各断言 `!Has && Rows==-1`，计正确降级数 → 串尾追加 ` X{n}` | ~10 |
| Q1d | `tests/script/main.cpp` | `TestTableChannel` 期望串补 ` X4`；新增独立 `Expect` 钉"坏串族全降级"（从槽串解析 X 值，使失败可归因不只串比对红） | ~6 |
| Q1e | `tests/engine/TestMain.cpp` | 绊线注释当前值 35,615 → 35,621 + 批 Q1 增量来源；**常量维持 35,600**（35,621 与 35,615 同百位档，口径 = 防大幅缩水非逐位钉死） | ~2 |
| Q1f | 文档 | 本批文件勾销 + 新 DevLog（含误报订正与实测表）+ 旧体检 DevLog「追记」指针 + `M9.md` 批次表插一行（标插队/非关键链）+ AGENTS/WIP 基线行同步 | ~60 |

> 估净变更 <100 行（含文档），远低于 2k 上限。**不拆批**。

## 4. 语义定案（本文件冻结）

- **D-Q1a 严格 16 位，不对齐 C# 宽松口径**：`Table` 收的是**完整 GUID**，低 32 位只是内部表 id 映射（clipId/prefabId 同款约定）。若去对齐 `GuidLow32.TryOfHex` 的"<8 拒 + 剥 0x"，等于接受 8 位简写 ⇒ **新增一条静默错绑路径**（两个不同 GUID 共享低 32 位）。故桥侧 = `assets::HexToGuid` 严格口径，`0x` 前缀拒（与现状同）。
- **D-Q1b 坏串 = 无表，不是错误**：返回 0 → `TableStore.Find(0)` 命中失败 → 全 API 既有降级路径（`Rows/Cols = -1`、`Str = null`、`Has = false`、`Int/Float = 0` + warn）。**零新告警面**——`TableIdOfHex` 返回 0 与"未登记 guid"同路径，`TableStore.Add(0,…)` 本就拒（`main.cpp:1971` 钉板），故 0 永不可能成为合法表 id。
- **D-Q1c 不改 C# 公开签名/文档契约**：`Table.cs` 注释已写 16 位 hex，无需改；不新增 C# 侧预校验（校验单源在 C++，避免第三份口径）。
- **D-Q1d 误报订正不改写 Reports**：按 docs/README 生命周期，报告快照冻结；订正 = 新 DevLog 条目 + 旧体检 DevLog「追记」小节指针。测试注释内的误报表述**必须改**（它是活代码，会误导下一个读者）。
- **D-Q1e 钉板走端到端**：`TableIdOfHex` 内部链接不可直调 ⇒ 用 C# 探针经真 SDK 路径钉。选 `beef` / `123456780000beef0` 两例为**杀伤位**：修前二者都截断命中已登记真表（`Has=true`），修后 false ⇒ 该钉板能真咬住"桥内重新长出一份解析器"的回归。

## 5. 测试计划与实测

- **引擎单测（Q1a）**：`HexToGuid` 超长族拒收 ×4（17/18/尾垃圾/空格）+ 17 位前导零形 + `0x` 前缀直测 = **+6**；与既有短串/空串/非 hex/nullptr/大写边界族合成完整长度契约钉板。**F19 防回归位有效性自证 ✅**：临时撤 `if (hex[16]) return 0;`（原文件备份 `/tmp`，非 git 破坏性操作）→ 重建 → `FAIL: guid: 17 digits rejected`；恢复后 `git diff --quiet` 确认与 HEAD 逐字节一致 + 复验 35,621 绿。
- **script-tests（Q1c/d）修前/修后 A/B ✅**：
  - **修前读数 = `X1`**（不是开工预估的 X0）：`0x` 前缀那例修前就已正确降级（`'x'` 属非 hex 字符，触发旧循环既有的 `return 0`）；其余三例 `beef` / `123456780000beef0` / `123456780000beefz` 全部截断命中已登记真表 `0xbeef` ⇒ `Has=true` 不计入降级。失败归因到专项位 `FAIL table: bad-guid family all degrade (short/overlong/tail/0x)`，exit 1。
  - **修后 = `X4`**，`2064 checks OK`（+1）。
  - **顺序即归因**：`Expect` 是 fail-fast（`std::exit(1)`，`main.cpp:47-53`），故诊断 printf 提到所有断言之前必打，专项钉排在整串比对之前——否则专项位永远跑不到（开工首版即踩此坑，已重排）。
- **零漂移面 ✅**：金回放三档顺序跑全 `replay=PASS mismatches=0`（sim-st avg 3.445ms / sim-mt avg 3.630ms / script 步长 avg 0.228ms ≤8ms + 托管分配 0B）——**零重录兑现**（表 guid 常量全合法 ⇒ 桥收口不改任何现存调用行为）。vtable 60 不变（无导出增删；script-tests layout/vtable 断言全绿机械证）；`Lemon.SDK` 公开面不变。

## 6. 出口判据（实测 2026-11-08，全勾销）

- [x] 构建零编译警告（全目标；`ld: ignoring duplicate libraries` 属既有链接器噪声非编译警告）
- [x] ctest **4/4**；engine-tests **35,621**（+6，绊线**维持 35,600** = 同百位档）；script-tests **2,064**（+1）
- [x] `HexToGuid` 超长族钉板全绿 + **撤 F19 闸即红自证**（`FAIL: guid: 17 digits rejected`；恢复后 `git diff --quiet` 与 HEAD 逐字节一致 + 复验绿）
- [x] 坏 guid 族端到端 **修前 X1 → 修后 X4**（修前专项位红 exit 1，杀伤力实证；X1 而非预估 X0 之因见 §5）
- [x] 金回放三档 **mismatches=0 零重录**（sim-st avg 3.445ms / sim-mt 3.630ms / script 0.228ms ≤8ms + 托管分配 0B）
- [x] **vtable 60 不变**（无导出增删，layout/vtable 断言全绿机械证）；`Lemon.SDK` 公开面不变
- [x] 回归 full **28/29**——唯一红 = `bench-survivor fps=76 < 76.5`（既有缺口，本批零每帧面）；**本跑 anim-chain zh+en 双绿 / script-chain 绿（受影响面）/ guid-lint 绿**
- [x] **仓外兼容性核证**（用户授权只读扫《妖潮渡劫》`Embrace/game`）：30 处 Table 调用、7 个表 guid 输入全恰 16 位 ⇒ **零影响**；唯一非 16 位串 `"dead"` 经查为 StateBag 键非 guid
- [x] 文档六处：本批勾销 + [新 DevLog](../../DevLog/2026-11-08-q1-hex-guid-single-source.md) + [旧体检 DevLog 追记](../../DevLog/2026-11-08-cov-mutation-audit.md) + [M9.md](./M9.md) 插行（含 Status 头订正）+ AGENTS 双基线行 + WIP 同步；Reports 快照按规约不改写

## 7. 不在本批（防蔓延）

- 体检报告其余后续候选（FileOps IO 面 tmp 单测 / AssetDatabase 薄测区 173 幸存 / ASAN 面钉板）——各自独立批候选，登记不排期。
- C# `GuidLow32.TryOfHex` 与 `Anim.ClipId` 口径差（#83 已于 M8.5 批⑪ 收口 `TryOfHex64`，本批不动）。
- 低 32 位映射本身的碰撞风险（clipId/prefabId/tableId 共用约定）——既定设计，触发再立 ADR。
- bench-survivor 门禁重锚（独立待拍项，与本批正交）。
- M9 批② tilemap 关键链（本批不碰其文件域）。

## 8. 已知坑

- **回归期严禁并行 bench/金回放**（自造 GPU 争用，M8.5 批⑭ 教训）。
- **mutation-audit 与本批互斥**：靶文件含 `AssetTypes.cpp`/`ScriptHost.cpp` 域；开审计前确认开发线停笔（2026-11-08 事故教训，工具已带快照核对守卫）。
- `RtUiSlot.text` 47 字符截断：追加编码前先算字节（中文 3 字节/字），超线静默截断会让串比对红得莫名。
- TestScript 探针表尾注册 typeId 名单是**精确断言**（WIP 批① 遗留坑）——本批不新增 typeId，只改既有 `TableProbeBehaviour` 体，名单不动。