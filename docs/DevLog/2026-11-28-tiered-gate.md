# 2026-11-28 — 分级门禁（gate.sh l0/l1/l2）：按改动面取用回归与金回放

**批**：流程批 G1（AGENTS.md「分级脚本 L0/L1 待建」兑现）· **触发**：用户反馈「写代码 10 分钟，
金回放 / 全量回归等要跑 1 小时」。方案 check-in 未获答复，按推荐案（分级 + 金回放挂确定性
核心）先行落地——**方案待追认**（见 §5）。

## 1. 问题定位（实测，HEAD 4750709，本机无争用）

改前回归脚本不记每步耗时，「1 小时花在哪」没有数据。本轮先给每步计时，首测结果：

| 环节 | 实测 |
|---|---|
| ctest 四项 | 5.8s（engine-tests 3.4s = 单测 36k checks；script-tests 1.9s） |
| 回归 quick 9 步 | 33.6s（最慢 smoke-assets 13.2s）——脚本头注「约 1 分钟」偏保守 |
| 回归 full 48 步 | **6m39s**，PASS=48；smoke-td 1m54s + template-chain 1m08s 两步占 46%，第三名 final 16.8s |
| 金回放三档 | **293s**（sim-st 166s / sim-mt 94s / script 33s） |
| 增量构建 | 近期会话墙钟 ≤ 72s（ninja log：11-28 两条会话 107 / 414 条目） |

结论：**单次全链 ≈ 12 分钟，不是 1 小时**。其余时间是流程乘数——同日批次的门禁流水
（[M12 批⑤ DevLog](./2026-11-28-m12-b5-editor-layer-ui.md) §2 / §6）实际是：full 首跑
（撞抖动红）→ 隔离复跑 → 最终二进制再跑一遍 full → 金回放三档（与编辑器图层面改动
无关）→ 若干次手拼冒烟。重跑与手拼是大头；根因是回归脚本只有 quick / full 两档、没有
按步筛选，隔离复跑只能整链重来，金回放也只有 ci-daily 末尾一处内联。

## 2. 落地

**`tools/editor-regression.sh`（缺省行为不变）**

- `--only <id,id…>`：按步 id 精确筛选（隐含 full 步面；未选步记 skip 不执行）。步 id =
  显示名首段（`" ("` 或 `": "` 之前），`--list` 直接解析脚本源码列出 48 个；未知 id 中止 rc=3。
- 夹具守卫 `fixture_gate`：模板拷贝 + 脚本编译 / 出包 / TD 模板 / td-author 夹具只在其
  消费步被选中时才建；`step_depends` 声明产物依赖（scene-rt-reopen → scene-rt-save）。
- 每步结论行尾带耗时；末尾列总耗时与最慢 15 项；ctest 分项（`--output-log`）与夹具段
  单列；台账追加 `build/ci-reports/regress-timing.tsv`。
- 显示名改两处以消步 id 撞名：`scene CLI roundtrip: …` ×2 → `scene-rt save` / `scene-rt reopen`。

**`tools/replay-golden.sh`（新）**：金回放档表与参数面单源（原 ci-daily.sh 末段内联），
`[sim-st|sim-mt|script|sim]… [build-dir]`，每档带耗时；`ci-daily.sh` 改为调用它。

**`tools/gate.sh`（新）**

| 级 | 内容 | 何时 |
|---|---|---|
| l0 | 增量构建 + 回归 quick | 每次改完代码 |
| l1 | l0 的步 + 按改动面选出的回归步 + 金回放（改到确定性核心才带） | 任务收尾 / 提交前 |
| l2 | `tools/ci-daily.sh`（构建 → full → bench-lights / td-flow → 金回放三档） | 批收口 |

- 改动面 = `git diff --name-only <base>` + 未跟踪文件（`--base` 缺省 HEAD；提交后再验传
  批次起点）；`classify()` 路径 → 区域（首匹配，未入表一律 `full`）；`AREA_TABLE` 区域 →
  步集 / 金回放档。
- 对账：启动时表内每个步 id 必须在 `--list` 里（显示名首段改了 = 映射静默漏步 → rc=3）；
  `--list` 有而全表没有的步只告警。
- 纯文档 / 样例工程 / 本地配置改动 → 「无需门禁」直接退出。
- `--dry-run`（只打印计划）/ `--add`（手动追加步）/ `--full` / `--replay` / `--skip-build`；
  `LEMON_GATE_FILES=<清单>` 顶替改动面（配 `--dry-run` 问「假设这些路径变了会跑什么」）。

## 3. 验证（HEAD 4750709，全部实跑）

