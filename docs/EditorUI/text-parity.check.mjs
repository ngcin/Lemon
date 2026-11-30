#!/usr/bin/env node
// Lemon 编辑器 · 文案对照校验（零依赖；仓库根执行）
//
// 用法：
//   node docs/EditorUI/text-parity.check.mjs                    默认模式。读 docs/EditorUI/text-parity*.md
//                                                                与 Editor/Strings/{zh-CN,en}/*.json，做断言 (a)–(k)；
//                                                                任一不满足 → 红字 [FAIL] + 退出码 1；通过时打印各模块计数。
//   node docs/EditorUI/text-parity.check.mjs --stats            只打印各模块计数表（Markdown），供回填 text-parity.md。
//   node docs/EditorUI/text-parity.check.mjs --audit            审计模式。从 docs/EditorUI/*.mjs 源码里提取「界面位置」的
//                                                                字符串字面量（只读），与「现状文案 ∪ 目标文案」比对，列出对不上
//                                                                的字面量；含中文的与不含中文的各成一组。只报告，不改退出码。
//   node docs/EditorUI/text-parity.check.mjs --audit --strict   审计模式 + 含中文组非空时退出码 1。
//   可叠加：--all（审计模式列全；默认每组只列前 20 条）   --limit=N（改每组条数上限）
//
// 断言（默认模式）：
//   (a) 每个现有键恰被归类一次（保留 / 改文案 / 删除），且只出现在所属模块的段里
//   (b) 保留 / 改文案 / 删除段里的键必须存在于该模块 json（新增段除外）
//   (c) 每条「改文案」「新增」的目标 zh 与 en 都非空
//   (d) 新增键不与现有键或其它新增键重名，且沿用所在模块已有的前缀（display 还须挂在已有组件下）
//   (e) zh-CN 与 en 的键集合逐模块一致
//   (f) 评审扫出的重点键（见 KEY_KEYS）每条出现在「改文案」或「删除」
//   (g) 「现状 zh / en」两列与 json 逐字一致
//   (h) 占位符：目标里的 {n} 必须是现状已有的（trFmt 只填 {0}–{9}，多余实参忽略）；zh 与 en 目标的占位符集合一致
//   (i) text-parity.md 里的统计表与实际归类一致
//   (j) 目标文案里不得出现 ADR 编号、里程碑号、文档路径、章节号与内部流程用语
//   (k) 「改文案」行必须至少改了一种语言（否则应归保留）
//
// 对照文件的单元格约定：`\|` = 竖线，`\n` = 换行，`\\` = 反斜杠；单元格首尾各留一个空格作排版，
// 文案自带首尾空格时多写一个（如 `|  ⚠ …` / `… (空)  |`）。
import { readFileSync, readdirSync, existsSync } from 'node:fs';
import { dirname, join, basename } from 'node:path';
import { fileURLToPath } from 'node:url';

const HERE = dirname(fileURLToPath(import.meta.url));
const STRINGS = join(HERE, '..', '..', 'Editor', 'Strings');
const argv = process.argv.slice(2);
const flag = (n) => argv.includes(n);
const opt = (n, d) => { const a = argv.find((x) => x.startsWith(n + '=')); return a ? Number(a.slice(n.length + 1)) : d; };
const AUDIT = flag('--audit'), STRICT = flag('--strict'), STATS = flag('--stats'), ALL = flag('--all');
const LIMIT = opt('--limit', 20);
const COLOR = process.stdout.isTTY && !process.env.NO_COLOR;
const red = (s) => (COLOR ? `\x1b[31m${s}\x1b[0m` : s);
const yel = (s) => (COLOR ? `\x1b[33m${s}\x1b[0m` : s);
const dim = (s) => (COLOR ? `\x1b[2m${s}\x1b[0m` : s);

