# M8.5 评审高危修复批（b7）——6 条当日收口

- 日期：2026-11-03；[批文件](../Plans/M8.5/2026-11-03-b7-review-fixes-high.md)；范围 = [评审报告](../Reports/2026-11-03-m85-code-review.md) 6 条高危（用户拍板「先修 6 条高危」；报告本身经独立复核 103/103 属实后开工）
- 未 commit（仓库纪律：未经用户明确要求不 commit），工作树就绪

## 修复与证据

1. **RHI DestroyTexture lossPending**（报告 §三-1）：入口 `if (m->lossPending) return;`——修复前 lossPending=真而 deviceLost=假时，槽位兜底 `DummyView()→CreateTexture` 在已丢失旧设备上 vmaCreateImage/vkCreateImageView 返回 DEVICE_LOST → VK_CHECK abort，即 M3 修掉的「丢失瞬间后台路径丢用户未保存工作」被重新引入的窗口。与 ImmediateSubmit（:733）/UploadTextures（:1068）早退口径对齐。
2. **TargetBoard 环搜坏 range 挂死**（§三-2）：`Grid::Nearest` 入口拒收非有限/非正 range + 大有限值钳 `Grid::diag`（Build 期一次算好）。修复前 range=inf 或 range² 溢出 inf（range > ~1.8e19）时两个环搜终止条件恒假，r 无限递增；手改场景档 `1e999` 经 `SceneArchive` 裸 `get<float>` 直达 `Chase.aggroRange`（该读档侧拒收留中危批评估）。
3. **Inspector 脚本槽 × 后 UAF**（§三-3）：点 × 后带 PopID 的 break——count 归零时 `RemoveScriptSlot` 整组件移除（EnTT swap-and-pop），原实现下一轮 `i < sb->count` 与字段表绘制均用已失效 `sb/s`。
4. **Inspector String 字段 256B 截断**（§三-4）：`ImGui::InputText("##v", &v.str)` 直绑（imgui_stdlib，文件既有 include 与用例），≥256B 值不再被 snprintf 截断回写。
5. **GameFlow Start 热重载重跑**（§三-5）：`hotResumed` 标记（OnHotReloadIn 置位 → Start 早退）。修复前重挂必重跑 Start，把 OnHotReloadIn 刚恢复的流程态打回主菜单 + `Time.Scale=0` 冻结世界。**三源同步**：模板盘上 .cs + demo/svr-test 同形副本 + `VsTemplateGen.cpp` 生成器 raw string（WIP 坑：漏改生成器 = 下次再生成即回退）。
6. **EcsTests 二次 Emplace**（§三-6）：改赋值 + Health view 规模 == 3 不变量钉板（原 :808 对 :759 已 Emplace 的实体二次 emplace，Debug 构建 assert abort——基线 Release 因 NDEBUG 静音才全绿）。

## 门禁

构建 ✅ / ctest 4/4 ✅（6 轮）/ 单测 **35,171**（+6 新钉板）/ script-tests 2,028 ✅ / 回归 full **27/28**——功能面全绿（template-chain 全流程态、final acceptance 的 hot-reload+statebag 段、smoke-drag/ui、game/scene/light/fx smoke）。

## 两个机器实测发现（登记待办）

1. **bench-survivor 门禁缺口是既有的**：本日 HEAD（无本批改动）三连测 **68/71/73 fps < 门禁 76.5**（基线登记 2026-10-12 为 90+）；本批修正后三连测 69/72/73，**分布重合无回归**。缺口属环境热态漂移或近三周提交，待用户拍板重锚（批⑤/批⑥ 先例）或排漂移。过程中发现并当日修正：钳位 sqrt 初版误放每查询热路径（万级追击者场景拉低 ~5% fps），改为 Build 期预算 `diag`。
2. **`staged frames respect budget`（SceneTests 12ms 墙钟天花板）当日三度偶发红**（回归内 1 + 直跑 2），全部即时复跑绿、均与本批改动路径无交集；该检查源码自带「对 CI/机器噪声敏感」注记，按 09 §9 噪声族登记。

## 后续

- 中危 35 + 低危 62 待用户排期（建议按报告 §二 分组 2–4 批；SDK 公共 API 变更条目含文档同步）。
- 报告复核阶段发现的三处小勘误（#30 HierarchyPanel 实为 5 处、#43 FileOps 路径在 Engine/Core、#103 href/src 也未转义）已在复核结论中登记，修复时按实际面做。
