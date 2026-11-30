# M15 批④a —— 图标光栅化 spike（iconraster，批④ 前置夹具）

Status: done 2026-11-30（机器面；子智能体流程第二次测试——执行者 = `deepseek-implementer`，2 轮回修后验收通过；**取舍（自写 / 换 lunasvg）与出图目检 = 用户窗口**，图在 `build/iconraster/`：`preview.png` · `preview16.png` · `compare.png` · `zoom.png`）

> 依据：[批⓪ 方案](./2026-11-29-b0-plan-and-schedule.md) §5 ④「自写迷你光栅化器（路径 / 折线 / 圆 / 矩形，填充 + 描边，估 200–300 行）… 质量不够则换 lunasvg（后半段相同，只换光栅化函数）」· [icon-map.md](../../EditorUI/icon-map.md) 处置口径「源 = 原型 ICONS 段 SVG 路径，自写光栅化器，贴图 32 → 64」· [M15.md](./M15.md) 批④「52 枚 ↔ 原型 `ICONS` 72 键映射」。本批只产出夹具与实测，不改 `Editor/`、不接图集；**「自写光栅化器 vs 换 lunasvg」由用户据 §9 拍板**。

## 1. 为什么单列、为什么现在做

- 它是批④ 的第一步，产出物是批④ 批文件的输入（§9 实测表 + 取舍依据）。
- 与 `Editor/` 零文件交集，不进 `build/mac`——单目录 `tools/iconraster/`，手工 `clang++` 编译到 `build/iconraster/`。
- 子智能体流程第二次测试：比批③a 大一档（3 个文件），判据仍全机器面；目检图由主会话与用户看。

## 2. 范围（文件白名单）

| 类别 | 路径 | 说明 |
|---|---|---|
| 可写（新增，入库） | `tools/iconraster/iconraster.h` | 光栅化核心：header-only、全 inline、只用标准库；**行数是 §9 的实测项** |
| 可写（新增，入库） | `tools/iconraster/spike.cpp` | 夹具：自检 / 渲染 ICONS / 参考对照 / 鲁棒性 / 出图出数 |
| 可写（新增，入库） | `tools/iconraster/export-icons.mjs` | 从 `docs/EditorUI/ui.mjs` 导出 ICONS + 特性普查（零依赖 node） |
| 可写（产物，不入库） | `build/iconraster/` | 二进制、`icons.tsv`、`*.png`、`ref-svg/`、`ref/`、`*.csv`、编译日志、`report.md` |
| 只读 | `docs/EditorUI/ui.mjs` | 经 node `import` 读取，不改 |
| 只读 | `~/.cache/Lemon-CPM/stb/7f97/stb_image_write.h`、`stb_image.h` | stb 是项目既有依赖（`cmake/Dependencies.cmake:68–71`）；**仅夹具读写 PNG 用，核心不用** |
| 只读使用 | `/usr/bin/qlmanage` | 系统自带的 SVG 缩略图渲染器，当参考渲染（WebKit） |

**禁止**：改任何现有文件；碰 `build/mac`；运行 cmake / ninja / ctest / `tools/gate.sh` / `tools/editor-regression.sh` / `tools/ci-daily.sh` / 任何 `bench-*`；启动 `lemon-editor` / `lemon-game`；改 `Editor/`、`Engine/`、`docs/`（报告只写 `build/iconraster/report.md`）、`AGENTS.md`、`WIP.md`、`docs/Plans/M15/` 下其它文件；任何 git 写操作；安装任何东西（brew / npm / CPM 下载）。不引新依赖。

**基线（脏是预期内的，一个都不要动）**：派发时另一个窗口正在**同一工作树**里做批② 冒烟重锚（会不定期跑构建与编辑器冒烟），`git status --short` 为：

```
 M Editor/App/EditorAppSmoke.cpp
 M Editor/Panels/HierarchyPanel.cpp
 M Editor/Panels/InspectorPanel.cpp
 M Editor/Tooling/TestHooks.h
?? docs/Plans/M15/2026-11-30-b2-smoke-reanchor.md
?? docs/Plans/M15/2026-11-30-b4a-icon-raster-spike.md
```

