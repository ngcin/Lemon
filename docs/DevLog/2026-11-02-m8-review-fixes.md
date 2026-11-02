# M8 架构评审修复批（2026-11-02）

**触发**:[M8 架构评审收口报告](../Reports/2026-11-02-m8-architect-review.md)(44 条发现)复核与修复。复核结论:**F1–F14 逐条实读代码全部属实,无一误报;F15(光照域 OrderTierOf)维持复核推翻结论,未改**。

## 修复清单(按报告编号)

### High + gameplay 正确性(报告 §5.3 第 1/2 梯队)

| 编号 | 修复 | 防线 |
|---|---|---|
| **F1** (high) | `RemapClipEvents` 重建事件改为整体拷贝再覆盖 frame——插帧/删帧/换位/拖拽后保存不再静默丢 `val/hasVal` 载荷 | `TestClipEventRemap` 补载荷存留四断言(insert/delete/collapse/hasVal=false) |
| **F2** (medium) | 帧 0 边沿:引入 `kFrameNone`(0xFFFF)段起点哨兵——新实体默认值 + 四条切段路径(引擎换段队列/图播种/图切换/SDK `Anim.Play` C# 侧写 `CurFrame=ushort.MaxValue`)统一置位,新段帧 0 打点必发 | `TestAnimEventFrameZeroAndSkip` ①②(真 AnimatorSystem) |
| **F3** (medium) | 跳帧补发:分发判据从「落点帧==上帧」升级为区间——哨兵→`[0,f]` 全发;正常推进 `(prev,f]`;loop 回绕取并集 `(prev,n)∪[0,f]`;pingpong 折返取 `(min,max)∪{落点}`(两方向收敛同判);`payload[0]` 改为事件所在帧号 | 同测试 ③④⑤(跳帧/回绕/pingpong 折返) |
| **F4** (medium) | Blob24 写出侧 `strnlen(·,24)` 钳制(读侧 `CopyTag24` 已界内)——C# `fixed byte[24]` 整写满载不再存档期越界读 | `TestSceneArchiveBlob24FullWrite`(满 24 字节 tag 往返) |

**行为变更声明(F2/F3)**:`curFrame` 语义扩为「0xFFFF=未进帧」(入档入哈希字段,新建实体默认值 0→0xFFFF);帧事件从边沿信号升级为区间补发。金回放三档(sim-st/sim-mt/script)实测 **mismatches=0 零重录**——基准场零 Animator2D 实例,哨兵不入哈希流。

### 编辑器守卫族(第 3 梯队)

| 编号 | 修复 |
|---|---|
| **F5** | 拖线会话块首加 ro 清场——Play 态待点会话不再穿透建边 |
| **F6** | 待点会话画布外左键取消(B5 收口);`DeleteState` 补偿 `edgeDragFrom_`(==源清/>源前缩) |
| **F7** | 末态守卫:`DeleteState` 拦最后一个状态(函数双判),右键菜单+检查器删钮禁用+tooltip(新 i18n 键 `animctrl.ctx.delete_state_last_tip` 双语) |
| **F8** | 事件 chips 右键菜单套 `BeginDisabled(ro)`(与 × 钮同口径);`DrawEventModal` 进 Play 直接收起;`CreateAnimEvent` 入口 `Playing()` 拒绝(防 Play 中写盘撞冻结门) |
| **F9** | `MarkValueDirty()`(只 dirty_ 不 lintDirty_)——条件阈值/参数默认值拖动不再每帧触发全项目 .ani 重扫(拖动卡顿收口) |
| **F13** | 语言包 `insp.animset_none` 改名 `insp.clipset_none` 对齐代码消费;`check_alignment.py` 加**代码消费键必须存在**检查(扫描 `tr(`/`trFmt(` 字面量,524/524 全绿)——本类漏改自此机器可拦 |
| **F14** | 新建脚本双通道收敛:`AddBehaviourScript` 改**尾插**(typeId 注册序契约,与 Inspector 新流同语义)+ 签名加 `knownTypeNames` 短名查重,菜单通道传 `ScriptTypeNames()`;单测断言反转(前插→尾插)+ 查重断言 |

### 防线建设(第 4 梯队)

| 编号 | 修复 |
|---|---|
| **F11** | `TestAnimGraphAnyEdgeAndTerminalSystem`:InstallDefaultSystems+Step 驱动**真 AnimGraphSystem** 的 any 边先评/终态守卫/trigger 消费三断言(表级模拟重构不红的缺口补上) |
| **F12** | 新 `--smoke-hidpi` 模式:交换链像素=逻辑×密度(±1px)+ 字号 `LegacySize`==16pt 设计值两断言;回归脚本加专步(子 shell `unset LEMON_NO_HIGHDPI`)——批⑧双修复点恢复前代码在 4K/Retina 本机必红;本机实测 `density=2.00 pixel=3200x1800 logic=1600x900 => PASS` |

### Low 顺手清(第 5 梯队中一行修复类)

| 编号 | 修复 |
|---|---|
| **F16** | AnimEventRegistry.h 线程口径注释据实改(「Play 期只读」→「订阅者声明记录写入经域线程栅栏窗口,与主线程读互斥」) |
| **F19** | `HexToGuid` 超 16 位拒(`hex[16]` 判,与 #88 短串对称) |
| **F23** | `DrawEventRow` 行内删除后 break(尾部 operator[] 越界读收口) |
| **F24** | BlobShadow2D 虚框补 `opacity > 0` 同判(渲染侧口径对齐) |
| **F27** | AnimationPanel 五处帧序操作补 `lintDirty_`(删帧删事件可移除 id 唯一使用) |
| **F34** | `SanitizeClipEvents` 两处契约注释更新(批⑫/⑬ 后事件有 UI 编辑入口) |
| **F42** | `--smoke-light` 装配段钉 `QualityTier::Low`(与 smokeFx 同判)——关灯段真走 FX 关原路径 |
| **F43** | ci-daily.sh `Tools/`→`tools/`(大小写敏感 FS 首步即败收口) |

## 未修项(登记,按报告 §5.3 择机)

- **F10**(字符串反查热路径)/F31(resize 节流)/F32(VkFormat 单点映射)/F37(Reset 单点化):性能与重构债,报告定级「万级实体前/择机」。
- **F44**(金档入库 + replay 进 ci-daily):涉及新增版本管理文件,留待用户拍板。
- Low 其余(F17/F18/F20/F21/F22/F25/F26/F28/F29/F30/F33/F35/F36/F38/F39/F40/F41):未复核低危,随触碰批次清。

## 验证台账

- 构建:Release 零 error 零 warning(ccache 增量)。
- ctest **4/4**;单测 **35,145**(+25:remap 载荷 4 + Blob24 往返 2 + F2/F3 系统 10 + any/终态真系统 3 + 尾插/查重 2 + paused 哨兵断言更新);script-tests **2,028** 持平。
- 回归 quick **7/7**(含新 hidpi 步);smoke-anim 141 帧全 OK(events/ctrl/term 族零回归);light-smoke OK(`offPath=1` 关灯原路径,F42 生效)。
- 金回放三档(sim-st/sim-mt/script)**mismatches=0 零重录**。
- i18n 对齐脚本(含新消费键检查)全绿。
