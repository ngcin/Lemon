# Lemon 引擎设计 — 08 开发路线图

> 前提：单人全职（每周 5 天 × 6–8 有效小时）；总盘 9–12 个月到"两个可玩模板 demo + 一键出包"。
> 纪律（继承 Prowl2D 教训）：**每个里程碑必须有 GUI 级可验收产物**——"单测全绿但编辑器不可用"不算完成。
> **2026-09-24 重排**：M6 拆为 **M6a 玩法完善+幸存者产品化（4–6 周）→ M6b 音频（原 M6.5 前移改号）→ M6c Tilemap+TD 模板**。动因：原 M6 大半为 TD 专属件，却把幸存者向产品所需的通用件（多脚本/动画控制/GUID/配置表/产品壳）一并阻塞到 TD 之后；前置后**用户幸存者游戏即刻并行开工**（`demo/svr-test` 为工作项目，引擎卡点 DevLog 登记，M6a 验收以该游戏为准）。ARPG 模板暂缓决策（2026-09-24 用户），M6c 后按 RmlUi 升级触发条件（06 §8 v1.x）再议。历史文件中"挂 M6"字样按此映射读取。**2026-09-28 注记：RmlUi 触发条件已提前成立（用户游戏富排版 + 文本输入需求），正式接入重排至 M6a 批③，见 [ADR-014](../ADR/ADR-014-Game-UI-RmlUi-Integration.md)。** **2026-09-29 重排：UI 线（原 M6a 批③）独立为 M6b 游戏UI产品壳（M6a 三线并进观感混乱，用户拍板；子批号 ③a–③e 与批文件随迁沿用）；音频 M6b → M6c、Tilemap+TD M6c → M6d。历史文件中"挂 M6b/M6c"字样按此映射读取。** **2026-09-30 重排（Windows/出包优先，用户三拍板）：M6d Tilemap+TD → 新增档位 M9（路线图原止于 M8），M6b ③e 图鉴随迁（游戏玩法内容，与 TD 模板同批消费更贴）；M6c 音频确认先于 M7 出包主体（.baked 音频类型随 M6c 定形，packager 一次做全类型）；M7 拆两段——M7a 独立运行时+最简出包先行（`Engine/Assets` 运行时资产层 + GameEntry/lemon-game，[评审建议书](../Reports/2026-09-30-engineering-recommendations.md) R1），Steam/安装器/云档等发行侧后置（真包后再议）。历史文件中"挂 M6d"字样按 M9 读取。决策记录见 [DevLog](../DevLog/2026-09-30-roadmap-reorder-windows-first.md)。**
**2026-10-07 重排（用户拍板）：M7b 发行侧（Steam/云档/成就/安装器/资源校验）后移至 M8/M9 之后——引擎与编辑器功能优先（出包能力 M7a 已具备，不阻塞任何事）；新增档位 M7c 引擎与编辑器功能段（批⓪ 工程卫生：AGENTS.md 瘦身/测试拆文件/ccache/.clang-format ＋ 批① Fx 表现升级：TTF→图集烘焙器/贴图血条+延迟条/飘字动效与中文字形；批② 起随 svr-test 滚动登记，[Plans/M7c/M7c.md](../Plans/M7c/M7c.md)），新执行序 = M7c → M8 → M9 → M7b。历史文件中"挂 M7b"字样仍指发行侧，仅时点后移。决策记录见 [DevLog](../DevLog/2026-10-07-roadmap-reorder-m7b-deferred.md)。**
**2026-10-14 立项（用户拍板）：新增档位 M8.5 脚本作者路径（② 脚本字段 Inspector 化 + ③ 资产引用字段/选择器），前置 M9、时点待后续拍板；前置小件 A（Inspector「新建脚本」模板生成）同日落地。新执行序 = M7c → M8 → M8.5 → M9 → M7b。决策记录见 [DevLog](../DevLog/2026-10-14-new-script-flow-and-m85-registration.md)。批⓪ 字段元数据协议 ADR 已于 2026-10-18 定形落账（[ADR-020](../ADR/ADR-020-Script-Field-Metadata-Protocol.md)，D1–D8 待追认；开工令与 M8 真人走查窗口并行）。**

---

## 0. 里程碑总览

