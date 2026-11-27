# M7b 实施计划 —— 打包强化段（本地单机优先）：存档落位 / 资源校验 / zip·NSIS·.app / 干净机回归；Steam 发行后置挂起

Status: 批⓪ ✅ + 批① ✅ 2026-11-16 机器面（[批文件](./2026-11-16-b1-save-os-user-dir.md) · [DevLog](../../DevLog/2026-11-16-m7b-b1-save-os-user-dir.md)：SaveStore 双根参数化 + `Platform/UserDirs`（env 重定向 + SDL_GetPrefPath + 不可写红字）+ GameEntry 包形态判定（exe 旁 `data/project.lemon` 加严）+ 回归新步 pkg-saves/pkg-cwdtrap（full **34→36**）；门禁全绿 = 回归 36/36 / 单测 35,878 / 金回放三档零重录 / vtable 63 零新增；ADR-016 D5 修订注落账）+ **批② ✅ 2026-11-16 机器面**（[批文件](./2026-11-16-b2-pkg-integrity.md) · [DevLog](../../DevLog/2026-11-16-m7b-b2-pkg-integrity.md)：manifest.pkg.json 顶层 `files[]` FNV1a64 哈希列（packager 收件单源写）+ `VerifyPkgIntegrity` 包形态启动全量校验（坏文件逐行红字拒启）+ `Core/Fnv1a64.h` 单源 + 回归新步 pkg-corrupt（full **36→37**）；门禁全绿 = 回归 37/37 / 单测 35,903 / 金回放三档零重录 / vtable 63 零新增；预算门 svr-test 实包 423–436ms → 09 §9 登记）+ **批③ ✅ 2026-11-17 机器面 + 文档面**（[批文件](./2026-11-17-b3-zip-dist.md) · [DevLog](../../DevLog/2026-11-17-m7b-b3-zip-dist.md)：packager `--zip`（mac=zip / win=bsdtar 外呼本机工具，零新依赖，zip 步失败同步 RESULT/rc）+ 回归新步 pkg-zip（full **37→38**，解压零参跑 OK）+ **压缩率实测表落 06 §6.1**（svr-test 实包 364MiB → zip 93.7MiB=**25.7%**；LAT1 8.1%/zstd-19 6.5%——批⑥ RAW 2.6× 膨胀欠账销账；B 案判据数据面就位）；门禁全绿 = 回归 38/38 / 单测 35,903 逐位 / 金回放三档零重录 / vtable 63 / **`Engine/` 零 diff**）+ **批④ ✅ 2026-11-18 机器面 + 文档面**（[批文件](./2026-11-18-b4-installer-dist.md) · [DevLog](../../DevLog/2026-11-18-m7b-b4-installer-dist.md)：packager `--app`（mac `.app` bundle：Info.plist + MacOS/{exe,data,runtime,ICD} + Frameworks/——GameEntry exe 旁三约束满足零引擎改动；**内签名 ad-hoc**（批④ 实抓：MacOS 内 data 树与 bundle seal 不兼容 → seal/公证归 P2 窗口）+ 平铺装配期双 rpath 一次挂足）+ `--nsi <pkgRoot>` 独立模式（NSIS 模板化：MUI2 + Program Files/开始菜单/卸载器/ARP + 存档零接触 + makensis 外呼跨宿主编译——stub 包真 Win 安装器 21MiB 实出）+ 回归新步 pkg-app/nsi-template（full **38→40**）+ THIRD_PARTY/07 §3.5.1 NSIS·.app 登记 + #34 开工定 = 沿用登记；门禁全绿 = 回归 40/40 / 单测 35,903 逐位 / script-tests 2,104 / ctest 4/4 / 金回放三档零重录 / vtable 63 / `Engine/` 零 diff；VM 装卸实装面归批⑤；三分判（内签名形态 / VM 面顺延⑤ / #34 沿用登记）**已追认（用户 2026-11-18，零翻案）**——[追认 DevLog](../../DevLog/2026-11-18-m7b-b4-ratify-and-b5-go.md)）+ **批⑤ ✅ 2026-11-19 收口**（[批文件](./2026-11-18-b5-clean-vm-install.md) · [DevLog](../../DevLog/2026-11-19-m7b-b5-clean-vm-install.md)：win 真包 109MiB 自检 OK → mac `--nsi` 跨宿主安装器 47MiB → Parallels VM 快照回滚安装轮 ×2 **28 行断言逐项一致**（A1 五件含 all-users 快捷键 + ARP 原生视图 / A2 结构计数器 10/10 + 截图物证 / A3 零写入+存档落位 / A4 卸载四件 + **`%APPDATA%` 保留机器证**）；win 构建全目标绿（tests 平台债三连 + **DrawText/DrawTextEx Win32 宏碰撞改名 `DrawTextBuiltIn`/`DrawTextUtf8`** 6 文件）+ NSIS 模板 SetRegView 64/SetShellVarContext all 修订 + b5run 免密会话账户（用户拍板）；坑①–⑫全记批文件 §6）——**批⑥ ✅ 2026-11-26 机器面 + 报告面 done · 2026-11-27 D6-1 拍板（案 C）收批**（[批文件](./2026-11-26-b6-eval-and-registrations.md) · [DevLog](../../DevLog/2026-11-26-m7b-b6-eval-registrations.md) · [报告](../../Reports/2026-11-26-m7b-b6-eval-registrations.md)：C# 保护三案评估**报告就绪，D6-1 待用户拍板**（Obfuscar 可行但名字键协议压低上限 / NativeAOT 证伪——AOT 无 IL 宿主链加载不了，04 §8 原设想推翻 / 不做 = 推荐案）/ 实测三件收口 = publish 确定性成立销账（obj 清底零差异）+ ICD `api_version` 三级探测化落地（本机注册位 1.4.0 命中，零包面漂移）+ 包复现内容级成立（337 件逐位 + .app + **NSIS 逐位一致推翻 timestamp 预设**；唯一缺口 = zip 容器 mtime 判不做归一）；门禁全绿 = 回归 46/46 / ctest 4/4 / 单测 35,926 / script-tests 2,116 / `Engine/` 零 diff——**D6-1 ✅ 2026-11-27 拍板 = 案 C（不做）→ 04 §8 已修订 + 批⑥ 收批**（[追认 DevLog](../../DevLog/2026-11-27-m7b-b6-d61-ratify-close.md)））+ **批⑨ ✅ 2026-11-27 段收官**（[批⑨ 批文件](./2026-11-27-b9-closeout.md) · [收官 DevLog](../../DevLog/2026-11-27-m7b-closeout.md)：三门禁终测 = 回归 full **47/47**（final 首跑 hr 单点噪声红→隔离复跑全绿 09 §9 归因）/ 单测 **36,060** / script-tests **2,119** / ctest 4/4 + bench-survivor **87**·lights **176**·td-flow **0.068/0.045ms** + 金回放三档 **mismatches=0**（顺手修 ci-daily 金档名 m8b5→m7b-p1 换代漏改）+ vtable **61** / build-manual **17 页 rc=0**（[Manual 17-distribution](../../Manual/17-distribution.md) 发行章）+ 08 §0/§2 落账（**"干净机安装即玩"勾销**；depot/云档转后续段注记）+ D6-2/D6-3 随开工令追认（09 §9 尾注落口径）+ [真人走查清单](./2026-11-27-walkthrough-m7b.md) 交用户窗口）。段立项与 D1–D12 拍板见批⓪；**执行链 = ⓪①–⑥⑨ 全 ✅（段收官，机器面闭段；真人走查 = 用户窗口）**；**⑦⑧ 挂起后置**（重排条件 = P1 账号到位 ∧ 真实可玩游戏达成）

