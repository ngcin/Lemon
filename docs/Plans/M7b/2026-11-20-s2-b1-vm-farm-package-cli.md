# M7b 段后支持批 S2 批① —— 编辑器打包链（一）：VM 农场编排 CLI 入库（mac 宿主 → Windows 包）

Status: done ✅ 2026-11-20（当日开工收口；开工令 = 用户拍板三连：**mac 分发非目标 / VM 农场路径 / 面板集成**；v1 范围再拍：**只出包 + 工作树拷贝 + zip·NSIS 双形态**。门禁全绿：真包 E2E ×2（svr-test 181s + vs-survivor 92s，双形态产物齐 + selfcheck 与批⑤ 夹具逐项对账一致）+ dry-run 步绿 + `Engine/`/`Editor/` 零 diff。坑⑬–⑲ 记 §6。批② 编辑器面板随批① 绿点开工）

## 0. 背景与拍板（2026-11-20，会话实拍）

- **mac 分发 = 非目标**（用户："几乎没有用 mac 玩单机游戏的"）——Windows 分发唯一。顺带销账：ADR-022 P2（Apple Developer 签名/公证）从"挂起"转**非目标**；win→mac 方向死掉（Apple SDK 许可墙不再需要翻）；`.app` 降级为开发自测面（回归 pkg-app 步保留价值，不投入新功能）。
- **集成路径 = VM/CI 农场**（批⑤ prlctl 自动化底座），**不做 zig/mingw 交叉编译**——交叉出包评估结论：C# publish/NSIS/zip 三面本就跨宿主（批③④⑤已证），唯一真增量是原生二进制；mingw/zig = 1–2 周 plumbing + **永久第三编译器方言 CI 账**（MSVC canonical 不动摇）；VM 农场零新工具链风险，Unreal UAT 同思路。
- **v1 只出包**：编排链到 zip/安装器产物落 `--out` 为止；安装验证轮（快照回滚×2 + 28 行断言）= 批⑤ E2E 口径保留 CLI 手动档，不进日常打包链。
- **引擎源 = 工作树拷贝**（"所见即所得"——编辑器里跑什么包出去就是什么；`git archive HEAD` 弃，脏树不拒）。
- **产物 = zip + NSIS 双形态**：zip = VM 侧 packager `--zip`（批③ win bsdtar）；NSIS = VM 出包根 → mac `--nsi`（批④⑤ 跨宿主 makensis 已证）。零新 packager 代码。
- **架构口径（Unity 分层纪律平移）**：编排 CLI 权威（`tools/package-win.sh` 可独立跑——回归/CI/手动同一条路），**编辑器 = 薄壳**（批② PackagePanel 只收集参数 + 流式日志 + 前置 chips，零打包逻辑——Unity Build Settings 窗口零逻辑先例）。

## 1. 链路（批⑤ prlctl 自动化的编目化）

```
mac 宿主 tools/package-win.sh
  ① 前置探测：prlctl / VM("Windows 11") / mac packager / makensis（缺 → NSIS 降级 SKIP 提示）
  ② 引擎工作树 tar（排除 .git build .cpm-cache .lemon .ccache）+ 游戏工程 tar（排除 .lemon bin obj）→ 共享目录
  ③ csproj 重锚（批⑤ win-Game.csproj 技巧泛化）：perl 将 <repo>/build/mac 前缀 →
     C:\lemon-build\win + 仅 <HintPath> 段内斜杠归一（mac engine 现网路径 → VM 构建树）
  ④ VM 未运行 → prlctl start + 等 GuestTools（prlctl exec 探活 5min）
  ⑤ 逐段 schtasks SYSTEM 任务（UNC 路径，坑①）+ 宿主轮询共享目录日志流式输出：
     extract（bsdtar 解包 C:\pkg\{src,game}）→ build（win-share 预设；缓存守卫见坑⑤）
     → fixture（重锚 csproj 覆写 + dotnet build 热身——publish 归 packager 内做）
     → pkg（packager --project --zip --force + RESULT pkg-selfcheck => OK findstr 对账）
  ⑥ mac 侧 lemon-packager --nsi <pkgRoot> → <name>-setup.exe
  ⑦ 产物落 --out（<name>.zip + <name>-setup.exe）+ RESULT package-win 单一结论行 + rc
```

- 运行目录 = `~/lemon-vm-share/editor-pkg/<时间戳>-<pid>/`（历史运行留存不清理，共享目录归用户管）；VM 侧固定 `C:\pkg\{src,game}` + 构建树 `C:\lemon-build\win`（win-share 预设 binaryDir，批④ 定形零改动）。
- VM 快照零接触（v1 只出包口径）；b5 遗留 run 目录不消费、不相扰。

## 2. 文件/行级分解

| # | 位置 | 动作 |
|---|---|---|
| 1 | `tools/package-win.sh`（新，~210 行） | mac 宿主编排器：探测/计划行/tar/重锚/VM 就绪/逐段 kick + 日志跟随/产物归集/RESULT 单一结论行（ci-daily 纪律：rc 传播 + 失败响亮） |
| 2 | `tools/vm/{env,extract,build,fixture,pkg}.cmd.tmpl`（新 ×5） | VM 侧脚本模板（b5 链收编参数化；**全 ASCII**，坑①）；占位符 @SHARE_UNC@ @CMAKE_EXE@ @CSREL@ @CSDIR@ @ZIPFLAG@ |
| 3 | `tools/editor-regression.sh` | +`package-win-dry` 步（--dry-run 探测+计划双判；prlctl 缺席 = SKIP 工具面先例，makensis 同款） |