| 里程碑 | 内容 | 周期 | 出口判据（全部满足才进下一个） |
|---|---|---|---|
| **M0 技术验证 spike** ✅ | Vulkan/EnTT/CoreCLR 三大风险各打一枪 | **3 周**（实际 1 天） | ✅ **GO**——全绿（[M0 Go/No-Go 报告](../Reports/2026-09-18-m0-go-no-go.md)） |
| **M1 渲染内核** ✅ | RHI + 合批 + 图集 + 粒子 + 位图文本 | 6–8 周（实际 1 天） | ✅（2026-09-18）bench-mow 107fps；GPU 1.52ms；CPU 3.05ms；批数恒 4（[09 §7.5](./09-Testing.md)） |
| **M2 ECS 运行时** ✅ | 组件目录 + 系统管线 + 空间哈希 + 查询层 + Team + F3 面板 | 4–6 周（实际 1 天） | ✅（2026-09-19）bench-sim 1 万怪 **avg 5.10ms**（判据 ≤8）；回放 5 分钟双档 PASS；11545 checks（含复审轮）（[09 §7](./09-Testing.md)） |
| **M3 C# 脚本层** ✅ | CoreCLRHost 全量 + 档②批量系统 + 档①脚本组件 + 事件桥 + 异常隔离 + 调试通路（热重载移 M4，[ADR-010](../ADR/ADR-010-M3-Scope-Thread-RNG.md)；ALC 卸载经 M3-2b 实测降级为已知 runtime 限制，同 ADR 修订） | 4–6 周（实际 1 天） | ✅（2026-09-19）bench-script 5k 弹整步 **0.25ms**；100k 净时比 **1.43×**（判据分档见 ADR-010 D5）；回放 18000 帧双档 PASS；毒脚本 60 帧自动禁用不崩；托管分配硬 0（D6）；断点通路 ✅（[09 §7.6](./09-Testing.md)） |
| **M4 编辑器 v1** ✅ | 面板框架 + SceneView + Inspector + Play 沙盒 + Undo + 资产浏览器 + C# 热重载（自 M3 移入，ADR-010） | 6–8 周（实际 1 天） | ✅（2026-09-20）判据链全量化 PASS：零代码判据场景 Play fps 59（≥45）、热重载 1.3s ≤2s StateBag 续跑 66/66、进出 4.3/0.4ms 逐字节一致、冷启 367ms（[Plans/M4/M4.md](../Plans/M4/M4.md)） |
| **M4.6 编辑器可用性加固** | 会话闭环（项目中心最小形态/最近项目/目录选择）+ 编辑效率件（重命名/拖拽导入/新建脚本/编译提示）+ 交互路径冒烟（触发：M4 收官当日真人实测 3 阻断 bug，已修） | 2–2.5 周（M4.6a ✅ `2273e7f`；M4.6b ✅ 2026-09-20；交互冒烟 = `--smoke-ui` 21/21 ✅ 2026-09-21；30 分钟真人走查待收官执行） | 新用户 30 分钟零命令行零文档完成 新建项目→导入→摆场景→Play→保存→关闭；交互冒烟 errors=0（[M4.6 计划](../Plans/M4/2026-09-20-m4.6-usability.md)） |
| **M4.7 编辑器 UI 精美化** ✅ | overlay 通道 P0 修复（网格/选框/Gizmo/标签四要素）+ 主题 token + 自绘图标 16 枚 + 工具栏三段式 + 网格 v2/v3 + 视口交互 v2（一段式拖拽/轴约束/Esc 取消）+ GameView Aspect + M4.7d 可选件（label-scrub/Console 折叠/面包屑/Layout 下拉） | 1–2 周（P0/a/b/c + d 全批次 ✅ 2026-09-21） | ✅（2026-09-21）批次判据全过：`--screenshot` 四要素可见、一段式拖拽 + Esc 恢复、全库无散落 ImVec4 字面量、`tools/editor-regression.sh` **11/11**；真人手测七轮暴露问题全修（1–5 轮 6 大类 14 项归档 [手测修复归档](../Reports/2026-09-21-m4.7-handtest-fix-summary.md)；6–7 轮见 DevLog 同日条目）（[M4.7 计划](../Plans/M4/2026-09-21-m4.7-ui-polish.md)） |
| **M4.8 编辑器收官批** | 组件级重置 + File 最近场景 + 冒烟状态隔离（ini 漂移根治）+ 30 分钟零文档走查收官（触发：手测指南 C–L 段全量走查，修复批 `bd3ad93` 之后） | 2–4 天（a/b/c ✅ 2026-09-22；走查待用户执行） | 走查全绿 + smoke-drag 连跑 10 次全绿 + 回归 11/11（[M4.8 计划](../Plans/M4/2026-09-22-m4.8-closeout.md)） |
| **M5 玩法 + VS 模板** | 技能/弹幕/命中/拾取/导演/HUD/存档 + vs-survivor 模板；**实体多脚本**（ScriptBox 多实例 + `.scene` `scripts[]` + Inspector 列表 + SDK `AddComponent<LemonBehaviour>` 路由，2026-09-22 用户实测登记；**批④ 未落地**——模板以单 PlayerBehaviour 规避，挂 M6 重排）；**编辑器后置项随消费者**：字段级重置（先补字段默认值元数据）、tag 资产化+下拉（等 FindByTag 用法）、Select 工具多选组操作、dotnet build 异步化（观察项转正评估） | 6–8 周 | **10 分钟完整一局可玩**（批④ 2026-09-23 代码面完成：vs-survivor 模板 + `--smoke-template` 机械链 PASS；真人 10 分钟一局验收待用户执行）；**压测 B 达标**（1 万怪 ≥45fps ✅）；**Play 调参 ADR**（ADR-011 显式不回灌 + Inspector 横幅 ✅） |
| **M6a 玩法完善 + 幸存者产品化** | M5 余项收口（`scripts[]` 多脚本、Animator `Play`/`CrossFade`）＋ sprite 引用 GUID 化 ＋ 打击感（位图数字/飘字/世界血条）＋ 内容生产（配置表外置 ADR、AnimationEditor 最小版、技能路径数据化、存档分档）。（原含产品壳 RmlUi 线——**2026-09-29 拆出独立 M6b**：③a–③c 已于 M6a 期内完成，余量与批文件随线迁 [M6b](../Plans/M6b/M6b.md)） | 4–6 周（批⓪ ✅ 批① ✅ 2026-09-24：多脚本/GUID 化/SDK 双路由/模板三拆 + 打击感（Anim 换段/Fx 飘字血条）；批② ✅ 2026-09-28：配置表双轨 ADR-012（.tab/CSV 导入/内嵌表格+浮动编辑）+ 动画工作台 v3.1（T3→T3-UX2 四轮）+ ADR-013 状态机 + 数值表双面落地（模板+svr-test 验收② 演示）+ 存档三档 slot_0/settings/meta（键约定：settings 版本化 KV / meta 收集条目）；[批⓪](../Plans/M6a/2026-09-24-b0-multiscript-guid.md) [批①](../Plans/M6a/2026-09-24-b1-combat-feel.md) [批②](../Plans/M6a/2026-09-25-b2-content-production.md)） | **用户幸存者项目全流程零 C++ 可玩**（主菜单→≥10 分钟一局→死亡结算→重开/回菜单；UI 屏部分由 M6b 承接）；新武器/敌人纯 prefab+C#+配置表；动画状态 Play 可切（T3d 升格：.controller 状态机/参数黑板/帧事件，ADR-013，ani.scene 双怪对决终验 ✅ 2026-09-27）；飘字/血条开启 bench-survivor ≥45fps；GUID 改名/manifest 重建引用稳定（批⓪ `--smoke-guid` ✅） |
| **M6b 游戏UI产品壳**（2026-09-29 自 M6a 批③ 独立；[ADR-014](../ADR/ADR-014-Game-UI-RmlUi-Integration.md)） | RmlUi 地基 + 屏幕层五子批（③a–③c ✅ M6a 期内：渲染地基/字体资产/C# API 波1 机制——smoke-uirml 全链 + script-tests 1699 + 回归 15/15）→ ③d 前置 UIDocument 场景挂载（Unity 同构粒度 + 进 Play 自动装载双通道 + 归位，planned）→ ③d 模板迁移（六屏 → `.rml` + L2 默认皮）→ ③e 图鉴（**2026-09-30 迁 M9**）；流程状态机档1（单场景零引擎改动）+ LoadScene 档2 评估 | 3–4 周（③a–③c ✅；③d 前置 planned；[M6b.md](../Plans/M6b/M6b.md)） | vs-survivor 六屏全走 `.rml` + UIDocument 挂载；L2 换皮零代码；图鉴 500 条 ADR-008 预算内；与 M6a 验收① 合流：svr-test 主菜单→一局→结算→重开全流程 UI 层零 C++ |
| **M6c 音频系统**（原 M6.5 → M6b 前移 → 2026-09-29 改号 M6c） | miniaudio 后端 + 2D 定位声源（SFX 一次性/BGM 循环）+ 音频资产（`.wav`/`.ogg` 导入 → `.baked`）+ C# `Lemon.Audio` + 编辑器试听/Inspector 槽 + 主/组音量 | 2–3 周 | VS/TD 模板全程有声（命中/击杀/拾取/升级/BGM/波次横幅）；100 并发 SFX 模拟侧 ≤ 0.5ms（解码不占主线程）；无音频设备/静音输出不崩（无头 CI 可跑） |
| **M7 发布管线**（2026-09-30 拆 M7a/M7b，见 §2） | **M7a 独立运行时+最简出包**（`Engine/Assets` 运行时资产层 + GameEntry/lemon-game + 目录拷贝式 packager）→ **M7b 发行侧**（Steam/云档/安装器/资源校验，真包后再议） | 4 周（**M7a ✅ 全闭 2026-10-07**——代码面 2026-10-06 + 真人总成 V1–V3 2026-10-07 用户过：批⓪–批⑧ 三日全落 + 真机 W1–W4/W6/W7 + 模板真人验收两轮，[验收记录](../DevLog/2026-10-07-acceptance-m7a-b8-v1-v3.md)；W5 真机 GPU 移交物理机窗口；[M7a.md](../Plans/M7a/M7a.md)；M7b 移交清单见批⑧ 批文件 §2；**M7b 时点 2026-10-07 后移至 M9 之后（引擎优先重排，见文首注记）**；**2026-11-16 开工收窄（用户拍板，[ADR-022](../ADR/ADR-022-M7b-Packaging-Local-First-Steam-Deferred.md)）**：批①–⑥+⑨ = 打包强化段先行（本地单机优先），Steam ⑦⑧ 挂起后置——判据"干净机安装即玩"本段收口，depot/云档冲突转后续段注记）；**段收官 ✅ 2026-11-27（批⓪–⑥+⑨ 机器面全落；真人走查 = 用户窗口，[走查清单](../Plans/M7b/2026-11-27-walkthrough-m7b.md)；"干净机安装即玩"判据勾销，depot/云档维持转注记）** | M7a：干净 mac+Win 机 `lemon-game --project demo/svr-test` 跑满 60 帧全流程零 C++、`git clean -xfd` 后无需 `.lemon/` 缓存；M7b：depot 上传成功、安装即玩 |
| **M7c 引擎与编辑器功能段**（2026-10-07 新增档位——M7b 后移后的引擎优先段，[Plans/M7c/M7c.md](../Plans/M7c/M7c.md)） | 批⓪ 工程卫生（AGENTS.md 瘦身/测试拆文件/ccache/.clang-format）＋ 批① Fx 表现升级（TTF→图集烘焙器/贴图血条+延迟条/飘字动效+中文字形）；批② 起随 svr-test 滚动登记 | 批⓪–⑪ 全落 2026-10-07–10-10（工程卫生/Fx 表现升级/per-资产音频参数/编辑器 i18n 605 key 双语/ADR-017 场景管理全链：SceneMembership+SceneSwitcher+SDK 门面+LoadSceneAsync 分帧管线/svr-test 多场景迁移+模板随迁/Play 态 Hierarchy 场景组/引擎评审修复 65 项——万 Flee 场 12.6×、单测 34,754/script-tests 1,834/金回放跨版本三档零重录）；**段收官 2026-10-10**——真人面②③⑤⑨⑩ 过、① 血条素材复验转移交（不设期）、i18n en 态越窗收口 + en 回归锚步（回归 full 22 步），[收官 DevLog](../DevLog/2026-10-10-m7c-closeout.md) | 批⓪：AGENTS.md <150 行、checks 34,346 不变、回归 full 20/20、干净重建计时入 DevLog；批①：svr-test 暴击中文弹跳/贴图血条/延迟条真人走查过 + hash 反例单测 + bench-survivor 门禁不降；批⑫ 收官判据见 [批文件](../Plans/M7c/2026-10-10-b12-closeout.md) |
| **M8 光照与打磨** | **光贴图光照**（ambient + 点/锥光/蒙版光 + blob 阴影；Light2D/BlobShadow2D 组件——**2026-10-11 改道**：原法线 RT 裁剪延迟否决，[ADR-019](../ADR/ADR-019-Light2D-Lightmap-Component.md)）+ 后处理链（bloom/冲击波/色调）+ 性能终测（压测 A + **2h soak 长时稳定**）+ 文档站 v1 + incremental 模板（若余量）；[M8.md](../Plans/M8/M8.md) | 4 周 | 压测 A 全绿（10k 怪 + 50k 弹 + 100k 粒 @60fps）；光照默认关闭零成本（关灯帧与无光照版逐字节同，smoke 机器证）；soak 2 小时内存曲线平/零崩溃（崩溃转储登记） |
| **M8.5 脚本作者路径**（2026-10-14 立项——用户拍板"独立段前置 M9，时点后拍"；A 件新建脚本已同日落地，[DevLog](../DevLog/2026-10-14-new-script-flow-and-m85-registration.md)） | ② 脚本字段 Inspector 化（`[ShowInInspector]` 元数据通道 + vtable 扩展 + 类型族双向 marshal + 场景 `scripts[].fields` 序列化 + Undo 属性轨 + 热重载保值——05 §5.159 设计落地，当前零实现）＋ ③ 资产引用字段（AssetRef GUID 字段类型 + 对象选择器；Spawner/Shooter 手填 GUID 低 32 位收口、SDK `Instantiate` GUID 重载、sprite 引用 GUID 化同族并段） | **段收官（机器面 ✅ 2026-11-02；真人走查 = 用户窗口）**——**批⓪ ✅ 2026-10-18** 协议 ADR 定形落账（[ADR-020](../ADR/ADR-020-Script-Field-Metadata-Protocol.md)：影子值袋 + manifest 导出 + 双态读写 + attach_ex，UCO 导出族 +4、vtable 维持 60；D1–D8 已追认）；**批① ✅** 通道底座（manifest/attach_ex/field_get-set + script-tests 1,979）；**批② ✅** `ScriptFieldBag` 影子值袋（不入注册表）+ `scripts[].fields` scene/prefab 同构序列化 + 五处装载接线 + 旧档零漂移；**批③ ✅** Inspector 脚本字段表（Edit=袋 / Play=field_get-set，同 hint 同控件）+ 字段轨 Undo + i18n；**批④ ✅** `Lemon.AssetRef{Guid,Kind}` + `GuidLow32` + `[Asset]` 生效 + SDK GUID 重载 + `FieldHint::PrefabRef` 槽（Spawner/Shooter 不再手填 GUID，口径仍 u32）；**批⑤ ✅** 手填 GUID 收口（换算唯一实现 + `tools/guid-lint.sh` 五规则进回归链）+ 热重载自动保值（`__f:` 前缀、enum 转 long、string 不入包计数、对账 warn）；**批⑥ ✅** 出口载体 [demo/td-author-path](../../demo/td-author-path/README.md)（塔属性 = prefab + 脚本字段，端到端进回归链）+ [真人走查清单](../Plans/M8.5/2026-11-02-walkthrough-m85.md)。门禁：engine-tests 35,120 / script-tests 2,028 / ctest 4/4 / 回归 28 步 27/28（唯一红 = anim-chain 注入抖动族，隔离复跑绿）/ 金回放三档零重录。敞口：string 不保值（设计边界）、刷怪工厂出生不带脚本实例（批⑥ 拍板不改，M9 候选）。批次拆解 [M8.5.md](../Plans/M8.5/M8.5.md)） | 脚本 public 字段在 Inspector 编辑并随场景持久化（C# 与 C++ 组件体验一致，05 §5.159）；prefab/sprite/音频引用走选择器绑定，零手填 GUID；出口验收载体 = TD 模板作者路径（塔属性 = prefab + 脚本字段） |
| **M9 Tilemap + TD 模板**（2026-09-30 自 M6d 后移新增档位；**2026-11-07 开工 / 2026-11-08 D1–D10 整批追认，[ADR-021](../ADR/ADR-021-Tilemap-Data-Rendering-Navigation.md) 落账**，[M9.md](../Plans/M9/M9.md)） | Tilemap/自动瓦片/FlowField/A*/摆塔状态机 + tower-defense 模板（波次表编辑器并入 M6a 配置表 ADR 定形，本里程碑只消费产出）+ 图鉴/收集模板（M6b ③e 随迁） | 5–7 周（**2026-11-13 段收官：批①–⑤ ✅ / 批⑥ 收缩后置 / 批⑦ ✅ / 批⑧ ✅ / 批⑨ ✅ 段收官（机器面 + 文档面；真人走查 = 用户窗口）**，[M9.md](../Plans/M9/M9.md) · [批⑨](../Plans/M9/2026-11-13-b9-closeout.md)） | TD 模板 10 波通关 **✅ 机器面（`smoke-td`）+ [走查清单](../Plans/M9/2026-11-13-walkthrough-m9.md)（待用户窗口）**；千怪走流场 CPU ≤ 2ms **✅（批⑤ 0.030 / 批⑨ 终测 0.038ms）**；自动瓦片 47 变体正确 **✅**；图鉴 500 条 ADR-008 预算内 **✅ 机器面（批⑧：arena 实耗峰值 49,218B <64KiB 硬闸 + 505 行真 DOM，帧耗实测虚拟化不启动）** |
| **M10 UiDx——RmlUi 体验对齐**（2026-11-22 立项——用户 UI 线对标（yami/EZ）拍板"与 EZ 对齐"，**D1–D10 按 [ADR-023](../ADR/ADR-023-M10-UiDx-Binding-Preview-Localization.md) 落账**，[M10.md](../Plans/M10/M10.md)；**段收官（机器面 ✅ 2026-11-23——六批 ⓪②③①④⑤ 全 ✅，回归 42→46；真人走查 = 用户窗口，[走查清单](../Plans/M10/2026-11-23-walkthrough-m10.md)）**） | 声明式绑定（`data-lemon-bind` + SDK `UiModel` push——消 HUD 逐字段 SetText 胶水，op/事件尾加走 M2 arena 通道）+ 非 Play UI 实时预览（GameView 卡片）+ 零代码 UiKit 五件套（L2 资产 + SDK 控制器）+ `{{tr:key}}` 本地化（.tab locale 列，ADR-012 同轨）+ ADR-014 D5 悬案（RtUi 通道去留）收口；**不做**拖拽设计器（CSS 级联反向生成无解，对标结论） | 10–14 日（6 批；关键链 ⓪→②→③，①④ 可并行；执行序排 M7b 批⑥+⑨ 后） | PlayerHud 绑定式重写**零逐字段 SetText**（稳态帧 op=0）；向导勾选 UiKit 后零手写得主菜单/暂停/HUD 且 `Engine/` 零 diff；非 Play 改 .rml 预览即见效（双截帧 diff）；zh/en 切换冒烟；**vtable 63 零新增实证** + 金回放三档零重录 + bench-survivor 维持；D5 悬案勾销 |
| **M11 资源面板与文件对话框重设计**（2026-11-26 立项——用户报"资源管理器比较反人类，按钮全在上面"，参照 Yami 资源面板 / Godot 文件对话框；**D1–D19 按 [ADR-024](../ADR/ADR-024-AssetBrowser-And-FilePicker-Redesign.md) 落账**，[M11.md](../Plans/M11/M11.md)；**批⓪–⑤ ✅ 机器面 2026-11-27——回归 47/47 / 单测 36,058 / T1–T3 钉板 / 截帧对照原型吻合，[DevLog](../DevLog/2026-11-27-m11-asset-browser-filepicker-v2.md)；真人走查 = 用户窗口**） | AssetBrowser v2（左目录树 + 顶部一行导航条 + 底部操作栏 + 右键菜单；多选 + 键盘；Delete 归面板；就地重命名；删除确认；文件夹一等公民；列表视图；递归搜索；拖到文件夹 = 移动）+ FilePicker 五区重构（导航条 / 工具条 / 侧栏 / 内容 / 底部条；收藏·最近·类型下拉·Esc·Enter·覆盖确认）；**不新增面板**、不引新依赖 | 11–13 日（6 批；关键链 ⓪→①→②→③，④⑤ 可并行） | 顶部只剩一行导航；导航符合文件管理器直觉；Delete 不再误删场景实体；重命名不再挪走文件；文件夹可新建/改名/删除且空文件夹可见；对话框 Esc·Enter·覆盖确认；`Engine/` 零 diff + vtable 零新增 + 金回放零重录 |
| **M12 精确排序 + 多层瓦片地图**（2026-11-27 立项——用户先后拍板"那就还是通用做法"与"都按推荐，先把文档落地"；**D1–D7 / D1–D13 按 [ADR-026](../ADR/ADR-026-Sprite-Sort-Exact-Order.md) / [ADR-027](../ADR/ADR-027-Tilemap-Layers.md) 落账**，[M12.md](../Plans/M12/M12.md)；**批⓪ 设计定形 ✅ 2026-11-27——设计稿四张（`docs/TilemapLayers/`）+ 排序 spike（[报告](../Reports/2026-11-27-sort-exact-spike.md)）+ 02/03/04/05/06 修订注记；**批① 精确排序 ✅ 2026-11-28 机器面**（[批文件](../Plans/M12/2026-11-27-b1-exact-sort.md) · [DevLog](../DevLog/2026-11-28-m12-b1-exact-sort.md)：单测 35,946 / 回归 full 47/47 / 金回放三档 / bench-combat-50k 61fps 且 scene 不劣于基线；D-①a / D-①b 已追认 2026-11-28）；**批② 按 Y 排序 ✅ 2026-11-28 机器面**（[批文件](../Plans/M12/2026-11-28-b2-ysort.md) · [DevLog](../DevLog/2026-11-28-m12-b2-ysort.md)：flags bit3 + 世界 Y 换算 + 检查器勾选行 + C# `YSort` + G5 `--smoke-ysort`；单测 35,961 / 回归 full 47/48（唯一红 = nsi 的 makensis 3.13 环境坏；smoke-ysort 步绿）/ 金回放三档 / 诊断夹具 61–63fps；D-②a–d 已追认 2026-11-28）；**批③ 多层数据面 ✅ 2026-11-28 机器面**（[批文件](../Plans/M12/2026-11-28-b3-multilayer-data.md) · [DevLog](../DevLog/2026-11-28-m12-b3-multilayer-data.md)：`TilemapLayer/layers[]` + 哨兵 + 合并 walkable + 逐层解析/单层降级 + StateHash + 场景 v3 逐级迁移 + 逐层 chunk 渲染 + SDK vtable 62；单测 36,036 / script-tests 2,157 / ctest 4/4 / 金回放三档 / `--smoke-tilemap` / `--smoke-tile`；D-③a–g 已追认 2026-11-28）；**批④ 多层渲染与碰撞 ✅ 2026-11-28 机器面**（三层叠放五像素 + Play 合并可走性 + 流场重建门控；多层成本重测后视口外 chunk 跳过本段不做；D-④a–c 已追认 2026-11-28）；**批⑤a/⑤b 编辑器图层面 ✅ 2026-11-28 机器面**（[⑤a](../Plans/M12/2026-11-28-b5a-layer-hierarchy.md) / [⑤b](../Plans/M12/2026-11-28-b5b-palette-inspector-smoke.md)：图层选中/活动层/会话锁 + 层级「瓦片地图」组/拖序跨分隔线 + 图层条/检查器图层页 + 活动层笔刷/哨兵擦除/layerId Undo；`--smoke-tile` 十项；D-⑤a/b 已追认 2026-11-28（[追认](../DevLog/2026-11-28-m12-b5-d5ab-ratify.md)，零翻案）；**批⑥ 收口 ✅ 2026-11-28 机器面**（[批文件](../Plans/M12/2026-11-28-b6-closeout.md) · [DevLog](../DevLog/2026-11-28-m12-b6-closeout.md)：追认带入的两个小项——**跨页并列页稳定序**（可见桶 order 全同 =（层, minOrder, 哈希）快路径不变，否则 =（层, 哈希）；`TestSortTiePageStable` 红转绿）+ **设计稿 3.3 图层页信息行**（`CountYSorted` + 双语「{0} 个精灵按 Y 排序」行）+ 收口项 3–7（Manual 15/04 修订、03/05 落地注、性能终测 combat Y 关 85fps·Y 开 82fps·mow 95.8fps、[真人走查清单](../Plans/M12/2026-11-28-walkthrough-m12-b6.md)、`gate l2`）；单测 **36,101** / check_alignment 687/687 / gate l1 23/23；D-⑥-1/2/3 待随走查追认；**M12 机器面收官，真人观感 = 用户窗口**，[批①–④ 追认](../DevLog/2026-11-28-m12-b1-b4-ratify.md)**） | ① 精灵排序改版：跨图集页严格按 order 排（先排序后合段，orderTier 退出批键）+ 精灵可选「按 Y 排序」；② 多层瓦片地图：`TilemapData.layers[]`（每层 tileset / 碰撞 / 启用 / order）+ 编辑器图层行（不实体化）+「未画」哨兵 + 稳定 layerId + 单层降级 + 场景档 v3；**不做**图层实体化 / 逐格碰撞覆写 / 图层 sortingLayer / 图层按 Y 混排 / 命名排序图层 | 11–13 日（7 批；关键链 ⓪→①→③→④→⑤→⑥，② 在 ① 后可并行） | 跨图集页精灵严格按 order 排（单测 + 截帧）；按 Y 排序后前后关系随 Y 翻转（G5 勾销）；5 万容量门禁不回退（bench-combat-50k ≥60fps）；多层三层叠放 / 碰撞合并 / 单层降级机器面断言；旧档迁移零漂移 + 金回放零重录；编辑器图层操作冒烟；Manual 15 / 04 修订 |
| **M14 瓦片地图创作体验升级**（2026-11-28 立项——用户审 M12 后指出缺「导入一张图集」+ 对标 TileMapDual 综合升级；五路只读调研 + 五决策点「按推荐」拍板，[ADR-029](../ADR/ADR-029-Dual-Grid-Terrain-Layers-And-Sheet-Tilesets.md) D1–D13 落账，[M14.md](../Plans/M14/M14.md)；**批⓪ 机器面 ✅ 2026-11-28**（调研七档归档 + 双网格 spike；观感确认 ✅ 2026-11-29；同日设计讨论后增补阻挡层 / 图章笔刷），**批① ✅ 机器面 2026-12-01**（整图瓦片集落地：[收口 DevLog](../DevLog/2026-12-01-m14-b1-sheet-tilesets.md)——单测 37,047 / l2 rc=0 / 金回放三档 0 / G3 实测 48 页 → 1 页勾销；真人走查 ✅ + 已提交），**批② ✅ 机器面 2026-12-02**（地形层 + 阻挡层引擎数据面：[收口 DevLog](../DevLog/2026-12-02-m14-b2-terrain-blocking-layers.md)——单测 37,202 / vtable 62 → 64 / l2 rc=0 / 金回放四档 0 / bench A/B 零回退；裁决点 D-②-1..12 已追认 2026-12-02（零翻案，[追认 DevLog](../DevLog/2026-12-02-m14-b2-ratify.md)）；已提交 `d584554`/`8503805`/`7ce7ebc`），批③ 开工令待用户） | 整图瓦片集（图集 + 网格参数 → 格 → 切片连号、「新建瓦片集」入口、标准 16 瓦布局自动识别建地形定义）+ 引擎地形层（地形 id 格真值 / 显示瓦派生纯函数 / chunk 烘焙半格偏移 / 地形阻挡合并 walkable / StateHash / SDK 地形查询槽）+ 编辑器地形面板与地形笔、过渡预览、增量重算、笔画 Undo + 工具公约数（快捷键 / 修饰键 / 两点直线 / 选区复制粘贴）+ 阻挡层（逐格阻挡、运行时成批写接口、阻挡笔刷、prefab 脚占地）+ 图章与随机笔刷（静态大物件、两层法）；**不做**等距/六角网格、运行时写地形 / 瓦片与分块加载（阻挡部分已放开）、按格移动与长方形格、瓦片与精灵按 Y 混排、47 类自动瓦扩展、三向过渡专门瓦；**编辑器面（批①③④⑤）排在 M15 收口之后，建在 EditorUI v3 设计系统上（统一排期，[ADR-030](../ADR/ADR-030-EditorUI-v3-Design-Baseline.md)）** | 7 批（关键链 ⓪→①→②→③→④→⑤→⑥，触发池不占批号；批① 的整图瓦片集是 ②–⑤ 前置） | 整图导入 → 地形面板选地形直接画 → 过渡自动生成 → Play 全程编辑器内完成；勾销 G2 / G3（2026-12-01 批①）；金回放旧档零重录 + bench 不回退；**旧档兼容不承诺**（2026-12-01 用户拍板，[ADR-029 修订注记](../ADR/ADR-029-Dual-Grid-Terrain-Layers-And-Sheet-Tilesets.md)）；Manual 15 重写 build-manual 零错；**传奇风大图（窗口提取 / 首铺预算 / 地图元数据 / 长方形格）延后至 ARPG 模板立项**（2026-12-02，[追认 DevLog](../DevLog/2026-12-02-m14-b2-ratify.md)） |
| **M13 项目视口与设计分辨率**（2026-11-28 立项——用户报「没有场景宽高配置」；方案 check-in 三项 + 「按推荐」整批追认，[ADR-028](../ADR/ADR-028-Viewport-And-Design-Resolution.md) D1–D10 落账，[M13.md](../Plans/M13/M13.md)；**批⓪ ✅ 2026-11-28 文档面**，**批①–③ ✅ 机器面 2026-12-01**（段收官；真人观感 = 用户窗口）） | 项目级设计分辨率：`project.lemon` 可选 `viewport{width,height,stretch}`（keep/expand/fill）+ 运行时窗口/相机/UI dp/letterbox 矩形/指针 IME + 编辑器 GameView「Project (W×H)」/SceneView 基准 + 向导/模板默认值；**不做**项目设置 UI（下一批）/每场景画布/整数缩放/全屏分辨率切换；**编辑器面（批②③）接在 M15 ⑤⑥ 之后，只消费设计令牌、不重排布局（统一排期，[ADR-030](../ADR/ADR-030-EditorUI-v3-Design-Baseline.md)）**；批① 只碰 `Engine/`，可与 M15 并行 | 3–5 日（3 批：① 数据+运行时 → ② 编辑器 → ③ 向导模板文档收口） | 老项目（无字段）逐位不变；keep 黑边 + 设计视野不变机器证；`FitViewport` / ProjectFile 单测；运行时 + 编辑器 `--smoke-viewport` 两步（回归 full 52→53，两步已绿）；金回放三档零重录；模板 16:9 全幅无漂移 |
| **M15 编辑器 UI 重构（EditorUI v3）**（2026-11-29 立项——用户「先把 UI 重构优化全部做完再人工验证，否则 UI 优化完还得再做一遍」；范围两项拍板 = **统一排期**（M15 先行，M13 / M14 编辑器面接续）/ 历史 UX 候选只登记不排；设计基准 K1–K8 + 决策点 D-①–D-⑭「按推荐」追认，按 [ADR-030](../ADR/ADR-030-EditorUI-v3-Design-Baseline.md) 落账（**已追认 2026-11-29**，[追认](../DevLog/2026-11-29-m15-b0c-adr-ratify.md)），[M15.md](../Plans/M15/M15.md)；**批⓪ ✅ 机器面 2026-11-29**（⓪a 规划排期 → ⓪b 原型修订全链、`--audit --strict` rc=0 → ⓪c ADR-030 起草并追认 + 05 / M4.7 / M4 / 08 / 09 / README 落账；[批文件](../Plans/M15/2026-11-29-b0b-prototype-revision.md) · [收口 DevLog](../DevLog/2026-11-29-m15-b0-closeout.md)；引擎代码零入库）；**批①–⑬ ✅ 机器面 2026-11-30**（⑤ 框架 shell：菜单 28 / 工具栏 38 / 页签 30 / 状态栏 26 + 工具栏三段 + Play 横幅行内 + 主菜单图标 + 面板样板收敛；⑥–⑫ 视口 / 诊断 / 层级 / 检查器 / 动画 / 状态机 + 构建 / 文案收口；⑬ 收口：en 回归步 **48→50** + Manual 03 + zh/en × 默认/窄窗统一走查清单 + 终测；[M15.md](../Plans/M15/M15.md) · [批⑤ 文件](../Plans/M15/2026-11-30-b5-framework-shell.md) · [批⑬ 文件](../Plans/M15/2026-11-30-b13-closeout.md) · [统一走查清单](../Plans/M15/2026-11-30-walkthrough-m15.md)）；**批⑭ ✅ 机器面 2026-12-01**（字体 / 字号设置：四档全局缩放 + 字体族 + File → 首选项… 模态；[批文件](../Plans/M15/2026-12-01-b14-font-settings.md) · [DevLog](../DevLog/2026-12-01-m15-b14-font-settings.md)）；视觉并入统一窗口） | 编辑器全面板按 EditorUI v3 落地，三条原则 = **样式跟设计图 / 内容和行为跟引擎现状 / 文案跟成熟引擎**：三件基础设施（设计令牌 / 字体栈与行高换算 / 图标管线）+ 框架 shell（菜单 / 工具栏三段 / 页签 / 状态栏）+ 逐面板重做（视口 / 诊断 / 层级自绘 / 检查器自绘 / 动画 / 动画状态机 / 构建面板）+ 文案收口（939 键对照）；**不做**运行时游戏 UI、资源面板 v2 / 文件对话框重做（沿用 M11 定稿）、新功能（仅工具栏左段三键与 `SpriteRenderer.flags` 拆具名复选框两处呈现性变更）、历史 UX 候选 | 22–26 日（14 批；关键链 ⓪→①→②→③→④→⑤→⑥→⑧→⑨→⑬；统一排期含 M13 / M14 编辑器面 ≈ 30–37 日，规划口径） | 全面板外观与修订后原型吻合（zh / en、1440×900、窄窗；截帧对照）；字体 = 设计图字体栈、次级文字对比度 ≥ 4.5:1；图标 = 设计图 SVG 源；层级 / 检查器自绘后交互不回退（smoke-ui / smoke-tile / smoke-ysort / final-acceptance）；文案跟成熟引擎、双语对齐、en 零越窗；冷启动 < 2 s；`Engine/` 零 diff + vtable 零新增 + 金回放三档零重录；其后 = **统一人工验证窗口** |

