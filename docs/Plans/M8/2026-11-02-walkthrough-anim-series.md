# M8 动画创作面真人走查清单（⑨–⑭ + ⑮a/c/d）

Status: 待执行（用户窗口）。走查通过 = M8 动画系列组合验收过 → M8 收口 → 08 §0 M8 行勾销。

> 覆盖：批⑨（工作台基座，已被⑩ 取代，只剩保存/校验管线）/ ⑩ 可视化图 / ⑪ any-state /
> ⑫ 帧事件 UI / ⑬ 事件注册表（a/b/c）/ ⑭ 样本·手册·模板 / ⑮a 终态 · ⑮c IsFinished · ⑮d 热改横幅。
> 依据：`docs/Manual/14-animation.md`（操作口径单一来源）+ 各批文件验收判据。
> 走查记录回写：`docs/DevLog/YYYY-MM-DD-acceptance-m8-anim-series.md`（格式照
> [批⑤ 验收记录](../../DevLog/2026-10-12-acceptance-m8-b5-walkthrough.md)）。

## 0. 准备（10 分钟）

- [x] **0.1 构建新鲜度已核（2026-11-02）**——C++ 最新改动 12:49 < 编辑器二进制 12:54；
      托管侧 `demo/svr-test/.lemon/bin/Game.dll` 13:12（与 SDK 源码 13:10 对齐）。
      **当前二进制可直接走查**，无需重编；若你中途改过代码再自行 `cmake --build --preset mac`。

- [ ] **0.2 备份工作树**——走查会改盘上资产（`.controller` 布局键、`.clip` 打点、
      `.tab` 注册表行），且 `demo/svr-test` 有一批未跟踪的走查残留资产。

      git status --short > /tmp/walkthrough-before.txt
      cp -r demo/svr-test /tmp/svr-test-backup

- [ ] **0.3 启动编辑器**（两条走查线各一次）

      build/mac/Editor/lemon-editor --project demo/svr-test

- [ ] **0.4 记录口径**——每项按 `通过 / 不通过 / 观察` 三态记；不通过项写清
      「操作 → 期望 → 实际 → 截图路径」，**不要**在走查中顺手改代码（改完现象就变了）。

### 0.5 走查前机器面体检（2026-11-02 已跑，五项全绿）

跑在 `demo/svr-test` 的临时副本上（54MB 拷贝，工作树零改动）。

| 项 | 结果 | 备注 |
|---|---|---|
| smoke-anim zh（141 帧） | ✅ OK | 首跑红在 `multiadd(count/order=NO)` = **文件对话框注入抖动族既有登记**；隔离复跑 **3/3 OK**，非回归 |
| smoke-anim en（141 帧） | ✅ OK | 全位 YES，含 `term(toggle/lint/clean)` |
| anytest 七断言 | ✅ **PASS (7/7)** | 含 ④ Attack 段中 any 中断、⑦ Death 终态驻留 |
| ani.scene（700 帧） | ✅ PASS | `errors=0`，play-roundtrip `byte-exact=YES` |
| smoke-template（3400 帧） | ✅ OK | `hitClip=YES kills=177`、flow 八位全 YES、`replay(stop/enter/menu2)=YES` |

**结论：机器面已全绿，走查只剩手感/观感项。** 下文 C1、C3.1、D0 已在体检中验过，
走查时可跳过或只复核一眼。完整输出：`/tmp/lemon-preflight-report.txt`。

---

## 1. 段 A：状态机工作台（⑩ + ⑪ + ⑮a）— 约 20 分钟

打开 `demo/svr-test/Assets/Controllers/Duelist.controller`（AssetBrowser 双击）。

盘面基线（走查前先对一眼，不符 = 资产被改过，不是缺陷）：
5 态 `Idle/Walk/Attack/Hit/Death`、8 条 transition（前两条 `from:"*"`）、
`terminal:["Death"]`、`editor.nodes` 六个坐标（含 `"*"`）。

### A1 画布基本盘

