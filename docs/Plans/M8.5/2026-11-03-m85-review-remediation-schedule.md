# M8.5 评审修复总排期（中危 35 + 低危 62 = 97 条，批⑧–⑮）

Status: scheduled（2026-11-03 排期定稿；高危批⑦ 已收口 `261089a`）

> 输入：[2026-11-03 全面评审报告](../../Reports/2026-11-03-m85-code-review.md)（103 条确认，
> 复核 100 属实 + 3 部分属实；条目号 = 报告 §三 编号）。
> 分组原则：**同文件同批落齐（中低危不拆两趟）· 爆炸半径同类 · 每批独立过门禁 ·
> 单批 ≤2k 行**。执行序按依赖与风险排定，批内顺序按报告修复优先序。
> 每批开工时建自己的批文件（`docs/Plans/M8.5/<日期>-bN-<slug>.md`）+ DevLog 条目；
> 防回归机器检查按铁律随批落（报告各条「修复建议」已带测试建议）。

## 总览

| 批 | 主题 | 条目（报告编号） | 规模 | 关键风险/前置 |
|---|---|---|---|---|
| ⑧ | 渲染核心与管线 | 中 9·10·11·12·13 / 低 42·43·44·45·46 | 10 条 | 设备路径改动；#13 会拒右值 → ParallelFor 调用点需同步改具名局部 |
| ⑨ | 资产管线 + ECS + 2D 物理 | 中 8·14·15 / 低 47·48·49·50·51·52·53·54·55 | 12 条 | #14 越根防线要补 AssetsTests 反例用例；#49 NUL 修复后验证 git 不再判二进制 |
| ⑩ | 音频 + 系统调度与入口 | 中 7·17·18 / 低 56·57·58·59·60·61·62 | 10 条 | #18 改暂停声部淡出语义，AudioTests 补钉板；#7 事件量护栏注意金回放零重录 |
| ⑪ | C# SDK 与宿主入口 | 中 22·23·24·31 / 低 75–86 | 16 条 | **公共 API 变更批**：StateBag 剔除 enum + 增 `Set<TEnum>` 重载、`SceneManager.Reset()`/`Batch.Reset()` 进 F37 单点清单——ADR-020 与 04 §6 文档必须同批同步；script-tests 全量 + 热重载面 |
| ⑫ | 编辑器面板与主体 + 脚本桥 | 中 16·19·20·21·28·29·30·32·33 / 低 63·64·65·66·67·73·74 | 16 条 | #28 Undo 状态机重构（配对键/guid 门槛/结束沿）最易引回归；#19·20 宿主指针不变量需 smoke 复验 |
| ⑬ | 模板与演示脚本 | 中 25·26·27 / 低 87·88·89·90·91 | 8 条 | **三源同步纪律**（模板 .cs + demo 同形副本 + VsTemplateGen raw string）；排⑪ 之后（可顺手消费 `Set<TEnum>` 等新口子） |
| ⑭ | 编辑器工具链 | 中 34·35 / 低 68·69·70·71·72 | 7 条 | #34 建议直接落 posix_spawn/CreateProcessW 进程抽象（报告根治项），若超批可先转义后登记根治 |
| ⑮ | 测试与构建工具链 | 中 36·37·38·39·40·41 / 低 92–103 | 18 条 | 引擎零改动的卫生批（多为断言/注释/脚本）；**改 editor-regression.sh 本身须实跑 full 验证**（含 #41 hidpi 步计数修复 = 汇总应 29/29）；#40 帧下限 600→700 同步改报错文案与 b6 计划文档 |

执行序：**⑧ → ⑨ → ⑩ → ⑪ → ⑫ → ⑬ → ⑭ → ⑮**（⑨⑩ 可互换；⑬ 必须在⑪ 后；
⑮ 收尾跑全量回归 + 金回放）。跨批待办：bench-survivor 门禁重锚（76.5）= 用户拍板项，
与本排期正交——各批门禁沿用「A/B 三连测」口径判噪声。

## 批⑧ 渲染核心与管线（10 条）

