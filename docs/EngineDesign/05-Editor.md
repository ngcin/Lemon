# Lemon 引擎设计 — 05 编辑器

> 目标：Unity 式工作流（Hierarchy / Inspector / Scene 视口 / Play-Stop），但轻量、秒开、无工程化负担；与运行时**同源双入口**，单一数据事实源，杜绝 yami 的"编辑器预览与实机两套实现"漂移。
> 骨架：Luma 编辑器面板框架（MIT 可移植）+ MoteurJV 的 Play 快照沙盒 + Prowl2D 的 Undo 属性级双轨/Prefab 模式（ADR-009）+ Editor-RPG2D 三件套交互小件（开放署名，可拷）。
> **M4 实施详细规划已定稿（2026-09-19）：[Plans/M4/M4.md](../Plans/M4/M4.md)**（面板集冻结/界面规格/子阶段分解/验收矩阵/砍单序）。本册保持设计总册地位。
> M4 收官后追加轮（2026-09-20 定稿）：**M4.6 可用性加固见 [Plans/M4/2026-09-20-m4.6-usability.md](../Plans/M4/2026-09-20-m4.6-usability.md)**（会话闭环 + 编辑效率 + 交互路径回归）。
> **M4.7 UI 精美化见 [Plans/M4/2026-09-21-m4.7-ui-polish.md](../Plans/M4/2026-09-21-m4.7-ui-polish.md)**（2026-09-21 P0/a/b/c/d 全批次完成：overlay 通道修复/主题 token/自绘图标/视口交互 v2；手测修复归档 [Reports/2026-09-21-m4.7-handtest-fix-summary.md](../Reports/2026-09-21-m4.7-handtest-fix-summary.md)）。

---

## 1. 编辑器与运行时的关系

- **同源双入口**（Luma `EditorEntry.cpp`/`GameEntry.cpp` 模式）：编辑器 = 运行时内核 + ImGui 编辑器层，同一份 `libLemon`；打包后的游戏 = `GameEntry` + 用户项目数据，编辑器代码完全不进包。
- **编辑器直接驱动真渲染管线**：SceneView/GameView 是引擎相机渲到纹理贴进 ImGui 视口——所见即实机（Prowl2D S8 教训："编辑器相机走了另一条管线" 这类问题从结构上排除）。
- **Play 沙盒运行在编辑器进程内的独立 World**：Edit World（被编辑的数据）与 Play World（运行实例）物理隔离。
  > **M7a 注记（2026-10-06 批⑧ 落账）**：`lemon-game`（`Engine/Entry/GameEntry`，批④）落地后，**Play 从"运行游戏的唯一方式"降级为编辑器特权**（预览/调参工作流；装配链与 lemon-game 同源——批②③ 引擎件 + hooks 三族，编辑器只是其中一个宿主）。出包形态（批⑤ packager）只带 lemon-game，编辑器代码完全不进包——上行"同源双入口"从设计承诺变为交付现状。

## 2. 面板框架

```cpp
// Editor/Panels/IEditorPanel.hpp（移植 Luma IEditorPanel 形态）
struct IEditorPanel {
    virtual ~IEditorPanel() = default;
    virtual void OnAttach() {}                  // 布局恢复、订阅
    virtual void OnDetach() {}
    virtual void OnImGui(float dt) = 0;         // 每帧绘制（ImGui docking 自动布局）
    virtual void OnPlayStateChanged(PlayState) {}
    virtual std::string_view Name() const = 0;  // 窗口标题/布局持久化键
};
// PanelRegistry：反射注册，编辑器启动扫描注册表构建菜单/默认布局
```

> **2026-12-01 修订（[ADR-031](../ADR/ADR-031-Editor-Menu-Architecture-And-Command-Table.md)，M15 批⑮）**：上行「扫描注册表构建菜单」自此改为**命令表驱动**——菜单与快捷键的单一真源 = `Editor/App/CommandTable.{h,cpp}`（稳定 ID + 文案键 + 图标 + chord + 闸门类别；运行时接线 `EditorCommands.cpp`），ImGui 仍是唯一渲染器（菜单树是数据；将来系统菜单栏只是多一个渲染端，ADR-031 D9 插槽）。主菜单 = 七顶层（文件/编辑/资源/实体/**项目**/窗口/帮助）；窗口菜单由面板注册表的**「组」属性**（`IEditorPanel::Group() → Core/Tool`）驱动分组渲染，不手写顺序。面板清单与职责本表不变——变化只在菜单信息架构与命令接线。

v1 面板清单：

| 面板 | 职责 | 来源/说明 |
|---|---|---|
| **Hierarchy** | GameObject 树（内核实体，门面正名 ADR-009）、搜索、拖拽父子、右键菜单（创建/复制/删除/Prefab 化） | Unity 心智；按 Team/Tag 着色（MoteurJV） |
| **Inspector** | 选中实体的组件列表 + 每组件属性控件 + Add Component 菜单 | 反射注册表驱动（§5），**新增组件零编辑器代码** |
| **SceneView** | 编辑相机（平移/缩放/F 框选/网格吸附）、Gizmo（移动/旋转/缩放四角手柄）、右上角悬浮工具胶囊（§6）、笔刷态、拾取 | 视口 = 引擎相机渲到纹理 |
| **GameView** | 游戏相机预览（可分屏多相机）、宽高比模拟 | Play 时即游戏画面 |
| **AssetBrowser** | 项目资产树、缩略图、拖拽进场景、导入设置、GUID 搜索 | 06 §3 |
| **Console** | 日志分级过滤、脚本异常红字、点击跳脚本行 | — |
| **TilePalette** | 图块选择（含自动瓦片变体预览）、笔刷/矩形/洪水/取色/擦除 | §7 |
| **AnimationEditor** | 帧动画时间轴、拖帧、预览、帧事件打点 | §7 |
| **AnimController** | .controller 状态机画布工作台：节点/连线可视化图（摆位/拖线建边/选中删改）+ Any 节点全局中断边（`from:"*"`，M8 批⑪）+ 选中驱动检查器（节点/边/参数表）+ 编辑期校验（不可达灰化 lint / exitTime×Loop 跨资产黄字 / 保存门禁）+ 面板本地撤销重做——ADR-013 D6（M8 批⑩ 交付，批⑨ 三表版被替换） | §7 |
| **ParticleEditor** | 发射器参数实时调（Play 预览）、曲线编辑 | §7 |
| **ProfilerPanel** | F3 性能面板（§9） | yami 统计项照抄 + Tracy 桥 |
| **TeamEditor** | 势力关系矩阵编辑 | yami teams.json 的可视化 |
| **DirectorEditor** | 波次表/强度曲线编辑（表格 + 曲线） | 塔防/VS 刚需 |

