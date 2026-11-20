# M7b 批⑤ —— 干净机安装回归：Parallels Win VM 快照复位 × NSIS 安装/四屏/卸载对表

- 日期：2026-11-19 收口（11-18 开工同令）
- 关联：[批文件](../Plans/M7b/2026-11-18-b5-clean-vm-install.md)（坑①–⑫全记）· [批④ DevLog](./2026-11-18-m7b-b4-installer-dist.md)（`--nsi` 链供给）· [W3/W4](./2026-10-06-win-vm-package-verify.md)（Session 0/lavapipe 先例）· [R1](./2026-10-14-r1-windows-counterproof.md)（prlctl 自动化先例）· [ADR-022](../ADR/ADR-022-M7b-Packaging-Local-First-Steam-Deferred.md) D6
- 性质：M7b 批⑤ 机器面收口——**出口判据"VM 安装即玩实录 + 快照复位二次复跑一致"达成**。

## 1. 链路（批④ `--nsi` 零重设计直接消费）

源码 tar（HEAD `e6639b1`）→ `win-share` 预设 VM 全量构建（**B5-BUILD-OK 含 tests**——首编三轮平台修复见批文件 §6 坑⑥）→ 夹具（vs-survivor 模板拷贝 + 重锚 csproj + `dotnet build`）→ win packager 真包 `pkg-selfcheck: files=321 bytes=109MiB closureMiss=0 => OK`（self-contained win-x64 publish + vulkan-1.dll 闭包）→ **mac packager `--nsi` 真包首跑** → 安装器 47MiB PE（makensis 3.13 跨宿主）→ 快照 `b5-preinstall-v4` 回滚 × 安装轮 ×2。

## 2. 轮次实录（28 行断言逐项全同）

| 断言面 | R1（1:48:33–1:49:36） | R2（1:52:26–1:53:44，快照回滚后） |
|---|---|---|
| A1 安装五件 | EXE/DATA/RUNTIME/**SMPROG-ALLUSERS**/**ARP-NATIVE** 全绿 | 同 |
| A2 结构计数器 | frames=900/ticks=900/alive≥1/visible≥1/uidoc≥4/audio≥1/atlas≥1/contractErr=0/hud=1/cards=1 **10/10** | 同 |
| A2 观察位 | OBS-VERDICT-FAIL-SOFTRENDER（batches@verdict 分歧，批文件 §6 坑⑩） | 同 |
| A2 物证 | shot.png（HUD HP/等级/击杀/波次 + 升级卡"新纪录 38 分/复活"，中文字形正常） | 同 |
| A3 | 安装目录两拍零写入 + 存档落 `C:\Users\b5run\...\saves` | 同 |
| A4 卸载 | INSTDIR-GONE/SMPROG-GONE/**ARP-GONE**/APPDATA-KEPT 全绿 | 同 |

单轮 ~64s：静默装 ~10s（NSIS `/S`，SYSTEM 提权免 UAC）+ smoke 900 帧 ~55s（llvmpipe fps=42，llvmpipe 真渲染——`game-smoke: frames=900 alive=31 visible=26 uidoc=7 audio=7 ...`）+ 卸载 ~10s。

## 3. 实抓修订（六件，批文件 §6 同款详记）

1. **win 测试树平台债三连**：`fs::path::c_str()` 宽字符 C2664 ×8 / `__has_feature` MSVC 预处理 C1012 / **`DrawText·DrawTextEx` 与 Win32 宏同名**（TU 内 #undef 救不了类声明 → C2039 反噬）→ 根治改名 `DrawTextBuiltIn`/`DrawTextUtf8`（6 文件；mac 全目标增量绿，行为不变金回放零重录口径）。
2. **NSIS 模板修订**：`SetRegView 64`（x86 stub WOW64 重定向 → ARP 原生视图 MISS 实抓）+ `SetShellVarContext all`（SYSTEM 上下文快捷键落 systemprofile）——双节入位，重出安装器后 A1 双绿。
3. **VM 交互会话**：`ai` 有密码 → AutoAdminLogon 进不去（INTERACTIVE 任务 0x41303 永排队）→ **用户拍板新建免密管理员 `b5run`** 专供 smoke 会话（存档断言路径同步）。
4. **多配置输出位**：win 预设二进制在 `Release\` 子目录（mac ninja 直出）。
5. **宿主侧判据三连咬**：`tr` GBK 中断假"卡死"/PowerShell 变量丢失假"未完成"/`tasklist /fi` 引号层假阴性——判据纪律三条进批文件 §6 坑⑪。
6. **pipeline-cache 在只读安装位优雅降级**（warn 不炸）——反向佐证 A3 零写入断言可信。

## 4. 门禁

- win 构建全目标绿（B5-BUILD-OK 含 tests——第 5 轮增量 90s 收口）。
- mac 侧：6 文件全量增量构建绿（34 步）+ packager 重编 + `--nsi` 重出；**full 回归 40/40**（bench-survivor fps=79≥65；nsi-template 步携 SetRegView/SetShellVarContext 新指令过 = 模板修订与回归锚兼容）。
- 快照/资产清理登记：v1–v3 删除、v4 留作批⑥/⑨ 干净靶、`b5run` 去留——批文件 §4。

## 5. 关联

- 权威决策：ADR-022 D6（安装器）；批⓪ §2.5（本批设计）；批④ 批文件 §6（`--nsi` 跨宿主设计）
- 下一步：批⑥（C# 保护评估 + 三登记项，无依赖可插空位）；⑨ 收官（本批实录并入走查清单）