> 总览页惯例（M8/M8.5/M9 同款）：每批一个文件（落 `Plans/M7b/`），开工前分解到文件/行级，完工后批文件内勾销；事件流水与实测数字记 [DevLog](../../DevLog/)。本页只做拆解与验收映射；设计定形物 = [批⓪ 提案](./2026-11-16-b0-design-and-kickoff.md) → [ADR-022](../../ADR/ADR-022-M7b-Packaging-Local-First-Steam-Deferred.md)（已落账）。
>
> 输入：用户开工令 + 两连拍板（2026-11-16："开 M7b，先出规划设计文档" → "P1/P2 都没有，先实现打包这些，发布放最后" → "建议照案……暂时先考虑本地单机版，优先能把整套流程跑完、开发出真实可玩的游戏后再考虑 Steam 或其他平台"）。执行序 = M7c ✅ → M8 ✅（机器面，走查 = 用户窗口）→ M8.5 ✅ → M9 ✅（机器面 + 文档面，走查 = 用户窗口；段后支持批 S1 ✅ 2026-11-16）→ **M7b 打包强化段**。M9/M8/M8.5 真人走查窗口与本段并行不阻塞（08 §M9 收官注记口径）。

## 0. 段位定位

- **语义**：把 M7a 的「目录拷贝式出包能力」（[ADR-016](../../ADR/ADR-016-Standalone-Runtime-And-Minimal-Packager.md)）推到「**本地单机版可分发**」——存档落位 / 资源校验 / 压缩与 zip / 安装器 / 干净机安装回归 / C# 保护评估（批①–⑥ + ⑨ = 打包强化段）。**Steam 集成/云档/成就/depot（⑦⑧）挂起后置**：本地单机优先、整套"出包 → 安装 → 可玩"流程先跑通，真实可玩游戏达成 ∧ Steam 账号到位后再重排（ADR-022；后续可能增加其他分发平台——架构平台中立不返工：Steam 面隔离于 `Engine/Platform/Steam/` 动态加载，zip/NSIS 零 Steam 依赖）。[M7a 批⑧ §2 移交清单](../M7a/2026-10-06-b8-closeout.md) 六条对表见批⓪ §1。
- **08 判据口径**（§2 M7 行原文：depot 上传成功；干净机安装即玩；云档冲突策略生效）——**三态落账（ADR-022）**：`干净机安装即玩` = 本段收口；`depot 上传成功` / `云档冲突策略生效` = 转后续段注记（⑦⑧ 重排时勾销）。
- **设计基准**：[06 §4](../../EngineDesign/06-Asset-Pipeline-Out-of-Box.md)（双格式策略 + M7b 注记）/ [06 §6.1](../../EngineDesign/06-Asset-Pipeline-Out-of-Box.md)（出包流程对表 + M7b 注记）/ [04 §8](../../EngineDesign/04-CSharp-Scripting.md)（程序集保护评估登记）/ [07 §0·§3.5](../../EngineDesign/07-Porting-Matrix.md)（新依赖登记纪律 + 交付物矩阵）/ [09 §9](../../EngineDesign/09-Testing.md)（门禁口径）。
- **只消费不新建**：出包 = 现有 `lemon-packager` 单点扩展（不新工具）；降级形态 = audio 静音降级一等公民先例；SDK 隔离 = miniaudio pimpl 纪律先例；VM 自动化 = R1 反证 Parallels 先例。