布局持久化（ImGui ini + 面板开关状态进项目 `.lemon/`，不进资产目录）。

> **2026-11-26 修订（[ADR-024](../ADR/ADR-024-AssetBrowser-And-FilePicker-Redesign.md)，M11 追认）**：上表 AssetBrowser 行的"项目资产树"此前只有网格里的文件夹卡片（向上靠面包屑）——M11 兑现为 **左目录树 + 顶部一行导航条 + 底部操作栏 + 右键菜单**；类型过滤由 11 个小按钮收为下拉；选择由单选扩为多选 + 键盘，面板经 `CapturesGlobalKeys` 接管 Delete（此前焦点在资源面板时 Delete 删的是场景实体）；重命名由模态（预填整条相对路径，有"只改文件名被挪到项目根"陷阱）改就地改文件名。**面板集冻结不破**——变化全部发生在 AssetBrowser 面板内部与既有 `FilePicker` 类内部，不新增面板；默认停靠布局不动。内置文件对话框（`FilePicker`，9 个入口共用）同步由"控件全叠顶部"改五区结构（导航条 / 工具条 / 侧栏 / 内容 / 底部条），仍为自绘模态（不用系统原生对话框的决策不变）。规格与决策见 ADR-024 D1–D19。

> **2026-11-29 修订（[ADR-030](../ADR/ADR-030-EditorUI-v3-Design-Baseline.md)，M15，待实施；落地 = 批⑧ / ⑨）**：上表 Hierarchy / Inspector 两行的呈现按 EditorUI v3 原型（[`docs/EditorUI/`](../EditorUI/)）重做——**层级行自绘**（行高 24、缩进 12 + 14×级、类型图标、圆角选中底 + 2px 左条、场景根行、搜索命中着色与结果计数）与**组件头自绘**（悬停 ⋯、字段标签 13px / 值 16px、底部「添加组件」常驻）。**交互语义不动**：`TreeNodeEx` 的开合状态与命中、`ImGuiListClipper`、拖放父子、键盘导航、重命名、`CollapsingHeader` 的折叠记忆与右键菜单全部保留——自绘只在渲染层，与交互语义分离、可单独回退；M12 批⑤ 的瓦片地图组 / 层行随迁（§7 注）。`SpriteRenderer.flags` 按位拆具名复选框（翻转 X / 翻转 Y / 启用 / 按 Y 排序），**数据不动**。M4.7 §4「不追像素级复刻」自此修订为「层级行 / 组件头按原型自绘，其余套皮」。

> **2026-12-01 修订（M15 批⑯，✅ 已实施）**：「添加组件」弹层由登记序平铺改为**按组件分类分组折叠**（`ComponentMeta::category`，见 03 §3 注）：默认收起 + 组名 + 右端可添加计数，点击组头就地展开（组头 = `TreeNode`，不关弹层），每次打开重置为收起；空组隐藏；搜索非空时跨分类平铺（Unity 同款）。「零编辑器代码」承诺不变——新组件只在登记处多声明一个分类，漏声明由单测拦。原型 [`panels.mjs`](../EditorUI/panels.mjs) ⑤ 列已同步；[批文件](../Plans/M15/2026-12-01-b16-add-component-categories.md)。

> **图标管线（同 ADR-030 K3，✅ 已实施 2026-11-30 批④）**：图标源 = 原型 SVG 路径（`ui.mjs` `ICONS`，16 栅格 / 1.5 描边，**84 键**含补画 12）+ 自写光栅化器（`Editor/Tooling/IconRaster.h`，批④a 机器验收；不引新库、不登记 THIRD_PARTY / 07）；烘焙口径 64px / ss=4 / sw=1.5，**60 槽**单横条（批④ 55 + 批⑤ 5），本机实测 **24.8 ms / 55 枚**（启动一次；批⑤ 新增 5 枚同页，耗时随启动一次性烘）；`IconKind` **60 枚** = 重画 40 + 补画 12 + 图层 3 + 批⑤ 5（[icon-map.md](../EditorUI/icon-map.md)）；三套封装（`Icons.h` `DrawIcon` / `AssetView` `DrawIconAt` / 直接取纹理）已合一——`Icons.h` 为唯一绘制出口。M4.7 D1 的「16 枚最小集」口径自此退役，「自绘 + 零新库」不变；质量不够换 lunasvg 时登记 THIRD_PARTY / 07。