| # | 操作 | 预期 | □ |
|---|---|---|---|
| A1.1 | 打开即见 | 5 个状态节点 + 1 个「任意」节点 + 8 条直线边；节点带名称，入口节点（Idle）左上「入口」徽标 | |
| A1.2 | 中键拖动 / 空格+左键拖动 | 画布平移，节点跟随，不选中任何东西 | |
| A1.3 | 滚轮缩放 | 以光标为锚点缩放；文字用 `size*zoom` 绘制，放大不糊（矢量线恒清晰） | |
| A1.4 | 按 `F` | 全图适配入界（含 Any 节点） | |
| A1.5 | 拖 `Idle` 节点松手 | 节点吸附 8px 网格；`Ctrl+S` 保存后**重开该档**，位置保持 | |
| A1.6 | 拖过节点后再按 F 再拖回 | 不自动重排（手动位置即固定，无「整理」按钮） | |

### A2 连线与撤销

| # | 操作 | 预期 | □ |
|---|---|---|---|
| A2.1 | hover 节点 → 四边中点出现 4 个圆点 → 从右缘圆点拖到 `Death` | 拖拽中显示幽灵线；松手建边成功（transitions +1） | |
| A2.2 | 在把手上**单击**（位移 < 6px 就松） | 不建边，会话取消（防误触） | |
| A2.3 | 拖线落到**源节点自身** | 取消，不产生自环（from==to 三处入口全拒） | |
| A2.4 | 选中一条边（点到直线 6px 内）→ `Del` | 边删除；级联只删这一条 | |
| A2.5 | `Ctrl+Z` → `Ctrl+Shift+Z`（或 `Ctrl+Y`） | 建边/删边/拖动各按「一次操作一步」回滚与重做 | |
| A2.6 | A→B 与 B→A 并存时看走线 | 两条**平行线**各偏一侧，箭头在各自直线中点、指向目标；不重叠、不从节点底下穿过 | |

### A3 检查器（右栏）

| # | 操作 | 预期 | □ |
|---|---|---|---|
| A3.1 | 点画布空白 | 右栏显示参数表（speed/attack/hit/death 四条，带类型） | |
| A3.2 | 选中 `Idle→Walk` 边 | 条件 = `speed > 0.1`；可见「同源第 1 条 / 共 2 条」求值序 | |
| A3.3 | 选中 `Attack→Idle` 边 | 条件 = 段末（exitTime），无参数条件 | |
| A3.4 | 改某条边的目标下拉 | 列表过滤源自身（选不到 from 自己） | |
| A3.5 | 选中 `Hit` 节点 | 显示名称/入口/终态/出边汇总 | |

### A4 Any 节点与终态

| # | 操作 | 预期 | □ |
|---|---|---|---|
| A4.1 | 看 Any 节点 | 左上/图空间固定位，与 `editor.nodes["*"]` 一致；连出两条边（→Death、→Hit） | |
| A4.2 | 拖 Any 节点 | 可拖、8px 吸附、`Ctrl+S` 后位置持久（写 `"*"` 键）；**拖完仍能继续拖/点/右键**（历史死区回归项） | |
| A4.3 | 右键 Any | 「新建出边」+「删除任意节点（清空 N 条全局边）」；节点本体不消失 | |
| A4.4 | 看 `Death` 节点 | 双圈 + 「终」角标（⑮a 终态标记） | |
| A4.5 | 给 `Death` 挂一条条件出边 | 出现黄字「终态出边将打断驻留语义」（复活流合法，确认即略） | |

### A5 保存门禁（故意造错）

| # | 操作 | 预期 | □ |
|---|---|---|---|
| A5.1 | 用文本编辑器把某条边的条件改成不存在的参数名（`"param": "nope"`）→ 重开该档 → `Ctrl+S` | 保存被拦，提示点名 `nope` 与所属边；**盘上文件保持原样**（不写坏档） | |
| A5.2 | 再把某条边改成既无 `when` 也无 `"on":"exitTime"` → 重开 → `Ctrl+S` | 同样被拦并点名「空条件且非段末」 | |
| A5.3 | 关掉重开（丢弃坏内存态）→ 正常拖一个节点 → `Ctrl+S` | 三道门禁（序列化 → roundtrip 回读等值 → 原子落盘）全过，无提示 | |
| A5.4 | 保存后重开档 | 布局、边、条件、终态逐项还原；选择态清空、撤销栈清空（B3 修复口径） | |