累计：**48–59 周（约 11–14 个月）**；用户游戏内容开发自 M6a 起与引擎并行，日历增量小于工时增量。M0–M3（内核+脚本）约 4 个月是硬风险区；M4–M7（编辑器+模板+产品化）是体验交付区。

## 1. M0 技术验证 spike（Go/No-Go 关卡，3 周）

> **✅ 2026-09-18 完成，判定 GO**——三判据全部达标（10 万精灵 270fps / C# 批量开销比 1.5× / 1 天完成三大 spike，验证层零错误）。
> 实测数据与十条教训见 [M0 Go/No-Go 报告](../Reports/2026-09-18-m0-go-no-go.md)。遗留：跨 UCO 调用的 ALC 卸载 pin → M3 用 DomainManager 托管线程方案解决（已验证可行）。
> 回退保险解除（不再依赖 Prowl2D 回退）。

> 目标：用最小代码验证三大技术风险。**任一 No-Go → 正式回退 Prowl2D 路线**（回退决策记录进 ADR-000）。

| 周 | 任务 | 产出 |
|---|---|---|
| W1 | 仓库骨架 + CMake（Luma 构建体系 C 级移植）+ SDL3 窗口 + Vulkan 1.3 设备 + VMA + 交换链 + 三角形 | `spike/01-triangle`（Win+macOS MoltenVK 双绿） |
| W2 | 实例化精灵：单四边形 + per-instance SSBO + 脏区间更新（Looper 对照）→ 10 万精灵动画压测 | `spike/02-sprites`：**1660 级参考卡 ≥ 60fps**；MoltenVK ≥ 30fps（记录数字） |
| W3 | CoreCLRHost 最小闭环（Luma 移植）：C# 每帧批量改 10 万实例颜色 + 事件队列往返；EnTT 装入 + 固定步长循环跑通 | `spike/03-csharp`：桥往返开销实测表；Tracy 接入 |

**Go/No-Go 判据**：

1. 10 万实例化精灵 60fps（中端独显；MoltenVK 开发可用即可）——渲染路线成立；
2. C# 批量通道每帧开销 < 0.5ms @ 10 万实例 + 热重载可行——混合模型成立；
3. 单人 3 周内能写出可运行的 Vulkan 骨架（学习曲线验证）——人力现实性成立。
三条全绿 → 立项继续；任一红 → 回退 Prowl2D 并重启其 M1（沉没成本仅 3 周）。