> M4 决议（2026-09-19）：**面板集冻结为核心 7**（Hierarchy/Inspector/SceneView/GameView/AssetBrowser/Console/Profiler），上表 TilePalette/AnimationEditor/ParticleEditor/TeamEditor/DirectorEditor 后移 M5/M6；**窗口形态 = 单 OS 窗口 docking**（multi-viewport 与 GameView 分屏推 M5+）。见 M4.md §1/§8。
> M4.7c 修订（2026-09-21）：GameView **Aspect 下拉**（Free/16:9/4:3/1:1 letterbox）已交付；分屏与 multi-viewport 维持 M5+。
> M13 修订（2026-11-28，[ADR-028](../ADR/ADR-028-Viewport-And-Design-Resolution.md)；**批② 已落地 2026-12-01**）：Aspect 下拉增 **`Project (W×H)`**——有配置默认选它，**无配置保持 16:9 旧默认**（2026-12-01 check-in；ADR-028 D7「Free（旧行为）」括注经批② 实施注记订正）；`Project` 相机半高 = 设计高/2，其余比例项沿用设计高只改宽高比。SceneView 的 1:1 参考半高跟随项目设计高（无配置仍 360）；Play/Ui 预览的 gameUi dp 参考高 = 设计高（无配置 720）。GameRT 仍按面板内显示矩形尺寸建——设计分辨率是参考不是强制渲染像素。
> M5 批①（2026-09-22）：GameView **Game RT UI 通道**已交付——Play 时画 `World.RtUi` 定长 8 槽
> （C# `Lemon.Ui.Set(key, text, frac)` 写入；左上角文本 + frac≥0 附进度条）。M8 完整 HUD
> 前的最小形态；通道引擎级（World 持有，非编辑器私产——打包游戏同通道复用）。
> M5 批④（2026-09-23）：HUD 完整版——槽**着色**（`Ui.Set(key,text,frac,color)` ABGR，
> 文本与进度条同色；`Ui.Clear(key)` 删行）+ **三选一卡片**（`World.Cards`：C#
> `Ui.ShowCards` → GameView 居中面板 3 按钮 + 聚焦时数字键 1/2/3 → 回写 pick → C#
> `Ui.CardPick()` 消费式读）。交互属用户 IO 不入输入快照（09 §7 分类）。
> 批④后修④（2026-09-24）：卡片**空标签槽不渲染按钮**（1~3 按钮自适应——
> `Ui.ShowDialog` 单按钮对话框即 B/C 留空；数字键空槽无效不写越界 pick），
> 死亡复活/确认型交互走对话框点击，不再依赖键盘焦点路由。同批：
> **新建项目向导模板下拉**（blank / vs-survivor 目录拷贝 + project.lemon 重写 +
> csproj HintPath 重锚，06 §7）；**Inspector Play 横幅**（"改动随 Stop 丢弃"，
> ADR-011）；**存档 IO**（EnterPlay 载入 / ExitPlay 兜底落盘 `.lemon/saves/`，
> C# `Save.Flush` 走 ScriptIoHooks）。
> **M10 批①（2026-11-23，[ADR-023 D5](../ADR/ADR-023-M10-UiDx-Binding-Preview-Localization.md)）**：GameView 工具栏新增 **Ui 预览**
> 开关——选中时非 Play 也渲染 gameRT 动态块中的 RmlUi（Edit 态 shown 集只含
> origin=Edit 文档，由既有清场链保证），与 Play 通路**同一 gameUi_ 钩同一
> RenderInterface**（渲染期 per-doc 过滤必 = 双路径实现，禁止）。**Ui 预览为编辑器
> 特权视图，独立于 GameView Play 语义**："GameView = Play 时即游戏画面"不动（Play 中
> 本开关挂起、退出即恢复）；预览装载 = Edit 期双击装载同一路径（`LoadUiDocument`，
> 零新增装载语义）；输入注入复用 Play 通路解门控（指针/点击进预览，键盘不注入——
> 提交制文本输入属 Play）。机器证 = `--smoke-uipreview`（回归 full 45 步）：
> 预览截帧→改盘热重载→二次截帧 diff 正向双闸 + 非 Play 点击事件队列 + Play 往返
> T3 逐位同（渲染无分叉实证）+ ExitPlay 逐字节 + 归位恢复逐位同。
> **M10 批⑤（2026-11-23，[ADR-023 D8](../ADR/ADR-023-M10-UiDx-Binding-Preview-Localization.md)）**：GameView **RtUi 卡片直画退役**（三选一
> 面板 + 数字键 pick 面板块删除；卡片/对话框呈现归 RmlUi 文档线——模板 cards.rml
> ③d-1 已迁，demo/svr-test 同批迁）——`vp.cards_hint` 键双 locale 退役、
> `vp.input_routed` 文案去对话框子句。`World.RtUi` 槽叠画**保留** = `Lemon.Ui.Set`
> 数据桥兼容层的过渡呈现面（ADR-014 D5 勾销注记）。调试走查观察口 = `--ui-dump
> <doc>`（f40/f140 两拍 DumpDocument + 绑定诊断汇总进引擎日志 Console——b0 §3.5，
> 不做编辑器面板）。
> M6a 批②（2026-09-26）**面板集解冻一件**：AnimationEditor 最小版（T3）+
> T3b/T3c/T3-UX/T3-UX2 四轮交互迭代成 v3.1 动画工作台（Godot SpriteFrames 式
> 主从布局；.ani 集容器 + 段文件，ADR-013）。TilePalette 仍归 M6c、
> ParticleEditor 后评估——冻结决议其余不动。浮动放大编辑器（.tab 表格）与
> 按需工具窗（集内建段对话框等）**不进面板注册表** = 冻结不破的旁路形态。
> M6a 批② T5（2026-09-28）：存档 IO 分档三文件 `{slot_0,settings,meta}.sav`
> （EnterPlay 三档载 / ExitPlay 三档落；06 §10 修订注）。
> M6c 批③（2026-10-01）：**Audio Mixer** 按需工具窗（Window 菜单；Master/三组
> 音量 + voice 计数 + 重触发节流/音高微扰全局调参面）——沿用**冻结旁路形态**
>（不进面板注册表/默认布局，同 .tab 浮动编辑器先例）。设置屏音量档持久化归
> M6c 批④（Settings 档）。
> M9 批⓪（2026-11-08，[ADR-021 D6](../ADR/ADR-021-Tilemap-Data-Rendering-Navigation.md) 追认）：**面板集再解冻一件 = TilePalette**
>（五件笔刷集 + 碰撞标志编辑 + 流场箭头 overlay，规格见 §7 修订注；
> AnimationEditor 同款解冻先例，冻结决议其余不动）。

## 3. 交互内核三件套（直接拷贝 Editor-RPG2D，注明出处）

### 3.1 编辑器模式栈（`src/EditorsManager.cpp`，~40 行）

```cpp
class EditorModeStack {                       // 场景编辑/瓦片笔刷/碰撞盒编辑/放置预览 互斥
    std::vector<EditorMode*> stack;
public:
    template<class T, class... A> T& Push(A&&... a);
    void Pop();
    EditorMode* Top();
    // hover/click/drag/key 只派发栈顶；出栈自动恢复下层
};
```

同构复用：游戏内暂停菜单/背包/对话也是模式栈（运行时库提供同一实现，编辑器与游戏共享心智）。

### 3.2 GUI 双指针焦点仲裁（`src/GUIManager.cpp`）

```cpp
// 每帧开头：Element_hovered = nullptr; （press 保持到释放）
// 控件 OnImGui 自认领：if (hover) Element_hovered = this; if (pressed) Element_pressed = this;
```

ImGui 下语义直接对应 `IsItemHovered()/IsItemActive()`，但保留同一套"谁占用输入"的判定函数，供视口/笔刷/游戏三方统一提问。

### 3.3 "GUI 未占用才轮到场景"放行约定（`CursorOnMap.cpp`）

```cpp
bool SceneAcceptsInput() { return Element_pressed == nullptr || Element_pressed == sceneViewport; }
```

一行判定解决"点在面板上却在场景里落笔"的编辑器经典 bug；游戏内 HUD 与玩法输入共用同一约定。

### 3.4 放置交互状态机（`CursorOnMap.cpp` 719 行的骨架，重写实现）

`Idle → HoverPreview(半透明幽灵+合法性着色) → DragPlacing(连续放置/矩形) → Confirm/Cancel`；**预览与放置共用同一份几何与规则函数**（塔防摆塔直接复用：非法格红色、占位冲突检测、花费预览）。

## 4. Play/Stop 沙盒与 Undo/Redo（Play = MoteurJV 快照方案；Undo = Prowl2D 属性级双轨，ADR-009）

