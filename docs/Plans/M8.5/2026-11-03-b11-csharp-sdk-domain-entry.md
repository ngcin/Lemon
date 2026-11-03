# 批⑪ —— C# SDK 与宿主入口（评审中 #22·23·24·31 / 低 #75–86）

Status: done ✅（2026-11-03 收口——门禁见 §4 全绿，金回放三档零重录；
[DevLog](../../DevLog/2026-11-03-m85-b11-csharp-sdk-domain-entry.md)）

> 输入：[全面评审报告](../../Reports/2026-11-03-m85-code-review.md) §三 SDK 互操作核心 /
> C# 宿主入口 / SDK 功能面 4 条中危 + 12 条低危，[总排期](2026-11-03-m85-review-remediation-schedule.md) 批⑪。
> 主题：**公共 API 变更批**——StateBag enum 剔除 + `Set<TEnum>` 重载、换域清场
> F37 单点补齐（SceneManager 静态事件面 / Batch 禁用态 / Events.PlayResetHook）、
> GameUI null 归一 + 去重键防碰撞、SDK 入口护栏九条（越界/截断/无效 op/clipId 0/
> hex 口径收口）、Entry 导出纪律两条（UCO try/catch / 删死导出）。
> 文档同批同步：04 §6 / ADR-020 追记 / Manual 05。

## 1. 文件级分解