### A6 Play 态只读与高亮

| # | 操作 | 预期 | □ |
|---|---|---|---|
| A6.1 | 打开 `Scenes/anytest.scene` → 点 Play → 回到工作台 | 画布**只读**（不能拖/连/删），当前状态节点黄框实时高亮 | |
| A6.2 | Play 中拖画布/缩放 | 相机可动（B2 修复：Play 只读域不得冻结相机） | |
| A6.3 | 选中场景里怪物实体 → Inspector「动画参数」 | 具名行 = 名字 + 类型 + **实时值**；float 可拖、bool 可勾、trigger 有「激发」按钮 | |
| A6.4 | 拖 speed / 点 attack 激发 | 高亮随之切 Walk / Attack（图下一 tick 消费） | |
| A6.5 | 编辑态（未 Play）看同一区域 | 只读显示控制器默认值，不可改 | |

---

## 2. 段 B：帧事件（⑫ + ⑬a/b/c）— 约 20 分钟

### B1 已有打点回读

| # | 操作 | 预期 | □ |
|---|---|---|---|
| B1.1 | 双击 `Assets/Animations/Monster01/Attack.clip` | 胶片带第 6 帧右上角有**旗点**；预览条下方事件行有 chip `6·attack-hit ×`（数字 id 灰显副位） | |
| B1.2 | 按 Space 预览播放 | 游标扫过第 6 帧时旗点提亮（命中反馈） | |
| B1.3 | 点 chip | 跳选到第 6 帧，该 chip 高亮 | |
| B1.4 | hover chip | tooltip 显示名字 + id + 载荷（`val=7`） | |

### B2 打点与注册表

| # | 操作 | 预期 | □ |
|---|---|---|---|
| B2.1 | 右键任意帧格 →「添加帧事件…」 | 模态：帧号 + **事件名下拉**（项形如 `attack-hit（#1）`）+ 附带数值复选 | |
| B2.2 | 下拉里点「新建事件…」→ 输入 `walk-step` | 建行即写 `Assets/Tables/anim-events.tab`（id = 当前最大 +1）；下拉立刻含新项 | |
| B2.3 | 用 `walk-step` 打一个点，附带数值勾上填 `2.5` | 保存成功；重开 clip，打点与 val 都在（`.clip` 里 `"val": 2.5`） | |
| B2.4 | 同一帧再打**同一事件** | 拒绝 + 提示（运行时会双发，编辑面堵） | |
| B2.5 | 打点用未注册 id（手改档成 `id: 99` 后重开） | 红 badge `#99（未命名）`；可保存、可播（不拦，warn 哲学） | |

### B3 事件随帧走（⑫ 五路径）

| # | 操作 | 预期 | □ |
|---|---|---|---|
| B3.1 | 在第 6 帧**之前**插入一帧 | 事件从 6 移到 7（跟着内容走，不是跟着下标） | |
| B3.2 | 删掉带事件的那一帧 | 事件一起删（不残留到邻居帧） | |
| B3.3 | 相邻两帧 `Ctrl+←/→` 换位 | 两帧的事件集合互换 | |
| B3.4 | `Ctrl+D` 复制帧 | 事件**不随复制**（留在原帧） | |
| B3.5 | 保存后重开 | 事件帧号与档面一致（升序、无重复） | |

### B4 反向 lint 三件

| # | 操作 | 预期 | □ |
|---|---|---|---|
| B4.1 | 项目里存在未注册打点（B2.5 造的 `id:99`） | Animation 面板黄字条点名「打点未注册」+ 哪个 clip 哪一帧 | |
| B4.2 | 注册表里有名字但全项目无人订阅（`walk-step` 就是） | 黄字/info 提示「无订阅者」（空订阅者门） | |
| B4.3 | 订阅了但全项目无打点 | info 级「死订阅」提示 | |
| B4.4 | 清掉 B2.5 的非法打点 → 重开面板 | 黄字条消失（缓存戳随注册表/DB 签名失效） | |

> B4 三条是「配置漂移看得见」的验收点，允许有噪音，但**不能一条都不出**。

