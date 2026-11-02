# Lemon 引擎：实现与规划全景梳理

> 一次性梳理快照（2026-10-25 编写，事实截至仓库最后一次提交 **2026-10-18**）。  
> 依据：`docs/EngineDesign/00–09`、`docs/ADR/`、`docs/Plans/`、`docs/DevLog/`、`WIP.md`、git 历史（284 commits）。  
> 定位：给"第一次系统看这个项目"的人一条主线——它为什么长这样、每个系统怎么实现、里程碑为什么这样排。



---

## 0. 十行速览

| 项    | 事实                                                                                                   |
| ---- | ---------------------------------------------------------------------------------------------------- |
| 定位   | 纯 2D 游戏引擎：C++20 + Vulkan 内核 + C# 脚本 + ImGui 编辑器；目标品类 ARPG / 塔防 / 吸血鬼幸存者 / 增量                         |
| 明确不做 | 3D、重物理（无刚体求解器）、联机、可视化事件树（v1）                                                                         |
| 立项   | 2026-09-18 定名 Lemon；前序路线 Prowl2D（纯 C# + OpenGL）归档为"理念/API 蓝本"                                        |
| 首个门  | M0 技术验证 3 周计划、**1 天完成并 GO**（Vulkan / EnTT / CoreCLR 三风险各打一枪）                                         |
| 当前段  | **M8 光照与打磨**（机器面全清，真人组合走查待用户窗口）+ **M8.5 脚本作者路径**（批① 完成）                                              |
| 规模   | 自研代码约 6.5 万行（引擎 3.6 万 + 编辑器 2.9 万），另有约 9.6 万行 vendored 第三方头                                          |
| 回归基线 | engine-tests **35,045** / script-tests **1,979** / ctest 4/4 / 回归 full **26 步** / 金回放三档 mismatches=0 |
| 结构基线 | vtable **60 槽**（尾加纪律，阈值 72）/ 组件 **34 个（id 0–33）** / 系统 **21 个**                                      |
| 性能基线 | bench-mow 15 万实例 107fps；bench-sim 1 万怪 5.10ms/步；压测 A 三跑 91/90/91fps；soak 2h47m 零崩溃                   |
| 文档体系 | EngineDesign（设计基准）/ Plans（批次）/ DevLog（事件流水）/ ADR（推翻决策）/ Reports（快照）/ Manual（用户手册）                    |

---

## 1. 立项：为什么从 Prowl2D 换到 Lemon

### 1.1 前序路线

Prowl2D 是纯 C# fork（Prowl + Silk.NET/OpenGL），M0 渲染地基与编辑器 2D 化已完成、22 个提交。它验证了三件事：图集/合批/排序层是 2D 性能地基；macOS 旧 GL 驱动存在逐 draw 着色器重编译问题；"单测全绿 ≠ 编辑器可用"。

但它有两个天花板：单 C# 语言的性能上限，和 OpenGL 驱动的不可控。目标品类是"万级怪物同屏割草"，这两条都致命。

### 1.2 换道判据

2026-09-18 正式切到 **C++20 + Vulkan 1.3 + C#（.NET 10 / CoreCLR）混合模型**：

- 渲染吞吐交给 C++/Vulkan（实例化 + bindless + 合批）；
- 玩法表达交给 C#（Unity 命名级 API，降低上手成本）；
- 编辑器用 ImGui docking（单人可维护，不碰 Qt/自绘 GUI）；
- 数据全部 JSON + schema + 行程编码（可 diff、单一事实源）。

Prowl2D 不删除，降级为**理念、工作流与 C# API 风格蓝本**（ADR-009）——`GameObject` 正名、`LemonBehaviour` 生命周期、PrefabLink/Undo 双轨、SceneDispatcher 位掩码调度等已验证设计被逐项吸收。

### 1.3 六引擎对标 + 移植分级

设计前对 Luma / yami-rpg-editor / MoteurJV / Editor-RPG2D / Looper / duality / Prowl2D 做了源码级调研，形成 `07-Porting-Matrix.md` 的四级移植纪律：