## 2. 各里程碑工作分解与验收

### M1 渲染内核（6–8 周）

RHI 完整化（bindless/ShaderCache/preheat/设备丢失）→ RenderableManager 移植 → 批键合批 → 图集运行时 → 粒子系统 → 位图文本 → 相机与 SortingLayer → 质量分级。
> **✅ 2026-09-18 完成**——判据全过：107fps（IMMEDIATE）/ GPU 1.52ms / CPU 3.05ms（压测 A 语境）/
> 批数恒 4 / 设备丢失注入恢复。专项与优化过程见 [09 §7.5](./09-Testing.md) 与 DevLog。
**验收**：bench-mow（10 万精灵 + 5 万粒子混跑）≥ 60fps 且 CPU 渲染线程 ≤ 4ms；图集切换不闪帧；设备丢失模拟（驱动重置）自动恢复。

### M2 ECS 运行时（4–6 周）

World/Scene/生命周期 → 组件注册表（元数据）→ 全组件目录 → 系统管线（16 系统）→ 空间哈希 + 查询 API → 分离力 → Team → 销毁两阶段 + 池 → F3 面板。
> **✅ 2026-09-19 完成**——判据全过：1 万怪 **avg 5.10ms**（多线程；系统净时间 ~2.1ms）；确定性回放
> 5 分钟（18000 帧）**双档 PASS**（`--threads 1` / 多线程，逐帧状态哈希零分歧）；F3 统计层 + `--stats`
> （ImGui 版 M4 接同一数据源）。附加交付：.scene v1（nlohmann/json，roundtrip 不动点 + 迁移链骨架，
> 风险 #7 提前落账）；JobSystem（Luma 移植 + 值语义修正，单线程档实测 19.9ms——证明并行是 8ms 判据
> 的必要条件）。优化与事故全记录见 [09 §6.7–6.8](./09-Testing.md) 与 DevLog。
**验收**：`bench-sim` 无渲染注入 1 万怪 AI+移动+分离 ≤ 8ms/步；确定性回放（同输入 5 分钟逐帧一致）；F3 面板数据齐全。

### M3 C# 脚本层（4–6 周）

CoreCLRHost 全量（域线程模型，ADR-010）→ SDK 核心子集（~50 导出，分期口径见 ADR-010）→ 批量系统档② → 事件队列桥 → 脚本组件档① → 结构变更命令缓冲 → 异常隔离 → 调试通路 + ALC 卸载自检。
**验收**：§M3 出口判据（见总表，ADR-010 修订版）+ 异常脚本不崩引擎 + 托管分配面板为 0（示例脚本）。
> **✅ 2026-09-19 完成**——判据全过（实测数字见 [09 §7.6](./09-Testing.md)）：5k 弹整步 avg
> **0.248ms**；C# 净时比按 ADR-010 D5 分档判（100k **1.43×** ≤1.5×，边际比 1.41×，固定往返
> ~66µs）；确定性回放 18000 帧**双档 PASS**；毒脚本 60 帧自动禁用、引擎不崩；示例脚本托管分配
> **硬 0**（bench 关 tiered + 导出指针缓存，ADR-010 D6 度量前提）；布局护栏 27/27 + blit
> roundtrip + PCG32 golden；断点通路（诊断 IPC + Lemon.Domain 线程名 + mac-debug 全量测试）。
> 卸载自检以否定性结论落账：本机 .NET 10.0.12 活线程触碰 ALC 即永久 pin（ADR-010 修订，
> M4 热重载走整域重建）。架构坑全记录：ScriptHost 块缓冲 deque 不连续（C# 线性步进跨块 =
> 野指针，10k 过/15k 崩）/ reserve 公式必须含末块补齐 / GetExport 每调在托管侧分配 /
> C# 静态字段文本序初始化——均已在代码注释与 DevLog 留档。

### M4 编辑器 v1（6–8 周）

面板框架 → Hierarchy/Inspector/AssetBrowser/Console → SceneView（相机/Gizmo/拾取）→ Play 沙盒 + Undo → C# 热重载（文件监视 + StateBag 迁移 + ≤2s，ADR-010 自 M3 移入）→ 模式栈/焦点仲裁（Editor-RPG2D 拷贝）→ 资产导入器 + manifest → 新建项目向导（blank 模板）。
**验收**：总表判据（纯编辑器搭出刷怪场景）+ 编辑器冷启动 < 2s + Play 进出 < 0.5s/0.3s。
> **✅ 2026-09-20 完成**（判据数据见总表行）。收官追加两轮：**M4.6 可用性加固**（会话闭环 +
> 编辑效率 + 交互冒烟，[M4.6 计划](../Plans/M4/2026-09-20-m4.6-usability.md)）与
> **M4.7 UI 精美化**（P0/a/b/c/d 全批次，[M4.7 计划](../Plans/M4/2026-09-21-m4.7-ui-polish.md)），
> 手测修复归档 [Reports/2026-09-21-m4.7-handtest-fix-summary.md](../Reports/2026-09-21-m4.7-handtest-fix-summary.md)。阶段正式关闭仅剩
> 真人验收动作：30 分钟零文档走查 + 录屏（清单见
> [Editor-Manual-Test-Guide.md](./Editor-Manual-Test-Guide.md) §5）。

### M5 玩法 + vs-survivor 模板（6–8 周）

技能/弹幕/命中盒/击退 → 拾取磁吸/经验/升级三选一 → 导演波次 → HUD（ImGui + 位图数字）→ 存档 → 默认素材包第一批 → 模板整合。
**验收**：10 分钟完整一局；压测 B 达标；"Play 中调参→改动回灌"或显式禁用提示（ADR 记录）。

### M6a 玩法完善 + 幸存者产品化（4–6 周，2026-09-24 自原 M6 拆出）

> **并行游戏线（本里程碑的成立前提）**：用户幸存者游戏即刻开工——`demo/svr-test` 为工作项目，M6a 的 GUI 级验收即该游戏；游戏侧撞到的引擎卡点逐条 DevLog 登记，按下方批次回灌（"后置项随消费者"纪律的延伸：消费者先跑起来，引擎批次追着喂）。

**WBS（三批依序 + 批③ 迁出；批文件开批时落 `Plans/M6a/`）**：

1. **批⓪ 架构地基**（先行——晚做返工面最大）：`scripts[]` 实体多脚本（M5 余项：ScriptBox 多实例 + `.scene` schema + Inspector 列表 + SDK `AddComponent<LemonBehaviour>` 路由，模板去单脚本规避）；**sprite 引用 GUID 化**（2026-09-23 登记④：`SpriteRenderer` 尾加 `spriteGuid` 字段——零重录口径——+ 场景加载期解析为运行时 spriteId，作者面（Inspector 槽/模板生成器/拖拽）只写 GUID；manifest 丢失/重排导致的引用错位**类别**消除）。**✅ 2026-09-24 完工**（[批文件](../Plans/M6a/2026-09-24-b0-multiscript-guid.md)：多脚本 schema v2 + 同类型唯一 + SDK 双路由（含 op5 DetachScript）+ 模板三拆（移动/战斗/HUD）+ `--smoke-guid` 三难回归第 14 步 + bench-survivor 82fps 不回归）。
2. **批① 表现与打击感**：Animator 状态控制 `Play()`/`Pause()`/`CrossFade()`（M5 余项——受击/攻击/死亡状态切换）；位图数字页 + 伤害飘字通道 + 世界空间血条（恒走 sprite 管线、池化，06 §8 恒定原则）。**✅ 2026-09-24 完工**（[批文件](../Plans/M6a/2026-09-24-b1-combat-feel.md)：Animator2D 尾加换段队列（FIELD_RT 零重录）+ `Lemon.Anim`（Play/Queue/CrossFade/Pause/Resume，纯字段写零 C ABI）+ World 级 `FxChannel`（飘字 256/血条 128 池化）+ `Lemon.Fx` + GameView sprite 管线消费 + 模板受击接线；smoke-anim/smoke-template 扩断言、回归 14/14、bench-survivor fx 饱和 fps=78）。
3. **批② 内容生产**：**数值配置外置**（CSV/JSON 表资产导入 + Inspector 表格查看/微调双轨；与"波次表编辑器"合并评估——表格式编辑器 vs 外置表导入 vs 双轨，开工时 ADR 定形；2026-09-23 登记①）；**AnimationEditor 面板最小版**（时间轴 + 帧序/时长/循环，05 §7 既列——登记②；最小版不足则手写 `.clip` 过渡，可裁剪）；新技能作者路径数据化（登记③）；**存档分档**（slot_N/settings/meta 三通道，06 §10 注记）。
4. **批③ 产品壳 = RmlUi 地基 + 屏幕层**（[ADR-014](../ADR/ADR-014-Game-UI-RmlUi-Integration.md)，2026-09-28 触发条件成立后重定义；原"通用模态面板通道（Cards 泛化）"退役）——**2026-09-29 整体迁出独立为 M6b**（动因：M6a 三线并进混乱，用户拍板；批文件与子批号 ③a–③e 随迁沿用）：③a–③c 已于 M6a 期内 done（渲染地基/字体资产/C# API 波1 机制——③c 收口 smoke-uirml 全链 + script-tests 1699 + 回归 15/15）；余量（③d 前置 UIDocument 场景挂载 → ③d 六屏模板迁移 + L2 默认皮 + 流程状态机档1 → ③e 图鉴；LoadScene 档2 评估）全部归 [M6b](../Plans/M6b/M6b.md) 执行与验收。

**登记项（观察，不扩 scope）**：手柄输入（Steam 发布目标确认 → M6b 追加最小 Gamepad 输入位，随 UI 线迁出）；本地化（v1 中文单语即可，06 §9 Source Generator 移 v1.1）。

**验收**：①用户幸存者项目**全流程零 C++ 可玩**：主菜单 → 一局（≥10 分钟，三选一/Boss）→ 死亡结算 → 重开/回菜单（UI 屏部分由 M6b 承接）；②新增 1 武器 + 1 敌人变体仅靠 prefab + C# + 配置表（引擎零改动演示）；③动画状态 Play 中可切（受击/攻击/死亡，模板内可复现）；④飘字/世界血条开启下 bench-survivor ≥ 45fps（或逐项开销数字入 09 §6.10）；⑤GUID：资产改名/移动 + 删 manifest 重开，场景引用不错位（smoke 断言）；⑥模板 PlayerBehaviour 拆移动/战斗/HUD 三脚本 + `scripts[]` roundtrip；⑦回放：零重录（尾加字段口径）或按 09 §7 推论显式声明重录。

> **M5 收口后登记（2026-09-23 用户反馈轮；2026-09-24 重排后已并入上列批次，原文保留）**：①**数值配置外置**——波次/技能/掉落
> 走 CSV/JSON 配置表资产（Excel/Numbers 编辑 → 导入，Inspector 表格转查看/微调
> 双轨），替代"在 Inspector 里逐格填 16 波"的作者路径；与"波次表编辑器"合并
> 评估（表格式编辑器 vs 外置表导入 vs 双轨，开工时 ADR 定形）。②**AnimationEditor
> 面板**（05 §7 既列）随 TD/VS 模板帧动画需求开工——当前动画创建 = 精灵网格切片
> + `.clip` 资产（批③通道），无时间轴编辑 UI。③新技能作者路径数据化（当前 =
> C# behaviour + prefab + GameMain 注册三件套纯代码面）。④**sprite 引用 GUID 化**
> （批④后修③的治本项）：`SpriteRenderer.spriteId` 是场景/prefab 里最后一个
> "数字资产引用"（clipId/prefabId 已是 GUID 低 32 位）——数字号依赖扫描序/
> manifest 记账，GUID 依赖资产自身身份。方案 = 组件**尾加** `spriteGuid` 字段
> （加字段零重录口径）+ 场景加载时解析为运行时 spriteId（DB 查表），作者面
> （Inspector 槽/模板生成器/拖拽）只写 GUID；spriteId 降级为运行时缓存。残余
> 风险消除：manifest 丢失/损坏后"确定性重排"在资产集变化过（导入过新素材）的
> 项目上仍可能与旧场景引用错位——GUID 化后此类问题类别整体消失。

### M6b 游戏UI产品壳（3–4 周，2026-09-29 自 M6a 批③ 独立）

五子批（子批号沿用；批文件与总览页落 `Plans/M6b/`，[M6b.md](../Plans/M6b/M6b.md)）：③a 渲染地基 ✅ → ③b 字体与资产通道 ✅ → ③c C# API 与波1 机制 ✅（均 M6a 期内完成）→ **③d 前置 UIDocument 场景挂载**（planned：Unity UIDocument 同构粒度——一组件挂一 `.rml` + 进 Play 自动装载双通道 + EnterPlay 归位；[批文件](../Plans/M6b/2026-09-29-b3d-pre-uidocument-scene-mount.md)）→ ③d 模板迁移（卡片/对话/HUD/主菜单/暂停/设置/结算转文档 + L2 最小默认皮 + smoke 随迁）→ ③e 图鉴/收集模板（波1 全量消费者）；流程状态机**档1 = 单场景零引擎改动**，**档2 = LoadScene 独立评估**（档1 不够用再开工，ADR 定夺）。
**验收**：六屏全走 `.rml` + UIDocument 挂载；L2 换皮零代码；图鉴 500 条 ADR-008 预算内；与 M6a 验收① 合流（svr-test 全流程 UI 层零 C++）。
> **2026-09-30：③e 图鉴迁出至 M9**（用户拍板：游戏玩法内容，与 TD 模板同批消费更贴）；M6b 以 ③d-2 + 真人验收收官，验收中"图鉴 500 条预算内"随迁 M9。

### M6c 音频系统（2–3 周，原 M6.5 前移 → 2026-09-29 自 M6b 改号）

