#!/usr/bin/env node
// Lemon 引擎 — 整图瓦片集样例素材生成器（M14 批① D-①-7；ADR-029 D7 程序化兜底）
//
// 产出 Samples/Assets/sheet-grass/：
//   sheet-grass.png + .meta（64×64，4×4 格 × 16px；.meta importer 段 = 网格切片）
//   sheet-grass.tileset + .meta（整图瓦片集：16 瓦全指图集 + 标准布局地形 "grass"）
//   README.md（布局表/四角编码/圆角切割规则/体检口径/重生成命令/来源）
//
// 规则单源 = docs/Reports/2026-11-28-dual-grid-spike.md §2（圆角切割 + 描边口径）；
// .tileset 必须是引擎 SerializeTilesetJson 的规范形（键按字典序、缩进 2、每元素
// 一行）——单测 TestSheetGrassSampleAsset 以「序列化器输出 + \n == 文件原文」钉板。
//
// 用法：
//   node tools/gen-sheet-tileset.mjs          # 生成/覆盖 + 自检
//   node tools/gen-sheet-tileset.mjs --check  # 只校验产物逐字节一致 + 自检
// 零第三方依赖（Node 自带 zlib 写 PNG）。
import { mkdirSync, readFileSync, writeFileSync, existsSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { deflateSync } from "node:zlib";

const ROOT = join(dirname(fileURLToPath(import.meta.url)), "..");
const OUT_DIR = join(ROOT, "Samples/Assets/sheet-grass");
const CHECK = process.argv.includes("--check");

const T = 16; // 格边长
const COLS = 4, ROWS = 4; // 4×4 标准 16 瓦
const SS = 4; // 每轴超采样数（覆盖率 → alpha）
const W = COLS * T, H = ROWS * T;
const SHEET_GUID = "5ee7a1c4d2e30001"; // 非零填充段（避开 guid-lint R5）
const TILESET_GUID = "5ee7a1c4d2e3ff01";
const FILL = [60, 140, 60]; // 草地基色（autotile-ground 同色板）
const EDGE = [28, 72, 28]; // 描边色（同上）

// 标准 16 瓦布局：码 → [行, 列]（同 Engine/Assets/TilesetAsset.cpp StandardLayoutRC；
// 空瓦 (3,0) = 格 12、满瓦 (1,2) = 格 6）
const RC = [
  [3, 0], [3, 3], [2, 0], [2, 1], [0, 0], [2, 3], [3, 2], [1, 3],
  [3, 1], [1, 0], [0, 1], [2, 2], [0, 3], [0, 2], [1, 1], [1, 2],
];
// 地形 standard 表：tiles[code] = 行 × COLS + 列（标准表 = 该映射逐码求值）
const STANDARD_TILES = RC.map(([row, col]) => row * COLS + col);

// ---- 四角编码覆盖（spike §2 第 6 条；bit0 左上 / bit1 右上 / bit2 左下 / bit3 右下）----
function member(code, px, py) {
  const qx = px < 0.5 ? 0 : 1, qy = py < 0.5 ? 0 : 1; // 象限
  const bit = (code >> (qy * 2 + qx)) & 1; // 本象限
  const hBit = (code >> (qy * 2 + (1 - qx))) & 1; // 同行邻象限
  const vBit = (code >> ((1 - qy) * 2 + qx)) & 1; // 同列邻象限
  const u = Math.abs(px - 0.5) * 2, v = Math.abs(py - 0.5) * 2; // 0 = 瓦心 → 1 = 象限外侧角
  const inside = (1 - u) ** 2 + (1 - v) ** 2 <= 1; // 以象限外侧角为圆心、半径半格的圆盘
  if (bit) return hBit || vBit || inside; // 邻象限同置位 = 整象限；否则取圆盘（外角/对角）
  return hBit && vBit && !inside; // 两侧邻象限都置位 = 补角（圆外月牙，内角瓦）
}

// 码 → 格号正查表（按 RC 反解；格号 = 行 × COLS + 列）
const codeAtCell = new Uint8Array(COLS * ROWS);
for (let code = 0; code < 16; code++) codeAtCell[RC[code][0] * COLS + RC[code][1]] = code;

// 逐码逐像素覆盖率（SS×SS 子采样）→ alpha
const alphaOf = new Uint8Array(16 * T * T);
for (let code = 0; code < 16; code++)
  for (let ly = 0; ly < T; ly++)
    for (let lx = 0; lx < T; lx++) {
      let n = 0;
      for (let sy = 0; sy < SS; sy++)
        for (let sx = 0; sx < SS; sx++)
          if (member(code, (lx + (sx + 0.5) / SS) / T, (ly + (sy + 0.5) / SS) / T)) n++;
      alphaOf[code * T * T + ly * T + lx] = Math.round((255 * n) / (SS * SS));
    }

const clamp8 = (v) => Math.max(0, Math.min(255, v));

// ---- PNG（RGBA8，filter 0；CRC/chunk 写法照 tools/gen-autotile-assets.mjs）----
const CRC_TABLE = (() => {
  const t = new Uint32Array(256);
  for (let n = 0; n < 256; n++) {
    let c = n;
    for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
    t[n] = c >>> 0;
  }
  return t;
})();

function crc32(buf) {
  let c = 0xffffffff;
  for (const b of buf) c = CRC_TABLE[(c ^ b) & 0xff] ^ (c >>> 8);
  return (c ^ 0xffffffff) >>> 0;
}

function chunk(type, data) {
  const typeBuf = Buffer.from(type, "ascii");
  const out = Buffer.alloc(12 + data.length);
  out.writeUInt32BE(data.length, 0);
  typeBuf.copy(out, 4);
  data.copy(out, 8);
  out.writeUInt32BE(crc32(Buffer.concat([typeBuf, data])), 8 + data.length);
  return out;
}

function encodePng(width, height, rgba) {
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(width, 0);
  ihdr.writeUInt32BE(height, 4);
  ihdr[8] = 8; // bit depth
  ihdr[9] = 6; // RGBA
  ihdr[10] = 0;
  ihdr[11] = 0;
  ihdr[12] = 0;
  const stride = width * 4;
  const raw = Buffer.alloc((stride + 1) * height);
  for (let y = 0; y < height; y++) {
    raw[y * (stride + 1)] = 0;
    rgba.copy(raw, y * (stride + 1) + 1, y * stride, (y + 1) * stride);
  }
  return Buffer.concat([
    Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]),
    chunk("IHDR", ihdr),
    chunk("IDAT", deflateSync(raw, { level: 9 })),
    chunk("IEND", Buffer.alloc(0)),
  ]);
}