| 级别          | 含义           | 例                                                   |
| ----------- | ------------ | --------------------------------------------------- |
| A 直接拷贝      | 改命名空间即用，保留版权 | Luma RenderableManager、POD 批键；Editor-RPG2D 模式栈/焦点仲裁 |
| B 改造移植      | 结构保留、实现替换    | Luma 粒子系统（裁 3D、WGSL→GLSL）；Luma 资产管线骨架               |
| C 思想/schema | 重写，源仅作依据     | yami 的 GUID/manifest、场景 RLE、Team 表、存档接口形状           |
| D 对照参考      | 只看不拷         | Looper 的 per-instance SSBO（许可待核实）；rbfx 的 RmlUi 适配   |

合规红线单列：MIT 可拷但必须登记 `THIRD_PARTY.md`；无 LICENSE 的仓库只借思想；yami 默认素材（MIT）可直接作为模板底包并保留声明。

### 1.4 M0：三周计划，一天 GO

| 验证项       | 判据                  | 结果                         |
| --------- | ------------------- | -------------------------- |
| Vulkan 骨架 | 单人 3 周内跑通设备/交换链/三角形 | 当天跑通（Win + macOS MoltenVK） |
| 实例化精灵     | 10 万精灵 ≥60fps       | 270fps（spike 口径）           |
| C# 批量桥    | 每帧开销 <0.5ms @10 万实例 | 开销比约 1.5×，达标               |

三条全绿 → 立项继续，**回退 Prowl2D 的保险解除**。这一步的意义不是"快"，而是把最大的三个技术不确定性在写第一行业务代码之前就消掉了。

---

## 2. 设计原则如何变成工程约束

`00-Executive-Summary.md` 的八条原则不是口号，每条都对应一个可检查的机制：

| 原则                  | 落成的机制                            | 验证方式                                  |
| ------------------- | -------------------------------- | ------------------------------------- |
| 性能是产品的一部分           | 压测 A/B/C 红线；bench 门禁进回归          | bench-mow/sim/survivor/lights + CI 报告 |
| 开箱即用压倒灵活性           | 模板即游戏、默认素材、一键出包                  | `--smoke-template` 机械链 + 真人 10 分钟一局   |
| 热路径 C++、玩法 C#、边界最少化 | 批量 API + 事件队列；禁止逐实体逐帧跨语言         | vtable 槽数/调用预算 + script-tests         |
| 坚决不碰 3D             | 无 3D 数学、无 Z 轴、无骨骼/光照探针           | 代码审查 + 组件目录                           |
| 不做重物理               | 只有查询层 + 运动学 + 分离力                | 无 Box2D 依赖                            |
| 不做联机                | 只做开发者回放（输入流 + 状态哈希）              | 金回放三档                                 |
| 数据驱动 + 可 diff       | JSON schema + RLE；编辑器/运行时/C# 同格式 | roundtrip 单测 + 迁移链                    |
| 单人可维护               | 优先第三方；单文件 ≤2000 行；模块"一个人改得动"     | 依赖登记 + 拆 TU 纪律                        |

---

## 3. 总体架构：怎么实现的

### 3.1 分层（依赖只能向下）

```
编辑器层（C++ / ImGui docking）
  Hierarchy / Inspector / SceneView / GameView / AssetBrowser / Console / Profiler
  Play 沙盒 · Undo 属性双轨 · 模式栈 · 焦点仲裁 · 内容工具
        ↓
脚本层（C# / .NET 10 / CoreCLR）
  Lemon.SDK 门面 · LemonBehaviour · IForEachSystem · 事件订阅
        ↕ 只经"桥"：批量 API + 事件队列 + 生命周期函数表
运行时内核（C++）
  EnTT ECS · 系统管线 · 玩法原语 · 物理查询 · 寻路 · 导演 · 事件 · 场景
        ↓
渲染层
  提取-双缓冲-插值 → 排序 → 合批 → 光照/后处理 → RHI（Vulkan）
        ↓
平台与服务层
  SDL3（窗口/输入）· miniaudio · 资产库（GUID/manifest）· 序列化/存档
```

三条铁律：