| 面 | 结果 |
|---|---|
| `--list` | 48 个步 id、无重复（= full 48 步） |
| full 无参数路径 | **PASS=48 FAIL=0，6m39s**（经 `gate.sh l1` 的 full 分支）。nsi-template 本轮绿 9.2s——AGENTS「本机坑」所记 makensis 环境坏本会话未复现 |
| `--only` 隔离等价 | smoke-tile / smoke-tilemap / pkg-zip / td-template-smoke / scene-rt ×2 / td-template-regen 单选全 PASS，与 full 内同判 |
| 依赖链 | `--only pkg-zip` 自动拉起 fixture-game 3.4s + fixture-pkg 11.0s；`--only scene-rt-reopen` 回拉 save |
| 未知 id | `--only …,td-template-reging` → ABORT rc=3 |
| 金回放独立入口 | 三档 mismatches=0（168 / 95 / 35s 首跑；166 / 94 / 33s 复跑） |
| `gate.sh l0` | PASS=9，33.6s |
| `gate.sh l1`（合成：TilePalettePanel + bench-script） | quick 9 + smoke-tile + smoke-tilemap = 11 步 43.3s + 脚本档 33s → **1m20s** |
| `gate.sh l1`（真实工作树：四个门禁脚本自身） | 判 `full` → 回归 48/48 + 金回放 3/3，11m35s |
| dry-run 选步 | 编辑器瓦片 / 渲染 / ECS / 脚本宿主 / 未入表 / 纯文档 / 只改单测 / i18n / `--add` 坏 id / 空改动集——均符合预期 |

L1 各面预估（quick 33.6s + 该面步集按首测逐步耗时相加；单次测量，有抖动）：

| 改动面 | L1 预估 |
|---|---|
| 编辑器子面（面板 / 冒烟夹具 / 图层 ops…） | ≈ 40s–1.5min（ed-tile 实测 43.3s） |
| 音频 | ≈ 1m00s |
| 序列化 | ≈ 1m20s + 脚本档 33s |
| 运行时入口（Entry） | ≈ 1m30s |
| 渲染 | ≈ 1m45s |
| 资产管线 | ≈ 2m05s + 脚本档 33s |
| UI（RmlUi 挂载） | ≈ 4m40s |
| 脚本宿主 | ≈ 4m45s + 脚本档 33s |
| 编辑器核心（EditorApp / EditorContext / ImGuiBackend…） | ≈ 5m40s |
| Sim 内核（ECS / Components / Systems / Physics2D） | ≈ 3m09s + 三档 293s |
| 未入表 / 横切（Core / Platform / CMake） | full + 三档 ≈ 11m35s |

## 4. 纪律（落 AGENTS.md「提交与工作流纪律」）

- 提交绿 = 构建 + 受影响测试通过 → 机器面即 `tools/gate.sh l1`；每次改完先 `l0`；
  **批收口仍必须过 `l2`**。
- 回归红先 `tools/editor-regression.sh --only <步 id>` 隔离复跑（秒级），不整链重跑；
  「三连」验抖动同样用 `--only`。
- L1 是「少跑无关步」，不是「降低判据」：选中步与 full 逐步同源；拿不准就 `--full`。

## 5. 待追认 / 已知局限

- **方案待追认**：check-in 未获答复，按推荐案落地。若倾向「每次都全量」或「只给 full
  提速」，整体回退 = 删 `tools/gate.sh` / `tools/replay-golden.sh` + 还原
  `editor-regression.sh` / `ci-daily.sh` 两处修改（回归脚本缺省行为未变）。
- 映射表是调参旋钮：`AREA_TABLE` / `classify()` 按「宁多勿漏」取值，漏项表现为「某面该红
  没红」——批收口 `l2` 兜底；实测发现某步贵且关联弱就收窄（本批已按首测收窄 `audio` /
  `serial` 的 template-chain）。
- README 与脚本的金回放参数有一处不一致（**未改，待裁决**）：
  `tests/replay-golden/README.md` 写 sim-mt「同上去 `--threads 8`」，ci-daily（现
  replay-golden.sh）一直不带 `--threads`（默认线程数）且全绿；M12 批⑤ DevLog 的手跑命令
  用的是 `--threads 8`。
- 新增回归步若不在任何 L1 规则里，`gate.sh` 只告警不拦截（步本身仍进 full / l2）。
- Sim 内核改动的 L1 仍 ≈ 8 分钟：金回放三档 293s 是硬成本（确定性判据），不在本批范围。

## 6. 坑

- **写长脚本别一次 Write**：本轮 `gate.sh` 首写被截断且混入草稿文字（390 行处断在半行），
  `bash -n` 才现形——新脚本落盘先 `bash -n` + `tail` 看结尾。
- **bash 3.2 下命令替换括号配对**：`echo "…（总计 $(f $(( … ))）…"` 少一个 ASCII `)` 时，
  报错位置在文件末尾（unexpected EOF）；改成先算 `total=` 再插值。
- **zsh 下 `${PIPESTATUS[0]}` 为空**（工具壳是 zsh）：要用 `${pipestatus[1]}`。
- **回归脚本运行期间不能改它**：bash 边读边执行；本轮全量验证期间只动文档。
- **`--list` 必须绕过残留实例守卫**：守卫在交互编辑器在场时中止，而 `gate.sh` 启动即调
  `--list` 对账——否则开着编辑器连 dry-run 都做不了。
- **命令里漏了测试用的环境变量**：`LEMON_GATE_FILES` 漏写 → 按真实工作树判定 → 直接起了
  全量（恰好是计划中的验证，但属于误触发）；合成改动集的实跑命令要把该变量写进同一条。
