# M7b 批④ 三分判追认 + 批⑤ 开工令

- 日期：2026-11-18（批④ 机器面 + 文档面同日；追认与批收口同车——三分判落账随 `feat(m7b-b4)` 提交入库）
- 关联：[批④ 批文件](../Plans/M7b/2026-11-18-b4-installer-dist.md)（§0 分判 + §6 实现期记事）· [批④ DevLog](./2026-11-18-m7b-b4-installer-dist.md) · [ADR-022](../ADR/ADR-022-M7b-Packaging-Local-First-Steam-Deferred.md) D6 · [M7b.md](../Plans/M7b/M7b.md)
- 性质：用户拍板事件——批④ 三分判正式追认（零翻案）+ 批⑤ 开工令下达。

## 追认范围（全部按推荐项，零翻案）

- **内签名形态**（批文件 §6 D-④a 实现期修订）：实抓 Contents/MacOS 内 data 树 = bundle seal 根本不可封（`--deep` 与非 deep 封签同拒，数据件被判"未签名子代码"）→ 修订 = 双 rpath 平铺装配期一次挂足 + `.app` 内零手术原样拷贝 + v1 **内签名 ad-hoc**；bundle seal / Developer ID 签名公证归 P2 账号窗口（登记项不阻塞）。
- **VM 装卸实装面顺延批⑤**：④ 出口判据「Win 安装包本机 VM 首轮装卸即玩」的 VM 面归批⑤ 收口（⑤ = 干净机安装回归专批，VM 首轮是其验收主体，顺延注记不虚标）；④ 侧 `.nsi` 模板 + `--nsi` 链零重设计直接消费。
- **#34 进程抽象沿用登记**：packager `Run/RunOk`（popen + `Quote()` 转义单点）形态统一且全绿在役，本批 makensis 外呼同形消费零扩叉；引擎级 posix_spawn/CreateProcessW 单源抽象保持登记顺延（触发条件不变：ProjectWizard 行为面 codepage 清零时一并收）。
- 追认时点基线：回归 full **40/40** / 单测 **35,903** 逐位 / script-tests **2,104** / ctest 4/4 / 金回放三档 mismatches=0 / vtable 63 / `Engine/` 零 diff。

## 批⑤ 开工令

- **批⑤（干净机安装回归）执行中（2026-11-18 令）**：对表 M7b.md 批次表⑤——Parallels Win VM 快照复位可重复（R1 反证自动化先例：`prlctl exec` 通道 + 宿主 HTTP 传件 + 挂起污染防护）→ 真包 `--nsi` 出安装器（批④ 链零重设计）→ 安装/双击/四屏全流程零 C++（V1 口径复用）+ 卸载/开始菜单/ARP 对表 + `%APPDATA%\<name>` 存档保留对表；出口判据 = **VM 安装即玩实录 + 快照复位二次复跑一致**。
- 并行敞口不变：M9/M8/M8.5 真人走查（用户窗口）；批⑥（C# 保护评估 + 三登记项）无依赖可插空位；⑦⑧ 挂起后置；W5/#M4 物理机窗口与 ⑤ 同场合并排期不阻塞。

## 落账面

- 批④ 批文件 §0 标题（「待追认」→「已追认」）+ §2 两行追认注；M7b.md 批④ 段追认注 + 批⑤ 行转「执行中」；WIP.md / AGENTS.md 状态指针同步。
- 绿点提交 `feat(m7b-b4)`（批③ 同款一任务一提交；追认落账随批入库——追认与批收口同日同车，[M7c 先例](./2026-10-09-m7c-b8-b9-ratify-and-b10-go.md)的隔日跨两批独立 docs 提交样式本次不适用）。