---

## 3. 段 C：运行时语义（⑪ + ⑬ + ⑮a/c）— 约 15 分钟

### C1 anytest 无头探针（✅ 体检已过，可跳过）

    build/mac/Editor/lemon-editor --project demo/svr-test \
      --scene demo/svr-test/Scenes/anytest.scene \
      --smoke --play --frames 800 --no-reopen

- [x] **C1.1** ✅ 2026-11-02 体检已验：`[anytest] any-state 运行时验收 => PASS (7/7)`，七断言逐条 PASS：
      ① 入口 = Idle ② speed=5→Walk ③ attack→Attack ④ **Attack 段中 hit→Hit（any 边全局中断，
      核心）** ⑤ Hit 段末→Idle ⑥ death→Death ⑦ **Death 中再发 hit 仍驻留 Death（⑮a 终态）**。
- [x] **C1.2** ✅ 存档键 `anytest.verdict` 为 PASS。
- [ ] **C1.3** 零脚本红字（「类型未注册（跳过）」= 失败，不是警告）。

### C2 肉眼跑一圈（同场景，交互 Play）

- [ ] **C2.1** 怪物自动走完一整圈：待机 → 行走 → 攻击 →（段中）受击 → 段末回待机 → 死亡。
- [ ] **C2.2** 探针跑完（Console 打出 7/7）后，选中该实体在 Inspector「动画参数」里点
      `hit` 的「激发」→ **仍停在 Death**（终态生效，any→Hit 不命中）。
      这是 ⑮a 的核心观感点——若死亡后被切成 Hit，就是终态没生效。

### C3 ani.scene 双怪对决（帧事件真实消费者）

    build/mac/Editor/lemon-editor --project demo/svr-test \
      --scene demo/svr-test/Scenes/ani.scene --smoke --play --frames 700 --no-reopen

- [x] **C3.1** ✅ 2026-11-02 体检已验：700 帧 PASS、`errors=0`、play-roundtrip `byte-exact=YES`。
- [ ] **C3.2** 交互 Play 下看出伤时机与攻击动画第 6 帧对齐（不是开局即掉血、不是动画播完才掉）。
- [ ] **C3.3** `DuelBehaviour` 已切到 msg 重载 `OnFrame("attack-hit", m => Strike())`——载荷 `P1`
      在手但**不读**，所以伤害数值不随 `val=7` 变化（行为零漂移是设计，不是缺陷）。
- [ ] **C3.4** 攻击段被打断（受击）时，第 6 帧的伤害**不出**——帧事件只在 Attack 段播放中触发。

### C4 IsFinished 三态（⑮c，脚本域，看行为即可）

- [ ] **C4.1** 非 loop 段（Attack/Hit）播完钳末帧后 `IsPlaying` 仍 true、`IsFinished` 转 true。
- [ ] **C4.2** loop 段（Idle/Walk）`IsFinished` 恒 false。
- [ ] **C4.3** `Anim.Play` 切段后 `IsFinished` 归零。

> C4 若没有现成消费者脚本，可跳过（单测已钉），不算不通过。

---

## 4. 段 D：模板去 GUID（⑭）— 约 15 分钟

- [x] **D0** ✅ 2026-11-02 体检已验：`--smoke-template --frames 3400 --no-reopen` => OK
      （`hitClip=YES`、`kills=177`、flow 八位全 YES、`replay(stop/enter/menu2)=YES`、
      `second-project ids identical=OK`）。
- [ ] **D1** 生成一份干净模板到临时目录：

      build/mac/Editor/lemon-editor --gen-vs-template /tmp/vs-walkthrough

- [ ] **D2** 用编辑器打开 `/tmp/vs-walkthrough`，跑主菜单 → `R` 开局 → 打怪。
      mob 受击要出 hit 段动画（= `.ani` 段名解析生效，不是 clip 硬编码）。
- [x] **D3** ✅ 2026-11-02 静态已核：`PlayerCombat.cs` 里 `Anim.ClipId` **零命中**；
      动画播放是 `Anim.Play(victim, "hit", false)` / `Anim.Queue(victim, "walk")` 段名形态。
      ⚠ 该文件里仍会有 `kGemPrefab`/`kSfx*` 的十六进制常量——那是**非动画资产**
      （prefab/音频），b14 明确维持占位符机制，**不算缺陷**。