## 1. 现状盘点（2026-11-16 代码/文档核实）

| # | 事实 | 对本段的含义 |
|---|---|---|
| 1 | 出包形态 = 目录拷贝 v1（ADR-016：mac/Win 双分支；干净机解包即跑已验 = mac 批⑤ + Win lavapipe W4）；zip/安装器/`.app` 未落 | ④⑤ 的起点——出包根布局不动，只加分发形态层 |
| 2 | 图集 LAT1 = RAW RGBA（实测 2.6× 膨胀，48KB→124KiB）；音频 LBA1 = PCM16 48kHz 解码域展开（ogg/mp3 源烤后更大） | D4 压缩交底面；分发层压缩（zip/NSIS/Steam chunk）可收口大头，引擎读侧可零改动 |
| 3 | 结构化资产 = JSON 直拷（ADR-016 D3 拍板）；06 §4 发布态二进制转换 + 资源校验归本段 | 校验进主线（批②）；二进制转换/加密随 B 案挂起判据化（D4/D11） |
| 4 | `manifest.pkg.json` 已入包（AssetIndex 导出，运行时快路径消费） | ② 校验清单挂靠点——同源单点扩哈希列，不另造清单 |
| 5 | 存档 = `<root>/.lemon/saves/{slot_0,settings,meta}.sav` 便携式（ADR-016 D5；OS 用户目录归 M8 的欠账未做） | ① 迁移 = **安装器硬前置**（Program Files 不可写与便携式互斥；云档前置角色随 ⑧ 挂起但安装器单因即成立）——账号无关，排首 |
| 6 | steamworks 在 THIRD_PARTY 尾注为"规划尚未引入（M7）" | 随批⑦ 挂起不登记（ADR-022 影响 note）；重排时补 P3 手备包 + 双登记 |
| 7 | Parallels Win VM 自动化先例（R1 反证 61min 零斜率 + CoreCLRHost MSVC cast 顺手修） | ⑤ 干净机安装回归 VM 载体（快照复位可重复，零外部账号依赖）；W5 真机 GPU / #M4 物理机窗口不阻塞 |
| 8 | vtable **63**（ADR-018 拆表线 72，余量 9） | Steam facade ≤+2 预算随 ⑦ 挂起冻结——**打包强化段 vtable 零新增** |
| 9 | 基线（2026-11-16 S1 后）：回归 full **34** / ctest 4/4 / 单测 **35,860**（绊线 35,800）/ script-tests **2,104** / 金回放三档零重录 / bench 门禁 survivor≥65 · lights≥55 · td-flow≤2ms | 全段零降级对表；本段为 Entry/平台层/packager 侧改动，预期金回放零重录（装配段不触 StateHash 面） |

