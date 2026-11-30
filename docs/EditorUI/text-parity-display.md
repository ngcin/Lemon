# 文案对照 · display（检查器组件标题与字段标签）

> 口径、总计、裁决点与观察项汇总见 [text-parity.md](./text-parity.md)；术语依据见 [unity-terms.md](./unity-terms.md)。单元格约定：`\|` = 竖线，`\n` = 换行，首尾比常规多一个空格 = 文案自带空格。依据里的 K4 拿不准标记已于 2026-11-29 全部裁决归位（见主文件「裁决记录」），不再新增。

> 所属模块：`Editor/Strings/{zh-CN,en}/display.json`。含组件标题 37 键的 zh 目标（统一改英文类型名）与字段标签处置。

## display

> 202 键：`display.<组件>` = 组件标题，`display.<组件>.<字段>` = 字段标签，由 `InspectorPanel.cpp:97-98` 动态拼键消费。组件标题形态规则（裁决点 ①，2026-11-29 追认：类型名原样）。

### 保留（202 键）

`display.Velocity.v`, `display.Hierarchy.parent`, `display.Hierarchy.firstChild`, `display.Hierarchy.next`, `display.Hierarchy.prev`, `display.Meta.prefabId`, `display.Meta.team`, `display.Meta.layer`, `display.Meta.tag`, `display.Meta.guid`, `display.SpriteRenderer.spriteId`, `display.SpriteRenderer.colorRGBA`, `display.SpriteRenderer.sortOrder`, `display.SpriteRenderer.sortingLayer`, `display.SpriteRenderer.ysort`, `display.SpriteRenderer.spriteGuid`, `display.Animator2D.clipId`, `display.Animator2D.time`, `display.Animator2D.speed`, `display.Animator2D.loop`, `display.Animator2D.playOnStart`, `display.Animator2D.curFrame`, `display.Animator2D.nextClipId`, `display.Animator2D.fadeRemain`, `display.Animator2D.nextLoop`, `display.Animator2D.ended`, `display.ParticleEmitterRef.emitterId`, `display.ParticleEmitterRef.playing`, `display.SortingOverride.order`, `display.Health.max`, `display.Health.cur`, `display.Health.iFrames`, `display.Health.iframeWindow`, `display.Mover.speed`, `display.Patrol.a`, `display.Patrol.b`, `display.Patrol.pauseTime`, `display.Patrol.headingToB`, `display.Chase.speed`, `display.Chase.aggroRange`, `display.Chase.keepRange`, `display.Chase.targetTeam`, `display.Chase.target`, `display.Flee.speed`, `display.Flee.range`, `display.Shooter.projectileId`, `display.Shooter.interval`, `display.Shooter.range`, `display.Shooter.targetTeam`, `display.Shooter.cooldown`, `display.Shooter.target`, `display.Projectile.speed`, `display.Projectile.lifetime`, `display.Projectile.damage`, `display.Projectile.age`, `display.Projectile.pierce`, `display.Projectile.homing`, `display.Projectile.hits`, `display.Projectile.hitRadius`, `display.Projectile.knockback`, `display.Projectile.hitHead`, `display.Projectile.hitMemory0`, `display.Projectile.hitMemory1`, `display.Projectile.hitMemory2`, `display.Projectile.hitMemory3`, `display.Spawner.prefabId`, `display.Spawner.interval`, `display.Spawner.burst`, `display.Spawner.range`, `display.Spawner.maxAlive`, `display.Spawner.spawnTeam`, `display.Spawner.cooldown`, `display.Hazard.dps`, `display.Hazard.tickInterval`, `display.Hazard.tickPhase`, `display.Hazard.radius`, `display.Collectible.kind`, `display.Collectible.state`, `display.Collectible.magnetRadius`, `display.Collectible.magnetSpeed`, `display.Collectible.value`, `display.Collectible.target`, `display.Trigger2D.triggerId`, `display.Trigger2D.once`, `display.Trigger2D.inside`, `display.Trigger2D.fired`, `display.Trigger2D.radius`, `display.Knockback.impulse`, `display.Knockback.decay`, `display.Stats.moveSpeed`, `display.Stats.attack`, `display.Stats.defense`, `display.Stats.critRate`, `display.Stats.critDmg`, `display.Stats.pickupRadius`, `display.Stats.luck`, `display.StatusEffects.count`, `display.StatusEffects.active`, `display.Inventory.count`, `display.Inventory.gold`, `display.Inventory.items`, `display.Equipment.weaponId`, `display.Equipment.armorId`, `display.Equipment.relicIds`, `display.XpProgress.xp`, `display.XpProgress.xpToNext`, `display.XpProgress.level`, `display.IncrementalState.rate`, `display.IncrementalState.multiplier`, `display.IncrementalState.cached`, `display.WaveDirector.spawnTeam`, `display.WaveDirector.capAlive`, `display.WaveDirector.waveCount`, `display.WaveDirector.time`, `display.WaveDirector.waveIndex`, `display.WaveDirector.cd0`, `display.WaveDirector.cd1`, `display.WaveDirector.cd2`, `display.WaveDirector.cd3`, `display.WaveDirector.spawned0`, `display.WaveDirector.spawned1`, `display.WaveDirector.spawned2`, `display.WaveDirector.spawned3`, `display.WaveDirector.waves`, `display.AnimGraph.controllerGuid`, `display.AnimGraph.setGuid`, `display.AnimGraph.inited`, `display.AnimParams.param0`, `display.AnimParams.param1`, `display.AnimParams.param2`, `display.AnimParams.param3`, `display.AnimParams.param4`, `display.AnimParams.param5`, `display.AnimParams.param6`, `display.AnimParams.param7`, `display.UIDocument.sourceAssetGuid`, `display.UIDocument.showOnStart`, `display.UIDocument.modal`, `display.UIDocument.reserved`, `display.AudioSource.clipGuid`, `display.AudioSource.volume`, `display.AudioSource.refDist`, `display.AudioSource.maxDist`, `display.AudioSource.flags`, `display.AudioSource.group`, `display.Light2D.type`, `display.Light2D.blend`, `display.Light2D.color`, `display.Light2D.intensity`, `display.Light2D.range`, `display.Light2D.angle`, `display.Light2D.innerRatio`, `display.Light2D.maskSprite`, `display.Light2D.flags`, `display.BlobShadow2D.radius`, `display.BlobShadow2D.aspect`, `display.BlobShadow2D.offsetY`, `display.BlobShadow2D.opacity`, `display.FlowFollower.speed`
, `display.Transform2D`, `display.Transform2D.pos`, `display.Transform2D.rot`, `display.Transform2D.scale`, `display.Velocity`, `display.Hierarchy`, `display.Meta`, `display.DestroyQueueTag`, `display.SpriteRenderer`, `display.Animator2D`, `display.ParticleEmitterRef`, `display.SortingOverride`, `display.Health`, `display.Mover`, `display.Patrol`, `display.Chase`, `display.Flee`, `display.Shooter`, `display.Projectile`, `display.Spawner`, `display.Hazard`, `display.Collectible`, `display.Trigger2D`, `display.Knockback`, `display.Stats`, `display.StatusEffects`, `display.Inventory`, `display.Equipment`, `display.XpProgress`, `display.IncrementalState`, `display.WaveDirector`, `display.AnimGraph`, `display.AnimParams`, `display.UIDocument`, `display.AudioSource`, `display.Light2D`, `display.BlobShadow2D`, `display.FlowFollower`, `display.NavGoal`, `display.NavBlocker`, `display.SpriteRenderer.flipX`, `display.SpriteRenderer.flipY`, `display.SpriteRenderer.enabled`

