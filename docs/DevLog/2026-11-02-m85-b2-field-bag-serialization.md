# 2026-11-02 — M8.5 批②：影子值袋与 `scripts[].fields` 序列化

**段位**：M8.5（脚本作者路径）批② —— ADR-020 M4/M5 的数据面闭环。批① 通道底座
（UCO 四导出）2026-10-18 已收；本批让"编辑态字段值"第一次有了宿主与持久化。

**用户口径**：M8 动画系列真人走查窗口后移（用户 2026-11-02"现在没有空，后面再验收"），
M8.5 代码批连跑——本批与 M8 观感面零交叠（纯 C++ 数据面 + 测试）。

## 1. 落地内容

| # | 面 | 落点 |
|---|---|---|
| 1 | 编辑态值宿主 | 新 `scripting::ScriptFieldBag`（`Engine/Scripting/ScriptFieldBag.h`）——普通 entt 组件、**不入 ComponentRegistry**（ScriptBox 先例：入注册表即进 StateHash/注册表序列化，破回放与 .scene 语义）。键 (实体, className)，值 = `fields` JSON 原文（`std::string`，JSON 类型不出头文件） |
| 2 | 序列化 | `SceneArchive::WriteEntity` scripts 循环：袋有该类非空原文才追加 `"fields":{…}`；`ReadEntity`：`fields` 是对象才收（`dump()` 规范化入袋），非对象/空对象 = 红字跳过不阻断。旧档无键 = 全默认，schemaVersion 维持 2（纯增量键） |
| 3 | 装配入口 | `ScriptHost::ResolveSlotBehaviourEx(..., fieldsJson)`——`ResolveSlotBehaviour` 改为其 `nullptr` 特例（旧路径逐位等价）；`attach_ex` 优先 / 旧 `attach` 降级 |
| 4 | 装载接线（五处） | 编辑器 `ResolvePlayScripts` + `RefreshScriptsAfterReload`；`PrefabCache::ResolveTreeScripts`；lemon-game `resolveSceneScripts`（入口 + 换场 afterBuild 共用）；异步换场 `SceneSwitcher::IntegrateStaged` **袋拷贝特例**（非注册表组件不随注册表 memcpy 走——漏此 = 异步换场丢字段而同步换场正常） |
| 5 | 删槽卫生 | `EditorContext::RemoveScriptSlot` 同步删袋条目（空袋移除组件）——防"删了脚本值还在，同名再挂复活旧值" |

## 2. 门禁实测（2026-11-02）

- 构建（mac Release）**零警告** ✅。
- engine-tests **35,082 checks OK**（基线 35,045 → **+37**；新增 `TestScriptFieldBagArchive`：
  写侧键位 / 往返等值（未知键 + CJK）/ 二次 Save 不动点 / prefab 树同构 / 坏 fields 容错 /
  helper 语义（空串删条目、槽满拒、插入序、压缩））✅。
- script-tests **1,992 checks OK**（基线 1,979 → **+13**；新增 `TestFieldBagAttach`：
  手写 `.scene` 原文 `scripts[].fields` → `Load` → 袋 → `ResolveSlotBehaviourEx` → Awake
  报值九项精确断言 + CJK 5 字节；无 fields 键档 = C# 默认值九项——旧档零漂移的可观察面）✅。
- ctest **4/4** ✅。
- 回归 full：**25/26 PASS**，唯一红 = `bench-survivor gate`（rc=0 **fps=76** < 软门禁 76.5，
  同帧 sim 尖刺 60.38ms）。复跑读数 **72 / 74 / 76**（机器 load average 6.2–7.0）。
  **A/B 对照（决定性证据）**：`git stash` 掉本批 8 个源文件改动 → 重建 `lemon-editor` →
  同机同 load 区间跑 bench-survivor 读 **63 / 65**（load 8.25，比带改动更低）→ 恢复改动重建。
  ⇒ 掉帧来自机器负载（当日 load 6–8，非本批）；本批本身亦零 per-frame 面（袋只在
  Save/Load/装配触达，sim 热路径零涉及）。按 09 §9 判**环境噪声**，门禁值不重锚；
  **登记敞口**：空载窗口复验一次读数（预期回到 85+ 口径）。
- **金回放三档 mismatches=0 零重录** ✅：m8b5 sim-st（avg 7.046ms）/ sim-mt（avg 2.671ms）
  + m8b1 script（threads 1/4 双放 PASS）——旧档无 fields = `attach_ex` 空参逐位等价
  （ADR-020 M5 的机械证）。

## 3. 实现期知识点（防再犯）

1. **script-tests 两阶段实体句柄撞键**：每个 `World` 的首个实体 id 相同（版本号在实例层），
   两阶段都挂同一 typeId 探针时，上一阶段的托管实例仍在表里 → 计数双份/挂载被拒。修法 =
   每阶段 `ResetPlayDomain()`（编辑器 EnterPlay 的两拍：`ResetScriptTime` + `ResetPlayDomain`）。
2. **非注册表组件的拷贝责任**：`IntegrateStaged` 只对注册表组件做 memcpy + ScriptBox 特例。
   新增任何"不入注册表"的 Scene 组件，必须在此并列补一条——否则异步换场静默丢数据，
   而同步换场正常（双路径不一致，最难查的一类）。
3. **"原文保留"的精确语义**：袋存 `Json::dump()` 规范化文本（键序升序），保留的是**键集合**
   （未知/改名期键全活），不保留空白与键序。收益 = `Save→Load→Save` 不动点（Stop 后逐字节
   等值验收直接依赖）；代价 = 手写档首次保存一次性规范化 diff。
4. **刷怪工厂不解析脚本是既有口径**（`World::SpawnPrefab` → `PrefabCache::Spawn` 只实例化）：
   本批只保证"解析发生时字段随袋到位"。塔 prefab 走 Spawner 刷出的作者路径要真正跑通，
   需批⑥ 拍板"工厂出生即解析脚本"（spawn 语义决策，动它就是动既有行为与金回放面）。

## 4. 下一步

批③ Inspector 编辑面（字段表展开 + DrawField 分派复用 + Undo 轨 + Play 态 get/set 编辑 +
i18n）——数据源 = 本批的袋（Edit）+ 批① 的 `field_get/set`（Play）+ 批① 的 manifest 缓存
（字段描述；结构化解析随批③ 落）。