miniaudio 后端（00 选型表既定；引入时登记 `THIRD_PARTY.md` + 07 矩阵行）→ 音频资产类型（`.wav`/`.ogg` 导入、GUID/`.meta`、烘焙入 `.baked`——06 §2 类型表补行）→ 2D 声源（距离衰减 + 声像；一次性 SFX + BGM 循环，解码在音频线程/预解码）→ C# `Lemon.Audio`（Play/Stop/音量/分组，批量边界纪律同 04）→ 编辑器集成（AssetBrowser 试听、AudioSource 组件 Inspector 槽、Play 内混音面板最小版）。
**验收**：总表判据 + 模板一局全程有声 + 无音频设备不崩（CI 无头可跑）。
> **2026-09-30 开工**：实施计划 [Plans/M6c/M6c.md](../Plans/M6c/M6c.md)（批⓪–批④ 五批拆解，12–16 工作日）；音频架构与 `.baked` 容器 v1 定形 [ADR-015](../ADR/ADR-015-Audio-System-And-Baked-Format.md)（D1–D4 拍板后批⓪ 动工）；事件流水 [DevLog](../DevLog/2026-09-30-m6c-kickoff-design.md)。
> **2026-10-01 收官（真人验收过）**：批⓪–批④ 全部落码（两日完成，远快于预估——miniaudio 后端成熟 + ADR-015 前置定形）。四判据机器面全过：100 并发 0.0092ms（批⓪）/ 无设备不崩 + `LEMON_AUDIO=off` 回归步（批③）/ 模板全程有声——CC0 七件实装 + `aud(mount=7 pause=5 resume=6)` 冒烟位（批④）/ bench-survivor fps=82 ≥ M6b 基线 78 零降级。真人验收清单六条 2026-10-01 过（初步走查 + 暂停热修复测；[验收记录](../DevLog/2026-10-01-acceptance-m6c-b4.md)）——**里程碑收官，下一档 M7a**。
> **2026-09-30 排序确认（用户拍板）**：音频先于 M7 出包主体开工（对调原建议的第 1/2 批）——.baked 音频资产类型随本里程碑定形，M7 packager 一次做全类型。
> **2026-09-24 登记**（[全栈审查](../Reports/2026-09-24-code-review-546a755.md) §7 缺口）：此前 M0–M8 无任何音频引擎侧条目——00 选型表仅一句 miniaudio、风险 #6 仅素材侧提及，属规划外缺口。范围裁剪（不做 DSP 图/中间件/3D 空间化）与砍单顺序 §4 一致。
> **2026-09-24 前移改号**：原排 M6 与 M7 之间（M7 packager 依赖音频资产类型先行，该依赖不变）；重排后提前至当时 M6b——幸存者产品（M6a 产出）与 TD 模板两个消费者都在其后拿到声音。**2026-09-29 再改号 M6c**：UI 线独立占用 M6b（见文首重排注记）。

### M9 Tilemap + tower-defense 模板（5–7 周，2026-09-30 自 M6d 后移；原 2026-09-29 自 M6c 改号）

Tilemap 数据 + chunk 烘焙渲染 → 碰撞层 → 自动瓦片 + TilePalette/笔刷 → FlowField + A* → 放置状态机（塔防摆塔）→ TD 模板整合 + 图鉴/收集模板（自 M6b ③e 迁入）。
**验收**：TD 10 波通关；千怪流场 ≤ 2ms；自动瓦片 47 变体正确；图鉴 500 条 ADR-008 预算内（随迁判据）。
> **2026-11-07 开工（用户开工令）**：批⓪ 规划设计落账——[M9.md](../Plans/M9/M9.md) 批次拆解（⓪–⑨）+ [批⓪ 设计定形](../Plans/M9/2026-11-07-b0-design-and-kickoff.md)（数据形状/接口面提案 + D1–D10：渲染路径 A chunk 烘焙 / 4 邻域流场 / Scene 级数据落位避 #L39 / 千怪 2ms 口径 / 单层裁剪 / 笔刷五件 / 刷怪工厂不改 / 波次消费组件 / 走查窗口并行 / 素材兜底）；**2026-11-08 用户整批追认 → [ADR-021](../ADR/ADR-021-Tilemap-Data-Rendering-Navigation.md) 落账 + 02/03/05/06 修订注记生效**（评审轮 r1：[快照](../Reports/2026-11-07-m9-b0-plan-review.md)，P2×3+P3×4 全采纳 + 复审三加固），批① 待开工令。[开工 DevLog](../DevLog/2026-11-07-m9-kickoff-design.md) · [追认 DevLog](../DevLog/2026-11-08-m9-ratify-adr021.md)。
> **2026-11-09 批② 机器面 ✅**：chunk 烘焙渲染（路径 A）+ 碰撞网格钳制——SceneExtractor tilemap 通道（≤4 chunk/帧、指针+TilemapGen 双键绑定、tier 8 垫底）+ walkable 派生/轴分离滑墙 + `ResolveTilemap` 七接线点 + SDK `Lemon.Tilemap` 三槽（vtable 63）+ packager hex 引用形 + `--smoke-tilemap`（Edit vs Play gameRT 逐位同 + 三像素 + ExitPlay 复原，回归 full 29→30 步）。实现期修既有缺陷 Renderable 槽匹配漏 orderTier（M8 批⑤ 引入 tier 时漏比——同页跨档内容被并入首成员档位）。门禁：engine-tests 35,682（+61）/ script-tests 2,069（+5）/ 金回放三档零重录 / 回归 full 30/30 / bench-survivor 77。[批文件](../Plans/M9/2026-11-09-b2-chunk-render-collision.md) · [DevLog](../DevLog/2026-11-09-m9-b2-chunk-render-collision.md)。**批③ 待开工令**。
> **2026-11-10 收口（review + 重排）**：批① ✅（Tilemap 数据/RLE/.tileset/StateHash 空态零字节）、插队 Q1 ✅（hex guid 桥内单源）、批③ ✅（47 变体 + 3×3 落笔重算 + 程序化素材）、批④ ✅（TilePalette 五工具 + 笔画 Undo + `--smoke-tile`，回归 30→31 步）、批⑤ ✅（FlowField 积分场 + FlowFollower/NavGoal/NavBlocker + NavigationSystem 摊销重建 + 流场箭头 overlay + `bench-td-flow` 千怪 0.030/0.040ms ≤2ms + 金回放三档零重录）。批⑤ 已分面提交（`feat`/`docs` 两 commit），门禁实证落盘 `build/ci-reports/2026-11-10-m9-b5-baseline.log`（回归 30 绿 + anim 抖动族隔离三连绿 = 31 步口径全绿）；基线 = engine-tests 35,842 / script-tests 2,085 / vtable 63 / ctest 4/4。**review 修复批**（旧瓦残留 / u16 饱和 / 签名有序依赖 + 防回归夹具，engine-tests 35,851）见 [review DevLog](../DevLog/2026-11-10-m9-b5-review-fixes.md)。**排期改判（用户「按建议执行」）**：已完成 6 批全是引擎/编辑器地基、零可玩交付 → 批⑥ 收缩后置（A*/FindPath/Lemon.Nav 无 TD 消费者且会把 vtable 推到 ~70、逼近拆表线 72），**批⑦ TD 10 波通关提前为下一批**，关键链 = ⓪→①→②→⑤→⑦→⑧→⑨，[批⑦ 批文件](../Plans/M9/2026-11-10-b7-td-template.md)。08 四条判据已兑现 2/4（千怪 ≤2ms、47 变体），余 2 条在 ⑦⑧。
> **2026-11-10 批⑦ ⑦a ✅（TD 模板骨架，[批文件](../Plans/M9/2026-11-10-b7-td-template.md)）**：新增 `Editor/Templates/TdTemplateGen.{h,cpp}` 纯文件生成器 + `Templates/tower-defense/` 产物（40×24 S 形 tilemap、3 瓦程序化 tileset、10 波 WaveDirector、基地 NavGoal、6 座预摆塔、三塔型 prefab、C# 脚本域）+ `--gen-td-template` CLI + 向导第 3 分支；回归 full 31→**33 步**（`td-template regen` 重生成逐字节同源 + `td-template smoke` 装载/Play `[td] ready`）。**⑦b 未开工**：代码核实引擎侧无「怪到基地扣血/胜利/金币掉落」闭环信号、`UiEvent.Wx/Wy` 恒 0（开工前 §3.3 的点击换算方案不成立），10 波通关需重新设计 C# 状态机（批文件 §3.3/§5），故「**TD 10 波通关**」判据**未勾销**。
> **2026-11-13 批⑨ 段收官 ✅（机器面 + 文档面；真人走查 = 用户窗口）**：[批文件](../Plans/M9/2026-11-13-b9-closeout.md) · [收官 DevLog](../DevLog/2026-11-13-m9-closeout.md)——三门禁全绿（回归 full **34/34**、bench-survivor **84**、bench-td-flow **0.038/0.041ms ≤2ms**）+ **bench-td-flow 防假 PASS 闸**（spawn 满员 ∧ moved≥95%；短帧/超量 spawn 反向自证红，b5 review #6 关账）+ [真人走查清单](../Plans/M9/2026-11-13-walkthrough-m9.md)（待用户窗口）+ Manual [15-tilemap](../Manual/15-tilemap.md)/[16-tower-defense](../Manual/16-tower-defense.md) 两页 + `build-manual` **16 页零错**；金回放三档 mismatches=0 / ctest 4/4 / engine-tests **35,851** / script-tests 2,104 / vtable 63。**M9 四条 08 判据机器面全勾销；真人走查不阻塞 M7b**。
> **2026-09-24 重排注**：自原 M6 拆出（通用件归 M6a/M6b）；"波次表编辑器"并入 M6a 批② 配置表 ADR 定形，本里程碑只消费其产出；bench-survivor"直接用默认素材"接轨（06 §7 注记）随本里程碑 tileset 素材与模板打包落地。
> **2026-09-30 后移注**：Windows + 独立二进制 + 出包优先（[评审建议书](../Reports/2026-09-30-engineering-recommendations.md) R1——"能跑起来的独立 demo"边际收益最高）。历史文件中"挂 M6d"字样按 M9 读取。

### M7 发布管线（4 周，2026-09-30 拆 M7a/M7b）