| 机制 | v1（快照式） | 演进触发条件 |
|---|---|---|
| **Play** | 进入前 `EditWorld → JSON 全量快照`；Play World = 快照反序列化的独立 World | 场景 > 5 万实体或进入 > 0.5 s → 差分快照（记录 Play 期间 Edit 侧变更） |
| **Stop** | 丢弃 Play World，反序列化恢复 Edit World（零状态泄漏，绝对正确） | 同上 |
| **Undo** | **属性级双轨（ADR-009，Prowl2D 已验证方案，C++ 重写）**：属性编辑 = 修改前序列化 before 态 → 变更后 diff 生成 `PropertyRecord(before/after)`；结构操作 = action 命令（创建/删除/父子/prefab 操作，带 undo/redo lambda）；按实体持久 Guid（Meta）在 undo 时找回对象（扛住 destroy/recreate）；连续拖拽合并（BeginContinuous/EndContinuous）；上限 100，Play 模式自动禁用 | 超大结构操作（整场景导入等）退化为全场景快照（复用快照器） |
| 剪贴板/复制 | `entityToJson` 单实体序列化（复用快照器） | — |

> 快照器即引擎序列化器（03 §13）——Play/Stop 沙盒与存档/场景文件同一份代码，一处优化全局受益。属性级 Undo 的 PropertyRecord 也由同一序列化器生成（字段级粒度）。

**Play 中编辑**：v1 禁止改 Edit World（提示"Stop 后可改"）；v1.x 提供"Play 中改动选择回灌"（记录 Play 侧 diff，Stop 时勾选回灌）——这是 VS 类调参的核心爽点，列 M5 验收项。
> M4 决议（2026-09-19，细化上一段）：Play 中**允许编辑、改动只落 Play World**（Unity 心智，Stop 即丢，无确认），Edit World 语义不变；Undo 在 Play 中禁用；回灌仍属 M5。验收 = Stop 后序列化与进 Play 前快照逐字节一致。见 M4.md §2.4/§3.4。
>
> 保存与崩溃恢复（M4 新增决议，原设计空白）：脏标记 + Ctrl+S + 关闭确认 + 定时自动备份（`.lemon/autosave/`）与启动恢复。见 M4.md §3.8。

## 5. Inspector：反射注册表驱动

```cpp
// Engine/ECS/ComponentRegistry（Luma ComponentCatalog 思路）
LEMON_COMPONENT("Chase", Color::Cyan)
struct Chase { LEMON_FIELD(speed, Range{0,500}); LEMON_FIELD(aggroRange); LEMON_FIELD(keepRange);
               LEMON_FIELD(targetTeam, TeamPicker); };
```

- 注册表展开出：字段名/类型/范围/控件（DragFloat/Color/枚举下拉/Team 选择器/sprite 选择器）→ Inspector 绘制、JSON 序列化、C# Source Generator 的 struct 镜像，三处共用一份元数据。
- **可编辑数组段（M5 批②，2026-09-23）**：定长数组段（StatusEffects.active / Inventory.items / WaveDirector.waves）的元素表从只读 Text 升级为按 FieldType 裸派发的编辑控件（DragFloat/InputScalar/Checkbox），active/deactivated 汇入 M4.7d 属性轨（Undo 组件级字节快照天然覆盖）；元素级无 FieldEditorMeta——Range/枚举/prefab 反查等精细化归 M6a 批② 配置表/波次表编辑 ADR（2026-09-24 重排）。**WaveDirector 作者路径**：字段行改 `waveCount` 出槽位 → 表格逐格填 startTime/条目（或手改 `.scene` JSON，03 §8 形态示例）。定长标量数组（Equipment.relicIds）维持只读。
- **动画绑定槽（T3d 批①）**：`FieldHint::AnimSetRef/ControllerRef`（`AnimGraph`
  两 u64 槽）——下拉同类型全列 / AssetBrowser 拖入（kind 6/7）/ 右键清空；
  `AnimGraph` 组件 = 实体↔集/状态机显式绑定（按名解析作用域 + 图评估归属）。
- **clip 资产槽（M5 批③）**：`FieldHint::ClipRef`（`Animator2D.clipId`）——下拉
  AssetType::Clip 全列 / AssetBrowser 拖入（drag kind 4）/ 右键清空；值 = `.clip`
  资产 GUID 低 32 位（prefabId 同款约定），反查 entry 显示 relPath。sprite 资产槽
  （AssetRef）同模式先例。
- **sprite 资产槽 guid 双写（M6a 批⓪）**：combo/拖入/清空三口同时写
  `spriteGuid`（真源，06 §2.1）与解析 `spriteId`（即时可视）；guid 字段 ED_HIDE
  不另绘（`Meta.guid` 同手法）；清空双清防残留 guid 下轮装载复活旧引用。
- **Script 段列表化（M6a 批⓪ 多脚本）**：ScriptBox 内嵌 8 槽——Inspector 逐槽
  行（类型 combo 换绑 / × 移除保序），Add Script 满槽禁用 + **同类型已挂置灰**
  （同实体同类型唯一的作者面闸，04 §3.2）；槽序 = 序列化键序（跨类型执行序走
  注册序，04 §3）。
- **C# 脚本组件的 Inspector**：SDK 侧 `[ShowInInspector]` + 字段特性经元数据通道导出，编辑器绘制同样走注册表路径（C# 组件与 C++ 组件在 Inspector 里体验一致）。
  > **M8.5 批⓪ 协议定形（2026-10-18，[ADR-020](../ADR/ADR-020-Script-Field-Metadata-Protocol.md)）**：元数据通道 = 注册期反射导出 manifest JSON（C++ 按 className 缓存，与 behaviourNames_ 同点位失效）；值 = 双态两份（**编辑态影子值袋**——编辑态无 C# 实例，袋为序列化事实源；Play 态经 field_get/set 桥值穿梭）；绘制 = DrawField 同族分派复用（Range/Enum/ColorHex 等 hint 直接接线）；Undo = 袋 JSON 原文快照（idleSnaps_ 同机制，Play 禁用照旧）。
- **Prefab 覆盖与头栏（ADR-009，PrefabLink 驱动，03 §2）**：改过字段蓝标 + 逐字段 Revert；组件头 Prefab 栏 Apply / Revert / Break / Select（Prowl2D PrefabUtility 模式）——v1 核心（M4）。
  > M4 范围修订（2026-09-19）：M4 做最小集（实例化/Apply/Break/整体 Revert）；**逐字段 override 蓝标列 M4 砍单候补首位**（富余则做，否则移 M5 记 ADR）。见 M4.md §3.9。
