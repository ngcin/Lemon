# M7b 批② —— 资源校验：manifest.pkg.json 哈希列 + 包形态启动全量校验（ADR-022 D5）

Status: done ✅ 2026-11-16 机器面（开工令 = 用户「继续 批②（资源校验）」；设计 = 批⓪ §2.2 + [ADR-022 D5](../../ADR/ADR-022-M7b-Packaging-Local-First-Steam-Deferred.md) 拍板照案执行。**门禁全绿**：回归 full **37/37**（36→37：+pkg-corrupt）/ 单测 **35,903**（+25 = 新断言恰数）/ 金回放三档 mismatches=0 / bench-lights 141 / td-flow 0.040·0.031ms / ctest 4/4 / vtable 63 零新增；预算门 svr-test 实包 423–436ms → 09 §9 登记（观察门 500ms）；[DevLog](../../DevLog/2026-11-16-m7b-b2-pkg-integrity.md)）

> 输入：[ADR-022 D5](../../ADR/ADR-022-M7b-Packaging-Local-First-Steam-Deferred.md)（权威文本）/ [批⓪ §2.2](./2026-11-16-b0-design-and-kickoff.md) / [M7b.md §2 批次表](./M7b.md) 行②。基线（2026-11-16 批① 后）：回归 full 36 / 单测 35,878（绊线 35,800）/ script-tests 2,104 / vtable 63 / ctest 4/4 / 金回放三档零重录。

## 0. 设计要点（D5 已拍板，本批零新决策）

- **清单挂靠 manifest.pkg.json 单源**：顶层新增 `files[]` 数组（`{path, bytes, fnv1a64}`，path 相对 data/ 根、'/' 分隔、十进制 u64 记账口径与 guid 列同款）——packager 写（组装记账 g_written ⊆ data/ 全集，**不含 manifest.pkg.json 自身** = 锚文件不自哈希）、运行时读，不另造清单。`assets[]` 逐项哈希不可行：sprite 源不入包（批⑥ LAT1 排除集）但 manifest 记账含 sprite 行——故哈希域 = 实际入包文件集而非资产条目集。
- **哈希 = 自有 FNV-1a 64**（`Core/Fnv1a64.h` 新增单源，写读两侧 + 单测对拍同一实现；与 StateHash/FontBake 同族零新依赖）。口径 = 意外损坏 + 非恶意篡改（位翻转/截断/坏拷贝），非防恶意攻击（无签名，D11 边界）。
- **校验域 = data/ 全树**（直拷资产 + .meta + project.lemon + 场景 + Fonts/ + .lemon/bin/Game.dll 族 + baked/ 全族）。**exe/dylib/runtime/ 闭包不进 v1 校验域**：非恶意口径下二进制闭包损坏 = 起不来（dyld/CoreCLR 响亮自然失败），资产损坏 = 静默坏画面（本批要抓的阴面）；且 200MB 级 CoreCLR 树全哈希与预算门冲突。扩展 = files[] 加行即可（零 schema 改动），登记不阻塞。
- **运行时启动全量校验（仅包形态）**：GameEntry 装配段 pf 装载后、存档根决策前（批① 同源纪律：红字先于 GPU/窗口初始化）。逐项对账 = 在场 ∧ 长度等 ∧ 哈希等；任一不符 = 逐文件红字 + 汇总行 + rc=1 拒启（不静默跳过）。`manifest.pkg.json` 缺失/不可解析/files[] 缺失 = 包不完整，红字拒启（packager 自检关键件口径对齐）。dev 形态不校验（回退扫描既有行为不动）。
- **清单行卫生防线**：path 绝对形/含 `..` = 坏行红字（UserDirs name 净化同源纪律——清单自身也是不可信输入）；坏行计入 failures 不中断全扫（一次列全坏面）。
- **预算门**：校验耗时进 `包完整性校验过` 日志行（件数/MiB/ms）；svr-test 实包实测落 09 §9 登记（阈值 = 观察门，超 = 降采样策略再议——批⓪ §2.2 原文，非硬门禁防机器噪声 flake）。
- **vtable 63 零新增**：本批不触 `Engine/Scripting/`。

## 1. 文件/行级分解（开工前落位；行号 = 2026-11-16 HEAD 42c65f2）

