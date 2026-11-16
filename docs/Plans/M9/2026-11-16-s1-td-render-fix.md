# M9 段后支持批 S1 —— TD 模板实体渲染缺陷修复（flags 单源 + 孵化子树 guid 归一 + smoke 可见性双闸）批文件

Status: done ✅ 2026-11-16（机器面全绿；真人走查 = 用户窗口，批号沿用 Q1 先例插在段后）——修复 [td-test DevLog](../../DevLog/2026-11-16-td-test.md) 发现 1（模板 `flags: 0` = 实体精灵全不渲染）与发现 3 的引擎侧根因（prefab 孵化子树不做 guid→id 归一，`spriteId 0` 恒无效）；防线 = smoke-td 可见性双断言 + 引擎单测。事件流水见 [修复 DevLog](../../DevLog/2026-11-16-td-render-fix.md)。

> 立项依据：[td-test DevLog §发现 1/§追记 发现 3](../../DevLog/2026-11-16-td-test.md)（用户目检「塔/怪/基地精灵全不可见」+「怪物也看不到」两案叠加，引擎侧修复待用户拍板）→ 用户 2026-11-16 拍板「动手修①」。走查支持期先例 = M8 批⑤ 支持期修复（触碰引擎面即建批文件）。

## 0. 缺陷机理（为什么机器门没红）

| # | 事实（代码核实） | 含义 |
|---|---|---|
| 1 | `SceneArchive.cpp ReadEntity` 对 JSON **存在的键字面覆盖**——`SpriteRenderer` 默认构造 `flags = kSrEnabled(0x4)`（`RenderComponents.h:24`），但 TdTemplateGen `Sprite()` 显式写 `"flags": 0` → 启用位被清 → `SceneExtractor.cpp` `if (!(sr.flags & kSrEnabled)) continue` 全跳 | 发现 1 根因：**数据面**缺陷 |
| 2 | `PrefabCache::Spawn/InstantiateJson`（引擎唯一孵化核心，三条路径汇入：`World::SpawnPrefab` 原生工厂 / 编辑器 `InstantiatePrefabAsset` / lemon-game `HookInstantiate`）**不做 spriteGuid→spriteId 归一**；`AtlasRegistry::IsValidSprite` 首条件 `spriteId != 0` | 发现 3 根因：**引擎面**缺口——生成器 authored prefab（guid 真源 id=0）孵化后恒不渲染；编辑器存档 prefab 跨进程 id 漂移同样不自愈（`SpriteRefs.h` 文件头「同进程 id 即真值」假设对两者不成立） |
| 3 | M9 各批断言全为行为面（摆塔/波次/经济/图鉴），无「实体精灵可见」断言；M9 真人走查在用户窗口未开 | 机器门盲区 = 本批补断言的动因；向导第 3 分支新建项目同带缺陷，走查 B2（塔就地建成目检）必撞 |
| 4 | vs-survivor 模板不受影响：`VsTemplateGen` 走 EditorContext 活场景（`OpenProject` 后真 spriteId 双写）且场景不写 flags 键（无键 = 默认启用）；svr-test prefab 为编辑器存档（id 真值） | 缺陷面收窄 = TdTemplateGen 直写 JSON 路径独有（「零运行时依赖」代价面，头注已记） |

## 1. 修复面（三件）

1. **数据面单源**：`TdTemplateGen.cpp Sprite()` `flags` 0 → `ecs::kSrEnabled`（include `RenderComponents.h`，不再字面量）；`TdTemplateGen.h` 增 `kPreplacedTowers = 6`（WriteScene towers 表行数单源，smoke 断言下限同源）。
2. **引擎面**：`SpriteRefs` 单组件归一体抽出（整场/树域物理一份，语义分叉 = 渲染口径漂移）+ 新增 `ResolveTreeSpriteRefs(scene, src, root)`（`ResolveTreeScripts` 同款子树遍历）；`SpriteRefs.h` 文件头「高频 spawn 不走此函数」假设修订。四孵化点接线（壳侧各一行）：
   - `EditorContext::InstantiatePrefabAsset`：Play 态改树域归一（编辑态整场版 + dirty 语义不变）；
   - `EditorContext` `SetSpawnFn` 桥：`Spawn` 后子树归一；
   - `GameEntry` `SetSpawnFn` 桥：同上（`IdxSpriteRefSource` 类随迁钩子区之前——定义序编译红预防）；
   - `GameEntry HookInstantiate`（C# `Instantiate.Prefab`）：`ResolveTreeScripts` 后同款。
   性能口径：O(子树)（怪/弹单实体树、塔 1 层），`ResolveTreeScripts` 先例在案，spawn 热路径无感。