**M7a 独立运行时 + 最简出包（先）**：`Engine/Assets` 运行时资产层（stb_image 解码换 TU 编入 `lemon-engine`、图集烘焙 `.baked` 读写、GUID/manifest 运行时只读——[评审](../Reports/2026-09-30-architecture-and-defect-review.md) §5.4：当前运行时零 PNG 解码能力，资产库住在 lemon-editor-core，本里程碑的真实前置不是打包脚本）→ `Engine/Entry/GameEntry` + `add_executable(lemon-game)`（ADR-005 同源双入口兑现；Play 从"运行游戏的唯一方式"降级为编辑器特权）→ packager 最简形态（目录拷贝 + manifest，不做压缩/加密/增量）。缺陷第二批（数据完整性：D6/D7/D8/M21/M22–M25）随本段穿插。
**M7b 发行侧（后，真包后再议）**：Steam 集成（steamworks 动态加载 + 云档 + 成就）→ .baked 资源校验 → 安装器 → 安装包回归（干净 Win 虚拟机）。
**验收**：M7a——干净 mac+Win 机 `lemon-game --project demo/svr-test` 跑满 60 帧、四屏全流程零 C++、`git clean -xfd` 后无需 `.lemon/` 缓存（[评审建议书](../Reports/2026-09-30-engineering-recommendations.md) R1 判据）；M7b——出包上传 depot 成功；干净机安装即玩；云档冲突策略生效。
> **M7a 代码面收官（2026-10-06 批⑧）**：批⓪–批⑧ 三日全落（[M7a.md](../Plans/M7a/M7a.md)）——ADR-016 + entryScene → 缺陷第二批 → `Engine/Assets` 资产读取核心 → Play 装配下沉（金回放跨版本零重录实证）→ GameEntry/lemon-game 竖切 → packager mac → 图集 `LAT1` → Windows 真机收口（W1–W4/W6/W7 全过；W5 真机 GPU 待物理机窗口，不阻塞）→ 收官（CI 每日回归工具 = 本机 `Tools/ci-daily.sh` + GitHub win job（**2026-10-07 用户改拍板手动档**，定时撤/模板留档）、回归 20 步含 bench-survivor 门禁 fps≥76.5、09 §9 门禁分流三条全清、文档五区落账）。判据机器面：mac 干净包四屏零 C++ fps=428（批⑤）+ Win lavapipe 包双击即玩（W4）+ manifest 回退扫描（批②④）。模板真人验收两轮过（批④⑤）；**svr-test 主项目真人总成 V1–V3 ✅ 2026-10-07 用户过**（批⑧ 清单，[验收记录](../DevLog/2026-10-07-acceptance-m7a-b8-v1-v3.md)）——**M7a 全闭**。M7b 移交清单见 [批⑧ 批文件](../Plans/M7a/2026-10-06-b8-closeout.md) §2。
> **开工前置（Gate C，2026-09-24 登记——[全栈审查](../Reports/2026-09-24-code-review-546a755.md) F-13/F-11）**：① CI 落地（09 §9：macOS runner 先行，push 全量逻辑测试 + 每日编辑器回归与性能基线门）；② Windows 编译阻断项清零（07 §3.6 清单——"补一个 win preset 就能编"不成立）。**2026-09-30 第 0 批处置**：macOS push 门禁 workflow 落 `.github/workflows/ci.yml`（每日回归/性能基线门禁与 Windows runner 仍待）；07 §3.6 五条阻断全数清 + `win` preset 入 CMakePresets——**真机 Windows 编译验证仍待首次**（macOS 侧只能保证不回归）。明细见 [DevLog](../DevLog/2026-09-30-b0-gate-c-and-defect-batch1.md)。**两项尾巴批⑦⑧ 补齐（2026-10-05/06）**：真机编译 W1/W2 ✅（VM 全量构建 + ctest 4/4）；每日回归/性能门禁工具 ✅（批⑧：`Tools/ci-daily.sh` 一键 + 回归第 20 步 fps 门禁；**2026-10-07 用户改拍板手动档**——定时撤、工具留，09 §9）。
> **排序约束（2026-09-30 用户拍板）**：M6c 音频先于 M7a 开工。
> **2026-10-07 重排（用户拍板）**：M7b 发行侧后移至 M9 之后（引擎与编辑器功能优先——出包能力已具备、发行未启动）；新增档位 M7c 接续 M7a 执行，新序 = M7c → M8 → M9 → M7b。见文首注记与 [DevLog](../DevLog/2026-10-07-roadmap-reorder-m7b-deferred.md)。
> **2026-11-16 开工收窄（用户拍板，[ADR-022](../ADR/ADR-022-M7b-Packaging-Local-First-Steam-Deferred.md)）**：M7b 批⓪ 设计定形（[M7b.md](../Plans/M7b/M7b.md)）+ D1–D12 全数拍板——P1 Steam 账户 / P2 Apple Developer = 暂无，**段收窄 = 打包强化先行**（批①–⑥：存档 OS 用户目录 / 资源校验 / zip·NSIS·`.app` / 干净机 VM 安装回归 / C# 保护评估 → ⑨ 收官），**Steam 集成/云档/成就/depot（批⑦⑧）挂起后置**至"账号到位 ∧ 真实可玩游戏达成"再重排（本地单机优先——整套出包→安装→可玩流程先跑通；后续分发平台不返工：运行时 Steam 面隔离于 `Engine/Platform/Steam/` 动态加载，zip/安装器零 Steam 依赖）。判据三态落账：**"干净机安装即玩"= 打包强化段收口**；"depot 上传成功 / 云档冲突策略生效"= 转后续段注记（⑦⑧ 重排时勾销）。过程 [重排 DevLog](../DevLog/2026-11-16-m7b-b0-reorder-packaging-first.md) · [追认 DevLog](../DevLog/2026-11-16-m7b-b0-ratify-adr022.md)。
>
> **2026-11-20 段后支持批 S2 立项（用户拍板，ADR-022 追记）**：**mac 分发 = 非目标**（Windows 分发唯一；P2 转非目标、win→mac 出包方向关闭、`.app` = 开发自测面）；**编辑器打包入口 = S2**（批① = VM 农场编排 CLI `tools/package-win.sh` 入库——mac 开发机→Windows 包，批⑤ prlctl 自动化编目化，不做 zig/mingw 交叉编译；批② = 编辑器 PackagePanel 薄壳）——判据 = CLI 真包 E2E（svr-test zip+NSIS 双产物）+ 回归 package-win-dry 步 + 批② 面板冒烟步。
>
> **2026-11-27 打包强化段收官 ✅（机器面；真人走查 = 用户窗口）**：批⓪①–⑥+⑨ 全落（[M7b.md](../Plans/M7b/M7b.md) · [收官 DevLog](../DevLog/2026-11-27-m7b-closeout.md)）——存档 OS 用户目录（①）/ 资源校验 FNV1a64 坏文件拒启（②）/ zip 交底 + 压缩率实测表（③）/ NSIS·`.app` 安装器（④）/ 干净 VM 安装回归轮 ×2 一致（⑤）/ C# 保护评估 D6-1 拍板 = 案 C 不做（⑥，[报告](../Reports/2026-11-26-m7b-b6-eval-registrations.md)）/ 三门禁终测 + 金回放三档 + Manual [17-distribution](../Manual/17-distribution.md) + [真人走查清单](../Plans/M7b/2026-11-27-walkthrough-m7b.md)（⑨）；段后 S2 支持批①②（VM 农场 CLI + 编辑器打包面板）✅ 2026-11-20。**判据"干净机安装即玩"勾销（④⑤ 承接）；"depot 上传成功 / 云档冲突策略生效"转后续段注记（⑦⑧ 维持挂起，重排条件 = P1 账号 ∧ 真实可玩游戏；steamcmd/depot vdf 配方留批⓪ 备查）**。

### M8 光照与打磨（4 周）

> **当前活跃段（M7c 收官 2026-10-10 起）**；批⑪ 设计债登记块（下）随本段按触发条件消费。
> **2026-10-11 设计变更（用户拍板）**：光照实现路线由"法线 RT 裁剪延迟（Luma 直译）"改为**光贴图合成 + Light2D 组件模型**（yami 渲染架构 + Unity 组件粒度，实现原创不拷代码）——动因 = 像素风素材无法线贴图致法线方案视觉收益不成立 + MRT/变线管理成本高；法线路径转二阶段触发。D1–D8 全表与 Non-goals 见 [ADR-019](../ADR/ADR-019-Light2D-Lightmap-Component.md)，02 §8 已按此重写。

光贴图光照（ambient + 点/锥光/蒙版光 + blob 阴影；Light2D/BlobShadow2D 组件，[ADR-019](../ADR/ADR-019-Light2D-Lightmap-Component.md)；批次拆解 [M8.md](../Plans/M8/M8.md)：⓪ 设计落账→① 组件→② 编辑器竖切→③ lemon-game+蒙版+blob+SDK→④ 后处理链）→ 后处理链（bloom/冲击波/色调，复用同一全屏 pass 设施）→ 性能终测（压测 A + **2h soak 长时稳定**：内存曲线平/零崩溃，崩溃转 dump 体系登记）→ 文档站 v1（使用手册，yami Documentation 对标的最小版）→ incremental 模板（若余量，否则移 v1.1）。
**验收**：压测 A 全绿；光照默认关闭零成本；soak 达标。**（2026-10-14 批⑥ 终表：压测 A 全绿 ✅（三跑 91/90/91）；零崩溃 ✅（转储登记零新增）；soak 内存曲线 ✅ 按引擎侧口径——引擎自有内存面零增长实证 + Windows 同构 61min 零斜率反证，mac 侧 +44.5MB/h 为 macOS SkyLight 系统行为（#R1 环境豁免收口，用户拍板）；[定位报告](../DevLog/2026-10-13-r1-soak-leak-diagnosis.md)、[Windows 反证](../DevLog/2026-10-14-r1-windows-counterproof.md)。）**

> **架构债登记（2026-10-09，[引擎评审](../Reports/2026-10-09-engine-code-review.md) M23/L34/L39；D4 追认）**——只登记不修码，触发条件成立即启动（届时按条目立 ADR）：
> - **#M23 C++/C# 边界 vtable god-interface**（双侧手工逐字节镜像；登记时 59 槽，批⑬a 尾追 animEventIdByName 后 60——距 ≥72 阈值余 12）：当前以表尾追加 + LegacyFrozenBytes 冻结区 + 判空降级纪律管理。**触发 = 槽位数 ≥ 72 或发生一次双侧不同步回归** → 启动按域拆表（分组 + 版本化），占位 [ADR-018](../ADR/ADR-018-Script-Boundary-Vtable-Split-Placeholder.md)。
> - **#L34 Assets↔Renderer 头文件级双向依赖**：目录分层纪律注记维持。**触发 = M8 光照批需在 Renderer 内新增对 Assets 类型的包含时** → 抽共享叶子或倒置依赖。**（2026-10-11 注记：ADR-019 光贴图方案下蒙版光源走 spriteId/AtlasRegistry 先例，Renderer 预计无需包含 Assets 类型——本债预计不触发，登记保留。）**
> - **#L39 World 通道聚合 hub**（15 头 / 按值持 8+ 非 ECS 通道）：**触发 = M9 需新增第 9 个通道或出现包含编译时长恶化可测** → 通道注册表/接口化。
> 修复进度跟踪在 [M7c 批⑪](../Plans/M7c/2026-10-09-b11-engine-review-fixes.md)；三条债不随批⑪ 修码。
>
> **2026-10-10 扩充（b11d 收口，[DevLog](../DevLog/2026-10-10-m7c-b11d-lowfixes-and-reg.md)）**——评审 L 类评估后不修码的 10 项 + 1 验证项，各附触发条件（小修面已在 b11a–d 清完，以下为有余量再动项）：
> - **#M4 批量纹理上传 Windows 验证**：UploadTextures API 已落地，mac/MoltenVK 实测负收益（单一大提交的编码器切换开销 > waitIdle 节省；dev 装载 111 张三态对比见 b11c DevLog）调用方保持单张。**触发 = M8 压测 A 前的 Windows 真机一轮** → 正收益则 TextureStore/AtlasStore 切批量。**（2026-10-12 批⑥ 注记：mac 侧数字与该决策解耦——切换只影响 Windows 运行路径；压测 A mac 三跑已过（fps=91/90/91），Windows 轮 = 批⑥ D 组独立三态对比，不阻塞 mac 侧收口。）**
> - **#L3 DrawTextEx/TextWidthEx 每调用堆分配**：cps vector → 线程局部 scratch 复用。**触发 = M8 后处理批触碰 BitmapFont 或飘字压测显分配热点**。
> - **#L5 ComputeStateHash 字段名重复哈希**：组件级预哈希（注意哈希流布局变更 = 既有回放文件不兼容，内部格式变更需迁移判据）。**触发 = M8 soak 前回放录制耗时成瓶颈**。**（2026-10-12 批⑥ 探针关账 ✅：`TestLightStateHashCostProbe` 实测——真实规模 10 灯逐帧双字段写 1.6µs/帧（增量 1.1µs ≈ 500µs 阈值的 0.2%）、10000 灯 1119µs/帧纯线性（≈0.11µs/灯；压测 A 真实上限 64 灯 ≈7µs）——四数量级余量，组件级预哈希不立项；[DevLog](../DevLog/2026-10-12-m8-b6-stress-a-and-soak.md) §2。）**
> - **#L8 DDOL 幸存判定逐实体上行祖先链**：DDOL 根 DFS 标记幸存集合替代上行链（CollectTree 原语已有）。**触发 = 换场尖峰压测显示清场段占比可测**。
> - **#L10 场景档案只增不减**：sceneRecords_ 句柄→下标哈希索引（复用句柄方案触碰回放发号语义，先只做索引）。**触发 = soak 2h 换场千次级场景的 FindSceneRecord 线性扫成点**。
> - **#L16 飘字数字格式化分配**：真零分配需 native 表加 char*/float 直写变体（SDK string marshal 链改造）。**触发 = M8 GC 压测显示战斗飘字 Gen0 分配占比**。
> - **#L20 PackAtlasPages 未关页弃用**：维护未关页列表重试装箱（现有 3 页断言需同步改）。**触发 = bindless 槽位（256）逼近实测占用 2/3**。**（2026-10-11 M8 批② 记账：光贴图 sceneRT/lightRT 占高位槽 250/251（+2，建 RT 时绑一次）——编辑器壳实测占用仍远低于 2/3 线，未近界继续记账。）**
> - **#L26 UI ops 逐参数物化 string**：arena 层 string_view 直读（与 Clone() 大头差 1–2 个数量级）。**触发 = UI 压测 op 段显式计时热点**。
> - **#L32 ParallelFor packaged_task 开销**：现网块粒度（256–2048）下派发开销远小于块工作量。**触发 = M8 细粒度并行（<128 grain）实验**。
>
> **2026-11-10 扩充（M9 批⑤ review，[DevLog](../DevLog/2026-11-10-m9-b5-review-fixes.md) §4）**——8 项低危按同款「只登记不修码、触发条件成立即启动」治理，逐条可判定触发条件与批位见该 DevLog 表格，不在本页重复列。汇总判定：**批⑦ 之前一项都不修**（M9 前 6 批仍零可玩交付，8 项中 7 项属引擎侧健壮性、不服务「开箱即用游戏交付」，且触发条件均未成立；例如 Movement 穿墙阈值 1920 px/s vs 模板弹丸 300 / 怪 60–120 px/s，差 1–2 个数量级）。唯一给明确批位 = `bench-td-flow` 位移断言（防「零工作假 PASS」，归批⑨ 收官门禁批，~10 行）；hex guid 单源收尾判 **YAGNI 不做**（Q1 已收桥内危险份，余 3 处语义独立）；64 槽 key / 大图首载沿用 [M9.md §5](../Plans/M9/M9.md) 既有触发登记，不重复立批。
> - **#L33 LogMsg 无级别门控**：LEMON_LOG_LEVEL 环境变量（LEMON_AUDIO 同款先例）。**触发 = soak/压测日志量影响观测或性能**。
> - **#L38 AudioSystem::Tick bindings_ 线性扫描**：bindings_ 换 EnttIndex 位索引（SlotMap+version 校验先例）。**触发 = AudioSource 实体数百级且 tick 计时显热点**。
>
> **2026-10-13 登记（批⑥ soak 归因收口，[DevLog](../DevLog/2026-10-12-m8-b6-stress-a-and-soak.md) §5）**——新发现运行时缺陷（非评审存量）：
> - **#R1 soak RSS 逐帧线性泄漏（≈215B/帧 @60fps = 44.5MB/h）—— ✅ 2026-10-14 收口（环境豁免，用户拍板）**：lemon-game Grass 全链 2h47m（v5 轮）稳态段完美线性 R²=1.0000；归因全案 = ①引擎自有内存面全干净（malloc 堆两拍零增长/GC 托管 +2.8KB/s 运行时内部/GPU 驱动堆平）②增长实体 = 64KB VM_ALLOCATE 块、分配现场在 SkyLight 私有框架内（`leaks`=0 有引用）③触发 = PlayerBehaviour×DayNightCycle 双全功能脚本组合 × 窗口焦点/可见性门控 ④**Windows 同构 61min 反证零斜率（+1.5~2.7MB/h 噪声 vs mac +44.5MB/h R²=1.0）——mac 特有性坐实**。判定：macOS 系统侧行为（疑似 SkyLight 缺陷被特定调用模式触发），引擎侧无泄漏；M8 出口判据"soak 2h 内存曲线平"按引擎侧口径勾销（win 轮佐证）；Apple 侧根因归因（Instruments，需完整 Xcode）留可选不阻塞。[定位报告](../DevLog/2026-10-13-r1-soak-leak-diagnosis.md)、[Windows 反证](../DevLog/2026-10-14-r1-windows-counterproof.md)。

