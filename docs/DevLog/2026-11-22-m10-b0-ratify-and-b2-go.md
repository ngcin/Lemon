# 2026-11-22 M10 批⓪ 收官：ADR-023 落账 + T1 微验证钉板 + 批② 开工

- 日期：2026-11-22
- 开工令：用户 2026-11-22（"先提交然后开始实现"——M10 规划三文件入库 `aa4e795` 后按推荐案执行：M10 直接开工 + D1–D10 整批按批⓪ 提案默认追认，D8 出推荐案保留否决权；D 裁决问询未获逐条回复，按推荐案继续并留翻案口）

## T1 微验证（成立，D2 钉板）

`data-lemon-*` 属性保留性——RmlUi 6.3 源码三链核实（CPM 缓存 `rmlui/db14`）：

1. **通用解析链无 data- 特判**：`XMLNodeHandlerDefault::ElementStart` → `Factory::InstanceElement`（`Factory.cpp:313-321` 全量 `SetAttributes`）→ `Element::SetAttributes`（`Element.cpp:913-920` 纯 map 写入）——自定义属性原样入 attribute map。
2. **DataModel 附着唯一入口 = `data-model` 属性**：data view/controller 仅存在于 `DataModel` 实例内（`DataModel.cpp:98` 构造时建 views/controllers；`AddView/AddController` 仅 model 内部消费），元素侧附着只有 `Element.cpp:2205-2217` 读 `data-model` 属性（或父链继承）——无 data-model 文档中 `data-lemon-bind` 等为惰性属性。
3. **花括号文本 inert**（批④ 相关顺手实证）：`{...}` 文本仅打空值 `data-text` 标签（`Factory.cpp:390-392`），原文含花括号保留在 DOM 文本节点 → 批④ `{{tr:key}}` 选**装载后 DOM walk 替换**（非 RML 预处理），标签残留无害。

结论：D2 钉板 `data-lemon-bind` / `data-lemon-bind-attr`，fallback `lemon-bind` 不触发。

## 落账

- **[ADR-023](../ADR/ADR-023-M10-UiDx-Binding-Preview-Localization.md)**：D1–D10 权威文本 + M2 矩阵尾加行（op：BindText/BindAttr/SetLocale；事件：DocumentLoaded/DocumentUnloaded；SDK UiModel/UiBindBuffer/UI.Bind——C# 内部注册表零边界新导出）+ 注册表 park/resume 生命周期细则。
- **批⓪ 文字的精化（实现定形，ADR §细则）**：绑定表 = `key → 目标集`（同 key 多目标/Text+Attr 并存）；失效三路含 **#H3 同构 InvalidateBindingsUnder**（破坏性 op 前置，防绑定目标悬挂 UAF）；`UI.Bind` 自动解绑语义 = Unloaded **park** / Loaded **resume**（Hide 不解绑：隐藏照常推送、Show 即现值——防换场场景链"零契约错误"回归断言被卸载后逐帧响亮噪声打破）。
- [08 §0](../EngineDesign/08-Development-Roadmap.md) M10 行登记 + §2 M10 小节；[ADR-014](../ADR/ADR-014-Game-UI-RmlUi-Integration.md) 状态行注记；[M10.md](../Plans/M10/M10.md) 与批⓪ Status 翻面。
- T2（绑定表 <1ms/<64KiB @500 元素）→ 批② smoke 实测钉 09；T3（非 Play 渲染隔离）→ 批①。微验证清单按此归批销账。

## 下一步

批② 声明式绑定（价值核心，关键链 ⓪→②→③ 首位）：`Engine/Ui` 绑定表 + BindText/BindAttr op 应用 + #H3 同构失效 + 装载/重载重建；`Lemon.SDK` UiModel/UiBindBuffer/UI.Bind/Unbind + 模型级逐 key 去重 + park/resume；PlayerHud 绑定式重写（VsTemplateGen.cpp 真源 + regen）；script-tests 去重/park 阴阳钉板；smoke-uibind（正向探针双闸 + 未命中响亮恰 N 例 + 稳态 op=0 + 热重载重建）。
