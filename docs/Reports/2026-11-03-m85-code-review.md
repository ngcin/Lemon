# Lemon 引擎 M8.5 全面代码评审报告

- 评审时间：2026-11-03；方式：只读静态走读，未修改任何代码
- 评审范围：21 个单元、294 个自有文件（引擎 C++ / 编辑器 C++ / C# SDK / 演示·模板·样例 / 测试 / 工具链）
- 基线门禁：cmake --build --preset mac 成功；ctest（engine-tests / script-tests / imgui-isolation / pkg-pe-selftest）4/4 通过
- 方法：21 个模块评审员并行只读评审 → 每条发现由独立复核员读码复核（confirmed / rejected / uncertain）→ 跨模块去重、统一严重度口径、排定修复顺序

## 一、总结

这套自有代码整体质量呈「主干纪律严、接缝与脚本层失守」的形态：原子写、Play 只读、换域清场单点等硬纪律在核心路径大多被遵守，且多条缺陷正是靠对照本仓已修同类路径才现形（换页漏纹理 vs ViewportRenderer #95、固定 .tmp vs FileOps L30、粒子槽键 vs Renderable 范式）；108 条确认发现去重后余 103 条（6 高/35 中/62 低），密度最高处在编辑器面板、SDK 热重载与演示/模板脚本三块。最危险的是 rhi-core-0——DestroyTexture 的 bindless 兜底只挡 deviceLost、漏了 lossPending（RHI.cpp:1167 已核对），任一 ImmediateSubmit 撞设备丢失后同帧内的销毁/回滚即在已丢失设备上建图并 VK_CHECK abort，把 M3 已修复的「丢失瞬间整进程 abort、丢用户未保存工作」重新引入；同列高危的还有手改场景档数值直通无上限循环（systems-entry-0）与属性面板两个 M8.5 新面缺陷（脚本槽 × 后 UAF、String 字段 256B 截断且一改动就丢内容）。M8.5 确实引入了新风险且集中在「热重载保值」招牌承诺上：SDK 换域清场漏 SceneManager/Batch/PlayResetHook 三族静态面、StateBag 放行 enum 与自身注释和 AGENTS.md 口径相反、模板脚本 Start 重载后重跑把刚恢复的状态整体覆盖——保值在 demo 与模板里大面积静默落空并钉住旧 ALC，叠加字段元数据侧两个高危，共同构成「看起来在跑、实际没生效」的静默降级族，而非引擎内核崩溃。

确认问题共 103 条：高危 6 / 中危 35 / 低危 62；另有 7 条复核未确认（见第五节，备查）。

## 二、分组结论与修复优先序

### 1. 渲染底层与设备丢失
设备丢失恢复窗口的守卫只认 deviceLost 不认 lossPending（RHI.cpp:1167 已核对），后台导入/销毁/回滚路径会在已丢失设备上建图并 VK_CHECK abort——M3 已修复的「丢失瞬间丢用户未保存工作」被重新引入；同族还有回读缺 vmaInvalidateAllocation、FunctionRef 构造即悬垂、管线缓存 tellg 失败抛 length_error、固定 .tmp 竞态与零调用方死 API。
涉及位置：`Engine/Renderer/RHI.cpp:1167`、`Engine/Renderer/RHI.cpp:1658`、`Engine/Core/FunctionRef.h:23`、`Engine/Renderer/RHI.cpp:563`、`Engine/Renderer/RHI.cpp:1518`、`Engine/Core/RingQueue.h:69`

### 2. 渲染管线：图集/粒子/血条
三个实际缺陷：同槽换页净漏一张 GPU 纹理（ClearBaked 承诺的页释放未实现）、退役资产空洞号把 0xFFFFFFFF 当 bindless 页索引写进 push constant（shader 越界描述符）、粒子桶匹配键比批键细致桶序随首遇序帧间漂移；外加批键哈希不自洽与槽位注释过期两处潜在脆弱点。
涉及位置：`Engine/Renderer/BitmapFont.cpp:143`、`Engine/Renderer/GameFx.cpp:59`、`Engine/Renderer/Particles.cpp:131`、`Engine/Renderer/GameFx.cpp:60`、`Engine/Renderer/BitmapFont.h:52`

### 3. 资产管线：解析与路径红线
entryScene 分支缺绝对路径/越根防线而同文件 ResolveScene 已硬化（空名入口正好委托过来）——project.lemon 可装载项目根外文件；id 漂移告警因 move 后读错对象成死代码；坏值被静默窄化成另一事件 id、非有限 float 踩 UB 转换；源码注释混入 NUL 字节。
涉及位置：`Engine/Assets/AnimEventRegistry.cpp:130`、`Engine/Assets/ProjectFile.cpp:88`、`Engine/Assets/PlayCaches.cpp:88`、`Engine/Assets/AnimAsset.cpp:113`、`Engine/Assets/AssetTypes.cpp:72`

### 4. ECS 与 2D 物理契约
Scene::Each 实为 EnTT packed 逆序而注释宣称池序（对「首个匹配即取」消费方是隐性陷阱）、重复 Destroy 重复入队、Find 是无索引线性扫、RtUiChannel::At 无边界；SpatialHash 只挡 NaN 不挡幅值——极端有限坐标把实体塞进同一垃圾 cell（查询返回数万亿像素外的实体）且查询循环跨度可达 2^31 次。
涉及位置：`Engine/ECS/Scene.h:97-104`、`Engine/ECS/Scene.cpp:34-38`、`Engine/ECS/ComponentRegistry.h:5`、`Engine/ECS/World.h:51`、`Engine/Physics2D/SpatialHash.cpp:29`、`Engine/Physics2D/SpatialHash.h:130`、`Engine/Physics2D/SpatialHash.cpp:174`

### 5. 音频子系统
暂停声部被下发「淡出到 0 并终结」后包络因 MixVoices/AdvanceLocked 双双跳过 paused 而永不推进（槽位与 FILE* 泄漏、解除暂停后可闻残留淡出）——正是「进暂停菜单停音乐」最常见路径；NaN 坐标经 ComputeSpatial 透传成整帧 NaN 输出；另有短缓冲堆越界读、假 .baked 头触发 1GiB 瞬时分配、死原子与格式问题。
涉及位置：`Engine/Audio/AudioEngine.cpp:797-822`、`Engine/Audio/Spatial2D.h:22-35`、`Engine/Audio/AudioEngine.cpp:634-647`、`Engine/Audio/BakedClip.cpp:238-258`、`Engine/Audio/AudioEngine.cpp:87,485`、`Engine/Audio/AudioEngine.cpp:685`

### 6. 系统调度与入口
两个数据驱动的循环失控：AISystem 环搜两个终止条件都依赖 range 有限性（手改场景档写大值即真死循环，已核对 Systems.cpp:266-269）；XP 升级循环无迭代上限也无每轮必进展保证（k≤1 时空转，编辑器合法值 xp=1e9/xpToNext=1 即约 1e9 轮长冻结——注意事件队列有 1M/32MB 硬上限后改计数丢弃而非 OOM，RingQueue.h:13-16 已核对，手改档写超大 xp 则等效永久挂死）；PingPong 跨折返帧丢打点；入口文件头装配序列与 usage 清单与实现漂移。
涉及位置：`Engine/Systems/Systems.cpp:266`、`Engine/Systems/Systems.cpp:1109`、`Engine/Systems/Systems.cpp:1259`、`Engine/Entry/GameEntry.cpp:12`、`Engine/Entry/GameEntry.cpp:461`

### 7. 脚本桥：字段元数据与 AssetRef
M8.5 字段元数据出口 ValueToJson 无异常护栏（String 含非法 UTF-8 时 nlohmann type_error.316 逃进编辑器 UI 回调）且 Float/Vec2 非有限值被 dump() 静默写成 null（存档后字段静默退回默认）；AssetKindFromName 对未知 kind 返回 0xFF，存/取往返后被重分类为 prefab；AttachBehaviourEx 全仓无调用方——运行期新挂脚本永远拿不到序列化字段值。
涉及位置：`Engine/Scripting/ScriptFieldMeta.cpp:161`、`Engine/Scripting/ScriptHost.cpp:1258`、`Engine/Scripting/ScriptFieldMeta.cpp:144`

### 8. 属性面板：脚本字段轨
两个高危：点脚本槽「×」后组件可能已被 erase（EnTT swap-and-pop，EditorContext.cpp:431-432 已核对），循环仍解引用旧 ScriptBox 画字段表甚至写错实体；String 字段用 256B 栈缓冲而注释写着「不封顶」（InspectorPanel.cpp:998-1003 已核对），≥256B 一改就把截断值写回值袋=长字符串内容丢失；另有 Undo 配对键/guid/结束沿三个洞、悬垂 name 指针、kind 注释漏项与 UInt32 窄化显示。
涉及位置：`Editor/Panels/InspectorPanel.cpp:1318（循环条件 :1258；组件销毁点 Editor/EditorContext.cpp:432）`、`Editor/Panels/InspectorPanel.cpp:996`、`Editor/Panels/InspectorPanel.cpp:637`、`Editor/Panels/InspectorPanel.cpp:1085`、`Editor/Panels/BuiltInPanels.h:207`、`Editor/Panels/InspectorPanel.cpp:969`

### 9. 编辑器面板：Play 契约与性能
「Play 中编辑不动编辑侧脏标记」不变量被 12 处路径违反（Hierarchy/Viewport 8 处 + Inspector 资产槽 4 处，已核对 HierarchyPanel.cpp:88 与 InspectorPanel.cpp:464 确无 !Playing() 守卫而相邻 Undo 入栈却有），Stop 后假显未保存；Animation 四个资产写盘模态无 Play 只读守卫（同类写路径与 DrawEventModal 都有）；openedOnce_ 只增不清；AssetBrowser 每帧对全量库两次无缓存全扫且网格无 clipper。
涉及位置：`Editor/Panels/HierarchyPanel.cpp:88（同族：:176、:274、:557、:584；Editor/Panels/ViewportPanels.cpp:378、:586、:622）`、`Editor/Panels/AnimationPanel.cpp:2101（DrawFolderCreate）、:1993（DrawSetModals）、:792（DrawSheetPicker）、:1174（DrawClipPickModal）；入口 Editor/Panels/AssetBrowserPanel.cpp:241、:310`、`Editor/Panels/HierarchyPanel.cpp:440（成员声明 Editor/Panels/BuiltInPanels.h:67）`、`Editor/Panels/AssetBrowserPanel.cpp:207、:295（被调方 Editor/Assets/AssetDatabase.cpp:95-121）`、`Editor/Panels/AnimationPanel.cpp:2917（声明处 Editor/Panels/BuiltInPanels.h:290）`

### 10. 编辑器工具链：资产库与向导
BuildGameProject 把未转义的 parentDir/派生路径拼进 popen 命令串（项目名有白名单、父目录零校验）；Rescan 用 vector+find 做消失判定 O(n²) 跑在 UI 线程（watcher 每次保存触发）；watcher 监控根只有 Assets/ 而索引根是项目根（Prefabs 外部改动不同步）；SyncMeta 现场生成的新 guid 不写回 .meta（删 manifest 自愈即静默断链）；另有序后引用打错日志、注释不变量失真、冒烟失败不清理 tmp。
涉及位置：`Editor/Assets/ProjectWizard.cpp:306`、`Editor/Assets/AssetDatabase.cpp:844`、`Editor/Assets/FileWatcher.cpp:13`、`Editor/Assets/AssetDatabase.cpp:316`、`Editor/Assets/AssetGpuCache.cpp:190`、`Editor/Assets/AssetDatabase.cpp:980`、`Editor/Templates/VsTemplateGen.cpp:1945`

### 11. 编辑器脚本宿主生命周期
两条宿主换装路径都不维护 ctx_.SetScriptHost 和 host_ 的同步不变量：InitScriptHostFrom 换装失败后留孤儿 nullptr（整会话静默无脚本、还打假成功日志），TryHotReloadScripts 失败后留过期指针（面板按已卸载域的数据操作、Play 带死脚本开跑）；Run 收尾未摘指针；三处忽略 OpenScene 返回值（新建项目向导失败仍打印「已打开」）。
涉及位置：`Editor/App/EditorAppScriptReload.cpp:99-112（配合 Editor/App/EditorAppScripts.cpp:196-203、Editor/EditorContext.cpp:464-466）`、`Editor/App/EditorAppScriptReload.cpp:206-215`、`Editor/App/EditorApp.cpp:1153`、`Editor/App/EditorAppActions.cpp:63；Editor/App/EditorAppChrome.cpp:865,981`

### 12. SDK 互操作核心
StateBag.IsMigratable 把 enum 放进白名单，与同函数下方注释、AGENTS.md 及 M8.5 批⑤口径直接矛盾（StateBag.cs:51 已核对）——用户 OnHotReloadOut 存 enum 即静默丢状态并钉住旧 ALC，demo 被迫手写 (int)St 绕坑正是该限制真实存在的证据；AttachEx 判重走线性扫描而 O(1) 索引就在同函数内；Subscribe/ReceivedCount 越界即异常（派发路径有钳制、公开 API 没有）；FromHex 与 TryOfHex 的 0x 前缀口径不一。
涉及位置：`Engine/Scripting/dotnet/Lemon.SDK/StateBag.cs:51`、`Engine/Scripting/dotnet/Lemon.SDK/Behaviours.cs:214`、`Engine/Scripting/dotnet/Lemon.SDK/Events.cs:40`、`Engine/Scripting/dotnet/Lemon.SDK/AssetRef.cs:38`

### 13. SDK 功能面
UI.* 写口不归一 null（Apply 的 EstimateBytes 取 Length 即 NRE，一次 null 入参让某脚本 HUD 永久哑火）；SceneManager 无效 op 面上 completed/await 都是静默死路、同步 LoadScene 取消在途 op 不退休注册表；Anim uint 重载不拦 clipId==0（静默落到 M2 老路径）；去重键裸拼「|」可碰撞吞合法写；HasPendingAttach 用 (byte) 比较可把「未挂」误判成「已在加」；ClipId 与 GuidOf/Audio 的 hex 口径不一。
涉及位置：`Engine/Scripting/dotnet/Lemon.SDK/GameUI.cs:237`、`Engine/Scripting/dotnet/Lemon.SDK/SceneManager.cs:144`、`Engine/Scripting/dotnet/Lemon.SDK/SceneManager.cs:318`、`Engine/Scripting/dotnet/Lemon.SDK/Anim.cs:45`、`Engine/Scripting/dotnet/Lemon.SDK/GameUI.cs:103`、`Engine/Scripting/dotnet/Lemon.SDK/SceneOps.cs:103`、`Engine/Scripting/dotnet/Lemon.SDK/Anim.cs:36`

### 14. C# 宿主入口：换域清场与导出
换域清场单点 ResetManagedStatics 漏三族静态面（DomainManager.cs:89-102 清单已核对确无 SceneManager/Batch）：SceneManager 三事件（旧域订阅跨域残留、换场双发且随重载累加、钉住旧 ALC）、Batch.SysState.Disabled（C++ 侧重拉注册表复位禁用后 C# 侧永久 continue——系统在新域静默哑火，「改错→禁用→修复→热重载」闭环断裂）、Events.PlayResetHook；另有两个 UCO 导出无 try/catch（越界即 coreclr abort）与一个零调用点且每次分配闭包的 lemon_batch_tick。
涉及位置：`Lemon/Engine/Scripting/dotnet/Lemon.Entry/DomainManager.cs:89`、`Lemon/Engine/Scripting/dotnet/Lemon.Entry/Batch.cs:44`、`Lemon/Engine/Scripting/dotnet/Lemon.Entry/DomainManager.cs:94`、`Lemon/Engine/Scripting/dotnet/Lemon.Entry/Exports.cs:177`、`Lemon/Engine/Scripting/dotnet/Lemon.Entry/Exports.cs:172`

### 15. 演示与模板脚本
M8.5 保值承诺在自上而下两套脚本里大面积落空：GameFlow/PlayerCombat/DayNightCycle 的 Start 在热重载后重跑，把 OnHotReloadIn 刚恢复的状态整体覆盖（模板侧 GameFlow.cs:62 直接把战斗踢回主菜单并冻结世界、射速/刃数升级被静默吞掉）；_blades 句柄表、_reviveUsed、边沿位与结算文案不进包；两份 LoadingScreen 副本漏 UI.Apply（已 grep 两份确认零处 Apply——加载屏根本不显示、staging 每帧堆积）；环绕刃自愈循环不查实例化返回（PlayerBehaviour.cs:475 与 PlayerCombat.cs:236 逐字同形，guid 写坏即每帧重试刷屏）。
涉及位置：`demo/svr-test/Assets/Scripts/PlayerBehaviour.cs:474-478`、`demo/svr-test/Assets/Scripts/DayNightCycle.cs:32-37`、`demo/svr-test/Assets/Scripts/PlayerBehaviour.cs:701-713`、`demo/svr-test/Assets/Scripts/AnyStateProbeBehaviour.cs:34,77-84,64`、`Templates/vs-survivor/Assets/Scripts/GameFlow.cs:62`、`Templates/vs-survivor/Assets/Scripts/LoadingScreen.cs:82`、`Templates/vs-survivor/Assets/Scripts/PlayerCombat.cs:143`、`Templates/vs-survivor/Assets/Scripts/PlayerCombat.cs:54`、`Templates/vs-survivor/Assets/Scripts/GameFlow.cs:31`

### 16. 测试、冒烟与 CI 门禁
验证体系自身失效：EcsTests 对已持 Health 的实体二次 Emplace（EcsTests.cpp:759/808 已核对，Debug abort、Release 静默污染组件池）；「拒读旧档 tag」用例 tag 放错层级走不到守卫、PostFx FIFO 顶替只断言数量、两个排序断言恒真、Expect(...||true) 死断言、checks 总数无门禁；两处测试代码自身未初始化/无边界；bench 与 smoke-anim 帧下限低于其帧链/判据实际需求（EditorApp.cpp:466/489/494 已核对）；回归脚本 hidpi 步跑在子 shell 里，pass/fail 与退出码全丢（步骤 FAIL 而门禁绿）。
涉及位置：`tests/engine/EcsTests.cpp:808`、`tests/engine/EcsTests.cpp:1639`、`tests/engine/PostFxTests.cpp:98`、`tests/engine/RendererTests.cpp:155`、`tests/engine/RendererTests.cpp:173`、`tests/engine/LightTests.cpp:397`、`tests/engine/TestMain.cpp:22`、`tests/script/main.cpp:1489`、`tests/script/main.cpp:2196`、`tests/engine/EditorTests.cpp:1966`、`tests/engine/AudioTests.cpp:831`、`tests/script/main.cpp:2687`、`Engine/App/EditorAppBench.cpp:303`、`tools/editor-regression.sh:140`

### 17. 构建与发布工具链
打包漏剪 Host.runtimeconfig.json（且 manifest 对账对 /runtime 全豁免，残留永不报）；PeImports 的 descriptor 链到 512 项仍未见终项时静默返回半表当合法 PE（违反本文件「超限=坏档」口径）；手册生成侧分组正则重叠把同一页列两遍、站内死锚点不校验、围栏代码块 lang 未转义拼进 class 属性。
涉及位置：`tools/packager/main.cpp:669`、`tools/packager/PeImports.cpp:142`、`tools/build-manual.mjs:209`、`tools/build-manual.mjs:46`、`tools/build-manual.mjs:152`

## 三、确认问题明细（按修复优先序）

### 1. [高] `Engine/Renderer/RHI.cpp:1167` — DestroyTexture 的 bindless 槽 dummy 兜底只按 deviceLost 设防、漏了 lossPending，而 lossPending 恰是文件自己定义的「设备已丢失、恢复尚未启动、禁止再触设备」状态——此时 DummyView()→CreateTexture() 会在已丢失的旧 device/allocator 上建图，VK_CHECK 直接 abort。

- 模块：渲染核心与平台层
- 证据：RHI.cpp:225-229 定义 lossPending 并注明「置位后本函数族全部早退，恢复由帧循环 AcquireNextImage 头部统一驱动」；RHI.cpp:732（ImmediateSubmit）与 RHI.cpp:1068（UploadTextures）都按此早退。但 RHI.cpp:1167 `if (!m->deviceLost)` 只挡 deviceLost（该标志仅在 HandleDeviceLost 重建期为真，窗口更窄），lossPending 为真而 deviceLost 为假时照样进兜底分支 → RHI.cpp:1171 `m->DummyView()` → RHI.cpp:182-189 调 `ownerDevice->CreateTexture(...)` → RHI.cpp:1048 `VK_CHECK(vmaCreateImage(m->allocator, ...))`、RHI.cpp:1055 `VK_CHECK(vkCreateImageView(m->device, ...))`，旧 device 已丢失即返回 VK_ERROR_DEVICE_LOST → RHI.cpp:52-59 `LEMON_ASSERT(false, "Vulkan error DEVICE_LOST...")` → std::abort。可达路径：任一 ImmediateSubmit（纹理上传/RmlUiBackend 桥接提交）撞 DEVICE_LOST 置 lossPending 后，同一帧内（下一次 AcquireNextImage 之前）任何 DestroyTexture 都会触发；例如 GameEntry.cpp:1030-1031 EnsureLightTargets 的 WaitIdle+DestroyTexture、AssetGpuCache.cpp:143-146 回滚路径（该页纹理在 :133-134 已 BindTextureToSlot，必然命中兜底循环）。这正是 M3 修复（RHI.cpp:726-728）想避免的「丢失瞬间后台导入即整进程 abort、丢用户未保存工作」场景，被这条路径重新引入。
- 修复建议：把 RHI.cpp:1167 的守卫改为 `if (!m->deviceLost && !m->lossPending)`：lossPending 期间整个 bindless 集随设备重建一起销毁，不需要也不应该做槽位改写（与 deviceLost 分支同理由）。另建议在 DestroyTexture 入口同样按 lossPending 直接 return，与 ImmediateSubmit/UploadTextures 的早退口径对齐。
- 复核：独立复核员确认（编号 rhi-core-0）

### 2. [高] `Engine/Systems/Systems.cpp:266` — 目标板网格环搜的两个终止条件都依赖 range 的有限性，range 为非有限或超大时循环永不退出——手改场景档把 Chase.aggroRange / Flee.range / Shooter.range 写成大数即可让 AISystem 死循环挂住整帧

- 模块：系统调度与入口
- 证据：Systems.cpp:226 `float bestD2 = range * range;`（range ≥ ~1.85e19 时平方溢出为 inf）；Systems.cpp:266-269 `for (int r = 0;; ++r) { const float ringMin = r == 0 ? 0.0f : (float)(r - 1) * kCell; if (ringMin * ringMin >= bestD2) break; if ((float)(r - 1) * kCell > range) break; … }` —— bestD2=inf 时 `ringMin*ringMin >= inf` 恒假、range=inf 时 `(r-1)*kCell > inf` 恒假，两个 break 都不触发，r 无限递增。同函数已对 from.x/from.y 做 isfinite 守卫（Systems.cpp:228）、Grid::Build 也剪非有限坐标（Systems.cpp:186），唯独 range 这个入参无守卫。调用点 Systems.cpp:571/616/594 直接透传组件字段（BehaviorComponents.h:33/41/47），而 SceneArchive.cpp:30 的 Float 读档是 `src.get<float>()`——nlohmann from_json 为裸 static_cast（json.hpp:4983）、scan_number_done 用 strtod 且不查 errno（json.hpp:8658），`"aggroRange":1e999` 直达组件为 inf。编辑器的 ED_RANGE(0,4096)（ComponentCatalog.cpp:218-221）只约束拖动控件，不约束文本档。loop 回绕分支（Systems.cpp:1266）用并集判据、对任意大跳跃正确，可作对照。
- 修复建议：在 Grid::Nearest 入口加 `if (!(range > 0.0f) || !std::isfinite(range)) return best;` 与 from.x/from.y 的 #19 守卫同款，并按 Grid bbox 跨度上限钳 range（超跨度即无候选可命中）；或在 TargetBoard::Nearest/NearestAny（Systems.cpp:282/309）入口统一钳。另一面可在 SceneArchive.cpp:30 的 Float 分支对非有限值告警拒收，与 F20 fps 非有限拒收同口径。
- 复核：独立复核员确认（编号 systems-entry-0）

### 3. [高] `Editor/Panels/InspectorPanel.cpp:1318（循环条件 :1258；组件销毁点 Editor/EditorContext.cpp:432）` — 点脚本槽「×」后没有收手，继续用可能已被销毁的 ScriptBox 指针渲染字段表：RemoveScriptSlot 在 count 归零时会整组件移除，EnTT 稠密池 erase 走 swap-and-pop，被释放的槽位会被别的实体的 ScriptBox 覆盖 → 读悬垂指针、按别实体的 count/slots 画错行，甚至把字段写进错误实体。

- 模块：属性面板
- 证据：InspectorPanel.cpp:1310-1314 点 × → ctx.RemoveScriptSlot(e,i)；EditorContext.cpp:431-432 `scripting::RemoveSlot(*sb, slotIdx); if (sb->count == 0) s.Remove<scripting::ScriptBox>(e);`（Scene.h:77-78 Remove = registry_.remove<T>，EnTT packed storage swap-and-pop）。回到 InspectorPanel.cpp:1318 `if (s.className[0])` 与 :1331 `DrawScriptFieldRow(app, e, s, fd)` 仍在解引用 s（= sb->slots[i]），下一轮循环 :1258 `i < sb->count` 再解引用已销毁的 sb。同文件 DrawComponent:1810 对同类『池可能重排』已有『本帧不画字段表』的既有处置，脚本槽循环漏了。非末槽删除时 sb 仍有效但 slots[i] 已被 memmove 成下一条脚本 → 字段表画在已删行下、随后 ++i 又跳过该槽（RemoveSlot 见 ScriptBox.h:67-72，不零化空位）。
- 修复建议：× 分支内置 `break`（或先 `auto* sb2 = ctx.ActiveScene().TryGet<scripting::ScriptBox>(e); if (!sb2) break;` 再继续），与 DrawComponent:1810 同款『组件可能被移除，本帧不再取其字段表』；顺带在 RemoveScriptSlot 之后不再使用 s/sb。
- 复核：独立复核员确认（编号 editor-inspector-0）

### 4. [高] `Editor/Panels/InspectorPanel.cpp:996` — 脚本字段 String 行用 256B 定长栈缓冲而非 std::string 直绑，值 ≥256 字节时显示被静默截断，且用户一改动就把截断值写回值袋（BagSetValue 整条 entry JSON 重写）→ 长字符串字段内容丢失；紧邻注释还写着『值宽度不封顶（InputText 用 std::string 直绑）』，与实现相反。

- 模块：属性面板
- 证据：InspectorPanel.cpp:998-1003 `char buf[256]; std::snprintf(buf, sizeof buf, "%s", v.str.c_str()); if (ImGui::InputText("##v", buf, sizeof buf)) { v.str = buf; changed = true; }`；:1080 之后 changed → BagSetValue；ScriptFieldBag.cpp:31-44 BagSetValue 解析 entry 原文后 `obj[field] = val; SetFieldsJson(..., obj.dump())` = 整条覆盖。同文件 :1494 已用 `ImGui::InputText("##new_script_name", &newScriptName_, ...)` 的 std::string 重载，:35 也已 include "misc/cpp/imgui_stdlib.h"——修复面就在本文件内。M8.5 新增。
- 修复建议：改为 `ImGui::InputText("##v", &v.str)`（imgui_stdlib 重载，:35 已包含、:1494 同款用法），或至少按 v.str.size() 动态分配缓冲；同时删掉/改正 :997 那条与实现相反的注释。
- 复核：独立复核员确认（编号 editor-inspector-1）

### 5. [高] `Templates/vs-survivor/Assets/Scripts/GameFlow.cs:62` — Start() 在热重载后会重跑，把 OnHotReloadIn 刚恢复的流程态整体重置——Play 中改 .cs 触发热重载 = 战斗进行中被踢回主菜单且世界冻结，GameFlow 整个 StateBag 保值机制被自身 Start 抵消。

- 模块：模板与样例
- 证据：链路：`Engine/Scripting/dotnet/Lemon.Entry/DomainManager.cs:201-202` 热重载先 `ResetManagedStatics(hotReload: true)`（`Behaviours.CaptureForHotReload` 收包），再 `LoadScript` → `DomainManager.cs:127` 重跑 `GameMain.Configure`；`Editor/App/EditorAppScriptReload.cpp:206-207` `.cs` watcher 触发 `HotReloadAssembly` + `RefreshScriptsAfterReload`；`Editor/EditorContext.cpp:476-495` 对 Play 世界每个 ScriptBox 原位重挂 → `Behaviours.cs:210-253` AttachEx：先 Awake → OnEnable → `b.OnHotReloadIn(bag)`（`:249`），再 `StartPending.Add(true)`（`:231`）；`Behaviours.cs:337-340` 首 tick 跑 `Start()`。而 `GameFlow.cs:62-70` Start 里写死 `Time.Scale = 0f; St = State.Menu; battleScene = kBattleScene; UI.Show(MainDoc)…`——`GameFlow.cs:378` 刚从包里恢复的 `St = State.Run` 在同一 tick 内被覆盖。结果：热重载后菜单文档浮在 HUD 之上、Time.Scale=0 世界冻结，`GameFlow.cs:364-373` 存的 st/from/vmaster/booted/battle 全部白存。同类：`PlayerCombat.cs:113-118` Start 也重跑（见下条）。
- 修复建议：给 Start 加“首局/重挂”判别：把 `Booted` 语义复用为“本局已初始化”，`Awake` 里 `if (Booted) { hotReloadResume = true; return; }`，Start 里 `if (hotReloadResume) { ApplyVolumes(); return; }`（只补域重建后丢失的引擎侧音量），其余初始化只走真首局；或在 OnHotReloadIn 里置一个 `_resumed` 标志让 Start 早退。
- 复核：独立复核员确认（编号 template-samples-0）

