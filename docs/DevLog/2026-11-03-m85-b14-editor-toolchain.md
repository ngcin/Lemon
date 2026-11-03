# M8.5 评审批⑭：编辑器工具链（中 #34·35 / 低 #68–72）

- 日期：2026-11-03
- 状态：机器面收口（同日批⑧–⑬ 之后第六个修复批；余批⑮ 测试与构建工具链）
- 批文件：[2026-11-03-b14-editor-toolchain.md](../Plans/M8.5/2026-11-03-b14-editor-toolchain.md)
- 输入：[2026-11-03 全面评审报告](../Reports/2026-11-03-m85-code-review.md) §三
  #34·35·68·69·70·71·72（[总排期](../Plans/M8.5/2026-11-03-m85-review-remediation-schedule.md) 批⑭ 节）

## 改了什么

**中 #34 popen 命令注入（Editor/Assets/ProjectWizard）**——原 `BuildGameProject`
把未转义的 csproj/outDir 直接拼进 popen 双引号命令串：项目名有
`IsValidProjectName` 白名单，但父目录是向导自由输入、outDir 全链派生自它，
`"`/`$`/反引号可击穿双引号 = 命令注入或编译命令静默失败。落法 = 拼串单源化：
新纯函数 `BuildDotnetCommand`（可单测）——POSIX 对 sh 双引号内仅有的展开面
`\ " $ `` 反斜杠转义；Windows（cmd /c 无字符级转义口）含 `"`/`%` 拒收；换行
两平台拒；拒收红字点名两路径。根治（posix_spawn/CreateProcessW 进程抽象，
报告指向 ProjectWizard 既有计划注释）登记敞口未捆绑本批。EditorTests 补
拼串用例：转义逐位断言 + `$(touch …)` 注入形态失效 + 引号不截断 + Windows
拒收 + 换行拒收。

**中 #35 Rescan O(n²)（Editor/Assets/AssetDatabase）**——消失判定
`vector<string> + std::find` 每轮 O(n²) 全串比较、`FindByGuid`/`FindBySpriteId`
线性扫被逐文件循环调用构成第二处 O(n²)，全部跑在 UI 线程（watcher 500ms
轮询）。落法 = 三哈希索引（guid/spriteId/(type<<32|low32) → entries_ 下标）：
Rescan 建表增量维护（扫描序 = 线性扫语义）、排序 + 冲突重发后整体重建、
Rename sort 后重建；`GenerateUniqueGuid` 查重同走索引；seenPaths 改
`unordered_set`。索引键存下标而非指针（push_back 挪存储不换位次）；missing
同帧位查询侧按位核，与线性语义逐点同构。FindByPath 不在报告点名范围保持线性。

**低 #68 SyncMeta 补写**——「.meta 在但无 guid」时现场发号却因 metaExists
提前返回不回写，guid 只落 manifest；按 06 §2.2 医嘱删 manifest 自愈后重发号
→ 引用静默断链零红字。落法 = 原子补写（仅缺 guid 时补一次；原档解析成功则
整档保留 importer 段，坏档按新建模板重写）。AssetsTests 钉板：补写落档 +
删 manifest 重开 guid 不变（.meta 权威源生效）+ 二轮 Rescan 零重写。

**低 #69 watcher 根扩**——监控根 Assets/ ≠ 索引根项目根，根级 Prefabs/ 外部
改动不置脏。落法 = 新 `Editor/Assets/ScanPolicy.h` 排除表单源（SkipDirTop/
SkipDirAny 上提出 AssetDatabase.cpp 匿名域），Rescan/迁移/清扫/轮询四方同走；
Start 点改传 `ProjectRoot()`；06 §2.2 补记追加说明。附带收益：obj/bin/Builds
写盘不再误触发重扫与脚本基线。

**低 #70 Rename 日志错值**——sort 置换 entries_ 后经引用 e 读 guid 打日志。
sort 前取局部副本。

**低 #71 冒烟 tmp 泄漏**——RunGuidSmokeChain 10 处失败 return 跳过清理。
`TmpDirGuard` RAII（析构 remove_all），失败/成功同径。

**低 #72 RebuildAll 注释不实**——注释称按记账号升序、实走 relPath 序。
注释即成真：重导入前按 spriteId 升序排（与 OpenProjectPipeline 同口径），
「设备丢失前后槽位稳定」恢复为真不变量。

## 门禁

- 构建零警告；ctest 4/4：engine-tests **35,264**（+12：#34 拼串 4 + #68 补写
  面 8）/ script-tests **2,049** 持平。首跑 `staged frames respect budget` 红 =
  WIP.md 已登记墙钟抖动位（批⑦ 家族），隔离三连绿判抖动（09 §9 口径）。
- 回归 full 三跑步面 **27/28**（run3 全绿步面：asset-chain / guid-chain /
  pkg-smoke / template-chain / game-smoke / script-chain / final acceptance 全
  OK，唯一红 = bench-survivor 软门禁）。归因两条：① run1 script-chain
  overlay-visible 单红 = 与金回放三档并行跑造成的自造 GPU 争用（隔离两连绿、
  计数逐位一致 grid=30185/sel=190/handle=49）；② run3 bench fps=62（尾态
  77/76）= 批⑦ 已登记既有缺口（重锚待用户拍板），**隔离三连测 84/84/83 达批⑥
  基线**——批⑭ 未触热路径（Editor/Assets 查询面 + watcher 策略 + 拼串函数）。
- 金回放三档 mismatches=0 零重录（本批未触模拟/帧事件语义，实跑兑现）。
- **流程教训（本批自缴）**：回归 full 与基准/金回放严禁并行——GPU 争用把
  overlay 采样帧与 bench 尾态读数一并拉红，白耗两轮 full。已入 WIP.md 坑册。

## 敞口

- #34 根治 = posix_spawn/CreateProcessW 进程抽象（建议触发 = Windows 真机轮
  或下次触碰该文件；落地后 popen 分支与拼串函数整体退役）——批文件敞口段登记。
