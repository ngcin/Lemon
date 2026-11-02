# 2026-11-03 M8 架构评审修复·第二批（F10 + 28 条 low 全清）

> 承 [第一批](./2026-11-02-m8-review-fixes.md)（F1–F9/F11–F14/F16/F19/F23/F24/F27/F34/F42/F43，commit `0962cdd`）。
> 本批 = 评审 §5.3 剩余债全清：**F10（唯一剩 medium）+ F17/F18/F20/F21/F22/F25
> 正确性防线 + F26/F28/F29 编辑器死区与防线 + F30–F33/F35/F37 同构与单源五项 +
> F36 SDK 守卫 + F38/F39/F41 文档与打磨 + F44 金档入库**。F40（剪辑面板撤销栈）
> 报告原判"按 05 排期"= 功能级交付，本批不动；F15 维持复核推翻结论。

## 修复明细

### F10（medium）AnimGraphSystem 反查热路径 → clipId 直映射

- `ClipTable`：RegisterSet 平行维护 `setsByClip_`（setId→{clipId→段名}，节点基
  键址稳定），`NameOfClip` O(N) 值匹配扫描 → O(1)，语义逐位一致（集内 clipId
  唯一去重不变）；表加 `Epoch()`（Add/RegisterSet/Clear 自增）。
- `AnimGraphSystem`：(setId,controllerGuid)→{clipId→states 下标} 直映射缓存，
  每 tick 一次双表 epoch 比对（Play 快照冻结期恒命中），**稳态反推零字符串
  操作**；warn-once 冷路径回落字符串反查保文案。同名状态首胜/states 序同旧链。
- 03 §8.2「零字符串查找 vs clipId 反查」字面张力收口（热路径口径补记）。
- 守卫：`TestAnimGraphStateMapCacheSemantics`（同名状态首下标胜 + 表重建 epoch
  作废换绑定生效）。

### 正确性防线（F17/F18/F20/F21/F22/F25）

- **F17** LightCompositor ambient 补下界钳（负 intensity → 0，不再产负
  clearColor）；守卫进 TestLightCompositorPlan。
- **F18** ExtractBlobs 剔除 Y 界按渲染位置 posY+offsetY（FillBlobInstance 同源，
  大偏移 blob 视口边缘不再误剔/误留）；新 `TestBlobViewportCullOffsetY` 双向断言。
- **F20** ClipTable fps 防御 `fps>0 && isfinite`（NaN 经 `fps<=0` 为假放行 →
  帧映射浮点→无符号 UB；inf 同径），钳 1 与 0/负同款；单测 inf/NaN 双挡。
- **F21** 事件名上限两侧统一 63：引擎 `ValidAnimEventName` 收紧（桥 64B 缓冲含
  NUL 的可达域）——恰 64 字节名不再"表合法但 C# 永解析失败 + 前缀错绑面"，
  装表期红字拒收（单源导出，编辑器预检同判）。
- **F22** smoke-light `chan` / smoke-fx `worldToPx` 采样坐标界判前置浮点域
  （负坐标/NaN 不进 uint32 转换，UBSan 面 Zero；界外语义逐位保旧——worldToPx
  逐轴独立归零）。
- **F25** AppendFloat/ClipToJson 非整值序列化 %g(6 位)·%.1f → **`std::to_chars`
  最短往返**（float→文本→float 逐位还原且短值仍短：0.15→"0.15"、12345.678→
  "12345.678"）——高精度阈值/打点载荷不再"保存即漂移/严格预验拒保存"；
  Controller+Anim 两处同款，golden roundtrip 逐字节断言维持绿。

### 编辑器防线与死区（F26/F28/F29/F39）

- **F26** 控制器面板 `keysFocused_` 声明加 `可编辑态` 门（坏档/空态/Play 不吃
  键也不让全局 Del/Ctrl+Z 让位 = 快捷键死区收口）；焦点采样留在窗口上下文。
- **F28** 跨资产黄字重算条件 = 结构失效位 ∪ **项目 .ani/.clip hash 组合戳**
  （比对零 IO）——面板打开期间外部改档经 Rescan 即时反映，`SyncLint` 单点
  （OnGui/EnsureLoaded 共用）。
- **F29** 新建脚本双通道加固：`IsCSharpKeyword` 单源黑名单（保留字 + 易混
  上下文关键字，Inspector 对话框与 AddBehaviourScript 同判）；GameMain.cs/模板
  .cs 写盘全部 `close()+流态检查`，失败点名文件（不再伪装"15s 挂载超时"）。
- **F39** P3 四项收账：B9 换档清 saveMsg_（新会话不残留旧档"已保存"）；B13
  Play 高亮"首个绑定实体"口径注释；B14 bool 条件算子预览显档面真实 op（手写
  档不再谎报 "=="，选 "==" 归一）；B10 后半画布提示补 Del 键说明（双语）。

### 性能与同构单源（F30/F31/F32/F33/F35/F37/F41）