批② 在运行期间还会继续改这些路径，所以收尾时的 status 可能多出**不是本批造成的**条目——照实对比、按路径归属、在报告里说明哪些是自己造成的（应只有 `?? tools/iconraster/`），不要去「修」或清理。`Lemon/AGENTS.md` 里「提交前跑 gate / 回归」之类的一般流程约定本批一律不适用，以上面的禁止项为准。

## 3. 已核实的事实（主会话 2026-11-30 实测；执行者可直接采用，不必重新调研）

- **ICONS 的形态**：`docs/EditorUI/ui.mjs:89–164`，72 键；每键的值是**一段 SVG 片段**（若干自闭合基本形状），不是单条路径。16×16 栅格。
- **渲染语境**（`ui.mjs:165–168` 的 `icon()`）：片段包在 `<g fill="none" stroke="currentColor" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round">` 里。元素可用 `fill` / `stroke` 覆盖。
- **特性普查**（node 正则实测）：192 个标签全部自闭合；元素 polyline 33 / circle 20 / line 52 / path 51 / rect 30 / polygon 6；`d` 内命令 M51 L6 H14 V14 h23 l15 v19 a13 A2 c5 s5 S4 z18（**没有** m / C / Q / T / q / t / Z）；属性 points cx cy r x1 y1 x2 y2 d x y width height fill stroke rx（rx 只有单值，无 ry）；`fill` 取值仅 `currentColor`（23 处）与 `#1D1D1F`（1 处，`prefab` 的圆点）；`stroke` 取值仅 `none`（24 处）。
- **路径数据的写法**：有隐式 lineto（`M8 2 14 5.5 8 9 2 5.5z`）、紧写数字（`c.6-.6 1.6-.6 2.2 0s.6 1.6 0 2.2`、`l5-5`）、绝对/相对弧线带 large-arc / sweep 标志（`a5.5 5.5 0 1 1 11 0`、`A5 5 0 1 0 13 8.6`）。
- **调用点的描边宽不止 1.5**：粗略普查到 1.2 / 1.3 / 1.4 / 1.5 / 1.6 / 2 / 2.2 → 接口必须把描边宽作为参数（这是批④ 的事，本批只要接口留口）。
- **参考渲染的坑**：`qlmanage` 无视 `width` / `height`，按 viewBox 单位当像素画。必须用 `viewBox="0 0 64 64"` + `<g transform="scale(4)">` 才是原生 64px；模板见 §4.3（8 枚试渲内容各异，其中 3 枚目检正常；输出目录须事先建好）。

## 4. 规格

### 4.1 核心 `tools/iconraster/iconraster.h`

- C++20，header-only，全 inline，只用标准库，无实现宏。命名空间 `iconraster`。
- 格式按仓库 `.clang-format`（LLVM、缩进 4、列宽 100）：`/Library/Developer/CommandLineTools/usr/bin/clang-format -i` 落实，手工对齐不作数。
- 唯一入口：

  ```cpp
  struct Mask { int w = 0, h = 0; std::vector<std::uint8_t> a; };  // 行主序覆盖率 0–255
  // markup = ICONS 表里的一段 SVG 片段；px = 16 栅格对应的输出边长；supersample = 每像素每边采样数
  bool RenderMarkup(std::string_view markup, float strokeWidth, int px, int supersample,
                    Mask& out, std::string& err);
  ```

- **参数校验**：`px` ∈ [1, 4096]、`supersample` ∈ [1, 16]、`strokeWidth` 有限且 ≥ 0（0 = 不描边）；越界 → `false` + `err`。
- **语义 = §3 的渲染语境**。元素：`polyline` `circle` `line` `path` `polygon` `rect`。未知元素、缺属性、属性值非数、未知 `fill` 取值 → `false` + `err`（前缀 `unsupported:` 或 `error:`），**不许画错**。
- `fill`：缺省不填；`currentColor` 填；`#1D1D1F` = **挖孔**（从已有覆盖率里减去——图集是白色形状染色，这个深色点只能是透明孔）。`stroke`：缺省 = 组描边；`stroke="none"` 不描。
- `path` 命令：必须支持 M m L l H h V v C c S s A a Z z，含隐式重复、SVG 数字文法（`-.6` `.5` `1e3`、逗号/空白/正负号分隔）、弧线标志按**单字符**解析（SVG 允许 `a1 1 0 011 1`）。Q q T t 可不实现，遇到必须报 `unsupported:`。x-axis-rotation：实现任意值，或对非零值报 `unsupported:`，二选一，报告里说明。
- 填充规则 nonzero（SVG 缺省）；开放子路径按闭合处理；`rx` 钳到短边一半。
- **算法路线（规定，保证测的是「迷你光栅化器」）**：曲线/弧先展平成折线 → 填充 = nonzero 环绕数（逐样本点）→ 描边 = 到折线距离 ≤ `strokeWidth`/2（自动得到圆头圆角）→ 覆盖率 = `supersample²` 超采样的盒式平均。展平精度：整圆 ≥ 96 段（弧按角度等比），三次贝塞尔按弦高 ≤ 0.05 输出像素细分或每段固定 ≥ 32 段。允许任意包围盒剔除 / 扫描线加速，不得改变结果判据。