## 2. 批次表（2026-11-16 追认定稿：①–⑥+⑨ = 打包强化段执行链；⑦⑧ 挂起后置）

| 批 | 文件 | 主题 | 预估 | 出口判据（要点） |
|---|---|---|---|---|
| ⓪ ✅ | [2026-11-16-b0-design-and-kickoff.md](./2026-11-16-b0-design-and-kickoff.md) | 设计定形 + D1–D12 拍板 + ADR-022 落账 + 08/06 修订注记 | 0.5 日（当日） | **done 2026-11-16**：文档互链无死链；零代码改动；D1–D12 全拍板（照案 + D9/D12 修订） |
| ① ✅ | [2026-11-16-b1-save-os-user-dir.md](./2026-11-16-b1-save-os-user-dir.md) | 存档落位迁移（安装器硬前置）：包形态（`--project` 缺省 + exe 旁 `data/project.lemon` 在场，ADR-016 同款判定加严）→ OS 用户目录（`%APPDATA%\<name>` / `~/Library/Application Support/<name>`）；dev 形态维持项目内；SaveStore 双根参数化 + 不可写红字 | 1–2 日 | **done 2026-11-16**：回归 36/36（+pkg-saves/pkg-cwdtrap）+ 单测 35,878 + 金回放零重录 + vtable 63 零新增 |
| ② ✅ | [2026-11-16-b2-pkg-integrity.md](./2026-11-16-b2-pkg-integrity.md) | 资源校验：`manifest.pkg.json` 每文件哈希列（自有 FNV1a64，零新依赖）+ 运行时启动全量校验 + 预算门（svr-test 包实测 ≤定数 ms）+ 损坏红字拒启 + 坏数据单测族 | 1–2 日 | **done 2026-11-16**：files[] 哈希列（packager 收件单源）+ VerifyPkgIntegrity 启动全量 + pkg-corrupt 回归步（full **36→37**）+ 单测 35,903（+25）+ 预算门 423–436ms → 09 §9 |
| ③ ✅ | [2026-11-17-b3-zip-dist.md](./2026-11-17-b3-zip-dist.md) | 压缩与 zip 分发交底（轻批）：packager `--zip` + 压缩率实测表（LAT1/LBA1/JSON 面经 zip 实测，zstd 工具对照）落 06 §6.1 + 06 §4 挂起注记（二进制转换/加密，D4/D11）| 0.5–1 日（当日） | **done 2026-11-17**：zip 出包实测解压即跑（回归 pkg-zip 步 full **37→38** + svr-test 实包 364MiB→93.7MiB 解压 rc=0/签名/exec 位保真）+ 06 §6.1 实测表落账（整包 25.7%、LAT1 8.1%、LBA1 87.1% 硬边界、B 案判据数据面）+ 引擎读侧零改动实证（`Engine/` 零 diff + 门禁全绿） |
| ④ ✅ | [2026-11-18-b4-installer-dist.md](./2026-11-18-b4-installer-dist.md) | 安装器与分发形态：NSIS 脚本（packager `--nsi <pkgRoot>` 模板化出 Win 安装包：Program Files/开始菜单/卸载器/ARP + makensis 外呼跨宿主）+ mac `.app` bundle（packager `--app`：Info.plist + MacOS/+Frameworks/ 内签名 ad-hoc；Developer ID 签名公证 = P2 账号窗口）+ zip 双形态定稿（批③ 已收）；#34 开工定 = 沿用登记；THIRD_PARTY/07 §3.5.1 登记 NSIS·.app 行 | 2 日（当日收 ④a+④b 机器证半；VM 装卸实装面归 ⑤） | **done 2026-11-18**：回归 40/40（+pkg-app/+nsi-template）+ `.app` 内零参 smoke OK + NSIS stub → 真 Win 安装器 21MiB 实出 + 单测 35,903 / 金回放三档零重录 / vtable 63 / `Engine/` 零 diff；**VM 首轮装卸即玩 = 批⑤ 收口（顺延注记）** |
| ⑤ ✅ | [2026-11-18-b5-clean-vm-install.md](./2026-11-18-b5-clean-vm-install.md) | 干净机安装回归（零账号依赖）：Parallels Win VM（快照复位可重复，R1 自动化先例）→ 安装 NSIS 包 → 四屏全流程零 C++（V1 口径复用）+ 卸载/开始菜单对表 | 1 日（跨夜收口） | **done 2026-11-19**：VM 安装即玩实录 + 快照回滚二次复跑一致（28 行断言逐项全同，单轮 ~64s）+ 截图物证（安装位真渲染）+ %APPDATA% 保留机器证；win 真包 109MiB 自检 OK + mac --nsi 跨宿主安装器 47MiB；顺手修 6 文件（tests MSVC ×2 + DrawText Win32 宏碰撞改名 + NSIS 模板 SetRegView 64/SetShellVarContext all）；物理机 W5/#M4 同场合并排期不阻塞 |
| ⑥ ✅ | [2026-11-26-b6-eval-and-registrations.md](./2026-11-26-b6-eval-and-registrations.md) | 评估与登记项：C# 程序集保护三案评估（Obfuscar / NativeAOT（04 §8）/ 不做——报告 + 拍板）+ dotnet publish 产物确定性实测 + ICD `api_version` 兜底探测化 + 包字节可复现面（bundle 收件迭代序） | 1–2 日（当日收） | **报告面 + 机器面 done 2026-11-26**：[报告](../../Reports/2026-11-26-m7b-b6-eval-registrations.md)（三案评估：推荐不做 + 触发条件；NativeAOT 证伪）+ 三登记项 = publish 确定性**销账**（清底零差异）/ ICD 三级探测**收口**（`Tools/packager/main.cpp`，本机验证零包面漂移）/ 包复现**销账**（内容级全面成立，NSIS 逐位一致推翻预设；zip mtime 判不做归一）；门禁全绿（回归 46/46 / 单测 35,926 / script-tests 2,116 / ctest 4/4 / `Engine/` 零 diff）；**D6-1 ✅ 2026-11-27 拍板 = 案 C（不做）→ 04 §8 修订 + 批⑥ 收批**（D6-2/D6-3 拟定待 ⑨ 追认） |
| ⑦（挂起·后置） | 开批建文件 | Steam 底座（设计文本 = [批⓪ §2.7](./2026-11-16-b0-design-and-kickoff.md)；重排条件 = P1 账号 ∧ 真实可玩游戏）：`Engine/Platform/Steam/` flat pimpl + 动态加载三态降级 + spacewar(480) 测试口 + `Lemon.Steam` facade（vtable ≤+2）+ THIRD_PARTY/07 登记（P3 手备包前置） | 2 日 | 挂起（ADR-022）；重排时出口判据按批⓪ §2.7 原案执行 |
| ⑧（挂起·后置） | 开批建文件 | 成就 + 云档 Auto-Cloud（设计文本 = [批⓪ §2.8](./2026-11-16-b0-design-and-kickoff.md)；随 ⑦ 挂起）：后台定义 + Unlock/Flush 门面 + 冲突策略双端验证 | 1–2 日 | 挂起（ADR-022）；08"云档冲突策略生效"判据随本批勾销 |
| ⑨ ✅ | [2026-11-27-b9-closeout.md](./2026-11-27-b9-closeout.md) | **打包强化段收官**：三门禁终测 + 金回放三档 + 08 §0/§2 落账（**"干净机安装即玩"勾销；depot/云档冲突转后续段注记**——steamcmd/depot vdf 配方文本留在批⓪ 备查）+ Manual 发行章（拟 17，本地单机口径）+ build-manual + 段收官 DevLog + 真人走查清单（安装/卸载/存档迁移/SmartScreen 实感） | 1 日（当日） | **done 2026-11-27**：回归 **47/47**（final hr 噪声红隔离复跑归因）/ 单测 **36,060** / script-tests **2,119** / ctest 4/4 / bench **87**·**176**·**0.068/0.045ms** / 金回放三档 mismatches=0（顺手修 ci-daily 金档名换代漏改）/ vtable **61** / Manual **17 页** rc=0（17-distribution 新章 + GROUPS 扩）+ 08 落账 + D6-2/D6-3 追认（09 §9 尾注）+ [走查清单](./2026-11-27-walkthrough-m7b.md) 交用户窗口 |

