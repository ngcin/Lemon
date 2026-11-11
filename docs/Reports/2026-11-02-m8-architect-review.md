# M8 架构评审收口报告（2026-11-02）

> **评审对象**：Lemon M8 全区间增量（git diff `cfcf64a..fb8e42c`，cfcf64a = M7c 批⑫ 段收官，fb8e42c = M8 批⑭ 样本+手册+模板收尾）。
> **评审方式**：九个评审域并行代码评审 → medium/high 发现逐条送独立复核（三态：已复核成立 / 复核未成立 / 未复核低危）→ 首席架构师去重合并、排序、总评收口。
> **本次收口纪律**：只读代码与既有文档，仅新建本报告一个文件；对关键发现位置做了抽查（见 §2），未改动任何其他文件。

---

## 1. 执行摘要

**总结论**：M8 交割的功能面质量整体过硬，架构层面没有结构性失守。光照合成链（三段式光贴图 + 三桶固定绘序 + RT 生命周期纪律）与动画系列（两段编译 + 快照/冻结生命周期 + any/终态规则）两大设计均与 ADR-019 / ADR-013 / 02·03·04 分册逐条对得上，"游戏壳/编辑器壳同件镜像、无第三套实现"的纪律在 GameView 三分支与 ViewportRenderer 的逐段同构中被真实执行；硬纪律（RHI.h 全 `void*` 不透明句柄、零新 vtable 槽、`lemon::` 命名、依赖向下、C++/C# 边界两通道）九域全部核对通过。发现的问题集中在**跨批次集成缝**与**守卫密度不一**两类局部缺陷，无架构级失守。

**Top 风险（按修的紧迫度）**：

1. **F1（high，唯一）**：`RemapClipEvents` 重建事件只携带 frame/id，丢弃 `val/hasVal`——任何帧序操作（插帧/删帧/换位/拖拽/复制）后保存，打点数值载荷从 .clip 静默永久消失，设计好的 roundtrip 预验防线天然放行（比较的是已丢数据的自身）。两域独立发现、独立复核均成立。
2. **F2 + F3（medium ×2，同一判据族）**：帧事件边沿判据 `f != an.curFrame` 的两个丢事件缺口——帧 0 打点在"挂载即播"和"从单帧 Idle 段切入新段"两类场景被吞（Once 段永不补发）；一 tick 跨多帧时中间帧打点静默丢失。⑬c 的 val 载荷语义（force/伤害类打点）使这两条从"边角"升级为 gameplay 正确性缺口。
3. **F4（medium）**：Blob24 写出侧无 `\0` 钳制的越界读面——读侧刚修，写侧仍依赖全链路约定，C# `Meta.Tag` 整写是公开可达的打破口。
4. **F5 + F8（medium ×2，同一模式）**：Play 只读纪律在两个面板被手势/右键路径打穿——这是 M8 编辑器代码里值得警惕的**系统性模式**（同函数内守卫密度不一），而非孤立笔误。
5. **F11 + F12（medium ×2）**：测试防线两缺口——any 边先评/终态白名单这两条 M8 核心运行时语义只有"平行模拟"防护；HiDPI 追修无任何机器防回归位，恢复修复前代码回归仍全绿，触碰"每修必有机器检查"铁律。

**唯一被复核推翻的发现**（F15，光照域 OrderTierOf 负序位域截断）：复核员以编译运行的最小程序实测 `-32768 >> 12 = -8`（非 -32），全 int16 域扫描 tier ∈ [8,23]，无负值无截断，"绘制序反转"链条前提不存在。光照域因此零实质正确性缺陷收口。

---

## 2. 门禁基线

| 门禁项 | 结果 | 来源与口径 |
|---|---|---|
| M8 改动盘点 | `git diff cfcf64a..fb8e42c` 共 **391 个文件**（C++/C#/shader/脚本 134 个），九域覆盖全部功能代码文件 | 评审工作流记录；**本次收口独立复核**：`git diff --stat cfcf64a..fb8e42c` = `391 files changed, 18225 insertions(+), 633 deletions(-)`，两端 commit 经 `git log` 确认为 M7c 收官 → M8 批⑭ |
| 增量构建 | `cmake --build build/mac` 退出码 **0** | 评审工作流记录（如实引用）；本次收口为只读，未复跑 |
| ctest | `ctest --test-dir build/mac` 退出码 **0**（engine-tests / imgui-isolation / script-tests / pkg-pe-selftest 四项） | 评审工作流记录（如实引用）；本次收口为只读，未复跑 |