// 2026-11-28 评审扫出的「解释过多 / 内部术语外露」重点键（键名以 json 实际为准）
// M15 逐批落地：已应用并迁入「保留」的键从本清单移除（否则断言 (f) 必红）——批⑦ 去
// prof.hot_reload_fmt / prof.gc_hot；批⑧ 去 hier.make_prefab；批⑨ 去 insp.play_banner /
// insp.clip_none / insp.script_tooltip；批⑩ 去 anim.loop.tooltip / anim.save_all_missing；
// 批⑪ 去 animctrl.params.full_tooltip。
// status.info_fmt 已随批⑤ 退役（本清单保留，脚本按「不在 json」跳过）。
// 批⑫：全部 16 个重点键均已落地并迁入「保留」（包 about.line1_fmt / about.line3(删) /
// menu.assets_stat_fmt / assets.status.health_fmt / audio.retrigger / modal.script_not_ready_body）；
// status.info_fmt 随批⑤ 退役。清单保留空位 + 注释，后续新增评审重点键时再填。
const KEY_KEYS = [];
// (j) 目标文案黑名单：ADR / 里程碑号 / 文档路径 / 章节号 / 内部流程用语
const BANNED = [
  [/\bADR-\d+/i, 'ADR 编号'], [/(?<![A-Za-z0-9])M\d+(?:\.\d+)?(?![A-Za-z0-9])/, '里程碑号'],
  [/docs\//i, '文档路径'], [/§\s*\d/, '章节号'], [/Manual\s+\d/, '手册章节号'],
  [/请报障|修因|缓议|门禁/, '内部流程用语'], [/沙盒|黑板|体检红字|打点|悬空|Play World/, '内部术语'],
  [/roundtrip/i, '内部术语'],
];
const placeholders = (s) => new Set([...s.matchAll(/\{(\d+)\}/g)].map((m) => m[1]));

// ---------------------------------------------------------------- 语言包 --
function loadStrings() {
  const dir = join(STRINGS, 'zh-CN'), dirEn = join(STRINGS, 'en');
  if (!existsSync(dir) || !existsSync(dirEn)) {
    console.log(red(`[FAIL] 找不到语言包目录 ${STRINGS}/{zh-CN,en}`));
    process.exit(1);
  }
  const zhFiles = readdirSync(dir).filter((f) => f.endsWith('.json')).map((f) => f.replace(/\.json$/, '')).sort();
  const enFiles = readdirSync(dirEn).filter((f) => f.endsWith('.json')).map((f) => f.replace(/\.json$/, '')).sort();
  const mods = {};
  for (const m of new Set([...zhFiles, ...enFiles])) {
    const rd = (d) => (existsSync(join(d, m + '.json')) ? JSON.parse(readFileSync(join(d, m + '.json'), 'utf8')) : null);
    mods[m] = { zh: rd(dir), en: rd(dirEn) };
  }
  return { mods, zhFiles, enFiles };
}

// ---------------------------------------------------------------- 解析 md --
const unescapeCell = (s) => s.replace(/\\([\\|n])/g, (_, c) => (c === 'n' ? '\n' : c));
const unpad = (s) => { let t = s; if (t.startsWith(' ')) t = t.slice(1); if (t.endsWith(' ')) t = t.slice(0, -1); return t; };
const splitRow = (line) => {
  const t = line.trim();
  if (!t.startsWith('|') || !t.endsWith('|')) return null;
  return t.split(/(?<!\\)\|/).slice(1, -1).map((c) => unescapeCell(unpad(c)));
};
const CLASS_OF = { 保留: 'keep', 改文案: 'change', 删除: 'del', 新增: 'add' };

function parseParity(modNames) {
  const files = readdirSync(HERE).filter((f) => /^text-parity.*\.md$/.test(f))
    .sort((a, b) => (a === 'text-parity.md' ? -1 : b === 'text-parity.md' ? 1 : a.localeCompare(b)));
  const cls = {};    // key -> {cls, mod, file, line, cells}
  const adds = [];   // {key, mod, cells, file, line}
  const statsRows = [];
  const parseErrors = [];
  for (const f of files) {
    const lines = readFileSync(join(HERE, f), 'utf8').split('\n');
    let mod = null, sub = null, inStats = false;
    lines.forEach((line, i) => {
      const h2 = /^## (\S+)/.exec(line);
      if (h2) { mod = modNames.has(h2[1]) ? h2[1] : null; sub = null; inStats = false; return; }
      const h3 = /^### (保留|改文案|删除|新增|观察项)/.exec(line);
      if (h3) { sub = mod && CLASS_OF[h3[1]] ? CLASS_OF[h3[1]] : null; return; }
      if (/^\| 模块 \|/.test(line)) { inStats = true; return; }
      if (inStats) {
        if (/^\| \*\*合计\*\*/.test(line)) statsRows.push(line);
        else if (!line.trim().startsWith('|')) inStats = false;
        else if (!/^\|[-| ]+\|$/.test(line.trim())) statsRows.push(line);
        return;
      }
      if (!mod || !sub) return;
      if (sub === 'keep') {
        for (const m of line.matchAll(/`([^`]+)`/g)) {
          const k = m[1];
          if (cls[k]) parseErrors.push(`${f}:${i + 1} 键 ${k} 重复出现`);
          else cls[k] = { cls: 'keep', mod, file: f, line: i + 1, cells: null };
        }
        return;
      }
      const cells = splitRow(line);
      if (!cells) return;
      if (/^\|[-| ]+\|$/.test(line.trim())) return;
      const km = /^`([^`]+)`$/.exec(cells[0]);
      if (!km) return; // 表头或「（无）」占位行
      const want = sub === 'change' ? 6 : sub === 'del' ? 4 : 5;
      if (cells.length !== want) { parseErrors.push(`${f}:${i + 1} ${km[1]} 列数应为 ${want}，实际 ${cells.length}`); return; }
      const rec = { cls: sub, mod, file: f, line: i + 1, cells };
      if (sub === 'add') adds.push({ key: km[1], ...rec });
      else {
        if (cls[km[1]]) parseErrors.push(`${f}:${i + 1} 键 ${km[1]} 重复出现`);
        cls[km[1]] = rec;
      }
    });
  }
  return { files, cls, adds, statsRows, parseErrors };
}

// ---------------------------------------------------------------- 默认模式 --
function runDefault() {
  const { mods, zhFiles, enFiles } = loadStrings();
  const modNames = new Set(Object.keys(mods));
  const P = parseParity(modNames);
  const errors = [], warns = [];
  for (const e of P.parseErrors) errors.push(`解析：${e}`);
  for (const m of zhFiles) if (!enFiles.includes(m)) errors.push(`(e) zh-CN 有而 en 无模块文件：${m}`);
  for (const m of enFiles) if (!zhFiles.includes(m)) errors.push(`(e) en 有而 zh-CN 无模块文件：${m}`);

  const counts = {};    // mod -> {keep, change, del, add, total}
  let total = { keep: 0, change: 0, del: 0, add: 0, total: 0 };
  let pending = 0;
  const allExisting = new Set();
  for (const m of Object.keys(mods).sort()) {
    const { zh, en } = mods[m];
    const zhKeys = Object.keys(zh || {}), enKeys = Object.keys(en || {});
    const zhSet = new Set(zhKeys), enSet = new Set(enKeys);
    zhKeys.forEach((k) => allExisting.add(k));
    const c = counts[m] = { keep: 0, change: 0, del: 0, add: 0, total: zhKeys.length };
    // (e)
    for (const k of zhKeys) if (!enSet.has(k)) errors.push(`(e) ${m}: zh-CN 有 en 无：${k}`);
    for (const k of enKeys) if (!zhSet.has(k)) errors.push(`(e) ${m}: en 有 zh-CN 无：${k}`);
    // (a)(g)(h)(j)(k) 逐现有键
    for (const k of zhKeys) {
      const r = P.cls[k];
      if (!r) { errors.push(`(a) ${m}: 未归类：${k}`); continue; }
      if (r.cls === 'add') { errors.push(`(b) ${m}: ${k} 已存在于 json，不能放在「新增」段`); continue; }
      if (r.mod !== m) { errors.push(`(a) ${k} 属于模块 ${m}，却写在 ${P.files.includes(r.file) ? r.file : r.file}:${r.line} 的 ${r.mod} 段`); continue; }
      c[r.cls]++;
      if (r.cls === 'keep') continue;
      const [, czh, cen, tzh, ten, basis] = r.cells;
      // (g)
      if (czh !== zh[k]) errors.push(`(g) ${k} 现状 zh 与 json 不一致（${r.file}:${r.line}）`);
      if (cen !== en[k]) errors.push(`(g) ${k} 现状 en 与 json 不一致（${r.file}:${r.line}）`);
      if (r.cls === 'del') continue;
      // (c)
      if (!tzh.trim()) errors.push(`(c) ${k} 目标 zh 为空（${r.file}:${r.line}）`);
      if (!ten.trim()) errors.push(`(c) ${k} 目标 en 为空（${r.file}:${r.line}）`);
      // (k)
      if (tzh === zh[k] && ten === en[k]) errors.push(`(k) ${k} 目标与现状完全相同，应归「保留」（${r.file}:${r.line}）`);
      // (h)
      const pz = placeholders(zh[k]), pe = placeholders(en[k]), tz = placeholders(tzh), te = placeholders(ten);
      for (const p of tz) if (!pz.has(p)) errors.push(`(h) ${k} 目标 zh 用了现状没有的占位符 {${p}}`);
      for (const p of te) if (!pe.has(p)) errors.push(`(h) ${k} 目标 en 用了现状没有的占位符 {${p}}`);
      if ([...tz].sort().join() !== [...te].sort().join()) errors.push(`(h) ${k} 目标 zh 与 en 的占位符集合不一致`);
      for (const p of [...tz, ...te]) if (Number(p) > 9) errors.push(`(h) ${k} 占位符 {${p}} 超出 trFmt 支持的 {0}–{9}`);
      const dropped = [...pz].filter((p) => !tz.has(p));
      if (dropped.length) warns.push(`${k} 目标 zh 不再使用占位符 {${dropped.join('}{')}}（代码多传的实参会被忽略）`);
      if (/K4？/.test(basis) || /待裁决/.test(basis)) pending++;
      // (j)
      for (const [txt, lang] of [[tzh, 'zh'], [ten, 'en']])
        for (const [re, why] of BANNED) if (re.test(txt)) errors.push(`(j) ${k} 目标 ${lang} 含${why}：「${txt}」（${r.file}:${r.line}）`);
    }
    // (b) 写进了表里但 json 没有的键
    for (const [k, r] of Object.entries(P.cls)) if (r.mod === m && r.cls !== 'add' && !zhSet.has(k)) errors.push(`(b) ${m}: json 里没有键 ${k}（${r.file}:${r.line}）`);
    // (d) 新增
    const prefixes = new Set(zhKeys.map((k) => k.split('.')[0]));
    const displayTypes = m === 'display' ? new Set(zhKeys.map((k) => k.split('.')[1])) : null;
    const seen = new Set();
    for (const a of P.adds) {
      if (a.mod !== m) continue;
      c.add++;
      const [, tzh, ten, use] = a.cells;
      if (!tzh.trim()) errors.push(`(c) 新增 ${a.key} 目标 zh 为空（${a.file}:${a.line}）`);
      if (!ten.trim()) errors.push(`(c) 新增 ${a.key} 目标 en 为空（${a.file}:${a.line}）`);
      if (allExisting.has(a.key)) errors.push(`(d) 新增键 ${a.key} 与现有键重名`);
      if (seen.has(a.key)) errors.push(`(d) 新增键 ${a.key} 重复登记`);
      seen.add(a.key);
      const parts = a.key.split('.');
      if (!prefixes.has(parts[0])) errors.push(`(d) 新增键 ${a.key} 的前缀「${parts[0]}」不是模块 ${m} 的现有前缀`);
      else if (displayTypes && (!displayTypes.has(parts[1]) || parts.length !== 3))
        errors.push(`(d) display 新增键 ${a.key} 应为 display.<已有组件>.<字段>`);
      if (placeholders(tzh).size !== placeholders(ten).size || [...placeholders(tzh)].sort().join() !== [...placeholders(ten)].sort().join())
        errors.push(`(h) 新增 ${a.key} 目标 zh 与 en 的占位符集合不一致`);
      for (const [txt, lang] of [[tzh, 'zh'], [ten, 'en']])
        for (const [re, why] of BANNED) if (re.test(txt)) errors.push(`(j) 新增 ${a.key} 目标 ${lang} 含${why}：「${txt}」`);
      if (!use.trim()) warns.push(`新增 ${a.key} 的用途列为空`);
    }
  }
  for (const m of Object.values(counts)) for (const k of ['keep', 'change', 'del', 'add', 'total']) total[k] += m[k];

  // (f) 重点键
  let keyHit = 0, keyMissing = [];
  for (const k of KEY_KEYS) {
    if (!allExisting.has(k)) { keyMissing.push(k); continue; }
    const r = P.cls[k];
    if (r && (r.cls === 'change' || r.cls === 'del')) keyHit++;
    else errors.push(`(f) 重点键 ${k} 未出现在「改文案」或「删除」（现为${r ? '「' + r.cls + '」' : '未归类'}）`);
  }

  // (i) 统计表
  if (P.statsRows.length) {
    const want = Object.keys(counts).sort().map((m) => {
      const c = counts[m];
      let p = 0;
      for (const k of Object.keys(P.cls)) if (P.cls[k].mod === m && P.cls[k].cls === 'change' && /K4？|待裁决/.test(P.cls[k].cells[5])) p++;
      return [m, c.keep, c.change - p, p, c.del, c.add, c.total];
    });
    const got = P.statsRows.filter((l) => !/合计/.test(l)).map((l) => { const c = splitRow(l); return [c[0], ...c.slice(1).map(Number)]; });
    const gt = P.statsRows.find((l) => /合计/.test(l));
    const gtotal = gt ? [splitRow(gt)[0], ...splitRow(gt).slice(1).map(Number)] : null; // 首列（**合计**）原样保留，与 --stats 回填格式一致
    const sums = want.reduce((a, r) => a.map((v, i) => v + r[i + 1]), [0, 0, 0, 0, 0, 0]);
    const fmt = (r) => r.map((v, i) => (i ? String(v) : v)).join(' | ');
    if (want.length !== got.length) errors.push(`(i) 统计表行数 ${got.length} ≠ 模块数 ${want.length}`);
    for (const w of want) {
      const g = got.find((r) => r[0] === w[0]);
      if (!g) errors.push(`(i) 统计表缺模块 ${w[0]}`);
      else if (fmt(g) !== fmt(w)) errors.push(`(i) 统计表 ${w[0]} 行为「${fmt(g)}」，实际为「${fmt(w)}」（列：模块 保留 改明确 改待裁决 删 新增 现有键）`);
    }
    if (gtotal && fmt(gtotal) !== fmt(['**合计**', ...sums])) errors.push(`(i) 统计表合计行为「${fmt(gtotal)}」，实际为「${fmt(['**合计**', ...sums])}」`);
  } else errors.push('(i) text-parity.md 里找不到统计表（表头应以「| 模块 |」开头）');

  const modOrder = Object.keys(counts).sort();
  const tableRows = () => modOrder.map((m) => {
    const c = counts[m];
    let p = 0;
    for (const k of Object.keys(P.cls)) if (P.cls[k].mod === m && P.cls[k].cls === 'change' && /K4？|待裁决/.test(P.cls[k].cells[5])) p++;
    return `| ${m} | ${c.keep} | ${c.change - p} | ${p} | ${c.del} | ${c.add} | ${c.total} |`;
  });

  if (STATS) {
    console.log('| 模块 | 保留 | 改（明确） | 改（待裁决） | 删 | 新增 | 现有键 |');
    console.log('|---|---|---|---|---|---|---|');
    for (const r of tableRows()) console.log(r);
    const s = [0, 0, 0, 0, 0, 0];
    for (const m of modOrder) { const c = counts[m]; let p = 0; for (const k of Object.keys(P.cls)) if (P.cls[k].mod === m && P.cls[k].cls === 'change' && /K4？|待裁决/.test(P.cls[k].cells[5])) p++; const v = [c.keep, c.change - p, p, c.del, c.add, c.total]; v.forEach((x, i) => { s[i] += x; }); }
    console.log(`| **合计** | ${s[0]} | ${s[1]} | ${s[2]} | ${s[3]} | ${s[4]} | ${s[5]} |`);
    for (const e of errors) console.log(red(`[FAIL] ${e}`));
    process.exit(errors.length ? 1 : 0);
  }

  console.log(`语言包：${modOrder.length} 模块 × 2 语言，每语言 ${total.total} 键；对照文件 ${P.files.length} 个：${P.files.join(' · ')}`);
  if (errors.length) {
    for (const e of errors) console.log(red(`[FAIL] ${e}`));
    console.log(red(`[FAIL] 文案对照校验未通过：${errors.length} 项。`));
    process.exit(1);
  }
  console.log(`| 模块 | 保留 | 改（明确） | 改（待裁决） | 删 | 新增 | 现有键 |`);
  console.log('|---|---|---|---|---|---|---|');
  for (const r of tableRows()) console.log(r);
  const s = [0, 0, 0, 0, 0, 0];
  for (const m of modOrder) { const c = counts[m]; let p = 0; for (const k of Object.keys(P.cls)) if (P.cls[k].mod === m && P.cls[k].cls === 'change' && /K4？|待裁决/.test(P.cls[k].cells[5])) p++; const v = [c.keep, c.change - p, p, c.del, c.add, c.total]; v.forEach((x, i) => { s[i] += x; }); }
  console.log(`| **合计** | ${s[0]} | ${s[1]} | ${s[2]} | ${s[3]} | ${s[4]} | ${s[5]} |`);
  for (const w of warns) console.log(yel(`[WARN] ${w}`));
  for (const k of keyMissing) console.log(yel(`[信息] 重点键 ${k} 在 json 里不存在，已跳过`));
  console.log(`[ok] ${total.total} 键全部恰归一类（保留 ${total.keep} / 改 ${total.change} / 删 ${total.del}），新增 ${total.add}；` +
    `重点键 ${keyHit}/${KEY_KEYS.length - keyMissing.length} 有处置；待裁决 ${pending} 条。`);
  process.exit(0);
}

// ---------------------------------------------------------------- 审计模式 --
// 界面绘制函数：其参数里的字符串视为界面文案。说明页标注函数（标题 / 项目符号 / 图注）一律排除。
const UI_FUNCS = new Set(['text', 'field', 'button', 'check', 'chip', 'tag', 'emptyState', 'levelChip', 'kpi', 'fieldLabel', 'sectionLabel', 'menu', 'seg', 'numField', 'banner']);
const EXCLUDE_FUNCS = new Set(['pageTitle', 'heading', 'bullets', 'bulletsRight', 'panelLabel', 'termTable', 'sheet', 'icon', 'iconBtn', 'tw', 'fit']);
const PROP_CTX = /(?:[,{(\[]\s*|\?\?\s*)(label|hint|msg|title|emptyLabel|emptyHint|resultLabel|text)\s*:\s*$/;

function lex(src) {
  const n = src.length, sk = new Array(n);
  const lits = [];
  let i = 0, line = 1;
  const lastCode = () => { let j = i - 1; while (j >= 0 && sk[j] === ' ') j--; return j < 0 ? '' : sk[j]; };
  while (i < n) {
    const c = src[i];
    if (c === '\n') { sk[i] = '\n'; line++; i++; continue; }
    if (c === '/' && src[i + 1] === '/') { while (i < n && src[i] !== '\n') sk[i++] = ' '; continue; }
    if (c === '/' && src[i + 1] === '*') { sk[i] = sk[i + 1] = ' '; i += 2; while (i < n && !(src[i] === '*' && src[i + 1] === '/')) { if (src[i] === '\n') line++; sk[i++] = ' '; } if (i < n) { sk[i] = sk[i + 1] = ' '; i += 2; } continue; }
    if (c === '/' && '(,=:[!&|?{};'.includes(lastCode())) { // 正则字面量
      sk[i++] = ' '; let inCls = false;
      while (i < n && src[i] !== '/' || inCls) { if (src[i] === '\\') sk[i++] = ' '; else if (src[i] === '[') inCls = true; else if (src[i] === ']') inCls = false; else if (src[i] === '\n') break; sk[i++] = ' '; }
      if (src[i] === '/') sk[i++] = ' ';
      while (i < n && /[a-z]/i.test(src[i])) sk[i++] = ' ';
      continue;
    }
    if (c === "'" || c === '"') {
      const start = i, startLine = line; sk[i] = ' '; i++;
      let out = '';
      while (i < n && src[i] !== c && src[i] !== '\n') {
        if (src[i] === '\\') { const e = src[i + 1]; sk[i] = sk[i + 1] = ' '; out += e === 'n' ? '\n' : e === 't' ? '\t' : e; i += 2; }
        else { out += src[i]; sk[i++] = ' '; }
      }
      if (src[i] === c) { sk[i] = ' '; i++; } else if (src[i] === '\n') { sk[i] = '\n'; line++; i++; }
      lits.push({ cooked: out, start, end: i, line: startLine, tpl: false });
      continue;
    }
    if (c === '`') {
      const start = i, startLine = line; sk[i] = ' '; i++;
      let out = '';
      for (;;) {
        if (i >= n || src[i] === '`') { if (i < n) { sk[i] = ' '; i++; } break; }
        if (src[i] === '\\') { const e = src[i + 1]; sk[i] = sk[i + 1] = ' '; out += e === 'n' ? '\n' : e; i += 2; continue; }
        if (src[i] === '$' && src[i + 1] === '{') { // 模板孔：递归扫到配对的 }
          sk[i] = sk[i + 1] = ' '; i += 2; let depth = 1;
          const holeStart = i;
          while (i < n && depth > 0) {
            if (src[i] === '{') depth++;
            else if (src[i] === '}') { depth--; if (depth === 0) break; }
            i++;
          }
          inner(src.slice(holeStart, i), holeStart);
          if (src[i] === '}') { sk[i] = ' '; i++; }
          out += '\u0000';
          continue;
        }
        if (src[i] === '\n') line++;
        out += src[i]; sk[i++] = ' ';
      }
      lits.push({ cooked: out, start, end: i, line: startLine, tpl: true });
      continue;
    }
    sk[i] = c; i++;
  }
  // 在模板孔内部递归词法（孔里可能再有字符串 / 模板）
  function inner(s, base) {
    let j = 0;
    while (j < s.length) {
      const ch = s[j];
      if (ch === "'" || ch === '"' || ch === '`') {
        const q = ch, st = base + j; let o = ''; j++;
        while (j < s.length && s[j] !== q) {
          if (s[j] === '\\') { const e = s[j + 1]; sk[base + j] = sk[base + j + 1] = ' '; o += e === 'n' ? '\n' : e; j += 2; }
          else { o += s[j]; sk[base + j] = ' '; j++; }
        }
        if (j < s.length) { sk[base + j] = ' '; j++; }
        let ln = 1; for (let x = 0; x < st; x++) if (src[x] === '\n') ln++;
        lits.push({ cooked: o, start: st, end: base + j, line: ln, tpl: q === '`' });
        continue;
      }
      j++;
    }
  }
  return { sk: sk.join(''), lits: lits.sort((a, b) => a.start - b.start) };
}

function runAudit() {
  const { mods } = loadStrings();
  const modNames = new Set(Object.keys(mods));
  const P = parseParity(modNames);
  const known = new Set();
  for (const m of Object.values(mods)) for (const v of [m.zh, m.en]) if (v) for (const s of Object.values(v)) known.add(s);
  for (const r of Object.values(P.cls)) if (r.cells) for (const s of [r.cells[3], r.cells[4]]) if (s !== undefined) known.add(s);
  for (const a of P.adds) for (const s of [a.cells[1], a.cells[2]]) known.add(s);
  const samplesPath = join(HERE, 'text-parity.samples.txt');
  const samples = new Set();
  if (existsSync(samplesPath)) for (const l of readFileSync(samplesPath, 'utf8').split('\n')) { const t = l.trim(); if (t && !t.startsWith('#')) samples.add(t); }

  const files = readdirSync(HERE).filter((f) => f.endsWith('.mjs') && f !== basename(fileURLToPath(import.meta.url))).sort();
  const cjk = /[\u4e00-\u9fff]/;
  const groups = { zh: [], other: [] };
  let candidates = 0, matched = 0, whitelisted = 0;
  for (const f of files) {
    let lexed;
    try { lexed = lex(readFileSync(join(HERE, f), 'utf8')); } catch (e) { console.log(yel(`[audit] 解析失败 ${f}：${e.message}`)); continue; }
    const { sk, lits } = lexed;
    // 调用栈：每个字面量起点处的外层函数名
    const stackAt = new Map();
    { const st = []; let li = 0;
      for (let i = 0; i < sk.length && li < lits.length; i++) {
        while (li < lits.length && lits[li].start === i) { stackAt.set(lits[li].start, st.map((x) => x.name)); li++; }
        if (sk[i] === '(') { let j = i - 1; while (j >= 0 && sk[j] === ' ') j--; let e = j; while (j >= 0 && /[A-Za-z0-9_$]/.test(sk[j])) j--; st.push({ name: sk.slice(j + 1, e + 1) }); }
        else if (sk[i] === ')') st.pop();
      } }
    // L 文案表的范围
    let lRange = null;
    { const a = sk.indexOf('export const L = {'); if (a >= 0) { let d = 0, b = sk.indexOf('{', a); for (let i = b; i < sk.length; i++) { if (sk[i] === '{') d++; else if (sk[i] === '}') { d--; if (d === 0) { lRange = [a, i]; break; } } } } }
    const inRange = (p) => lRange && p >= lRange[0] && p <= lRange[1];
    for (const L of lits) {
      const stack = stackAt.get(L.start) || [];
      if (stack.some((s) => EXCLUDE_FUNCS.has(s))) continue;
      const before = sk.slice(Math.max(0, L.start - 40), L.start);
      const isProp = PROP_CTX.test(before);
      const inUi = stack.some((s) => UI_FUNCS.has(s));
      const inL = inRange(L.start);
      const isCjkLit = cjk.test(L.cooked);
      const annotationSheet = /build-prototypes/.test(f);
      if (!inUi && !isProp && !inL && !(isCjkLit && !annotationSheet)) continue;
      const chunks = L.tpl ? L.cooked.split('\u0000') : [L.cooked];
      for (let ch of chunks) {
        ch = ch.trim();
        if (ch.length < 2) continue;
        if (!cjk.test(ch)) {
          if (!/[A-Za-z]{3,}/.test(ch)) continue;
          if (/^[^A-Za-z]*$/.test(ch) || /^#?[0-9A-Fa-f]{3,8}$/.test(ch) || /^[\w./-]+\.(mjs|svg|png|ani|clip|controller|prefab|scene|tab|cs)$/.test(ch)) continue;
          if (/^(Ctrl|Shift|Alt|Cmd)\s*\+|^(F\d{1,2}|Del|Esc|Space|Enter|Tab|Ins|Home|End|PgUp|PgDn|Left|Right|Up|Down)$/.test(ch)) continue;
        }
        if (!/[A-Za-z]{3,}|[\u4e00-\u9fff]/.test(ch)) continue;
        candidates++;
        if (samples.has(ch)) { whitelisted++; continue; }
        if ([...known].some((k) => k === ch || k.includes(ch))) { matched++; continue; }
        const rec = { where: `${f}:${L.line}`, text: ch.length > 90 ? ch.slice(0, 88) + '…' : ch, ctx: stack.filter((s) => UI_FUNCS.has(s)).pop() || (inL ? 'L' : isProp ? '属性' : '常量') };
        (cjk.test(ch) ? groups.zh : groups.other).push(rec);
      }
    }
  }
  const show = (title, arr) => {
    console.log(`\n[audit] ${title}：${arr.length} 条`);
    const list = ALL ? arr : arr.slice(0, LIMIT);
    if (!arr.length) console.log('  （无）');
    for (const r of list) console.log(`  ${r.where.padEnd(26)} ${dim(`[${r.ctx}]`)}  ${r.text}`);
    if (!ALL && arr.length > LIMIT) console.log(`  …其余 ${arr.length - LIMIT} 条加 --all 列出`);
  };
  console.log(`[audit] 扫描 ${files.length} 个 .mjs：界面位置候选 ${candidates} 条 → 对上 ${matched}，白名单内 ${whitelisted}，对不上 ${groups.zh.length + groups.other.length}`);
  show('含中文、对不上的字面量（最可能是漏登记的界面文案）', groups.zh);
  show('不含中文、对不上的字面量（示例数据或英文术语）', groups.other);
  console.log(`\n[audit] 白名单：${existsSync(samplesPath) ? samples.size + ' 条' : '无 text-parity.samples.txt'}；对照表：${Object.keys(P.cls).length} 个现有键 + ${P.adds.length} 个新增键`);
  if (STRICT && groups.zh.length) { console.log(red(`[FAIL] --strict：含中文组非空（${groups.zh.length} 条）`)); process.exit(1); }
  process.exit(0);
}

if (AUDIT) runAudit(); else runDefault();
