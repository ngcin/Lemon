# M7b 批④ —— 安装器与分发形态：packager `--app`（mac .app bundle）+ `--nsi`（NSIS Win 安装包）

**日期**：2026-11-18（单日会话）
**批次文件**：[Plans/M7b/2026-11-18-b4-installer-dist.md](../Plans/M7b/2026-11-18-b4-installer-dist.md)
**开工令**：用户「继续下一步：批④（安装器与分发形态……）待开工令」
**设计依据**：[ADR-022 D6](../ADR/ADR-022-M7b-Packaging-Local-First-Steam-Deferred.md)（安装器 = NSIS，MSIX 弃）+ 批⓪ §2.4 + 批③ zip 先例（步位/存在性 guard/Err 单一结论行/成功行锚全款平移）

## 1. 落了什么

- **`lemon-packager --app`（mac 分发形态）**：自检过检后组装 `<净名>.app`（out 旁 sibling）。布局 = `Contents/Info.plist + MacOS/{lemon-game, data/, runtime/, MoltenVK_icd.json} + Frameworks/{dylibs}`——GameEntry exe 旁三硬约束（`data/` 批①判定 / `runtime/` 解析链 / ICD 自举，`GameEntry.cpp` ExeDir 派生三处）全在 `Contents/MacOS` 内满足，**引擎零改动**；ICD `library_path` 重写 `../Frameworks/libMoltenVK.dylib`（清单相对自身解析）；Info.plist 值面 XML 转义单点（`XMLEscape`）+ 标识符 `io.lemon.<净名>` + `NSHighResolutionCapable`；净名 `SanitizeName`（文件系统面），显示名保原值。**内签名 ad-hoc**（修订见 §3）；bundle seal + 公证归 P2 账号窗口。
- **平铺装配期双 rpath（批④ 实抓修订的载体）**：`kAppBundleRpath = @executable_path/../Frameworks` 与 `@loader_path` 一并挂足（rpath 卫生删除 + 自检两处豁免，签名前补挂）——exe 外科手术全部在包外做完，`.app` 内 exe **原样拷贝零手术**（签名随字节保真）。平铺包内不命中（@loader_path 先中），.app 内命中 `Contents/Frameworks`——双形态同一二进制。
- **`lemon-packager --nsi <pkgRoot>`（独立模式，平台中立）**：对已组装 win 包根二次调用——包根校验（`lemon-game.exe ∧ data/project.lemon`）→ `LoadProjectFile` 取名 → 生成 `<pkgRoot>.nsi`（**UTF-8 BOM** + MUI2 + `$PROGRAMFILES64\<净名>` + admin 提权 + SOLID lzma + File 逐顶层收件 + 开始菜单快捷键 + WriteUninstaller + **ARP 登记六件** + 卸载节；**存档零接触**——`%APPDATA%\<name>` 保留，卸载只清 `$INSTDIR`+快捷键+ARP 键）→ makensis 外呼（探测链 PATH → win 兜底 `%ProgramFiles%\NSIS\makensis.exe`，缺席红字响亮）→ `<pkgRoot>-setup.exe` + 'MZ' 头对账。跨宿主可跑（File 路径按 makensis 宿主平台格式化——mac 机亦可编译 win 安装器）；批⑤ VM 实装走同一条链。`--nsi` 与装配参数互斥（含 `--rid`）；win 侧 `--app` 拒收。
- **回归 +2 步（full 38→40）**：pkg-app（结构三件 + plutil -lint + **exe 签名 bundle 外裸验** + .app 内零参 `--smoke --frames 900` OK∧atlas 锚，不钉 fps——容器步钉结构面 pkg-zip 口径）/ nsi-template（stub win 包树（真 data 树 + MZ 假 exe + 假 runtime 一件）→ `--nsi` → 真安装器 'MZ' 断言；makensis 缺席 = SKIP（工具面非代码回归——PKGR 缺席 SKIP 同先例），在场失败 = 红响亮）。pkg 构建位 +`--app`（失败 = 构建位即红，zip 同款一体化）。
- **登记面**：THIRD_PARTY +NSIS 行（zlib 许可，构建期工具不进发布物）；07 §3.5.1 交付物矩阵 +2 行（Win 安装包 NSIS / mac .app bundle）；#34 进程抽象 = **沿用登记**（开工定：packager Run/RunOk 单形在役，makensis 外呼同形消费，引擎级抽象零门禁收益不顺手消费）；ci-daily 头注 38→40。
- **本机工具链**：brew 装 makensis 3.13（长链见 §4）。

## 2. 门禁终测（全绿）

| 门禁 | 结果 |
|---|---|
| 回归 full | **40/40**（38→40：+pkg-app/+nsi-template；终轮干净复跑 rc=0） |
| 单测 | **35,903 checks OK**（floor 35,800 绊线维持）——逐位持平 |
| script-tests | **2,104 checks OK**——逐位持平 |
| ctest | 4/4（首跑 imgui-isolation 假红 = cmake 4.5.0 升级余波，重配置后绿——§4） |
| 金回放 | 三档 mismatches=0（sim-st/sim-mt/script 零重录） |
| bench-survivor | 76 ≥ 65（回归链内） |
| vtable | 63 零新增（引擎零改动结构性保证） |
| `Engine/` diff | **零**（git status：改动面仅 `tools/` + `docs/` + `THIRD_PARTY.md`） |

