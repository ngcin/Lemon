# Lemon 引擎 — 主工程说明

**Lemon**：纯 2D 高性能游戏引擎（C++20 + Vulkan 内核 + C# 脚本 + Unity 风格 ECS 编辑器），目标品类 ARPG/塔防/吸血鬼幸存者/增量，坚决不做 3D、不做重物理。

**当前阶段（2026-11-30）**：**M15 编辑器 UI 重构（EditorUI v3）· 批⓪ ✅ 机器面收口（⓪a 规划 + ⓪b 原型修订全链闭、`--audit --strict` rc=0）**——真人截帧目检 = 用户窗口，⓪c [ADR-030](./docs/ADR/ADR-030-EditorUI-v3-Design-Baseline.md) 已追认 2026-11-29（[追认](./docs/DevLog/2026-11-29-m15-b0c-adr-ratify.md)；05 / M4.7 / M4 / 08 / 09 / README 落账），批① ✅ 机器面 2026-11-29（l2 47/48，仅 nsi 环境红；已提交 3 个代码提交；视觉残差并入统一窗口）、批② ✅ 机器面 2026-11-30（收窄版：[批文件](./docs/Plans/M15/2026-11-30-b2-smoke-reanchor.md)）、批③ ✅ 机器面 2026-11-30（字体栈 PingFang SC + SFNS / 行高 22·18 / 冷启动 785 ms / l2 47/48 仅 nsi 环境红；[批文件](./docs/Plans/M15/2026-11-30-b3-font-stack.md)）、批④ ✅ 机器面 2026-11-30（图标管线：[批文件](./docs/Plans/M15/2026-11-30-b4-icon-pipeline.md)：自写光栅化 / ICONS 84 键 / `IconKind` 55 枚 64px / 三套封装合一 / 单测 36,158（+57）/ l2 47/48 仅 nsi 环境红；视觉验收并入统一窗口；已提交 `584504b`）、批⑤ ✅ 机器面 2026-11-30（框架 shell：[批文件](./docs/Plans/M15/2026-11-30-b5-framework-shell.md)：菜单 28 / 工具栏 38 / 页签 30 / 状态栏 26 + 工具栏三段 + Play 横幅行内（P8 裁切实证后修复）+ 主菜单行内图标（P7 部分）+ 面板窗口样板 11 面板收敛 / `IconKind` 60 枚 / 单测 36,163（+5）/ l2 47/48 仅 nsi 环境红；视觉验收并入统一窗口；已提交 `b1e83d1` / `f2a71b4`）、批⑥ 视口 ✅、批⑦ 诊断 ✅、批⑧ 层级自绘 ✅、批⑨a 检查器 ✅、批⑩ 动画面板 ✅、批⑪ 状态机 + 构建面板 ✅、批⑫ 文案收口 ✅（2026-11-30；⑥–⑪ 已提交 `65c7588`/`ed697b2`/`2f30617`/`7f75922`/`0ea6cc9`/`f42a71b`/`9ca0baa` + 文档 `89ccf40`，⑫ 已提交 `8a66647`/`e33c1d2`；**对照表归零**——987 键全部保留、`KEY_KEYS` 清空；合并后主树 l0 9/9 · l1 41/42 · 单测 36,187 · 金回放三档零重录；[⑥](./docs/Plans/M15/2026-11-30-b6-viewport.md) · [⑦](./docs/Plans/M15/2026-11-30-b7-diagnostics.md) · [⑧](./docs/Plans/M15/2026-11-30-b8-hierarchy-rows.md) · [⑨](./docs/Plans/M15/2026-11-30-b9-inspector-rows.md) · [⑩](./docs/Plans/M15/2026-11-30-b10-animation-panel.md) · [⑪](./docs/Plans/M15/2026-11-30-b11-animctrl-package.md) · [⑫](./docs/Plans/M15/2026-11-30-b12-copy-polish.md)），批⑬ ✅ 机器面 2026-11-30（收口：en 回归步 **48→50** / Manual 03 / zh/en × 默认/窄窗统一走查清单 / 终测；[批文件](./docs/Plans/M15/2026-11-30-b13-closeout.md) · [走查清单](./docs/Plans/M15/2026-11-30-walkthrough-m15.md)）、批⑭ ✅ 机器面 2026-12-01（字体 / 字号设置：四档全局缩放 + 字体族 + File → 首选项… 模态；单测 36,207 / 矩阵 8/8 / l0 10/10；[批文件](./docs/Plans/M15/2026-12-01-b14-font-settings.md) · [范围拍板](./docs/DevLog/2026-11-30-m15-b14-font-settings-scope.md)；视觉并入统一窗口 §F）、批⑮ ✅ 机器面 2026-12-01（菜单批 = [ADR-031](./docs/ADR/ADR-031-Editor-Menu-Architecture-And-Command-Table.md) 落地：命令表/菜单树数据驱动 · 七顶层 + 新「项目」菜单 · 窗口核心 6‖工具 6 · 语言迁首选项 · 状态栏问题段 · UIDoc 创建模态上移消重；单测 **36,677（+470）** / l0 10/10 / l1 51/51 / l2 rc=0；[批文件](./docs/Plans/M15/2026-12-01-b15-menu-command-table.md) · [收口 DevLog](./docs/DevLog/2026-12-01-m15-b15-menu-command-table.md)；视觉并入统一窗口 §G），批⑯ ✅ 机器面 2026-12-01（「添加组件」弹层分组折叠：内核 `ComponentCategory` + `ComponentMeta::category`（38 项归 8 组，登记处声明）/ 弹层 `TreeNode` 折叠组默认收起 + 计数 + 搜索平铺 / `insp.cat.*` zh·en / 原型 ⑤ 列同步；单测 **36,765（+88）** / l0 10/10 / l2 rc=0（full 51/51，金回放三档零重录）；[批文件](./docs/Plans/M15/2026-12-01-b16-add-component-categories.md) · [DevLog](./docs/DevLog/2026-12-01-m15-b16-add-component-categories.md)；视觉并入统一窗口 §H；**未提交**）；**M13 项目视口批① ✅ 机器面 2026-12-01**（[批文件](./docs/Plans/M13/2026-12-01-b1-data-runtime.md) · [DevLog](./docs/DevLog/2026-12-01-m13-b1-data-runtime.md)：ProjectFile `viewport` 解析 + `FitViewport` + 运行时 keep letterbox/宽高比/指针/IME + RHI `ClearRegion` + RmlUi 偏移视口 + `--smoke-viewport` 回归步；单测 36,793 / l1–l2 仅 nsi 环境红 / 金回放三档零重录；**批② ✅ 机器面 2026-12-01**（[批文件](./docs/Plans/M13/2026-12-01-b2-editor.md) · [DevLog](./docs/DevLog/2026-12-01-m13-b2-editor.md)：EditorContext `ViewportSettings` + GameView `Project (W×H)` 项/画布比/参考高（无配置保持 16:9——check-in；ADR D7 括注订正）+ SceneView 参考高 + gameUi dp + 编辑器 `--smoke-viewport` 五项探针；回归 full 53 步 52 绿 + 仅 nsi 环境红 / 金回放三档零重录；**未提交**）；**批③ ✅ 机器面 2026-12-01（M13 段机器面收官）**（[批文件](./docs/Plans/M13/2026-12-01-b3-closeout.md) · [DevLog](./docs/DevLog/2026-12-01-m13-b3-closeout.md) · [走查清单](./docs/Plans/M13/2026-12-01-walkthrough-m13.md)：blank/模板默认 `viewport{1280,720,keep}` + 模板携带（smoke-template `viewport(wiz/parse)` 双位锁 + `TestProjectWizard` 单测）+ 两生成器同源（td regen 逐字节）+ Manual 02/03 与 02/05/06 落地注（05 Free→16:9 订正）；单测 **36,798（+5）** / l0 10/10 / l2 回归 full 53 步 52 绿（仅 nsi 环境红）/ 金回放三档零重录 / 撤防 ×2；**未提交**））；M14 **批① ✅ 机器面 2026-12-01**（[批文件](./docs/Plans/M14/2026-12-01-b1-sheet-tilesets.md)：整图瓦片集 + 新建入口 + 调色板按格 + 地形定义区 + Undo 资产轨；独立 worktree `build/worktrees/m14-b1`（detached @ `8052cd9`）+ 主会话任务书 + `deepseek-implementer`；单测 37,047 / l2 rc=0 / 金回放三档 0 / G3 48 页 → 1 页；[收口 DevLog](./docs/DevLog/2026-12-01-m14-b1-sheet-tilesets.md)；**已提交 `a3ede0e`/`d4194d8`/`367c932`/`4be3b10` + docs `532de79`（主树 l0 10/10）**；真人走查 ✅ 2026-12-01）；M12 精确排序 + 多层瓦片地图机器面收官、真人观感 = 用户窗口。冷启动现状 = [WIP.md](./WIP.md)；里程碑状态流水与基线演进（2026-11-29 迁出）= [docs/Agents/milestone-status.md](./docs/Agents/milestone-status.md)；阶段与出口判据 = [08 路线图](./docs/EngineDesign/08-Development-Roadmap.md) §0 总览表。

