# M8.5 评审批⑮：测试与构建工具链（中 #36–41 / 低 #92–103）

- 日期：2026-11-04
- 状态：机器面收口（**M8.5 评审修复排期最后一批**——批⑧–⑮ 共 97 条全勾销）
- 批文件：[2026-11-04-b15-tests-build-toolchain.md](../Plans/M8.5/2026-11-04-b15-tests-build-toolchain.md)
- 输入：[2026-11-03 全面评审报告](../Reports/2026-11-03-m85-code-review.md) §三
  #36–41·92–103（[总排期](../Plans/M8.5/2026-11-03-m85-review-remediation-schedule.md) 批⑮ 节）

## 改了什么

**测试本体（引擎零改动，断言面 densify）**——#36 DestroyQueueTag 旧档防御用例
的 tag 从实体级兄弟键移入 `components`（= 写侧历史真实形态，守卫真正被跑到）+
`Has<Transform2D>` 对照组；#37 冲击波满员顶替方向钉板（`WavesSnapshot` 断言面
全仓首用：0.2 出队/其余保序/新波落末槽）；#38 script 行块解码边界前置（6 处
`rp+need<=end` ×2 行）+ `CapStr` 越界改硬失败早退（原返回 "" = OOB 读不可见）；
#39 行为类型表改走 `g_sh.BehaviourTypeNames()`（零初始化 + 容量自动重拉）；#93
批键布局断言落真实 Extract 产物（原三组手写常量恒真）；#94 稳定排序夹具改等键
形态（原 100 键全异 = 性质不可触发）——主等键段 + 3 个 order 组全部钉住
「等键段内 id 单调不降」；#95 注释半高 [80,120]/[20,60]；#96 `|| true` 死断言
换 autosave 阴性对照；#97 删 shadowing；#98 消息 4→5 bytes；#92 checks 下限
绊线（TestMain，35,000/无编辑器域 25,000，随批上调）。

**冒烟/基准**——#40 bench-survivor·lit 帧下限 600→**700**（directorOk 需第 3 波
t=11s=660 帧，原按 CLI 最小值跑必 FAIL）+ 报错文案 + EditorAppBench 判据处补注
+ b6 计划门禁清单补 director 项（原文漏列）；与 bench 门禁重锚拍板正交。

**回归/打包/手册**——#41 hidpi 步去子 shell（`env -u` 套编辑器命令——env 不能跑
shell 函数，grep_step 须留母 shell 计数），pass/fail 与退出码同层累计，汇总含
本步 = 全绿 **29/29**；#99 PeImports descriptor 链超限置 err（`terminated`
旗标，文件头「超限 = 坏档」口径补齐）+ selftest 阴例 ⑧（名串放链外防误走旧
错误路径——⑥ 注释同款纪律，**撤防验证实跑**：摘检查 → ⑧ 红，恢复 → 绿）；
#100 packager 剪除清单补 Host.runtimeconfig.json；#101 GROUPS 正则互斥
（`/^1[0-35-9]-/`）+ 重组检查（一页多组 = err）；#102 页内锚点校验
（pendingAnchors 解析期记账 + 全页 heading id 集就绪后统一判——前向引用安全）
+ 修 05-scripting.md 死锚；#103 围栏 lang escapeHtml + **href/src 同病一并收口**
（外链/锚点/repo-link/img src 全转义）。

**顺手收（批⑭ 候选登记）**——script-chain smoke 入 retry 名单（09 §9 抖动口径，
批⑭ 门禁实报 overlay-visible 与 smoke-drag/ui 同谱系）。

## 门禁

- 构建 ✅ 零警告；ctest 4/4：engine-tests **35,364**（**+100，A/B stash 实测**；
  探针按域分解 = Renderer +99 / PostFx +1 / 其余八域逐位零扰动；**过新绊线
  35,000**）/ script-tests **2,063**（+14）/ pkg-pe-selftest OK（⑧ 阴例 +
  撤防双跑）。
- build-manual 实跑 ✅：14 页零错误；侧栏 14-animation 单列；死锚修复落产物；
  lang/href/src 转义生效。
- 回归 full ✅ **29/29**（hidpi 首次进汇总；script-chain retry 后全绿；bench
  fps=87 在门禁内）。
- #100 直证：出包 runtime/ 无 Host.* 残留。
- 过程记录：#92 分解与 #94 等键组计数各用一轮临时 printf 插桩定位（诊断性，
  定位后撤除重建复验）；回归 full 跑在探针版 lemon-tests 上（仅日志行差），
  移除后 ctest 复跑绿。

## 收口对账（总排期 §末 完工判据）

- 回归 full 29/29 ✅（本批起 hidpi 计数修复 = 汇总口径即 29）
- ctest 4/4 ✅；script-tests 全绿且较 2,049 净增（2,063）✅
- 金回放三档零重录 ✅（批⑭ 实跑；本批引擎零改动）
- ADR-020/04/Manual 文档与代码零漂移 ✅（本批 Manual 仅修一处死锚）
- 评审报告 103 条：6 高危（批⑦）+ 97 中低（批⑧–⑮）逐条勾销 ✅