1. **Vulkan 零泄漏**：Vulkan/VMA 类型只出现在 `Renderer/RHI/*.cpp` 与渲染实现文件；头文件只暴露自有句柄（`HwTexture`/`HwBuffer`/`ShaderHandle`）。
2. **编辑器不被内核依赖**：`Engine/` 不 include `Editor/`；打包产物只带 `lemon-game`。
3. **单一数据事实源**：场景/资产只有一份 schema，编辑器、运行时、C# SDK 读同一格式。

### 3.2 帧循环：固定步长模拟 + 双缓冲插值渲染

- 模拟固定 **60Hz**（accumulator；一帧最多 3 步，超出追帧弃帧并告警）。
- 模拟线程写双缓冲帧数据（`FrameArena<RenderableTransform>` ×2），渲染线程按 `alpha` 在 S(n-1)/S(n) 间插值。
- 渲染在途 2 帧；alpha 未变时跳过 packet 重建（144Hz 屏省一半）。
- `Time.timeScale` 只作用于模拟步进，不影响渲染插值——升级选卡暂停的刚需。

### 3.3 线程模型

| 线程    | 职责                              |
| ----- | ------------------------------- |
| 主线程   | 窗口/输入、ImGui、非热路径 C# 回调、音频混音回调托管 |
| 模拟线程  | 固定步长 ECS、查询层、寻路、C# 批量与事件派发      |
| 渲染线程  | 插值、剔除、合批、命令录制、提交                |
| 工作窃取池 | `hw_concurrency - 2` 个 worker   |

ECS 并发原则很克制：系统管线整体单线程按依赖序执行，**只有内部循环可并行**（`ParallelFor`，粒度 ≥256）；只允许两类并行系统——逐实体纯函数、分块读写分离。并行段契约写死在 `03 §4`：lambda 内只读快照、只写自己、`thread_local` 累加后按线程号序合并，实体创建/销毁/事件一律"收集意图 → 主线程稳定归并提交"。

### 3.4 C++/C# 边界（全项目最敏感的地方）

- 宿主：`nethost → hostfxr → runtime`，GCHandle 固定委托函数表；C++ 直接调托管对象，热路径无反射。
- **vtable 60 槽，只允许表尾追加**；`LegacyFrozenBytes` 冻结区 + 双侧逐字节镜像 + 判空降级。阈值 72 槽触发拆表（ADR-018 占位）。
- C++ 调 C# 走 **UCO 导出族**（如 `lemon_behaviours_list`、M8.5 的 manifest/attach_ex/field_get/field_set），不占 vtable。
- 三档脚本模型：① 脚本组件（少量复杂逻辑）② 批量系统（中量实体，块级回调）③ 原生系统（万级热路径，C# 只配置/订阅）。
- 事件队列帧末一次 drain；脚本异常在桥边界捕获，红字 + 隔离，连续 60 帧异常自动禁用，**引擎永不因脚本崩**。

### 3.5 数据与确定性

- ECS = EnTT 薄封装（`World` / `EntityHandle` / 组件注册表），业务代码不直接 include EnTT。
- 组件注册表驱动 Inspector、序列化、C# 镜像——**新增组件零编辑器代码**。
- `.scene` = JSON schemaVersion 2（`scripts[]` 多脚本）；地形大数组用 RLE；GUID 引用 + `.meta` + `.meta` 派生的 `manifest.json`。
- 确定性 = 输入快照 + 每系统独立 seeded RNG 子流 + 固定步长 + 稳定排序 → 逐帧状态哈希可重放。**金回放**是跨版本回归的机械证明：旧 `.rpl` 原样放，mismatches=0 才算没破坏语义。

---

## 4. 各子系统实现要点

### 4.1 渲染（`02`）

