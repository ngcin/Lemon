# M7b 批④ —— 安装器与分发形态：packager `--app`（mac `.app` bundle）+ `--nsi`（NSIS 模板化 Win 安装包）（ADR-022 D6）

Status: done ✅ 2026-11-18 机器面 + 文档面（开工令 = 用户「继续下一步：批④……待开工令」；设计 = 批⓪ §2.4 + [ADR-022 D6](../../ADR/ADR-022-M7b-Packaging-Local-First-Steam-Deferred.md) 拍板照案执行（NSIS；MSIX 弃）。**门禁全绿**：回归 full **40/40**（38→40：+pkg-app/+nsi-template）/ 单测 **35,903** 逐位持平 / script-tests **2,104** / ctest 4/4 / 金回放三档 mismatches=0 / bench-survivor 76 ≥65 / vtable 63 零新增 / **`Engine/` 零 diff**；两新形态机器证 = `.app` 内零参 smoke OK（双击面全链）+ NSIS stub 包 → **真 Win 安装器 21MiB 实出**（'MZ' 头）；VM 装卸实装面归批⑤。实抓修订三件见 §6（bundle seal 不兼容 → 内签名形态；verify bundle 语义 → 裸验口径；300 帧 FAIL = flat 同病）。[DevLog](../../DevLog/2026-11-18-m7b-b4-installer-dist.md)）

> 输入：[ADR-022 D6](../../ADR/ADR-022-M7b-Packaging-Local-First-Steam-Deferred.md)（安装器 = NSIS）/ [批⓪ §2.4](./2026-11-16-b0-design-and-kickoff.md) / [M7b.md §2 批次表](./M7b.md) 行④。先例口径：批③ zip 步（位置/存在性 guard/Err 计入单一结论行/成功行锚）全款平移。前置三态：P2 Apple Developer = 暂无（`.app` 只做结构 + ad-hoc；公证挂窗口登记）。

## 0. 设计要点（D6 已拍板，本批零新决策；三分判 = 批文件记——内签名形态（§6 D-④a 实现期修订）/ VM 面顺延⑤ / #34 沿用登记——**已追认（用户 2026-11-18，零翻案）**，[追认 DevLog](../../DevLog/2026-11-18-m7b-b4-ratify-and-b5-go.md)）

- **「目录包 = 唯一真源」不动**（ADR-022/批③ 口径）：`.app` 与 NSIS 安装包均为**目录包之上的分发容器层**——packager 平铺出包 + 自检照旧（批①②③ 回归步零搅动），新形态只消费**过检的包**（`g_errors==0` 才进新步）。
- **`--app`（mac 分支）**：自检通过后按目录包组装 `<Name>.app`（out 旁 sibling，zip 同款）。GameEntry 三条 exe 旁硬约束（`ExeDir()` 派生，`data/` 批①判定 + `runtime/` 批⑤解析链 + `MoltenVK_icd.json` ICD 自举——[GameEntry.cpp:513/629/600](../../../../Engine/Entry/GameEntry.cpp)）**全在 `Contents/MacOS/` 内满足**（exe realpath 旁 = `Contents/MacOS`），引擎零改动：

  ```
  <Name>.app/Contents/Info.plist
  <Name>.app/Contents/MacOS/lemon-game            ← exe 原样拷贝（双 rpath 与 ad-hoc 签在平铺装配期一次挂足——批④ 实抓：包内手术会被 codesign bundle 上下文污染，§6）
  <Name>.app/Contents/MacOS/data/                 ← 目录包 data/ 全树（exe 旁判定命中）
  <Name>.app/Contents/MacOS/runtime/              ← 目录包 runtime/ 全树（exe 旁解析命中）
  <Name>.app/Contents/MacOS/MoltenVK_icd.json     ← 重写 library_path = ../Frameworks/libMoltenVK.dylib（清单相对自身解析——ICD 面 06 §6.1/ADR-016 口径）
  <Name>.app/Contents/Frameworks/*.dylib          ← bundle 全收件（@rpath 引用经主 exe rpath 解析——平铺包同款 dyld 语义）
  <Name>.app/Contents/Resources/                  ← 不建空目录（codesign 不需要；icon = 登记不阻塞）
  ```
  Info.plist：CFBundleExecutable/Name/Identifier（`io.lemon.<净名>`）/PackageType=APPL/InfoDictionaryVersion 6.0/NSHighResolutionCapable + LSMinimumSystemVersion 11.0；**XML 转义单点**（项目名含 `&<>` 面）。双击即跑 = LaunchServices 零参启动 → 包形态判定命中（批①）→ OS 用户目录存档（批①）→ ICD 自举 → CoreCLR 平铺装载（批⑤ 形态）。