**本次收口抽查**（为合并与排序所做的位置核实，均实读）：`Engine/Assets/AnimAsset.h:125`（F1 丢载荷模板）、`Engine/Systems/Systems.cpp:1242-1255`（F2/F3 边沿判据与 payload[1]=val）、`Engine/Renderer/Renderable.h:42-45`（F15，注释"int16 order → 0..31"实际全域 8..23）、`Engine/Serialization/SceneArchive.cpp:145-146`（F4 写出侧，注释自认"定长 \0 结尾"约定）。

---

## 3. 发现清单

三态说明：**已复核成立** = 送独立复核且证据链成立；**复核未成立** = 独立复核推翻，保留条目以留痕；**未复核低危** = low 档未送复核，按原证据收录。共 44 条 = 九域 46 条去重合并 2 组同根因（F1、F2）。

### 3.1 High（已复核成立）

| 编号 | 严重度 | 三态 | 位置 | 问题 | 建议 |
|---|---|---|---|---|---|
| **F1** | **high** | 已复核成立 | `Lemon/Engine/Assets/AnimAsset.h:125` | RemapClipEvents 重建事件只携带 frame/id，丢弃 val/hasVal——插帧/删帧/换位/拖拽/复制任一帧序操作后保存，打点数值载荷从 .clip 静默永久消失；roundtrip 预验与保存消息防线均放行；val 经 EventPacket.payload[1] 送达 C#（force 类打点变 0）。〔合并来源：动画资产与运行时 + 剪辑面板与帧事件，两域独立发现、独立复核均成立〕 | 改为拷贝整个 ClipEventEdit 再覆盖 frame（`ClipEventEdit r = e; r.frame=(uint32_t)nf;`），补带 val 事件经 remap 存留的往返单测 |

### 3.2 Medium（已复核成立，按架构影响排序）