- 中 #12 RHI 回读补 `vmaInvalidateAllocation`（两处捕获缓冲，与写路径 flush 对称）
- 中 #13 FunctionRef 限左值：构造加 `requires std::is_lvalue_reference_v<F>` + `operator()` 空指针断言；**同步改 ParallelFor 8 处字面 lambda 调用点为具名局部**（否则编译红）
- 中 #9 GameFx 贴图血条分支补 `IsValidSprite` 守卫（回落 whiteSprite，与 resolve 同口径）+ headless 空洞号断言
- 中 #10 Particles 槽匹配键去掉 spriteId（与批键粒度一致）或比较器加槽下标 tiebreak——**选前者**（与 RenderableManager 同构），`RendererTests` 补桶序断言
- 中 #11 BitmapFont 换页真释放：加 `rhi::Texture bakedTex_` 成员，同槽分支 WaitIdle+Destroy 再建；`ClearBaked()` 改真释放并同步注释
- 低 #42 LoadPipelineCache 打开检查 + tellg<=0 跳过 + 删死条件 `!ec`
- 低 #43 SavePipelineCache tmp 掺 pid（对齐 FileOps L30 口径）
- 低 #44 删 RingQueue HeadSpan/TailSpan（零调用方）
- 低 #45 GameFx 先取 si 再建批键（消「键哈希与字段不自洽」）
- 低 #46 BitmapFont.h 槽段注释改 2..244 + 保留段 245..251
- 门禁：构建 / ctest / game·light·fx·rhi smokes；防回归按 #9 #10 #11 各补断言（报告建议）

## 批⑨ 资产管线 + ECS + 2D 物理（12 条）

- 中 #14 ResolveEntryScene 复用 ResolveScene 归一（拒绝对路径/`..`），抽文件内共用小函数；AssetsTests 补 `../A.scene` 与 `/abs/A.scene` → 空串用例
- 中 #15 AnimEventRegistry 漂移检测改读 `next.prevIds`；补「注入 {a:1}→{a:2} 产生一次告警」用例（日志捕获面）
- 中 #8 SpatialHash cell 换算带钳 helper（Rebuild 剪除 / 查询返回空），顺手收口 reach 的 isfinite（R-b4 另一半）；EcsTests 补幅值越界用例
- 低 #47 .clip 事件 id >65535 解析期硬拒（与 frame 越界同款 Fail）
- 低 #48 ParseClipJson/ParseControllerJson 非有限 fps/val/def 拒收（与 F20 同口径）
- 低 #49 删 AssetTypes.cpp:72 的 NUL 字节；回归判据 = git diff 不再 Bin + grep 可匹配
- 低 #50 Scene::Each 注释改「EnTT packed 逆序 + 随创建/回收历史变化，勿依赖首匹配」
- 低 #51 Scene::Destroy push_back 纳入 DestroyQueueTag 条件（队列态幂等）
- 低 #52 ComponentRegistry 二选一：补 name→id 索引或改注释（倾向后者，34 项线性可接受）
- 低 #53 RtUiChannel::At 越界钳（kMaxSlots 常量化，与 SceneRecordAt 同口径）
- 低 #54 SpatialHash FastReject 注释反转回正（true=拒绝）
- 低 #55 Raycast 退化分支补 distance=0 与确定 normal
- 门禁：构建 / ctest（AssetsTests/EcsTests 加钉板）/ guid-chain·asset-chain smokes

## 批⑩ 音频 + 系统调度与入口（10 条）

- 中 #18 FadeVoice 对 paused 且 stopAtFadeEnd 的声部直接终结（`v.done=true`）——「进暂停菜单停音乐」路径；AudioTests 补暂停期 StopBgm 槽位回收断言
- 中 #17 ComputeSpatial 入口 NaN 闸（`!(d>=0) → gain=0/pan=0`）+ PlayLocked 收口 NaN 归一
- 中 #7 XP 升级循环护栏：单 tick 结算级数封顶（由 xp 与增长量直算）或 SetXpCurveK 对 k≤1 告警钳位；补 k=1 大 xp 用例（断言 tick 内返回）
- 低 #56 RegisterClip(ClipData&) 契约注释或加 pcmSamples 对账（倾向注释，公开面小）
- 低 #57 LoadBakedClip 先验文件长度再分配（_fseeki64 口径）
- 低 #58 删 StreamFeed::underruns 死原子
- 低 #59 UnregisterClip 花括号格式
- 低 #60 PingPong 帧事件按位置区间补发（折返帧纳入）；RendererTests/动画链复验
- 低 #61 GameEntry 头注装配序列对齐实际（ScriptHost 在 UiSubsystem 前 + 本机坑引注）
- 低 #62 usage() 与文件头补 `--screenshot`
- 门禁：构建 / ctest（AudioTests 钉板）/ audio-chain·game smokes / **金回放三档零重录**（#7 #60 触碰帧事件语义）