### 6. [高] `tests/engine/EcsTests.cpp:808` — 对已持有 Health 的 player 实体二次 Emplace<Health>，违反 entt「同实体同组件只能 emplace 一次」契约；意图只是把血量改成 30（该冲突由 M8 批⑤在 :759 补 Health 造成）。

- 模块：引擎单测（核心域）
- 证据：EcsTests.cpp:759 `s.Emplace<Health>(player);`（默认 max/cur=100）与 :808 `s.Emplace<Health>(player, Health{.max = 30.0f, .cur = 30.0f});` 之间无 Remove（正确范式见 LightTests.cpp:74-76 的 Remove→Emplace）。entt 路径：Scene::Emplace → registry_.emplace（Engine/ECS/Scene.h:51）→ basic_storage::emplace → emplace_element → basic_sparse_set::try_emplace，两个分支均以 `ENTT_ASSERT(elem == null, "Slot not available")` 收尾（entt src/entt/entity/sparse_set.hpp:353 与 :361）。本场景 Health 池无 in-place 删除 → head == max_size → 走 :359-363 的 `packed.push_back(entt)`。后果一（Debug 构建）：ENTT_ASSERT 即 assert（entt src/entt/config/config.h:59），mac-debug/win-debug 预设不定义 NDEBUG → 断言触发 → lemon-tests 在 808 行 abort；RelWithDebInfo/Release 基线（build/mac、build/mac-san、build/mac-tsan、build/mac-audit 的 CMakeCache 均为 Release/RelWithDebInfo）因 NDEBUG 静音 assert 才得以全绿。后果二（Release）：packed 中 player 出现两次、sparse 页被改写指向新下标，旧下标 100/100 的 Health 成为孤立重复项 → View<Health>（Engine/Systems/Systems.cpp:1101 iFrames 递减、:64/:92 TargetBoard 收集）把 player 访问两遍/收进板两次；TryGet<Health> 走 sparse 得 30/30，故本用例后续断言（hitEvents/死亡）照旧通过——污染完全静默。疑点：我未运行 mac-debug 构建（评审纪律禁止构建/测试），abort 结论由 entt 源码与 CMake 配置推得；机器证实需 `cmake --preset mac-debug && cmake --build --preset mac-debug && ./build/mac-debug/tests/lemon-tests`，预期停在 EcsTests.cpp:808。
- 修复建议：把 :808 改为赋值而非二次 emplace：`s.Get<Health>(player) = Health{.max = 30.0f, .cur = 30.0f};`（或先 Remove 再 Emplace，同 LightTests.cpp:74-76 范式）。并补一条不变量断言防回归：emplace 后 `s.View<Health>()` 规模应等于带 Health 的实体数（本用例为 3）。
- 复核：独立复核员确认（编号 tests-engine-core-0）

### 7. [中] `Engine/Systems/Systems.cpp:1109` — XP 升级 while 循环既无迭代上限也无「每轮必进展」保证——XpCurveK ≤ 1 时 xpToNext 停止增长，循环按 xp.xp/xpToNext 的次数空转，且每轮都向事件队列 Push 一条 LevelUp

- 模块：系统调度与入口
- 证据：Systems.cpp:1109-1119：`while (xp.xp >= xp.xpToNext) { xp.xp -= xp.xpToNext; ++xp.level; xp.xpToNext = std::max(1.0f, std::ceil(xp.xpToNext * world.XpCurveK())); … world.Events().Push(ev); }`。Systems.cpp:1112-1113 注释假设「ceil 收敛」——该假设只在 k>1 时成立（xpToNext 几何增长，约 log 次收敛）。World.h:257-258 明确「不 clamp」：`void SetXpCurveK(float k) { xpCurveK_ = k; }`，C# Lemon.Balance.XpCurveK 可设 1.0（线性升级是正当设计选择）→ `ceil(x*1.0)` 一轮后稳定为常数，xp.xp 每轮只减一个常数。XpProgress 的编辑器区间 ED_RANGE(0,1e9)/ED_RANGE(1,1e9)（ComponentCatalog.cpp:309-310）允许 xp=1e9、xpToNext=1 的组合 → 1e9 轮循环 + 1e9 条 LevelUp 事件（事件队列数十 GB）。StatSystem 不消费 dt，`world.Step(0.0f)` 同样触发。
- 修复建议：给循环加单 tick 级数上限（例如由 (xp.xp - xp.xpToNext) 与增长量直接算出可结算级数并封顶，剩余 xp 留到下 tick），并对 Push 后的事件队列长度设护栏；或在 SetXpCurveK 侧对 k ≤ 1 告警/钳到 >1，使「max(1,ceil) 兜底不卡死」的注释重新成立。
- 复核：独立复核员确认（编号 systems-entry-1）

### 8. [中] `Engine/Physics2D/SpatialHash.cpp:29` — L11 的坏数据守卫只查 isfinite、不查幅值——有限但 |coord·invCell_| ≥ 2^31 时 float→int 仍是 UB，实体被静默塞进同一个垃圾 cell，查询会返回数万亿像素外的实体（错误结果），且查询循环跨度完全由数据决定可达 2^32 次迭代

- 模块：UI 与 2D 物理
- 证据：SpatialHash.cpp:25-28 注释自述守卫目的是「非有限坐标的 float→int 是 UB——脚本写 Transform/手改场景档可达」，但 std::isfinite 并不阻止越界转换：:29-30 `int32_t cx = (int32_t)std::floor(tf.pos.x * invCell_)`，invCell_=1/64 ⇒ |pos| > 1.374e11 即超出 int32。转换结果在主流 ABI 上为「integer indefinite」= INT32_MIN（x86-64 cvttss2si / AArch64 fcvtzs 饱和），标准侧是 UB。后果可实证：(a) 实体 A 在 (1e12,0)、实体 B 在 (-1e12,0) 的 cx/cy 同为 INT32_MIN ⇒ 二者落同一 cell（:44-46 排序只按 key 分组，:53-65 压区间），查询任一侧都会把对方报成命中；(b) 查询侧 :97-100 同样无幅值钳，:102-103 `for (cy=y0; cy<=y1; ++cy)` 无跨度上限——center=(-1e11,0)、radius=1e11 时 x0 溢出为 INT32_MIN 而 x1=0，外层循环 2^31 次、每次一次 CellRange 二分。同一模式复现于 :134-137（OverlapBox）与 :188-189（Raycast）。已核查：DevLog 2026-10-10-m7c-b11d:66 登记的 R-b4 只覆盖「radius+probeRadius 双有限大值相加溢出为 inf」（查询参数侧、判为现实不可达）；本条的入口是 Rebuild 的实体坐标，而 :26 注释明确把「脚本写 Transform」列为可达面，二者不是同一条。测试面：EcsTests.cpp:1025 TestSpatialHashRangeClamp 只钉 team/layer 越界，坐标幅值无覆盖。
- 修复建议：把 cell 换算收敛成一个带钳位的 helper（Rebuild 与四个查询入口共用）：先用 double 算 `std::floor((double)v * (double)invCell_)`，越出 [-kCellClamp, kCellClamp]（如 1<<20，即 64px cell 下 ±6.7e7 px，远超任何 2D 场景）时——Rebuild 路径 `continue` 静默剪除（与现有 isfinite 剪除同档，坏数据只丢功能），查询路径直接返回空结果。顺手给 `reach = radius + probeRadius`（:96）补 isfinite 检查，收口 R-b4 那一半。
- 复核：独立复核员确认（编号 ui-physics-0）

### 9. [中] `Engine/Renderer/GameFx.cpp:59` — 贴图血条分支取 sprite 几何时缺 IsValidSprite 守卫，退役资产产生的空洞号会把 kHoleAtlasIdx(0xFFFFFFFF) 当 bindless 页索引直接写进 draw 的 push constant，形成越界描述符读取。

- 模块：渲染管线与光照
- 证据：GameFx.cpp:55-60：`p.key = MakeBatchKey(0, ...)` 后 `if (q.spriteId) { const SpriteInfo& si = atlas.GetSprite(q.spriteId); p.key.textureAtlas = si.atlasIndex; ... }`——没有任何有效性判断，而同一函数上方的 `resolve`（GameFx.cpp:31-33）就带了 `atlas.IsValidSprite(sr->spriteId)` 守卫。同族两处提取路径也都显式滤空洞：Renderable.cpp:151（注释「空洞号（退役资产）同理不渲染」）、Particles.cpp:129。空洞号是设计内在状态（Atlas.h:15 `kHoleAtlasIdx`、Atlas.cpp:13 哨兵、Atlas.cpp:94 resize 占位），且 `atlas.GetSprite` 对空洞号不断言（Atlas.cpp:120 只查上下界），于是 `si.atlasIndex = 0xFFFFFFFF` 直达 SpriteBatcher.cpp:186 `pc.atlasIndex = (uint32_t)b.key.textureAtlas;`，shader 侧 `uAtlases[64]` 越界。触发链：FxChannel::BarEx 存的是 ScriptHost.cpp:349-352 由 GUID 现解析的 bg/fg spriteId，而血条在脚本停止刷新后仍存活 `kBarSticky = 3.0s`（FxChannel.h:73），该窗口内删除素材即留下空洞号。tests/ 中对 AppendGameFx 零覆盖（grep 无命中；GameplayTests.cpp:1724-1750 只直调 FxChannel::ExtractBarQuads，用的假号 0x11/0x22）。
- 修复建议：贴图分支加 `if (q.spriteId && atlas.IsValidSprite(q.spriteId))`，否则回落 `whiteSprite`（与 resolve 同口径）；并补一个 headless 单测驱动 AppendGameFx 传空洞号，断言不发 bindless 0xFFFFFFFF。
- 复核：独立复核员确认（编号 render-pipeline-1）

### 10. [中] `Engine/Renderer/Particles.cpp:131` — 粒子分桶的槽匹配键比批键更细（含 spriteId 而 MakeBatchKey 不含），导致同图集同混合同层的不同子纹理落进两个「比较相等」的槽；桶序用非稳定 std::sort，两槽相对次序未定且随首遇序帧间变化，违反文件头「桶内池序即稳定序」的成文契约。

- 模块：渲染管线与光照
- 证据：Particles.cpp:131-134 槽匹配为 `slots[si].spriteId == p.spriteId && blend && filter && layer`，而 :149-150 `MakeBatchKey(spr.atlasIndex, blend, filter, p.sortingLayer)` 完全不含 spriteId——两个不同 spriteId 的槽键完全相同。比较器 :179-184 末位只比 `sa.key.hash < sb.key.hash`，两键同 hash ⇒ comp(a,b) 与 comp(b,a) 均为 false ⇒ 等价元素；:179 用的是 `std::sort`（非稳定）。槽数 ≤16 时插入排序碰保序，>16（kMaxParticleKeys=32，Particles.h:51）时 libstdc++ `__unguarded_partition` 会对等价元素做 swap，次序被真实置换。对照 Renderable.cpp:158-161 的槽匹配恰为批键字段全集，同键不同 sprite 共槽、再由 stable_sort 按 sortKey（含 seq）定序，不存在此问题。影响面：仅 alpha 混合粒子（additive/multiply 可交换），RendererTests.cpp:225-232 的 TestParticles 只断言批连续性 `switches == 0`，不断言桶序，故未被覆盖。
- 修复建议：把 spriteId 从槽匹配中去掉（连同只用于匹配、之后再无读取的 `KeySlot::spriteId` 字段），使槽粒度与批键粒度一致，与 RenderableManager 同构；或给比较器补 `a < b`（槽下标）作末位 tiebreak 恢复确定性。
- 复核：独立复核员确认（编号 render-pipeline-2）

### 11. [中] `Engine/Renderer/BitmapFont.cpp:143` — LoadBaked 的同槽换页分支注销旧图集页后直接新建纹理，旧 GPU 纹理句柄从此无主、永不销毁——每次换页净漏一张纹理；而 ClearBaked() 注释承诺的「页纹理释放」并未实现。

- 模块：渲染管线与光照
- 证据：BitmapFont.cpp:143-147：`if (HasBaked() && bindlessSlot == bakedSlot_) { atlas.UnregisterAtlas(bindlessSlot); bakedSlot_ = 0; }`，随后 :159-163 `device.CreateTexture(...)` / `BindTextureToSlot` / `RegisterAtlas` 全程无 `DestroyTexture`；BitmapFont.h:119-126 的私有成员里没有任何 `rhi::Texture`，类本身不可能销毁该页；BitmapFont.h:53-60 `ClearBaked()` 只清 CPU 字段，注释却写「页纹理释放 + 留档同清」。对照：ViewportRenderer.cpp:301-307 在换项目时显式 `DestroyTexture` + `UnregisterAtlas`（注释 #95：「Reset()+Build() 覆盖句柄 ≠ 释放资源，每次项目切换净漏 3 张纹理」）——即该漏洞模式在本仓已有前案，但只在换项目路径修了，换页路径没修。触发链：EditorAppScripts.cpp:529 `LoadFxFontPage()` 在 EnterPlay（EditorAppScripts.cpp:274）、项目打开（EditorApp.cpp:322）、fxFont 变更（EditorAppActions.cpp:171）三处被调，同一会话内第二次起每次调用都漏一张。
- 修复建议：在 BitmapFont 增加 `rhi::Texture bakedTex_` 成员，同槽分支里先 `device_->WaitIdle(); device_->DestroyTexture(bakedTex_);` 再建新页（PostFx::EnsureRt:154-165 与 ViewportRenderer::ReleaseGpu 同款停稳语义）；`ClearBaked()` 改为真释放（或把注释改成「由装配方释放」）。
- 复核：独立复核员确认（编号 render-pipeline-0）

### 12. [中] `Engine/Renderer/RHI.cpp:1658` — GPU→CPU 回读路径（DebugFetchTextureCapture / DebugFetchCapture）只做了 host 端 memcpy，全仓零 vmaInvalidateAllocation；写路径已按非 HOST_COHERENT 显式 flush，读路径却缺对称的 invalidate，非一致堆上会读到陈旧像素。

- 模块：渲染核心与平台层
- 证据：RHI.cpp:1148-1150（上传后 `vmaFlushAllocation`，注 L2「HOST_COHERENT 非 required，不 flush 则 GPU 读陈旧」）与 RHI.cpp:1420-1425（每帧对全部 mapped buffer flush）确立了「AUTO_PREFER_HOST + SEQUENTIAL_WRITE 下 HOST_COHERENT 非 required」的前提。但 RHI.cpp:1657-1658 `const uint8_t* src = ...mapped; std::memcpy(rgbaOut.data(), src, size);` 与 RHI.cpp:1669-1677 的逐像素读循环之前只有 `WaitIdle()`（RHI.cpp:1651/1664），没有任何 invalidate。全仓 grep `vmaInvalidateAllocation` 零命中。macOS/MoltenVK 上 host-visible 内存恒一致所以实测绿，Windows dGPU 选到非一致 BAR 类型时截屏/冒烟像素断言会静默读到旧帧数据。
- 修复建议：在 DebugFetchTextureCapture 的 WaitIdle() 之后、memcpy 之前，对 texCaptureBuffer 的 allocation 调 `vmaInvalidateAllocation(m->allocator, m->alloc, 0, VK_WHOLE_SIZE)`；DebugFetchCapture 对 captureBuffer 同款补一次。一致内存上 VMA 内部直通零成本，与写路径 flush 对称。
- 复核：独立复核员确认（编号 rhi-core-1）

### 13. [中] `Engine/Core/FunctionRef.h:23` — FunctionRef 的构造把 `std::addressof(f)` 存进 callable_，其中 f 是值参 `F&&`；传入 std::function/std::bind/函数返回的临时可调用体时，该临时随 full-expression 结束即析构，FunctionRef 立即成为悬垂指针（构造即 UAF）。

- 模块：渲染核心与平台层
- 证据：FunctionRef.h:20-27：`template <typename F> requires(!std::is_same_v<std::decay_t<F>, FunctionRef>) FunctionRef(F&& f) : callable_(reinterpret_cast<const void*>(std::addressof(f)))`。`std::addressof(f)` 取的是构造函数形参的地址，形参生命周期只到本次构造调用结束。文件头注释只声明「仅用于同步调用栈内，不跨帧存储」，但这一条对「同步调用栈内」同样不成立——它比预期的生命周期还短。触发形态：`FunctionRef<void()> r = std::function<void()>([]{});` 或 `FunctionRef<void()> r = MakeFn();`。当前树内无触发者（ParallelFor 的 8 处调用方全部传字面 lambda，SpatialHash.h:84-89 的包装 lambda 取的是同帧值参 cb 的引用，均安全），故为潜在缺陷。
- 修复建议：把 callable_ 语义改成只能绑定左值：构造加 `requires std::is_lvalue_reference_v<F>`（或删去 `F&&` 重载、只接受 `F&`），让临时可调用体在编译期即被拒绝；另给 `operator()` 加 `invoke_` 空指针断言，兜住默认构造后未赋值就调用的情况。
- 复核：独立复核员确认（编号 rhi-core-2）

### 14. [中] `Engine/Assets/ProjectFile.cpp:88` — entryScene 分支缺「越根/绝对路径」防线——project.lemon 里写绝对路径或 ../ 可让 lemon-game 装载项目根之外的文件，与同文件 ResolveScene 已硬化的红线不一致。

- 模块：资产管线
- 证据：ResolveScene 按 ProjectFile.h:35-36「绝对路径/越根 = 拒绝」执行：第 105 行 `if (p.is_absolute()) return std::string();`、第 109-111 行 `p.lexically_normal()` 后逐个部件拒 `..`（L19 review 2026-10-09 注释明说「C# LoadScene 可越项目根读任意文件」）。但 ResolveEntryScene 的声明分支（第 87-92 行）只做 `fs::is_regular_file(fs::path(projectRoot) / pf.entryScene)` 就原样返回 pf.entryScene：POSIX 下 `path("/root") / "/etc/x.scene"` 按 std::filesystem operator/= 规则整体替换为 "/etc/x.scene"，`../../x.scene` 亦逃逸；且 ResolveScene 在 nameOrPath 为空时第 103 行直接委托 ResolveEntryScene，防线被最常见的入口路径绕过。消费侧 Engine/Entry/GameEntry.cpp:509 取该值、第 515 行 `fs::path(root) / entryScene` 直接拼接读文件。tests/engine/AssetsTests.cpp:120-148 只覆盖三态（唯一/多/悬空），无 ../ 与绝对路径用例。
- 修复建议：在 ResolveEntryScene 声明分支复用同一归一：对 pf.entryScene 先 `is_absolute()` 拒，再 `lexically_normal()` 后拒任一 `..` 部件，然后才做 is_regular_file 探测并返回归一后的相对串；把该逻辑抽成文件内小函数供 ResolveScene/ResolveEntryScene 共用（顺带消掉 ResolveScene ① 返回未归一 p 的小不一致）。补 AssetsTests 用例：entryScene="../A.scene" 与 "/abs/A.scene" → 空串。
- 复核：独立复核员确认（编号 assets-1）

### 15. [中] `Engine/Assets/AnimEventRegistry.cpp:130` — anim-events.tab 的「id 漂移告警」是死代码——同名异 id 重注入永远不告警，作者手改既有事件 id 的语义漂移风险面静默失守。

- 模块：资产管线
- 证据：SetAnimEventTable 第 58 行 `next.prevIds = std::move(st.prevIds);` 把旧快照搬进 next（st.prevIds 被搬空）；第 129-131 行的漂移检测却读 `st.prevIds.find(name)`——此时 st 仍是上一份状态且其 prevIds 已被 move 出去（libc++/libstdc++ 的 unordered_map move 赋值均把源置空），故 `prev == st.prevIds.end()` 恒真 → continue，警告永不触发。契约见 AnimEventRegistry.h:41-42「与上份快照同名异 id（手改既有行 id）= WARN『应新建行替代』」，第 58 行注释「漂移检测链跨注入存活」表明本意是把基线存进 next（reject 路径第 69/77 行也靠它还原），仅比较对象写错了对象。第 141-142 行 `st = std::move(next); st.prevIds = st.byName;` 说明基线设计本身是对的。tests/engine/AssetsTests.cpp:1983-1990 只断言 AnimEventIdByName("a")==2（以表为准），未断言告警，故测试全绿与此缺陷共存。driftWarned（第 59 行搬运）随之也永远用不上。
- 修复建议：把第 130 行的比较对象改为 carried 基线：`const auto prev = next.prevIds.find(name);`（next.prevIds 即上一份表的 id 快照）；或在本函数入口先 `const auto prevSnapshot = st.prevIds;` 再做 move。补一条单测：注入 {a:1} → 注入 {a:2}，断言第二次注入产生一次漂移告警（可经日志捕获面或暴露查询面断言），锁死该路径。
- 复核：独立复核员确认（编号 assets-0）

### 16. [中] `Engine/Scripting/ScriptFieldMeta.cpp:161` — 值编码出口 ValueToJson 无异常护栏，与其对偶 ParseValueJson（同文件 151-159 有 try/catch）不对称：String 值含非法 UTF-8 时 EncodeValue().dump() 抛 nlohmann type_error.316，异常穿过 BagSetValue（ScriptFieldBag.cpp:40）逃进编辑器 UI 回调；同时 Float/Double/Vec2 的非有限值被 dump() 静默写成 "null"，存档后字段静默退回脚本默认值。

- 模块：脚本桥（C++ 侧）
- 证据：ScriptFieldMeta.cpp:162 `return EncodeValue(kind, v).dump();` 无 try/catch；调用点 ScriptFieldBag.cpp:40 `Json val = Json::parse(ValueToJson(kind, v), nullptr, false);` 同样无护栏。vendored nlohmann/json.hpp:18521 证实 dump_escaped 在默认 error_handler_t::strict 下 `JSON_THROW(type_error::create(316, ...))`；json.hpp:18808-18814 证实 `dump_float` 对 `!std::isfinite(x)` 写 "null"。触发路径：InspectorPanel.cpp:1001-1003 `ImGui::InputText` 写入的 v.str 可含任意字节（ImGui 不校验 UTF-8），编辑后 InspectorPanel.cpp:1073 调 BagSetValue → 抛。非有限值路径：ImGui DragFloat/DragScalar 可键入 nan/inf 且 InspectorPanel.cpp:959/966 的 Clampf 对 NaN 比较恒 false 不过滤，EncodeValue 写 null → 存档 → ApplyJson 侧 warn 后取默认。同类崩溃本仓有前史（AGENTS.md 记载 CopyTag24 修的就是 nlohmann type_error.316 崩编辑器）。
- 修复建议：给 ValueToJson 包与 ParseValueJson 相同的 try/catch（失败返回空串，让 BagSetValue 返回 false 走红字路径）；并在 EncodeValue 的 Float/Double/Vec2 分支显式拒 std::isfinite 假值（返回 nullptr 或让调用方 warn），使该值要么保值要么响亮失败，不静默变 null。
- 复核：独立复核员确认（编号 scripting-bridge-0）

### 17. [中] `Engine/Audio/Spatial2D.h:22-35` — ComputeSpatial 不校验 NaN：src 或 listener.center 任一坐标为 NaN 时，衰减增益与声像双双产出 NaN，经 std::clamp 原样透传，最终被 MixVoices 末尾的母带限幅放大成整块 NaN 输出。

- 模块：音频
- 证据：Spatial2D.h:26 `d = std::sqrt(dx*dx + dy*dy)` 对 NaN 输入得 NaN；:29-30 的守卫 `maxDist <= ref || d <= ref`（NaN 比较恒 false）落空；:32 `outGain = 1.0f - (d - ref) / (maxDist - ref)` = NaN；:34 `outPan = std::clamp(dx / halfW, -1, 1)` 同样透传 NaN（std::clamp 对 NaN 返回原值）。下游 AudioEngine.cpp:41-45 PanGains 的 `std::clamp(pan,-1,1)` 与 AudioEngine.cpp:326 `std::clamp(p.volume, 0, 4)` 均为 NaN 透传，theta=NaN → cos/sin=NaN → gL/gR=NaN。AudioEngine.cpp:386-390 得 gL0/gR0=NaN，:469-470 `out[f*2] += sL*gL` 污染该帧，:494-504 限幅段 `peak = max(|NaN|,|NaN|)` = NaN（:497 `peak <= kKnee` 恒 false），:499-502 limited/gain 皆 NaN → 双声道整帧 NaN。循环/长时声部即持续输出 NaN。输入侧可达：C# `Audio.PlayAt(clip, worldPos, ...)` 的 worldPos 直接来自脚本（Audio.cs:61-74），或 AudioSourceWorldPos 取到 NaN 变换。本模块对 NaN 有既定洁癖（AudioEngine.cpp:50/54 SanitizeFx 用 `!(x >= 0.0f)` 惯用法），此处是缺口。
- 修复建议：在 ComputeSpatial 入口加 NaN 闸：`if (!(d >= 0.0f)) { outGain = 0.0f; outPan = 0.0f; return; }`（`NaN >= 0` 为 false，与 SanitizeFx 惯用法一致）；或在 PlayLocked 收口处对 p.volume/p.pan 做一次 NaN 归一（NaN → 0）。前者更贴近数据源，建议两者都加。
- 复核：独立复核员确认（编号 audio-1）

### 18. [中] `Engine/Audio/AudioEngine.cpp:797-822` — FadeVoice 不感知 voice 的 paused 态：对已挂起的声部下发「淡出到 0 并终结」后，包络因 MixVoices/AdvanceLocked 双双跳过 paused 声部而永不推进，声部既不被终结也不被回收。

- 模块：音频
- 证据：AudioChannel.cpp:225（StageBgmStop → engine->FadeVoice(id, 0, fadeSec, true)）与 AudioChannel.cpp:199（StageBgm 换曲对旧曲同款淡出）都会走到 AudioEngine.cpp:813-818 的慢速淡出路径。该路径只按 v.id/v.done 匹配（803 行），不看不看 v.paused。而推进侧 AudioEngine.cpp:376（MixVoices：`if (v.id == 0 || v.done || v.paused) continue;`）与 AudioEngine.cpp:511（AdvanceLocked 同款）都把 paused 声部整体跳过，fadeElapsed 永不累加 → 411-414 行的 `stopAtFadeEnd && fadeTo<=0 → done` 永不可达。可达场景：C# `Audio.Paused = true`（ScriptHost.cpp:304 → StageSetPaused → AudioEngine.cpp:891 把 Bgm 组/循环声部置 paused）后同帧或后续调 `Audio.StopBgm()`（默认 fadeSec=0.5）——即最常见的「进暂停菜单停音乐」。后果：① 该声部继续占用一个 voice 槽，流式 BGM（AudioMount.cpp:82，>1MiB 默认走流式）还继续持有一个已 fclose 不掉的 FILE* 与 256KiB 环；② AudioChannel.cpp:263-268 的回收扫描见 engine->VoiceAlive 仍为真，逻辑条目同留；③ 解除暂停后声部恢复，反而把这条 0.5s 淡出尾巴真实放出来（可闻的残留淡出）。fadeSec=0 的硬切路径（AudioChannel.cpp:227 → engine->Stop）不受影响，因为 Stop 直接置 done。
- 修复建议：在 FadeVoice 的慢速路径入口对 paused 声部做短路：若 targetVolume<=0 && stopWhenDone，因声部本不可闻，直接 `v.done = true; return true;`（语义等价于淡出完成，且立即释放槽位/句柄）；否则保持现状。等价做法是在 SetPaused(false) 恢复时对 stopAtFadeEnd 且 fadeTo<=0 的声部补一次终结判定，但前者更直接、也覆盖「暂停期间换曲」路径。
- 复核：独立复核员确认（编号 audio-0）

### 19. [中] `Editor/App/EditorAppScriptReload.cpp:99-112（配合 Editor/App/EditorAppScripts.cpp:196-203、Editor/EditorContext.cpp:464-466）` — InitScriptHostFrom 在「已有宿主走 A 线换装」失败时把 ctx_ 的脚本宿主指针清空后不恢复，且调用方不看返回值，导致编辑器整个会话丢失脚本绑定（静默无脚本运行）。

- 模块：编辑器主体
- 证据：EditorAppScriptReload.cpp:99 `ctx_.SetScriptHost(nullptr);` → :104 `host_->HotReloadAssembly(...)` → :110-111 失败只打 LEMON_WARN 并 `return false`，既不回填 `ctx_.SetScriptHost(host_.get())` 也不处置 host_。调用方 EditorAppScripts.cpp:198 `InitScriptHostFrom(dll);` 丢弃返回值，:220 仍 `return true`。此后 ctx_.scripts_ 恒为 nullptr 而 host_ 存活：ScriptTypeNames() 返回空表（EditorContext.cpp:312-315）；PlayBlockedByScripts() 因 host_ 非空返回 false（EditorAppScripts.cpp:223-227）→ 允许进 Play；ctx_.EnterPlay() 的 `if (scripts_)` 分支整段跳过（EditorContext.cpp:874-880，不 SetScriptBackend / 不 ResolvePlayScripts）→ Play 静默无脚本；之后用户修好代码再触发 TryHotReloadScripts，其成功路径只调 `ctx_.RefreshScriptsAfterReload()`（EditorAppScriptReload.cpp:207），该函数首行 `if (!scripts_) return 0;`（EditorContext.cpp:465）直接返回，却在 :214-215 打印「热重载完成 … Play 重装配 0 实例；类型 0 个」= 假成功。触发条件现实：会话内 File→打开项目 切到另一个带 Game/ 工程的项目，dotnet build 成功但 GameMain.Configure 抛异常（DomainManager.ReloadScript 的 LoadScript 失败即此路）。
- 修复建议：在 EditorAppScriptReload.cpp 的换装失败分支不要留孤儿态：要么按 host_->IsUserLoaded() 判断旧域是否仍可用并回填 `ctx_.SetScriptHost(host_.get())`，要么把 host_ 一并重置使「无宿主」状态自洽；同时让 EditorAppScripts.cpp:198 检查 InitScriptHostFrom 的返回值并红字上报。更稳妥的最小修法：在 TryHotReloadScripts 换装成功后（EditorAppScriptReload.cpp:206 之后）显式 `ctx_.SetScriptHost(host_.get())` 再调 RefreshScriptsAfterReload()，一次修复两种失同步。
- 复核：独立复核员确认（编号 editor-app-0）