| 编号 | 严重度 | 三态 | 位置 | 问题 | 建议 |
|---|---|---|---|---|---|
| **F2** | medium | 已复核成立 | `Lemon/Engine/Systems/Systems.cpp:1242` | 「进入帧 0」打点在两类场景被 curFrame 判据吞掉：新实体首帧（curFrame 默认 0）、从 curFrame==0 的源段（典型单帧 Idle）切入新段——三条切段路径（SDK Play/引擎队列/图切换）均不清 curFrame，Once 段被吞的帧 0 打点永不补发；触发与否依赖切换前历史。〔合并来源：动画资产与运行时 + C#脚本边界〕 | 全部切段路径统一置 curFrame=0xFFFF 哨兵（或引入段起点边沿位），使新段首帧必发 |
| **F3** | medium | 已复核成立 | `Lemon/Engine/Systems/Systems.cpp:1244` | 帧事件分发只匹配「落点帧」，一 tick 跨多帧（speed>1、fps>tick 率）时中间帧打点静默丢失；⑬c 语义下丢一帧打点 = 丢一次伤害/手感判定；03 §8.1 对跳帧取舍无声明 | 以 (curFrame, f] 区间枚举补发（回绕取区间并集）；至少文档声明取舍并给 lint 提示 |
| **F4** | medium | 已复核成立 | `Lemon/Engine/Serialization/SceneArchive.cpp:146` | Blob24 写出侧无 \0 钳制，`std::string(comp+f.offset)` 依赖「24 字节内必有 \0」——C# `Meta.Tag` 公开 fixed byte[24] 整写（官方推荐用法）填满即存档期越界读 UB；读侧三链路已修、写侧与 GameEntry 裸 snprintf 点表明清单在腐化 | WriteField Blob24 分支改 `strnlen(comp+f.offset, 24)` 钳制（一处覆盖所有写入链路） |
| **F5** | medium | 已复核成立 | `Lemon/Editor/Panels/AnimControllerPanel.cpp:1378` | Play 只读态经「待点建边」会话穿透修改编辑态：右键新建出边（待点模式）→ 点画布外 Play（会话不取消）→ Play 态点画布节点即真实建边（PushUndo+落库+dirty）；未落盘可撤销，但只读语义被打穿 | 拖线收尾块加 `!ro` 门禁（ro 时直接清会话），补「Play 态待点会话被清除」冒烟断言 |
| **F6** | medium | 已复核成立 | `Lemon/Editor/Panels/AnimControllerPanel.cpp:1376` | 待点建边会话跨帧悬置失管：画布外点击不取消（B5 遗留），DeleteState 不清 edgeDragFrom_ 致源下标漂移——悬置期间删状态后幽灵线从错误节点出发、建边 from 错误状态 | 帧内检测画布外左键即取消；DeleteState 按 selState_ 同款规则补偿或直接清会话 |
| **F7** | medium | 已复核成立 | `Lemon/Editor/Panels/AnimControllerPanel.cpp:420` | DeleteState 无末态守卫，states 可删空，档案落入必拒保存形态且报错为解析器内部措辞（「缺 states[]」）无修复指引——用户会卡死在保存失败（B6 旧账未收口） | states.size()==1 时拦截（tooltip 说明），或保存报错给编辑器侧可行动措辞 |
| **F8** | medium | 已复核成立 | `Lemon/Editor/Panels/AnimationPanel.cpp:2424` | Play 只读纪律被事件 chips 右键菜单打穿（同函数 × 钮有守卫、胶片带整块 disable，唯独右键裸奔）：ro 态可改内存编辑态、删打点，甚至 Play 中写盘 anim-events.tab 后撞冻结门得到与事实相反的「装载拒」红字 | 右键菜单套 BeginDisabled(ro)（与 × 钮同口径）；CreateAnimEvent 入口加 Playing() 拒绝 |
| **F9** | medium | 已复核成立 | `Lemon/Editor/Panels/AnimControllerPanel.cpp:882` | 拖动条件阈值/参数默认值期间每帧触发全项目跨资产 lint 重扫——MarkDirty 无差别置 lintDirty_，数值变更不改变 lint 判据集却引发每帧全项目 .ani 读盘+JSON 解析（B7 登记未收口，拖动卡顿真实可感） | lintDirty_ 只由结构变更置位；或 clipLoop 缓存提为面板成员按 (guid,hash) 常驻 |
| **F10** | medium | 已复核成立 | `Lemon/Engine/Systems/Systems.cpp:1346` | AnimGraphSystem 每实体每 tick 走 clipId→段名→下标的字符串反查链（NameOfClip 值匹配线性扫描 + StateIndex 线性比较），万级实体 60fps ≈ 每秒百万级字符串操作。复核校准：反查是 ADR-013 有意取舍（clipId 唯一真源），03 §8.2 内部两句有字面张力，属可优化热路径而非违诺，medium 下限 | RegisterSet 平行维护 clipId→段名 map，或编译期建 (setId,states) 的 clipId→下标直映射 |
| **F11** | medium | 已复核成立 | `Lemon/tests/engine/EditorTests.cpp:1054` | any 边先评（批⑪）与终态白名单守卫（批⑮a）两条 M8 核心运行时语义无真 AnimGraphSystem 系统级测试——机器防线全部是手写 lambda 复刻实现的「表级模拟」（重构不红），唯一真系统验收场 anytest 探针在 demo 样例里不进任何自动链 | GameplayTests 加 InstallDefaultSystems+Step 驱动的 any/terminal 用例（约 30 行），或把探针搬进 TestScript.cs 挂入 script-tests |
| **F12** | medium | 已复核成立 | `Lemon/tools/editor-regression.sh:14` | 批⑧ HiDPI「界面双重放大」追修无机器防回归位——回归全步 `export LEMON_NO_HIGHDPI=1` 旁路 HiDPI 路径，恢复修复前代码回归仍全绿，只有 4K/Retina 真人可察；对照 B1/B2/B3 三个已修问题全有 smoke 位 | 回归加一步不设 LEMON_NO_HIGHDPI 的 headless 冒烟：断言交换链尺寸=逻辑分辨率×密度（或 ApplyScale 后 style/字体设计值断言） |
| **F13** | medium | 已复核成立 | `Lemon/Editor/Panels/InspectorPanel.cpp:664` | i18n 键改名漏改语言包：代码消费 `insp.clipset_none`，en/zh-CN 仍只定义 `insp.animset_none`（已成死键）——动画集槽『无集』项双语言显示裸键名+每会话一条 WARN；check_alignment.py 只校验两语言互相对齐，拦不住代码消费侧漏改 | 代码键回改，或两语言包补 clipset_none 键；考虑给对齐脚本加「代码消费键必须存在」检查 |
| **F14** | medium | 已复核成立 | `Lemon/Editor/App/EditorAppChrome.cpp:1002` | 新建脚本双通道行为分叉：菜单旧模态对 GameMain 注册行前插且无同名短名查重，Inspector 新流尾插且查重——旧通道可制造「脚本建了、编译过了、挂不上且仅一行 error」的困惑路径；前插与 typeId 稳定契约相悖。复核校准：SDK Register 按裸类名拒重兜底，无注册表双 slot，实际危害为可维护性债+弱反馈体验 | 菜单项改走 CreateNewScript 同一落点（或 AddBehaviourScript 改尾插+补短名查重），收敛单实现 |

### 3.3 复核未成立（已排除，保留留痕）

