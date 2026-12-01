# M15 统一人工走查清单 —— 编辑器 UI 重构（EditorUI v3）

Status: **待执行（用户窗口，阶段 F 的 M15 分册）**——机器面 ⓪–⑬ ✅ 2026-11-30（[批⑬ 收口](./2026-11-30-b13-closeout.md)）；本清单汇总 ⓪–⑫ 的全部视觉残差，**⑭ 字体 / 字号设置收口后补全 §F 再执行；⑮ 菜单批已补 §G（2026-12-01）**。记录回写：`docs/DevLog/YYYY-MM-DD-acceptance-m15.md`；M15.md / [user-windows.md](../../Agents/user-windows.md) 状态随记录更新。

记录口径：每项 `通过 / 不通过 / 观察`；不通过写「操作 → 期望 → 实际 → 截图」。

## 0. 准备

- [ ] **0.1 机器面自检**（全部期望 `=> OK` / `=> PASS`）：

      cmake --build --preset mac
      ./build/mac/Editor/lemon-editor --project "$(mktemp -d)" --smoke-ui --frames 168 --no-reopen
      ./build/mac/Editor/lemon-editor --project "$(mktemp -d)" --smoke-ui --smoke-lang en --frames 168 --no-reopen
      ./build/mac/Editor/lemon-editor --project demo/svr-test --smoke-package --frames 420 --no-reopen
      ./build/mac/Editor/lemon-editor --project demo/svr-test --smoke-package --smoke-lang en --frames 420 --no-reopen
      ./tools/build-manual.sh

- [ ] **0.2 截帧留底**（末帧 PNG；`--screenshot` 与冒烟同跑）：

      mkdir -p /tmp/m15-accept
      LEMON_NO_ACTIVATE=1 LEMON_NO_HIGHDPI=1 ./build/mac/Editor/lemon-editor \
        --project "$(mktemp -d)" --smoke-ui --frames 168 --no-reopen --screenshot /tmp/m15-accept/ui-zh.png
      LEMON_NO_ACTIVATE=1 LEMON_NO_HIGHDPI=1 ./build/mac/Editor/lemon-editor \
        --project "$(mktemp -d)" --smoke-ui --smoke-lang en --frames 168 --no-reopen --screenshot /tmp/m15-accept/ui-en.png

- [ ] **0.3 窗口口径**：默认 1600×900；设计基准 1440×900（缩窗对照）；窄窗 1100×700 与 900×600；有 Retina 则加 2×。窄窗规则 = [layout-en-narrow.md](../../EditorUI/layout-en-narrow.md) §2–§3。
- [ ] **0.4 原型**：打开 [docs/EditorUI/](../../EditorUI/) 8 张 SVG（`node tools/build-prototypes.mjs` 可重生成），与截帧并排。

## A. 全局框架（批⓪⑤⑫）

| # | 操作 | 期望 | 记录 |
|---|---|---|---|
| A0 | 逐张目检 ⓪b 修订后的 8 张原型截帧 | 原型自身无漏画/错位/对比度不足；与 2026-11-28 评审 P0 修复一致（[⓪b 收口](../../DevLog/2026-11-29-m15-b0-closeout.md)） | |
| A1 | 看菜单栏并逐项展开 | 文件 / 编辑 / 资源 / 实体 / 窗口 / 帮助 六组（语言在「窗口 → 语言」子菜单）；行内图标；快捷键提示；对勾粗细可接受（批④ 观察项归批⑤） | |
| A2 | 看工具栏三段 | 左 = 撤销 / 重做 / 保存（不可用时灰）；中 = 播放 / 停止 78×28 带文字 + 暂停 / 单步；右 = 布局下拉 150×26；间距与原型吻合 | |
| A3 | 进 Play 再退出 | 行内蓝色横幅「Play 模式：改动随 Stop 丢弃」不被右段裁切、不换行；状态栏右侧「Play 中」胶囊；Stop 后消失 | |
| A4 | 看页签栏 | 30px 高；Scene / Game / Console / Assets 组内页签；拖动重组正常 | |
| A5 | 看状态栏三段 | 左 = 场景名 + 脏点 · 项目名；中 = 选中 / 实体 / 精灵；右 = FPS · 分辨率 · 缩放 · 编译 · Play 胶囊；窄窗先隐藏中段 | |
| A6 | 「窗口 → 语言」切 zh ↔ en | 即时生效、无需重启；无截断/越窗；切回 zh 无残留英文 | |
| A7 | 布局下拉：保存 / 切换 / 更新 / 删除 / 默认 | 各动作生效；重启后命名布局仍在；默认布局恢复左层级 / 右检查器 / 中 Scene·Game / 底 Console·Assets | |
| A8 | 帮助 → 关于 | 版本信息两行；**第三行已删除**（批⑫）；en 态同 | |

