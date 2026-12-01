# 2026-12-01 — M9 段后支持批 S7：游戏 UI 技能树静态原型（demo/rmuitest 入库）

**事件**：`demo/rmuitest` 工作树新增 9 个未跟踪文件（11:41–12:38 生成）：技能树静态原型 `skilltree.rml/.rcss/.png` + 三个 `.meta` + 预览场景 `Scenes/SkilltreePreview.scene` + 图标图集生成器 `tools/gen-skilltree-icons.py`（+meta）。rml 头注自述「Game UI · 静态视觉批①；零引擎改动；批② 接 C# 技能数据」。原会话未留批文件 / DevLog，本条目为按用户指令补记并入库。批文件：[2026-12-01-s7-game-ui-skilltree](../Plans/M9/2026-12-01-s7-game-ui-skilltree.md)。

**交付**：

- **原型屏**（1280×720dp）：顶部货币三枚 / 左侧分类三态（技能树·精通·付费锁）/ 9×9 节点树 / 底部详情卡；39 处 `data-event="skill-pick"` 交互位预埋。
- **图标**：单图集 `skilltree.png` 1024×512 RGBA = 8×4 格 × 128px，实际绘制 26 枚，文档使用 23 格（50 处 `<img rect>` + `image-color` 着色）；生成器 4× 超采样 + Lanczos，重跑逐字节一致。
- **样式**：`--st-*` token 前缀与 `uikit.rcss` 的 `c-*` 隔离；状态即 class（`n-*` + `selected`），批② 只推 SetClass/SetText。
- **场景**：单实体 `UI_Skilltree` + UIDocument（`showOnStart=1`），进 Play 直接看；rml GUID `7e57300000100010` 与场景 `sourceAssetGuid` 一致。

**机器检查**（2026-12-01）：

- `xmllint --noout skilltree.rml` 通过（well-formed）；RCSS 花括号 86/86。
- 50 处 `rect` 全在 1024×512 图集内（max x=1024 / max y=512）；使用 23/32 格。
- 生成器输出 sha256 = 入库 png（`0e700eb0…76bad1b`），可重跑重现。
- 引用三件（`skilltree.png` / `skilltree.rcss` / `uikit.rcss`）均存在；`Engine/` / `Editor/` 零 diff；无新回归步 / 新单测。

**偏差与发现**：

1. **补记入库**：本批资产先出现在工作树、后补文档。教训：demo 原型也是交付物，缺批文件 / DevLog 就没有出处与验收口径。
2. **`.py.meta` 非零 hash / importedAt 属既有惯例**：先例 = `demo/battle-test/tools/*.meta`（2026-11-30 提交）同形；hash 口径与引擎 `AssetDatabase::HashFile` 一致（FNV-1a 64，offset basis `1469598103934665603`，非标准基）。保留原值，仅因修 docstring 过期路径（`demo/ui-test` → `demo/rmuitest`）同步重算 hash。
3. **`d-cost` 无独立 RCSS 规则**：rml 详情卡的纯文本标签，随 `.d-cell` 继承；非断链，若后续单独调字号再补。
4. **`demo/ui-test/.lemon/manifest.json`（已 gitignore）仍残留 skilltree 三条 + tools 一条**：像是先在 ui-test 生成后搬入 rmuitest 的痕迹；不影响 rmuitest，未动。
5. **`.lemon/` 已由 `demo/rmuitest/.gitignore` 排除**，本次提交不含 manifest / 最近场景等本机状态。

**敞口**：真人观感走查（节点树 / 详情卡 / 左侧菜单三态 / 26 枚图标字形）= 用户窗口；批②（`data-event` → C# 技能数据）待开工令。
