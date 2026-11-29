#!/usr/bin/env node
// export-icons.mjs —— 从 docs/EditorUI/ui.mjs 的 ICONS 导出 TSV（key<TAB>片段，无表头，LF），
// 并向 stdout 打印一行特性普查（与 C++ 侧 spike.cpp 的 CensusLine 同法，供两侧对账）。零依赖。

import { writeFileSync } from 'node:fs';
import { ICONS } from '../../docs/EditorUI/ui.mjs';

const argv = process.argv.slice(2);
let out = null;
for (let i = 0; i < argv.length; ++i) {
  if (argv[i] === '--out') out = argv[i + 1] ?? null;
}
if (!out) {
  console.error('用法: node tools/iconraster/export-icons.mjs --out <file>');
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

writeFileSync(out, lines.join('\n') + '\n');

const parts = [`census keys=${keys.length}`, `tags=${tags}`];
for (const k of [...elem.keys()].sort()) parts.push(`${k}=${elem.get(k)}`);
for (const [k, v] of fill) parts.push(`fill:${k}=${v}`);
parts.push(`stroke:none=${strokeNone}`);
for (const k of [...cmd.keys()].sort()) parts.push(`cmd:${k}=${cmd.get(k)}`);
console.log(parts.join(' '));