### 20. [中] `Editor/App/EditorAppScriptReload.cpp:206-215` — TryHotReloadScripts 整域换装前后不维护 ctx_ 的宿主指针；换装失败后旧 ALC 已被卸载，编辑器却仍持有一个「看起来健康」的宿主与过期类型表，面板继续按旧域数据操作。

- 模块：编辑器主体
- 证据：EditorAppScriptReload.cpp:206 `host_->HotReloadAssembly(dll.c_str())` 前后没有任何 `ctx_.SetScriptHost` 处置（对比同文件 :99 的「不变量先行」注释，其明确理由是 Profiler 每帧经 ctx.Scripts() 调 GcAllocated）。托管侧 Engine/Scripting/dotnet/Lemon.Entry/DomainManager.cs:198-222 证明 ReloadScript 先 `ResetManagedStatics(hotReload:true)` + `oldAlc.Unload()` 再做 `LoadScript`，失败即 :223-227 返回 false——此时用户程序集已没了。而 Engine/Scripting/ScriptHost.cpp:889-897 只在 `info.ok` 时清 `behaviourNames_`/`scriptFieldTypes_`，失败路径这些表保持旧内容且 `userLoaded_` 仍为 true。后果：EditorContext.cpp:312-322 的 ScriptTypeNames()/ScriptFieldTypes() 继续返回已死域的旧表，InspectorPanel.cpp:1368-1371 的脚本槽 combo 仍列出死类型、:905-920/:1065-1071 仍对死域做 field_get/field_set；EditorAppScripts.cpp:223-227 的 PlayBlockedByScripts() 报「未阻断」，Play 带死脚本世界开跑——正是 AGENTS.md 点名要避免的「静默降级 = 游戏在跑脚本没生效」隐性 bug。
- 修复建议：把 InitScriptHostFrom 的同款不变量搬到 TryHotReloadScripts：换装前 `ctx_.SetScriptHost(nullptr)`，成功则 `ctx_.SetScriptHost(host_.get())`，失败则保持 nullptr（并让 PlayBlockedByScripts/「重新编译脚本」菜单可用性与该状态一致，例如改为按 ctx_.Scripts() 而非 host_ 判定）；另建议 ScriptHost 在换装失败时也清 behaviourNames_/scriptFieldTypes_ 并把 userLoaded_ 置 false，让查询面自行失效。
- 复核：独立复核员确认（编号 editor-app-1）

### 21. [中] `Editor/Panels/AnimationPanel.cpp:2101（DrawFolderCreate）、:1993（DrawSetModals）、:792（DrawSheetPicker）、:1174（DrawClipPickModal）；入口 Editor/Panels/AssetBrowserPanel.cpp:241、:310` — Animation 面板四个模态（文件夹创建框/新建集/选帧对话框/从 .clip 复制）没有 Play 只读守卫，而其同类写路径（QuickCreateSegment:1673、CommitSegRename:1853、DuplicateSegment:1919、CreateAnimEvent:2649）和同门 DrawEventModal:2722 都有——Play 中可直接从 AssetBrowser 右键打开并点「创建/添加/替换为」，在只读态写资产文件。

- 模块：编辑器其余面板
- 证据：DrawEventModal 顶部有 review F8 加的守卫：AnimationPanel.cpp:2722-2725 `if (app.Ctx().Playing()) { evModalOpen_ = false; return; }`，注释明言「Play 中写盘会撞装载冻结门」。但 DrawFolderCreate（:2101）、DrawSetModals（:1993）、DrawSheetPicker（:792）、DrawClipPickModal（:1174）四个函数既无 ro 参数也无 Playing() 判断，其动作钮（:2155 创建、:2034 创建、:1076 添加、:1100 替换为、:1195 选择 .clip）直接调 TryCreateClip/TryCreateSet/SetGridSlice+RescanAssets/AppendClipFrames。入口侧 AssetBrowserPanel.cpp:241（文件夹右键「从此文件夹创建动画」）、:310（空白右键「新建动画集…」）均无 !Playing() 门（:313 的 OpenAnimControllerCreate 路径里 AnimControllerPanel::DrawCreateForm:632 有 ro 守卫，形成对照）；OnGui 中这四个 Draw 也是无条件调用（AnimationPanel.cpp:2926-2930）。因此 Play 态右键文件夹 → 创建框 → 「创建」即落盘 .clip；选帧模态 → 「添加」即写 .meta + Rescan。对照「Play 中只读（快照语义）」口径，属契约打穿。
- 修复建议：仿 DrawEventModal 在四个模态函数首行加 `if (app.Ctx().Playing()) { wizOpen_/setCreateOpen_/pickOpen_/clipPickOpen_ = false; return; }`；并在 AssetBrowserPanel.cpp:241/310 两个菜单项加 `!ctx.Playing()` 启用条件（与 :313 路径对齐），双判防注入/竞态。
- 复核：独立复核员确认（编号 editor-panels-1）

### 22. [中] `Engine/Scripting/dotnet/Lemon.SDK/StateBag.cs:51` — IsMigratable 把 enum 放进白名单（t.IsEnum → true），与同一函数下方注释、AGENTS.md 纪律以及 M8.5 批⑤ 的既定口径直接矛盾：用户 OnHotReloadOut 里 bag.Set("st", St)（不转 int）会静默丢状态并钉住旧 ALC。

- 模块：SDK 互操作核心
- 证据：StateBag.cs:51 `if (t.IsPrimitive || t.IsEnum || ...) return true;` —— enum 不是 IsPrimitive，t.IsEnum 是唯一放行 enum 的项。而 StateBag.cs:53-56 的注释明写「注意 enum 走 IsEnum 但**不**安全：装箱值类型来自旧域 ⇒ pin 旧 ALC 且新域 `raw is not T` 必失败——自动保值把 enum 转 long 入包，绕开这一坑（M8.5 批⑤）」。AGENTS.md 亦把「StateBag.Set<T> 不能吃 enum（自动保值转 long）」列为既定设计；ScriptFields.cs:409-410 的自动保值正是为此把 enum 转 long。真实后果链：StateBag 字典由 Behaviours.s_hotBags 跨域持有（Behaviours.cs:71，Lemon.SDK 在常驻 ALC，故字典本身存活），但装箱值 Type 来自旧 collectible ALC → 新域 TryGet<T> 的 `raw is not T`（StateBag.cs:40）恒真 → 状态静默丢失 + 旧 ALC 无法卸载（HotReloadLeakCount 计数）。实证：demo/svr-test/Assets/Scripts/GameFlow.cs:357 作者被迫手写 `bag.Set("st", (int)St);`、:373 `if (bag.TryGet("st", out int st)) St = (State)st;` 绕开此坑——说明限制是真的、而 public Set<T> 这个口子无任何护栏。（docs/EngineDesign/04-CSharp-Scripting.md §6 M4.5 注记仍写「可迁移 = 基元值类型 / 枚举」，与上述三项冲突，修代码时需同步改该行。）
- 修复建议：把 enum 从白名单剔除：改为 `if ((t.IsPrimitive && !t.IsEnum) || t == typeof(float) || t == typeof(double) || t == typeof(decimal)) return true;`（IsPrimitive 对 enum 本为 false，删 t.IsEnum 即可）。同时给用户一个不手抛的出路：加 `Set<TEnum>(string key, TEnum value) where TEnum : struct, Enum` 重载，内部 `Set(key, in Convert.ToInt64(value))`（读侧照 GameFlow.cs:373 的 `TryGet(..., out long/int)` 模式）；并在 04 §6 勾掉「枚举」二字使文档与代码一致。
- 复核：独立复核员确认（编号 sdk-interop-0）

### 23. [中] `Lemon/Engine/Scripting/dotnet/Lemon.Entry/Batch.cs:44` — 批量系统异常自动禁用的 SysState.Disabled 不在换域清场范围内——热重载后 C++ 侧重拉了注册表（disabled 复位）会重新构造该系统的帧，C# 侧却因 st.Disabled 永久 continue，系统在新域静默哑火且无任何红字。

- 模块：C# 宿主入口
- 证据：Batch.cs:38-44 定义 s_states/SysState，Batch.cs:99-104 连续 60 帧异常后置 st.Disabled=true 并回写 fr->Disabled；Batch.cs:73 `if (st.Disabled) continue;` 是无提示跳过的唯一闸。s_states 全文件仅 Batch.cs 引用（无任何重置入口），ResetManagedStatics（DomainManager.cs:89-102）只清 Lemon.Scripting 注册表，不清 Entry 侧 Batch 态。C++ 侧重载成功后 batchPulled_=false（ScriptHost.cpp:890-891）→ PullBatchRegistry 重建 batch_（ScriptHost.cpp:901-927，disabled 归 false）→ 下一帧照样为该系统构造 BatchSystemFrame；于是只有托管侧把它按住：帧存在、被静默跳过、fr->Disabled 不再回写，C++ 也永远不会再禁用。仅当新域系统数变化（Batch.cs:60 s_states.Length != n 重建）才顺带复活，否则直到编辑器重启。用户“改错→禁用→修复→热重载”的标准迭代闭环断在此处。
- 修复建议：在 Batch.cs 增 internal static void Reset()（s_states = Array.Empty<SysState>()，连同 ConsecutiveBadFrames 一起归零），由 DomainManager.cs:101 的 ResetManagedStatics 调用（换域/卸载/热重载三径共用）；lemon_play_reset 是否一并复活可另行评估（当前 Play 复位不清符合“保留现场”口径，但建议至少在文档注明跨域行为）。
- 复核：独立复核员确认（编号 sdk-entry-1）

### 24. [中] `Lemon/Engine/Scripting/dotnet/Lemon.Entry/DomainManager.cs:89` — 换域清场单点 ResetManagedStatics 漏掉 Lemon.SceneManager 的静态事件面——热重载后旧域的 sceneLoaded/sceneUnloaded/activeSceneChanged 订阅不褪订，与新域 Configure 重订的订阅并存，换场事件双发（且每次重载累加一份），并钉住旧 ALC。

- 模块：C# 宿主入口
- 证据：ResetManagedStatics（DomainManager.cs:89-102）清了 Behaviours/Scripting/Events/AnimEvents/UI/SceneOps/Anim/Table/Time，唯独没有 SceneManager；而 Lemon.SDK/SceneManager.cs:119-121 三个 public static event 只有 PlayReset()（SceneManager.cs:353-361，注释明言“订阅表保留”），没有换域 Reset。对照同点位的两面：Events.cs:105-110 Reset() 清 s_handlers、GameUI.cs:390-396 Reset() 清 s_handlers——唯独 SceneManager 不清。消费者把“与 UI.Events 同生命周期”当既定契约写在代码里：demo/svr-test/Assets/Scripts/GameMain.cs:36-38「Configure 随域重建重跑，订阅随之重订；热重载后换场回调不断链」+ SceneManager.sceneLoaded += GameFlow.OnSceneLoaded；TestScript.cs:105-110 同样在 Configure 订这三个事件。实际语义相反：旧域 handler 经共享 SDK（Lemon.UI 等）对活引擎产生副作用（旧域静态 St/battleScene 已冻结），下一次换场即双发；全局无任何 -= ，N 次重载 = N+1 个 handler。疑点：本机旧 ALC 本就必 pin（ADR-010 修订，tests/script/main.cpp:296-308 断言 unloaded==0），所以泄漏面被既有已知问题掩盖，主要暴露面是重载后换场双发。
- 修复建议：在 Lemon.SDK 增加 internal static void Reset()（清空 sceneLoaded/sceneUnloaded/activeSceneChanged 三事件 + s_completed/s_awaitOnce/s_allowMirror/s_names/s_inFlight，与 Events.Reset 同点位），并在 DomainManager.cs:97 的 ResetManagedStatics 里补一次 Lemon.SceneManager.Reset()——F37 单点清单增项，避免再犯“漏改其一”。
- 复核：独立复核员确认（编号 sdk-entry-0）

### 25. [中] `Templates/vs-survivor/Assets/Scripts/PlayerCombat.cs:54` — _blades（刃实体句柄表）不进热重载包，而注释宣称“刃实体经 UpdateBlades 自愈重建轨道”——实际是旧刃留在世界里（Hazard 常驻伤害）+ 每帧补一批新刃，环绕刃数量与伤害区随热重载次数叠加。

- 模块：模板与样例
- 证据：`PlayerCombat.cs:54` `private readonly List<ulong> _blades = new();` 是实例字段；`PlayerCombat.cs:377-387` OnHotReloadOut 只存 `_bladeCount`（键 "blades"）不存句柄表（List<ulong> 本就不在 StateBag 白名单，见 `StateBag.cs:49-57`）；`Behaviours.cs:222` 热重载后 `slot.Factory()` 造全新实例 → `_blades` 为空；`PlayerCombat.cs:235-239` `while (_blades.Count < _bladeCount)` 于是重新 `Instantiate.Prefab(_bladePrefab, …)` 一批新刃。而旧刃实体仍在 Play 世界中（热重载只换 C# 域、不动 World），且 Blade prefab 只挂 Hazard、无自移动脚本（`Editor/Templates/VsTemplateGen.cpp:2237-2243`）——旧刃自此冻结在原地，仍由 `Engine/Systems/Systems.cpp:996-1030` 的 Hazard tick 持续掉血（dps 6 / radius 44）。`PlayerCombat.cs:375-376` 的注释“刃实体经 UpdateBlades 自愈重建轨道”与实现不符：UpdateBlades 只会 spawn，不会重新认领既有实体。
- 修复建议：让刃可被重新认领：在 `GameMain.Configure` 注册一个 `IForEachSystem`（Query.With<Hazard,Transform2D> 或加专用 tag 组件）维护一份静态刃句柄登记表，`OnHotReloadIn` 后由它回填 `_blades`；或在 OnHotReloadIn 里先 `Instantiate` 前扫出既有刃（按 Meta.PrefabId == GuidLow32.Of(_bladePrefab)）再补差，避免重复生成。
- 复核：独立复核员确认（编号 template-samples-3）

### 26. [中] `Templates/vs-survivor/Assets/Scripts/PlayerCombat.cs:143` — Start()→LoadTables() 在热重载后重跑，把 OnHotReloadIn 刚恢复的 _bladeCount 覆盖回表值，且把 Shooter.Interval 重置回表值——射速升级（kind 2）每次热重载都被静默吞掉，bag 里 "blades" 的存取round-trip 是死代码。

- 模块：模板与样例
- 证据：`PlayerCombat.cs:398` `if (bag.TryGet("blades", out int n)) _bladeCount = n;` 恢复（例：升级后 3）；紧接着同一 tick 的 `Start()`（`PlayerCombat.cs:112`）→ `LoadTables()`，`PlayerCombat.cs:143` `if (blade.Count > 0f) _bladeCount = (int)blade.Count;` 无条件写回表值（`Editor/Templates/VsTemplateGen.cpp:174` weapons.tab blade 行 count="2"）→ 恢复值被覆盖，`PlayerCombat.cs:386` `bag.Set("blades", _bladeCount)` 的往返无效。同函数 `PlayerCombat.cs:145-149` 还把 `Shooter.Interval` 写回表值 0.12，而 `ApplyOption` case 2（`PlayerCombat.cs:302-304`）把它乘 0.85 降下来——该字段根本没进包（`PlayerCombat.cs:377-387` 只存 time/kills/best/dead/revive/pending/rotation/blades），组件值又活不过 LoadTables，于是每次热重载射速升级归零。（Stats.MoveSpeed/PickupRadius、Health.Max/Cur 是玩家实体上的组件且不被 LoadTables 触碰，故能存活——只有 Interval 与 _bladeCount 中招。）
- 修复建议：把 LoadTables 改成“仅首局生效”：Start 里 `if (!_tablesLoaded) { LoadTables(); _tablesLoaded = true; }`（_tablesLoaded 随实例重建天然为 false，正好区分首局与热重载重挂）；或把 `Shooter.Interval` 也纳入 OnHotReloadOut/In（`bag.Set("interval", sh.Interval)`），并让 LoadTables 的 blade/shoot 写入加 `if (!_resumed)` 条件。
- 复核：独立复核员确认（编号 template-samples-2）

### 27. [中] `Templates/vs-survivor/Assets/Scripts/LoadingScreen.cs:82` — LoadingScreenDriver.Update 只往 UI staging 里写、从不调 UI.Apply()——加载进度条/提示文字永远到不了引擎，加载屏在装载期根本不显示；文档承诺的 holdGate 门控形态（LoadingScreen.cs:11-13）下更是全程无屏。

- 模块：模板与样例
- 证据：`GameUI.cs:176-177` 明确“不 Apply = 不生效（引擎拉取的是 ready）”；`GameUI.cs:177-209` `Apply()` 才把 staging 搬进 `s_ready`，`GameUI.cs:331` `PullOps` 只读 `s_ready`；`Engine/Scripting/ScriptHost.cpp:1057-1068` 宿主每帧拉的就是 ready。而 `LoadingScreen.cs:78-97` 整个 Update 只有 `UI.SetAttr`（:83）、`UI.SetText`（:84）、`UI.Hide`（:93），无一处 `UI.Apply()`；`LoadingScreen.cs:52` `Begin` 里的 `UI.Show(Doc, modal: true)` 同样没 Apply。装载期只有 DDOL 的 GameFlow 在 tick（`GameFlow.cs:82-83` Loading 分支空转、不 Apply），Pause/Results/Hud 文档此时都未装载，故没有任何其它脚本代为提交。实际可见行为靠“别人顺手 Apply”兜底：激活帧 `PlayerHud.cs:32` Start 的 Apply 才把 Show(loading)+积压的 bar 一起冲出去，与 `PlayerHud.cs:48` 的 Apply 差一拍，`LoadingScreen.cs:93` 的 Hide 又要等下一帧——加载屏只在装载完成后闪 1 帧且被 HUD 压住；holdGate 形态下战斗场未激活、PlayerHud 不存在，加载屏永不出现。`docs/Manual/10-ui.md:52` 也写着“忘了调 = 屏上不动”。测试覆盖缺口：`grep -rn "load-bar\|loading" tests/` 零命中，无任何用例断言这些 op 抵达引擎。
- 修复建议：在 `LoadingScreen.cs:83-85` 之后补 `UI.Apply();`，`isDone` 分支（:93）Hide 后也补一次；`Begin`（:52）Show 后立即 `UI.Apply()`。可顺手在 script-tests 加一条：驱动 Update 后拉 lemon_ui_ops_pull 断言 load-bar 的 SetAttr 入列。
- 复核：独立复核员确认（编号 template-samples-1）

### 28. [中] `Editor/Panels/InspectorPanel.cpp:1085` — 脚本字段轨 Undo 的状态机有三个洞：配对键用 `&fd`（manifest 描述符地址，与实体无关）、guid 为 0 也参与配对、交互结束沿只认控件释放那一帧 → 结束帧该行没被提交（窗口/脚本段被折叠、行被滚出裁剪区、切换选中）时 ended 永远为真不了，sfUndoField_ 永不清零；随后在另一实体上编辑同名字段会因 guid 不匹配被静默跳过，那次编辑从此没有 Undo。

- 模块：属性面板
- 证据：InspectorPanel.cpp:1086-1100：`if (changed && sfUndoField_ != (const void*)&fd)` 只按描述符地址判重（`fd` 来自 ctx.ScriptFieldTypes() 的按类 vector，跨实体同地址），`sfUndoField_ == &fd && sfUndoGuid_ == guid && ended` 才入栈；sfUndoGuid_ 初值 0 而 guid 在无 Meta 实体上也是 0（:936-937），可跨实体错配后经 PushScriptFieldUndo(guid=0) → Undo 时 FindByGuid(0) 落到错误实体。ended 依赖 `ImGui::IsItemDeactivatedAfterEdit()`（imgui.cpp:6643 = IsItemDeactivated() && HasBeenEditedBefore；IsItemDeactivated 比 DeactivatedItemData.ID 与 LastItemData.ID，imgui.cpp:6639），而 imgui.cpp:5892 `if (g.DeactivatedItemData.ElapseFrame < g.FrameCount) g.DeactivatedItemData.ID = 0;` 决定该信号只在释放后那一帧有效、且该帧必须真的提交了该行。对照组件属性轨 :1851 显式要求 `guid &&`，脚本字段轨没有。组件轨同款漏判也有（错过 deactivated 时 :1861-1863 会把空闲快照刷成改后值 = 该次编辑不进 Undo）。
- 修复建议：配对键改为 (guid, &fd) 且要求 guid != 0（与 :1851 同口径）；在 OnGui 槽循环结束/行未绘制时把 sfUndoField_ 清掉（或加帧号超时兜底）；组件属性轨的空闲快照刷新也加同款护栏。
- 复核：独立复核员确认（编号 editor-inspector-4）

### 29. [中] `Editor/Panels/InspectorPanel.cpp:637` — 字段级重置把临时 std::string 的 c_str() 传给 PushPropertyUndo，Record.name 是 const char*，临时串在调用结束即销毁 → 悬垂指针入栈；这是 AGENTS.md 明列的「UndoStack::Record.name 须传字面量」坑的同类残留（本文件其余入栈点都是字面量或注册表静态名，仅此一处）。

- 模块：属性面板
- 证据：InspectorPanel.cpp:637-639 `ctx.PushPropertyUndo(("重置 " + std::string(meta.name) + "." + f.name).c_str(), guid, meta.id, before, ...)`；EditorContext.cpp:966 `undo_.Push({name, [...]})` 只拷指针；UndoStack.h:27 `const char* name = "";`。对照：:1098/:1797/:1858 均传字面量，:1858 的 meta.name 来自 ComponentCatalog.cpp:459 `reg.Register({#Name, ...})` 字面量（静态存储，安全）。当前 Record.name 无读取方（仅 EditorAppSmoke.cpp:1086 读 Records().size()），故暂无崩溃，但任何将来读 name 的界面（Undo 历史/tooltip）都会 UAF。
- 修复建议：本处改传字面量（如 "重置字段"，组件/字段名已在 LEMON_LOG 别处可查），或把 UndoStack::Record.name 改为 std::string 并同步所有调用点；后者能一次性根除该类坑。
- 复核：独立复核员确认（编号 editor-inspector-2）

### 30. [中] `Editor/Panels/HierarchyPanel.cpp:88（同族：:176、:274、:557、:584；Editor/Panels/ViewportPanels.cpp:378、:586、:622）` — 面板在 Play 可达路径上无条件置 ctx.dirty = true，违反 EditorContext 全族遵守的「Play 中编辑不动编辑侧脏标记（决议 #5）」约定；Stop 后场景显示有未保存更改但实际与盘上逐字节一致。

- 模块：编辑器其余面板
- 证据：EngineContext 每个变更入口都写 dirty = !Playing()（EditorContext.cpp:387/415/433/531/561/737/748，头文件 EditorContext.h:157 注释「Play 中编辑落 Play World（决议 #5）——dirty 不置位（Stop 即丢，不动编辑侧）」）；而 HierarchyPanel.cpp:88 CommitRename（F2/右键/叶子双击入口均无 ro 门，Play 中可改名）在 memcpy 后直接 ctx.dirty = true，同文件 :176（UI Document 弹窗创建）、:274（空白拖放摘根）、:557（拖到节点挂接）、:584（右键脱离父级）、ViewportPanels.cpp:378（视口拖入摘根）、:586（Gizmo 拖拽每帧更新，注释明说 Play 中也可编辑）、:622（CancelGizmoDrag）共 8 处同型。ExitPlay（EditorContext.cpp:896-933）按快照重建 editScene 但不碰 dirty，BackfillGuids(:1026) 也不清；dirty 直接驱动标题/状态栏「●」（EditorApp.cpp:816、EditorAppChrome.cpp:449）与切场景/开项目的未保存确认（EditorAppActions.cpp:26/32/103）。另 :622 在编辑态 Esc 取消拖拽（世界已恢复起点快照、零净变更）时也置 dirty = 纯误报。
- 修复建议：8 处统一改为 if (!ctx.Playing()) ctx.dirty = true;（与相邻的 Undo 守卫同形）；更彻底的做法是在 EditorContext 加一个 MarkSceneDirty() 收口 !Playing() 规则，面板只调它，避免下次新增路径再漏。CancelGizmoDrag 的置位应整体删除（恢复快照 = 无净变更）。
- 复核：独立复核员确认（编号 editor-panels-0）

### 31. [中] `Engine/Scripting/dotnet/Lemon.SDK/GameUI.cs:237` — UI.* 写口不归一 null：Apply() 内经 EstimateBytes() 取 op.A/B/C/D.Length，任一处为 null 即 NullReferenceException，整批 staging 丢失；SetItems 的 items 为 null 则在入队前就抛 ArgumentNullException。

- 模块：SDK 功能面
- 证据：SetText/SetAttr/SetStyle/SetInnerRml/Show/Hide/SetItems 均把参数原样存进 RawOp（GameUI.cs:119-131、135-139、142-147、150-154、158-162、171-172，RawOp.A="" 的初值被 doc/key/text 覆写且无判空）；Apply() 第一件事就是 EnsureArena(s_arenaLen + EstimateBytes())（GameUI.cs:181），而 EstimateBytes 直接 `op.A.Length + op.B.Length + op.C.Length + op.D.Length`（GameUI.cs:237）→ UI.SetText("hud","hp",null) 后调用 UI.Apply() 必抛 NRE（PutStr 本身有 IsNullOrEmpty 护栏，GameUI.cs:258，说明只有估算路径漏防）；SetItems(doc,c,t,null) 走 `new List<UiItem>(items)`（GameUI.cs:170）直接 ArgumentNullException。爆炸半径：异常从脚本 Update 逃逸后被 Behaviours.SafeCall 逐实例捕获（Behaviours.cs:372-379），打红字且当批 UI 写全丢，连续 60 帧后该行为体被自动禁用（Behaviours.cs:374-378）——一次 null 入参即可让某脚本的 HUD 永久哑火。同库其他跨界入口都判空（NativeApi.cs:172/185/206/226/254/270/334/348/379/397/409/419/430/464/506，Audio.cs:32-37），GameUI 是唯一例外；TestUiSdk 只喂正常串（tests/script/main.cpp:2138-2296），该路径无覆盖。
- 修复建议：写口统一归一 null：把 Show/Hide/SetText/SetAttr/SetClass/SetStyle/SetInnerRml/SetItems 的 string 参数改 `string?`，在 new RawOp{...} 处以 `?? ""` 落值（或 RawOp 构造器里 A/B/C/D = (x ?? "")）；SetItems 增 `if (items == null) { 红字一次; return; }`；EstimateBytes 同步改 `(op.A?.Length ?? 0) + ...` 作第二道防线。补 script-test：SetText(...,null)+Apply 不抛且产出空串 op。
- 复核：独立复核员确认（编号 sdk-features-0）

### 32. [中] `Editor/Panels/HierarchyPanel.cpp:440（成员声明 Editor/Panels/BuiltInPanels.h:67）` — openedOnce_（首见节点默认展开的永久记录集）只增不清：换场景、进出 Play、删除实体都不清理，Play 世界运行时每生成一个实体就往里插一条，长会话单调增长。

- 模块：编辑器其余面板
- 证据：HierarchyPanel.cpp:440 `if (!first.IsNull() && openedOnce_.insert(e.id).second) flags |= DefaultOpen;`；openedOnce_ 为 std::unordered_set<uint64_t>（BuiltInPanels.h:67），全文件仅此一处 insert、无 erase/clear（grep 确认）。DrawNodeRow 对 ctx.ActiveScene() 生效，Play 中 ActiveScene = Play 场景（EditorContext.h:145），故 Play 期运行时 spawn 的实体同样逐条入集；ExitPlay 只重建场景不清面板态。Entity id 含 entt 版本位（Scene.cpp:18 registry_.create()），回收槽会得到新 id、默认展开语义仍正确——问题只在无界增长（每条约 32-48 字节，十万级 spawn 即数 MB 且永不回收）。
- 修复建议：在 EnterPlay/ExitPlay 或场景切换处清空（该集合只需在单个场景的渲染会话内有效），或改为带上界封顶（超限 clear）的容器；最小改动 = HierarchyPanel::OnGui 里检测到场景代数/目标变化时 openedOnce_.clear()。
- 复核：独立复核员确认（编号 editor-panels-2）

### 33. [中] `Editor/Panels/AssetBrowserPanel.cpp:207、:295（被调方 Editor/Assets/AssetDatabase.cpp:95-121）` — AssetBrowser 每帧对全量资产库做两次无缓存全扫（Directories 为 O(条目×目录数) 的线性 find 串，EntriesInDir 每次新建 vector），且网格对所有条目全量提交、无 clipper——大项目下是可持续察觉的每帧开销（Hierarchy 面板性②已做同款裁剪，此处未做）。

- 模块：编辑器其余面板
- 证据：AssetBrowserPanel.cpp:207 `for (const std::string& d : db.Directories())` 与 :295 `for (const AssetEntry* e : db.EntriesInDir(entryDir))` 都在 OnGui 每帧执行。AssetDatabase::Directories（AssetDatabase.cpp:108-121）对每个条目沿目录链上行，每级都对累积 dirs 向量做 std::find 线性查重 → O(E×深度×D) 次 string 比较；EntriesInDir（:95-106）为 O(E) 扫描 + 每帧一次 vector<const AssetEntry*> 分配。条目循环（:295-301）对目录内全部资产逐个 DrawItem（:442 PushID + 按钮 + drawlist），无 ImGuiListClipper——对照 HierarchyPanel.cpp:211-219 的 kClipThreshold=256 clipper 路径（注释：「万级全画曾是 ui 段 87% 占比」）。此项为静态复杂度推断，未实测（纪律禁止运行构建/压测）。
- 修复建议：Directories()/EntriesInDir() 的结果按 Rescan 世代号缓存（AssetDatabase 内加 uint64_t scanEpoch_，Rescan 时 ++，面板按 (dir, epoch) 命中缓存），目录列表直接在 Rescan 时构建；条目网格在超过 ~256 项时引入 ImGuiListClipper（与 Hierarchy 同阈同性质）。
- 复核：独立复核员确认（编号 editor-panels-3）