| 编号 | 严重度 | 三态 | 位置 | 问题（原判） | 复核结论 |
|---|---|---|---|---|---|
| **F15** | ~~medium~~（原判） | **复核未成立** | `Lemon/Engine/Renderer/Renderable.h:43-45` | （原判）OrderTierOf 对 int16 负序大值产生负 tier，被 6 位位域截断成 48..58，跨批绘制序反转 | **不成立**：复核员以 `c++ -std=c++20 -O2` 编译运行最小程序实测 `-32768>>12 = -8`（原发现误算为 -32，-32 对应 >>10）；对 int16 全域扫描 orderTier ∈ [8,23]，全部非负、落在 6 位位域内，无截断；负序 tier 8..15 < 正序 16..23，「负序背景整批垫底」语义方向正确，与注释一致。仅注释「→ 0..31」描述位域容量而非实际可达域（无行为影响）。光照域据此零实质正确性缺陷收口 |

### 3.4 Low（已复核成立）

| 编号 | 严重度 | 三态 | 位置 | 问题 | 建议 |
|---|---|---|---|---|---|
| **F16** | low | 已复核成立（由 medium 校准降档） | `Lemon/Engine/Assets/AnimEventRegistry.cpp:150` | 原报「C# 域线程写 queried 与主线程 lint 读数据竞争 UB」被复核推翻：DomainManager 全部执行通道为「投递命令+Done.Wait()」同步栅栏，读写经 OS 级栅栏互斥，无锁是设计而非竞争。成立的一半：头注「Play 期只读」与 SDK「未命中不缓存重试桥」实现相悖（口径失实，无运行时后果） | 头注释口径改为「Play 期写入仅经域线程栅栏窗口，与主线程读互斥」 |

### 3.5 Low（未复核低危，28 条，按类别排）

正确性：

| 编号 | 严重度 | 三态 | 位置 | 问题 | 建议 |
|---|---|---|---|---|---|
| F17 | low | 未复核低危 | `Lemon/Engine/Renderer/LightCompositor.cpp:75` | Global 灯 ambient 只钳上界不钳下界，负 intensity 经 C# 整写通道产生负 clearColor（UNORM saturate 成黑，失去防御） | 钳制改三向 max(0,min(1,·)) 或 CPU 侧先钳 intensity≥0 |
| F18 | low | 未复核低危 | `Lemon/Engine/Renderer/Renderable.cpp:413` | ExtractBlobs 视口剔除不考虑 offsetY（渲染位置=posY+offsetY），大偏移 blob 在视口边缘误剔后闪现/消失 | 剔除 Y 界补 \|offsetY\|，与 FillBlobInstance 渲染位置对齐 |
| F19 | low | 未复核低危 | `Lemon/Engine/Assets/AssetTypes.cpp:61` | HexToGuid 对超 16 位 hex 串静默取前 16 位放行——#88 只堵短串，长串以截断值通过校验，告警误指「悬空/缺失」 | 循环后补 `if (*p) return 0;` 拒超长，与短串对称 |
| F20 | low | 未复核低危 | `Lemon/Engine/ECS/ClipTable.cpp:13` | Add 只拦 fps<=0，非有限值（手写档 "fps":1e999 → inf）放行，帧映射 inf 积浮点→无符号转换为 UB，表现静默卡末帧 | 钳位改 `fps>0 && isfinite(fps)`，NaN 一并覆盖 |
| F21 | low | 未复核低危 | `Lemon/Engine/Scripting/dotnet/Lemon.SDK/NativeApi.cs:537` | 事件名上限两侧 off-by-one（桥缓冲 63 字节 vs 引擎接受 64）：恰 64 字节合法注册名从 C# 永远解析失败且报错误导性红字；截断前缀与短名碰撞时静默错绑 | 两侧统一上限（ValidAnimEventName 收 63 或桥缓冲扩 65） |
| F22 | low | 未复核低危 | `Lemon/Engine/Entry/GameEntry.cpp:1175` | 冒烟采样坐标负浮点→uint32 转换 UB（世界坐标出视口时），实践被 x>=pw 检查兜住但 UBSan 即红 | 先 floorf+落界钳制（clamp(lroundf,0,pw-1)），消除 UB 面 |
| F23 | low | 未复核低危 | `Lemon/Editor/Panels/AnimationPanel.cpp:2390` | DrawEventRow 循环内删除事件后本帧继续按删除前 cap 访问，尾部 operator[] 越界读（渲染一帧幽灵 chip） | 删除后 break 出本帧循环，或循环条件用动态上界 |
| F24 | low | 未复核低危 | `Lemon/Editor/Panels/ViewportPanels.cpp:858` | BlobShadow2D 椭圆虚框不滤 opacity≤0（渲染侧 opacity 归零即不存在；同函数 Light2D gizmo 滤了启用位）——不对称 | 画虚框前补 `bs->opacity > 0.0f` 同判 |
| F25 | low | 未复核低危 | `Lemon/Engine/Assets/ControllerAsset.cpp:55` | AppendFloat 用 %g（6 位有效）序列化 float，与 roundtrip 严格 == 组合对高精度值拒保存（|v|≥10⁴ 两位小数或手写 7 位小数），方向 fail-safe | 非整值路径改 %.9g，一并覆盖 AnimAsset 同款函数 |
| F26 | low | 未复核低危 | `Lemon/Editor/Panels/AnimControllerPanel.cpp:1515` | 键捕获声明与消费能力不对齐形成快捷键死区：坏档态/Play 态 keysFocused_ 照常置位使全局 Del/Ctrl+Z 让位，但面板两态均不消费任何键 | keysFocused_ 置位加 `edit_.ok && !Playing()` 条件 |
| F27 | low | 未复核低危 | `Lemon/Editor/Panels/AnimationPanel.cpp:310` | 帧序操作增删改 events 却不置 lintDirty_，反向 lint 聚合陈旧直至下次 Rescan/事件编辑 | 五处 remap 调用点与 SanitizeClipEvents 统一补 lintDirty_ |
| F28 | low | 未复核低危 | `Lemon/Editor/Panels/AnimControllerPanel.cpp:766` | 控制器面板跨资产黄字只随本面板结构变更重算，面板打开期间外部 .ani/.clip 改动不触发，warnings_ 陈旧 | 仿 AnimEventTableStamp 加项目 .ani 集 hash 组合戳（比对零 IO） |
| F29 | low | 未复核低危 | `Lemon/Editor/Panels/InspectorPanel.cpp:1627` | 新建脚本 GameMain.cs 注册行写回无失败检查+类名校验不拦 C# 关键字——两类失败都伪装成「15s 挂载超时（编译失败？）」误导排障 | 写回后检查流状态失败点名 GameMain.cs；校验链补关键字黑名单 |