## B. 面板逐项（批①③④⑥–⑪）

| # | 面板 / 操作 | 期望 | 记录 |
|---|---|---|---|
| B1 | Hierarchy：看行距 / 缩进 / 图标 / 选中态 | 行高 24、每级缩进 14；类型图标清晰；选中圆角底 + 主选中 2px 左条；chevron 自绘不压字 | |
| B2 | Hierarchy：搜索实体名 | 命中着色、祖先变暗、计数行；清空恢复；万级场景滚动不卡 | |
| B3 | Hierarchy：右键菜单 / 空态 / 底部提示 | 菜单项带图标；空场景空态文案；底部快捷键提示 | |
| B4 | Hierarchy：瓦片地图组图层行 | 眼睛 / 锁 / 活动层徽标；拖层跨分隔线；与 M12 走查项合并看 | |
| B5 | Inspector：组件头 / 标签 / flags | 组件头 28 高（chevron + 图标 + 类型名）；字段标签 13px `kTextDim`；精灵渲染器 flags 四个具名复选框（启用 / 翻转 X / 翻转 Y / 按 Y 排序） | |
| B6 | Inspector：Add Component / Prefab 带 / 空态 | 添加组件栏带图标 + 搜索弹层 + 脚注；Prefab 带条状 + 三动作右对齐；空态三行 | |
| B7 | SceneView：工具胶囊 / 迷你轴向 / 状态胶囊 | 胶囊在右上；迷你轴向 X 右红 / Y 下绿；场景状态胶囊 13px；空心 gizmo 中心 2px 描边 | |
| B8 | SceneView：瓦片笔刷提示条 | 进入笔刷态出现提示；切走消失；不遮工具胶囊 | |
| B9 | GameView：单行工具条 / chip / 角标 | 比例 / 显示比例 / 分辨率 / 右对齐提示 / Ui 预览胶囊单行；画布 Play 提示、右上 chip、右下角标；窄窗读数截断不越窗 | |
| B10 | Console：chip / 搜索 / 分隔 / 空态 | 级别 chip ×4 带计数；搜索仅过滤 + 命中计数 + Enter 跳转 + Esc 清除；折叠 / 自动滚动 / 清空三图标钮；Play 分隔行；空态；折叠 ×N 徽标 | |
| B11 | Profiler：KPI / 曲线 / 系统表 | KPI 四格 + 250×92 曲线；系统表「最近」内联条；底部 GC / 热重载 / 重置峰值 / GPU 时间戳 | |
| B12 | Animation：右区 / 胶片带 / 左列 | 蓝色只读横幅；帧操作行 + 保存脏态；传输图标 + 信息 13px；事件 chips；帧列表头；胶片带帧格（底色 + 边框 + 13px 帧号 + 虚线追加格）；左列集标题 / 图标框 / N 段计数 / 段行 44 高 + 左条 + 脏点 | |
| B13 | AnimController：画布 / 节点 / 边 | 点阵 + 缩放牌；节点六态（选中 / 不可达 / Entry / 终态 / Play 当前态）；Any 虚线 + branch 图标；边标签底框 + ghost 虚线；顶栏窄窗折行 | |
| B14 | AnimController：检查器 + 构建面板 | 检查器 state / transition / Grid 图标与 n/8 计数；构建面板状态条五态 + 取消 / 产物形态 / 开始整行 / 前置检查 chips / 日志区底色与 result 左条 | |
| B15 | TilePalette | 3×2 工具行、图层条、活动层 tileset、3 列瓦片格；solid 角标与组号（批① 残差） | |
| B16 | AssetBrowser / FilePicker | M11 v2 基线不回退；图标与全局 64px 管线一致；对话框五区与 en 宽度 | |
| B17 | 无项目卡 / 模态 / 提示 | 中央卡两按钮；en 提示句不裁切（批③ §4 已登记缺陷——若仍在，记「观察」并回写） | |

## C. 语言 × 窗口矩阵

| # | 组合 | 期望 | 记录 |
|---|---|---|---|
| C1 | zh · 1600×900 | 全面板无越窗、无重叠、无中文截断 | |
| C2 | en · 1600×900 | 同 C1；en 文案无溢出（钩子矩形不超窗） | |
| C3 | zh · 1440×900（设计基准） | 与原型栅格口径一致；面板最小宽不触发横向滚动 | |
| C4 | en · 1440×900 | 同 C3；长英文串按登记最小宽截断/滚动 | |
| C5 | zh / en · 1100×700 | 层级 / 检查器 / 资源等窄面板出横向滚动条；状态栏中段先隐藏；工具栏 Play 组贴左段后 | |
| C6 | zh / en · 900×600 | 最小宽面板不静默裁切；AnimController 画布与检查器上下堆叠；Game 视口胶囊读数消失 | |
| C7 | Retina 2×（有则跑） | 字形清晰、图标不糊、行高与控件高按密度缩放 | |