- **`--nsi <pkgRoot>`（独立模式，平台中立编译）**：**不并进装配主流程**——`lemon-packager --nsi <已组装的 win 包根>` 二次调用（跨宿主可跑：模板生成 + makensis 外呼与打包宿主平台无关）。契约：包根校验（`lemon-game.exe` + `data/project.lemon` 在场）→ `LoadProjectFile` 取 name → 生成 `<pkgRoot>.nsi`（MUI2 + English/SimpChinese 双语言 + `$PROGRAMFILES64\<净名>` + RequestExecutionLevel admin + File 逐顶层收件 + 开始菜单快捷键 + WriteUninstaller + 卸载节）→ makensis 编译出 `<pkgRoot>-setup.exe`。**工具链 = 外呼本机 makensis**（先例 = zip 外呼 dotnet/otool/codesign「依赖本机工具」口径，零 C++ 新依赖；win 兜底链 PATH → `%ProgramFiles%\NSIS\makensis.exe`，mac = PATH/brew）；缺席 = 红字响亮失败。
  - **NSIS 安装器对存档零接触**：批① 存档已迁 `%APPDATA%\<name>\saves`，卸载节只清 `$INSTDIR` + 快捷键——`%APPDATA%\<name>` 保留（用户数据 uninstall 不清 = 行业常态，模板注释 + ⑨ 走查清单对表）。
  - SmartScreen 未签名警告 = ADR-022 已登记不阻塞；批量 ⑤ VM 实装。
- **分批判分（M7b.md 行④「超限拆 ④a/④b」）**：本批预算 2 日收 **④a（mac `.app`，全机器面）+ ④b 的机器证半（NSIS 模板生成 + makensis 出安装器，mac 侧 stub 包实出 .exe）**；④ 出口判据「Win 安装包本机 VM 首轮装卸即玩」的 **VM 装卸实装面 = 批⑤ 收口**（⑤ = 干净机安装回归专批，VM 首轮是其子集——④ 若 VM 窗口不可得即顺延注记，不空转）。**超 3 天即硬拆**（④a 先勾销、NSIS VM 面归 ⑤）。
- **#34 进程抽象（posix_spawn/CreateProcessW 单源）——开工定：沿用登记**。理由：packager 现有 `Run/RunOk`（popen，`_popen` 宏分支 + `Quote()` 转义单点）形态统一且全绿在役；本批新增 spawn 面（makensis）同形消费同一对助手，不扩分叉；引擎级进程抽象是独立重构，本批 2 日预算内零门禁收益。M7b.md §5 行保留，登记顺延（触发条件不变：ProjectWizard 行为面 codepage 清零时一并收）。
- **⑦⑧ 挂起不受扰**：`--nsi`/`--app` 零 Steam 依赖；平台中立条款（ADR-022）维持——zip/NSIS/.app 三分发渠道共用目录包真源，Steam depot（重排时）再挂同源。

## 1. 文件/行级分解（行号 = 2026-11-18 HEAD；packager = 950 行版）