**待用户（行动项，勿丢）**：M15 批⓪ 真人窗口（修订后 8 张原型截帧目检）+ 批① 视觉残差 + 批③ 视觉（字体 / 行高 / 13px 提亮 / HiDPI）+ 批④ 视觉（55 枚图标字形 / 12 枚补画 / 图层眼睛锁）并入统一窗口 · M15 批⑤ 视觉（尺寸/间距、Play 胶囊与横幅、状态栏三段、菜单图标、工具栏左段三键）· **M15 批⑥–⑪ 视觉**（视口胶囊/迷你轴向/空心中心/笔刷提示与游戏工具条 · 控制台 chip/搜索/分隔/空态与性能 KPI/内联条 · 层级行距/缩进/行渲染/搜索着色/菜单图标 · 检查器组件头/13px 标签/flags 四勾选/Prefab 带 · 动画面板右区/胶片带/左列 · 状态机画布/构建面板）· **M15 批⑭ 视觉**（文件 → 首选项… 对话框 / 四档缩放 × 1×/Retina / 字体族切换与回退）+ **M15 批⑮ 视觉**（七顶层菜单与条目 / ⌘ 字形 / 窗口核心 6‖工具 6 分组 / 状态栏问题段 / 首选项语言单选 / 置灰项目设置）· **M15 批⑯ 视觉**（添加组件分组折叠：收起态长度 / 组头点击不关弹层 / 搜索平铺 / zh·en × 四档缩放），全部并入统一窗口；**统一清单 = [2026-11-30-walkthrough-m15.md](./docs/Plans/M15/2026-11-30-walkthrough-m15.md)（⑮ 已收口，可执行）** · **M13 批① 行为走查**（机器面 ✅ 2026-12-01；手改 `project.lemon` 加 `"viewport":{"width":960,"height":720,"stretch":"keep"}` 跑 `lemon-game --project <dir>` 看窗口默认尺寸与黑边；已提交 `0bfa4b9` 代码 / 文档随本提交）· **M13 段真人走查 + 提交指令（批①–③ 合并窗口）**（机器面 ✅ 2026-12-01，[走查清单](./docs/Plans/M13/2026-12-01-walkthrough-m13.md)：A 开箱（blank/两模板带 `viewport{1280,720,keep}`、GameView 默认「项目」、demo 旧项目 16:9）· B 运行时（960×720 keep 窗口/黑边/指针，expand/fill）· C 编辑器（Project 项与比例、SceneView 基准、Ui dp、改设计高跟随）；过 → 段收官闭环；批②③ **未提交**）· ~~M14 批① 开工令~~ → **M14 批① ✅ 机器面 2026-12-01（真人走查 + 提交指令 = 用户窗口**：新建入口 / 模态 / 调色板按格 / 地形定义区 / Undo / 旧瓦片集不变 / zh·en × 四档缩放；过 → (a)–(d) 四笔提交，`EditorApp.cpp/.h` 与 M9 S8 按块分离；[清单](./docs/Agents/user-windows.md)） · M12 真人观感（批①–⑤ + 批⑥ 专项）· M7b Windows 安装走查 · M9 走查 · M8 动画系列组合走查 · M8.5 作者路径走查 · G1 金回放 README `--threads` 口径裁决。**清单与细节 = [docs/Agents/user-windows.md](./docs/Agents/user-windows.md)（权威位置，状态变化时更新该文件）**。