- **RHI 薄层**：Device/Swapchain/Buffer/Texture/Shader/Pipeline/Sampler + ShaderCache（SHA256 源+宏+阶段）+ 设备丢失重建。运行时下限 Vulkan 1.2（1.3 特性走 core，低版本走 KHR 扩展；1.0/1.1 枚举期拒绝）。
- **bindless**：全局 sampled image 数组 + sampler 数组，纹理注册即得 index，push constant 传 index；2D 合批的前提。
- **合批**：POD 批键（atlas/blend/filter/wrap/layer + 预计算哈希，24B）；排序键 = `SortingLayer → orderTier → 批键 → order(+32768) → 创建序`，稳定排序。
- **两条绘制路径**：A 实例化（共享四边形 + per-instance SSBO 48B，脏区间更新，海量精灵主路径）；B 顶点展开（顶点级效果/地形 chunk 烘焙）。
- **图集**：编辑器一文件一页；packager 烘 `LAT1`（shelf 确定性装箱 + RAW RGBA），运行时 `AtlasStore` 零 PNG 解码。
- **文本**：位图字体 + 位图数字页；M7c 起 TTF→图集离线烘焙（FreeType + 描边 + shelf → `LBF1`），运行时零 FreeType；RmlUi 字体链独立并存。
- **光照**（M8，ADR-019）：三段式 `sceneRT → lightRT → 合成`；Light2D（Global/Point/Spot/SpriteMask × Additive/Screen/Subtract）+ BlobShadow2D；径向 `t=1-d/range, att=t²(3-2t)`；蒙版因子 `rgb×a` 无衰减；blob 走 Point 路径 Subtract 椭圆（零 shader 改动）；关灯整链跳过、逐字节同无光照版。
- **后处理**（M8 批④）：`PostFx` 两壳共用——bloom 双滤波三级 + `fxFinal` 合并式（冲击波 UV 扰动 + bloom 加色 + 色调曲线单 pass）；Low 关链、Med+ 开；关链帧逐位同。

### 4.2 ECS 运行时（`03`）

- `World`（进程级，持资产/JobSystem/桥）→ `Scene`（数据分组）→ 实体池/系统管线/空间哈希/导演。
- 组件目录 34 个，分 Core / Render / Behavior / Gameplay；全部纯数据，行为在系统里。
- 系统管线 21 个（FixedTick 序）：Input → Director → Spawn → AI → Navigation → Separation → Movement → SpatialHashRebuild → Pickup → Hitbox → Trigger → Stat → Animator → ProjectileLifetime → CSharpBatch → AnimGraph → Tween → ScriptEventDispatch → DestroyCommit（Essential）。
- 空间哈希 64px cell，动态层每帧重建（per-cell 并行），静态层增量；查询 API：`OverlapCircle/Box`、`Raycast2D`、`PointQuery`、`Neighbors`；cell 内实体按 id 稳定排序保证命中序确定。
- 物理 = 查询层 + 运动学：地形滑墙钳制、同队分离力（软碰撞）、击退、触发器；**没有刚体求解器**。
- 玩法原语：WaveDirector（组件内联波次表 + 直接出生通道）、Team 关系表（yami schema）、对象池（怪物/弹体/粒子/飘字/掉落，最老者淘汰）、事件队列（帧末派发）。
- 确定性：两阶段销毁（`Destroy()` 入队，Essential 提交）；`ComputeStateHash` 逐帧哈希；回放只做开发者重放。

### 4.3 C# 脚本层（`04`）

- CoreCLR 宿主 + `ScriptLoadContext`；域线程单线程执行，帧序固定：Start/Update（档①）→ 档② 批量 → LateUpdate。
- `LemonBehaviour` 七段生命周期（Awake/OnEnable/Start/Update/LateUpdate/OnDisable/OnDestroy + 触发器/事件）。
- 调度用**位掩码**：注册期反射一次算出 override 集，未 override 的生命周期整类跳过；dense 按 typeId 分桶，同类型委托连续调用。
- 热重载：文件监视 → `dotnet build` → 整域重建（ADR-010；ALC 卸载在本机 .NET 10 实测被 pin，降级为已知限制）→ StateBag 白名单迁移 → 重装配，实测 1.2s。
- SDK 面：`GameObject/Transform/Scene/Input/Time/Events/Assets/Audio/Ui/Fx/Tween/Table/Save/Anim/Lighting/SceneManager` 等 22 个门面文件。
- 明确不对齐 Unity 的地方写进文档：`Update` = 固定 60Hz（≈FixedUpdate）、无协程（async/await + C++ 定时器）、Enter Play 不换域、同实体同类型脚本唯一、`CrossFade` 无姿态混合。

### 4.4 编辑器（`05`）

