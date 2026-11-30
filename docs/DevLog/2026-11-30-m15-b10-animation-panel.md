# M15 批⑩ 收口 —— 动画面板（右区 + 胶片带 + 左列，全批文案落地）

- 日期：2026-11-30
- 批文件：[2026-11-30-b10-animation-panel.md](../Plans/M15/2026-11-30-b10-animation-panel.md) · 依据 [M15.md](../Plans/M15/M15.md) ⑩ · [ADR-030](../ADR/ADR-030-EditorUI-v3-Design-Baseline.md) D-⑩ / D-⑬ · [text-parity-anim.md](../EditorUI/text-parity-anim.md)
- 执行：主会话任务书 + `deepseek-implementer`（同一 worktree 两轮：⑩a 右区 → ⑩b 胶片带 / 左列），主会话逐行审核 + 补充轮。
- 提交：未提交（随 M15 段落合并时一并提交）。

## 1. 结果

| 区 | 结果 |
|---|---|
| 文案 | `anim.*` 改值 **73 键** + 删除 `anim.set.footnote` + 新增 **7 键**（`frame.count_fmt` / `frame.strip_shortcuts` / `empty_title` / `play.shortcut_hint` / `set.header` / `set.count_fmt` / `frame.append_cell`）——全部由主会话脚本从对照表写入（`parity_tool.py`，`anim.json` 写回格式逐字节兼容） |
| 右区（⑩a） | 蓝色只读横幅（`kAccentDim` α0.55 / accent 圆点 / 13px 亮字）；帧操作行单行（添加帧 ▾ 主按钮 / 复制 / 删除 / 分隔线 / fps / 循环 / 裸 clip 名称；保存键带图标、`dirty && !ro` 才亮强调底 + 描边 + 脏点，宽区右对齐）；传输键（`Start` / `Back` 左 / `Back` 镜像右 / 播放恒 accentDim）+ 当前帧衬底框；信息三行 13px；事件 chips 胶囊化（圆角 10 / 13px / `×` 换关闭图标钮）；帧列表头三段（缩放 / 标题 / 快捷键短提示 / 右对齐帧数）；无目标两行空态 |
| 胶片带 + 左列（⑩b） | 段行 44 高 / 缩略图 32 / 名称主字号 / 元信息 13px / 选中 `kSelectRow` + 2px accent 左条 / 选中且脏 → 行尾 warn 脏点；左列「动画集」小标题 + 集名框 `AssetAnimSet` 图标 + 右端「N 段」计数 + 搜索框图标；帧格 `kBgDeep` 底 + 1px `kBorder` + 圆角 2、帧号 13px（选中 accent）；尾部虚线「追加」格（4/4 分段 + Add 图标 + 13px 文字）；三处菜单接 `MenuItemIcon`（帧 / 段 / 加帧下拉） |
| 钩子 | `anim.banner` / `anim.addframe` / `anim.save` / `anim.empty` 新增；`sheetpick.*` / `animset.*` / `clipcreate.ok` / `animpanel.*` 全部未动 |

## 2. 关键决策与实现侧修正

- **共享件 `av::BarSeparator` 修复**（主会话）：旧实现把 `p` 取在 `Dummy` 之后（`GetCursorScreenPos` 已落到下一行行首），线画在条行下方、整条不可见。改为取 `GetItemRectMin()`、画在 dummy 自身 3px 内、末尾 `SameLine` 回条行。⑩ 是该 helper 的首个（也是当前唯一）调用方，截帧像素级确认（zh/en 各一条 1px 竖线）。
- **双加号**：`anim.frame.add` 的值自带「+」，再叠 `IconKind::Add` 会双加号。裁决 = 去掉按钮图标（文案键在对照表里是「保留」，不能改值；原型「图标 + 无前缀文字」的差异登记残差，留 ⑫ 统一处理）。
- **帧格描边顺序**（任务书修正）：描边若也铺在 `AddImage` 之前会被不透明帧图整条盖住（实测只余 0.5px 抗锯齿外沿）；实现改为填充在前、1px 描边在 `AddImage` 之后。
- **段右键「从集移除」图标**：实现时 `IconKind::Detach` 尚未预置，暂用 `Close`；合并进主树时已升级为 `Detach`。
- **大窗 / 停靠切换与面包屑让位**（功能面 / 与左列重复）；`anim.big_window` / `anim.dock` 两键不采用。

## 3. 实测与门禁

- `check_alignment` rc=0（`anim.json: 237 keys` / `代码消费键 684/684`）；`ctest` 4/4。
- gate **l0 9/9**、**l1 34/34**（`--add anim-chain-smoke,anim-chain-smoke-en` 绿，含 `bench-survivor fps=88`）；首轮 l1 的 1 红经隔离复跑归因为 flake。
- 截帧：`/tmp/m15-b10/{anim2-zh,anim2-en,anim3-zh,anim3-en}.png`；像素级核对分隔线（`删除帧` 与 `fps` 间 1px）、单加号、段行行距 49 逻辑（44 + 6）、缩略图 32、文字 x = 行左 + 46、帧格边框压在贴图上、en 无越界。

## 4. 「smoke-ui 注入抖动」终局定性（2026-11-30）

主树合并后 l0 出现 `smoke-ui` `pill=0/1/1` 红。排查：

1. 负载 2.1 时隔离复跑 **3/3 全红** → 不是负载抖动。
2. **A/B**：主树把 `HierarchyPanel.cpp` 退回 HEAD 重编 → 仍红（排除 ⑧）。
3. 直接跑冒烟（不带回归环境变量）→ 绿；加 `LEMON_USERDATA_DIR` 仍绿；加 **`LEMON_NO_ACTIVATE=1`**（回归脚本必设）→ 红，且**失败段在 `pill` / `gsel` 之间游走**。
4. **纯 HEAD 控制组**（未改一行，同样环境）3 连测：run1 **FAIL**（`pill=0/1/0`）、run2/3 OK；同轮**主树 3/3 OK**。

结论：**既有注入链抖动**（`LEMON_NO_ACTIVATE` 下窗口不激活时的合成输入偶发丢帧），与本轮任何批次无关；本机 `09 §9` 已登记的 `smoke-ui` / `smoke-drag` 抖动族同源。处置 = 按 flake 口径（`retry_step` 两次取优）+ 主树重取绿点；若后续在高负载下反复出现，再考虑给 `pill` 段加「按下后重试一帧」的重锚（同批② 手法）。

## 5. 残差（并入 M15 统一人工验证窗口）

1. 添加帧按钮无图标（双加号取舍，见 §2）。
2. 大窗 / 停靠切换、面包屑未做。
3. 选中段行视觉 / 帧号 13px / 三处菜单图标**无截帧证据**（默认停靠高度把选中行滚出可视区、帧号贴面板下缘被裁、菜单截图时闭合）——需人工目检。
4. 帧格描边 1px 在 1× 屏上偏细（与原型一致），4K/Retina 观感并入统一窗口。
