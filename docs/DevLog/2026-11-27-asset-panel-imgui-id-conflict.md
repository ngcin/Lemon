# 2026-11-27 — 资源面板 ImGui ID 冲突（低 32 位截断）修复 + 两道防线

**批**：M11 段后支持批 S1（[批文件](../Plans/M11/2026-11-27-s1-id-conflict.md)） ·
**触发**：用户走查截图——combat-test 的 `arena.tileset` 与 `player.png` 两张卡被 ImGui
红框标出（"2 visible items with conflicting ID"）。

## 1. 根因

- 该图来自 **M11 前旧构建**：截图中筛选 chips（`assets.filter.*`）是旧版类型过滤小按钮，
  这些 key 已随 M11 v2 删除（现为类型下拉）。
- 旧卡片实现（`git show ff27140:Editor/Panels/AssetBrowserPanel.cpp`，卡片绘制处）：
  `ImGui::PushID((int)e.guid)`——**只喂 GUID 低 32 位**。combat-test 旧 G 表把
  「类型前缀 + 零填充计数器」拼成 GUID：`arena.tileset = 7e5c400000000001`、
  `player.png = 7e5c100000000001`，低 32 位同为 `0x00000001` → 两张卡内控件 ID 相同 →
  ImGui `ConfigDebugHighlightIdConflicts` 在悬停命中
  `HoveredIdPreviousFrameItemCount > 1` 时弹错误并红框标出。
- M11 v2 重写后的共用视图（`Editor/Tooling/AssetView.h`）用 `window->GetID(i)`（显示序）：
  不撞，但键不稳定；按用户口径统一升为**完整 64 位键**（资产 = guid；文件夹 / 对话框 =
  `PathKey`；key 0 才回退显示序）。

## 2. 修复

1. **条目 ID 全宽键**：`av::Grid` / `av::List` 的单元命中 ID 改为
   `it.key != 0 ? window->GetID((const void*)(uintptr_t)it.key) : window->GetID(i)`。
   资源面板与文件对话框两个消费方同时生效；文件夹树行维持 `tree.<path>`（全路径唯一）。
2. **右键弹出层 ID 跟条目走**（本次新发现）：`OnCell` / 树行 / 对话框侧栏原先共用
   `"asset_ctx" / "folder_ctx" / "side_ctx"`——菜单打开时每个条目都会 `Begin` 同 ID
   弹出层，菜单项被重复提交。新增的 ID 冲突轮询实测抓到 `id=0xf23edba8 帧=234`
   （右键 → 重命名菜单项），改为无参 `BeginPopupContextItem()`（`LastItemData.ID`）。
3. **轮询门控扩展**：ID 冲突轮询原只在 `launch.smoke` 生效，`--smoke-assets` 下防线
   根本不跑（首版防线空转）。现改为 `launch.smoke || launch.smokeAssets`，告警带
   `id/命中/帧号`。撤防自证：把卡片 ID 临时改回低 32 位 → 告警出现、`id=0`、rc=1；
   恢复后 `id=1`、rc=0。

## 3. 防线

- **防线①（回归）**：`--smoke-assets` 夹具新增 `twin.clip`——与 `smoke.png` 低 32 位
  同值（`0x10e9f2c8`）、完整 guid 不同（异类型，避免同域低 32 位体检红字）；两张卡同屏，
  既有悬停帧即触发检测。裁决行新增 `id=g_imguiErrorCount==0`。
- **防线②（单测 + lint）**：`TestMetaGuidRoundtrip` 的"1000 distinct"由**只与首个比较**
  的空心断言改为 `unordered_set` 两两互异；`tools/guid-lint.sh` 新增 R5——生成器真源
  （`demo/**/*.py`）+ combat-test 内零填充家族 GUID（`8hex 0{4} 4hex`）红灯。存量工程
  （svr-test / vs-survivor / Templates）为零填充家族存量，迁移归各自下次重生成，R5 不
  首班车。
