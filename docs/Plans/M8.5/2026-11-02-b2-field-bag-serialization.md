# 批② —— 影子值袋与序列化：`ScriptFieldBag` + `scripts[].fields` + 装载接线

Status: done ✅（2026-11-02 机器面收口——门禁见 §4；bench-survivor 软门禁读数待空载复验，登记敞口）

> 主题：ADR-020 M4/M5 的数据面闭环——编辑态值宿主（`scripting::ScriptFieldBag`，不入
> 注册表）+ `.scene`/`.prefab` 的 `scripts[].fields` 读写（旧档零漂移）+ 四条装载路径
> 把袋内 JSON 原文透传给 `attach_ex`（Awake 前落值）。Inspector 编辑面（批③）、
> AssetRef（批④）、热重载保值（批⑤）不在本批。
>
> 用户口径（2026-11-02）：M8 动画系列真人走查窗口后移（用户暂无时间），M8.5 代码批
> 连跑——本批与 M8 走查零交叠（纯 C++ 数据面 + 测试，无编辑器观感面）。

## 1. 设计锚点（ADR-020 原案，本批不新增决策）

| # | 锚点 | 落地点 |
|---|---|---|
| A1 | 袋 = 普通组件挂 Scene 层、**不入 ComponentRegistry**（ScriptBox 同款先例：StateHash/序列化保护） | `Engine/Scripting/ScriptFieldBag.h` |
| A2 | 键 = (实体, className)；存储形态 = `fields` JSON 对象**原文**（未知字段/改名期字段原文保留） | 同上（`std::string fieldsJson`） |
| A3 | 无 `fields` 键 = 全默认；旧档装载/保存零漂移 | SceneArchive 读写两侧 |
| A4 | `WriteEntity` 的 scripts 循环追加 `"fields":{…}`；prefab 经 `SaveEntityTree` 自动同构 | SceneArchive.cpp |
| A5 | EnterPlay：袋 → `attach_ex`（Awake 前落值）；Stop 后编辑场景逐字节等值不破 | EditorContext + ScriptHost |
| A6 | lemon-game / PrefabCache / 异步换场 = 同一条透传链（引擎侧零 C# 字段知识） | GameEntry / PrefabCache / SceneSwitcher |

## 2. 文件级分解（完工勾销）

| # | 文件 | 动作 | 状态 |
|---|---|---|---|
| T1 | `Engine/Scripting/ScriptFieldBag.h`（新） | 组件 + 纯头 helper：`FindEntry` / `FieldsJsonOf`（null = 无字段）/ `SetFieldsJson`（空 = 删条目）/ `RemoveEntry`；槽上限复用 `kMaxScriptsPerEntity`，className 24B 与 `ScriptSlot` 同宽 | ✅ |
| T2 | `Engine/Serialization/SceneArchive.cpp`（+ .h 注） | `WriteEntity`：袋条目非空 → `Json::parse` 后写 `scripts[i].fields`（坏原文 = warn 跳过，不写空对象）；`ReadEntity`：`fields` 是对象才收（`dump()` 规范化为袋原文），非对象 = warn 跳过；重复/超限槽同款早退（fields 随槽丢弃） | ✅ |
| T3 | `Engine/Scripting/ScriptHost.h/.cpp` | `ResolveSlotBehaviourEx(world, scene, e, slotIdx, typeId, fieldsJson)`——`ResolveSlotBehaviour` 改为其 `nullptr` 特例（旧路径逐位等价）；`attach_ex` 优先、旧 `attach` 降级 | ✅ |
| T4 | `Editor/EditorContext.cpp` | `ResolvePlayScripts` / `RefreshScriptsAfterReload` 取 `playScene_` 袋透传；`RemoveScriptSlot` 同步删袋条目（空袋移除组件）——防"删了脚本值还在" | ✅ |
| T5 | `Engine/Assets/PrefabCache.cpp` | `ResolveTreeScripts` 取树内袋透传（prefab 实例化路径 = 塔属性作者路径） | ✅ |
| T6 | `Engine/Entry/GameEntry.cpp` | `resolveSceneScripts` lambda（入口 + 换场 afterBuild 共用）取场景袋透传 | ✅ |
| T7 | `Engine/ECS/SceneSwitcher.cpp` | `IntegrateStaged` 在 ScriptBox 拷贝旁补袋拷贝（非注册表组件不随注册表 memcpy 走——异步换场漏此 = 袋丢） | ✅ |
| T8 | `tests/engine/EcsTests.cpp` | `TestScriptFieldBagArchive()`：scene 往返等值 / 旧档无键零漂移 / 未知字段原文保留 / 坏 fields 容错 / prefab 树往返 / 二次 Save 不动点 | ✅ |
| T9 | `tests/script/main.cpp` | `TestFieldBagAttach()`：手写 `scripts[].fields` 档 → `Load` → 袋 → `ResolveSlotBehaviourEx` → Awake 报值（D5 端到端）；无 fields 档 = 默认值 | ✅ |

## 3. 不在本批（防蔓延）

- Inspector 字段表 / Undo / i18n / hint 接线 → 批③。
- `Lemon.AssetRef` 类型 + `[Asset]` 生效 + 选择器 → 批④。
- 热重载自动保值（`__f:` 前缀）→ 批⑤。
- 袋的**惰性解析缓存**（ADR-020 M4 提及）→ 随批③ 消费时落（本批只有原文，无解析消费者；
  提前建缓存 = 无消费者的第二事实源）。

## 3b. 敞口登记（本批发现，不随批修）

- **Spawner/Shooter/WaveDirector 刷出的 prefab 不挂脚本**：`World::SpawnPrefab` →
  `PrefabCache::Spawn` 只实例化（`LoadEntityTree`），不调 `ResolveTreeScripts`——
  prefab 上的脚本槽 `typeId` 恒 -1（有袋也无消费者）。这是批② 之前的既有口径
  （`PrefabCache.h` 头注"脚本实例挂载走 ResolveTreeScripts，钩子/交互路径用"），
  本批只保证**解析发生时**字段随袋到位（`ResolveTreeScripts` / `HookInstantiate` /
  EnterPlay / lemon-game 入口与换场）。
  "塔属性 = prefab + 脚本字段"要真正跑通刷怪路径，需要"工厂出生即解析脚本"——
  属 spawn 语义决策（引擎工厂是否持有 ScriptHost），登记到批⑥ TD 预演样例时拍板，
  本批不改（改 = 既有行为/金回放面变动，超出数据面批的范围）。

## 4. 门禁与实测（2026-11-02）

- 构建零警告 ✅；engine-tests **35,082**（+37）/ script-tests **1,992**（+13）/ ctest **4/4** ✅。
- 回归 full **25/26**：唯一红 = bench-survivor 软门禁（fps=76 < 76.5）。**A/B 对照**：stash 本批
  8 个源文件 → 重建 → 同机同 load 区间读 **63/65**（load 8.25，低于带改动）⇒ 掉帧来自机器负载
  （load 6–8），本批零 per-frame 面；按 09 §9 判环境噪声，门禁不重锚，**待空载窗口复验读数**。
- **金回放三档 mismatches=0 零重录** ✅（m8b5 sim st/mt + m8b1 script 双线程）。
- 实测细节与知识点见 [DevLog](../../DevLog/2026-11-02-m85-b2-field-bag-serialization.md)。