### 4.2 导出 `tools/iconraster/export-icons.mjs`

- `node tools/iconraster/export-icons.mjs --out build/iconraster/icons.tsv`：`import` `ui.mjs`（ES 模块，顶层无副作用），按 `Object.keys` 顺序写 `key<TAB>片段`，无表头，LF。片段含制表符/换行或标签非自闭合 → stderr + rc=1。
- 向 stdout 打印**一行**普查（键按下面这行的顺序与拼法，主会话用它和 C++ 侧对账）：

  ```
  census keys=72 tags=192 circle=20 line=52 path=51 polygon=6 polyline=33 rect=30 fill:currentColor=23 fill:#1D1D1F=1 stroke:none=24 cmd:A=2 cmd:H=14 cmd:L=6 cmd:M=51 cmd:S=4 cmd:V=14 cmd:a=13 cmd:c=5 cmd:h=23 cmd:l=15 cmd:s=5 cmd:v=19 cmd:z=18
  ```

  命令直方图 = `d` 值里按首字母计数（两侧同法）。ICONS 若已变，以实测为准并在报告标出，不许改拼法去凑。

### 4.3 夹具 `tools/iconraster/spike.cpp`

- 依赖：标准库 + `iconraster.h` + `stb_image_write.h` / `stb_image.h`（实现宏在本 TU 定义）。只读 `<dir>/icons.tsv`，不直接读 `ui.mjs`，**不回退到任何写死的路径**。输出目录不存在就创建；`compare` 需要的掩膜由它自己重新渲染，不依赖 `render` 留下的中间文件。
- 格式与核心一样按仓库 `.clang-format`。
- **`spike selftest <dir>`**：跑 §4.4 的 16 个用例（sw=1.5、px=64、**ss=16**，面积与 bbox 都在这一份掩膜上量），写 `<dir>/selftest.csv`（name, expectedArea, actualArea, relErrPct, bboxExpected, bboxActual, pass）。面积 = Σalpha/255；墨迹 bbox = alpha ≥ 128 的像素范围。全过 rc=0，否则 rc=1。另打 §4.4 末尾的 `sampling-bias` 一行。
- **`spike render <dir>`**：读 `<dir>/icons.tsv`，全部键渲染（sw=1.5、ss=4），并做：
  - **任一键失败时，出图跳过该键，不得读取它的掩膜**（失败键的掩膜是空的）；只要有一键失败 rc=1。
  - 计时：全部键的光栅化总耗时，预热 1 次、取 5 次最小值，三组配置 (ss4, sw1.5) (ss8, sw1.5) (ss4, sw1.4)，毫秒。
  - 出图：`atlas.png`、`preview.png`、`preview16.png`（§4.6）；逐键写 `<dir>/ref-svg/<key>.svg`（参考模板）。
  - 出数：`<dir>/metrics.csv`（key, ok, err, inkPx, bbox, msSs4, msSs8, msSw14）—— 后三列是**逐键**耗时（可选；算不出就留空并在报告说明）。
  - stdout：C++ 侧普查行（§4.2 同款拼法）+ 摘要 `icons: ok=72 unsupported=0 error=0` + 三组总耗时。
