# M10 真人走查清单 —— Ui 预览 / UiKit 零手写 / 对话框打字回环 / 本地化切换 / demo 卡片流 / Dump 观察口

Status: 待执行（用户窗口，不阻塞收官——机器面六批 ⓪②③①④⑤ 全 ✅ 2026-11-23）。走查通过 = M10 出口验收过 → 08 §0 M10 行补「真人 ✅」→ 段收官闭环。

> 覆盖：非 Play Ui 预览观感（改 .rml 即见效）、向导勾选 UiKit 零手写全闭环、UiKit
> 对话框提交制真打字回环（批③ D-7 机器面外项）、游戏文本 zh/en 切换观感、
> demo/svr-test 卡片流迁移后手感（批⑤）、UI.Dump 观察口。
> 载体：**向导新建项目**（blank + UiKit 勾选 / vs-survivor 模板各一，不改仓库
> `Templates/`）+ 仓库内 `demo/svr-test`（只读跑局，不提交）。
> 依据：[M10.md](./M10.md) · 批① [批文件](./2026-11-23-b1-ui-preview.md) · 批③
> [批文件](./2026-11-23-b3-uikit.md) · 批④ [批文件](./2026-11-23-b4-localization.md) ·
> 批⑤ [批文件](./2026-11-23-b5-closeout.md)。
> 记录回写：`docs/DevLog/YYYY-MM-DD-acceptance-m10.md`。

## 0. 准备

- [ ] **0.1 机器面自检**（确认不是环境问题再动手）：

      cmake --build --preset mac
      ./build/mac/Editor/lemon-editor --smoke-uikit --frames 600 --no-reopen

  期望 `smoke-uikit: 28 assertions => OK`。

- [ ] **0.2 新建两个走查项目**：菜单 **文件 → 新建项目...** ——
  ① 模板 **blank** + **勾选「安装 UiKit 组件库」**（记为项目 P-kit）；
  ② 模板 **vs-survivor**（记为项目 P-vs）。
- [ ] **0.3 记录口径**：每项 `通过 / 不通过 / 观察`；不通过写「操作 → 期望 → 实际 →
  截图」。走查中不改仓库代码；走查项目内允许按 §C/§D 建夹具脚本（见各段）。

## A. 非 Play Ui 预览（批①，用 P-vs）

| # | 操作 | 期望 | 记录 |
|---|---|---|---|
| A1 | AssetBrowser 双击 `Assets/UI/main.rml`（非 Play 态） | 文档装载"备好"；GameView 无变化（预览开关未开） | |
| A2 | GameView 工具栏勾选 **Ui 预览**（Aspect 旁） | 非 Play 即见主菜单渲染（Edit-origin 文档） | |
| A3 | 编辑器外改 `main.rml`（改标题文本/颜色）保存，回编辑器 | **改盘即见效**（热重载双档：rml 全量重挂） | |
| A4 | 鼠标悬停菜单按钮 | 悬停高亮反馈（指针通路非 Play 生效） | |
| A5 | 勾选预览态直接进 Play → Stop | Play 中画面恒游戏帧（预览开关让位）；Stop 后预览态恢复、文档保持 | |
| A6 | 双击 `Assets/UI/hud.rml` 再看 A2 同款 | HUD 文档预览可见（`pointer-events: none` 纯展示面——点它不拦下层） | |

## B. UiKit 零手写闭环（批③，用 P-kit）

| # | 操作 | 期望 | 记录 |
|---|---|---|---|
| B1 | 检查项目树 | `Assets/UI/` 五件 kit 文档 + uikit.rcss；`Assets/Scripts/UiKit*.cs` 五件；GameMain 含五条 Register；Main.scene 有 UiKit 种子实体（挂 Menu/Pause/Hud） | |
| B2 | **零手写**直接进 Play | 主菜单现显（uikit-main）；HUD 未现 | |
| B3 | 点击 **start** | 菜单隐、HUD 现显、绑定默认值落 DOM（"HP 100/100"、"LV 0 0/60"） | |
| B4 | Esc（或手柄对应键） | 暂停面板叠现（HUD 保留——scrim 叠加语义）、游戏冻结 | |
| B5 | 点击 **resume** | 暂停收、恢复 | |
| B6 | Esc 再开 → 点击 **回菜单** | HUD 收、菜单再现（流程闭环） | |
| B7 | 期间留意外观 | kit token 换皮统一（面板/按钮/进度条同一主题；改 `uikit.rcss` 色板一处全件变色——可顺手试） | |

