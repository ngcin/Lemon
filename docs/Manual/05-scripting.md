# C# 脚本

玩法逻辑写 C#（.NET 10），工程就是项目里的 `Game/`（标准 csproj，引用
`Lemon.SDK.dll`——向导自动锚本机路径）。编辑器内改代码**热重载**约 2 秒生效。

## LemonBehaviour 生命周期

脚本组件继承 `LemonBehaviour`，挂在实体上（Inspector 的 Script 槽，同实体同类型唯一；
每实体最多 8 个脚本）：

```csharp
using Lemon;

public sealed class PlayerMovement : LemonBehaviour
{
    private Stats stats;

    protected override void Start()   // 首帧 Update 之前统一跑
        => stats = gameObject.GetComponent<Stats>();

    protected override void Update()  // 60Hz 固定步长（≙ Unity FixedUpdate 语义）
    {
        if (!gameObject.Alive) return;
        // ... 每帧逻辑
    }
}
```

| 回调 | 时机 |
|---|---|
| `Awake` / `OnEnable` | 挂载/启用 |
| `Start` | 首帧 Update 前 |
| `Update` | 60Hz 固定步长（无 FixedUpdate——模拟即固定步） |
| `LateUpdate` | 同 tick 末尾 |
| `OnDestroy` | 移除/销毁 |
| `OnHotReloadOut/In(StateBag)` | 热重载状态迁移（仅值类型可入包；`[ShowInInspector]` 字段已自动保值，见下文） |

## GameObject 门面

| API | 语义 |
|---|---|
| `gameObject.Alive` | 句柄有效性自查 |
| `TryGetComponent<T>(out T)` / `GetComponent<T>()` | 读组件（拷贝语义，低频糖） |
| `gameObject.SetComponent(in T)` | 整写回（改字段的标准姿势：读出来 → 改 → 整写） |
| `AddComponent<T>()` / `RemoveComponent<T>()` | 加/删组件（结构命令，**帧首应用**——同帧查不到） |
| `gameObject.Destroy()` | 销毁实体（帧首应用） |
| `GameObject.From(handle)` | 事件回调里从句柄构门面 |

> **结构命令两拍**：Add/Remove/Destroy 当帧入队、下一帧帧头应用——同帧
> `GetComponent` 查不到刚加的组件，这是语义不是 bug（[光照页](08-lighting.md)
> 的 `SetGlobalAmbient` 两拍时序同族）。

## 脚本作者：字段表（Inspector 可编辑）

给字段加 `[ShowInInspector]`，它就会出现在 Inspector 的脚本槽下——**opt-in**，
没标注的字段不进面板也不进存档（私有实现细节零暴露）。类型族是封闭集：

| 字段类型 | Inspector 控件 | 备注 |
|---|---|---|
| `bool` | 复选框 | |
| `int` / `uint` | 整数框 | 负值/上界按声明类型校验 |
| `float` / `double` | 拖拽数值 | `[Range(min,max)]` 夹取范围 |
| `string` | 文本输入 | **不进热重载保值**（见下节） |
| `enum` | 下拉（按名） | 存档写名字符串，改枚举序不破档 |
| `Vec2` / `Color` | 双轴 / 色块 | Color = u32 ABGR 打包 |
| `AssetRef` | 资产槽（按类目过滤） | 配合 `[Asset(AssetKind.Prefab)]` |

```csharp
public sealed class Tower : LemonBehaviour
{
    [ShowInInspector, Range(0f, 500f), Tooltip("射程（像素）")]
    public float Range = 240f;

    [ShowInInspector] public AttackMode Mode = AttackMode.Nearest;

    [ShowInInspector, Asset(AssetKind.Prefab)]
    public AssetRef Bullet = AssetRef.None;   // 选择器绑定，零手填 GUID
}
```

**值存在哪**（三层，别混）：`.scene` 的 `scripts[].fields` 是**编辑态真源**；
Edit 模式下改的是影子值袋（存盘才落 `.scene`）；EnterPlay 时在 `Awake` **之前**
落到实例（所以 Awake/Start 读到的是配置值，与 Unity 序列化语义一致）。
Play 中调参只改活体实例，**不写回 .scene**（Stop 即弃）。

字段被拒（类型族外、非 public、名字超 63 字节）在注册期红字报出、该字段不入
manifest——游戏照跑，错误响亮。

## 脚本作者：资产引用（AssetRef）

```csharp
private static readonly AssetRef kFlySword =
    AssetRef.FromHex("7e571000000000a1", AssetKind.Prefab);  // 全量 guid + 类目

var g = Instantiate.Prefab(kFlySword, pos);      // 空/错类目 = 不实例化（返回无效句柄）
var sh = gameObject.GetComponent<Shooter>();
sh.ProjectileId = GuidLow32.Of(kFlySword);       // C++ 组件口径 = u32 低 32 位
gameObject.SetComponent(sh);
```

- **别手写 hex→低 32 位换算**：`GuidLow32.Of(AssetRef)` / `GuidLow32.OfHex(string)`
  是唯一实现（表列/常量走 `OfHex`，空/坏串 = 0 不抛）。`tools/guid-lint.sh`
  把"再抄一份"变成红灯（回归链内置）。
- **类目是运行时的路由依据**：`Instantiate.Prefab` 只认 `AssetKind.Prefab`、
  `Assets.SpriteOf` 只认 `Sprite`、`Audio.Play` 只认 `Audio`——传错类目不会崩，
  但也不会发生（静默降级 + 编辑器选择器本来就不会让你选错）。
