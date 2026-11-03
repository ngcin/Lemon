# 2026-11-03 · M8.5 评审批⑪ —— C# SDK 与宿主入口 16 条收口

批文件：[2026-11-03-b11-csharp-sdk-domain-entry.md](../Plans/M8.5/2026-11-03-b11-csharp-sdk-domain-entry.md)；
输入 = [全面评审报告](../Reports/2026-11-03-m85-code-review.md) 批⑪ 条目（中 #22·23·24·31 / 低 #75–86）。
**公共 API 变更批**——Set<TEnum> 新重载 / SceneManager.Reset / Batch.Reset /
PendingAsyncCount 诊断属性 / lemon_batch_tick 删除，文档四面同批同步。

## 修复明细

| 条 | 修法 | 证据 |
|---|---|---|
| #22 中 | StateBag.IsMigratable 剔 `t.IsEnum`（装箱 enum = pin 旧域 + 新域类型不匹配的静默丢失暗坑）+ 新增 `Set<TEnum>(string, TEnum) where TEnum : struct, Enum`（内部 Convert.ToInt64 转 long，读侧 `TryGet<long>`）；SetRaw 批⑤ 路径不受影响 | 独立工程先行验证路由（枚举实参 → Set<TEnum>、泛型转发 → Set<T> 且白名单拒、基元 → Set<T>，零二义）；SdkGuardProbe 三态钉板 |
| #24 中 | SceneManager 增 `internal Reset()`：三静态事件（sceneLoaded/sceneUnloaded/activeSceneChanged）褪订 + async 注册表全清，入 ResetManagedStatics（F37 增项）——修前旧域订阅与新域 Configure 重订并存：换场事件双发且每次重载累加一份，并钉住旧 ALC | TestAsyncRetireAndSingleFire 阶段二：reload 后再换场恰 1 发（Custom 2200 计数） |
| #23 中 | Batch 增 `internal Reset()`（s_states 置空，Tick 首帧按 SystemCount 重建 = Disabled/ConsecutiveBadFrames 归零），入 ResetManagedStatics——修前"改错→禁用→修复→热重载"闭环断：C++ 重拉注册表重新构造帧，C# 永久 continue 静默哑火 | FlakyBatchSystem（表尾注册 + Custom 2250 事件开关 + 带外类型 40 心跳）：Throw → 60 连坏帧禁用 → Beats 冻结 → reload 后新域从 0 重涨 |
| #31 中 | GameUI 写口七处 string 参数 `?? ""` 归一（修前 Apply→EstimateBytes NRE = 整批 staging 丢失 + 60 帧后行为体自动禁用）；SetItems null 红字一次拒；EstimateBytes `?.Length ?? 0` 二道防线；PutRowBlock 行内同款归一 | TestSdkGuards UI 段：null 写全家 Apply 后 UiCap 对拍 6 类 op 各恰 1 条 |
| #81 低 | 去重缓存键长度前缀（DedupKey helper 逐段 `len:值|`）——修前 ("a","b\|c") 与 ("a\|b","c") 撞同键 = 合法写静默吞 | 碰撞对双 SetText op 各 1 条（修前第二条被吞） |
| #75 低 | Events.Subscribe 越界红字拒 + ReceivedCount 越界返 0 + Unsubscribe 越界 no-op（同族补齐，与 DispatchPackets 同口径） | 探针：777 订阅被拒 + 派发不达 + ReceivedCount(999)==0 不抛 |
| #76 低 | AttachEx 判重线性扫描 → `slot.ByEntity.ContainsKey`（O(1)；同函数下方已建索引，#M12 Detach 侧同源） | 同实体二次挂载 behAttached 不增 |
| #77 低 | `GuidLow32.StripHexPrefix` 收敛单点，FromHex 与 TryOfHex 共用——修前 FromHex 不认 "0x" 而 TryOfHex 认 | FromHex("0x…16 位") 现可用；"0x"/"0xZZ" 仍 None |
| #78 低 | AsyncSceneLoadAwaiter.IsCompleted 加 `opId == 0`（排期拍板口径；勿双改）——await 无效 op 立即直跑，isDone/progress/completed 公开语义不动；头注补 await 行 | 探针 async void：await default op 后 s_awaitRan 同步置位 |
| #79 低 | HasPendingAttach 入口 `(uint)typeId > 255u → false`（与 AttachScript/DetachScript #51 口径对齐——修前 (byte) 截断把「未挂」误判「已在加」= 静默漏挂） | 代码路径（typeId=256 不再误命中 typeId=0 待决项） |
| #80 低 | Anim uint 版 Play/Queue/CrossFade 入口 clipId==0 红字闸（去重表；与字符串重载 0 闸对齐）——修前 `Anim.Play(g, Anim.ClipId(坏 GUID))` 把 0 写进组件 = Animator 关闭语义静默定格 | 探针多帧舞：Play(g,0x64) 落地后 Play/Queue/CrossFade(g,0) 三连 → ClipId/NextClipId 不变 |
| #82 低 | 同步 LoadScene 受理后补 `RetireInFlight()`（与 LoadSceneAsync 同位）——修前被取消 op 的 completed 闭包/await 续跑/allow 镜像残留到 PlayReset；新增诊断属性 `PendingAsyncCount`（钉板供数） | AsyncRetireProbe：在途 op + completed 订阅 + 镜像 → 同步受理 → 残留 == 0（修前 == 2） |
| #83 低 | `GuidLow32.TryOfHex64`（全量宽严格口径：剥 0x/<8 位拒）——GuidOf/ResolveClip 回退/Audio.Play/PlayAt/PlayBgm 六处收口单源；Anim.cs「四者一致」注释成真（批⑤ 单源目标完整兑现） | GuidOf("1A2B")==0（收口前按值收）/16 位与 0x 前缀正常；Audio.Play("1A2B")==0 |
| #84 低 | Events.Reset() 补 `PlayResetHook = null`（用户域静态构造器订阅随域褪订；PlayReset 跨局存活口径不动） | F37 面语义（换域清/跨局保分界与 s_handlers 同款） |
| #85 低 | lemon_batch_query（CopyQuery 界检 -1 + UCO try/catch）/ lemon_blit_copy（compId 界检 + try/catch）——M4.6 导出纪律（越界异常逃逸 UCO = coreclr abort） | 代码路径（宿主/测试下标越界 = -1/no-op + 红字，非 abort） |
| #86 低 | 删 lemon_batch_tick 死导出（零调用点 + 非池化 PostBatch 每次分配闭包+Command）；ScriptHost.h/Batch.cs 注释同步（帧执行唯一入口 = lemon_scripts_tick 池化路径） | 全仓 grep 零引用（C++/测试/工具） |

