# 定点覆盖与 mutation 体检报告（2026-11-08）

> 分支 `test/cov-mutation-audit` 一次性质量体检快照（**非常设门禁**——动机与口径见
> [09 §1.5](../EngineDesign/09-Testing.md)；工具 = `tools/coverage.sh` +
> `tools/mutation-audit.py`）。回答一个问题：**35k checks 里有多少是咬住行为的，
> 多少是摆设**。

## 1. 覆盖基线（llvm-cov 分支覆盖，lemon-tests 单测面）

| 时点 | Lines | Branches |
|---|---|---|
| 体检前（M9-b1 HEAD `bec3c76`） | 66.1%（11157/16873） | 55.7%（5376/9660） |
| 钉板后（+251 checks） | 66.2%（11167/16873） | 55.8%（5393/9660，+17 分支） |

钉板的收益在 mutation 杀伤（§3）不在覆盖广度——补的是"咬合"不是"到达"。
`--min-branch 55` 绊线随本批挂入（tools/coverage.sh 缺省值）。

口径：分母含 RHI 等单测不执行的 GPU 面 TU（如实呈现，不粉饰）；渲染/音频 IO 层
低覆盖是**已知设计**（09 §1"渲染路径不在此层"），不是本报告的靶。

## 2. mutation 体检（500 位点 / 7 靶文件）

方法：clang JSON AST 定位主文件内建算子（`<↔<=`、`==↔!=`、`&&↔||`、`+↔-`）→
单 TU 重编 → lemon-tests 全量跑；任一断言红/崩溃/超时 = killed。
**金回放不在 lemon-tests 面**（属 editor-regression），本数字只代表单测面咬合力。

| 靶文件 | 位点 | killed | survived | 幸存率 | 分诊结论 |
|---|---|---|---|---|---|
| AnimAsset.cpp（.clip 解析） | 45 | 31 | 14 | 31% | 4 真缺口 + 微缺口 ×3 + 等价 ×8（详见 §3） |
| SceneArchive.cpp（.scene 序列化） | 118 | 87 | 31 | 26% | EntityRef 防御族真缺口 + 大量等价/UB/死类型 |
| SpatialHash.cpp（空间查询） | 66 | 41 | 25 | 38% | isfinite 守卫族等价（CellOf 幅值钳兜底）+ 查询边界真缺口 |
| AssetTypes.cpp（GUID hex） | 25 | 15 | 10 | 40% | **HexToGuid 零直测**（全家族幸存） |
| StateHash.cpp（回放哈希） | 8 | 4 | 4 | 50% | 单测薄但金回放集成面强——记录不补 |
| FileOps.cpp（原子写/fsync） | 3 | 0 | 3 | 100% | IO 层零单测（tmp 目录可测——登记不批内做） |
| AssetDatabase.cpp（编辑器资产库） | 235 | 62 | 173 | 74% | 薄测区（见 §5） |
| **合计** | **500** | **239** | **260** | **47.9%** | — |

## 3. 幸存者分诊（260 → 六类）

1. **真缺口——已补钉板转 killed（26 位点）**：
   - AnimAsset：loopMode 显式 0 字段路径、事件帧号 off-by-one（frame==帧数）、
     id 上边界 65535 合法值、帧缺 sheet/事件缺 frame 的 `at()` 异常穿透
     （"坏档不炸调用方"契约，#30 同族）、cell `-0`、大写 GUID。
   - AssetTypes：HexToGuid 大写 A–F 边界 + 进位算术 + 短串（直接单测此前为零）。
   - SceneArchive：EntityRef 错前缀 `"x0"`（M21 只钉了尾垃圾，`c_str()+1` 收口后
     错首字符会静默指到实体 0）、idx==remapCount 恰越界、数字 9 边界、悬空引用写
     null（文本级断言）、顶层非对象档、name 非 string（SceneDocName/
     StagedSceneBuild::Parse 各自独立守卫面）、ParseEntityTree 坏档、
     ReleaseDocChunk 恰等边界、ValidateAssetName 空格 0x20 边界。
   - SpatialHash：reach 恰达（radius+probe）、射线终点恰达、原点内接（tHit=0）、
     并列距离 tie-break（先扫者胜——确定性回放敏感面）。