### 34. [中] `Editor/Assets/ProjectWizard.cpp:306` — BuildGameProject 把未经转义的任意文件路径拼进 popen 命令串——项目名做了 shell 元字符白名单（IsValidProjectName，注释明确点名 popen 注入），但父目录是向导自由输入、csproj/outDir 全链派生自它，`"`/`$`/反引号可击穿双引号导致命令注入或编译命令静默失败

- 模块：编辑器工具链
- 证据：ProjectWizard.cpp:306-307 `cmd = "dotnet build \"" + csprojAbs + "\" ... -o \"" + outDir + "\" 2>&1"` → 319 `LEMON_POPEN(cmd.c_str(), "r")`；ProjectWizard.cpp:66-69 注释自述「名字还拼进 popen 双引号命令串（POSIX sh 在 "..." 内仍展开 $(...) 与反引号 = 命令注入）」并据此只给 d.name 立白名单（70-80），而 d.parentDir 零校验（82-97 只查非空/存在性）；parentDir 来自自由文本 InputText（Editor/App/EditorAppChrome.cpp:951 → 968 `d.parentDir = wizParent_`），项目根 = absolute(parentDir)/name（ProjectWizard.cpp:93）；入参 csproj 由目录迭代器取任意 .csproj 绝对路径（Editor/App/EditorAppScriptReload.cpp:60-67），outDir = ProjectRoot+"/.lemon/bin"（Editor/App/EditorAppScripts.cpp:196、EditorAppScriptReload.cpp:175/197）——两条路径都可含 shell 元字符
- 修复建议：把 #32 的白名单/转义延伸到 parentDir 与派生路径：最小改法是对两条路径统一拒绝或转义 `"`、`$`、`` ` ``、`\`、`;`、`&`、`|`、换行后再拼串；根治按 308-310 行注释已计划的进程抽象落地——POSIX 用 posix_spawn/execvp 走 argv（不经 shell）、Windows 用 CreateProcessW，popen 分支整体删除
- 复核：独立复核员确认（编号 editor-tooling-0）

### 35. [中] `Editor/Assets/AssetDatabase.cpp:844` — Rescan 用 vector + std::find 做「消失文件」判定，每轮重扫 O(n²) 次字符串比较，且跑在 UI 线程上（watcher 500ms 轮询每次保存都触发）——与本文件已修两次的同类卡顿（#24 引用语料增量、#31 哈希缓存）属同一缺陷族，CPU 侧漏网；同函数内 FindByGuid/FindBySpriteId 也是 O(n) 线性扫，被逐文件循环调用构成第二处 O(n²)

- 模块：编辑器工具链
- 证据：AssetDatabase.cpp:723 `std::vector<std::string> seenPaths;`、738 `seenPaths.push_back(rel)`、843-844 `for (auto& [path, prev] : old) { if (std::find(seenPaths.begin(), seenPaths.end(), path) != seenPaths.end()) continue;`——|old|×|seen| 次全串比较；触发路径 = Editor/App/EditorApp.cpp:551 `watcher_.ConsumeDirty() → RescanAssets()` → EditorAppActions.cpp:140 `db.Rescan()`（UI 线程）；同函数 801/804 在新资产分支调 `FindByGuid`/`FindBySpriteId`（两者实现为 entries_ 线性扫，见 34-72 行），fresh 项目（无 manifest 记账）逐文件各走一遍；对照 746-761 行 #31 注释自述「watcher 500ms 轮询任一改动 = 全量同步 IO 卡 UI 线程」——修的是 IO，未修同轮的 CPU 平方
- 修复建议：seenPaths 改 `std::unordered_set<std::string>`（或直接判 `old.count(path)`，old 本就是 unordered_map）；同时给 AssetDatabase 维护 path/guid/spriteId → index 的哈希索引（Rescan 重建 entries_ 时一次建成），把 FindByGuid/FindBySpriteId/GenerateUniqueGuid 内的线性扫降为 O(1)
- 复核：独立复核员确认（编号 editor-tooling-1）

### 36. [中] `tests/engine/EcsTests.cpp:1639` — 「旧档 DestroyQueueTag 拒读」防线用例把 tag 放在实体级（components 的兄弟键），而引擎拒读守卫只在 tag 位于 components 内部时触发——用例根本走不到守卫，断言恒真。

- 模块：引擎单测（核心域）
- 证据：EcsTests.cpp:1639-1640 构造的档展开为 `{"schemaVersion":2,"name":"lz","entities":[{"components":{"Transform2D":{"pos":[5,5]}},"DestroyQueueTag":{}}]}`——"DestroyQueueTag" 与 "components" 同级挂在实体对象上。读侧 ReadEntity 只遍历 `ent.at("components")`（Engine/Serialization/SceneArchive.cpp:230 之后的 :232-243 循环），实体级兄弟键永不被查；真正的守卫是 :241 `if (std::strcmp(m->name, "DestroyQueueTag") == 0) continue;`，仅当 tag 在 components 内才生效。写侧历史形态恰是把 tag 写进 components（SceneArchive.cpp:176 的跳过逻辑正对 comps[m.name]），故用例自称的「历史版本写出的形态」与真实旧档不符。结果 :1648 的 `Expect(dst5.AliveCount() == 1 && ... && !dst5.Has<DestroyQueueTag>(first5), "legacy tag refused on read (no zombie marker)")` 恒真；若 :241 守卫回归，真实旧档会造出永生僵尸而本用例毫无察觉。
- 修复建议：把夹具改成 tag 位于 components 内部：`{"components":{"Transform2D":{"pos":[5,5]},"DestroyQueueTag":{}}}`，并在断言里加 `dst5.Has<Transform2D>(first5)` 作为对照组（证明实体确实被读到、只拒 tag 不拒邻居），让 :241 的守卫真正被跑到。
- 复核：独立复核员确认（编号 tests-engine-core-1）

### 37. [中] `tests/engine/PostFxTests.cpp:98` — 冲击波池满员顶替只断言了数量（== kMaxWaves），注释宣称的「第 5 波顶替最老（FIFO）」无任何断言覆盖——顶错方向（顶掉最新）也照样全绿。

- 模块：引擎单测（核心域）
- 证据：PostFxTests.cpp:94-98 连发 5 波（中心 0.2/0.4/0.6/0.8/0.5），:99 仅 `Expect(fx.ActiveWaves() == PostFx::kMaxWaves, "pool caps at kMaxWaves")`；:98 行注释「第 5 波顶替最老」未被验证。实现（Engine/Renderer/PostFx.cpp:122-129）满员时整体前移 `waves_[i - 1] = waves_[i]` 后写末槽（队首出队）；若改成写首槽/顶掉最新，ActiveWaves() 仍为 4 → 用例无感。专为此设计的公开断言面 `PostFx::WavesSnapshot(WaveView out[kMaxWaves])`（Engine/Renderer/PostFx.h:99-105）在全仓测试中零调用（仅 GameEntry.cpp:1412 的 smoke 消费）。
- 修复建议：在 :99 之后加：`PostFx::WaveView wv[PostFx::kMaxWaves]; const uint32_t n = fx.WavesSnapshot(wv); Expect(n == PostFx::kMaxWaves && wv[0].center.x == 0.4f && wv[3].center.x == 0.5f, "pool evicts oldest (FIFO), newest kept")` —— 钉住 0.2 被顶、其余保序、第 5 波落末槽。
- 复核：独立复核员确认（编号 tests-engine-core-2）

### 38. [中] `tests/script/main.cpp:2196` — SetItems 行块解码用从 arena 读出的长度直接 memcmp/memcpy，全程无边界校验；唯一的越界断言放在循环之后，挡不住读取本身——引擎 UI op 编码一旦回退，测试是 OOB 读/崩溃而非可读的 FAIL。

- 模块：引擎单测（玩法域）
- 证据：tests/script/main.cpp:2196 `const uint8_t* rp = (const uint8_t*)CapStr(opItems.s3);`；2199-2218 循环内依次 `const uint8_t keyLen = *rp++;` → `std::memcmp(rp, rows[r].key, keyBytes)` → `std::memcpy(&fieldCount, rp, 2)` → `const uint8_t nameLen = *rp++;` → `std::memcpy(&valLen, rp, 2)` → `std::memcmp(rp, rows[r].val, valBytes)`，这些长度全部来自 arena 内容，未与 `s_uiCapArena.size()` 比对；直到 2220-2221 才 `Expect((size_t)(rp - (const uint8_t*)s_uiCapArena.data()) <= s_uiCapArena.size(), "ui: 行块解码未越界")`。另外 2134-2136 `CapStr` 在偏移越界时返回指向 1 字节字面量 `""` 的指针，此时 `*rp++` 取到 NUL、紧接着 2 字节 memcpy 已越出该字面量。
- 修复建议：解码前取 `const uint8_t* const end = s_uiCapArena.data() + s_uiCapArena.size();`，循环内每读一个长度字段后先 `Expect(rp + need <= end, "ui: 行块自描述长度越界")` 再做 memcmp/memcpy；`CapStr` 越界分支改为直接 `Expect(false, ...)` 早退而非返回 `""`。
- 复核：独立复核员确认（编号 tests-engine-gameplay-1）

### 39. [中] `tests/script/main.cpp:1489` — 行为类型表查询使用未初始化栈缓冲，且在 strtok_r 解析之后才检查导出返回值——导出失败（返回 -1）时会静默遍历未初始化内存，而不是干净报错。

- 模块：引擎单测（玩法域）
- 证据：tests/script/main.cpp:1489 `char names[2048];` 未初始化；1490 `int nNames = listFn(names, sizeof(names));`；1495-1498 立即 `for (char* tok = strtok_r(names, "\n", &ctx); tok; ...)` 遍历该缓冲；直到 1499 才 `Expect(nNames > 0 && probeId >= 0, ...)`。托管侧 Engine/Scripting/dotnet/Lemon.Entry/Exports.cs:262-276 `lemon_behaviours_list` 在 `total >= cap` 时 `return -1` 且完全不写缓冲（当前 31 个类型名约 800B 不会触发，但类型表增长越过 2048B 即触发）。同仓已有正确范式：Engine/Scripting/ScriptHost.cpp:1192-1197（零初始化 vector + 容量倍增重试），tests/script/main.cpp:2472 亦同。
- 修复建议：删掉手写 strtok，直接复用同文件 2496 行已在用的 `g_sh.BehaviourTypeNames()` 按名解析 typeId；若必须直调导出，先把缓冲零初始化（`char names[2048] = {};`）并在 strtok 之前判 `nNames > 0`。
- 复核：独立复核员确认（编号 tests-engine-gameplay-0）

### 40. [中] `Editor/App/EditorAppBench.cpp:303` — bench-survivor 的帧预算下限与该模式自身的裁决判据自相矛盾：--frames 600（CLI 明示的最小合法值）跑不满 directorOk 所需的第 3 波，按文档最小值跑必然 FAIL。

- 模块：编辑器冒烟与基准
- 证据：判据要求 waves≥3：EditorAppBench.cpp:303 `directorOk = g_bench.benchWavesStarted >= 3 && ...`，benchWavesStarted 来自 EditorAppBench.cpp:272 `g_bench.benchWavesStarted += w.waveIndex`，而 waveIndex 每波 startTime 到达才 +1（Engine/Systems/Systems.cpp:389-408）。播种的波次表为 t=1/6/11s：EditorAppSmoke.cpp:211 `def.startTime = 1.0f + 5.0f * (float)w`（w=0,1,2 → 1.0/6.0/11.0）。bench 自动化路径每渲染帧恰一步、dt=1/60（Editor/App/EditorApp.cpp:655-659 playPaced=false → :676 `ctx_.TickPlay(kPlayFixedDt)`），故 waveIndex 到 3 需要 t≥11.0s = 660 帧。而 CLI 只要求 N>=600（EditorApp.cpp:489-492，报错文案自称「怪海涨满 ~240 帧预热 + 测量窗 ≥360」，未把 11s 波次算进去），docs/Plans/M8/2026-10-12-b6-stress-a-and-soak.md:9 同样只写「帧守卫 ≥600」且其门禁清单漏了 director 项。实测口径全部用 --frames 900（tools/editor-regression.sh:297、docs/EngineDesign/09-Testing.md:292）所以回归看不见；按文档最小值跑时 waves 恒为 2 → directorOk=false → pass=false，与引擎实际性能无关地 FAIL。--bench-survivor-lit 同病（EditorAppBench.cpp:352 同一判据 + EditorApp.cpp:494-496 同一 600 下限）。
- 修复建议：把两个 bench 模式的帧下限从 600 提到 660 以上（建议 700，与 regression 的 900 口径留余量），并同步改 EditorApp.cpp:489-496 的报错文案与 docs/Plans/M8/2026-10-12-b6-stress-a-and-soak.md:9 的门禁清单（补 director 项）；或在 EditorAppBench.cpp:303/352 把 directorOk 改为按实际跑到的波次比例判等（不推荐——会削弱导演通道证据）。
- 复核：独立复核员确认（编号 editor-smoke-0）

### 41. [中] `tools/editor-regression.sh:140` — hidpi smoke 步被包在 ( unset … ) 子 shell 里跑，pass/fail 计数与最终退出码都丢在子 shell 中——该步 FAIL 时脚本仍 exit 0、汇总行也不含它，回归链出现「步骤 FAIL 但门禁绿」。

- 模块：构建与发布工具链
- 证据：tools/editor-regression.sh:140-143 `( unset LEMON_NO_HIGHDPI; grep_step "hidpi smoke …" … )`，而 grep_step 在 :84-89 里 `pass=$((pass+1))`/`fail=$((fail+1))`；:310-311 汇总只读外层 `fail`。bash 实测：`pass=0; f(){ pass=$((pass+1)); }; ( f ); echo $pass` → 0（子 shell 自增不传播）。脚本共 28 处 step/grep_step/retry_step + bench 门禁 = 29 步，hidpi 是唯一子 shell 步，全绿时汇总只会打印 PASS=28；docs/DevLog/2026-11-03-m8-review-fixes-batch2.md:105 记「回归 quick 7/7（ctest/guid-lint/smoke 族 + hidpi 步）」而 quick 实际 8 步，正是少计 1 的实报。ci-daily.sh:41-42 用该退出码当门禁，故 F12 防回归位实际不设防。
- 修复建议：去掉子 shell，用 `env -u LEMON_NO_HIGHDPI "${EDITOR}" --smoke-hidpi --frames 60`（或前置赋值 `LEMON_NO_HIGHDPI= "${EDITOR}" …`）保持同层执行，让 pass/fail 与退出码照常累计。
- 复核：独立复核员确认（编号 build-tooling-0）

### 42. [低] `Engine/Renderer/RHI.cpp:563` — LoadPipelineCache 未检查 ifstream 是否成功打开就把 tellg() 的返回值转成 size_t 用于 resize，打开失败时 tellg() 返回 -1 → resize(SIZE_MAX) → 抛 length_error，与「Engine 内禁用异常」纪律冲突，表现为启动期直接 terminate。

- 模块：渲染核心与平台层
- 证据：RHI.cpp:561-571：`std::ifstream f(p, std::ios::binary); f.seekg(0, std::ios::end); size_t size = (size_t)f.tellg(); ... if (size > 16) { initial.resize(size); ... }`。外层 `std::filesystem::exists(p, ec)`（RHI.cpp:560）只保证路径存在，不保证可读（权限、Windows 独占锁、路径实为目录时 exists 亦为真）。流打开失败时 `tellg()` 返回 `pos_type(-1)`，`(size_t)` 转换得 18446744073709551615，`size > 16` 成立，`initial.resize(SIZE_MAX)` 抛 `std::length_error`；CMakeLists.txt 未设 -fno-exceptions，异常逃出即 terminate。同一行还有 `if (!ec && ...)`（RHI.cpp:560）——ec 是刚构造的 error_code，`!ec` 恒真，是死条件。
- 修复建议：打开后立即 `if (!f) { LEMON_WARN(...); } else { ... }` 包裹读取体，并在 `tellg() <= 0` 时直接跳过（与既有的 `size > 16` 合并为一个 `if (f && (size = (size_t)f.tellg()) > 16)`）；顺手删掉 RHI.cpp:560 的死条件 `!ec &&`。触发面窄（文件存在但不可读），故列 low。
- 复核：独立复核员确认（编号 rhi-core-3）

### 43. [低] `Engine/Renderer/RHI.cpp:1518` — SavePipelineCache 的临时文件用固定 `.tmp` 后缀、未掺 pid，与 FileOps.cpp L30 评审修复（双进程/编辑器-运行时共用 projectRoot 交叉写同一 tmp → 半档被提升）修掉的是同一类问题，此处漏改。

- 模块：渲染核心与平台层
- 证据：RHI.cpp:1518-1519 `std::filesystem::path tmp = p; tmp += ".tmp";` 后直接 ofstream 写 + rename（RHI.cpp:1521-1536），注释自称「写入中途被杀/断电不留半截档」。对照 FileOps.cpp:47-50：`const std::string tmp = path + ".tmp." + std::to_string(CurrentProcessId());`，注释明确「固定 .tmp 后缀无并发防护——双开编辑器/编辑器与运行时共用 projectRoot 交叉写同一 tmp 再各自 rename = 半档可能被提升为正式档（破坏『中断不产生半档』契约）。掺 pid：每进程独立 tmp，rename 各自原子」。管线缓存路径正是 per-project 的 `.lemon/editor/pipeline-cache.bin`（EditorApp.cpp:157）与 `.lemon/pipeline-cache.bin`（RHI.h:62 默认值），双编辑器同开一个项目即可并发写。后果有界（半档会被 LoadPipelineCache 的损坏档分支 RHI.cpp:575-585 拒收并重建），故列 low。
- 修复建议：RHI.cpp:1518-1519 改为 `tmp = p; tmp += ".tmp." + std::to_string(CurrentProcessId());`（FileOps.h 的 Process.h 已在本编译单元间接可用），与 WriteFileAtomic 的 L30 口径统一。
- 复核：独立复核员确认（编号 rhi-core-4）

### 44. [低] `Engine/Core/RingQueue.h:69` — HeadSpan/TailSpan 已无任何调用方（桥侧两段零拷贝派发被 ScriptHost.cpp:1502 走查清单记为旧形态并移除），作为公开 API 留在头文件里，且自身带着「回调内 Push 触发 Grow 即悬空」的已知坑。

- 模块：渲染核心与平台层
- 证据：grep `HeadSpan|TailSpan` 在 Engine/Editor/Samples/demo/spike 全仓仅命中定义处 RingQueue.h:69-80 与 ScriptHost.cpp:1502 的注释（「不再有旧 HeadSpan/TailSpan 直指队列缓冲、回调 Push 触发…」）；`buf_` 由 `Grow()`（RingQueue.h:96-103）整体换向量，任何在 span 有效期内 Push 到满都会使 span 指针悬空——这正是 RingQueue.h:56-59 的 TakeAll 注释记载的 P5 历史缺陷形态。属卫生项：无消费者即无当前危害，但公开面留着诱导复用。
- 修复建议：删除 RingQueue.h:69-80 两个方法（零调用方，删零风险）；若确需保留零拷贝派发能力，改为返回下标区间或让 span 在类内记 growCount_ 并在调用侧校验（同 RingQueue.h:111 已有 growCount_ 可复用）。
- 复核：独立复核员确认（编号 rhi-core-5）

### 45. [低] `Engine/Renderer/GameFx.cpp:60` — 用 atlasIndex=0 建好批键后直接改写 key.textureAtlas 却不重算 key.hash，键的哈希与其字段不再自洽；当前不出错结果只因 SameBatch 与两处排序比较器都另行比对了 textureAtlas。

- 模块：渲染管线与光照
- 证据：GameFx.cpp:55 `p.key = MakeBatchKey(0, BlendKind::Alpha, FilterKind::Linear, kFxBarLayer);`（hash 由 atlasIndex=0 算出，Renderable.cpp:56-60），:60 `p.key.textureAtlas = si.atlasIndex;` 后 hash 未更新。今日安全的原因：`SpriteBatchKey::SameBatch`（Renderable.h:33-37）同时比 `hash` 与 `textureAtlas`，且 SpriteBatcher.cpp:111 的合组是该函数唯一消费者；`hash` 其余用途都只是同槽内 sortKey 的摘要位（Renderable.cpp:193、Particles.cpp:160、BitmapFont.cpp:109），从未被单独当分组键。属潜在脆弱点而非现行缺陷。
- 修复建议：先取 `si` 再用真实页建键：`p.key = MakeBatchKey(si.atlasIndex, BlendKind::Alpha, FilterKind::Linear, kFxBarLayer);`，白精灵路径显式传 0，从结构上消除「键字段与哈希不一致」的状态。
- 复核：独立复核员确认（编号 render-pipeline-3）

### 46. [低] `Engine/Renderer/BitmapFont.h:52` — 外部页槽约定的注释「资产段 2..254 永不冲突」已过期——资产段上限实际是 244，245..251 是 FX/光照 RT 保留段。

- 模块：渲染管线与光照
- 证据：BitmapFont.h:51-52 注释写「尾部保留槽，资产段 2..254 永不冲突」；但 Atlas.h:33 `kAtlasSlotCeiling = kFxBloomCTexSlot`（=245）、Atlas.h:25-28（fxScene 248 / bloomA/B/C 247-246-245）、LightTypes.h:21-22（sceneRT 250 / lightRT 251）、Atlas.h:20（glow 249）已把 245..251 占为保留段，且 AtlasStore.cpp:15 与 TextureStore.cpp:65-67 按 kAtlasSlotCeiling 硬性拒绝越界分配。`kDefaultBakedSlot = 255` 本身仍安全，故仅为注释与实现漂移。
- 修复建议：注释改为「资产段 2..244（分配上限 kAtlasSlotCeiling=245）+ 顶部保留段 245..251（FX 链/glow/sceneRT/lightRT），本槽 255 远离两段」。
- 复核：独立复核员确认（编号 render-pipeline-4）

### 47. [低] `Engine/Assets/PlayCaches.cpp:88` — .clip 帧事件 id 超出 u16 域时被静默截断——手写档 id=70000 在运行时实际触发事件 4464，而作者面 lint 报的是「70000 未注册」，诊断与行为互相矛盾。

- 模块：资产管线
- 证据：AnimEventRegistry.h:31 与 Engine/ECS/ClipTable.h:23 界定事件 id 为 16 位域（1..65535，0 保留）；AnimAsset.cpp:83-92 的解析只拒负数/非数值，`id = j.get<uint32_t>()` 接受任意 u32；PlayCaches.cpp:87-88 `d.frame = (uint16_t)ev.frame; d.id = (uint16_t)ev.id;` 直接窄化。于是坏值 70000 → 4464 入 ClipTable，Play 中若 4464 已注册即触发错误事件。同时 Editor/Panels/AnimationPanel.cpp:2595-2603 把 .clip 里的原始 u32 id 灌进 AnimEventUsage → AnimEventLint ① 以「id 70000 未注册」提示作者，lint 口径与运行时段行为不一致（引擎对坏档的既定口径是「红字跳过不炸」，此处既没跳也没报）。编辑器 UI 只发注册表内的 id，故仅手写档可触发。
- 修复建议：在 ParseClipJson 事件 id 解析处补域校验（>65535 即 `return Fail("事件 id 超 16 位域", idx)`，与 frame 越界同款硬拒，AnimAsset.h:61 的首错即返契约已覆盖）；或在 BuildClipCache 收窄前比对注册表域并 WARN+跳过该事件。lint 侧因此自动与运行时段一致。
- 复核：独立复核员确认（编号 assets-2）

### 48. [低] `Engine/Assets/AnimAsset.cpp:113` — 序列化器对非有限 float 做 `(long long)` 转换 = UB：手写档 "fps"/"val" 写成 1e999 这类指数溢出值时，ClipToJson/ControllerToJson 的整数快路径踩未定义行为。

- 模块：资产管线
- 证据：AnimAsset.cpp:113 `if (c.fps == (float)(long long)c.fps)`、第 149 行 val 同款；ControllerAsset.cpp:63 AppendFloat 同款。nlohmann 的浮点扫描不查 ERANGE（vendored lexer.hpp:1287 `strtof(value_float, ...)` 后直接 return value_float），故 JSON "1e999" 被接受为 value_float=inf，`get<float>()` 得 inf，解析侧（AnimAsset.cpp:35、ControllerAsset.cpp:117-118）无有限性校验。运行时段已被 Engine/ECS/ClipTable.cpp:17（F20）钳到 1，故不崩；保存侧 AnimationPanel.cpp:228 与 AnimControllerPanel.cpp:308-320 的 roundtrip 门会拒写（inf 序列化成 "inf" 后 Parse discarded → back.ok=false），所以实际后果是「保存被拒 + 一次 UB」而非数据丢失，但在 x86-64 之外的 target 或不同优化下行为不可依赖。疑点：编辑器保存前会用 UI 值覆写 edit_.fps（AnimationPanel.cpp:214），故 clip 的 fps 路径多半已被掩盖，val/controller def 路径仍可达。
- 修复建议：解析期限源治理：ParseClipJson/ParseControllerJson 对 fps/val/def/条件阈值加 `std::isfinite` 校验（非有限即 ok=false + error，与 ClipTable F20 同口径）；或在三处序列化点把 `v == (float)(long long)v` 改为 `std::trunc(v) == v && std::isfinite(v) && |v| < 9.2e18` 的显式守卫。
- 复核：独立复核员确认（编号 assets-3）

### 49. [低] `Engine/Assets/AssetTypes.cpp:72` — 源文件第 72 行注释里混入一个 NUL 字节（0x00）——git 与 grep 都把这个 .cpp 当二进制文件，源码卫生受损。

- 模块：资产管线
- 证据：字节扫描确认：文件 3921 字节中 offset 3870 处为 0x00，落在第 72 行 F19 注释「…（恰 16 字符时此处是 NUL）」中间（python3 逐字节校验输出 `NUL at line 72`）。git show --stat 0962cdd 对该文件显示 `Bin 3719 -> 3921 bytes`（git 自动判定为二进制），本机 `grep -c "恰 16 位才合法" Engine/Assets/AssetTypes.cpp` 返回 `grep: no match / binary file`。该字节由提交 0962cdd（fix(m8-review) 架构评审修复，2026-11-02）引入（其父提交 b4eb203 无 NUL）。位于注释内故不影响编译与现有测试，但会持续污染 diff/grep/静态检查工具链。
- 修复建议：删除第 72 行注释中的 0x00 字节（该注释本身可保留原文「恰 16 字符时此处是 NUL」的文字表述）；提交后用 `git diff --stat` 不再出现 Bin 行 + `grep` 能正常匹配该文件作为回归判据。
- 复核：独立复核员确认（编号 assets-4）

### 50. [低] `Engine/ECS/Scene.h:97-104` — Scene::Each 实际按 EnTT packed 数组的**逆序**遍历实体，而头注释宣称「序 = 实体池内部序」——未说明是逆序，也未说明序依赖创建/回收历史，对「首个匹配即取」的消费方是隐性陷阱

- 模块：ECS 运行时
- 证据：Scene.h:99-104 `void Each(F&& fn) { auto& pool = registry_.template storage<entt::entity>(); for (entt::entity e : pool) if (registry_.valid(e)) fn(FromEntt(e)); }`。EnTT 侧证据：sparse_set.hpp:650-653 `begin()` = `iterator{packed, packed.size()}`，:665-667 `end()` = `iterator{packed, {}}`，:39-41 `operator++() { return --offset; }`，:91-93 `index() = offset - 1`，:83-85 `operator*() = operator[](0)` ⇒ 区间遍历走 packed[size-1] → packed[0]，即逆序。同类问题已在别处显式承认：SceneArchive.cpp:357-359「输出序 = 句柄升序（EnTT 遍历序与创建/回收历史有关，不排序则同一场景两次 Save 文本漂移）」并排序，说明 Scene.h 这句注释与实况不符。当前受影响消费方如 Engine/Renderer/CameraFollow.cpp:52-61（`if (st.camEnt.IsNull() && TagEquals(tag,"Camera")) st.camEnt = e;`）取的是 packed 末位而非首位的匹配者；因两侧同码仍确定，金回放不断，故仅为 low。
- 修复建议：把 Scene.h:97-104 的注释改为实况：「遍历序 = EnTT packed 数组**逆序**（entt sparse_set_iterator 递增即下标递减），且随创建/回收历史变化；需要创建序/句柄序的消费方必须自行 sort（SceneArchive::Save 即此先例）。不要在 Each 内依赖『首个匹配』语义。」
- 复核：独立复核员确认（编号 ecs-0）

### 51. [低] `Engine/ECS/Scene.cpp:34-38` — Scene::Destroy 对同一实体在同一帧内重复调用时会向 destroyQueue_ 重复 push_back——`all_of<DestroyQueueTag>` 闸只抑制了冗余的 emplace，没有抑制冗余的入队

- 模块：ECS 运行时
- 证据：Scene.cpp:34-38：`std::lock_guard lock(destroyMutex_); if (registry_.valid(ent) && !registry_.all_of<DestroyQueueTag>(ent)) registry_.emplace<DestroyQueueTag>(ent); destroyQueue_.push_back(ent);`——push_back 在两个 if 之外无条件执行。后果：①Scene.h:107 `PendingDestroyCount()` 虚高（Editor/EditorContext.cpp:937 以 `> 0` 触发提交，仅触发器不受影响；但任何按计数做决策的消费方会被误导）；②CommitDestroys（Scene.cpp:59-64）对每个重复项重做一次 `registry_.valid()`；③与 Scene.h:8-9 宣称的「重复入队天然幂等」只在提交结果上成立，队列态本身并不幂等。触发条件是可复现的：同一实体被两个 ScriptBox 实例/两个系统在同一帧各 Destroy 一次，或 OnDestroy 回调内再 Destroy 自己（SceneSwitcher.cpp:339-341 的 NotifyPendingDestroys→CommitDestroys 窗口内即允许）。
- 修复建议：把 push_back 也纳入同一条件：`if (registry_.valid(ent)) { if (!registry_.all_of<DestroyQueueTag>(ent)) { registry_.emplace<DestroyQueueTag>(ent); destroyQueue_.push_back(ent); } }`——即「已打标 = 已在队列」，使队列态与 Scene.h:8-9 的注释真正一致；提交侧 valid() 兜底保留不动。
- 复核：独立复核员确认（编号 ecs-1）

