# M8.5 评审批⑮ 测试与构建工具链（18 条，引擎零改动收尾批）

Status: closed（2026-11-04 机器面收口；条目号 =
[评审报告](../../Reports/2026-11-03-m85-code-review.md) §三 编号；排期见
[总排期](./2026-11-03-m85-review-remediation-schedule.md) 批⑮ 节）

> 范围：中 #36·37·38·39·40·41 / 低 #92–103。引擎内核零改动（#40 = 编辑器 CLI
> 校验面；#41 = 回归脚本本体——**实跑 full 验证**）。
> 门禁：ctest（checks 净增 + 过新绊线）/ build-manual 实跑验站点 / pkg-smoke /
> 回归 full 29/29。
> [DevLog](../../DevLog/2026-11-04-m85-b15-tests-build-toolchain.md)。

## 逐条清单（全部勾销）

| # | 条目 | 落法 | 状态 |
|---|---|---|---|
| 36 | 「旧档 DestroyQueueTag 拒读」用例 tag 挂实体级兄弟键——守卫在 components 内部，用例恒真 | 夹具 tag 移入 `components`（= 写侧历史真实形态）+ 对照组断言 `Has<Transform2D>`（证实体被读到、只拒 tag 不拒邻居）——:241 守卫真正被跑到 | ✅ |
| 37 | 冲击波满员顶替只断言数量，「第 5 波顶替最老（FIFO）」零覆盖 | `WavesSnapshot` 断言面首用：`wv[0].center.x==0.4 && wv[3].center==(0.5,0.8)`——钉住 0.2 出队、其余保序、新波落末槽（顶掉最新即红） | ✅ |
| 38 | script 行块解码长度直读直拷零边界；CapStr 越界返回 "" 指向 1 字节字面量 | `end` 前置 + 循环内每读长度先 `Expect(rp+need<=end)`（6 处×2 行 = +12）；`CapStr` 越界改 `Expect(false)` 早退——编码回退 = 可读 FAIL 而非 OOB | ✅ |
| 39 | 行为类型表未零初始化栈缓冲 + 先 strtok 后判返回值 | 改走 `g_sh.BehaviourTypeNames()`（零初始化 vector + 容量自动重拉，同文件 2496 行既有范式）；导出解析断言保留 | ✅ |
| 40 | bench-survivor 帧下限 600 与 directorOk（第 3 波 t=11s=660 帧）自相矛盾 | 两个 bench 模式下限 **600→700** + 报错文案改（预热 + 导演第 3 波 660 帧 + 余量）+ EditorAppBench 两判据处补注 + **b6 计划门禁清单补 director 项**（原文漏列）；bench 门禁重锚拍板正交不动 | ✅ |
| 41 | hidpi 步包 ( unset ) 子 shell——pass/fail 与退出码丢在子 shell，「FAIL 但门禁绿」 | 去子 shell：`grep_step … env -u LEMON_NO_HIGHDPI "${EDITOR}" …`（env -u 套编辑器命令——env 不能跑 shell 函数，grep_step 须留母 shell 计数）；汇总含本步 = 全绿 **29/29** | ✅ |
| 92 | g_checks 只打印不校验——「删断言」类静默回归零拦截 | TestMain 收尾加下限绊线 `kChecksFloor`（LEMON_EDITOR_CORE 35,000 / 关 25,000）——低于即 FAIL exit 1；阈值随批上调（防大幅缩水非逐位钉死）；CMakeLists 过期注释（34,346 硬门）同步改 | ✅ |
| 93 | TestBatchKey 布局断言全对手写常量 = 恒真 | 布局断言落真实 Extract 产物：双 layer 双 order renderable → packet sortKey 比较 + 顶层字节 = layer（Renderable.cpp 装配式）；同批键（5/9 同 tier=16 同槽）order 占先 | ✅ |
| 94 | TestSortStability 100 键全异——「稳定」不可触发、id 只写不读 | 夹具改 70 全等键 + 30 异键；等键段内 `id` 单调不降断言（非稳定 sort 换入即红）+ 首元素 id==0；计数净增（99→169 checks） | ✅ |
| 95 | F18 剔除用例注释半高写错一倍（y∈[90,110]/[30,50]） | 注释改 y∈[80,120]/[20,60]（halfH=20）+ 点明锚点/渲染位关键数 | ✅ |
| 96 | `Expect(… \|\| true)` 恒真死断言 | 删除 → 换阴性对照：到点前 autosave 文件不存在（原只覆盖「到点后写」阳性侧）；`ctx.dirty=true` 显式喂入钉「dirty 且未到 interval 仍不写」 | ✅ |
| 97 | AudioTests 内层重声明 `center` 遮蔽函数作用域同名常量 | 删内层声明复用外层（注释记批⑮） | ✅ |
| 98 | 失败消息字节数写错（写 4 实际 5） | 消息改 "(5 bytes + fnv)" + 行尾注记 | ✅ |
| 99 | PeImports descriptor 链 512 项未见终项静默返回部分表 | `terminated` 旗标：正常 break 置位，耗尽未终项 → err 置位返回 {}（文件头「超限 = 坏档」口径补齐）；**selftest 补阴例 ⑧**（512 真项占满链、名串放链外防误走旧错误路径——⑥ 注释同款纪律；**撤防验证实跑**：摘 terminated 检查 → ⑧ 红，恢复 → 绿） | ✅ |
| 100 | packager 剪除清单漏 Host.runtimeconfig.json（/runtime 全豁免对账永不报） | 剪除列表补 "Host.runtimeconfig.json"（副本已留 Lemon.Entry.runtimeconfig.json） | ✅ |
| 101 | GROUPS 正则重叠：14-animation 侧栏列两遍 | 系统与发布组改 `/^1[0-35-9]-/` + sidebarHtml 加**重组检查**（一页命中多组 = err，原只查漏组）——负例复算实正 | ✅ |
| 102 | 站内死链校验放行 `#` 锚点——树上有一例死锚 | `pendingAnchors` 解析期记账 + 全页 heading id 集就绪后统一校验（前向引用安全）；05-scripting.md:187 锚点改实际 id `#脚本作者资产引用AssetRef` | ✅ |
| 103 | 围栏代码块 lang 未 escapeHtml 拼进 class（全文件唯一未转义插值点） | `class="lang-${escapeHtml(lang)}"`；**href/src 同病一并收口**（外链/锚点/repo-link/img src 全部 escapeHtml） | ✅ |

