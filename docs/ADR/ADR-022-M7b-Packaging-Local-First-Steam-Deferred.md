# ADR-022：M7b 打包强化管线——本地单机优先，Steam/平台发行后置

- 日期：2026-11-16（M7b 批⓪ 设计定形 → 同日用户追认 + 范围收缩拍板）
- 状态：**已采纳**（D1–D12 全数拍板 2026-11-16 用户：D1–D8/D10/D11 照案追认；D9/D12 修订拍板——P1 Steam 账户 / P2 Apple Developer = 暂无，**打包先行、发行后置**；提案与理由见 [批⓪ §3](../Plans/M7b/2026-11-16-b0-design-and-kickoff.md)，[追认 DevLog](../DevLog/2026-11-16-m7b-b0-ratify-adr022.md)）
- 影响：[08 §0/§2](../EngineDesign/08-Development-Roadmap.md)（M7 行注记 + M7b 段收窄落账）、[06 §4/§6.1](../EngineDesign/06-Asset-Pipeline-Out-of-Box.md)（M7b 注记）、[04 §8](../EngineDesign/04-CSharp-Scripting.md)（批⑥ 评估报告后落拍板）、THIRD_PARTY（NSIS 行随批④ 实引时落；steamworks 行随批⑦ 挂起不落）、07 §3.5（同前两口径）、[M7b.md](../Plans/M7b/M7b.md)（批次表/判据映射）

## 背景

1. M7a 出包能力全闭（[ADR-016](./ADR-016-Standalone-Runtime-And-Minimal-Packager.md)：目录拷贝式 v1，mac/Win 干净机解包即跑）；[M7a 批⑧ §2 移交清单](../Plans/M7a/2026-10-06-b8-closeout.md) 六条（压缩/安装器/Steam/.app 签名公证/干净机安装回归/C# 保护评估/zip/登记项）= 本段输入。
2. 用户两连拍板（2026-11-16）：① P1（Steam 合作伙伴账户/appid）与 P2（Apple Developer）**均暂无**——"先实现打包这些，发布放最后"；② 优先级 = **整套流程跑通 + 真实可玩游戏**——"暂时先考虑本地单机版……能开发出一个真实可玩的游戏后再考虑 Steam 或者其他平台"（后续可能增加别的分发平台，架构须平台中立不返工）。
3. 结构性约束：便携式存档与安装器互斥（Program Files 不可写，ADR-016 D5 便携口径需演进）；LAT1 RAW 2.6× / LBA1 PCM16 解码域展开 = 压缩交底面；vtable 63（[ADR-018](./ADR-018-Script-Boundary-Vtable-Split-Placeholder.md) 拆表线 72）。

## 决策

### 段形（D12 修订拍板）

**执行链 = ① 存档 OS 用户目录迁移 → ② 资源校验 → ③ 压缩与 zip 交底 → ④ 安装器 NSIS + mac `.app`（ad-hoc）→ ⑤ 干净机 VM 安装回归 → ⑥ C# 保护评估与登记项 → ⑨ 收官 =「打包强化段」**——本地单机版全流程跑通：出包 → 安装 → 干净机可玩。
**⑦ Steam 底座 + ⑧ 成就/云档 = 挂起批**——重排条件 = **P1 账号到位 ∧ 真实可玩游戏达成**（其一先到可启动预研，正式排期届时拍板）；挂起批设计文本保留在 [批⓪ §2.7/§2.8](../Plans/M7b/2026-11-16-b0-design-and-kickoff.md)，代码面按已有账号设计（Auto-Cloud 路径 / steamcmd 配方 / facade 槽位预算），到位即插真判据不返工。

### D1–D12（权威文本）