- **数据面**：`gen-project.py` GUID 改名字 FNV-1a 64（与 `Core/Fnv1a64.h` 同算法）：
  `name_guid()` 确定性重哈希避开低 32 位 < 0x10000；`assert_guids_unique()` 断言全宽 /
  低 32 位两两唯一。combat-test 重生成 + `CombatConfig.cs` 16 个常量同步 + manifest 清除。

## 4. 验证（2026-11-27）

| 门 | 结果 |
|---|---|
| 构建 `cmake --build --preset mac` | 通过（零新增警告；`ld` 重复库提示既有） |
| 单测 `lemon-tests` | **36,058 checks OK**（floor 35,800；两两互异断言生效） |
| `dotnet build Game.csproj -c Release` | Build succeeded，0 warning / 0 error |
| `--smoke-assets`（660 帧） | **全绿**：面板 27/27 + `id=1`，picker **35/35**，rc=0（撤防版 `id=0` rc=1，自证防线咬合） |
| combat-test 冒烟（S 档 600 帧） | `[combat] ready ... => OK` · `[combat] smoke ... => OK` · `editor-smoke PASS`，rc=0 |
| `tools/guid-lint.sh` | clean（57 个 C# 文件 + 模板生成器嵌入源） |
| `git diff --stat Engine/` | **零 diff** |
| 生成器重跑 | 逐字节稳定（第二次运行 git status 不变） |

## 5. 坑

1. **截图样张属于旧构建**——旧版筛选 chips（`assets.filter.*`）已随 M11 删除；本次修复
   的是"低 32 位派生 ID"这一类，旧控件不复活。
2. **并行 bench 争用**：验证期两次撞上 `--bench-scene`（combat-test，GPU + 项目目录双
   负载），smoke-assets 首跑 move/multi 红判争用；按 WIP 纪律 `pgrep` 复核、待其退出后
   复跑取优。
3. **防线空转三连**（也是本次最有价值的教训）：①轮询门控漏 `--smoke-assets`；②自定义
   `ItemAdd` 的条目不走 `ItemHoverable` 就不参与冲突检测——`HitCell` 走 `ButtonBehavior`
   才成立；③`smoke-assets` 的 `type` 位是已知注入抖动位（回归步两次取优），与本次修复
   无关。撤防（改回低 32 位 ID）实测 `id=0`/rc=1 才证明防线真咬。
4. **右键菜单共享弹出 ID**：`BeginPopupContextItem("asset_ctx")` 在多条目循环里 = 弹出
   层 ID 重复；无参版跟 `LastItemData.ID`。同类共享 ID 仍存在于 Hierarchy / Inspector /
   Animation 面板，登记后续候选（轮询目前只在 smoke / smoke-assets 开）。

## 6. 改动文件

- 编辑器：`Editor/Tooling/AssetView.h`（Grid/List ID）、`Editor/Panels/AssetBrowserPanel.cpp`
  （卡片/树弹出层 ID）、`Editor/Tooling/FilePicker.cpp`（侧栏弹出层 ID）、
  `Editor/App/EditorAppSmokeAssets.cpp`（twin 夹具 + `id` 裁决位）、
  `Editor/App/EditorAppSmoke.h`（`g_imguiErrorCount` 外部链接声明）、
  `Editor/App/EditorApp.cpp`（错误汇外部链接 + 轮询门控 + 告警带 ID/帧）。
- 测试/工具：`tests/engine/EditorTests.cpp`（两两互异）、`tools/guid-lint.sh`（R5）。
- 数据：`demo/combat-test/tools/gen-project.py`、`demo/combat-test` 重生成产物
  （三场景 / 动画 / tileset / .meta / project.lemon）、`Assets/Scripts/CombatConfig.cs`
  （16 个 GUID 常量同步）。
- 文档：ADR-024 追记、M11.md S1 行、本条目、S1 批文件、WIP。