## 顺手收（批⑭ 候选登记）

- script-chain smoke 入 retry 名单（两次取优，09 §9 flake 口径）——批⑭ 门禁实报
  overlay-visible 与 smoke-drag/ui 同抖动谱系（GPU 争用下三计数归 0）。

## 验收记录（2026-11-04）

- 构建 ✅ 零警告 / ctest 4/4：engine-tests **35,364**（**+100，A/B stash 实测**
  35,264→35,364；探针按域分解 = RendererTests **+99**（TestBatchKey 真实产物
  断言换恒真 +2；TestSortStability 等键钉板面 99→196——主等键段 60 对之外，
  30 个异键恰成 3 个 10 元素等键组，各组稳定序一并被钉 = 断言密度超设计预期，
  全部正向）/ PostFxTests +1（#37 FIFO）；其余八域逐位零扰动）· **过新绊线
  35,000**（#92 生效首跑）/ script-tests **2,063**（+14 = #38 边界 12 + 其余
  断言面 2）/ pkg-pe-selftest OK（⑧ 阴例 + 撤防验证双跑）。
- build-manual 实跑 ✅：站点 14 页生成零错误；侧栏 14-animation 单列（重组检查
  生效，负例复算旧正则命中 2 组会被拦）；死锚修复（`#脚本作者资产引用AssetRef`
  落产物）+ lang/href/src 转义生效。
- 回归 full ✅ **29/29**（hidpi 步首次进汇总计数；script-chain retry 化后全绿；
  bench-survivor fps=87 在门禁内）。
- #100 直证：出包 runtime/ 仅 Lemon.Entry.runtimeconfig.json，无 Host.* 残留
  （prune 生效）。
- 过程记录（诊断性插桩已全部撤除）：#92 探针按域分解与 #94 等键组计数各用一轮
  临时 printf 定位，定位后移除并重建复验（35,364 复现）；回归 full 跑在探针版
  lemon-tests 上（探针 = 10 行日志，断言面逐位同）——移除后 ctest 4/4 复跑绿。

## 备注

- #40 与 bench-survivor 门禁重锚（用户拍板项）**解耦**：本批只修「CLI 最小合法
  值必 FAIL」的判据矛盾，76.5 门禁值不动。
- 本批为 M8.5 评审修复排期**最后一批**——批⑧–⑮ 共 97 条（中 35 + 低 62）全部
  勾销，完工判据（总排期 §末）随本批收口核对。