### 52. [低] `Engine/ECS/ComponentRegistry.h:5` — 头注释宣称「运行时 Find 建 name→id 索引」，实现里并没有任何索引——Find 是对 metas_ 的 O(n) strcmp 线性扫描

- 模块：ECS 运行时
- 证据：ComponentRegistry.h:5 `//   * 序列化按 name 匹配（.scene 可读可 diff），运行时 Find 建 name→id 索引；`；对应实现 ComponentRegistry.h:164-168 `inline const ComponentMeta* ComponentRegistry::Find(const char* name) const { for (const ComponentMeta& m : metas_) if (std::strcmp(m.name, name) == 0) return &m; return nullptr; }`——纯线性扫描，类内无任何 name→id 映射成员（ComponentRegistry.h:143-146 仅有 `std::vector<ComponentMeta> metas_`）。该函数在实体级热路径上被逐组件调用：Serialization/SceneArchive.cpp:228 `const ComponentMeta* m = reg.Find(it.key().c_str());`（ReadEntity 对每个实体的每个 JSON 组件键各一次，异步换场 20k 实体档即 ~8 万次量级）。当前影响可忽略（34 个组件、平均 ~17 次 strcmp/次，占 4ms 解码预算远小于 1%），故记 low 而非性能陷阱；但注释与实现背离，后续组件数增长或 Find 被搬进每帧路径时会直接踩中。
- 修复建议：二选一：①按注释补索引——ComponentCatalog.cpp 的各 `kXxx[]` 字段表与组件名均为静态存储期字面量，可在 `Register`（ComponentRegistry.h:157-162）里 `nameIndex_.emplace(meta.name, slot.id)`（`std::string_view` 键址稳定、零拷贝），`Find` 改查表，`RegisterAllComponents` 的 static 守卫保证只在登记期写入；②若判定 34 项线性扫描可接受，则把 ComponentRegistry.h:5 改为「运行时 Find = name→id 线性匹配（现 34 项，可接受）」以免误导后来者按索引假设其复杂度。
- 复核：独立复核员确认（编号 ecs-2）

### 53. [低] `Engine/ECS/World.h:51` — RtUiChannel::At(uint32_t i) 是对定长 8 槽数组的无边界下标访问，而同类访问面都提供了 Count() 契约，缺一致的自校验

- 模块：ECS 运行时
- 证据：World.h:51 `const RtUiSlot& At(uint32_t i) const { return slots_[i]; }`，配 World.h:54 `RtUiSlot slots_[8]{};` 与 World.h:50 `uint32_t Count() const`。现有两个消费点均自行守卫（Editor/Panels/ViewportPanels.cpp:939 `for (uint32_t i = 0; i < rt.Count(); ++i) ... rt.At(i)`、Editor/App/EditorAppSmokeUirml.cpp:254-255 同款），故当前不可触发；但该接口与 `RtUiChannel::Set/Clear`（World.cpp:12-43，均做 key/槽满校验）的自校验风格不一致，且 `Count()` 与 `slots_` 容量 8 是两处独立硬编码（World.h:54 与 World.cpp:21），任一处失同步即静默越界读。同族对照：World.cpp:90-92 `SceneRecordAt` 明确做越界返回 nullptr。
- 修复建议：把 8 提为 `static constexpr uint32_t kMaxSlots = 8;`（World.h:54 的 `slots_[kMaxSlots]`、World.cpp:21 的 `count_ >= kMaxSlots` 共用），并让 `At` 与 `SceneRecordAt` 同口径：`return i < count_ ? slots_[i] : slots_[0];`（或返回指针/nullptr），使越界不可能静默发生。
- 复核：独立复核员确认（编号 ecs-3）

### 54. [低] `Engine/Physics2D/SpatialHash.h:130` — FastReject 的文档注释把返回值语义写反了：注释说「false = 必不命中 / 无 Meta 返回 true」，实现与三处调用点都是「true = 拒绝、false = 放行转慢路径」

- 模块：UI 与 2D 物理
- 证据：SpatialHash.h:130-131 注释：「内联位快路径：false = 该候选必不命中（越界 team/layer 或掩码不含）。无 Meta（kBitsNoMeta）返回 true 转慢路径（旧语义恒放行）」。实现 :133-137：`if (bits & kBitsNoMeta) return false;`（不拒绝）、`if (bits & kBitsBad) return true;`（拒绝）、掩码不含 return true、否则 return false。三处调用点 SpatialHash.cpp:110、:146、:198 均为 `if (FastReject(items_[i].bits, f)) continue;`——即 true = 跳过。注释与代码逐字相反。代码本身正确（EcsTests.cpp:1050 TestSpatialHashQueryFastPath 五组差分等价断言全绿可证），纯粹是注释失真；但这是一个过滤判据，后续维护者按注释改逻辑会直接把语义反转（无 Meta 实体被恒拒）。
- 修复建议：把 :130-131 改成与实现一致：「true = 该候选必不命中（越界 team/layer 或掩码不含）；无 Meta（kBitsNoMeta）返回 false 转慢路径（旧语义恒放行）」。
- 复核：独立复核员确认（编号 ui-physics-1）

### 55. [低] `Engine/Physics2D/SpatialHash.cpp:174` — Raycast 的零方向退化路径只填 entity/point，distance 仍留在 3.4e38f 的「未命中」哨兵、normal 留零——同一 RayHit 同时呈现「有命中」与「距离为哨兵值」两个互相矛盾的信号

- 模块：UI 与 2D 物理
- 证据：SpatialHash.cpp:162-164 初始化 `best.entity = Entity::Null(); best.distance = 3.4e38f;`（注释自称「未命中的哨兵」）。:171-177 退化分支：`Entity e = PointQuery(...); best.entity = e; best.point = origin; return best;` —— 没有写 `best.distance` 和 `best.normal`。于是 PointQuery 命中时返回 `entity` 非空但 `distance == 3.4e38f`、`normal == {0,0}`；按头文件 SpatialHash.h:70「无命中 entity.IsNull()」的契约读 entity 是对的，但任何改用 `hit.distance < maxDist` 或 `hit.distance != 3.4e38f` 判命中的调用方都会得到矛盾结论（距离超 FLT_MAX 却命中了），而 normal 为零向量会让后续 `Normalize(n)` 类消费再次退化。当前 Raycast 生产零调用方（SpatialHash.h:74 自述休眠 API，grep 仅 tests/engine/EcsTests.cpp:632 命中，且该用例走非退化分支），故为低危。
- 修复建议：退化分支补齐字段：`best.distance = 0.0f;`（点查询命中即在原点上）并给 normal 一个确定值（如 `{0.0f, -1.0f}`），或在注释里明确「本路径 distance/normal 无效，唯一命中判据是 entity.IsNull()」并在 Debug 下断言调用方不读这两字段。
- 复核：独立复核员确认（编号 ui-physics-2）

### 56. [低] `Engine/Audio/AudioEngine.cpp:634-647` — RegisterClip(const ClipData&) 重载不校验源缓冲区实际长度，只信调用方声明的 frameCount，短缓冲区即堆越界读；同文件的 vector 重载有对账，两者不对称。

- 模块：音频
- 证据：AudioEngine.cpp:635-637 只校验 `data.pcm != nullptr`、`frameCount != 0`、`channels ∈ {1,2}`；:638 `c.pcm.assign(data.pcm, data.pcm + frameCount * channels)` 按调用方自述长度取数。ClipData（AudioEngine.h:38-45）本身不带长度域，引擎无从验证。对照 AudioEngine.cpp:652-653 的 vector 重载显式校验 `pcm.size() != size_t(frameCount) * channels → return 0`。当前仓内唯一调用方是 tests/engine/AudioTests.cpp（尺寸均正确），故非现网触发路径，但这是公开 API（AudioEngine.h:72），新消费者极易踩中。
- 修复建议：给 ClipData 增加 `size_t pcmSamples` 域并在 :635 补一条 `data.pcmSamples < size_t(frameCount)*channels → return 0`；若不愿动结构体，至少把头文件 :37-45 的契约注释写成「调用方保证 pcm 至少含 frameCount*channels 个样本，否则行为未定义」，与 vector 重载的强校验区分开。
- 复核：独立复核员确认（编号 audio-2）

### 57. [低] `Engine/Audio/BakedClip.cpp:238-258` — LoadBakedClip 在确认文件确实含有声称载荷字节数之前就按 payloadBytes 分配并清零整个缓冲，伪造/截断的 .baked 头可迫使最多 1GiB 的瞬时分配。

- 模块：音频
- 证据：BakedClip.cpp:249 `outPcm.resize(GetLE32(head + 28) / 2);` —— payloadBytes 已被 ParseLbaHead（:214-223）钳到 kMaxBakedPayloadBytes = 1GiB 且与 frameCount*channels*2 对账，但**文件实际长度从未校验**；:250 的 fread 失败后才在 :252-256 报错清空。即：一个 32 字节的假头（frameCount 撑满、payloadBytes=1GiB）就能触发一次 1GiB resize（含值初始化 memset）再失败。本模块对此类硬化有明确历史投入（:47-51 的 kMaxBakedPayloadBytes 注释、:107-110 的烤制期上限），装载侧的「先验长度」是同类缺口。低severity理由：.baked 位于项目 .lemon/ 生成目录、需本地写权限才可构造，非远程面。
- 修复建议：在 :249 之前用已打开的 FILE* 量一次文件长度再分配：`std::fseek(f, 0, SEEK_END); const long long sz = std::ftell(f); std::fseek(f, 32, SEEK_SET); if (sz < 32 + (long long)GetLE32(head + 28)) { 红字拒绝; fclose; return false; }`（Windows 侧用 _fseeki64/_ftelli64，与 :292-297 的 SeekBakedFrame 同口径）。
- 复核：独立复核员确认（编号 audio-3）

### 58. [低] `Engine/Audio/AudioEngine.cpp:87,485` — StreamFeed::underruns 这个 atomic 只写不读，是死状态；实际观测面只有 Impl::streamUnderruns_ 聚合量。

- 模块：音频
- 证据：AudioEngine.cpp:87 声明 `std::atomic<uint32_t> underruns{0};`；全仓唯一写入点 AudioEngine.cpp:485 `v.stream->underruns.fetch_add(streamUnderrun, relaxed);`。grep `underruns` 在 Engine/ Editor/ tests/ 下仅命中该声明与写入两处（tests/engine/AudioTests.cpp:693/732 用的是 eng.StreamUnderrunFrames()，即 AudioEngine.cpp:978-980 读的 streamUnderruns_）。每混音块一次 RMW 原子操作落在实时音频线程上，纯开销。
- 修复建议：删除 AudioEngine.cpp:87 的字段与 :485 的 fetch_add；若确需 per-feed 观测，应在 StreamFeed 上提供读取口并在 Tick 的欠载告警（:916-920）里带上 clip 维度信息，否则不如删净。
- 复核：独立复核员确认（编号 audio-4）

### 59. [低] `Engine/Audio/AudioEngine.cpp:685` — UnregisterClip 的函数体左花括号与首条语句挤在同一行，不符合仓库 .clang-format（该文件本应被 format）。