| # | 文件:行 | 改动 |
|---|---|---|
| 1 | `tools/packager/main.cpp:14-22`（头注 CLI 段） | + `--app`（mac bundle 形态行）与 `--nsi <pkgRoot>`（独立模式行）两行口径注 |
| 2 | `tools/packager/main.cpp:329-349`（CLI 解析/用法） | `bool appOut` + `std::string nsiArg` + `--app`/`--nsi` 分支；用法串补齐；`--nsi` 独立模式早出口（互斥装配三件 + 平台 guard：win 传 `--app` = 红字 rc=1） |
| 3 | `tools/packager/main.cpp`（`namespace` 助手族，`CopyFileTo` 附近） | + `XMLEscape`（&<>"' 四件）+ `SanitizeName`（`[A-Za-z0-9-_]` 保留、余 `_`，空 = "LemonGame"）——两形态共用 |
| 4 | `tools/packager/main.cpp`（mac 分支 rpath 卫生段 + 新函数） | **平铺装配期双 rpath**：`kAppBundleRpath = @executable_path/../Frameworks` 常量 + rpath 卫生删除/自检两处豁免 + 卫生后补挂（`-add_rpath`，签名前）——exe 外科手术全部在包外做完（批④ 实抓修订）；新函数 `WriteAppBundle(out, pf, force)`：存在性 guard（`--force` 先删）→ 建树 → exe/dylib **原样拷贝**（签名随字节保真）→ data/runtime 全树 → ICD 重写（`library_path = ../Frameworks/...`）→ Info.plist 写（转义单点）→ **无 bundle seal**（内签名形态，§6）→ 成功行锚 `app: <path>（双击即跑；内签名 ad-hoc，seal = P2 窗口）`；失败走 `Err()` 计入 |
| 5 | `tools/packager/main.cpp`（zip 步后、RESULT 前） | `if (ok && appOut)` 调用块（zip 同款位置/口径——只对过检包出形态） |
| 6 | `tools/packager/main.cpp`（main 前，`namespace` 尾） | 新函数 `WriteWinNsi(pkgRoot, name, nsiPath)`（平台中立：顶层逐项 File 行——文件项 `File`/目录项 `File /r`，路径 `/`→`\`，含注释「存档零接触」）+ `BuildInstaller(nsiPath, outExe)`（makensis 探测链 + `RunOk`） |
| 7 | `tools/packager/main.cpp`（main 内、校验后早分支） | `--nsi` 独立模式块：包根校验（lemon-game.exe ∧ data/project.lemon）→ LoadProjectFile(name) → WriteWinNsi → 存在性 guard（force 先删）→ BuildInstaller → 成功行锚 `nsi: <exe>（M.Z 头 <N>MiB）` → return `g_errors==0` |
| 8 | `tools/editor-regression.sh:233-234`（pkg 构建） | packager 调用 + `--app`（.app 失败 = 出包失败在构建位即红——zip 同款一体化） |
| 9 | `tools/editor-regression.sh:333` 后（pkg-zip 步后） | 新步 **pkg-app**：结构（`Contents/{Info.plist,MacOS/lemon-game,Frameworks}` 在场 ∧ `plutil -lint` 过 ∧ Frameworks 非空）∧ `codesign --verify --deep` 过 ∧ 运行 `<app>/Contents/MacOS/lemon-game --smoke --frames 900` rc=0 ∧ OK 锚 ∧ `atlas=[1-9]`（不钉 fps——容器步钉结构面，pkg-smoke 口径同款） |
| 10 | `tools/editor-regression.sh`（pkg-app 后） | 新步 **nsi-template**（mac 机器证）：stub win 包树（`${TMP}/pkg/data` 真件 + 假 `lemon-game.exe`（MZ 头）+ 假 `runtime/` 两件）→ `${PKGR} --nsi stub` → 断言 `<stub>-setup.exe` 'MZ' 头 + `<stub>.nsi` 在场。makensis 缺席 = 步红响亮（安装依赖前置） |
| 11 | `tools/ci-daily.sh:6` | 头注步数 38→40（+pkg-app/+nsi-template） |
| 12 | `THIRD_PARTY.md` | +NSIS 行（**zlib 许可族**——NSIS 3 主体 zlib；构建期工具 makensis，不进发布物：其输出 = 安装器二进制本体，NSIS 代码零分发）+ 尾注对表 |
| 13 | `docs/EngineDesign/07-Porting-Matrix.md` §3.5.1（交付物矩阵） | +2 行：`Win 安装包（NSIS）`/`mac .app bundle`（形态 + 平台状态：mac 机器证 ✅ / Win VM 实装 = 批⑤） |

## 2. 出口判据（对表 M7b.md 批次表④）

- [x] `.app` 结构双击即跑：回归 pkg-app 步全绿（结构三件 + plutil -lint + **exe 签名 bundle 外裸验** + .app 内零参 --smoke 900 帧 OK 锚 ∧ atlas 锚）——「双击」实感 = LaunchServices `open` 面归 ⑨ 真人走查清单（机器面 = 同一 exe 同一判定链）
- [x] NSIS 出包链机器证：nsi-template 步全绿（stub 包 → .nsi（UTF-8 BOM + MUI2 + SimpChinese/English 双语言）→ makensis 3.13 → 真 Win 安装器 21MiB 'MZ' 头实出）；**VM 首轮装卸即玩 = 批⑤ 收口**（顺延注记，不虚标；分判已追认 2026-11-18）
- [x] zip 双形态定稿：批③ 已收（zip ✅ 2026-11-17）——本批零余项
- [x] THIRD_PARTY / 07 §3.5.1 NSIS + .app 行落账（实引时落——本批即引）
- [x] #34 开工定落账：沿用登记（§0 分判；spawn 面扩 = makensis 外呼走既有 Run/RunOk 单形；分判已追认 2026-11-18）
- [x] 门禁零降级：回归 full **40/40** 全绿 / 单测 35,903 逐位 / script-tests 2,104 / ctest 4/4 / 金回放三档 mismatches=0 / vtable 63 / **`Engine/` 零 diff**（git status 实证：改动面仅 tools/ + docs/ + THIRD_PARTY）

## 3. 风险与缓解

| 风险 | 缓解 |
|---|---|
| makensis 本机缺席 / brew 网络（批③ D-③b 先例） | 开工先装（已后台跑）；bottle 缓存兜底；缺席 = nsi-template 步红响亮不静默 |
| `.app` 内 rpath 手术失效签名（add_rpath 即废签） | ✅ 实抓消解（§6 D-④a）：双 rpath 挪平铺装配期一次挂足，`.app` 内零手术原样拷贝；pkg-app 步签名裸验机器证 |
| Info.plist 值含 XML 元字符（项目名 &<>） | `XMLEscape` 单点；夹具名 ASCII 之外的手测一例（实现期） |
| 项目名非 ASCII（中文名 bundle 目录/标识符） | 目录名/标识符走 `SanitizeName`（净名），显示名保原值（CFBundleName 转义后） |
| ICD library_path 形态漂移（平铺 vs .app 双形态） | ICD 写点参数化（packager 单源两形态各写一行，锚注释）；pkg-app 跑通 = ICD 面机器证 |
| NSIS 模板语法/语言文件版本差（brew nsis 3.x Unicode） | SimpChinese+English 双语言编译验证；红 = 降级 English-only（实现期记）；VM 实装归批⑤ |
| `$PROGRAMFILES64` + admin 提权面 | RequestExecutionLevel admin 标配；实装体验（UAC/SmartScreen）= ⑨ 走查清单项 |
| 卸载节误删用户数据 | 卸载节只清 `$INSTDIR` + 快捷键；`%APPDATA%\<name>` 保留 = 模板注释 + ⑨ 走查对表 |
| 回归期并行重活（CPU 面——批③ D-③d 新坑） | makensis 编译 <30s 小面；仍遵守回归跑期间不并 dotnet publish/zip 实测 |

## 4. 登记项（不阻塞）

- `.app` 图标（AppIcon.icns）/ dmg 容器 / Developer ID 签名公证 = P2 账号窗口（ADR-022 前置三态口径；⑨ 走查清单登记）。
- NSIS 语言选择页（`MUI_LANGDLL_*` 记忆化）/ 桌面快捷键开关 / 版本字段（project.lemon 无 version——VIProductVersion 固定 0.1.0）= ⑨ Manual 发行章随记。
- zip-of-.app（mac 分发容器）随批③ zip 面同款后置；B 案 zstd 判据不受扰。
- ④ VM 首轮装卸 = 批⑤ 顺延注记（§0 分判）。

## 5. 门禁与收尾

- 构建（mac Release）+ 回归 full（40 步）+ 单测/script-tests/ctest 对表（预期逐位持平）+ 金回放三档 + `Engine/` 零 diff 对表。
- 落账：DevLog `2026-11-18-m7b-b4-installer-dist.md`、本文件勾销、[M7b.md](./M7b.md) Status、WIP.md、07 §3.5.1、THIRD_PARTY.md、ci-daily.sh 头注、AGENTS.md 状态段指针。
- 绿点提交 `feat(m7b-b4)`（一任务一提交纪律；未经用户明确要求不 commit——收尾时问询）。

## 6. 实现期记事（2026-11-18）

- **D-④a bundle 上下文污染（实抓 → 设计修订）**：首版把 exe 放入 `.app` 后在包内
  `-add_rpath` + `codesign` 重签 + `codesign --deep` 封签三连——`--deep` 把
  `Contents/MacOS/data/` 内任意树当子组件扫（"bundle format unrecognized… In
  subcomponent: data/Assets/Scripts/obj/…"）；非 deep 封签同拒（把数据件当"未签名
  子代码"）。**结论：Contents/MacOS 内有数据树 = bundle seal 根本不可封**——修订
  两步：① 双 rpath（`kAppBundleRpath`）与签名挪到**平铺装配期**一次挂足（卫生
  删除/自检两处豁免），`.app` 内 exe **原样拷贝零手术**（签名随字节保真；双 rpath
  头部空间本机实测充裕——build-tree exe 两连 add rc=0）；② v1 = **内签名形态**
  （exe ad-hoc + Frameworks 随拷携带装配期签），bundle seal + Developer ID 公证
  归 P2 账号窗口（登记项）。
- **D-④b codesign verify 的 bundle 上下文语义（实抓）**：带 Info.plist 的 bundle
  内路径 `codesign --verify` 强制走封印校验（未 seal 永远报 "resources must be
  present"）——**与签名本身无关**（flat 裸验 rc=0 + `cmp` 逐位一致实证；无
  Info.plist 的裸目录内路径 verify 不触发 bundle 上下文）。机器证口径 = **exe 拷
  bundle 外裸验**（回归 pkg-app 步照此）。
- **D-④c 300 帧 smoke FAIL = flat 同病非 .app 问题**：`--smoke --frames 300` 下
  flat 包与 .app 同判 FAIL（smoke 判据脚本依赖帧数——异步换场/生成器节奏未到判据
  窗），900 帧（回归参数面）双形态 `=> OK`。非本批改动面（引擎零 diff 佐证），
  不另立案。
- **D-④d makensis 本机安装（brew 长链 40min+）**：`brew install makensis` 3.13
  = 源码构建依赖链（automake/libtool/gmp/**cmake 4.5.0 源码自举 12min**/lz4/xz/
  zstd/**mingw-w64 bottle 361MB**/scons）——首装败于 mingw-w64 下载（ghcr.io
  网络抖动，批③ 同源）→ `brew link` 步中断拆走 cmake/ctest 符号链接（**批③
  D-③b 现场精确重演**）→ 手工 `brew link cmake` 复链（15 symlinks）+ 重试安装
  （.incomplete 293MB 续传到 361MB 完成后走完）→ makensis v3.13 就位。
- **D-④e cmake 4.4.3 → 4.5.0 升级余波（新坑）**：brew 升级 cmake 后，构建树内
  **configure 期烘焙的绝对路径**全指向已删的 4.4.3——① imgui-isolation 的
  add_test 命令（CTestTestfile.cmake）→ ctest "Not Run" 假红（回归首跑唯一红，
  隔离归因 09 §9：非测试失败）；② build.ninja 的 VerifyGlobs re-glob 规则 →
  `cmake --build` rc=127；③ 4.5.0 重配置又触发 FetchContent stamp 失效重拉
  nlohmann（git 全局代理 socks5://127.0.0.1:1080 恰死——`GIT_CONFIG_GLOBAL=
  /dev/null` 走直连绕过，零用户配置污染）。**教训进 WIP：brew 升级 cmake 后
  必须先 `cmake --preset` 重配置再 ctest/build（构建树烘焙路径全部换血）**。
  处置后：重配置 + 增量构建 + ctest 隔离 4/4 绿 + 终轮干净 full 40/40。