- **`spike compare <dir>`**：只读 `<dir>/icons.tsv` 与 `<dir>/ref/<key>.svg.png`（qlmanage 产物），与自己的 ss=4、ss=8 结果逐键比：参考覆盖率 = PNG 的 R 通道（白线压黑底），`MAE = Σ|mine − ref| / 4096`（0–255 量纲，三位小数）。写 `<dir>/compare.csv`（key, maeSs4, maeSs8, maxAbsSs4）与 `compare.png`、`zoom.png`（§4.6）；stdout 打 `compare: refs=72 maeSs4 mean=… max=…(key) flagged(>4.0)=N`。参考图缺任一键或非 64×64 → rc=1。
- **`spike fuzz`**：把 §4.5 的输入逐个过 `RenderMarkup`，打印每条的真/假与 `err`；无 I/O。
- 无参数 → 用法写 stderr，rc=2；未知子命令 / 目录或文件读不到 → stderr 一行含路径，rc=1。

**参考 SVG 模板**（`currentColor` → `#ffffff`，其余原样）：

```xml
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64"><rect width="64" height="64" fill="#000000"/><g transform="scale(4)" fill="none" stroke="#ffffff" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round">片段</g></svg>
```

### 4.4 自检用例（期望值由主会话用数值积分核定；**在 ss=16 下评估**：面积 ±2%，bbox ±1 px）

| # | 名称 | markup | 期望面积 px² | 期望墨迹 bbox x / y | 考点 |
|---|---|---|---|---|---|
| 1 | rect8 | `<rect x="4" y="4" width="8" height="8" fill="currentColor" stroke="none"/>` | 1024.00 | 16..47 / 16..47 | rect 填充 |
| 2 | circleR4 | `<circle cx="8" cy="8" r="4" fill="currentColor" stroke="none"/>` | 804.25 | 16..47 / 16..47 | 圆填充 |
| 3 | roundRect | `<rect x="2" y="2" width="12" height="12" rx="2" fill="currentColor" stroke="none"/>` | 2249.06 | 8..55 / 8..55 | 圆角（12×12） |
| 4 | line | `<line x1="2" y1="8" x2="14" y2="8"/>` | 316.27 | 5..58 / 29..34 | 描边圆头 |
| 5 | ring | `<circle cx="8" cy="8" r="4"/>` | 603.19 | 13..50 / 13..50 | 描边圆环 |
| 6 | polyline90 | `<polyline points="2,8 8,2 14,8"/>` | 433.64 | 5..58 / 5..34 | 直角圆角连接 |
| 7 | halfDisc | `<path d="M2.5 11.5a5.5 5.5 0 1 1 11 0z" fill="currentColor" stroke="none"/>` | 760.27 | 10..53 / 24..45 | 相对弧 + 标志（须是上半圆；圆心 (8, 11.5)） |
| 8 | majorSeg | `<path d="M12.6 6.2A5 5 0 1 0 13 8.6z" fill="currentColor" stroke="none"/>` | 1252.73 | 12..52 / 12..52 | 绝对弧 + large-arc=1 sweep=0 |
| 9 | cubicLeaf | `<path d="M4 12C4 4 12 4 12 12z" fill="currentColor" stroke="none"/>` | 614.40 | 16..47 / 24..47 | 三次贝塞尔 |
| 10 | nonzero | `<path d="M2 2h8v8h-8zM6 6h8v8h-8z" fill="currentColor" stroke="none"/>` | 1792.00 | 8..55 / 8..55 | nonzero（evenodd 会得 1536） |
| 11 | triangle | `<polygon points="5,3 13,8 5,13" fill="currentColor" stroke="none"/>` | 640.00 | 20..51 / 12..51 | polygon |
| 12 | polylineSharp | `<polyline points="2,14 8,2 14,14"/>` | 664.48 | 5..58 / 5..58 | 锐角圆角连接 |
| 13 | implicitL | `<path d="M2 2 14 2 14 14 2 14z" fill="currentColor" stroke="none"/>` | 2304.00 | 8..55 / 8..55 | M 后隐式 lineto |
| 14 | HV | `<path d="M2 2H14V14H2z" fill="currentColor" stroke="none"/>` | 2304.00 | 8..55 / 8..55 | H / V |
| 15 | dotDecimal | `<path d="M2.5 2.5h11v11h-11z" fill="currentColor" stroke="none"/>` | 1936.00 | 10..53 / 10..53 | 前导点小数、负号作分隔 |
| 16 | lCompact | `<path d="M2 2h12v12h-12l.5-.5z" fill="currentColor" stroke="none"/>` | 2256.00 | 8..55 / 8..55 | `l` 紧跟 `.5-.5` |

实现与期望值不符时先怀疑实现；确信期望值有误，在报告里给出推导，**不许改期望值或容差去凑**。可以加用例，不可以删。

