# M7b 段后支持批 S2 批① —— VM 农场编排 CLI 入库（mac 宿主 → Windows 包）

- 日期：2026-11-20（当日开工收口）
- 关联：[批文件](../Plans/M7b/2026-11-20-s2-b1-vm-farm-package-cli.md) · [ADR-022 追记](../ADR/ADR-022-M7b-Packaging-Local-First-Steam-Deferred.md)（mac 分发非目标 + S2 立项）· [批⑤ DevLog](./2026-11-19-m7b-b5-clean-vm-install.md)（prlctl 自动化底座）· [批③](./2026-11-17-m7b-b3-zip-dist.md)/[批④](./2026-11-18-m7b-b4-installer-dist.md)（zip/NSIS 形态供给）
- 性质：S2 批① 机器面——批⑤ 干净机安装链的**编目化产品化**（仓库外临时 .cmd → 仓库内参数化模板 + 单一编排 CLI），编辑器薄壳（批②）的 CLI 地基。

## 1. 链路实录（`tools/package-win.sh --project demo/svr-test --out /tmp/pkg-e2e-svrtest`）

1. 前置探测（prlctl / VM "Windows 11" / mac packager / makensis 全 OK）→ 引擎工作树 tar（45M，排除 `.git build .cpm-cache .lemon .ccache`）+ 游戏工程 tar（25M）→ 共享目录。
2. csproj 重锚（perl）：`<repo>/build/mac` 前缀 → `C:\lemon-build\win` + 仅 `<HintPath>` 段内斜杠归一——**与批⑤ 手工重锚版逐字节一致**（模板 csproj 对拍实证，除其注释行）。
3. VM 逐段（schtasks SYSTEM + UNC + 共享日志宿主流式跟随）：extract（bsdtar 解包 2.7s）→ build（缓存守卫首清缓存冷构建 **699s 累计**；二轮 tar 保 mtime → **增量构建 101s 累计到 pkg**）→ fixture（重锚 csproj 覆写 + dotnet build 热身）→ pkg（packager 装配 + self-contained publish）。
4. mac 侧：zip 归档（批③ 口径 `zip -r -q -X`）+ `--nsi`（makensis 3.13 跨宿主）。

```
[lemon-packager] RESULT pkg-selfcheck: files=696 bytes=357MiB dylibs=1 baked=9 manifest=346
                  hashFiles=499 atlasPages=5 atlasSprites=249 closureMiss=0 essentialMiss=0
                  inventoryMiss=0 extra=0 => OK
[lemon-packager] nsi: …/svr-test-setup.exe（PE 65MiB => OK）
RESULT package-win: zip=OK nsi=OK run=20261120-153932-15210 elapsed=181s => OK
```

产物：`svr-test.zip` 92M（解压根 `svr-test/`，lemon-game.exe/data/runtime 齐）+ `svr-test-setup.exe` 66M（'MZ' PE 头）。**执行链全程零 packager/Engine diff**（纯 tools 面）。

**E2E #2 = vs-survivor 模板**（换工程打包 = 跨运行复用路径实证）：

```
[lemon-packager] RESULT pkg-selfcheck: files=321 bytes=109MiB dylibs=1 baked=7 manifest=44
                  hashFiles=124 atlasPages=1 atlasSprites=7 closureMiss=0 essentialMiss=0
                  inventoryMiss=0 extra=0 => OK      ← 与批⑤ b5 夹具实测（321/109MiB/47MiB）逐项一致
[lemon-packager] nsi: …/vs-survivor-setup.exe（PE 47MiB => OK）
RESULT package-win: zip=OK nsi=OK run=20261120-161418-25583 elapsed=92s => OK
```

产物：`vs-survivor.zip` 60M + `vs-survivor-setup.exe` 48M（'MZ'）。**安装器 47MiB 与批⑤ 实录同尺寸**——编排链产物与批⑤ 手工链对账等价。

## 2. 坑实录（续批⑤ ⑫ 编号；细目见批文件 §6）

- **坑⑬ UTF-8 中文注释 × VM GBK cmd 解析**：`rem 解包…` 中文行被当命令执行（`'戏工程（win' 不是内部或外部命令`）——b5 原脚本全 ASCII 恰好躲坑；防线 = 模板一律 ASCII。
- **坑⑭ BSD sed rhs 反向引用劫持**：UNC 路径含时间戳 `\2026…` → `\2` 被当反向引用；`sed_rhs` 转义助手。
- **坑⑮ UNC 前导单反斜杠无效**：`\Mac` → schtasks 任务静默 result=1；必须 `\\Mac`。
- **坑⑯ schtasks `/SC ONCE /ST` 过期** = 创建告警（GBK 乱码过 prlctl 通道），`/Run` 仍可强制运行——无害保留。
- **坑⑰ CMakeCache 源路径 mismatch**：b5 缓存记 `C:/b5/src` → 新链 `CONFIGURE-FAIL`；build.cmd 缓存守卫（mismatch 清 `CMakeCache.txt`+`CMakeFiles`）→ 之后源路径恒定 + bsdtar 保 mtime = **增量构建跨运行可持续**（实证：二轮 699s → 101s）。
- **坑⑱ packager win `--zip` 的 `cd /d` UNC 当前目录**：cmd 硬限制 → zip 面移 mac 宿主（批③ mac 口径同款），win 侧只装配——零 packager 改动。
- **坑⑲ `C:\pkg` 跨运行 stale 树叠尸**：extract 不清目标目录时换工程打包把上一工程残留整体叠进新树（实抓：820 文件 vs 真实 105 → 回退索引 357 条 → `guid 冲突 mob.ani` + 悬空引用双响）；防线 = extract 先 `rmdir /s /q` 再 mkdir + tar `--exclude '_.*'`。
- **宿主读 VM 日志 = `LC_ALL=C grep -a`**（批⑤ 坑⑪ 同源复刻：GBK 字节使 UTF-8 locale grep 静默零命中——本次排查先行踩实）。
- **坑⑱ packager win `--zip` 的 `cd /d` UNC 当前目录**：cmd 硬限制（`CMD 不支持将 UNC 路径作为当前目录`）→ zip 归档面移 mac 宿主（批③ mac 口径同款），win 侧只装配——零 packager 改动。

## 3. 门禁

- `--dry-run` 绿（probe 行 + `RESULT package-win(dry-run): … => OK`）；回归 full 新步 `package-win-dry`（prlctl 缺席 = SKIP 先例）。
- 真包 E2E ×2：**svr-test ✅**（上录）；**vs-survivor 模板**（[批文件](../Plans/M7b/2026-11-20-s2-b1-vm-farm-package-cli.md) Status 行）。
- `Engine/` + `Editor/` 零 diff；单测/金回放零扰动（本批纯 tools/docs）。

## 4. 批② 接口（本批交付的消费面）

`tools/package-win.sh` CLI（`--project/--out/--forms/--vm/--share/--dry-run/--power-off`）+ `tools/vm/*.cmd.tmpl` 参数化模板——批② PackageRunner（文件轮询薄壳）/PackagePanel（参数收集 + 流式日志 + chips）只消费此 CLI，零打包逻辑下沉。