- 模块：音频
- 证据：Engine/Audio/AudioEngine.cpp:685 `void AudioEngine::UnregisterClip(uint32_t clipId) {    std::lock_guard<std::mutex> lk(impl_->mtx);` —— 同文件其余 20+ 个成员函数（如 :649-655 RegisterClip、:694-705 ResetClips）均为「{ 换行、语句另起一行」形态。.clang-format 决策段写明「本配置只约束新文件与被触碰文件随手 format」，而该行自 38b1d181（2026-10-01）引入后本文件又被 369b314（2026-10-09 b11c/b11d）整体改过，属应格式化而未格式化。
- 修复建议：把 :685 拆为 `{` 独立成行、`std::lock_guard<std::mutex> lk(impl_->mtx);` 另起一行并 4 空格缩进（与该文件其余函数一致）。
- 复核：独立复核员确认（编号 audio-5）

### 60. [低] `Engine/Systems/Systems.cpp:1259` — PingPong 帧事件的区间补发只按 prev/cur 两帧取 min..max，一 tick 跨过折返帧（n-1）时该帧打点仍被静默丢弃——F2/F3「一 tick 跨多帧不丢中间打点」的承诺在 loop==2 分支不成立

- 模块：系统调度与入口
- 证据：Systems.cpp:1259-1262：`else if (an.loop == 2 && n > 1) { const uint16_t lo = prev < cur ? prev : cur; const uint16_t hi = prev < cur ? cur : prev; hit = (ev.frame > lo && ev.frame < hi) || ev.frame == cur; }`。PingPong 帧映射（Systems.cpp:1228-1233）pos∈[0,2(n-1))、`f = pos < n ? pos : period - pos`，折返帧 n-1 对应 pos=n-1。取 n=5（period=8）：pos 3(帧3)→pos 5(帧3) 时 prev==cur，外层 `if (prev != cur)`（Systems.cpp:1254）整体跳过，而实际经过的帧 4 的打点永不发出；pos 3→pos 6(帧2) 时公式给出 {2}，实际经过 {4,3,2}，丢 3 与 4。对照 loop 回绕分支 Systems.cpp:1266 `ev.frame > prev || ev.frame <= cur` 是 (prev,n)∪[0,cur] 的完整并集，对任意大跳跃正确——PingPong 分支不是。触发前提 = loop==2 且 `speed*dt*fps ≥ 2`（Systems.cpp:1158 `an.time += an.speed * dt`）；speed=1 的常规档 delta<1，逐位不受影响。此问题在 F2/F3 改动前同样存在（旧判据只匹配落点帧），非本次回归。
- 修复建议：PingPong 分支改为按位置推进量判定：由 prev 反推 prev_pos（前半 pos=prev、后半 pos=period-prev），与 cur_pos 构成位置区间，对区间内每个 pos 反射成帧号后收集打点（loop 分支同款并集思路），使折返帧与跨折返的中间帧都纳入。
- 复核：独立复核员确认（编号 systems-entry-2）

### 61. [低] `Engine/Entry/GameEntry.cpp:12` — 文件头装配序列把 ScriptHost 列在 UiSubsystem 之后，与代码实际顺序相反——照注释「修正」代码会破坏「设备创建须先于 ScriptHost」的本机纪律

- 模块：系统调度与入口
- 证据：GameEntry.cpp:11-13 头注序列为「…AudioEngine → UiSubsystem（字体链…）→ ScriptHost（entry dll = exe 旁 runtime/ …）→ hooks 三族…」；实际代码 GameEntry.cpp:574 构造 `scripting::ScriptHost host;`、610 调 `host.Initialize(...)`，位置在 Window(540)/Device(550)/Swapchain(559) 之后、程序化页(656)/AssetIndex(658)/TextureStore/AudioEngine(699)/UiSubsystem(704) 之前。AGENTS.md「本机坑」段明确「宿主装配序**设备创建须先于 ScriptHost**（CoreCLR 装载扰 dyld 回退搜索）」——代码遵循了该纪律（GameEntry.cpp:521-524 就近注释「设备须先于 ScriptHost」亦正确），错的是文件头的总序列清单。
- 修复建议：把头注序列改为「Window → Device/Swapchain → ScriptHost → 程序化页 → AssetIndex → TextureStore → AudioEngine → UiSubsystem → hooks 三族 + UI 贴图/文档解析器 → World → …」，与 GameEntry.cpp:561-563 的就近注释对齐，消除「按文档改代码反而踩坑」的风险。
- 复核：独立复核员确认（编号 systems-entry-3）

### 62. [低] `Engine/Entry/GameEntry.cpp:461` — usage() 与文件头 CLI 清单都漏列已支持的 --screenshot 旗标，用户漏参/传错时看到的用法提示不含它

- 模块：系统调度与入口
- 证据：GameEntry.cpp:461-466 的 usage 串列出 --project/--scene/--frames/--smoke/--smoke-scene/--smoke-light/--smoke-fx/--vsync/--validate，无 --screenshot；而 GameEntry.cpp:484-485 已实现该旗标（`screenshotArg = argv[++i]; // 末帧交换链 PNG（调试判据；须配 --frames N）`），GameEntry.cpp:1844-1856 消费之。文件头 CLI 注释块（GameEntry.cpp:24-38）同样漏列。
- 修复建议：usage() 串与文件头 CLI 块补上 `[--screenshot <png>]`（注明须配 --frames N），与实现保持一致。
- 复核：独立复核员确认（编号 systems-entry-4）

### 63. [低] `Engine/Scripting/ScriptHost.cpp:1258` — AttachBehaviourEx 全仓无任何调用方（仅声明+定义），是 M8.5 批① 留下的未接线公共 API：ADR-020 M5 点名的「Play 中新挂脚本（manifest 默认值）」消费者缺失，运行期经 op4/C# AddComponent 挂上的脚本永远拿不到序列化字段值。

- 模块：脚本桥（C++ 侧）
- 证据：grep AttachBehaviourEx 全仓（排除 build）只命中 Engine/Scripting/ScriptHost.h:346（声明）与 ScriptHost.cpp:1258（定义）两处。运行期挂载实际走 ApplyStructural case 4：ScriptHost.cpp:1437 `AttachBehaviour(world, scene, e, (int)op.compId);` —— 不传 fieldsJson；对照装载侧四条路径（EditorContext.cpp:458/491、PrefabCache.cpp:111、GameEntry.cpp:950）全部走 ResolveSlotBehaviourEx 并带 FieldsJsonOf(bag, className)。编辑器内 Play 态新增脚本槽走 EditorContext.cpp:385/414 的 ResolveSlotBehaviour（同样无字段）。
- 修复建议：把 op4 分路改走 AttachBehaviourEx 并以 scripting::FieldsJsonOf(bag, slot.className) 提供 fields（与 ResolveSlotBehaviourEx 契约对齐）；若暂不接，则应从 ScriptHost.h 删掉该声明，避免留一个无测试、无调用方、且与文档承诺不一致的公开入口。
- 复核：独立复核员确认（编号 scripting-bridge-3）

### 64. [低] `Engine/Scripting/ScriptFieldMeta.cpp:144` — AssetKindFromName 对未知 kind 串返回 0xFF，DecodeValue 将其原样存进 pod.aux，而 EncodeValue 经 AssetKindName 的越界回退把 0xFF 变回 "prefab"——assetRef 值的类别在首次存/取往返中被静默改写；同一 0xFF 还会流入 ParseScriptFieldsManifest 的 d.assetKind 成为 Inspector 资产槽的过滤类别。

- 模块：脚本桥（C++ 侧）
- 证据：ScriptFieldMeta.cpp:148 `return 0xFF;`（未知串）；:102-104 `out.pod.aux = (k != v.end() && k->is_string()) ? (uint32_t)AssetKindFromName(...) : 0u;`（无 0xFF 校验）；:141 `return kind < 8 ? kNames[kind] : "prefab";`（0xFF → "prefab"）。往返："kind":"<未知>" → aux=255 → 存档写 "prefab"。另 ScriptFieldMeta.cpp:218-220 `d.assetKind = AssetKindFromName(...)` 同样收 0xFF，消费者 InspectorPanel.cpp:1050 的 TypeOfAssetKind(fd.assetKind) 拿到 255。当前在仓 SDK 只发 AssetKind 封闭枚举的 ToLowerInvariant，故不可达；但这两处正是代码自称做前向兼容的地方。
- 修复建议：在 DecodeValue 的 AssetRef 分支与 ParseScriptFieldsManifest 的 assetKind 分支显式判 `AssetKindFromName(...) == 0xFF` 并返回 false/跳过该字段（走既有红字路径），让未知类别响亮失败而非静默重分类。
- 复核：独立复核员确认（编号 scripting-bridge-4）

### 65. [低] `Editor/Panels/InspectorPanel.cpp:969` — 脚本字段 UInt32 行先窄化成 int32 再交给 DragInt，≥2^31 的合法值显示为负数，且拖动提交时再窄化回 u32，导致大值一拖就跳变（如 0xFFFFFFFF 显示 -1，拖 +1 变 0）。

- 模块：属性面板
- 证据：InspectorPanel.cpp:969-973 `int32_t i = (int32_t)(uint32_t)v.pod.u; if (ImGui::DragInt("##v", (int*)&i, 1.0f, fd.hasRange ? (int)fd.rangeMin : 0, fd.hasRange ? (int)fd.rangeMax : 0)) { v.pod.u = (uint32_t)i; ...`；组件字段侧同类型走 :755 `ImGui::DragScalar("##v", ImGuiDataType_U32, p, 1, nullptr, nullptr, "%u")` 无此问题。DragInt 的 (0,0) 经 imgui.h:693 确认 = 无界（"If v_min >= v_max we have no bound"），不是缺陷。
- 修复建议：UInt32 分支改用 `ImGui::DragScalar("##v", ImGuiDataType_U32, &v.pod.u, 1, nullptr, nullptr, "%u")`（或按 u64 读入、提交时窄化并做范围提示），与 :755 组件字段同款。
- 复核：独立复核员确认（编号 editor-inspector-6）

### 66. [低] `Editor/Panels/BuiltInPanels.h:207` — AssetDragPayload.kind 的注释停留在 M6a 批②，漏记 6/7/8/10 四个已实际在用的 kind，与 AssetBrowser 的 KindOf 和 Inspector 的消费方三处口径不一致，后人按注释接线会把 animset/controller/rml/audio 拖拽接错。

- 模块：属性面板
- 证据：BuiltInPanels.h:207-208 注释只列到 `5=table（M6a 批②；暂无消费者，占位防后续重编）`；AssetBrowserPanel.cpp:35-49 KindOf 实产 6=AnimSet/7=Controller/8=Rml/9=Rcss/10=Audio；InspectorPanel.cpp:874-875 的 DragKindOfAssetKind 与 DrawGuidSlot 调用（:665/:667/:670/:674）按 6/7/8/10 消费。
- 修复建议：把 BuiltInPanels.h:207-208 的 kind 表补全为 0=sprite 1=prefab 2=script 3=generic 4=clip 5=table 6=animset 7=controller 8=rml 9=rcss 10=audio，与 KindOf 单一出处对齐。
- 复核：独立复核员确认（编号 editor-inspector-5）

### 67. [低] `Editor/Panels/AnimationPanel.cpp:2917（声明处 Editor/Panels/BuiltInPanels.h:290）` — Animation 面板的 CapturesGlobalKeys 只按窗口焦点声明、不带 !ro，而 HandleKeys 在 Play 态直接早退——Play 中该面板持焦点时吞掉全局 Del/Ctrl+D 自己又不消费，形成快捷键死区（AnimControllerPanel 已用 F26 修掉同型问题）。

- 模块：编辑器其余面板
- 证据：AnimationPanel.cpp:2917 `keysFocused_ = ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows);`（无 ro 条件），BuiltInPanels.h:290 `bool CapturesGlobalKeys() const override { return keysFocused_; }`；而 HandleKeys 首行 AnimationPanel.cpp:383 `if (ro) return;`。EditorApp::BuildShortcuts（EditorAppChrome.cpp:586）`if (!panelCapturesKeys && ImGui::IsKeyPressed(ImGuiKey_Delete, false))` 才会删实体，且该路径在 Play 态未门禁（DestroyEntityTree 落 Play 世界，Undo 侧 :594 自守）。对照组 AnimControllerPanel.cpp:1607 `keysFocused_ = winFocused && !ro;`，注释即 F26「Play 态面板不消费任何键，却让全局 Del/Ctrl+Z 让位 = 快捷键死区」。
- 修复建议：AnimationPanel::OnGui 将 :2917 改为 `keysFocused_ = ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) && !ro;`（keysFocused_ 仅用于 CapturesGlobalKeys 与 HandleKeys 守卫，改后两处语义一致，无副作用）。
- 复核：独立复核员确认（编号 editor-panels-4）

### 68. [低] `Editor/Assets/AssetDatabase.cpp:316` — SyncMeta 遇到「.meta 存在但无 guid 键」时现场生成新 guid 却因 metaExists 提前返回而不写回 .meta——guid 只落在 manifest 里，一旦用户按文档医嘱删 manifest 重开自愈，该资产 guid 变更、引用静默断链且无红字

- 模块：编辑器工具链
- 证据：AssetDatabase.cpp:298-316：metaExists=true 后仅当 `got != 0 && e.guid == 0` 才取档（307），否则 315 `if (e.guid == 0) e.guid = GenerateUniqueGuid(e.type);` 紧接着 316 `if (metaExists) return;`——新 guid 不落 .meta；唯一持久处是 OpenProject 末尾的 SaveManifest（AssetDatabase.cpp:471、1143-1203）；而 06 §2.2 明载自愈医嘱「既有项目漂移自愈 = 删 .lemon/manifest.json 重开」，届时无 meta guid 的资产重发新号，旧 guid 在任何 .meta/场景里都不存在 → 孤儿清扫（SweepOrphanMetasInternal，558-602）与「已删仍被引用」红字（848-853）都抓不到，断链零提示；这与「.meta 随文件走 = 引用不断的机制」（AssetDatabase.h:3）相悖
- 修复建议：metaExists 但解析不出 guid（或 guid=0）时，按 33 号注释同款原子写把 guid/type/hash 补写进该 .meta（guard 住「仅在缺 guid 时补一次」防写放大），使 .meta 重新成为 guid 权威源
- 复核：独立复核员确认（编号 editor-tooling-3）

### 69. [低] `Editor/Assets/FileWatcher.cpp:13` — 文件监视器的监控根只有 Assets/，而资产库索引根是整个项目根（含根级 Prefabs/**）——Prefabs/ 下资产的外部增删改不会置脏，DB 与磁盘静默不同步，直到手动重扫或重启

- 模块：编辑器工具链
- 证据：FileWatcher.cpp:15 `root_ = std::move(rootDir)`（监控范围完全由入参决定），唯一 Start 点 = Editor/App/EditorAppScripts.cpp:177 `watcher_.Start(ctx_.Assets().AssetsRoot())`（AssetsRoot() = root_+"/Assets"，AssetDatabase.cpp:130）；而 AssetDatabase::Rescan 扫 root_ 且只排除 Scenes/Data/Builds/Game/obj/bin/点目录（AssetDatabase.cpp:351-357、700-721），即根级 Prefabs/** 入索引——06 文档「M4.5 补记：资产扫描根由 Assets/ 扩为项目根……根级 Prefabs/ 入索引」明确此扩张；编辑器内建 prefab 自带 Rescan（Editor/EditorContext.cpp:523）故日常不可见，但 git checkout/外部工具改 Prefabs/ 只靠手动「重扫资产」兜底（Editor/App/EditorAppChrome.cpp:158）
- 修复建议：把 watcher 根改为项目根（与 Rescan 口径一致，SkipDir 排除已在 Rescan 侧定义，轮询侧只需忽略点目录/obj/bin 即可），或在 FileWatcher 支持多根；若判定「只热重载 Assets/」为既定设计，则在 FileWatcher.h 与 06 §2.2 明写监控范围 ≠ 索引范围及人工重扫兜底
- 复核：独立复核员确认（编号 editor-tooling-2）

### 70. [低] `Editor/Assets/AssetDatabase.cpp:980` — Rename 在 std::sort 置换 entries_ 之后仍通过引用 e 读 guid 打日志——排序后该内存位置可能已是另一条目，日志可能报错 guid（非 UAF，仅错值）

- 模块：编辑器工具链
- 证据：AssetDatabase.cpp:974-981：`e.relPath = newRelPath; ... e.hash = HashFile(AbsolutePath(e)); std::sort(entries_.begin(), entries_.end(), ...); SaveManifest(); LEMON_LOG("资产重命名：%s（guid %016llx 引用不断）", newRelPath.c_str(), (unsigned long long)e.guid);`——e 是 entries_ 元素引用，977 行 sort 后 &e 处对象可能已换人；当前调用方用完即弃指针（Editor/Panels/AssetBrowserPanel.cpp:350）故无功能影响
- 修复建议：sort 前取 `const uint64_t guid = e.guid;`（或直接用 e.guid 打日志移到 sort 之前），日志改用局部副本
- 复核：独立复核员确认（编号 editor-tooling-5）

### 71. [低] `Editor/Templates/VsTemplateGen.cpp:1945` — RunGuidSmokeChain 只在成功路径清理临时工程目录，10 处失败 return 全部遗漏——每次冒烟失败都在系统 temp 遗留一份完整模板拷贝

- 模块：编辑器工具链
- 证据：VsTemplateGen.cpp:1814-1816 `const fs::path tmp = ..."lemon-smoke-guid-"+pid; fs::remove_all(tmp, ec);` 开局清一次，1945 `fs::remove_all(tmp, ec);` 仅在末尾成功前调用；中间 1824、1833、1837、1862、1867、1872、1878、1896、1901、1941 共 10 处 `return false` 均跳过清理（tmp 下是由 ProjectWizard::Create 复制的整棵 vs-survivor 模板）
- 修复建议：用小 RAII 守卫（析构 remove_all）包住 tmp，或把 10 处 return 收敛到单出口（`goto cleanup` / lambda + scope_exit），失败与成功同径清理
- 复核：独立复核员确认（编号 editor-tooling-6）

### 72. [低] `Editor/Assets/AssetGpuCache.cpp:190` — RebuildAll 注释声称「按 DB 记账号升序重导入 → 编号复原」，实际遍历的是 relPath 升序的 entries_，与项目打开时 spriteId 升序的导入序不同——注释记录的不变量不成立（当前因注册表同批重建仍自洽，但任何依赖「设备丢失前后槽位稳定」的未来代码会踩空）

- 模块：编辑器工具链
- 证据：AssetGpuCache.cpp:188-192 `for (const auto& e : db_->Entries()) { ... ImportSprite(e); }` 配注释「按 DB 记账号升序重导入（与程序化页拼接后追加序 = 原分配序 → 编号复原）」；但 db_->Entries() 的顺序由 AssetDatabase.cpp:856-857 `std::sort(entries_..., a.relPath < b.relPath)` 决定 = 路径序；项目打开时的真实导入序是显式按 spriteId 排的（Editor/App/EditorAppScripts.cpp:160-170 `std::sort(imps..., a->spriteId < b->spriteId)`），两者不一致；ImportSprite 内 `p.slot = firstSlot_ + pages_.size()`（AssetGpuCache.cpp:122）故槽位分配序随之不同
- 修复建议：二者取一：RebuildAll 内先按 spriteId 排序再导入（与 OpenProjectPipeline 同口径，注释即成真），或把 190 行注释改为「按 relPath 序重导入——注册表同批重建，spriteId→槽/UV 自洽，槽位号不跨设备丢失保持」
- 复核：独立复核员确认（编号 editor-tooling-4）

### 73. [低] `Editor/App/EditorApp.cpp:1153` — Run 收尾 `host_.reset()` 前未摘除 EditorContext 的脚本宿主指针，违反同代码族自己写下的「先摘 ctx 再毁宿主，指针永不悬空」不变量，留下悬垂 raw pointer。

- 模块：编辑器主体
- 证据：EditorApp.cpp:1153 `host_.reset();` 直接销毁 ScriptHost，而 EditorContext::scripts_（EditorContext.h:219）仍指向它；EditorApp.cpp:1153 之后到 ~EditorApp 之间没有任何 `ctx_.SetScriptHost(nullptr)`。对照 EditorAppScripts.cpp:204-208 的同款处置明确写了「顺序 = 先摘 ctx 再毁宿主，指针永不悬空」。当前不可触发（该点之后 Run/~EditorApp 不再有路径经 ctx_.Scripts() 取用），属潜在 UAF：任何后续在收尾期经 ProfilerPanel.cpp:94-95 或日志路径触碰 Scripts() 的改动都会 SIGSEGV。
- 修复建议：在 EditorApp.cpp:1153 前加一行 `ctx_.SetScriptHost(nullptr);`，与 EditorAppScripts.cpp:204-208 的既定顺序对齐。
- 复核：独立复核员确认（编号 editor-app-2）

### 74. [低] `Editor/App/EditorAppActions.cpp:63；Editor/App/EditorAppChrome.cpp:865,981` — 三处忽略 ctx_.OpenScene() 的 bool 返回值，其中新建项目向导路径在场景打开失败时仍无条件打印「新项目已打开」，UI 无任何失败反馈。

- 模块：编辑器主体
- 证据：EditorAppActions.cpp:63 `ctx_.OpenScene(path);`（MenuOpenRecentScene 直达分支）、EditorAppChrome.cpp:865 `if (!pendingScenePath_.empty()) ctx_.OpenScene(pendingScenePath_);`（SceneOp 确认后分支）、EditorAppChrome.cpp:981 `ctx_.OpenScene(root + "/Scenes/Main.scene");` 后紧跟 :982 `LEMON_LOG("新项目已打开：%s（保存场景后即可 Play）", ...)`。同文件 EditorAppChrome.cpp:816 的选择器分支是检查的（`if (!ctx_.OpenScene(r.path)) LEMON_WARN(...)`），EditorAppFinal.cpp:52 也检查，唯上述三处不检查。OpenScene 失败时只往 Console 打一条 WARN（EditorContext.cpp:75-85），菜单/向导界面看不出成败，用户会以为项目已就绪。
- 修复建议：三处改为检查返回值，失败时 LEMON_WARN/ERROR 并中止后续成功日志（EditorAppChrome.cpp:982 的「新项目已打开」挪进 if 分支）；更一致的做法是让 MenuOpenRecentScene 与 runPending 复用 EditorAppChrome.cpp:816 的警告口径。
- 复核：独立复核员确认（编号 editor-app-3）

### 75. [低] `Engine/Scripting/dotnet/Lemon.SDK/Events.cs:40` — Subscribe/ReceivedCount 用未校验的 (int)GameEvent 直接索引定长 16 数组，而同文件 DispatchPackets 对同一越界做了钳制——公开 API 少一道闸，越界即 IndexOutOfRangeException。

- 模块：SDK 互操作核心
- 证据：Events.cs:30-31 `s_handlers = new List<...>[16]`、Events.cs:35 `s_received = new int[16]`；Events.cs:39-40 `int t = (int)type; (s_handlers[t] ??= ...)`；Events.cs:64 `s_received[(int)type]` 均无任何钳制。而 Events.cs:72-73 在派发路径上明确防这一件事：`s_received[t < 16 ? t : 15]++; var list = t < 16 ? s_handlers[t] : null;`。GameEvent 是 ushort 后备的公开枚举（Interop/Components.cs:411-418，共 13 个具名值），用户可强转任意值；Interop/Components.cs:414 的注释「Custom 用户区起点（Custom + 用户资产注册 id）」字面上也诱导 `(GameEvent)(Custom + n)` 写法。仓库内现有 Subscribe 调用全部用具名成员（≤12，已 grep 全仓确认），故当前无实发故障——属测试覆盖不到的高危路径：异常若发生在 GameMain.Configure（经 dmLoad_ → C++ 调用链）会逃逸出 SafeCall 的护栏。
- 修复建议：在 Subscribe/ReceivedCount 入口补与 DispatchPackets 同口径的钳制：`int t = (int)type; if (t < 0 || t >= s_handlers.Length) { Console.Error.WriteLine($"[lemon][error] Events.Subscribe: type {(int)type} 越界（数组 {s_handlers.Length}）——订阅被拒"); return; }`；ReceivedCount 同理返回 0。长期把 16 改成由枚举反射出的 `Enum.GetValues<GameEvent>().Length` 上限值，消除手填常数与枚举漂移。
- 复核：独立复核员确认（编号 sdk-interop-2）

### 76. [低] `Engine/Scripting/dotnet/Lemon.SDK/Behaviours.cs:214` — AttachEx 的重复挂载闸用线性扫描 slot.Instances 判重，而同槽的 slot.ByEntity 字典（:234 刚登记）本可 O(1) 判定——批量挂载路径上是 O(N²)，与 #M12 已在 Detach 侧修掉的同类问题同源。

- 模块：SDK 互操作核心
- 证据：Behaviours.cs:214-220 `for (int i = 0; i < slot.Instances.Count; i++) if (slot.Instances[i].gameObject.Entity.Id == e.Id) { ... return 0; }`；紧接着 Behaviours.cs:234 `slot.ByEntity[e.Id] = idx; // #M12 双层索引登记（槽内下标 + 槽号）`。即判重所需的 O(1) 索引在同一函数内就已建成，却仍走全表扫描。#M12 的注释（Behaviours.cs:42-47）明确记载 Detach 侧「原对全部类型槽 ×全实例线性扫描，批量销毁 N 实体 = O(N×总实例数)（清屏双重放大）」已修，Attach 侧未同步。触发面 = 场景装载/EnterPlay 的逐槽 AttachEx（ScriptHost.ResolveSlotBehaviourEx 每槽一次）：当前样例规模（svr-test 脚本实例个位数、td-author-path 塔数个位数）不可观测，但「每实体一个脚本」的场景即二次放大。
- 修复建议：把 :214-220 的循环换成 `if (slot.ByEntity.ContainsKey(e.Id)) { 原红字; return 0; }`（字典在同一实体同槽唯一的前提下与线性扫描等价——该唯一性正是 :215 断言维护的）；红字文案保留不变。
- 复核：独立复核员确认（编号 sdk-interop-1）

### 77. [低] `Engine/Scripting/dotnet/Lemon.SDK/AssetRef.cs:38` — 同一文件里两个相邻的 hex 解析器对 "0x" 前缀口径不一致：FromHex 不接受（静默返回 None），TryOfHex 明确接受——照 GuidLow32 文档学会「0x 可选」的作者调 FromHex 会拿到空引用。

- 模块：SDK 互操作核心
- 证据：AssetRef.cs:38-42 `ulong.TryParse(hex, NumberStyles.HexNumber, ...)` —— NumberStyles.HexNumber 不含 AllowLeadingSign/前缀，"0x…" 直接解析失败 → 返回 `new AssetRef(0, kind)`（IsNone = true，AssetRef.cs:30）。而 AssetRef.cs:73 `if (s.Length > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s = s.Substring(2);` 明确剥前缀，其文档（AssetRef.cs:61-64）写「可选 `0x` 前缀」。两者都是 M8.5 批⑤ 为收口手填 GUID 痛点新增的入口（AGENTS.md/ADR-020 背景 7 记录的痛点正是「手抄低 32 位」），失败模式都是静默的（不抛、不 warn），故不一致会直接变成「引用了却为空」的暗坑。
- 修复建议：把前缀剥离收敛成一处：在 AssetRef.cs 加 `private static string? StripHexPrefix(string? s)`（复用 GuidLow32.TryOfHex:73 的判定），FromHex 与 TryOfHex 都先过它；或在 FromHex 的 XML 注释里显式写「不接受 0x 前缀（与 GuidLow32.TryOfHex 不同）」并把该差异写进 docs/Manual 的 AssetRef 一节。
- 复核：独立复核员确认（编号 sdk-interop-3）

### 78. [低] `Engine/Scripting/dotnet/Lemon.SDK/SceneManager.cs:318` — await 无效 op（OpId=0）时 awaiter 永不完成：续跑被静默丢弃，await 后的代码永不执行且无任何红字。

- 模块：SDK 功能面
- 证据：LoadSceneAsync 对 Additive（SceneManager.cs:165-170）或请求未被受理（Native.SceneLoadAsyncRequest 返回 0，NativeApi.cs:506-510）时返回 default(AsyncSceneLoad)（OpId=0）。此时 `await op`：IsCompleted → Native.SceneAsyncQuery(0,...) 因 `opId == 0` 守卫返回 false（NativeApi.cs:523，SceneManager.cs:104-106），编译器遂调 UnsafeOnCompleted → SubscribeCompletedOnce(0, cont)，而该函数第一行 `if (opId == 0 || continuation == null) return;`（SceneManager.cs:320）直接丢弃续跑——continuation 再无第二个调用点（FireCompleted 只可能被 kind3 事件触发，无效 op 永无事件）。SubscribeCompleted 对 opId=0 同样直接 return（SceneManager.cs:300），即整个无效 op 面上 completed/await 都是静默死路。文件头注只声明「default = 无效 op：progress 恒 0 / isDone 恒 false / completed 不触发」（SceneManager.cs:56-58），未提示 await 形态后果。
- 修复建议：SubscribeCompletedOnce 对 opId==0 改为 `continuation(); return;`（无效 op = 无需等待，立即直跑）；或让 AsyncSceneLoadAwaiter.IsCompleted 对 opId==0 返回 true（SceneManager.cs:104-106 加 `|| opId == 0`），与 Unity「无效 AsyncOperation 立即可等」一致。二选一，勿两处都改。
- 复核：独立复核员确认（编号 sdk-features-3）

### 79. [低] `Engine/Scripting/dotnet/Lemon.SDK/SceneOps.cs:103` — HasPendingAttach 用 (byte)typeId 与 CompId 比较，typeId ≥ 256 时截断误判，与同文件 #51 的 255 守卫口径不一致，可能把「未挂」误判成「已在加」而静默漏挂脚本。

- 模块：SDK 功能面
- 证据：AttachScript/DetachScript 都先拦 `(uint)typeId > 255u` 并红字丢弃（SceneOps.cs:73-76、86-89，注释指明「SceneOp.CompId 是 byte，静默截断会挂错类型——#51」）；但 HasPendingAttach 直接把 CompId 与 `(byte)typeId` 比（SceneOps.cs:103）。调用方 GameObject.AddComponent 的顺序是 GetInstance→HasPendingAttach→AttachScript（GameObject.cs:45-47）：若注册表已有 ≥257 个行为类型，typeId=256 的 AddComponent 会因 `(byte)256 == 0` 命中 typeId=0 的待决 AttachScript 而提前 return——既不挂脚本、也不再触发 AttachScript 那句红字，症状从「响亮丢弃」退化为「静默无效」。
- 修复建议：HasPendingAttach 入口加 `if ((uint)typeId > 255u) return false;`（与 AttachScript 同口径），或把比较改为 `s_pending[i].CompId == (byte)typeId && typeId <= 255`。
- 复核：独立复核员确认（编号 sdk-features-6）

### 80. [低] `Engine/Scripting/dotnet/Lemon.SDK/Anim.cs:45` — uint 版 Play/Queue/CrossFade 不拦 clipId==0：Anim.Play(g, Anim.ClipId(坏 GUID)) 会静默把 clipId 写成 0（落到引擎 M2 无 clip 老路径），而字符串重载对同一失败是红字 + no-op，两口径不一致。

- 模块：SDK 功能面
- 证据：ClipId 对非法 hex 返回 0 并红字一次（Anim.cs:34-41，走 GuidLow32.TryOfHex）；字符串版 Play 有 `if (id != 0) Play(g, id, loop);` 闸（Anim.cs:89-93），ResolveClip 注释明写「不能拿 0 写组件（clipId 0 = 挂 Animator 关闭语义）」（Anim.cs:70-72）。但 uint 版 Play(g, clipId, mode) 无任何 0 判，直接 `an.ClipId = clipId;`（Anim.cs:52），Queue/CrossFade 同样（Anim.cs:107、Anim.cs:129）。引擎侧 clipId=0 不崩溃而是静默降级：AnimatorSystem 对 `clips.Find(0)` 未命中走 M2 占位周期路径、不再写 spriteId（Engine/Systems/Systems.cpp:1140-1154）——动画定格/失效而非明显报错。组合 `Anim.Play(g, Anim.ClipId(x))` 是 SDK 自己鼓励的写法，恰好踩中。
- 修复建议：uint 重载（Play/Queue/CrossFade）入口加 `if (clipId == 0) { 红字一次（去重表）; return; }`，与字符串重载的 0 闸对齐；或在 ClipId 文档注释显式写「返回 0 时调用方须自查，勿直传 uint 重载」。
- 复核：独立复核员确认（编号 sdk-features-4）

### 81. [低] `Engine/Scripting/dotnet/Lemon.SDK/GameUI.cs:103` — staging 去重缓存键用 "|" 裸拼接 doc/key/限定名且不转义，不同 (doc,key) 对可撞同一键，导致合法写入被静默吞。

- 模块：SDK 功能面
- 证据：DedupSkip 的键为 "t|"+doc+"|"+key（GameUI.cs:129）、"a|"+doc+"|"+key+"|"+attr（:137）、"c|"+doc+"|"+key+"|"+cls（:144）、"s|"+doc+"|"+key+"|"+prop（:152）、"r|"+doc+"|"+key（:160），命中判定只比载荷串（GameUI.cs:105-107）。取 doc="a"、key="b|c" 与 doc="a|b"、key="c" 两组，键均为 "t|a|b|c"。本文件对去重缓存可靠性极度敏感——注释自述「失效五处 = 各 s_lastSent.Clear() 点——漏一处 = 静默丢写」（GameUI.cs:96-97）——但键空间可碰撞这条没人防；RML 元素 id 由作者自定，"|" 合法。
- 修复建议：键改不可碰撞编码：如 `"t|" + doc.Length + ":" + doc + "|" + key`（长度前缀），或把 s_lastSent 的键改成 ValueTuple<string,string,string>（Dictionary 支持元组键）。
- 复核：独立复核员确认（编号 sdk-features-5）

### 82. [低] `Engine/Scripting/dotnet/Lemon.SDK/SceneManager.cs:144` — 同步 LoadScene 取消在途 async op 时不走 RetireInFlight，被取消 op 的 C# 注册表项（completed 订阅闭包 / awaitOnce 续跑 / allow 镜像）与 s_inFlight 一直残留到 PlayReset。

- 模块：SDK 功能面
- 证据：LoadScene（SceneManager.cs:144-156）只发 Native.SceneLoadRequest；引擎侧 SceneSwitcher::Request 明确 `if (async_.HasInFlight()) async_.Cancel("同步 LoadScene 请求（单槽统一：显式同步赢）")`（Engine/ECS/SceneSwitcher.cpp:280-281），取消 = completed 永不推（AsyncSceneLoader::Cancel，SceneSwitcher.cpp:41-49，opId 归 0）。C# 侧 RetireInFlight 只被 LoadSceneAsync 调用（SceneManager.cs:173），其注释自述「只兜取消路径：completed 永不推 = 订阅闭包/镜像永不释放」（SceneManager.cs:339-341）——同步路径正是取消路径却不调。后果：op.completed += h 的闭包（常捕获 LemonBehaviour 实例）与 s_awaitOnce 续跑被根住直到 lemon_play_reset（SceneManager.cs:353-360），且 await 该 op 的异步方法永久不续跑（无诊断）；s_inFlight 停留在旧 opId，只有再发一次 LoadSceneAsync 才自愈。
- 修复建议：LoadScene 在 Native.SceneLoadRequest 返回 1（请求被受理）后补一次 `RetireInFlight();`（与 LoadSceneAsync:173 同位）；或增加「引擎 WARN 取消」回调通道。补测试：async 在途 → 同步 LoadScene → 断言 s_completed/s_awaitOnce 无残留。
- 复核：独立复核员确认（编号 sdk-features-2）

### 83. [低] `Engine/Scripting/dotnet/Lemon.SDK/Anim.cs:36` — Anim.ClipId 的 hex 解析口径（GuidLow32.TryOfHex，少于 8 位即拒）与 GuidOf/ResolveClip/Audio（ulong.TryParse，任意长 hex 都收）不一致，而 Anim.cs:32-33 注释声称四者一致。

- 模块：SDK 功能面
- 证据：Anim.cs:31-33 注释称「换算委托 GuidLow32.OfHex…与 GuidOf/ResolveClip/Audio 一致」；ClipId 走 GuidLow32.TryOfHex，`if (s.Length < 8) return false;`（AssetRef.cs:74，Anim.cs:36）→ Anim.ClipId("1A2B") = 0 + 红字；而 GuidOf 用 `ulong.TryParse(guidHex, HexNumber, ...)`（Anim.cs:197-200）、ResolveClip 回退同样裸 ulong.TryParse（Anim.cs:75-78）、Audio.Play/PlayAt/PlayBgm 亦同（Audio.cs:34-37、68-71、91-94）→ 同一串 "1A2B" 被解析成 0x1A2B。短 hex 对真实资产 GUID（16 位）无意义，实际影响限于错误路径诊断一致性（一条红字 no-op、另一条静默查不到 clip），且 GuidLow32「低 32 位唯一实现」的收敛目标（AssetRef.cs:53-55）在这三处被绕过。
- 修复建议：二选一并改注释：要么 GuidOf/ResolveClip/Audio 也改走 GuidLow32.TryOfHex/OfHex 收口为单一解析口径，要么把 Anim.cs:32-33 的「与 GuidOf/ResolveClip/Audio 一致」改为「短于 8 位 hex 视作非法（GuidOf 等的宽松口径不适用于 clipId 直映射）」。
- 复核：独立复核员确认（编号 sdk-features-7）

### 84. [低] `Lemon/Engine/Scripting/dotnet/Lemon.Entry/DomainManager.cs:94` — Lemon.Events.Reset() 不清 public static event PlayResetHook——用户域在静态构造器里订的 Play 复位钩子跨域残留，每次 lemon_play_reset 都会连旧域钩子一起执行，并钉住旧 ALC。

- 模块：C# 宿主入口
- 证据：Events.cs:105-110 的 Reset() 只清 s_pending/s_handlers/s_received，未触及 Events.cs:137 的 `public static event Action? PlayResetHook`；Exports.cs:140-148 lemon_play_reset → Lemon.Events.PlayReset() 会 Invoke 全部订阅（Events.cs:125-131）。用户侧在静态构造器订阅：demo/svr-test/Assets/Scripts/GameFlow.cs:30 `static GameFlow() => Lemon.Events.PlayResetHook += () => Booted = false;`、LoadingScreen.cs:26、模板 Lemon/Editor/Templates/VsTemplateGen.cpp:854。换域后旧域钩子仍在表内（无 -= 路径），每次进/出 Play 都会对已冻结的旧域静态补一刀，同时让旧 ALC 多一条根。与 finding 1 同根（F37 清单只覆盖了 Events/UI 的 handler 表，漏了公开静态事件面）。
- 修复建议：Events.Reset() 内补 `PlayResetHook = null;`（PlayReset() 保持不变——跨局存活是既定口径），与 s_handlers 同点位清。
- 复核：独立复核员确认（编号 sdk-entry-2）

### 85. [低] `Lemon/Engine/Scripting/dotnet/Lemon.Entry/Exports.cs:172` — 两个用宿主传入下标直接索引数组的 UCO 导出没有 try/catch，违反本文件自己写明的 M4.6 导出纪律（越界即 coreclr abort）；当前不可达，属纪律缺口。

- 模块：C# 宿主入口
- 证据：Exports.cs:51-54 自述纪律：“所有可能有业务异常的导出一律 try/catch 转 0 返回值 + stderr”，dm_*/ui_ops_pull/script_fields_*/attach_ex/scene_event 都已照做；但 Exports.cs:171-173 lemon_batch_query → Batch.CopyQuery（Batch.cs:49-55）里 `Lemon.Scripting.GetQuery(systemIndex)`（Scripting.cs:102 = List 索引器）与 Exports.cs:483-489 lemon_blit_copy 里 `LayoutTables.Comps[compId]` 均无护栏——下标来自宿主/测试。可达性核查：ScriptHost.cpp:907-909 的 i 恒 < lemon_batch_count() 同源返回值，tests/script/main.cpp:3034 传注册表内 compId，故现无触发路径；但一旦宿主侧计数与注册表不同步（或旧宿主配新 SDK），异常逃逸 UnmanagedCallersOnly = 整进程 abort（Exports.cs:52-53 记录的 M4.6 实测闪退根因）。
- 修复建议：lemon_batch_query/lemon_blit_copy 补 try/catch 转 -1/0 + stderr（与 ui_ops_pull 同款），或至少在 Batch.CopyQuery 内加 (uint)systemIndex 界检查返回 -1、blit 加 compId 界检查。
- 复核：独立复核员确认（编号 sdk-entry-4）

### 86. [低] `Lemon/Engine/Scripting/dotnet/Lemon.Entry/Exports.cs:177` — lemon_batch_tick 是零调用点的死导出，且函数体走非池化 PostBatch——每次调用分配闭包 + Command（内含 ManualResetEventSlim），正是 GC 纪律（04 §5）要为热路径消灭的形态。

- 模块：C# 宿主入口
- 证据：Exports.cs:176-178 `lemon_batch_tick(...) => DomainManager.PostBatch(() => Batch.Tick(frames, count));` 每次 new 闭包 + new Command（DomainManager.cs:30-35、76-83）。同族热路径已池化：lemon_scripts_tick（Exports.cs:216-217）→ PostBatchTick（DomainManager.cs:331-337，静态单槽命令零分配）。而 lemon_batch_tick 无任何调用方：ScriptHost.h:394 明注“lemon_dm_unload / lemon_batch_tick 两导出无任何调用点（帧执行走 scriptsTickFn_）”，引擎只解析 lemon_scripts_tick（ScriptHost.cpp:790），tests/script/main.cpp 也未解析它（3044-3049 只取 dm_load/unload/tick）。
- 修复建议：删除 lemon_batch_tick 导出（及 Batch.cs:2 对应注释），或至少改走 DomainManager.PostBatchTick 同款池化路径，避免留一个“看起来是批量入口、实际零消费者且每次分配”的诱导面。
- 复核：独立复核员确认（编号 sdk-entry-3）

### 87. [低] `demo/svr-test/Assets/Scripts/PlayerBehaviour.cs:474-478` — 环绕刃自愈循环把 Instantiate.Prefab 的返回直接 _blades.Add(g.Entity.Id)，不查 Alive；prefab guid 写坏时循环每帧重试 N 次失败实例化 + N 条 LEMON_WARN，永不停止

- 模块：演示游戏
- 证据：Instantiate.Prefab 失败返回句柄 0 的 GameObject（Engine/Scripting/dotnet/Lemon.SDK/Assets.cs:42-46），宿主侧每次失败都 LEMON_WARN 一条且无去重（Engine/Entry/GameEntry.cpp:255-259；LEMON_WARN 无 dedup，Engine/Core/Log.h:39）。于是 while (_blades.Count < _bladeCount) 每轮 Add(0)，下一行 479 的 RemoveAll 又把 0 全删 → 每帧重来 _bladeCount 次：既刷屏又白烧。_bladePrefab 来自 weapons.tab 的 blade.prefabGuid，仅校验长度 ==16 不校验资产存在（285 行），作者手滑即触发。同型缺陷在 demo/ui-test/Game/PlayerCombat.cs:222-226。对照同文件 EnsureAlly 的正确写法：_ally = g.Alive ? g.Entity.Id : 0（454 行）。
- 修复建议：两处都改成 var g = Instantiate.Prefab(...); if (!g.Alive) { warn-once 一次「blade prefab 不可用」并 break/return; } _blades.Add(g.Entity.Id);（warn 用静态 bool 去重，避免逐帧刷屏）。
- 复核：独立复核员确认（编号 demo-games-2）

### 88. [低] `demo/svr-test/Assets/Scripts/PlayerBehaviour.cs:701-713` — _reviveUsed 没有进 StateBag，热重载会把「本局已用过复活」忘掉，等于白送一条命

- 模块：演示游戏
- 证据：OnHotReloadOut 只搬 time/kills/best/dead/pending/rotation/blades/swordx/ally（704-712 行），_reviveUsed（113 行声明）缺席；换装后新实例该字段回落 false（Behaviours.cs:221-231 新建实例 + 只恢复包内键）。Die() 的分叉只看它：!_reviveUsed → 弹复活对话并置 true（674-677 行），否则走 GameFlow.ShowResults 结算（678-683 行）。于是「首死已复活 → 改代码热重载 → 再死」会第二次弹出复活对话而不是结算。同批遗漏的还有 _cardsShown（不过 UpdateCards 会自行重弹，影响较小）；_mobHits/_playerHits/_fxTexts/_fxBars 的归零在 132-134 行有注释说明属可接受降级，_reviveUsed 无任何说明。
- 修复建议：OnHotReloadOut 增 bag.Set("revive", _reviveUsed); OnHotReloadIn 增 if (bag.TryGet("revive", out bool rv)) _reviveUsed = rv;（与 dead/pending 同口径）。
- 复核：独立复核员确认（编号 demo-games-4）

### 89. [低] `demo/svr-test/Assets/Scripts/DayNightCycle.cs:32-37` — 热重载后 Start 会再跑一遍并把 Global 灯硬重置到「晨」关键帧，与 OnHotReloadIn 注释承诺的「Tween 从现值起步，无视觉跳变」相反

- 模块：演示游戏
- 证据：整域换装后 Play 世界是原位换实例：EditorContext.RefreshScriptsAfterReload → ResolveSlotBehaviourEx → attach_ex（Editor/EditorContext.cpp:472-486、Engine/Scripting/ScriptHost.cpp:1258-1272）→ C# Behaviours.AttachEx 里 slot.StartPending.Add(true)（Engine/Scripting/dotnet/Lemon.SDK/Behaviours.cs:231），下一 tick 的 TickStartUpdate 必跑 Start（Behaviours.cs:332-343）。而 Start 无条件调 Lighting.SetGlobalAmbient(gameObject, kColors[0], kIntensity[0])（36 行）把 color/intensity 整写回晨帧（0.55/暖白）；随后 Update 才以「被重置后的现值」为起点补间到 _phase+1（43-44 行）。结果：夜间换装 → 天色先跳回白昼再渐变，58-63 行注释「无视觉跳变」不成立。
- 修复建议：把初始落帧改成只做一次：加一个 private bool _seeded，Start 里 if (!_seeded) { SetGlobalAmbient(...); _seeded = true; }，并把 _seeded 一并写进 OnHotReloadOut/In 的 StateBag（或改为在 Awake 里判 _count==0 && bag 无 phase 键时落帧）。
- 复核：独立复核员确认（编号 demo-games-3）

### 90. [低] `demo/svr-test/Assets/Scripts/AnyStateProbeBehaviour.cs:34,77-84,64` — 热重载会把探针状态机打回 WaitIdle，而 Animator2D 仍驻留在终态 Death clip，于是 1 秒后误判 FAIL 并把 anytest.verdict 写成失败

- 模块：演示游戏
- 证据：换装后 C# 实例是全新的（Behaviours.cs:221-231），_phase 回落初始值 Phase.WaitIdle（34 行）、_t 归零；但 Animator2D 是引擎侧组件、跨域不动，Death 又落 terminal 白名单（本文件 17-20 行注释即断言「终态驻留」），所以 Cur() 仍返回 kDeath。Update 的 WaitIdle 分支 cur != kIdle 且 _t > 1f → Fail("入口应为 Idle")（84 行）→ Verdict() 写 Lemon.Save.SetString("anytest.verdict", "FAIL:入口应为 Idle")（64 行）→ Done。即 anytest.scene 播放中改一次代码，无头验收档就被写成假失败。注：回归链是无头 lemon-game 跑法（docs/Plans/M8/2026-10-16-b11-any-state.md:125 的 --smoke --play --frames 800），不触发热重载，故不影响现有门禁。
- 修复建议：探针加自愈：Awake/OnHotReloadIn 里若 Animator2D.ClipId 已是 kDeath（或 _phase 初始而 clipId 非 kIdle），先把 Anim 重置回 entry（Anim.Play(gameObject, kIdle) 或 Anim.SetParam speed=0 让其回落）再进相①；或把 _phase/_t 也纳入 OnHotReloadOut/In 迁移（int 可入包）。
- 复核：独立复核员确认（编号 demo-games-5）

### 91. [低] `Templates/vs-survivor/Assets/Scripts/GameFlow.cs:31` — 热重载包漏了边沿位与结算文案两族静态——重载后首帧若按着 Esc/P 或 R 会凭空触发一次暂停/重开；在结算屏热重载则结算屏被重灌成空白。

- 模块：模板与样例
- 证据：① `GameFlow.cs:31` `private static bool prevPause, prevConfirm;` 是边沿记忆，`GameFlow.cs:76-77` 用 `Input.Pause && !prevPause` 判上升沿。域重建后静态归零（`GameFlow.cs:362-374` OnHotReloadOut 只存 st/from/fxtext/fxbar/vmaster/vbgm/vsfx/vui/booted/battle，没有这两个位），若热重载发生时用户正按住 Esc/P，重载后首帧 `prevPause=false` 即判出一次假边沿 → 无端 `SetPaused(true)`（:85）或从菜单 `EnterRun()`（:80）。② `GameFlow.cs:44-45` `resTitle/resScore/resTime/resKills/resBest` 静态未入包，而 `GameFlow.cs:239-241` `OnDocReloaded(ResultsDoc)` 会在 `St == State.Results` 时调 `ShowResults(resTitle, …)` 重灌——重载后这些串为 ""，结算屏标题/分数/时间/击杀/纪录全变空白（`GameFlow.cs:157-161` 五个 SetText 写空串）。
- 修复建议：OnHotReloadOut/In 补 `bag.Set("pPause", prevPause); bag.Set("pConfirm", prevConfirm);`（bool 在白名单内）；结算文案串不能入包（`StateBag.cs:5-6` 明确 string 不入包），改为在 OnDocReloaded 的 Results 分支加“文案为空则跳过重灌”的闸，或把五串编码进一个已有的数值键旁的备用键（如用 kills/time 反推）——最小修法是加空串闸。
- 复核：独立复核员确认（编号 template-samples-5）

### 92. [低] `tests/engine/TestMain.cpp:22` — tests/CMakeLists.txt:5 自称「checks 总数不变（34,346 硬门）」，但 g_checks 只被打印，全仓没有任何断言或门禁校验它——少几条断言只会让数字变小，套件照样 exit 0。

- 模块：引擎单测（核心域）
- 证据：TestMain.cpp:22 `LEMON_LOG("engine-tests: %d checks OK", g_checks);` 之后 :23 `return 0;`，无任何下限/等值校验。tests/CMakeLists.txt:5 注释「函数体原样搬运，checks 总数不变（34,346 硬门）」；AGENTS.md 与 09-Testing.md 亦按批次登记具体 checks 数（如 35,165），说明该数字被当作回归信号，却未机器化。Expect（TestFramework.h:11-17）失败即 abort，故「少断言」与「断言失败」两种回归形态中，前者无任何自动拦截。
- 修复建议：在 TestMain.cpp 收尾加下限断言（如 `Expect(g_checks >= 34000, "engine-tests check count floor (silent assertion loss tripwire)")`，阈值随批次上调），或让 tools/ci-daily.sh 对 `engine-tests: N checks OK` 行做数值门禁；前者更能防「删测试」这一类静默回归。
- 复核：独立复核员确认（编号 tests-engine-core-7）

### 93. [低] `tests/engine/RendererTests.cpp:155` — TestBatchKey 的「排序键布局」断言全是对手写常量的整数比较，一次引擎代码都没调，恒真。

- 模块：引擎单测（核心域）
- 证据：RendererTests.cpp:155-157 `uint64_t kLowLayer = ((uint64_t)0 << 56) | (0xFFFFull << 40); uint64_t kHighLayer = ((uint64_t)1 << 56) | (0x0000ull << 40); Expect(kLowLayer < kHighLayer, "sorting layer dominates batch key")` —— 0x00FF… < 0x01FF… 是算术恒真；:160-162 `uint64_t o1 = (1ull << 24) | 5; uint64_t o2 = (2ull << 24) | 1; Expect(o1 < o2, "order within batch")` 同理。真实布局在 `SpritePacket::sortKey`（Engine/Renderer/Renderable.h:65-67：layer<<56 | keyHash 摘要<<40 | order<<24 | seq），本函数未触碰 MakeBatchKey（:142-151 只测批键本身）也未触碰任何 Extract 产物。
- 修复建议：把布局断言落到真实产物：用 RenderableManager 建两个不同 layer 的 renderable，Extract 后比较返回包的 sortKey（低层在前）；同层同键不同 order 再比一轮——直接对照 Renderable.h:65-67 的字段语义。TestRenderableExtractOrder（:260-296）已有可复用夹具形状。
- 复核：独立复核员确认（编号 tests-engine-core-3）

### 94. [低] `tests/engine/RendererTests.cpp:173` — TestSortStability 的夹具让 100 个 sortKey 全不相同，「稳定排序」这一被宣称验证的性质在夹具里不可能被触发；结构体的 id 字段只写不读。

- 模块：引擎单测（核心域）
- 证据：RendererTests.cpp:172-173 `v.push_back({(1ull << 56) | ((uint64_t)(i % 7) << 24) | (uint64_t)(99 - i), i})` —— 低 24 位 99-i 两两不同 ⇒ 100 个键全异，std::sort 与 std::stable_sort 输出逐位相同，比较器换成非稳定排序也不会被发现。:175-176 只断言 `v[i-1].sortKey <= v[i].sortKey`（std::sort 也满足），:168 结构体里的 `int id` 从未被读取——正是「该断的没断」的信号。函数头注释宣称「同批键包 order/seq 有序 → 稳定可复现」，却没有任何相等键样本。
- 修复建议：夹具改为含相等键：让若干元素共享同一 (layer<<56)|(keyHash<<40)、order 亦相同，仅 seq/id 递变；排序后断言相等键段内 id 单调不降（= 创建序保留），纔真正钉住 Extract 排序段依赖的稳定性。
- 复核：独立复核员确认（编号 tests-engine-core-4）

### 95. [低] `tests/engine/LightTests.cpp:397` — F18 剔除用例两处注释把视口半高写错一倍（半高 20 写成 10），注释给出的 y 区间与实际 SetViewport 语义不符——断言因余量充足仍成立，但证据注释误导后续收紧。

- 模块：引擎单测（核心域）
- 证据：`RenderableManager::SetViewport(Vec2 center, float halfW, float halfH, float margin)`（Engine/Renderer/Renderable.h:139）→ `Rect::FromCenterHalf(center, halfW, halfH)`（Engine/Renderer/Renderable.cpp:120-121；Engine/Core/Math.h:114-116）。LightTests.cpp:397 `rm.SetViewport(Vec2{100, 100}, 100, 20, 0.0f); // y∈[90,110]` —— 实际 y∈[80,120]（halfH=20）；:400 `rm.SetViewport(Vec2{100, 40}, 100, 20, 0.0f); // y∈[30,50]` —— 实际 y∈[20,60]。断言仍成立：渲染位 y=40、r=4，ry+r=44 < 80 被剔（:398），反向 40∈[20,60] 保留（:401）——即用例正确、注释错。
- 修复建议：把两处注释改成 y∈[80,120] / y∈[20,60]（或把 halfH 改成 10 使注释成立）；建议同时在注释里点明「锚点 100 界内 / 渲染位 40 界外」这组关键数，避免下次调阈值时踩空。
- 复核：独立复核员确认（编号 tests-engine-core-6）

### 96. [低] `tests/engine/EditorTests.cpp:1966` — `Expect(... || true, "baseline")` 是恒真式：计入 g_checks 却永远不可能失败，是一条死断言（虚增 checks 总数）。

- 模块：引擎单测（玩法域）
- 证据：tests/engine/EditorTests.cpp:1966 `Expect(!ctx.DetectAutosaveRecovery().empty() || true, "baseline");`。tests/engine/TestFramework.h:11-17 的 `Expect` 无条件 `++g_checks`，所以该行让计数 +1 而不提供任何判据；真正的节拍门断言是随后 1967-1969 的 `ctx.TickAutosave(1.0/299.0/301.0)` 与 1971 的 `Expect(fs::exists(as, ec), "autosave written at interval tick")`。全仓仅此一处（已 grep 确认）。
- 修复建议：删掉该行；或换成有意义的对照——在 `ctx.TickAutosave(299.0)` 后断言 autosave 文件尚不存在（1971 行只覆盖了「到点后写」的阳性侧，缺阴性侧）。
- 复核：独立复核员确认（编号 tests-engine-gameplay-2）

### 97. [低] `tests/engine/AudioTests.cpp:831` — 内层块重声明 `center`，遮蔽函数作用域的同名常量；当前两处取值相同所以无害，但将来只改其中一处会静默改变半条断言曲线。

- 模块：引擎单测（玩法域）
- 证据：tests/engine/AudioTests.cpp:786 `const float center = 0.70710678f;`（函数作用域，被 803/807/813 行的 mixPeak 用例经 lambda 捕获使用）；831 `const float center = 0.70710678f;`（818 行起的 `{}` 块作用域），832-833 的 `lIn`/`rIn` 用的是内层这个。两侧现值一致故测试通过，但已构成 shadowing。
- 修复建议：删掉 831 行的内层声明，直接复用外层 `center`；或把该常量提为 `constexpr float kCenterPan = 0.70710678f;` 全文件共用。
- 复核：独立复核员确认（编号 tests-engine-gameplay-3）

### 98. [低] `tests/script/main.cpp:2687` — 断言值正确但失败消息里的字节数写错（写 4、实际 5），将来这条红字会把人引向错误方向。M8.5 新增

- 模块：引擎单测（玩法域）
- 证据：tests/script/main.cpp:2687-2688 `Expect(r.labelBytes == 5.0f && r.labelHash == Fnv64("TD塔"), "phase A: Label utf8 applied (4 bytes + fnv)");`。被测 JSON 在 2560 行 `"Label":"TD塔"`——'T'(1B)+'D'(1B)+'塔'(3B) = 5 字节，与被测的 `5.0f` 一致；同文件 2713/2829 行对 "夜战塔" 的正确记法是 "(9 bytes)"，可见此处是残留旧值。
- 修复建议：消息改为 "phase A: Label utf8 applied (5 bytes + fnv)"。
- 复核：独立复核员确认（编号 tests-engine-gameplay-5）

### 99. [低] `tools/packager/PeImports.cpp:142` — import descriptor 链到 512 项仍未见终项时静默返回已收集的部分表（err 为空），违反本文件「超限 = 坏档而非裁剪」的自述口径，会把依赖收不全的坏 PE 当成合法 PE。

- 模块：构建与发布工具链
- 证据：tools/packager/PeImports.cpp:142-161 `for (uint32_t i = 0; i < 512; ++i) { … break; … dlls.push_back(name); }` 循环自然结束后 :162 `return dlls;` 未置 err；而文件头 :5-6 明写「节数 ≤96 / descriptor 链 ≤512 / 名长 ≤256 / 文件 ≤512MiB——越界即 err（真实 exe 远不及这些量级，超限 = 坏档而非裁剪）」。对照 :84-87（节数超限置 err）、:31-34（文件超限置 err）、:156-159（名长置 err）三处都响，唯独 descriptor 上限不响。main.cpp:502-506 收到空 err 即认为解析成功，:764-779 自检也只重放同一份被截断的表，自洽地漏收 DLL。
- 修复建议：循环改用 bool terminated 标志：正常 break 置 true；512 次后仍 false 则 `err = "import descriptor 链超 sane 上限（>512）"` 并返回 {}。
- 复核：独立复核员确认（编号 build-tooling-2）

### 100. [低] `tools/packager/main.cpp:669` — 宿主产物剪除清单漏掉 Host.runtimeconfig.json，出包后 runtime/ 里遗留一份死文件（清单对账又因 /runtime 全豁免而永不报）。

- 模块：构建与发布工具链
- 证据：tools/packager/main.cpp:669-671 `for (const char* prune : {"Host","Host.exe","Host.dll","Host.pdb","Host.deps.json"}) fs::remove(rt / prune, ec);` 未含 "Host.runtimeconfig.json"；:668 已把它 CopyFileTo 成 Lemon.Entry.runtimeconfig.json（副本已留在包内），原件再无消费者。:848 `if (rel.rfind("/runtime",0)==0 …) continue;` 使 runtime/ 下一切文件跳过「未记账」检查，这份残留永远不会被自检发现。
- 修复建议：剪除列表补 "Host.runtimeconfig.json"（与 Host/Host.dll/Host.deps.json 同批清）。
- 复核：独立复核员确认（编号 build-tooling-1）

### 101. [低] `tools/build-manual.mjs:209` — GROUPS 分组正则重叠：14-animation.md 同时命中「工作流」的 ^14- 与「系统与发布」的 ^1[0-9]-，侧栏把同一页列两遍（且 ungrouped 检查只管漏组、不管重组）。

- 模块：构建与发布工具链
- 证据：tools/build-manual.mjs:209 `['工作流', /^0[4-7]-|^14-/]` 与 :211 `['系统与发布', /^1[0-9]-/]`；node 复算：`/^0[4-7]-|^14-/.test("14-animation.md")` 与 `/^1[0-9]-/.test("14-animation.md")` 均为 true，其余 01–13 页各只命中一组。:261-267 对每个分组都 `pages.filter(...)` 后输出链接，无去重；:268-270 的 ungrouped 检查只查「未入组」。:208 注释自述「14-animation … 分组归工作流」，意图是只归一组。
- 修复建议：把系统与发布组改成不含 14（如 `/^1[0-35-9]-/`），或给 GROUPS 加互斥约束/在 sidebarHtml 里按 page 去重（重名进 ungrouped 报错）。
- 复核：独立复核员确认（编号 build-tooling-3）

### 102. [低] `tools/build-manual.mjs:46` — 站内死链校验只覆盖 .md 与非 .md 文件，`#` 锚点链接被整条放过不校验——当前树就有一个死锚点，生成站点上点了不跳。

- 模块：构建与发布工具链
- 证据：tools/build-manual.mjs:46 `if (/^(https?:|mailto:|#)/.test(href)) return …` 直接放行锚点；而 :50-52 对 .md 做 pageSet 死链校验、:54 对图片做 existsSync 校验，唯独页内锚点无任何校验。实际命中：docs/Manual/05-scripting.md:181 `[脚本作者：资产引用](#脚本作者资产引用assetref)`，目标标题在 docs/Manual/05-scripting.md:89 `## 脚本作者：资产引用（AssetRef）`；按 :76 slug（去 `[^\p{L}\p{N}-]`）node 复算得 id = `脚本作者资产引用AssetRef`，与链接里的全小写 `assetref` 不一致 ⇒ 死锚。
- 修复建议：linkHtml 收锚点分支时校验：收集各页已生成的 heading id 集合（slug 结果），`#` 目标不在集合即 err（站内死链同口径）；同时把 05-scripting.md:181 的锚点改成实际 id。
- 复核：独立复核员确认（编号 build-tooling-4）

### 103. [低] `tools/build-manual.mjs:152` — 围栏代码块的 lang 未经 escapeHtml 就拼进 class 属性，与全文件「其余一律转义」的口径不一致，构成属性注入面。

- 模块：构建与发布工具链
- 证据：tools/build-manual.mjs:152-153 `const cls = lang ? ` class="lang-${lang}"` : ''` 后 `out.push(`<pre><code${cls}>${body.map(escapeHtml).join('\n')}</code></pre>`)`——代码体逐行 escapeHtml，lang 原样插值；:146 `const lang = line.slice(3).trim()` 直接来自 markdown 行尾。对比 :40-41 escapeHtml、:59 `inline()` 先整体转义、:94 表格单元格走 inline，lang 是唯一未转义的插值点。
- 修复建议：`const cls = lang ? ` class="lang-${escapeHtml(lang)}"` : ''`（lang 只应含 [\w+-#]，也可在拼装前用白名单校验，不合法则按 :128 同款 err 硬失败）。
- 复核：独立复核员确认（编号 build-tooling-5）

## 四、重复根因合并

- 保留 `template-samples-1`，合并 `demo-games-0`：共同根因：LoadingScreen.cs（Templates/vs-survivor 与其派生的 demo/svr-test 两份同源副本）的全部 RmlUi 写口——Begin 的 UI.Show 与驱动 Update 的 SetAttr/SetText/结尾 Hide——都不调 UI.Apply()；按 SDK 契约（不 Apply = 不进 ready 队列，宿主每帧只拉 ready）这些 op 永不生效：加载屏一帧都不显示（holdGate 门控形态下因 PlayerHud 不存在而永不出现），staging 每帧 +2 条 RawOp 无界堆积；已 grep 两份文件确认零处 UI.Apply。保留 template-samples-1（含 holdGate 形态分析、docs/Manual/10-ui.md:52 引用与测试覆盖缺口论证），demo-games-0 的「装载长期不完成时 staging 无界增长」证据并入此条。
- 保留 `demo-games-2`，合并 `template-samples-7`：共同根因：环绕刃/刃自愈循环把 Instantiate.Prefab 的返回值直接入表而不查 Alive（demo/svr-test/.../PlayerBehaviour.cs:475-477 与 Templates/vs-survivor/.../PlayerCombat.cs:236-238 逐字同形，已核对），prefab guid 手写坏时每帧重试一次失败实例化——demo 侧每次还刷一条无去重的 LEMON_WARN，模板侧静默无声；修法同为「失败即 warn-once 并停止补刃」。保留 demo-games-2（含 LEMON_WARN 无 dedup、RemoveAll 摘 0 的循环机制、ui-test 同型与 EnsureAlly 正确写法对照）。
- 保留 `sdk-entry-0`，合并 `template-samples-4`：共同根因：Lemon.SceneManager 的三个静态事件（sceneLoaded/sceneUnloaded/activeSceneChanged）不在 DomainManager.ResetManagedStatics 换域清场单点内（已核对 DomainManager.cs:89-102 清单确无 SceneManager，SceneManager.cs 仅有 PlayReset:353 无 Reset）——旧域委托跨域残留 → 旧 ALC 被钉 + 换场事件随重载次数线性叠加；template-samples-4 是该根因在 vs-survivor 模板 GameMain.cs:69 订阅上的表现，且其自证模板侧无法自解（新域 -= 摘不掉旧域委托对象），修复必须落在 sdk-entry-0 指向的 SDK 侧，故保留 sdk-entry-0。
- 保留 `editor-panels-0`，合并 `editor-inspector-3`：共同根因：EditorContext 全族遵守的「Play 中编辑不动编辑侧脏标记」（决议 #5，EditorContext.h:157 + 六处 dirty = !Playing()）被面板侧违反——Hierarchy/Viewport 8 处与 Inspector 资产槽 4 处都在 Play 可达路径无条件 ctx.dirty = true（已核对 HierarchyPanel.cpp:88 与 InspectorPanel.cpp:464 两处确无 !Playing() 守卫，而相邻的 Undo 入栈却有），Stop 后假显「有未保存更改」；根治同为在 EditorContext 收口 MarkSceneDirty() 或逐处补 !Playing() 守卫。保留 editor-panels-0（12 处清单 + 标题/确认弹消费面 + CancelGizmoDrag 纯误报分析更全）。
- 保留 `editor-smoke-0`，合并 `editor-smoke-1`：共同根因：EditorApp.cpp CLI 校验的各模式 --frames 下限是硬编码常数、未随帧链增长与裁决判据同步（已核对 EditorApp.cpp:466 smokeAnim<120、:489/:494 benchSurvivor(Lit)<600）——bench-survivor(-lit) 的 600 低于导演判据 waves≥3 所需的 660 帧（按文档最小值跑必 FAIL），smoke-anim 的 120 低于其帧链末帧 140（最小合法帧数下断言静默为假）；修法同为抬高下限并同步报错文案、文档门禁清单与 AGENTS.md 登记。保留 editor-smoke-0（覆盖两个 bench 模式且含文档自相矛盾与回归脚本掩盖分析）。

## 五、复核未确认问题（备查，共 7 条）

那 7 条复核未确认的发现应视为「有初审证据、独立复核未能确证」的待验证线索而非结论——不要直接排期，也不要不理：建议在修对应模块时顺手复现，能复现的升级为确认项并入本清单，复现不了的降级为观察项并记录原因；另外注意本确认清单自身存在编号缺号（demo-games-1、sdk-features-1、template-samples-6、tests-engine-core-5、tests-engine-gameplay-4 不在其中），缺号与那 7 条并非一一对应，勿按编号连续性推断。

1. [中] `Engine/Scripting/ScriptFieldMeta.cpp:221` — C++ 侧完整实现并单测了 manifest "def"（脚本字段默认值）契约，但同仓配对的 C# SDK ManifestJson() 从不产出该键 → ScriptFieldDesc::hasDefault 恒 false，Inspector 的「未编辑 = 显示脚本默认值」分支永不执行：一个 C# 初值为 100f 的 float 字段在未编辑时显示 0.000 并打「(默认值)」标，批③ 宣称的功能空转。
   - 证据：ScriptFieldMeta.h:20-22 与 :31 声明「默认值来自 C# 注册期的临时实例读值」「旧 SDK（无 "def"）= false」；ScriptFieldMeta.cpp:222-223 消费 `fj.find("def")`。但全仓 grep `"def"` --include=*.cs 零命中——Engine/Scripting/dotnet/Lemon.SDK/ScriptFields.cs:171-206 的 ManifestJson() 只写 name/kind/range/tip/enum/assetKind，无 def；tests/engine/EcsTests.cpp:432-441 的 fixture 是唯一带 def 的数据源（单测只测 C++ 解析器，端到端恒 false）。后果链：InspectorPanel.cpp:927-930 `if (!stored && fd.hasDefault) { v = fd.def; ... }` 不命中 → v 保持零值 → 控件显示 0.000 + InspectorPanel.cpp:1108 的「(默认值)」标记。
   - 复核意见：rejected：代码事实描述基本属实，但「缺陷」定性被本项目自记的决策文档直接否证——这是「试过并已回退」的既定设计，不是空转的 bug。

【事实侧已核实】
1) Engine/Scripting/ScriptFieldMeta.cpp:221-223 确有 `"def"` 解析并置 hasDefault；Engine/Scripting/dotnet/Lemon.SDK/ScriptFields.cs:171-206 的 ManifestJson() 只写 name/kind/range/tip/enum/assetKind；`grep -rn '"def"' --include='*.cs' .` 零命中（当前 SDK 不发该键 ⇒ ScriptFieldDesc::hasDefault 恒 false）；InspectorPanel.cpp:931-934 `if (!stored && fd.hasDefault) { v = fd.def; }` 不命中、:1104-1109 未编辑打「(默认值)」标；tests/engine/EcsTests.cpp:430-442 是手写 manifest 字面量（仅测 C++ 解析器）。这些都与发现一致。git 侧佐证：`git log -S'"def"' -- ScriptFields.cs` 空（def 导出从未进过提交），hasDefault 由 b3 提交 9d2160c 引入。

【为什么 rejected】
2) docs/Plans/M8.5/2026-11-02-b3-inspector-field-rows.md §3「试过并否掉的方案」（:42-48）与 docs/DevLog/2026-11-02-m85-b3-inspector-field-rows.md §3（:24-36）明确记录：SDK 侧注册期 `Activator.CreateInstance(t)` 读字段初始化值 → manifest 增 "def" 的方案**曾完整实现并实测炸掉 script-tests**（`single receipt after re-attach`：SubProbeBehaviour 构造函数里 Subscribe，注册期探测实例凭空注册全局订阅 → 双份回执），结论「注册期构造用户类型不安全（ctor 副作用不可枚举：订阅/静态计数/Instantiate/资源加载），已回退 SDK 侧改动」；C++ 保留 "def" 解析仅作前向兼容（未来 Source Generator 等安全来源），「当前 SDK 不发该键 ⇒ hasDefault=false」。
3) 同文件 §2（:31-33）写明当前 UX 即设计目标：「字段未编辑时显示脚本默认值不可知 → 控件以 kind 零值为起点 + 灰字 '(默认)' 后缀……不谎报默认值」。发现中「显示 0.000 + (默认值) 标」正是该既定 UX，非缺陷。ADR-020 M3 的 v1 manifest 形态（:45-52）本就无 def 键；ScriptFieldMeta.h:31 与 ScriptHost.h:334 亦注释「旧 SDK 无 'def' 键 = hasDefault=false」的降级语义。
4) 测试面：b3 门禁（计划 §5 / DevLog §2，2026-11-02 记录）engine-tests 35,120 / script-tests 1,992 / ctest 4/4 / 回归 26/26 全绿——即「无 def」状态是验收通过的状态；EcsTests 的 def fixture 测的是 C++ 解析器前向兼容契约，HEAD 下通过。我未运行构建/测试（任务要求只读），绿色状态依据 ask 陈述 + 上述文档记录。
5) 发现的「修复方向」恰是已被实证否决的方案，且 try/catch 缓解无效：炸测的不是异常而是**成功执行的 ctor 副作用**（全局订阅），文档已断言副作用不可枚举。