**为什么在 ss=16 下评估**（2026-11-30 回修第 1 轮订正）：ss=4 的规则网格盒式平均在 45° 长直边上有相干偏差——用例 6 实测 ss=4 为 −2.6%、ss=8 为 −1.2%、ss=16 为 −0.5%（回修第 1 轮另测过一次 ss=32 为 −0.2%），收敛到解析值。这是采样方式的性质，不是几何错误；自检要判的是几何，所以放到高超采样下判。`selftest` 另打一行 `sampling-bias polyline90: ss4=…% ss8=…% ss16=…%`，这行数据进 §9；三个值都走公开入口 `RenderMarkup`，**不绕过参数校验去够 ss=32**（接口上限就是 16，回修第 2 轮订正）。

### 4.5 鲁棒性输入（`fuzz`；要求：不崩、不挂，返回假时 `err` 非空；真/假本身不作要求，报告里逐条列出）

`""`、`" "`、`"<"`、`"<path"`、`"<path d=\"M\"/>"`、`"<foo/>"`、`"<rect/>"`、`"<circle r=\"abc\"/>"`、`"<path d=\"M1e30 1e30h1e30\"/>"`、`"<path d=\"MNaN NaN\"/>"`、`"<path d=\"M2 2a0 0 0 1 1 4 0\"/>"`（零半径弧：实现 SVG 的退化行为或报 unsupported 均可）、`"<circle cx=\"8\" cy=\"8\" r=\"-1\"/>"`、`"<rect x=\"2\" y=\"2\" width=\"-5\" height=\"0\"/>"`、`"<path d=\"M2 2c1 1 1 1 1 1\"/>"`、`"<path d=\"M1 1z\"/>"`、`"<path d=\"M8 8q1 1 2 2\"/>"`、`"<path d=\"M8 8t1 1\"/>"`、`"<path d=\"M1 1A1 1 0 0\"/>"`（弧参数不足）；API 层：`strokeWidth` = −1 / NaN / 0，`px` = 0 / −5 / 5000，`supersample` = 0 / 17。

### 4.6 输出图（全部 RGBA8 PNG）

- `atlas.png`：12 列 × 6 行、每格 64px、无间距，像素 (255,255,255,alpha)，行主序 = TSV 顺序。768×384。批④ 会上传的就是这个形态。
- `preview.png`：同布局，压在 `#29292C` 底上、墨色 `#D7DADD`（`lerp(bg, ink, alpha/255)`），格间距 8px、外边距 16px → 888×456。
- `preview16.png`：每格由 64 盒式下采样到 16（4×4 块平均后取整），同底同墨、格间距 8px、外边距 16px → 312×168。**编辑器里的实际显示尺度**。
- `compare.png`：每键一组 `[mine | ref | diff]` 各 64px，组内间隔 4px，组间 16px，每行 6 键，行间 8px，外边距 16px → 1312×888。mine / ref 同 `preview` 的底与墨（ref 覆盖率 = R 通道）；diff = `|mine − ref| × 4` 压黑底。
- `zoom.png`（P2）：`folder save undo gauge brush prefab rotate loop lockOpen transition branch eyeOff` 12 键，每键 `[mine | ref]` 4× 最近邻放大，3 键一行。

## 5. 命令（照抄）

