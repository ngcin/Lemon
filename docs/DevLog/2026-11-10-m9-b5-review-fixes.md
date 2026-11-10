# M9 批⑤ review 修复批（2026-11-10）

**性质**：M9 已完成功能 review 后的定点修复 + 门禁复验 + 排期重排（用户「按建议执行」）。
**前置**：批⑤ 已分面提交（`feat(m9-b5)` / `docs(m9-b5)` 两 commit），门禁实证见 [批⑤ DevLog §6](./2026-11-10-m9-b5-flowfield.md) 与 `build/ci-reports/2026-11-10-m9-b5-baseline.log`。

## 1. 修复清单（review 中危 1 / 3 / 4；2 号按建议本轮不动）

| # | 缺陷 | 修法 | 代码 | 防回归夹具 |
|---|---|---|---|---|
| R1 | **坏 tileset 热重载后旧地形继续画**：`ResolveTilemap` 失败只置 `resolved=false`（`PlayCaches.cpp:270`），不 bump `Scene::TilemapGen`（`Scene.cpp:21` 仅 Set/Clear 递增）；`SceneExtractor` 原清理条件是「指针 + gen 变化」，`if (tm && tm->resolved)` 直接跳过 → 旧 chunk rids 不销毁，红字说「不渲染不碰撞」但画面还在 | 提取 `tilemapUsable = tm && tm->resolved`，失效态（无图 / 未解析）统一销毁 `tileChunks_`；恢复解析时 `chunkEpoch` 代数已 bump，自然全量重烘 | `Engine/Renderer/SceneExtractor.cpp:111-129` | `tests/engine/RendererTests.cpp` chunk 用例末尾：先恢复可渲染瓦全量重烘（64+1），再置 `resolved=false` 断言 `AliveCount()==1`、`LastChunkRebuilds()==0` |
| R3 | **u16 积分场饱和 → 方向全零**：`NavField.cpp` 原 65534 饱和，饱和区四邻积分相同 → `nd < best` 全不成立 → `dir` 零向量，远处单位停住（批⑤ DevLog 旧记「方向可能非最优」属低估；`kTilemapMaxDim=1024²` 允许大图、ARPG 是目标品类） | 积分场 `uint16_t → uint32_t`、不可达 `UINT32_MAX`、删饱和；BFS `next = integration[cur]+1`（上界 ≤ w*h ≤ 1024²） | `Engine/ECS/Tilemap.h:29`、`Engine/ECS/NavField.cpp/.h`、`Editor/Panels/ViewportPanels.cpp:904` | `TestNavFieldLongPathNoSaturation`：600×256 蛇形迷宫（路径 ≈76672 > 65534），断言 `maxDist > 65534` 且**全部**超阈值格 `dir != 0` |
| R4 | **NavSignature 有序依赖 + 恒真断言**：`NavSignature` 自身不排序（排序只在 `GatherNavInputs`），`BlockedContains` 用 `binary_search` 要求有序；`TilemapTests.cpp:1195-1198` 的「与格集序无关」断言里 `a`、`b` 字面完全相同 = 恒真 | 两处公开入口自归一化：`NavSignature` 用 `IsSortedUnique` 快路径（正常路径零分配、mix 序列逐位不变），乱序/重复才 copy + `SortUnique`；`BuildNavField` 入口统一 `NormalizeNavInputs` | `Engine/ECS/NavField.cpp`（匿名 namespace + 两入口）、`Engine/ECS/NavField.h` 契约注释 | 订正恒真断言（b = 乱序 + 重复）；新增 `TestNavFieldUnorderedInputs`：乱序 blockers 仍生效、重复目标只产一次场、**乱序 blocker 列表仍能抑制被阻挡目标**（修前 binary_search 漏判） |

**顺带**：`tools/ci-daily.sh` 头注「full 26 步」→ 31 步（账目同步）。金回放零漂移是本批的机制校验点——`NavSignature` 正常路径的 FNV mix 序列与修前逐位相同，三档实测 `mismatches=0` 即为证。