【附带的文档小瑕（非该发现声称的功能缺陷）】ScriptFieldMeta.h:20-22 注释仍描述「默认值来自 C# 注册期临时实例读值」的完整契约形态，与 :31 的降级注释并存，略显 aspirational；ScriptHost.h:334 写面板显示「未设置」，实际是零值 + 「(默认值)」标。属注释漂移，可在文档勘误层处理，不构成所述 medium 缺陷。
2. [低] `Engine/Scripting/ScriptHost.cpp:1246` — M8.5 的 ScriptFieldGetRaw/ScriptFieldSetRaw 是全 native 入口族里唯一没有句柄有效性闸的两个：失效句柄/占位句柄静默返回 -1/-3/0，无红字，破坏 AGENTS 记载的 D1「句柄解引用失效 = 红字 + 默认值」全族口径（非内存安全问题）。
   - 证据：ScriptHost.cpp:1246-1256 直接把 entity/cls/field 透传给 fieldGetFn_/fieldSetFn_，无 NativeHandleDereferenceable/Alive 检查；同文件其余入口全部有闸——NativeWrite:126、PrepareAttach:1099、ApplyStructural op2 AddComponent:1405、NativeMarkDontDestroyOnLoad:575（均为 b11a review H1 的 `NativeHandleDereferenceable(e) || !g_scene->Alive(ent)` + warn-once）。确证无 native 侧 UAF：C# ScriptFields.Locate 以 `slot.ByEntity.TryGetValue(entity)` 寻址，而 Entity.h:4-6 规定句柄低 32 位含 entt version 回收位、高 32 位恒零，故回收实体不会别名到旧句柄——所以这是可诊断性/一致性缺口而非内存安全缺陷。
   - 复核意见：rejected：复核结论：rejected。所谓「无闸 = 破坏 D1 全族口径 + 全族唯一」的三个支柱都与读到的代码/文档/测试不符，剩下的只是一条诊断性备注（且其自带的备选方案「在 ScriptHost.h 注释写明设计依据」恰说明它自己也不是缺陷）。

1) 「失效句柄静默 -1/-3/0」是成文契约，且被 HEAD 绿测钉住——不是疏漏。ScriptHost.h:336-342 明写失败码「-1 未命中 / -2 cap 不足 / -3 导出缺席或异常」，「未命中」即覆盖未知实体句柄；C# 侧同款 Exports.cs:390-394「寻址 = (实体, 类名, 字段名)；-1 = 未命中」。既有测试 tests/script/main.cpp:2667 `Expect(fieldGet(0xDEAD, kCls, "Speed", nullptr, 0) == -1, "get unknown entity = -1")` 逐字断言了这一「静默 -1」行为（2666/2668 同族断言未知字段/未知类 = -1）。按本次复核规则「已被现有测试覆盖且通过 → 倾向 rejected」，此项直接命中。（注：我未运行测试，绿测状态取自任务给定材料；断言行为取自读到的测试源码。）

2) D1 口径的成文范围是「句柄解引用 API」，本条路径根本不在其列。docs/Plans/M7c/2026-10-09-b11-engine-review-fixes.md:108：「D1（H1 口径）✅：红字 WARN + 返回默认值；口径统一到全部句柄解引用 API（SetComponent/GetComponent/Attach/DontDestroyOnLoad/结构命令）」；b11a 修复提交信息同 scope（三处 emplace 前 Alive 闸，Read/Has 原 null 安全）。而 field get/set 不做任何 native 句柄解引用：C# ScriptFields.Locate（Engine/Scripting/dotnet/Lemon.SDK/ScriptFields.cs:240-250）经 `slot.ByEntity.TryGetValue(entity)` 寻址，ByEntity = Dictionary<ulong,int>（Behaviours.cs:47），键只能来自真实实体 id 登记（Behaviours.cs:234 `slot.ByEntity[e.Id] = idx`），其高 32 位恒零（Engine/ECS/Entity.h:4-6「高 32 位保留」）、低 32 位含 entt version 回收位 ⇒ 失效句柄/占位句柄（高位置 1）在字典里必未命中，既无 native 侧 UAF 也无别名——这与发现自述的「非内存安全问题、无 UAF」一致，也正说明它落在 D1 规则（防 emplace 幽灵注入/防 ToEntt 截断别名）的定义之外。

3) 「全 native 入口族里唯一没有句柄有效性闸的两个」与代码不符。同文件多个入口同样没有 `NativeHandleDereferenceable(e) || g_scene->Alive(ent)` 闸：NativeFxBar（Engine/Scripting/ScriptHost.cpp:331-333，仅 `if (g_world)`）、NativeFxBarEx（:345-353，仅 `entity == 0`）把裸句柄直送 FxChannel::BarEx（Engine/ECS/FxChannel.cpp:38-45，只查 entity==0）；NativeClipByName（:412-427）、NativeAnimParamSlot（:432-440）、NativeTweenKill（:463-466）、NativeTweenKillEntity（:468-471）、NativeTweenAlive（:473-476）均无该闸。甚至 H1 族内也不统一且是既定设计：NativeHas（:99）与 NativeRead（:105）只保留占位高位半边、无 Alive 闸（readFn/hasFn 对死实体 null 安全，b11a 提交信息原文「Read/Has 原null安全」）。

