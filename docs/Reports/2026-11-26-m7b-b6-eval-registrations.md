# M7b 批⑥ 报告 —— C# 程序集保护三案评估 + 实测三件（publish 确定性 / ICD api_version / 包字节可复现）

> 一次性快照（2026-11-26，机器实测 + 代码审读面）。输入：[04 §8](../EngineDesign/04-CSharp-Scripting.md) "AOT 为发布选项，M7 评估"登记 + [M7a 批⑧ §2 移交清单](../Plans/M7a/2026-10-06-b8-closeout.md) 条4/条5（用户 2026-10-04 问"源码级明文"）。拍板：D6-1 = **待用户**；D6-2/D6-3 = 拟定待段收官追认。批文件 = [Plans/M7b/2026-11-26-b6-eval-and-registrations.md](../Plans/M7b/2026-11-26-b6-eval-and-registrations.md)。

## 1. C# 程序集保护三案评估

### 1.1 引擎事实地基（结论的共同前提）

| # | 事实 | 依据 |
|---|---|---|
| F1 | 宿主 = **hostfxr 动态加载 IL 程序集**：packager 合成宿主 `dotnet publish` self-contained 出 runtime/，`Lemon.Entry.runtimeconfig.json` 平铺形态被 CoreCLRHost 消费 | `Tools/packager/main.cpp:990-1070` |
| F2 | **场景/Prefab 按类名持久化**：`scripts[].class` 是持久键（档内字符串直引 C# 类名） | `Engine/Serialization/SceneArchive.cpp:195-201` |
| F3 | **字段值按字段名持久化**：编辑态值袋 `scripts[].fields`（ADR-020）+ 运行时自动保值键 `__f:<字段名>` | `StateBag.cs:21`、`Behaviours.cs:80`、ADR-020 |
| F4 | **运行时名表通道**：`BehaviourTypeNames()` 装配后反射拉 C# 类型名表 → `AttachBehaviourEx(typeId)` 按下标挂载 | `ScriptHost.h:332-353`、`ScriptHost.cpp:1205` |
| F5 | 编辑器 Play / 热重载要求 IL：`HotReloadAssembly` 运行时换装，失败清表降级 | `ScriptHost.cpp:914` 附近 |
| F6 | 防护对象只有一个：`data/.lemon/bin/Game.dll`（用户脚本程序集；Lemon.SDK.dll 是引擎 SDK 本就不该混淆） | packager 双拷位点 `main.cpp:1060-1070` |

**核心矛盾一句话**：Lemon 的持久化与挂载协议（F2/F3/F4）**以名字为键**——这是设计选择（可读的 scene 文本、跨版本漂移告警、热重载保值），它决定了任何"改名字"的保护手段都要先 keep 掉这些名字，保护效果从改名这棵大树上只剩树冠。

### 1.2 案 A：Obfuscar（开源混淆）