| # | 条目 | 文件 | 动作 |
|---|---|---|---|
| T1 | 中#22 | `Lemon.SDK/StateBag.cs` | IsMigratable 剔除 `t.IsEnum`；新增 `Set<TEnum>(string, TEnum) where TEnum : struct, Enum`（内部 `Convert.ToInt64` 转 long 入包，读侧 TryGet int/long——GameFlow 既有模式）；头注白名单同步。**已实验证实**（/tmp 独立工程 dotnet build）：枚举实参精确路由 `Set<TEnum>`、基元走 `Set<T>`、泛型间接（`M<T>` 转发）走 `Set<T>` 且被白名单拒——三态零二义 |
| T2 | 中#24 | `Lemon.SDK/SceneManager.cs` | 增 `internal static void Reset()`：三事件（sceneLoaded/sceneUnloaded/activeSceneChanged = null）+ s_completed/s_awaitOnce/s_allowMirror/s_names/s_inFlight 全清（与 Events.Reset 同点位） |
| T3 | 中#23 | `Lemon.Entry/Batch.cs` | 增 `internal static void Reset()`（s_states = 空表；Tick 首帧按 SystemCount 重建 = Disabled/ConsecutiveBadFrames 归零）；头注 lemon_batch_tick 引用改 lemon_scripts_tick 实况（#86 联动） |
| T4 | F37 | `Lemon.Entry/DomainManager.cs` | ResetManagedStatics 清单增 `Lemon.SceneManager.Reset()` + `Batch.Reset()`；头注清单同步（再犯「漏改其一」的防线本体） |
| T5 | 中#31 | `Lemon.SDK/GameUI.cs` | 写口七处 string 参数 null 归一（`?? ""` 落 RawOp）；SetItems items==null → 红字一次（全局单发 bool）+ return；EstimateBytes `?.Length ?? 0` 二道防线；PutRowBlock 行内 Key/字段名/值同款归一 |
| T6 | 低#81 | `Lemon.SDK/GameUI.cs` | 去重缓存键改长度前缀（`tag + len ":" + s + "|"` 逐段编码，DedupKey helper）——(doc,key) 含 "|" 不再可碰撞 |
| T7 | 低#75 | `Lemon.SDK/Events.cs` | Subscribe 越界红字拒（与 DispatchPackets 同口径）+ ReceivedCount 越界返 0 + Unsubscribe 越界静默 no-op（同族公开 API 补闸） |
| T8 | 低#84 | `Lemon.SDK/Events.cs` | Reset() 补 `PlayResetHook = null`（跨域残留面 = 钉旧 ALC + 每次进/出 Play 连打旧域钩子；PlayReset 保留跨局口径不动） |
| T9 | 低#76 | `Lemon.SDK/Behaviours.cs` | AttachEx 判重线性扫描 → `slot.ByEntity.ContainsKey(e.Id)`（O(1)，同函数 :234 已建索引） |
| T10 | 低#77+#83 | `Lemon.SDK/AssetRef.cs` | `GuidLow32.StripHexPrefix` 收敛一处（FromHex/TryOfHex 共用）；新增 `TryOfHex64`（全量宽严格口径：<8 位拒、剥 0x、>16 位 ulong 溢出自然拒）供 GuidOf/ResolveClip/Audio 收口（批⑤ 单源目标兑现） |
| T11 | 低#83 | `Lemon.SDK/Anim.cs` + `Audio.cs` | GuidOf/ResolveClip 回退/Audio.Play/PlayAt/PlayBgm 六处裸 ulong.TryParse → TryOfHex64；Anim.cs:32-33「四者一致」注释成真 |
| T12 | 低#80 | `Lemon.SDK/Anim.cs` | uint 版 Play/Queue/CrossFade 入口 clipId==0 红字闸（去重表；与字符串重载 0 闸对齐——clipId 0 = Animator 关闭语义，误写 = 动画静默定格） |
| T13 | 低#78 | `Lemon.SDK/SceneManager.cs` | AsyncSceneLoadAwaiter.IsCompleted 加 `opId == 0 ||`（排期拍板 = IsCompleted 口径，Unity「无效 op 立即可等」；勿双改——SubscribeCompletedOnce 保持 opId==0 丢弃）；头注 default op 三行补 await 语义 |
| T14 | 低#82 | `Lemon.SDK/SceneManager.cs` | 同步 LoadScene 受理（返回 1）后补 `RetireInFlight()`（与 LoadSceneAsync 同位）；增诊断属性 `PendingAsyncCount`（completed/awaitOnce/allowMirror 三表计数和——钉板断言面） |
| T15 | 低#79 | `Lemon.SDK/SceneOps.cs` | HasPendingAttach 入口 `(uint)typeId > 255u → false`（与 AttachScript/DetachScript #51 口径对齐——截断误判「已在加」→ 静默漏挂） |
| T16 | 低#85 | `Lemon.Entry/Exports.cs` + `Batch.cs` | lemon_batch_query：CopyQuery 加 `(uint)systemIndex >= SystemCount → -1` 界检 + UCO try/catch（M4.6 纪律）；lemon_blit_copy：compId 界检 + try/catch（越界 = coreclr abort 面） |
| T17 | 低#86 | `Lemon.Entry/Exports.cs` | 删 lemon_batch_tick 死导出（零调用点 + 非池化 PostBatch 分配面）；`Engine/Scripting/ScriptHost.h` 对应注释同步 |
| T18 | 防回归 | `TestScript/TestScript.cs` | ① SdkGuardProbe（#75 事件界/#77·83 hex 口径/#80 clipId 0 闸多帧/#22 StateBag enum 三态/#78 await 无效 op 直跑）② AsyncRetireProbe（#82 在途 async + completed 订阅 + 镜像 → 同步 LoadScene → PendingAsyncCount==0）③ FlakyBatchSystem 表尾注册（#23 驱动：Throw 旗标 + Beats 计数 + 每 10 拍 Custom 2300） |
| T19 | 防回归 | `tests/script/main.cpp` | ① TestSdkGuards（探针 2205/2210 事件载荷 == 0 fails + UI null 写 Apply 后 ops 正常出（UiCap 钩子对拍）+ 去重键碰撞对（同载荷不同 (doc,key) 双 op））② TestSceneEventSingleFire（#24：换场 → Configure 订阅恰 1 发；dm_reload → 再换场仍恰 1 发——修前 2 发）③ TestBatchDisableReset（#23：Throw → 60 帧禁用 Beats 冻结 → reload 复活计数重涨）④ TestAsyncRetire（#82）⑤ AttachEx 重复挂载钉板（#76：二次挂载 behAttached 不增）；behaviours list 31→33 钉板随改 |

## 2. 拍板与边界

- **#22 路由实测**：.NET 10（本机 dotnet SDK）上 `Set<TEnum>` 对枚举实参胜出
  （比 `Set<T>(string, in T)` 更优）、非枚举值类型恒走 `Set<T>`、泛型转发
  `M<T>: struct` 内部 `bag.Set(k, v)` 走 `Set<T>` 并被白名单拒——三条路径
  无 CS0121。白名单剔除因此仍可达（泛型间接面），SetRaw 批⑤ 路径不受影响
  （值已转 long）。
- **#78 选 IsCompleted 口径**（排期拍板项）：`opId == 0 ||` 加在 awaiter——
  await 短路同步直跑，isDone/progress/completed 公开语义维持「恒 false/恒 0/
  不触发」文档不动；SubscribeCompletedOnce 不改（报告「二选一勿双改」）。