- [ ] **D4** `Mob.prefab` 上 `AnimGraph` 的 setGuid = `mob.ani`（controller 为 0 = 纯按名模式）。
- [ ] **D5** 死亡 → 结算 → `R` 重开 / `Esc` 回菜单，全链无红字。

---

## 5. 段 E：Play 态热改横幅（⑮d）— 约 5 分钟

- [ ] **E1** 进 Play，打开 AnimController 工作台（`Duelist.controller`）。
- [ ] **E2** 在**编辑器外**改这个 `.controller`——建议只拖一个 `editor.nodes` 坐标后保存
      （改参数名会把图改坏，别拿它试）；也可改 `.clip` / `.ani`，同属动画族。
- [ ] **E3** 500ms 内：Console 出一条 info；工作台顶部出现红字横幅
      「已在磁盘上被修改——当局不生效，退 Play 后再进 Play 生效」。
- [ ] **E4** 当局行为不变（快照语义：跑的还是进 Play 那一刻的图）。
- [ ] **E5** 退 Play → 横幅消失；再进 Play → 新档生效。
- [ ] **E6** 非 Play 态改同一文件 → **零提示**（不打扰编辑）。

---

## 6. 判定

**通过线**：段 A–E 的 P0 项全过。

- P0（阻塞 M8 收口）**19 项，其中 3 项已由体检/静态核销（✅ C1.1 / C3.1 / D3），
  剩 16 项需你亲手点**：A1.1 / A1.5 / A2.1 / A2.5 / A3.2 / A4.1 / A4.4 / A5.3 / A6.1 /
  A6.3 / B1.1 / B2.1 / B2.3 / B3.1 / C2.2 / E3
- P1（可登记后修）：A1.3 文字清晰度、A3.4、B4 三条 lint 的措辞、C4、E6

**缺陷记录格式**（写进验收 DevLog）：

    | # | 段 | 操作 | 期望 | 实际 | 级别 | 截图 |
    |---|----|------|------|------|------|------|

### 已知非缺陷（勿误报）

| 现象 | 说明 |
|---|---|
| 某角色 Console 红字「集内无段 'X'」一次 | 该 `.ani` 有意缺绑，warn-once，保持当前画面 |
| Play 中改 `.controller` 后画面不更新 | 快照语义是确定性根基，⑮d 只提示不热更 |
| 工作台 `Ctrl+Z` 不影响场景结构 Undo | 面板本地栈与场景轨 Undo 未互通（已登记，不阻塞） |
| 拖节点后 `Ctrl+S` 才落盘 | 布局键随档保存，非实时写盘 |
| 旧档裸 id 打点仍能存 | 渐进采用口径：不迁移不重写，显示层兜住 |
| 生成模板时实体 guid 漂移 | 既有先例（非 Flow 实体），diff 别当回归 |
| 模板脚本里还有 `kGemPrefab`/`kSfx*` 的 hex GUID | 非动画资产（prefab/音频），b14 明确维持占位符机制；只有**动画 clip** 去 GUID 化了 |
| 走查后 `demo/svr-test` 多出 `anim-*.clip` / `pick*.png` | 既有未跟踪残留，非本次产生 |

---

## 7. 走查后动作

1. 写 `docs/DevLog/YYYY-MM-DD-acceptance-m8-anim-series.md`（照批⑤ 格式：事件 / 逐项结论 /
   过程期实报缺陷与修复 commit / 意义）。
2. 勾销 `docs/EngineDesign/08-Development-Roadmap.md` §0 **M8 行**。
3. 批⑦ 文档站 D 组收官（gate = 批⑥ mac 侧 + 本次走查）→ M8 段收官 DevLog。
4. 清理走查产物：`git status` 对照 `/tmp/walkthrough-before.txt`，新增的临时 clip/截图
   按需入库或丢弃；`.controller` 若只动了布局，确认是否要提交。
5. 更新 `WIP.md`：M8 收口 → 下一步 = M8.5 批②。