| # | 决策 | 拍板 |
|---|---|---|
| D1 | 平台口径 | 维持 06 §6.1：windows-x64 发布 v1、macos 开发可用级；mac 商店/公证不并入 |
| D2 | 存档落位 | **双根**：包形态（`--project` 缺省 + exe 旁 `data/project.lemon` 在场）→ OS 用户目录 `%APPDATA%\<name>\saves\` / `~/Library/Application Support/<name>/saves/`；dev 形态维持项目内 `.lemon/saves/`；不可写红字退出；`name` 钉死（Auto-Cloud 路径稳定性） |
| D3 | 云档机制 | Auto-Cloud（零引擎代码 + Steam 内建冲突 UI = 08"云档冲突策略生效"载体）；RemoteStorage API 挂后续（随 ⑧ 挂起） |
| D4 | 压缩 | **A 分发层收口**（zip / NSIS LZMA / Steam chunk）；B zstd 容器 v2（LAT2/LBA2）挂起判据化（直发渠道装后盘占用实测超标再启）；C GPU 压缩纹理排除登记 |
| D5 | 校验 | FNV1a64 哈希列挂 `manifest.pkg.json`（packager 单点写）+ 包形态启动全量 + 预算门（实测定阈值进 09）；口径 = 意外损坏 + 非恶意篡改；失败红字拒启列坏文件 |
| D6 | 安装器 | NSIS（packager 模板化 .nsi）；MSIX 弃；zip 双形态并存 |
| D7 | Steam 形态 | `Engine/Platform/Steam/` flat pimpl（头不出目录）+ dlopen/LoadLibrary 动态加载 + 三态降级（缺库/Init 失败/未运行——audio 静音降级先例）+ 回调泵帧边界不入 ECS（金回放零重录）；vtable ≤+2（63→≤65） |
| D8 | 成就面 | `Unlock/Flush` 单向、无事件回推、非 Steam no-op（随 ⑧ 挂起） |
| D9 | 账号前置 | P1/P2 = **暂无**（2026-11-16 拍板）；⑦ spacewar(480) 本地全链口径保留在挂起批设计内 |
| D10 | C# 保护 | 批⑥ 三案评估（Obfuscar / NativeAOT / 不做）出报告后用户拍板落 04 §8，不预 commit 结论 |
| D11 | 范围排除 | 自研增量更新（Steam 分发内建差分）/ 深度 DRM（Steam 现成 DRM 勾选）/ 恶意篡改防护（无签名不做）/ Steam Input·Rich Presence·好友·创意工坊——全排除落账 |
| D12 | 执行序 | ⓪ → ①–⑥ → ⑨ 打包强化段先行；⑦⑧ 挂起后置（账号 ∧ 真实可玩游戏） |

### 分发面平台中立（后续平台不返工）

- 运行时唯一平台耦合点 = `Engine/Platform/Steam/`（动态加载，缺库降级）——发行后置不产生任何预置耦合；**本地单机形态（zip/NSIS/直拷）零 Steam 依赖**。
- packager 分发形态 = 分发层追加式（zip / NSIS / 将来 itch butler、其他平台各一形态），出包根布局（ADR-016）不动。

## 后果与风险

- 08 M7b 判据三态落账：**"干净机安装即玩" = 打包强化段（本段）收口**；"depot 上传成功 / 云档冲突策略生效" = **转后续段注记**（⑦⑧ 重排时勾销）。
- 存档双根判定细则风险（cwd 误触包形态）→ 批① 判定加严（exe 旁 `data/project.lemon` 在场）+ smoke 阴例钉板。
- NSIS 未签名 SmartScreen 警告 = 独立游戏常态登记；商业代码签名证书采购 = 用户后续决策（不阻塞判据）。
- 批⑥ NativeAOT 若判可行将冲击 CoreCLR 主路径（热重载 / ADR-020 反射通道 / ALC 卸载）——评估报告先行，拍板才动代码。
- B 案（zstd）触发时 THIRD_PARTY/CPM 登记随批（当前零新依赖）。

## 追记（2026-11-20，用户拍板）：mac 分发 = 非目标；编辑器打包面 = 段后支持批 S2

- **mac 分发 = 非目标**（用户："几乎没有用 mac 玩单机游戏的"；Windows 分发唯一）——D1 的"macos 开发可用级"口径不变（mac 仍为开发机 + 自测面，回归 pkg-app 步保留）；**P2（Apple Developer）从"暂无挂起"转"非目标"**——签名/公证/物理机 W5 窗口随 mac 分发一起不再等待；win→mac 出包方向关闭。
- **编辑器打包入口立项 = 段后支持批 S2**（[S2 批①](../Plans/M7b/2026-11-20-s2-b1-vm-farm-package-cli.md)）：mac 开发机 → Windows 包走 **VM/CI 农场**（批⑤ prlctl 自动化底座编排化 = `tools/package-win.sh`），**不做 zig/mingw 交叉编译**（第三编译器方言 CI 账 > 收益；VM 农场零新工具链，Unreal UAT 同思路）。架构口径 = 编排 CLI 权威 + 编辑器薄壳（批② PackagePanel 零打包逻辑——Unity Build Settings 分层纪律平移）。v1 只出包（安装验证轮留批⑤ E2E 手动档）；引擎源 = 工作树拷贝（所见即所得）。
- D12 执行序不受扰：本批为段后支持批（S1 先例），批⑥ C# 保护评估 + ⑨ 收官仍待开工。

## 范围边界（不做）

Steam Input/Rich Presence/好友/创意工坊/服务器列表；RemoteStorage 显式 API；MSIX/微软商店；mac 公证商业证书采购；GPU 压缩纹理（BC/ASTC）；深度 DRM/自研加密；自研增量更新；Linux 平台；本地化分发（Steam 内建）；反作弊；Steam/其他分发平台集成主体（⑦⑧ 挂起批 + 后续平台届时另立项）。

## 关联

- [M7b.md](../Plans/M7b/M7b.md)（批次表）/ [批⓪ 文件](../Plans/M7b/2026-11-16-b0-design-and-kickoff.md)（分域设计与测试计划）
- [ADR-016](./ADR-016-Standalone-Runtime-And-Minimal-Packager.md)（出包 v1 基线与移交）· [ADR-018](./ADR-018-Script-Boundary-Vtable-Split-Placeholder.md)（vtable 拆表线）
- [08 §2 M7](../EngineDesign/08-Development-Roadmap.md) · [06 §4·§6.1](../EngineDesign/06-Asset-Pipeline-Out-of-Box.md) · [04 §8](../EngineDesign/04-CSharp-Scripting.md) · [09 §9](../EngineDesign/09-Testing.md)
- DevLog：[开工](../DevLog/2026-11-16-m7b-b0-kickoff-design.md) · [重排](../DevLog/2026-11-16-m7b-b0-reorder-packaging-first.md) · [追认](../DevLog/2026-11-16-m7b-b0-ratify-adr022.md)