## 3. 门禁

- `tools/package-win.sh --project demo/svr-test --dry-run` → probe 行 + `RESULT package-win(dry-run): … => OK`（prlctl/packager/makensis 全在场实探）。
- 回归 full `package-win-dry` 步绿（计汇总）。
- **真包 E2E**：`--project demo/svr-test` 全链 → `/tmp/pkg-e2e-svrtest/{svr-test.zip, svr-test-setup.exe}` + 链内自证行（`pkg-selfcheck => OK` / `nsi => OK` / PKG-OK / BUILD-OK）；复跑 = 增量构建（缓存守卫后）。
- `Engine/` + `Editor/` 零 diff；单测/金回放/vtable 零扰动（纯 tools 面）。

## 6. 坑（S2 批① 实抓，续批⑤ ⑫ 后编号）

- **坑⑬：VM cmd.exe（codepage 936）把 UTF-8 中文注释当命令执行**——`rem 解包引擎源 + 游戏工程…` 在 SYSTEM 任务里炸出 `'戏工程（win' 不是内部或外部命令`（UTF-8 字节流按 GBK 逐字节解析，部分字节对撞出分隔符）；b5 原脚本零注释纯 ASCII 恰好躲坑。防线 = `.cmd` 模板一律 ASCII（本批模板全英注释）+ 本条目。Game.csproj 不受影响（dotnet/MSBuild UTF-8 正常，批⑤ 已证）。
- **坑⑭：宿主 BSD sed 替换 rhs 的反向引用劫持**——UNC 路径含时间戳 `\2026…`，`s|@SHARE_UNC@|$UNC|` 里 `\2` 被当反向引用（"\\2 not defined"）。防线 = `sed_rhs` 助手（反斜杠翻倍 + `\|`/`\&` 转义）后进替换。
- **坑⑮：UNC 前导单反斜杠 `\Mac` 无效**——schtasks 任务动作静默 result=1 零日志；必须 `\\Mac`（批⑤ 原脚本写法即双）。防线 = SHARE_UNC 默认值 `'\\Mac\lemonshare'` + 生成后 env.cmd 可视对账。
- **坑⑯：schtasks `/SC ONCE /ST` 早于当前时间** = 创建期 GBK 告警（过 prlctl 通道即乱码，坑⑪ 同源），`/Run` 仍可强制运行——无害保留，读通道按 `iconv -f GBK` 人读调试。
- **坑⑰：CMakeCache 源路径 mismatch**——b5 构建树缓存记录 `C:/b5/src`，新链源在 `C:\pkg\src` → `CONFIGURE-FAIL`。防线 = build.cmd 缓存守卫（findstr 源路径不匹配 → 清 `CMakeCache.txt` + `CMakeFiles`）；此后源路径恒定 `C:\pkg\src` + bsdtar 解包保 mtime → **增量构建跨运行可持续**（b5 第 5 轮增量 90s 同机制）。
- **坑⑱：packager win `--zip` 的 `cd /d` UNC 当前目录**——cmd 硬限制（`CMD 不支持将 UNC 路径作为当前目录`），批③ win bsdtar zip 面在本链不可达。防线 = zip 归档移 mac 宿主（批③ mac 口径 `zip -r -q -X` 同款），win 侧只装配——零 packager 改动。
- **坑⑲：`C:\pkg` 跨运行 stale 树叠尸**——C:\pkg 因增量构建持久，extract 不清目标目录时换工程打包会把上一工程残留整体叠进新树（实抓：svr-test 残留 + 模板 = 820 文件 vs 真实 105 → 回退索引 357 条 → `guid 冲突 mob.ani` + 悬空引用双响）。防线 = extract.cmd 先 `rmdir /s /q` 再 mkdir（只清解包面，不碰 `C:\lemon-build\win` 增量树）+ tar 加 `--exclude '_.*'`（AppleDouble 防混入）。

## 7. 敞口

- makensis 缺席 → NSIS 形态降级 SKIP 提示（沿回归先例）；"检测缺失 → 引导下载" = 批② 面板 chips 的后续候选。
- VM 并发出包无锁（单飞由批② runner 保证；CLI 双跑 = 用户自误，run 目录天然隔离）。
- 产物名 = project.lemon `name` 字段 ASCII 折叠（非 ASCII 字符折叠 `_`；中文项目名产物命名归批② 面板显示面再议）。
- **批② 教训前置登记**：E2E 消费工作树 tar = 批② Editor 代码**同步进 VM 全目标构建面**——批⑤ 坑⑥ 族（MSVC 平台债）对 Editor 新代码同样生效（实抓：`strtok_r` POSIX 专属 C3861——mac 有此符号故本机构建不拦）；批② 验收门必须含 VM 全目标构建绿（本批 E2E 即该门）。宿主读 VM 日志须 `LC_ALL=C grep -a`（坑⑪ 同源，GBK 字节静默吞 grep）。