```bash
cd /Users/ngcin/ZCodeProject/GameEngine/Lemon
mkdir -p build/iconraster
STB="$HOME/.cache/Lemon-CPM/stb/7f97"
# 1 导出
node tools/iconraster/export-icons.mjs --out build/iconraster/icons.tsv; echo "rc=$?"
# 2 编译（Release 口径）
clang++ -std=c++20 -O2 -Wall -Wextra -isystem "$STB" -I tools/iconraster \
  tools/iconraster/spike.cpp -o build/iconraster/spike > build/iconraster/compile-o2.log 2>&1; echo "rc=$?"
# 3 自检 / 渲染 / 参考 / 对照
build/iconraster/spike selftest build/iconraster; echo "rc=$?"
build/iconraster/spike render build/iconraster; echo "rc=$?"
mkdir -p build/iconraster/ref build/iconraster/asan build/iconraster/asan-mixed
cp build/iconraster/icons.tsv build/iconraster/asan/
qlmanage -t -s 64 -o build/iconraster/ref build/iconraster/ref-svg/*.svg > /dev/null 2>&1; echo "rc=$?"
build/iconraster/spike compare build/iconraster; echo "rc=$?"
# 4 鲁棒性（sanitizer 构建）
clang++ -std=c++20 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Wall -Wextra \
  -isystem "$STB" -I tools/iconraster tools/iconraster/spike.cpp -o build/iconraster/spike-asan \
  > build/iconraster/compile-asan.log 2>&1; echo "rc=$?"
build/iconraster/spike-asan fuzz; echo "rc=$?"
build/iconraster/spike-asan selftest build/iconraster/asan; echo "rc=$?"
build/iconraster/spike-asan render build/iconraster/asan; echo "rc=$?"
printf 'bad\t<path d="M2 2LL 4 4"/>\ngood\t<rect x="2" y="2" width="12" height="12" rx="2" fill="currentColor" stroke="none"/>\n' \
  > build/iconraster/asan-mixed/icons.tsv
build/iconraster/spike-asan render build/iconraster/asan-mixed; echo "rc=$?"   # 期望 rc=1（含失败键），且无 sanitizer 报告
# 5 行数与确定性
wc -l tools/iconraster/iconraster.h tools/iconraster/spike.cpp tools/iconraster/export-icons.mjs
shasum build/iconraster/atlas.png build/iconraster/preview.png; build/iconraster/spike render build/iconraster >/dev/null; shasum build/iconraster/atlas.png build/iconraster/preview.png
```

两份编译日志都必须是 0 字节。`spike` 无参数 → rc=2、`build/iconraster/spike render /nonexistent` → rc=1 且 stderr 含路径，也各跑一次记进报告。

## 6. 出口判据

**P0（不通过即回修）**

1. §5 两份编译 rc=0，日志 0 字节。
2. `selftest` rc=0：16/16 通过。
3. `render` rc=0：`icons: ok=72 unsupported=0 error=0`；`atlas.png` 768×384；**C++ 侧普查行与 node 侧逐字符相同**（且等于 §4.2 那行，除非 ICONS 已变）。
4. 两个负例：无参数 rc=2；`render /nonexistent` rc=1 且 stderr 含路径。
5. sanitizer：`fuzz`、`render`、混合失败键的 `render`（这一条期望 rc=1）在 ASan+UBSan 构建下输出里没有 sanitizer 报告；`selftest` 在该构建下同样 16/16。
6. 确定性：§5 末尾两次 `shasum` 四个值两两相同。
7. `git status --short` 对比开工前基线，自己造成的新增只有 `?? tools/iconraster/`（`build/` 已被 `.gitignore` 排除；批② 的条目漂移不算）。

**P1（不达标照实报告并标出，不凑；报告写明卡在哪）**

8. 耗时：72 键 @64px、ss=4、sw=1.5 的总光栅化时间 ≤ 100 ms。
9. 对照：`compare` rc=0、`refs=72`；`flagged(>4.0)=0`。`prefab` 的深色点在参考图里不是纯 0（R≈29），属已知偏差，不计入 flagged 时须在报告点名。
10. 核心行数：`iconraster.h` ≤ 450 行。
11. `preview16.png` 出图且 312×168。

**P2（预算紧先砍）**

12. `zoom.png`；`metrics.csv` 的逐键耗时列。

## 7. 报告与预算

- 报告照代理定义的六段；**同时全文写入 `build/iconraster/report.md`**。附：§5 每条命令的 rc 与 stdout/stderr 原文、`selftest.csv`、`compare.csv` 全表、三个文件的行数。
- 改动清单列出你写过的每一个文件（含 `build/` 下的）。
- §4.4 的出入、§4.1 的二选一（x-axis-rotation、Q/T）、`prefab` 深色点的处理，都在「出入与疑问」里写明。
- 预算：≤ 100 次调用 / 90 分钟。**按 P0 → P1 → P2 的顺序做**；接近上限就停，写部分报告并说明停在哪一级。
- 范围外发现（例如 ICONS 里某键在浏览器里的渲染与直觉不符、`qlmanage` 的行为异常）写进报告，不动手。

## 8. 主会话验收

