# M7b 段后支持批 S2 批② —— 编辑器 PackagePanel 薄壳（打包入口 + PackageRunner 文件轮询 + 冒烟步）

Status: done ✅ 2026-11-20（批① 绿点 `bb231ba` 后随批开工，当日收口；门禁全绿：mac 构建零警告 + VM 全目标构建绿（批① E2E 即门）+ check_alignment 13 模块对齐 + 回归 full **42/42**（40→42，+package-win-dry/+package-panel；bench-survivor fps=88）+ quick 8/8；`Engine/` 零 diff。坑⑳㉑㉒ 记 §6）

## 0. 设计要点（批① §0 架构口径的编辑器面）

- **薄壳纪律（Unity Build Settings 分层平移）**：面板零打包逻辑——参数收集（产物形态 ×2 + 输出目录）→ 驱动批① `tools/package-win.sh` → 流式日志 + RESULT 单一结论行 + 前置 chips。chips 与门禁同源 = **开面板即发 `--dry-run`**（秒级，同一条脚本链，无独立探测路径）。
- **PackageRunner = 文件轮询（非 线程+popen）**：脚本 stdout 重定向到运行目录 `run.log` + rc 标记文件，UI 线程每帧 `Poll()` 增量读。选型理由：VM 冷构建分钟级长任务，轮询无线程生命周期/管道死锁面；取消 = SIGTERM 对 pidfile **真实可达**（绕开 M8.5 批⑭ #34 popen 债）；rc 文件在场 = Done 的唯一事实源（无结论退出 = Done(-1) 响亮）。**平台口径 = 运行态仅 mac 宿主**（本链定义）；win 侧仅编译面——批⑤ 实证 VM 全目标构建含 `lemon-editor-core`，进程 API 按平台分派（POSIX kill/pkill vs Win32 OpenProcess/taskkill /T）只为编译通过。
- **跨工程复用**：`PackageRunner` 入 `lemon-editor-core`（ImGui 无关，单测面）；面板/冒烟经 `EditorApp::Pkg()` 共享单例（单飞语义 = Running 期间 Start 拒绝）。
- **known 边界（面板文案如实）**：取消只断本地编排树，VM 侧已 kick 的 schtasks 段自然跑完留产物（编排脚本语义）。

## 1. 文件/行级分解

| # | 位置 | 动作 |
|---|---|---|
| 1 | `Editor/Assets/PackageRunner.{h,cpp}`（新，core） | 文件轮询 runner：Start/Poll/Cancel/GetState/ExitCode/ResultLine/Snapshot（行环 1024）；shell 单引号转义单源；探活/终止按平台分派 |
| 2 | `Editor/Panels/PackagePanel.cpp` + `BuiltInPanels.h` 声明（新） | 面板：形态勾选 ×2（空集守卫）/输出目录（内置 FilePicker OpenDir）/前置 chips（probe 行逐 token 着色）/开始·取消（运行中禁改参数）/流式日志子区（RESULT 行高亮/恒滚尾）/`testhooks::Stash("package.*")` |
| 3 | `Editor/Panels/Panels.cpp` + `EditorAppChrome.cpp` File 菜单 | 注册（按需窗 OpenByDefault=false）+ `menu.package` 项（`!Playing` 门控，邻居同款） |
| 4 | `Editor/App/EditorApp.h` + `EditorAppSmokePackage.cpp`（新） | `pkgRunner_` 成员 + `Pkg()` 访问器；`--smoke-package` 旗标 + AnySmokeMode；Seed（开面板 + dry-run 即发）/Verdict（终态 + RESULT 行双判，结论行 `package-smoke: … => OK`） |
| 5 | `Editor/EditorEntry.cpp` + `EditorApp.cpp` | 旗标解析 + 须配 --project 守卫 + 播种/裁决挂点 + 60Hz 帧率下限名单 |
| 6 | `Editor/Strings/{zh-CN,en}/package.json`（新）+ panels/chrome 各 +1 key | 双语 17 key（对齐检查绿）；CMake 注入 `LEMON_PACKAGE_SCRIPT`（脚本绝对路径单源——LEMON_TEMPLATE_DIR 同口径） |
| 7 | `tools/editor-regression.sh` | +`package-panel` 步（同 prlctl 门；`--smoke-package --frames 420`） |

## 2. 门禁

- 构建零警告（mac）+ **VM 全目标构建绿**（批① E2E 即该门——批② Editor 代码随工作树 tar 进 VM，MSVC 实抓 `strtok_r` C3861 已修；POSIX 专属 API 禁入 Editor 新代码）。
- `check_alignment.py` 双语对齐绿（13 模块全 key 对齐 + tr() 字面量全在场）。
- 回归 full 全绿（`package-panel` 新步计入汇总；`package-win-dry` 批① 步并存）。
- 面板 dry-run 冒烟 = 真脚本链（`RESULT package-win(dry-run) => OK` 进 runner 环 + 裁决）。
- `Engine/` 零 diff；单测/金回放零扰动。

## 6. 坑（S2 批② 实抓）

- **坑⑳：Editor 新代码 = VM 全目标构建面**——`strtok_r`（POSIX 专属）mac 有此符号本机构建不拦，MSVC C3861 响亮（批⑤ 坑⑥ 同族第二实抓）；防线 = 批① E2E 消费工作树 tar 即批② 编译门 + 本条目；纯 std::string 分词替代。
- **坑㉑：`if (cond && std::ifstream pf(path); pf)` 编译错**——C++17 if-init 声明不能嵌在 `&&` 条件内（clang C2760/C2065 族）；拆普通块。