## 门禁

构建 ✅ / ctest 4/4 ✅（engine-tests **35,242** 持平——引擎 C++ 零改动；
script-tests **2,043**，基线 2,028 **+15 钉板**）/ uirml-chain ✅（3× 稳定）/
final acceptance ✅（hot-reload+statebag 面）/ td-author-path ✅（tower 字段
逐字命中）/**金回放三档零重录** ✅（sim-st PASS mismatches=0 avg 5.898ms /
sim-mt PASS mismatches=0 / script PASS）——SDK 改动只触 null/越界/无效输入/
短 hex 路径，金档全程不触。

## 遗留与边界

- 裸 `lemon_dm_reload` 直达 C# 侧、C++ 宿主态（batchPulled_/behaviourNames_）
  不随换装重置——引擎半边的 disabled 复位在 HotReloadAssembly（真实路径）里
  本来成立；测试已改走同款入口。裸导出只服务 dm 协议测试，不构成缺陷。
- uirml 首红（帧锚定注入失败签名）经 stash 二分判既有注入抖动家族，3× 复跑
  稳定绿——批文件 §5 记备考。
- 枚举读侧 = `TryGet<long>`（装箱精确类型）——`TryGet<枚举>/TryGet<int>`
  不命中是既定语义，Manual/04/ADR-020 三面已写明。