- **#23/#24 归 Reset 不归 PlayReset**：Play 复位不清 = 「保留现场」既有口径
  （批⑨ PlayResetHook 同族）；跨域清场 = 换装/装载/卸载三径共用单点。
  PlayResetHook 在 Reset 清、PlayReset 不清（用户静态构造器订阅随域退役，
  同域跨局存活——正是 Events.Reset vs PlayReset 的原始分界）。
- **#82 诊断面**：PendingAsyncCount 为 public 诊断属性（Events.ReceivedCount
  先例）——注册表残留无可外部观测路径，钉板断言需要读数面；ADR-020 追记登记。
- **#83 收口选「改三处走严格口径」**（排期既定倾向）而非改注释：短 hex
  （<8 位）对真实 16 位资产 GUID 无意义，宽松口径只会把「写错」从红字 no-op
  变成静默查不到；TryOfHex64 与 TryOfHex 同判定（剥 0x/短于 8 拒），
  GuidLow32 单源目标（批⑤）完整兑现。**行为变更面**：Audio/GuidOf/
  ResolveClip 对 <8 位 hex 从「按值解析」变「拒」——全仓 grep 无 <8 位
  合法 hex 调用点（资产 GUID 恒 16 位）。
- **金回放口径**：bench-script 用独立 BenchScript.dll，但引用 Lemon.SDK——
  SDK 改动只影响 null/越界/无效输入/短 hex 路径（金档全程不触），三档实跑
  验证零重录（保险面，排期未列但 SDK 是 scripting 内核，跑比不跑便宜）。

## 3. 防回归检查

| 检查 | 覆盖 |
|---|---|
| TestSdkGuards #22 段 | bag.Set("e", enum) → TryGet\<long\> 命中且值对（Set<TEnum> 路由 + 转 long）；泛型间接 Set<T> → Count 不增（白名单拒）；Set<int> 正常 |
| TestSdkGuards #75 段 | Subscribe((GameEvent)777) → Push 777 → 派发后 handler 未被调（越界拒）；ReceivedCount((GameEvent)999) == 0 不抛；正常订阅照常 |
| TestSdkGuards #77/#83 段 | FromHex("0x…") 现可用（前缀一致）；GuidOf("1A2B")==0（短 hex 拒）；GuidOf 16 位正常；Audio.Play("1A2B")==0 |
| TestSdkGuards #80 段 | 多帧：Animator2D 落地 → Play(g,5) → ClipId==5 → Play(g,0) → ClipId 仍 5（uint 闸 no-op） |
| TestSdkGuards #78 段 | `await default(AsyncSceneLoad)` → 续跑同步执行（ran==true） |
| TestSdkGuards UI 段 | SetText(null)/Show(null)/SetItems(null) 全不抛 + Apply 出 op（UiCap 对拍）+ 去重键碰撞对双 op |
| TestSceneEventSingleFire | Configure 静态订阅 + 换场 1 次 → sceneLoaded 恰 1 发；lemon_dm_reload 后再换场 → 仍恰 1 发（修前 2 发） |
| TestBatchDisableReset | Throw=true → 60 帧后禁用（Beats 冻结、无声部复活）→ reload → 新域系统复活（Beats 从 0 重涨） |
| TestAsyncRetire | LoadSceneAsync 受理 + completed 订阅 + 镜像 → 同步 LoadScene 受理 → PendingAsyncCount==0 |
| AttachEx 钉板 | 同实体同类型二次挂载 → behAttached 不增（O(1) 判重与线性扫描等价） |
| 既有 script-tests 全量 + behaviours list 33 | 表尾注册零扰动既有 typeId/系统序/RNG 子流 |
| uirml-chain / final acceptance / td-author-path | UI 面/热重载+StateBag 面/作者路径全链 |
| 金回放三档 | SDK 内核改动的零重录实跑证 |

## 4. 门禁

- 构建：`cmake --build --preset mac`（零告警；dotnet build 含 SDK/Entry/TestScript）
- ctest 4/4：script-tests 全量 + 新钉板；engine-tests/imgui-isolation/pkg-pe-selftest 回归
- smokes：uirml-chain（`--smoke-uirml --script`）/ final acceptance（`--final --smoke`，
  含 hot-reload+statebag 面）/ td-author-path（回归脚本同款夹具）
