# 本地单机发行

[出包](12-packaging.md)得到的是「解包即玩」目录；本章把包**送到玩家手里**：压缩分发、
Windows 安装器、存档落位、卸载与重装。当前口径 = **本地单机发行**（Steam 等平台
发行尚未启用，架构已预留不返工）。

## 三种分发形态

| 形态 | 适用 | 说明 |
|---|---|---|
| 目录 + zip | 最简分发 | 打 zip 发给玩家，解压双击 `lemon-game(.exe)` 即玩；无安装过程 |
| Windows 安装器（NSIS） | Windows 正式分发 | 安装到 Program Files + 开始菜单 + 控制面板「程序与功能」卸载项 |
| mac `.app` | 开发自测 | 双击即跑；mac 对外分发 = 非目标（自测面） |

三种形态游戏内容完全一致，选哪种只影响「怎么交到玩家手里」。

## Windows 安装器

出安装器（在已出的包根上）：

```sh
lemon-packager --nsi <pkgRoot>        # 生成模板 .nsi 并外呼 makensis 编译
```

需要本机装有 [NSIS](https://nsis.sourceforge.io)（makensis）。产物 `<项目名>-setup.exe`
就是发给玩家的安装器：

- 安装位置 `C:\Program Files\<项目名>\`（64 位、全用户安装）；
- 开始菜单 + 桌面快捷方式；控制面板出现卸载项；
- **存档零接触**：安装/卸载都不碰玩家存档（见下节）。

## 存档在哪里

包形态（安装版 / zip 版都算）存档**不写在游戏目录**，写在系统用户目录：

| 系统 | 位置 |
|---|---|
| Windows | `%APPDATA%\<项目名>\saves\` |
| macOS | `~/Library/Application Support/<项目名>/saves/` |

这样的好处：游戏装在 `Program Files`（不可写）不影响存档；**卸载重装、换机器拷
安装目录，存档都还在**，续玩不丢档。开发态（编辑器里跑）存档仍在项目内
`.lemon/saves/`，与包形态互不相扰。

> 设置（音量、窗口模式等）与存档同目录。想彻底清档：删掉上面整个 `<项目名>` 文件夹。

## 包完整性校验

包内带一份文件清单（`data/manifest.pkg.json`，逐文件哈希）。玩家机器上**首次启动
全量校验**：文件损坏（下载不完整、U 盘拷坏、杀软误删）会红字逐行列出坏文件并
拒绝启动——按提示重新解包/重装即可，不会带病运行。开发态不校验。

## 卸载与重装

- Windows：控制面板「程序与功能」或开始菜单卸载项 → 安装目录清空；**存档保留**
  （重装同版本直接续玩）。
- zip / .app：删文件夹即卸载，存档同理保留。

## 首次运行的系统提示（SmartScreen / Gatekeeper）

安装器与游戏**未做代码签名**（签名需要开发者账号，属后续账目）：

- Windows 首次运行，SmartScreen 可能提示「已保护你的电脑」——点「更多信息」
  →「仍要运行」；不同浏览器对 setup.exe 的拦截提示各异，保留文件即可。
- macOS `.app` 是 ad-hoc 签名，拷到别的 mac 首启会过 Gatekeeper 提示——右键
  「打开」一次放行。mac 本机自测不受影响。

## 从编辑器出包

不想敲命令行：**File → 打包（Windows）** 面板选形态与输出目录，一键出包（进度
与日志面板内可见）。mac 开发机出一站式 Windows 包由 `tools/package-win.sh`
编排（需 Windows VM）。出包参数与自检细则见 [出包](12-packaging.md)。

> 设计依据：[ADR-022 打包强化段与 Steam 后置](../ADR/ADR-022-M7b-Packaging-Local-First-Steam-Deferred.md)、
> [ADR-016 独立运行时与最简出包](../ADR/ADR-016-Standalone-Runtime-And-Minimal-Packager.md)；
> 平台差异细节见 [Windows 构建指南](../EngineDesign/Windows-Build-Guide.md)。