**review 中三处误判已澄清，勿重复返工**：① `SampleNavField` 的 `Normalize(sum)` 与「先除以 `weightSum` 再归一」方向等价，实现正确（代码已加注）；② solid 目标格被邻格指入是 ADR-021 修订注记与批⑤ DevLog 明确追认的 TD 语义（基地可占不可走），非缺陷；③ 笔画 Undo 重导 `walkable` 是派生缓存不入档，不破坏存读逐字节。

## 2. 门禁（修复后全量复验，报告 `build/ci-reports/2026-11-10-m9-b5-review.log`）

- 增量构建 OK（仅既有 `ld duplicate libraries` 提示）。**登记**：`tests/engine/EcsTests.cpp:757 unused variable 'onOrigin'` 为既有警告（该行不在批⑤ diff 内，因 `Tilemap.h` 换代触发全量重编才首次显现），不在本批修复面。
- ctest **4/4** / engine-tests **35,851**（+9，绊线 35,800）/ script-tests **2,085** / vtable **63**（无新增槽）。
- 回归 full **PASS=31 FAIL=0**（`bench-survivor 83 ≥ 65`、`bench-lights 323`）；基线轮的 anim 抖动族红本次未复现。
- **金回放三档 mismatches=0**（sim-st / sim-mt / script，零重录）。
- `bench-td-flow`：`nav_avg=0.031ms`（多）/ `0.041ms`（单），`rebuild_max=0.144/0.153ms` —— ≤2ms 双档 PASS，u32 换代与签名归一化无性能回退。

## 3. 排期重排（用户「按建议执行」）

- **批⑥ 收缩后置**：A* / FindPath / `Lemon.Nav` 没有 TD 模板消费者（怪全走 FlowFollower 流场），且会把 vtable 63 推到 ~70、逼近 ADR-018 拆表线 72（余量仅剩 2）。只保留「防封路预检」最小面为按需项，**vtable 维持 63、余量回补至 9**；ADR-021 S4 与「后果③」的三态契约保留为设计登记、退出 M9 关键链。
- **批⑦ 提前为关键链下一批**：关键链 ⓪→①→②→⑤→**⑦**→⑧→⑨；③④（作者工具）已提前完成不再阻塞。理由 = 前 6 批全是引擎/编辑器地基、零可玩交付，08 四条判据只兑现 2 条。
- 已建 [批⑦ 开工批文件](../Plans/M9/2026-11-10-b7-td-template.md)（文件级分解 T1–T10 + 10 波通关判据 + `--smoke-td` 计划）。**批⑦ 防封路不依赖 `Lemon.Nav`**：生成器固定建造台 + 预铺 S 形开放通道从构造上排除封路。
- 权威页同步：`08` §0/§2 M9 行、`M9.md` 批次表/§3/§5 债表、`ADR-021` 后续动作勾销 + 修订注记、`WIP.md` 当前态、`AGENTS.md` 单测基线、批⑤ 计划 §9 与批⑤ DevLog §5/§7。

## 4. 未修项登记（review 低危 / 后续，未遗忘）

**治理口径** = [08 债表](../EngineDesign/08-Development-Roadmap.md) 既有纪律「只登记不修码，触发条件成立即启动」——**不设日历日期**，逐条给可判定的触发条件与批位。汇总判定：**批⑦ 之前一项都不修**（段内仍零可玩交付，8 项中 7 项属引擎侧健壮性/洁癖、不服务「开箱即用游戏交付」，且触发条件均未成立；现在开清账批等于再次把项目推向技术完整性）。