### M10 RmlUi 体验对齐 UiDx（6 批，2026-11-22 立项）

- 总览/批次表/判据映射/架构债对表 = [M10.md](../Plans/M10/M10.md)（枢纽页），D1–D10 权威文本 = [ADR-023](../ADR/ADR-023-M10-UiDx-Binding-Preview-Localization.md)。
- 关键链 ⓪→②→③（② 声明式绑定 = 价值核心）；①④ 独立可并行；⑤ 收尾含 ADR-014 D5 悬案（RtUi 通道去留）执行。执行序排 M7b 批⑥+⑨ 之后，无代码耦合。
- 机制面纪律：op/事件尾加走 M2 arena 通道（ADR-014 D2"新增须矩阵加行 + ADR"）；**vtable 63 零新增**为全段门禁（预估 0 新增，push 方向）；机制之外默认答案 = 资产（UiKit 零 L1 为正向示范）。
- **批② ✅ 机器面（2026-11-23）**：声明式绑定全链（PlayerHud 绑定式重写零 SetText，稳态 op=0；T2 Δ=0.284ms<1ms 钉 09 §9）；**批③ ✅ 机器面（2026-11-23）**：零代码 UiKit 五件套入库（`Templates/Shared/UiKit/`，`Engine/` 零 diff 实证）+ 向导勾选 + vs/TD 模板换用，`--smoke-uikit` 入回归（full 43→**44**）——"向导勾选 UiKit 后零手写得主菜单/暂停/HUD 且 Engine/ 零 diff"判据已闭环；**批① ✅ 机器面（2026-11-23）**：非 Play UI 实时预览（GameView Ui 预览卡片 + 渲染门控扩展同一 gameUi_ 钩 + 输入解门控键盘不注入），**T3 微验证钉板**（预览帧 vs Play 帧 gameRT 逐位同 = 渲染无分叉实证），`--smoke-uipreview` 入回归（full 44→**45**）——"非 Play 改 .rml 预览即见效（双截帧 diff）"判据已闭环；**批④ ✅ 机器面（2026-11-23）**：游戏文本本地化（{{tr:key}} 装载期替换 + .tab locale 表 + SetLocale op + SDK Localization 复用 Table 导出面），`--smoke-uiloc` 入回归（full 45→**46**），模板 UI 全量走表（zh 行 = 现役文本逐字，既有探针零迁移）——"zh/en 切换冒烟"判据已闭环；**批⑤ ✅ 机器面（2026-11-23）**：调试与悬案收口（UI.Dump 探针 + 绑定诊断汇总——C++ 探针面零 vtable + `--ui-dump` 观察口；**D8 按推荐案执行**——RtUiCards 卡片通道全退役 vtable 63→**61** 中段删槽双侧镜像、`Lemon.Ui.Set`→数据桥兼容层保留（槽 + 叠画过渡呈现面）、demo/svr-test 卡片流迁 cards.rml 文档线；**ADR-014 D5 悬案勾销落账**）——五判据全闭环。**段收官（机器面 ✅ 2026-11-23；真人走查 = 用户窗口，[走查清单](../Plans/M10/2026-11-23-walkthrough-m10.md)）**。

### M11 资源面板与文件对话框重设计（6 批，2026-11-26 立项）

- 总览/批次表/判据映射 = [M11.md](../Plans/M11/M11.md)（枢纽页），D1–D19 权威文本 = [ADR-024](../ADR/ADR-024-AssetBrowser-And-FilePicker-Redesign.md)；设计稿与 SVG 原型 = [批⓪](../Plans/M11/2026-11-26-b0-design-and-kickoff.md)（`docs/AssetBrowser/`）。
- 关键链 ⓪→①→②→③（① = 抽共用内容视图与选择模型，纯抽取无行为变化；② 骨架；③ 操作 + 文件夹一等公民）；④ 拖放移动、⑤ 对话框重构在 ① 之后可并行。
- 机制面纪律：**不新增面板**（05 §3 面板集冻结不破）、不用系统原生对话框、不引图标字体（续走 M4.7 自绘图标）、`Engine/` 零 diff；Delete 捕获走现成的 `IEditorPanel::CapturesGlobalKeys`；移动/重命名走现成的 GUID + `.meta` 随行通路。
- 冒烟钩子处置：`crumbAssets` / `assets.folder.<name>` / `picker.tile<i>` / `picker.open` / `picker.cancel` 等保留名字与语义，布局换则重锚。
- **批⓪–⑤ ✅ 机器面（2026-11-27）**：面板五区（左目录树 + 顶部一行导航 + 底部操作栏 + 右键菜单 + 表格区归位）与对话框五区（导航条 / 工具条 / 侧栏 / 内容 / 底部条）全落位；共用视图 `av::Grid/av::List/SelectionModel` 双消费（D16）；图集净增 26 枚自绘图标（D17）；文件夹一等公民（实盘枚举 + 三接口）；Delete 捕获 / 就地重命名 / 删除确认 / 拖放移动 / 覆盖二次确认全兑现。门禁：回归 full **47/47** rc=0（build/mac-m11）/ 单测 **36,058** / i18n **649/649** / `Engine/` 零 diff / T1–T3 钉板（T2 = 万级夹具 12,000 资产 OnGui avg **0.100ms/帧**，目标 <1ms）/ 截帧 16+8 张对照两原型逐项吻合（3 处偏差当场修复）；总账与坑 = [DevLog](../DevLog/2026-11-27-m11-asset-browser-filepicker-v2.md)。真人走查 = 用户窗口。
### M12 精确排序 + 多层瓦片地图（7 批，2026-11-27 立项）

- 总览/批次表/判据映射/架构债对表 = [M12.md](../Plans/M12/M12.md)（枢纽页）；权威文本 = [ADR-026](../ADR/ADR-026-Sprite-Sort-Exact-Order.md)（排序改版 D1–D7）/ [ADR-027](../ADR/ADR-027-Tilemap-Layers.md)（多层瓦片 D1–D13，推翻 ADR-021 D5）；设计稿与复审核实记录 = [批⓪](../Plans/M12/2026-11-27-b0-design-and-kickoff.md)（`docs/TilemapLayers/`）。
- 起因：多层瓦片需要每层独立 tileset，而图层要垫在实体下或盖在实体上受排序契约约束（同档位跨图集页的先后由批哈希定）。用户拍板采用通用做法（先排序后合批）。spike（[报告](../Reports/2026-11-27-sort-exact-spike.md)）：不开 Y 排序没有可测出的代价，开 Y 排序 5 万可见包 +0.9ms。
- 关键链 ⓪→①→③→④→⑤→⑥；②（按 Y 排序）只依赖 ①，独立兑现 [G5](../Plans/M9/2026-11-26-q2-combat-scene-validation.md)。
- 机制面纪律：组件布局不变（按 Y 排序走 `SpriteRenderer.flags` bit3）；native vtable 只 +1（61 → 62）；金回放零重录；旧档迁移后画面与碰撞不变；不新增面板；场景 schemaVersion 2 → 3。
- **批⓪ ✅（2026-11-27）**：文档面全落（ADR ×2 + ADR-021 修订注记 + 02/03/04/05/06 修订注记 + 设计稿四张 + spike 报告）；引擎代码零入库。**批① ✅ 2026-11-28 机器面**（精确排序：单测 35,946 / full 47/47 / bench 61fps）。**批② ✅ 2026-11-28 机器面**（按 Y 排序：flags bit3 + G5 `--smoke-ysort`；单测 35,961 / full 47/48（nsi 环境红）/ 诊断 61–63fps）。**批③ ✅ 2026-11-28 机器面**（多层数据面：`layers[]` + 哨兵 + 场景 v3 迁移 + 逐层解析/渲染 + SDK vtable 62；单测 36,036 / script-tests 2,157 / 金回放三档 / smoke 两步；回归 full **47/48**（唯一红 = nsi-template 本机 makensis 3.13 环境坏））。**批④–⑥ 待开工令**。

### M13 项目视口与设计分辨率（3 批，2026-11-28 立项）

- 总览/批次表/判据映射 = [M13.md](../Plans/M13/M13.md)（枢纽页）；权威文本 = [ADR-028](../ADR/ADR-028-Viewport-And-Design-Resolution.md)（视口/设计分辨率 D1–D10）；规划设计 = [批⓪](../Plans/M13/2026-11-28-b0-viewport-design.md)。
- 起因：用户发现引擎无视口/分辨率配置——窗口 1280×720、相机半高 360、UI dp 参考高 720 写死，可见世界完全由窗口尺寸决定。方案 check-in 定三项：项目级设计分辨率 / 缺字段保持旧行为 / keep·expand·fill；随后「按推荐」整批追认。
- 关键链 ⓪→①→②→③；① 的 `FitViewport` 与 `project.lemon` schema 是 ②③ 前置。
- 机制面纪律：无 `viewport` 的既有工程行为逐位不变；设计分辨率 = 世界/UI 单位参考，不强制渲染像素（原生分辨率 + 矩形裁剪）；vtable 零新增；场景/资产 schema 不变；金回放零重录；面板集冻结不破。
- **批⓪ ✅（2026-11-28）**：文档面全落（ADR-028 + M13 枢纽 + 02/05/06 修订注记 + 规划设计 + 立项 DevLog）；引擎代码零入库。
- **批① ✅ 机器面 2026-12-01**：`ProjectFile.viewport` 解析 + `FitViewport` + 运行时窗口/相机/letterbox/UI dp/指针 IME + RHI `ClearRegion` + 运行时 `--smoke-viewport`（[批文件](../Plans/M13/2026-12-01-b1-data-runtime.md)）。
- **批② ✅ 机器面 2026-12-01**：`EditorContext` viewport + GameView「项目（W×H）」/画布比/参考高 + SceneView 参考高 + gameUi dp + 编辑器 `--smoke-viewport` 五项探针（无配置保持 16:9——check-in；ADR D7 括注订正）（[批文件](../Plans/M13/2026-12-01-b2-editor.md)）。
- **批③ ✅ 机器面 2026-12-01**：blank/模板默认 viewport + 模板携带（wiz/parse 双位锁）+ 两套生成器同源 + Manual 02/03 与 02/05/06 落地注 + 走查清单（[批文件](../Plans/M13/2026-12-01-b3-closeout.md) · [走查清单](../Plans/M13/2026-12-01-walkthrough-m13.md)）。**M13 段机器面收官；真人观感 = 用户窗口。**

### M14 瓦片地图创作体验升级（7 批，2026-11-28 立项）

- 总览/批次表/判据映射 = [M14.md](../Plans/M14/M14.md)；权威文本 = [ADR-029](../ADR/ADR-029-Dual-Grid-Terrain-Layers-And-Sheet-Tilesets.md)（双网格地形层 + 整图瓦片集 D1–D13）；调研 = [调研总纲](../Reports/2026-11-28-tilemap-authoring-research.md)。
- 起因：用户审 M12 后指出缺「导入一张图集」的整图瓦片集能力，要求对标 TileMapDual 综合升级；五路只读调研定位三处结构性断链（美术管线离线 / 瓦是真值而地形只是隐含 / 多地形过渡无解）。
- 关键链 ⓪→①→②→③→④→⑤→⑥（2026-11-29 调整：② 增阻挡层与运行时阻挡写接口、③ 增阻挡笔刷与 prefab 脚占地、⑤ 图章与随机笔刷提级；变体权重 / 动画瓦 / 每瓦标签 / 运行时写地形 / 分块加载转触发池）；批① 的整图瓦片集是 ②–⑤ 的前置；spike 观感已确认（2026-11-29），批① 开工令待用户明示。
- 机制面纪律：地形 id 格为真值、显示瓦派生不入档不入哈希；碰撞留在世界格；场景 schema 维持 3（增量键写法，不构成兼容承诺——2026-12-01 用户拍板 1.0 前不保旧档兼容）；.tileset schemaVersion 不升、tiles[] append-only 不变（运行期不变量）；47 类自动瓦冻结；阻挡 = 独立逐格阻挡层（与美术无关、运行时成批可写，ADR-029 D11），运行时写地形 / 瓦片与分块加载不做（触发）。
- **批⓪ 机器面 ✅（2026-11-28）**：七档调研归档 + 调研总纲 + ADR-029 + M14 枢纽 + 双网格 spike（离线合成截帧，脚本未入库、补丁随报告）；引擎代码零入库。**观感确认 ✅ 2026-11-29；待用户：批① 开工令（[批文件](../Plans/M14/2026-12-01-b1-sheet-tilesets.md) 方案就绪 2026-12-01）；基线走查经用户取消（2026-12-01）。**

### M15 编辑器 UI 重构 EditorUI v3（14 批，2026-11-29 立项）

