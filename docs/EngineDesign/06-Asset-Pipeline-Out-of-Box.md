# Lemon 引擎设计 — 06 资产管线与开箱即用

> "开箱即用"是本引擎与纯内核引擎（Luma）的最大差异点，对标 yami-rpg-editor 的端到端体验：新建项目即见可玩 demo、默认素材全家桶、一键出包上 Steam。
> 但修正 yami 的两个结构性缺陷：①"模板即引擎"导致升级覆盖用户修改 → 改为**引擎独立安装 + 项目引用**；②编辑器/运行时双实现漂移 → 单一数据事实源（01 §1）。

---

## 1. 引擎与项目的布局（开箱体验的地基）

```
Lemon/                                  # 引擎安装目录（升级只动这里）
├── LemonEditor.exe                     # 编辑器（含运行时内核）
├── runtime/                              # 随游戏发布的引擎运行时（GameEntry + 库）
├── dotnet/                               # 随引擎分发的 .NET 运行时（脚本域）
├── Templates/                            # 项目模板（§7）
└── docs/

MyGame/                                   # 用户项目（升级永不触碰）
├── project.lemon                         # 项目清单：引擎版本锚点、场景列表、配置
├── Assets/                               # 资产（源文件 + .meta，06 §2）
│   └── Scripts/                          # C# 脚本工程（标准 csproj；2026-10-14 布局归一）
├── Scenes/                               # 场景文件（.scene）
├── Prefabs/                              # Prefab 资产（.prefab）
├── Data/                                 # Team 表/导演波次/本地化/曲线等数据资产（.asset）
├── .lemon/                             # 编辑器状态（布局/缓存/缩略图，gitignore）
└── Builds/                               # 打包输出（gitignore）
```

- `project.lemon` 记录 `engineVersion`（语义化 + 最低兼容），编辑器启动校验并提示升级/迁移。
  **2026-11-28 修订（[ADR-028](../ADR/ADR-028-Viewport-And-Design-Resolution.md)，M13；批①–③ 已落地 2026-12-01）**：新增顶层可选对象 `viewport { "width": int, "height": int, "stretch": "keep"|"expand"|"fill" }`——`width`/`height` 64–16384，`stretch` 缺省 `keep`；整块缺省 = 旧行为（1280×720、自由比例、无黑边）；任一项非法 = 整块忽略 + 单次 WARN 回落旧行为；不升 `schemaVersion`（纯可选增量）。向导 blank 与模板写入默认 `1280×720 keep`，模板重写携带该字段。
- **2026-10-14 布局归一（用户拍板，Unity 式）**：脚本工程从顶层 `Game/` 并入
  `Assets/Scripts/`（csproj 随迁，SDK 递归 glob 不变）。`.cs` 进资产树 = 浏览器
  一等条目（新建/重命名/删除/移动/类型过滤）；`.csproj` 不入库不给 guid。挂载
  身份仍按类名（场景引用零迁移）；guid 化与拖拽挂载随 M8.5 ③（引用字段协议已定形：
  [ADR-020](../ADR/ADR-020-Script-Field-Metadata-Protocol.md)——`Lemon.AssetRef` +
  kind 过滤选择器 + SDK GUID 重载）。旧项目开项目时
  `MigrateLegacyGameDir` 自动迁移（清 obj/bin 后整树 rename；`Game/` 无 csproj 或
  `Assets/Scripts/` 已存在 = 告警交人），`ScriptProjectDir()` 新布局优先、顶层
  `Game/` 兜底。
- **新建项目向导**（yami 流程照抄）：选模板 → 选路径 → 复制模板 → 生成项目 GUID（存档隔离键）→ 直接打开编辑器并进入 Play —— 全程零配置。
- 引擎升级 = 替换安装目录；项目数据格式带 `schemaVersion`，自动迁移链升级（03 §13）。

## 2. 资产管线：GUID + manifest（照抄 yami 数据 schema）

### 2.1 GUID 与 .meta

- 每个资产文件旁伴随同名 `.meta`（JSON）：

```json
{ "guid": "b0348bc4e21a598a", "type": "sprite",
  "importer": { "slice": "grid", "cell": [32,32], "pivot": [0.5,0.5], "ppu": 32 },
  "hash": "sha256:9f2c...", "importedAt": 874312400 }
```

- **重命名/移动文件不破坏引用**：场景/Prefab 只存 GUID；`.meta` 随文件移动。
  **M6a 批⓪ 落地（sprite 引用 GUID 化，最后一处数字资产引用收口）**：
  `SpriteRenderer` 尾加 `uint64_t spriteGuid`（12→24B，C# 镜像同步），`.scene`/
  `.prefab` 双写 `{spriteGuid（真源）, spriteId（进程内派生号）}`。装载/恢复/
  Undo/编辑态 Prefab 落地时 `EditorContext::ResolveSpriteRefs` 按 guid 归一：
  命中 → 覆写 spriteId（改名/移位/manifest 重建 id 漂移后引用不断链）；查无 →
  保留旧号渲染 + 悬空告警；**存量回填**——guid=0 且 spriteId 恰为登记资产本体号 →
  补写 guid 标 dirty（旧档开一次存一次即升级 GUID 口径；切片 cell 号/程序化页号
  无 guid 语义不回填）。切片表解析口径：id 在 cell 区间内 = 保号（cell 是层内
  偏移）；区间外漂移回 cell 0（本体号与 cell 号相邻无法甄别，逐 cell guid 化
  留 M6c (guid, cell) 二元组）。作者面三口（combo/拖入/清空）双写；回归防线 =
  `--smoke-guid`（插入+改名+删 manifest 三难并发 → 重开逐实体归一断言）。
  > **2026-11-26 修订（[ADR-024 D11](../ADR/ADR-024-AssetBrowser-And-FilePicker-Redesign.md)，M11）**：资源面板的目录来源由"含资产的目录"改为**实盘枚举**（`Rescan` 遍历时顺带记录，套 `ScanPolicy` 排除表）——**空目录可见**，文件夹可新建 / 重命名 / 删除（`NewFolder` / `RenameFolder` / `RemoveFolder`；文件夹重命名 = 目录内条目批量改路径 + 一次索引重建 + 一次 manifest 落盘）；文件监视器补目录快照（空目录的增删改名也触发重扫）。GUID + `.meta` 随行机制不变：面板里"拖到文件夹 = 移动"走的就是上文的 `Rename` 通路。按路径引用的资产（UI 文档 / UI 样式 / 脚本）在面板里禁移。
- `.lemon/manifest.json`（项目级索引，**导入器生成物**，随状态目录 gitignore——Godot `.godot/uid_cache.bin` 同位思路；2026-09-19 定落位）：`guid → {path, type, dependencies[], hash}`；编辑器启动按 manifest 做一致性体检（孤儿 meta / 缺失依赖红字报告）。

### 2.2 导入器（编辑器侧，后台线程池）