// ---- 整图合成：alpha 先定，再按「瓦内四邻」定描边 ----
const rgba = Buffer.alloc(W * H * 4);
for (let y = 0; y < H; y++)
  for (let x = 0; x < W; x++) {
    const code = codeAtCell[Math.floor(y / T) * COLS + Math.floor(x / T)];
    const lx = x % T, ly = y % T;
    const a = alphaOf[code * T * T + ly * T + lx];
    if (a === 0) continue; // 非成员 = (0,0,0,0)（Buffer 初始化即零）
    // 描边：瓦内四邻有非成员 → EDGE；出瓦界视为成员（拼图无缝，地图外缘无描边）
    let edge = false;
    if (lx > 0 && alphaOf[code * T * T + ly * T + (lx - 1)] === 0) edge = true;
    if (!edge && lx + 1 < T && alphaOf[code * T * T + ly * T + (lx + 1)] === 0) edge = true;
    if (!edge && ly > 0 && alphaOf[code * T * T + (ly - 1) * T + lx] === 0) edge = true;
    if (!edge && ly + 1 < T && alphaOf[code * T * T + (ly + 1) * T + lx] === 0) edge = true;
    const o = (y * W + x) * 4;
    if (edge) {
      rgba[o] = EDGE[0];
      rgba[o + 1] = EDGE[1];
      rgba[o + 2] = EDGE[2];
    } else {
      // 确定性散点（整图坐标哈希，禁 Math.random）
      let h = (x * 374761393 + y * 668265263) >>> 0;
      h = ((h ^ (h >>> 13)) * 1274126177) >>> 0;
      const d = (h % 25) - 12;
      rgba[o] = clamp8(FILL[0] + d);
      rgba[o + 1] = clamp8(FILL[1] + d);
      rgba[o + 2] = clamp8(FILL[2] + d);
    }
    rgba[o + 3] = a;
  }