- 总览 / 批次表 / 统一排期 / 接缝归属 / 判据映射 / 架构债对表 = [M15.md](../Plans/M15/M15.md)（枢纽页）；权威文本 = [ADR-030](../ADR/ADR-030-EditorUI-v3-Design-Baseline.md)（设计基准 K1–K8 / 决策点 D-①–D-⑭ / 文案裁决 ①–⑨ / 对既有决议的修订 / 原型与实现的可预见差异）；规划 = [批⓪ 方案](../Plans/M15/2026-11-29-b0-plan-and-schedule.md)（现状盘点 ×18 / 砍单 / 风险）；原型与文案对照 = [`docs/EditorUI/`](../EditorUI/)（8 张 SVG + 零依赖生成器 + 939→941 键对照表（M15 批⑤ 重基线）+ 校验脚本）。
- 起因：用户 2026-11-29「先把 UI 重构优化全部做完再人工验证，否则 UI 优化完还得再做一遍」。2026-11-28 评审结论 = 视觉方向可批准，但原型只能当视觉规范、不能当实现蓝本（批⓪ §10）→ ⓪b 把原型修订为可实现版（内容跟引擎现状、文案对照、审计清零）。
- 关键链 ⓪→①→②→③→④→⑤→⑥→⑧→⑨→⑬；⑦ 诊断 / ⑩ 动画 / ⑪ 状态机·构建 / ⑫ 文案可并行；⑧ ⑨ 回归面最大、串行独占。② 排在 ③ 之前——字体换行高是第一个全局改布局的批。
- 机制面纪律：三条原则（样式跟设计图 / 内容和行为跟引擎现状 / 文案跟成熟引擎）；`Engine/` 零 diff；vtable 零新增；场景 / 资产 schema 不变；金回放三档零重录；默认停靠不动、面板集不增不减；功能面不扩（仅工具栏左段三键、`SpriteRenderer.flags` 拆具名复选框两处呈现性变更）；冷启动 < 2 s。
- 统一排期：M15 → M13 批②③（编辑器面）→ M14 编辑器面（批① 排 M15 收口后）→ **统一人工验证窗口**（约 30–37 日，规划口径）。M13 批①（只碰 `Engine/`）可与 M15 基础设施段并行。
- **批⓪ ✅ 机器面（2026-11-29）**：⓪a 规划排期 → D-①–D-⑭ + 四项追认（[追认](../DevLog/2026-11-29-m15-b0-ratify.md)）→ ⓪b 原型修订全链（阶段 1 → 文案裁决 ①–⑨ + 46 键追认（[追认](../DevLog/2026-11-29-m15-b0b-ratify.md)）→ 独立评审 → 缺陷修复 → 阶段 2 文案应用；`text-parity.check.mjs` rc=0、`--audit --strict` rc=0）→ ⓪c ADR-030 起草并追认（[追认](../DevLog/2026-11-29-m15-b0c-adr-ratify.md)）+ 05 §2 / §6 / §10、M4.7 §4 / D1 / D3、M4.md §2.3、08、09 §8、docs/README 落账；引擎代码零入库；[收口 DevLog](../DevLog/2026-11-29-m15-b0-closeout.md)。**待用户：修订后原型截帧目检；批①–⑬ 按关键链待开工。**


## 3. 性能验收场景（进 `Samples/`，CI 冒烟）

| 场景 | 构成 | 判据 |
|---|---|---|
| bench-mow | 10 万实例化精灵 + 5 万粒子，无逻辑 | M1 起：≥ 60fps（基线 **107fps**，2026-09-18） |
| bench-sim | 1 万怪全系统模拟，无渲染 | M2 起：≤ 8ms/步（基线 **avg 5.10ms** 多线程 / 19.9ms 单线程诊断档，2026-09-19） |
| bench-survivor | vs-survivor 模板 + 导演拉满（capAlive=上限） | M5 起：≥ 45fps（编辑器内；口径 = `lemon-editor --bench-survivor`，09 §6.10。2026-09-22 建场基线 28~30fps FAIL → 同日性能批修视口层 O(N²) 差集 + 万级标签全画，**58fps PASS**；同日批⓪ 战斗化（玩家弹幕 20 发/s，命中/击退/击杀全链路）**86fps PASS**；同日批① 成长化（宝石 Spawner 40 颗/s + 磁吸/拾取/XP/升级全链路）**61~64fps PASS**，Pickup 密核扫描余量观察项见 09 §6.10；2026-09-23 批② 导演化（BenchDirector 3 波 ×4 条目直接出生 + WaveStart 事件，Spawner 闸 8000 让位、teamAlive 顶满 capAlive 10000）**66fps PASS**，Director avg 0.068ms）；2026-09-23 批③ 动画化（BenchMob 带 Animator2D，程序化 4 帧表经真实切片/clip 通道导入，万怪帧映射 anim 证据 10003/10003）**58~67fps PASS**，Animator avg 0.128ms；同日素材包第一批入库 `Samples/Assets/yami-dungeon/`（yami MIT，5 表 + 3 clip + THIRD_PARTY 登记）；**2026-11-08 软门禁重锚 76.5→65**——10 月基线 85/90+ 自 11-03 起读数带下移（隔离 66–76 偶发 83–84，21 样本中位 72；M8.5 批⑦ A/B 实证非代码回归，归因环境/基线漂移），新基线 72×0.9，45fps 硬判据不动，[DevLog](../DevLog/2026-11-08-bench-gate-reanchor.md) |
| 压测 A（终验） | 00 文档 §4 全量 | M8：≥ 60fps |
| bench-combat-50k（S5） | `demo/combat-test` CombatL 4096²，50k 活跃 Swarm + 视口子集（`LEMON_COMBAT_ACTIVE=50000 --bench-scene`） | 活跃收敛 1800 帧 **≤16.7ms/≥60fps**（2026-11-27 实测 **15.41ms/65fps**）；静态铺开 ≥60fps（11.18ms/89fps）；分项 Separation <4ms（2.74）/ Swarm <1ms（0.60）/ CSharpBatch <1ms（0.09）/ scene ≈6ms（6.14，600 帧 5.4）；[S5 批文件](../Plans/M9/2026-11-27-s5-capacity-e4e5-design.md) · [E5 DevLog](../DevLog/2026-11-27-capacity-e5-extract-parallel.md) |
| bench-battle-60k（S6，**手动只报数**） | `demo/battle-test`：红蓝各 3 万同屏对冲（间距 3.8×4 px）+ 7 技能（半径 200 区域常驻 10 个 / 极限档同帧连放 30 个）+ 受击闪红 + 血迹；`LEMON_BSK_*` 开关；裁决行只判负载是否发生（[批文件](../Plans/M9/2026-11-30-s6-battle-skills-bench.md)） | 2026-11-30 首轮实测（本机，编辑器双视口 / lemon-game 单视口）：技能关 2 秒射速 **38.0ms/26fps / 28.8fps**、1 秒 **77.6ms/13fps / 14.5fps**；典型档 **93.7ms/11fps / 10.6fps**、1 秒 **163.7ms/6fps / 6.9fps**；极限档 75.3ms（齐放帧 sim 226ms）；同会话对照 `svr-test` `Battle.scene` 17.2ms/58fps。第一热点 = 单线程 `HitboxSystem`（典型档 40.9ms、1 秒射速 96.7ms），其后 Separation 11–17ms、AI 4.6–10.8ms；受击闪红批量系统写法 +4.6ms/帧、事件驱动写法 +0.85ms（[DevLog](../DevLog/2026-11-30-s6-battle-skills-bench.md)）。**2026-12-01 追加 squad 编队代理模式**（600 队 × 100 视觉成员，demo-only）：同机同二进制逐单位 111.7ms/9fps → squad 20.6ms/49fps（sim 87.0→6.5），`lemon-game` 66.1fps（[squad DevLog](../DevLog/2026-12-01-squad-proxy-ab.md)）。**无判据、未进回归链**（登记为门禁待裁决） |

CI 每日跑 bench-mow/bench-sim，数字写入构建报告（性能回退 > 10% 自动标红）。
> **落地口径（M7a 批⑧ 2026-10-06，09 §9；2026-10-07 修订）**：门禁工具 = 本机
> `Tools/ci-daily.sh` 手动一键（mac 全量回归第 20 步 = **bench-survivor fps ≥ 65**
> （基线 72×0.9，2026-11-08 重锚）+ bench-mow/sim 数字随报告留档 `build/ci-reports/`）+ GitHub win
> job（逻辑面）。**用户拍板手动档**：定时（launchd/workflow schedule）均不启用，
> 恢复配方留档批⑧ 批文件；GitHub macOS runner 10× 计费不跑 GPU 面——性能门禁
> 只在固定硬件（本机）数字可比。
> **排期锚点（2026-09-24 登记）**：CI 的具体口径与门禁见 [09 §9](./09-Testing.md)——落地时点 = M7 开工前（Gate C 前置）；此前本节与风险 #2/#7 对 CI 的引用均为"未排期的假设"，登记后以 09 §9 为准。

## 4. 砍单顺序（范围蔓延防线，按序砍、砍前记录 ADR）

1. **可视化事件树编辑器**（yami 已证明最大成本单点；schema 已冻结，随时可后补）——**2026-11-25 注记：用户拍板永久出局——不做可视化事件层，游戏逻辑一律 C# 作者路径（对话/任务由模板资产与脚本承载）；"随时可后补"预留关闭（00/03/05/06/07 同步注记）；本条自砍单序列退役。**
2. **2D 光照/SDF 阴影**（M8 整体；blob 阴影便宜可保）——**2026-10-11 注记：光照已改光贴图方案（[ADR-019](../ADR/ADR-019-Light2D-Lightmap-Component.md)），本条语义收窄为"光贴图光照整体（blob 可保）"；SDF 阴影与法线路径改由 ADR-019 D5/D6 触发条件治理（法线 = 素材带法线贴图的游戏立项，SDF = 不做），不再挂砍单位。**
3. **incremental 模板**（核心系统（大数/离线结算）留钩子，模板移 v1.1）
4. **运行时 UI 升级**（RmlUi/自研，v1 ImGui HUD 足够发布）——**2026-09-28 注记：触发条件已成立（用户游戏富排版 + 文本输入需求），转正式排期 [ADR-014](../ADR/ADR-014-Game-UI-RmlUi-Integration.md)（原 M6a 批③ 五子批，2026-09-29 迁 M6b）；本条自砍单序列退役，改由 ADR-014 D7 范围红线治理**
5. **Play 中编辑回灌**（降级为"Stop 后保留 diff 报告"）
6. **macOS 正式支持**（保持开发可用级）
7. **编辑器 C++ 插件机制**（面板注册表编译期版顶住）
8. **LoadScene 完整场景切换**——**2026-10-08 转正式排期 [ADR-017](../ADR/ADR-017-Scene-Management-And-LoadScene.md)**（触发条件成立：用户多关卡（草原/森林/火山）+ 收集/成就多 UI 场景需求，档1 单场景局限；单 registry+SceneMembership 架构 + Unity 语义对齐 + LoadSceneAsync 统一管线；实施 [M7c 批⑤–⑩](../Plans/M7c/M7c.md)；Additive 预留（D2 用途表备查）；M6b 判据⑥ 债同步清偿）；本条自砍单序列退役

**不砍清单**（砍了就不是这个引擎）：Vulkan 内核、C# 混合模型、合批性能红线、开箱模板、GUID 资产管线。

## 5. 风险台账

| # | 风险 | 等级 | 缓解 | 触发信号 |
|---|---|---|---|---|
| 1 | Vulkan 学习曲线拖垮 M0/M1 | 高 | M0 就是专门验证；Looper 全源码对照；三角形→实例化两小步走 | M0 三周完不成 W2 |
| 2 | MoltenVK 与 Win Vulkan 行为差异 | 中 | RHI 层隔离；mac 只保开发可用；CI 双平台冒烟 | mac 特有 corruption/崩溃 |
| 3 | C# 桥开销/GC 超预算 | 中 | 三档模型可降档；Tracy 实测；Luma 同构方案已验证 | M3 验收不过 |
| 4 | 单人范围蔓延（编辑器无底洞） | 高 | §4 砍单顺序 + 每里程碑 GUI 验收 + 面板集冻结清单 | 连续两周无里程碑推进 |
| 5 | ImGui DPI/IME 细节坑 | 低 | M4 首周就做中文输入/DPI 冒烟（后置会烂尾） | 编辑器中文无法输入 |
| 6 | 素材制作拖累模板 | 低 | yami 默认素材（MIT）直接作底包（角色/怪物/弹幕/粒子/UI/音频全套），缺口 CC0/自绘补充；素材清单先行冻结 | M5 素材齐备率 < 80% |
| 7 | 存档/数据格式返工 | 中 | schema 版本化 + 迁移链从 M2 就进 CI（老档升级测试）——✅ M2 已落：.scene v1 + 迁移链骨架 + roundtrip/前向兼容单测 | 格式变更未带迁移 |
| 8 | Luma 代码耦合清理成本 | 低 | 只移植清单内文件，逐文件登记 THIRD_PARTY | 编译依赖蔓延 |

## 6. 节奏与追踪

- **周循环**：周一排 3 个以内的周目标（对齐里程碑条目）；周五 GUI 冒烟 + 事件与新基线在 `docs/DevLog/` 新增条目。
- **ADR**：凡推翻本套文档的决策写 `docs/ADR/ADR-0XX.md`（模板：背景/选项/决定/后果），文档正文加"已由 ADR-0XX 修订"标注。
- **版本**：M0 起语义化 `0.x`；M7 后 `1.0-preview` 对外可发。

## 7. 里程碑 ↔ 文档映射（实现时读哪册）

| 里程碑 | 必读分册 |
|---|---|
| M0–M1 | 01（骨架）、02（渲染）、07（移植倒排） |
| M2 | 03（ECS）、06 §2-3（资产 schema） |
| M3 | 04（脚本）、07 §1.1 |
| M4 | 05（编辑器）、06（管线） |
| M5 | 03 §8-11（导演/事件）、06 §7/§10（模板/存档） |
| M6a | 04（多脚本）、05 §7（AnimationEditor）、06 §7/§10（模板/存档） |
| M6b（UI） | 06 §8（UI 恒定原则/触发注记）、ADR-014 |
| M6c（音频） | 06 §2（音频资产类型）、07（第三方登记） |
| M9（Tilemap+TD） | 03 §7（寻路）、05 §7、06 §5 |
| M11（资源面板与文件对话框） | 05 §2/§5（面板表、双击通道）、06 §2（GUID/.meta 随行）、ADR-024 |
| M7 | 06 §6（发布） |
| M7c（引擎功能段） | 02 §7（位图文本红线）、06 §8（Fx 恒定原则）、09 §9（门禁） |
| M8 | 02 §8（光照） |

所有里程碑验收跑测前另读 [09 测试](./09-Testing.md)（bench 用法、专项开关、判读与基线）。
