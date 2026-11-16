# M7b 批① —— 存档 OS 用户目录迁移（包形态双根，安装器硬前置）

- 日期：2026-11-16
- 批文件：[M7b/2026-11-16-b1-save-os-user-dir.md](../Plans/M7b/2026-11-16-b1-save-os-user-dir.md)
- 决策依据：[ADR-022 D2](../ADR/ADR-022-M7b-Packaging-Local-First-Steam-Deferred.md)（双根 + 判定加严 + 不可写红字）· [ADR-016 D5 修订注](../ADR/ADR-016-Standalone-Runtime-And-Minimal-Packager.md)（M7a 便携口径按预案演进）
- 开工令：用户 2026-11-16「开① 存档 OS 用户目录迁移（安装器硬前置，vtable 零新增）」

## 改动面（vtable 63 零新增——不触 Engine/Scripting/）

| 件 | 内容 |
|---|---|
| `Engine/Assets/SaveStore.{h,cpp}` | 参数语义 projectRoot → **savesDir**（目录本身）；新增 `ProjectSavesDir(root)` = `<root>/.lemon/saves` 单源；旧 game.sav 惰性迁移随参数迁移到目录内旧名（dev 形态逐位等价）；三件套与 .bak 轮转零改动 |
| `Engine/Platform/UserDirs.{h,cpp}`（新） | `ResolveUserSaveDir(name)` → `{ok, path}`：env `LEMON_USERDATA_DIR`（测试重定向单源）优先 → `SDL_GetPrefPath(nullptr, name)`（SDL3 org 空串 = 不加公司段——cocoa/unix 源码核实；目录自建、无需 SDL_Init）；name 净化（分隔符/Win 保留位/控制字符 → `_`，全点/空拒收 = `..` 越层防线）；probe 写入（WriteFileAtomic + 删）验证可写 |
| `Engine/Entry/GameEntry.cpp` | 装配段：包形态判定（`--project` 缺省 ∧ exe 旁 `data/project.lemon` 在场——**只看 exe 布局不看 cwd**）+ 存档根决策（dev = 项目内零迁移；包 = `<base>/<name>/saves`）+ 不可用红字 rc=1 + `LEMON_LOG 包形态存档 →` 落点行；GameHost 带 saveDir，HookSaveFlush/装载/退出兜底三点随迁 |
| `editor/EditorContext.cpp`（×2）/ `editor/App/EditorApp.cpp`（×1） | 包 `ProjectSavesDir(...)`（编辑器恒 dev 形态；无项目空 root → no-op 语义保留） |
| `tests/engine/EcsTests.cpp` | TestSaveChannelSplits 改 savesDir 口径（路径断言不变 = dev 等价面）+ ⑥ 包形态双根段（无 `.lemon` 段目录 roundtrip/旧名迁移一致）+ 新 TestUserSaveDirResolve（env 重定向/净化/全点拒收/只读目录 ok=false·root 豁免） |
| `tools/editor-regression.sh` | 全程 `export LEMON_USERDATA_DIR=${TMP}/userdata`（防污染真机用户目录）+ **pkg-saves**（零参 → OS 目录 `.sav` 在场 + `包形态存档 →` 日志锚 + 安装目录 `data/.lemon/saves` 零写入）+ **pkg-cwdtrap**（build 树 exe + cwd 完整项目陷阱 → rc≠0 ∧ 重定向目录零写入）两新步 |
| `Engine/CMakeLists.txt` / `tools/ci-daily.sh` | 源表 +UserDirs.cpp / 头注步数 36 |

## 实测（2026-11-16 本机）

- **预检四态**：① build 树零参 → 红字 rc=1（`project.lemon 不可用…exe旁data`）；② 包零参 `--smoke --frames 900` → RESULT OK + `包形态存档 → <ud>/vs-survivor/saves`，OS 目录落 `meta.sav/settings.sav`（含 .bak），安装目录 `data/.lemon/saves` 不存在，probe 无残留；③ `LEMON_USERDATA_DIR` 只读目录 → 红字 rc=1（「不可建」分支——locked 父目录下 create_directories 先失败，语义同 D2 拒绝回退）；④ cwd 陷阱（回归步内证）。
- **门禁全绿**：回归 full **36/36**（34→36：pkg-saves + pkg-cwdtrap；bench-survivor **80≥65**；ctest 4/4）/ 单测 **35,878**（35,860+18 = 新断言恰数；绊线 35,800）/ script-tests 维持（ctest 内绿，零脚本面改动）/ 金回放三档 **mismatches=0** / bench-lights **211≥55** / bench-td-flow **0.040·0.032ms ≤2ms**（双档）。

## 决策与发现

1. **`.sav` 断言强弱实跑钉死**（批文件 §3 风险预案兑现）：900 帧零参 smoke 稳定落 `meta.sav + settings.sav`（局内死亡 newBest Flush + 菜单建档 PersistSettings + 退出兜底三源），`ls *.sav` 断言保留不强降档。
2. **SDL_GetPrefPath org=nullptr 合法**（SDL3 各平台实现 `if (!org) org = ""` 空段省略）——D2「单段目录、v1 无 company」零自研路径代码，win `%APPDATA%`/mac `~/Library/Application Support` 双平台由 SDL 单源。
3. **错误先后序**：包形态判定与存档根决策插在 entryScene 解析之前（pf 装载后立即）——dev 形态代码序不变；包形态「OS 目录不可用」先于「入口场景缺失」红字（均 rc=1 早退，GPU/窗口零初始化）。

## 登记项（不阻塞，随批落账）

- 包内旧便携档（`data/.lemon/saves`）不迁移不读（真实用户 = 0；v1 全新开局）——批文件 §4。
- 包形态 pipeline-cache 仍指 `<root>/.lemon/game/`（安装目录不可写时 RHI WARN 不阻断，RHI.cpp:1545 实证）→ 路由 OS 目录归批④（.app/NSIS 布局定形一并收）。
- Windows ACL 不可写阴例归批⑤ VM 载体（单测 POSIX chmod 阴例已钉）；`LEMON_USERDATA_DIR` 为测试钩子不入用户手册（Manual 发行章批⑨ 只写正式行为）。