// ---- 自检（生成与 --check 两种模式都跑；任一失败 = stderr + 退出 1）----
function alphaAtGrid(x, y) {
  return rgba[(y * W + x) * 4 + 3];
}

function selfCheck() {
  const fail = (msg) => {
    console.error(`FAIL ${msg}`);
    process.exit(1);
  };
  // 1. 码 0 格（第 3 行第 0 列）全透明
  {
    const [row, col] = RC[0];
    for (let y = 0; y < T; y++)
      for (let x = 0; x < T; x++)
        if (alphaAtGrid(col * T + x, row * T + y) !== 0)
          fail(`码 0 格非全透明: (${col * T + x},${row * T + y}) alpha=${alphaAtGrid(col * T + x, row * T + y)}`);
    console.log("PASS 码 0 格（第 3 行第 0 列）全透明（256 像素 alpha 全 0）");
  }
  // 2. 码 15 格（第 1 行第 2 列）全不透明
  {
    const [row, col] = RC[15];
    for (let y = 0; y < T; y++)
      for (let x = 0; x < T; x++)
        if (alphaAtGrid(col * T + x, row * T + y) !== 255)
          fail(`码 15 格非全不透明: (${col * T + x},${row * T + y}) alpha=${alphaAtGrid(col * T + x, row * T + y)}`);
    console.log("PASS 码 15 格（第 1 行第 2 列）全不透明（256 像素 alpha 全 255）");
  }
  // 3. 孤立单格拼合：8/4/2/1 四瓦按 [[8,4],[2,1]] 拼成 2T×2T——四个四分之一圆
  //    在画布中心拼成实心圆（面积 ≈ 0.785·T²·255，圆心 3px 内无空腔）
  {
    const layout = [[8, 4], [2, 1]];
    const side = 2 * T;
    const canvas = new Uint8Array(side * side);
    let sum = 0;
    for (let ty = 0; ty < 2; ty++)
      for (let tx = 0; tx < 2; tx++) {
        const code = layout[ty][tx];
        for (let ly = 0; ly < T; ly++)
          for (let lx = 0; lx < T; lx++) {
            const a = alphaOf[code * T * T + ly * T + lx];
            canvas[(ty * T + ly) * side + tx * T + lx] = a;
            sum += a;
          }
      }
    const expect = 0.785 * T * T * 255;
    const tol = expect * 0.015;
    if (Math.abs(sum - expect) > tol)
      fail(`孤立单格拼合面积 ${sum} 超出期望 ${expect.toFixed(1)} ±1.5%（${tol.toFixed(1)}）`);
    let cavity = 0;
    for (let y = 0; y < side; y++)
      for (let x = 0; x < side; x++) {
        const dx = x + 0.5 - T, dy = y + 0.5 - T;
        if (dx * dx + dy * dy <= 9 && canvas[y * side + x] !== 255) cavity++;
      }
    if (cavity) fail(`孤立单格拼合圆心 3px 内有空腔像素 ${cavity} 个`);
    console.log(
      `PASS 孤立单格拼合（8/4/2/1）= 实心圆（alpha 和 ${sum}，期望 ${expect.toFixed(1)} ±1.5%；圆心 3px 内无空腔）`,
    );
  }
}

selfCheck();

// ---- 产物 ----
const png = encodePng(W, H, rgba);
const layoutTable = RC.map(
  ([row, col], code) => `| ${code} | ${row} | ${col} | ${row * COLS + col} |`,
).join("\n");

const tileset = {
  cell: [T, T],
  name: "sheet-grass",
  schemaVersion: 1,
  sheet: { sprite: SHEET_GUID },
  terrains: [
    {
      blocking: false,
      id: 1,
      level: 0,
      name: "grass",
      tiles: STANDARD_TILES,
    },
  ],
  tiles: Array.from({ length: 16 }, () => ({ group: 0, solid: false, sprite: SHEET_GUID })),
};

