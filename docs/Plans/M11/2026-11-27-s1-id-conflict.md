# M11 段后支持批 S1：资源面板 ImGui ID 冲突（低 32 位截断）修复

Status: ✅ 机器面收官（2026-11-27）——修复 + 两道防线 + 验证全绿；真人走查 = 用户窗口（随 M11 走查）

## 1. 触发与根因

- 用户截图（**M11 前旧构建**；筛选 chips `assets.filter.*` 佐证——该批 key 已随 M11 删除）
  标红一对卡片：`arena.tileset` 与 `player.png`。combat-test 生成器旧 G 表
  `7e5c400000000001` / `7e5c100000000001` 低 32 位同为 `…00000001`。
- 旧实现（`git show ff27140:Editor/Panels/AssetBrowserPanel.cpp`，卡片绘制处）：
  `ImGui::PushID((int)e.guid)`——卡片 ID 只喂低 32 位。两张卡同低 32 位 → 卡内控件
  ID 相同 → ImGui `ConfigDebugHighlightIdConflicts` 在悬停命中
  `HoveredIdPreviousFrameItemCount > 1` 时弹 "2 visible items with conflicting ID" 并
  红框标出两张卡。
- M11 v2 重写后共用视图 `Editor/Tooling/AssetView.h` 用 `window->GetID(i)`（显示序）：
  不会撞，但键不稳定，且挡不住以后改回低 32 位派生。本次按用户口径统一为**完整 64 位键**。

## 2. 修复

- `AssetView.h` 网格卡片 / 列表行 ID 改为
  `it.key != 0 ? window->GetID((const void*)(uintptr_t)it.key) : window->GetID(i)`
  （资产 = 完整 guid；文件夹 / 对话框 = `PathKey` 路径哈希；key 0 才回退显示序）。
  资源面板与文件对话框两个消费方同时生效。
- 文件夹树行维持 `tree.<path>` 字符串 ID（全路径唯一，本就不是 GUID 截断）。

## 3. 防线

- **防线①（回归）**：`--smoke-assets` 夹具加 `twin.clip`——与 `smoke.png` 低 32 位
  同值（`0x10e9f2c8`）、完整 guid 不同（异类型，避免同域低 32 位体检红字）；裁决新增
  `id = g_imguiErrorCount == 0`。旧 `PushID((int)guid)` 形态在既有悬停帧必红。
- **防线②（单测 + lint）**：`EditorTests` 的 `guid generator 1000 distinct` 由"只与
  首个比较"的空心断言改为 `unordered_set` 两两互异（1000 条）；`tools/guid-lint.sh`
  新增 R5——生成器真源 + combat-test 内零填充家族 GUID 红灯；存量工程
  （svr-test / vs-survivor / Templates）家族登记为迁移债，不首班车。
- **数据面**：`gen-project.py` GUID 改名字 FNV-1a 64（与 `Core/Fnv1a64.h` 同算法），
  发号断言全宽 / 低 32 位两两唯一且低 32 位 ≥ 0x10000；combat-test 重生成 +
  `CombatConfig.cs` 同步 + manifest 清除。

## 4. 验证（2026-11-27）

| 门 | 结果 |
|---|---|
| 构建（`cmake --build --preset mac`） | 通过 |
| 单测 `lemon-tests` | **36,058 checks OK**（floor 35,800；两两互异断言生效） |
| `dotnet build Game.csproj -c Release` | 0 warning / 0 error |
| `--smoke-assets`（660 帧） | 面板 27/27 + `id=1`、picker **35/35**、rc=0；撤防版（低 32 位 ID）`id=0`/rc=1 —— 防线咬合自证 |
| combat-test 冒烟（S 档 600 帧） | `[combat] ready ... => OK` · `[combat] smoke ... => OK` · `editor-smoke PASS`、rc=0 |
| `tools/guid-lint.sh` | clean |
| `git diff --stat Engine/` | 零 diff |
| 生成器重跑 | 逐字节稳定 |

另发现并修复：**右键菜单共享弹出 ID**（`asset_ctx` / `folder_ctx` / `side_ctx` 在多条目
循环里重复 Begin → 菜单项重复提交；新轮询实测 `id=0xf23edba8 帧=234`）——改为
`BeginPopupContextItem()`（跟 `LastItemData.ID`）。同类共享 ID 在 Hierarchy / Inspector /
Animation 面板仍在，登记后续候选。

## 5. 坑

- 截图来自 M11 前构建（筛选 chips 佐证）；当前 v2 已无该控件，但共用视图 ID 仍按用户
  口径升为全宽键并补钉板——修的是"这类 ID 派生"，不是旧控件复活。
- 冒烟期间发现并行 `--bench-scene` 进程占用 combat-test（GPU / 项目目录双争用）：首跑
  smoke-assets 的 move/multi 红判争用，待其退出后复跑。
