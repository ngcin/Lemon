# M8.5 脚本作者路径真人走查清单

Status: 待执行（用户窗口）。走查通过 = M8.5 出口验收过 → 08 §0 M8.5 行勾销（已按机器面预勾，
走查后补"真人 ✅"）→ 段收官。

> 覆盖：② 脚本字段 Inspector 化（字段表 / Undo / Play 调参 / 持久化）、③ 资产引用字段
> （AssetRef 槽 / 选择器过滤 / SDK 重载）、热重载保值。
> 载体：**[demo/td-author-path](../../../demo/td-author-path/README.md)**（塔属性 = prefab + 脚本字段，
> 8 个字段覆盖全部 kind）+ `demo/svr-test`（真实工程，Spawner/Shooter 的 prefab 槽）。
> 依据：`docs/Manual/05-scripting.md`（脚本作者三节）+ 各批文件验收判据。
> 记录回写：`docs/DevLog/YYYY-MM-DD-acceptance-m85.md`。

## 0. 准备

- [ ] **0.1 机器面先跑一遍**（五分钟，确认不是环境问题再动手）：

      tools/editor-regression.sh quick build/mac   # ctest + guid-lint + 基础冒烟
      ./build/mac/Engine/Entry/lemon-game --project demo/td-author-path --frames 60

  期望看到 `[tower] ready label=塔A range=320 dmg=25 interval=0.6 target=Closest`。

- [ ] **0.2 备份**（走查会改 `demo/td-author-path` 的 `.scene`）：

      cp -r demo/td-author-path /tmp/td-author-path-backup

- [ ] **0.3 启动**（`--scene` 相对当前工作目录；编辑器不自动开 entryScene）：

      build/mac/Editor/lemon-editor --project demo/td-author-path \
          --scene demo/td-author-path/Scenes/Tower.scene

- [ ] **0.4 记录口径**：每项 `通过 / 不通过 / 观察`；不通过写「操作 → 期望 → 实际 → 截图」。
      走查中**不要**改代码（改完现象就变了，尤其热重载项）。

## A. 字段表（② Inspector 化）

| # | 操作 | 期望 | 记录 |
|---|---|---|---|
| A1 | 选中 `TowerA`，看 Inspector 脚本槽 | `TowerBrain` 下展开 8 行字段表，不是 JSON 文本 | |
| A2 | 看 `Range` / `Damage` / `Interval` | 拖拽数值控件，拖到越界自动夹在 `[40,800]` / `[1,200]` / `[0.1,5]` | |
| A3 | 看 `Target` | 下拉三项（First/Strongest/Closest），不是数字输入 | |
| A4 | 看 `Tint` | 色块控件，点开是取色器 | |
| A5 | 看 `Muzzle` | 双轴（X/Y）两格 | |
| A6 | 看 `Label` | 文本框，可输入中文 | |
| A7 | 未编辑过的字段 | 值旁边灰字 `(默认)` 提示（表示"档里没有这个键"） | |
| A8 | 改 `Range` → `Ctrl+Z` | 撤销回到改前的值（字段轨 Undo = 袋 JSON 前后快照） | |
| A9 | 连拖 `Range` 十几次再松手 | Undo 栈只多**一条**（拖拽合并），不是十几条 | |
| A10 | 改任意字段 → `Ctrl+S` → 用文本编辑器看 `Scenes/Tower.scene` | `scripts[].fields` 里出现对应键值（真源是档） | |

## B. 资产引用（③ AssetRef）

| # | 操作 | 期望 | 记录 |
|---|---|---|---|
| B1 | 点 `Bullet` 槽 | 弹出资产列表，**只列 prefab**（`[Asset(Prefab)]` 过滤），不是全部资产 | |
| B2 | 从 AssetBrowser 把 `Bullet.prefab` 拖到 `Bullet` 槽 | 绑定成功，槽上显示文件名 + guid tooltip | |
| B3 | 右键槽 → 清空 | 值变 `(none)`，无报错 | |
| B4 | 把槽绑到不存在的 guid（手改档再重开） | 槽红字 `⚠ 无对应 prefab`，不崩 | |
| B5 | 打开 `demo/svr-test`，选带 `Spawner`/`Shooter` 的实体 | `prefabId` / `projectileId` 是**下拉槽**（不再是裸数字），口径仍 u32 低 32 位 | |

## C. Play 调参（② 双态读写）

| # | 操作 | 期望 | 记录 |
|---|---|---|---|
| C1 | 进 Play，看控制台 | `[tower] ready label=塔A range=320 ...`（值来自档） | |
| C2 | Play 中拖 `Range` 到 420 | 当场生效；Play 中该字段 Undo 禁用（灰） | |
| C3 | Stop | 面板值回到档里的 320（Play 态改动不写档） | |
| C4 | 进 Play → 改 `Target` 下拉 → Stop → 再进 Play | 第二次仍是档值（Play 态改动不落盘） | |

## D. 热重载保值（⑤）

| # | 操作 | 期望 | 记录 |
|---|---|---|---|
| D1 | 进 Play，拖 `Range` 到 420；改 `TowerBrain.cs` 里任意注释触发换装 | 换装后面板/`[tower] tick3` 的 `Range` **仍是 420**（不退回 320） | |
| D2 | 同上，观察 `Label` | 回落到档值 `塔A`（string 不入迁移包 = 设计边界） | |
| D3 | 同上，观察 `Target` / `Tint` / `Muzzle` / `Bullet` | 全部保真（enum 内部转 long、结构体原样） | |
| D4 | 换装后看控制台 | 无 `热重载保值：… 无对应值` warn（有 = 字段集对不上，记录类名.字段） | |
| D5 | 在 `TowerBrain` 里新加一个 `[ShowInInspector] public int Floor = 1;` 再换装 | 一条对账 warn（`TowerBrain.Floor`），值取声明默认值——**预期行为** | |

## E. prefab 携带字段

| # | 操作 | 期望 | 记录 |
|---|---|---|---|
| E1 | 把 `Prefabs/Tower.prefab` 拖进场景 | 新塔自带 `TowerBrain` + 同一份字段值（拖进来就是配好的塔） | |
| E2 | 改新塔的 `Range` → `Ctrl+S` → 重开场景 | 值保留（`Meta.prefabId` 回链不影响字段持久化） | |

## F. 观感项（不设通过线，记感受即可）

- 字段表行高/对齐与 C++ 组件表是否一致（同一个 `DrawField` 分派）
- 8 行字段是否让脚本槽显得过长（折叠/分组要不要做）
- `(默认)` 灰字是否够醒目 / 是否该改成具体默认值（当前不谎报默认值，见批③ 决策）
- prefab 槽下拉的排序是否好用（按 relPath？按 guid？）

## 已知边界（别当 bug）

1. **string 不保值**（D2）——`StateBag` 只收值类型；要保住就在脚本里覆写 `OnHotReloadOut/In`。
2. **刷怪工厂出生不带脚本**——`Spawner`/`WaveDirector` 走 `PrefabCache::Spawn` 只实例化；
   运行时刷出的塔要脚本就 `Instantiate.Prefab(AssetRef)` 或出生后 `AddComponent`。
   批⑥ 拍板"不改"的理由见 [批文件](./2026-11-02-b6-closeout.md)。
3. **对账 warn 只有单侧实证**（D5 是新加字段那一侧；删字段侧要真删一个字段再换装）。
