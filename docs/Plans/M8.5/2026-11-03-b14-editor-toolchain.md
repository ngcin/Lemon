# M8.5 评审批⑭ 编辑器工具链（7 条）

Status: closed（2026-11-03 机器面收口；条目号 =
[评审报告](../../Reports/2026-11-03-m85-code-review.md) §三 编号；排期见
[总排期](./2026-11-03-m85-review-remediation-schedule.md) 批⑭ 节）

> 范围：中 #34·35 / 低 #68·69·70·71·72。
> 门禁：构建 / ctest / asset-chain·guid-chain·pkg-smoke + #34 路径含引号/`$`
> 拼串用例（EditorTests）+ #68 补写/删 manifest 重开用例（AssetsTests）。
> [DevLog](../../DevLog/2026-11-03-m85-b14-editor-toolchain.md)。

## 逐条清单（全部勾销）

| # | 条目 | 落法 | 状态 |
|---|---|---|---|
| 34 | BuildGameProject 把未转义路径拼进 popen 命令串——项目名有白名单但父目录/派生路径零校验，`"`/`$`/反引号可击穿双引号 = 命令注入或编译静默失败 | **拼串单源化**：新 `ProjectWizard::BuildDotnetCommand(csproj, outDir)` 唯一拼串入口（纯函数可单测）——POSIX 对 sh 双引号内仅有的展开面 `\ " $ `` 逐字符反斜杠转义（`; & |` 等在 `"..."` 内本就是字面量）；Windows（cmd /c 无字符级转义口，`"` 翻引用态 + `%VAR%` 展开）含 `"`/`%` 拒收；换行两平台一律拒；拒收红字点名两路径。**根治（posix_spawn/CreateProcessW 进程抽象）登记未排期**：BuildGameProject 注释 + 本批 DevLog 敞口段——落地后 BuildDotnetCommand 与 popen 分支整体退役（argv 直传注入面归零） | ✅ |
| 35 | Rescan 消失判定 vector+std::find O(n²)、FindByGuid/FindBySpriteId 线性扫被逐文件循环构成第二处 O(n²)（UI 线程 500ms 轮询） | **三哈希索引**（`guidIdx_`/`spriteIdIdx_`/`low32Idx_`，键 → entries_ 下标）：Rescan 建表增量维护（扫描序 = 线性扫语义，循环内查「已扫到的」）、排序 + 冲突重发后 `RebuildIndexes()` 整体重建、Rename 的 sort 后同样重建；`GenerateUniqueGuid` 查重同走索引（fresh 项目逐文件发号 = 报告点名的另一处）；`Remove()` 的 missing 同帧位不换键——查询侧按位核 missing 与线性同窗同语义；seenPaths 改 `unordered_set`（消失判定 O(1)）。FindByPath 保持线性（无逐文件调用点，报告只点名 guid/spriteId 两族） | ✅ |
| 68 | SyncMeta 遇「.meta 在但无 guid」现场发号却不回写——guid 只落 manifest，删 manifest 自愈后重发号 → 引用静默断链零红字 | **原子补写**：metaExists 且解析不出 guid（坏档/无键/guid=0）时按 SetGridSlice 同款原子写补 guid/type/hash 回档（guard = 仅缺 guid 时补一次，防写放大）；解析成功的原档整档保留（importer 段不丢），坏档按新建模板重写；写失败红字可见（与新建路径同款）。AssetsTests 钉板：补写落档 + **删 manifest 重开 guid 不变（.meta 权威源生效）** + 二轮 Rescan 零重写 | ✅ |
| 69 | watcher 监控根只有 Assets/，索引根是项目根——根级 Prefabs/ 外部增删改不置脏，DB 与磁盘静默不同步 | **根扩到项目根 + 排除表单源**：新 `Editor/Assets/ScanPolicy.h`（SkipDirTop/SkipDirAny 自 AssetDatabase.cpp 匿名域上提），Rescan/迁移/清扫与 FileWatcher 轮询同走本表；Start 点改传 `ProjectRoot()`。附带收益：构建设置（obj/bin）与出包（Builds/）写盘不再误触发重扫/脚本基线（legacy Game/ 布局的 obj 噪声同收）。06 §2.2 M4.5 补记追加监控范围对齐说明 | ✅ |
| 70 | Rename 在 sort 置换 entries_ 后仍经引用 e 读 guid 打日志——可能报错 guid（非 UAF） | sort 前取 `const uint64_t guid = e.guid` 局部副本，日志改用副本 | ✅ |
| 71 | RunGuidSmokeChain 只在成功路径清 tmp，10 处失败 return 全遗漏——每次冒烟失败遗留整棵模板拷贝 | `TmpDirGuard`（析构 remove_all）RAII 包住 tmp；开局预清保留（防同 pid 残留）；尾部显式清理删除（归守卫，失败/成功同径） | ✅ |
| 72 | RebuildAll 注释称「按记账号升序 → 编号复原」，实走 relPath 升序——不变量不成立 | **注释即成真**：重导入前按 spriteId 升序排指针表（与 EditorAppScripts OpenProjectPipeline 同构同口径），「设备丢失前后槽位稳定」恢复为真不变量 | ✅ |

## 选型记录

- **#34 转义 vs 拒收 vs 根治**：报告给的最小改法三选一。POSIX 转义面精确已知
  （sh 双引号内只有 `\ " $ `` 四件），转义保住合法路径功能；Windows cmd 的引用
  解析无字符级转义口（`^` 在引号内不生效、`%%` 只对批处理文件语义成立）——
  拒收 + 红字指路（中文/引号路径支持归 07 §3.6 真机项一并处理）；根治按报告
  指向的 308-310 既有计划登记，不与本批捆绑（进程抽象 = 独立横切面，值得单独
  一批）。