**当前基线（2026-12-01 M14 批① 收口）**：回归 full **54 步**（本机 l2 **54/54** 全绿，nsi 步同日绿；M13 批① 新增 `viewport-smoke`、批② 新增 `smoke-viewport-editor`、M14 批① 新增 `sheet-sample-regen`）· 单测 **37,047** checks（下限绊线 **36,300**，随批上调；M15 批④ +57 / 批⑥–⑪ 累计 +24 / 批⑭ +20 / 批⑮ +470 / 批⑯ +88 / M13 批① +28 / 批② +0 / 批③ +5 / **M14 批① +249**）· script-tests **2,157** · ctest 4/4 · vtable **62** · 组件 36 / 系统 21 · bench-survivor fps≥65（硬下限 45）/ bench-lights 软门禁 55 / bench-td-flow nav_avg≤2ms · 金回放三档 mismatches=0（`tests/replay-golden/`，换代规程见 README）。逐批增量与重锚来历 = [milestone-status.md](./docs/Agents/milestone-status.md)。

> 瘦身注记（2026-11-29）：「当前阶段」历史流水与「待用户」全文已迁至 [`docs/Agents/`](./docs/Agents/)；更早的内联历史见 git 历史与[批⓪ 对账表](./docs/Plans/M7c/2026-10-07-b0-engineering-hygiene.md)（2026-10-07 瘦身）。状态段只留指针（WIP.md 纪律，B10 教训）。

