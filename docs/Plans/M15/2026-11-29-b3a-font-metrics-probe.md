# M15 批③a —— 字体度量探针（fontprobe，批③ 前置夹具）

Status: done 2026-11-29（与批① 并行；执行者 = `deepseek-implementer`，主会话派发与验收——一次过，0 轮回修；执行报告在 `build/fontprobe/report.md`，不入库）

> 依据：[批⓪ 方案](./2026-11-29-b0-plan-and-schedule.md) §5 ③「先出探针夹具：实测 PingFang SC 与系统 UI 字体的行高系数」· [ADR-030](../../ADR/ADR-030-EditorUI-v3-Design-Baseline.md) K2 / S2 / P1。本批只产出度量和工具，不改字体栈；字号 token 换算归批③。

## 1. 为什么单列、为什么现在做

- 它是批③ 的第一步，产出物是批③ 批文件的输入（§8 实测表）。
- 与批① 零文件交集，且**不进 `build/mac`**——批① 此刻在另一个窗口的同一工作树里进行（构建 + 编辑器回归）。本探针单文件、单独 `clang++` 编译到 `build/fontprobe/`。
- 作为子智能体流程的首发测试：任务小、判据全机器面、不需要开编辑器。

## 2. 范围（文件白名单）

| 类别 | 路径 | 说明 |
|---|---|---|
| 可写（新增，唯一入库文件） | `tools/fontprobe/fontprobe.cpp` | 不登记 `tools/CMakeLists.txt`（源码清单非 GLOB，不会被批① 的构建吞进去）；是否入 CMake 归批③ 定 |
| 可写（产物，不入库） | `build/fontprobe/` | 二进制、`metrics.csv`、`report.md` |
| 只读 | `~/.cache/Lemon-CPM/imgui/96dc/imstb_truetype.h` | ImGui 自带的 stb_truetype——编辑器实际用的那一份，度量必须同源 |
| 只读 | 系统字体文件 | 见 §4 清单 |

**禁止**：改任何现有文件；碰 `build/mac`；运行 cmake / ninja / ctest / `tools/gate.sh` / `tools/editor-regression.sh` / `tools/ci-daily.sh` / 任何 `bench-*`；启动 `lemon-editor` / `lemon-game`；改 `Editor/`、`Engine/`、`docs/`（报告与产物除外）、`AGENTS.md`、`WIP.md`。

**工作树基线不干净是预期内的**：开工时 `git status --short` 里有批① 的未提交改动（`Editor/Tooling/Theme.*`、`Editor/Panels/TilePalettePanel.cpp`、`Editor/Panels/AnimationPanel.cpp`、`tests/`、`docs/EditorUI/build-prototypes.mjs`、`docs/EditorUI/ui.mjs`、`docs/Plans/M15/`、`AGENTS.md`、`WIP.md`）。报告里的 `git status` 是**对比开工前基线**，不是要求干净；基线里的条目一个都不要动。

## 3. 规格

- **输入**：`fontprobe <字体文件>[:<face>] …`。带 face = 只测那一个 face；不带 = 枚举该文件全部 face（TTC 枚举到 `stbtt_GetFontOffsetForIndex` 报越界为止，判定方式照头文件约定）。
- **每个 face 的测量顺序**：读文件 → `stbtt_GetFontOffsetForIndex` → `stbtt_InitFont` → `stbtt_GetFontVMetrics` → 用 `stbtt_ScaleForMappingEmToPixels(info, 1.0f)` 反推 upem → 取名称。
- **输出**：CSV 写 stdout，表头固定一行：

  `path,face,family,style,upem,ascent,descent,lineGap,lineHeight,factor,emAtSize16`

  - `lineHeight = ascent − descent`；`factor = lineHeight / upem`（三位小数）；`emAtSize16 = 16 / factor`（两位小数）。
  - `family` / `style` 用 `stbtt_GetFontNameString`（platform 3）：family 取 name id 16，取不到回退 1；style 取 17，回退 2；仍取不到 = 空串，不算失败。字段含逗号或引号时按 CSV 规则加引号。
- **公式必须同源，不许改成含 lineGap**：ImGui 1.92 `imgui_draw.cpp:4731` 是 `ScaleFactor = stbtt_ScaleForPixelHeight(info, 1.0f)`（= 1 / (ascent − descent)），字形比例 = FontSize × ScaleFactor；lineGap 不参与（同文件 4765–4766 有 FIXME）。含义：FontSize（即行高）要拿到 N px 字面，须设为 `N × factor`。
- **错误**：文件读不到 / face 越界 / `stbtt_InitFont` 失败 → stderr 一行含文件名的可读信息，整体 rc=1；无参数 → 用法写 stderr，rc=2。
- **实现约束**：C++20，单文件，只用标准库 + `imstb_truetype.h`（`#define STBTT_STATIC` 后包含）；不引新依赖。

## 4. 编译与运行（照抄）

