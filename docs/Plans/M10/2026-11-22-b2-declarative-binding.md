# M10 批② —— 声明式绑定层（data-lemon-bind + UiModel push）

Status: done（**机器面收官 2026-11-23**——实现期发现与门禁数字见 [DevLog](../../DevLog/2026-11-22-m10-b2-declarative-binding.md)：script-tests **2122**（+18，TestUiBind 九相位含 park 真证）/ smoke-uibind **31 断言全绿** / 回归 full **42→43**（+uibind，bench-survivor 84）/ **vtable 63 零新增** / 金回放三档零重录（mismatches=0）；**T2 实测 Δ=0.284ms < 1ms** 钉 [09 §9](../../EngineDesign/09-Testing.md)；模板链 hud(doc=YES bar=YES) = 绑定路径真实局内端到端）

> 价值核心批：HUD 从"每帧 SetText×N 胶水"转为"文档声明 key + 模型 OnFill 推值"，
> 同值模型级去重 → 稳态帧零 op。母法 = ADR-014 M2（op arena 通道尾加）+ 本段 ADR-023 D1/D3/D4。

## 1. 设计基线（ADR-023 权威文本摘要）

- **D1 push**：op 尾加 `BindText/BindAttr`（32B UiOpC 同 arena，strCount=3：doc/key/value）；attr 名在文档侧声明（`data-lemon-bind-attr="attr|key"`），模型不知 DOM。
- **D2 属性集 v1**：`data-lemon-bind="key"`（文本）+ `data-lemon-bind-attr`（属性，**同元素多对 = 逗号分隔** `"attr|key[, attr|key]*"`——批② 实现注记，进度条 value/max 双绑同元素所需）；class 绑定不做；`<ui-template>` 子树不入表（D4）。
- **D3 绑定表**：`key → 目标集`（同 key 多目标 / Text+Attr 并存；同 (key,kind,attr) 重复 = 建表期响亮）；装载期构建（Load* 成功路径 + ReloadDoc 成功；ReloadStyleSheet DOM 保持不重建）；失效 = 卸载随 Doc + **#H3 同构 InvalidateBindingsUnder**（SetText/SetInnerRml/SetItems 破坏性 op 前置；BindText/BindAttr 自身施加前也先摘后代目标——祖先目标 SetInnerRML 杀后代目标的 UAF 面）。
- **注册表 park/resume**：`DocumentUnloaded` → park；`DocumentLoaded` → resume + 缓存作废；Hide 不解绑；DocumentReloaded → 按文档缓存作废。事件尾加 DocumentLoaded/DocumentUnloaded（Unloaded 发射点 = UnloadDoc 单一咽喉，Loaded = Load* 成功 + ReloadDoc 成功——重载序列 Unloaded→Loaded→Reloaded 三连，park/resume/作废各一次，低频无害）。
- **去重双层**：模型级逐 key（UiModel._last）为主 + s_lastSent 五处失效点位对模型缓存同步作废（PullOps 丢弃 ×2 / DocumentReloaded / Reset / PlayReset / DiscardPending）——漏一处 = 静默丢写。

## 2. 文件级分解

