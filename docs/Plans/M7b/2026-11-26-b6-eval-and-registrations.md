# M7b 批⑥ —— 评估与登记项：C# 程序集保护三案评估 + 实测三件（publish 确定性 / ICD `api_version` 兜底探测化 / 包字节可复现面）

Status: **✅ 收批 2026-11-27（D6-1 拍板 = 案 C 不做）**（[追认 DevLog](../../DevLog/2026-11-27-m7b-b6-d61-ratify-close.md)；机器面 + 报告面 2026-11-26：publish 确定性成立销账 / ICD 三级探测落地本机验证 / 包复现内容级成立——NSIS 字节逐位一致**推翻 timestamp 预设**，唯一缺口 = zip 容器 mtime；报告 = [Reports/2026-11-26-m7b-b6-eval-registrations.md](../../Reports/2026-11-26-m7b-b6-eval-registrations.md)；门格 = 回归 full **46/46**（bench fps=88）/ ctest 4/4 / 单测 **35,926** / script-tests **2,116** / `Engine/` 零 diff / pkg-selfcheck OK ×3；D6-2/D6-3 已追认 2026-11-27 随批⑨（口径落 09 §9 尾注））

> 输入：[M7b.md](./M7b.md) §2 批⑥ 行 + [M7a 批⑧ §2 移交清单](../M7a/2026-10-06-b8-closeout.md) 条4（C# 保护评估，"源码级明文"登记 2026-10-04）/ 条5（三实测项随迁）+ [04 §8](../../EngineDesign/04-CSharp-Scripting.md) 登记原文（"AOT 为发布选项，M7 评估"）。性质 = 评估登记批：**零引擎面改动预期**（唯一代码面 = packager ICD 小改）；出口 = 评估报告 + 用户拍板落 04 §8 + 三登记项收口或推进注记。

## 0. 决策点