```bash
cd /Users/ngcin/ZCodeProject/GameEngine/Lemon
mkdir -p build/fontprobe
STB="$HOME/.cache/Lemon-CPM/imgui/96dc"
clang++ -std=c++20 -O1 -Wall -Wextra -isystem "$STB" \
  tools/fontprobe/fontprobe.cpp -o build/fontprobe/fontprobe
PF="$(find /System/Library/AssetsV2 -maxdepth 5 -name PingFang.ttc 2>/dev/null | head -1)"
build/fontprobe/fontprobe "/System/Library/Fonts/STHeiti Light.ttc" "$PF" \
  /System/Library/Fonts/SFNS.ttf /System/Library/Fonts/Helvetica.ttc \
  > build/fontprobe/metrics.csv; echo "rc=$?"
```

`-isystem` 是为了让头文件自身的告警不被报出来；编译器输出必须为空。`STHeiti Light.ttc` 有 55MB，整文件读进内存即可。

## 5. 出口判据（机器面）

1. §4 编译 rc=0，编译器输出为空。
2. §4 运行 rc=0；`metrics.csv` = 表头 + 全部 face 行，四个文件每个至少一行。
3. **两个期望值**（来自批⓪ 方案 §2 #4 的抽测）：
   - `STHeiti Light.ttc` face 0：`factor` ∈ [0.95, 1.05]（现状「行高 = 字高」）。
   - `PingFang.ttc` 中 `family` = `PingFang SC` 且 `style` = `Regular` 的 face：`factor` ∈ [1.35, 1.45]（「行高 ≈ 1.4× 字面」）。

   不在区间内：照实报告并在报告里标出，**不许改公式、容差或筛选条件去凑**。
4. **两个负例**：`build/fontprobe/fontprobe /nonexistent.ttf` → rc=1 且 stderr 含文件名；无参数 → rc=2。
5. `git status --short` 对比开工前基线，只多 `?? tools/fontprobe/`（`build/` 已被 `.gitignore` 排除）。

## 6. 报告与预算

- 报告照代理定义的六段；**同时全文写入 `build/fontprobe/report.md`**，`metrics.csv` 原样附在报告里。
- 预算：≤ 40 次调用 / 45 分钟。接近上限就停，写部分报告。
- 范围外发现（例如 ImGui 对 lineGap 的处理、某个 face 加载失败）写进报告，不动手。

## 7. 主会话验收

1. `git status --short` 对比开工前基线。
2. 复跑 §4 的编译与运行（秒级，不碰 `build/mac`）。
3. 核 §5 的两个期望值与两个负例。
4. 通读 `fontprobe.cpp`：公式与 §3 同源、无范围外改动。
5. 通过 → 批文件 Status 改 done、§8 回填实测值，提交（只含 `tools/fontprobe/` 与本批文件）；不通过 → 消息回修，最多 2 轮，第 3 轮主会话接管。

## 8. 实测记录（验收后回填）

批③ 据此定字号 token：字面 N px ↔ FontSize = `N × factor`（原型口径：主 16px、次级 13px）。

| 字体 | face | upem | ascent | descent | lineGap | factor | 字面 16px 的 FontSize | 字面 13px 的 FontSize |
|---|---|---|---|---|---|---|---|---|
| STHeiti Light（现状） | 0 | 1000 | 860 | -140 | 30 | 1.000 | 16.00 | 13.00 |
| PingFang SC Regular | 3 | 1000 | 1060 | -340 | 0 | 1.400 | 22.40 | 18.20 |
| SF（系统 UI，SFNS.ttf） | 0 | 2048 | 1980 | -432 | 0 | 1.178 | 18.84 | 15.31 |
| Helvetica | 0 | 2048 | 1577 | -471 | 0 | 1.000 | 16.00 | 13.00 |

回填说明（2026-11-29 验收；实测自 `build/fontprobe/metrics.csv`，FontSize 按未取整的 factor 计算）：

- `STHeiti Light.ttc` 有 2 个 face（0 = Heiti TC、1 = Heiti SC，度量相同）；`PingFang.ttc` 共 24 个 face，SC 六个字重的 factor 均为 1.400（Regular = face 3）。
- SFNS.ttf 的 family 名是 `System Font`。CSV 列 `emAtSize16` 是 Size = 16 时的字面 px（`16 / factor`，SF 为 13.59），与上表的 FontSize 互为倒数。
- Helvetica 的 family 在 platform 3 下取不到（name id 1 只在 platform 1），按 §3 留空；其 face 4/5 是另一套轮廓（upem 1000），factor 同为 1.000。
- lineGap 只有 STHeiti 非零（30），按 §3 不计入 factor。
- 实现与 §3 的两处出入（已验收通过）：① 单靠 `STBTT_STATIC` 不会展开实现，源码照 `imgui_draw.cpp:153–154` 同时定义了 `STB_TRUETYPE_IMPLEMENTATION`；② §3 未规定 name 记录的 encoding / language，实现取 platform 3 × encoding 1/10，en-US 优先、zh-CN 次之，并解码为 UTF-8。

## 9. 关联

[M15.md](./M15.md) · [批⓪ 方案](./2026-11-29-b0-plan-and-schedule.md) §5 ③ · [ADR-030](../../ADR/ADR-030-EditorUI-v3-Design-Baseline.md)（K2 / S2 / P1）· [批① 设计令牌](./2026-11-29-b1-design-tokens.md)（并行中，文件集不相交）
