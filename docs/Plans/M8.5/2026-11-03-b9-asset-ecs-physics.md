# 批⑨ —— 资产管线 + ECS + 2D 物理（评审中 #8·14·15 / 低 #47–55）

Status: done ✅（2026-11-03 收口——门禁见 §4，全绿；[DevLog](../../DevLog/2026-11-03-m85-b9-asset-ecs-physics.md)）

> 输入：[全面评审报告](../../Reports/2026-11-03-m85-code-review.md) §三 资产管线/ECS/
> 2D 物理 3 条中危 + 9 条低危，[总排期](2026-11-03-m85-review-remediation-schedule.md) 批⑨。
> 主题：入口路径红线单源（entryScene 越根/绝对路径拒绝）+ 漂移告警死代码复活 +
> SpatialHash 幅值钳（float→int UB 收口）+ 解析期域校验（u16 id / 非有限值）+
> ECS 契约面五条卫生（注释据实 / 队列幂等 / 越界钳）。

## 1. 文件级分解

| # | 条目 | 文件 | 动作 |
|---|---|---|---|
| T1 | 中#14 | `Engine/Assets/ProjectFile.cpp` | 抽 `NormalizeInProject` 文件内共用小函数（绝对路径拒 + lexically_normal 后拒 `..`，返回归一相对串）；ResolveEntryScene 声明分支过闸（POSIX `operator/=` 对绝对右操作数整体替换 = 越根逃逸）；ResolveScene 复用（顺带消 ① 返回未归一 p 的小不一致） |
| T2 | 中#15 | `Engine/Assets/AnimEventRegistry.cpp` | 漂移检测比较对象 `st.prevIds`（已被 move 空，恒 end()）→ `next.prevIds`（carried 基线，reject 路径同源） |
| T3 | 中#8 | `Engine/Physics2D/SpatialHash.cpp` | cell 换算收敛 `CellOf` 带钳 helper（double 计算 + ±(1<<20) 格域外 = 坏数据）：Rebuild 剪除 / 四查询入口拒绝（OverlapCircle·Box 返回空、Raycast 逐采样跳过）；OverlapCircle `reach` 补 isfinite（R-b4 另一半）+ Raycast `total` 同款（步进循环 t<=inf 永真面） |
| T4 | 低#47 | `Engine/Assets/AnimAsset.cpp` | ParseClipJson 事件 id `>65535` 解析期硬拒（与 frame 越界同款 Fail——运行时 u16 窄化静默截断面消除，lint 口径自动一致） |
| T5 | 低#48 | `Engine/Assets/AnimAsset.cpp` + `ControllerAsset.cpp` | 解析期限源：fps/事件 val（clip）与 def/条件阈值（controller）非有限 → Fail（ClipTable F20 同口径；序列化点 `(long long)` 转换 UB 面源头上游封死） |
| T6 | 低#49 | `Engine/Assets/AssetTypes.cpp` | 删 L72 注释内 NUL 字节（文字表述保留）；判据 = git diff 不再 Bin + grep 可匹配 |
| T7 | 低#50 | `Engine/ECS/Scene.h` | Each 注释据实：EnTT packed **逆序** + 随创建/回收历史变化，勿依赖首匹配（SceneArchive::Save 排序先例指向） |
| T8 | 低#51 | `Engine/ECS/Scene.cpp` | Destroy 的 push_back 纳入 DestroyQueueTag 条件（已打标 = 已在队列——队列态幂等，PendingDestroyCount 不虚高；提交侧 valid() 兜底保留） |
| T9 | 低#52 | `Engine/ECS/ComponentRegistry.h` | 头注释改「Find = name 线性匹配（现 34 项可接受）」（排期拍板：不补索引） |
| T10 | 低#53 | `Engine/ECS/World.h/.cpp` | `kMaxSlots=8` 常量化（slots_ 声明与 Set 满槽闸共用）；`At` 越界钳 `i < count_ ? slots_[i] : slots_[0]`（SceneRecordAt 同口径） |
| T11 | 低#54 | `Engine/Physics2D/SpatialHash.h` | FastReject 注释反转回正（true = 拒绝；无 Meta = false 转慢路径）——与实现及三处调用点一致 |
| T12 | 低#55 | `Engine/Physics2D/SpatialHash.cpp` | Raycast 零方向退化分支补 `distance=0` + 确定法线 `{0,-1}`（命中即原点；normal 旧留零向量使消费方 Normalize 再退化） |
| T13 | 防回归 | `tests/engine/AssetsTests.cpp` | ① entryScene `../escape.scene`（文件在根外真实存在）与绝对路径（指向根内真实文件）→ 空串；归一相对仍受理 ② 漂移告警活性钉板（SetLogSink 捕获：{a:1}→{a:2} 恰一次告警、同对重注入不重复）③ 坏 clip 三钉（id 70000 / fps 1e999 / val 1e999 → ParseClipJson !ok） |
| T14 | 防回归 | `tests/engine/EcsTests.cpp` | ① TestSpatialHashMagnitudeClamp（±1e12 实体 Rebuild 剪除 ItemCount 钉板 + 超幅查询空结果快速返回 + 正常实体不受扰）② 重复 Destroy → PendingDestroyCount==1（队列态幂等）③ Raycast 退化分支 distance==0 + normal 确定值 ④ RtUiChannel::At 越界钳钉板 |

## 2. 拍板与边界

- **#52 选改注释不补索引**（排期既定倾向）：34 项线性 strcmp 在 4ms 解码预算中
  <1%，无热点证据；name→id 索引的收益留给「组件数显著增长或 Find 入每帧路径」
  的将来触发条件，注释写明该条件。
