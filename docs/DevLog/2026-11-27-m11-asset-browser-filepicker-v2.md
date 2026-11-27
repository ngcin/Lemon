# 2026-11-27 — M11 资源面板与文件对话框重设计（批①–⑤ 机器面收口）

Status: 机器面 done（批⓪–⑤ 全 ✅；真人走查 = 用户窗口，对照 `docs/AssetBrowser/prototype-{panel,file-dialog}.svg` 逐项）。权威决策 = [ADR-024](../ADR/ADR-024-AssetBrowser-And-FilePicker-Redesign.md)，枢纽 = [M11.md](../Plans/M11/M11.md)，设计稿 = [批⓪](../Plans/M11/2026-11-26-b0-design-and-kickoff.md)。
门禁终账：回归 full **47/47 PASS rc=0**（build/mac-m11）· 单测 **36,058** checks（底 35,800）· i18n 代码消费键 **649/649** · `Engine/` **零 diff** · 金回放零重录 · vtable 零新增（`Engine/` 未动即证）· 截帧对照原型目检通过。

> 本条为 M11 全段实现总账（批⓪ 之外未逐批开批文件——批①–⑤ 的事件流水合并记本条，
> 与枢纽页 §2 批次表一一对应；后续段如沿用此合并记账式，枢纽页应先声明）。

## 1. 各批落位（枢纽页 §2 → 实际落点）

| 批 | 内容 | 主落点 | 机器面证据 |
|---|---|---|---|
| ① | 共用内容视图 + 选择模型 + 排序 | `Editor/Tooling/AssetView.{h,cpp}`（av::Grid/av::List/SelectionModel/SortState + ToolIconButton/ToolButton/BeginBar/EmptyState）、`Editor/Tooling/ItemModel.{h,cpp}`（ViewItem） | 单测：选择三态/范围/全选/焦点/排序；现有面板与对话框外观不变 |
| ② | 面板骨架（导航条 / 目录树 / 操作栏 / 表格区归位）+ 钩子重锚 | `Editor/Panels/AssetBrowserPanel.cpp` 重写为五区 | `--smoke-ui` OK（含布局/重开链） |
| ③ | 面板操作 + 文件夹一等公民 | 多选/键盘/Delete 捕获（`CapturesGlobalKeys`）/就地重命名/删除确认/空状态/递归搜索/导入落当前目录；`AssetDatabase` `NewFolder`/`RenameFolder`/`RemoveFolder` + 实盘枚举（空目录可见）+ `FileWatcher` 目录快照 | 单测三接口 + 实盘枚举；冒烟：改名后目录段不变、Delete 后实体数不变、新建文件夹可见 |
| ④ | 拖放移动 | 落文件夹卡片 / 树节点 = `Rename` 通路（GUID 不变）；禁移类型拒绝 | 冒烟 `move=1`；`06-Asset` §2 修订注记已落 |
| ⑤ | 文件对话框重构（五区） | `Editor/Tooling/FilePicker.{h,cpp}` 重写（h 230 行 / cpp 1,346 行，零警告）；`PickerKind{Open,Save,Import}` + `OpenDir`/`OpenMulti`；收藏/最近/视图/排序持久化进 `EditorSettings.picker`（+ `SetEditorSettingsPathOverride` 测试改道）；`--smoke-assets` 增对话框段 35 断言（看门狗 310→660，冒烟设置重定向临时文件） | 裁决行 `smoke-assets picker: 35/35 => OK`；`--smoke-anim` 选择器链 3 跑全绿（zh×2 + en） |

程序化图集（D17）：`IconKind` 净增 **26 枚**（导航 5 / 文件夹 2 / 视图 2 / 工具·操作 7 / 对话框 3 / 类型字形 7，全部自绘、不引图标字体）。

## 2. 门禁终账（2026-11-27 实测）

- 回归 full（`tools/editor-regression.sh full build/mac-m11`）：**PASS=47 FAIL=0 rc=0**；
  bench-survivor 门禁 fps=**82** ≥ 65。smoke-assets 步描述与 `--frames 660` 已随批⑤ 更新。
- ctest 4/4：engine-tests **36,058 checks OK (floor 35,800)** / imgui-isolation / script-tests / pkg-pe-selftest 全过。
- `python3 Editor/Strings/check_alignment.py`：**649/649** 代码消费键有定义，全部模块双侧对齐；
  `filepicker.json` zh-CN/en 各 **42 键**。
- `git diff --stat Engine/` 为空；vtable 零新增由零 diff 承接；金回放三档零重录（回归内含）。

## 3. 微验证 T1–T3 钉板（批⓪ §7 三条）

- **T1（13px 次级字号）**：**达标，维持 13px**。截帧实证（面板栏题 / 对话框「位置：」「目录与文件：」
  13px 栏题、大小·时间列、侧栏段题）在 1× STHeiti 下清晰锐利，不回退 16px。
- **T2（万级树+网格帧耗时，目标面板 OnGui <1ms/帧）**：**达标**。临时插桩实测（env 门控，
  测后已还原、还原后复核 `editor-smoke PASS` + smoke-assets 全绿）：夹具 = **12,000 资产 /
  202 目录 / 24,001 文件**，`--smoke-assets` 全真人链驱动（树/导航/视图/搜索/改名/删除/拖放），
  面板可见 595 帧：首帧 **0.316ms**、稳态 **avg 0.100ms/帧**、重建帧（全量重排）max **5.007ms**
  （仍远低于 16.7ms 帧预算）；稳态靠世代缓存 + `ListClipper` + 树按需展开（b0 预案即实现形态）。
  同夹具功能链 26/26 + 35/35 全绿、0 error。
  *测量口径注意：basic `--smoke` 的 assets 检查走 DB 层，面板 OnGui 只在标签可见帧被调——
  T2 必须挂 `--smoke-assets` 的面板相位测。*