| # | 决策 | 状态 |
|---|---|---|
| D6-1 | C# 程序集保护三案（Obfuscar / NativeAOT / 不做） | ✅ **2026-11-27 拍板 = 案 C（不做）**（照报告推荐，零翻案）；04 §8 已修订为结论 + 重排触发条件 |
| D6-2 | ICD 兜底探测失败处置 | ✅ **已追认 2026-11-27 随批⑨**（按拟定案零翻案）：红字 + 保守默认 `1.1.0`，**不阻塞出包**（先例 = MoltenVK 未收只注记不 FAIL） |
| D6-3 | 包字节复现口径 | ✅ **已追认 2026-11-27 随批⑨**（按拟定案零翻案）：**内容级复现为准**（解压后逐件字节一致）。实测修订（2026-11-26）：目录包/.app/**NSIS 安装器**字节级全同（NSIS timestamp 预设被实测**推翻**）；唯一字节缺口 = zip 容器 mtime，判"不做归一"；口径已落 [09 §9 尾注](../../EngineDesign/09-Testing.md) |

## 1. 现状盘点（2026-11-26 代码核实）

| # | 事实（file:line） | 对本批的含义 |
|---|---|---|
| 1 | 宿主 = hostfxr 动态加载 IL 程序集：packager 合成宿主 `dotnet publish` self-contained（`Tools/packager/main.cpp:990-1032`）；编辑器 Play/热重载要求 IL（`HotReloadAssembly` 失败清表 `Engine/Scripting/ScriptHost.cpp:914` 附近） | NativeAOT 案的架构约束：AOT 产物无 IL，hostfxr 不能加载；热重载/Play 全灭 |
| 2 | 持久键按名：scene/prefab `scripts[].class` = className **持久键**（`Engine/Serialization/SceneArchive.cpp:195-201`）；字段袋 `fields` 按字段名（ADR-020）；StateBag `__f:<字段名>`（`dotnet/Lemon.SDK/StateBag.cs:21`）；热重载保值同键（`Behaviours.cs:80`） | Obfuscar 案的核心约束：改名混淆必须 keep 类名 + 持久字段名，否则现存场景/Prefab/存档断链；保护效果打折要写实 |
| 3 | typeId 通道 = 运行时托管侧拉名表：`BehaviourTypeNames()`（`ScriptHost.h:332`，`ScriptHost.cpp:1205`）→ `AttachBehaviourEx(typeId)`（`ScriptHost.h:353`）——名字表来自装配后反射 | 混淆改类名 → 名表与档内 class 不一致断链（同事实 2；运行时行为 = 名表空/错配降级） |
| 4 | ICD 清单：MoltenVK 探测路径族仅 `/usr/local/opt|lib`（`main.cpp:889-894`）；api_version 抄 `/usr/local/etc/vulkan/icd.d/MoltenVK_icd.json` 单点，抄不到静默写死 `"1.4.0"`（`main.cpp:968-984`） | 兜底探测化收口对象：①路径族缺 arm64 `/opt/homebrew` 与 env `VK_DRIVER_FILES`/`VK_ICD_FILENAMES`；②硬编码 1.4.0 可能高于包内 dylib 实际声明 → loader 校验风险；③与包内 dylib 零对账 |
| 5 | 资产收件序已确定：`entries_` relPath 升序（`AssetIndex.h:141`，sort `AssetIndex.cpp:242`）；装箱显式 sort（`AtlasBake.cpp:98-100`）；`g_written` = `std::set` 字典序（`main.cpp:240`）→ manifest `files[]` 序确定 | 可复现面的资产侧已有结构保证；**待实测证**（双跑对拍），不确定性集中在 publish 产物与容器层 |
| 6 | 基线（批⑤ 后）：回归 full 42/42 / 单测 35,903 / script-tests 2,104 / 金回放三档零重录 / vtable 63 | 本批预期全数不动（`Engine/` 零 diff；C 项只动 `Tools/packager`） |

## 2. 工作项分解

### A. C# 程序集保护三案评估（报告 → 拍板 → 04 §8）

| # | 产出 | 内容 |
|---|---|---|
| A1 | 事实盘点（入报告 §1） | 事实 1–3 的展开：宿主形态 / 持久键协议面清单 / 热重载面——三案评估的共同地基 |
| A2 | 三案分析（入报告 §2–§4） | **Obfuscar**：能力（改名/字符串加密）、许可（MIT）、接入面（publish 后处理步 = dotnet tool 外呼，零引擎改动）、keep 规则约束（类名+持久字段名+SDK 公共面）下的**残余保护效果**定性、版本/维护现状；**NativeAOT**：与 hostfxr 架构冲突论证（04 §8 原设想"AOT 为发布选项"证伪或条件化）、宿主侧大改成本 = 超范围、热重载/Play 面代价；**不做**：威胁模型实述（本地单机 + 个人开发；ILSpy 明文可读的实际风险边界） |
| A3 | 报告落账 | `docs/Reports/2026-11-26-csharp-assembly-protection-eval.md`（一次性快照口径） |
| A4 | 拍板 + 落账 | 用户拍板 D6-1 → 04 §8 修订（登记原文替换为结论 + 重排触发条件）——**✅ done 2026-11-27**（案 C；[04 §8](../../EngineDesign/04-CSharp-Scripting.md)） |

### B. 实测①：dotnet publish 产物确定性

| # | 动作 | 判据 |
|---|---|---|
| B1 | 隔离面双 publish 对拍：按 packager 同款合成宿主 csproj（`main.cpp:995-1010` 模板）指 `demo/svr-test/Assets/Scripts/Game.csproj`，同输入 publish ×2 → 双树逐件 sha256 diff（`build/repro-b6/`） | 差异文件清单（预期差异源：dll MVID / 时间戳面）；**全同 = 确定性收口销账；有差异 = 差异源定性 + 推进注记** |
| B2 | 结论落账 | 实测数据入报告 B 节 + 04 §8/06 §6.1 视结论注记 |

### C. 实测③（收口改）：ICD `api_version` 兜底探测化

| # | 文件:位置 | 改动 |
|---|---|---|
| C1 | `Tools/packager/main.cpp:889-894` | MoltenVK 探测路径族扩：`/opt/homebrew/opt/molten-vk/lib`、`/opt/homebrew/lib`（arm64 顺带补，不升移植矩阵）；env `VK_DRIVER_FILES`/`VK_ICD_FILENAMES` 注册位优先 |
| C2 | `Tools/packager/main.cpp:968-984` | api_version 三级探测：①系统注册位 JSON（路径族扫 `/usr/local/etc` + `/opt/homebrew/etc` 的 `icd.d/MoltenVK_icd.json`，取首个含 `ICD.api_version`）；②抄不到 → dlopen **包内** `libMoltenVK.dylib` + `vkEnumerateInstanceVersion` 探测实装版本；③再失败 → 红字 + 保守 `1.1.0`（D6-2，不阻塞出包） |
| C3 | 自测 | `lemon-packager-selftest` 绿 + 本机真包验证 ICD JSON 内容（api_version = 本机 MoltenVK 实际版本）+ 回归 pkg-app 步消费 |

### D. 实测②：包字节可复现面

| # | 动作 | 判据 |
|---|---|---|
| D1 | 双跑对拍：`lemon-packager --project demo/svr-test --runtime build/mac --out <a|b> --zip --app` ×2 → ①目录包逐件 sha256 diff（含 runtime/、LAT1、manifest）；②zip 容器字节对比；③`.app` 逐件 diff（`build/repro-b6/`） | 差异面定性清单：资产面（预期全同，证事实 5）/ runtime 面（随 B 结论）/ 容器面（zip mtime / NSIS timestamp，预期字节级不可复现） |
| D2 | 结论落账 | D6-3 口径追认材料 + 报告 D 节；若资产面意外漂移 = 现场归因修复（迭代序收口） |

### E. 文档落账

| # | 文档 | 内容 |
|---|---|---|
| E1 | 04 §8 | D6-1 拍板结论落账（替换"M7 评估"登记原文）——**✅ done 2026-11-27** |
| E2 | 07 §3.5 / 09 §9 | 视实测：ICD 探测化注记（07 依赖面）——**✅ done 2026-11-27（07 §3.5.1 lemon-packager 行）**；包复现口径注记（09 如涉门禁——**预期不动，09 未落**：D6-3 口径待 ⑨ 追认后再落） |
| E3 | 本页 + [M7b.md](./M7b.md) + AGENTS.md + WIP.md | 批⑥ 勾销 + 段内状态推进（⑨ 收官待开工令） |
| E4 | DevLog | `docs/DevLog/2026-11-26-m7b-b6-eval-registrations.md`（一条目一文件） |

### F. 门格

- 回归 full 全绿（本批无新步——评估批先例；packager 改动由 pkg-app/pkg-zip 既有步消费）/ 单测逐位（**现行基线 35,926 = M9 S2 后**，批文件开写时引的 35,903 为 M7b 批② 期数——过时引用订正）/ script-tests 逐位（现行 2,116）/ 金回放三档零重录 / vtable 63 / `Engine/` 零 diff。
- `lemon-packager-selftest` + 双真包自检 OK（C/D 机器证）。

## 3. 范围边界（不做）

- 混淆/AOT **实装**（拍板后另批；本批只评估 + 登记）。
- zip/NSIS 容器字节级复现工程（mtime/timestamp 清零 = 容器工具面改造；判"不做"注记，除非 D 实测推翻）。
- arm64 mac 全量移植（C1 只顺带补探测路径，07 §3.5 矩阵不升）。
- B 案二进制转换/加密（D4/D11 挂起判据不变，批③ 已交底）。