性能：

| 编号 | 严重度 | 三态 | 位置 | 问题 | 建议 |
|---|---|---|---|---|---|
| F30 | low | 未复核低危 | `Lemon/Engine/Renderer/LightBatcher.cpp:61` | EnsureCapacity 的 WaitIdle+DestroyBuffer 挂在每帧可达的 Bake 路径（公共 API 超量输入即命令录制期全帧停顿；当前预算 128≤初始 256 恒不触发） | Bake 入口对超预算断言/截断，扩容仅留 Init/recreate 路径 |
| F31 | low | 未复核低危 | `Lemon/Engine/Renderer/PostFx.cpp:154` | 游戏壳窗口拖拽 resize 期间 PostFx 四 RT+光照两 RT 逐帧 WaitIdle+重建，无编辑器侧已有的三帧停稳节流（#98 先例） | kRtStableFrames 同款停稳计数上移游戏壳 resize 路径 |

可维护性：

| 编号 | 严重度 | 三态 | 位置 | 问题 | 建议 |
|---|---|---|---|---|---|
| F32 | low | 未复核低危 | `Lemon/Engine/Renderer/RmlUiBackend.cpp:61` | rhi::Format→VkFormat 三份手工映射复制件（RHI/RmlUi/ImGui），M8 已实际付过三处同步成本，ImGuiBackend 消费侧无 Undefined 防御（漏补=静默坏格式进管线） | 经 VulkanInterop 豁免口暴露单一映射，或 ImGuiBackend 补 Undefined 检查 |
| F33 | low | 未复核低危 | `Lemon/Engine/Assets/PlayCaches.cpp:107` | 动画集（.ani）登记缺低 32 位碰撞告警（clip/controller 均有），集碰撞时两集段静默混合且无日志——防御纪律三缺一 | AnimSet 循环加 seenSetIds 同款去重告警 |
| F34 | low | 未复核低危 | `Lemon/Engine/Assets/AnimAsset.cpp:252` | SanitizeClipEvents 契约注释仍称「事件无 UI 编辑入口（作者面=手写/表驱动）」，与批⑫/⑬ 后的胶片带打点+编辑模态现状失实 | 更新两处注释为现状 |
| F35 | low | 未复核低危 | `Lemon/Engine/Entry/GameEntry.cpp:1608` | 渲染三分支豁免段收尾代码逐字重复（叠加编辑器同构共四份相似块），改豁免段排布漏改任一份即两壳行为分叉 | 游戏壳提炼「FX 终段+豁免段+UI 收尾」lambda；编辑器侧注释互指对齐点 |
| F36 | low | 未复核低危 | `Lemon/Engine/Scripting/dotnet/Lemon.SDK/GameObject.cs:181` | LemonBehaviour.OnFrame 单参版在行为体构造器内调用必 NRE（gameObject 构造后才赋值），后果是实例挂载失败整脚本哑火 | 单参版加 null 守卫（红字+no-op）或 XML doc 标注「仅 Awake 及之后」 |
| F37 | low | 未复核低危 | `Lemon/Engine/Scripting/dotnet/Lemon.Entry/DomainManager.cs:107` | 换域/卸载/热重载三处 Reset 清单逐字重复（历史上已两次因遗漏 pin 旧 ALC），新增静态表面忘同步一处即 ALC 泄漏复发 | 提取单点 ResetManagedStatics() 供三处共用 |
| F38 | low | 未复核低危 | `Lemon/docs/EngineDesign/04-CSharp-Scripting.md:344` | 04 分册 native 函数表清单停更于 M6c：批⑬ animEventIdByName 第 60 槽、AnimEvents 门面、Anim.OnFrame/IsFinished 均未进「动工前必读」分册 | 批⑬/⑮b/c 的槽位与 SDK API 面补进 04 清单 |
| F39 | low | 未复核低危 | `Lemon/Editor/Panels/AnimControllerPanel.cpp:1420` | 先前评审 P3 四项打包确认未收口：换档残留保存消息（B9）、Play 高亮只亮第一个实体无口径注释（B13）、bool 条件算子 UI 恒显 "==" 与档面真实 op 不符（B14）、画布提示缺 Del 键说明（B10 后半） | 随下一打磨批合并处理 |
| F40 | low | 未复核低危 | `Lemon/Editor/Panels/AnimationPanel.cpp:345` | 帧编辑与帧事件编辑全程无撤销（误删帧连带事件随删不可恢复），与 AnimControllerPanel 的面板本地撤销栈形成能力落差；05-Editor 登记与交付错位 | 复用 SnapshotStack 模式补面板本地撤销（按 05 排期） |
| F41 | low | 未复核低危 | `Lemon/Editor/App/EditorAppBench.cpp:161` | 两个 bench 灯场播种函数逐字重复（含 kBlendColors 常量表两份），同构只靠注释维持，单侧改参即基准形态静默分叉 | 提取共享灯场播种函数 |