3. **模板重生成**：`--gen-td-template` 直跑 `Templates/tower-defense`（工程守卫过）——diff 恰 11 处 `flags: 0→4`（场景 6 塔 + Mob/Bullet/三塔 prefab），其余逐字节不动；regen 门两侧同变仍绿。

## 2. 防线（事故结案铁律：无防线不算结案）

- **smoke-td 可见性双闸**（`EditorAppSmokeTd.cpp`）：
  - 场景面：stage 0 快照 `sprites0 = CountEnabledSprites`（启用 ∧ `spriteId != 0`）**≥ `kPreplacedTowers`**——模板 flags/spriteGuid 装载链（发现 1 类回归即红：6→0）；
  - 孵化面：stage 13（掐火漏怪窗）逐帧峰值 `maxSpritesLeak` **> `sprites0` + 3**（+3 = 摆的三座塔亦 prefab 孵化；窗外必有活怪 = 原生工厂孵化归一链，发现 3 类回归即红）。峰值采样对杀灭波动鲁棒（窗 = 波 3 掐火至首漏怪全程，活怪恒在场）；verdict 行追加 `sprites(base=%d/%d leakMax=%d)`。
- **引擎单测** `TestTreeSpriteRefsEngine`（AssetsTests）：生成器形状（guid≠0/id=0）归一 + 深度 2 子树（漂移号重归一 / 存量号回填）+ **树外实体不动**（spawn 热路径与整场版分界钉板）+ 幂等 + Null root no-op。

## 3. 不做（边界）

- 不改 `SceneArchive` 键覆盖语义（组件序列化「写什么是什么」是正当契约；错在生成器写 0——数据面已修，vs 模板「不写键 = 默认启用」同机制健康面）。
- 不给模板 prefab 烤真实 spriteId（td-test `sync-prefab-sprites.py` 项目侧路线不入引擎——跨进程 id 漂移病根（smoke-guard 存在的原因）会随资产增删复发；guid 真源一路到底是正解）。
- td-test 项目侧已自修的 flags/spriteId 不回改（其 README 教训已立在案；引擎修复后其 `sync-prefab-sprites.py` 变冗余但无害，留项目自决）。
- W5/#M4 Windows 真机轮等既有用户窗口敞口不动。

## 4. 门禁与实测

- 回归 full（34 步）：**34/34 PASS**（`== summary: PASS=34 FAIL=0 ==`；含 td-template regen 逐字节门两侧同变仍绿 / smoke-td 新双闸 / td-template smoke / script-chain / bench-survivor 门禁 fps=77 ≥65）。
- smoke-td 新断言实测（独立复跑，env `LEMON_TD_CODEX_STRESS=500`）：`sprites(base=6/6 leakMax=29 = OK)`——基数恰 `kPreplacedTowers`（flags 修复前 = 0）；漏怪窗峰值 29 = 6 基数 + 3 摆塔 + 20 可见怪/弹（孵化归一修复前该 23 全 id=0 不可见）。其余断言读数不变（waves 10 / econ OK / replay 双局 / codex 505/505 / `col=OK/m80 t3 v1`）。
- engine-tests **35,860**（+9，绊线 35,800 维持）/ script-tests **2,104** 持平（ctest 4/4）/ vtable 63 不变（零导出面变更）/ 金回放三档零重录（回归内）。
- 构建零警告（本批面；EcsTests.cpp:757 `onOrigin` unused = 既有非本批文件，另行登记不阻塞本批）。

## 5. 遗留与移交

- M9 真人走查清单不变（本批使 B2「塔就地建成」与全程实体可见性可过）；走查载体 td-test 或向导新建项目均可（两者现在同构健康）。
- td-test 发现 2（弹体受地形钳制 = 台位须落廊线）纯项目侧口径，已写入其 README，引擎不动。