- **资产 → 专用编辑面板双击通道（M6a 批② T3 先例，2026-09-26）**：AssetBrowser
  `DrawItem` 按类型分派——clip 双击 `EditorApp::OpenAnimationEditor(guid)` /
  .tab 双击浮动放大编辑器。首个"资产打开专用编辑面"机制，后续内容编辑器
  （TilePalette M6c 等）复用同一入口形态；非编辑型资产维持双击 = 无操作。

  > **2026-11-26 修订（[ADR-024 D2](../ADR/ADR-024-AssetBrowser-And-FilePicker-Redesign.md)，M11）**：此通道同时成为条目右键菜单的首项（"主操作" = 该类型的双击动作，只对有双击动作的类型显示）。M6a 批② T3b-9"类型过滤小按钮"的形态改为类型下拉并补瓦片集 / 字体两类；T3-UX7"创建入口收进右键"的形态扩展为操作栏常驻「新建 ▾」（文件夹 / 脚本 / 动画集 / 动画状态机，落点 = 当前目录）——两条约定本身不变，变的是入口形态。

## 6. SceneView 视口工具

- **工具胶囊（2026-11-25，用户实报："切工具得把鼠标移到编辑器左上角，不方便"）**：
  选择 / 移动 / 旋转 / 四角缩放 ‖ 网格显示 / 吸附 六键，自全局工具栏左段（编辑器
  窗口左上）迁入 Scene 画布**右上角悬浮胶囊**（Godot 4 2D 编辑器同构；通栏横条
  方案弃用——6 个小按钮撑不满一行，还常驻占一行画布高度）。Q/W/E/R、按钮 ID、
  文案 key 均不变；代价 = 遮住画布右上角一小块（平移画布可达）。全局工具栏自此
  = 居中 Play 组 + 右端 Layout 下拉（Play 组居中公式同批修正：旧式按 FramePadding
  外推按钮宽，整组比正中偏左 24px@1×）。
  - **矩形单源** `SceneViewPanel::ToolPillRect`：交互门控与绘制共用同一算式。鼠标在
    胶囊矩形内 = 不算画布悬停——拾取 / 空白清选 / 平移起拖 / 滚轮缩放 / 瓦片落笔 /
    hover 轮廓全走 `hovered` 门，一处扣除即全部不穿透；拖放落点同帧拒投。ImGui 对
    叠放子窗口的悬停裁决是第二层（撤闸自证时单独去掉显式扣除，滚轮子断言仍成立）。
  - 机器证 = `--smoke-ui` L 段（[09 测试分册](09-Testing.md) §8）；条目见
    [DevLog](../DevLog/2026-11-25-editor-scene-tool-pill.md)。
  - **2026-11-29 修订（[ADR-030](../ADR/ADR-030-EditorUI-v3-Design-Baseline.md) D-⑥，M15 批⑤，✅ 已实施 2026-11-30）**：全局工具栏改三段——**左段 = 撤销 / 重做 / 保存**（接线既有命令，保存键带场景脏点）‖ 中段 Play / Pause / Step（居中公式不变）‖ 右端 Layout 下拉不变。上条「全局工具栏自此 = 居中 Play 组 + 右端 Layout 下拉」的两段式自此退役；六键仍留在场景工具胶囊、不回迁，胶囊矩形与交互门控（上两条）不变。批⑤ 同时落地 ADR-030 S1 尺寸（菜单 28 / 工具栏 38 / 页签 30 / 状态栏 26）、Play 横幅行内（P8：旧实现接在右对齐 Layout 之后被裁，已截帧证实并移除）、主菜单行内图标（P7 部分，层级/检查器菜单随 ⑧/⑨）与面板窗口样板 helper（11 面板标题 + 关闭回传收敛）。
- **Gizmo**：移动（箭头/方块）、旋转、四角缩放手柄（MoteurJV 手柄 + Looper `editor/gizmo` 对照）；网格吸附（可关）；Ctrl 拖 = 复制放置。
- **拾取**：点击 → 查询层 PointQuery → 最近可选中实体（SpriteRenderer/碰撞盒命中均可）。
- **2D 专用**：像素对齐开关（像素风）、透明网格、Y 轴方向翻转预览选项、F 框选聚焦、以鼠标为中心缩放（Prowl2D S8-S11 已验证的交互清单）。
- **绘制层**：选择框/Team 调试色/触发器形状/流场可视化（箭头覆盖层，塔防调参刚需）/空间哈希网格开关。

## 7. 内容编辑器（Tilemap / 动画 / 粒子）

| 编辑器 | 核心功能 | 来源 |
|---|---|---|
| **Tilemap** | TilePalette（含自动瓦片 47 变体预览）、笔刷/矩形/洪水/取色/擦除、碰撞标志层编辑、depth 视角检查 | 自动瓦片 Group+friends 数据结构（Editor-RPG2D `Tileset.hpp`，拷贝改造）；dirty-rect 协议（duality，MIT 拷贝）；渲染走运行时 chunk 烘焙（02 §3.3）——编辑器不另做预览路径 |