测试防线 / 可移植性：

| 编号 | 严重度 | 三态 | 位置 | 问题 | 建议 |
|---|---|---|---|---|---|
| F42 | low | 未复核低危 | `Lemon/Engine/Entry/GameEntry.cpp:1004` | --smoke-light 未钉起始质量档（默认 High 即 fxChain=true），关灯段实际走 FX 链分支，「关灯零成本」机器证全程混入 FX 成本且多处「关灯原路径」注释失实 | 装配段补 `if (smokeLight) quality.SetTier(Low)`（与 smokeFx 同款），同步修注释 |
| F43 | low | 未复核低危 | `Lemon/tools/ci-daily.sh:41` | 大写 `Tools/` 调用小写 `tools/` 实际目录——大小写敏感文件系统（APFS case-sensitive / Linux CI）上 ci-daily 首步即失败 | 改小写 tools/editor-regression.sh，一并修 09-Testing.md:550 |
| F44 | low | 未复核低危 | `Lemon/docs/EngineDesign/09-Testing.md:195` | 金回放金档（.rpl）不入版本管理、--replay 不进 ctest/回归链，跨版本「零重录/零漂移」判据依赖本机 build 目录留存与人工手跑 | 金档三 .rpl（文本可 diff）入 tests/replay-golden/，ci-daily 末尾追加 --replay 比对步 |

---

## 4. 分域架构评价

**① 光照合成链**：三段式光贴图合成链整体站得住，与 ADR-019 及 02 §8 逐条对得上（三段编排、3 桶固定绘序、蒙版 rgb×a 无衰减、blob 椭圆走 Point+Subtract 零 shader 改动、LDR gamma 直乘是有意拍板且头注明示）。LightCompositor（纯 CPU 编排决策）与 LightBatcher（实例烘焙+录制）分工干净；RT 懒建/WaitIdle 重建/设备丢失回调清句柄两壳一致；关灯帧 gate 与 Low 档 FX 卸链降级路径机械可证；64 灯+万实体由独立号池+实例环+budget 截断兜住。原报的唯一 medium（OrderTierOf 负序截断）被复核推翻（见 F15），本域以三条 low 防御面缺口 + 一条 low 性能防线收口，是九域中结构最干净的一个。

**② 后处理与 RHI 窗口**：纪律性很强的一段——PostFx 单类两壳共用、无第三套温床；Vulkan 同步纪律经得起推敲（BeginOffscreenPass 首作用域闭合跨帧 WAR、相邻离屏块屏障串行化、RT 重建一律停稳）；bindless 七槽账本与 kAtlasSlotCeiling 装载校验衔接精确；swapchain UNORM 直通修复链完整含负向回归锚。两处 low（VkFormat 三份映射债、游戏壳 resize 无节流）均为既有债在 M8 的延续，非新引入。