- 金回放三档零重录（保险面，见 §2）
- 文档：04 §6 修订 / ADR-020 追记 / Manual 05 对应节 / ScriptHost.h 注释

## 4. 门禁（2026-11-03 实跑）

- 构建：`cmake --build --preset mac` ✅（零编译告警；dotnet 三工程 0 错）
- ctest：4/4 ✅——engine-tests **35,242**（引擎 C++ 零改动，基线持平）/
  script-tests **2,043**（基线 2,028 +15：#76 重复挂载 ×1/#22·75·77·78·80·83
  探针终报 ×1/UI null ops ×2/碰撞对 ×1/#23 四断言/#82·24 五断言）/ 其余全绿
- smokes：uirml-chain ✅（3× 稳定 OK）/ final acceptance ✅（含 hot-reload+
  statebag 面）/ td-author-path ✅（tower 字段值逐字命中）
- **金回放三档零重录** ✅：sim-st（PASS mismatches=0，avg 5.898ms）/ sim-mt
  （PASS mismatches=0）/ script（PASS）——SDK 改动只触 null/越界/无效输入/短
  hex 路径，金档全程不触，实跑兑现
- 文档：04 §6 / ADR-020 追记（评审批⑪ 增订）/ Manual 05 / ScriptHost.h 注释
  四面同批同步

## 5. 偏差记账

- **#22 路由实测先行**：`Set<TEnum>` 与 `Set<T>(string, in T)` 对枚举实参在
  .NET 10 上零二义（独立工程验证后落码）——枚举实参精确路由 `Set<TEnum>`、
  泛型转发面走 `Set<T>` 且被白名单拒（该路径保持可达 = 白名单剔除仍有机体）。
  首跑红一次：探针误用 `TryGet<int>` 读装箱 long（精确类型匹配不命中）——
  修探针断言 + StateBag/Manual 注释写明读侧口径。
- **TryOfHex64 首版漏短 hex 拒**：注释宣称"与 TryOfHex 同判定"但实现漏了
  `<8 位` 闸，探针 `GuidOf("1A2B")` 断言抓红后补齐——评审建议落地时"注释与
  实现一致"恰好在自家实现里复现了一次，钉板的价值自证。
- **#23 测试入口的宿主态学习**：首版钉板走裸 `lemon_dm_reload` UCO——C# 侧
  ReloadScript 成功但 C++ 侧 `batchPulled_`/`behaviourNames_` 不重置（该状态
  属宿主而非域），disabled 位残留 → 新域空帧。真实编辑器路径 =
  `g_sh.HotReloadAssembly`（注册表重拉 + .hr 暂存副本防同路径镜像缓存坑），
  测试改走同款入口后复活断言即绿。**#23 的引擎半边（disabled 复位）本来就在
  HotReloadAssembly 里成立**——本批补的是 C# 半边（s_states），测试钉的是全链。
- **FlakyBatchSystem 心跳用带外事件类型（GameEvent 40）**：具名域 0..12 外、
  DispatchPackets 越界钳安全——不占 Custom 计数面，TestEventBridge 的
  receivedFn/badUser 全量对拍与 animgraph 的 saw[7] 失败位零扰动（首版用
  Custom 2300 心跳即被前者抓红）。
- **uirml 首红判注入抖动家族**：批内首跑 uirml-chain FAIL（帧 60/61 点击注入
  失败/pending=0/items=-1）——签名与登记在册的"帧锚定注入链间歇失败"（回归
  脚本残留实例守卫的由来）一致。stash 二分实证改动无辜（HEAD 基线同跑 OK、
  SDK 改动+原版 TestScript OK、重加后 3× 稳定 OK、无残留进程），判环境噪声
  记备考；若复现按该家族流程隔离复跑。
- **#82 增公开诊断属性**：报告建议"注册表无残留断言"但残留无外部观测面——
  `SceneManager.PendingAsyncCount`（Events.ReceivedCount 先例）为钉板供数，
  ADR-020 追记登记。
- **#75 补 Unsubscribe 同款闸**：报告只列 Subscribe/ReceivedCount，同族公开
  API Unsubscribe 的越界索引同一缺陷面——补静默 no-op（Subscribe 拒过的类型
  本就不在表内，红字冗余）。
- **#80 闸位在组件查询前**：clipId==0 红字先于 TryGetComponent——无组件实体
  上误调也响亮（组件缺失的红字归既有路径）。