## D. 已知残差专项

| # | 项 | 期望 / 裁决 | 记录 |
|---|---|---|---|
| D1 | 滚动条滑块亮度（批① r4 / R3） | 当前 `kBgMid` 压 `kBgDeep` ≈1.16:1；原型 `scrollThumb` = textDim 45% + 3% 白轨道 ≈2.3:1——目检定夺：可接受 or 调亮 | |
| D2 | 菜单对勾粗细（批④ 观察项） | 批⑤ 已按原型收；目检可接受 | |
| D3 | 瓦片 solid 角标 / 组号 / 成功绿（批① 残差） | 角标与组号可读；成功绿与 `kTextOk` 一致 | |
| D4 | 层级行图标尺寸 / 间距（用户已调校） | 0.85×行高（≈19px）+ 5 空格前缀——复验「先这样吧」的接受态 | |
| D5 | 13px 次级文字可读性（批③ #9EA0A4） | 1× / Retina 下均可读；对比度 ≥ 4.5:1 | |
| D6 | Play 横幅行内零重排（P8） | 进 Play 不引起工具栏/状态栏重排；横幅不被 Layout 下拉挤出 | |
| D7 | 无项目卡 en 提示句裁切（批③ §4 登记） | 若仍裁切 = 已知缺陷（非字体回归），登记修复批次 | |
| D8 | `package.done_fail` 闭括号（批⑫ 代码审读） | dry-run 只走 `done_ok`；真人若见失败态，确认 zh「）」/ en「)」闭合无空格 | |
| D9 | 55 枚图标字形 + 12 枚补画（批④） | 逐枚可辨；图层眼睛/锁与菜单图标一致 | |
| D10 | 文案对照 987 键（批⑫ 归零） | zh 无英文残留 / en 无中文残留；占位符 {0} 正常替换 | |
| D11 | 冷启动 / Play 进出 | 冷启动 < 2 s（批③ 实测 785 ms 口径）；Play 进出不回退、快照校验通过 | |

## E. 记录与收口

- [ ] 逐项记录结论；失败项截图存 `/tmp/m15-accept/` 并在记录中引用。
- [ ] 新建 `docs/DevLog/YYYY-MM-DD-acceptance-m15.md`；零缺陷 = 零缺陷实报。
- [ ] 回写 [M15.md](./M15.md) 状态行、[user-windows.md](../../Agents/user-windows.md) M15 段、[08 路线图](../../EngineDesign/08-Development-Roadmap.md) M15 行。
- [ ] 全过后 M15 段人工面闭环；统一窗口继续并入 M13 / M14 编辑器面清单。

## F. ⑭ 字体 / 字号设置（入口 = 文件 → 首选项…，2026-12-01 机器面收口）

| # | 操作 | 期望 | 记录 |
|---|---|---|---|
| F1 | 文件 → 首选项… → 字体 = 自动（默认） | 启动加载 PingFang SC + SFNS（mac）/ 微软雅黑（win）；字形与批③ 一致 | |
| F2 | 浏览… → 指定 `.ttf` / `.ttc` → 保存 → 重启 | 所选字体为中文主源（自带拉丁，不再 merge SFNS）；字面 / 行高按 `FontSize = 行高` 不变量重算；对话框内显示文件名 + 族名 / 样式 | |
| F3 | 指定不存在 / 损坏字体（或选中后文件被删） | 启动 WARN + 回退链 PingFang SC → 系统 CJK → `AddFontDefault`；不崩溃；对话框内红字提示、仍可保存（启动回退） | |
| F4 | 全局缩放 100% / 125% / 150% / 200% | 字号 / 令牌 / 控件高 / 图标同乘；无重叠、无越窗；`FontSize = 行高` 不变量保持 | |
| F5 | 保存后重启 | 用户级 prefs 持久化于 `appearance` 段（`fontPath` / `uiScale`；mac/Linux `~/.lemon/editor-settings.json`，Win `%APPDATA%\Lemon\editor-settings.json`）；不进项目目录；取消不落盘 | |
| F6 | 各缩放档冷启动 | < 2 s（默认栈 ~0.8 s；自定义字体多一次文件解析）；1× 屏小字不糊（目检） | |
| F7 | 各缩放档 × 1× / Retina 截帧四要素 | 面板边界 / 文本基线 / 控件高 / 图标格对齐；1600×900 下 150–200% 面板内容变窄属预期（可拉宽停靠） | |

