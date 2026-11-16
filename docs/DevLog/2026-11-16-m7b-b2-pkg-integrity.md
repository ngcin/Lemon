# 2026-11-16 M7b 批② 资源校验：manifest.pkg.json FNV1a64 哈希列 + 包形态启动全量校验

- 日期：2026-11-16
- 批文件：[M7b/2026-11-16-b2-pkg-integrity.md](../Plans/M7b/2026-11-16-b2-pkg-integrity.md)
- 决策依据：[ADR-022 D5](../ADR/ADR-022-M7b-Packaging-Local-First-Steam-Deferred.md)（FNV1a64 清单 + 启动全量 + 预算门 + 失败红字拒启列坏文件）
- 开工令：用户 2026-11-16「继续 批②（资源校验）」

## 改动面（vtable 63 零新增——不触 Engine/Scripting/）

| 件 | 内容 |
|---|---|
| `Engine/Core/Fnv1a64.h`（新） | header-only FNV-1a 64 流式累加器（offset/prime 标准常数）——写读两侧与单测对拍单源，零新依赖 |
| `Engine/Assets/AssetIndex.{h,cpp}` | `PkgFileHash`/`PkgIntegrity` 类型 + `HashFileFnv1a64`（64KiB 分块流式，零整读）+ `VerifyPkgIntegrity`（files[] 逐件「在场∧长度∧哈希」对账；坏行/越层路径计行不中断；problems ≤16 + 汇总）+ `ExportManifest(path, files={})` 默认参扩列（既有调用点零改动） |
| `tools/packager/main.cpp` | data/ 收件完成（Fonts 后）扫 `g_written` ⊆ data/ 逐件哈希 → manifest.pkg.json 顶层 `files[]`（清单自身不入列 = 锚不自哈希）；RESULT 行 +`hashFiles`；单次导出（记账 Record 补齐自检对账面） |
| `Engine/Entry/GameEntry.cpp` | 装配段 pf 后、存档根前（GPU/窗口零初始化）：包形态 `VerifyPkgIntegrity` → !present 红字「清单缺失/不可解析」/ !ok 逐行红字 + 汇总拒启 rc=1 / ok 则 `包完整性校验过：N 件 X MiB Y ms` 日志（回归锚 + 预算门读数位）；dev 形态零新分支 |
| `tests/engine/AssetsTests.cpp` | `TestFnv1a64Vectors`（""/a/abc/foobar 标准向量 + 分块流式等价）+ `TestPkgIntegrityVerify`（roundtrip/坏字节哈希不符/长度不符/清单缺项缺失/files[] 剥离 present=false/越层+缺字段坏行/清单缺失七面） |
| `tools/editor-regression.sh` | 新步 **pkg-corrupt**：atlas.baked 等长翻转 1 字节（原字节备份 + 断言后还原）→ 零参启动 rc≠0 ∧ `包完整性校验失败` ∧ `哈希不符` 锚 |
| `tools/ci-daily.sh` | 头注步数 36→37 |

## 实测（2026-11-16 本机）

- **预算门读数**：svr-test 实包出包（530 件 / 273MiB / hashFiles=530、selfcheck OK）→ 零参启动 `包完整性校验过：530 件 273.01 MiB 423.6 ms`，复跑 423.4/435.6ms（冷热同读数 = FNV-1a 字节链 ~640MB/s 吞吐 bound，非 IO）。**观察门 500ms（≈1.6ms/MiB）进 [09 §9](../EngineDesign/09-Testing.md)**；小包毫秒级零感（pkg-smoke fps≥60 门禁内含）。
- **门禁全绿**：回归 full **37/37**（36→37：+pkg-corrupt；bench-survivor **78≥65**；ctest 4/4）/ 单测 **35,903**（35,878+25 = 新断言恰数；绊线 35,800）/ 金回放三档 **mismatches=0** / bench-lights **141≥55** / bench-td-flow **0.040（multi）·0.031（single）ms ≤2ms**。

## 决策与发现

1. **哈希域 = files[] 文件集而非 assets[] 条目集**：manifest 资产行含 sprite 源（批⑥ LAT1 排除集——源 PNG 不入包但记账在），逐资产哈希会在包形态系统性缺文件；改按 packager 收件记账（g_written ⊆ data/）建 files[]，覆盖直拷/.meta/baked/bin/Fonts/project.lemon 全树。**exe/dylib/runtime 闭包不进 v1 校验域**（批文件 §0 登记：非恶意口径下二进制闭包损坏 = 起不来（响亮自然失败），资产损坏 = 静默坏画面才是本批阴面；且 200MB 级 CoreCLR 树与预算门冲突；扩展 = files[] 加行零 schema 改动）。
2. **svr-test 包 smoke FAIL 判既有**：零参 `--smoke --frames 900` 于 svr-test 包 RESULT FAIL（alive=1 visible=0——MainMenu 入口无战斗局，不满足 smoke 判据）；dev 形态同参同败（不经过校验分支）→ 与本批无关的判定语义面。**回归 pkg 链验证载体 = 夹具 game（pkg-smoke/saves/cwdtrap/corrupt 四步全绿）**，svr-test 非回归判据载体；smoke 判据对菜单入口项目的适配不属本批（未登记不阻塞——夹具链已覆盖出包判据）。
3. **manifest 双重坏法都响亮**：JSON 坏/files[] 缺 = present=false 红字拒启（不静默回退扫描——包形态无回退语义）；哈希列单独坏 = 对账必失配拒启。老包（无 files[]）装新运行时同拒启：v1 无真实用户包（批⓪ D9 口径），红字「重出包」自解释，不加兼容位。
4. **等长翻转走哈希面**：回归阴例保长度只翻字节（长度面/缺项面单测钉板不重复）；原字节备份还原 = 包体零残留（块外零 `${TMP}/pkg` 消费 + 复跑安全双保险）。

## 登记项（不阻塞，随批落账）

- 校验域边界（exe/runtime/ 闭包不进 v1）→ 批文件 §0；扩展触发 = 用户明示或批⑨ 走查实感。
- 预算门观察值与口径 → 09 §9（超 500ms = 降采样/提速再议，不做静默跳过）。