const files = new Map();
files.set("sheet-grass.png", png);
files.set(
  "sheet-grass.png.meta",
  JSON.stringify({
    guid: SHEET_GUID,
    type: "sprite",
    hash: 0,
    importedAt: 0,
    importer: { slice: "grid", cell: [T, T], frames: [COLS, ROWS] },
  }) + "\n",
);
files.set("sheet-grass.tileset", JSON.stringify(tileset, null, 2) + "\n");
files.set(
  "sheet-grass.tileset.meta",
  JSON.stringify({ guid: TILESET_GUID, type: "tileset", hash: 0, importedAt: 0 }) + "\n",
);
files.set(
  "README.md",
  `# sheet-grass —— 整图瓦片集样例（M14 批① D-①-7）

**生成物，勿手改**：重生成 = \`node tools/gen-sheet-tileset.mjs\`（幂等校验 = \`--check\`）。
来源 = Lemon 程序化生成（first-party，无第三方授权义务）；圆角观感复刻
\`docs/Reports/2026-11-28-dual-grid-spike.md\` §2 的圆角风格。

## 布局（4×4 格 × 16px，整图 64×64 RGBA8）

- \`sheet-grass.tileset\` 的 16 瓦全指图集 \`sheet-grass.png\`（\`sheet.sprite\` = 图集 guid），
  瓦 i ≡ 图集第 i 格（行优先）；描边/纹理由生成器逐像素合成。
- 码 → (行, 列)（TileMapDual 'Standard'；同 \`StandardLayoutRC\`）：空瓦 (3,0) = 格 12、
  满瓦 (1,2) = 格 6。

| 码 | 行 | 列 | 格 |
|---|---|---|---|
${layoutTable}

## 四角编码

- bit0 = 左上、bit1 = 右上、bit2 = 左下、bit3 = 右下；位 = 1 表示该角所在象限有地形。
- 形态：0 空 / 15 满；3、5、10、12 = 半边实心；7、11、13、14 = 三象限实心 + 第四象限
  月牙（内角补角）；1、2、4、8 = 四分之一圆盘（外角）；6、9 = 两个对角四分之一圆盘。

## 圆角切割与描边口径

- 每象限按 4×4 超采样取覆盖率作 alpha：以象限外侧角为圆心、半径半格的圆盘内 = 成员；
  邻象限同置位 = 整象限（边/内角/满瓦）；未置位 + 两侧邻象限都置位 = 圆外月牙
  （内角补角）。
- 成员像素的**瓦内**四邻有非成员 → 描边色（1px）；**出瓦界视为成员**——拼图无缝，
  地图外缘无描边。
- 填充 = 草地基色 + 整图坐标哈希散点（纵 ±12，确定性，无 RNG）。

## 体检口径

- 空瓦格（码 0）全透明、满瓦格（码 15）全不透明——即 \`CheckStandardLayout\` 的
  \`emptyClear\` / \`fullOpaque\` 两项；不满足 = 新建瓦片集不自动识别标准布局。
- 生成器内置三条自检（两种模式都跑）：码 0 格全 0、码 15 格全 255、孤立单格拼合 =
  实心圆（alpha 和 ≈ 0.785·T²·255，圆心 3px 内无空腔）。

## 重生成与校验

\`\`\`bash
node tools/gen-sheet-tileset.mjs          # 生成/覆盖 + 自检
node tools/gen-sheet-tileset.mjs --check  # 逐字节比对（改产物不改生成器会被抓）
\`\`\`

回归步 \`sheet-sample-regen\` 跑 \`--check\`；\`sheet-grass.tileset\` 另由单测
\`TestSheetGrassSampleAsset\` 钉「C++ \`SerializeTilesetJson\` 输出 + \\n == 文件原文」。
`,
);

// ---- 写出/校验 ----
if (!CHECK) mkdirSync(OUT_DIR, { recursive: true });
let differ = 0;
for (const [name, content] of files) {
  const path = join(OUT_DIR, name);
  const data = typeof content === "string" ? Buffer.from(content, "utf8") : content;
  if (CHECK) {
    if (!existsSync(path)) {
      console.error(`MISSING ${name}`);
      differ++;
      continue;
    }
    if (!readFileSync(path).equals(data)) {
      console.error(`DIFF ${name}`);
      differ++;
    }
  } else {
    writeFileSync(path, data);
  }
}
if (CHECK) {
  if (differ) {
    console.error(`sheet-tileset-assets: ${differ} 个文件不一致（重跑生成器）`);
    process.exit(1);
  }
  console.log(`sheet-tileset-assets: OK（${files.size} 个产物逐字节一致）`);
} else {
  console.log(`sheet-tileset-assets: 生成 ${files.size} 个文件 → ${OUT_DIR}`);
}
