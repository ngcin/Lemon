# M7b 批⓪ —— 设计定形：范围切分 + D1–D12 决策 + 测试计划

Status: done ✅ 2026-11-16 文档面（**D1–D12 全数拍板 2026-11-16 用户**：D1–D8/D10/D11 照案追认；D9 两次拍板——P1 Steam 账户 / P2 Apple Developer = 暂无；D12 两次修订——打包先行、发行后置，终态 **⑦⑧ 挂起**（重排条件 = 账号到位 ∧ 真实可玩游戏达成）；[ADR-022](../../ADR/ADR-022-M7b-Packaging-Local-First-Steam-Deferred.md) 落账 + 08/06 修订注记生效；**批① 待开工令**。本批零代码改动）

> 输入：用户开工令（2026-11-16："开 M7b，先出规划设计文档"）+ 两连修订（"P1/P2 都没有，先实现打包这些，发布放最后" → "建议照案……暂时先考虑本地单机版，优先能把整套流程跑完、开发出真实可玩的游戏后再考虑 Steam 或其他平台"）+ [08 §2 M7 行](../../EngineDesign/08-Development-Roadmap.md) + [M7a 批⑧ §2 移交清单](../M7a/2026-10-06-b8-closeout.md) 六条 + [ADR-016](../../ADR/ADR-016-Standalone-Runtime-And-Minimal-Packager.md)。现状盘点见 [M7b.md §1](./M7b.md)，不复制。**执行链 = ①–⑥ + ⑨「打包强化段」；⑦⑧ 挂起后置**（设计文本冻结在 §2.7/§2.8，重排时零重设计）。

## 0. 前置条件三态（**P1/P2 已拍板 2026-11-16 = 暂无**——打包强化段 ①–⑥+⑨ 全部账号无关，无外部阻塞）

| # | 前置 | 三态/拍板 | 影响 |
|---|---|---|---|
| P1 | Steam 合作伙伴账户（\$100）+ 本作 appid | **拍板 2026-11-16（用户）：暂无** | **⑦⑧ 整体挂起后置**（ADR-022）——重排条件 = 账号到位 ∧ 真实可玩游戏达成；挂起批内 ⑦ 用测试 appid **spacewar(480)** 本地走通全链、⑧ 后台配置与云档冲突真验证、depot 上传随 ⑨ 注记——代码面按已有账号设计，到位即插真判据，不空转不返工 |
| P2 | Apple Developer（Developer ID 证书 + 公证） | **拍板 2026-11-16（用户）：暂无** | ④ `.app` 结构 + ad-hoc 签名；公证挂窗口登记（\$99/yr 采购决策归用户） |
| P3 | Steamworks SDK 手备包（zip） | 待备（随 ⑦ 挂起不急） | ⑦ 开工硬前置（网络阻断先例 = miniaudio，ADR-015 M1）；落 `Engine/Platform/Steam/thirdparty/` + THIRD_PARTY 登记 |
| P4 | Win 物理机窗口（W5 真机 GPU + 批⑥ #M4 D 组三态） | 用户窗口 | ⑤ VM（Parallels，R1 反证先例）口径先行判据成立；物理机同场补验不阻塞 |

## 1. 移交清单对表（M7a 批⑧ §2 六条 → 批位与处置）

| 移交条 | 批位 | 处置提案（已拍板） |
|---|---|---|
| 1 压缩/加密/增量更新（LAT1 RAW 2.6× 交底） | ③ + D4/D11 | 压缩 = 分发层收口（D4-A）；加密/二进制转换挂起判据化（D11）；增量更新排除（Steam 分发内建差分） |
| 2 安装器（NSIS/MSIX 二选一）/ Steam（动态加载+云档+成就+depot）/ `.app` + 签名公证 | ④ / ⑦⑧（挂起） / ④（P2 挂窗） | D6 拍 NSIS；Steam 按 D3/D7/D8 + ⑦⑧ 挂起 |
| 3 干净 Win 物理机安装回归 | ⑤ | VM 载体先行（P4 不阻塞）；物理机与 W5/#M4 同场 |
| 4 C# 程序集保护评估（Obfuscar vs NativeAOT，04 §8） | ⑥ | 评估报告 + 拍板（D10，不预 commit 结论） |
| 5 dotnet publish 确定性/缓存；ICD `api_version` 兜底探测化；包字节可复现面（bundle 收件迭代序） | ⑥ | 实测界定，收口或登记推进 |
| 6 zip 分发形态 | ③④ | packager `--zip`；与安装包并存为双形态 |

## 2. 设计提案分域（执行链批号；⑦⑧ = 挂起批设计冻结文本）

### 2.1 存档落位迁移（批①，D2）

