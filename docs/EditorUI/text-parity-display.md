# 文案对照 · display（检查器组件标题与字段标签）

> 口径、总计、裁决点与观察项汇总见 [text-parity.md](./text-parity.md)；术语依据见 [unity-terms.md](./unity-terms.md)。单元格约定：`\|` = 竖线，`\n` = 换行，首尾比常规多一个空格 = 文案自带空格。依据里的 K4 拿不准标记已于 2026-11-29 全部裁决归位（见主文件「裁决记录」），不再新增。

> 所属模块：`Editor/Strings/{zh-CN,en}/display.json`。含组件标题 37 键的 zh 目标（统一改英文类型名）与字段标签处置。

## display

> 200 键：`display.<组件>` = 组件标题，`display.<组件>.<字段>` = 字段标签，由 `InspectorPanel.cpp:97-98` 动态拼键消费。组件标题形态规则（裁决点 ①，2026-11-29 追认：类型名原样）。

### 保留（159 键）

`display.Velocity.v`, `display.Hierarchy.parent`, `display.Hierarchy.firstChild`, `display.Hierarchy.next`, `display.Hierarchy.prev`, `display.Meta.prefabId`, `display.Meta.team`, `display.Meta.layer`, `display.Meta.tag`, `display.Meta.guid`, `display.SpriteRenderer.spriteId`, `display.SpriteRenderer.colorRGBA`, `display.SpriteRenderer.sortOrder`, `display.SpriteRenderer.sortingLayer`, `display.SpriteRenderer.ysort`, `display.SpriteRenderer.spriteGuid`, `display.Animator2D.clipId`, `display.Animator2D.time`, `display.Animator2D.speed`, `display.Animator2D.loop`, `display.Animator2D.playOnStart`, `display.Animator2D.curFrame`, `display.Animator2D.nextClipId`, `display.Animator2D.fadeRemain`, `display.Animator2D.nextLoop`, `display.Animator2D.ended`, `display.ParticleEmitterRef.emitterId`, `display.ParticleEmitterRef.playing`, `display.SortingOverride.order`, `display.Health.max`, `display.Health.cur`, `display.Health.iFrames`, `display.Health.iframeWindow`, `display.Mover.speed`, `display.Patrol.a`, `display.Patrol.b`, `display.Patrol.pauseTime`, `display.Patrol.headingToB`, `display.Chase.speed`, `display.Chase.aggroRange`, `display.Chase.keepRange`, `display.Chase.targetTeam`, `display.Chase.target`, `display.Flee.speed`, `display.Flee.range`, `display.Shooter.projectileId`, `display.Shooter.interval`, `display.Shooter.range`, `display.Shooter.targetTeam`, `display.Shooter.cooldown`, `display.Shooter.target`, `display.Projectile.speed`, `display.Projectile.lifetime`, `display.Projectile.damage`, `display.Projectile.age`, `display.Projectile.pierce`, `display.Projectile.homing`, `display.Projectile.hits`, `display.Projectile.hitRadius`, `display.Projectile.knockback`, `display.Projectile.hitHead`, `display.Projectile.hitMemory0`, `display.Projectile.hitMemory1`, `display.Projectile.hitMemory2`, `display.Projectile.hitMemory3`, `display.Spawner.prefabId`, `display.Spawner.interval`, `display.Spawner.burst`, `display.Spawner.range`, `display.Spawner.maxAlive`, `display.Spawner.spawnTeam`, `display.Spawner.cooldown`, `display.Hazard.dps`, `display.Hazard.tickInterval`, `display.Hazard.tickPhase`, `display.Hazard.radius`, `display.Collectible.kind`, `display.Collectible.state`, `display.Collectible.magnetRadius`, `display.Collectible.magnetSpeed`, `display.Collectible.value`, `display.Collectible.target`, `display.Trigger2D.triggerId`, `display.Trigger2D.once`, `display.Trigger2D.inside`, `display.Trigger2D.fired`, `display.Trigger2D.radius`, `display.Knockback.impulse`, `display.Knockback.decay`, `display.Stats.moveSpeed`, `display.Stats.attack`, `display.Stats.defense`, `display.Stats.critRate`, `display.Stats.critDmg`, `display.Stats.pickupRadius`, `display.Stats.luck`, `display.StatusEffects.count`, `display.StatusEffects.active`, `display.Inventory.count`, `display.Inventory.gold`, `display.Inventory.items`, `display.Equipment.weaponId`, `display.Equipment.armorId`, `display.Equipment.relicIds`, `display.XpProgress.xp`, `display.XpProgress.xpToNext`, `display.XpProgress.level`, `display.IncrementalState.rate`, `display.IncrementalState.multiplier`, `display.IncrementalState.cached`, `display.WaveDirector.spawnTeam`, `display.WaveDirector.capAlive`, `display.WaveDirector.waveCount`, `display.WaveDirector.time`, `display.WaveDirector.waveIndex`, `display.WaveDirector.cd0`, `display.WaveDirector.cd1`, `display.WaveDirector.cd2`, `display.WaveDirector.cd3`, `display.WaveDirector.spawned0`, `display.WaveDirector.spawned1`, `display.WaveDirector.spawned2`, `display.WaveDirector.spawned3`, `display.WaveDirector.waves`, `display.AnimGraph.controllerGuid`, `display.AnimGraph.setGuid`, `display.AnimGraph.inited`, `display.AnimParams.param0`, `display.AnimParams.param1`, `display.AnimParams.param2`, `display.AnimParams.param3`, `display.AnimParams.param4`, `display.AnimParams.param5`, `display.AnimParams.param6`, `display.AnimParams.param7`, `display.UIDocument.sourceAssetGuid`, `display.UIDocument.showOnStart`, `display.UIDocument.modal`, `display.UIDocument.reserved`, `display.AudioSource.clipGuid`, `display.AudioSource.volume`, `display.AudioSource.refDist`, `display.AudioSource.maxDist`, `display.AudioSource.flags`, `display.AudioSource.group`, `display.Light2D.type`, `display.Light2D.blend`, `display.Light2D.color`, `display.Light2D.intensity`, `display.Light2D.range`, `display.Light2D.angle`, `display.Light2D.innerRatio`, `display.Light2D.maskSprite`, `display.Light2D.flags`, `display.BlobShadow2D.radius`, `display.BlobShadow2D.aspect`, `display.BlobShadow2D.offsetY`, `display.BlobShadow2D.opacity`, `display.FlowFollower.speed`