**③ 动画资产与运行时**：分层骨架站得住——两段编译（编辑态字符串形→运行时下标形）、Play 快照/冻结缓存生命周期闭环、any 边编译期前置+终态位图的零重录纪律均与 ADR-013 D4 修订逐条吻合，坏档防御贯彻到位。风险集中且成族：帧事件「不丢」承诺是 M8 动画面的最大软肋（F1 丢载荷、F2 帧 0 边沿、F3 跳帧丢事件三条独立复核成立），加上 F10 字符串反查热路径与 F16 口径失实——全部指向同一主题：**批⑬c 给帧事件加上数值载荷后，载荷的全生命周期（编辑 remap → 边沿分发 → 热路径成本）没有同步升级防线**。

**④ 装配与序列化**：GameView 三分支与 ViewportRenderer 严格同构、全复用同件；格式纪律（fxSceneRT 恒 RGBA8Unorm 与光照管线匹配、终段参数化到交换链）经逐点验证全对；序列化防线完备（name 键持久化零漂移、往返+不动点测试、packager 双布局兜底对账）。最大真实风险即 F4（Blob24 写出侧），次要为 F42（smoke-light 夹具口径失真，属测试债归入本域报告）。

**⑤ C# 脚本边界**：纪律执行度高——animEventIdByName 严格复刻低频桥药方（表尾追加、旧宿主降级、热路径零新通道），Lighting 门面兑现零 vtable 新槽，60 槽两侧逐槽核对一致，热重载镜像缓存坑修法闭环完整。AnimEvents 线程安全靠三重时序组合隐式成立（正确但属隐式契约，F16 是其口径失实的一半）。帧 0 打点缺口（F2 的 C# 侧发现）说明边界域对"SDK 语义面"的敏感度是对的；04 分册停更（F38）是本域最值得还的文档债。

**⑥ 控制器工作台**：ADR-013 D6 分工落实干净，保存链三防线是编辑器资产面的正确范式；先前评审 B1/B2/B3/B4/B16/B17-1 六项全部收口且带冒烟回归位，SnapshotStack 语义正确有单测。M8 区间的问题集中在**单一问题族**：edgeDragFrom_ 待点会话是唯一跨帧、跨 Play 悬置的手势态，清理点覆盖了多数路径却漏了 DeleteState 与 EnterPlay（F5/F6 由此衍生），加上 B5/B6/B7 三笔登记未收口的旧账（F6/F7/F9）——本域 M8 新增量本身质量不差，欠的是对先前评审 P2/P3 清单的清账纪律。

**⑦ 剪辑面板与帧事件**：分层正确（数据面全部下沉 Engine/Assets 纯逻辑半可单测，面板只做交互编排），五个 remap 调用点数学逐一核对一致，roundtrip/原子写/建行自证防线意识上乘。最大风险是 F1 的跨批次集成缝（批⑫建模板时两字段、⑬c 加宽后没回头）——"字段加宽+手写逐字段重建"模式的经典缝隙，且被设计好的 roundtrip 防线天然放行。次要为 F8（右键路径 Play 只读漏守卫）与三条 low。

**⑧ 编辑器面板与骨架**：两条一次性迁移走保守纪律（先扫描后执行、拒改防覆盖、.meta 同行、manifestCarry 重映射），Play/热重载状态面安全（注册表快照点与置位顺序正确、hr 副本清理不变量成立），硬纪律零违规。风险在"同一能力两套实现开始分叉"：新建脚本双通道（F14）外加 F13（i18n 键改名漏改）——两条都是 medium 但无数据损害，属打磨与收敛债。

**⑨ 测试与回归防线**：总体质量很高——光照/后处理两壳像素断言 fail-closed、帧事件链四层钉死、smoke-anim 20+ verdict 位、grep_step 双判/retry_step、bench 门禁口径自洽。两个 medium（F11/F12）都是**防线结构缺口**而非覆盖不足：any/终态语义只有平行模拟在场，HiDPI 修复整条路径被回归环境变量旁路。这类缺口的共同特征是"回归全绿"不再等价于"行为没退化"，值得在 09 分册口径上补一条"每修必有不受环境旁路的机器位"的执行细则。

---

## 5. 总评与还债建议

### 5.1 两大设计是否站得住

**光照合成链：站得住，且是 M8 结构质量最高的一域。** 三段编排、固定绘序、零 shader 改动的 blob 椭圆、两壳同件生命周期纪律，都经受住了逐行推敲；原报唯一实质缺陷（绘制序反转）被复核以实测推翻。遗留是三份 shader 常量手工同步的既有声明债（uAtlases[256]/rings[4]）与少量防御面缺口（F17/F18），无一动摇结构。