> 工作区根目录的目录地图与参考目录只读红线见根 [`../AGENTS.md`](../AGENTS.md)；本文件是 Lemon 工程内的权威指令。

## 构建与运行（macOS/MoltenVK）

```bash
# 在仓库根（Lemon/）执行
cmake --preset mac && cmake --build --preset mac     # Release；Debug 用 mac-debug
./build/mac/spike/01-triangle/lemon-spike-triangle --frames 120 --validate   # 冒烟+验证层
./build/mac/spike/02-sprites/lemon-spike-sprites --n 100000 --frames 300 --immediate
./build/mac/spike/03-csharp/lemon-spike-csharp
```

工具链（brew，已装）：molten-vk / vulkan-loader / vulkan-headers / vulkan-tools / vulkan-validationlayers / glslang / ninja / dotnet-sdk(10)。CPM 依赖（SDL3 3.2.14、VMA 3.4.0、EnTT 3.15.0、FreeType VER-2-14-3）已缓存于 `~/.cache/Lemon-CPM`。

编译缓存（M7c 批⓪ T3）：mac 侧 ccache（`brew install ccache`；win 侧 sccache `winget install Mozilla.sccache`）——configure 自动探测挂载，探测不到只 WARNING 不阻塞；win-ci preset 显式旁路。首次建议 `ccache -M 10G`。

Windows 真机（批⑦ 首编）：`cmake --preset win && cmake --build --preset win`（VS2022 x64 多配置；前置 = Vulkan SDK + .NET SDK 10，spikes 已 OFF，静态 CRT 免 VC redist）；ctest 用 `-C Release`；出包 `lemon-packager --project <proj> --runtime build/win --out <pkg>`；**真机清单 W1–W7 见 [DevLog 2026-10-05 批⑦](./docs/DevLog/2026-10-05-m7a-b7-windows-closure.md) §4**。

## 硬性纪律（改代码前先对齐）

