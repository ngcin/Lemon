# M7b 批① —— 存档落位迁移：包形态 → OS 用户目录（安装器硬前置）

Status: done ✅ 2026-11-16 机器面（开工令 = 用户「开① 存档 OS 用户目录迁移（安装器硬前置，vtable 零新增）」；设计 = 批⓪ §2.1 + ADR-022 D2 拍板照案执行。**门禁全绿**：回归 full **36/36**（34→36：pkg-saves + pkg-cwdtrap 两新步）/ 单测 **35,878**（+18 恰为新断言数）/ 金回放三档 mismatches=0 / bench survivor 80 · lights 211 · td-flow 0.040·0.032ms / ctest 4/4 / vtable 63 零新增；[DevLog](../../DevLog/2026-11-16-m7b-b1-save-os-user-dir.md)）

> 输入：[ADR-022 D2](../../ADR/ADR-022-M7b-Packaging-Local-First-Steam-Deferred.md)（权威文本）/ [批⓪ §2.1](./2026-11-16-b0-design-and-kickoff.md) / [M7b.md §2 批次表](./M7b.md) 行①。基线（2026-11-16 S1 后）：回归 full 34 / 单测 35,860（绊线 35,800）/ script-tests 2,104 / vtable 63 / ctest 4/4 / 金回放三档零重录。

## 0. 设计要点（D2 已拍板，本批零新决策）

- **形态判定（加严）**：包形态 = `--project` 缺省 **∧** exe 旁 `data/project.lemon` 在场（防 cwd 误触；build 树零参启动照旧红字退出——`LoadProjectFile(exeDir/data)` 失败即 rc=1 的既有行为不动）。dev 形态（`--project` 指定）维持 `<root>/.lemon/saves/` 逐位不变。
- **包形态存档目录**：`%APPDATA%\<name>\saves\` / `~/Library/Application Support/<name>/saves\`（`<name>` = project.lemon name；v1 无 company 段——将来 Auto-Cloud 云档路径钉死不轻改）。基目录解析 = **SDL_GetPrefPath(nullptr, name)**（SDL3 org 空串 = 不加公司段，实测源码 cocoa/unix 分支同证；目录自动创建）。
- **测试重定向单源**：env `LEMON_USERDATA_DIR` 优先于 SDL 基目录——回归/单测防污染真机用户目录（批⓪ §4「env 重定向 tmp」拍板项）。
- **不可写红字退出**：OS 目录不可建/不可写（probe 写入失败）= `LEMON_ERROR` + rc=1，**不静默回退**（安装目录本就不可写；entryScene 红字纪律同源）。
- **不迁移**：包内旧便携档（`data/.lemon/saves`）不搬不读——真实用户 = 0，登记不阻塞（§4）。
- **vtable 零新增**：本批不触 `Engine/Scripting/`——门禁对表 vtable 63 维持。

## 1. 文件/行级分解（开工前落位；行号 = 2026-11-16 HEAD e52071c）

| # | 文件:行 | 改动 |
|---|---|---|
| 1 | `Engine/Assets/SaveStore.h` / `.cpp` | 参数语义 projectRoot → **savesDir**（`FilePath` = `dir/{slot_0,settings,meta}.sav`；旧 game.sav 惰性迁移路径 = `dir/game.sav`——dev 形态逐位等价）；新增 `ProjectSavesDir(projectRoot)` = `<root>/.lemon/saves` 单源（空 root → 空串 no-op 口径保留） |
| 2 | `Engine/Platform/UserDirs.h` / `.cpp`（新） | `platform::ResolveUserSaveDir(name)` → `{ok, path=<base>/<name>}`：env `LEMON_USERDATA_DIR` 优先（自建目录）→ `SDL_GetPrefPath(nullptr, name)`；name 净化（`/ \ : * ? " < > \|` 与控制字符 → `_`；净化后空/全点拒收——`..` 越层防线）；probe 写（`WriteFileAtomic(dir/.write-probe)` + 删）验证可写，失败 ok=false |
| 3 | `Engine/CMakeLists.txt:55` | lemon-engine 源表 + `Platform/UserDirs.cpp`（Platform = SDL3 封装层定位，Window.cpp 同段） |
| 4 | `Engine/Entry/GameEntry.cpp:509-530` | 装配段：`packaged` 判定（§0 加严式）+ 存档根决策（dev = `ProjectSavesDir(root)`；包 = `ResolveUserSaveDir(pf.name)` 失败红字 rc=1）+ `LEMON_LOG` 落点行（回归锚）；CLI 头注 `--project` 行同步 |
| 5 | `Engine/Entry/GameEntry.cpp:237-244/315-319/727/946-947/1867-1869` | `GameHost` + `saveDir` 字段；`HookSaveFlush` / 装载 `SaveStore::Load` / 退出兜底 `Write` 三点全改 savesDir |
| 6 | `editor/EditorContext.cpp:895,927`、`editor/App/EditorApp.cpp:81` | 三调用点包 `SaveStore::ProjectSavesDir(...)`（编辑器恒 dev 形态；无项目空 root → no-op 语义保留） |
| 7 | `tests/engine/EcsTests.cpp:2431-2533` | `TestSaveChannelSplits` 改 savesDir 口径（断言路径不变 = dev 形态逐位等价的单测面）+ 新增 ⑥ 包形态双根段（无 `.lemon` 段目录 roundtrip） |
| 8 | `tests/engine/EcsTests.cpp`（新函数 + 注册 ~2663） | `TestUserSaveDirResolve`：env 重定向（目录自建+probe）/ 不可写目录 ok=false（POSIX chmod 阴例）/ name 净化与全点拒收 / 无尾斜杠形状；env 用后即清 |
| 9 | `tools/editor-regression.sh:65` 附近 | `export LEMON_USERDATA_DIR="${TMP}/userdata"`（全程重定向：包形态步消费；dev 形态步不读） |
| 10 | `tools/editor-regression.sh`（pkg-smoke 块后，~248） | 新步 **pkg-saves**：① 零参 `--smoke --frames 900` 跑 `${TMP}/pkg` → RESULT OK ∧ `${TMP}/userdata/<name>/saves/*.sav` 在场（name 从 fixture project.lemon 解析；`.sav` 断言强弱随实跑钉）∧ `${TMP}/pkg/data/.lemon/saves` **不存在**（安装目录零写入）；② **cwd 误触阴例**：build 树 lemon-game（exe 旁无 data/）+ cwd 陷阱完整项目 → rc≠0 ∧ 重定向目录零写入 |

