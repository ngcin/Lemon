# 批 Q1 收官 —— HexToGuid 体检误报订正 + TableIdOfHex 单源收口

- 日期：2026-11-08（开批当日收官；[批文件](../Plans/M9/2026-11-08-q1-hex-guid-single-source.md) Q1a–Q1f 全勾销）
- 结论先行：**插队质量批（非 M9 tilemap 关键链）**——mutation 体检 §4 那条"待裁决"经实测判**误报并撤销**；复核过程挖出的**真缺口**（桥内第二份 hex 解析器）已收口单源 + 双侧钉板。engine-tests **35,621**（+6）/ script-tests **2,064**（+1）/ ctest **4/4** / vtable **60** / 构建零警告 / **金回放三档 mismatches=0 零重录** / 回归 full **28/29**（唯一红 = bench-survivor 既有缺口 fps=76<76.5）。
- 用户拍板：2026-11-08"按你的推荐执行，并成一批"（推荐 = 收口单源而非桥内补闸；(a) 钉板 + (b) 收口合并一批）。

## 1. 误报订正：HexToGuid 超长串"截断放行"不成立

[体检报告 §4](../Reports/2026-11-08-mutation-audit.md) 登记">16 位 hex 静默解析前 16 位返回合法 GUID，建议 `n != 16 || *p` 双条件拒收（行为变更待裁决）"。**实测推翻**：

- 现场 [AssetTypes.cpp:72-74](../../Engine/Assets/AssetTypes.cpp) 早有两道闸：`n != 16`（#88，2026-10-02）+ `hex[16]`（**F19**，commit `0962cdd`，2026-11-02，[修复 DevLog](2026-11-02-m8-review-fixes.md) §Low 顺手清有登记）。
- 探针法：临时 TU 调 `lemon::assets::HexToGuid`，`c++ -std=c++20 -O2 -I Engine` 直编真实 `AssetTypes.cpp`（纯逻辑零依赖可独立编译）；**靶文件全程只读**，变异体写 `/tmp` 副本。

| 输入 | 真实代码 | 变异体①循环帽 `<`→`<=` | 变异体②撤 F19 闸 |
|---|---|---|---|
| 16 位小写/大写/全 F/前导零 | ACCEPT（值正确） | 同 | 同 |
| 17 位 `5bd31a7c100000010` | **reject** | **reject** | `ACCEPT 0x5bd31a7c10000001` |
| 17 位 `000000000000000f0` | **reject** | **reject** | `ACCEPT 0xf` |
| 18 位 / 16+`z` 尾 / 16+空格 | **reject** | **reject** | ACCEPT（截断） |
| `0x` 前缀 / 短串 / 空串 / nullptr | reject | reject | reject（`0x`/短串） |

- **变异体①与真实代码 13 输入输出逐位一致 = 等价变异**；**变异体②精确复现报告描述的现象** ⇒ 报告 §4 属实于 F19 之前的代码，于 HEAD 为误报。
- 建议的 `n != 16 || *p` 与现有两道闸**逐字等价**（循环退出时 `p` 恰指向 `hex[16]`）= 空操作重构，非修复。
- **待裁决项撤销**：本条不需要用户拍板，也不需要行为变更。

### 1.1 误报机理 = 体检工具盲区（教训）

算子集 `<↔<=`/`==↔!=`/`&&↔||`/`+↔-` 中，`if (hex[16])` **不含任何可变异算子** ⇒ F19 闸对工具**完全隐形**（既不被杀也不进幸存统计）；附近唯一可变异的循环帽 `<` 是等价变异（差异被下游两道闸吃掉）。"HexToGuid 零直测 + 循环帽变异幸存"两项叠加被推断成真缺口，未读全函数体。

> **教训：变异幸存 ≠ 缺口。下游守卫可吃掉变异差异；分诊必须读全函数体含后置守卫。"无可变异算子的守卫"是定点体检的结构性盲区，其杀伤率结论不覆盖这类防线。**

订正落点：[体检 DevLog 追记](2026-11-08-cov-mutation-audit.md)（按 docs/README 生命周期，DevLog 勘误走追记、原文不改写）；[Reports 快照](../Reports/2026-11-08-mutation-audit.md) 产出后不更新，其 §4 以追记为准；活代码内的误报表述（`AssetsTests.cpp` 注释）已改。