- **Vulkan 零泄漏**：Vulkan/VMA 类型只准出现在 `Engine/Renderer` 的 `.cpp`；头文件用自有句柄。
- **依赖向下**：编辑器→内核→平台层；C++/C# 边界只有"批量 API + 事件队列"两条通道。
- **新增第三方库**必须登记 `THIRD_PARTY.md` 并在 `docs/EngineDesign/07-Porting-Matrix.md` 加行；禁止 DI 容器。
- **vendored 第三方大文件禁整读**：`Engine/Audio/thirdparty/`（miniaudio.h ≈4MB、stb_vorbis.c ≈190KB）等巨型单文件**绝不整文件读取**——一轮就烧掉大量 token；需要查符号时先 grep 定位行号再局部读，音频行为看 `MiniAudioImpl.c` 封装层与 [ADR-015](./docs/ADR/ADR-015-Audio-System-And-Baked-Format.md)。`spike/` 内 vendored 大文件（vk_mem_alloc.h、vulkan.h 等）同规。
- **移植红线**（07 文档 §0）：yami/2DGameEngine 禁拷代码（yami 的 MIT 仅意味着素材与 schema 可用，JS 代码无拷贝价值）；Looper 未核实许可只可对照；Luma/MoteurJV/duality 拷代码须保留版权声明。
- 命名：C++ `lemon::`、C# `Lemon.*`；扩展名与 Unity 一致——场景 `.scene`、Prefab `.prefab`、数据资产 `.asset`、烘焙 `.baked`（2026-09-19 定名）；动画族破例 = 剪辑 `.clip` / 集 `.ani`（2026-10-13 复名，ADR-013 D2 修订——`.override` 实用反馈差，旧扩展名开项目自动迁移）；tileset 破例 = `.tileset`（2026-11-08，ADR-021——Unity 无对应，类型化识别 + 双击路由，.tab 先例）；项目清单 `project.lemon`（Godot `project.godot` 同款）；项目状态目录 `.lemon/`（生成物 `manifest.json` 落于此）。

## 本机坑（都踩过，别再踩）

- **网络**：git 全局代理指向 `socks5://127.0.0.1:1080`，代理时开时关；git 操作失败时用 `git -c http.proxy= -c https.proxy=` 绕过，或反向挂 `ALL_PROXY`。raw.githubusercontent / codeload 时通时断。
- **CMake 4.x**：`while()` 条件不接受 `<` 等符号比较（会静默跳过循环），必须用 `LESS` 关键字（见 `cmake/SpvToCpp.cmake`）。
- **SpvToCpp 字节序**：`file(READ HEX)` 是字节序列，拼小端 uint32 每 8 位 hex 需按字节倒序。
- **SDL3 3.2.14**：Vulkan 函数在 `<SDL3/SDL_vulkan.h>`；`SDL_Vulkan_GetInstanceExtensions(Uint32*)` 单次调用直接返回数组；`SDL_Vulkan_CreateSurface` 返回 bool。
- **交换链同步**：present 信号量按交换链图像持有 + acquire 走 fence-only（spike-01 已验证层归零，M1 RHI 沿用）。
- **hostfxr/C# 宿主**：本机 libhostfxr 不导出 `hostfxr_close_handle`（按可选处理）；类库工程不生成 runtimeconfig.json（用模板 `spike/03-csharp/LemonSpike.runtimeconfig.json`）；`load_assembly_and_get_function_pointer` 用托管方法名而非 EntryPoint 名；`MethodHandle.GetFunctionPointer()` 会 pin 可回收 ALC（批量入口用托管委托）；跨 UnmanagedCallersOnly 调用的 ALC 卸载有 pin 遗留（M3 用 DomainManager 常驻托管线程解决，见 `docs/Reports/2026-09-18-m0-go-no-go.md` 教训 7/8）。
- **makensis（Intel macOS）**：Homebrew 2026-09 起停止给 x86_64 供瓶；本机 3.13 对任意脚本（含最小 ASCII）`std::bad_alloc`（`ExeHeadStringList::add` → `WCToUTF16LEHlpr::Create` 图标编码转换失败），`brew reinstall` 也无瓶可拉 → `nsi-template` 回归步环境红（历史 PASS=49/50；2026-11-30 批⑬ 与 2026-12-01 批⑭ l2 均绿 = 51/51，改口待复核），不阻塞代码批；要绿需另装 MacPorts/官方预编译。
- **验证层第一天就开**：Vulkan 改动默认带 `--validate` 自测；两条实测教训（信号量竞态、UNORM/UINT 与 shader `in uint` 匹配）都靠它抓的。
- **lemon-game --validate 的层解析坑（2026-10-04，机器级）**：brew 验证层清单 `library_path` 是裸文件名（`/usr/local/share/vulkan/explicit_layer.d/`），本机新版 dyld 默认回退表已不含 `/usr/local/lib` → lemon-game 的层 dlopen 稳定失败（`VK_ERROR_LAYER_NOT_PRESENT`，`RHI.cpp:273` 断言；lemon-editor 同机不受影响、机制未完全定位）。绕行：`DYLD_FALLBACK_LIBRARY_PATH=/usr/local/lib ./build/mac/Engine/Entry/lemon-game … --validate`（实测验证层干净）。另：宿主装配序**设备创建须先于 ScriptHost**（CoreCLR 装载扰 dyld 回退搜索）。