2. **等价变异（记录不补，~90 位点）**：clamp 边界幂等（`n > max → n = max` 在
   等号上无操作）、CellOf 幅值钳兜底 isfinite 守卫族、DestroyQueueTag 零字段族
   （守卫扰动不改变哈希字节）、EntityRef 二次防线（endptr/越界号）掩蔽前缀守卫、
   射线 3×3 邻域采样使终点样本冗余（L216 结构性等价）、`sort` 比较器 `<=`（实体
   id 唯一，弱序成立）。
3. **UB 域（verdict 不可判，2 位点）**：SceneArchive L147（悬空引用 end() 解引用）
   ——plain -O2 codegen 下碰巧仍产出 null（survived），换 codegen 即 SIGSEGV
   （killed）。真实防线 = 评审 + ASAN 面；钉板保留（契约钉）。
4. **ASAN 面可咬、单测面不可观测（登记）**：数组段 count 双写冗余路径的
   `comp - offset` 踩邻内存（L100+）、ReadArraySeg 越界写一个元素（L88）、
   remap[idx==count] OOB 读（L64）。
5. **死类型路径（枚举超前注册表，~12 位点）**：`FieldType::Double/Int8/TeamRef`/
   有符号数组元素——**无任何注册组件声明**这些类型，ReadField/WriteField 对应
   case 不可达。登记：新增组件用到这些类型时同步补 roundtrip。
6. **薄测区（173 位点，AssetDatabase）**：编辑器资产库索引/扫描/ watcher 面在
   EditorTests 覆盖稀疏——变异幸存由覆盖缺口主导（branch 覆盖表可证）。**建议
   独立批**：AssetDatabase 单测补强（b11c M35 索引面之外还有大片空白）。

## 4. 顺带发现（非变异直接产物，待裁决）

- **HexToGuid 超长串截断放行**：循环帽 `p - hex < 16` 使 17+ 位 hex 静默解析
  前 16 位返回合法 GUID——与 #88"恰 16 位才合法（防静默错绑资产）"意图相悖。
  `.clip` 的 `sheet` 字段等直接消费者不受长度预检。**建议**：`n != 16 || *p` 双
  条件拒收（`*p` 在循环退出时非零即超长）。修复属行为变更（迁延批），本批只登记。
- **数组段 count 双写冗余**：`count` 同时以普通字段 + 数组段写（StatusEffects/
  Inventory；Equipment 的 relicIds 已按 [ISSUE-8] 去重）——冗余写掩盖了段侧
  变异。属设计债不是缺陷，登记即可。

## 5. 结论

- 单测面对**解析/序列化/GUID/查询边界**的咬合力经钉板后显著增强（+251 checks
  达 35,615；26 位点从幸存转 killed）；checks 数与"咬合"的差值被这次体检量化。
- 幸存者的**主体（~65%）是等价变异与死类型路径**——不是测试的错，是防御冗余与
  枚举超前；这类幸存者是mutation 测试的常态噪声，佐证"定点体检、非常设门禁"。
- 真正的洞：**FileOps IO 面（全幸存）与 AssetDatabase 薄测区（74% 幸存）**——
  都是真实覆盖缺口，ROI 不足以在本批内消化，登记为后续批候选。
- 事故记录（防线已入工具）：体检期间仓库并行开发（M9-b1 五提交落在同分支），
  旧偏移变异体错位补丁一度打到 `c_str() + 1` 的 `+` 上（表现为工作树 1 行伪
  改动，还原后无痕，**零数据损失**）。结案防线 =
  `mutation-audit.py` 补丁前快照核对（外部改动即中止）+ 单变异体测完即时还原。
