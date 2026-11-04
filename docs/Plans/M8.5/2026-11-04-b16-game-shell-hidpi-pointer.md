# M8.5 批⑯：lemon-game 鼠标指针 HiDPI 坐标换算修复（游戏侧 G-20 报告微批）

Status: 机器面收口 ✅（2026-11-04；真人终验待用户——4K 缩放屏点击复测）
**回归实录**：game-smoke `=> OK`（hud=1 cards=1 contractErr=0）/ scene-smoke
`=> OK`（hops=4 七面全绿）/ light-smoke `=> OK`（tier 三档 + fps≥60）/
fx-smoke `=> OK`（offIdentical=1）/ 编辑器 hidpi smoke `=> PASS`
（density=2.00 pixel=logic×density, font=16pt——Window.cpp 改动双消费者不扰）。

## 缺陷（游戏侧实报 + 静态归因）

lemon-game 全部 UI 鼠标交互在 HiDPI 缩放屏上落空（悬停/单击均无响应；键盘链
正常）。根因 = GameEntry.cpp UI 输入喂入段指针换算

```cpp
// 原（错误）：分母 = 背衬像素（SDL_GetWindowSizeInPixels）
window->GetPixelSize(pw, ph);
const float sx = pw > 0 ? (float)device->SwapchainWidth() / (float)pw : 1.0f;
```

SDL3 鼠标事件 `e.motion.x/y` 是**窗口点坐标**；窗口默认带
`SDL_WINDOW_HIGH_PIXEL_DENSITY`（Window.cpp L40，`LEMON_NO_HIGHDPI` 可关）
→ 缩放屏上 像素 = 点 × backingScale，分母应取**点尺寸**。实测本机 4K 面板
"looks like 1080p"（scale=2）：系数 0.667 vs 正确 1.333（窗口态 1280×720
点 / 2560×1440 像素：1.0 vs 2.0）——指针注入坐标恒为真实位置一半。
代码注释自述"指针 = 窗口点 → swapchain 像素换算"，意图对、分母用错。
1x 屏不触发（点=像素）；smoke 冒烟点击走 TryGetElementBox 直灌 RmlUi 坐标
绕过换算——机器回归未暴露的结构性原因；编辑器链路不经过 GameEntry 不受影响。

## 改动（Platform +1 法 / Entry 换分母，共 ~4 行，不触内核）

1. `Platform/Window.h/.cpp`：新增 `GetPointSize(int&, int&)`（封装
   `SDL_GetWindowSize`——点尺寸唯一读口；GetPixelSize 保持像素语义不动）。
2. `Entry/GameEntry.cpp` UI 输入喂入段：换算分母改 `GetPointSize`（sx/sy =
   swapchain / 点尺寸；IME 锚点块复用同一 sx/sy，随改即正确——原"像素→点
   换算"与指针同病同修；游戏 UI 无文本控件，行为面零变化）。

## 回归口径（分级门禁：受影响面自测）

- 构建：mac preset 全量增编（Window.cpp 双消费者 editor+game 同时重编）。
- lemon-game 菜单冒烟：`--smoke --frames 200`（frame151 注入 btn-start 点击
  → start 事件 → EnterRun 换场日志）——壳级端到端 + 变更不破冒烟路径。
- hidpi smoke 步（编辑器 `--smoke-hidpi`，回归链 review F12 位）——Window.cpp
  改动后编辑器 hidpi 口径不受扰的直证。
- 真人终验：游戏侧 4K 缩放屏实机点击（用户复测；2x 口径活体）。
  另 `LEMON_NO_HIGHDPI=1` 为临时退路（1x 渲染，指针换算天然成立）。

## 红线对照

- 金回放/单测/script-tests/vtable：不触（无 ECS/脚本/导出面改动）——按分级
  门禁以受影响面自测为准（AGENTS「分级脚本 L0/L1 待建」口径）。
- 游戏侧登记同步：docs/03 G-20 状态列 + 游戏 AGENTS 本机坑行随批更新。