## 流程约定

- 里程碑出口判据在 `docs/EngineDesign/08-Development-Roadmap.md`，每步必须有**可运行/可量化验收**（"单测全绿≠可用"是 Prowl2D 的教训）；实测数据写入 `docs/EngineDesign/` 对应分册，事件流水在 `docs/DevLog/` **新增条目文件**（`YYYY-MM-DD-<slug>.md`，一条目一文件，不追加旧文件）。
- **文档组织**：区制见 [`docs/README.md`](./docs/README.md)（`EngineDesign/` 设计基准 · `Manual/` 用户手册（`NN-slug.md`，M8 批⑦ 建，站 = `tools/build-manual.mjs` 零依赖生成）· `Plans/<里程碑>/` 批次计划（一批一文件 + `Status:` 头）· `DevLog/` 事件流水 · `Reports/` 一次性快照 · `Agents/` AI 冷启动状态区（2026-11-29 立）· `Archive/` 冻结历史）；命名与生命周期规约见 [`docs/README.md`](./docs/README.md)，单文件超 ~30KB 即按该规约拆分。
- **提交与工作流纪律（2026-10-16 自 moreal §12.9/§12.10 平移，轻量版）**：
  - **Conventional Commits 定形**：`type(scope): 主题 ≤50 字`（feat/fix/refactor/perf/test/docs/chore；scope = 模块或批号，如 `fix(editor)`、`feat(m8-b6)`）；正文 ≤5 要点（为什么 + 判据证据），**详细内容链到 `docs/Plans/` 批文件——文档记"为什么"，提交记"改了什么"**；**禁混合携带**（两批内容不骑同一提交）。
  - **一任务一提交、绿点提交**：任务级粒度（一个提交 = 一个行为增量 + 门禁绿）；提交绿 = 构建 + 受影响测试通过——机器面 = **分级门禁 `tools/gate.sh`**（2026-11-28 立：`l0` = 构建 + 回归 quick（实测 34s），每次改完代码；`l1` = 按改动面选出受影响回归步 + 改到确定性核心才带金回放，任务收尾 / 提交前；`l2` = `ci-daily.sh` 全量，**批收口必过**；回归红先 `tools/editor-regression.sh --only <步 id>` 隔离复跑，不整链重跑；[DevLog](./docs/DevLog/2026-11-28-tiered-gate.md)）；绿点就位后行为漂移可用 `git bisect run` × 金回放脚本定位。
  - **双流取轻量版（2026-10-16 用户拍板）**：不引分支仪式、直进主线；AI 大批量生成期如需兜底再启用任务分支。
  - **批大小上限**：单批新增/修改 ≤2k 行或 ≤3 天，超限强制拆批（防"单日五合一"重演）。
- **WIP.md 冷启动**（仓库根，2026-10-16 建）：永远只记当前态（停在哪 / 下一步第一个动作 / 踩到一半的坑）；AGENTS.md 状态段只留指针——状态段膨胀（B10）的病根就是它在干提交该干的活。
- **模块契约文件**：每个引擎模块一份 `CONTRACT.md`（不变量 + 本模块坑 + 接口面心智模型；`Engine/Renderer`、`Engine/Scripting` 优先），AI 会话按需加载，新模块开工时创建、随模块演进维护。
- **事故结案铁律（成文）**：任何 P0/事故结案前必须生出一个防线（测试 / lint / 检查单条目），否则不算结案——overlay 缺陷 → 截图四要素断言是范本；评审/走读发现的缺陷，修复须附防回归机器检查；同类缺陷二次出现 = 流程故障，须复盘。
- 推翻既定设计的决策需在 `docs/ADR/`（ADR-009/010 已有）或设计文档内标注修订。
- 本仓库（`Lemon/`）是工作区唯一活跃 git 仓库，`docs/` 与本文件已随仓库版本管理；`Prowl2D/` 等参考目录是独立仓库。未经用户明确要求不要 commit。
