# 2026-11-08 覆盖与 mutation 定点体检（test/cov-mutation-audit 分支）

## 事件

用户立项"有没有必要加 mutation 测试"→ 结论（对话拍板）：**不做常设门禁，做一次性
定点体检**；先补更便宜的分支覆盖度量（全仓库此前零覆盖度量）。本批落地：
① `tools/coverage.sh` + `mac-cov` preset + `LEMON_COVERAGE` 开关（llvm-cov 源级
分支覆盖，独立 build 目录，不进常规构建）；② `tools/mutation-audit.py`（AST 定位
算子变异 + 单 TU 重编 + lemon-tests 全量跑，判死口径 = 断言红/崩溃/超时）。
数字与分诊详见 [Reports 快照](../Reports/2026-11-08-mutation-audit.md)。

## 关键数字

- 覆盖基线：lines 66.1% / branches 55.7% → 钉板后 66.2% / 55.8%（钉板补"咬合"
  不补"广度"）；`--min-branch 55` 绊线挂入 coverage.sh。
- mutation：500 位点（7 靶文件），killed 239 / survived 260，kill-ratio 47.9%。
- 分诊：真缺口 26 位点已补钉板转 killed（+48 checks → 35,615，绊线上调 35,600）；
  等价变异 ~90（clamp 幂等/CellOf 兜底/防御冗余）；UB 域 2；ASAN 面 3；死类型
  ~12（Double/Int8/TeamRef 无注册组件）；薄测区 AssetDatabase 173（独立批候选）。
- 顺带发现待裁决：**HexToGuid 超长串（>16）截断放行前 16 位**，与 #88 意图相悖
  （建议 `n != 16 || *p` 双条件拒收，属行为变更迁延批）。

## 事故（结案铁律适用）

体检期间仓库并行开发（用户另一会话的 M9-b1 五提交落在同分支），旧偏移变异体错位
补丁一度打到 `SceneArchive.cpp` 的 `c_str() + 1` 的 `+` 上（工作树出现 1 行伪改动，
还原后无痕，**零数据损失**；排查曾误判为"用户未提交改动被冲"，后经提交历史比对
排除——`+ 1` 在基线提交中从未变过）。结案防线（已入 `mutation-audit.py`）：
补丁前快照核对（靶文件被外部修改即中止保护现场）+ 单变异体测完即时还原（曝光窗
从整轮缩到单个）。

## 教训

1. offset/line 类工具在并行开发的仓库上必须带"快照核对"守卫——mtime/内容双重
   变化会让字节补丁静默错位。
2. UB 域变异体（end() 解引用族）的 verdict 随 codegen 漂移（plain -O2 幸存、
   带 printf 崩溃）——此类位点人工改判"UB 不可判"，不进杀伤率结论。
3. checks 数（35,615）与"咬合"（26 位点转 killed 前后对照）是两个正交度量——
   本次体检第一次给出两者的差值。

## 后续候选（登记，不排期）

- FileOps IO 面 tmp 目录单测（本批全幸存，3/3）。
- AssetDatabase 薄测区补强（173 幸存，覆盖缺口主导）。
- HexToGuid 超长串拒收（待拍板，属行为变更）。
- ASAN 面钉板：数组段越界写 / remap OOB 读（单测面不可观测）。