**段后支持批（S1/M9 先例；ADR-022 追记 2026-11-20）**：

| 批 | 文件 | 主题 | 预估 | 出口判据（要点） |
|---|---|---|---|---|
| S2 批① ✅ | [2026-11-20-s2-b1-vm-farm-package-cli.md](./2026-11-20-s2-b1-vm-farm-package-cli.md) | VM 农场编排 CLI 入库（mac 宿主 → Windows 包；mac 分发非目标 + 交叉编译不做的评估结论随 ADR-022 追记）：`tools/package-win.sh` 单一编排器（探测/tar 工作树/csproj 重锚/VM 逐段 schtasks/日志流式跟随/zip·NSIS 归集）+ `tools/vm/*.cmd.tmpl` 参数化模板（批⑤ 链收编）+ 回归 package-win-dry 步 | 1 日（当日） | **done 2026-11-20**：真包 E2E svr-test `RESULT package-win: zip=OK nsi=OK elapsed=181s => OK`（92M zip + 66M 安装器；pkg-selfcheck 696 件 closureMiss=0）+ 增量构建跨运行实证（冷 699s → 增量 101s）+ dry-run 门禁绿；坑⑬–⑱ 记批文件 §6 |
| S2 批② ✅ | [2026-11-20-s2-b2-editor-package-panel.md](./2026-11-20-s2-b2-editor-package-panel.md) | 编辑器 PackagePanel 薄壳（Unity Build Settings 分层纪律：UI 零打包逻辑）：File → 打包入口 + 参数面（形态 ×2/输出目录）+ PackageRunner 文件轮询（非线程——长任务/真取消/绕 #34 popen 债）+ 流式日志 + 前置 chips + --smoke-package 冒烟步 | 1 日（当日） | **done 2026-11-20**：回归 full **42/42**（40→42，+package-win-dry/+package-panel；bench fps=88）+ quick 8/8 + check_alignment 双语对齐 + 面板 dry-run 真包链冒烟 OK + VM 全目标构建绿（实抓 strtok_r/if-init 两处平台面已修）+ `Engine/` 零 diff；坑⑳㉑㉒ 记批文件 §6 |