> **2026-11-08 修订（[ADR-021 D6](../ADR/ADR-021-Tilemap-Data-Rendering-Navigation.md)，M9 追认）**：笔刷集收窄**五件**（笔刷/矩形/洪水/取色/擦除，**椭圆裁剪**——上表已按此对齐，§2 面板表本就是五件口径）；**TilePalette 面板解冻一件**（AnimationEditor M6a 批② 先例，面板集冻结其余不动）；AssetBrowser 双击 `.tileset` 打开（§5 双击通道先例）；编辑器最小形态 = SceneView 内笔刷态 + ImGui 占用判定（§3.3 一行约定），不引完整模式栈；Undo = 笔画区域快照 + 连续拖拽合并。渲染随 02 §3.3 ADR-021 D1 修订（路径 A chunk 烘焙，编辑器/运行时同路径）；碰撞标志编辑面 = tileset.solid 标志（单层派生，ADR-021 D5）。
>
> **M9 批④ 落地注（2026-11-09，[DevLog](../DevLog/2026-11-09-m9-b4-tilepalette.md)）**：
> TilePalette = 按需窗（`OpenByDefault=false`，预停靠 Inspector 右栏；双击 `.tileset` /
> Window 菜单进入）。面板职责 = 瓦格缩略图/选瓦/五工具条/新建 tilemap（结构轨 Undo）/
> Solid + 空瓦编辑（`SerializeTilesetJson` + 原子写 + Rescan + `ResolveTilemap`；资产级
> 不进场景 Undo）/ Play 只读。落笔本体在 SceneView：可见性 = 面板绘制的帧戳（Scene
> 注册序在前），工具 ≠ Select + 非 Play + tilemap resolved + 无文本输入/平移修饰时
> 左键优先于拾取/Gizmo；右键/中键/Space+左/Alt+左平移与滚轮缩放不变；hover 格与
> 矩形预览走世界空间 overlay（只进 sceneRT）。笔画 Undo = 起笔全网格快照 → 收笔
> 净变化格集（自动瓦 3×3 连带入集）→ 一次手势一条；应用逐格回写 + walkable 重导 +
> 受影响 chunk 任意多枚升序 bump（不重解析 tileset）。擦除落点 = `.tileset` 可选
> `empty` 键（无键 = 工具置灰；见 06 §2.2 批④ 注）。流场箭头 overlay 归 ⑤ 后点亮。
> **2026-11-10 批⑤ 点亮注**：TilePalette 增「显示流场箭头」开关；Play/编辑态优先
> 用 NavigationSystem 已建场，编辑态无 FlowFollower（系统早退）时按输入签名缓存的
> 预览场绘制（NavGoal/阻挡/地形变更才重建）；SceneView 格心短线 + 箭头（积分距离
> 分级色；>16k 格抽稀），只进 sceneRT。见 [批⑤](../Plans/M9/2026-11-09-b5-flowfield.md)。
>
> **M9 S2 瓦片类型管理注（2026-11-25，[批文件](../Plans/M9/2026-11-25-s2-tileset-add-tile-ui.md)）**：
> `tiles[]` 全 UI 化（免手改 JSON）——网格「+」尾格 popup 表单 / AssetBrowser 拖 sprite
> 入网格快速追加 = `AddTile`（**append-only**：场景瓦存 tiles 下标，中段插删会移位改坏
> 已有地图，故只准尾部追加，删除归后续批）；瓦详情增贴图槽 = `SetTileSprite`（只改 guid
> 不动下标）与组 DragInt = `SetTileGroup`（两防线落盘前拦：自动瓦表引用瓦拒移出组 /
> 空瓦拒入组）。写回复用单点 `WriteTileset`；换贴落盘延迟到 `EndCombo` 后（Rescan 在
> `Entries()` 遍历中途重排容器——迭代器失效防线）。同 sprite 多瓦合法（透明碰撞瓦用例）。
>
> **M14 批① 整图瓦片集编辑面注（2026-12-01，[ADR-029 D7](../ADR/ADR-029-Dual-Grid-Terrain-Layers-And-Sheet-Tilesets.md)，[批文件](../Plans/M14/2026-12-01-b1-sheet-tilesets.md)）**：**入口** = 命令 `assets.new_tileset`「新建瓦片集…」（命令表第 29 条；「资源」菜单「新建脚本…」之后 + AssetBrowser「新建 ▾」三处同 ID——ADR-031 D3 单一真源；落点目录经 `EditorApp::SetCommandContextDir` 预设、`CommandExecute` 取走即清）；模态 = 名称（默认跟随图集文件名，手改后不跟随）· 图集（Sprite 下拉 + 拖入）· 格宽 / 格高（[1,256]，**图集已切片则只读沿用既有网格**，D-①-8——改既有切片会烧动画切片块）· ☑识别为标准 16 瓦布局（仅 4×4 可勾）；`EditorApp::CreateTileset` = 校验 → 未切片则 `SetGridSlice`（须整除）→ 组档 → 两项体检（空瓦格全透明 / 满瓦格全不透明，不过 = 仍建瓦片集、不建地形、红字提示手动指定）→ 原子写 → Rescan → 打开 TilePalette。**TilePalette 图集模式**（`hasSheet`）：列数 = 图集 `gridCols`，每格经 `Tooling/CellImage`（自 AnimationPanel 提炼共享）取切片 UV 绘制；点格 = 选格成瓦；不显示「+」尾格与「换贴图」（追加 = 改图集 frames，非本批）。**地形定义区**（面板内「地形」折叠组，仅图集瓦片集）：名称 / 等级 / 阻挡 / 16 码缩略槽 · 添加 / 删除 · 「识别为标准布局」（起点格 + 体检）· 手动指定 = 点角色槽进选格态 → 点调色板格赋值（Esc 取消）。**瓦片集编辑进 Undo（推翻 M9 S2 D-④f）**：全局栈新增**资产轨** `EditorContext::PushTilesetUndo`（闭包持 guid + 前后两份文件文本；apply = 写回 + `SetAssetRescanHook` 刷新 DB hash + `ResolveTilemap`；不置场景 dirty——资产级「写入即落盘」；换场景 / EnterPlay 清栈时记录随之丢弃，文件已是最新）；`SetTileSolid / SetTileGroup / SetTileSprite / AddTile` 与地形增删改统一经 `WriteTileset(…, undoName, …)`「写前快照（原始文件文本）→ 写 → 入栈」。面板集不增、字面色零新增、`IconKind` 零新增（复用 AssetSprite）。机器面 = 单测 + `--smoke-tile` 扩（图集创建 / 列数 / 选格 / 切片解析 / 识别 / 瓦片集 Undo·Redo）；真人走查 = 用户窗口。地形面板与地形笔归批③。

> **M14 批② 编辑器闸注（2026-12-02，[ADR-029 D3/D8/D11](../ADR/ADR-029-Dual-Grid-Terrain-Layers-And-Sheet-Tilesets.md)，[批文件](../Plans/M14/2026-12-01-b2-terrain-blocking-layers.md)）**：本批**零新 UI**，只落闸门——地形层（`kind=Terrain`）`tiles` 恒空，`TilemapPaintReady` 既有闸使瓦片笔刷天然 no-op（`TestTerrainLayerBrushNoop` 钉板）；`ClearLayer` 地形分支 = 清 `terrains` + `DeriveTerrainDisplay` 全量重派生 + 各级显示 chunk 全 bump；层级 / 复制 / 删除 / 拖序 / 眼睛 / 碰撞开关等通用层操作对地形层照常。**移交批③**：地形笔接 `DeriveTerrainDisplayAt`（增量闭包 4 显示格）+ Undo、阻挡笔刷写 `kBlockHand`（需增 `SetBlockedHand`）、阻挡叠加显示按四位来源着色、prefab 脚占地写 `kBlockPrefab`、层级面板地形层标识、TilePalette 对地形层的提示文案；**视口对齐项**——hover 框 / 流场箭头 / 矩形选区仍按格心画，与半格偏移的地形瓦差半格，随地形笔一并处理。