- 同源双入口：编辑器 = 运行时内核 + ImGui 层；`lemon-game` = 同一内核 + 项目数据（M7a 后 Play 降级为编辑器特权）。
- 面板：核心七件（Hierarchy/Inspector/SceneView/GameView/AssetBrowser/Console/Profiler）+ 按需工具（Animation/AnimController/Audio Mixer/表格浮动编辑器）。
- Play 沙盒：进 Play 前 EditWorld 全量 JSON 快照，PlayWorld 独立；Stop 丢弃重建，零状态泄漏。
- Undo：属性级双轨（before/after PropertyRecord + 结构 action 命令 + 按实体 Guid 找回 + 连续拖拽合并，上限 100，Play 禁用）。
- Inspector：组件注册表反射驱动；数组段可编辑；sprite/clip/anim/audio/rml 资产槽；Prefab 覆盖蓝标 + Apply/Revert/Break。
- 交互三件套（Editor-RPG2D 拷贝改造）：模式栈、GUI 双指针焦点仲裁、"GUI 未占用才轮到场景"。
- 动画创作面（M8 插队系列）：`.ani` 工作台 → `.controller` 可视化图（节点/连线/Any 节点/撤销）→ 帧事件角标 + chips → 事件注册表下拉/校验 → 终态白名单。

### 4.5 资产与发布（`06`）

- 每个资产旁 `.meta`（guid/type/importer/hash）；项目级 `manifest.json`（导入器生成物，gitignore）。
- 引用只存 GUID；`spriteGuid` 是最后一处数字引用收口（M6a）；改名/移位/删 manifest 重开不断链（`--smoke-guid` 三难断言）。
- 导入器：sprite（切片）、atlas（MaxRects/shelf）、audio（`.baked` LBA1）、font（LBF1）、clip/ani/controller、rml/rcss、particles、tileset、curve/data。
- 发布：`lemon-game` + 引擎库闭包 + `dotnet publish --self-contained` + `data/` 直拷 + 音频/图集现烤 + `manifest.pkg.json`；mac/win 双分支。压缩/加密/增量/安装器/Steam 归 M7b。
- 存档：三通道 `slot_0/settings/meta`（LEMONSAV v1，定长头 + 原子写 + `.bak`）；键约定防 schema 僵化。

### 4.6 UI（ADR-008/014）

- v1 是 `RtUi`（8 槽文本/进度条）+ `Cards`（三选一）+ 世界空间 Fx（血条/飘字走 sprite 管线）。
- 触发条件成立后接 RmlUi：`UiSubsystem/UiMount/SdlTextInputHandler`，一屏一 `.rml`，`UIDocument` 场景挂载，L2 默认皮换皮零代码。
- **恒定原则**：世界空间 HUD 永远走 sprite 渲染管线，不进 UI 框架。

### 4.7 场景管理（ADR-017）

- 运行时单 registry，实体带 `SceneMembership`（场景句柄 + DDOL 位）；换场 = 帧边界销毁旧组 + 装入新组。
- `LoadScene`：当帧跑完、下一帧 Essential 换场；三事件 `sceneUnloaded → sceneLoaded → activeSceneChanged` 同步直推。
- `LoadSceneAsync`：Parse → Build（暂存 registry，主世界逐位不动）→ Assets（分帧回收）→ Gate → 激活（单 Essential 窗口原子执行，句柄与同步路径逐位一致）；progress 封顶 0.9、completed 恰一次；玩法分支禁止挂 progress。
- `membership` 不入 ComponentRegistry/StateHash → 换场机制零金回放重录（孪生世界锁步单测 + 跨版本三档 mismatches=0）。

### 4.8 动画（ADR-013）

- 资产三层：`.clip`（帧序列/fps/loop/events）、`.ani`（动画集：段名→clip）、`.controller`（状态机：参数/状态/过渡，`from:"*"` = any-state）。
- 运行时：`Animator2D` 帧号是**纯函数** `min(n-1, time*fps)`（无逐帧累加，回放确定）；换段队列 Play/Queue/CrossFade 纯字段写；`AnimGraphSystem` 读脚本写的参数 → 评估出边 → Play 语义直写切段。
- 语义加固（M8 ⑮）：`terminal` 终态白名单（any 边在终态不命中）、`IsFinished`、facing 8 向（M9）、Play 态热改横幅。
- 帧事件：`.clip events[]` 打点 → `anim-events.tab` 注册表（name→id）→ `Anim.OnFrame` 启动期解析（拼错红字）；id 线上格式不变 = 金回放零重录。