### 改文案（0 键）

| 键 | 现状 zh | 现状 en | 目标 zh | 目标 en | 依据 |
|---|---|---|---|---|---|
| （无） | | | | | |
### 删除（0 键）

| 键 | 现状 zh | 现状 en | 依据 |
|---|---|---|---|
| （无） | | | |
### 新增（0 键）

| 拟用键名 | 目标 zh | 目标 en | 用途（原型元素） | 依据 |
|---|---|---|---|---|
| （无） | | | | |
### 观察项

- 组件标题 37 键的 zh 目标 = en 现值（C# 类型名原样），en 不动——裁决点 ①（2026-11-29 追认）：zh / en 均为类型名原样，Unity 编辑器 UI 不翻译组件标题（T68）。
- 字段标签 en 侧多为 C# 字段名原样（max / cur / moveSpeed …），与 Unity 对自定义脚本字段「按声明名显示」一致，不动；仅 Transform2D 三项按 Unity 原文改 Position / Rotation / Scale（T54）。
- `display.Projectile.hitHead`「命中队列头」、`hitMemory0–3`「命中记录 0–3」是运行时内部字段，是否在检查器里标「（内部）」或隐藏属批⑨ 范围，不在文案表处理。
- `display.AudioSource.flags`「标志位 / flags」仍是原始位域标签；K6 只拆了 SpriteRenderer 的 flags，本键暂留。
- 原型 panels.mjs:240 把 Order In Layer 写成短标签「排序」，现状 zh「图层顺序」（T55：Unity zh 未给 Order In Layer 译名）保留。