- **T3（拖放命中手感）**：机器面 = smoke-assets `move=1`（树节点 + 文件夹卡片双落点、GUID 不变、
  禁移类型拒绝）；悬停自动展开按 ADR 未做；真人手感 = 走查窗口。

## 4. 截帧对照原型（本段验收主判据）

- 面板：16 张（三档停靠密度 + 菜单 / 就地重命名 / 删除确认 / 搜索 / 拖放）对照
  `prototype-panel.svg`，逐项吻合。
- 对话框：8 张（17 打开场景 / 18 类型下拉展开 / 19 目录模式 / 20 列表视图+排序箭头 /
  21 筛选「Level」只剩匹配项 / 22 另存 / 23 覆盖态（警示行 + 红色覆盖保存）/
  24 多选（已选 N 项提示行 + 类型「图片 (*.png *.jpg)」+ .meta 灰显））对照
  `prototype-file-dialog.svg`，五区结构 / 控件排布 / 状态形态逐区吻合。
- **对照片发现并当场修复 3 处**：
  1. **首帧侧栏缺「项目」快捷位置**——chrome 是「先 `IsOpen()` 再传 quickDirs」，`Begin()` 的
     侧栏快照早于参数到达（要导航/收藏一次才刷出）。修：`SetQuickDirs` 比较置脏 +
     `Draw()` 帧首补建（帧首做，不在遍历中途）。
  2. **空 收藏/最近 段仍渲染段题**——改 `RebuildSideRows`：段内无行不出段题。
  3. **隐藏文件开关是文字钮**，原型为眼睛图标——换 `IconKind::EyeOff` 图标钮（文案进悬停提示），
     工具条右侧排布与原型一致（👁 · 筛选框 · 漏斗 · 排序 · 网格 · 列表）。

## 5. 残余偏差（原型/规格 vs 编码，如实登记）

1. 底部条文件名标签统一用「文件名：」（原型打开模式画的是「文件：」）——两模态共用一键，简单一致。
2. `.scene` 等类型字形用编辑器现役图集字形（非原型手绘的叠层样式）——与资源面板一致优先（D17 本意）。
3. 排序钮显式占工具条一位（原型图未画排序钮，但 D15 规格文本含「排序」）。
4. 就地重命名选中文本 = 文件名主干（扩展名不灰显不选中）——系统惯例，替代原型讨论稿的灰扩展名案。
5. F2 = 全局就地重命名入口（原型只画右键菜单项）；「在文件管理器中显示」走 SDL process API 揭示
   （实现细节，用户可见行为与原型一致）。
6. D19 段位落 M11（原型页口径随之）。

## 6. 踩坑（本段新增，供后续段引用）

1. **跨帧两段式初始化要给「参数晚到」留补建口**：`Open()` 在 UI 遍历中执行、调用方参数
   （quickDirs）下一帧头才到——`Begin()` 里的快照必然旧。凡「先置状态、后到参数」的对接，
   参数侧做变更检测置脏 + 消费侧帧首重建（本段坑①的修法）。
2. **`AddRectFilled` 第 5 参是 ImDrawFlags 不是 alpha**——传 `0.5f` 被静默截断为 0；
   半透明要写进 `ImVec4` 颜色的 w。
3. **press/click 两帧都要记 `cellClicked_`**：点击 = 选中帧 + 抬起帧，若只记 press，
   抬起帧被空白点击逻辑当「点在空白」清掉选择（smoke-anim 假红的根因；AssetBrowserPanel 同款惯例）。
4. **`SetTextOverride` 只存 `const char*`**——临时 `std::string::c_str()` 在 BeginFrame 消费前
   已析构 = 路径栏收到野串；用稳定成员缓冲。
5. **ImGui Esc 时序**：`NewFrame` 先关弹层 / 清 ActiveId——输入框的 Esc 要看「上一帧 active」；
   嵌套弹层一次 Esc 关两层要记 `subPopupPrev_`（本帧 Esc 已被更内层消费就不再落地）。
6. **聚合初始化字段序错位是静默逻辑错**：`SideRow{...}` 的 key/hook 互换后编译照过、
   35 条断言连红——聚合初始化逐字段对照声明序（声明处注释序 ≠ 直觉序时尤其）。
7. **macOS `.ips` 崩溃报告可替代 lldb attach**（attach 常败于 "could not pause"）：
   frame 0 符号 + 偏移足以定位（本段 = 空向量 `front()`）。
8. **冒烟夹具种子要在确认无悬挂引用后落盘**：面板段删除过的资产仍被场景引用时，
   保存种子场景会打「资产已删除但仍被引用」错误行——种子场景用新鲜场景保存。

## 7. 关联

[ADR-024](../ADR/ADR-024-AssetBrowser-And-FilePicker-Redesign.md) · [M11.md](../Plans/M11/M11.md) ·
[批⓪ 设计稿](../Plans/M11/2026-11-26-b0-design-and-kickoff.md) ·
原型：[资源面板](../AssetBrowser/prototype-panel.svg) · [文件对话框](../AssetBrowser/prototype-file-dialog.svg) ·
[05-Editor §2/§5 修订注记](../EngineDesign/05-Editor.md) · [06-Asset §2 修订注记](../EngineDesign/06-Asset-Pipeline-Out-of-Box.md) ·
[08 路线图](../EngineDesign/08-Development-Roadmap.md) · [09-Testing](../EngineDesign/09-Testing.md)
