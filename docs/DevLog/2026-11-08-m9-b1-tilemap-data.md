# M9 批① 收官 —— Tilemap 数据面（RLE/.tileset/tilemap 段/StateHash 零漂移）

- 日期：2026-11-08（开批当日收官；[批文件](../Plans/M9/2026-11-08-b1-tilemap-data.md) T0–T6 全勾销）
- 结论先行：批① 机器面收批——**engine-tests 35,567（+203）/ script-tests 2,063 逐位 / vtable 60 / ctest 4/4 / 金回放三档 mismatches=0 零重录实证 / 构建零编译警告**；回归 full 27/29 两红判定归因（anim 注入抖动族隔离绿 / bench-survivor 既有缺口重锚待拍）。提交链：T1 `7563af5` / T2 `a0f5e49` / T3 `4b03204` / T4 `7a685e1` / T5 `b94dd18` / T6 收批。

## 1. 交付面

| 件 | 内容 |
|---|---|
| T1 RLE codec | `Serialization/TilemapCodec`：ADR-021 S2 十进制字母表（次数x值; 单例省 1x）；拒载族（空串/非法字符/零次数/溢出/长度/maxVal/尾分隔符）+ 宽容形（1xV/前导零）；+74 钉板 |
| T2 数据落位 | `ECS/Tilemap.h` 网格核五字段 + 维度钳 ValidDims（w,h≤1024/cell≤256）；Scene unique_ptr（SpatialHash 同款）；+16 |
| T3 档案段 | SceneArchive 五触点（Save 仅有网格写键 / ParseTilemapSeg 预检单源 / ApplySceneTilemap 替换语义 D-①a / Load+BuildInto / Staged 独立持有 + SceneSwitcher 激活集成）；+66（含孪生双向） |
| T4 哈希 | StateHash 组件循环后 w/h/cell/guid/展开 tiles，空态零字节（D-①d 状态基）；+7 |
| T5 瓦片集 | `Assets/TilesetAsset` 校验族 + AssetType::Tileset 注册；+40；packager 入包直证（真实出包 selfcheck OK） |

## 2. T6 门禁实测

- **金回放三档**（18000 帧 ×3，顺序跑）：m8b5 sim-st `replay=PASS mismatches=0`（avg 6.458ms）/ sim-mt `PASS mismatches=0`（avg 2.544ms）/ m8b1 script `PASS mismatches=0`——**零重录结构性保证（空态零字节+无段不写键+占位未动）实证兑现**。
- **ctest 4/4**（engine-tests / imgui-isolation / script-tests / pkg-pe-selftest）；script-tests **2,063 逐位**（SDK 零改动）；vtable 60（零 Scripting 改动 + layout 守卫）。
- **回归 full 27/29**：① anim-chain zh = 已登记注入抖动族（pick click/shift、create folder、reg create 三 flag；隔离复跑 1 绿 1 红，绿 run 全 YES 证路径健康；en 态绿；批① 零编辑器交互改动）→ 判抖动；② bench-survivor 74 < 76.5，隔离三连 68/72/71 = 批⑦ 既有缺口同 band（批① 零每帧面：bench 场无 tilemap，Navigation avg=0.000ms）→ 既有 + 机器态，**重锚待用户拍板**。
- **绊线终值**：35,500（当前 35,567，防大幅缩水口径）。
- **packager 直证**：临时夹具真实出包 files=256 / closureMiss=0 / essentialMiss=0；ground.tileset+.meta 在 data/；索引类型串端到端。

## 3. 过程事件（mutation-audit 冲突）

用户 mutation-audit.py 并行循环（另一会话）靶定 SceneArchive/StateHash/AssetTypes 等 7 文件，每次注入从开工快照整文件重写 → T3 首轮编辑被覆盖。用户拍板 **SIGINT 优雅停**（脚本 finally 无条件还原 + 重建验证；7 靶文件干净态 + 基线 35,454 绿确认），T3 精确重放成功。**审计现可重跑**（批① 全提交，靶文件干净态；基线含新代码）。教训登记：并行变异审计与同文件开发互斥——开审计前确认开发线停笔，或开发线避开靶文件。

## 4. 下一步

批② chunk 烘焙渲染 + 碰撞网格（关键链；[M9.md](../Plans/M9/M9.md) 批② 行，待开工令）。敞口：① bench-survivor 重锚待拍；② M8/M8.5 走查窗口（D9）；③ #34 进程抽象；④ mutation-audit 重跑（用户窗口）。