> **2026-11-27 修订（[ADR-027](../ADR/ADR-027-Tilemap-Layers.md) / [ADR-026 D3](../ADR/ADR-026-Sprite-Sort-Exact-Order.md)；数据面 [批③](../Plans/M12/2026-11-28-b3-multilayer-data.md) 2026-11-28 已落地，**编辑器面 [批⑤a](../Plans/M12/2026-11-28-b5a-layer-hierarchy.md) / [批⑤b](../Plans/M12/2026-11-28-b5b-palette-inspector-smoke.md) 2026-11-28 已落地**）**：**多层瓦片地图的编辑面**（设计稿 [`docs/TilemapLayers/`](../TilemapLayers/prototype-overview.svg)）——层级树顶「瓦片地图」合成组 + 每层一行（眼睛 = 持久化启用 / 锁 = 会话态 / 「活动」徽标）；单击 = 选中 = 活动图层 = 笔刷目标；拖序即改 order；「实体」分隔线之上 = 盖在实体上、之下 = 垫在实体下，只是编辑器对 order 取值的约定（线下自 −32768 起每层 +1、线上自 32767 起每层 −1）。选择模型新增与实体互斥的「图层选中」态；**不新增面板**（检查器加图层页、TilePalette 顶部加图层条）。批③ 临时边界：面板/笔刷/检查器只操作首层，新建图固定单层 Ground；empty 键擦除流程**已随批⑤ 切哨兵**。精灵渲染器字段表加「按 Y 排序」勾选行（M12 批② 2026-11-28 已落地：排在「排序图层」之后，勾选后「图层顺序」灰显 + 表下灰字说明；`--smoke-ysort` 覆盖注入与 Undo）。**批⑤ 落地**：活动层笔刷 + 擦除恒写哨兵（kNoTile）+ 瓦片 Undo 记 layerId；empty 键只剩解析兼容、UI 入口移除。**批⑥ 落地（设计稿 3.3）**：检查器图层页信息行（灰字）后，场景存在按 Y 排序精灵时多一行「{0} 个精灵按 Y 排序（order = 世界 Y）」——计数 = `layers::CountYSorted`（`kSrEnabled ∧ kSrYSort` 同勾才计，视图与提取精灵段一致；计数 0 不画，防线 = 纯函数单测 + check_alignment，不扩 `--smoke-tile`）。精灵排序的跨页并列哈希序见 [ADR-026 D4 范围注](../ADR/ADR-026-Sprite-Sort-Exact-Order.md)。实施进度见 [M12](../Plans/M12/M12.md)。
| **AnimationEditor** | 帧序列拖拽、每帧时长、Loop 模式（Once/Loop/PingPong/Random/Queue，duality SpriteAnimator 设计）、实时预览、帧事件打点 | duality 思想 + 自研 |
| **ParticleEditor** | 发射器全参数 + 曲线（颜色/尺寸/速率）实时预览、预设保存为资产 | Luma 思想；模拟即运行时粒子系统 |

> **M6a 批② 落地口径（2026-09-26，AnimationEditor 最小版 → v3.1 工作台）**：
> 已交付 = `.ani` 动画集工作台（左列动画清单工具条化 + 右区帧网格/大预览/
> 胶片带；键盘化帧操作 ←/→/Del/Ctrl+D/Space；加帧四通道含从精灵表选帧
> 对话框；统一保存段+集）+ clip 编辑链 roundtrip（数据面 = `Engine/Assets/
> AnimAsset`，M7a 批② 自 `Editor/Assets/ClipEdit` 下沉）。裁剪 = per-frame
> 时长（schema 冻结全片 fps）、LoopMode 五模式（bool loop）、Play 中热改——
> 登记 v1.1 候补（~~帧事件打点~~ **已于 M8 批⑫ 交付**，见下）。ADR-013 集容器口径。
>
> **M8 批⑫ 落地口径（2026-10-16，帧事件打点）**：AnimationPanel 补 `.clip
> events[]` 编辑面（此前作者面 = 手写 JSON）。交付 = 胶片带事件角标（旗点 +
> 多事件计数环 + 播放游标扫过提亮 = 命中反馈 + tooltip）+ 预览条事件 chips 行
> （点击跳帧选中 / × 删除 / 右键编辑 / ＋ 选中帧打点；流式折行 + 32 截断）+
> 右键帧格入口 + 编辑模态（帧号 0 起 / id 钳 0–65535——运行时 `ClipEventDef`
> u16 收窄防静默截断；同帧同 id 完全重复拒；(frame,id) 升序落位）+
> **RemapClipEvents**（引擎纯函数，`SanitizeClipEvents` 同居）：事件随帧序——
> 插帧后移/删帧随删前缩/换位互换/拖拽段旋转/复制不带事件/整表替换保守清越界
> （此前五路径全不动 events = 语义漂移缺陷随批修）+ TrySave roundtrip 预验补
> events 等值。命名事件/payload → **批⑬ 立项**（2026-10-17，原 v1.1 登记提前
> ——注册表 + 下拉 + 启动期校验，[批文件](../Plans/M8/2026-10-17-b13-anim-event-registry.md)）；
> 无本地撤销（归批⑩ 登记）。
>
> **M8 批⑨ 落地口径（2026-10-16，AnimController 工作台）**：`.controller`
> 三表工作台（参数 ≤8 + 状态词表 + 选中状态出边表，`ControllerAsset` 数据面
> 复用零引擎改动新增）+ 编辑期校验三件（`ControllerStructuralWarnings` 可达
> lint 引擎同源 / exitTime×Loop 跨资产黄字（扫项目 .ani 集，clip 解析
> (guid,hash) 缓存）/ 保存门禁 = ParseControllerJson 判据 + roundtrip 预验）。
> 可视化图维持 ADR-013 挂起；浮动默认（不预挂底部标签组——与 Animation 抢
> 活动标签互踩，实测教训落 `BuiltInPanels.h` 注）。
>
> **M8 批⑩ 落地口径（2026-10-16，精简可视化图——b9 三表版被替换）**：ADR-013
> D6 定形"图管结构 + 检查器管细节"（b9 表单实测不可用，同日改道插队）。交付 =
> 画布（节点=状态/边=transition；ImDrawList 自绘：平移/缩放/F 适配/拖节点/
> 把手拖线建边/边采样命中/右键菜单/双击改名；不可达灰化 + Play 当前态高亮）+
> 选择驱动检查器（边：条件详情 + 同 from 求值序 N/总；节点：改名/入口/出边
> 汇总；未选中：参数表默认折叠）+ 面板本地撤销栈（`SnapshotStack`，容量 50，
> Ctrl+Z/Shift+Z/Y 聚焦内优先；与场景结构轨 Undo 不互通——登记后续统一）+
> 布局随 `.controller` 顶层 `editor.nodes` 持久化（容错读/8px 量化/states 序
> 稳定写出/旧档自动布局 entry BFS）。b9 校验/保存/新建管线与 i18n 全复用。
>
> **M8 批⑪ 落地口径（2026-10-16，any-state 开禁 + 七轮实测修）**：ADR-013 D4
> 修订（触发 = svr-test 实测 ×→受击/死亡扇入手抄成乱麻）。Any 节点（图空间
> 可拖 + 位置随 `editor.nodes` 保留键 `"*"` 持久化，五轮起；右键「删除」=
> 清空全局边——本体 = 建边入口恒在）拖线/右键建 `from:"*"` 全局中断边——
> 求值序 = any 边先于状态边、组内文件序、首条命中即切（编译期稳定前置，无 any
> 档逐位不变）；同态命中 `cid != an.clipId` 守卫天然 no-op（= Unity
> Can-Transition-To-Self 默认关）。B16 自环三入口禁（图切换无重启语义——重启
> 归脚本 Play 同段重播）；B17-1 边锚点改节点边界交点 + 直线边定形（四轮：
> 双向对 = 平行双线）。blend tree / layers / sub-FSM 维持 D4 红线。