> 机器面已覆盖：prefs 读写 / 非法值 / 字体缺失与坏字节负例（engine-tests）；`--smoke-prefs` 模态可见 + 缩放生效；`--smoke-hidpi` 四档 × 1×/Retina 八跑 PASS。目检重点 = F2 / F4 / F7 的观感。

## G. ⑮ 菜单批（命令表 / 七顶层，2026-12-01 机器面收口）

| # | 操作 | 期望 | 记录 |
|---|---|---|---|
| G1 | 七顶层逐一点开（文件/编辑/资源/实体/项目/窗口/帮助） | 条目与 [ADR-031](../ADR/ADR-031-Editor-Menu-Architecture-And-Command-Table.md) D2 一致；行内图标对齐；mac 显示 ⌘ / win 显示 Ctrl（如 ⌘O / ⌘S / ⌘P、Del/⌫） | |
| G2 | 「项目」菜单 | 重新编译脚本（热重载）/ 构建… / ─ / 项目设置…（置灰待专批）；构建… 只开 Package 面板 | |
| G3 | 「编辑」菜单播放组 | Play 带勾选态随进/退 Play 翻转；暂停/单步仅 Play 中可用（⌘P 切换语义不变） | |
| G4 | 「窗口」菜单 | 核心 6（层级/场景/游戏/检查器/资源/控制台）‖ 工具 6（动画/动画状态机/瓦片面板/音频混音器/性能分析器/构建），组头灰字 + 组间分隔线；无 Dear ImGui Demo、无语言子菜单 | |
| G5 | 「资源」菜单底部 | 两行状态灰字消失（项目路径删除；「问题 K」K>0 时出现在状态栏右段警示色） | |
| G6 | 文件 → 首选项… 语言单选 | zh/en 即时切换全 UI 生效；选择即持久化（`language` 段） | |
| G7 | 层级「+ 创建」/ 空区右键 /「实体」菜单 | 三处创建项文案图标一致；创建 UI Document… 三处均可走通（面板关着也能开模态） | |

> 机器面已覆盖：结构快照 zh/en 逐项比对、命令表不变量（ID 唯一 / chord 不冲突 / 创建三处同源）、`check_alignment` 695 键、smoke 注入链（Ctrl+S/O/D/Z/Y/P + Delete）全绿。目检重点 = G1 菜单观感 / G4 分组 / G6 语言切换。

## H. ⑯ 添加组件分组折叠（入口 = 检查器底部「添加组件」，2026-12-01 机器面收口）

| # | 操作 | 期望 | 记录 |
|---|---|---|---|
| H1 | 选中任一实体 → 点「添加组件」 | 弹层只有 8 个分类行（核心 2 / 渲染 5 / 动画 3 / AI 与移动 8 / 战斗 7 / 成长与物品 6 / 关卡与流程 2 / UI 与音频 2，计数随已挂载递减、全挂的组不显示）；默认全部收起；「其他」不出现 | |
| H2 | 点某一组头（整行任意处） | 就地展开、弹层不关；组头三角翻转；再点收起 | |
| H3 | 展开一组 → 点组内任一组件 | 挂载成功、弹层关闭、新组件在检查器中自动展开（既有语义不变）；可撤销（Ctrl+Z） | |
| H4 | 展开若干组 → Esc 关闭 → 再点「添加组件」 | 回到全部收起态（不记忆展开） | |
| H5 | 搜索框输入 `light` / `追` / `a` | 跨分类平铺匹配项（登记序），不显示组头；清空搜索词回到分组态 | |
| H6 | 组头悬停 | 整行悬停底色与 MenuItem 同源；右端计数 13px 次级灰、右对齐 | |
| H7 | 切 en | Core / Rendering / Animation / AI & Movement / Combat / Progression / Level & Flow / UI & Audio；展开态与 ID 不随语言漂移 | |
| H8 | 四档缩放 × 1× / Retina | 组头行高与子项行高一致；计数不与长组名（成长与物品 / Level & Flow）重叠 | |
| H9 | 对照原型 `prototype-inspector.svg` ⑤ 列 | 分组形态 / 三角 / 计数位置一致（子项图标为批⑨ 残差，不计） | |

> 机器面已覆盖：38 项分类归属逐项核对、默认 `Other`、具名分类非空、`Other` 恒空、登记序不动（engine-tests `TestComponentCategories`）；zh/en 键集对齐；原型 `--audit --strict`。弹层交互无回归步驱动——目检重点 = H1 收起态长度 / H2 组头不关弹层 / H5 搜索平铺。