- **F30** LightBatcher::Bake 摘除每帧可达的 WaitIdle+DestroyBuffer 扩容——
  超容量输入尾截 + 一次性 WARN（容量经 Init/recreate 装足：预算 128 ≤ 初始
  256 恒不触发，纯防御层）。
- **F31** 游戏壳 resize 停稳节流（编辑器 #98 kRtStableFrames 同款上移）：
  连续 3 帧同尺寸才提交 RT 族重建，漂移期旧尺寸 RT 服役（离屏段 viewport 跟
  RT 服役尺寸，交换链段照旧）——拖拽期不再逐事件 WaitIdle×N。
- **F32** rhi::Format→VkFormat 三份手工映射收敛单源：`rhi::VulkanFormatValue`
  经互操作豁免口（uint32 值形式零 Vulkan 头依赖）；RmlUiBackend/ImGuiBackend
  复制件删除，编辑器侧补 Undefined 防御（漏映射 = WARN + 拒起后端）。
  ※ 本项被 imgui-isolation 门禁当场抓过一次（注释里写 "ImGuiBackend" 字样）
  ——改措辞后过，门禁自身的有效性顺带得到实证。
- **F33** PlayCaches 动画集低 32 位碰撞告警补齐（clip/controller 同款纪律，
  碰撞集跳过后者 + WARN，不再静默段并入两集混合）。
- **F35** GameEntry 渲染三分支共尾提炼 `FinishExemptAndUi`/`FinishFxAndUi`
  单点（原豁免段+UI 收尾逐字重复 ×2 + FX 终段 ×2）；Low 直渲分支注记对齐点；
  编辑器 ViewportRenderer 侧互指注释。
- **F37** DomainManager 三份逐字 Reset 清单 → `ResetManagedStatics(hotReload)`
  单点（Load/Unload/Reload 共用；热重载先 CaptureForHotReload 值袋再清）。
- **F41** bench 两灯场播种函数 → `SeedBenchLightField` 单源（kBlendColors
  常量表两份归一），lights 场 = 精灵底 + 灯场 + 双视口旗标，survivor-lit =
  灯场进 Play 场。

### C# SDK（F36）

- **F36** `OnFrame` 双重载补未绑实体守卫——复核校准：GameObject 是 readonly
  struct，原判 NRE 不成立，真实危害 = **静默死订阅**（构造器内调用时闭包捕获
  default 拷贝，Id=0 永不命中且零提示）；现红字 + 挂空（指路 Awake/Start）。

### 文档（F38）与金档入库（F44）

- **F38** 04 分册 native 函数表补 M7 场景批 10 项（46→56→59）+ M8 批⑬a
  `animEventIdByName` 第 60 槽 + SDK 面（AnimEvents 门面 Define/TryIdOf 口径、
  Anim.OnFrame 实例/静态双路径 + 载荷版、IsFinished）——"动工前必读"停更 M6c
  失同步收口。
- **F44** 金回放金档入库 `tests/replay-golden/`（m8b5 sim-st/mt + m8b1 script，
  文本可 diff，README 含换代规程）；ci-daily 末尾追加三档 `--replay` 比对步
  （rc+输出双判）——跨版本零重录/零漂移不再依赖本机 build 目录留存与人工手跑。
  09 §6.8 同步登记。

## 验证

| 门禁 | 结果 |
|---|---|
| 构建（preset mac 全量） | 零警告（仅既有链接器重复库注记） |
| engine-tests | **35,165 checks OK**（+20：F10 缓存语义 ×10 / F17 ×1 / F18 ×2 / F20 ×2 / F25 ×5） |
| script-tests | **2,028 checks OK**（F36/F37 C# 链含热重载保值探针全绿） |
| ctest | **4/4**（imgui-isolation 抓本批注释 ImGui 字样一次，修正后过） |
| 回归 quick | **7/7**（ctest/guid-lint/smoke 族 + hidpi 步） |
| smoke-light（游戏壳） | 九断言 PASS（蒙版/暗斑/关灯逐位同——F17/F22/F31/F35 链） |
| smoke-fx | 七断言 PASS（bloom/波窗/关链逐位同） |
| smoke-anim | 全位 OK（graph rt/cache/switch=YES——F10 直映射经真编辑器 Play 快照实证） |
| bench-lights | PASS（64 灯 + 200 精灵 + 8 blob，fps=420——F41 播种同构） |
| 金回放 | **三档 mismatches=0**（sim-st/mt + script，对**入库后路径** `tests/replay-golden/` 复放——本批全部引擎/SDK 改动零漂移机械证） |

## 遗留

- **F40** 剪辑面板/帧事件编辑撤销栈（报告原判"按 05 排期"，功能级交付）。
- 评审报告本体 `docs/Reports/2026-11-02-m8-architect-review.md` 与 demo 样例
  仍未入库（沿用第一批口径，归用户拍板）。
