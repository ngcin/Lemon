# 文案对照 · 主索引（M15 批⓪b · 2026-11-29）

> 引擎文案全集 = `Editor/Strings/{zh-CN,en}/*.json`，13 模块 × 2 语言、每语言 **941** 键（M15 批⑤ 重基线：+3 新增 −1 退役；939 为 ⓪b 快照）。本文件是总口径与裁决点汇总；逐键处置在各模块对照表（下方文件索引）；术语查证见 [unity-terms.md](./unity-terms.md)；图标映射见 [icon-map.md](./icon-map.md)。校验：`node docs/EditorUI/text-parity.check.mjs`（断言 (a)–(k) 见脚本头注释）。

## 口径

1. **基准（K4 / K5）**：文案跟成熟引擎（Unity 为主，查证为准，见 unity-terms）；内容和行为跟引擎现状；样式跟设计图。成熟引擎有对应物的照它，都没有才自己取名；不写解释性长句。
2. **每键恰归一类**：保留（只列键名）/ 改文案（键 | 现状 zh / en | 目标 zh / en | 依据）/ 删除（键 | 现状 | 依据）/ 新增（拟用键名 | 目标 zh / en | 用途 | 依据）。原型里确实出现、引擎现没有的界面文案才登记新增。
3. **单元格约定**：`\|` = 竖线，`\n` = 换行，`\\` = 反斜杠；文案自带首尾空格时首尾各多写一个空格。
4. **K4 拿不准标记（已退役）**：依据里原用带问号的 K4 标记表示「拿不准是否算『解释过多』」，计入统计表「改（待裁决）」列；2026-11-29 已全部裁决归位（见下「裁决记录」），该标记不再新增，「改（待裁决）」列保留但应恒为 0。
5. **不翻译**：日志 / 注释 / ID / 扩展名 / guid / 枚举值名 / undo 动作名。Engine 侧错误串不在范围。
6. **M11 定稿模块**（assets 111 键、filepicker 42 键）：默认全保留（原型 D12 不重做），冲突只列观察项；重点键例外单独处置。
7. **目标文案红线（断言 j）**：不出现 ADR 编号 / 里程碑号 / 文档路径 / 章节号 / 内部流程用语。

## 统计

| 模块 | 保留 | 改（明确） | 改（待裁决） | 删 | 新增 | 现有键 |
|---|---|---|---|---|---|---|
| anim | 125 | 105 | 0 | 1 | 12 | 231 |
| assets | 110 | 1 | 0 | 0 | 0 | 111 |
| chrome | 108 | 12 | 0 | 1 | 0 | 121 |
| common | 8 | 0 | 0 | 1 | 0 | 9 |
| console | 7 | 1 | 0 | 0 | 7 | 8 |
| display | 159 | 40 | 0 | 1 | 3 | 200 |
| filepicker | 42 | 0 | 0 | 0 | 0 | 42 |
| hierarchy | 31 | 12 | 0 | 0 | 10 | 43 |
| inspector | 59 | 19 | 0 | 0 | 13 | 78 |
| package | 9 | 6 | 0 | 0 | 2 | 15 |
| panels | 54 | 6 | 0 | 0 | 0 | 60 |
| profiler | 9 | 5 | 0 | 0 | 9 | 14 |
| viewport | 7 | 2 | 0 | 0 | 5 | 9 |
| **合计** | 728 | 209 | 0 | 4 | 61 | 941 |

## 文件索引

| 文件 | 内容 |
|---|---|
| [text-parity-anim.md](./text-parity-anim.md) | `anim.*`（动画面板 / 动画集 / 帧事件 / 精灵表取帧），177 键 |
| [text-parity-animctrl.md](./text-parity-animctrl.md) | `animctrl.*` 与 `anim.lint.*`（状态机面板 / 事件检查），54 键 |
| [text-parity-assets.md](./text-parity-assets.md) | assets 与 filepicker（M11 定稿，默认全保留），153 键 |
| [text-parity-chrome.md](./text-parity-chrome.md) | chrome（菜单 · 工具栏 · 状态栏 · 模态 · 向导），119 键 |
| [text-parity-display.md](./text-parity-display.md) | display（检查器组件标题与字段标签），200 键 |
| [text-parity-inspector.md](./text-parity-inspector.md) | inspector 与 hierarchy（检查器 · 层级），121 键 |
| [text-parity-ui.md](./text-parity-ui.md) | panels · package · profiler · common · viewport · console（六小模块），115 键 |
| [unity-terms.md](./unity-terms.md) | Unity 术语查证表（T01–T67+，逐条官方出处） |
| [icon-map.md](./icon-map.md) | IconKind 52 枚 ↔ 原型 ICONS 映射与处置 |

