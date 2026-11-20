# M7b 段后支持批 S2 批② —— 编辑器 PackagePanel 薄壳（打包入口/轮询 runner/冒烟步）

- 日期：2026-11-20（批① 绿点 `bb231ba` 后随批开工，当日收口）
- 关联：[批文件](../Plans/M7b/2026-11-20-s2-b2-editor-package-panel.md) · [批① DevLog](./2026-11-20-m7b-s2-b1-vm-farm-package-cli.md)（CLI 供给 + 工作树 tar 即 VM 编译门）· [ADR-022 追记](../ADR/ADR-022-M7b-Packaging-Local-First-Steam-Deferred.md)
- 性质：S2 批② 机器面——Unity Build Settings 分层纪律的编辑器面：**UI 零打包逻辑**，参数收集 → PackageRunner 文件轮询 → 批① CLI。

## 1. 落地面

- **PackageRunner**（`Editor/Assets/`，入 lemon-editor-core）：文件轮询架构（脚本 stdout → run.log + rc 标记，UI 线程每帧增量读；rc 文件 = Done 唯一事实源，无结论退出 = Done(-1) 响亮）；取消 = SIGTERM pidfile 真实可达（绕 #34 popen 债）；探活/终止按平台分派（POSIX kill/pkill vs Win32 OpenProcess/taskkill /T——**运行态仅 mac**，win 仅编译面）。
- **PackagePanel**（按需窗）：形态勾选 ×2（空集守卫）+ 输出目录（内置 FilePicker）+ 前置 chips（**开面板即发 dry-run 同链**，probe 行逐 token OK 绿/MISSING 红着色）+ 运行中禁改参数 + 流式日志（RESULT 高亮/恒滚尾）+ `package.*` 冒烟锚点。
- **入口**：File → 打包（Windows）…（`!Playing` 门控）；`menu.package`/`panel.package` 双语 17 key 新模块 `package.json`（check_alignment 13 模块全绿）。
- **冒烟**：`--smoke-package`（须配 --project）——Seed = 开面板 + dry-run 即发（与 CLI/回归同一条脚本链，零独立探测路径）；Verdict = 终态 + `RESULT package-win(dry-run) => OK` 双判，结论行 `package-smoke: … => OK`；回归 full 新步 `package-panel`（同 prlctl SKIP 门）。

## 2. 实录与门禁

- mac 构建零警告；**VM 全目标构建绿**（批① E2E 消费工作树 tar = 批② 代码同步进 MSVC 编译门——实抓 `strtok_r` C3861 与 `sys/signal.h` 缺头两处 POSIX 专属面，均已平台分派/纯 std::string 替代）。
- **quick 门实抓回归缺口**：Seed 挂点初版漏 `launch.smokePackage` 守卫——普通 `--smoke`（无工程）无条件启动 dry-run 吃 Error 红字 → basic/smoke-ui/hidpi 三步连带假红（`errors=1`）；修复（旗标守卫 + 注释记因）后 quick **8/8**。
- 回归 full：`PASS=42 FAIL=0`（**40→42**，+package-win-dry +package-panel；bench-survivor fps=88≥65），详见终态 summary。
- `Engine/` 零 diff；单测/金回放/ctest 零扰动（纯 Editor/tools 面）。

## 3. 坑（⑳㉑ 记批文件 §6）

- **坑⑳ Editor 新代码 = VM 全目标构建面**（strtok_r POSIX 专属，mac 有符号本机不拦 → MSVC C3861；批⑤ 坑⑥ 族第二实抓）。
- **坑㉑ if-init 声明不能嵌 `&&` 条件**（`cond && std::ifstream pf(p); pf` 编译错；拆普通块）。
- **坑㉒ 挂点必带旗标守卫**（quick 门实抓：无条件 Seed 在非本冒烟模式吃 Error 红字 → 冒烟族连带假红；回归分级门 quick 先行的直接兑现）。