- **形态判定复用 ADR-016 同款并加严**：`--project` 指定（= dev 形态）→ 维持 `<root>/.lemon/saves/`（demo/测试零迁移负担，既有 smoke/script-tests 全走显式 root 不受扰）；`--project` 缺省 **且 exe 旁 `data/project.lemon` 在场**（= 包形态，防 cwd 误触）→ **OS 用户目录**。
- **目录**：Windows `%APPDATA%\<name>\saves\`、mac `~/Library/Application Support/<name>/saves/`（`<name>` = `project.lemon` name；**v1 不加 company 字段**——项目重命名 = 手动迁档一次，登记不阻塞；`name` 同时钉死将来 Auto-Cloud 云档路径，不轻改）。
- **实现面**：SaveStore 已是 root 参数化（`Engine/Assets/SaveStore.h`）——改动集中在 GameEntry 装配段的 root 决策 + 目录创建；三件套（slot_0/settings/meta）与 `.bak` 轮转逻辑不动。**OS 目录不可写 = 红字响亮退出**（不静默回退安装目录——本就不可写；与 entryScene 红字纪律同源）。
- **前置角色**：安装器硬前置（Program Files 不可写与便携式互斥）——本段单因即成立；云档前置角色随 ⑧ 挂起顺延。

### 2.2 资源校验（批②，D5）

- **清单挂靠 `manifest.pkg.json`**（AssetIndex 导出单源扩哈希列——packager 写、运行时读，不另造清单；dev 形态 `.lemon/manifest.json` 不校验，回退扫描既有）。
- **哈希 = 自有 FNV1a64**（与 StateHash/guid 哈希同源纪律，零新依赖）；口径 = **意外损坏 + 非恶意篡改检测**（位翻转/截断/坏拷贝），非防恶意攻击（无签名，D11 落边界）。
- **运行时启动全量校验**（包形态）：全部入包文件逐项对账；失败 = 红字列出坏文件 + 拒启。**预算门**：svr-test 实包实测校验耗时 ≤ 定数 ms（批② 实测定阈值并进 09 登记；超预算 = 降采样策略再议，不做静默跳过）。
- 单测族：roundtrip / 坏字节拒载 / 清单缺项 / 长度不符；回归新步 = packager selftest 注入坏字节 → lemon-game 拒启红字锚。

### 2.3 压缩与分发形态交底（批③，D4）

- **A 案（拍板）= 分发层压缩**：packager `--zip` 出 zip（直发渠道）；NSIS 安装包自带压缩（将来 Steam depot chunk 同理）——**引擎读侧零改动、零新依赖、加载路径零变**。
- **交底面实测表落 06 §6.1**：LAT1 RAW（2.6×）、LBA1 PCM16（解码域展开）、JSON 直拷三类经 zip（与 zstd -19 工具对照）实测压缩率与装后盘占用——用数据关闭/触发 B 案。
- **B 案挂起判据化**：zstd 容器 v2（LAT2/LBA2 压缩位，version 通道既定）——触发条件 = 直发渠道装后盘占用实测超标；引入时 zstd 进 THIRD_PARTY + CPM。
- **06 §4 挂起注记**：结构化二进制转换/轻度加密随 B 案同一触发器（"加载快"已有分帧异步管线兜底、"轻度混淆"价值待用户明示需求）。

### 2.4 安装器与分发（批④，D6）

- **NSIS（拍板）**：脚本化/CI 友好/无签名可安装（SmartScreen 警告 = 独立游戏常态，登记不阻塞）；packager 模板化生成 .nsi → 出安装包（Program Files / 开始菜单 / 卸载器）。MSIX 弃（未签名安装信任链麻烦，商店形态超范围）；Inno Setup 不并案（NSIS/MSIX 二选一是移交清单既定面）。
- **mac**：`.app` bundle 结构（Info.plist + MacOS/ + Frameworks/，packager mac 分支产出）+ ad-hoc 签名；Developer ID 签名 + 公证 = P2 账号窗口（拍板 = 暂无）。
- zip 双形态定稿（③ 若未并此收）；#34 进程抽象（packager spawn 面）开工定顺手消费或沿用登记；THIRD_PARTY/07 §3.5 登记 NSIS 行（实引时落）。超 3 天拆 ④a（Win NSIS）/④b（mac `.app`）。

### 2.5 干净机安装回归（批⑤）

Parallels 全新 Win VM（快照复位可重复，R1 先例自动化面）→ 安装 NSIS 包 → 双击图标 → 四屏全流程零 C++（V1 口径复用）+ 卸载/开始菜单对表。**零账号依赖**；物理机 W5/#M4 同场合并排期不阻塞。

### 2.6 评估与登记项（批⑥，D10）

- **C# 保护三案评估**：Obfuscar 混淆（成本/与热重载兼容面/防逆向强度）/ NativeAOT（04 §8 登记：CoreCLR 主路径兼容面、加载时长、反射/ADR-020 字段元数据通道影响——实测）/ 不做（self-contained DLL 明文交底）→ 报告落 `docs/Reports/` + 用户拍板落 04 §8。
- **三登记项**：dotnet publish 产物确定性（同输入两轮 publish 对比）/ ICD `api_version` 兜底探测化 / bundle 收件迭代序（包字节可复现面）——收口或登记推进注记。

### 2.7 Steam 底座（批⑦，D7；**挂起·后置**——设计冻结，重排时按此执行）

- **落位 `Engine/Platform/Steam/`**（平台层；依赖向下合规：Entry/ScriptHost 消费）。**flat C 面 + pimpl 纪律同 miniaudio 先例**：steam_api 头不出本目录，`SteamApi.cpp` 内持函数表。
- **动态加载**：`dlopen("libsteam_api.dylib")` / `LoadLibrary("steam_api64.dll")`——**缺库 / `SteamAPI_Init` 失败 / Steam 未运行 = 降级**（LOG 一行，audio 静音降级一等公民先例），游戏逻辑零感知；`steam_api` dylib/dll 由 packager 拷入包根（SDK 许可允许运行时库随游戏分发，THIRD_PARTY 登记条款照实写）。
- **回调泵**：`SteamAPI_RunCallbacks` 挂主循环帧边界（GameEntry 装配段专属；**编辑器进程不接 Steam**；不入 ECS 系统 → 零 StateHash 面 → 金回放零重录结构性保证）。
- **测试口（P1 暂无下的实锚）**：dev = 项目根 `steam_appid.txt`（480 = spacewar）本地 Init/回调实锚；包形态 = packager 按 appid 写或 Steam 运行时环境自带。
- **C# facade**：`Lemon.Steam`（`Available` / `Unlock(id)` / `Flush`）走既有批量通道——字符串 id 经桥面既有字符串机制（KeyStr/表行先例），**vtable 预算 ≤+2 槽**（`steamStateGet` + `steamUnlock`，63→≤65；ADR-018 线 72 余量 ≥7）。

### 2.8 成就与云档（批⑧，D3/D8；**挂起·后置**——设计冻结）

- **云档 = Steam Auto-Cloud**：Steamworks 后台配置批① 的 OS 用户目录路径 → 零引擎代码、Steam 客户端后台同步、**冲突 = Steam 内建对话框与按时间戳策略**（判据"云档冲突策略生效"的载体，随本批勾销）。存档面小（三文件）无需显式分件。RemoteStorage API（自绘冲突 UI、C# 可见）挂后续。
- **成就 = 后台定义 + 单向门面**：Steam 后台配成就 id；游戏侧 `Lemon.Steam.Unlock(id)` → `SteamUserStats::SetAchievement` + `Flush` 时 `StoreStats`；**v1 无解锁事件回推**（成就展示归 Steam overlay/UI）；非 Steam 态 = no-op（dev 红字一次）。

### 2.9 收官（批⑨ = **打包强化段收官**）

三门禁终测 + 金回放三档 + 08 §0/§2 落账（**"干净机安装即玩"勾销；depot 上传 / 云档冲突 / mac 公证 = 转后续段或账号窗口注记**；steamcmd + depot vdf 模板/配方文本留本文件与 §2.7/2.8 备查）+ Manual 发行章（拟 `17-distribution`，本地单机口径）+ build-manual 零错 + 段收官 DevLog + 真人走查清单（安装/卸载/存档迁移/SmartScreen 实感）。**⑦⑧ 重排触发**（账号到位 ∧ 真实可玩游戏，其一先到可预研）= 届时用户拍板 + 08 重排注记 + 开批建文件。

## 3. 决策点 D1–D12（**全数拍板 2026-11-16**；权威文本 = [ADR-022](../../ADR/ADR-022-M7b-Packaging-Local-First-Steam-Deferred.md)）

| # | 决策 | 拍板 |
|---|---|---|
| D1 | 平台首发口径 | ✅ 照案：维持 06 §6.1——windows-x64 发布 v1、macos 开发可用级 |
| D2 | 存档落位 | ✅ 照案：双根（判定加严 = exe 旁 `data/project.lemon` 在场）；`<name>` 单段目录；不可写红字退出 |
| D3 | 云档机制 | ✅ 照案：Auto-Cloud；RemoteStorage 挂后续（随 ⑧ 挂起） |
| D4 | 压缩方案 | ✅ 照案：A 分发层收口；B zstd 容器挂起判据化；C 排除登记 |
| D5 | 校验策略 | ✅ 照案：FNV1a64 清单 + 启动全量 + 预算门 |
| D6 | 安装器 | ✅ 照案：NSIS；MSIX 弃 |
| D7 | Steam 集成形态 | ✅ 照案：动态加载三态降级 + flat pimpl + vtable ≤+2（随 ⑦ 挂起冻结） |
| D8 | 成就面 | ✅ 照案：Unlock/Flush 单向无回推（随 ⑧ 挂起冻结） |
| D9 | 账号前置 | ✅ 拍板 2026-11-16：P1/P2 = 暂无——打包链先行；⑦⑧ 挂起后置（重排条件 = 账号 ∧ 真实可玩游戏） |
| D10 | C# 保护 | ✅ 照案：⑥ 评估后拍板（报告 + 用户决策，不预 commit） |
| D11 | 范围排除 | ✅ 照案：自研增量更新 / 深度 DRM / 恶意篡改防护 / Steam Input·Rich Presence·好友·创意工坊全排除 |
| D12 | 执行序 | ✅ 拍板（两修订）：⓪→①→②→③→④→⑤→⑥→⑨ 打包强化段；⑦⑧ 挂起后置 |

## 4. 测试计划（轻量清单，细化随批文件）

- **新回归步（预估 full 34→36，随批实落）**：① 包形态存档步（零参启动 + OS 目录写入断言，env 重定向 tmp 防污染 + cwd 误触阴例）；② 校验步（packager selftest 注入坏字节 → 拒启红字锚）。（④ 安装包回归 = ⑤ VM 专批载体；⑦ Steam 降级位随挂起批。）
- **单测**：SaveStore 双根/不可写红字；清单 roundtrip/坏数据族；FNV 对拍。
- **VM 回归**：⑤ Parallels 安装即玩四屏实录（自动化对齐 R1 先例）。
- **金回放**：全段零重录预期（Entry/平台层/packager 侧不触 StateHash 面；打包强化段 vtable 零新增）。
- **门禁零降级**：bench 三门禁（survivor≥65/lights≥55/td-flow≤2ms）+ checks 绊线 35,800 维持。

## 5. 风险与缓解

| 风险 | 缓解 |
|---|---|
| `--project` 缺省判定被 dev 误触（cwd 内 data/ 恰在场） | 判定加严：exe 旁 `data/project.lemon` 在场才走包形态（ADR-016 布局对表）+ ① smoke 阴例钉板 |
| NSIS 未签名 SmartScreen 警告 | 独立游戏常态登记；商业代码签名证书采购 = 用户后续决策（不阻塞判据） |
| dotnet publish 确定性可能受 SDK 版本/绝对路径影响 | ⑥ 实测界定（同输入两轮 diff），不达标 = 登记边界注记 |
| ⑥ NativeAOT 若判可行冲击 CoreCLR 主路径（热重载/ADR-020 反射/ALC 卸载） | 评估报告先行，拍板才动代码 |
| （挂起批风险随行）Steam overlay 与 Vulkan/MoltenVK 兼容未知 | ⑦ 重排时走查项 + 禁 overlay 启动配置兜底登记 |
| B 案（zstd）触发时引入新依赖 | THIRD_PARTY/CPM 登记随批（当前零新依赖） |

## 6. 不在本段（防蔓延）

Steam Input/Rich Presence/好友/创意工坊/服务器列表；RemoteStorage 显式 API；MSIX/微软商店；mac 公证商业证书采购；GPU 压缩纹理（BC/ASTC）；深度 DRM/自研加密；自研增量更新；Linux 平台；本地化分发（Steam 内建）；反作弊；**⑦⑧ Steam 集成主体与其他分发平台集成（挂起/后续立项——本地单机优先，真实可玩游戏后再议）**。

## 7. 批⓪ 收尾动作（✅ 2026-11-16 全落）

- ✅ [ADR-022](../../ADR/ADR-022-M7b-Packaging-Local-First-Steam-Deferred.md) 落账（D1–D12 权威文本 + 段形 + 平台中立条款）。
- ✅ [08 §0/§2](../../EngineDesign/08-Development-Roadmap.md) 收窄注记（判据三态：干净机安装即玩 = 打包强化段收口；depot/云档冲突 = 转后续段）。
- ✅ [06 §4/§6.1](../../EngineDesign/06-Asset-Pipeline-Out-of-Box.md) M7b 注记。
- THIRD_PARTY / 07 §3.5：NSIS 行随批④ 实引时落；steamworks 行随批⑦ 挂起不落（ADR-022 影响注记）。
- ✅ [M7b.md](./M7b.md) Status 转执行链定稿；Manual 章规划位随批⑨。

## 8. 门禁（本批 = 纯文档）

文档互链无死链（本文件 + M7b.md + ADR-022 + 三份 DevLog 互链）；零代码改动（基线引用 = WIP 2026-11-16：回归 full 34 / 单测 35,860 / script-tests 2,104 / vtable 63 / ctest 4/4）。