- **形态**：MIT 许可，活跃维护（stable 2.2.x / 3.0.0-beta 系，[NuGet](https://www.nuget.org/packages/Obfuscar) / [GitHub](https://github.com/obfuscar/obfuscar)，260 万+ 下载）；`dotnet tool install Obfuscar.GlobalTool` CLI + `obfuscar.xml` 配置，天然是 **publish 后处理步**形态——packager 加可选旗标（混淆 `runtime/Game.dll` → 回填 `data/.lemon/bin`），**零引擎改动**。
- **能力**：改名（方法/字段/属性）、字符串加密、资源名处理；**无控制流混淆**（反编译出的方法体基本原样，只是符号名变 `#a1`）。
- **硬约束（keep 规则面，漏一个 = 断链）**：
  1. 类名全 keep（F2 持久键 + F4 名表——现存场景/Prefab 全靠它）；
  2. `[ShowInInspector]`/值袋字段名全 keep（F3——编辑态与存档对账）；
  3. SDK 公共面引用（F6——Game.dll 引用 Lemon.SDK，公共 API 调用点签名保真）。
- **keep 之后的残余保护**：私有方法名/局部符号改名 + **字符串加密**（唯一"内容级"项：硬编码密钥/URL 不再明文）。类结构、持久字段、方法体逻辑 ILSpy 照读——**防顺手抄，不防有心人**。
- **维护成本实述**：keep 清单随脚本字段协议演进（ADR-020 每扩一键面都要对账）；漏 keep 的故障形态 = 场景装载断链/袋对账 warn，排查链路长（构建期产物问题在运行期才炸）。
- **定性**：可行；保护上限低；对"成规模商业分发 + 有保护诉求"是唯一务实路径。

### 1.3 案 B：NativeAOT（04 §8 原设想证伪）

- 原设想（04 §8 现行文本）："NativeAOT 编译用户程序集提升启动与防反编译——CoreCLR 解释加载为主路径，**AOT 为发布选项**"。
- **证伪**：NativeAOT 产物 = 原生可执行/共享库，**不含 IL**。而本引擎宿主链（F1）只能加载 IL 程序集——"AOT 出 Game.dll 照旧加载"这条路**不存在**（hostfxr/Assembly.Load 均不可能）。若走"宿主也 AOT + 用户代码静态链入"，等于换宿主架构：Entry 工程化重做、批量 API 反向静态链接、事件队列签名重做——**超出"发布选项"范畴**；且编辑器 Play/热重载（F5）必须 IL，AOT 形态在编辑器内不可调试，作者工作流断裂。
- **可行子集 = ReadyToRun（crossgen2）**：R2R 产物保留 IL（hostfxr 可加载、编辑器链兼容），收益 = 启动提速；**保护 = 零**（IL 照读）。属"启动优化"不属"程序集保护"，与本批主题仅半交集——登记注记，不进三案主线。
- **定性**：与现行架构不可行；仅当未来"独立发行形态"专项立项（宿主 AOT 化大改）才重开。**04 §8 原文需修订**。

### 1.4 案 C：不做（现状默认）

- **威胁模型实述**：本地单机分发（ADR-022 段定位）、个人开发者、无在线资产/账号/反作弊面。混淆针对的唯一威胁 = "拿到包的人用 ILSpy 读 `data/.lemon/bin/Game.dll` 还原脚本逻辑"。
- **实际损失面**：引擎模板/demo 脚本本就公开在仓库（Templates/vs-survivor 等）——可读脚本本来就是引擎交付物的一部分；用户脚本 = 用户自己的创作，是否保护是**项目主**而非引擎的关切。引擎目前没有需要保护的商业逻辑（引擎本体是 C++，C# 面是薄壳）。
- **定性**：不是"做不做得动"的问题，是"值不值得"——现阶段收益趋零。登记"默认不做 + 重排触发条件"即可销账，不是欠账挂起。

### 1.5 推荐与触发条件（D6-1 待拍板）

**推荐 = 案 C（不做）**：当前威胁模型下收益趋零；案 A 保留为"未来有保护诉求的项目"的务实路径（接入面已论证零引擎改动，随时可加）；案 B 架构不符，随"独立发行形态"专项才可重开。04 §8 修订为结论 + 触发条件："成规模商业分发 ∧ 项目主提出保护诉求 → 案 A；发行形态专项立项 → 案 B 重评估"。

## 2. 实测①：dotnet publish 产物确定性 —— **收口（确定性成立）**

实测（vs-survivor 夹具，osx-x64 self-contained，合成宿主同款模板，`build/repro-b6/`）：

| 对拍 | 结果 |
|---|---|
| 双 publish（增量复用，两份独立宿主目录） | **仅 `Host.dll` + `Host.pdb` 两件不同**——差异源 = 合成宿主工程自身（packager 每次在 temp 建宿主目录，绝对路径入 PDB/程序集）；**该两件恰在 packager 剪除清单内**（`main.cpp:1043`），包面零影响 |
| publish A vs C（Game.csproj **obj/bin 清底重编**） | **零差异**——SDK `<Deterministic>` 面成立，MVID 逐位稳定 |
| runtime/ 其余全树（Game.dll/Lemon.Entry.dll/自含 runtime 数百件） | 全部逐位一致 |

**结论**：同输入双 publish 产物确定性成立（唯一漂移件为宿主自身且被剪除）→ M7a 批⑧ 条5 该登记项**销账**。未来若差异面扩大（SDK 升级引入时间戳面），差异源已在本轮定性，重测脚本 = `build/repro-b6/run-det.sh`（不入库，配方记本报告）。

## 3. 实测③（收口改）：ICD `api_version` 兜底探测化 —— **收口（本机验证 + 编译面）**

改动 = `Tools/packager/main.cpp`（唯一代码面，见批文件 §2.C）：

1. MoltenVK 探测路径族补 arm64 brew 前缀两档（`/opt/homebrew/opt|lib`）；
2. api_version 三级探测：①注册位 JSON（env `VK_DRIVER_FILES`/`VK_ICD_FILENAMES` 指名列优先 → 两个 brew etc 前缀 `icd.d/*.json` 字典序扫描，只收 `library_path` 含 MoltenVK 的清单）→ ②dlopen 包内 dylib 经 `vkGetInstanceProcAddr(NULL)` 取 `vkEnumerateInstanceVersion` 实装探测 → ③红字 + 保守 `1.1.0`（D6-2：不阻塞出包）；
3. 旧版两坑收口：单点 `/usr/local/etc` 路径（缺 arm64/env/过滤）+ 抄不到静默写死 `1.4.0`（可能虚高于包内 dylib 实装 → loader 校验拒载面）。

验证：selftest rc=0（`pe-selftest: OK`）；真包验证 `ICD api_version = 1.4.0（注册位 /usr/local/etc/vulkan/icd.d/MoltenVK_icd.json）`（本机注册位实值恰为 1.4.0——旧硬编码值即源自本机）；pkg-c（新二进制）与 pkg-a（旧二进制）**逐位一致** = 改动零包面漂移。②③两级为纯降级路径，本机注册位恒在场无法黑盒构造——以编译面 + 代码审读面交付（诚实记录）。

## 4. 实测②：包字节可复现面 —— **收口（内容级成立，容器级近全绿）**

双包对拍（同夹具 ×2 `--zip --app` + NSIS stub 双跑，`build/repro-b6/DIFF-REPORT.txt`）：

| 面 | 结果 |
|---|---|
| 目录包（337 件 115MiB：runtime/ + data/ + LAT1 + manifest + baked） | **逐位一致**（资产收件序结构保证：`entries_` relPath 升序 `AssetIndex.h:141` + 装箱显式 sort `AtlasBake.cpp:98` + `g_written` 字典序 `main.cpp:240`——实测兑现） |
| `.app` bundle | **逐位一致** |
| **NSIS 安装器**（stub 包根双跑） | **逐位一致**——**推翻"NSIS 头含编译时间戳"预设**（现代 NSIS 3.x 同输入字节稳定），D6-3 口径据此收紧 |
| zip 容器 | **字节级不同（唯一不可复现面）**——容器内 mtime 记录（`/usr/bin/zip` 外呼，批③ 零新依赖口径不为此引入 `touch`/`-X` 归一面）；**解压内容已证一致**（目录包逐位同） |

**结论**：**内容级复现全面成立**（目录包/.app/NSIS 安装器字节级）；唯一字节面缺口 = zip 容器 mtime，判"不做归一"（容器工具面改造 vs 收益——分发渠道按内容校验，字节级 zip 复现无消费方）→ D6-3 拟定口径：**"复现以内容级为准（解压后逐件字节一致）；zip 容器字节不复现（mtime），已实测登记"**。M7a 批⑧ 条5"包字节可复现面"登记项**销账**。

## 5. 登记项处置汇总

| 登记项（M7a 批⑧ 条4/条5） | 处置 |
|---|---|
| C# 程序集保护评估（04 §8） | 报告（§1）→ **D6-1 待用户拍板** → 04 §8 修订 |
| dotnet publish 产物确定性 | **销账**（§2 确定性成立） |
| ICD `api_version` 兜底探测化 | **收口**（§3 代码落地 + 本机验证） |
| 包字节可复现面（bundle 收件迭代序） | **销账**（§4 内容级成立；迭代序已有结构保证，实测兑现） |
