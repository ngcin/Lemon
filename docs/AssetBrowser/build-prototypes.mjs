#!/usr/bin/env node
// Lemon 编辑器 · 资源面板 / 文件对话框重设计 —— SVG 原型生成器（零依赖，仅设计稿用）。
// 用法（仓库根执行）：node docs/AssetBrowser/build-prototypes.mjs
// 产物：prototype-panel.svg（资源面板）· prototype-file-dialog.svg（文件对话框）
// 配色 = Editor/Tooling/Theme.h 令牌换算的 0–255 十六进制（主题改动时同步这里）；
// 字号 = 编辑器现行全局 16px（唯一字号）+ 13px 次级信息（拟新增，见方案 D13）。
import { writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const here = dirname(fileURLToPath(import.meta.url));

// ---------- 主题令牌（Theme.h） ----------
const T = {
  bgDeep: '#1D1D1F', bgMid: '#29292C', bgHover: '#353639', bgActive: '#414145',
  popup: '#1C1C1E', border: '#39393D', accent: '#4C92D9', accentDim: '#354D66',
  selRow: '#263D56', text: '#D7DADD', textDim: '#838588', textBright: '#F2F4F6',
  error: '#EF5858', warn: '#EFC858', ok: '#8AD591', stop: '#AD3D36',
  titleBg: '#161618', menuBg: '#212124', tabOn: '#2C2C2F', tabOff: '#18191B', tableHead: '#242427',
  // 原型页专用（非主题）
  page: '#0F0F11', pageText: '#C9CED4', pageDim: '#7E858E',
};
const FONT = "-apple-system,'PingFang SC','Helvetica Neue','Microsoft YaHei',sans-serif";

// ---------- 基础绘制 ----------
let buf = [];
let clipSeq = 0;
const push = (s) => buf.push(s);
const G = (x, y, fn) => push(`<g transform="translate(${x} ${y})">\n${capture(fn)}\n</g>`);
function capture(fn) { const prev = buf; buf = []; fn(); const s = buf.join('\n'); buf = prev; return s; }
// 区域裁剪 = 实现里的 ImGui 子窗口（滚动区）；浮层画在裁剪之外
function clipped(x, y, w, h, fn) {
  const id = `clip${++clipSeq}`;
  push(`<clipPath id="${id}"><rect x="${n(x)}" y="${n(y)}" width="${n(w)}" height="${n(h)}"/></clipPath><g clip-path="url(#${id})">`);
  fn();
  push('</g>');
}
const n = (v) => Math.round(v * 100) / 100;
const esc = (s) => String(s).replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;');

function rect(x, y, w, h, o = {}) {
  let a = `x="${n(x)}" y="${n(y)}" width="${n(w)}" height="${n(h)}"`;
  if (o.r) a += ` rx="${o.r}"`;
  a += o.fill ? ` fill="${o.fill}"` : ' fill="none"';
  if (o.stroke) a += ` stroke="${o.stroke}" stroke-width="${o.sw ?? 1}"`;
  if (o.op != null) a += ` opacity="${o.op}"`;
  push(`<rect ${a}/>`);
}
function line(x1, y1, x2, y2, o = {}) {
  push(`<line x1="${n(x1)}" y1="${n(y1)}" x2="${n(x2)}" y2="${n(y2)}" stroke="${o.stroke ?? T.border}" stroke-width="${o.sw ?? 1}"${o.op != null ? ` opacity="${o.op}"` : ''}/>`);
}
function text(x, y, s, o = {}) {
  push(`<text x="${n(x)}" y="${n(y)}" font-size="${o.size ?? 16}" fill="${o.fill ?? T.text}"${o.anchor ? ` text-anchor="${o.anchor}"` : ''}${o.weight ? ` font-weight="${o.weight}"` : ''}${o.op != null ? ` opacity="${o.op}"` : ''}>${esc(s)}</text>`);
}
// 文本宽度估算（排版定位用）：CJK 全角 = 1em，拉丁字母按 PingFang 比例
function tw(s, size = 16) {
  let w = 0;
  for (const ch of s) {
    if (ch.codePointAt(0) >= 0x2E80) w += size;
    else if (/[ .,:;'`|!]/.test(ch)) w += size * 0.29;
    else if (/[A-Z]/.test(ch)) w += size * 0.65;
    else if (/[a-z]/.test(ch)) w += size * 0.55;
    else if (/[0-9]/.test(ch)) w += size * 0.59;
    else w += size * 0.5;
  }
  return w;
}
function fit(s, maxW, size = 16) {
  if (tw(s, size) <= maxW) return s;
  let out = s;
  while (out.length && tw(out + '…', size) > maxW) out = out.slice(0, -1);
  return out + '…';
}

// ---------- 图标（16×16 网格；对应实现期自绘图集的新增枚举） ----------
const ICONS = {
  sidebar: '<rect x="2" y="3" width="12" height="10" rx="1.5"/><line x1="6.5" y1="3" x2="6.5" y2="13"/>',
  back: '<polyline points="9.5,3.5 5,8 9.5,12.5"/>',
  fwd: '<polyline points="6.5,3.5 11,8 6.5,12.5"/>',
  up: '<line x1="8" y1="13" x2="8" y2="3.5"/><polyline points="4,7.5 8,3.5 12,7.5"/>',
  chevR: '<polyline points="6,4 10,8 6,12"/>',
  chevD: '<polyline points="4,6 8,10 12,6"/>',
  folder: '<path d="M2 4.5h4l1.6 1.8H14v6.7a1 1 0 0 1-1 1H3a1 1 0 0 1-1-1z"/>',
  folderOpen: '<path d="M2 12.5V4.5h4l1.6 1.8H13v2.2"/><path d="M2 12.5l2.3-4.2h10.4l-2.3 4.2z"/>',
  grid: '<rect x="2.5" y="2.5" width="4.6" height="4.6" rx="0.8"/><rect x="8.9" y="2.5" width="4.6" height="4.6" rx="0.8"/><rect x="2.5" y="8.9" width="4.6" height="4.6" rx="0.8"/><rect x="8.9" y="8.9" width="4.6" height="4.6" rx="0.8"/>',
  list: '<line x1="5.5" y1="4" x2="14" y2="4"/><line x1="5.5" y1="8" x2="14" y2="8"/><line x1="5.5" y1="12" x2="14" y2="12"/><circle cx="2.6" cy="4" r="0.9" fill="currentColor" stroke="none"/><circle cx="2.6" cy="8" r="0.9" fill="currentColor" stroke="none"/><circle cx="2.6" cy="12" r="0.9" fill="currentColor" stroke="none"/>',
  search: '<circle cx="7" cy="7" r="4.2"/><line x1="10.2" y1="10.2" x2="14" y2="14"/>',
  plus: '<line x1="8" y1="3.5" x2="8" y2="12.5"/><line x1="3.5" y1="8" x2="12.5" y2="8"/>',
  import: '<line x1="8" y1="2.5" x2="8" y2="9.5"/><polyline points="5,6.8 8,9.8 11,6.8"/><polyline points="2.5,10.5 2.5,13.5 13.5,13.5 13.5,10.5"/>',
  refresh: '<path d="M13.2 8a5.2 5.2 0 1 1-1.6-3.75"/><polyline points="12.6,1.2 12.6,4.6 9.2,4.6"/>',
  star: '<polygon points="8,2.2 9.9,6.1 14.3,6.6 11.1,9.7 12,14 8,11.9 4,14 4.9,9.7 1.7,6.6 6.1,6.1"/>',
  starFill: '<polygon points="8,2.2 9.9,6.1 14.3,6.6 11.1,9.7 12,14 8,11.9 4,14 4.9,9.7 1.7,6.6 6.1,6.1" fill="currentColor" stroke="none"/>',
  newFolder: '<path d="M2 4.5h4l1.6 1.8H13v2.2"/><path d="M2 12.5V4.5"/><path d="M2 12.5h6"/><line x1="12" y1="9.5" x2="12" y2="14.5"/><line x1="9.5" y1="12" x2="14.5" y2="12"/>',
  eye: '<path d="M1.8 8s2.3-4.2 6.2-4.2S14.2 8 14.2 8s-2.3 4.2-6.2 4.2S1.8 8 1.8 8z"/><circle cx="8" cy="8" r="1.9"/>',
  funnel: '<polygon points="2,3.5 14,3.5 9.3,8.6 9.3,13 6.7,11.5 6.7,8.6"/>',
  sort: '<line x1="3" y1="4" x2="13" y2="4"/><line x1="3" y1="8" x2="10.5" y2="8"/><line x1="3" y1="12" x2="8" y2="12"/>',
  clock: '<circle cx="8" cy="8" r="5.6"/><polyline points="8,4.8 8,8 10.4,9.4"/>',
  home: '<path d="M2.5 7.5 8 2.8l5.5 4.7"/><path d="M4 6.8v6.4h8V6.8"/>',
  box: '<path d="M8 2 14 5v6l-6 3-6-3V5z"/><path d="M2 5l6 3 6-3"/><line x1="8" y1="8" x2="8" y2="14"/>',
  file: '<path d="M4 2h5.5L13 5.5V14H4z"/><polyline points="9.5,2 9.5,5.5 13,5.5"/>',
  scene: '<path d="M8 2 14 5.5 8 9 2 5.5z"/><polyline points="2,8.5 8,12 14,8.5"/><polyline points="2,11.5 8,15 14,11.5"/>',
  script: '<path d="M4 2h5.5L13 5.5V14H4z"/><polyline points="9.5,2 9.5,5.5 13,5.5"/><polyline points="7,8 5.5,10 7,12"/><polyline points="9.5,8 11,10 9.5,12"/>',
  audio: '<path d="M3 6.5v3h2.5L9 12.5v-9L5.5 6.5z"/><path d="M11 6a3 3 0 0 1 0 4"/>',
  close: '<line x1="4.5" y1="4.5" x2="11.5" y2="11.5"/><line x1="11.5" y1="4.5" x2="4.5" y2="11.5"/>',
  check: '<polyline points="3.5,8.5 6.5,11.5 12.5,4.5"/>',
  pencil: '<path d="M10.3 3.2l2.5 2.5-7.6 7.6-3 .5.5-3z"/>',
  trash: '<line x1="3" y1="4.5" x2="13" y2="4.5"/><path d="M6 4.5V3h4v1.5"/><path d="M4.5 4.5 5.3 14h5.4l.8-9.5"/>',
  prefab: '<path d="M8 2 14 5v6l-6 3-6-3V5z"/><path d="M2 5l6 3 6-3"/><line x1="8" y1="8" x2="8" y2="14"/>',
  table: '<rect x="2.5" y="2.5" width="11" height="11" rx="1"/><line x1="2.5" y1="6.2" x2="13.5" y2="6.2"/><line x1="2.5" y1="9.8" x2="13.5" y2="9.8"/><line x1="7" y1="2.5" x2="7" y2="13.5"/>',
  animset: '<rect x="2" y="4" width="12" height="8" rx="1"/><line x1="5" y1="4" x2="5" y2="12"/><line x1="11" y1="4" x2="11" y2="12"/>',
  controller: '<circle cx="4" cy="4.5" r="1.8"/><circle cx="12" cy="4.5" r="1.8"/><circle cx="8" cy="12" r="1.8"/><line x1="5.8" y1="4.5" x2="10.2" y2="4.5"/><line x1="4.9" y1="6.1" x2="7.2" y2="10.4"/><line x1="11.1" y1="6.1" x2="8.8" y2="10.4"/>',
  clip: '<rect x="2.5" y="3" width="11" height="10" rx="1.5"/><polygon points="6.5,5.8 10.6,8 6.5,10.2" fill="currentColor" stroke="none"/>',
  tileset: '<rect x="2.5" y="2.5" width="4.8" height="4.8" rx="0.8" fill="currentColor" stroke="none"/><rect x="8.7" y="2.5" width="4.8" height="4.8" rx="0.8"/><rect x="2.5" y="8.7" width="4.8" height="4.8" rx="0.8"/><rect x="8.7" y="8.7" width="4.8" height="4.8" rx="0.8" fill="currentColor" stroke="none"/>',
  font: '<polyline points="4,13 8,3 12,13"/><line x1="5.8" y1="9.5" x2="10.2" y2="9.5"/>',
  rml: '<polyline points="5.5,4.5 2,8 5.5,11.5"/><polyline points="10.5,4.5 14,8 10.5,11.5"/>',
  rcss: '<rect x="2.5" y="2.5" width="11" height="4.5" rx="1"/><path d="M5.5 7v2.5h5V7"/><rect x="7" y="9.5" width="2" height="4" rx="0.6"/>',
  cursor: '<path d="M4 2l8 7-4.2.6 2.4 4.4-1.8 1-2.4-4.5L3.5 13z" fill="currentColor" stroke="none"/>',
};
function icon(name, x, y, size, color = T.text, sw = 1.5, op = 1) {
  push(`<g transform="translate(${n(x)} ${n(y)}) scale(${n(size / 16)})" color="${color}" opacity="${op}"><g fill="none" stroke="currentColor" stroke-width="${n((sw * 16) / size)}" stroke-linecap="round" stroke-linejoin="round">${ICONS[name]}</g></g>`);
}
function caret(x, y, color) { push(`<path d="M${n(x)} ${n(y - 2.5)}h8l-4 5z" fill="${color}"/>`); }

// ---------- 控件 ----------
function button(x, y, label, o = {}) {
  const size = o.size ?? 16, h = o.h ?? 26, padX = o.padX ?? 10;
  const iw = o.icon ? 22 : 0;
  const w = o.w ?? padX * 2 + iw + tw(label, size) + (o.caret ? 16 : 0);
  const bx = o.right != null ? o.right - w : x;
  const col = o.disabled ? T.textDim : (o.color ?? T.text);
  rect(bx, y, w, h, { fill: o.fill ?? T.bgMid, r: 3 });
  let cx = bx + padX;
  if (o.icon) { icon(o.icon, cx, y + (h - 16) / 2, 16, col, 1.5, o.disabled ? 0.5 : 1); cx += iw; }
  text(cx, y + h / 2 + size * 0.36, label, { size, fill: col, op: o.disabled ? 0.8 : undefined });
  if (o.caret) caret(bx + w - padX - 8, y + h / 2, col);
  return w;
}
function iconBtn(x, y, name, o = {}) {
  const on = !!o.on;
  if (on || o.hover) rect(x, y, 24, 24, { fill: on ? T.accentDim : T.bgHover, r: 3 });
  icon(name, x + 4, y + 4, 16, o.disabled ? T.textDim : (on ? T.textBright : (o.color ?? T.text)), 1.5, o.disabled ? 0.45 : 1);
  return 24;
}
function field(x, y, w, label, o = {}) {
  const h = o.h ?? 26, size = o.size ?? 16;
  rect(x, y, w, h, { fill: o.fill ?? T.bgMid, r: 3, stroke: o.stroke, sw: o.sw ?? 1 });
  let tx = x + 8;
  if (o.icon) { icon(o.icon, x + 8, y + (h - 16) / 2, 16, T.textDim, 1.5); tx = x + 30; }
  const room = x + w - 8 - tx - (o.clear ? 22 : 0);
  if (o.clip) { // 长文本按输入框裁剪（实现里输入框自身滚动）
    const id = `clip${++clipSeq}`;
    push(`<clipPath id="${id}"><rect x="${n(tx)}" y="${n(y)}" width="${n(room)}" height="${h}"/></clipPath><g clip-path="url(#${id})">`);
    text(tx, y + h / 2 + size * 0.36, label, { size, fill: o.color ?? T.text });
    push('</g>');
  } else text(tx, y + h / 2 + size * 0.36, fit(label, room, size), { size, fill: o.color ?? (o.hint ? T.textDim : T.text) });
  if (o.clear) icon('close', x + w - 22, y + (h - 16) / 2, 16, T.textDim, 1.5);
  if (o.focused && !o.clip) line(tx + tw(label, size) + 2, y + 5, tx + tw(label, size) + 2, y + h - 5, { stroke: T.textBright, sw: 1.2 });
}
function badge(x, y, num) {
  push(`<circle cx="${x}" cy="${y}" r="11" fill="${T.accent}"/>`);
  text(x, y + 5, String(num), { anchor: 'middle', size: 13, fill: '#FFFFFF', weight: 700 });
}
function callout(bx, by, num, tx, ty) {
  line(bx + (tx > bx ? 10 : -10), by + (ty > by ? 8 : -8), tx, ty, { stroke: T.accent, sw: 1, op: 0.7 });
  badge(bx, by, num);
}
function tag(x, y, label, fill = T.accentDim, col = T.textBright) {
  const w = tw(label, 13) + 14;
  rect(x, y - 14, w, 21, { fill, r: 10.5 });
  text(x + 7, y + 1, label, { size: 13, fill: col });
  return w;
}
function heading(y, title, sub) {
  text(40, y, title, { size: 22, fill: T.textBright, weight: 700 });
  if (sub) text(40, y + 26, sub, { size: 14, fill: T.pageDim });
}
function sheet(w, h, inner, title) {
  return `<svg xmlns="http://www.w3.org/2000/svg" width="${w}" height="${Math.round(h)}" viewBox="0 0 ${w} ${Math.round(h)}" font-family="${FONT}">\n<title>${esc(title)}</title>\n<rect width="${w}" height="${Math.round(h)}" fill="${T.page}"/>\n${inner}\n</svg>\n`;
}

// ---------- 像素缩略图素材（示意精灵；12×12 字符画 → 4px 格） ----------
const PAL = { H: '#4A3123', S: '#F0C69A', K: '#1B1B1F', R: '#D9583F', D: '#30435F', B: '#6B4A2B', W: '#FFFFFF', Y: '#F2C94C', y: '#C9962A', X: '#1A1A1D', L: '#C9CED4', C: '#6FD3E0', E: '#E0453A', V: '#8E6FD0', G: '#6FBF4A', g: '#3F8A2E' };
const PIX = {
  idle: ['............', '...HHHHHH...', '..HHHHHHHH..', '..HSSSSSSH..', '..HSKSSKSS..', '...SSSSSS...', '....SSSS....', '..RRRRRRRR..', '.SRRRRRRRRS.', '.SRRRRRRRRS.', '...DD..DD...', '...BB..BB...'],
  run: ['............', '...HHHHHH...', '..HHHHHHHH..', '..HSSSSSSH..', '..HSSKSSKS..', '...SSSSSS...', '..RRRRRRRR..', '..SRRRRRRS..', '...RRRRRR...', '..DD....DD..', '.BB......BB.', '............'],
  jump: ['............', '.S..HHHH..S.', '.SS.HHHH.SS.', '..HHSSSSHH..', '...SKSSKS...', '....SSSS....', '..RRRRRRRR..', '..RRRRRRRR..', '...RRRRRR...', '...DD..DD...', '...BB..BB...', '............'],
  attack: ['..........WW', '...HHHHHH.WW', '..HHHHHHHHWW', '..HSSSSSSH.W', '..HSKSSKSSSW', '...SSSSSS...', '..RRRRRRRR..', '..RRRRRRRR..', '...RRRRRR...', '...DD..DD...', '...BB..BB...', '............'],
  hurt: ['............', '....HHHHHH..', '...HHHHHHHH.', '...HSSSSSSH.', '...HSSKSSKS.', '....SSSSSS..', '...RRRRRRR..', '..RRRRRRRRS.', '...RRRRRR...', '..DD...DD...', '..BB...BB...', '............'],
  dash: ['............', '....HHHHHH..', '...HHHHHHHH.', '...HSKSSKSS.', '....SSSSSS..', '..RRRRRRRR..', '.SRRRRRRRRS.', '..RRRRRRRR..', '...DD.DD....', '..BB...BB...', '............', '............'],
  fall: ['............', '............', '...HHHHHH...', '..HHHHHHHH..', '..HSSSSSSH..', '..HSKSSKSS..', '..SRRRRRRS..', '..RRRRRRRR..', '...RRRRRR...', '...DD..DD...', '...BB..BB...', '............'],
  dead: ['............', '............', '............', '............', '............', '............', '............', '..BBBB.DD...', '...DD.RRRR..', '..RRRRRRHH..', '..SSSSHHHH..', '...SKSS.....'],
  shadow: ['............', '............', '............', '............', '............', '............', '............', '............', '....XXXX....', '..XXXXXXXX..', '.XXXXXXXXXX.', '..XXXXXXXX..'],
  spark: ['............', '............', '.....YY.....', '....YYYY....', '...YYWWYY...', '.YYYYWWYYYY.', '.YYWWWWWWYY.', '.YYYYWWYYYY.', '...YYWWYY...', '....YYYY....', '.....YY.....', '............'],
  dust: ['............', '............', '............', '...LL...L...', '..LLLL.LLL..', '.LLLLL.LLLL.', '.LLLLL.LLL..', '..LLL...L...', '............', '............', '............', '............'],
  trail: ['............', '............', '............', '....CCCCCC..', '...CCCCCCC..', '...CCCCCC...', '...CCCCC....', '....CCC.....', '............', '............', '............', '............'],
  ring: ['............', '....CCCC....', '..CC....CC..', '.CC......CC.', '.C........C.', '.C........C.', '.CC......CC.', '..CC....CC..', '....CCCC....', '............', '............', '............'],
  icon: ['..HHHHHHHH..', '.HHHHHHHHHH.', '.HHSSSSSSHH.', '.HSSSSSSSSH.', '.HSKSSSSKSS.', '.HSSSSSSSSS.', '..SSSKKSSS..', '..SSSSSSSS..', '...SSSSSS...', '..RRRRRRRR..', '.RRRRRRRRRR.', '.RRRRRRRRRR.'],
  banner: ['............', '.EEEEEEEEEE.', '.EEEEYYEEEE.', '.EEEEYYEEEE.', '.EEEEEEEEEE.', '.EEEEYYEEEE.', '.EEEEYYEEEE.', '.EEEEEEEEEE.', '.E........E.', '.E........E.', '............', '............'],
  coin: ['............', '............', '...YYYYYY...', '..YYyyyyYY..', '.YYyYYYYyYY.', '.YyYYWWYYyY.', '.YyYYWWYYyY.', '.YYyYYYYyYY.', '..YYyyyyYY..', '...YYYYYY...', '............', '............'],
  slime: ['............', '............', '....GGGG....', '..GGGGGGGG..', '.GGWKGGGWKG.', 'GGGWKGGGWKGG', 'GGGGGGGGGGGG', 'GGgggggggGGG', '.GGGGGGGGGG.', '..GGGGGGGG..', '............', '............'],
  tile: ['GGGgGGGgGGGg', 'GgGGGGgGGGGG', 'GGGGgGGGGGgG', 'gGGGGGgGGGGG', 'GGGgGGGGGgGG', 'GGGGgGGGGGGg', 'GgGGGGgGGGGG', 'GGGGgGGGGGgG', 'gGGGGGgGGGGG', 'GGGgGGGGGgGG', 'GGGGgGGGGGGg', 'GgGGGgGGGGGG'],
};
const GHOST_PAL = { ...PAL, H: '#B9C2D0', S: '#E6EBF2', K: '#5B6472', R: '#9AA6B8', D: '#7E8798', B: '#6F7888' };
const SIL_PAL = { ...PAL, H: '#26262A', S: '#26262A', K: '#1A1A1D', R: '#26262A', D: '#202024', B: '#1A1A1D' };
function pixel(x, y, rows, pal = PAL, cell = 4) {
  rows.forEach((row, j) => {
    let run = null, start = 0;
    for (let i = 0; i <= row.length; i++) {
      const ch = i < row.length ? row[i] : '.';
      if (ch !== run) {
        if (run && run !== '.' && pal[run]) rect(x + start * cell, y + j * cell, (i - start) * cell, cell, { fill: pal[run] });
        run = ch; start = i;
      }
    }
  });
}

// ---------- 资产类型（类型色沿用现状；剪辑 / 状态机 / 瓦片集 / 字体补独立字形） ----------
const KIND = {
  prefab: { glyph: 'prefab', tint: T.accent, label: 'Prefab' },
  script: { glyph: 'script', tint: T.ok, label: '脚本' },
  table: { glyph: 'table', tint: T.warn, label: '表' },
  animset: { glyph: 'animset', tint: T.accentDim, label: '集' },
  clip: { glyph: 'clip', tint: T.text, label: '动画' },
  controller: { glyph: 'controller', tint: T.text, label: '状态机' },
  tileset: { glyph: 'tileset', tint: T.text, label: '瓦片集' },
  rml: { glyph: 'rml', tint: '#9D88E6', label: 'UI 文档' },
  rcss: { glyph: 'rcss', tint: '#D685C1', label: 'UI 样式' },
  audio: { glyph: 'audio', tint: '#5CCDC4', label: '音频' },
  font: { glyph: 'font', tint: T.text, label: '字体' },
  scene: { glyph: 'scene', tint: T.accent, label: '场景' },
  file: { glyph: 'file', tint: T.textDim, label: '文件' },
  sprite: { label: '精灵' },
};
const glyphOf = (it) => (it.kind === 'folder' ? null : KIND[it.kind ?? 'file']);

// ============ 资源面板 ============
const NAV = 36, ACT = 36, ROW = 24, TREE_W = 220;
const CARD = 88, PITCH_X = 96, PITCH_Y = 116;
const colsOf = (w, pad = 12) => Math.max(1, Math.floor((w - pad * 2 + (PITCH_X - CARD)) / PITCH_X));

function treeRow(y, level, label, o = {}) {
  const w = o.w ?? TREE_W;
  if (o.drop) rect(4, y, w - 8, ROW, { fill: T.accentDim, r: 3, stroke: T.accent, sw: 1.5 });
  else if (o.current || o.hover) rect(4, y, w - 8, ROW, { fill: o.current ? T.selRow : T.bgHover, r: 3 });
  const cx = 12 + level * 14;
  if (!o.leaf) icon(o.open ? 'chevD' : 'chevR', cx, y + 4, 16, T.textDim, 1.5);
  icon(o.open ? 'folderOpen' : 'folder', cx + 18, y + 4, 16, T.accent, 1.4);
  text(cx + 40, y + 17, label, { fill: o.current ? T.textBright : T.text });
}
function card(x, y, it, st = {}) {
  const sel = !!st.sel;
  rect(x, y, CARD, CARD, { fill: sel ? T.accentDim : (st.hover ? T.bgHover : T.bgMid), r: 4 });
  if (sel && st.focused) rect(x - 1, y - 1, CARD + 2, CARD + 2, { r: 5, stroke: T.accent, sw: 1.5 });
  if (st.dropTarget) rect(x - 1, y - 1, CARD + 2, CARD + 2, { r: 5, stroke: T.accent, sw: 2 });
  const tx = x + 8, ty = y + 8;
  if (it.kind === 'folder') icon('folder', tx + 14, ty + 14, 44, T.accent, 1.2);
  else if (it.pix) {
    if (it.bg) rect(tx, ty, 72, 72, { fill: it.bg, r: 3, op: 0.5 });
    pixel(tx + (72 - it.pix[0].length * 4) / 2, ty + (72 - it.pix.length * 4) / 2, it.pix, it.pal ?? PAL, 4);
  } else { const k = KIND[it.kind]; icon(k.glyph, tx + 18, ty + 18, 36, k.tint, 1.1); }
  const ly = y + CARD + 18;
  if (st.rename) {
    const dot = it.name.lastIndexOf('.');
    const stem = it.name.slice(0, dot), ext = it.name.slice(dot);
    rect(x - 10, y + CARD + 2, CARD + 20, 24, { fill: T.bgDeep, r: 3, stroke: st.rename.error ? T.error : T.accent, sw: 1.2 });
    const wStem = tw(stem), total = tw(it.name);
    if (!st.rename.error) rect(x + CARD / 2 - total / 2 - 3, y + CARD + 5, wStem + 3, 18, { fill: T.accentDim });
    text(x + CARD / 2 - total / 2, ly, stem, { fill: T.textBright });
    text(x + CARD / 2 - total / 2 + wStem, ly, ext, { fill: T.textDim });
    if (st.rename.error) text(x + CARD / 2, ly + 17, st.rename.error, { anchor: 'middle', size: 13, fill: T.error });
  } else {
    text(x + CARD / 2, ly, fit(it.name, CARD), { anchor: 'middle', fill: sel ? T.textBright : T.text });
    if (st.sub) text(x + CARD / 2, ly + 17, fit(st.sub, CARD, 13), { anchor: 'middle', size: 13, fill: T.textDim });
  }
}
// 网格（内容区局部坐标）；返回各卡片坐标（供浮层定位）
function grid(items, o) {
  const pad = 12, pitchY = o.rowPitch ?? PITCH_Y, cols = colsOf(o.w);
  const pos = {};
  items.forEach((it, i) => {
    const cx = pad + (i % cols) * PITCH_X, cy = pad + Math.floor(i / cols) * pitchY;
    pos[it.name] = [cx, cy];
    card(cx, cy, it, { sel: o.sel?.has(it.name), focused: o.focused === it.name, hover: o.hover === it.name, sub: o.subs?.[it.name], ...(it.st ?? {}) });
  });
  return pos;
}
function list(items, o) {
  const w = o.w, pad = 8, HY = 26, RH = 26, cType = 84, cSize = 76, cTime = 112;
  const cName = w - pad * 2 - cType - cSize - cTime;
  rect(pad, 0, w - pad * 2, HY, { fill: T.tableHead, r: 3 });
  text(pad + 32, 18, '名称', { size: 13 });
  push(`<path d="M${pad + 32 + tw('名称', 13) + 6} 12l4 -5 4 5z" fill="${T.text}"/>`);
  text(pad + cName + cType - 8, 18, '类型', { anchor: 'end', size: 13, fill: T.textDim });
  text(pad + cName + cType + cSize - 8, 18, '大小', { anchor: 'end', size: 13, fill: T.textDim });
  text(w - pad - 8, 18, '修改时间', { anchor: 'end', size: 13, fill: T.textDim });
  let y = HY + 2;
  for (const it of items) {
    const sel = o.sel?.has(it.name), k = glyphOf(it);
    if (sel) rect(pad, y, w - pad * 2, RH, { fill: T.selRow, r: 3 });
    else if (o.hover === it.name) rect(pad, y, w - pad * 2, RH, { fill: T.bgHover, r: 3 });
    if (it.kind === 'folder') icon('folder', pad + 8, y + 5, 16, T.accent, 1.4);
    else icon(k.glyph, pad + 8, y + 5, 16, k.tint, 1.3);
    text(pad + 32, y + 18, it.name, { fill: sel ? T.textBright : T.text });
    text(pad + cName + cType - 8, y + 18, it.kind === 'folder' ? '文件夹' : k.label, { anchor: 'end', size: 13, fill: T.textDim });
    text(pad + cName + cType + cSize - 8, y + 18, it.size ?? '', { anchor: 'end', size: 13, fill: T.textDim });
    text(w - pad - 8, y + 18, it.time ?? '', { anchor: 'end', size: 13, fill: T.textDim });
    y += RH;
  }
}
function menu(x, y, items, w = 200) {
  const RH = 26;
  let h = 14;
  for (const it of items) h += it === '-' ? 9 : RH;
  rect(x + 2, y + 3, w, h, { fill: '#000000', op: 0.35, r: 4 });
  rect(x, y, w, h, { fill: T.popup, r: 3, stroke: T.border });
  let cy = y + 7;
  for (const it of items) {
    if (it === '-') { line(x + 8, cy + 4, x + w - 8, cy + 4); cy += 9; continue; }
    const col = it.disabled ? T.textDim : (it.danger ? T.error : T.text);
    if (it.hl) rect(x + 4, cy, w - 8, RH, { fill: T.bgHover, r: 3 });
    if (it.icon) icon(it.icon, x + 12, cy + 5, 16, col, 1.5, it.disabled ? 0.5 : 1);
    text(x + (it.icon ? 36 : 12), cy + 18, it.label, { fill: col });
    if (it.sub) caret(x + w - 18, cy + 13, T.textDim);
    cy += RH;
  }
  return h;
}
function chip(x, y, label, o = {}) {
  const w = tw(label, 13) + 16;
  rect(x, y, w, 22, { fill: o.fill ?? T.popup, r: 11, stroke: o.stroke ?? T.accent, sw: 1 });
  text(x + 8, y + 16, label, { size: 13, fill: o.color ?? T.textBright });
  return w;
}
function stdAction(w, o) {
  const y = -ACT;
  line(0, y + 0.5, w, y + 0.5);
  let x = 12;
  const segs = [`${o.total ?? 0} 项`];
  if (o.selCount) segs.push(`已选 ${o.selCount}`);
  segs.forEach((s, i) => {
    if (i) { text(x, y + 23, '·', { fill: T.textDim }); x += 14; }
    text(x, y + 23, s, { size: 13, fill: T.textDim });
    x += tw(s, 13) + 4;
  });
  if (o.health) text(x + 4, y + 23, `·  体检红字 ${o.health}`, { size: 13, fill: T.warn });
  let r = w - 8;
  r -= button(0, y + 5, '删除', { right: r, icon: 'trash', disabled: o.deleteDisabled ?? !o.selCount });
  r -= 6;
  r -= button(0, y + 5, '重命名', { right: r, icon: 'pencil', disabled: o.renameDisabled ?? o.selCount !== 1 });
  r -= 12; line(r, y + 11, r, y + 25); r -= 12;
  r -= button(0, y + 5, '导入…', { right: r, icon: 'import' });
  r -= 6;
  button(0, y + 5, '新建', { right: r, icon: 'plus', caret: true });
}
function tableArea(w, h) {
  rect(0, 0, w, h, { fill: T.bgDeep });
  line(0, 0.5, w, 0.5);
  icon('chevD', 12, 8, 16, T.textDim, 1.5);
  text(36, 21, '表格视图', { size: 13, fill: T.textDim });
  text(110, 21, 'items.tab', { size: 13 });
  text(210, 21, '4 行 × 3 列 · 双击单元格编辑', { size: 13, fill: T.textDim });
  button(w - 36, 7, '放大编辑', { right: w - 36, size: 13, h: 22, padX: 8 });
  icon('close', w - 26, 10, 16, T.textDim, 1.5);
  const cols = [90, 220, 130], x0 = 14, y0 = 38, RH = 24;
  const heads = ['id', 'name', 'price'], rows = [['sword_1', '铁剑', '120'], ['sword_2', '银剑', '340'], ['sword_3', '烈焰剑', '980'], ['potion_hp', '红药', '15']];
  rect(x0, y0, w - 28, RH, { fill: T.tableHead, r: 3 });
  let cx = x0 + 10;
  heads.forEach((hd, i) => { text(cx, y0 + 17, hd, { size: 13, fill: T.textDim }); cx += cols[i]; });
  let ry = y0 + RH + 2;
  rows.forEach((r, ri) => {
    if (ri % 2) rect(x0, ry, w - 28, RH, { fill: '#FFFFFF', op: 0.03 });
    cx = x0 + 10;
    r.forEach((c, i) => { text(cx, ry + 17, c, { size: 13 }); cx += cols[i]; });
    ry += RH;
  });
}
function panel(o) {
  const { w, h } = o;
  const treeW = o.treeW ?? TREE_W, tblH = o.table ?? 0;
  const bodyH = h - NAV - ACT - tblH;
  rect(0, 0, w, h, { fill: T.bgDeep });
  // ① 导航条
  iconBtn(6, 6, 'sidebar', { on: treeW > 0 });
  iconBtn(34, 6, 'back', { disabled: o.canBack === false });
  iconBtn(60, 6, 'fwd', { disabled: o.canFwd === false });
  iconBtn(86, 6, 'up', { disabled: !!o.atRoot });
  let cx = 128;
  o.crumbs.forEach((seg, i) => {
    if (i) { text(cx, 23, '/', { fill: T.textDim }); cx += 14; }
    text(cx, 23, seg, { fill: i === o.crumbs.length - 1 ? T.textBright : T.accent });
    cx += tw(seg) + 14;
  });
  let r = w - 6;
  r -= 26; iconBtn(r, 5, 'list', { on: o.view === 'list' });
  r -= 26; iconBtn(r, 5, 'grid', { on: o.view !== 'list' });
  r -= 8;
  r -= button(0, 5, o.typeLabel ?? '类型', { right: r, caret: true, w: 96, fill: o.typeOn ? T.accentDim : T.bgMid, color: o.typeOn ? T.textBright : T.text });
  r -= 8;
  // 搜索框弹性宽度：面包屑与右侧控件优先，最窄 96px（窄面板不互相遮挡）
  const sw = Math.max(96, Math.min(o.searchW ?? 220, r - cx - 12));
  r -= sw;
  field(r, 5, sw, o.search ?? '搜索资产…', { icon: 'search', hint: !o.search, clear: !!o.search, focused: !!o.searchFocused, clip: true });
  line(0, NAV + 0.5, w, NAV + 0.5);
  // ② 目录树（滚动区：自动滚到当前目录）
  if (treeW > 0) {
    const scroll = o.treeScroll ?? 0;
    clipped(0, NAV, treeW, bodyH, () => G(0, NAV - scroll, () => {
      let y = 6;
      for (const row of o.rows ?? []) { treeRow(y, row.l, row.label, { w: treeW, ...row }); y += ROW; }
    }));
    line(treeW + 0.5, NAV, treeW + 0.5, h - ACT - tblH);
  }
  // ③ 内容区（滚动区）
  clipped(treeW, NAV, w - treeW, bodyH, () => {
    const cw = w - treeW;
    G(treeW, NAV, () => { if (o.content) o.content(cw, bodyH); else grid(o.items ?? [], { w: cw, sel: o.sel, focused: o.focused, hover: o.hover, rowPitch: o.rowPitch, subs: o.subs }); });
  });
  if (o.overlay) o.overlay(w, h);
  if (tblH) G(0, h - ACT - tblH, () => tableArea(w, tblH));
  // ④ 操作栏
  G(0, h, () => (o.act ? o.act(w) : stdAction(w, o)));
}
function dockTabs(w, labels, active) {
  rect(0, 0, w, 30, { fill: T.titleBg });
  let x = 0;
  labels.forEach((l, i) => {
    const wd = tw(l) + 48;
    if (i === active) {
      push(`<path d="M${x} 30V6q0-4 4-4h${wd - 8}q4 0 4 4v24z" fill="${T.tabOn}"/>`);
      icon('chevD', x + 12, 7, 16, T.textDim, 1.5);
      text(x + 34, 20, l, { fill: T.textBright });
    } else text(x + 24, 20, l, { fill: T.textDim });
    x += wd;
  });
  line(0, 30.5, w, 30.5);
}
// 现状（2026-11-26 代码面，按真实 16px 字号）：两行控件 + 网格
function oldPanel(w, h, items) {
  rect(0, 0, w, h, { fill: T.bgDeep });
  let x = 8;
  text(x, 22, '资源', { fill: T.accent }); x += tw('资源') + 10;
  ['Sprites', 'Hero'].forEach((s, i) => { text(x, 22, '/', { fill: T.textDim }); x += 12; text(x, 22, s, { fill: i === 1 ? T.text : T.accent }); x += tw(s) + 12; });
  field(x, 5, 160, '搜索资产…', { hint: true }); x += 168;
  x += button(x, 5, '重扫', { padX: 8 });
  text(x + 10, 22, '10 资产 / 体检红字 0', { fill: T.textDim });
  line(8, 35.5, w - 8, 35.5);
  let bx = 8;
  ['全部', '精灵', '动画', '集', 'Prefab', '表', '脚本', '状态机', 'UI 文档', 'UI 样式', '音频'].forEach((l, i) => {
    bx += button(bx, 43, l, { h: 24, padX: 4, fill: i === 0 ? T.accentDim : T.bgMid, color: i === 0 ? T.textBright : T.text }) + 4;
  });
  items.slice(0, colsOf(w - 16)).forEach((it, i) => card(8 + i * PITCH_X, 79, it, { sel: i === 2, focused: i === 2 }));
}

// ---- 示例数据 ----
const HERO_ITEMS = [
  { name: 'FX', kind: 'folder' }, { name: 'Old', kind: 'folder' },
  { name: 'idle.png', kind: 'sprite', pix: PIX.idle }, { name: 'run.png', kind: 'sprite', pix: PIX.run },
  { name: 'jump.png', kind: 'sprite', pix: PIX.jump }, { name: 'attack.png', kind: 'sprite', pix: PIX.attack },
  { name: 'hurt.png', kind: 'sprite', pix: PIX.hurt }, { name: 'dash.png', kind: 'sprite', pix: PIX.dash },
  { name: 'fall.png', kind: 'sprite', pix: PIX.fall }, { name: 'block.png', kind: 'sprite', pix: PIX.idle, pal: { ...PAL, R: '#3E6FB0' } },
  { name: 'crouch.png', kind: 'sprite', pix: PIX.dash, pal: { ...PAL, R: '#3E6FB0' } },
  { name: 'dead.png', kind: 'sprite', pix: PIX.dead }, { name: 'shadow.png', kind: 'sprite', pix: PIX.shadow },
  { name: 'ghost.png', kind: 'sprite', pix: PIX.idle, pal: GHOST_PAL }, { name: 'hero.ani', kind: 'animset' },
  { name: 'walk.clip', kind: 'clip' }, { name: 'hero.prefab', kind: 'prefab' }, { name: 'hit.wav', kind: 'audio' },
  { name: 'spark.png', kind: 'sprite', pix: PIX.spark, bg: '#1A1A1C' }, { name: 'dust.png', kind: 'sprite', pix: PIX.dust, bg: '#1A1A1C' },
  { name: 'trail.png', kind: 'sprite', pix: PIX.trail, bg: '#1A1A1C' }, { name: 'icon.png', kind: 'sprite', pix: PIX.icon },
  { name: 'portrait.png', kind: 'sprite', pix: PIX.icon, pal: { ...PAL, H: '#8E6FD0', R: '#2E8B6E' } },
  { name: 'banner.png', kind: 'sprite', pix: PIX.banner }, { name: 'silhouette.png', kind: 'sprite', pix: PIX.idle, pal: SIL_PAL },
];
const TREE = [
  { l: 0, label: '资源', open: true },
  { l: 1, label: 'Animations' }, { l: 1, label: 'Audio' }, { l: 1, label: 'Controllers' }, { l: 1, label: 'Prefabs' },
  { l: 1, label: 'Scripts' },
  { l: 1, label: 'Sprites', open: true },
  { l: 2, label: 'Enemy' },
  { l: 2, label: 'Hero', open: true, current: true },
  { l: 3, label: 'FX', leaf: true },
  { l: 2, label: 'Items' }, { l: 2, label: 'Tilesets' },
  { l: 1, label: 'Tables' }, { l: 1, label: 'UI' },
];
const CRUMBS = ['资源', 'Sprites', 'Hero'];
const SIZES = [2, 1, 2, 3, 1, 1, 1, 1, 1, 1, 4, 1, 1, 12];

function panelSheet() {
  const W = 1400, M = 40, CW = W - M * 2;
  buf = [];
  text(M, 52, '资源面板 · 重设计原型', { size: 30, fill: T.textBright, weight: 700 });
  text(M, 82, 'Lemon 编辑器 / AssetBrowser v2 · 2026-11-26 · 状态：待确认，未编码 · 配色 = Theme.h 令牌 · 文字 = 现行 16px（次级信息 13px）', { size: 14, fill: T.pageDim });
  let tx = W - M;
  for (const t of ['已选方向：底部操作栏 + 右键菜单', '已选方向：左树 + 顶部导航条']) { const wd = tw(t, 13) + 14; tx -= wd; tag(tx, 48, t); tx -= 10; }

  // —— 1 · 现状 vs 新设计（同尺寸） ——
  let y = 132;
  heading(y, '1 · 现状 → 新设计（同为 957×201 的停靠尺寸 = 本机当前停靠位）');
  const cmpW = 957, cmpH = 201, tabs = ['性能分析器', '控制台', '资源', '动画'];
  y += 56;
  text(M, y, '现状：两行控件压在顶部（面包屑 + 搜索 + 重扫 + 统计 / 11 个类型小按钮），只够一排卡片；按真实 16px 字号绘制', { size: 14, fill: T.pageDim });
  G(M, y + 12, () => { dockTabs(cmpW, tabs, 2); G(0, 30, () => oldPanel(cmpW, cmpH, HERO_ITEMS)); });
  y += 12 + 30 + cmpH + 44;
  text(M, y, '新设计 · 紧凑态：导航条 1 行 + 操作栏 1 行，左树可折叠；卡片密度与现状持平，树自动滚到当前目录', { size: 14, fill: T.pageDim });
  const compactSel = new Set(['idle.png', 'run.png']);
  G(M, y + 12, () => {
    dockTabs(cmpW, tabs, 2);
    G(0, 30, () => panel({ w: cmpW, h: cmpH, treeW: 180, treeScroll: 120, crumbs: CRUMBS, rows: TREE, items: HERO_ITEMS, sel: compactSel, focused: 'idle.png', total: 25, selCount: 2, canBack: true }));
  });
  y += 12 + 30 + cmpH;

  // —— 2 · 主视图 ——
  y += 72;
  heading(y, '2 · 主视图（面板拉高后 · 1320×440）', '停靠位置与分组标签不变；区域编号 ①–④ 见页末图例');
  const PW = CW, PH = 440, selMain = new Set(['idle.png', 'run.png']);
  G(M, y + 56, () => { dockTabs(PW, tabs, 2); G(0, 30, () => panel({ w: PW, h: PH, crumbs: CRUMBS, rows: TREE, items: HERO_ITEMS, sel: selMain, focused: 'idle.png', total: 25, selCount: 2, health: 1, canBack: true })); });
  const py = y + 56 + 30;
  callout(M - 18, py + 18, 1, M + 2, py + 18);
  callout(M - 18, py + 150, 2, M + 2, py + 150);
  callout(M + 640, py - 15, 3, M + 640, py + 3);
  callout(M + PW - 56, py + PH + 22, 4, M + PW - 56, py + PH + 2);
  y = py + PH + 76;

  // —— 3 · 状态与交互 ——
  heading(y, '3 · 状态与交互');
  const TW2 = 640, TH2 = 260, X2 = M + 680, TSCROLL = 48;
  const tile = (x, yy, title, fn) => { text(x, yy, title, { size: 15, fill: T.pageText }); G(x, yy + 12, () => fn()); };
  let ry = y + 48;
  // 3.1 条目右键
  tile(M, ry, '3.1 条目右键：首项 = 该类型的主操作（与双击一致），其余沿用现有项，新增「在 Finder 中显示」', () => {
    const its = HERO_ITEMS.slice(0, 4), sel = new Set(['run.png']);
    panel({ w: TW2, h: TH2, treeW: 180, treeScroll: TSCROLL, crumbs: CRUMBS, rows: TREE, items: its, sel, focused: 'run.png', total: 25, selCount: 1, canBack: true,
      overlay: () => { icon('cursor', 486, 90, 18, T.textBright, 1.5); menu(282, 52, [{ label: '创建实体', icon: 'plus', hl: true }, '-', { label: '重命名', icon: 'pencil' }, { label: '复制 GUID' }, { label: '在 Finder 中显示' }, '-', { label: '删除', icon: 'trash', danger: true }], 196); } });
  });
  // 3.2 拖放移动
  tile(X2, ry, '3.2 拖放移动：落到树节点或文件夹卡片 = 移动（.meta 随行，GUID 不变）', () => {
    const its = HERO_ITEMS.slice(0, 4), sel = new Set(['idle.png', 'run.png']);
    const rows = TREE.map((r) => (r.label === 'Enemy' ? { ...r, drop: true } : r));
    panel({ w: TW2, h: TH2, treeW: 180, treeScroll: TSCROLL, crumbs: CRUMBS, rows, items: its, sel, focused: 'idle.png', total: 25, selCount: 2, canBack: true,
      overlay: () => { icon('cursor', 100, NAV + 6 - TSCROLL + 7 * ROW + 2, 18, T.textBright, 1.5); chip(74, NAV + 6 - TSCROLL + 7 * ROW + 28, '移动 2 项 → Enemy'); } });
  });
  ry += TH2 + 12 + 52;
  // 3.3 就地重命名
  tile(M, ry, '3.3 就地重命名：只改文件名（根治“改个名被挪到项目根”），非法 / 同名就地红字，不再弹对话框', () => {
    const its = [HERO_ITEMS[0], HERO_ITEMS[1], { ...HERO_ITEMS[3], st: { sel: true, focused: true, rename: {} } }, { ...HERO_ITEMS[4], st: { rename: { error: '同名文件已存在' } } }];
    panel({ w: TW2, h: TH2, treeW: 180, treeScroll: TSCROLL, crumbs: CRUMBS, rows: TREE, items: its, total: 25, selCount: 1, canBack: true });
  });
  // 3.4 搜索态
  tile(X2, ry, '3.4 搜索态：递归当前目录及子目录（现状只搜当前层），结果下方标出所在子路径', () => {
    const res = [HERO_ITEMS[2], HERO_ITEMS[3], { name: 'hero.prefab', kind: 'prefab' }, { name: 'hero.rml', kind: 'rml' }];
    const subs = { 'idle.png': 'Sprites/Hero', 'run.png': 'Sprites/Hero', 'hero.prefab': 'Prefabs', 'hero.rml': 'UI' };
    const rows = TREE.filter((r) => r.l === 0).concat(TREE.filter((r) => r.l === 1).map((r) => ({ ...r, open: false })));
    panel({ w: TW2, h: TH2, treeW: 180, crumbs: ['资源'], atRoot: true, search: 'hero', searchFocused: true, rows, total: 4,
      content: (cw) => { chip(10, 8, '搜索 “hero” · 4 项 · 范围：资源（含子目录）', { stroke: T.border, color: T.text }); G(0, 40, () => grid(res, { w: cw, subs, sel: new Set() })); } });
  });
  ry += TH2 + 12 + 52;
  // 3.5 「新建 ▾」菜单
  tile(M, ry, '3.5 「新建 ▾」菜单：创建入口从空白处右键提到操作栏常驻，一键可达（Play 态规则沿用现状）', () => {
    const sel = new Set(['run.png']);
    panel({ w: TW2, h: TH2, treeW: 180, treeScroll: TSCROLL, crumbs: CRUMBS, rows: TREE, items: HERO_ITEMS.slice(0, 4), sel, focused: 'run.png', total: 25, selCount: 1, canBack: true,
      overlay: (w, h) => {
        const items = [{ label: '文件夹', icon: 'folder', hl: true }, { label: '脚本…', icon: 'script' }, '-', { label: '动画集…', icon: 'animset' }, { label: '动画状态机…', icon: 'controller' }];
        menu(w - 8 - 96, h - ACT - 4 - (14 + 4 * 26 + 9), items, 176);
      } });
  });
  // 3.6 空状态
  tile(X2, ry, '3.6 空状态：空文件夹给出文案和下一步（现状是空白一片，分不清“没有”还是“坏了”）', () => {
    const rows = TREE.map((r) => (r.label === 'FX' ? { ...r, current: true } : r));
    panel({ w: TW2, h: TH2, treeW: 180, treeScroll: 7 * ROW, crumbs: ['资源', 'Sprites', 'Hero', 'FX'], rows, total: 0,
      content: (cw) => { text(cw / 2, 72, '此文件夹为空', { anchor: 'middle' }); text(cw / 2, 98, '把文件拖进来导入，或右键新建', { anchor: 'middle', size: 13, fill: T.textDim }); } });
  });
  ry += TH2 + 12 + 56;
  // 3.7 类型下拉（通栏，向下展开）
  text(M, ry, '3.7 「类型 ▾」下拉：替代原 11 个小按钮一行，补上瓦片集 / 字体两类；选中项高亮，再选「全部」清除', { size: 15, fill: T.pageText });
  G(M, ry + 12, () => panel({ w: CW, h: 440, crumbs: CRUMBS, rows: TREE, items: HERO_ITEMS, total: 25, canBack: true,
    overlay: (w) => {
      const items = ['全部', '精灵', '动画', '集', 'Prefab', '表', '脚本', '状态机', '瓦片集', 'UI 文档', 'UI 样式', '音频', '字体'];
      menu(w - 6 - 26 * 2 - 8 - 96, NAV + 4, items.map((l, i) => ({ label: l, hl: i === 0 })), 124);
    } }));
  ry += 12 + 440 + 56;
  // 3.8 列表视图（通栏）
  text(M, ry, '3.8 列表视图（新增）：名称 / 类型 / 大小 / 修改时间，点表头排序；排序状态与网格共用', { size: 15, fill: T.pageText });
  const listItems = [HERO_ITEMS[0], HERO_ITEMS[1], ...HERO_ITEMS.slice(2, 16).map((it, i) => ({ ...it, size: it.kind === 'sprite' ? `${SIZES[i]} KB` : '', time: '11-26 20:14' }))];
  G(M, ry + 12, () => panel({ w: CW, h: 330, crumbs: CRUMBS, rows: TREE, view: 'list', total: 25, selCount: 2, canBack: true,
    content: (cw) => list(listItems, { w: cw, sel: new Set(['idle.png', 'run.png']), hover: 'hero.ani' }) }));
  ry += 12 + 330 + 56;
  // 3.6 表格预览区
  text(M, ry, '3.9 选中 .tab 时：表格预览区在操作栏上方长出（改为通栏，树与内容区同步让位）', { size: 15, fill: T.pageText });
  G(M, ry + 12, () => panel({ w: CW, h: 440, crumbs: ['资源', 'Tables'], rows: TREE.map((r) => ({ ...r, current: r.label === 'Tables' })), table: 170, total: 4, selCount: 1,
    items: [{ name: 'items.tab', kind: 'table', st: { sel: true, focused: true } }, { name: 'skills.tab', kind: 'table' }, { name: 'enemies.tab', kind: 'table' }, { name: 'shop.tab', kind: 'table' }] }));
  ry += 12 + 440 + 64;

  // —— 图例 ——
  heading(ry, '图例 · 对应决策点');
  const L = [
    '① 导航条（1 行）：侧栏开关 · 后退 / 前进 / 上级 · 面包屑 · 搜索 · 类型下拉 · 网格 | 列表',
    '② 目录树：单击即跳转 · 当前目录高亮 · 右键 = 新建 / 导入 / 重命名 / 删除 · 可拖宽、可折叠',
    '③ 内容区：网格（默认）或列表 · 多选 Ctrl / Shift / Ctrl+A · 双击行为与拖出载荷不变 · 空文件夹有文案',
    '④ 操作栏：左 = 状态（项数 · 已选 · 体检红字）· 右 = 新建▾ · 导入… · 重命名 · 删除（无选中时灰显）',
  ];
  const D = [
    ['D3', '重扫按钮撤出面板（自动监视 500ms；右键与菜单保留）'], ['D4', '类型过滤：11 小按钮 → 下拉（补 瓦片集 / 字体）'],
    ['D5', '搜索改为递归当前目录及子目录'], ['D6', '多选 + 点空白清选（框选不做，登记候选）'],
    ['D7', '键盘：方向键 / Enter / Backspace / F2 / Delete；有焦点时捕获 Delete，不再误删场景实体'], ['D8', '就地重命名（仅文件名）'],
    ['D9', '拖到文件夹 = 移动；路径寻址类型（UI 文档 / 样式）禁移'], ['D10', '删除保护：文件夹或多选弹确认；单文件维持即时删除'],
    ['D11', '文件夹一等公民：新建 / 重命名 / 删除；目录改实盘枚举，空文件夹可见'], ['D12', '新增列表视图'],
    ['D13', '次级信息 13px（状态行 / 子路径 / 列表次要列；需实测清晰度）'],
  ];
  let ly = ry + 44, dy = ry + 44;
  for (const s of L) { text(M, ly, s, { size: 14, fill: T.pageText }); ly += 26; }
  for (const [k, s] of D) { tag(M + 700, dy, k); text(M + 752, dy, s, { size: 14, fill: T.pageText }); dy += 26; }
  return sheet(W, Math.max(ly, dy) + 24, buf.join('\n'), 'Lemon 资源面板重设计原型');
}

// ============ 文件对话框 ============
const D_TITLE = 28, D_NAV = 40, D_TOOL = 30, D_SIDE = 176, D_FOOT = 76, TYPE_W = 210;
const TWD = 120, TIMG = 72, THT = 122;

function tileFile(x, y, it, st = {}) {
  rect(x, y, TWD, THT, { fill: T.bgMid, op: st.hover ? 0.9 : 0.5, r: 6 });
  if (st.sel) { rect(x, y, TWD, THT, { fill: T.accent, op: 0.18, r: 6 }); rect(x + 1, y + 1, TWD - 2, THT - 2, { r: 5, stroke: T.accent, sw: 2 }); }
  const ix = x + 6, iy = y + 5, iw = TWD - 12;
  if (it.kind === 'folder') icon('folder', ix + 14, iy + 14, 44, T.accent, 1.2);
  else if (it.pix) { rect(ix, iy, iw, TIMG, { fill: T.bgDeep, r: 4 }); pixel(ix + (iw - it.pix[0].length * 4) / 2, iy + (TIMG - it.pix.length * 4) / 2, it.pix, it.pal ?? PAL, 4); }
  else { const k = KIND[it.kind]; rect(ix, iy, iw, TIMG, { fill: T.bgMid, r: 4 }); icon(k.glyph, ix + iw / 2 - 18, iy + TIMG / 2 - 18, 36, k.tint, 1.1); }
  text(x + TWD / 2, y + 5 + TIMG + 18, fit(it.name, TWD - 8), { anchor: 'middle' });
  if (it.dim) text(x + TWD / 2, y + 5 + TIMG + 36, it.dim, { anchor: 'middle', size: 13, fill: T.textDim });
  if (st.dimmed) rect(x, y, TWD, THT, { fill: T.bgDeep, op: 0.62, r: 6 });
}
function tiles(items, o) {
  const pad = 12, PX = TWD + 8, PY = THT + 8;
  const cols = Math.max(1, Math.floor((o.w - pad * 2 + 8) / PX));
  items.forEach((it, i) => tileFile(pad + (i % cols) * PX, pad + Math.floor(i / cols) * PY, it, { sel: o.sel?.has(it.name), dimmed: o.dimmed?.has(it.name) }));
}
function dlist(items, o) {
  const w = o.w, pad = 8, HY = 26, RH = 26, cSize = 84, cTime = 150;
  const cName = w - pad * 2 - cSize - cTime;
  rect(pad, 0, w - pad * 2, HY, { fill: T.tableHead, r: 3 });
  text(pad + 32, 18, '名称', { size: 13 });
  push(`<path d="M${pad + 32 + tw('名称', 13) + 6} 12l4 -5 4 5z" fill="${T.text}"/>`);
  text(pad + cName + cSize - 8, 18, '大小', { anchor: 'end', size: 13, fill: T.textDim });
  text(w - pad - 8, 18, '修改时间', { anchor: 'end', size: 13, fill: T.textDim });
  let y = HY + 2;
  for (const it of items) {
    const sel = o.sel?.has(it.name), k = glyphOf(it);
    if (sel) rect(pad, y, w - pad * 2, RH, { fill: T.selRow, r: 3 });
    if (it.kind === 'folder') icon('folder', pad + 8, y + 5, 16, T.accent, 1.4);
    else if (it.pix) { rect(pad + 8, y + 5, 16, 16, { fill: T.bgDeep, r: 2 }); pixel(pad + 10, y + 7, it.pix, it.pal ?? PAL, 1.33); }
    else icon(k.glyph, pad + 8, y + 5, 16, k.tint, 1.3);
    text(pad + 32, y + 18, it.name, { fill: sel ? T.textBright : (o.dimmed?.has(it.name) ? T.textDim : T.text) });
    text(pad + cName + cSize - 8, y + 18, it.size ?? '', { anchor: 'end', size: 13, fill: T.textDim });
    text(w - pad - 8, y + 18, it.time ?? '', { anchor: 'end', size: 13, fill: T.textDim });
    y += RH;
  }
}
function sidebar(w, o) {
  let y = 10;
  const sec = (title) => { text(12, y + 13, title, { size: 13, fill: T.textDim }); y += 24; };
  const row = (ic, label, st = {}) => {
    if (st.current) rect(4, y, w - 8, 26, { fill: T.bgActive, r: 3 });
    icon(ic, 12, y + 5, 16, st.tint ?? T.textDim, 1.5);
    text(36, y + 18, label, { fill: st.current ? T.textBright : T.text });
    y += 26;
  };
  sec('快捷位置'); row('home', '主目录'); row('box', 'svr-test', { tint: T.accent });
  y += 8; line(8, y + 0.5, w - 8, y + 0.5); y += 12;
  sec('收藏'); row('star', 'Scenes', { tint: T.warn, current: o.here === 'Scenes' }); row('star', 'Sprites', { tint: T.warn });
  y += 8; line(8, y + 0.5, w - 8, y + 0.5); y += 12;
  sec('最近'); row('clock', 'Gameplay'); row('clock', 'green'); row('clock', 'Builds');
}
function dialog(o) {
  const { w, h } = o;
  const side = D_SIDE;
  rect(0, 0, w, h, { r: 4, fill: T.popup, stroke: T.border });
  rect(0, 0, w, D_TITLE, { fill: T.titleBg });
  text(w / 2, 20, o.title, { anchor: 'middle', fill: T.textBright });
  icon('close', w - 23, 6, 16, T.textDim, 1.5);
  // ① 导航条
  const ny = D_TITLE;
  iconBtn(10, ny + 8, 'back', { disabled: o.canBack === false });
  iconBtn(36, ny + 8, 'fwd', { disabled: o.canFwd === false });
  iconBtn(62, ny + 8, 'up', { disabled: !!o.atRoot });
  text(104, ny + 25, '路径:', { fill: T.textDim });
  let r = w - 10;
  r -= 26; iconBtn(r, ny + 7, 'newFolder');
  r -= 26; iconBtn(r, ny + 7, o.starred ? 'starFill' : 'star', { color: o.starred ? T.warn : undefined });
  r -= 26; iconBtn(r, ny + 7, 'refresh');
  field(164, ny + 7, r - 8 - 164, o.path, { color: o.pathError ? T.error : T.text, stroke: o.pathError ? T.error : undefined, clip: true });
  // ② 工具条
  const ty = D_TITLE + D_NAV;
  line(0, ty + 0.5, w, ty + 0.5);
  text(12, ty + 20, '位置:', { size: 13, fill: T.textDim });
  text(side + 12, ty + 20, '目录与文件:', { size: 13, fill: T.textDim });
  let q = w - 10;
  q -= 26; iconBtn(q, ty + 2, 'list', { on: o.view === 'list' });
  q -= 26; iconBtn(q, ty + 2, 'grid', { on: o.view !== 'list' });
  q -= 10; iconBtn(q, ty + 2, 'sort');
  q -= 26; iconBtn(q, ty + 2, 'funnel', { on: !!o.filterOn });
  if (o.filterOn) { q -= 8; const fw = 170; q -= fw; field(q, ty + 2, fw, o.filter ?? '筛选文件名…', { icon: 'search', hint: !o.filter }); }
  q -= 10; iconBtn(q, ty + 2, 'eye', { on: !!o.showHidden });
  line(0, ty + D_TOOL + 0.5, w, ty + D_TOOL + 0.5);
  // ③ 侧栏 + ④ 内容区（滚动区）
  const by = D_TITLE + D_NAV + D_TOOL, bh = h - by - D_FOOT;
  clipped(0, by, w, bh, () => {
    G(0, by, () => { sidebar(side, o); line(side + 0.5, 0, side + 0.5, bh); });
    G(side, by, () => o.content(w - side, bh));
  });
  if (o.overlay) o.overlay(w, h);
  // ⑤ 底部条
  const fy = h - D_FOOT;
  line(0, fy + 0.5, w, fy + 0.5);
  const r1 = fy + 10, r2 = fy + 44;
  const hasType = o.type !== false;
  const typeX = w - 14 - TYPE_W;
  if (hasType) button(typeX, r1, o.typeLabel, { w: TYPE_W, caret: true });
  if (o.footer1) o.footer1(14, r1, typeX - 14 - 14);
  if (o.footer2) o.footer2(r2, w);
  else {
    let bx = w - 14;
    bx -= button(0, r2, o.primary ?? '打开', { right: bx, h: 28, w: 108, fill: T.accentDim, color: T.textBright });
    bx -= 10;
    button(0, r2, '取消', { right: bx, h: 28, w: 88 });
  }
}
function fakeEditor(w, h) {
  rect(0, 0, w, h, { fill: T.bgDeep });
  rect(0, 0, w, 26, { fill: T.titleBg }); text(w / 2, 18, 'svr-test — Lemon 编辑器', { anchor: 'middle', size: 13 });
  rect(0, 26, w, 26, { fill: T.menuBg });
  ['文件', '编辑', '资源', '窗口', '帮助'].forEach((m, i) => text(16 + i * 60, 44, m, { size: 13 }));
  const top = 52, bot = h - 28, lw = 264, rw = 330;
  rect(0, top, lw, bot - top); rect(0, top, lw, 24, { fill: T.tabOn }); text(28, top + 17, '层级', { size: 13 });
  ['▾ 场景', '   Player', '   Mob × 12', '   Gate', '   Camera'].forEach((s, i) => text(16, top + 46 + i * 22, s, { size: 13, fill: T.textDim }));
  const cx = lw, cw = w - lw - rw;
  rect(cx, top, cw, 24, { fill: T.tabOff }); rect(cx, top, 70, 24, { fill: T.tabOn }); text(cx + 34, top + 17, '场景', { anchor: 'middle', size: 13 });
  text(cx + 104, top + 17, '游戏', { anchor: 'middle', size: 13, fill: T.textDim });
  rect(cx, top + 24, cw, bot - top - 24, { fill: '#19191B' });
  for (let i = 1; i < 8; i++) { line(cx + (i * cw) / 8, top + 24, cx + (i * cw) / 8, bot, { stroke: '#232326' }); line(cx, top + 24 + ((bot - top - 24) * i) / 5, cx + cw, top + 24 + ((bot - top - 24) * i) / 5, { stroke: '#232326' }); }
  rect(w - rw, top, rw, bot - top); rect(w - rw, top, 110, 24, { fill: T.tabOn }); text(w - rw + 54, top + 17, '检查器', { anchor: 'middle', size: 13 });
  ['Player', 'Transform2D', 'SpriteRenderer', 'Health'].forEach((s, i) => { rect(w - rw + 10, top + 36 + i * 28, rw - 20, 22, { fill: T.bgMid, r: 3 }); text(w - rw + 20, top + 52 + i * 28, s, { size: 13, fill: T.textDim }); });
  rect(0, h - 28, w, 28, { fill: T.titleBg }); text(12, h - 9, 'untitled.scene · 62 fps · 选中 0', { size: 13, fill: T.textDim });
  rect(0, 0, w, h, { fill: '#0A0A0D', op: 0.6 });
}
const SC = { kind: 'scene' };
const SCENES = [{ name: 'Backup', kind: 'folder' }, { name: 'Old', kind: 'folder' }, { name: 'MainMenu.scene', ...SC }, { name: 'Level1.scene', ...SC }, { name: 'Level2.scene', ...SC }, { name: 'Boss.scene', ...SC }, { name: 'Playground.scene', ...SC }];
const P = '/Users/ngcin/GameProjects/svr-test';

function dialogSheet() {
  const W = 1400, M = 40, CW = W - M * 2;
  buf = [];
  text(M, 52, '文件对话框 · 重设计原型', { size: 30, fill: T.textBright, weight: 700 });
  text(M, 82, 'Lemon 编辑器 / FilePicker v2 · 2026-11-26 · 状态：待确认，未编码 · 仍为自绘 ImGui 模态（冒烟可测，不引入系统对话框）· 9 个入口共用', { size: 14, fill: T.pageDim });
  let tx = W - M;
  for (const t of ['参照：Godot 文件对话框', '已选方向：面板 + 文件对话框']) { const wd = tw(t, 13) + 14; tx -= wd; tag(tx, 48, t); tx -= 10; }

  // —— 1 · 主视图 ——
  let y = 132;
  heading(y, '1 · 主视图：打开场景（默认 880×560，可缩放，最小 680×440）', '导航在顶、动作在底；左侧栏 = 快捷位置 / 收藏 / 最近');
  const BW = CW, BH = 770, DW = 880, DH = 560, dx = (BW - DW) / 2, dy = 84;
  const nameFooter = (x, r1, room, label, value, focus) => { text(x, r1 + 18, label, { fill: T.textDim }); field(x + 56, r1, room - 56, value, { focused: focus }); };
  G(M, y + 56, () => {
    fakeEditor(BW, BH);
    G(dx, dy, () => dialog({
      w: DW, h: DH, title: '打开场景', path: `${P}/Scenes`, starred: true, canBack: true, typeLabel: '场景 (*.scene)', here: 'Scenes',
      content: (cw) => tiles(SCENES, { w: cw, sel: new Set(['Level1.scene']) }),
      footer1: (x, r1, room) => nameFooter(x, r1, room, '文件:', 'Level1.scene', true),
    }));
  });
  const ax = M + dx, ay = y + 56 + dy;
  callout(ax - 20, ay + 48, 1, ax + 2, ay + 48);
  callout(ax - 20, ay + 83, 2, ax + 2, ay + 83);
  callout(ax - 20, ay + 230, 3, ax + 2, ay + 230);
  callout(ax + DW + 20, ay + 280, 4, ax + DW - 2, ay + 280);
  callout(ax + DW - 150, ay + DH + 22, 5, ax + DW - 150, ay + DH + 2);
  y = y + 56 + BH + 72;

  // —— 2 · 模式 ——
  heading(y, '2 · 四种模式（640×440 = 小于最小尺寸的挤压态，仍可用）', '同一骨架，只换底部条左段、类型下拉与主按钮');
  const VW = 640, VH = 440, VX = [M, M + 680];
  let vy = y + 56;
  const vtile = (x, yy, title, fn) => { text(x, yy, title, { size: 15, fill: T.pageText }); G(x, yy + 10, () => fn()); };
  vtile(VX[0], vy, '2.1 目录模式（打开项目 / 新建项目父目录 / 打包输出 / 新建脚本位置）', () => dialog({
    w: VW, h: VH, title: '选择打包输出目录', path: P, canBack: true, type: false, primary: '选择此目录', starred: true, atRoot: false,
    content: (cw) => tiles(['Assets', 'Builds', 'Data', 'Scenes', 'Scripts', 'Prefabs'].map((s) => ({ name: s, kind: 'folder' })), { w: cw, sel: new Set(['Builds']) }),
    footer1: (x, r1) => { text(x, r1 + 18, '目录:', { fill: T.textDim }); text(x + 56, r1 + 18, 'svr-test  ·  主按钮 = 当前所在目录', { size: 13, fill: T.textDim }); },
  }));
  const frames = ['spark', 'dust', 'trail', 'ring', 'spark', 'coin', 'slime', 'tile'].map((k, i) => ({ name: `fx_${String(i).padStart(2, '0')}.png`, kind: 'sprite', pix: PIX[k], dim: '64×64' }));
  vtile(VX[1], vy, '2.2 多选图片模式（动画工作台「从图片创建」两个入口）', () => dialog({
    w: VW, h: VH, title: '选择帧图片', path: `${P}/Assets/Sprites/Hero/FX`, canBack: true, typeLabel: '图片 (*.png, *.jpg …)',
    content: (cw) => tiles(frames, { w: cw, sel: new Set(['fx_00.png', 'fx_02.png', 'fx_03.png']) }),
    footer1: (x, r1) => { text(x, r1 + 18, '已选 3 项', { size: 13 }); text(x + 70, r1 + 18, 'Shift 连选 · Ctrl 加选 · Ctrl+A 全选 · 双击确认', { size: 13, fill: T.textDim }); },
  }));
  vy += VH + 20 + 44;
  vtile(VX[0], vy, '2.3 保存模式 + 覆盖二次确认（现状：静默覆盖）', () => dialog({
    w: VW, h: VH, title: '另存场景', path: `${P}/Scenes`, canBack: true, starred: true, typeLabel: '场景 (*.scene)', here: 'Scenes',
    content: (cw) => tiles(SCENES.slice(0, 5), { w: cw, sel: new Set(['Level1.scene']) }),
    footer1: (x, r1, room) => nameFooter(x, r1, room, '文件名:', 'Level1', true),
    footer2: (r2, w) => {
      text(14, r2 + 19, '“Level1.scene” 已存在，覆盖后无法恢复', { size: 13, fill: T.warn });
      let bx = w - 14;
      bx -= button(0, r2, '覆盖保存', { right: bx, h: 28, w: 108, fill: T.stop, color: '#FFFFFF' });
      bx -= 10; button(0, r2, '取消', { right: bx, h: 28, w: 88 });
    },
  }));
  vtile(VX[1], vy, '2.4 类型下拉展开：多一个「所有文件」—— 非匹配项灰显、不可选', () => dialog({
    w: VW, h: VH, title: '打开场景', path: `${P}/Scenes`, canBack: true, typeLabel: '所有文件 (*)', here: 'Scenes',
    content: (cw) => tiles([...SCENES.slice(0, 5), { name: 'notes.txt', kind: 'file' }], { w: cw, sel: new Set(['Level1.scene']), dimmed: new Set(['notes.txt']) }),
    footer1: (x, r1, room) => nameFooter(x, r1, room, '文件:', 'Level1.scene'),
    overlay: (w, h) => {
      const px = w - 14 - TYPE_W, py = h - D_FOOT + 10 - 4 - 68;
      rect(px + 2, py + 3, TYPE_W, 68, { fill: '#000000', op: 0.35, r: 4 });
      rect(px, py, TYPE_W, 68, { fill: T.popup, r: 3, stroke: T.border });
      rect(px + 3, py + 30, TYPE_W - 6, 26, { fill: T.bgHover, r: 3 });
      icon('check', px + 12, py + 8, 16, T.text, 1.5); text(px + 36, py + 21, '场景 (*.scene)', { size: 13, fill: T.textDim });
      text(px + 36, py + 51, '所有文件 (*)', { size: 13 });
    },
  }));
  vy += VH + 20 + 64;

  // —— 3 · 列表视图 + 筛选 ——
  heading(vy, '3 · 列表视图 + 文件名筛选', '工具条右侧：显示隐藏文件 · 筛选 · 排序 · 网格 | 列表；列表替代现状的「[目录] 纯文本行」');
  const LW = 880, LH = 440, spr = (name, size, time) => ({ name, kind: 'sprite', size, time });
  G(M, vy + 56, () => dialog({
    w: LW, h: LH, title: '导入文件', path: `${P}/Assets/Sprites`, canBack: true, canFwd: true, view: 'list', filterOn: true, filter: 'hero', type: false, primary: '导入',
    content: (cw) => dlist([
      { name: 'Enemy', kind: 'folder' }, { name: 'FX', kind: 'folder' }, { name: 'Hero', kind: 'folder' },
      spr('hero_idle.png', '2 KB', '11-26 20:14'), spr('hero_run.png', '1 KB', '11-26 20:14'), spr('hero_jump.png', '2 KB', '11-25 17:03'),
      spr('hero_attack.png', '3 KB', '11-25 17:03'), spr('hero_sheet.png', '12 KB', '11-20 09:12'), spr('hero_banner.png', '4 KB', '11-20 09:12'),
    ], { w: cw, sel: new Set(['hero_idle.png']) }),
    footer1: (x, r1, room) => nameFooter(x, r1, room, '文件:', 'hero_idle.png'),
  }));
  vy += 56 + LH + 72;

  // —— 图例 ——
  heading(vy, '图例 · 对应决策点');
  const L = [
    '① 导航条：后退 / 前进 / 上级 · 路径栏（可编辑，回车直达，非法路径红字）',
    '    · 刷新 · 收藏当前目录（★）· 新建文件夹',
    '② 工具条：显示隐藏文件 · 筛选文件名 · 排序（名称 / 修改时间 / 大小）· 网格 | 列表',
    '③ 侧栏：快捷位置（主目录 / 项目）· 收藏（右键取消）· 最近（最多 10 条）',
    '    收藏与最近持久化到 editor-settings.json',
    '④ 内容区：与资源面板同一套网格 / 列表渲染；缩略图沿用 2026-10-13 定稿（整图等比居中）；',
    '    选中 = 主题蓝 18% + 2px 描边（不变）',
    '⑤ 底部条：文件名（或 已选 N 项 / 当前目录）· 类型下拉 · 取消 + 主按钮',
    '    （打开 / 保存 / 导入 / 选择此目录）',
    '键盘：Enter = 主按钮 · Esc = 取消（现状只能点 ×）· Ctrl/Cmd+L = 聚焦路径栏 · Backspace = 上级',
  ];
  const D = [
    ['D14', '结构 = 导航条 / 工具条 / 侧栏 / 内容 / 底部条；640×420 → 880×560'], ['D15', '增强件：收藏 / 最近 / 显示隐藏 / 筛选 / 排序 / 类型下拉 /'],
    [null, 'Esc·Enter / 保存覆盖二次确认（可整体砍）'], ['D16', '网格与列表两处共用一套内容视图'],
    ['D17', '新增自绘图标约 12 枚（不引图标字体，沿 M4.7 D1）'], ['D18', '默认停靠布局不动'],
  ];
  let ly = vy + 44, dy2 = vy + 44;
  for (const s of L) { text(M, ly, s, { size: 14, fill: T.pageText }); ly += 26; }
  for (const [k, s] of D) { if (k) tag(M + 700, dy2, k); text(M + 752, dy2, s, { size: 14, fill: T.pageText }); dy2 += 26; }
  return sheet(W, Math.max(ly, dy2) + 24, buf.join('\n'), 'Lemon 文件对话框重设计原型');
}

writeFileSync(join(here, 'prototype-panel.svg'), panelSheet());
writeFileSync(join(here, 'prototype-file-dialog.svg'), dialogSheet());
console.log('ok: prototype-panel.svg · prototype-file-dialog.svg');
