# TD 作者路径样例（M8.5 出口验收载体）

一座塔的全部配置写在**脚本字段**里，随 `.scene` 持久化——不碰 JSON、不手填 GUID。
这就是 M8.5 要交付的东西的最小可跑形态：**塔属性 = prefab + 脚本字段**。

```
project.lemon                 入口场景声明（entryScene = Scenes/Tower.scene）
Assets/tower.png              16×16 塔贴图（自带 .meta guid）
Assets/Scripts/Game.csproj    脚本工程（引 Lemon.SDK；HintPath 创建期固化）
Assets/Scripts/GameMain.cs    域入口：Behaviours.Register<TowerBrain>()
Assets/Scripts/TowerBrain.cs  作者写的全部内容：8 个 [ShowInInspector] 字段
Prefabs/Tower.prefab          塔 prefab（自带同一份 scripts[].fields）
Prefabs/Bullet.prefab         弹丸 prefab（AssetRef 字段的绑定目标）
Scenes/Tower.scene            塔实例（Meta.prefabId 回链 + scripts[].fields）
```

## 打开与跑

```bash
# 编辑器（交互）——注意 --scene 相对**当前工作目录**，不是项目根：
# 编辑器启动不自动打开 entryScene（那是运行时的口径），必须显式给场景
./build/mac/Editor/lemon-editor --project demo/td-author-path \
    --scene demo/td-author-path/Scenes/Tower.scene

# 无头验收（脚本值必须来自 .scene，而不是代码默认值）
dotnet build demo/td-author-path/Assets/Scripts/Game.csproj -v q --nologo \
    -o demo/td-author-path/.lemon/bin
./build/mac/Engine/Entry/lemon-game --project demo/td-author-path --frames 60
```

期望输出（`ready` 行 = 档里的值，`tick3` 行 = 第 3 帧仍在）：

```
[tower] ready label=塔A range=320 dmg=25 interval=0.6 target=Closest bullet=7e58b00000000002 tint=ff5aaaff muzzle=(0,-18)
[tower] tick3 range=320 dmg=25 target=Closest label=塔A
```

代码里的默认值是 `range=240 dmg=12 interval=0.8 target=First`——看到 `320/25/0.6/Closest`
就说明 `.scene` 的 `scripts[].fields` 真的落到了实例上（回归链 `td-author-path smoke` 就钉这一行）。

## 作者路径剧本（真人走查五步）

1. **看见字段表**：编辑器打开项目 → 选中场景里的 `TowerA` → Inspector 底部脚本槽
   `TowerBrain` 下展开 8 行字段（不是 JSON，是控件）。
2. **改字段**：把 `Range` 从 320 拖到 420、`Target` 下拉换 `Strongest`、`Tint` 换个色、
   `Bullet` 槽点开选 `Bullet.prefab` → `Ctrl+S`。打开 `Scenes/Tower.scene` 会看到
   `scripts[].fields` 里对应值变了（真源是档，不是面板缓存）。
3. **Play 生效**：进 Play，控制台 `[tower] ready` 行报的就是新值；`Range/Interval`
   同时写进了引擎的 `Shooter` 组件（脚本配表、引擎执行）。
4. **Play 中调参**：Play 时再拖 `Range` → 当场生效；Stop 后回档值（Play 态改动不写档）。
5. **热重载保值**：Play 中改 `TowerBrain.cs`（比如改个注释）触发换装 → 面板/日志里的
   `Range` **还是你刚拖的 420**，不会退回档里的 320。`Label`（string）会回落档值
   ——这是设计边界，见下。

## 字段表（TowerBrain）

| 字段 | 类型 | 控件 | 备注 |
|---|---|---|---|
| `Range` | float + `[Range(40,800)]` | 拖拽夹取 | 索敌半径 |
| `Damage` | float + `[Range(1,200)]` | 拖拽夹取 | 单发伤害 |
| `Interval` | float + `[Range(0.1,5)]` | 拖拽夹取 | 射击间隔 |
| `Target` | enum `TowerTarget` | 下拉 | 档里写名字（`"Closest"`），改枚举序不破档 |
| `Label` | string | 文本框 | 可编辑可存档，**不参与热重载保值** |
| `Tint` | `Color` | 色块 | u32 ABGR |
| `Bullet` | `AssetRef` + `[Asset(Prefab)]` | 资产槽（按类目过滤） | 零手填 GUID |
| `Muzzle` | `Vec2` | 双轴 | 炮口偏移 |

`.scene` 里对应的就是这一段（作者永远不用手写它）：

```json
"scripts":[{"guid":0,"class":"TowerBrain","fields":{
  "Range":320.0,"Damage":25.0,"Interval":0.6,"Target":"Closest","Label":"塔A",
  "Tint":4284132095,"Bullet":{"guid":"7e58b00000000002","kind":"prefab"},
  "Muzzle":[0.0,-18.0]}}]
```

## 已知边界（写在这里，免得走查时当成 bug）

- **string 不保值**：`StateBag` 只收值类型，`Label` 换装后回落档值。要跨换装保住文本，
  在脚本里覆写 `OnHotReloadOut/In` 手工搬。
- **刷怪工厂出生不带脚本实例**：`Spawner` / `WaveDirector` 走 `PrefabCache::Spawn`
  只实例化、不解析 `scripts[]`（M8.5 批⑥ 拍板：不改——出生路径是万级热路径，
  逐次树扫描不免费；脚本侧已有等价通道 `Instantiate.Prefab(AssetRef)` 会解析脚本）。
  所以"运行时刷出来的塔"要脚本就显式 `Instantiate.Prefab`，或出生后 `AddComponent`。
- **`.lemon/` 是构建/缓存目录**（manifest、bin、baked），不入库；删掉只会让下次打开
  重新扫一遍（spriteId 可能变，装载期按 guid 归一）。