| 文件 | 改动 |
|---|---|
| `Engine/Ui/UiBridge.h:14-23` | `UiOpType` 尾加 BindText/BindAttr（=8/9）；`UiEventKind` 尾加 DocumentLoaded/DocumentUnloaded（=5/6）；头注释补绑定通道语义 |
| `Engine/Ui/UiSubsystem.h:192` | 探针尾加：`BindOpCount()`（Bind* 累计应用数——稳态 op=0 断言源）、`BindingTargetCount(doc)`（建表目标数；查无 = -1） |
| `Engine/Ui/UiSubsystem.cpp` | ① `Doc` 加 `binds`（key→目标集）；② `BuildBinds`（DOM 单遍走查，ui-template 跳过 + 语法响亮）+ `AddBind`（重复响亮）；③ `InvalidateBindingsUnder`（#H3 同构：严格后代摘除 + 空键回收）；④ ApplyOps 两 case（预失效→施加→未命中响亮；BindText 走 EscapeText，BindAttr 走 src GUID 协议）；⑤ SetText/SetInnerRml/SetItems 三处补 InvalidateBindingsUnder；⑥ PushLoadedEvent/PushUnloadedEvent + UnloadDoc 咽喉 / Load* / ReloadDoc 发射点；⑦ 探针实现 |
| `Engine/Scripting/dotnet/Lemon.SDK/GameUI.cs:22-30` | UiOpType/UiEventKind 镜像尾加 +2/+2；`Apply()` strCount switch 补两型；五个失效点位补模型缓存作废/park（DispatchEvents 按 doc 精确失效） |
| `Engine/Scripting/dotnet/Lemon.SDK/UiModel.cs`（新） | `UiModel` abstract（OnFill + 逐 key 缓存）+ `UiBindBuffer`（Text/Attr 收集）+ `UI.Bind/Unbind`（注册表，replace-by-model）+ Apply 时 fill（异常隔离同事件派发纪律） |
| `Editor/Templates/VsTemplateGen.cpp:435+1685` | hud.rml 六行加 bind 声明（hp/hpv/hpmax/xp/xpv/xpmax/time/kills/best/wave）+ PlayerHud.cs 重写为内嵌 HudModel 组合（LemonBehaviour 单继承约束——模型为内嵌类，Update 只刷引用 + Apply；WaveStart 事件改写模型字段）→ regen 逐字节同源 |
| `Engine/Scripting/dotnet/TestScript/TestScript.cs` | 绑定探针行为体（typeId **36** 表尾——坑⑧ 两处注册计数断言随 36 递增）+ TestUiBind 去重/park 阴阳钉板 |
| `Editor/App/EditorAppSmokeUibind.cpp`（新）+ `Editor/EditorEntry.cpp:30/92` | `--smoke-uibind`：内存夹具文档（绑定声明 + ui-template 反例 + 重复 key 反例）→ 探针行为体推值 → C++ 探针断言（建表数/文本/属性/稳态 Δop=0/未命中响亮恰 N/热重载重建）→ VERDICT `=> OK` |
| `tools/editor-regression.sh:418+` | +smoke-uibind 步（full 42→43） |

## 3. 出口判据

- script-tests：UiModel 逐 key 去重（同值零 op / 值变恰一 op）/ park-resume（Unloaded 停推·Loaded 复推+作废）/ Unbind / 失效点位阴例（弃批后重推可达）。
- smoke-uibind：绑定生效正向探针（文本+属性）+ 稳态 60 帧 ΔBindOp=0 + 未命中响亮恰 2 例（未知 key / kind 不匹配）+ 热重载后重建生效 + ui-template 子树不入表 + DocumentReloaded 缓存作废重灌。
- PlayerHud.cs 重生成后**零 UI.SetText**（绑定式重写）；回归 full 43/43；单测/script-tests 绊线续抬；**vtable 63 零新增**；金回放三档零重录（预期——UI 不入 StateHash）；bench-survivor 维持。
- T2 实测钉 09：500 元素级建表 <1ms、表 <64KiB。

## 4. 坑预警（开工前对表）

- 坑⑧：script-tests 注册数断言**两处**随 typeId 36 递增（TestDomainManager behaviours list + BehaviourTypeNames 表尾）。
- 坑⑧(85)：script-tests 共享域残留 → 首帧排水不断言 / 断言按目标文档过滤。
- #H3 铁律：绑定表与容器表同构——突变前失效（改后指针已悬）。
- Bind* op 预失效次序：先对全部文本目标 InvalidateBindingsUnder（防祖先目标施杀死后代目标后仍施加 = UAF），再重查表施加。
- 金回放零重录预期：绑定推送不出现在基准场（基准场零 UI 调用）——三档照跑实证。