- **#35 索引键 = 下标而非指针**：entries_ 是 vector，push_back 挪底层存储、sort
  置换元素——存下标 + 变更点重建比存指针少一类失效（reallocation 不换位次）；
  增量段（扫描序）与整体重建（排序序）都与原线性扫的「首个匹配」语义对齐
  （emplace 首见者胜）。
- **#69 选根扩而非文档豁免**：报告两案并列。根扩 = 缺陷实质收口（Prefabs/
  外部改动自动可见），排除表单源顺带把「监控 ≠ 索引」这个口径本身消灭了；
  obj/bin 排除让 dotnet 构建噪声不再触发无谓重扫（watcher 500ms 轮询每次
  保存都全量同步 IO 的另一半）。

## 验收记录（2026-11-03/04）

- 构建 ✅ 零警告 / ctest 4/4：engine-tests **35,264**（+12：#34 拼串 4 + #68
  补写/重开/免重写 8；首跑 `staged frames respect budget` 红 = WIP.md 登记的
  已知墙钟抖动位，隔离三连绿判抖动）/ script-tests **2,049** 持平（脚本侧零改动）。
- 回归 full：三跑步面 **27/28**（run3 全绿步面：asset-chain / guid-chain /
  pkg-smoke / template-chain / game-smoke / **script-chain** / final acceptance
  全 OK；唯一红 = bench-survivor 软门禁）。三跑归因：
  - run1 script-chain overlay-visible 单红（grid/sel/handle 三计数归 0）=
    **自造 GPU 争用**——该跑与金回放三档并行（三个 18k 帧基准进程）；隔离复跑
    两连绿且计数逐位一致（grid=30185/sel=190/handle=49）。
  - run3 唯一红 bench-survivor fps=62（run1/run2 尾态 77/76）= **批⑦ 已登记
    既有缺口**（重锚待用户拍板）：回归链尾态热态读数波动（M8 批⑤ 尾态
    74/76、M8.5 批⑦ HEAD 三连 68–73 同谱系）；**隔离三连测 84/84/83 达批⑥
    基线（85/87 ±噪声）**，批⑭ 未触热路径（Editor/Assets 查询面 + watcher
    策略 + 拼串函数）。
- 金回放三档 mismatches=0 零重录实跑兑现（本批未触模拟/帧事件语义）。
- #34 注入形态自证：`$(touch …)` 路径经 BuildDotnetCommand 输出 `\$(`（shell
  不再展开）；引号路径双引号不截断。

## 敞口（登记未排期）

- **#34 根治 = posix_spawn/CreateProcessW 进程抽象**：报告明确指向的
  ProjectWizard.cpp 既有计划注释（原 308-310 行）。落地范围 = BuildGameProject
  的 popen 分支 + BuildDotnetCommand 一起退役（argv 直传），顺带收 07 §3.6
  Windows 阻断项④的 codepage 面。触发时机建议 = Windows 真机轮（W5/#M4）或
  下次触碰该文件时。