4) 实际可达性也近乎为零：唯一生产调用方是 Inspector Play 态字段行（Editor/Panels/InspectorPanel.cpp:908/911/920 取、:1067/1071 写），而 Inspector 每帧对选区做 PruneSelection（:1134 → Editor/EditorContext.cpp:807-817 仅保留 `ActiveScene().Alive(e)`），死句柄进不到这两个函数。

综上：行为 = 文档化的「未命中」契约 + 绿测断言；范围 = D1 成文范围之外（无 native 解引用）；「唯一」前提 = 被 FxBar/FxBarEx/ClipByName/AnimParamSlot/TweenKill 族反证。建议（非缺陷修复）可保留：若想让口径显式化，按发现自带的备选方案在 ScriptHost.h:336-342 补一句「寻址在托管侧 ByEntity 表、句柄含 version 故无需 Alive 闸」的设计依据即可，但不构成 confirmed 缺陷。未运行构建/测试（按要求只读复核）。
3. [中] `Engine/Scripting/dotnet/Lemon.SDK/Tween.cs:38` — Tween.To<T>/Kill<T> 的泛型约束只有 unmanaged，未注册组件类型时 ComponentTable.Id<T>() 抛 KeyNotFoundException，违反本文件「返回句柄 0 = 建链失败 no-op」的契约。
   - 证据：Tween.cs:29-30 头注承诺「返回句柄 0 = 建链失败 no-op」，但 To<T> 直接调 `ComponentTable.Id<T>()`（Tween.cs:38，Kill<T> 同病在 Tween.cs:111）；ComponentTable.Id<T> 是 Dictionary 索引器 `s_ids[typeof(T)]`（Scripting.cs:17），T 为任意 unmanaged 结构（如用户自定义 struct）时抛 KeyNotFoundException 而非返回 0。同库 GameObject.AddComponent/RemoveComponent 对同类反查用 `ComponentTable.TryId(t, out byte cid)` 先判（GameObject.cs:50、79），Tween 是唯一没判的调用点。异常逃逸后同样被 Behaviours.SafeCall 吞成红字 + 60 帧后禁用行为体（Behaviours.cs:372-379）。
   - 复核意见：rejected：复核结论：机制描述部分为真，但「违反契约 / Tween 是唯一没判的调用点 / medium」三点定性均与代码和文档不符，属 SDK 既定约定，且项目自有评审已把该类问题定为低危卫生项。

一、「0 = 建链失败 no-op」契约的范围是**原生侧建链失败**，不含 C# 侧类型解析。三份权威文档对 0 的枚举完全一致且全是原生侧：
- docs/EngineDesign/04-CSharp-Scripting.md:323-326：「`tweenTo`（建补间 → 单调句柄；0 = 失败：实体亡/组件缺/字段名未命中/类型白名单外，warn-once）」；
- docs/EngineDesign/03-ECS-Runtime.md:295-296：「spriteId 等语义外用法作者自慎，建链白名单外拒建返 0」；
- docs/Plans/M6a/2026-09-28-b2-tween-a-runtime.md:37-41：「`tweenTo(...) → 句柄（0=失败：实体亡/组件缺/字段名未命中/类型不可插值）… 旧宿主未注册 = SDK 判空降级（no-op / 句柄 0）」——后者由 Tween.cs:8 头注「旧宿主未注册新表项时安全降级 no-op」落地在 NativeApi.cs:430（`Api.TweenTo == null → return 0`）。
「T 未在 ComponentTable 注册」不在上述任何枚举内；它是 C# 侧类型索引的前置步骤，不是「建链」。

二、SDK 对「未注册组件类型」的既定约定是**响亮抛**，Tween 只是遵循者，不是例外：
- Scripting.cs:30/32/34 `Query.With<T>` → `ComponentTable.Id<T>()`；Scripting.cs:61-64 `Chunk.Span<T>` 同样 `Id<T>()` 且显式 `throw new InvalidOperationException($"component {typeof(T).Name} not in query")`；
- SceneOps.cs:55-67 `AddComponent<T>`/`RemoveComponent<T>` → `Id<T>()`；
- NativeApi.cs:146、157 `Read<T>`/`Write<T>` → `Id<T>()`；
- GameObject.cs:37 头注明写设计意图「未注册脚本/非组件类型 = 抛（注册期错误当场响亮）」，:54-55 对未注册类型抛 InvalidOperationException。
因此发现中「Tween 是唯一没判的调用点」与代码不符：全库只有 GameObject.cs:50/79 用 `TryId`，而那是因为统一门面要按 typeof(T) 双路由（值组件 vs LemonBehaviour），且同函数 :54-55 对未注册类型照样抛——并非 no-op 先例。

三、项目自有评审已把这一类定性为**低 severity 卫生项**而非契约违反：docs/Reports/2026-09-30-architecture-and-defect-review.md:354（§6.3 低 severity 第 13 条 L13）：「`ComponentTable.Id<T>()` 用索引器，未绑定镜像类型抛 `KeyNotFound`，仅靠 `SafeCall` 逐行为兜（拼错类型会触发 60 帧禁用）。宜改 `TryId`」——定位在 NativeApi.cs:100,111（即现今 NativeApi.cs:146/157，索引器至今未改），建议是改进项，从未认定为 medium 契约缺陷。

四、测试面：tests/script/main.cpp:1846-1946 `TestTweenSdk` 覆盖的 no-op 全是原生侧失败且用的都是已注册类型（TestScript.cs:655 `To<Transform2D>(…,"nope",…)`、:656 `To<SpriteRenderer>(…,"spriteGuid",5u,…)` → 0，对应 main.cpp:1878-1880 断言 1611）。仓内全部泛型调用点（Lighting.cs:58-59 `To<Light2D>`、TestScript.cs:666 `Kill<Transform2D>`）与六个糖方法（Tween.cs:70/75/80/85/90 的 Transform2D/SpriteRenderer）用的都是已注册镜像类型，没有任何在仓路径触发该分支；s_ids 只在 LayoutTables 静态构造里 Bind（Scripting.cs:15、LayoutTables.cs:70），从不清理，不存在「已注册类型查不到」的假阴性。

五、异常逃逸路径本身描述准确：`ComponentTable.Id<T>()` = `s_ids[typeof(T)]`（Scripting.cs:17，Dictionary 索引器），`where T : unmanaged` 不拦用户自定义 struct，异常作为实参在 `Native.TweenTo` 调用前求值抛出，被 Behaviours.cs:369-379 `SafeCall` 的 catch 吞成红字并按 kDisableAfter=60（Behaviours.cs:357）禁用行为体。这部分与发现一致，但它对应的后果正是 04:431「脚本异常自动隔离禁用、引擎永不崩」的既定收容设计。

结论：可残留的有效内核只是「低危健壮性 nit」（错误信息不直观、缺编译期护栏）。若要改，与 SDK 约定一致的方向是加编译期约束 `where T : unmanaged, IComponent`（镜像 struct 均实现 IComponent，见 Components.cs:28 `Transform2D : IComponent`、:64 `SpriteRenderer : IComponent`），或在索引处给出可读异常；而发现建议的「未注册返回 0」反而会 silently 吞掉作者的类型拼写错误，与 GameObject.cs:37「注册期错误当场响亮」及 Query.With/Chunk.Span/Native.Read 全族口径相悖。故判 rejected。

未执行：按要求未运行任何构建/测试（既有测试全绿为任务给定前提，我未自行复跑）。
4. [中] `demo/svr-test/Assets/Scripts/GameFlow.cs:79-80,115-120` — 只回滚了「请求即被拒」的换场失败，没有处理「请求被受理后装载中失败」：此时 sceneLoaded 永不推送，流程态恒停在 Loading、Time.Scale=0、入口屏已隐、Loading 态又不消费任何输入 = 软锁
   - 证据：引擎异步机的 Parse 失败契约是「世界逐位不动 + 红字 + 终态 + kind3 失败推送（newHandle=0）」，且不推 sceneLoaded（Engine/ECS/SceneSwitcher.cpp:89-101、420-428；AsyncSceneLoader::FinishActivation 置 done_.isDone=1，SceneSwitcher.cpp:161-172）。C# 侧 LoadingScreenDriver 见 isDone 即自清并 UI.Hide 文档（demo/svr-test/Assets/Scripts/LoadingScreen.cs:78-82），于是加载屏自己消失了，而 GameFlow 只认 sceneLoaded：OnSceneLoaded（GameFlow.cs:125-140）不到 → St 保持 State.Loading（106 行置位）、Time.Scale 保持 0（107 行）、MainDoc 保持隐藏（108 行）；Update 的 State.Loading 分支是空 break（79-80 行），BGM 仍在播（112 行）——与 113-114 行注释自己判定的软锁形态完全一致，只是漏了装载中失败这一半。触发条件：.scene 能被寻址且有 name（Engine/Entry/GameEntry.cpp:289-313 只校验 SceneDocName）但结构损坏/被外部改写，请求即可被受理而后续 Parse 失败。docs/Manual/06-scenes.md:57-58 也明确「异步换场 completed 后恢复并清屏」才是正解。
   - 复核意见：rejected：该发现的**触发条件在 SDK 路径上不成立**，因此描述的软锁不可达。

**1) 受理门与 Parse 失败门是同一个函数、同一份文本（决定性证据）**
- 受理侧：`SceneManager.LoadSceneAsync` → `Native.SceneLoadAsyncRequest`（Engine/Scripting/SotHost.cpp:599-622）→ 宿主 `resolveScene` 钩子即 `HookResolveScene`（Engine/Entry/GameEntry.cpp:289-314）。该钩子在 306 行 `if (!ecs::SceneArchive::SceneDocName(json, out.name))` 处把关，只有 ParseSceneDoc 全链通过才置 `out.jsonText = std::move(json)` 并返回 true；否则返回 0 → C# 侧 `op.isValid==false`（Lemon.SDK/SceneManager.cs:171-179）。
- Parse 侧：`AsyncSceneLoader::Tick` 的 Parse 段（Engine/ECS/SceneSwitcher.cpp:89-104）调 `StagedSceneBuild::Parse(req_.jsonText)`，而 `StagedSceneBuild::Parse`（Engine/Serialization/SceneArchive.cpp:625-627）与 `SceneDocName`（同文件 570-579）调的是**同一个纯函数** `ParseSceneDoc`（同文件 470-506：JSON 合法 + schemaVersion 范围 + entities 数组；无全局态、无副作用，`Migrate` 只写局部副本）。
- 因此「能被寻址且有 name 但结构损坏 → 请求被受理而后续 Parse 失败」不可能发生：结构损坏的档在受理门（GameEntry.cpp:306）就返回 false，op 无效，走的是 GameFlow.cs:115-120 已覆盖的回滚。文本是受理时一次性读入并随 request 在内存中传递，不存在 TOCTOU。

**2) 引擎侧唯一在途失败分支只能绕过 resolve 钩子才够得着**
引擎单测 `TestSceneAsyncMachineContract` ④（tests/engine/SceneTests.cpp:753-767）要触发 Parse 失败契约（世界逐位不动 + kind3 newHandle=0，即发现引用的 SceneSwitcher.cpp:89-104/161-172/420-428），必须**手搓** `.jsonText = "{ not json"` 并直调 `fx.w.Switcher().RequestAsync(...)`——即绕过 `SceneManager.LoadSceneAsync` 与宿主寻址。这条分支对 SDK 调用方是死代码。

**3) async 装载段其余路径无失败出口**
`RunSwitch` 在 `staged` 非空时 `built = true` 恒成立（SceneSwitcher.cpp:360-365，注释「集成无失败路径」），故 369-377 的 `!built` 分支异步不可达；Gate 段只在 `allowSceneActivation==false` 时停留，而 svr-test 的 `LoadingScreen.Begin` 置 true（demo/svr-test/Assets/Scripts/LoadingScreen.cs:41）。EnterRun 的 `if (St == State.Loading) return;`（GameFlow.cs:104）也挡住重入/单槽取代。

**4) 发现描述的「未处理」确有其形，但对应的失败态不存在，且该形态是模板同款既定做法**
GameFlow.cs:79-80（Loading 空 break）、106-108（St=Loading/Time.Scale=0/隐入口屏）、112（BGM）、OnSceneLoaded 唯一恢复路径（125-140）、LoadingScreenDriver 见 isDone 自清（LoadingScreen.cs:78-82）都对；但既有的 115-120 回滚正是同一批 Review 的 F1 结论——docs/Plans/M7c/2026-10-09-b9-svr-test-multiscene.md:70 记载「F1（P1 健壮性，当日修）EnterRun 失败软锁：`LoadingScreen.Begin` 返回 op 无效（场景改名/删档）……修 = op 无效即回菜单态 + StopBgm 自愈」，即团队已把可复现的失败面（解析/寻址失败 = op 无效）收敛并修掉。模板侧 Templates/vs-survivor/Assets/Scripts/LoadingScreen.cs:92-96 与 svr-test 逐行同构，说明这是跨 demo/模板的统一形态而非 svr-test 漏抄。docs/Manual/06-scenes.md:57-58 的「completed 后恢复并清屏」是对直通成功路径的指引（成功时 sceneLoaded 已等价完成该职），并未主张存在可复现的装载中失败。

**未执行项**：按要求为只读复核，未运行任何构建/测试/实机（含 GPU）；结论全部来自上述静态阅读。唯一残留的理论敞口（非本发现所述）：若未来 Assets 段引入真实失败、或 Gate 被外部置 false 不放，GameFlow 确实缺少回滚——但这属于前瞻性健壮性建议，不构成当前缺陷。
5. [低] `Templates/vs-survivor/Assets/Scripts/GameFlow.cs:169` — ReturnToMenu 不落盘待刷新的音量，而代码注释声称“关屏（CloseSettings/ReturnToMenu）统一落盘”——从暂停屏开着设置拖动音量后直接点“回菜单”，音量改动只进了引擎、没进存档。
   - 证据：`GameFlow.cs:314-315` 注释：“#31 去抖记账：音量拖动中置位，关屏（CloseSettings/ReturnToMenu）统一落盘”。实际 `FlushVolIfDirty()` 全文件只有一处调用——`GameFlow.cs:256` 的 `CloseSettings()`；`GameFlow.cs:169-183` `ReturnToMenu()` 通篇没有它。可达路径：`GameFlow.cs:214` 暂停屏 settings → `OpenSettings(State.Paused)`，`GameFlow.cs:249` `UI.Show(SettingsDoc)` **未带 modal**（暂停屏仍可点）→ 拖滑条 `GameFlow.cs:307` `volDirty = true`（只 ApplyVolumes + 回显，不落盘）→ 点暂停屏 tomenu（`GameFlow.cs:215`）→ `ReturnToMenu()` → 换场，`volDirty` 再无人消费。下次进 Play `LoadSettings()`（`GameFlow.cs:262-273`）从 `Save` 读回旧值，用户白调。
   - 复核意见：rejected：描述的『音量丢失』路径不可达；代码/注释字面不符属实但无行为后果，唯一真实残留是注释过宽。

【已核实为真的部分】
1) Templates/vs-survivor/Assets/Scripts/GameFlow.cs:169-183 ReturnToMenu() 通篇无 FlushVolIfDirty()（sed 该段 grep -c Flush = 0）。
2) FlushVolIfDirty 在该文件唯一调用点 = :256 CloseSettings()（另 Editor/Templates/VsTemplateGen.cpp:1069 为生成器内嵌同串）。
3) GameFlow.cs:314 注释确写『关屏（CloseSettings/ReturnToMenu）统一落盘』，点名了未实现的 ReturnToMenu；对照 demo/svr-test/Assets/Scripts/GameFlow.cs:308 只写『关屏统一落盘』（未点名 ReturnToMenu）——模板侧是过宽的那一份。
4) :307 OnVolumeChange 只 ApplyVolumes + RefreshSettingsUi 后置 volDirty，不落盘；:262-273 LoadSettings 从 Save 读 vol.*（仅 :70 Start 调用一次）。

【发现声称的可达路径不成立】
5) 关键一环『UI.Show(SettingsDoc) 未带 modal ⇒ 暂停屏仍可点 ⇒ 点暂停屏 tomenu』与代码相反。OpenSettings(:246-252) 的 Show 走 Engine/Ui/UiSubsystem.cpp:975-983 的 Show op，其中 d->doc->PullToFront()（另 :885）把设置文档提到最顶；Templates/vs-survivor/Assets/UI/theme.rcss:61-70 的 .scrim = position:absolute / left:0 / top:0 / width:100% / height:100% 全屏暗罩，settings.rml 全体内容都在 #settings-modal.scrim 内。
6) RmlUi 只把指针事件给最顶层那一个元素：Context::GetElementAtPoint 从 stacking_context 末尾向前遍历、命中即 return，UpdateHoverChain/ProcessMouseButtonDown 只派发给这唯一 hover（build/mac/_deps/rmlui-src/Source/Core/Context.cpp）。RenderOrder 枚举 Positioned(9) > Block(1)（Source/Core/Element.cpp:2325-2340），四个流程屏根元均为 absolute 全屏且全仓 theme.rcss 无 z-index，std::stable_sort 保持子序 ⇒ 后 PullToFront 的设置文档恒在暂停文档之上，其全屏 scrim 吞掉所有点击，btn-tomenu 既不可 hover 也不可点击。
7) modal=false 不改变该结论：Engine/Scripting/dotnet/Lemon.SDK/GameUI.cs:116-117 明确 modal 仅『事件携带 + 引擎键盘让出面扩大』，消费点 Engine/Entry/GameEntry.cpp:1442 uiHoldsInput 只管键盘让出，并非跨文档指针闸门。
8) 层序设计本就是这么定的：docs/Plans/M6b/2026-09-30-b3d2-four-screens-flow.md:58『运行时显隐全归 GameFlow（D1 最近 Show 序提层）』。
9) 机器证过的交互链同样只从设置屏『返回』出：Editor/App/EditorAppSmokeTpl.cpp:605-651 —— pause→settings→toggle→requestClick(kSettingsDoc,"btn-back")→flowStage 8 显式等待 !IsDocumentShown(kSettingsDoc) 之后才碰暂停屏→resume→再 Esc→pause→tomenu；从未在设置屏开着时点暂停屏。
10) 设置态其余出口也不丢音量：Update() switch(:78-94) 无 State.Settings 分支，Esc/R 在设置打开时无动作（计划文档 :59『Esc 仅 Run↔Paused 响应』）；热重载 OnDocReloaded(:236-238) 走 SaveSettings()→PersistSettings()，四个 vol.* 全量写盘。

【结论】不存在『从暂停屏开着设置直接点回菜单』这条可达路径，音量不会经 ReturnToMenu 丢失；ReturnToMenu 缺 FlushVolIfDirty 只是不可达的冗余。建议按发现自带的备选修法处理：删掉 GameFlow.cs:314 注释里 ReturnToMenu 字样（与 demo 侧措辞对齐），不必改行为。本次为只读复核，未运行构建/测试（HEAD 测试全绿系引用任务给定结论，未实测）。
6. [低] `tests/engine/PostFxTests.cpp:129` — Expect(kAtlasSlotCeiling == kFxBloomCTexSlot, …) 是按定义恒真的重言式，却标注为「hard guard」——改坏任一侧常量它都不会红。
   - 证据：Engine/Renderer/Atlas.h:28 `inline constexpr uint32_t kFxBloomCTexSlot = 245;`，:33 `inline constexpr uint32_t kAtlasSlotCeiling = kFxBloomCTexSlot;` —— 两者是同一常量表达式，:129 的比较编译期即为真。它想守的真实不变量是「资产页槽域 2..ceiling 与顶部保留段 245..251 不重叠」，这一点完全没断言。
   - 复核意见：rejected：该发现的三个事实主张均与代码不符（静态阅读，未运行构建/测试——任务禁止）：

1) 「改坏任一侧常量它都不会红」不成立。Engine/Renderer/Atlas.h:33 把上限**定义自** FX 槽：`inline constexpr uint32_t kAtlasSlotCeiling = kFxBloomCTexSlot;`（其值 245 来自 Atlas.h:28）。因此：改 `kFxBloomCTexSlot` 的值 → tests/engine/PostFxTests.cpp:127 的 `kFxBloomCTexSlot == 245` 先红；改 `kAtlasSlotCeiling` 的定义（改成字面量或改指向别的符号，例如新增 kFxBloomDTexSlot=244 后把上限改成它）→ :129 的 `kAtlasSlotCeiling == kFxBloomCTexSlot` 红。:129 实质是一根「两个符号必须保持绑定」的绊线，任何改变绑定关系的编辑都会触发它，并非永不红。

2) 「真实不变量（资产页 2..ceiling 与保留段 245..251 不重叠）完全没断言」不成立。同一 TestFxSlotLayout 的 :124-128 已用字面量钉住全部七个保留槽（`kSceneRtTexSlot == 250 && kLightRtTexSlot == 251 && kGlowTexSlot == 249`；`kFxSceneTexSlot == 248 && kFxBloomATexSlot == 247 && kFxBloomBTexSlot == 246 && kFxBloomCTexSlot == 245`），:129 再把 ceiling 绑到 245，「资产页域上界=245、保留段=245..251」整体被间接钉死；协调迁移（如 docs/DevLog/2026-10-11-m8-b4-postfx-two-shell.md:13 记载的 ceiling 249→245）本就要求同步改这些字面量。真正没被单测覆盖的是资产页域**下界**（firstSlot=2/3，见 Engine/Assets/TextureStore.h:27/:67、AtlasStore.h:31/:55）与两处运行时钳制的边界语义——那是另一个面，不是 :129 的职责。

3) 属既定设计而非疏漏。Atlas.h:30-32 注释明写该上限常量是「TextureStore/AtlasStore 逐页分配到此为止，防撞保留段触发 RegisterAtlas 的 slot-reused 断言；#L20 记账口径的**硬执行面**」——消息里的 "(hard guard)" 指 ceiling 这个常量在运行时的角色（Engine/Assets/TextureStore.cpp:67 `firstSlot_ + pages_.size() >= renderer::kAtlasSlotCeiling`；Engine/Assets/AtlasStore.cpp:15 `firstSlot + build.pages.size() > renderer::kAtlasSlotCeiling`），并非自称 :129 这条断言本身多强硬；测试函数头注（:114）也写明这是「bindless 槽位对账……自洽（#L20 记账锚）」。该测试确已接入 HEAD 单测（tests/CMakeLists.txt:16 收 engine/PostFxTests.cpp，tests/engine/TestMain.cpp:21 调 RunPostFxTests()），按「已被现有测试覆盖且通过」口径倾向 rejected。

残留仅是可读性 nit：:129 在当前头文件下恒真，易被误读成「钉了 245 这个值」（真正钉值的是 :124-128），可考虑改措辞。而建议的修法（:129 改字面量 245u 等 + `static_assert(kAtlasSlotCeiling < kFxSceneTexSlot)`）只会与 :124-128 重复，且该 static_assert 在现有定义下同样恒真（245<248），不增加任何覆盖，反而丢掉现有的「绑定」绊线。

顺带（与本题无关，可另立单）：TextureStore.cpp:67 用 `>=` 而 AtlasStore.cpp:15 用 `>`，两者对「末页可否占 ceiling 槽」口径不一致（前者末页最大 244，后者可到 245），这才是「不重叠」不变体上真实存在的边界缺口。
7. [低] `tests/engine/AudioTests.cpp:289` — 纯逻辑单测里嵌墙钟性能门禁（`ms < 0.5`），机器负载尖刺即假红，且不在 09 §9 的 flake 治理（retry_step / 重跑至全绿）覆盖范围内。
   - 证据：tests/engine/AudioTests.cpp:282-289 用 `std::chrono::steady_clock` 包住 100 次 `eng.Play` + `eng.Tick(1.0f/60.0f)`，随后 `Expect(ms < 0.5, "100 SFX sim-side <= 0.5ms (08 M6c)")`。该断言跑在 ctest 的 engine-tests 中（tests/CMakeLists.txt:36-37，仅设 TIMEOUT 300，无重试语义），而 docs/EngineDesign/09-Testing.md §9 的 flake 治理只作用于 tools/editor-regression.sh 的回归步。
   - 复核意见：rejected：代码事实与描述一致，但属既定设计且失效模式不成立，判 rejected。

① 字面描述均核实为真（这些只说明「是什么」，不构成缺陷）：tests/engine/AudioTests.cpp:282-289 确以 steady_clock 包住 100 次 eng.Play + eng.Tick(1.0f/60.0f) 后 Expect(ms < 0.5, "100 SFX sim-side <= 0.5ms (08 M6c)")（:289）；tests/CMakeLists.txt:36-37 engine-tests 仅设 TIMEOUT 300 无重试；tools/editor-regression.sh:111-113 的 ctest 步是普通 step，而 retry_step（定义于 :91）只用于 :128 smoke-drag / :133 smoke-ui / :152/:159 anim-chain——故「不在 09 §9 retry_step 覆盖内」字面属实（09-Testing.md:575-583 的 flake 治理确只作用于 editor-regression.sh 的回归步）。

② 但该断言是显式设计而非无人处置的隐患：docs/Plans/M6c/M6c.md:34 出口判据映射表明 0.5ms 断言 = 08 §2 M6c 判据「100 并发 SFX 模拟侧 ≤ 0.5ms」的机器化落点（原文「0.5ms 断言 = staging + 空间化实测」）；docs/Plans/M6c/M6c.md:48 风险段原句：「**0.5ms 断言的 CI 抖动**：断言只测 staging + 空间化（微秒级），不含设备路径；CI 超限先看 runner 负载复跑（drag/ui 负载抖动复跑绿 = 既有先例）」——发现所称的「机器负载尖刺假红」正是计划已预估并给出处置口径（负载复跑）的登记项，属已知可接受设计。

③ 声称的失效模式在量级上不成立：登记实测 0.0092ms（docs/DevLog/2026-09-30-m6c-b0-audio-engine-core.md:16，余量 54 倍）与 0.021ms（docs/DevLog/2026-10-01-m6c-master-limiter-and-clip-voice-cap.md:20，「计时断言 0.5ms 不变，0.021ms」）——触红需 25–50× 减速；本仓记录到的墙钟最大失真为 sanitizer 插桩 2–4×（tests/engine/SceneTests.cpp:916-918 注释），仍差一个数量级过线；全库 grep「0.5ms」未见任何该断言假红实抓记录（只有设计/实测登记）。

④ 建议修复的一半已存在：LEMON_LOG 诊断输出在 AudioTests.cpp:288 已打印 ms，数值亦已登记 DevLog/计划；「硬门禁移到 bench 档」无落点——Samples/ 下无音频 bench 目标（仅 bench-sprites/particles/sim/script/mow），且该判据本身就是纯模拟侧（staging+空间化，不含设备路径，M6c.md:34/48），恰是单测唯一覆盖路径。

⑤ 残留的合理点仅一处：retry_step 自动化不覆盖 ctest，故 M6c.md:48 的处置是人工口径而非机器化——这是文档位置/自动化覆盖面的观察，不构成缺陷。

复核方式：只读查阅上述文件行号；未运行任何构建或测试（任务禁止），故无运行时证据，判定依据全部为静态代码与仓内文档登记。

## 六、评审覆盖

| 单元 | 文件数 | 确认发现 | 未确认 |
| --- | --- | --- | --- |
| 渲染核心与平台层 | 17 | 6 | 0 |
| 渲染管线与光照 | 29 | 5 | 0 |
| 资产管线 | 31 | 5 | 0 |
| ECS 运行时 | 31 | 4 | 0 |
| 脚本桥（C++ 侧） | 18 | 3 | 2 |
| 系统调度与入口 | 5 | 5 | 0 |
| 音频 | 10 | 6 | 0 |
| UI 与 2D 物理 | 9 | 3 | 0 |
| 编辑器主体 | 18 | 4 | 0 |
| 编辑器冒烟与基准 | 8 | 2 | 0 |
| 属性面板 | 4 | 7 | 0 |
| 编辑器其余面板 | 6 | 5 | 0 |
| 编辑器工具链 | 25 | 7 | 0 |
| SDK 互操作核心 | 13 | 4 | 0 |
| SDK 功能面 | 17 | 7 | 1 |
| C# 宿主入口 | 4 | 5 | 0 |
| 演示游戏 | 19 | 5 | 1 |
| 模板与样例 | 8 | 7 | 1 |
| 引擎单测（核心域） | 8 | 7 | 1 |
| 引擎单测（玩法域） | 5 | 5 | 1 |
| 构建与发布工具链 | 9 | 6 | 0 |

## 七、未覆盖范围

- 第三方代码（用户要求不评审）：Engine/Audio/thirdparty/、Engine/Scripting/host/、Engine/Ui/Fonts/、cmake/CPM.cmake、CPM 依赖（SDL3 / Vulkan / EnTT / VMA / nlohmann-json / RmlUi / FreeType / Dear ImGui / stb）
- spike/ 遗留验收壳、build/ 构建产物、.github/ CI 配置、docs/ 文档正文（仅作设计意图参照读）
- 运行时行为（真实 GPU / 窗口 / 输入 / 音频设备）未实机验证——本次为静态走读；完整 GUI 回归（tools/editor-regression.sh full，28 步）未在流水线内运行，HEAD 基线记录见 Lemon/AGENTS.md
- 近期提交线索（非范围）：fix(m8-review): 评审修复二批——反查直映射/防线族/单源收敛/金档入库；fix(m8-review): 架构评审修复——帧事件载荷/边沿区间补发/守卫族/防线；docs: 补入未跟踪的走查清单与全景梳理 + 样例 README.meta；feat(m8.5-b6): 段收官——TD 作者路径样例 + 走查清单 + 08 勾销；feat(m8.5-b5): 手填 GUID 收口 + 热重载自动保值；feat(m8.5-b4): AssetRef 类型 + SDK GUID 重载 + prefab 槽控件；feat(m8.5-b3): Inspector 脚本字段表 + 字段轨 Undo + Play 调参；feat(m8.5-b2): 脚本字段影子值袋 + scripts[].fields 序列化；feat(m8.5-b1): 脚本字段元数据通道底座——UCO 四导出 + attach_ex 分段；docs(m8.5-b0): 字段元数据协议 ADR 定形与文档落账

---
