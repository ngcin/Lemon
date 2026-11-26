# 2026-11-25 — M9 段后支持批 S2：TilePalette 瓦片类型管理 UI 化（添加/换贴/组编辑）

**事件**：用户在 tilemap 用例讨论（传奇式大图背景 + 透明碰撞瓦）中发现 `.tileset` 的 `tiles[]` 只能手改 JSON——添加瓦片/换贴图/改组全无 UI，易写坏 GUID 且绕过校验与 Rescan 链，拍板 UI 化。同日两裁决：本批**只做追加式添加**（场景瓦存 tiles 下标，中段插删会移位改坏已有地图）；**换贴图 + 组编辑一并交付**。

**实现**（批文件：[2026-11-25-s2-tileset-add-tile-ui](../Plans/M9/2026-11-25-s2-tileset-add-tile-ui.md)）：

- `assets::AppendTile` 纯逻辑助手（Engine/Assets）——guid 非零 + 4096 上限，尾部追加；
- TilePalette 面板 `AddTile/SetTileGroup/SetTileSprite` 三操作，写回全走现成单点 `WriteTileset`（SerializeTilesetJson + WriteFileAtomic + RescanAssets + ResolveTilemap）；两道组编辑防线（自动瓦表引用瓦拒移出组 / 空瓦拒入组）落盘前拦；
- UI = 网格「+」尾格 popup 表单 + 拖 sprite 入网格快速追加 + 瓦详情贴图槽/组 DragInt（DrawSpriteSlot 同款交互）；换贴落盘延迟到 `EndCombo` 后（防 Rescan 在 Entries() 遍历中途重排容器的迭代器失效）；
- i18n +7 key 双侧（806/806 对齐）；单测 +AppendTile 族 6 断言（35,926 checks OK）；smoke-tile 扩段 f81–f87（verdict 15→19 项，裁决帧 95 与帧预算 140 均不动）。

**实测**：构建零新增警告；check_alignment 全绿（806/806）；engine-tests 35,926 checks OK（+AppendTile 族）；smoke-tile 单独复跑 19/19 `=> PASS`（--validate 干净）；**回归 full 46/46 PASS**（第二次跑；首跑 45/46 = anim-chain zh 态注入抖动位四子断言红——同跑 en 态绿 + 隔离两连绿 + 二跑全绿，09 §9 噪声归因非本批回归）。

**教训**：
- 「无 UI = 手改 JSON」的资产面迟早被用户撞上——tileset 批④ 只交付了 solid/empty 编辑是 scope 取舍，但 tiles[] 增删这个最高频操作漏了，本批补齐；
- ImGui 面板里「combo 选中项回调里做会触发资产 Rescan 的写盘」必须延迟到容器遍历结束——与 InspectorPanel 同形坑（它只 MarkSceneDirty 无此风险），首次引入该组合时需自检；
- **回归守卫会被进程视角受限的执行环境静默跳过**——`pgrep/ps` 在 agent 沙箱壳内瞬时返回空 → 守卫 `for` 循环零次执行 → 交互实例不拦（守卫逻辑本身无病，本机终端正常）。机器纪律：跑回归前先手动 `pgrep -fl "lemon-editor|lemon-game"` 复核一遍再进跑批；本批实际发生 = 首跑与交互编辑器并存（用户拍板关编辑器后重跑两轮，终账干净）。

**敞口**：删除瓦片后续批（跨场景引用扫描 + 拒删保护）；真人观感走查待用户窗口。
