# M9 批⑦ ⑦a —— TD 模板骨架（生成器 / 产物 / 重生成门禁）

**日期**：2026-11-10 · **性质**：开工令「OK，那开批⑦吧」后的第一批（按批文件 §0 的 ⑦a/⑦b 拆分）· **状态**：⑦a ✅ 机器面 / ⑦b 待开工。
**批文件**：[2026-11-10-b7-td-template.md](../Plans/M9/2026-11-10-b7-td-template.md)（§7 已按本批勾销）。

## 1. 交付

| T | 产物 |
|---|---|
| T1/T2 | **新增** `Editor/Templates/TdTemplateGen.h/.cpp`——纯文件生成器，不依赖 `EditorContext`/`spriteIdBase`；固定 GUID 常量区（低 32 位唯一，供 `prefabId`/`projectileId`）、固定写盘序、无 RNG/时间戳/绝对路径 |
| T3 | **新增** `Templates/tower-defense/`（26 个文件）：40×24 S 形通道 tilemap（三道竖墙交替门洞）、3 瓦程序化 `.tileset`（地面/墙/建造台）、8 张程序化 16×16 PNG + `.meta`、5 个 prefab（Mob/Bullet/三塔型）、`Scenes/TowerDefense.scene`（10 波 WaveDirector / 基地 NavGoal / 6 座预摆塔 / Flow 脚本实体 / tilemap 段）、`Game.csproj` + `GameMain.cs`/`TdFlow.cs`、`project.lemon`（entryScene 直进战斗）、README |
| T4–T7 | `Editor/CMakeLists.txt` 入编；`--gen-td-template <dir>` CLI + `EditorLaunch` 字段 + `EditorApp` 调用；新建项目向导第 3 分支 + zh-CN/en i18n |
| T9（部分） | `tools/editor-regression.sh` 新增 2 步（full 31→**33**）：`td-template regen`（`diff -r -q` 重生成逐字节同源）、`td-template smoke`（向导复制 + csproj HintPath 重锚 + `dotnet build` + `lemon-game --frames 60`）；stale 守卫白名单加 `--gen-td-template`；`tools/guid-lint.sh` 扫描面加 `TdTemplateGen.cpp` |

**实现期修正**：生成器初版的「已存在目录必须看起来像 lemon 工程」守卫会拒绝 `mktemp -d` 预建的空目录（回归临时目录场景）→ 放宽为「空目录或 lemon 工程」，其余仍一律拒绝删除（防误删用户目录）。重生成随即实测 `diff -r -q` 全等。

## 2. 门禁（`build/ci-reports/2026-11-10-m9-b7a.log`，ci-daily rc=0）

- 增量构建 OK / ctest **4/4** / engine-tests **35,851**（绊线 35,800，零新增）/ script-tests 2,085 / vtable **63 不变**。
- 回归 full **PASS=33 FAIL=0**，含新增两步 `td-template regen OK` / `td-template smoke OK`。
- 金回放三档 `mismatches=0`（零重录）/ bench-survivor 76 ≥ 65 / bench-lights 246 / bench-td-flow 0.035·0.043ms ≤2ms。
- 独立实测：`dotnet build` 0 warning 0 error；`lemon-game --project <模板> --frames 60` → `[td] ready waves=10 map=40x24 tiles=3 towers=6 => OK`，fps 233.8，脚本域与资产链全通。

## 3. ⑦b 的三处阻塞（开工前代码核实，**修正了批文件原设计**）

1. **`UiEvent.Wx/Wy` 恒 0**：`GameUI.cs:43` 有声明，但 `Engine/Ui/UiSubsystem.cpp` 全库无写入（注释即「M4 拖放预留；波1 恒 0」）。批文件 §3.3 原定「点击 → `Wx/Wy` → `WorldToCell`」不成立。⑦b 改走**格子按钮网格**：`UI.SetItems` 生成建造台按钮，`KeyStr` 带格号 → `Tilemap.CellToWorld` 落塔，零引擎改动。
2. **无到达/胜利闭环**：`Events.h` 无 `WaveEnd`/`Victory`；`HitboxSystem` 只在 `Health<=0` 发 `Death`，没有「怪走到基地扣血并销毁」。怪会停在基地旁不死 → `capAlive` 卡住后续刷怪。C# 需自行判定到达、扣基地血、销毁怪、统计第 10 波清场。
3. **无金币掉落**：引擎死亡时不生成 `Collectible(kind=1)`；`Inventory.gold` 接收者需同时有 `XpProgress` + `Inventory`（`Systems.cpp:892-953`）。

补充约束：`DirectorSystem` 按 `startTime` 逐波推进且**后波覆盖前波未刷完条目**（本模板 2,12,…,92s，间隔 10s > 最长刷怪 7.8s ✓）；最后一波 ≈100s ≈ **6000 帧 @60Hz**，故 `--smoke-td` 帧预算须 ≥6000（smoke-template 只有 3400）。

因此 ⑦a **不勾销** 08 的「TD 10 波通关」判据——只交付可装载可玩骨架 + 两条回归步；硬塞一个跑不通的通关断言比不交付更糟。

## 4. 提交面

- `feat(m9-b7a)`：生成器、CMake、CLI/向导、i18n、回归脚本、lint、模板产物。
- `docs(m9-b7a)`：批文件修订与勾销、08 §0/§2、M9.md ⑦ 行、WIP、AGENTS 基线、ci-daily 头注、本 DevLog。
- 保持未提交的既有独立面：`demo/svr-test/Assets/anim-*`、`pick*.png`、`.workbuddy-ai/`、`tools/__pycache__/`、M8.5 评审报告。

## 5. 下一批（⑦b）

按批文件 §7 的 ⑦b 清单：C# 摆塔状态机 + 到达/基地伤害/金币/胜利条件 → `EditorAppSmokeTd.cpp` + `--smoke-td` 回归步（10 波通关，帧预算 ≥6000）→ 波次平衡实跑 → 08 判据勾销、M9.md ⑦ 标 ✅、WIP 下一批 = ⑧。
