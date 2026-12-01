# M13 真人走查清单 —— 项目视口与设计分辨率（批①–③ 合并窗口）

Status: **待用户**（机器面全绿 2026-12-01：批① 运行时 / 批② 编辑器 / 批③ 向导模板；本清单 = 唯一人工窗口）。逐项记「过 / 问题 + 一句描述」即可；全过 = M13 段收官闭环。

> 术语：**设计分辨率** = `project.lemon` 的可选 `viewport { width, height, stretch }`；`stretch` = `keep`（等比居中 + 黑边，默认）| `expand`（高度固定、宽度随窗口）| `fill`（拉伸铺满，非等比）。**无该字段的既有项目 = 旧行为**（窗口 1280×720、视野随窗口比例、编辑器 GameView 默认 16:9）。

## A. 新项目开箱（批③）

1. 编辑器 → 新建项目（blank）→ 建好后看项目根 `project.lemon`：应含
   `"viewport": { "width": 1280, "height": 720, "stretch": "keep" }`；
   GameView 比例下拉默认显示「项目（1280×720）」。
2. 向导分别选 `vs-survivor` 与 `tower-defense` 模板各建一个 → 新项目 `project.lemon`
   同样带上面那行 viewport 块（与模板一致）；GameView 默认「项目（1280×720）」。
3. 打开 `demo/` 下任一既有样例（如 `demo/svr-test`）→ `project.lemon` 无 viewport，
   GameView 比例默认仍是 16:9（老项目零变化）。

## B. 运行时观感（批①；可并入 A 的项目改档）

4. 任选一个项目，手改 `project.lemon` 为：
   `"viewport": { "width": 960, "height": 720, "stretch": "keep" }` →
   `./build/mac/Engine/Entry/lemon-game --project <dir>`：
   窗口默认 960×720；拉成宽窗后左右出现黑边、画面等比居中；UI 与鼠标/点击位置对齐（点菜单验证）。
5. 同项目把 `stretch` 改 `expand` → 高度视野不变、宽度随窗口（无黑边）；改 `fill` →
   画面拉伸铺满（非等比，属预期）；改回 `keep`。
6. `lemon-game --project <dir> --smoke-viewport` 看结论行 `=> OK`（机器面快捷复验，可跳过）。

## C. 编辑器消费（批②）

7. 用 B4 的 960×720 项目开编辑器：GameView 比例下拉首项「项目（960×720）」；
   切 `16:9 / 4:3 / 1:1 / 自由` 看画布 letterbox 与相机视野参考高（半高恒 = 设计高/2 ÷ 缩放）；
   切回「项目」。
8. 同一项目里 SceneView 缩放到 100%（状态栏 `缩放 1x`）：参考视野高度应 = 设计高
   （960×720 项目即 720 世界单位，网格密度随之）；Ui 预览若挂文档，dp 字号比例随设计高。
9. 把 viewport 改成 `960×600` 重开编辑器：GameView「项目（960×600）」、画布比 8:5、
   参考高变为 300；改回 720 再开一次复原。

## D. 结果登记

| 项 | 结果 | 备注 |
|---|---|---|
| A1 blank 默认块 / GameView 默认「项目」 | | |
| A2 两模板携带 / 默认「项目」 | | |
| A3 demo 旧项目保持 16:9 | | |
| B4 keep 黑边 + 指针/UI 对齐 | | |
| B5 expand / fill 语义 | | |
| C7 编辑器 Project 项与比例切换 | | |
| C8 SceneView 100% 基准 / Ui dp | | |
| C9 改设计高（600）全链跟随 | | |

> 机器面证据：批① `viewport-smoke`（黑边/中心/设计右缘三闸）、批② `smoke-viewport-editor`
> （Aspect 默认/画布比/半高/dp/SceneRef 五探针）、批③ `smoke-template viewport(wiz/parse)`
> 双位锁 + `TestProjectWizard` 单测 + `td-template regen` 逐字节；本窗口只看「人眼与手感」。