**两新形态机器证**：`.app` 内零参 smoke = 包形态判定（exe 旁 `data/`）→ OS 用户目录存档（批① 链）→ ICD 自举 → CoreCLR 平铺装载 → LAT1 图集 → `game-smoke => OK`（900 帧）全链从 bundle 内跑通；NSIS = stub 包 → .nsi → makensis 编译出**真 Win 安装器 21MiB**（'MZ' 头 + SOLID lzma 压真 data 树）。

## 3. 实抓修订（三件，批文件 §6 同款详记）

1. **D-④a bundle seal 与数据树不兼容**：首版包内 exe 手术 + `codesign --deep` 封签——`--deep` 把 `Contents/MacOS/data/` 内任意树当子组件扫（"bundle format unrecognized… In subcomponent: data/Assets/Scripts/obj/…"），非 deep 封签同拒（数据件当"未签名子代码"）。**Contents/MacOS 内有数据树 = seal 根本不可封** → 修订：双 rpath 挪平铺装配期一次挂足（一次签名成）+ `.app` 内零手术原样拷贝 + v1 = **内签名形态**（seal/公证归 P2）。
2. **D-④b codesign verify 的 bundle 上下文语义**：带 Info.plist 的 bundle 内路径 `codesign --verify` 强制走封印校验（未 seal 永远报 "resources must be present"）——与签名本身无关（flat 裸验 rc=0 + `cmp` 逐位一致实证）。机器证口径 = **exe 拷 bundle 外裸验**（pkg-app 步照此）。
3. **D-④c 300 帧 smoke FAIL = flat 同病**：`--smoke --frames 300` 下 flat 包与 .app 同判 FAIL（smoke 判据依赖帧数窗），900 帧（回归参数面）双形态 `=> OK`。非本批改动面（Engine 零 diff 佐证），不另立案。

## 4. 工具链事故（brew makensis + cmake 4.5.0 升级余波）

- **安装长链 40min+**：makensis 3.13 源码构建依赖链（automake/libtool/gmp/cmake 4.5.0 源码自举 12min/lz4/xz/zstd/mingw-w64 bottle 361MB/scons）。首装败于 mingw-w64 下载（ghcr.io 抖动，批③ 同源）→ **`brew link` 中断拆走 cmake/ctest 符号链接（批③ D-③b 现场精确重演）** → 手工 `brew link cmake` 复链（15 symlinks）→ 重试（.incomplete 293MB→361MB 续传完成）→ makensis v3.13 就位。
- **cmake 4.4.3 → 4.5.0 升级余波（新坑，进 WIP）**：构建树内 configure 期烘焙的绝对路径全指向已删 4.4.3——① imgui-isolation 的 add_test 命令 → ctest "Not Run" 假红（回归首跑唯一红；隔离归因 = 非测试失败）；② build.ninja VerifyGlobs re-glob 规则 → `cmake --build` rc=127；③ 4.5.0 重配置触发 FetchContent stamp 失效重拉 nlohmann——git 全局代理恰死，`GIT_CONFIG_GLOBAL=/dev/null` 走直连绕过（零用户配置污染）。**教训：brew 升级 cmake 后必须先 `cmake --preset` 重配置再 ctest/build（构建树烘焙路径全部换血）**。处置后全绿。

## 5. 登记与移交

- **VM 装卸实装面 = 批⑤**（出口判据顺延注记——干净快照 + 安装/卸载/开始菜单对表本来就是 ⑤ 的验收面；④ 出的 .nsi 模板与 `--nsi` 链零重设计直接消费）。
- **⑨ 真人走查清单**新增候选面：.app Finder 双击实感（LaunchServices 面）、NSIS 安装向导/UAC/SmartScreen 实感、卸载后 `%APPDATA%` 保留对表。
- 登记项不阻塞：.app 图标/dmg、NSIS 语言选择页/桌面快捷键/版本字段（VIProductVersion 固定 0.1.0——project.lemon 无 version）、zip-of-.app。
- **#34 沿用登记**（M7b.md §5 行保留）。

## 6. 关联

- 批文件：[Plans/M7b/2026-11-18-b4-installer-dist.md](../Plans/M7b/2026-11-18-b4-installer-dist.md)（文件/行级分解 + 风险表 + §6 实现期记事）
- 前序：批③ [zip 分发交底](2026-11-17-m7b-b3-zip-dist.md)（步位/口径先例）；批① [存档 OS 目录](2026-11-16-m7b-b1-save-os-user-dir.md)（.app/NSIS 存档零接触的前提）
- 权威决策：[ADR-022](../ADR/ADR-022-M7b-Packaging-Local-First-Steam-Deferred.md) D6
- 登记：THIRD_PARTY.md NSIS 行 / 07 §3.5.1 交付物矩阵 +2 行 / ci-daily.sh 头注 40 步
