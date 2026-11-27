#!/usr/bin/env node
// Lemon 编辑器 · 多层瓦片地图 —— 编辑器 UI 设计稿生成器（零依赖，仅设计稿用）。
// 用法（仓库根执行）：node docs/TilemapLayers/build-prototypes.mjs
// 产物：prototype-overview.svg（总览 + 叠放模型）· prototype-hierarchy.svg（层级：图层组与层行）
//      prototype-tile-palette.svg（瓦片面板：图层条）· prototype-inspector-layer.svg（检查器：图层页）
// 配色 = Editor/Tooling/Theme.h 令牌换算的 0–255 十六进制（与 docs/AssetBrowser/build-prototypes.mjs
//      同表，主题改动时同步这里）；面板内既有字面量色（TilePalettePanel.cpp 等）单列于 P。
// 度量 = ImGui 1.92.9 + Theme.cpp 实值：控件高 24（16px 字 + FramePadding.y 4×2）· 行距 6 · 列距 8 ·
//      窗口内距 8 · 树行高 24 / 行距 30 · 树缩进 21 · 停靠标签栏 30；
//      默认布局 1600×900：左 20%（320）/ 右 25%（320）/ 中央下 30%。
// 排序模型 = sortingLayer → order → 创建序（通用做法；渲染排序改版是前置，spike 结论与数字见
//      docs/Reports/2026-11-27-sort-exact-spike.md）。没有排序带和层数上限；「实体」分隔线只是编辑器
//      对 order 取值的约定：线下层自 −32768 起向上 +1，线上层自 32767 起向下 −1。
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
// 面板内既有字面量色（非主题令牌）：hoverRow = kSelectRow×1.15@α.75 合成；其余取自 TilePalettePanel.cpp
const P = {
  hoverRow: '#2B4F71', banner: '#F0C759', err: '#F05959', ok: '#73CC73', tool: '#4C91D9',
  bEmpty: '#F2CC59', bSolid: '#F26666', bGroup: '#8CBFF2',
};
const FONT = "-apple-system,'PingFang SC','Helvetica Neue','Microsoft YaHei',sans-serif";

