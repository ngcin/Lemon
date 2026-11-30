# M15 批⑭ 编辑器字体 / 字号设置 —— 范围拍板

- 日期：2026-11-30
- 起因：用户问「Unity 编辑器能换字体吗 / Godot 怎么配置编辑器字体」，并指出「Lemon 不能设字体和字号的话感觉是个缺点」。核对现状后确认缺口为真，用户拍板列为 **M15 批⑭（后置追加，⑬ 收口后、F 统一人工窗口前）**。
- 结论先行：⑭ 只做 **字体族 + 全局缩放** 两个旋钮（对齐 Godot 的全局口径），不做逐控件字体 / 任意 px；用户级 prefs 持久化；v1 启动生效，运行时热切换留 v2。

## 1. 调研事实（2026-11-30 查证）

| 引擎 | 能力 | 机制 / 限制 |
|---|---|---|
| Unity | 名义有、实际近乎无 | Preferences → General → Editor Font（默认 Inter，历史上仅 Inter / Verdana 等极少数；仅英文界面可用）；`Data/Resources/fontsettings.txt` 非官方，2023.1+ 改用 TextCore 后失效（Issue Tracker 已确认「不支持」）。 |
| Godot 4.6+ | 一等公民 | Editor Settings → Interface → Editor → Fonts：`interface/editor/fonts/main_font` / `main_font_bold` / `code_font` + `main_font_size` / `code_font_size`（4.6 前键在 `interface/editor/*`）；另有 MSDF / 抗锯齿 / Display Scale。编辑器本身 = `Control + Theme` 消费者，字体 / 字号是主题变量，容器布局吸收尺寸变化；**只给全局字号，不给逐控件字号**；部分改动需重启；存用户级 `editor_settings-4.x.tres`。 |
| Lemon 现状 | 无 | `FontStack` 运行时探测 + `ImGuiBackend` 启动建图集；字号 22 / 18 由行高反推写死；`Theme.h` 令牌与 `UiScale` 已集中（批①③），但无偏好持久化层、无用户入口。 |

## 2. 决策

| # | 议题 | 口径 |
|---|---|---|
| ⑭-1 | 可调面 | 字体族（auto / 指定 `.ttf` / `.ttc`）+ 全局缩放（1.0 / 1.25 / 1.5）；不开放任意 px、逐控件字体 |
| ⑭-2 | 不变量 | `FontSize = 行高`（批③）；缩放因子同乘 22 / 18 与全部令牌；控件高、图标绘制尺寸同源派生 |
| ⑭-3 | 持久化 | 用户级 prefs（macOS `~/Library/Application Support/Lemon/…`；Windows `%APPDATA%` 口径），不进 `project.lemon` / `.lemon/` |
| ⑭-4 | 生效方式 | v1 启动生效 + 改动提示重启；v2 运行时重建图集热切换（不在本期验收） |
| ⑭-5 | 回退链 | 指定字体失败 → PingFang SC / SFNS（mac）或微软雅黑（win）→ 系统 CJK 候选表 → `AddFontDefault`；单测覆盖 |
| ⑭-6 | 图标 | 沿用 64px 光栅；1.0–2.0 缩放仍为下采样，不重做光栅管线 |

## 3. 排期与验收

- 排期：**⑬ 收口后、F 统一人工验证窗口前**；不打断 ⑤–⑬ 关键链（用户 2026-11-30 拍板「M15 批⑭（后置）」）。
- 估时：1.5–2 日（prefs + 启动接线路 + 缩放扫尾 + 验证矩阵）。
- 验收：
  - prefs 读写 / 非法值 / 缺字体回退链单测；
  - scale ∈ {1.0, 1.25, 2.0} × 1× / Retina 冒烟；
  - 截帧四要素断言（面板边界 / 文本基线 / 控件高 / 图标格）；
  - 字面色 lint（`imgui-isolation` ctest）继续把门；像素字面量扫尾（扩 `auditSpacing` 或新增像素字面 lint，开批时定）；
  - 冷启动 < 2 s；gate l0 / l1 / l2。
- 非目标：逐控件字号、任意 px、内嵌字体（[ADR-030](../ADR/ADR-030-EditorUI-v3-Design-Baseline.md) K2 维持关闭）、`code_font` 角色（Lemon 编辑器当前无内置代码编辑面；若未来引入再按 Godot 同构加键）。

## 4. 落账

- [M15.md](../Plans/M15/M15.md)：批表增 ⑭ 行；§2 加 D′；§3 关键链 / 砍单；§4 验收映射；§5 债表；§6 关联。
- [ADR-030](../ADR/ADR-030-EditorUI-v3-Design-Baseline.md) §批次清单补 ⑭ 指针（设计基线本身不变）。
- `AGENTS.md` 状态段增 ⑭ 指针。
- 开批时新建 `docs/Plans/M15/YYYY-MM-DD-b14-font-settings.md`（Status 头 + 行级拆解）。

## 5. 风险

- **ImGui 像素写死面**：dock 宽 / 树缩进 / 图标格等残余字面像素在缩放后可能错位 → 像素字面扫尾 + 矩阵截帧；批①③ 已把主令牌集中，风险可控。
- **运行时重建图集（v2）**有 ImGui 后端生命周期坑（字体纹理重建 / 句柄失效）→ 本期只做启动生效，规避。
- **1× 屏小字缩放后可能更糊**（无 hinting，批③ 已知）→ 1× 矩阵纳入目检。
- **设置入口与「面板集不增不减」**：若做 UI 入口，用模态 / 现有面板内的「外观」区承载，不新增停靠面板；纯 prefs v1 则先文档化手工编辑路径。