- **#8 钳域取 ±(1<<20) 格**（64px cell 下 ±6.7e7px ≈ 6.7 万公里）——任何 2D 场景
  的合法坐标域都远在其内，越界即坏数据（脚本写 Transform/手改场景档），与
  team/layer 越界同档「坏数据只丢功能不炸」。查询侧同 helper 同域：域外返回
  空（与 L11 非有限防线同口径），消 2^31 跨度循环面。
- **#14 不改 GameEntry 消费侧**：防线收敛在 Resolve 单源（ResolveScene 已硬化
  先例），消费侧拿到的永远是已归一项目相对串。
- **#47/#48 都在解析期硬拒**（AnimAsset.h 首错即返契约已覆盖），不走
  BuildClipCache 收窄前 WARN+跳过分支——解析期拒 = 编辑器 roundtrip 门与运行时
  行为同源，lint 口径自动一致（报告修复建议首选）。
- **#55 normal 取 `{0,-1}`**（向上法线，屏幕坐标系）而非 -d：退化分支 d 为零向量，
  -d 无定义；确定值 + 注释说明即满足「确定 normal」要求。

## 3. 防回归检查

| 检查 | 覆盖 |
|---|---|
| TestProjectFile 增项（#14） | `../escape.scene`（根外文件存在）→ 空；绝对路径（根内文件存在）→ 空；`Scenes/./B.scene` 归一后受理；ResolveScene `../x.scene` 同拒 |
| TestAnimEventRegistry 增项（#15） | SetLogSink 捕获 WARN：{a:1}→{a:2} 恰 1 次（消息含「漂移」）；{a:2} 再注入 0 增量（同对不重复）；AnimEventIdByName("a")==2 维持 |
| TestClipCacheBadArchive 增项（#47/#48） | id 70000 / fps 1e999 / val 1e999 三档 ParseClipJson !ok + error 关键字；BuildClipCache 侧对应 guid 不登记 |
| TestSpatialHashMagnitudeClamp（新，#8） | ±1e12 实体重建剪除（ItemCount==1）；OverlapCircle(-1e11 中心,1e11 半径) 空结果且即时返回；OverlapBox 全域巨盒空结果；界内查询零漂移 |
| TestSceneLifecycle 增项（#51） | 同实体双 Destroy → PendingDestroyCount==1；Commit 后 DestroyedTotal 单增 |
| TestVerifyRaycast 增项（#55） | 零方向命中：distance==0 + normal=={0,-1}；零方向未命中：entity Null + distance 哨兵（矛盾信号面钉死） |
| TestRtUiChannelAtClamp（新，#53） | At(count_) / At(999) 钳回首槽不越界读；Count 契约维持 |
| 既有 TestSpatialHash/RangeClamp/FastPath/ConcurrentDestroy | 行为面回归（钳域内语义零漂移） |
| guid-chain·asset-chain smokes | ProjectFile/SpatialHash/Scene 改动的实跑面（回归 full 内步，本批单跑两步） |

## 4. 门禁（2026-11-03 实跑）

- 构建：`cmake --build --preset mac` ✅（零编译告警；首跑 EcsTests 一处参数
  笔误——OverlapCircle 多传一个 3e38f，编译器即点即改）
- ctest：4/4 ✅——engine-tests **35,226 checks OK**（基线 35,201 +25 钉板）、
  script-tests / imgui-isolation / pkg-pe-selftest 全绿
- smokes：asset-chain ✅（`--project <tmp>/assets --smoke --frames 240`：
  entry=YES spriteId=104 hotreload=YES => OK）/ guid-chain ✅（`--smoke-guid`：
  entities=7 drift=7/7 renamed=OK dangling=0 => OK）
- #49 判据：工作树与 HEAD blob NUL 字节数 = 0、`git show HEAD:… | grep` 文本
  匹配正常、worktree==HEAD；「git diff 不再 Bin」按字面不可满足——git 二进制
  判定扫描 diff **两侧**，对含 NUL 旧 blob 的任何 diff（含 `HEAD~`）恒 Bin；
  实际达成 = 本提交起该文件后续任何不含旧 blob 的 diff 恒文本（实测
  `git diff HEAD` 空、HEAD blob NUL=0）
- 金回放：零触碰（本批无模拟/事件语义改动——SpatialHash 钳域内查询逐位
  不变，Scene::Destroy 幂等化对单次入队路径零变化）

## 5. 偏差记账

- **#48 报告机制与实况不符（修法不变）**：报告称 nlohmann「strtof 不查
  ERANGE → `1e999` 得 inf 可达 get<float>()」——lexer 源确无 ERANGE 检查
  （lexer.hpp:1289 直返 value_float），但 **parser 层**对非有限浮点抛
  `out_of_range.406`（禁异常档 = 整档 discarded），实测四组 1e999 用例全
  discarded。故「解析出 inf → 序列化点 UB」链在本依赖版本不可达；本批仍按
  排期落字段级 isfinite（依赖升级漂移/值经其它入口构造时的第二层防线），
  钉板断言结果面（非有限输入必被解析拒，无论哪层拒的）。
- **#49 Bin 判据天然含提交动作**：diff 对象是 HEAD blob（仍含 NUL）故工作树
  阶段恒 Bin；工作树侧判据（NUL=0 + grep）已过，提交后补验。
- **#8 Raycast 顺手收口 `total = maxDist + probeRadius` 溢出**：报告未点名
  该行，但 `t <= inf` 步进永真 = 无限循环，与 reach 溢出同族同口径
  （isfinite 拒 → 未命中哨兵返回），一行成本关掉整类面。
- **EcsTests 首跑一处参数笔误**（OverlapCircle 7 参）：编译器即点，无残留。
