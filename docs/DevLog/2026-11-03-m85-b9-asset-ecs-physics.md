# 2026-11-03 · M8.5 评审批⑨ —— 资产管线 + ECS + 2D 物理 12 条收口

批文件：[2026-11-03-b9-asset-ecs-physics.md](../Plans/M8.5/2026-11-03-b9-asset-ecs-physics.md)；
输入 = [全面评审报告](../Reports/2026-11-03-m85-code-review.md) 批⑨ 条目（中 #8·14·15 / 低 #47–55）。

## 修复明细

| 条 | 修法 | 证据 |
|---|---|---|
| #14 中 | ProjectFile 抽 `NormalizeInProject` 单源（绝对路径拒 + lexically_normal 后拒 `..`，返回归一相对串）；ResolveEntryScene 声明分支过闸（POSIX `operator/=` 对绝对右操作数整体替换 = 越根逃逸面）；ResolveScene 复用并消「返回未归一 p」小不一致 | TestProjectFile 增四钉：`../escape.scene`（根外文件真实存在）→ 空；绝对路径（指向根内真实文件）→ 空；`Scenes/./B.scene` → 归一受理；ResolveScene `../x.scene` 同拒 |
| #15 中 | AnimEventRegistry 漂移检测比较对象 `st.prevIds`（第 58 行已被 move 空，恒 end()）→ `next.prevIds`（carried 基线）——告警从死代码复活 | SetLogSink 捕获钉板：{a:1}→{a:2} 恰 1 次 WARN（含「漂移」）；同 id 再注入 0 增量；`AnimEventIdByName("a")==2` 维持 |
| #8 中 | SpatialHash cell 换算收敛 `CellOf` 带钳 helper（double 计算，±(1<<20) 格域外 = 坏数据）：Rebuild 剪除 / OverlapCircle·Box 域外空结果 / Raycast 逐采样跳过；顺手收口 reach 溢出（R-b4 另一半）+ Raycast `total` 同款（`t<=inf` 步进永真 = 无限循环面） | 新 TestSpatialHashMagnitudeClamp：±1e12 实体重建剪除（ItemCount==1）；巨圆/巨盒查询空结果即时返回（修复前 UB 折叠可互报命中 + 格循环 2^31 跨度）；界内查询零漂移；`3e38+3e38` reach 溢出 → 空 |
| #47 低 | ParseClipJson 事件 id `>65535` 解析期硬拒（u16 线上格式；原 PlayCaches 窄化 70000→4464 静默截断，lint 口径与运行时互矛盾） | 直达断言：error 含「16 位域」+ BuildClipCache 不登记（0xAAAA0007） |
| #48 低 | 解析期限源：fps/事件 val（clip）、def/条件阈值（controller）非有限 → Fail（F20 同口径）。**偏差**：本仓 nlohmann 在 parser 层已拒溢出浮点（`out_of_range.406`，禁异常档 = 整档 discarded——报告「strtof 不查 ERANGE 得 inf」按 lexer 源属实但 parser 兜住了），字段级 isfinite = 依赖升级漂移的第二层防线 | clip 两钉（fps/val `1e999` → !ok）+ controller 两钉（def/阈值 `1e999` → !ok，EditorTests） |
| #49 低 | AssetTypes.cpp:72 注释内 NUL 字节（0x00）→ 文字「NUL」；工作树 NUL=0、grep 文本匹配；git Bin 判据在提交后核（HEAD 旧 blob 仍含 NUL，diff 对旧 blob 恒 Bin） | `grep -c` 正常计数；提交后 `git diff HEAD~ --stat` 显文本行（收口时实跑） |
| #50 低 | Scene::Each 注释据实：EnTT packed **逆序** + 随创建/回收历史变化，需序消费方自行 sort（SceneArchive::Save 先例），勿依赖首匹配 | 纯注释（EnTT sparse_set_iterator 递增即下标递减，报告引证 3.15 源码） |
| #51 低 | Scene::Destroy 的 push_back 纳入 DestroyQueueTag 条件（已打标 = 已在队列）——队列态幂等，PendingDestroyCount 不虚高；提交侧 valid() 兜底保留 | TestSceneLifecycle 增钉：双 Destroy → PendingDestroyCount==1；Commit 后 DestroyedTotal 单增；既有 TestConcurrentDestroy 4000 并发入队照常绿 |
| #52 低 | ComponentRegistry.h 头注释改「Find = metas_ 线性 strcmp（现 34 项可接受；显著增长或入每帧路径时再补索引）」（排期拍板：不补索引） | 全仓无 name→id 索引成员（报告核实），注释不再误导复杂度假设 |
| #53 低 | RtUiChannel `kMaxSlots=8` 常量化（World.h 声明与 World.cpp Set 满槽闸共用）；`At` 越界钳 `i < count_ ? slots_[i] : slots_[0]`（SceneRecordAt 同口径） | 新 TestRtUiChannelAtClamp：At(0)/At(999) 空槽不越界读；At(Count()) 钳入合法槽 0 |
| #54 低 | FastReject 注释反转回正：true = 拒绝（三处调用点 `if (FastReject) continue`）、无 Meta 返回 false 转慢路径——原注释与实现逐字相反，维护者按注释改逻辑会把无 Meta 实体恒拒 | 纯注释（代码正确性由既有 TestSpatialHashQueryFastPath 五组差分等价断言背书） |
| #55 低 | Raycast 零方向退化分支补 `distance=0` + 确定法线 `{0,-1}`（原留 3.4e38 哨兵 + 零向量 = 「命中」与「未命中距离」矛盾信号、消费方 Normalize 再退化）；未命中维持 entity Null + 哨兵自洽 | TestVerifyRaycast 增三钉：命中 distance==0 / normal=={0,-1}；未命中 Null+哨兵 |

## 门禁

构建 ✅（零编译告警）/ ctest 4/4 ✅（engine-tests **35,226**，基线 35,201
+25：projectfile 越根 ×4 / 漂移告警 ×1 / magnitude 钳 ×4+队列幂等 ×1 /
Raycast 退化 ×3 / RtUi 钳 ×4 / clip 域校验 ×6 / controller 非有限 ×2 等）/
asset-chain smoke ✅（entry=YES hotreload=YES => OK）/ guid-chain smoke ✅
（entities=7 drift=7/7 dangling=0 => OK）。金回放未触碰（SpatialHash 钳域
±6.7e7px 远超金档场景坐标域，界内查询逐位不变；Scene::Destroy 队列幂等化
对单次入队路径零变化）。

## 遗留与边界

- #48 的 `1e999` 直达 inf 路径在本仓 nlohmann 不可达（parser 层 406 拒）——
  钉板断言的是结果（非有限输入必被解析拒），双防线语义见批文件 §5。
- #49 的「git diff 不再 Bin」按字面不可满足（git 二进制判定扫描 diff 两侧，
  对含 NUL 旧 blob 的任何 diff 恒 Bin，含 `HEAD~`）；实际达成 = HEAD blob 与
  工作树 NUL=0、`git show HEAD:… | grep` 文本匹配、本提交起后续 diff 恒文本。
- bench-survivor 门禁重锚（76.5）仍为用户拍板项；本批 SpatialHash 改动在
  界内路径只多两次 double 比较每查询（Rebuild 侧每实体一次），非热路径瓶颈。