> 估 **7 代码批 / 8–11 工作日**（+走查窗口缓冲；⑦⑧ 挂起不计）。批大小上限纪律（≤2k 行或 ≤3 天/批）：④ 超 3 天即拆 ④a/④b。**⑦⑧ 重排触发**（账号到位 ∧ 真实可玩游戏，其一先到可预研）= 届时用户拍板 + 08 重排注记。

## 3. 段内排序与可调点

- **关键链（2026-11-16 追认定稿）**：⓪ → ① → ② → ③ → ④ → ⑤ → ⑥ → ⑨——全部账号无关，无外部前置阻塞。
- **挂起批**：⑦⑧（Steam 底座/成就云档）——重排条件 = P1 账号到位 ∧ 真实可玩游戏达成（ADR-022）；设计文本冻结在批⓪ §2.7/§2.8，届时开工零重设计。
- ⑥（评估批）无依赖可插任意空位；P4 物理机窗口（W5/#M4）与 ⑤ 可同场，不阻塞。
- 走查窗口并行：M9/M8/M8.5 真人走查与支持期修复若触碰引擎面，门禁数字交叉污染按 M8.5 批② A/B 归因先例。

## 4. 验收判据映射（08 §2 M7b 行；ADR-022 三态口径）

| 08 判据 | 承接批 | 机器面载体 |
|---|---|---|
| 干净机安装即玩 | ④⑤⑨ ✅ | NSIS 安装包 + Parallels 全新 Win VM 快照复位安装 → lemon-game 四屏全流程零 C++ 实录；物理机 W5/#M4 同场不阻塞；**✅ ⑨ 已勾销 2026-11-27（08 落账）** |
| 出包上传 depot 成功 | ⑦（挂起） | **转后续段注记**（⑨ 落 08）；steamcmd + depot vdf 配方文本备查于批⓪；重排条件见 §3 |
| 云档冲突策略生效 | ①⑧（⑧ 挂起） | ① OS 用户目录就位 ✅ 2026-11-16（机器面收口）；Auto-Cloud 冲突双端验证转后续段注记 |
| （移交清单）压缩交底 | ③ ✅ | 压缩率实测表 + zip 出包解压即跑；06 §4/§6.1 落账（2026-11-17：整包 25.7% + B 案判据数据面就位） |
| （移交清单）C# 保护评估 | ⑥ ✅ | [评估报告](../../Reports/2026-11-26-m7b-b6-eval-registrations.md) §1（2026-11-26，推荐不做 + 触发条件）；**已拍板 2026-11-27 = 案 C（不做）落 04 §8** |