### 4.9 光照与后处理（M8，ADR-019）

原设计是 Luma 式法线 RT 裁剪延迟，2026-10-11 用户拍板改道：像素风素材基本无法线贴图，视觉收益不成立，且 MRT/变体管理成本高。新方案是**光贴图合成 + Light2D 组件模型**（yami 渲染架构 + Unity 组件粒度，实现原创）。法线路径转二阶段触发项，SDF 阴影明确不做。


### 4.10 脚本字段 Inspector 化（M8.5，在建，ADR-020）

目标：C# 脚本的 public 字段像 C++ 组件一样在 Inspector 编辑、随场景持久化、支持 Undo/热重载；资产引用走选择器，不再手填 GUID 低 32 位。

协议 = 三层：**声明**（`[ShowInInspector]` opt-in + `[Range]/[Tooltip]/[Asset]`，仅 public 实例字段，10 种 kind 封闭）/ **元数据**（注册期反射导出 manifest JSON，C++ 按 className 缓存）/ **值**（编辑态 = C++ 影子值袋；Play 态 = 活体实例经 field_get/set）。装载走 `attach_ex`，在 Awake 前落值。通道 = UCO 导出 +4，**vtable 维持 60**。

---

## 5. 规划方法：这套项目是怎么被"管"住的

### 5.1 三层计划体系

| 层 | 文件 | 作用 |
|---|---|---|
| 设计基准 | `EngineDesign/00–09` | 长期活文档；动工前必读对应分册，改设计先改这里 |
| 批次计划 | `Plans/<M>/<date>-bN-slug.md` | 每批一个文件：现状盘点（文件/行号级）→ 变更单 → 出口判据 → 勾销 |
| 事件流水 | `DevLog/YYYY-MM-DD-slug.md` | 只增不改；实测数字、事故、手测轮、归因 |

外加 ADR（推翻既定设计才写，只增不改）、Reports（一次性评审/走查快照）、Manual（用户手册，站点由零依赖 node 生成器构建）。

### 5.2 里程碑制：每个档位都有"出口判据"

不是"做完功能"，而是"通过判据"：

- M0：三条 Go/No-Go；
- M1：bench-mow ≥60fps + CPU ≤4ms + 批数恒定 + 设备丢失恢复；
- M2：1 万怪 ≤8ms + 5 分钟逐帧一致；
- M3：5k 弹 ≤预算 + 毒脚本不崩 + 托管分配硬 0；
- M4：纯编辑器搭场景 + 冷启 <2s + Play 进出 <0.5/0.3s；
- M5：10 分钟完整一局 + 压测 B；
- M6a：用户项目全流程零 C++ 可玩；
- M6b：六屏全 `.rml` + UIDocument；
- M6c：模板全程有声 + 100 并发 ≤0.5ms + 无设备不崩；
- M7a：干净机 `lemon-game` 四屏零 C++ + `git clean` 后可跑；
- M7c：工程卫生 + 场景管理 + 65 项评审修复；
- M8：压测 A 全绿 + 关灯零成本 + soak 2h；
- M8.5：脚本字段 Inspector 全回路 + 零手填 GUID；
- M9：TD 10 波 + 千怪流场 ≤2ms。

### 5.3 批次制：小步、可验收、可回滚

- 每批 ≤2k 行或 ≤3 天；批文件开工前写到"文件/行级变更单"。
- 状态机：`planned → in-progress → done（日期）`；完工在文内勾销，数字进 DevLog。
- **机器面 / 真人面分开记账**：大量批次标"机器面 ✅ / 真人走查 = 用户窗口"。里程碑不因机器绿就宣布收官——这是 Prowl2D "单测全绿 ≠ 可用"教训的制度化。

### 5.4 重排留痕：不删史，只加映射

路线图改了五次，每次都在 `08` 文首加注记 + 写 DevLog + 明确"历史文件中'挂 M6'按此映射读取"。旧文档不改写，避免引用断链和史实失真。