## 批⑪ C# SDK 与宿主入口（16 条，公共 API 变更 + 文档同步）

- 中 #22 StateBag 剔除 `t.IsEnum` + 增 `Set<TEnum>(…): where TEnum : struct, Enum`（内部转 long）；**同步 04 §6 勾掉「枚举」**；script-tests 补 enum 直存 → 红字/拒绝断言
- 中 #24 Lemon.SceneManager 增 `internal Reset()`（三事件 + 五静态表）并进 DomainManager.ResetManagedStatics（F37 清单增项）；补「热重载后换场单发」断言
- 中 #23 Batch 增 `internal Reset()` 同入 ResetManagedStatics（Disabled/ConsecutiveBadFrames 归零）
- 中 #31 GameUI 写口归一 null（`?? ""` 落值 + EstimateBytes `?.Length ?? 0` 二道防线 + SetItems 判空红字）；script-tests 补 SetText(null)+Apply 不抛
- 低 #84 Events.Reset 补 `PlayResetHook = null`
- 低 #75 Subscribe/ReceivedCount 补越界钳（与 DispatchPackets 同口径红字）
- 低 #76 AttachEx 判重改 `slot.ByEntity.ContainsKey`（O(1)）
- 低 #77 FromHex/TryOfHex 前缀剥离收敛一处（StripHexPrefix）
- 低 #78 无效 op（OpId=0）的 IsCompleted 返回 true（Unity 口径，二选一勿双改）
- 低 #79 HasPendingAttach 入口 `(uint)typeId > 255 → false`
- 低 #80 Anim uint 版 Play/Queue/CrossFade 补 clipId==0 红字闸
- 低 #81 去重键改长度前缀或 ValueTuple 键
- 低 #82 同步 LoadScene 受理后补 `RetireInFlight()`；补注册表无残留断言
- 低 #83 GuidOf/ResolveClip/Audio 收口 GuidLow32.TryOfHex 或改注释（倾向收口，配合批⑤ 单源目标）
- 低 #85 lemon_batch_query/lemon_blit_copy 补 try/catch（M4.6 纪律）
- 低 #86 删 lemon_batch_tick 死导出
- 门禁：script-tests 全量（+上述新钉板）/ uirml-chain（UI 面）/ final acceptance（hot-reload+statebag）/ td-author-path；**文档：ADR-020 增订 + 04 §6 修订 + Manual 对应节**

## 批⑫ 编辑器面板与主体 + 脚本桥（16 条）

- 中 #16 ValueToJson 包 try/catch（与 ParseValueJson 对称）+ EncodeValue 拒非有限；Inspector 长串/NaN 输入用例
- 中 #19 InitScriptHostFrom 换装失败不留孤儿（按 IsUserLoaded 回填或整重置）+ 调用方检查返回值红字
- 中 #20 TryHotReloadScripts 前后维护 ctx 宿主指针；ScriptHost 失败路径清 behaviourNames_/scriptFieldTypes_
- 中 #21 Animation 四模态补 `Playing()` 首行守卫 + AssetBrowser 两菜单项 `!Playing()` 门
- 中 #28 脚本字段 Undo：配对键改 (guid,&fd) 且 guid!=0；行未绘制/循环结束清 sfUndoField_；组件轨空闲快照同款护栏
- 中 #29 PushPropertyUndo 传字面量（或 Record.name 改 std::string 根治——本批倾向根治，调用点少）
- 中 #30 12 处 `ctx.dirty = true` 统一 `if (!ctx.Playing())`（或收口 MarkSceneDirty()——倾向收口）；CancelGizmoDrag 置位删除
- 中 #32 openedOnce_ 场景代数变化时 clear（或封顶）
- 中 #33 AssetBrowser Directories/EntriesInDir 按 Rescan 世代缓存 + 网格 clipper（阈值 256 对齐 Hierarchy）
- 低 #63 ApplyStructural case 4 改走 AttachBehaviourEx 带 FieldsJsonOf（ADR-020 M5 承诺收口）或删公开入口——倾向接线
- 低 #64 AssetKindFromName==0xFF 两处显式拒（DecodeValue/ParseScriptFieldsManifest）
- 低 #65 UInt32 行改 DragScalar(U32)（与组件字段同款）
- 低 #66 AssetDragPayload kind 注释补全 6–10
- 低 #67 AnimationPanel keysFocused_ 补 `&& !ro`
- 低 #73 EditorApp::Run 收尾 host_.reset() 前摘 ctx 指针
- 低 #74 三处 OpenScene 检查返回值（新项目向导失败不打印「已打开」）
- 门禁：构建 / ctest / smoke-drag·ui·anim-chain / script-chain / Inspector 行为靠 smoke-ui + 评审走查

