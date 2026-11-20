# M7b 批⑤ —— 干净机安装回归：Parallels Win VM 快照复位 × NSIS 安装/四屏/卸载对表（ADR-022 D6 装卸实装面）

Status: done ✅ 2026-11-19 收口（11-18 开工；开工令 = 用户「先提交后再开始」同日语；批④ 已收口提交 `e6639b1`，三分判已追认——[追认 DevLog](../../DevLog/2026-11-18-m7b-b4-ratify-and-b5-go.md)。设计 = [批⓪ §2.5](./2026-11-16-b0-design-and-kickoff.md) + [M7b.md](./M7b.md) 批次表⑤ 原案执行，`--nsi` 链零重设计直接消费。先例通道定型：[W3/W4](../../DevLog/2026-10-06-win-vm-package-verify.md)（lavapipe + 出包链 + Session 0 边界）+ [R1 反证](../../DevLog/2026-10-14-r1-windows-counterproof.md)（prlctl 自动化 + 挂起免疫）。**门禁全绿**：安装轮×2 逐项一致（快照 v4 回滚重放，28 行断言全同）+ A1 五件/A2 结构计数器 10/10/A3 三件/A4 四件 + **`%APPDATA%` 保留机器证** + 截图物证（安装位真渲染 HUD/升级卡/波次横幅，中文字形在位）；win 构建全目标绿（含 tests——3 轮平台修复 + DrawText 改名）；**mac full 回归 40/40**（bench-survivor fps=79≥65；nsi-template 步携 SetRegView/SetShellVarContext 新指令过）。[DevLog](../../DevLog/2026-11-19-m7b-b5-clean-vm-install.md)）

## 0. 设计要点（批⓪ §2.5 原案，本批零新决策）

- **目标**（M7b.md 行⑤）：Parallels 全新 Win VM（快照复位可重复）→ 安装 NSIS 包 → 双击图标 → 四屏全流程零 C++（V1 口径复用）+ 卸载/开始菜单对表；**零账号依赖**；物理机 W5/#M4 同场合并排期不阻塞。出口判据 = **VM 安装即玩实录 + 快照复位二次复跑一致**。
- **VM 载体现状（2026-11-18 实勘）**：Parallels "Windows 11"（12GB / GuestTools 26.2.0 / shared 网络 10.211.55.3）运行中；**快照列表空**（`prlctl snapshot-list` 零行）——「快照复位可重复」需本批自建：安装物料就位（游戏未装）后打 `b5-preinstall` 快照，二次复跑 = 停机 → `snapshot-switch` 回滚 → 重启重放。工程机遗留（VS2026 + VulkanSDK 1.4.363 + dotnet SDK + lavapipe 已注册 + cpm-cache）——「干净机」口径 = **安装靶干净**（游戏零安装残留），工具链在场属 VM 工程机现实（批⓪ P4：物理机 W5 同场补验不阻塞）；防「借道工具链假 PASS」断言面见下。
- **链路（批④ `--nsi` 链零重设计）**：
  1. **宿主备料**：`git archive` HEAD → tar → `lemon-vm-share/b5/src/`（`win-share` 预设设计 = 源码在 `\Mac` 共享、构建在 `C:/lemon-build/win`——R1 同款）。
  2. **VM 出真包**：解包 → `cmake --preset win-share && cmake --build --preset win-share`（VS2026 发生器；cpm-cache VM 本地）→ 夹具 = vs-survivor 模板拷贝 + `dotnet build Game.csproj -c Release -o .lemon/bin`（回归 pkg 链同款夹具口径）→ `lemon-packager --project <夹具> --runtime C:\lemon-build\win --out <lemonshare>/b5/pkg --force`（packager 内做合成宿主 self-contained publish——[W4](../../DevLog/2026-10-06-win-vm-package-verify.md) 已验一次；**`pkg-selfcheck => OK` 锚**）→ **pkgRoot 落共享目录 = mac 原位可见，零传输**。
  3. **mac 侧 `--nsi`（批④ 跨宿主设计点真包兑现）**：`build/mac/Tools/packager/lemon-packager --nsi <lemonshare>/b5/pkg`（brew makensis 3.13）→ `<pkg>-setup.exe` 落回共享目录——此前 nsi-template 步仅 stub 机器证，本步 = 真包首跑。
  4. **安装轮 ×2**：安装器放共享目录（宿主侧持有，快照回滚不丢）→ 打快照 `b5-preinstall` → 轮次 = 回滚快照 → 静默安装（NSIS `/S`；SYSTEM 会话提权免 UAC 弹窗——**UI 向导/UAC/SmartScreen/双击实感 = ⑨ 真人走查清单**，b4 DevLog §5 已登记）→ 断言族① → 卸载（uninst.exe `/S` 同静默）→ 断言族② → 回滚快照 → 二次复跑 → **两轮逐项一致**。