## 2. 真缺口收口：桥内 TableIdOfHex 第二份解析器

[ScriptHost.cpp:373](../../Engine/Scripting/ScriptHost.cpp) `TableIdOfHex` = 同款 16 帽循环但**循环后零长度收口**，短串/超长均按截断值放行后取低 32 位。

- **可达性**：`Lemon.Table` 全 API（[Table.cs:13-44](../../Engine/Scripting/dotnet/Lemon.SDK/Table.cs)）原串直透桥，C# 侧零校验。
- **真实危害（非理论）**：已登记表 guid `123456780000beef`（低 32 = `0xbeef`）。修前 `Table.Has("beef")`、`Table.Has("123456780000beef0")`、`Table.Has("123456780000beefz")` **三者全部截断命中同一张真表**返回 true——静默错绑，作者拿到另一份数据而零告警。
- **注释过期**：自陈"AssetDatabase::HexToGuid 在编辑器层，桥内自持 mini 解析"——自 M7a 批②（2026-10-04）HexToGuid 下沉 [Engine/Assets/AssetTypes.h](../../Engine/Assets/AssetTypes.h) 起理由失效。即 2026-09-30 架构报告点名的"单一数据事实源"违背，存活至今。
- **修法**：函数体 → `return (uint32_t)assets::HexToGuid(guidHex);`，净删 12 行。依赖边**已存在**（`ScriptHost.cpp:13` 早 include `Assets/AnimEventRegistry.h`）⇒ 不新增分层边、不触 #L34。
- **口径定案（D-Q1a）**：严格 16 位，**不**对齐 C# `GuidLow32.TryOfHex` 的"<8 拒 + 剥 0x"宽松口径——Table 收完整 GUID，低 32 只是内部 id 映射；接受 8 位简写会新增静默错绑路径（两个不同 GUID 共享低 32）。坏串 = 0 → `TableStore` 拒 id 0 ⇒ 必走既有"无表"降级，**零新告警面**。

## 3. 钉板与有效性自证

- **引擎侧 +6**（`TestHexToGuidBoundary`）：17 位 / 17 位前导零形（截断会产出合法 `0xf`）/ 18 位 / 16+非 hex 尾 / 16+空格 / `0x` 前缀。**撤闸自证**：临时撤 `if (hex[16]) return 0;`（原文件备份 `/tmp`，非 git 破坏性操作）→ 重建 → `FAIL: guid: 17 digits rejected`；恢复后 `git diff --quiet` 确认与 HEAD 逐字节一致 + 复验 35,621 绿。
- **script-tests +1**（端到端，因 `TableIdOfHex` 住匿名 namespace = 内部链接不可直调）：`TableProbeBehaviour` 加坏 guid 族 4 例 ×(`Has`+`Rows`)，压缩编码 ` X{n}` 追加进既有 RtUi 槽（37→40 字节，48B 上限内，不新增槽/typeId）。
  - **修前/修后 A/B**：修前 **`X1`** + `FAIL table: bad-guid family all degrade (short/overlong/tail/0x)` exit 1 → 修后 **`X4`** + `2064 checks OK`。
  - 修前是 X1 而非开工预估的 X0：`0x` 前缀那例修前就已正确降级（`'x'` 属非 hex，触发旧循环既有 `return 0`），其余三例才错绑。
  - **顺序即归因（开工首版踩坑）**：`Expect` 是 fail-fast（`std::exit(1)`），专项钉若排在整串比对之后则永远跑不到。已重排 = 诊断 printf 提到所有断言之前必打 → 专项钉 → 整串比对。

## 4. 门禁实测（2026-11-08）

