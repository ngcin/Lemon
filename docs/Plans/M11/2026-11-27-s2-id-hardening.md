# M11 段后支持批 S2：ImGui ID 冲突全局加固（轮询全覆盖 + 弹出层审计 + 视图内硬唯一化）

Status: ✅ 机器面完成（2026-11-27）——三步落地；全量回归 45/47（2 项环境/抖动已分类），ID 面 0 告警

## 1. 背景

S1（[批文件](./2026-11-27-s1-id-conflict.md)）修掉了资源面板低 32 位截断与共享弹出 ID，
并补了 `--smoke-assets` 防线。但用户指出 ID 冲突"已经出现过很多次"——点修不够，需要
全局保证。用户拍板执行三步加固。

## 2. 三步

### ① 轮询扩到全部冒烟模式 + 统一最终 gate

- `EditorApp` 帧末 ID 冲突轮询条件由 `launch.smoke || launch.smokeAssets` 改为
  **`launch.AnySmokeMode()`**（覆盖 smoke/smokeUi/smokeDrag/smokeAnim/smokeTemplate/
  smokeGuid/smokeAudio/smokeUirml/smokeUibind/smokeUipreview/smokeUiloc/smokeLight/
  smokeFx/playTest/finalTest/smokeHidpi/smokeTilemap/smokeTile/smokeTd/smokePackage/
  smokeAssets/smokeClose）。
- 在所有单模式裁决之后新增**全局 gate**：`AnySmokeMode() && g_imguiErrorCount > 0`
  → 打印 `[lemon] imgui-errors: N 条 => FAIL` 并 `exitCode=1`。
- 意义：任何回归步（不只是 smoke/smoke-assets）都会因 ID 冲突/空标签等 ImGui 错误变红。

### ② 剩余共享弹出 ID 审计

- 资产面板卡片 / 目录树 / 文件对话框侧栏：S1 已改无参 `BeginPopupContextItem()`
  （跟 `LastItemData.ID`）。
- 审计结论：Hierarchy（`PushID(e.id)`）、Inspector（组件级 `PushID(meta.name)` +
  字段级 `PushID(f.name)`，含 slot/prefab/clip/guid/ref/comp_reset）、Animation
  （帧格/段行/事件 chip 各有 `PushID(i/k)`）**均已按条目作用域唯一化**，无裸共享
  ID；不再改代码（避免无意义 churn），由 ① 的轮询兜底防未来退化。
- 仍为单实例共享 ID 的 OpenPopup（保存/向导/类型菜单/属性弹窗等）不属于"多条目
  循环共享"，保持原样。

### ③ 共用视图 32 位哈希碰撞兜底（硬唯一化）

- `av::ItemIdSet`（`Editor/Tooling/AssetView.h`）：每个 Grid/List 帧内维护已提交
  条目 ID 集合；主路径 = 完整 64 位 key 哈希（原行为逐位一致）；若与本帧已提交
  条目撞 32 位哈希，则按 `index + salt` 重哈希直到互异（进程内一次性告警），最后
  退密 index 派生。列表表头 ID 也纳入同一集合。
- ImGuiID 本身是 32 位，"永不碰撞"在数学上无法由宽度保证；此兜底把**同一视图
  可见集**提升为按构造两两互异（正常路径零变化、碰撞才触发）。
- 边界：只保证本视图可见集内部，不跨窗口、不覆盖同窗其它控件（导航/状态栏等）。

## 3. 验证（2026-11-27）

| 门 | 结果 |
|---|---|
| 构建 | 通过 |
| ctest / engine-tests | 4/4 / **36,058 checks OK** |
| smoke-assets 隔离复跑 ×2 | 全绿（27/27 + id=1、picker 35/35、rc=0） |
| 全量 editor-regression | **PASS=45 / FAIL=2**；**全日志 ID 冲突/imgui-errors = 0** |
| `Engine/` diff | 零 diff |

FAIL 归因（非本批代码）：① smoke-assets 回归窗口内两次红 = search/move 注入抖动
（id=1 无冲突；并行会话正在跑 combat-test，隔离复跑两次绿）；② nsi-template =
本机 makensis 3.13 损坏（最小 ASCII 脚本亦 std::bad_alloc；`Tools/packager` 零改动），
登记环境项。全量回归 rc=1 由这两项导致，ID 加固目标本身以"0 告警 + 隔离绿"闭环。

## 4. 风险与坑

- 全局 gate 可能暴露存量模式中的既有 ImGui 错误——按根因修复，不按模式豁免。
- 回归期间并行 `--bench-scene`/其它编辑器会放大抖动（`pgrep -fl` 先复核）。
- 32 位哈希兜底会改变碰撞项跨帧 ID（极端罕见）；可见集内唯一优先。
