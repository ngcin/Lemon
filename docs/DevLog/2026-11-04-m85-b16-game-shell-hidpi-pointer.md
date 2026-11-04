# 2026-11-04 M8.5 批⑯：lemon-game 鼠标指针 HiDPI 换算修复（G-20 微批）

**来源**：游戏侧 G2 收口后首次真人运行实报（用户：鼠标事件无法激活）→
缺口登记 G-20（游戏 docs/03 + DevLog 2026-11-04-g2-mouse-hidpi-gap）→
用户拍板批准微批。

## 归因（全静态证据，见游戏侧 DevLog）

GameEntry.cpp 指针换算 `sx = SwapchainWidth / GetPixelSize()`（分母 = 背衬
像素）；SDL3 鼠标坐标 = 窗口点 → 缩放屏（默认 `SDL_WINDOW_HIGH_PIXEL_
DENSITY`）差 backingScale 倍（本机窗口态 1280×720 点 / 2560×1440 像素：
1.0 vs 2.0）→ 指针注入坐标恒为真实位置一半。smoke 点击直灌坐标故机器回归
从未暴露；1x 屏与编辑器链路不触发。

## 改动（~4 行，不触内核）

- `Platform/Window.h/.cpp`：+`GetPointSize`（`SDL_GetWindowSize` 唯一读口；
  GetPixelSize 像素语义不动）。
- `Entry/GameEntry.cpp`：指针换算分母改点尺寸（IME 锚点块复用同一 sx/sy
  同病同修；游戏 UI 无文本控件，行为面零变化）。

## 回归（受影响面口径，AGENTS「分级门禁」）

- 构建：mac preset 增编零警告（仅既有 duplicate-lib 链接注）。
- game-smoke（模板夹具 900 帧）`=> OK`（hud=1 cards=1 contractErr=0）。
- scene-smoke / light-smoke / fx-smoke 三步 `=> OK`。
- 编辑器 hidpi smoke `=> PASS`（density=2.00 pixel=logic×density）。
- 首轮循环 game-smoke 曾缺 RESULT 行——同构建单跑复现 OK，判冷启/GPU 争用
  环境噪声（回归链守卫注 22 行同款口径）。
- 金回放/单测/script-tests/vtable：不触（无 ECS/脚本/导出面改动）。

## 敞口

- 真人终验待用户：4K 缩放屏实机点击全 UI 链（2x 口径活体）。
- `LEMON_NO_HIGHDPI=1` 保留为临时退路（1x 渲染天然成立），已录游戏侧 AGENTS。
