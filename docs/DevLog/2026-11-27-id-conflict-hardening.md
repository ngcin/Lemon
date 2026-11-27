# 2026-11-27 — ImGui ID 冲突全局加固（轮询全覆盖 + 弹出层审计 + 视图内硬唯一化）

**批**：M11 段后支持批 S2（[批文件](../Plans/M11/2026-11-27-s2-id-hardening.md)） ·
**触发**：用户拍板把 S1 的"资产面板不会"升级为"整个编辑器不会"——ID 冲突历史多次复发，
点修不够。

## 1. 三步

### ① 轮询扩到全部冒烟模式 + 统一最终 gate

- 帧末 ID 冲突轮询条件由 `launch.smoke || launch.smokeAssets` 改为
  **`launch.AnySmokeMode()`**（[EditorApp.cpp](../../Editor/App/EditorApp.cpp) 帧循环内）：
  覆盖 smoke / smokeUi / smokeDrag / smokeAnim / smokeTemplate / smokeGuid / smokeAudio /
  smokeUirml / smokeUibind / smokeUipreview / smokeUiloc / smokeLight / smokeFx /
  playTest / finalTest / smokeHidpi / smokeTilemap / smokeTile / smokeTd /
  smokePackage / smokeAssets / smokeClose。
- 所有单模式裁决之后新增**全局 gate**：`AnySmokeMode() && g_imguiErrorCount > 0`
  → `[lemon] imgui-errors: N 条 => FAIL` + `exitCode=1`。
- 告警带 `id/命中/帧号`，归因不再靠猜。

### ② 剩余共享弹出 ID 审计

- 资产面板卡片 / 目录树 / 文件对话框侧栏：S1 已改无参 `BeginPopupContextItem()`
  （跟 `LastItemData.ID`）。
- 审计结论（**无需改代码**）：
  - Hierarchy：`PushID((const void*)e.id)` 包住 `node_ctx`（2026-11-27 前已有教训注释）；
  - Inspector：组件级 `PushID(meta.name)` + 字段级 `PushID(f.name)`，slot / prefab /
    clip / guid / ref / comp_reset 均在作用域内；
  - Animation：帧格 / 段行 / 事件 chip 各有 `PushID(i/k)`。
- 单实例共享 ID 的 `OpenPopup`（保存 / 向导 / 类型菜单 / 属性弹窗）不属于多条目循环
  共享，保持原样；由 ① 的轮询兜底防未来退化。

### ③ 共用视图 32 位哈希碰撞兜底（硬唯一化）

- `av::ItemIdSet`（[AssetView.h](../../Editor/Tooling/AssetView.h)）：每个 Grid/List
  帧内维护已提交条目 ID 集合。主路径 = 完整 64 位 key 哈希（**与原行为逐位一致**）；
  若与本帧已提交条目撞 32 位哈希，按 `index + salt` 重哈希直到互异（进程内一次性
  告警），最后退密 index 派生；列表表头 ID 也纳入同一集合。
- 边界：ImGuiID 本身 32 位，无法用宽度保证数学上永不碰撞；此兜底把**同一视图
  可见集**提升为按构造两两互异。只保证本视图内部，不跨窗口、不覆盖同窗其它控件。
- 碰撞时该条目的 ID 可能随显示序跨帧变化（极端罕见；可见集唯一优先）。

## 2. 验证（2026-11-27）

| 门 | 结果 |
|---|---|
| 构建 | 通过（零新增警告） |
| ctest / 单测 | 4/4；**engine-tests 36,058 checks OK**（floor 35,800） |
| smoke-assets 隔离复跑 ×2 | **全绿**：面板 27/27（search/move/id 全 1）+ picker 35/35、rc=0 |
| 全量 editor-regression | **PASS=45 / FAIL=2**；**全日志 `ID 冲突` / `imgui-errors` = 0**（全局 gate 在所有已跑步骤干净） |
| `Engine/` diff | 零 diff |

两项 FAIL 归因（均非本批代码）：

1. **smoke-assets（回归窗口内两次红）**：`search` / `move` 注入抖动位；`id=1`（无 ID
   冲突）。窗口内并行会话在跑 combat-test（bench + 新增 `MobSystems.cs`，15:14），
   隔离复跑两次全绿。按既有"两次取优 + 隔离归因"口径判环境抖动。
2. **nsi-template**：本机 `makensis 3.13` 损坏——最小 ASCII 脚本亦
   `std::bad_alloc`；与打包代码无关（`Tools/packager` 零改动）。登记环境项，
   `brew reinstall makensis` 后复跑。

## 3. 坑

- **全局 gate 的前提是轮询覆盖**：只加 gate 不加 `AnySmokeMode()` 轮询 = 空转（S1 已
  踩过 `--smoke-assets` 漏门控）。
- **32 位 ID 是 ImGui 硬约束**：加宽 GUID 救不了；正确做法是消费纪律（完整键/条目
  作用域）+ 可见集兜底 + 回归检测。
- **共享弹出 ID 不一定是 bug**：有 `PushID` 作用域的字符串 ID 是安全的；判断标准是
  "同帧是否有多条目以同一最终 ID Begin 同一弹出层"。
- **回归期间的并行会话**：用户会同时跑 bench/新代码（本批实测两次）。先 `pgrep -fl`
  复核，红判先隔离复跑再归因，绝不杀对方的进程。

## 4. 改动文件

- `Editor/App/EditorApp.cpp`（轮询 `AnySmokeMode` + 全局 gate）
- `Editor/Tooling/AssetView.h`（`ItemIdSet` 可见集硬唯一化，Grid/List/表头）
- 文档：S2 批文件、M11.md 行、ADR-024 追记、WIP/AGENTS
- S1 的改动保持：`AssetView` 全宽键、资产/对话框弹出 ID、smoke twin、guid 发号/防线