## 批⑬ 模板与演示脚本（8 条，排⑪ 后）

- 中 #27 两份 LoadingScreen 全写口补 `UI.Apply()`（Begin Show 后 + Update 写后 + Hide 后）；script-tests 补「驱动后 ops 抵达引擎」断言
- 中 #26 LoadTables 仅首局生效（`_tablesLoaded` 实例旗标）或 Shooter.Interval 入包；**三源同步**
- 中 #25 刃句柄可重认领：按 Meta.PrefabId 扫既有刃回填 `_blades` 再补差（或 IForEachSystem 登记表）；**三源同步**
- 低 #87 自愈循环查 Alive（warn-once + break）；三处同形（svr-test/ui-test/模板）
- 低 #88 `_reviveUsed` 入包（bool 白名单内）
- 低 #89 DayNightCycle `_seeded` 旗标 + 入包
- 低 #90 AnyStateProbe 探针自愈（clipId 非 kIdle 先重置回 entry）或 _phase/_t 入包
- 低 #91 边沿位 prevPause/prevConfirm 入包 + OnDocReloaded 空串闸
- 门禁：template-chain（全流程态）/ script-chain / final acceptance / td-author-path；**生成器 raw string 同步 + `--gen-vs-template` 重生成 diff 复核（guid 漂移除外）**

## 批⑭ 编辑器工具链（7 条）

- 中 #34 popen 命令注入：最小 = parentDir/派生路径元字符白名单或转义；根治 = posix_spawn/CreateProcessW 进程抽象（308-310 既有计划）——批内先做最小 + 登记根治
- 中 #35 Rescan 消失判定改 unordered_set + FindByGuid/FindBySpriteId 哈希索引（Rescan 重建时一次建）
- 低 #68 SyncMeta 缺 guid 的 .meta 原子补写一次
- 低 #69 watcher 根扩到项目根（与 Rescan 口径一致，排除表复用）或文档明示监控≠索引
- 低 #70 Rename 日志 guid 取局部副本（sort 前）
- 低 #71 RunGuidSmokeChain RAII 清理 tmp
- 低 #72 RebuildAll 按 spriteId 排序导入（与 OpenProject 同口径）或改注释——倾向前者（注释即成真）
- 门禁：构建 / ctest / asset-chain·guid-chain·pkg-smoke；#34 补路径含引号/`$` 的向导用例

## 批⑮ 测试与构建工具链（18 条，引擎零改动）

- 测试本体：中 #36（tag 移入 components + 对照断言）、#37（WavesSnapshot FIFO 断言）、#38（行块解码前置边界 + CapStr 越界早退）、#39（缓冲零初始化 + 先判返回值）；低 #92（checks 下限绊线，如 ≥35,000 或按批上调）、#93/94（布局断言落到真实 Extract 产物 / 相等键夹具）、#95（注释改 [80,120]/[20,60]）、#96（删 ||true 换阴性对照）、#97（删 shadowing）、#98（消息 4→5 bytes）
- 冒烟/基准：中 #40（bench 帧下限 600→700 + 文案 + b6 计划门禁清单补 director 项）；注意与 bench 门禁重锚拍板解耦
- 回归/打包/手册：中 #41（hidpi 去子 shell，改 env -u；**实跑 full 验证汇总 29/29**）；低 #99（descriptor 链超限置 err）、#100（prune 补 Host.runtimeconfig.json）、#101（分组正则互斥）、#102（锚点校验 + 修 05 死锚）、#103（lang escapeHtml——复核发现 href/src 同病，一并收口）
- 门禁：ctest（checks 数应净增且过新绊线）/ 回归 full 全量 / pkg-smoke / `node tools/build-manual.mjs` 实跑验站点

## 完工判据（全部批次）

回归 full 29/29（⑮ 修复计数后）· ctest 4/4 · script-tests 全绿并较 2,028 净增 ·
金回放三档零重录 · ADR-020/04/Manual 文档与代码零漂移 · 评审报告各条在批文件中
逐条勾销（或登记不改的理由）。