**动画系列：骨架站得住，帧事件链是软肋。** 两段编译、快照/冻结生命周期、any/终态规则、坏档防御的架构纪律都对；但 ⑬c 把帧事件从"边沿信号"升级为"带数值载荷的 gameplay 判定点"后，载荷的全生命周期防线没有同步升级：编辑侧 remap 丢载荷（F1，high）、分发侧两个丢事件缺口（F2/F3）、热路径侧字符串反查（F10）。这不是设计错误，是**能力升级快于防线升级**的典型窗口。

### 5.2 与设计基线一致性

九域对 ADR-019 / ADR-013 / 02·03·04·05·09 分册的逐条核对总体吻合；四处失同步值得点名：03 §8.1 跳帧取舍无声明（F3）、03 §8.2 内部"零字符串查找"与"clipId 反查"两句字面张力（F10）、04 native 表停更 M6c（F38）、05-Editor 撤销登记与交付错位（F40）。另一处跨域一致的模式问题：**Play 只读纪律的守卫密度不一**（F5/F8 同批出现，F26 键捕获死区同族）——建议作为一条编辑器纪律写入 05 分册：只读态的门禁在交互入口（右键菜单/手势收尾/键捕获声明）必须与按钮控件同密度，并以一次专项 grep 收口。

### 5.3 最该还的债（优先级排序）

1. **立即修（数据丢失级）**：F1 RemapClipEvents 丢 val——改动一行 + 一条往返单测，成本极低、收益封顶（唯一 high）。
2. **本周期修（gameplay 正确性）**：F2 帧 0 哨兵 + F3 区间补发（同一判据族一次修）；F4 Blob24 写出钳制（一行 strnlen）。
3. **下个打磨批**：F5/F6/F7/F8/F9 控制器与剪辑面板的会话/只读/守卫族（含 B5/B6/B7 旧账清账）；F13/F14 双通道与 i18n 收敛。
4. **防线建设（结构性）**：F11 any/终态真系统测试、F12 HiDPI 防回归位、F44 金档入库——三者共同补上"回归全绿 ⇔ 行为未退化"的缺口。
5. **择机**：F10 反查侧表（万级实体前做即可）、F31 resize 节流、F32 VkFormat 单点映射、F37 Reset 单点化，以及 28 条 low 中的文档/口径类（F34/F38/F42/F43）可随触碰顺手清。

### 5.4 总评补充（评审员集体未覆盖处的首席意见）

九域未见漏报的架构级失守，但有一处**跨域视角**值得记录：M8 的 medium 集中于"跨批次集成缝"（F1 批⑫×⑬c、F2 批⑬×M4 昼夜、F5 批④修复×批⑫手势）——提示 M9 起每批交付清单应加一栏"**本批加宽了哪些既有结构**"，对被加宽面做一次 grep 式回扫（本轮 F1/F2 两类问题都可用该机制机械拦截）。此外，九域各自确认"两壳同构/同件复用"成立，但 F35 显示同构仍靠四份手工拷贝维持——"同件镜像"纪律的下一站应是提取共享段而非继续靠评审对齐。

---

## 6. 范围与未覆盖说明

- **28 步图形回归（editor-regression quick/full）与 bench 三门禁（45 硬线/76.5/55 软线）未复测**：需图形窗口与长时间运行，属运行门禁而非本次代码评审门禁；门禁基线中的构建/ctest 结果为评审工作流记录，本次收口为只读未复跑（§2 已标注口径）。
- **M8.5 专属机制不在范围**：本评审仅覆盖 M8 区间（cfcf64a..fb8e42c）功能代码。
- **i18n 语言文件仅随面板抽查**（en/zh-CN 两语言包随 F13 抽查对齐脚本与键消费面），未做全键覆盖扫描。
- **真人走查属用户窗口**：HiDPI 真人观感、Play 手感、4K/Retina 下的 UI 表现等按流程归用户验收项。
- **28 条 low 未送独立复核**（F17–F44，三态"未复核低危"如实保留，其中 F39 为四项打包）；1 条 medium 复核后降档 low（F16）。
- **复核员的实测边界**：F15 推翻用了编译运行的最小程序与全域扫描；F14/F2 等复核为静态阅读+git 考古，未运行 UI 交互；HEngine/ 下同名旧拷贝文件经复核员注明不适用，未另核。
- **本次收口抽查范围**：§2 所列四处代码位置与 git 盘点数复核；九域评审原文与其复核记录为汇总输入（ask 材料），未重放其全部验证。