### 改文案（40 键）

| 键 | 现状 zh | 现状 en | 目标 zh | 目标 en | 依据 |
|---|---|---|---|---|---|
| `display.Transform2D` | 变换 | Transform2D | Transform2D | Transform2D | RC-1 组件标题 = C# 类型名（裁决点 ①）；对应 Transform（T53 / T54） |
| `display.Transform2D.pos` | 位置 | pos | 位置 | Position | T54 en 取 Unity 原文（zh「位置」不变） |
| `display.Transform2D.rot` | 旋转 | rot | 旋转 | Rotation | T54 en 取 Unity 原文（zh「旋转」不变） |
| `display.Transform2D.scale` | 缩放 | scale | 缩放 | Scale | T54 en 取 Unity 原文（zh「缩放」不变） |
| `display.Velocity` | 速度 | Velocity | Velocity | Velocity | RC-1 组件标题 = C# 类型名（裁决点 ①）；Lemon 自有组件，Unity 无对应物，用 C# 类型名原样 |
| `display.Hierarchy` | 层级 | Hierarchy | Hierarchy | Hierarchy | RC-1 组件标题 = C# 类型名（裁决点 ①）；Lemon 自有组件，Unity 无对应物，用 C# 类型名原样 |
| `display.Meta` | 元数据 | Meta | Meta | Meta | RC-1 组件标题 = C# 类型名（裁决点 ①）；Lemon 自有组件，Unity 无对应物，用 C# 类型名原样 |
| `display.DestroyQueueTag` | 销毁队列标记 | DestroyQueueTag | DestroyQueueTag | DestroyQueueTag | RC-1 组件标题 = C# 类型名（裁决点 ①）；Lemon 自有组件，Unity 无对应物，用 C# 类型名原样 |
| `display.SpriteRenderer` | 精灵渲染器 | SpriteRenderer | SpriteRenderer | SpriteRenderer | RC-1 组件标题 = C# 类型名（裁决点 ①）；对应 Sprite Renderer（T55） |
| `display.Animator2D` | 动画控制器 | Animator2D | Animator2D | Animator2D | RC-1 组件标题 = C# 类型名（裁决点 ①）；zh 现状「动画控制器」与状态机资产译名撞词（T10） |
| `display.ParticleEmitterRef` | 粒子发射器引用 | ParticleEmitterRef | ParticleEmitterRef | ParticleEmitterRef | RC-1 组件标题 = C# 类型名（裁决点 ①）；Lemon 自有组件，Unity 无对应物，用 C# 类型名原样 |
| `display.SortingOverride` | 排序覆盖 | SortingOverride | SortingOverride | SortingOverride | RC-1 组件标题 = C# 类型名（裁决点 ①）；Lemon 自有组件，Unity 无对应物，用 C# 类型名原样 |
| `display.Health` | 生命值 | Health | Health | Health | RC-1 组件标题 = C# 类型名（裁决点 ①）；原型 panels.mjs:328 已作 Health |
| `display.Mover` | 移动器 | Mover | Mover | Mover | RC-1 组件标题 = C# 类型名（裁决点 ①）；Lemon 自有组件，Unity 无对应物，用 C# 类型名原样 |
| `display.Patrol` | 巡逻 | Patrol | Patrol | Patrol | RC-1 组件标题 = C# 类型名（裁决点 ①）；Lemon 自有组件，Unity 无对应物，用 C# 类型名原样 |
| `display.Chase` | 追逐 | Chase | Chase | Chase | RC-1 组件标题 = C# 类型名（裁决点 ①）；Lemon 自有组件，Unity 无对应物，用 C# 类型名原样 |
| `display.Flee` | 逃离 | Flee | Flee | Flee | RC-1 组件标题 = C# 类型名（裁决点 ①）；Lemon 自有组件，Unity 无对应物，用 C# 类型名原样 |
| `display.Shooter` | 射手 | Shooter | Shooter | Shooter | RC-1 组件标题 = C# 类型名（裁决点 ①）；Lemon 自有组件，Unity 无对应物，用 C# 类型名原样 |
| `display.Projectile` | 投射物 | Projectile | Projectile | Projectile | RC-1 组件标题 = C# 类型名（裁决点 ①）；Lemon 自有组件，Unity 无对应物，用 C# 类型名原样 |
| `display.Spawner` | 生成器 | Spawner | Spawner | Spawner | RC-1 组件标题 = C# 类型名（裁决点 ①）；Lemon 自有组件，Unity 无对应物，用 C# 类型名原样 |
| `display.Hazard` | 危险区 | Hazard | Hazard | Hazard | RC-1 组件标题 = C# 类型名（裁决点 ①）；Lemon 自有组件，Unity 无对应物，用 C# 类型名原样 |
| `display.Collectible` | 可拾取物 | Collectible | Collectible | Collectible | RC-1 组件标题 = C# 类型名（裁决点 ①）；Lemon 自有组件，Unity 无对应物，用 C# 类型名原样 |
| `display.Trigger2D` | 触发器 | Trigger2D | Trigger2D | Trigger2D | RC-1 组件标题 = C# 类型名（裁决点 ①）；Lemon 自有组件，Unity 无对应物，用 C# 类型名原样 |
| `display.Knockback` | 击退 | Knockback | Knockback | Knockback | RC-1 组件标题 = C# 类型名（裁决点 ①）；Lemon 自有组件，Unity 无对应物，用 C# 类型名原样 |
| `display.Stats` | 属性 | Stats | Stats | Stats | RC-1 组件标题 = C# 类型名（裁决点 ①）；Lemon 自有组件，Unity 无对应物，用 C# 类型名原样 |
| `display.StatusEffects` | 状态效果 | StatusEffects | StatusEffects | StatusEffects | RC-1 组件标题 = C# 类型名（裁决点 ①）；Lemon 自有组件，Unity 无对应物，用 C# 类型名原样 |
| `display.Inventory` | 物品栏 | Inventory | Inventory | Inventory | RC-1 组件标题 = C# 类型名（裁决点 ①）；Lemon 自有组件，Unity 无对应物，用 C# 类型名原样 |
| `display.Equipment` | 装备 | Equipment | Equipment | Equipment | RC-1 组件标题 = C# 类型名（裁决点 ①）；Lemon 自有组件，Unity 无对应物，用 C# 类型名原样 |
| `display.XpProgress` | 经验进度 | XpProgress | XpProgress | XpProgress | RC-1 组件标题 = C# 类型名（裁决点 ①）；Lemon 自有组件，Unity 无对应物，用 C# 类型名原样 |
| `display.IncrementalState` | 增量状态 | IncrementalState | IncrementalState | IncrementalState | RC-1 组件标题 = C# 类型名（裁决点 ①）；Lemon 自有组件，Unity 无对应物，用 C# 类型名原样 |
| `display.WaveDirector` | 波次导演 | WaveDirector | WaveDirector | WaveDirector | RC-1 组件标题 = C# 类型名（裁决点 ①）；Lemon 自有组件，Unity 无对应物，用 C# 类型名原样 |
| `display.AnimGraph` | 动画图 | AnimGraph | AnimGraph | AnimGraph | RC-1 组件标题 = C# 类型名（裁决点 ①）；Lemon 自有组件，Unity 无对应物，用 C# 类型名原样 |
| `display.AnimParams` | 动画参数 | AnimParams | AnimParams | AnimParams | RC-1 组件标题 = C# 类型名（裁决点 ①）；Lemon 自有组件，Unity 无对应物，用 C# 类型名原样 |
| `display.UIDocument` | UI 文档 | UIDocument | UIDocument | UIDocument | RC-1 组件标题 = C# 类型名（裁决点 ①）；对应 UIDocument（T60） |
| `display.AudioSource` | 音频源 | AudioSource | AudioSource | AudioSource | RC-1 组件标题 = C# 类型名（裁决点 ①）；对应 Audio Source（T58） |
| `display.Light2D` | 2D 光源 | Light2D | Light2D | Light2D | RC-1 组件标题 = C# 类型名（裁决点 ①）；对应 Light 2D（T57） |
| `display.BlobShadow2D` | Blob 阴影 | BlobShadow2D | BlobShadow2D | BlobShadow2D | RC-1 组件标题 = C# 类型名（裁决点 ①）；Lemon 自有组件，Unity 无对应物，用 C# 类型名原样 |
| `display.FlowFollower` | 流场跟随 | FlowFollower | FlowFollower | FlowFollower | RC-1 组件标题 = C# 类型名（裁决点 ①）；Lemon 自有组件，Unity 无对应物，用 C# 类型名原样 |
| `display.NavGoal` | 导航目标 | NavGoal | NavGoal | NavGoal | RC-1 组件标题 = C# 类型名（裁决点 ①）；Lemon 自有组件，Unity 无对应物，用 C# 类型名原样 |
| `display.NavBlocker` | 导航阻挡 | NavBlocker | NavBlocker | NavBlocker | RC-1 组件标题 = C# 类型名（裁决点 ①）；Lemon 自有组件，Unity 无对应物，用 C# 类型名原样 |