1. `git status --short` 对比基线。
2. 复跑 §5（秒级，不碰 `build/mac`）。
3. 核 P0 全部、P1 各项。
4. 通读三个文件：算法路线与 §4.1 一致、无范围外改动、核心确实只用标准库。
5. 目检 `preview.png`、`preview16.png`、`compare.png`。
6. 通过 → 批文件 Status 改 done、§9 回填，提交（只含 `tools/iconraster/` 与本批文件）；不通过 → 消息回修，最多 2 轮，第 3 轮主会话接管。

## 9. 实测记录（验收后回填；取舍由用户拍板）

| 项 | 实测 | 备注 |
|---|---|---|
| 核心行数 `iconraster.h`（批⓪ 估 200–300） | 578 | `.clang-format` 格式化后；格式化前 513 |
| 夹具 / 导出脚本行数 | 813 / 65 | `spike.cpp` / `export-icons.mjs` |
| ICONS 覆盖 | 72 / 72 | 零 unsupported、零 error；两侧特性普查逐字符一致 |
| 自检 | 16 / 16 | ss=16 下评估；最大面积偏差 −0.54%（直角折线） |
| 参考差异 MAE（0–255，整幅平均） | ss=4：mean 0.435 / max 1.552；ss=8：mean 0.248 / max 1.526 | max 均为 `prefab`（深色点挖孔，参考图里不是纯 0）；无一超过 4.0 |
| 耗时：72 键 @64px | ss4 = 30–35 ms；ss8 = 97–113 ms；ss4·sw1.4 = 29–32 ms | 多次运行区间；预热后取 5 次最小值；本机 `-O2` 单线程 |
| 采样偏差（45° 长直边的面积） | ss4 −2.60%；ss8 −1.22%；ss16 −0.54% | 规则网格盒式平均的相干偏差；ss32 −0.20%（回修第 1 轮一次性测得） |
| sanitizer | 全净 | fuzz 26 条 + 混合失败键 + 主会话加测 10 条极端坐标输入；ASan + UBSan |
| 确定性 | 五张 PNG 哈希稳定 | 含重新渲染的参考图（`qlmanage` 也确定） |
| 目检（主会话） | 64px 全部成形；16px 可辨认；4× 对照形状一致 | 差别只在抗锯齿：WebKit 参考更平滑，自写版可见 4×4 超采样台阶 |

**批④ 要知道的事**（2026-11-30 验收）：

- 调用点描边宽有 1.2–2.2 七种、尺寸 12–36 → 单一 64px 图集不够，要么多变体烘焙、要么运行时按（键，描边宽）现算——后者可行：72 键 ss=4 约 30 ms，单键均值约 0.4 ms。
- `prefab` 的深色圆点（`fill="#1D1D1F"`）在染色图集里只能是透明孔，核心按挖孔处理。
- ss=4 在 45° 长直边上偏细约 2.6%（不可见）；在意的话换旋转网格 / 抖动采样，或用 ss=8（约 3 倍耗时）。
- 核心只实现 ICONS 用到的子集：Q/q/T/t、非零 x-axis-rotation、`fill="none"`、非 `none` 的 `stroke` 取值、未知属性、非自闭合元素一律报 `unsupported:`——批④ 若要接受外部 SVG，这几处先放宽。
- 行数：批⓪ 估 200–300，实测 578，差约 2 倍；多出来的是 SVG 数字文法、弧线端点转中心参数化、参数校验与错误信息。
- 实现与 §4.1 的二选一：x-axis-rotation 取「非零报 unsupported」（ICONS 全为 0）。

## 10. 关联

[M15.md](./M15.md) · [批⓪ 方案](./2026-11-29-b0-plan-and-schedule.md) §5 ④ · [icon-map.md](../../EditorUI/icon-map.md)（52 枚 ↔ 72 键）· [批③a](./2026-11-29-b3a-font-metrics-probe.md)（同一流程的首发）

> **迁移注记（M15 批④，2026-11-30）**：用户拍板「用自写光栅化器」；光栅化核心已从 `tools/iconraster/iconraster.h` 迁至 [`Editor/Tooling/IconRaster.h`](../../../Editor/Tooling/IconRaster.h)（生产代码，命名空间不变）；§5 编译命令的 `-I tools/iconraster` 改 `-I Editor/Tooling`、include 改 `"IconRaster.h"`（spike 已同步，本机重跑 84/84 通过）。批④ 批文件 = [2026-11-30-b4-icon-pipeline.md](./2026-11-30-b4-icon-pipeline.md)。