## 2. 出口判据（对表 M7b.md 批次表①；✅ 2026-11-16 全过）

- [x] 零参启动写 OS 目录实锚（pkg-saves 步：RESULT OK + `包形态存档 →` 锚 + `meta/settings.sav` 落 OS 目录）
- [x] dev 形态逐位不变（既有 game-smoke/scene/light/fx/td 全族绿 + 单测 ①⑥ 等价面）
- [x] smoke 新步（env 重定向 tmp + cwd 误触阴例）进回归 full（**34→36**：pkg-saves + pkg-cwdtrap 两步——阴例独立成步 = 判定/写位 FAIL 归因分离）
- [x] 金回放三档零重录（sim-st/mt + script mismatches=0）
- [x] 单测绊线 ≥35,800 维持（35,860 → **35,878**，+18 = 新断言恰数）
- [x] vtable 63 零新增 / script-tests 维持（ctest 内绿）/ ctest 4/4 / bench-survivor **80 ≥65**（回归内含）

## 3. 风险与缓解

| 风险 | 缓解 |
|---|---|
| `.sav` 落盘依赖模板局内行为（死亡 newBest → meta Flush）不确定 | pkg-saves 实跑三连验证；不稳则降档为「目录创建 + 落点日志行」断言（D2 核心行为 = 判定与写位，不依赖模板行为面） |
| `SDL_GetPrefPath` 无 SDL_Init 前置调用 | SDL3 filesystem 族独立于 SDL_Init（`SDL_InitFilesystem` 空实现，源码核实）；装配段先于 Window::Create 调用无碍 |
| Windows `_putenv_s` / chmod 差异 | 单测 env 助手双平台分支；不可写阴例仅 POSIX（Win 侧批⑤ VM 载体覆盖） |
| 包内 pipeline-cache 仍指 `<root>/.lemon/game/`（安装目录不可写 → RHI WARN 不阻断） | **登记不扩批**：RHI 写失败 = WARN（RHI.cpp:1545 实证）；路由 OS 目录归批④（.app/NSIS 安装布局定形时一并收） |

## 4. 登记项（不阻塞）

- 包内旧便携档不迁移（真实用户 = 0；v1 口径 = 全新开局）。项目重命名 = 手动迁档一次（D2 拍板原文）。
- 包形态 pipeline-cache 写位 → 批④。
- `Manual 17-distribution`（发行章，含存档落位用户面说明）→ 批⑨。

## 5. 门禁与收尾

- 构建（mac Release）+ 单测 + script-tests + ctest + 回归 full（新步进链）+ 金回放三档。
- 落账：DevLog `2026-11-16-m7b-b1-save-os-user-dir.md`、本文件勾销、[M7b.md](./M7b.md) Status、WIP.md、[ADR-016](../../ADR/ADR-016-Standalone-Runtime-And-Minimal-Packager.md) D5 修订注（批① 兑现指针）、AGENTS.md 状态段指针、ci-daily.sh 头注步数。
- 绿点提交 `feat(m7b-b1)`（一任务一提交纪律）。