## 5. 架构债对表

| 登记项 | 触发条件 | 本段批位 | 状态预判 |
|---|---|---|---|
| OS 用户目录存档（ADR-016 D5 归 M8 欠账） | 安装器前置 | ① 收口 | 触发即收 |
| 双扫描器合并（AssetDatabase vs AssetIndex） | M8 登记项 | ② 只挂 `manifest.pkg.json` 单源，不扩写侧 | 不触发 |
| dotnet publish 确定性 / ICD `api_version` 兜底 / bundle 收件迭代序 | M7a 批⑧ §2 条5 随迁 | ⑥ ✅ 2026-11-26 | 全收口（销账 ×2 + ICD 代码落地；[报告](../../Reports/2026-11-26-m7b-b6-eval-registrations.md) §2–§4） |
| C# 程序集保护（04 §8 "M7 评估"） | M7a 批⑧ §2 条4 随迁 | ⑥ 评估报告 + 拍板 | 评估产出 |
| #M4 Windows 真机轮（D 组三态）+ W5 真机 GPU | 物理机窗口 | ⑤ 可同场合并排期（VM 先行不阻塞） | 用户窗口 |
| #34 进程抽象（posix_spawn/CreateProcessW 单源） | packager/安装器 spawn 面扩 | ④ 开工定（顺手消费或沿用登记） | 待开批 |
| #M23 vtable 拆表（ADR-018 线 72） | 槽位 ≥72 | 打包强化段 vtable 零新增；⑦ facade ≤+2 随挂起冻结 | 不触发 |

## 6. 决策点索引

D1–D12 **全数拍板 2026-11-16**（D1–D8/D10/D11 照案追认；D9/D12 修订——P1/P2 暂无、打包先行发行后置、⑦⑧ 挂起）。权威文本 = [ADR-022](../../ADR/ADR-022-M7b-Packaging-Local-First-Steam-Deferred.md)；提案过程与逐条理由见 [批⓪ §3](./2026-11-16-b0-design-and-kickoff.md)。

## 7. 关联

- [ADR-022](../../ADR/ADR-022-M7b-Packaging-Local-First-Steam-Deferred.md)（本段权威决策）· [08 路线图](../../EngineDesign/08-Development-Roadmap.md) §0 总览表 / §2 M7 行 · [06 资产](../../EngineDesign/06-Asset-Pipeline-Out-of-Box.md) §4/§6.1 · [04 脚本](../../EngineDesign/04-CSharp-Scripting.md) §8 · [07 移植矩阵](../../EngineDesign/07-Porting-Matrix.md) §0/§3.5 · [09 测试](../../EngineDesign/09-Testing.md) §9
- [ADR-016](../../ADR/ADR-016-Standalone-Runtime-And-Minimal-Packager.md)（M7a 出包现状 + M7b 预留条款）· [ADR-018](../../ADR/ADR-018-Script-Boundary-Vtable-Split-Placeholder.md)（vtable 拆表线）· [M7a 批⑧ §2 移交清单](../M7a/2026-10-06-b8-closeout.md) · [M7a.md](../M7a/M7a.md)
- DevLog：[开工](../../DevLog/2026-11-16-m7b-b0-kickoff-design.md) · [重排](../../DevLog/2026-11-16-m7b-b0-reorder-packaging-first.md) · [追认](../../DevLog/2026-11-16-m7b-b0-ratify-adr022.md)
