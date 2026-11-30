#!/usr/bin/env node
// export-icons.mjs —— 从 docs/EditorUI/ui.mjs 的 ICONS 导出：
//   --out <file>     TSV（key<TAB>片段，无表头，LF；spike 夹具用）
//   --header <file>  C++ 标记表（Editor/Tooling/IconMarkup.gen.h；编辑器生产用）
// 并向 stdout 打印一行特性普查（与 C++ 侧 spike.cpp 的 CensusLine 同法，供两侧对账）。零依赖。

import { writeFileSync } from 'node:fs';
import { ICONS } from '../../docs/EditorUI/ui.mjs';

const argv = process.argv.slice(2);
let out = null;
let header = null;
for (let i = 0; i < argv.length; ++i) {
  if (argv[i] === '--out') out = argv[i + 1] ?? null;
  else if (argv[i] === '--header') header = argv[i + 1] ?? null;
}
if (!out && !header) {
  console.error('用法: node tools/iconraster/export-icons.mjs [--out <file>] [--header <file>]');
  process.exit(2);
}

const CMD_CHARS = 'MmLlHhVvCcSsQqTtAaZz';
const keys = Object.keys(ICONS);
const elem = new Map();
const fill = new Map(); // 首见顺序
const cmd = new Map();
let tags = 0;
let strokeNone = 0;
const lines = [];

for (const key of keys) {
  const frag = ICONS[key];
  if (typeof frag !== 'string') {
    console.error(`error: ${key} 的值不是字符串`);
    process.exit(1);
  }
  if (/[\t\n\r]/.test(frag)) {
    console.error(`error: ${key} 片段含制表符或换行`);
    process.exit(1);
  }
  if (!/^(?: *<[A-Za-z][^>]*\/>)* *$/.test(frag)) {
    console.error(`error: ${key} 片段含非自闭合标签`);
    process.exit(1);
  }
  for (const tag of frag.match(/<[A-Za-z][^>]*\/>/g) ?? []) {
    const name = /^<([A-Za-z][A-Za-z-]*)/.exec(tag)[1];
    ++tags;
    elem.set(name, (elem.get(name) ?? 0) + 1);
    const attr = (k) => {
      const m = new RegExp(`\\b${k}="([^"]*)"`).exec(tag);
      return m ? m[1] : null;
    };
    const f = attr('fill');
    if (f !== null) fill.set(f, (fill.get(f) ?? 0) + 1);
    if (attr('stroke') === 'none') ++strokeNone;
    const d = attr('d');
    if (d !== null) for (const ch of d) if (CMD_CHARS.includes(ch)) cmd.set(ch, (cmd.get(ch) ?? 0) + 1);
  }
  lines.push(`${key}\t${frag}`);
}

if (out) writeFileSync(out, lines.join('\n') + '\n');
if (header) {
  const esc = (s) => s.replace(/\)icn"/g, ')icn_"'); // 片段不含该序列；防御性口径
  const rows = keys.map((k) => `    {"${k}", R"icn(${esc(ICONS[k])})icn"},`);
  writeFileSync(
    header,
    `// 由 tools/iconraster/export-icons.mjs 生成，勿手改。\n` +
      `// 源：docs/EditorUI/ui.mjs ICONS（16 栅格自闭合片段；key 顺序 = 对象定义序）。\n` +
      `// 重生成：node tools/iconraster/export-icons.mjs --header Editor/Tooling/IconMarkup.gen.h\n` +
      `#pragma once\n\n` +
      `namespace lemon::editor {\n\n` +
      `struct IconMarkupEntry {\n    const char* key;\n    const char* svg;\n};\n\n` +
      `inline constexpr IconMarkupEntry kIconMarkupTable[] = {\n` +
      rows.join('\n') +
      `\n};\n` +
      `inline constexpr int kIconMarkupCount = ${keys.length};\n\n` +
      `} // namespace lemon::editor\n`,
  );
}

const parts = [`census keys=${keys.length}`, `tags=${tags}`];
for (const k of [...elem.keys()].sort()) parts.push(`${k}=${elem.get(k)}`);
for (const [k, v] of fill) parts.push(`fill:${k}=${v}`);
parts.push(`stroke:none=${strokeNone}`);
for (const k of [...cmd.keys()].sort()) parts.push(`cmd:${k}=${cmd.get(k)}`);
console.log(parts.join(' '));
