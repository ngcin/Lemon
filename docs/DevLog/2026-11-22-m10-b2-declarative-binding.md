# 2026-11-22/23 M10 批②：声明式绑定层机器面收官——绑定表 + BindText/BindAttr + UiModel park/resume

- 日期：2026-11-22（开工）～ 11-23（门禁收口）
- 开工令：ADR-023 落账同日（批⓪ 收官 DevLog）；关键链 ⓪→②→③ 首位
- 落点：HUD 从"每帧 SetText×N 胶水"转"文档声明 key + 模型 OnFill 推值"

## 改动面

| 件 | 内容 |
|---|---|
| `Engine/Ui/UiBridge.h` | `UiOpType` 尾加 BindText/BindAttr（strCount=3：doc/key/value）；`UiEventKind` 尾加 DocumentUnloaded/DocumentLoaded（park/resume 信号） |
| `Engine/Ui/UiSubsystem.{h,cpp}` | 装载期绑定表（Doc.binds = key→目标集）：`BuildBinds`（DOM 单遍走查，ui-template 子树跳过 = D4；`data-lemon-bind-attr="attr|key[, attr|key]*"` 逗号多对 + 段空白 trim；重复 (key,kind,attr) 建表期响亮）+ `InvalidateBindingsUnder`（**#H3 同构**：严格后代摘除 + 空键回收）+ ApplyOps 两 case（**快照后预失效**——同 key 目标间祖先关系下边遍历边失效 = UB 的防御；BindText 走 EscapeText、BindAttr 走 src GUID 协议；未命中/无该 kind 目标 = 响亮 + bindMisses 计数）+ SetText/SetInnerRml/SetItems 三处补绑定失效 + UnloadDoc 咽喉发 Unloaded / Load*·ReloadDoc 发 Loaded + 探针 BindOpCount/BindMissCount/BindingTargetCount |
| `Engine/Scripting/dotnet/Lemon.SDK/UiModel.cs`（新） | `UiModel` abstract（OnFill + 逐 key 缓存 Take）+ `UiBindBuffer`（Text/Attr 收集；TextOps/AttrOps 内部访问器——Text 属性与方法撞名 CS0102 教训） |
| `Lemon.SDK/GameUI.cs` | 镜像枚举 +2/+2；`UI.Bind/Unbind`（注册表 replace-by-model）+ Apply 时 `FillBindsLocked`（异常隔离同事件派发；模型级去重后产 Bind* op 入 staging）+ 失效点位六处（PullOps 丢弃 ×2 / DocumentReloaded 按文档精确作废 / Unloaded park / Loaded resume+作废 / Reset 清表 / PlayReset·DiscardPending 全量作废） |
| `Editor/Templates/VsTemplateGen.cpp` | hud.rml 六行加 data-lemon-bind(-attr) 声明（hp/hpv/hpmax/xp/xpv/xpmax/time/kills/best/wave；progress value/max 双绑 = 逗号多对）+ PlayerHud.cs 重写为内嵌 HudModel 组合（LemonBehaviour 单继承约束；Update = 刷组件引用 + UI.Apply；WaveStart 事件改写模型字段）——**零 UI.SetText**；regen 产物只取两件（PlayerHud.cs + hud.rml），GUID 现场 churn 不入库（.meta/prefab/scene 回退） |
| `tests/script/` | UiBindProbeBehaviour（typeId 36 表尾——两处注册计数断言 36→37 随递增）+ TestUiBind 九相位（首推 2/同值 0/变值 1/末帧派发 1/**park 真证** 0（变值被压，非缓存假象）/resume 2/Reloaded 2/Unbind 0/重绑 2） |
| `Editor/App/EditorAppSmokeUibind.cpp`（新）+ EditorApp/Entry/CMake | `--smoke-uibind`：内存夹具（绑定声明 + ui-template 反例 + 重复 key 反例）→ C++ 直驱 ApplyOps → 26 断言（建表目标数/施加/未命中恰 3/#H3 摘除后 re-bind 响亮/SetItems 克隆 inert/热重载重建/Unloaded→Loaded→Reloaded 三连/卸载事件） |
| `tools/editor-regression.sh` | +uibind 步（full **42→43**） |

## 实现期发现（坑账）

1. **事件派发 = #17 帧末**（C# 批量 #15 之后）——注入引擎事件下一帧 Apply 才生效：TestUiBind 初版相位整体偏移一帧（f5 红即此），重排九相位后绿；f4"零 op"曾是缓存假象非 park，改"变值被压"真证 park。
2. **protected internal 跨程序集覆写 = 只能 protected**（CS0507）：OnFill 基类声明 protected internal（SDK 内 Apply 要调），TestScript/模板脚本覆写必须 `protected override`——PlayerHud 生成源同批修。
3. **UiBindBuffer.Text 属性撞 Text() 方法**（CS0102）→ 内部访问器改名 TextOps/AttrOps。
4. **BindText 施加的迭代失效隐患**：同 key 目标间可能存在祖先关系——预失效会改本容器，边遍历边改 = UB；改"快照目标指针 → 全量预失效 → 重查表施加"，预失效后幸存目标间无祖先关系，施加循环零悬挂。
5. **BuildBinds trim**：`"value|hpv, max|hpmax"` 逗号后空格会进 attr 名——段空白 trim 后才入表。
6. regen 现场生成 .meta/prefab/scene 的 GUID（非钉死面）——只回填两件目标产物，其余 checkout 回退防 guid churn 污染。
7. **生成物滞后于生成源 = 回归连锁假红**：修生成源（CS0507 → protected override）后未重跑 regen，入库 PlayerHud.cs 仍是旧版——首轮回归 8 步连锁红（template-chain/game-smoke/pkg 全族编译失败），根因单点（同一 CS0507 行）但爆炸半径 = 全部消费模板脚本的步。教训：**生成源改动必须同轮 regen + 产物核对**（生成物与源是同一提交的两侧）。

## 门禁与数字

- 构建零警告（C++ + C#）/ ctest 4/4 / script-tests **2122**（+18）/ smoke-uibind **31 断言全绿**（26 + T2 段 5）/ 回归 full 43 步（+uibind）/ **vtable 63 零新增**（NativeApi/导出族零触碰——绑定走 op arena + C# 内部注册表）/ 金回放三档零重录（预期：UI 不入 StateHash 不变量，bench-sim/script 场零 UI 调用——复放实证见收官提交）
- **T2 微验证实测钉板**（smoke S8 段）：500 元素级同构两文档（带/不带绑定声明）装载计时 Δ = **0.284ms < 1ms 判据**（on=1.210 / off=0.926——Δ 为建表走查上界，属性解析增量在 Δ 内，过判则真建表必然更小）；表内存算术面 = 500 键 ×（键串 + 单目标）≈ 数十 KB < 64KiB 硬闸（ADR-008 口径）

## 敞口

- 克隆行内绑定（D4 后置）：触发 = SetItems 全量重灌实测热点，登记 M10.md §5 不变。
- class 绑定 v1 不做（布尔语义不映射 push 串）——ADR-023 D2 已锁。
