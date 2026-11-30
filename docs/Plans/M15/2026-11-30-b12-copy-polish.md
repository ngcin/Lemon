# M15 批⑫ —— 文案收口（剩余键落地 / 拼接截断 / en 冒烟扩面 / 注释旧措辞）

Status: **✅ 机器面 2026-11-30**——依据 [M15.md](./M15.md) ⑫ · [ADR-030](../../ADR/ADR-030-EditorUI-v3-Design-Baseline.md) K4 / D-⑧ / D-⑫ · [text-parity.md](../../EditorUI/text-parity.md)（总口径与裁决）· [text-parity-chrome.md](../../EditorUI/text-parity-chrome.md) / [text-parity-ui.md](../../EditorUI/text-parity-ui.md) / [text-parity-assets.md](../../EditorUI/text-parity-assets.md)。执行 = 主会话（文案脚本 + 重基线）+ `deepseek-implementer`（代码三项），worktree `m15-b12`（HEAD `89ccf40`）。收口记录 = [DevLog](../../DevLog/2026-11-30-m15-b12-copy-polish.md)。

## 1. 目标与范围

- **剩余文案落地**：对照表在 ⑥–⑪ 后仍剩 chrome 12 改 + 删 `about.line3`、assets 1 改、panels 4 改（tilemap 提示）、死键 `common.confirm`。
- **拼接截断**：`package.done_fail`（值以「（rc=」结尾的片段）在构建面板状态条上的渲染。
- **en 冒烟扩面**（D-⑫）：从动画面板扩到层级 / 检查器 / 控制台 / 构建面板 + **钩子矩形不超窗断言**（P13 / layout-en-narrow §1 规则 5）。
- **注释层旧措辞**：门禁 / 沙盒 / 打点 / 悬空等内部黑话（仅注释，不改运行期文案）。
- **不做**：新增回归步（`tools/` 护栏，移交 ⑬）；`PackageRunner` 运行期日志文案（冻结）；About 逐像素目检（无冒烟入口，并入统一窗口）。

## 2. 设计决定（已落地）

- **D1 `about.line3`**：语言包键删除 → `EditorAppChrome.cpp` 的 `TextUnformatted(loc::tr("about.line3"))` 整行删除（独立行，无 `SameLine` 需清）；消费点归零后 `check_alignment` 恢复。
- **D2 `package.done_fail`**：`tr(...) + std::to_string(rc) + （zh 全角「）」/ en 半角「)」）`，不留空格；语言包保持拼接片段（对照表观察项「拼接片段，不动」）。
- **D3 钩子不超窗**：`FirstHookOverflow()` 遍历 `testhooks::Rects()`，对主视口 `Pos/Size` 断言 ±1px；仅 `testhooks::Enabled()` 时执行；并入 smoke-ui f160 裁决串（`hooks=%d`，越界时附 `hookOverflow=<key>`）。**红自证**：容差改 −200px → `hooks=0 hookOverflow=layout.combo => FAIL`。
- **D4 en 扩面**：`--smoke-lang` 已全局支持；两条 en 冒烟直接跑通（注入全走钩子矩形，无语言相关坐标）；本批不新增回归步。
- **D5 注释**：按现行术语映射（门禁→检查 / 沙盒→Play 只读域 / 打点→事件·探针 / 悬空→缺失·失效·残留）；`LEMON_ERROR` 运行期串保留原词。

## 3. 验收判据（已过）

- `check_alignment` **714/714** rc=0；`ctest` 4/4。
- `text-parity.check.mjs` **rc=0**：**987 键全部恰归一类（保留 987 / 改 0 / 删 0）**；`KEY_KEYS` 重点键清单清空（16 个重点键全部落地）。
- gate **l0 9/9**；gate **l1 41/41**（`--add smoke-ui,smoke-assets,anim-chain-smoke,anim-chain-smoke-en,package-panel`）。
- en 截帧：`/tmp/m15-b12/{ui-en,pkg-en}.png`，`hooks=1`，无越窗。
- `Engine/` 零 diff；ImGui ID 冲突 0。

## 4. 移交 ⑬ / 残差

1. **en 回归步**：⑬ 把 `--smoke-ui --smoke-lang en` 与 `--smoke-package --smoke-lang en` 加成回归步（48 → 50），同步 AGENTS 基线与会话计数。**✅ ⑬ 已落 2026-11-30**（[批⑬](./2026-11-30-b13-closeout.md)：`smoke-ui en` / `package-panel en`，full 50 步）。
2. 不超窗断言目前只在 smoke-ui（其他模式裁决函数分散、未接入）。
3. `done_fail` 闭括号无绿跑覆盖（dry-run 恒 rc=0）；构建面板日志区仍含引擎侧中文运行期日志。
4. About 第三行删除以消费点归零作证，视觉并入统一窗口。
