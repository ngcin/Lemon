# M7b 真人走查清单 —— 本地单机发行链（安装 / 存档迁移 / 卸载 / SmartScreen 实感）

> 机器面已全绿（批①–⑥ + ⑨：VM 安装轮 ×2 一致 / 存档 OS 目录 / 校验拒启 / zip / NSIS·.app / 包复现，见 [批⑨ 收官批文件](./2026-11-27-b9-closeout.md) §4）；本清单交**用户窗口**实走（M9/M10 走查同款约定：机器面不阻塞收段，走查实报按支持期修复，通过后补验收 DevLog `docs/DevLog/YYYY-MM-DD-acceptance-m7b.md`）。
> 载体建议：Windows 侧用批⑤ 同款 Parallels VM（快照回滚可重走）或任意物理机；mac 侧 `.app` 段为可选自测。

## 准备（出包）

- [ ] 出真包：`tools/package-win.sh`（VM 农场一键：Windows zip + NSIS 双产物）或 `lemon-packager --project demo/svr-test --runtime build/win --out <pkg> --zip` + `--nsi <pkg>`；包项目建议用 `demo/svr-test`（或你自己的幸存者项目更真实）。
- [ ] 自检锚：packager 尾行 `pkg-selfcheck: … closureMiss=0 … => OK`（四个 `*Miss` 与 `extra` 全 0，见 [Manual 12](../../Manual/12-packaging.md)）。
- [ ] 记录准备：本清单逐项打勾 + 截图（安装位置 / 存档目录 / SmartScreen 提示 / 卸载后残留检查）。

## A. 安装（NSIS）

- [ ] 双击 `<项目名>-setup.exe`：SmartScreen/浏览器提示按实记录（首启实感 = D 段主项）。
- [ ] 安装向导走通：装到 `C:\Program Files\<项目名>\`，开始菜单 + 桌面快捷方式出现。
- [ ] 开始菜单启动游戏 → 四屏全流程（主菜单 → 进入战斗 → 暂停/结算 → 退回），零 C++、零控制台黑窗。

## B. 存档落位与迁移（批① 判据的真人面）

- [ ] 打一局产生存档 → `%APPDATA%\<项目名>\saves\` 出现 `slot_*.sav`；**安装目录内无存档文件**（Program Files 零写入）。
- [ ] 卸载游戏 → 重装（或换 zip 版解压到任意目录）→ 旧存档仍在，续玩读档不丢。
- [ ] （可选阴例）手动改坏包内任一 `data/` 文件 1 字节 → 启动红字逐行列出该文件并拒启（`包完整性校验失败`）；恢复后正常。

## C. 卸载

- [ ] 控制面板「程序与功能」卸载 → 安装目录消失、快捷方式消失、ARP 项消失。
- [ ] `%APPDATA%\<项目名>\` **保留**（存档/设置不随卸载删除）——机器证已锚（批⑤），此处过真人手感。

## D. SmartScreen / Gatekeeper 实感（无签名口径）

- [ ] Windows：首启提示样式截图记录（「更多信息 → 仍要运行」路径是否顺畅；浏览器对 setup.exe 的下载拦截样式）。
- [ ] （可选 mac 段）`.app` 拷至另一 mac（或同机隔离用户）：Gatekeeper 首启提示 → 右键「打开」放行一次；本机自测应无提示。

## E. zip 形态对照

- [ ] zip 解压到净目录 → 零参双击 `lemon-game(.exe)` 即玩；与安装版存档互通（同一 `%APPDATA%` 槽位）。

## 记录回写约定

- 逐项实报（过 / 缺陷 / 截图号）直接回填本清单或 DevLog；缺陷按 M8 批⑤ 先例走支持期修复，不回滚段收官状态。
- 全过 → 补 [验收记录](../../DevLog/) `YYYY-MM-DD-acceptance-m7b.md` 并在 M7b.md 状态行挂「真人走查 ✅」。