- **构建**：Release 全目标零编译警告（`ld: ignoring duplicate libraries` 属既有链接器噪声，非编译警告）。
- **ctest 4/4**（engine-tests / imgui-isolation / script-tests / pkg-pe-selftest）。
- **engine-tests 35,621**（+6；绊线**维持 35,600**——35,621 与体检后 35,615 同百位档，口径 = 防大幅缩水非逐位钉死；注释当前值随批更新）。
- **script-tests 2,064**（+1）；**vtable 60 不变**（无导出增删，layout/vtable 断言全绿机械证）；`Lemon.SDK` 公开面不变。
- **金回放三档顺序跑全 PASS mismatches=0**（零重录兑现）：sim-st avg 3.445ms / sim-mt avg 3.630ms / script 步长 avg 0.228ms（判据 ≤8ms PASS）+ 托管分配总 0B 非零窗 0 个。
- **回归 full 28/29**：唯一红 = `bench-survivor gate fps=76 < 76.5`（**既有缺口**，2026-11-03 批⑦ 登记同 band；本批零每帧面——bench 场不涉 Table 解析热路径，收口只改装载期一次性查表）。**本跑 anim-chain zh + en 双绿**（批① 那两红之一的注入抖动族本次未现）、`script-chain smoke` 绿（本批受影响面）、`guid-lint` 绿。重锚仍待用户拍板，与本批正交。

## 5. 仓外兼容性核证（用户授权只读扫描）

用户并行实机工程《妖潮渡劫》`/Users/ngcin/ZCodeProject/Embrace/game`（工作区外，**经用户明确授权只读扫一次**，零改动）：

- **确为 Table 重度消费者**：30 处调用（`WaveTableLoader.cs` / `PlayerCombat.cs`，含仓内 svr-test 没有的 `kChestsTable`）。
- **全部 7 个表 guid 输入均恰 16 位 hex** ⇒ **本批对该工程零影响**：`Yc.WavesGraveyard="0e6c200000000001"` / `Yc.ChestsTable="0e6c200000000003"`（`YcGuids.cs:47-48`）/ `G1Probe.cs:295` override `"0e6c200000000002"` / `PlayerCombat.cs:36-38` 三常量 `7e5720000010000{1,2,3}`。
- 全工程 hex 串常量逐个长度核对：唯一非 16 位者 = `"dead"`（len=4），经查是 **StateBag 键**（`PlayerCombat.cs:810/830` `bag.Set("dead", …)`）非 guid，与本批无关。
- 仓内 12 个表 guid 常量同样全 16 位（模板三源 / svr-test / ui-test / TestScript）。

## 6. 过程教训

1. **变异幸存 ≠ 缺口**（§1.1）——定点体检的算子集盲区须靠人工读全函数体补，分诊不能只看幸存清单。
2. **fail-fast 断言 harness 里，断言顺序 = 归因质量**——专项钉必须排在其覆盖的泛化断言之前，否则是死断言（§3）。
3. **zsh 下 `grep --include=*.cs` 未加引号会被 glob 展开失败**，命令报错但 `|| echo 0` 兜底会给出**假的"零命中"读数**——本次仓外扫描首轮即踩，差点据此误判"Embrace 不用 Table"。跨目录扫描必须引号包 glob，且**用文件总数反证扫描面非空**再信零命中。
4. **报告快照冻结 ≠ 误报可以不订正**：按 docs/README，Reports 不改写、DevLog 走追记、活代码注释必须改——三处落点分工明确，缺一个就会把误报留给下一个读者。

## 7. 下一步

- **M9 批② chunk 烘焙渲染 + 碰撞网格**（关键链，待用户开工令）——本批不碰其文件域。
- 敞口不变：① bench-survivor 重锚待拍（本跑 76，缺口收窄至 0.5fps）；② M8 动画系列 + M8.5 作者路径真人走查窗口（D9 并行不阻塞）；③ #34 进程抽象。
- 体检后续候选（登记不排期）：FileOps IO 面 tmp 单测 / AssetDatabase 薄测区 173 幸存 / ASAN 面钉板。**原"HexToGuid 超长串拒收待拍板"项已撤销**（误报）。
- 提交：本批改动**未提交**，待用户明确要求（AGENTS.md 纪律）。文档与代码按纪律分开提交。

## 追记（2026-11-08 同日，提交落账）

用户拍板"分两个提交：先代码后文档"，已落地：代码 `87f1e05`（fix(m9-q1)，5 文件 +48/−27）→ 文档 `535f14f`（docs(m9-q1)，6 文件 +208/−5）。§7 末条"未提交"为本 DevLog 写作时点状态，以本追记为准；提交号另回填批文件 Status 与 WIP（该回填属文档尾差，随后续文档提交落账）。分支 `test/cov-mutation-audit` 领先 `main` 12 提交、可 fast-forward，合回主线待用户定。