| 类型 | 源格式 | 导入产物 | 备注 |
|---|---|---|---|
| sprite | png/jpg | 纹理 + 切片（自动/网格/手动，Prowl `TextureImporter` 思路） | 切片 GUID 稳定匹配（重导入不漂移） |
| atlas | 目录/手选集 | 图集页 + sprite 重定向表（MaxRects，Prowl2D M0 实现移植思想） | §5 |
| audio | wav/ogg | PCM16 预解码缓存（`.meta` importer 记循环点/预载；烘焙入 **.baked** 容器 v1，[ADR-015](../ADR/ADR-015-Audio-System-And-Baked-Format.md)；运行时零解码器） | miniaudio（**M6c**，2026-09-30 设计定形；原表 2026-09-24 行改号 M6b 已过时，双行收敛） |
| font | ttf/otf | 位图字体页(v1)/SDF 图集(v2) | 02 §7。**v1 ✅ M7c 批① 落地（2026-10-07）**：`Assets/FontBake` LBF1 `.baked`（位图页+度量表+paramsHash 增量重烘）；.meta importer 段 `charset/size/outline`（词表配置，热改=Rescan modified 重烘）；编辑器后台烤制（音频 worker 同款）+ packager 包形态现烤；消费 = `BitmapFont` 外部页（Fx 飘字，project.lemon `fxFont` 选定；字形产包 UV 覆盖通道零 sprite 登记） |
| clip2d | json | 帧动画资产（**.clip**，2026-10-13 复名，ADR-013 D2 修订） | AnimationEditor 产出 |
| animset | json | 动画集/每角色绑定（**.ani**，2026-10-13 复名；段名→clip 引用清单） | AnimationEditor 产出 |
| controller | json | 动画状态机（**.controller**：状态词表/参数/过渡；ADR-013；过渡 `from` 可为 `"*"` = any-state 全局中断边（**M8 批⑪** 开禁，求值 any 先评，状态名 `*` 保留字、自环 from==to 解析拒）；可选顶层 `"editor": {"nodes": {"<状态名>": [x,y]}}` 画布布局坐标——**M8 批⑩a** 起，编辑器专用，运行时/旧档解析忽略；保留键 `"*"` = Any 节点位置（**批⑪ 五轮**，与状态名保留字同键无碰撞；惰性落位 = 未拖过不写键） | AnimController 画布工作台产出（**M8 批⑩** 起：节点/连线图 + 选中驱动检查器 + 面板本地撤销，批⑪ 起 Any 节点出全局中断边；批⑨ 三表版被替换；此前手写 JSON） |
| rml/rcss | rml/rcss | UI 文档/样式表原档（**.rml**/**.rcss**，ADR-014 一屏一文档） | M6b 批③b（原 M6a）：DB/GUID/.meta/浏览器识别 + 双击装载 + 热重载（rcss = ReloadStyleSheet 保 DOM）；`<img>` 经贴图桥吃项目精灵（`AtlasTexture` 页借用，`rect` 属性切子图） |
| particles | json | 发射器资产 | ParticleEditor 产出 |
| tileset | png + json | 图集 + 碰撞标志 + 自动瓦片变体表 | 05 §7 |
| curve/data | json | 曲线、Team 表、波次表 | 数据资产 |

> **M9 批⓪ 落地注（2026-11-08，[ADR-021 S1](../ADR/ADR-021-Tilemap-Data-Rendering-Navigation.md) 追认）**：tileset 行定形 = **`.tileset` JSON 资产**（`{schemaVersion, name, cell, tiles:[{sprite:<guid hex>, solid, group}], autotile:{group, maskToTile[256]}}`）——sprite 引用 GUID 真源（§2.1 口径），solid = 碰撞标志（场景碰撞层派生自此，不另存网格），maskToTile = 8 位邻居掩码 → 47 变体查表（表外置数据）；`AssetType` 尾加 Tileset；扩展名 `.tileset` = 命名破例（Unity 无对应，类型化识别 + 双击路由，.tab 先例，AGENTS 命名清单已登记）。素材缺口：CC0 优先 + 程序化 47 变体兜底（测试夹具 hermetic，ADR-021 D10）。

> **M9 批③ 自动瓦片注（2026-11-09）**：47 类规则冻结 = 8 位掩码 **bit0 N / bit1 NE / bit2 E / bit3 SE / bit4 S / bit5 SW / bit6 W / bit7 NW**，角落位仅当相邻两边均在时有效（NE⇒N&E、SE⇒E&S、SW⇒S&W、NW⇒W&N）→ 256 掩码压缩为 47 等价类（`Engine/ECS/AutotileRule.h` 单源；`BuildAutotileTable`/`ValidateAutotileTable`）。`maskToTile` 解析期增两条语义校验：表值须指向 autotile 组瓦 + 等价类内取值一致（坏表整档拒载）。落笔 = `AutotilePaintTile/PaintGroup`（3×3 邻域重算 + walkable 同步 + chunk 脏代数去重 bump；编辑 UI 归④）。样例素材 = `Samples/Assets/autotile-ground/`（程序化 47 张 32×32 + `.tileset`，生成器 `tools/gen-autotile-assets.mjs`，first-party 无第三方授权义务）。
>
> **M9 批④ TilePalette 注（2026-11-09，[ADR-021 S1 修订注记](../ADR/ADR-021-Tilemap-Data-Rendering-Navigation.md)）**：`.tileset` 增**可选** `"empty": <tiles 下标>`（擦除工具落点；缺省 = 无空瓦，值域越界拒载）；`SerializeTilesetJson` = 碰撞 solid/空瓦编辑回写的规范化序列化器（solid/group 恒写，autotile/empty 按在场输出）。样例 `autotile-ground` 增 48 号透明空瓦（solid=true、group=0）+ `"empty":47`；生成器产物 97→**99**（48 PNG/meta + tileset + meta + README）。面板/五工具/笔画 Undo 的编辑面口径见 05 §7 批④ 注。
>
> **M9 S2 瓦片类型管理注（2026-11-25，[批文件](../Plans/M9/2026-11-25-s2-tileset-add-tile-ui.md)）**：`tiles[]` 编辑全 UI 化——`assets::AppendTile`（guid 非零 + `kTilesetMaxTiles` 4096 上限校验的尾部追加单源；**append-only 契约**：场景瓦存 tiles 下标，不提供中段插删）+ 面板 `AddTile/SetTileGroup/SetTileSprite` 三操作，写回复用 `WriteTileset`（SerializeTilesetJson + 原子写 + Rescan + ResolveTilemap）。`.tileset` JSON 手改需求收窄到自动瓦表（maskToTile，生成器路线）。
>
> **2026-11-27 修订（[ADR-027 D4](../ADR/ADR-027-Tilemap-Layers.md)，[批③](../Plans/M12/2026-11-28-b3-multilayer-data.md) 2026-11-28 数据面已落地；编辑器入口改切归批⑤）**：`.tileset` 的 `empty` 键降为**遗留键**（照读、无行为）；「未画」改由场景数据里的哨兵 `kNoTile = UINT32_MAX` 表达，擦除恒可用，「设为空瓦 / 清除空瓦」入口移除（UI 归批⑤；批③ 先把哨兵打通解析/渲染/碰撞/自动瓦/SDK 全链）。
>
> **M14 批① 整图瓦片集注（2026-12-01，[ADR-029 D7](../ADR/ADR-029-Dual-Grid-Terrain-Layers-And-Sheet-Tilesets.md)，[批文件](../Plans/M14/2026-12-01-b1-sheet-tilesets.md)；勾销债 G2「瓦片必须一瓦一张 PNG」）**：`.tileset` 增两个**可选**增量键（schemaVersion 恒 1，`tiles[]` 形状与 append-only 不变）——`sheet:{sprite:<16hex>}`（整图瓦片集声明：瓦 i ≡ 图集第 i 格，行优先；出现时 `tiles[].sprite` 必须全等于 `sheet.sprite`，否则拒载）与 `terrains:[{id,name,level,blocking,tiles[16]}]`（地形定义：`id ≥ 1` 且集内唯一、**0 保留 = 未设置**（批② 地形层缺省值）；`tiles` 下标 = 四角编码 bit0 左上 / bit1 右上 / bit2 左下 / bit3 右下；`level` = 地形栈等级、`blocking` 缺省 false）。网格参数（cell / frames）**单一真源 = 图集 `.meta` 的 `importer.slice`**（D-①-2），`.tileset` 不重复存。解析期 `ResolveTilemap` 图集分支：瓦 i → `sliceBase + i` 切片连号（复用 M5 批③ 网格切片机制，不另造子矩形），`i ≥ sliceCount` / 图集缺失 = 该瓦悬空（走既有降级，层仍 resolved）；`.tileset.cell` 与图集切片不等只 WARN（手改档）。标准 16 瓦布局 = TileMapDual 'Standard'（`StandardLayoutRC / StandardLayoutCell` 纯函数：空瓦 (行3,列0)、满瓦 (行1,列2)，格号 = base + 行×cols + 列）；识别口径 = 位置映射 + 两项体检（`CheckStandardLayout`：空瓦格全透明、满瓦格全不透明，D-①-4；体检不过 = 仍建瓦片集但不建地形定义）。packager / 渲染 / SDK vtable 零改（`tiles[].sprite` 仍写图集 GUID，引用体检照旧）。样例 = `Samples/Assets/sheet-grass/`（程序化 4×4 圆角 16px：覆盖率 alpha + 1px 描边，生成器 `tools/gen-sheet-tileset.mjs`，`--check` 逐字节 = 回归步 `sheet-sample regen`）。**旧档兼容不承诺**（D-①-9）：增量键可缺、旧档照常可读，但不做逐位不变验证；手写未知键经编辑器回写仍会丢弃（已知限制）。

> **M14 批② 场景档注（2026-12-02，[ADR-029 D3/D11](../ADR/ADR-029-Dual-Grid-Terrain-Layers-And-Sheet-Tilesets.md)，[批文件](../Plans/M14/2026-12-01-b2-terrain-blocking-layers.md)）**：`.scene` tilemap 段（schemaVersion 维持 3）两处增量键——`layers[i]` 的 `"kind":"terrain"` + `"terrains"`（u32 RLE 复用 `TilemapCodec`，0 = 未设置；地形层不写 `tiles`，普通层不得带 `terrains`，违者拒载红字）与 tilemap 级 `"blocked"`（仅手绘阻挡位，值 0/1，`maxVal=1`；缺省不写，解码全零 = 空）。`.tileset` 校验族 +1：地形 `level` 集内唯一（14 → 15）。**批① 留下的「`layers[]` 未知键处理」核实结论**：读时静默忽略、写回静默丢弃（`ParseTilemapSeg` 只 `contains()` 已知键，`Save` 从零重建 JSON）——手写扩展会被编辑器写回抹掉，属已知限制。地形层 / 阻挡位均经既有 RLE 与 packager 原文直拷，容器零改。

- **热重载**：`FileWatcher`（线程轮询，Luma 同款）触发增量导入 → 按依赖图通知（纹理变更 → 重建图集页 → 受影响场景视口刷新标记）。运行中 Play 的资产热替换（贴图/参数即时生效，音效不中断）。

> **M5 批③落地注记（2026-09-23）**：clip2d（`.clip`）与**单页网格切片**先行——
> - `.clip` JSON（帧动画资产）：`{schemaVersion, name, fps, loop, frames:[{sheet:<guidHex>,
>   cell:<行优先序>}]}`；帧引用 = 精灵表 GUID + 切片号（不存 spriteId，manifest 重排
>   不断链）；编辑器 EnterPlay 解析入 `World::Clips()`（进 Play 快照）；消费 =
>   Animator2D 帧映射（03 §8.1）。AssetType 入库（AssetBrowser 可拖入 Inspector clip 槽）。
> - `.meta` 的 `importer` 段（§2.1 格式）生效：`{"slice":"grid","cell":[w,h],
>   "frames":[c,r]}`——**frames 由作者声明**（yami .anim hframes 同款；DB 零解码
>   即记账连号切片块，manifest 持久）；AssetGpuCache 校验像素整除后一页登记
>   全幅 sprite + 连号切片（`AddSpriteAt`）。热重导网格/尺寸变化 = `SetSpriteAt`
>   覆盖重切（号不变）。多表 MaxRects 打包/手动切片 UI 归 M6c；AnimationEditor 归
>   M6a 批②（2026-09-24 重排）。
> - 第一批素材包入库 `Samples/Assets/yami-dungeon/`（见 §7 注记）。

> **M4.4 落地范围注记（与 05/M4.md §1.2 对齐）**：sprite 族先行——每 PNG
> 独立纹理页（bindless 槽 2..，上限 kMaxTextureSlots=64）+ 一页一全幅 sprite；
> 切片/手动划分与 MaxRects 图集打包随消费者落 M5+/M6。删除资产 = **墓碑**（号与
> GPU 纹理保留到重启：登记号仍在 AtlasRegistry，销毁纹理会使引用中的 spriteId 采样
> 悬空描述符）；体检红字覆盖孤儿 meta / GUID 冲突 / 缺失引用。
> manifest 记账 spriteId 只增不减 → 已存场景引用不因增删资产漂移。
> **2026-10-01 修订（墓碑退役 + 孤儿清扫，用户拍板）**：删除文件 = **条目同轮出表**
>（墓碑机制退役——实现本就会话级、注释"重启不回收"言过其实；误删恢复由 .meta
> 随文件走 + 版本管理承担，Unity/Cocos/Godot 三家均无持久墓碑、市场收敛于清扫）。
> 孤儿 .meta：**零引用自动清扫**（扫描期 + Assets 菜单手动入口同判定）；**仍被引用
> 保留 + 红字**（"只恢复源文件"场景的复链钩子——引用面判据 = 项目数据文本中 guid
> 的 hex/十进制形态，引擎本体可保守，Godot 社区插件只能盲清）；源+meta 双删仍被引用
> = 红字一次。详见 [DevLog](../DevLog/2026-10-01-orphan-meta-sweep-and-tombstone-retirement.md)。
> **M5 批④后修②（2026-09-23，demo/svr-test 实测）**：**换项目 = 图集注册表复位到
> 内置页**（`OpenProjectPipeline`：`Registry().Reset()` + `ProceduralAtlas::Build`
> + `AssetGpuCache::ClearPages` + ImGui 纹理重绑，设备重建回调同配方）——此前基号
> 取"注册表现存计数 +1"，而注册表跨项目累计：**同一会话里作第二个项目打开 →
> 全体 spriteId 后移上个项目的精灵数**（实测 +31）→ 模板场景烘焙引用全悬空、
> 玩家/怪物全不渲染（自动重开上次项目 + 新建向导 = 稳定触发路径；`--smoke-template`
> 一直是独立进程首开故从未命中）。复位后基号恒 = 内置页计数 +1（本机构建 104），
> 无 manifest 的 fresh 项目在任意会话位置逐位可复现；**既有项目漂移自愈 = 删
> `.lemon/manifest.json` 重开**（场景引用按确定性扫描重记账）。回归防线：
> smoke-template 末尾同进程再开第二个模板拷贝，spriteId 记账逐项全等断言。
> **M6a 批⓪ 残余风险勾销（2026-09-24）**：上段自愈的隐含前提"资产集未变"已解除
> ——spriteGuid 真源化后（§2.1），删 manifest 且**同时**导入新资产/改名移位（id
> 全体重排）的场景引用仍逐实体归一（`--smoke-guid` 三难并发断言）。残余面收窄到
> "切片表跨漂移回 cell 0"（§2.1 口径，M6c (guid, cell) 收口）。
> **M4.5 补记（2026-09-20）**：资产扫描根由 `Assets/` 扩为**项目根**（本册 §1 布局
> 对齐）——根级 `Prefabs/` 入索引（prefab 导出/实例化读写改走项目根落位，M4.4 的
> `Assets/Prefabs/` 落位偏差消除），`Game/Scenes/Data/Builds/obj/bin` 与点目录排除
> （脚本工程/场景/数据/出包不是资产源；obj/bin 为 dotnet 构建噪声）；entry.relPath
> 统一为项目根相对（`Assets/x.png`、`Prefabs/y.prefab`），M4.4 旧 manifest 键
> （相对 Assets/）在 OpenProject 时同号迁移。新建项目向导（blank 模板）按 §1 布局
> 落位全套目录 + project.lemon（engineVersion 锚点）+ 零配置 Game/ 脚本工程 +
> 种子资产（spawn.png 固定 guid 与模板 SpawnerBehaviour 直连——"新建项目到刷怪
> 场景零代码"的闭环）。
> **M8.5 批⑭ 补记（2026-11-03）**：`FileWatcher` 监控根同步由 `Assets/` 扩为**项目根**
> ——监控范围 = 索引范围（排除表单源 `Editor/Assets/ScanPolicy.h`，Rescan 与轮询同走）；
> 根级 `Prefabs/` 的外部增删改从此置脏自动重扫（此前 git checkout/外部工具改
> Prefabs/ 只能手动兜底），构建设置（obj/bin）与出包（Builds/）写盘不误触发。

## 3. 场景与数据格式（JSON + 行程编码，可 diff 的紧凑格式）

- 场景 `.scene` = JSON（schema 版本化；**M6a 批⓪ 起实现为 v2**——实体附加复数
  `scripts[]`（旧单数 `script` 读侧兼容/迁移链升级，03 §13）；SpriteRenderer 携
  `spriteGuid` 真源双写，§2.1）：

```json
{ "schemaVersion": 2, "name": "Arena01", "viewport": [1920, 1080], "tileSize": 32,
  "entities": [
    { "guid": "...prefabRef...", "pos": [128, 64], "overrides": { "Chase.speed": 88 } },
    { "components": { "Transform2D": {...}, "SpriteRenderer": { "spriteId": 104, "spriteGuid": 9103745171752747009, ... }, "Spawner": {...} },
      "scripts": [ { "guid": 0, "class": "PlayerMovement" }, { "guid": 0, "class": "PlayerCombat" } ] } ],
  "tilemap": { "terrain": "~MC#Ae...", "collision": "~Qj0..." } }
```

- 大数组（地形/碰撞层）用**行程编码（RLE）字符串**嵌入——移植 yami `codec.ts` 的算法思想到 C++（编码器 ~100 行），文件既保持"文本可 diff"又避免数 MB 的数字数组。
- 格式三处消费（编辑器、运行时、C# SDK）共用同一 C++ codec；C# 侧不需要读写场景文件（经 API）。

> **2026-11-08 修订（[ADR-021 S2/D5](../ADR/ADR-021-Tilemap-Data-Rendering-Navigation.md)，M9 追认）**：tilemap 段定形 = `"tilemap":{w,h,cell,tileset:<guid hex>,tiles:<RLE>}`（**增量键，schemaVersion 维持 2**，无键 = 无 tilemap 旧档零漂移）；上草案的 **`collision` 键不落地**——碰撞派生自 `.tileset` 的 solid 标志（单层 terrain，D5）。**RLE 字母表改判**：yami base64 风格草案（`~MC#Ae`）不取，定形为十进制文本 `次数x值;次数x值;…`（单例省 `1x`，diff 友好）；解码校验展开长度 == w×h、值域越界拒载红字；引擎 C++ 单源三处共用纪律不变。
>
> **2026-11-27 修订（[ADR-027 D8 / S2](../ADR/ADR-027-Tilemap-Layers.md)，[批③](../Plans/M12/2026-11-28-b3-multilayer-data.md) 2026-11-28 已落地）**：场景 schemaVersion 2 → **3**，tilemap 段改为 `layers[]`（每层 `id / name / tileset / order / collision / enabled / tiles`）；v2 单层段迁移为 `layers[0]`（Ground，order −32768），画面与碰撞不变。`Migrate` 版本戳已改逐级（`fromVersion + 1`）。

## 4. Prefab

- 扩展名 `.prefab`（与 Unity 一致，2026-09-19 定）；JSON 结构同场景实体段；支持嵌套（Prefab 引 Prefab）与实例覆盖（`overrides` 深合并，字段级）。
- 运行时 `Instantiate` 读资产缓存（无 JSON 解析热路径——编辑器导入时烘焙为二进制紧凑格式，`.baked`，发布只带烘焙产物）。
- **双格式策略**：开发态 JSON（diff 友好），发布态烘焙二进制（加载快 + 轻度混淆）；`Tools/packager` 负责转换与校验。
  > **M7a 现状注记（2026-10-06 批⑧ 落账）**：发布态已落两半——二进制半边 = 音频
  > `LBA1` + 图集 `LAT1`（packager 现烤入包，运行时零解码，ADR-016 家族口径）；
  > 结构化半边（场景/Prefab/clip/controller/tab/rml/rcss）= **JSON 直拷**（D3 拍板：
  > 解析器已在引擎，"目录拷贝"判据本义；"运行时 Instantiate 无 JSON 热路径"由
  > PrefabCache 装配期一次解析满足）。全类型二进制转换 + 资源校验归 M7b。
  > **M7b 注记（2026-11-16，[ADR-022](../ADR/ADR-022-M7b-Packaging-Local-First-Steam-Deferred.md)）**：资源校验进打包强化段（批②——FNV1a64 清单挂 `manifest.pkg.json` + 启动全量 + 预算门，口径 = 意外损坏）；全类型二进制转换/轻度加密随 zstd 容器 B 案**挂起判据化**（直发渠道装后盘占用实测超标再启——分发层压缩先行收口，批③ 实测表已落 §6.1：整包 zip 25.7%、LAT1 8.1%）。

## 5. 图集打包

- 规则：`Assets/**` 中被标记进图集的 sprite → 每"图集组"一页 4096（像素风默认 Point 采样、禁旋转可选）；MaxRects（Prowl2D M0 同算法思想）。
- 编辑器时打包 + 增量维护（增删 sprite 只重排受影响页）；打包命令行版进 `Tools/`（CI 可跑）。
- 运行时零解析：spriteId → (页, uvRect) 静态表（02 §3.2）。
- **M5 批③最小集注记**：MaxRects 打包前，已落"单页网格切片"（一 PNG 一页 +
  连号切片块，见 §2.2 注记）——切片消费面 = clip 帧引用；sprite 槽直接引用切片的
> UI 与跨表打包归本节 M6c 工作（2026-09-24 重排）。
- **M7a 批⑥ 落地注记（2026-10-04）**：图集 `.baked` v1 已定形——容器 `LAT1`
  （字节表与装箱语义见 [ADR-016](../ADR/ADR-016-Standalone-Runtime-And-Minimal-Packager.md)
  M5 定稿）：packager 侧 writer（`Engine/Assets/AtlasBake`，shelf 确定性装箱 +
  页裁剪 + RAW RGBA 载荷）现烤入包 `data/.lemon/baked/atlas/atlas.baked`，sprite
  源+.meta 不入包；运行时 reader（`Engine/Assets/AtlasStore`）页位图直传 + 按
  manifest 号账登记，**零 PNG 解码**。编辑器维持一文件一页（D4 默认 packager
  专用——回归面/金回放零影响）；MaxRects 全量升级与多图集组归后续（批⑥ 登记
  项）。模板实测：7 精灵 → 1 页 124KiB、纹理槽 9→3、磁盘 48KB PNG → 124KiB RAW
  （膨胀 2.6×，压缩归 M7b）。

## 6. 发布管线与 Steam

### 6.1 打包流程（`Tools/packager`，一键出包）

> **M7a 对表注记（2026-10-06 批⑧ 落账）**：目录拷贝式 v1 已落地（[ADR-016](../ADR/ADR-016-Standalone-Runtime-And-Minimal-Packager.md)）——上流程图中**已实现** = 组装段（`lemon-game` + dylib/PE 闭包重锚 + `dotnet publish --self-contained` runtime/ + data/ 直拷 + 音频/图集现烤 + `manifest.pkg.json` + 字体随包；mac/win 双分支，干净机解包即跑已验：mac 批⑤ + Win lavapipe W4，Win 真机 GPU 待物理机 W5）；**归 M7b** = 压缩/加密/增量、全类型二进制转换与资源校验（§4 注记）、安装器与 Steam depot、`.app` bundle 签名公证、zip 分发。项目校验最小面已含（guid 冲突/entryScene/悬空引用红字）。**M7b 注记（2026-11-16，[ADR-022](../ADR/ADR-022-M7b-Packaging-Local-First-Steam-Deferred.md)）**：本段落位 = 资源校验（批②）+ zip/NSIS 安装包 + `.app` 结构（批③④，ad-hoc 签名——公证挂 P2 Apple 账号窗口）；压缩 = 分发层收口（zstd 容器 B 案挂起判据化）；Steam depot/云档/成就挂起后置（批⑦⑧——账号到位 ∧ 真实可玩游戏后重排，本地单机优先）。

```
项目校验（孤儿资产/缺失依赖/GUID 冲突）
→ 资产烘焙（JSON→.baked；图集终打包；可选 ASTC/压缩纹理）
→ 脚本发布（用户 DLL + 依赖；可选 NativeAOT，04 §8）
→ 组装：runtime/（GameEntry+引擎库+dotnet）+ data.pak + 图标/元数据
→ 输出：Win x64 zip + 安装器（M7 定 NSIS 或 MSIX）+ Steam depot 布局
```

- 平台矩阵 v1：`windows-x64`；`macos-universal`（MoltenVK 路径，开发可用级）为第二批。
  > **2026-10-01 注记（用户拍板）**：目标平台集合不变（windows-x64 仍为发布 v1）；**M7a 内实现顺序 mac 先行**——运行时资产层/GameEntry/packager 判据先在开发机闭环，Windows 真机收口为 M7a 末批。拆解见 [Plans/M7a/M7a.md](../Plans/M7a/M7a.md) §0。
- **Steam**：steamworks 动态加载薄封装（成就/云档/富存在），构建产物对齐 depot 上传布局（steamcmd）；成就/云档配置在 `project.lemon` 声明。
- 产物清单对标 yami `Deployment`（三平台产物 + 加密资源 + 外壳），但外壳是我们自己的原生 runtime，非 Electron。

> **M7b 批③ 压缩交底（2026-11-17，[ADR-022 D4-A](../ADR/ADR-022-M7b-Packaging-Local-First-Steam-Deferred.md)）**：`packager --zip` 落地——自检通过后外呼本机工具压 `<out>.zip`（内容根 = 包目录名单顶层，解压不散一地；mac = `/usr/bin/zip`（deflate 缺省、`-X` 剥 uid/gid）/ win = bsdtar `tar -a`（Win10 1803+ 系统件）），**零新依赖**（引擎读侧/打包侧均零——zip 只是分发容器，外呼先例 = dotnet/otool/codesign；zstd 引擎侧仍仅 B 案触发时进 THIRD_PARTY+CPM）；「解压即跑」机器证 = 回归 pkg-zip 步（full 38 步，exec 位随 zip 外部属性还原、ad-hoc 签名在 Mach-O 字节内容器不扰）。**压缩率实测表**（载体 = svr-test 实包 728 件/364MiB；zip 口径 = `--zip` 同款逐文件 deflate，zstd -19 = 工具级单流对照）：
>
> | 交底面 | 原始 | zip 后（比率） | zstd -19（比率） |
> |---|---:|---:|---:|
> | LAT1 图集（RAW RGBA） | 240.7MB | 19.4MB（8.1%） | 15.5MB（6.5%） |
> | LBA1 音频（PCM16 解码域） | 23.8MB | 20.7MB（87.1%） | 20.7MB（86.9%） |
> | 结构化直拷（JSON/.meta/rml） | 12.4MB | 10.1MB（81.8%） | 9.0MB（72.5%） |
> | Fonts（OTF） | 8.3MB | 7.2MB（86.5%） | 6.4MB（77.3%） |
> | .lemon/bin（Game.dll 族） | 0.16MB | 0.07MB（46.4%） | 0.07MB（41.5%） |
> | runtime/（CoreCLR self-contained） | 80.0MB | 35.0MB（43.8%） | 28.2MB（35.2%） |
> | 二进制闭包（lemon-game+dylib） | 15.7MB | 5.6MB（35.4%） | 4.5MB（28.4%） |
> | **整包**（`--zip` 产物 93.7MiB） | 382.1MB | **98.2MB（25.7%）** | —（分桶和 84.4MB ≈ 整包 14% 增益推算） |
>
> 读数：① 批⑥「LAT1 RAW 2.6× 膨胀、压缩归 M7b」欠账**销账**——图集占包体原始 63%，zip 后仅占分发物 20%；② LBA1 PCM16 两工具均 ~87% = 无损压缩对解码域音频的硬边界（音频想小需回压缩容器存储，非 B 案单解）；③ **B 案（zstd 容器 LAT2/LBA2）判据数据面**：A 案装后盘占用 = 解压还原 364MiB（LAT1 241MiB + runtime 80MiB 为主）；zstd 容器若驻留压缩态 = 装后约 −225MiB、分发尺寸再省约一成——是否触发按用户口径裁决（D4 挂起判据化，本表即判据输入）。

## 7. 模板项目（开箱即用的核心交付）

| 模板 | 内容 | 验收 |
|---|---|---|
| **vs-survivor**（首发） | 一张竞技场、玩家 8 向移动、3 种武器（直射/环绕/穿透）、经验宝石与升级三选一、波次导演、Boss 计时、HUD（血条/经验/计时/击杀数）、死亡结算 | 新建 → Play，10 分钟完整一局可玩 |
| **tower-defense**（M6c） | 网格地图、路径点、3 种塔（单体/溅射/减速）、波次表、经济、建造/升级/出售 UI | 10 波完整通关 |
| **incremental**（M6+） | 离线收益、大数值格式化（K/M/B/科学）、自动购买、升档重置 | 30 分钟循环 + 离线结算正确 |
| **blank** | 空场景 + 最小脚本 | — |

**默认素材全家桶**（以 yami `Templates/arpg-ts-chinese/Assets/` 默认素材为底包**直接采用**——MIT 许可，随模板再分发只需在发布物中保留版权声明（`THIRD_PARTY.md` + 致谢页）；风格缺口与原创内容自备/CC0 补齐）：

- 通用英雄（4 向 8 帧）、通用怪物 3 体型 × 各 8 帧（小/中/精英）、Boss 1 只；
- 弹幕 16 款、命中/死亡/拾取特效粒子预设 8 款、飘血数字页（0-9 + 暴击色）；
- 地形 tileset（地面 2 风格 + 自动瓦片全套变体）、装饰物 16 款；
- UI 九宫格框/按钮/血条/图标 32 枚、BGM 2 首 + 音效 24 条（攻击/受击/死亡/拾取/升级/建造）。

素材清单进 `Samples/`（与压测场景共用，bench-mow 直接用默认怪物——性能验收与默认素材永远同步，不会"压测用专用素材、交付却缺货"）。
> **第一批已入库（M5 批③，2026-09-23）**：`Samples/Assets/yami-dungeon/`——hero×2 /
> monster×2 / boss 精灵表（16px/32px 格，帧数与 yami .anim hframes 核对）+ 3 份
> `.clip` 样例 + README；`THIRD_PARTY.md` 已登记（MIT）。机械验证 = `--smoke-anim`
> （程序化表必验 + yami 表在场即验）；bench-survivor 动画化暂用程序化表自播种
> （hermetic），"bench 直接用默认素材"全面接轨推 M6c 模板打包。音效归 M6b；
> UI/tileset 后续批。
>
> **M9 批③ 增补（2026-11-09）**：自动瓦片全套变体已入库
> `Samples/Assets/autotile-ground/`（程序化 47 变体 32×32 + 批④ 空瓦 + `.tileset` + README；
> first-party 生成、无第三方授权义务，THIRD_PARTY 无需登记）。地面 2 风格等
> 其余清单项仍待 CC0/⑦ 批。
>
> **UiKit 组件库入库（M10 批③，2026-11-23，[ADR-023](../ADR/ADR-023-M10-UiDx-Binding-Preview-Localization.md) D7）**：
> `Templates/Shared/UiKit/`——**零代码组件库资产族**（ADR-014"机制之外默认答案 =
> 资产"的正向示范件，L2 层：零 L1、零引擎 C++，控制器只消费 Lemon.SDK）：
>
> | 件 | 资产 | 控制器 | 绑定约定 |
> |---|---|---|---|
> | MainMenu | `uikit-main.rml` | `UiKitMenu.cs`（事件 start/continue/settings/quit → OnStart/OnContinue/OnSettings/OnQuit 虚钩） | data-event 通路（M3） |
> | PauseMenu | `uikit-pause.rml` | `UiKitPause.cs`（Esc/P 边沿 + resume/settings/tomenu） | data-event + Input.Pause |
> | PlayerHud | `uikit-hud.rml` | `UiKitHud.cs`（UiModel 推值，游戏覆写 OnFillHud） | `data-lemon-bind(-attr)`：hp/hpv/hpmax/xp/xpv/xpmax/time/kills/best/wave（批② 通路） |
> | DialogBox | `uikit-dialog.rml` | `UiKitDialog.cs`（选项档 ShowOptions / 提交制输入档 ShowInput） | dlg-title/dlg-body 绑定键 + SetItems 选项行 + Change/Submit 通路 |
> | ItemGrid | `uikit-items.rml` | `UiKitItems.cs`（SetItems 全量重灌 = D4 口径） | grid-title/grid-count 绑定键 + grid-list 行克隆（icon/label/desc 字段） |
>
> `uikit.rcss` = **主题 token 单源**（色板/字号/间距 var()，换肤 = 只改 token 区；
> 模板专属类在各模板 theme.rcss overlay 内、零 token 零裸值）。分发三径：
> ① 向导勾选（blank = 拷 kit + GameMain 注册五件 + Main.scene 种子实体挂
> Menu/Pause/Hud 三控制器——**零手写得菜单/暂停/HUD**，机器证 = `--smoke-uikit`
> 回归步）；② vs-survivor 模板换用（hud/pause 文档逐字节 = kit 件改名落地，
> PlayerHud = UiKitHud 子类）；③ tower-defense 模板换用（token 单源 + TD overlay）。
> 实现期坑（防回归）：RmlUi 样式表解析对**多行块头注释后的首个规则**存在断链面
>（token 全失——头注释压到单行规避）；**后装载文档置顶且命中测试按盒判定不看
> 装饰**——纯展示文档（HUD）必须 `pointer-events: none`（文档级 style），否则
> 透明 body 吞全画布点击。
> **vs-survivor 模板已交付（M5 批④，2026-09-23）**：`Templates/vs-survivor/`——完整
> 项目（yami 5 表 + 3 clip 拷贝 + 程序化 gem/bullet/pierce/blade + 6 prefab 固定
> guid + Main.scene 玩家/导演 16 波含 Boss + Game/PlayerBehaviour 单脚本全家桶）。
> 向导"选模板 → 复制模板"流程落地（ProjectWizard 模板分支：目录拷贝 + project.lemon
> 重写（新项目 GUID = 存档隔离键）+ csproj HintPath 重锚；资产 GUID 不重生成）。
> 生成器 = `--gen-vs-template`（改玩法后重跑重生成）；机械验收 = `--smoke-template`
> （进回归第 13 步：向导复制 → build → Play → HUD 四要素/存档载入回显/波次/击杀/
> 升级卡片出现-选择-隐藏断言）。多脚本（scripts[] schema）M5 未落地——模板以
> 单 PlayerBehaviour 规避，余项挂 M6a（2026-09-24 重排）。

## 8. 运行时 UI（分阶段，决策 ADR-008）

| 阶段 | 方案 | 覆盖 |
|---|---|---|
| v1（M5） | **ImGui HUD**（游戏视口独立 ImGui 上下文，皮肤主题化）+ 位图数字/血条走 sprite 管线 | VS 三选一卡片、TD 建造栏、菜单、暂停、结算 |
| v1.x 评估 | **RmlUi 6.3 首选（ADR-008 D2，spike-04 三判据已验收）**：自研 RenderInterface over Lemon RHI；备选自研轻量保留模式 UI（回退条件见 ADR-008） | 需要复杂列表/富文本/本地化排版（ARPG 对话）时升级 |
| 恒定原则 | 世界空间 HUD（血条/飘字）永远走 sprite 渲染管线（合批零额外成本），不进 UI 框架 | yami printer/ui 分工教训 |

> **2026-09-28 触发注记（[ADR-014](../ADR/ADR-014-Game-UI-RmlUi-Integration.md)）**：v1.x 升级触发条件成立（用户游戏富排版需求：菜单/图鉴/品级卡片/富文本 + 文本输入），RmlUi 正式接入排期 M6b（原 M6a 批③，五子批 ③a–③e）；脚本 API 由 ADR-008 D3 窄清单重写为 L1 机制契约 M1–M8（设计冻结、三波实现随消费者）；恒定原则不变。

> **v1 落地注（M5 批①/批④）**：HUD 通道 = World 级 `RtUi`（8 槽：key/text/frac/
> **color**——批④ 着色）+ `Cards`（三选一：ShowCards/CardPick 消费式回读），
> GameView Play 时叠加画（着色文本/进度条 + 居中卡片面板 + 数字键 1/2/3）；
> "独立 ImGui 上下文 + 皮肤主题化"推 M8 打包 HUD（编辑器内嵌 ImGui 即 v1 形态）；
> 位图数字/世界空间血条飘字（sprite 管线）**✅ M6a 批① 落地**（2026-09-24）：
> World 级 `FxChannel`（RtUi 同款第三呈现通道，不入 StateHash）——飘字 = 内置
> 位图字体页（5×7 复用，层 252 文本段合批，寿命 0.8s 上浮淡出）+ 血条 = 白精灵
> 双四边形（层 251 精灵段，按实体锚定 sticky 自隐）；池化 256/128 最老者淘汰
>（03 §10）；C# `Lemon.Fx`（vtable 尾加 `fxPopup/fxBar`）。bench-survivor 饱和
> 口径（256+128 全量在场）fps=78（判据 ≥45，09 §6.10 台账）。
>
> **M7c 批① 表现升级注（2026-10-07）**：FxChannel 三向扩张（尾加零迁移）——
> ① 飘字动效参数化（scale/寿命覆盖/driftX/Pop 弹跳曲线，过期就地隐形）；② 血条
> 贴图化（bg/fg sprite + **横向 UV 裁剪**（SpritePacket UV 覆盖通道——实例块
> 48B 零改动）+ 延迟条 lagFrac 线性收敛 0.35/s + 高度参数）；③ 中文字形
>（TTF 烘焙页外部字体，project.lemon fxFont；UTF-8 寻址 + 缺字回退内置页）。
> C# 面 `FxStyle`/`FxBarSkin` + `Fx.Crit/Miss` 糖（vtable 47→49）；表现层不入
> StateHash 的机械反例单测锁死（TestFxSdk）。验收演示场 = svr-test ani.scene
> 决斗（三项同屏）。

## 9. 本地化

- 字符串表：`Data/locales/{zh-CN,en}.json`（键值 + 复数规则）；编辑器 StringTable 面板 + 脚本 `Tr.Key` API。
- 字体按 locale 切换字体资产；C# 脚本字符串编译期扫描提取（Source Generator，v1.1——2026-09-24 重排：v1 中文单语即可）。

> **游戏文本本地化落地注（M10 批④，2026-11-23，[ADR-023](../ADR/ADR-023-M10-UiDx-Binding-Preview-Localization.md) D6）**：游戏 UI 文本走 **.tab locale 表**（ADR-012 表轨同轨；本节原规划的 `Data/locales/*.json` + `Tr.Key` 为编辑器 chrome 面（`Editor/Strings/`，M7c 批③ 已交付）与远期游戏脚本面，游戏 UI 面按本注执行）：
>
> - **表约定**：`Assets/tables/locale.tab`（一项目一张；**小写 `tables/` = vs 既有 tracked 约定单源**——TD 与向导随装同此；编辑器 FindByPathFold / lemon-game 双变体读作折迭容忍，大写非约定）。列头第 0 行 = `key,text_zh,text_en`；**多语言 = 尾加列 `text_<locale>`**（locale 名 = 列后缀）。缺 `key` 列或零 `text_*` 列 = 整表拒 + 红字；重复 key 行 = warn + 首行胜；单元格空 = 视同缺 key。
> - **引擎消费（装载期一次）**：UiSubsystem 对文档文本节点做 `{{tr:key}}` token 替换（只动 `#text` 节点；`{{x}}` 无 `tr:` 前缀不碰——SetItems class 占位不相交）。语言切换 = `UI.SetLocale` op（同值 no-op；未知语言 WARN 保持）→ 全文档重灌（层序/模态保持）。
> - **C# 消费（动态值面）**：`Lemon.Localization.SetTable(guidHex)`（复用 Lemon.Table 既有导出，vtable 零新增）→ `Tr(key)`（缺 key warn 恰一次 + 回退 key）/ `SetLocale(l)`（托管换列 + UI.SetLocale op）。
> - **失败语义**：缺 key → warn 恰一次（进程内每 key；表重装载重评估）+ 回退原文（token 保留——响亮可见的开发期标记）；**零表 = 零翻译直通**（文档可跑，token 原样显示——kit 零表语义）。
> - **走表范围**：文档静态文本节点（模板全量走表）；HUD 格式串/统计行/SetItems 行块插值 = 运行时动态值面，不走表（C# 侧可自行用 `Localization.Tr` 组装）。品牌名不入表。key 命名 = `<命名空间>.<语义>`（kit./vs./td.）。
> - **分发**：kit 随 `Templates/Shared/UiKit/Tables/locale.tab` 分发（向导 blank+kit 拷入 `Assets/tables/`）；vs/TD 模板随生成器出表至 `Assets/tables/`（zh 行 = 现役文本逐字——升版零视觉漂移锚）。机器证 = `--smoke-uiloc`（回归步）+ smoke-uikit btn-start 走表联动断言。

## 10. 存档（双通道，接口形状借鉴 yami `data.ts`）

```csharp
public static class Save
{
    public static void Set(string key, in SaveBlob blob);      // 结构化 blob（内部 msgpack 段）
    public static SaveBlob Get(string key);
    public static void Flush();                                 // 帧末合并写
    // 通道自动选择：桌面 = 文件（%USERPROFILE%/AppData/.../MyGame/slot_N.sav）
    //              Steam 启用时自动云同步（Steam AutoCloud 声明式，零代码）
}
```

- 存档 = 场景快照序列化器输出（03 §13）+ 用户数据段；gzip + 版本头；`slot_N + settings + meta` 三类。
- 防损坏：写临时文件 + 原子改名；保留上一代备份 `slot_N.bak`。
- 增量品类长档：增量游戏模板走"数值快照 + 时间戳"，离线结算在加载时一次追算（确定性模拟保证一致，03 §12）。

> **M5 批④ 落地口径（2026-09-23 修订）**：用户数据段已交付——`Lemon.Save`
> （Set/Get/SetString/GetString/HasKey/Flush）→ World 级 SaveChannel（内存 KV）→
> 宿主 IO 钩子落盘（编辑器 = `.lemon/saves/game.sav`）。**M5 版简化三处**：
> ①单档单文件（slot_N/settings/meta 三类分档推 M6a 批②，模板以 key 前缀区分语义如
> `vs.best`）；②定长头二进制无压缩（gzip 归 M7 packager 引 zlib 时一并）；
> ③场景快照入档推 M6c 后（VS 一局 10 分钟无续局刚需；增量品类"数值快照 + 时间戳"
> 口径即本形态）。防损坏三件套齐：版本头 + 原子改名（tmp→rename）+ `.bak`
> 上一代备份（坏档自动回退）。EnterPlay 自动载入 / ExitPlay 兜底落盘 / Flush 显式
> 立即落盘（幂等）。

> **M6a 批② T5 分档落地（2026-09-28 修订，①收口）**：三档三文件
> `.lemon/saves/{slot_0,settings,meta}.sav`——格式复用零版本变（LEMONSAV v1），
> 每档独立 SaveChannel + 独立坏档兜底（主→bak 按档隔离）；World 持三通道，
> C# 五方法可选参 `Save.Chan`（Slot/Settings/Meta，默认 Slot = 既有源码零改；
> Flush 全档）；vtable 尾加 Ex 三项（旧宿主判空回落单档）。旧 `game.sav`
> **惰性迁移**：slot_0 载入时新档不存在 → 读旧名（写恒写新名，免 rename 竞态）。
> 多档切换 API 仍裁（v1 固定 slot_0，v1.1 候补）。**档内结构 = 纯 KV 引擎不
> 解析**，键约定防后续撞僵 schema（2026-09-28 用户口径）：settings = 版本化 KV
> （首键 `version` = 键集结构版本，设置项键自由增长——M6b 音量/手柄键位/画质
> 直接加键）；meta = 收集条目 `col.<条目id>.state` / `col.<条目id>.count`（条目
> id → 状态/计数映射）+ 全局统计平键（模板 `vs.best` 已迁 Chan.Meta）。

## 11. 可视化事件系统（2026-11-25 拍板永久出局，本节仅存档）

> **2026-11-25 注记：用户拍板不做可视化事件层，游戏逻辑一律 C# 作者路径（08 §4 砍单第 1 条同步退役）。以下 schema/预编译设计不再作为预留，仅存档备查。**

- 数据格式**预留并冻结**（借鉴 yami `.event` 指令树 schema，非代码移植）：

```json
{ "type": "onEntityDeath", "filter": { "team": "monsters" },
  "commands": [ { "id": "game.spawn", "params": { "prefab": "...", "pos": "$event.pos" } },
                { "id": "var.add", "params": { "name": "kills", "value": 1 } } ] }
```

- 运行时：指令树在加载时**预编译为命令数组**（yami `CommandCompiler` 闭包思想 → 我们编为 C++ 函数表索引 + 参数块，C# 侧可为委托），未触发零成本。
- 触发源复用 03 §11 事件队列；ARPG 品类（对话/剧情/任务）真正需要时再投资编辑器 UI（yami 22.5k 行教训，05 §8）。

## 12. 移植对照速查（本册）

| 项 | 源 | 处置 |
|---|---|---|
| GUID + manifest schema、meta 思想 | yami `Data/manifest.json`、`file.js` | **schema 照抄**（数据格式非代码） |
| 场景 JSON + RLE codec | yami `.scene` + `Script/codec.ts` | 算法思想移植 C++ 重写（~100 行） |
| Deployment 产物清单/Game Builder 流程 | yami `title.js:973`、`Tools/Game Builder` | 流程与产物清单对标，实现全新 |
| 双通道存档接口形状 | yami `data.ts:745-1091` | 接口形状借鉴 |
| FileWatcher / .meta+hash / Importers | Luma `Resources/`、`Utils/FileWatcher` | 结构移植（MIT），裁剪到 2D |
| MaxRects 图集 | Prowl2D M0（`SpriteAtlasRegistry`） | 算法同源思想，C++ 重写 |
| Tilemap 序列化（gzip 版本化） | duality Tilemaps 插件 | MIT 拷贝思想 |
| 模板默认素材 | yami `Templates/arpg-ts-chinese/Assets/` | **素材直接采用**（MIT，发布物保留声明 + THIRD_PARTY 登记），缺口自补 |