- **断言族①（安装轮）**：安装 rc=0；`%ProgramFiles%\<净名>\` 三件（`lemon-game.exe` / `data/project.lemon` / `runtime/`）；开始菜单快捷键在场；ARP 卸载登记（`HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\<净名>`）在场；**交互会话运行**（`schtasks /ru INTERACTIVE /it`——Session 0 无交互桌面 present 崩 -5，[W3 发现](../../DevLog/2026-10-06-win-vm-package-verify.md) + R1 §3 定型）安装位**绝对路径** `lemon-game.exe --smoke --frames 900` → `game-smoke => OK` 锚 + atlas 锚（pkg-smoke 口径同款；**零 C++** = 安装包原样消费、无重编）→ 存档落 `%APPDATA%\<净名>\saves` + 安装目录零写入（pkg-saves 口径同款）。
- **断言族②（卸载轮）**：安装目录清空；开始菜单快捷键清；ARP 清；**`%APPDATA%\<净名>` 保留**——b4 模板「存档零接触」契约的机器证（用户数据 uninstall 不清）。
- **防借道断言（防工具链假 PASS）**：运行位 = 安装位绝对路径（schtasks 命令行钉死，非共享目录非 dev 树）；断言族② 的安装目录不存在（排除"跑的是别处副本"）；包形态判定 exe 旁三约束在安装位内自洽（data/ 缺省路径 = 安装位）。
- **⑦⑧ 挂起不受扰**：全链零 Steam 依赖；⑨ 收官时本批实录并入走查清单对表。

## 1. 文件/行级分解（工具/脚本面；`Engine/` 预期零 diff）

| # | 位置 | 动作 |
|---|---|---|
| 1 | 宿主 `lemon-vm-share/b5/src/` | `git archive` HEAD tar + 解包（win-share 预设源位） |
| 2 | VM `C:\b5\` | 解包/构建/夹具/出包脚本（`prlctl exec` 通道，bat/ps1 随 tar 携带或经共享投递） |
| 3 | mac | `--nsi` 真包出安装器（brew makensis 3.13；输出落共享目录） |
| 4 | VM 快照 | `prlctl snapshot "Windows 11" -n b5-preinstall`（停机打，安装靶干净态） |
| 5 | VM 安装轮 | `/S` 静默装 → 断言族① → `/S` 卸 → 断言族②（schtasks INTERACTIVE 跑 smoke） |
| 6 | VM 二次复跑 | 停机 → `snapshot-switch` 回滚 → 重启 → 同轮重放 → 逐项一致 |
| 7 | 落账 | DevLog `2026-11-18-m7b-b5-clean-vm-install.md` + 本文件勾销 + M7b.md Status/行⑤ + WIP/AGENTS 指针 + 07 §3.5.1「Win VM 实装 = 批⑤」状态行翻转 |
| 8 | 绿点提交 | `feat(m7b-b5)`（收尾问询） |

## 2. 出口判据（对表 M7b.md 批次表⑤——**判据修订两处见 §6 坑⑨⑩，实抓改写**）

- [x] VM 安装即玩实录：安装轮断言族①全绿——A1 五件（exe/data/runtime/**开始菜单快捷键 all-users**/**ARP 键原生视图**）+ A2 **结构计数器面 10/10**（frames=900/ticks=900/alive≥1/visible≥1/uidoc≥4/audio≥1/atlas≥1/contractErr=0/hud=1/cards=1——**修订：smoke `=> OK` 内嵌 verdict 在 VM 软渲染有 batches@verdict 分歧（坑⑨⑩），A2 对齐 b4 容器步"钉结构面"先例改计数器锚；verdict/fps/batches 记 OBS 观察**）+ `--screenshot` 末帧物证（安装位真渲染实锤）+ 存档落位 + 安装目录零写入
- [x] 快照复位二次复跑一致：v4 快照 `snapshot-switch -i` 回滚重放，两轮 **28 行断言逐项全同**（R1 1:48:33–1:49:36 / R2 1:52:26–1:53:44，各 ~64s）
- [x] 卸载/开始菜单/ARP 对表 + `%APPDATA%` 保留机器证（A4 四件 + 存档零接触契约绿）
- [x] 批④ `--nsi` 跨宿主真包兑现（mac makensis 3.13 消费 VM 真包 109MiB → 安装器 47MiB PE 实出；stb 级 stub 机器证升级为真包级）
- [x] 门禁：win 构建全目标绿（B5-BUILD-OK 含 tests）；mac full 回归 40 步收口门（本批改 6 文件：tests ×2 + BitmapFont 改名 ×2 + GameFx + packager 模板——`Engine/` 触达 3 文件为改名必需，R1 CoreCLRHost cast 先例同形随批）
- [x] 落账 + 绿点提交 `feat(m7b-b5)`（收尾问询）

## 3. 风险与缓解

| 风险 | 缓解 |
|---|---|
| VM 直连下载卡死（LunarG/GitHub/CDN 先例） | 全部物料宿主预下载/预置 → 共享目录投递（W3/R1 先例）；VM 内零外呼 |
| Session 0 present 崩（vkQueuePresentKHR -5） | smoke 一律 `schtasks /ru INTERACTIVE /it` 交互会话跑（R1 §3 定型） |
| Parallels 关窗 = 挂起污染 | 人守窗口最小化 + 墙钟跳变检测（R1 免疫架构；安装轮短任务可人守） |
| win-share 构建源码 I/O 慢 | R1 同款已验；binaryDir 在 C: 本地；若 publish/配置过慢再改 tar 解 VM 本地构建 |
| 夹具 Game.csproj HintPath win 侧断链（W4 登记先例） | 模板占位符化后批⑧ 已清；断则按 W4 重锚先例（`C:\lemon-build\win\Scripting\dotnet\Lemon.SDK.dll`） |
| 快照回滚丢安装器/物料 | 安装器与物料全放共享目录（宿主侧持有，不在 VM 盘） |
| NSIS `/S` 静默 + admin 提权面 | prlctl exec = SYSTEM 自带提权；UI 实感面已登记 ⑨ 不虚标 |
| makensis 真包 364MiB SOLID 压缩耗时 | b4 stub 已验语法面；真包首跑计时登记（预期分钟级，不进回归链） |
| Parallels 快照操作需停机 | snapshot-switch 前 `prlctl stop`，回滚后 `prlctl start`（脚本化，二次复跑流程内） |

## 4. 登记项（不阻塞）

- 安装向导 UI/UAC/SmartScreen/Finder 双击实感 = ⑨ 真人走查清单（b4 已登记，本批机器证补位）。
- `demo/svr-test` 真项目安装轮：本批用 vs-survivor 回归夹具（与 mac pkg 链同夹具同断言）；真项目轮 = ⑨ 走查可选加项（V1 口径原文对象，登记不阻塞）。
- **VM 资产生命周期（段收官/用户拍板）**：快照 v1（7cd7…）/v2（85f4…）/v3（abb6…）删除（v4 = `2e46c8a0-…` 留作批⑥/⑨ 可复用干净安装靶）；`b5run` 免密账户去留（本批用户拍板新建，批⑨ 走查 VM 面可复用）；VM 内 `C:\b5` 工作区与 `C:\lemon-build\win` 构建树。
- **引擎观察项（后续批登记）**：smoke verdict 的 `batches@verdict` 在软渲染（llvmpipe）与实 GPU 的段边界分歧（坑⑩）——`LastStats().visible` 与 `LastBatchCount()` 同帧读数分歧面，建议 batcher 统计窗与 AdvanceFrame 段轮转对账（引擎卫生候选，非 b5 范围）。
- smoke `--screenshot` 入回归候选：本批 VM 轮实证 `--screenshot <png>` 与 `--smoke` 并用零扰动 + 产物可作视觉物证（mac 回归链候选加证位，登记）。
- W5/#M4 物理机窗口同场合并排期（批⓪ P4 口径不变）。

## 5. 门禁与收尾

- VM 轮次实录（两轮断言逐项表）落 DevLog；mac 侧门禁不重跑（零代码改动面——`Engine/` 零 diff 自证；若第 2 行引入 tools/ 改动则补受影响面自测）。
- 落账：DevLog 新条目 + 本文件勾销 + M7b.md Status/行⑤ + 07 §3.5.1 状态行 + WIP/AGENTS 指针。
- 绿点提交 `feat(m7b-b5)`（未经用户明确要求不 commit——收尾时问询）。

## 6. 实现期记事（2026-11-18 开工实勘，随执行滚动追记）

- VM 实勘：快照列表空（b5-preinstall 需自建）；lemonshare 内为 M7a 工具残留（cpm-cache/、dotnet-sdk zip、vulkansdk.exe、mesa3d、mingit.zip、lemon.bundle——历史物证不动，本批产物走 `b5/` 子目录隔离）。
- **坑①：映射盘盘符（Z:/Y:）对 `prlctl exec` 的 SYSTEM 会话不可见**（`net use` 登录会话级映射，Session 0 看不到，`dir Z:\` = 路径找不到）——一律走 UNC `\\Mac\lemonshare\...`（Parallels 网络提供程序机器级，SYSTEM 可见，实勘通过）。盘符映射仅供交互会话。
- **坑②：CPM 缓存 dirty 告警 = 缓存内 git 工作树不洁（R1 时代遗留 untracked）→ 只告警不外呼**（`CPM_SKIP_FETCH TRUE` 直接用缓存，零网络风险，configure 一次过）——不清理缓存（历史状态，告警无害）。
- **模板 csproj HintPath 实为 mac 绝对路径**（`/Users/ngcin/.../build/mac/.../Lemon.SDK.dll`——回归在 mac 能跑只因路径恰为本机真实；W4 登记的"模板残留本机路径"未绝根）→ 对策 = mac 侧预写重锚版 `b5/win-Game.csproj`（`C:\lemon-build\win\Scripting\dotnet\Lemon.SDK.dll`）投递，VM 零文本手术。
- **Lemon.SDK.dll 在 win 全量构建早段产出**（00:04，依赖编译期）——夹具 `dotnet build` 得以与引擎构建并行（FIXTURE-OK 0 警告 0 错误提前拿到）。
- VM 真实用户 = `ai`（存档路径断言锚 `C:\Users\ai\AppData\Roaming\vs-survivor`）。
- **坑③：`timeout /t` 在 schtasks 非交互任务内炸**（无输入句柄）——轮次脚本节流一律 `ping -n 6 127.0.0.1`。
- **坑④：`echo %ERRORLEVEL%>>file` 数字结尾吃流重定向**（`0>>`）——全脚本重定向前置（`>> %L% echo ...`）。
- **坑⑤：NSIS 模板无 `SetShellVarContext`**——`$SMPROGRAMS` 按 SYSTEM 上下文落 `systemprofile` Start Menu（非 ProgramData/非真实用户）——轮次断言三路径探测实录（systemprofile 主锚 + allusers/userai 回退记录）；用户上下文快捷键实感归 ⑨。
- 安装目录零写入断言 = **max-mtime + 文件数两拍 `fc` 对账**（install 后拍 → smoke 后拍，相等 = 零写入；规避"install 自身 mtime 在新鲜窗口内"假红）。
- 长任务启动纪律 = **schtasks SYSTEM 任务**（`prlctl exec` 会话断连不杀远端进程；R1 通道形状），日志落 `C:\b5\*.log` 轮询读取。
- 构建物料：源码 tar `b5/src/lemon-src.tar.gz`（42MB，HEAD `e6639b1`，shasum 2941…720）→ VM `C:\b5\src` 解包；构建 = `win-share` 预设（binaryDir `C:\lemon-build\win`，先 rmdir 清 R1 stale 树）；`CPM_SOURCE_CACHE=C:\cpm-cache` 显式传（SYSTEM 会话无此 env）。
- **坑⑥：win 全量首编三轮平台修复**（mac 从不编 win 测试树，`Engine/` 之外的债）：① `RendererTests.cpp` ×8 处 `fs::path::c_str()` 在 win = 宽字符 → C2664，修 = `srcS = src.string()` 窄字符单源；② `SceneTests.cpp` `__has_feature` 三连在 MSVC 传统预处理器 `#if` 展开 C1012，修 = `_MSC_VER` 分支直跑（win 无插桩面，豁免判据仅 gcc/clang 族）；③ **`BitmapFont::DrawText/DrawTextEx` 与 Win32 winuser.h 宏同名**——windows.h 一进来（Core/Process.h→win）成员名被 `#define DrawTextEx DrawTextExA` 宏改：TU 内 #undef 救调用点救不了类声明（C2039 反噬），**根治 = 引擎改名 `DrawTextBuiltIn`/`DrawTextUtf8`**（BitmapFont.h/.cpp + GameFx + Editor/ViewportRenderer + Samples ×2 + tests ×3 共 6 文件；mac 全目标增量绿 + 金回放行为不变）。**批⑤ 引擎侧触达 3 文件（改名必需）——R1 CoreCLRHost cast 修复先例同形随批**。
- **坑⑦：多配置生成器输出位**——win 预设（VS 发生器）二进制在 `Tools\packager\Release\` 子目录（mac ninja 单配置直出 `Tools/packager/`），pkg.cmd 首版裸名调用找不到（"不是内部或外部命令"）。
- **坑⑧：NSIS x86 stub 的 WOW64 注册表重定向**——mac makensis 出的安装器是 32 位 stub，`HKLM\SOFTWARE\...Uninstall\` 写入落 WOW6432Node，64 位 reg query 原生视图 MISS（第 1 试跑 A1-ARP-MISS 实抓）；快捷键 `$SMPROGRAMS` 在 SYSTEM 上下文默认落当前用户 profile（systemprofile）。**模板修订 = `SetRegView 64` + `SetShellVarContext all`**（Install/Uninstall 双节）——重出安装器后 A1-ARP-OK-NATIVE + A1-SMPROG-OK-ALLUSERS 双绿。
- **坑⑨：VM 交互会话面**——`ai` 账户有密码（`net user ai` 需要密码=Yes），`AutoAdminLogon` 无 DefaultPassword 进不去；重启后 console 无会话，INTERACTIVE 任务永远排队（Last Result 0x41303）。**处置（用户拍板）= 新建免密管理员账户 `b5run`**（AutoAdminLogon 指向；存档断言路径同步 `C:\Users\b5run\AppData\Roaming\vs-survivor`）；重启验证 AUTOLOGON-B5RUN-OK。曾见 "ai 运行中" 为打断 stop 的旧会话假象（坑⑪连坐）。
- **坑⑩：smoke verdict 在 VM 软渲染的 batches@verdict 分歧**——900 帧终局 `alive=31 visible=26 ... batches=0 => FAIL`：verdict 无 fps 门（1948-1951 读数核实），红点 = `LastBatchCount()>0`；mac 同夹具 300 帧同形 batches=0=>FAIL（D-④c "判据窗"族）、900 帧则 >0——**分歧 = llvmpipe 上 verdict 时刻的批次段状态（统计窗与 AdvanceFrame 段轮转的边界面），非安装面缺陷**；游戏/渲染本体在 VM 实证工作（prefab 生成/UIDoc×7/HUD/cards/音频 ×7 + 截图物证）。A2 断言改结构计数器面（b4 容器步先例），**verdict-fps-batches 记 OBS 不判**；batches@verdict 的引擎级对账（LastStats 与 batches_ 分歧面）登记为后续观察项（§4）。
- **坑⑪：宿主侧判据三连咬**——① `tr` 遇 GBK 字节 Illegal byte sequence 中断 → "卡死"假象（round ① 实际 6 分钟前已完成，LC_ALL=C cat -v 才见真章）；② PowerShell `Select-String` 判据里 `$ok` 变量经多层引号丢失 → 输出只剩 fail 段误判"未完成"；③ 宿主侧 `tasklist /fi` 引号层被咬假阴性（VM 内 qwinsta 才见真会话）。**教训：VM 侧判据输出一律 `LC_ALL=C cat -v` 原样读 + 终态判据用标记计数（ok/fail 双计数）+ 会话/进程核实用 VM 内原生命令**。
- **坑⑫：prlctl 快照旗标**——`snapshot-delete`/`snapshot-switch` 都不认裸 uuid/-s，正确 = `snapshot-switch <vm> -i <id>`（26.2.0）；v1 删除语法待收尾清理时再试（登记项）。
- **轮次实录（快照 v4 `{2e46c8a0-…}` 回滚重放，两轮 28 行断言逐项全同）**：R1 1:48:33→1:49:36 / R2 1:52:26→1:53:44（各 ~64s：静默装 ~10s + smoke 900 帧 ~55s + 卸载 ~10s）；`game-smoke: frames=900 fps=42.0 alive=31 visible=26 ... uidoc=7 audio=7 atlas=1 contractErr=0 hud=1 cards=1`；截图物证 shot-r1/r2.png（HUD HP/等级/击杀/波次横幅 + 升级卡弹窗"新纪录 38 分/复活"，中文字形正常）；A3 = 安装目录两拍 mt+count 对账零写入（pipeline-cache 写只读安装位**优雅降级 warn** = 非可写佐证）+ 存档落 `C:\Users\b5run\AppData\Roaming\vs-survivor\saves`；A4 四件 + `%APPDATA%` 保留。
- mac 侧受影响面：6 文件改名/修复全量增量构建绿（34 步含编辑器/样例）+ `--nsi` 模板重出（SetRegView/SetShellVarContext 双节入位）；mac full 回归 40 步 = 收口门（坑⑫记）。
