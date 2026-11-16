# DevLog 2026-11-16 —— TD 模板实体渲染缺陷修复（M9 段后支持批 S1）

事件：用户拍板修复 [td-test DevLog](./2026-11-16-td-test.md) 发现 1 + 发现 3 引擎侧。三件：`TdTemplateGen` flags 单源（0→`ecs::kSrEnabled`，模板重生成 diff 恰 11 处 `flags: 0→4`）；引擎 `ResolveTreeSpriteRefs` 孵化子树 guid 归一（四孵化点接线——发现 3 根因：`PrefabCache` 孵化核心不解析 guid，生成器 authored prefab id=0 恒无效、编辑器存档 prefab 跨进程 id 漂移不自愈，`SpriteRefs.h`「同进程 id 即真值」假设修订）；smoke-td 可见性双闸 + 引擎单测钉板。

## 缺陷链（一句话版）

`SceneArchive` 对 JSON 存在的键字面覆盖 → 生成器写 `"flags": 0` 清掉默认启用位 → `SceneExtractor` 全跳（发现 1，数据面）；孵化路径三条（`World::SpawnPrefab` 原生工厂 / 编辑器 `InstantiatePrefabAsset` / lemon-game `HookInstantiate`）汇入 `PrefabCache` 均不做 guid→id 归一 → `spriteId 0` 恒无效不渲染（发现 3，引擎面）。机器门全绿的原因：M9 断言全行为面，无实体可见性断言。

## 修复与防线

- `TdTemplateGen.cpp` `Sprite()` → `ecs::kSrEnabled`；`TdTemplateGen.h` +`kPreplacedTowers`。
- `SpriteRefs`：单组件归一体抽出（整场/树域物理一份）+ `ResolveTreeSpriteRefs`（`ResolveTreeScripts` 同款子树遍历；树外实体不动——spawn 热路径 O(子树)）。接线：`EditorContext::InstantiatePrefabAsset`（Play 态树域 / 编辑态整场+dirty 不变）+ 编辑器 `SetSpawnFn` 桥 + `GameEntry` `SetSpawnFn` 桥 + `HookInstantiate`（`IdxSpriteRefSource` 类上移钩子区之前）。
- smoke-td：stage 0 场景启用精灵基数 ≥ `kPreplacedTowers`；stage 13 掐火漏怪窗逐帧峰值 > 基数+3（+3 摆塔亦 prefab 孵化，窗外活怪证原生工厂链）；verdict 行 +`sprites(base/leakMax)`。
- 引擎单测 `TestTreeSpriteRefsEngine`（+9 checks）：id=0 归一 / 深度 2 漂移号与存量号 / 树外不动 / 幂等 / Null root。
- 模板重生成：`--gen-td-template Templates/tower-defense` 直跑（工程守卫过），git diff 仅 6 文件 11 行全为 flags；regen 门两侧同变仍绿。

## 门禁（[批文件 §4](../Plans/M9/2026-11-16-s1-td-render-fix.md)）

回归 full **34/34**（`PASS=34 FAIL=0`，bench-survivor 77 ≥65）/ engine-tests **35,860**（绊线 35,800 维持）/ script-tests 2,104 持平（ctest 4/4）/ vtable 63 / 金回放三档零重录 / 构建零警告（本批面）。smoke-td 新断言实测（独立复跑，env `LEMON_TD_CODEX_STRESS=500`）：**`sprites(base=6/6 leakMax=29 = OK)`**——基数恰 `kPreplacedTowers`（修复前 0），漏怪窗峰值 29（修复前 23 个孵化实体全不可见）。

> 复跑小坑：smoke-td 独立跑必须带 `LEMON_TD_CODEX_STRESS=500`（回归脚本内设；漏 env = 图鉴 505 行不满足 → 卡 stage 22 连带全场红，首跑 FAIL 即此非缺陷）。

## 备注

- td-test 的 `tools/sync-prefab-sprites.py` 在引擎修复后变冗余但无害（项目自决去留）；其 flags 手修与模板新档同值，无冲突。
- 走查面收益：M9 走查 B2「塔就地建成」与全程实体可见现在可过；向导第 3 分支新建项目同构健康。
- EcsTests.cpp:757 `onOrigin` unused 警告 = 既有非本批文件，登记不改（不混批）。