| # | 文件:行 | 改动 |
|---|---|---|
| 1 | `Engine/Core/Fnv1a64.h`（新） | header-only：`Fnv1a64` 流式结构（offset 0xcbf29ce484222325 / prime 0x100000001b3）+ `Fnv1a64Of(p,n)` 便捷形；写读两侧单源 |
| 2 | `Engine/Assets/AssetIndex.h` | `PkgFileHash{relPath,bytes,fnv1a64}` + `PkgIntegrity{present,ok,files,failures,bytes,ms,problems}` + `HashFileFnv1a64(path,&hash,&bytes)`（64KiB 流式，packager/校验/单测三消费单源）+ `VerifyPkgIntegrity(projectRoot)` + `ExportManifest(path, files = {})` 默认参扩列（既有调用点零改动） |
| 3 | `Engine/Assets/AssetIndex.cpp` | `files[]` 写入（`ExportManifest`）；`VerifyPkgIntegrity` 实现（nlohmann 只进本 .cpp 纪律不动；chrono 计时；problems 截断 16 + 汇总行）；`HashFileFnv1a64` 实现 |
| 4 | `tools/packager/main.cpp:763` 附近 | data/ 收件完成后（Fonts 拷贝后）扫 `g_written` ⊆ data/ → 逐件 `HashFileFnv1a64` → `ExportManifest(path, files)`；RESULT 行 +`hashFiles=%u` 计数（自检可见性；对账既有 = files[] 与包内件天然一致） |
| 5 | `Engine/Entry/GameEntry.cpp:532` 附近（pf ok 后、存档根前） | `if (packaged)` 块：`VerifyPkgIntegrity` → !present 红字「清单缺失/不可解析」/ !ok 逐 problems 红字 + 「包完整性校验失败：%u/%u 件异常——拒绝启动」rc=1 / ok 则 `LEMON_LOG 包完整性校验过：%u 件 %.2f MiB %.1f ms`（回归锚 + 预算门读数位） |
| 6 | `tests/engine/AssetsTests.cpp` | 新 `TestFnv1a64Vectors`（标准向量对拍 ""/a/abc/foobar + 分块流式等价）+ 新 `TestPkgIntegrityVerify`（roundtrip / 坏字节哈希不符 / 清单缺项缺失 / 长度不符 / files[] 剥离 present=false / 坏行（缺字段·`..` 路径））；注册随邻测 `#ifdef LEMON_EDITOR_CORE` 同款 |
| 7 | `tools/editor-regression.sh`（pkg 块尾，~292 后） | 新步 **pkg-corrupt**：atlas.baked 等长翻转 1 字节（保原字节、断言后还原——不污染后续步）→ 零参启动 rc≠0 ∧ `包完整性校验失败` ∧ `哈希不符` 锚 |
| 8 | `tools/ci-daily.sh:8` | 头注步数 36→37 |

## 2. 出口判据（对表 M7b.md 批次表②）

- [x] 坏字节注入 = 拒启红字列坏文件（pkg-corrupt 回归新步：rc≠0 + 坏文件路径行 + 汇总锚）
- [x] packager 写清单单源（ExportManifest files[] ⊆ g_written 记账；assets/nextSpriteId 既有列逐位不动）
- [x] dev 形态不校验（--project 指定路径零新分支；既有 34 步全绿 = 行为面零扰动机器证）
- [x] 预算门实测定阈值进 09（svr-test 实包 530 件/273MiB 实测 **423–436ms**（冷热同读数，~640MB/s 吞吐 bound）；观察门 = **500ms ≈1.6ms/MiB**，不设硬回归步防机器噪声 flake）
- [x] 单测族四件 + FNV 对拍（**+25** 断言恰数 35,878→35,903；绊线 35,800 维持）
- [x] 金回放三档零重录 / vtable 63 零新增 / ctest 4/4 / bench 三门禁维持

## 3. 风险与缓解

| 风险 | 缓解 |
|---|---|
| 大 LAT1 图集整读校验峰值内存 | `HashFileFnv1a64` 64KiB 流式分块——零整读（vendored 大文件禁整读纪律同源） |
| 旧包（无 files[]）装新运行时 = 拒启 | v1 无真实用户包（批⓪ D9 口径）；红字「重出包」自解释，不加兼容位 |
| manifest 自身位翻转 | files[] 锚在 manifest 内：JSON 坏 = present=false 拒启；哈希列单独坏 = 对账必失配拒启——两种坏法都响亮 |
| 回归注坏字节后包体残留污染后续步 | 原字节备份 + 断言后还原（pkg 块尾步序 + 块外零 `${TMP}/pkg` 消费，双保险） |
| 校验耗时超预算（大包冷盘 IO） | 日志行带 ms 实测可观察；超 = 降采样策略再议（批⓪ §2.2 原文），不做静默跳过 |

## 4. 登记项（不阻塞）

- 校验域边界（exe/runtime/ 闭包不进 v1）→ 本文件 §0 登记；扩展触发 = 用户明示需求或批⑨ 走查实感。
- 09 §9 预算门登记（svr-test 实包 ms 读数 + 阈值口径）→ 随批落。

## 5. 门禁与收尾

- 构建（mac Release）+ 单测 + script-tests + ctest + 回归 full（pkg-corrupt 进链）+ 金回放三档 + bench 三门禁。
- 落账：DevLog `2026-11-16-m7b-b2-pkg-integrity.md`、本文件勾销、[M7b.md](./M7b.md) Status、WIP.md、[09 §9](../../EngineDesign/09-Testing.md) 预算门登记、AGENTS.md 状态段指针、ci-daily.sh 头注步数。
- 绿点提交 `feat(m7b-b2)`（一任务一提交纪律）。