### 5.5 验证金字塔

| 层 | 规模/手段 | 作用 |
|---|---|---|
| 单元测试 | 35,045 checks | 数学/池/哈希/序列化/系统管线/确定性 |
| 脚本测试 | 1,979 checks | C# 桥/布局/blit/事件/场景 SDK/字段协议 |
| ctest | 4/4 | 构建级集成 |
| 回归 full | 26 步 | smoke 族（编辑器/模板/动画/光照/FX/UI/GUID/场景）+ bench 门禁 |
| 金回放 | 三档 mismatches=0 | 跨版本语义不变的机械证明 |
| 压测 | bench-mow/sim/survivor/lights + 压测 A | 性能红线 |
| 真人走查 | 每段一次组合验收 | 观感/工作流/手感 |

关键纪律：**任何改动都跑同一套门禁**；新功能必须进回归步，否则不算交付。

### 5.6 范围与风险控制

- **砍单顺序**（按序砍，砍前记录 ADR）：可视化事件树 → 光照/SDF（后改由 ADR-019 治理）→ incremental 模板 → 运行时 UI 升级（已转正）→ Play 中回写 → macOS 正式支持 → C++ 插件 → LoadScene（已转正）。
- **不砍清单**：Vulkan 内核、C# 混合模型、合批性能红线、开箱模板、GUID 资产管线。
- **风险台账** 8 条（Vulkan 学习曲线、MoltenVK 差异、C# 桥开销、范围蔓延、ImGui DPI/IME、素材、格式返工、Luma 耦合）。
- **架构债登记**：只登记不修码，每条写触发条件（如 vtable ≥72 才拆表、bindless 槽逼近 2/3 才改装箱、soak 前才检查哈希耗时）。触发才立项，避免"预防性重构"。

---

## 6. 时间线与五次重排

| 日期 | 事件 | 结果/判据 |
|---|---|---|
| 09-18 | M0 GO；同日 M1 渲染内核收官 | 15 万实例 107fps、GPU 1.52ms、批数恒 4 |
| 09-19 | M2 ECS + M3 C# 脚本层同日落地 | 1 万怪 5.10ms；C# 净时比 1.43×；托管分配 0 |
| 09-20 | M4 编辑器 v1（+M4.6 可用性加固） | 七面板、Play 沙盒、热重载 1.2s、冷启 367ms |
| 09-21 | M4.7 编辑器 UI 精美化 | overlay 修复、主题 token、16 图标、拖拽 v2 |
| 09-22–23 | M5 玩法 + vs-survivor 模板 | 10 分钟一局；bench-survivor 28→86fps |
| **09-24** | **重排①**：M6 拆 M6a/M6b/M6c | 通用件前置；`demo/svr-test` 幸存者游戏并行开工 |
| 09-28 | RmlUi 触发条件成立（ADR-014） | 富排版 + 文本输入；UI 线正式排期 |
| **09-29** | **重排②**：UI 独立 M6b、音频 M6c、TD M6d | M6a 三线并进观感混乱，拆线 |
| **09-30** | **重排③**：Windows/出包优先 | TD→M9；M7 拆 a（运行时+出包）/b（发行侧）；音频先于出包 |
| 10-01 | M6c 音频收官 | 100 并发 0.0092ms；无设备不崩 |
| 10-07 | M7a 全闭；**重排④**：M7b 后移、新增 M7c | 干净机四屏零 C++；引擎/编辑器功能优先 |
| 10-08–09 | ADR-017 场景管理 + LoadSceneAsync | 单 registry + membership；异步分帧 + 原子激活 |
| 10-10 | M7c 收官 | i18n 605 key；65 项评审修复（Flee 12.6×） |
| 10-11 | M8 开工；**光照改道 ADR-019** | 法线 RT → 光贴图 + Light2D 组件 |
| 10-12–14 | 压测 A + soak；#R1 归因 → Windows 反证 → 环境豁免 | 三跑 91/90/91；2h47m 零崩溃；mac SkyLight 行为 |
| **10-14** | **立项 M8.5**（脚本作者路径） | 前置 M9；新建脚本小件同日落地 |
| 10-16–17 | 动画创作面插队 ⑨–⑮ | 状态机图、any-state、帧事件注册表、终态 |
| 10-18 | ADR-020 + M8.5 批① | UCO +4、vtable 60、金回放零重录 |