## 8. 编辑器扩展性

- 面板/工具经 `EditorModule` 注册表开放（C++ 插件，动态加载 `.ledit` 模块——Luma Plugins 机制裁剪版）；
- **可视化事件树编辑器（yami 式）不在 v1**：其数据格式（指令树 JSON schema）在 06 §11 冻结预留，编辑器本体待 ARPG 品类实际开工前评估（yami 已证明它是"全项目最大成本单点"，roadmap 决策放弃的理由对我们同样成立）。**2026-11-25 注记：拍板永久出局**——不做可视化事件层，游戏逻辑一律 C# 作者路径；06 §11 预留随之关闭。

## 9. 性能面板（F3）与调试体验

- 统计项照抄 yami `main.ts:255-290` 并扩展：FPS/帧时间分解（模拟/渲染/脚本/事件 ms）、可见实体数、活跃实体数（按 Team）、投射物数、粒子数、draw call/批次数、纹理内存、托管分配 B/帧、GC 计数、池水位、事件队列长度。
- 一键场景截图/录帧（`--replay` 回放，03 §12）；Tracy 接入标记 C++/C# 双侧 zone。
- 编辑器自身开销纪律：视口不聚焦时降频渲染；资产缩略图异步生成；**编辑器冷启动 < 2 s** 是验收红线（00 文档）。

## 10. DPI、IME 与本地化

- 高 DPI：SDL3 scale factor + ImGui `style.ScaleAllDimensions`，视口渲染分辨率独立配置（像素风整数缩放）。
- 中文输入：ImGui 输入路径 + 系统 IME（SDL3 文本输入事件，候选窗跟随光标）——编辑器/对话调试通用。
- 编辑器 UI 本地化：字符串表（zh-CN 首发，en 随后；yami 5 语言方案的子集，架构预留）。

> **2026-11-29 修订（[ADR-030](../ADR/ADR-030-EditorUI-v3-Design-Baseline.md) K2，M15 批③，2026-11-30 已实施）**：编辑器字体栈向设计图看齐——macOS = 系统 UI 字体（SFNS，拉丁 / 数字）+ PingFang SC（中文，AssetsV2 按名定位），Windows = 微软雅黑；找不到时回退现有系统 CJK 候选表，再退 `AddFontDefault`。**字号按行高换算**（ImGui 以行高定字号）：行高系数运行时用 stb_truetype 同源度量（实测 PingFang SC Regular **1.400** / SFNS **1.178** / STHeiti 1.000），主 16 / 次 13 字面 → FontSize **22 / 18**（1.92 整数取整；实际字面 15.71 / 12.86，偏差 ≤1.8%），`FramePadding.y` 由行高推导把控件高度拉回 24。**不内嵌字体**——M4 规划 §2.3「中文字体内嵌 OFL 子集」自此关闭；运行时 RmlUi 的 Noto Sans SC（`Engine/Ui/Fonts/`）不动。冷启动实测 **717–736 ms**（< 2 s 红线，§9；[批③](../Plans/M15/2026-11-30-b3-font-stack.md)）。

> **2026-12-01 修订（M15 批⑭，[批文件](../Plans/M15/2026-12-01-b14-font-settings.md)）**：编辑器偏好落地——文件 → 首选项… 模态提供**字体族**（自动 / 指定 `.ttf`·`.ttc`，失败回退系统栈）与**全局缩放**（100% / 125% / 150% / 200%；字体行高、style、控件高与图标同乘，`FontSize = 行高` 不变量保持）。用户级持久化于 `~/.lemon/editor-settings.json` 的 `appearance` 段；v1 启动生效（热切换留 v2）。逐控件字号与任意 px 不开放（对齐 Godot 全局口径）。像素字面扫尾覆盖 shell / Package / AnimController；面板缩放下内容变窄属停靠宽度固有行为。

## 11. 移植对照速查（本册）

| 项 | 源 | 处置 |
|---|---|---|
| IEditorPanel + 面板组织 + ComponentCatalog | Luma `Application/Editor/` | 面板清单与框架移植（MIT） |
| Play 快照沙盒 / 全场景快照器 | MoteurJV `examples/05_editor/main.cpp` | 方案直接借鉴，代码重写（量小）；快照器降级为 Play 沙盒专用（ADR-009） |
| Undo 属性级双轨 + Guid 找回 + 连续合并 | Prowl2D `Prowl.Editor/Core/Undo.cs`（980 行，自有已验证） | 方案移植（§4 主方案），C++ 重写 |
| Prefab 头栏 Apply/Revert/Break + override 高亮 | Prowl2D `Prowl.Editor/Prefabs/PrefabUtility{.Api,.Overrides}.cs`、`Prowl.Runtime/GameObject/PrefabLink.cs` | 方案移植（映射到 ECS PrefabLink，03 §2） |
| 模式栈 / 双指针仲裁 / 放行约定 / 放置状态机 | Editor-RPG2D `EditorsManager.cpp`、`GUIManager.cpp`、`CursorOnMap.cpp` | **代码拷贝改造，文件头注明出处（开放署名）** |
| 自动瓦片 Group+friends | Editor-RPG2D `Tileset.hpp` | 数据结构拷贝 + 坐标表外置数据文件 |
| Tilemap dirty-rect / SpriteAnimator LoopMode | duality `Source/Plugins/Tilemaps/`、`SpriteAnimator` | MIT 拷贝（保留归属注释） |
| F3 统计项清单 | yami `main.ts:255-290` | 统计项照抄（事实清单，非代码） |
| Gizmo/编辑器相机交互 | Looper `editor/gizmo`、Prowl2D S8-S11 交互清单 | 对照实现 |