// ---------- 基础绘制 ----------
let buf = [], defs = [], clipSeq = 0;
const push = (s) => buf.push(s);
const G = (x, y, fn) => push(`<g transform="translate(${n(x)} ${n(y)})">\n${capture(fn)}\n</g>`);
const GS = (x, y, s, fn) => push(`<g transform="translate(${n(x)} ${n(y)}) scale(${n(s)})">\n${capture(fn)}\n</g>`);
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
  if (o.dash) a += ` stroke-dasharray="${o.dash}"`;
  push(`<rect ${a}/>`);
}
function line(x1, y1, x2, y2, o = {}) {
  push(`<line x1="${n(x1)}" y1="${n(y1)}" x2="${n(x2)}" y2="${n(y2)}" stroke="${o.stroke ?? T.border}" stroke-width="${o.sw ?? 1}"${o.op != null ? ` opacity="${o.op}"` : ''}${o.dash ? ` stroke-dasharray="${o.dash}"` : ''} stroke-linecap="${o.cap ?? 'butt'}"/>`);
}
function circle(cx, cy, r, o = {}) {
  push(`<circle cx="${n(cx)}" cy="${n(cy)}" r="${n(r)}" fill="${o.fill ?? 'none'}"${o.stroke ? ` stroke="${o.stroke}" stroke-width="${o.sw ?? 1}"` : ''}/>`);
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
// 按显示宽度折行：中文逐字可断，拉丁词 / 路径整体不断
function wrap(s, max, size = 15) {
  if (Array.isArray(s)) return s; // 调用方显式分行
  // 分支：① CJK 单字 ② 非空白且非 CJK 的连续串（英文词 / 数字 / 路径）③ 空白
  const raw = s.match(/[\u2E80-\uFFFF]|[^\s\u2E80-\uFFFF]+|\s+/g) ?? [];
  // 收尾标点不另起一行：并入前一 token（宁可使该行略宽）
  const toks = [];
  for (const t of raw) {
    const prev = toks[toks.length - 1];
    if (prev !== undefined && prev.trim() && /^[，；。、：？！）」』】…]/.test(t)) toks[toks.length - 1] = prev + t;
    else toks.push(t);
  }
  const out = [];
  let cur = '';
  for (const t of toks) {
    if (cur && tw((cur + t).trim(), size) > max) { out.push(cur.trimEnd()); cur = t.trimStart(); }
    else cur += t;
  }
  if (cur) out.push(cur);
  return out;
}

// ---------- 图标（16×16 网格；对应实现期自绘图集的新增枚举） ----------
const ICONS = {
  chevR: '<polyline points="6,4 10,8 6,12"/>',
  chevD: '<polyline points="4,6 8,10 12,6"/>',
  plus: '<line x1="8" y1="3.5" x2="8" y2="12.5"/><line x1="3.5" y1="8" x2="12.5" y2="8"/>',
  close: '<line x1="4.5" y1="4.5" x2="11.5" y2="11.5"/><line x1="11.5" y1="4.5" x2="4.5" y2="11.5"/>',
  check: '<polyline points="3.5,8.5 6.5,11.5 12.5,4.5"/>',
  cursor: '<path d="M4 2l8 7-4.2.6 2.4 4.4-1.8 1-2.4-4.5L3.5 13z" fill="currentColor" stroke="none"/>',
  play: '<polygon points="5.5,3.5 12.5,8 5.5,12.5" fill="currentColor" stroke="none"/>',
  pause: '<line x1="5.5" y1="4" x2="5.5" y2="12" stroke-width="2.4"/><line x1="10.5" y1="4" x2="10.5" y2="12" stroke-width="2.4"/>',
  step: '<polygon points="3.5,4 9,8 3.5,12" fill="currentColor" stroke="none"/><line x1="12" y1="4" x2="12" y2="12" stroke-width="2.4"/>',
  // —— 多层瓦片地图新增字形 ——
  layers: '<path d="M8 2 14 5.2 8 8.4 2 5.2z"/><polyline points="2,8.2 8,11.4 14,8.2"/><polyline points="2,11 8,14.2 14,11"/>', // 「瓦片地图」组
  layer: '<path d="M8 4.5 13.5 7.5 8 10.5 2.5 7.5z"/>',                                                            // 单层
  eye: '<path d="M1.8 8s2.3-4.2 6.2-4.2S14.2 8 14.2 8s-2.3 4.2-6.2 4.2S1.8 8 1.8 8z"/><circle cx="8" cy="8" r="1.9"/>',
  eyeOff: '<path d="M1.8 8s2.3-4.2 6.2-4.2S14.2 8 14.2 8s-2.3 4.2-6.2 4.2S1.8 8 1.8 8z"/><circle cx="8" cy="8" r="1.9"/><line x1="2.5" y1="13.5" x2="13.5" y2="2.5"/>',
  lock: '<rect x="3.5" y="7" width="9" height="7" rx="1.2"/><path d="M5.5 7V5a2.5 2.5 0 0 1 5 0v2"/>',
  unlock: '<rect x="3.5" y="7" width="9" height="7" rx="1.2"/><path d="M5.5 7V5a2.5 2.5 0 0 1 4.6-1.3"/>',
  // —— 层级行既有类型字形（示意：实体 = 菱形 / 精灵 = 方块，对应 IconKind::Entity / Sprite） ——
  entity: '<path d="M8 2.5 13.5 8 8 13.5 2.5 8z"/>',
  sprite: '<rect x="5" y="5" width="6" height="6"/>',
  script: '<path d="M4 2h5.5L13 5.5V14H4z"/><polyline points="9.5,2 9.5,5.5 13,5.5"/><polyline points="7,8 5.5,10 7,12"/><polyline points="9.5,8 11,10 9.5,12"/>',
  rml: '<polyline points="5.5,4.5 2,8 5.5,11.5"/><polyline points="10.5,4.5 14,8 10.5,11.5"/>',
  // —— Scene 画布右上角工具胶囊（Q/W/E/R + 网格 + 吸附，示意） ——
  move: '<line x1="8" y1="2.5" x2="8" y2="13.5"/><line x1="2.5" y1="8" x2="13.5" y2="8"/><polyline points="6,4.5 8,2.5 10,4.5"/><polyline points="6,11.5 8,13.5 10,11.5"/><polyline points="4.5,6 2.5,8 4.5,10"/><polyline points="11.5,6 13.5,8 11.5,10"/>',
  rotate: '<path d="M13.2 8a5.2 5.2 0 1 1-1.6-3.75"/><polyline points="12.6,1.2 12.6,4.6 9.2,4.6"/>',
  scale: '<rect x="2.5" y="5.5" width="8" height="8" rx="1"/><line x1="8" y1="8" x2="13.5" y2="2.5"/><polyline points="9.5,2.5 13.5,2.5 13.5,6.5"/>',
  grid: '<rect x="2.5" y="2.5" width="4.6" height="4.6" rx="0.8"/><rect x="8.9" y="2.5" width="4.6" height="4.6" rx="0.8"/><rect x="2.5" y="8.9" width="4.6" height="4.6" rx="0.8"/><rect x="8.9" y="8.9" width="4.6" height="4.6" rx="0.8"/>',
  snap: '<path d="M4 2.5v6a4 4 0 0 0 8 0v-6"/><path d="M4 2.5h3v3H4z" fill="currentColor" stroke="none"/><path d="M9 2.5h3v3H9z" fill="currentColor" stroke="none"/>',
};
function icon(name, x, y, size, color = T.text, sw = 1.5, op = 1) {
  push(`<g transform="translate(${n(x)} ${n(y)}) scale(${n(size / 16)})" color="${color}" opacity="${n(op)}"><g fill="none" stroke="currentColor" stroke-width="${n((sw * 16) / size)}" stroke-linecap="round" stroke-linejoin="round">${ICONS[name]}</g></g>`);
}
function caret(x, y, color) { push(`<path d="M${n(x)} ${n(y - 2.5)}h8l-4 5z" fill="${color}"/>`); }

// ---------- 度量 ----------
const FH = 24, GY = 6, GX = 8, PAD = 8, TABH = 30, ROW = 24, ROWP = 30, IND = 21;
const vbase = (y) => y + FH / 2 + 5.8; // 控件内文字基线
const tbase = (y) => y + 13;           // 纯文本行基线

// ---------- 控件 ----------
// ImGui 按钮：文字居中、bgMid、圆角 3；禁用态整体降不透明度
function btn(x, y, label, o = {}) {
  const size = o.size ?? 16, h = o.h ?? FH, padX = o.padX ?? 8;
  const w = o.w ?? padX * 2 + tw(label, size);
  const bx = o.right != null ? o.right - w : x;
  const op = o.disabled ? 0.45 : 1;
  rect(bx, y, w, h, { fill: o.fill ?? T.bgMid, r: 3, op });
  text(bx + (w - tw(label, size)) / 2, vbase(y), label, { size, fill: o.color ?? T.text, op });
  return w;
}
function iconBtn(x, y, name, o = {}) {
  if (o.on || o.hover) rect(x, y, 24, 24, { fill: o.on ? T.accentDim : T.bgHover, r: 3 });
  icon(name, x + 4, y + 4, 16, o.disabled ? T.textDim : (o.color ?? T.text), 1.5, o.disabled ? 0.4 : 1);
  return 24;
}
function field(x, y, w, label, o = {}) { // InputText（hint 态灰字）
  rect(x, y, w, FH, { fill: T.bgMid, r: 3 });
  text(x + 8, vbase(y), fit(label, w - 16), { fill: o.hint ? T.textDim : T.text });
}
function input(x, y, w, label, o = {}) { // 激活态输入框：强调色描边；selectAll = AutoSelectAll 选区
  const op = o.disabled ? 0.45 : 1;
  rect(x, y, w, FH, { fill: T.bgMid, r: 3, stroke: o.active ? (o.error ? T.error : T.accent) : undefined, sw: 1.2, op });
  const tx = x + 8, sw = tw(label);
  if (o.selectAll) rect(tx - 1, y + 3, sw + 2, FH - 6, { fill: T.accentDim });
  text(tx, vbase(y), label, { fill: o.error ? T.error : T.textBright, op });
  if (o.active && !o.selectAll) line(tx + sw + 2, y + 4, tx + sw + 2, y + FH - 4, { stroke: T.textBright, sw: 1.2 });
}
function combo(x, y, w, label, o = {}) { // BeginCombo 预览框
  const op = o.disabled ? 0.45 : 1;
  rect(x, y, w, FH, { fill: T.bgMid, r: 3, op });
  text(x + 8, vbase(y), fit(label, w - 30), { fill: o.color ?? T.text, op });
  caret(x + w - 16, y + FH / 2, T.textDim);
}
function checkbox(x, y, label, o = {}) {
  const op = o.disabled ? 0.45 : 1;
  rect(x, y, FH, FH, { fill: T.bgMid, r: 3, op });
  if (o.on) icon('check', x + 3, y + 3, 18, T.accent, 2.6, op);
  if (label) text(x + FH + 4, vbase(y), label, { op });
}
function radio(x, y, label, on) {
  circle(x + 6, y + FH / 2, 5.5, { stroke: T.text, sw: 1.4 });
  if (on) circle(x + 6, y + FH / 2, 2.8, { fill: T.accent });
  text(x + 19, vbase(y), label);
  return 19 + tw(label);
}
function pill(right, y, label) { // 行尾小徽（DDOL 徽标同款：主强调 22% 底 + 强调色字）
  const w = tw(label, 13) + 12, h = 16;
  rect(right - w, y + (ROW - h) / 2, w, h, { fill: T.accent, op: 0.22, r: 3 });
  text(right - w / 2, y + ROW / 2 + 4.7, label, { size: 13, fill: T.accent, anchor: 'middle' });
}
function badge(x, y, num) {
  push(`<circle cx="${x}" cy="${y}" r="11" fill="${T.accent}"/>`);
  text(x, y + 5, String(num), { anchor: 'middle', size: 13, fill: '#FFFFFF', weight: 700 });
}
function callout(bx, by, num, tx, ty) {
  line(bx + (tx > bx ? 10 : -10), by + (ty > by ? 8 : -8), tx, ty, { stroke: T.accent, sw: 1, op: 0.7 });
  badge(bx, by, num);
}
// 面板右侧标注：面板行右缘 → 徽标 → 折线 → 说明行（说明行等距排列，避免行距过密时文字重叠）
function annotate(panelRight, marks, textX, startY, texts) {
  const bx = panelRight + 26;
  for (const { y, k } of marks) {
    const ty = startY + (k - 1) * 36;
    line(panelRight + 3, y, bx - 11, y, { stroke: T.accent, sw: 1, op: 0.7 });
    push(`<path d="M${n(bx + 11)} ${n(y)}H${n(bx + 34)}V${n(ty)}H${n(textX - 14)}" fill="none" stroke="${T.accent}" stroke-width="1" opacity="0.45"/>`);
    badge(bx, y, k);
    text(textX, ty + 5, texts[k - 1], { size: 15, fill: T.pageText });
  }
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
  return `<svg xmlns="http://www.w3.org/2000/svg" width="${w}" height="${Math.round(h)}" viewBox="0 0 ${w} ${Math.round(h)}" font-family="${FONT}">\n<title>${esc(title)}</title>\n<rect width="${w}" height="${Math.round(h)}" fill="${T.page}"/>\n<defs>\n${defs.join('\n')}\n</defs>\n${inner}\n</svg>\n`;
}
function pageHead(title, sub, tags) {
  text(40, 52, title, { size: 30, fill: T.textBright, weight: 700 });
  text(40, 82, sub, { size: 14, fill: T.pageDim });
  let tx = 1360;
  for (const t of tags) { const wd = tw(t, 13) + 14; tx -= wd; tag(tx, 48, t); tx -= 10; }
}
function sep(x0, x1, y) { line(x0, y + 6.5, x1, y + 6.5); } // Separator：上下各 6 行距 + 1px 线，调用方 y += 13
function veil(w, h) { rect(0, 0, w, h, { fill: '#0A0A0D', op: 0.6 }); } // 模态遮罩（ModalWindowDimBg）
function menu(x, y, items, w = 200) { // ImGui 弹出菜单（现状层级右键菜单无图标列，同款）
  const RH = 24;
  let h = 8;
  for (const it of items) h += it === '-' ? 9 : RH;
  rect(x + 2, y + 3, w, h, { fill: '#000000', op: 0.35, r: 4 });
  rect(x, y, w, h, { fill: T.popup, r: 3, stroke: T.border });
  let cy = y + 4;
  for (const it of items) {
    if (it === '-') { line(x + 8, cy + 4, x + w - 8, cy + 4); cy += 9; continue; }
    const lab = typeof it === 'string' ? it : it.label;
    const col = it.disabled ? T.textDim : (it.danger ? T.error : T.text);
    if (it.hl) rect(x + 4, cy, w - 8, RH, { fill: T.bgHover, r: 2 });
    text(x + 12, vbase(cy), lab, { fill: col, op: it.disabled ? 0.55 : 1 });
    cy += RH;
  }
  return h;
}
function dockTabs(w, labels, active, y = 0) {
  rect(0, y, w, 30, { fill: T.titleBg });
  let x = 0;
  labels.forEach((l, i) => {
    const wd = tw(l) + 48;
    if (i === active) {
      push(`<path d="M${x} ${y + 30}V${y + 6}q0-4 4-4h${wd - 8}q4 0 4 4v24z" fill="${T.tabOn}"/>`);
      icon('chevD', x + 12, y + 7, 16, T.textDim, 1.5);
      text(x + 34, y + 20, l, { fill: T.textBright });
    } else text(x + 24, y + 20, l, { fill: T.textDim });
    x += wd;
  });
  line(0, y + 30.5, w, y + 30.5);
}
function modal(x, y, w, o) { // 自绘模态（标题栏 28 + 正文 + 右下按钮行：主按钮 + 取消）
  const h = 28 + PAD + o.bodyH + GY + FH + PAD;
  rect(x + 3, y + 5, w, h, { fill: '#000000', op: 0.4, r: 4 });
  rect(x, y, w, h, { fill: T.popup, r: 4, stroke: T.border });
  rect(x, y, w, 28, { fill: T.titleBg, r: 4 });
  rect(x, y + 14, w, 14, { fill: T.titleBg });
  text(x + w / 2, y + 19, o.title, { anchor: 'middle', fill: T.textBright });
  icon('close', x + w - 24, y + 6, 16, T.textDim, 1.5);
  o.body(x + PAD, y + 28 + PAD, w - PAD * 2);
  const by = y + 28 + PAD + o.bodyH + GY;
  let r = x + w - PAD;
  r -= btn(0, by, '取消', { right: r, w: 84 });
  btn(0, by, o.primary, { right: r - GX, w: 100, fill: o.danger ? T.stop : T.accentDim, color: o.danger ? '#FFFFFF' : T.textBright, disabled: o.disabled });
  return h;
}
// 状态小图：标题按小图宽度折行，面板画在标题下方。同一行各小图标题行数不同 → rowH 取该行最大折行数留位
let tileExtra = 0;
function tile(x, yy, w, title, fn) {
  const lines = wrap(title, w, 15);
  tileExtra = Math.max(tileExtra, lines.length - 1);
  lines.forEach((s, i) => text(x, yy + i * 22, s, { size: 15, fill: T.pageText }));
  G(x, yy + 12 + (lines.length - 1) * 22, fn);
}
// 一行状态小图的总高：面板高 + 标题占位 + 到下一段的间距；须在该行全部小图画完之后调用
const rowH = (h) => { const e = tileExtra; tileExtra = 0; return h + 12 + 68 + 22 * e; };
function legend(y, LG, D) { // 图例 + 设计点（U = 设计稿内 UI 决策点；已落 ADR-027 D10 / ADR-026 D3）
  heading(y, '图例 · 对应设计点');
  let ly = y + 44, dy = y + 44;
  for (const s of [...LG, '设计点 U* 的权威文本 = ADR-027 D10（U18 = ADR-026 D3）']) { for (const ln of wrap(s, 660, 14)) { text(40, ly, ln, { size: 14, fill: T.pageText }); ly += 22; } ly += 4; }
  for (const [k, s] of D) { tag(740, dy, k); text(792, dy, s, { size: 14, fill: T.pageText }); dy += 26; }
  return Math.max(ly, dy);
}
function decided(y, R) { // 已裁决：标绿。每项 = [编号, 本稿, 未取的另一案, 落点]；落点 = ADR 决策号
  heading(y, '已裁决（2026-11-27 用户拍板「都按推荐」）');
  let yy = y + 44;
  for (const [k, s, alt, ref] of R) {
    tag(40, yy, k, '#1F3D2A', T.ok);
    text(92, yy, s, { size: 14, fill: T.pageText });
    yy += 24;
    const tail = `落点 ${ref}` + (alt ? ` · 未取：${alt}` : '');
    for (const ln of wrap(tail, 1260, 14)) { text(92, yy, ln, { size: 14, fill: T.pageDim }); yy += 22; }
    yy += 10;
  }
  return yy + 10;
}

// ---------- 像素素材（示意瓦片 / 角色：12×12 字符画；<defs> 定义一次，<use> 复用） ----------
function pixel(x, y, rows, pal, cell) {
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
function lcg(seed) { let s = seed >>> 0; return () => ((s = (s * 1664525 + 1013904223) >>> 0) / 4294967296); }
function noiseRows(seed, density = 0.13) { // 'a' 底色 + 'b'/'c' 杂点（草 / 水 / 土 / 石通用）
  const r = lcg(seed), rows = [];
  for (let j = 0; j < 12; j++) {
    let s = '';
    for (let i = 0; i < 12; i++) { const v = r(); s += v < density ? 'b' : v < density * 1.7 ? 'c' : 'a'; }
    rows.push(s);
  }
  return rows;
}
// 上层物件叠在草地底上：'.' 透出底色字符
const over = (base, ov) => ov.map((row, j) => [...row].map((ch, i) => (ch === '.' ? base[j][i] : ch)).join(''));
const SPR = {
  tree: ['....kkkk....', '..kkLLLLkk..', '.kLLTLLLLTk.', '.kLTLLLLLLk.', 'kLLLLLTLLLLk', 'kLTLLLLLLLLk', '.kLLLLTLLLk.', '..kkLLLLkk..', '....kkkk....', '.....RR.....', '.....RR.....', '....RRR.....'],
  bush: ['............', '............', '............', '............', '............', '....kkkk....', '..kkLLLLkk..', '.kLLTLLLLLk.', 'kLLLLLLTLLLk', 'kLTLLLLLLLLk', '.kkkkkkkkkk.', '............'],
  rock: ['............', '............', '............', '............', '.....GGGG...', '...GGgggGG..', '..GgggggGGG.', '..GgggGGGGG.', '.GGgGGGGGGG.', '.GGGGGGGGGG.', '..GGGGGGGG..', '............'],
  flowerA: ['............', '............', '....Y.......', '...YWY......', '....Y....Y..', '........YWY.', '....Y....Y..', '...YWY......', '....Y.......', '............', '..Y.........', '.YWY........'],
  flowerB: ['............', '.......P....', '......PWP...', '.......P....', '..P.........', '.PWP........', '..P....P....', '.......PWP..', '..P....P....', '.PWP........', '..P.........', '............'],
  stump: ['............', '............', '............', '............', '............', '....SSSS....', '...SssssS...', '...SsNNsS...', '....NNNN....', '....NNNN....', '...NNNNNN...', '............'],
  fence: ['............', '............', '............', '............', '...N....N...', 'NNNNNNNNNNNN', '...N....N...', '............', 'NNNNNNNNNNNN', '...N....N...', '...N....N...', '............'],
  wall: ['BBBBBBBMMMMBB', 'BBBBBBBMMMMBB', 'MMMMMMMMMMMMM', 'BBBMMMMBBBBBB', 'BBBMMMMBBBBBB', 'MMMMMMMMMMMMM', 'BBBBBBBMMMMBB', 'BBBBBBBMMMMBB', 'MMMMMMMMMMMMM', 'BBBMMMMBBBBBB', 'BBBMMMMBBBBBB', 'MMMMMMMMMMMMM'],
  rain0: ['.....Q......', '....Q.......', '...Q........', '..Q.........', '.Q.......Q..', '........Q...', '.......Q....', '......Q.....', '.....Q......', '.Q..........', '............', '............'],
  rain1: ['..Q.........', '.Q.......Q..', '........Q...', '.......Q....', '......Q.....', '.....Q......', '.Q..........', '....Q.......', '...Q........', '..Q.........', '.Q.......Q..', '............'],
};
const SPR_PAL = {
  a: '#5FA83F', b: '#4E8F33', c: '#6FC34E', // 草地底
  k: '#24622D', L: '#3C9449', T: '#2F7A3A', R: '#5B3D22', G: '#7A7E86', g: '#A2A6AD',
  Y: '#F2C94C', W: '#FFFFFF', P: '#E070A0', S: '#C9A44A', s: '#B08F3A', N: '#6B4A2B', B: '#8C7B6B', M: '#5E544B',
  Q: '#BFE3FF', // 雨丝（R 已被树干占用）
};
const HERO = ['............', '...HHHHHH...', '..HHHHHHHH..', '..HSSSSSSH..', '..HSKSSKSS..', '...SSSSSS...', '....SSSS....', '..RRRRRRRR..', '.SRRRRRRRRS.', '.SRRRRRRRRS.', '...DD..DD...', '...BB..BB...'];
const HERO_PAL = { H: '#4A3123', S: '#F0C69A', K: '#1B1B1F', R: '#D9583F', D: '#30435F', B: '#6B4A2B' };
function defSprite(id, rows, pal) { defs.push(`<g id="${id}">${capture(() => pixel(0, 0, rows, pal, 1))}</g>`); }
function useTile(id, x, y, size) { push(`<use href="#${id}" transform="translate(${n(x)} ${n(y)}) scale(${n(size / 12)})"/>`); }
function defineTiles() {
  const bases = {
    grass: [{ a: '#5FA83F', b: '#4E8F33', c: '#6FC34E' }, [11, 23, 37]],
    water: [{ a: '#3E7FB8', b: '#2F6AA0', c: '#5A9BD0' }, [5, 19]],
    dirt: [{ a: '#8A6A43', b: '#735634', c: '#9C7B50' }, [9]],
  };
  for (const [kind, [pal, seeds]] of Object.entries(bases)) seeds.forEach((s, i) => defSprite(`${kind}${i}`, noiseRows(s, kind === 'water' ? 0.1 : 0.13), pal));
  const g = [noiseRows(11), noiseRows(23), noiseRows(37)];
  const put = (name, i, seed) => defSprite(`${name}${i}`, over(g[seed], SPR[name]), SPR_PAL);
  put('tree', 0, 0); put('tree', 1, 1); put('bush', 0, 1); put('bush', 1, 2); put('rock', 0, 0); put('rock', 1, 2);
  put('flowerA', 0, 1); put('flowerB', 0, 2); put('stump', 0, 0); put('fence', 0, 1);
  defSprite('wall0', SPR.wall, SPR_PAL);
  defSprite('rain0', SPR.rain0, SPR_PAL); defSprite('rain1', SPR.rain1, SPR_PAL);
  defSprite('hero0', HERO, HERO_PAL);
}

// ---------- 示例数据 ----------
// 叠放序（上 = 盖在上面）；null = 「实体」分隔线。排序 = sortingLayer → order → 创建序（通用做法，无排序带）。
// order 是普通数值，由编辑器按列表序维护：线下层自 −32768 起向上 +1，线上层自 32767 起向下 −1；
// 实体的 order 落在两段之间（默认 0；勾「按 Y 排序」时 = 世界 Y）
const L = {
  ground: { idx: 1, name: 'Ground', order: -32768, above: false, on: true, locked: false, tiles: 2560, ts: 'ground.tileset' },
  decoration: { idx: 2, name: 'Decoration', order: -32767, above: false, on: true, locked: false, tiles: 312, ts: 'deco.tileset' },
  collision: { idx: 3, name: 'Collision', order: -32766, above: false, on: true, locked: true, tiles: 148, ts: 'walls.tileset' },
  weather: { idx: 4, name: 'Weather', order: 32767, above: true, on: true, locked: false, tiles: 640, ts: 'weather.tileset' },
};
const STACK = [L.weather, null, L.collision, L.decoration, L.ground];
const ENT = [
  { kind: 'ent', label: 'Player', icon: 'sprite', open: true },
  { kind: 'ent', label: 'Camera', icon: 'entity', leaf: true, level: 1 },
  { kind: 'ent', label: 'Weapon', icon: 'sprite', leaf: true, level: 1 },
  { kind: 'ent', label: 'Enemies', icon: 'entity', open: true },
  { kind: 'ent', label: 'Slime', icon: 'sprite', leaf: true, level: 1 },
  { kind: 'ent', label: 'Bat', icon: 'sprite', leaf: true, level: 1 },
  { kind: 'ent', label: 'GameFlow', icon: 'script', leaf: true },
  { kind: 'ent', label: 'WaveDirector', icon: 'script', leaf: true },
  { kind: 'ent', label: 'HUD', icon: 'rml', leaf: true },
  { kind: 'ent', label: 'Light', icon: 'entity', leaf: true },
];
// sel = 选中对象（图层名或实体名）；patch 按图层名覆盖层行状态
function newRows(sel = 'Decoration', patch = {}) {
  const lay = (key, extra = {}) => ({ kind: 'layer', ...L[key], sel: sel === L[key].name, active: key === 'decoration', ...extra });
  const layers = [lay('weather', patch.weather), { kind: 'divider' }, lay('collision', patch.collision), lay('decoration', patch.decoration), lay('ground', patch.ground)];
  return [{ kind: 'group', count: 4, ...patch.group }, ...layers, ...ENT.map((e) => ({ ...e, sel: sel === e.label }))];
}

// ============ 层级面板 ============
function treeRow(x, y, w, o) {
  if (o.sel || o.hover) rect(x, y, w, ROW, { fill: o.sel ? T.selRow : P.hoverRow, r: 3 });
  if (!o.leaf) icon(o.open ? 'chevD' : 'chevR', x + 8, y + 4, 16, T.textDim, 1.5);
  if (o.icon) icon(o.icon, x + 24.6, y + 4.8, 14.4, o.iconColor ?? T.text, 1.7);
  text(x + 41, y + 17.8, fit(o.label, w - 41 - 110), { fill: o.sel ? T.textBright : (o.dim ? T.textDim : T.text) });
}
function divider(x, y, w, label = '实体') { // 组内分隔线：线上 = 盖在实体上，线下 = 垫在实体下
  const ly = y + 6, wd = tw(label, 13), cx = x + w / 2;
  line(x + 4, ly + 0.5, cx - wd / 2 - 8, ly + 0.5);
  line(cx + wd / 2 + 8, ly + 0.5, x + w - 4, ly + 0.5);
  text(cx, ly + 4.5, label, { size: 13, fill: T.textDim, anchor: 'middle' });
}
function layerRow(x, y, w, r) {
  const sel = !!r.sel, hidden = r.on === false;
  if (sel || r.hover) rect(x, y, w, ROW, { fill: sel ? T.selRow : P.hoverRow, r: 3 });
  push(`<g opacity="${r.drag ? 0.4 : 1}">`);
  icon('layer', x + 24.6, y + 4.8, 14.4, hidden ? T.textDim : T.text, 1.7);
  text(x + 41, y + 17.8, fit(r.name, w - 41 - 130), { fill: sel ? T.textBright : (hidden ? T.textDim : T.text) });
  if (r.active) pill(x + w - 56, y, '活动');
  icon(r.on !== false ? 'eye' : 'eyeOff', x + w - 46, y + 4, 16, r.on !== false ? T.text : T.textDim, 1.5, r.on !== false ? 1 : 0.6);
  icon(r.locked ? 'lock' : 'unlock', x + w - 22, y + 4, 16, T.text, 1.5, r.locked ? 1 : 0.32);
  push('</g>');
}
function dropLine(x, y, w) { // 拖序插入线
  line(x, y, x + w, y, { stroke: T.accent, sw: 2 });
  push(`<path d="M${n(x)} ${n(y - 4)}l-5 4 5 4z" fill="${T.accent}"/><path d="M${n(x + w)} ${n(y - 4)}l5 4-5 4z" fill="${T.accent}"/>`);
}
function chip(x, y, label) { // 拖动载荷（ImGui DragDropSource 跟随光标）
  const w = tw(label) + 16;
  rect(x + 2, y + 3, w, 22, { fill: '#000000', op: 0.4, r: 3 });
  rect(x, y, w, 22, { fill: T.popup, r: 3, stroke: T.border });
  text(x + 8, y + 16, label);
}
function hierTree(w, o) { // 树滚动区内容；返回各行 y（供浮层定位）
  const x0 = 2 * PAD, rw = w - 4 * PAD, at = {};
  let y = o.top + PAD;
  for (const r of o.rows) {
    if (r.kind === 'group') {
      at.group = y;
      treeRow(x0, y, rw, { open: r.open !== false, icon: 'layers', iconColor: T.accent, label: '瓦片地图', hover: r.hover });
      text(x0 + 41 + tw('瓦片地图') + 8, y + 17.8, `(${r.count})`, { fill: T.textDim });
      if (!r.play) { rect(x0 + rw - 24, y + 2, 22, 20, { fill: T.bgMid, r: 3 }); icon('plus', x0 + rw - 21, y + 5, 14, T.text, 1.5); }
      y += ROWP;
      if (r.open === false) continue;
    } else if (r.kind === 'divider') { at.divider = y; divider(x0 + IND, y, rw - IND); y += 18; }
    else if (r.kind === 'layer') {
      at[r.name] = y;
      layerRow(x0 + IND, y, rw - IND, r);
      y += ROWP;
      if (r.rename) { input(x0 + IND, y, rw - IND, r.rename, { active: true, selectAll: true }); y += ROWP; }
    } else if (r.kind === 'drop') { at.drop = y + 3; dropLine(x0 + IND, y + 3, rw - IND); y += 6; }
    else if (r.kind === 'ent') {
      at[r.label] = y;
      const lv = r.level ?? 0;
      treeRow(x0 + IND * lv, y, rw - IND * lv, r);
      y += ROWP;
    } else if (r.kind === 'label') { // Play 态场景组头（现状 drawGroup：文字 + 分隔线）
      text(x0, y + 13, r.text, { fill: T.accent, op: 0.9 });
      sep(x0, x0 + rw, y + 19);
      y += 19 + 13;
    }
  }
  return at;
}
function hierBody(w, h, o = {}) { // 标签栏下方的窗口体（局部坐标）；行位写入 o.pos
  rect(0, 0, w, h, { fill: T.bgDeep });
  const cw = w - PAD * 2, sw = cw - 118;
  field(PAD, PAD, sw, o.search ?? '搜索实体名…', { hint: !o.search });
  btn(PAD + sw + GX, PAD, '+ 创建');
  const sy = PAD + FH + GY;
  sep(4, w - 4, sy);
  const ty = sy + 1 + GY;
  clipped(PAD, ty, cw, h - ty - PAD, () => { o.pos = hierTree(w, { ...o, top: ty }); });
  if (o.overlay) o.overlay(w, h, o.pos);
}
function hierPanel(w, h, o = {}) {
  dockTabs(w, ['层级'], 0);
  G(0, TABH, () => hierBody(w, h - TABH, o));
}

// ============ 瓦片面板 ============
const TOOLS = [['select', '选择'], ['brush', '笔刷'], ['rect', '矩形'], ['flood', '洪水'], ['pick', '取色'], ['erase', '擦除']];
// 示例 tileset 的 tiles[] 下标：0 = 空瓦；s = solid；g = 自动瓦组
const mk = (names) => [null, ...names.map((x) => (Array.isArray(x) ? x : [x, {}]))];
const TILESETS = {
  deco: mk([['tree0', { g: 1 }], ['tree1', { g: 1 }], ['bush0', { g: 1 }], ['bush1', { g: 1 }], ['rock0', { s: 1 }], ['rock1', { s: 1 }], 'flowerA0', 'flowerB0', 'stump0', 'fence0', ['tree0', { g: 1 }], ['bush0', { g: 1 }], 'flowerA0', ['rock0', { s: 1 }], ['tree1', { g: 1 }], 'fence0', ['bush1', { g: 1 }], 'stump0', 'flowerB0', ['rock1', { s: 1 }]]),
  walls: mk([['wall0', { s: 1 }], ['wall0', { s: 1 }], ['wall0', { s: 1 }], ['wall0', { s: 1 }], ['wall0', { s: 1 }], ['wall0', { s: 1 }], ['wall0', { s: 1 }], ['wall0', { s: 1 }], ['wall0', { s: 1 }], ['wall0', { s: 1 }], ['wall0', { s: 1 }], ['wall0', { s: 1 }], ['wall0', { s: 1 }], ['wall0', { s: 1 }], ['wall0', { s: 1 }], ['wall0', { s: 1 }], ['wall0', { s: 1 }], ['wall0', { s: 1 }], ['wall0', { s: 1 }], ['wall0', { s: 1 }]]),
  weather: mk(['rain0', 'rain1', 'rain0', 'rain1', 'rain0', 'rain1', 'rain0', 'rain1', 'rain0', 'rain1', 'rain0', 'rain1', 'rain0', 'rain1', 'rain0', 'rain1', 'rain0', 'rain1', 'rain0', 'rain1']),
};
const TS_DIR = { deco: 'deco', walls: 'walls', weather: 'weather', ground: 'ground' };
function tileGrid(x, y, w, o = {}) { // BeginChild("##tilegrid", 196) + 36×36 InvisibleButton 格
  const E = 36, cols = Math.max(1, Math.floor((w - PAD * 2 + GX) / (E + GX))), tiles = o.tiles ?? TILESETS.deco, sel = o.selTile ?? 3;
  rect(x, y, w, 196, { fill: T.bgDeep, r: 4, stroke: T.border });
  tiles.forEach((t, i) => {
    const cx = x + PAD + (i % cols) * (E + GX), cy = y + PAD + Math.floor(i / cols) * (E + GX);
    if (!t) text(cx + 3, cy + 14, '空', { size: 13, fill: P.bEmpty }); // 空瓦角标（黄）
    else {
      useTile(t[0], cx, cy, E);
      if (t[1].s) text(cx + E - 19, cy + 14, '墙', { size: 13, fill: P.bSolid }); // solid 角标（红）
      if (t[1].g) text(cx + 2, cy + E - 4, `g${t[1].g}`, { size: 13, fill: P.bGroup }); // 组角标
    }
    if (i === sel) rect(cx, cy, E, E, { stroke: P.tool, sw: 2 }); // 选中 = 2px 描边
  });
  const last = tiles.length, px = x + PAD + (last % cols) * (E + GX), py = y + PAD + Math.floor(last / cols) * (E + GX);
  rect(px, py, E, E, { r: 4, stroke: '#738CA6', sw: 1.5, op: 0.6 }); // 「+」尾格（M9 S2 追加式添加）
  text(px + E / 2, py + E / 2 + 5.5, '+', { anchor: 'middle', fill: '#99B3CC' });
}
function layerMenu(x, y, w, layers, activeName) { // 图层下拉（ImGui 弹出：叠放序列表 + 「实体」分隔线 + 行尾眼睛 / 锁 + 新建入口）
  const RH = 26;
  let h = 6;
  for (const r of layers) h += r === null ? 14 : RH;
  h += 9 + RH + 6;
  rect(x + 2, y + 3, w, h, { fill: '#000000', op: 0.35, r: 4 });
  rect(x, y, w, h, { fill: T.popup, r: 3, stroke: T.border });
  let cy = y + 3;
  for (const r of layers) {
    if (r === null) { divider(x + 4, cy, w - 8); cy += 14; continue; }
    const on = r.name === activeName;
    if (on) rect(x + 3, cy, w - 6, RH, { fill: T.selRow, r: 2 });
    icon('layer', x + 10, cy + 5, 16, r.on === false ? T.textDim : T.text, 1.5);
    text(x + 34, vbase(cy), r.name, { fill: r.on === false ? T.textDim : (on ? T.textBright : T.text) });
    icon(r.on !== false ? 'eye' : 'eyeOff', x + w - 56, cy + 5, 16, r.on !== false ? T.text : T.textDim, 1.5, r.on !== false ? 1 : 0.6);
    icon(r.locked ? 'lock' : 'unlock', x + w - 30, cy + 5, 16, T.text, 1.5, r.locked ? 1 : 0.32);
    cy += RH;
  }
  line(x + 4, cy + 4, x + w - 4, cy + 4);
  cy += 9;
  icon('plus', x + 10, cy + 5, 16, T.text, 1.5);
  text(x + 34, vbase(cy), '新建图层…');
  return h;
}
// o.blocked：'locked' | 'off' —— 活动图层不可绘制的原因；行位写入 o.pos
function paletteBody(w, h, o = {}) {
  rect(0, 0, w, h, { fill: T.bgDeep });
  const cw = w - PAD * 2, act = o.active ?? L.decoration, pos = (o.pos = {});
  let y = PAD;
  if (o.playing) { text(PAD, tbase(y), 'Play 中只读（停止后可编辑）', { fill: P.banner }); y += 22; }
  pos.map = y;
  text(PAD, tbase(y), `地图 64×40 · 格 32 · ${STACK.filter((s) => s).length} 层`); y += 22;
  text(PAD, tbase(y), `tileset：${act.ts} · 已画 ${act.tiles.toLocaleString('en-US')} 格`, { fill: T.textDim }); y += 22;
  pos.layer = y;
  text(PAD, vbase(y), '图层');
  const lockX = w - PAD - 18, eyeX = lockX - 26;
  combo(PAD + 40, y, eyeX - GX - PAD - 40, act.name, { disabled: o.playing });
  icon(act.on !== false ? 'eye' : 'eyeOff', eyeX, y + 4, 16, act.on !== false ? T.text : T.textDim, 1.5, act.on !== false ? 1 : 0.6);
  icon(act.locked ? 'lock' : 'unlock', lockX, y + 4, 16, T.text, 1.5, act.locked ? 1 : 0.32);
  y += FH + GY;
  sep(PAD, w - PAD, y); y += 13;
  pos.tools = y;
  const perRow = cw >= 6 * 48 + 5 * GX ? 6 : 3; // 六个文字按钮一行放不下（内容宽 < 328）时折成 3×2
  TOOLS.forEach(([k, l], i) => {
    const dis = o.playing || (o.blocked && k !== 'select' && k !== 'pick');
    if (i && i % perRow === 0) y += FH + GY;
    btn(PAD + (i % perRow) * (48 + GX), y, l, { fill: o.tool === k ? P.tool : T.bgMid, disabled: dis });
  });
  y += FH + GY;
  text(PAD, tbase(y), `绘制到图层「${act.name}」`, { fill: T.textDim }); y += 22;
  if (o.blocked) {
    text(PAD, tbase(y), o.blocked === 'locked' ? `「${act.name}」已锁定，解锁后可绘制` : `「${act.name}」已停用，启用后可绘制`, { fill: P.banner }); y += 22;
  } else {
    text(PAD, tbase(y), '左键在场景视口落笔'); y += 22;
    text(PAD, tbase(y), '右键 / 中键 / Space+左键平移', { fill: T.textDim }); y += 22;
  }
  pos.grid = y;
  const tsName = Object.keys(TS_DIR).find((k) => act.ts.startsWith(k)) ?? 'deco';
  tileGrid(PAD, y, cw, o); y += 196 + GY;
  sep(PAD, w - PAD, y); y += 13;
  pos.detail = y;
  const sel = o.selTile ?? 3, t = (o.tiles ?? TILESETS[tsName])[sel];
  text(PAD, tbase(y), `瓦 ${sel} · 组 ${t[1].g ?? 0}`); y += 22;
  if (o.playing) push('<g opacity="0.45">');
  useTile(t[0], PAD, y, 28); // 28×28 缩略图 + 精灵下拉
  combo(PAD + 36, y + 2, cw - 36, `Assets/Sprites/Tilesets/${TS_DIR[tsName]}/${t[0]}_0.png`);
  y += 28 + GY;
  checkbox(PAD, y, '碰撞（solid）', { on: !!t[1].s }); y += FH + GY;
  field(PAD, y, 80, String(t[1].g ?? 0)); text(PAD + 88, vbase(y), '组'); y += FH + GY; // DragInt + 右侧标签
  const b1 = btn(PAD, y, '设为空瓦'); btn(PAD + b1 + GX, y, '清除空瓦', { disabled: true }); y += FH + GY;
  if (o.playing) push('</g>');
  text(PAD, tbase(y), '空瓦 = 0', { fill: T.textDim }); y += 22;
  pos.share = y;
  text(PAD, tbase(y), '瓦片属性属于 tileset 资产', { fill: T.textDim }); y += 22;
  text(PAD, tbase(y), '多个图层共用时，改动共享', { fill: T.textDim }); y += 22;
  sep(PAD, w - PAD, y); y += 13;
  checkbox(PAD, y, '显示流场箭头', { on: false }); y += FH + GY;
  pos.status = y;
  text(PAD, tbase(y), 'tileset 已写入', { fill: P.ok });
}
// 现状（2026-11-27 代码面）：整图一个 tileset，无图层概念
function oldPalette(w, h) {
  rect(0, 0, w, h, { fill: T.bgDeep });
  const cw = w - PAD * 2;
  let y = PAD;
  text(PAD, tbase(y), '地图 64×40 · cell 32 · deco.tileset'); y += 22;
  sep(PAD, w - PAD, y); y += 13;
  let tx = PAD;
  for (const [k, l] of TOOLS) { btn(tx, y, l, { fill: k === 'brush' ? P.tool : T.bgMid }); tx += 48 + GX; }
  y += FH + GY;
  text(PAD, tbase(y), fit('左键在场景视口落笔 · 右键/中键/Space+左键平移', cw), { fill: T.textDim }); y += 22; // 现状：此行在窄面板被窗口右缘裁掉
  tileGrid(PAD, y, cw, { selTile: 3 }); y += 196 + GY;
  sep(PAD, w - PAD, y); y += 13;
  text(PAD, tbase(y), '瓦 3 · 组 1'); y += 22;
  useTile('bush0', PAD, y, 28);
  combo(PAD + 36, y + 2, cw - 36, 'Assets/Sprites/Tilesets/deco/bush0_0.png'); y += 28 + GY;
  checkbox(PAD, y, '碰撞（solid）', { on: false }); y += FH + GY;
  field(PAD, y, 80, '1'); text(PAD + 88, vbase(y), '组'); y += FH + GY;
  const b1 = btn(PAD, y, '设为空瓦'); btn(PAD + b1 + GX, y, '清除空瓦', { disabled: true }); y += FH + GY;
  text(PAD, tbase(y), '空瓦 = 0', { fill: T.textDim }); y += 22;
  sep(PAD, w - PAD, y); y += 13;
  checkbox(PAD, y, '显示流场箭头', { on: false }); y += FH + GY;
  text(PAD, tbase(y), 'tileset 已写入', { fill: P.ok });
}
// 无瓦片地图时的新建表单（现状原样；新建后首层自动命名 Ground）
function createForm(w, h) {
  rect(0, 0, w, h, { fill: T.bgDeep });
  let y = PAD;
  sep(PAD, w - PAD, y); y += 13;
  text(PAD, tbase(y), '新建 Tilemap', { fill: T.textDim }); y += 22;
  combo(PAD, y, 220, 'ground.tileset'); text(PAD + 224, vbase(y), 'tileset'); y += FH + GY;
  // 三个 DragInt 同行、标签在右：110 + 4 + 标签 + 8 列距 ×3 ≈ 426 > 内容宽 334，第三个被窗口右缘裁掉（既有问题，不在本稿范围）
  [[PAD, '64', '宽'], [PAD + 138, '40', '高'], [PAD + 276, '32', '格大小']].forEach(([fx, v, lab]) => { field(fx, y, 110, v); text(fx + 114, vbase(y), lab); });
  y += FH + GY;
  btn(PAD, y, '新建'); y += FH + GY;
  text(PAD, tbase(y), fit('新建后左键在场景视口绘制；工具切回「选择」可操作实体', w - PAD * 2), { fill: T.textDim });
}
function palettePanel(w, h, o = {}) {
  dockTabs(w, ['检查器', '瓦片面板'], 1);
  G(0, TABH, () => clipped(0, 0, w, h - TABH, () => paletteBody(w, h - TABH, o)));
}

// ============ 检查器图层页 ============
const LABEL_W = 128, TPITCH = 32; // 标签列 = tw("sortingLayer") + 20（与实体页同款）；表行 = 控件 24 + 单元格内距 2×2 + 行间 4
function inspBody(w, h, o = {}) {
  rect(0, 0, w, h, { fill: T.bgDeep });
  const cw = w - PAD * 2, r = o.layer ?? L.decoration, dis = !!o.playing, pos = (o.pos = {});
  let y = PAD;
  if (dis) { text(PAD, tbase(y), fit('▶ Play 模式：改动随 Stop 丢弃（ADR-011）', cw), { fill: P.banner }); y += 22; sep(PAD, w - PAD, y); y += 13; }
  pos.name = y;
  if (dis) push('<g opacity="0.45">');
  input(PAD, y, cw, r.name, { active: o.focusName }); y += FH + GY;
  if (dis) push('</g>');
  pos.info = y;
  const rank = STACK.filter((s) => s).indexOf(r) + 1;
  text(PAD, tbase(y), `图层 ${r.idx} / 4 · 自上而下第 ${rank} 层`, { fill: T.textDim }); y += 22;
  text(PAD, tbase(y), `order ${r.order} · ${r.above ? '实体之上' : '实体之下'}`, { fill: T.textDim }); y += 22;
  if (o.ysort) { text(PAD, tbase(y), '412 个精灵按 Y 排序（order = 世界 Y）', { fill: T.textDim }); y += 22; }
  if (o.missing) {
    text(PAD, tbase(y), `⚠ tileset 缺失：${r.ts}`, { fill: P.err }); y += 22;
    text(PAD, tbase(y), '只降级该层：不渲染、不参与碰撞', { fill: P.banner }); y += 22;
  }
  sep(PAD, w - PAD, y); y += 13;
  if (dis) push('<g opacity="0.45">');
  pos.head = y;
  rect(PAD, y, cw, 20, { fill: T.selRow, r: 3 }); // CollapsingHeader（FramePadding 4,2；默认展开）
  icon('chevD', PAD + 3, y + 2, 16, T.textDim, 1.5);
  text(PAD + 24, y + 14.5, '图层', { fill: T.textBright }); y += 20 + GY;
  const VX = PAD + LABEL_W + 4, VW = cw - LABEL_W - 8;
  const row = (label) => text(PAD + 4, vbase(y + 2), label);
  row('位置'); combo(VX, y + 2, VW, r.above ? '实体之上' : '实体之下', { disabled: dis }); y += TPITCH;
  row('顺序'); { const bw = (VW - GX) / 2; btn(VX, y + 2, '上移', { w: bw, disabled: rank === 1 }); btn(VX + bw + GX, y + 2, '下移', { w: bw, disabled: rank === 4 }); } y += TPITCH;
  row('tileset'); useTile('bush0', VX, y + 2, 28); combo(VX + 36, y + 4, VW - 36, o.missing ? '⚠ (缺失)' : 'deco.tileset', { color: o.missing ? P.err : T.text }); y += 32 + 4;
  row('参与碰撞'); checkbox(VX, y + 2, '', { on: r.name !== 'Weather' }); y += TPITCH;
  row('启用'); checkbox(VX, y + 2, '', { on: r.on !== false }); y += TPITCH;
  row('锁定'); checkbox(VX, y + 2, '', { on: !!r.locked }); y += TPITCH;
  if (dis) push('</g>');
  pos.note = y;
  text(PAD, tbase(y), '锁定仅本次编辑会话有效，不写入场景', { fill: T.textDim }); y += 22;
  pos.stat = y;
  text(PAD, tbase(y), `已画 ${r.tiles.toLocaleString('en-US')} / 2,560 格（${Math.round((r.tiles / 2560) * 100)}%）`, { fill: T.textDim }); y += 22;
  sep(PAD, w - PAD, y); y += 13;
  pos.actions = y;
  const bw = (cw - GX) / 2;
  if (dis) push('<g opacity="0.45">');
  btn(PAD, y, '清空图层…', { w: bw }); btn(PAD + bw + GX, y, '删除图层…', { w: bw, color: T.error });
  if (dis) push('</g>');
}
function inspPanel(w, h, o = {}) {
  dockTabs(w, ['检查器', '瓦片面板'], 0);
  G(0, TABH, () => clipped(0, 0, w, h - TABH, () => inspBody(w, h - TABH, o)));
}
function oldInspector(w, h) { // 现状空选态
  rect(0, 0, w, h, { fill: T.bgDeep });
  text(PAD, tbase(PAD), '未选中实体（在层级面板点击选择）', { fill: T.textDim });
}
// 实体页的「精灵渲染器」组件段（字段顺序 = display.json 登记序；新字段插在「排序图层」之后）。
// 只画这一个组件段：其上的实体名行与变换段从略
function spriteRendererPanel(w, h, o = {}) {
  dockTabs(w, ['检查器', '瓦片面板'], 0);
  G(0, TABH, () => clipped(0, 0, w, h - TABH, () => {
    const cw = w - PAD * 2, VX = PAD + LABEL_W + 4, VW = cw - LABEL_W - 8;
    rect(0, 0, w, h - TABH, { fill: T.bgDeep });
    text(PAD, tbase(PAD), 'Player', { fill: T.textBright });
    let y = PAD + 22 + GY;
    rect(PAD, y, cw, 20, { fill: T.selRow, r: 3 }); // CollapsingHeader（默认展开态）
    icon('chevD', PAD + 3, y + 2, 16, T.textDim, 1.5);
    text(PAD + 24, y + 14.5, '精灵渲染器', { fill: T.textBright });
    text(PAD + cw - 8, y + 14.5, '⋯', { anchor: 'end', fill: T.textDim });
    y += 20 + GY;
    const row = (label) => text(PAD + 4, vbase(y + 2), label);
    row('精灵'); combo(VX, y + 2, VW, 'Player_0'); y += TPITCH;
    row('颜色'); rect(VX + 2, y + 4, 20, 20, { fill: '#FFFFFF', r: 3, stroke: T.border }); text(VX + 32, vbase(y + 2), '255 255 255 255', { fill: T.textDim }); y += TPITCH;
    row('图层顺序'); field(VX, y + 2, VW, '0', { hint: !!o.ysort }); y += TPITCH;
    row('排序图层'); field(VX, y + 2, VW, '0'); y += TPITCH;
    o.posYsort = y;
    row('按 Y 排序'); checkbox(VX, y + 2, '', { on: !!o.ysort }); tag(VX + FH + 10, y + 18, '新增', T.accent, '#FFFFFF'); y += TPITCH;
    row('标志位'); field(VX, y + 2, VW, '4'); y += TPITCH;
    wrap('按 Y 排序：每帧用世界 Y 作图层顺序，屏幕靠下的画在前面；手填的图层顺序不再生效', cw, 14)
      .forEach((ln) => { text(PAD, tbase(y), ln, { size: 14, fill: T.textDim }); y += 20; });
  }));
}
// 简表：表头行 + 数据行（列宽数组；首列左对齐）
function dataTable(x, y, widths, head, rows, RH = 32) {
  const w = widths.reduce((a, b) => a + b, 0);
  rect(x, y, w, RH, { fill: T.tableHead, r: 3 });
  let cx = x;
  head.forEach((hc, i) => { text(cx + 14, vbase(y), hc, { size: 14, fill: T.pageText }); cx += widths[i]; });
  line(x, y + RH + 0.5, x + w, y + RH + 0.5, { stroke: T.border });
  rows.forEach((r, k) => {
    const ry = y + RH + k * RH;
    if (k % 2 === 0) rect(x, ry, w, RH, { fill: '#17171A' });
    cx = x;
    r.forEach((cell, i) => { text(cx + 14, vbase(ry), cell, { size: 14, fill: T.pageText }); cx += widths[i]; });
  });
  return RH * (rows.length + 1);
}
// 说明栏：[小标题, [行…]] 自上而下排列；返回底边 y
function noteColumn(x, y, items, gap = 18, maxW = 620) {
  let ny = y;
  for (const [k, ls] of items) {
    text(x, ny, k, { size: 14, fill: T.pageDim });
    ls.forEach((ln, j) => text(x, ny + 22 + j * 22, ln, { size: 15, fill: T.pageText }));
    ny += 22 + ls.length * 22 + gap;
  }
  return ny - gap;
}

// ============ 总览 ============
function sceneCanvas(w, h) {
  rect(0, 0, w, h, { fill: '#3A3D41' });
  for (let gx = 0; gx <= w; gx += 32) line(gx + 0.5, 0, gx + 0.5, h, { stroke: gx % 128 === 0 ? '#4B4F54' : '#424549' });
  for (let gy = 0; gy <= h; gy += 32) line(0, gy + 0.5, w, gy + 0.5, { stroke: gy % 128 === 0 ? '#4B4F54' : '#424549' });
  // Ground：草 / 水 / 土路 → Decoration：树 / 灌木 → 实体：角色 → Weather：雨（盖在角色上）
  const ox = 272, oy = 130, C = 32;
  for (let r = 0; r < 8; r++) for (let c = 0; c < 13; c++) {
    const water = c >= 8 && c <= 10 && r >= 4 && r <= 6;
    const dirt = !water && ((c === 4 || c === 5) || (r === 3 && c >= 4));
    useTile(water ? `water${(c + r) % 2}` : dirt ? 'dirt0' : `grass${(c * 7 + r * 3) % 3}`, ox + c * C, oy + r * C, C);
  }
  [[1, 1, 'tree0'], [2, 1, 'tree1'], [1, 2, 'tree1'], [10, 1, 'tree0'], [11, 2, 'tree0'], [0, 5, 'tree1'], [6, 2, 'bush0'], [7, 6, 'bush1'], [2, 6, 'bush0'], [9, 2, 'bush1'], [12, 0, 'stump0']].forEach(([c, r, id]) => useTile(id, ox + c * C, oy + r * C, C));
  useTile('hero0', ox + 5 * C - 8, oy + 3 * C - 20, 48);
  for (let i = 0; i < 64; i++) { // Weather 层：雨丝（最后画 = 盖在角色上）
    const rx = ox + ((i * 97) % 416), ry = oy + ((i * 53) % 256);
    line(rx, ry, rx - 9, ry + 20, { stroke: '#BFE3FF', sw: 1.5, op: 0.55, cap: 'round' });
  }
  text(8, 20, '缩放 1.00x  中心 (640, 360)  可见 4', { fill: T.textDim });
  const pw = 6 * 26 + 7 * 3; // Scene 画布右上角工具胶囊
  rect(w - 8 - pw, 8, pw, 30, { fill: T.bgMid, r: 15, stroke: T.border });
  ['cursor', 'move', 'rotate', 'scale', 'grid', 'snap'].forEach((ic, i) => icon(ic, w - 8 - pw + 6 + i * 29, 15, 16, i === 0 ? T.textBright : T.textDim, 1.5));
}
function editorFrame() { // 1600×900 默认布局（按真实度量绘制，整页再统一缩放）
  const W = 1600, H = 900, MEN = 24, TOOL = 34, ST = 26, top = MEN + TOOL, bot = H - ST, LW = 320, RW = 320;
  rect(0, 0, W, H, { fill: T.bgDeep });
  rect(0, 0, W, MEN, { fill: T.menuBg });
  let mx = 10;
  for (const m of ['文件', '编辑', '资源', '游戏对象', '窗口', '帮助']) { text(mx, 17, m); mx += tw(m) + 16; }
  iconBtn(W / 2 - 47, MEN + 5, 'play', { on: true, color: T.textBright }); // 编辑态：Play 灰蓝，Pause / Step 禁用
  iconBtn(W / 2 - 13, MEN + 5, 'pause', { disabled: true });
  iconBtn(W / 2 + 21, MEN + 5, 'step', { disabled: true });
  combo(W - 6 - 150, MEN + 5, 150, '布局：默认');
  G(0, top, () => hierPanel(LW, bot - top, { rows: newRows('Decoration') }));
  const cw = W - LW - RW, ch = Math.round((bot - top) * 0.7);
  G(LW, top, () => {
    dockTabs(cw, ['场景', '游戏'], 0);
    G(0, TABH, () => sceneCanvas(cw, ch - TABH));
    const by = ch + 3;
    dockTabs(cw, ['性能分析器', '控制台', '资源', '动画'], 0, by);
    G(0, by + TABH, () => {
      push(`<path d="M12 38 C 80 34, 150 28, 230 32 S 420 38, 560 34 S 760 30, ${cw - 12} 35" fill="none" stroke="#B9C2D0" stroke-width="1"/>`);
      text(cw / 2, 26, 'avg 15.38ms max 16.67ms', { fill: T.textDim });
      text(12, 82, 'GPU 0.15 ms  CPU(fps) 62');
      text(12, 112, 'system', { fill: T.textDim }); text(cw - 330, 112, 'last', { fill: T.textDim }); text(cw - 240, 112, 'max', { fill: T.textDim }); text(cw - 150, 112, 'runs', { fill: T.textDim });
    });
  });
  G(W - RW, top, () => palettePanel(RW, bot - top, { tool: 'brush' }));
  text(8, bot + 17, 'Grass.scene ●');
  text(8 + tw('Grass.scene ●') + GX, bot + 17, '| DPI 1.0x | 1600x900 px | 62 fps | 选中 1 | 资源 0 | 中文渲染正常', { fill: T.textDim });
}
function stackModel(x, y) { // 叠放模型：绘制顺序自下而上
  const w = 620, RH = 36, items = [
    { ...L.weather, spr: null, note: '实体之上' },
    null,
    { ...L.collision, spr: 'wall0', note: '实体之下' },
    { ...L.decoration, spr: 'tree0', note: '实体之下' },
    { ...L.ground, spr: 'grass0', note: '实体之下' },
  ];
  const h = items.length * (RH + 4) - 4;
  G(x, y, () => {
    line(18, 6, 18, h - 6, { stroke: T.textDim, sw: 1.2 }); // 左侧「绘制顺序」轴
    push(`<path d="M18 4l-4.5 8h9z" fill="${T.textDim}"/>`); // 箭头朝上：绘制顺序自下而上
    text(30, 12, '后画（盖在上面）', { size: 13, fill: T.pageDim });
    text(30, h + 4, '先画（垫底）', { size: 13, fill: T.pageDim });
    const bx = 170, bw = w - 170;
    items.forEach((it, i) => {
      const ry = i * (RH + 4);
      if (!it) {
        rect(bx, ry, bw, RH, { r: 4, stroke: T.border, dash: '5 4' });
        text(bx + 14, vbase(ry + 6), '实体（order 默认 0；勾「按 Y 排序」时 = 世界 Y）', { fill: T.textDim });
        return;
      }
      rect(bx, ry, bw, RH, { fill: T.bgMid, r: 4, stroke: T.border });
      if (it.spr) useTile(it.spr, bx + 8, ry + 6, 24);
      else [0, 1, 2].forEach((k) => line(bx + 12 + k * 6, ry + 11, bx + 8 + k * 6, ry + 20, { stroke: '#BFE3FF', sw: 1.5, cap: 'round' }));
      text(bx + 44, vbase(ry + 6), it.name, { fill: T.textBright });
      text(bx + 180, vbase(ry + 6), it.note, { size: 13, fill: it.above ? T.accent : T.textDim });
      text(bx + 300, vbase(ry + 6), `order ${it.order}`, { size: 13, fill: T.pageText });
      text(bx + bw - 14, vbase(ry + 6), it.above ? '线上段' : '线下段', { size: 13, anchor: 'end', fill: T.pageDim });
    });
  });
  return h;
}

// ============ 页 1：总览 + 叠放模型 ============
function overviewSheet() {
  const M = 40, S = 1320 / 1600;
  buf = []; defs = []; defineTiles();
  pageHead('多层瓦片地图 · 编辑器 UI 设计稿',
    'Lemon 编辑器 / Tilemap Layers · 2026-11-27 · 状态：已裁决（2026-11-27，ADR-026 / ADR-027），未编码 · 配色 = Theme.h 令牌 · 度量 = ImGui 1.92.9 + Theme.cpp 实值 · 文字 = 现行 16px（次级信息 13px）',
    ['参照：Unity / Godot / yami', '排序：sortingLayer → order → 创建序']);

  let y = 132;
  heading(y, '1 · 总览：三处改动在默认布局（1600×900）中的位置', '左栏层级 = 图层列表主场，始终可见；右栏检查器与瓦片面板共用一个标签组，同一时刻只显示其一');
  const fy = y + 92, top = 58; // 菜单栏 24 + 工具栏 34
  GS(M, fy, S, editorFrame);
  const px = (lx) => M + lx * S, py = (ly) => fy + ly * S;
  callout(M - 18, py(top + 95), 1, M + 2, py(top + 95));
  callout(1360 + 18, py(top + 30 + 64), 2, 1360 - 2, py(top + 30 + 64));
  callout(1360 + 18, py(top + 15), 3, 1360 - 2, py(top + 15));
  callout(px(1010), fy - 16, 4, px(800), py(top + 30 + 236));
  y = fy + 900 * S + 76;

  heading(y, '2 · 叠放模型：列表序 = 叠放序，「实体」分隔线上方的层盖在角色上', 'order 是普通数值，由编辑器按列表序维护并落盘；没有排序带，也没有层数上限');
  const my = y + 78, mh = stackModel(M, my);
  const ny = noteColumn(740, my - 6, [
    ['排序规则', ['① sortingLayer 小的先画   ② order 小的先画', '③ 都相同：保持创建序，同图集页的相邻精灵合成一批']],
    ['分隔线的含义', ['线下层 order 从 −32768 起向上 +1，线上层从 32767 起向下 −1', '实体 order 落在两段之间（默认 0；按 Y 排序 = 世界 Y，地图高度须 < 32767px）', '所以线下必垫底、线上必盖顶']],
    ['按 Y 排序', ['精灵渲染器多一个勾选：引擎每帧 order := 世界 Y', '屏幕靠下的后画 = 画在前面，和图层走同一套规则']],
    ['不再需要', ['排序带 / 档位、上下各 8 层上限、「段满」提示', '脚本运行时写 order，也不会再和图层同带']],
    ['不进哈希', ['图层名与 order 不进状态哈希', '拖序只改 order；脚本如何引用图层见层级页 R7']],
    ['碰撞', ['一格可走 = 所有「参与碰撞 ∧ 启用」的层在该格都非 solid', '某层 tileset 缺失只降级该层，其余层照常']],
  ]);
  y = Math.max(my + mh, ny) + 56;

  // —— 3 · 前置改动：渲染排序改版 ——
  heading(y, '3 · 前置改动：渲染排序改版（spike 已验证，代码未入库）', '同一台机器、同一会话内对照；数字与复现步骤见 docs/Reports/2026-11-27-sort-exact-spike.md');
  let ty = y + 64;
  ty += dataTable(M, ty, [440, 300, 200, 140, 140], ['配置', '帧时间', 'scene 段', '绘制段数', 'fps'], [
    ['极限场景 · 现状', '16.41 / 16.52ms', '6.99 / 7.08ms', '4', '61'],
    ['极限场景 · 精确排序，Y 排序关', '16.64ms', '7.15ms', '4', '60'],
    ['极限场景 · 精确排序 + Y 排序', '17.31 / 17.49ms', '7.79 / 7.87ms', '5', '57–58'],
    ['常规 20 波 · 现状', '5.45 / 5.46 / 5.49ms', '1.16–1.21ms', '6', '182–184'],
    ['常规 20 波 · 精确排序 + Y 排序', '5.62–5.84ms', '1.16–1.19ms', '740', '171–178'],
  ]);
  text(M, ty + 26, '极限场景 = CombatL，每帧 56,628 个可见包；常规 = Combat 正常 20 波，每帧 5,748 个可见包', { size: 14, fill: T.pageDim });
  text(M, ty + 48, '不开 Y 排序没有可测出的代价。开 Y 排序在常规规模多约 0.27ms，主要来自断批：不同图集页的精灵按 Y 交错，段数从 6 涨到 740', { size: 14, fill: T.pageDim });
  y = ty + 48 + 64;

  // —— 4 · 实体侧：按 Y 排序 ——
  heading(y, '4 · 实体侧：精灵渲染器多一个「按 Y 排序」勾选', '检查器实体页，只画这一个组件段；字段表与现有组件页同款（标签列 128，行距 32）');
  const sy = y + 86, SH = 348, so = { ysort: true };
  G(M, sy, () => spriteRendererPanel(320, SH, so));
  callout(M + 320 + 14, sy + TABH + so.posYsort + 12, 5, M + 320 + 160, sy + TABH + so.posYsort + 12);
  const n4 = noteColumn(M + 320 + 190, sy + TABH + 4, [
    ['按 Y 排序', ['勾选后，引擎每帧把 order 设为世界 Y（世界 Y 向下）', '手填的「图层顺序」不再生效']],
    ['不勾', ['保持手填的 order，与现状完全一致']],
    ['与图层的关系', ['实体的 order 落在线下段与线上段之间', '所以分隔线的上下关系不变']],
    ['排序图层', ['瓦片图层固定在排序图层 0', '要放到更高的排序图层时再立项']],
  ], 12);
  y = Math.max(sy + SH, n4) + 56;

  y = legend(y, [
    '① 层级：「瓦片地图」合成组 + 每层一行（眼睛 / 锁 / 活动徽标）——详见 prototype-hierarchy.svg',
    '② 瓦片面板：顶部图层条（切活动图层 + 眼睛 / 锁），瓦片格随活动图层的 tileset——详见 prototype-tile-palette.svg',
    '③ 检查器：选中层行后切到「检查器」标签看图层页——详见 prototype-inspector-layer.svg',
    '④ 场景：Weather 在分隔线上方，雨丝盖在角色上；Ground / Decoration 垫在角色下',
    '⑤ 精灵渲染器的「按 Y 排序」勾选（新增字段）',
    '分隔线只是编辑器对 order 取值的约定：线下层取负值、线上层取 32767 起的高值；引擎只认 sortingLayer 和 order',
  ], [
    ['U1', '选中图层 = 活动图层 = 笔刷目标，只有一个概念'],
    ['U2', '眼睛 = 持久化「启用」；锁 = 会话态，不落盘'],
    ['U3', '拖序 = 改 order；跨分隔线落下即换段'],
    ['U4', '图层不是实体：不挂脚本 / 变换 / 组件'],
    ['U18', '按 Y 排序是精灵渲染器上的勾选，默认不勾'],
  ]) + 30;
  y = decided(y, [
    ['R1', '眼睛 = 持久化「启用」，停用的层运行时同样不渲染、不碰撞（本稿，Godot visible 同款）', '仅编辑器隐藏（Unity Scene Visibility 同款），运行时照常——多存一个状态，但免去「忘了重新启用就出包」', 'ADR-027 D10'],
    ['R9', '「按 Y 排序」默认不勾，按精灵手动开启（Unity / Godot 的默认）', '默认勾选（yami 的做法）：俯视角项目开箱即得，但存量场景的画面顺序会变', 'ADR-026 D3'],
  ]);
  return sheet(1400, y, buf.join('\n'), 'Lemon 多层瓦片地图 · 总览与叠放模型');
}

// ============ 页 2：层级 ============
function hierarchySheet() {
  const M = 40, PW = 320;
  buf = []; defs = []; defineTiles();
  pageHead('层级面板 · 图层组与层行',
    'Lemon 编辑器 / Tilemap Layers · 2026-11-27 · 状态：已裁决（2026-11-27，ADR-026 / ADR-027），未编码 · 面板宽 320 = 默认布局左栏 20% · 行高 24 / 行距 30 · 文字 = 现行 16px（徽标与分隔线 13px）',
    ['已选方向：树顶合成组（不实体化）', '已选方向：选中 = 活动 = 笔刷目标']);

  // —— 1 · 现状 → 新设计 ——
  let y = 132;
  heading(y, '1 · 现状 → 新设计（同为 320 宽）', '现状：瓦片地图是场景级数据而非实体，层级里完全看不到；要操作它只能先双击 .tileset 打开瓦片面板');
  const H1 = 470, top = y + 90;
  text(M, top - 10, '现状：只有实体树', { size: 14, fill: T.pageDim });
  G(M, top, () => hierPanel(PW, H1, { rows: ENT }));
  const x2 = M + PW + 48;
  text(x2, top - 10, '新设计：树顶「瓦片地图」组 + 每层一行', { size: 14, fill: T.pageDim });
  G(x2, top, () => hierPanel(PW, H1, { rows: newRows('Decoration') }));
  const nx = x2 + PW + 64;
  const NOTE = [
    ['合成组', '仅场景有瓦片地图时出现；单击折叠，行尾 + 新建图层；右键 = 新建图层… / 全部显示 / 全部解锁'],
    ['层行', '单击 = 选中 = 活动图层（笔刷目标，行尾「活动」徽标）；双击 / F2 重命名，Ctrl+D 复制，Del 删除'],
    ['眼睛 / 锁', '眼睛 = 持久化「启用」，运行时同样不渲染、不碰撞；锁 = 会话态，禁笔刷，不禁选中 / 重命名 / 排序'],
    ['「实体」分隔线', '线上的层盖在角色上，线下的层垫在角色下；列表序即叠放序，order 由编辑器维护'],
    ['不引入实体语义', '图层不能挂脚本 / 变换 / 组件，不进 Play 态实体流；只新增一个与实体选中互斥的「图层选中」态'],
  ];
  let ny = top + 4;
  for (const [k, s] of NOTE) {
    text(nx, ny, k, { size: 14, fill: T.pageDim }); ny += 24;
    wrap(s, 540, 15).forEach((ln) => { text(nx, ny, ln, { size: 15, fill: T.pageText }); ny += 24; });
    ny += 30;
  }
  y = top + H1 + 72;

  // —— 2 · 主视图 ——
  heading(y, '2 · 主视图（320×560）', '面板右侧编号 ①–⑥ 对应说明');
  const H2 = 560, top2 = y + 86, o = { rows: newRows('Decoration') };
  G(M, top2, () => hierPanel(PW, H2, o));
  const rowY = (k) => top2 + TABH + o.pos[k] + (k === 'divider' ? 6 : 12);
  annotate(M + PW, [
    { y: rowY('group'), k: 1 }, { y: rowY('Weather'), k: 2 }, { y: rowY('divider'), k: 3 },
    { y: rowY('Collision'), k: 4 }, { y: rowY('Decoration'), k: 5 }, { y: rowY('Player'), k: 6 },
  ], M + PW + 118, top2 + 60, [
    '① 「瓦片地图」组行：主强调色图层图标 + 层数；单击折叠；行尾 + = 新建图层',
    '② 层行：「实体」线之上的 Weather 运行时盖在角色身上',
    '③ 「实体」分隔线：线上 / 线下 = 实体之上 / 之下；两段都有图层时才显示',
    '④ 眼睛 / 锁：未激活态低不透明度但位置固定（命中框不随悬停位移）；锁亮 = 禁笔刷',
    '⑤ 选中行 = 活动图层 = 笔刷目标；「活动」徽标常驻，选中实体后仍留在该行',
    '⑥ 实体行不变：拖放挂接父子、右键菜单、+ 创建照旧；图层不参与实体拖放',
  ]);
  y = top2 + H2 + 72;

  // —— 3 · 状态与交互 ——
  heading(y, '3 · 状态与交互');
  const TW = 320, TG = 80 / 3, DW = 420, DG = 30; // 四联 320 小图：4×320 + 3×26.67 = 1320
  let ry = y + 64;
  tile(M, ry, TW, '3.1 层行右键：首项 = 新建图层；打开菜单即选中该层（与实体右键一致）', () => {
    hierPanel(TW, 500, { rows: newRows('Collision', { collision: { active: true }, decoration: { active: false } }), overlay: (w, h, a) => {
      icon('cursor', 150, a.Collision + 12, 18, T.textBright, 1.5);
      menu(160, a.Collision + 8, ['新建图层…', '-', '重命名 (F2)', '复制图层 (Ctrl+D)', '-', '移到实体之上', '上移', '下移', '-', '清空图层…', { label: '删除图层…', danger: true }], 186);
    } });
  });
  tile(M + TW + TG, ry, TW, '3.2 拖序：按住层行拖动出现插入线；拖过「实体」分隔线落下即换段', () => {
    const rows = newRows('Decoration', { weather: { drag: true } });
    rows.splice(3, 0, { kind: 'drop' }); // 插入线落在分隔线下、Collision 之上 → Weather 变为「实体之下」
    hierPanel(TW, 340, { rows, overlay: (w, h, a) => { icon('cursor', 206, a.drop - 14, 18, T.textBright, 1.5); chip(220, a.drop - 2, 'Weather'); } });
  });
  tile(M + 2 * (TW + TG), ry, TW, '3.3 重命名：F2 / 双击 / 右键；行下内联输入（与实体一致），重名或空名红字', () => {
    hierPanel(TW, 340, { rows: newRows('Decoration', { decoration: { rename: 'Decoration' } }) });
  });
  tile(M + 3 * (TW + TG), ry, TW, '3.4 状态：停用（Weather）· 锁定（Collision）· 活动但未选中（选中实体 Player）', () => {
    hierPanel(TW, 420, { rows: newRows('Player', { weather: { on: false } }) });
  });
  ry += rowH(500);

  tile(M, ry, DW, '3.5 新建图层（组行 + / 右键 / 瓦片面板下拉底部）：名称 · tileset · 位置 · 参与碰撞；Enter = 创建，Esc = 取消', () => {
    hierPanel(TW, 300, { rows: newRows('Decoration') });
    veil(TW, 300);
    modal(30, 36, 360, { title: '新建图层', bodyH: 150, primary: '创建', body: (bx, by, bw) => {
      text(bx, vbase(by), '名称'); input(bx + 56, by, bw - 56, 'Layer 5', { active: true });
      text(bx, vbase(by + 30), 'tileset'); combo(bx + 56, by + 30, bw - 56, 'deco.tileset');
      text(bx, vbase(by + 60), '位置'); radio(bx + 56, by + 60, '实体之下', true); radio(bx + 156, by + 60, '实体之上', false);
      checkbox(bx + 56, by + 90, '参与碰撞', { on: true });
      text(bx + 56, by + 150, '创建后紧贴实体（order −32765），可再拖动', { size: 13, fill: T.textDim });
    } });
  });
  tile(M + DW + DG, ry, DW, '3.6 新建图层 · 校验失败：红字 + 主按钮禁用（重名 / 空名 / 未选 tileset）', () => {
    hierPanel(TW, 300, { rows: newRows('Decoration') });
    veil(TW, 300);
    modal(30, 36, 360, { title: '新建图层', bodyH: 150, primary: '创建', disabled: true, body: (bx, by, bw) => {
      text(bx, vbase(by), '名称'); input(bx + 56, by, bw - 56, 'Ground', { active: true, error: true });
      text(bx, vbase(by + 30), 'tileset'); combo(bx + 56, by + 30, bw - 56, '(未选择)', { color: P.err });
      text(bx, vbase(by + 60), '位置'); radio(bx + 56, by + 60, '实体之下', true); radio(bx + 156, by + 60, '实体之上', false);
      checkbox(bx + 56, by + 90, '参与碰撞', { on: true });
      text(bx + 56, by + 150, '图层名「Ground」已存在；必须选择 tileset', { size: 13, fill: T.error });
    } });
  });
  tile(M + 2 * (DW + DG), ry, DW, '3.7 删除图层：空层直接删（可撤销）；非空层弹确认并报格数', () => {
    hierPanel(TW, 300, { rows: newRows('Ground') });
    veil(TW, 300);
    modal(30, 52, 360, { title: '删除图层', bodyH: 56, primary: '删除', danger: true, body: (bx, by) => {
      text(bx, tbase(by), '删除图层「Ground」？');
      text(bx, tbase(by + 26), '该层有 2,560 格瓦片。删除后可用 Ctrl+Z 撤销。');
    } });
  });
  ry += rowH(300);

  tile(M, ry, TW, '3.8 旧档迁移后只有一层 Ground：分隔线不显示，外观与单层时代等价（order 仍是 −32768，画面不变）；场景没有瓦片地图时整组不显示', () => {
    hierPanel(TW, 250, { rows: [{ kind: 'group', count: 1 }, { kind: 'layer', ...L.ground, sel: true, active: true }, ...ENT.slice(0, 5)] });
  });
  tile(M + TW + TG, ry, TW, '3.9 Play 态：组置顶只读（拖序 / 重命名 / 删除禁用），眼睛与锁定仍可切换，随 Stop 丢弃', () => {
    const rows = newRows('Decoration', { group: { play: true } });
    rows.splice(6, ENT.length, { kind: 'label', text: 'DontDestroyOnLoad（跨场幸存）' }, { kind: 'label', text: 'Grass（根 6）' }, ...ENT.slice(0, 3));
    hierPanel(TW, 430, { rows });
  });
  ry += rowH(430);

  y = legend(ry, [
    '层行单击 = 选中 = 活动图层；选中实体不清除活动图层（「活动」徽标留在原行）',
    '拖序 = 改 order：插入线处落下；跨「实体」分隔线落下 = 换到另一段，编辑器按新列表序重排 order',
    '上移 / 下移 / 移到实体之上（下）= 不用拖拽的等价操作；键盘：F2 重命名 · Ctrl+D 复制 · Del 删除',
    '新建层落在所选段里最靠近实体的一端，order 顺延，其他层的 order 不变；复制层紧贴源层、靠实体一侧',
    '图层操作（新建 / 删除 / 重命名 / 排序 / 开关）走结构轨 Undo（整场景快照）；绘制仍是格差分 Undo，记录所在图层',
  ], [
    ['U1', '选中 = 活动 = 笔刷目标（单概念）'],
    ['U2', '眼睛 = 持久化启用（运行时生效）；锁 = 会话态'],
    ['U3', '拖序跨分隔线 = 换段；分隔线两段都有层时才显示'],
    ['U5', '非空层删除弹确认（同 M11 D10 删除保护）'],
    ['U6', '无瓦片地图的场景不显示组'],
    ['U7', 'Play 态只读，眼睛 / 锁定可切'],
    ['U8', '搜索态不显示图层组（与 Play 态场景组同一门控）'],
    ['U19', '新建 / 复制的层紧贴实体落点，不动其他层的 order'],
  ]) + 30;
  y = decided(y, [
    ['R4', '场景没有瓦片地图时不显示「瓦片地图」组，新建入口只在瓦片面板', '始终显示组，组内给一行「新建瓦片地图…」——无瓦片地图的项目（如纯幸存者）会多出一行常驻噪声', 'ADR-027 D10'],
    ['R7', '脚本和层级行都用稳定的 layerId 标识图层：入档 u32、只增不复用，C# 按名解析后自缓存', '只用数组下标：删除后下标前移、复制恒追加尾部，删除对话框红字警示——最省字段，但脚本缓存的下标会静默指到别的层', 'ADR-027 D2'],
  ]);
  return sheet(1400, y, buf.join('\n'), 'Lemon 多层瓦片地图 · 层级面板');
}

// ============ 页 3：瓦片面板 ============
function paletteSheet() {
  const M = 40, PW = 350;
  buf = []; defs = []; defineTiles();
  pageHead('瓦片面板 · 图层条',
    'Lemon 编辑器 / Tilemap Layers · 2026-11-27 · 状态：已裁决（2026-11-27，ADR-026 / ADR-027），未编码 · 面板宽 350（本机实测停靠宽；默认布局右栏 320）· 与检查器同属右栏标签组',
    ['已选方向：紧凑图层条（列表主场在层级）', '已选方向：瓦片格随活动图层的 tileset']);

  // —— 1 · 现状 → 新设计 ——
  let y = 132;
  heading(y, '1 · 现状 → 新设计（同为 350 宽）', '现状：整张图一个 tileset，面板里看不出画在哪一层，也无法停用或锁定');
  const H1 = 600, top = y + 90;
  text(M, top - 10, '现状：地图行只报整图 tileset', { size: 14, fill: T.pageDim });
  G(M, top, () => { dockTabs(PW, ['检查器', '瓦片面板'], 1); G(0, TABH, () => clipped(0, 0, PW, H1 - TABH, () => oldPalette(PW, H1 - TABH))); });
  const x2 = M + PW + 48;
  text(x2, top - 10, '新设计：顶部加一行图层条', { size: 14, fill: T.pageDim });
  G(x2, top, () => palettePanel(PW, H1, { tool: 'brush' }));
  const nx = x2 + PW + 64;
  const NOTE = [
    ['图层条', '一行解决：下拉切活动图层 + 眼睛 / 锁（作用于活动图层）。下拉列表即叠放序，带「实体」分隔线、行尾眼睛 / 锁和底部「新建图层…」'],
    ['地图行', '报层数，以及活动图层的 tileset 与已画格数（现状只报整图 tileset）'],
    ['工具行', '不变，但只作用于活动图层；活动图层锁定 / 停用时，笔刷 / 矩形 / 洪水 / 擦除禁用并黄字说明原因'],
    ['瓦片格', '显示活动图层的 tileset（每层独立 tileset）'],
    ['瓦详情', '属于 tileset 资产：多个图层共用同一 tileset 时改动共享，加一行灰字提示'],
  ];
  let ny = top + 4;
  for (const [k, s] of NOTE) {
    text(nx, ny, k, { size: 14, fill: T.pageDim }); ny += 24;
    wrap(s, 500, 15).forEach((ln) => { text(nx, ny, ln, { size: 15, fill: T.pageText }); ny += 24; });
    ny += 30;
  }
  y = top + H1 + 72;

  // —— 2 · 主视图 ——
  heading(y, '2 · 主视图（350×750）', '面板右侧编号 ①–⑤ 对应说明');
  const H2 = 750, top2 = y + 86, o = { tool: 'brush' };
  G(M, top2, () => palettePanel(PW, H2, o));
  const rowY = (k, dy = 12) => top2 + TABH + o.pos[k] + dy;
  annotate(M + PW, [
    { y: rowY('map', 8), k: 1 }, { y: rowY('layer'), k: 2 }, { y: rowY('tools'), k: 3 }, { y: rowY('grid', 40), k: 4 }, { y: rowY('share', 8), k: 5 },
  ], M + PW + 118, top2 + 60, [
    '① 地图行：层数 + 活动图层的 tileset 与已画格数',
    '② 图层条：下拉切活动图层；眼睛 / 锁作用于活动图层（与层级行尾同一状态）',
    '③ 工具行不变，但只作用于活动图层；下一行明示「绘制到图层「Decoration」」',
    '④ 瓦片格 = 活动图层的 tileset；角标 空 / 墙 / g1 照旧',
    '⑤ 瓦详情属于 tileset 资产，多图层共用时改动共享',
  ]);
  y = top2 + H2 + 72;

  // —— 3 · 状态 ——
  heading(y, '3 · 状态');
  const DW = 420, DG = 30;
  let ry = y + 64;
  tile(M, ry, DW, '3.1 图层下拉展开：叠放序 + 「实体」分隔线 + 行尾眼睛 / 锁 + 底部「新建图层…」', () => {
    const o = { tool: 'select' };
    palettePanel(PW, 560, o);
    layerMenu(PAD + 40, TABH + o.pos.layer + FH + 4, 260, STACK, 'Decoration');
  });
  tile(M + DW + DG, ry, DW, '3.2 活动图层已锁定：笔刷 / 矩形 / 洪水 / 擦除禁用，黄字说明；选择与取色仍可用', () => {
    palettePanel(PW, 350, { tool: 'brush', active: L.collision, tiles: TILESETS.walls, blocked: 'locked' });
  });
  tile(M + 2 * (DW + DG), ry, DW, '3.3 活动图层已停用：同上禁用；眼睛为划线形，运行时该层也不渲染、不碰撞', () => {
    palettePanel(PW, 350, { tool: 'brush', active: { ...L.weather, on: false }, tiles: TILESETS.weather, blocked: 'off' });
  });
  ry += rowH(560);
  tile(M, ry, DW, '3.4 场景没有瓦片地图：新建表单不变；新建后自动生成首层 Ground 并成为活动图层', () => {    dockTabs(PW, ['检查器', '瓦片面板'], 1); G(0, TABH, () => clipped(0, 0, PW, 300, () => createForm(PW, 300)));
  });
  tile(M + DW + DG, ry, DW, '3.5 Play 态：只读横幅不变；图层条与工具禁用，眼睛 / 锁仍可切换（随 Stop 丢弃）', () => {
    palettePanel(PW, 350, { tool: 'brush', playing: true });
  });
  ry += rowH(350);

  y = legend(ry, [
    '取色（U9）：自顶层向下取第一个非空格的瓦，停用（不可见）的层跳过；命中后把该层设为活动图层并选中该瓦——所见即所得',
    '落笔目标始终 = 活动图层；场景视口的格悬停框、矩形预览、自动瓦重算都只作用在该层',
    '锁定 / 停用的提示同时出现在工具行下方与层级行（锁亮 / 眼睛暗），两处状态同源',
    '擦除写入「未画」哨兵（kNoTile），不再依赖 tileset 是否定义空瓦；未画格不建渲染实例',
    '工具行：面板内容宽窄于 328px（默认布局右栏 320）时六个文字按钮一行放不下，折成 3×2；落笔提示同理拆两行。现状两者都被窗口右缘裁掉',
    '新建表单保持现状：「格大小」字段在 350 宽下溢出被裁是既有问题，不在本稿范围，登记为后续小修',
  ], [
    ['U9', '取色跨层命中并切换活动图层'],
    ['U10', '活动图层锁定 / 停用 → 绘制类工具禁用 + 黄字'],
    ['U11', '瓦详情加「tileset 资产共享」灰字提示'],
    ['U12', '新建表单不变；首层自动命名 Ground'],
    ['U17', '窄面板工具行 3×2；落笔提示拆两行'],
  ]) + 30;
  y = decided(y, [
    ['R3', '取色自顶层向下命中第一个非空格，并自动把命中层设为活动图层（本稿）', '只在活动图层内取色（更可预测，但对着可见的树却取不到，需先切层）', 'ADR-027 D10'],
    ['R6', '擦除 = 写入「未画」，新图整图未画；tileset 里的空瓦降为普通瓦（本稿，Unity / Godot 同款）', '兼容沿用：定义了空瓦的 tileset 擦除和新图仍用它，没有才落「未画」——td-autotile「新图全是墙、擦除即补墙」的流程不变，但保留「擦除会画墙」和两种「空」', 'ADR-027 D4'],
  ]);
  return sheet(1400, y, buf.join('\n'), 'Lemon 多层瓦片地图 · 瓦片面板');
}

// ============ 页 4：检查器图层页 ============
function inspectorSheet() {
  const M = 40, PW = 320;
  buf = []; defs = []; defineTiles();
  pageHead('检查器 · 图层页',
    'Lemon 编辑器 / Tilemap Layers · 2026-11-27 · 状态：已裁决（2026-11-27，ADR-026 / ADR-027），未编码 · 面板宽 320 = 默认布局右栏 25% · 字段表沿用实体页（标签列 128，行距 32）',
    ['已选方向：新增「图层选中」态（与实体选中互斥）', '已选方向：位置用下拉，order 只读']);

  // —— 1 · 现状 → 新设计 ——
  let y = 132;
  heading(y, '1 · 现状 → 新设计（同为 320 宽）', '现状：选择模型只认实体，图层无法被选中，检查器没有任何入口');
  const H1 = 480, top = y + 90;
  text(M, top - 10, '现状：空选态', { size: 14, fill: T.pageDim });
  G(M, top, () => { dockTabs(PW, ['检查器', '瓦片面板'], 0); G(0, TABH, () => oldInspector(PW, H1 - TABH)); });
  const x2 = M + PW + 48;
  text(x2, top - 10, '新设计：选中层行 → 图层页', { size: 14, fill: T.pageDim });
  G(x2, top, () => inspPanel(PW, H1, { focusName: true }));
  const nx = x2 + PW + 64;
  const NOTE = [
    ['何时出现', '层级行单击（= 设为活动图层）后，切到「检查器」标签即见。选中图层不抢标签：右栏正显示瓦片面板时维持不动'],
    ['头两行', '名称输入框（与层级行名同步）+ 只读信息行：序号 · 自上而下第几层 · order · 段'],
    ['字段表', '位置（实体之下 / 之上下拉）· 顺序（上移 / 下移）· tileset（缩略图 + 下拉 + 拖入）· 参与碰撞 · 启用 · 锁定'],
    ['统计与操作', '已画格数占比；清空 / 删除带确认（非空时）'],
    ['order 的取值', '线下层从 −32768 起向上 +1，线上层从 32767 起向下 −1，由编辑器按列表序维护；引擎只认 sortingLayer 和 order，没有排序带'],
  ];
  let ny = top + 4;
  for (const [k, s] of NOTE) {
    text(nx, ny, k, { size: 14, fill: T.pageDim }); ny += 24;
    wrap(s, 540, 15).forEach((ln) => { text(nx, ny, ln, { size: 15, fill: T.pageText }); ny += 24; });
    ny += 30;
  }
  y = top + H1 + 72;

  // —— 2 · 主视图 ——
  heading(y, '2 · 主视图（320×500）', '面板右侧编号 ①–⑤ 对应说明');
  const H2 = 500, top2 = y + 86, o = { focusName: true };
  G(M, top2, () => inspPanel(PW, H2, o));
  const rowY = (k, dy = 12) => top2 + TABH + o.pos[k] + dy;
  annotate(M + PW, [
    { y: rowY('name'), k: 1 }, { y: rowY('info', 8), k: 2 }, { y: rowY('head', 10), k: 3 }, { y: rowY('stat', 8), k: 4 }, { y: rowY('actions'), k: 5 },
  ], M + PW + 118, top2 + 60, [
    '① 名称：与层级行名同一来源，两处改都同步',
    '② 只读信息行：order 是编辑器按列表序维护的派生值，不在这里手改',
    '③ 「图层」折叠头默认展开；字段表与实体页同款（标签列 128）',
    '④ 统计行；上一行灰字说明锁定是会话态',
    '⑤ 清空 / 删除：非空时弹确认；删除为红字',
  ]);
  y = top2 + H2 + 72;

  // —— 3 · 状态 ——
  heading(y, '3 · 状态');
  const TW = 320, TG = 80 / 3, DW = 420, DG = 30; // 四联 320 小图：4×320 + 3×26.67 = 1320
  let ry = y + 64;
  tile(M, ry, TW, '3.1 Play 态：横幅 + 全部字段禁用（与实体页一致）', () => inspPanel(TW, 560, { playing: true }));
  tile(M + TW + TG, ry, TW, '3.2 tileset 缺失：只降级该层（不渲染、不参与碰撞），其余层照常；红字报文件名，下拉显示 ⚠', () => inspPanel(TW, 560, { missing: true }));
  tile(M + 2 * (TW + TG), ry, TW, '3.3 场景内有按 Y 排序的精灵：信息行多一句说明；线上 / 线下关系不变', () => inspPanel(TW, 560, { ysort: true }));
  tile(M + 3 * (TW + TG), ry, TW, '3.4 实体之上的层（Weather）：位置显示「实体之上」，上移禁用（已是顶层）', () => inspPanel(TW, 560, { layer: L.weather }));
  ry += rowH(560);
  tile(M, ry, DW, '3.5 清空图层：非空时弹确认并报格数；空层直接执行', () => {
    inspPanel(TW, 360, {});
    veil(TW, 360);
    modal(30, 60, 360, { title: '清空图层', bodyH: 56, primary: '清空', body: (bx, by) => {
      text(bx, tbase(by), '清空图层「Decoration」？');
      text(bx, tbase(by + 26), '将擦除 312 格瓦片。可用 Ctrl+Z 撤销。');
    } });
  });
  ry += rowH(360);

  y = legend(ry, [
    '「位置」下拉 = 跨段移动的等价操作（同层级右键「移到实体之上 / 之下」）；同段内调序用上移 / 下移或层级拖拽',
    '「启用」勾选 = 层级行尾眼睛；「锁定」勾选 = 层级行尾锁——同一状态，两处入口',
    '改 tileset 后：该层瓦下标按新 tileset 重新校验，越界的格回落为「未画」并在 Console 报数',
    '某层 tileset 缺失只降级该层：不渲染、不参与碰撞，其余层照常（碰撞层缺失去向见 R8）',
    '场景里有精灵勾了「按 Y 排序」时，实体 order = 世界 Y，仍落在两段之间；图层页只多一句说明',
    '字段改动走属性轨 Undo（与实体字段一致）；清空 / 删除走结构轨',
  ], [
    ['U13', '图层选中态与实体选中互斥；不抢右栏标签'],
    ['U14', 'order 只读；位置用下拉'],
    ['U15', 'tileset 缺失 / Play 态 / 场景内 Y 排序各有明确态'],
    ['U16', '清空 / 删除非空层弹确认'],
    ['U20', '某层 tileset 缺失只降级该层，其余层照常'],
  ]) + 30;
  y = decided(y, [
    ['R5', '改 tileset 时，越界的瓦下标回落为「未画」并报 Console（本稿）', '禁止切换到瓦数更少的 tileset（更安全，但把判断推给用户记瓦数）', 'ADR-027 D10'],
    ['R8', '缺 tileset 的碰撞层按「全可走」处理（本稿，与现网整图失败、Unity 一致）', '全阻挡：该层所有格都当墙——墙不会消失，但角色可能被卡住', 'ADR-027 D6'],
  ]);
  return sheet(1400, y, buf.join('\n'), 'Lemon 多层瓦片地图 · 检查器图层页');
}

const out = {
  'prototype-overview.svg': overviewSheet(),
  'prototype-hierarchy.svg': hierarchySheet(),
  'prototype-tile-palette.svg': paletteSheet(),
  'prototype-inspector-layer.svg': inspectorSheet(),
};
for (const [f, s] of Object.entries(out)) writeFileSync(join(here, f), s);
console.log('ok: ' + Object.keys(out).join(' · '));
