#!/usr/bin/env node
// Lemon 引擎 — 自动瓦片 47 变体样例素材生成器（M9 批③ T7；ADR-021 S1/D10 程序化兜底）
//
// 产出 Samples/Assets/autotile-ground/：
//   v00.png..v46.png + .meta（47 个 32×32 变体，GUID 段 6a47…，确定性）
//   empty.png + .meta（48 号透明空瓦；tileset "empty":47——批④ 擦除落点）
//   autotile-ground.tileset + .meta（tiles 按 canonical 升序；maskToTile 256 表）
//   README.md（位序/规则/重生成命令/来源）
//
// 规则单源 = 引擎 Engine/ECS/AutotileRule.cpp（本脚本是资产侧的镜像；产物由引擎单测
// ParseTilesetJson + 47 PNG 在场断言防锈）。位序：bit0 N / 1 NE / 2 E / 3 SE /
// 4 S / 5 SW / 6 W / 7 NW；角落位仅当相邻两边均在时有效 → 256 掩码压缩为 47 类。
//
// 用法：
//   node tools/gen-autotile-assets.mjs          # 生成/覆盖
//   node tools/gen-autotile-assets.mjs --check  # 只校验产物与生成结果逐字节一致
// 零第三方依赖（Node 自带 zlib 写 PNG）。
import { createHash } from "node:crypto";
import { mkdirSync, readFileSync, writeFileSync, existsSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { deflateSync } from "node:zlib";

const ROOT = join(dirname(fileURLToPath(import.meta.url)), "..");
const OUT_DIR = join(ROOT, "Samples/Assets/autotile-ground");
const CHECK = process.argv.includes("--check");

const SIZE = 32;
const BORDER = 6;
const FILL = [60, 140, 60, 255];
const EDGE = [28, 72, 28, 255];

const N = 1 << 0, NE = 1 << 1, E = 1 << 2, SE = 1 << 3;
const S = 1 << 4, SW = 1 << 5, W = 1 << 6, NW = 1 << 7;
const EDGES = N | E | S | W;

function canonical(mask) {
  const edges = mask & EDGES;
  let out = edges;
  if ((edges & (N | E)) === (N | E)) out |= mask & NE;
  if ((edges & (E | S)) === (E | S)) out |= mask & SE;
  if ((edges & (S | W)) === (S | W)) out |= mask & SW;
  if ((edges & (W | N)) === (W | N)) out |= mask & NW;
  return out;
}

const CANONICAL = [];
for (let m = 0; m < 256; m++) if (canonical(m) === m) CANONICAL.push(m);
if (CANONICAL.length !== 47) throw new Error(`canonical count ${CANONICAL.length} != 47`);

const table = new Uint32Array(256);
for (let m = 0; m < 256; m++) table[m] = CANONICAL.indexOf(canonical(m));

// ---- PNG（RGBA8，filter 0） ----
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

function renderTile(mask) {
  const px = Buffer.alloc(SIZE * SIZE * 4);
  const put = (x, y, c) => {
    const o = (y * SIZE + x) * 4;
    px[o] = c[0];
    px[o + 1] = c[1];
    px[o + 2] = c[2];
    px[o + 3] = c[3];
  };
  for (let y = 0; y < SIZE; y++) for (let x = 0; x < SIZE; x++) put(x, y, FILL);
  const top = (mask & N) === 0, bottom = (mask & S) === 0;
  const left = (mask & W) === 0, right = (mask & E) === 0;
  for (let y = 0; y < SIZE; y++)
    for (let x = 0; x < SIZE; x++) {
      const border = (top && y < BORDER) || (bottom && y >= SIZE - BORDER) ||
                     (left && x < BORDER) || (right && x >= SIZE - BORDER);
      if (border) put(x, y, EDGE);
    }
  // 内角缺口：两边均连通但对角缺失 → 角落小方块（掩码位未置）
  const notch = { [NE]: !(mask & NE), [SE]: !(mask & SE), [SW]: !(mask & SW), [NW]: !(mask & NW) };
  const cornerDirs = [
    [NE, (x, y) => x >= SIZE - BORDER && y < BORDER],
    [SE, (x, y) => x >= SIZE - BORDER && y >= SIZE - BORDER],
    [SW, (x, y) => x < BORDER && y >= SIZE - BORDER],
    [NW, (x, y) => x < BORDER && y < BORDER],
  ];
  for (const [bit, inCorner] of cornerDirs) {
    if (!notch[bit]) continue;
    const nOk = bit === NE || bit === NW ? (mask & N) !== 0 : (mask & S) !== 0;
    const eOk = bit === NE || bit === SE ? (mask & E) !== 0 : (mask & W) !== 0;
    if (!nOk || !eOk) continue; // 角落位无效时边描边已覆盖
    for (let y = 0; y < SIZE; y++)
      for (let x = 0; x < SIZE; x++) if (inCorner(x, y)) put(x, y, EDGE);
  }
  return encodePng(SIZE, SIZE, px);
}

// ---- 产物 ----
const tileGuid = (i) => "6a470000000000" + (i + 1).toString(16).padStart(2, "0");
const EMPTY_GUID = "6a47000000000030"; // 48 号空瓦（批④：擦除落点）
const TILESET_GUID = "6a47ffffffffffff";
const files = new Map();
let distinct = new Set();
for (let i = 0; i < CANONICAL.length; i++) {
  const png = renderTile(CANONICAL[i]);
  distinct.add(createHash("sha1").update(png).digest("hex"));
  files.set(`v${String(i).padStart(2, "0")}.png`, png);
  files.set(
    `v${String(i).padStart(2, "0")}.png.meta`,
    JSON.stringify({ guid: tileGuid(i), type: "sprite", hash: 0, importedAt: 0 }) + "\n",
  );
}
if (distinct.size !== 47) throw new Error(`variant images not distinct: ${distinct.size}/47`);
// 批④：透明空瓦（全 0 RGBA；solid=true = 空白格阻挡行走）
const emptyPng = encodePng(SIZE, SIZE, Buffer.alloc(SIZE * SIZE * 4));
if (distinct.has(createHash("sha1").update(emptyPng).digest("hex")))
  throw new Error("empty tile collides with a variant image");
files.set("empty.png", emptyPng);
files.set(
  "empty.png.meta",
  JSON.stringify({ guid: EMPTY_GUID, type: "sprite", hash: 0, importedAt: 0 }) + "\n",
);

const tileset = {
  schemaVersion: 1,
  name: "autotile-ground",
  cell: [SIZE, SIZE],
  tiles: [
    ...CANONICAL.map((_, i) => ({ sprite: tileGuid(i), solid: false, group: 1 })),
    { sprite: EMPTY_GUID, solid: true, group: 0 },
  ],
  empty: CANONICAL.length,
  autotile: { group: 1, maskToTile: Array.from(table) },
};
files.set("autotile-ground.tileset", JSON.stringify(tileset, null, 2) + "\n");
files.set(
  "autotile-ground.tileset.meta",
  JSON.stringify({ guid: TILESET_GUID, type: "tileset", hash: 0, importedAt: 0 }) + "\n",
);
files.set(
  "README.md",
  `# autotile-ground —— 自动瓦片 47 变体 + 空瓦样例（M9 批③/④）

**生成物，勿手改**：重生成 = \`node tools/gen-autotile-assets.mjs\`（幂等校验 = \`--check\`）。
来源 = Lemon 程序化生成（first-party，无第三方授权义务）；ADR-021 D10 程序化兜底。

## 规则

- 8 位邻居掩码：bit0 N / bit1 NE / bit2 E / bit3 SE / bit4 S / bit5 SW / bit6 W / bit7 NW；
  位=1 表示该邻居与当前格**同组**（group 1）。
- 角落位仅当相邻两边位均在时有效（NE⇒N&E、SE⇒E&S、SW⇒S&W、NW⇒W&N）；
  256 掩码据此压缩为 **47 等价类**（D-③a）。
- 图外邻居 = 不连通（边界格选边界变体，D-③b）。
- \`v00.png\`–\`v46.png\` 按 canonical 掩码升序编号；\`autotile-ground.tileset\` 的
  \`maskToTile[256]\` 指向对应变体瓦。47 个变体瓦 group 1、solid false（地面样例）。
- **48 号 \`empty.png\`** = 透明空瓦（solid true、group 0）；\`.tileset\` 的
  \`"empty": 47\` 让编辑器擦除工具有明确落点（M9 批④ D-④g）。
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
    console.error(`autotile-assets: ${differ} 个文件不一致（重跑生成器）`);
    process.exit(1);
  }
  console.log(`autotile-assets: OK（${files.size} 个产物逐字节一致）`);
} else {
  console.log(`autotile-assets: 生成 ${files.size} 个文件 → ${OUT_DIR}`);
}