### 删除（1 键）

| 键 | 现状 zh | 现状 en | 依据 |
|---|---|---|---|
| `display.SpriteRenderer.flags` | 标志位 | flags | K6：flags 按位拆成具名复选框（翻转 X / 翻转 Y / 启用 / 按 Y 排序）后不再显示原始位域；数据不动 |

### 新增（3 键）

| 拟用键名 | 目标 zh | 目标 en | 用途（原型元素） | 依据 |
|---|---|---|---|---|
| `display.SpriteRenderer.flipX` | 翻转 X | Flip X | SpriteRenderer 翻转 X 复选框（flags 位拆分） | K6；T55（Flip） |
| `display.SpriteRenderer.flipY` | 翻转 Y | Flip Y | SpriteRenderer 翻转 Y 复选框（flags 位拆分） | K6；T55（Flip） |
| `display.SpriteRenderer.enabled` | 启用 | Enabled | SpriteRenderer 启用复选框（flags 位拆分）；「按 Y 排序」沿用 display.SpriteRenderer.ysort | K6 |

### 观察项

- 组件标题 37 键的 zh 目标 = en 现值（C# 类型名原样），en 不动——裁决点 ①（2026-11-29 追认）：zh / en 均为类型名原样，Unity 编辑器 UI 不翻译组件标题（T68）。
- 字段标签 en 侧多为 C# 字段名原样（max / cur / moveSpeed …），与 Unity 对自定义脚本字段「按声明名显示」一致，不动；仅 Transform2D 三项按 Unity 原文改 Position / Rotation / Scale（T54）。
- `display.Projectile.hitHead`「命中队列头」、`hitMemory0–3`「命中记录 0–3」是运行时内部字段，是否在检查器里标「（内部）」或隐藏属批⑨ 范围，不在文案表处理。
- `display.AudioSource.flags`「标志位 / flags」仍是原始位域标签；K6 只拆了 SpriteRenderer 的 flags，本键暂留。
- 原型 panels.mjs:240 把 Order In Layer 写成短标签「排序」，现状 zh「图层顺序」（T55：Unity zh 未给 Order In Layer 译名）保留。