## C. UiKit 对话框真打字回环（批③ D-7，用 P-kit + 夹具脚本）

> 机器面已覆盖事件链（smoke-uikit 元素在册 + Change/Submit 通路）；本段验**真 IME
> 键盘手感**。夹具 = 走查项目内新建脚本（不算改仓库代码）：

```csharp
using Lemon;
public class DialogProbe : UiKitDialog {
    protected override void Start() {
        base.Start();
        ShowInput("走查对话框", "点击输入框输入文本，Send 提交");  // 文档 uikit-dialog
    }
    protected override void OnSubmit(string payload) {
        UI.SetText("uikit-dialog", "dlg-body", "收到: " + payload);  // 屏面回显，免找日志
        UI.Apply();
    }
}
```

挂载：Inspector 给 Main.scene 种子实体（或任意实体）加第 4 槽 ScriptBox = `DialogProbe`，
GameMain 加 `Register<DialogProbe>()`（夹具随项目走，不入库）。

| # | 操作 | 期望 | 记录 |
|---|---|---|---|
| C1 | 进 Play | 对话框立现（title/body/input/Send 按钮） | |
| C2 | 点击输入框 → **真键盘**打字（含中文 IME） | 文本入框（提交制文本输入档；预览态不注入键盘——Play 专属） | |
| C3 | 点 Send / 回车 | body 回显"收到: …"（OnSubmit payload 完整、无乱码截断） | |
| C4 | 观察选中文档 | 输入框选区/光标形态正常（M6b 提交制档先例语义） | |

## D. 本地化 zh/en 切换（批④，用 P-kit + 夹具脚本）

> 机器面 = smoke-uiloc 31 断言；本段验观感。夹具（自动每 2 秒翻转 locale）：

```csharp
using Lemon;
public class LocaleProbe : LemonBehaviour {
    int _t; bool _en;
    protected override void Update() {
        if (++_t < 120) return;
        _t = 0; _en = !_en;
        UI.SetLocale(_en ? "en" : "zh");
        UI.Apply();
    }
}
```

挂载同 §C（加槽 + Register）。另手工在 `Assets/tables/locale.tab` 的 `text_en` 列改一行
（如 menu.title）验证"改表即生效"（重进 Play 重灌）。

| # | 操作 | 期望 | 记录 |
|---|---|---|---|
| D1 | 进 Play，等翻转 | kit 文档静态文本 zh↔en 整体切换（标题/按钮/hint；HUD 动态值面不参与——设计边界） | |
| D2 | 暂停/菜单在切换瞬间 | 模态/层序不乱（重灌后 shown 集保持） | |
| D3 | 把某文本节点改成 `{{tr:nope.key}}` 进 Play | 原文回退保留 + Console warn 恰一次（缺 key 语义） | |
| D4 | 改 en 列文案重进 Play | 新文案生效（表为真源） | |

## E. demo/svr-test 卡片流迁移后手感（批⑤）

> 载体 = 仓库 `demo/svr-test`（用户工作项目——跑局只读，走查发现的问题进记录不现场改）。

| # | 操作 | 期望 | 记录 |
|---|---|---|---|
| E1 | 进游戏攒满升级 → 触发三选一 | 卡片为**真文档**（cards.rml）弹层；点卡升级、游戏冻结期间轮换正常 | |
| E2 | 一局内连续多级升级 | 连选轮换无卡死/无重复弹层（冻结/连选语义与迁移前一致） | |
| E3 | 死亡 → 复活对话 | 单条对话文档化呈现，点击复活流程通 | |
| E4 | 全局观感 | 卡片弹层与模板 UI 风格一致性（文档线正道——RtUi ImGui 卡片已退役） | |

## F. Dump / 诊断观察口（批⑤，随手项）

| # | 操作 | 期望 | 记录 |
|---|---|---|---|
| F1 | 终端跑 `./build/mac/Editor/lemon-editor --project <P-kit> --ui-dump uikit-main --frames 200` | Console 输出 uikit-main 元素树文本（深度缩进 + tag/#id/class + 文本行） | |
| F2 | 同命令加挂 HudModel 的文档 | 绑定诊断汇总行（targets/bindOps/bindMisses/trMisses 等计数） | |

## 收尾

- [ ] 走查记录回写 `docs/DevLog/YYYY-MM-DD-acceptance-m10.md`（一条目一文件）。
- [ ] 全过 → 08 §0 M10 行补「真人 ✅」→ M10 段收官闭环（真人面）。
- [ ] 不过项 → 支持批修复（防线铁律：缺陷修复须附防回归机器检查）。
