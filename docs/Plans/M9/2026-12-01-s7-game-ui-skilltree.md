# M9 段后支持批 S7 —— 游戏 UI 技能树静态原型（demo/rmuitest · Game UI 静态视觉批①）

Status: done ✅ 2026-12-01（资产面；`Engine/` / `Editor/` 零 diff；真人观感走查 = 用户窗口；批② 交互待开工令）——事件流水见 [DevLog](../../DevLog/2026-12-01-m9-s7-game-ui-skilltree.md)。

> 来源：2026-12-01 工作树新增 9 个未跟踪文件（11:41–12:38 生成），文件头注自述「Game UI · 静态视觉批①；零引擎改动；批② 接 C# 技能数据」。按用户指令补批文件与 DevLog 后入库；本批不含引擎 / 编辑器代码改动。
>
> 定位：状态构图与视觉方向的**静态原型**（非最终游戏 UI 实现）——用于先定「技能树一屏长什么样」，再决定批② 的 C# 数据面。遵循 [ADR-014](../../ADR/ADR-014-Game-UI-RmlUi-Integration.md) 默认答案：新 UI 需求优先走资产（RML/RCSS/贴图），不加引擎机制。

## 1. 交付面

| 文件 | 体量 | 内容 |
|---|---|---|
| `demo/rmuitest/Assets/UI/skilltree.rml` | 16,028 B | 1280×720dp 静态原型：顶部货币三枚 / 左侧三分类（技能树·精通·付费锁）/ 9×9 节点树 / 底部详情卡；**39 处 `data-event="skill-pick"`** 交互位；引 `uikit.rcss` + `skilltree.rcss` |
| `demo/rmuitest/Assets/UI/skilltree.rcss` | 7,577 B | L2 组件样式：`--st-*` token 前缀（与 `uikit.rcss` 的 `c-*` 隔离）；状态即 class（`n-red` / `n-dim` / `n-teal` / `n-green` / `n-purple` / `n-blue` / `n-pink` / `n-gold` / `n-white` / `selected`） |
| `demo/rmuitest/Assets/UI/skilltree.png` | 97,393 B | 1024×512 RGBA 单图集 = 8×4 格 × 128px 单色图标；实际绘制 **26 枚**，文档使用 23 格（50 处 `<img rect>` 切片 + `image-color` 着色） |
| `skilltree.{rml,rcss,png}.meta` | — | GUID `7e57300000100010/11/12`；rml GUID = 场景 `sourceAssetGuid`（9103797948311928848） |
| `demo/rmuitest/Scenes/SkilltreePreview.scene` | 633 B | 单实体 `UI_Skilltree` + UIDocument（`showOnStart=1`）→ 进 Play 直接看 |
| `demo/rmuitest/tools/gen-skilltree-icons.py`（+meta） | 12,395 B | 图标图集生成器：4× 超采样 + Lanczos 128px，白字 + alpha；重跑逐字节一致；依赖 Pillow（与 `demo/battle-test` / `demo/combat-test` 的 `gen-project.py` 同做法） |

内容合计 ≈ 131 KiB / 9 文件；`.lemon/` 仍由项目 `.gitignore` 排除。

## 2. 设计要点

- **单图集 + 切片 + 着色**：26 枚图标共用一张 1024×512 贴图，`<img rect>` 取格 + `image-color` 染色（引擎贴图桥原生能力）；换色/状态不增贴图页。
- **设计画布 1280×720dp**：树容器原点 (430,126)，9×9 格 × 66dp = 594×594dp；节点与连线坐标为设计期常量（静态原型，不做运行时布局求解）。
- **分层**：屏幕几何进 rml 内联 `<style>`（L3），组件配色/尺寸进 `skilltree.rcss`（L2），与 `uikit.rcss` 的 token 不撞名。
- **交互预埋**：节点 `data-event="skill-pick"` 已留 39 处；批② 只推 `SetClass` / `SetText`（选中态、可升级态、货币数、详情卡），不新增机制。

## 3. 机器面验证（2026-12-01）

| # | 判据 | 结果 |
|---|---|---|
| 1 | rml 结构 | `xmllint --noout` 通过（well-formed；仅 1 个实体 `&gt;`） |
| 2 | 图集边界 | PNG 1024×512 RGBA；50 处 `rect` 全部在界内（max x=1024 / max y=512）；实际使用 23/32 格 |
| 3 | 生成器可重现 | `python3 tools/gen-skilltree-icons.py /tmp/...` → 26 icons，sha256 与入库 png 逐位同（`0e700eb0…76bad1b`） |
| 4 | 引用完整 | `src="skilltree.png"`、`href="skilltree.rcss"`、`href="uikit.rcss"` 三处目标均存在 |
| 5 | 样式完整 | RCSS 花括号 86/86 配平；rml 使用的 53 个 class 中仅 `d-cost` 无独立规则（纯文本标签，随 `.d-cell` 继承，非断链） |
| 6 | 场景绑定 | `SkilltreePreview.scene` 的 `sourceAssetGuid` 与 `skilltree.rml.meta` GUID 一致 |
| 7 | 代码面 | `Engine/` / `Editor/` 零 diff；无新回归步 / 新单测（纯 demo 资产） |
| 8 | 生成器元数据 | 修 docstring 过期路径（`demo/ui-test` → `demo/rmuitest`）后按 `AssetDatabase::HashFile` 口径（FNV-1a 64，offset basis `1469598103934665603`）同步 `.py.meta` 的 `hash` |

> 未跑：编辑器内真机截帧 / Play 画面走查（= 用户窗口）；本批无可自动裁决的引擎行为，故不入回归链。

## 4. 边界（不做）

- **批② 交互**：`data-event` → C# 技能数据、升级扣费、解锁态、节点提示浮层。
- **响应式 / 窄窗 / 多分辨率**：本批是 1280×720dp 固定构图原型。
- **本地化**：文案为 zh 硬编码（游戏侧后续走 `{{tr:key}}` / `.tab` locale 列）。
- **音效、动画、真实存档 / 成长数值**。
- **引擎 / 编辑器机制**：零改动（ADR-014 资产优先）。

## 5. 走查与后续

- **真人观感（用户窗口）**：编辑器打开 `demo/rmuitest` → `Scenes/SkilltreePreview.scene` → Play；或双击 `skilltree.rml` 走 GameView「Ui 预览」。看四项：节点树连线与 9×9 格对齐 / 详情卡排版 / 左侧菜单三态（当前·可买·锁）/ 26 枚图标字形与染色。
- **批② 待开工令**：接 C# 技能数据（选中 / 升级 / 货币 / 解锁），交互位已预埋。
- 若图形方向确认，可把 `gen-skilltree-icons.py` 挂进素材工具链（当前手工运行）。