五次重排的共同逻辑：**先让真实消费者跑起来，再补引擎**。不是按"引擎完整性"排期，而是按"哪个功能在堵真实游戏/出包"排期。

---

## 7. 当前状态与下一步

### 7.1 已完成（机器面）

- M0–M7c 全部收官（含 M4.6/4.7/4.8、M7a）。
- M8：批⓪–⑥ + 插队 ⑧–⑮ 机器面全过；文档站 14 页可导航；压测 A/soak 收口。
- M8.5：批⓪ 协议 ADR-020、批① 通道底座（manifest/attach_ex/get/set + SDK attribute 族）。

### 7.2 未闭环

| 项 | 状态 | 下一步 |
|---|---|---|
| M8 真人组合走查 | 待用户窗口 | 基于 Manual 动画章 + vs-survivor 模板走一遍；过 = M8 收口 |
| M8 文档站收官 | 批⑦ in-progress | 等 M8 走查 gate |
| M8.5 批② | 未开工 | 影子值袋 + `scripts[].fields` 序列化 + 装载接线 |
| M8.5 批③–⑥ | 未开工 | Inspector 编辑面 → AssetRef 选择器 → 消费迁移/热重载保值 → TD 预演 |
| M9 | 未开工 | Tilemap/自动瓦片/FlowField/A*/摆塔 + TD 模板 + 图鉴 + ⑮b facing |
| M7b | 后移 | Steam/云档/成就/安装器/资源校验 |
| Windows 真机 GPU 轮 | 待窗口 | #M4 批量纹理上传三态对比 + W5 |

### 7.3 开放风险

- vtable 60/72，余量 12；再加速率型 API 会逼近拆表阈值。
- `#L34` Assets↔Renderer 头文件依赖、`#L39` World 通道聚合 hub，均"登记不修，触发再动"。
- macOS soak 的 +44.5MB/h 已判环境豁免（Windows 反证零斜率），但 Apple 侧根因未挖（可选）。
- M9 是下一个大段，Tilemap/寻路/放置状态机都是新代码面，尚无机器面证据。

---

## 8. 这套做法的可复用经验

1. **先打风险，再写功能**：M0 一天换掉了三个"可能推翻路线"的不确定性，比任何架构文档都值钱。
2. **每个里程碑必须有 GUI 级产物**：库绿不等于能用；"单测全绿 ≠ 编辑器可用"是前序路线用真实事故换来的。
3. **金回放是跨版本回归的硬通货**：尾加字段、零重录、mismatches=0，把"没破坏语义"从口头承诺变成机械证明。
4. **机器面与真人面分开记账**：不拿机器绿冒充验收；走查窗口是排期的一等公民。
5. **重排不可怕，失忆才可怕**：每次重排写清动因 + 旧名映射，历史文档不改写。
6. **架构债用触发条件管理**：登记 + 阈值 + 触发才立项，避免"预防性重构"吃掉单人产能。
7. **性能结论必须带 bench 和门禁**：没有数字的性能优化不算完成；门禁进回归，回退即红。
8. **环境问题要反证**：mac 泄漏用 Windows 同构零斜率反证，才敢判"引擎无泄漏"。

---

## 9. 阅读入口（按目的）

| 想了解 | 先读 |
|---|---|
| 全局定位与原则 | `EngineDesign/00-Executive-Summary.md` |
| 架构/帧循环/选型 | `EngineDesign/01-Architecture-Overview.md` |
| 当前进度与出口判据 | `EngineDesign/08-Development-Roadmap.md` §0 + `WIP.md` |
| 最近在做什么 | `Plans/M8/M8.md`、`Plans/M8.5/M8.5.md` |
| 为什么改设计 | `ADR/`（尤其 017/019/020） |
| 实测数字与事故 | `DevLog/`（按日期） |
| 怎么用引擎做游戏 | `Manual/01-intro.md` 起 14 页 |
| 测试怎么跑 | `EngineDesign/09-Testing.md` + `Editor-Manual-Test-Guide.md` |