| # | 项 | 触发条件（可判定） | 何时修 / 判定 |
|---|---|---|---|
| 1 | **Movement 只查终点格**（review 中危 #2，`Systems.cpp:858-862`） | 任一实体 `\|v·dt\| > cell`。当前 `cell=32`、`dt=1/60` → 阈值 **1920 px/s**；模板 `Projectile.speed` 默认 300（5px/帧）、TD 怪 60–120（1–2px/帧）——**差 1–2 个数量级** | **不设期，当前不触发**。批⑦ 实机量到超阈值或出现穿墙实报才修，复用 M7c 批⑪ 弹幕扫掠子步（`Systems.cpp:244-287`）。现有 `GameplayTests.cpp:2049` 测的是墙内逃出，不是穿墙 |
| 2 | RLE 前导零无位数上限（`TilemapCodec.cpp:7-18`） | 出现手改 `.scene` / 第三方工具生成 RLE 的脏档实报，或 codec 对外开放为 SDK/编辑器写入口 | **不设期**。当前 codec 只被自家 Save/Load 消费、编码器不会产出前导零；非分配炸弹（`expectedLen` 卡住展开量）。与 #3 合并为「坏档健壮性批」 |
| 3 | `WalkableAt` / `SetTilemap` 无校验（`Tilemap.h:82-86`、`Scene.cpp:19`） | 出现「未解析却 `resolved=true`」或产品侧手工构造 `TilemapData` 的路径（当前只有 `ResolveTilemap` + 测试夹具） | **不设期**，与 #2 同批；触发前属防御性洁癖 |
| 4 | autotile 洪水填充边界未定义（`TileBrush.cpp:95-106`） | 作者第一次在带 autotile 的 tileset 上用洪水工具（批⑧ / 真人走查） | **批⑧ 或作者路径走查期**：补 smoke-tile 夹具 + 边界判定。批⑦ 地图由生成器程序化铺，不走编辑器洪水工具，故不阻塞交付 |
| 5 | 47 变体导入校验只验同类一致（`AutotileRule.cpp:49-64`） | 第一个**用户自建** `.tileset`（非程序化样例）进项目 | **不设期**，随作者路径走查批；08 判据目前由程序化样例 + 256 掩码单测承载 |
| 6 | `bench-td-flow` 未断言 follower 位移（`main.cpp:142`） | 下次改导航/建场逻辑（届时「零工作假 PASS」才是真风险） | **批⑨ 收官门禁批——唯一给明确批位的一项**：~10 行加位移/到场断言 + spawn 不足直接 FAIL。成本极低且属门禁完整性；批⑦ 不改导航，故不阻塞交付 |
| 7 | hex guid「单源」不彻底（余 `ScriptFieldMeta.cpp:34` / `AssetIndex.cpp:131` / `UiSubsystem.cpp:78`） | —— | **判不做（YAGNI），保留登记不再排期**。Q1 已收真正危险的桥内一份；余 3 处语义各自独立（字段 guid / 索引解析 / 16 位校验），强行统一要碰三个不相关模块、扩大回归面，收益为零 |
| 8 | 64 槽 key 因 `orderTier` 分裂的上界 / 大图首载 4096 chunk ≈17s | 多图集混 tier 实测超 64 槽，或 1024² 地图成为真实品类规模 | **沿用 [M9.md §5](../Plans/M9/M9.md) 与批② 既有触发登记，不重复立批**；当前 40×24 TD 与 64×64 bench 均不近界 |

> 若用户明确要求「现在就清账」，最省的组合是 **#6 + #2/#3**（约半天，纯测试/解析层、零引擎行为变化），但仍不建议排在批⑦ 之前。

## 5. 提交面

- `fix(m9-b5-review)`：代码 + 测试 + `tools/ci-daily.sh`。
- `docs(m9-b5-review)`：全部文档（含新增本 DevLog 与批⑦ 批文件）。
- 保持未提交的既有独立面：`demo/svr-test/Assets/anim-*`、`pick*.png`、`.workbuddy-ai/`、`tools/__pycache__/`、`docs/Reports/2026-11-02-m8-architect-review.md`。
