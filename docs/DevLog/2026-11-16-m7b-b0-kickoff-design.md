# 2026-11-16 M7b 批⓪ 开工：发行侧设计定形提案落账

## 事件

用户开工令（2026-11-16）："开 M7b，先出规划设计文档"。按 M9 批⓪ 同款流程产出设计提案（纯文档，零代码改动）：

- [M7b.md](../Plans/M7b/M7b.md)：段总览——现状盘点九条（出包 v1 起点 / LAT1-LBA1 压缩交底面 / 存档便携式与安装器互斥 / vtable 63 余量 9 等）+ 批次表 ⓪–⑨（估 11–16 工作日）+ 08 三判据映射 + 架构债对表。
- [批⓪ 设计文件](../Plans/M7b/2026-11-16-b0-design-and-kickoff.md)：M7a 批⑧ §2 移交清单六条对表落位 + 分域设计提案（存档 OS 用户目录双根 / manifest.pkg.json 挂 FNV1a64 校验清单 / 分发层压缩收口 / `Engine/Platform/Steam/` flat pimpl + 动态加载三态降级 / Auto-Cloud 云档 / NSIS 安装器 / steamcmd depot / C# 保护评估批）+ **D1–D12 决策提案 + P1–P4 前置三态**。

## 关键口径（提案，待追认）

- **无账号不空转**：Steam 合作伙伴账户（P1）暂缺时，批④ 用测试 appid spacewar(480) 本地走通全链，⑦ depot 判据挂用户窗口注记——代码面按已有账号设计。
- **云档硬前置 = 批① 存档迁移**：安装目录不可写与便携式互斥，包形态转 OS 用户目录（`--project` 缺省判定复用 ADR-016），Auto-Cloud 零引擎代码接线。
- **压缩从 A 案收口**：分发层（zip/NSIS/Steam chunk）消大头，引擎读侧零改动零新依赖；zstd 容器 v2 挂起判据化（直发渠道盘占用实测超标再启）。
- **vtable 预算 ≤+2**（63→≤65，ADR-018 线 72）：`Lemon.Steam` facade 走既有批量通道，字符串 id 复用桥面既有机制。

## 待用户

D1–D12 整批追认（或逐条修订）→ ADR-022 落账 + 批① 开工令；P1（Steam 账户三态）/ P2（Apple Developer 三态）实况告知；P3（Steamworks SDK 手备包 zip）随批④ 前置。