## 重点键处置索引

评审扫出的 16 条「解释过多 / 内部术语外露」键（批⑫ 也引用此清单），全部已归「改文案」或「删除」：

`prof.hot_reload_fmt`（profiler）、`prof.gc_hot`（profiler）、`insp.play_banner`、`insp.clip_none`、`insp.script_tooltip`（inspector）、`animctrl.params.full_tooltip`（animctrl）、`about.line1_fmt`、`about.line3`（删）、`status.info_fmt`、`menu.assets_stat_fmt`、`audio.retrigger`（chrome）、`assets.status.health_fmt`（assets）、`hier.make_prefab`（hierarchy）、`anim.loop.tooltip`、`anim.save_all_missing`（anim）、`modal.script_not_ready_body`（chrome）。

- 处置口径：去掉 ADR / 里程碑编号、文档路径、内部黑话（体检红字 / 黑板 / 体检 / 治理 / 沙盒 / 悬空 / Play World）与机制解释括注；目标文案一句话说完（断言 j 管红线，K4 管长度）。
- `about.line3` 是唯一删除的重点键：开发计划文档路径外露，无用户向替代内容，整行移除（代码 `EditorAppChrome.cpp:704` 一并删，随批⑫）。

## 裁决记录（2026-11-29 用户按推荐追认）

9 个裁决点全部按推荐执行（零翻案），全文见 [追认 DevLog](../DevLog/2026-11-29-m15-b0b-ratify.md)：

1. **① 组件标题形态**（display，37 键）：zh / en 均为类型名原样（`SpriteRenderer` / `Transform2D`）——Unity 编辑器 UI 不翻译组件标题（T68）。
2. **② Prefab 第三动作 zh**（inspector）：zh 与 en 同取「Unpack」——Unity 中文编辑器菜单项保留英文（T19）。
3. **③ 右键菜单「标签 + 快捷键」**：拆开——文案键只留标签，快捷键由代码走 `MenuItem(label, shortcut)` 右对齐；涉及 `hier.rename_f2` 等 6 键 + `anim.frame.ctx_delete`，代码落点批⑤ / 批⑩。
4. **④ 菜单名与「实体」**：统一「实体」，`menu.gameobject` zh「实体」/ en「Entity」。
5. **⑤「挂 / 已挂」与「附加」**：统一「添加」——订正 B 路原判：术语表无「附加」落地出处，T62 原句只有「添加组件 (Add Component)」。
6. **⑥「Play World」字样**：原型侧全删（语言包无此键），⓪b 阶段 2 执行。
7. **⑦ zh 里「Assets」的称呼**：指资源面板时用「资源面板」，en 保持 Assets panel（T66）。
8. **⑧「检查器」与「检视面板」**：保留「检查器」——订正 B 路原判：不照 Unity 手册译名，与 T67「层级」同口径，登记为有意偏离。
9. **⑨「Ui」/「UI」大小写**：统一「UI」；`UiKit` 等专名与代码标识符不动。

46 条拿不准键全部归位：采纳对照表目标 35 / 方向采纳、措辞调整 4 / 保留现状 5 / 另 2（`anim.frame.zoom_in` 保留快捷键括注、去「网格」；`anim.set.footnote` 改删除，归用户手册动画章）。逐键落点见各对照表依据列（标「2026-11-29 追认」）。

## 原型侧遗留（不进语言包，随 ⓪b 修订或批⑦⑫ 处理）

- 原型 `ondemand.mjs` L.ac.exitTime 与 build-prototypes AC_TERMS 仍作「段末」，与 T03「Has Exit Time 保留英文」不一致；原型 L.ac.brokenHint 仍作长句。
- 原型状态栏把「上次编译 {0}ms」画成「构建 {0}s」，与 D-⑧「构建 = Build（打包）」撞词，建议原型改回「编译」。
- 原型场景笔刷提示「右键擦除 / Shift 直线」是不存在的交互（K7 已定「左键绘制 · 右键平移」）。
- 原型「Play World」胶囊字样与性能面板徽标：已追认原型侧全删，⓪b 阶段 2 执行（裁决点 ⑥）；示例游戏 UI 文本与日志样本不是界面文案。