- `AssetKind` 与编辑器 `AssetType` 的枚举序**不同**，跨层映射要显式 switch。

## 脚本作者：热重载保值

改代码 → 热重载（约 2 秒）→ **`[ShowInInspector]` 字段的值跨换装保留**，不用
重新调参。规则：

| 字段 kind | 换装后 |
|---|---|
| bool/int/uint/float/double/enum/Vec2/Color/AssetRef | **保真**（按值搬运） |
| string | **丢弃**，回 `.scene` 快照值（托管引用不入迁移包；丢弃数可见） |
| 新增字段 | 取 `.scene`/声明值 + 一条对账 warn（`类.字段` 去重） |
| 删除字段 | 值丢弃 + 一条对账 warn |

顺序：`attach_ex` 落 `.scene` 值 → `Awake`/`OnEnable` → **自动保值覆盖** →
`OnHotReloadIn`（你的显式恢复可再覆盖自动值）。所以自动保值 = 默认行为，手工
`OnHotReloadOut/In` 只在需要搬 string/数组/自定义结构时补位：

```csharp
protected override void OnHotReloadOut(StateBag bag)
{
    bag.Set("path", _pathIndex);   // 仅值类型可入包（白名单：基元/Vec2/Color/AssetRef）
    bag.Set("mode", _mode);        // 枚举走专用重载（内部转 long，不 pin 旧域）
}
protected override void OnHotReloadIn(StateBag bag)
{
    if (bag.TryGet("path", out int v)) _pathIndex = v;   // 缺失/类型不符 = 跳过，不抛
    if (bag.TryGet("mode", out long m)) _mode = (Mode)m; // 枚举读侧 = long（精确类型）
}
```

> 枚举**不在**值白名单里（装箱 enum 会钉住旧域）——`bag.Set("k", 枚举值)` 会
> 自动路由到 `Set<TEnum>` 重载转 long 入包；读侧用 `TryGet<long>` 取回再强转
> （`TryGet<枚举>`/`TryGet<int>` 因精确类型匹配不命中）。

> 键前缀 `__f:` 是自动保值的保留命名空间（键 = `__f:<字段名>`），自定义键避开即可。
> 诊断：`Behaviours.HotReloadRestoredFields` / `HotReloadDroppedFields` /
> `HotReloadDroppedBags`（每次换装重置），Profiler 与 `lemon_hr_fields` 导出同源。

## 档位模型：两通道纪律

C++/C# 边界只有两条通道（依赖向下的硬纪律）：

1. **批量 API**——逐实体操作（GameObject 门面）与批量系统。
2. **事件队列**——引擎 → C# 的批量派发（`Events.Subscribe` / 实例级
   `Subscribe`，后者 OnDestroy 自动退订）。

热路径（万级实体遍历）用**档② 批量系统**：实现 `IForEachSystem`（Query +
ForEach(Chunk)），C++ 一次遍历、按块回调、原地写回零拷贝：

```csharp
public sealed class DriftSystem : IForEachSystem
{
    public string Name => "Drift";
    public Query Query => Query.With<Transform2D, Velocity>();
    public unsafe void ForEach(ref readonly Chunk chunk)
    {
        var t = chunk.Span<Transform2D>();
        var v = chunk.Span<Velocity>();
        for (int i = 0; i < chunk.Length; i++)
            t[i].pos += v[i].v * Time.DeltaTime;
    }
}
```

注册在 `GameMain.Configure`（脚本程序集入口）里完成；系统随机数用
`Scripting.Rng(index, worldSeed)`（引擎子流，保证回放确定性——**别用系统随机**）。
异常隔离：连续 60 帧异常的系统自动禁用。

## SDK 门面总览（Lemon.*）

| 域 | 门面 | 一句话 |
|---|---|---|
| 场景 | `SceneManager` / `SceneOps` | 换场（同步/异步）、实体操作（[场景](06-scenes.md)） |
| 输入 | `Input` | Axis + 六按钮（Up/Down/Left/Right/Attack/Confirm/Pause） |
| 时间 | `Time` | 帧时间/缩放（`Time.Scale = 0` 冻结模拟） |
| 补间 | `Tween` | 字段补间（存活补间拥有字段，在途禁写同字段） |
| 表现 | `Fx` / `Lighting` | 飘字血条（[FX](09-fx.md)）/ 光照（[光照](08-lighting.md)） |
| 界面 | `Ui` / `UI` | 快速 HUD / RmlUi 门面（[界面](10-ui.md)） |
| 音频 | `Audio` | 播放/分组音量（[音频](11-audio.md)） |
| 资产 | `Assets` / `Anim` / `AssetRef` / `GuidLow32` | GUID 解析、prefab 实例化、动画控制（[脚本作者：资产引用](#脚本作者资产引用AssetRef)） |
| 数据 | `Save` / `Table` / `Balance` / `StateBag` | 存档 KV / 配置表 / 数值平衡 |
| 宿主 | `Scripting` / `Events` / `GameObject` | 批量系统注册 / 事件 / 实体门面 |

## 确定性

脚本写组件字段即入状态哈希流 ⇒ **可回放**（同输入必同结果）。想让某状态不进
回放（纯表现），用引擎提供的呈现通道（Fx/UI/Audio 天然不入哈希），不要绕。

> 设计依据：[04 C# 分册](../EngineDesign/04-CSharp-Scripting.md)（三档 API/
> 事件队列桥/GC 纪律/热重载）；SDK 本体 = `Engine/Scripting/dotnet/Lemon.SDK/`。
