// Lemon 编辑器 · 统一 UI 重设计 —— 设计稿绘制库（零依赖，仅设计稿用）
// 配色 = Editor/Tooling/Theme.h 令牌换算（换算审计 + 「令牌变更」登记在 build-prototypes.mjs 的 auditTokens / 对比度表）；
// 字号 = 16px 主 / 13px 次级（M11 已落地）。尺寸口径 = 语义尺寸表 S + 偶数栅格（D-③：尺寸照图，不强行落 4px）。
export const FONT = "-apple-system,'PingFang SC','Helvetica Neue','Microsoft YaHei',sans-serif";

// 令牌变更（相对 2026-11-29 入库稿；shell 页令牌区有标记）：
//   bgHover #35363A → #353639（换算修正）｜selRow #263D56 → #253D56（kSelectRow α0.60 叠 bgDeep 的换算修正）
//   textDim #838588 → #9EA0A4（D-② 对比度提亮二档：一档 #8E9093 在 bgHover 上仍只有 3.77:1，
//     提到 #9EA0A4 后五个底色全部 ≥4.5:1（最低 bgHover 4.61）；M15 批③ 已回填 Theme.h，审计强比对）
//   link（D-② 派生）：accent 链接落在选中 / 悬停行上时的可读版，Theme.h kLink（批① 登记后一致）
export const T = {
  bgDeep: '#1D1D1F', bgMid: '#29292C', bgHover: '#353639', bgActive: '#414145',
  popup: '#1C1C1E', border: '#39393D', accent: '#4C92D9', accentDim: '#354D66',
  selRow: '#253D56', text: '#D7DADD', textDim: '#9EA0A4', textBright: '#F2F4F6',
  error: '#EF5858', warn: '#EFC858', ok: '#8AD591', stop: '#AD3D36', link: '#6BACEC',
  titleBg: '#161618', menuBg: '#212124', tabOn: '#2C2C2F', tabOff: '#18191B',
  tableHead: '#242427', canvas: '#19191B', grid: '#232326', gridMajor: '#2A2A2E',
  // 原型页专用（非主题）
  page: '#0F0F11', pageText: '#C9CED4', pageDim: '#7E858E',
};
// 强调色上的文字墨色（勾选标记 / 编号徽标同用；白字压 accent 只有 3.27:1，D-②）
export const INK = '#0F1114';
// Play 态提示条底色（M4.7 D3：Play 走蓝；黄只给「想编辑但被锁」的禁用告警）
export const PLAY_BANNER_BG = '#243444';

export const S = { menu: 28, toolbar: 38, tabs: 30, status: 26, pad: 8, row: 24, ctrl: 24, gap: 8 };

let buf = [];
let clipSeq = 0;
export const push = (s) => buf.push(s);
export const reset = () => { buf = []; clipSeq = 0; };
export const out = () => buf.join('\n');
function capture(fn) { const prev = buf; buf = []; fn(); const s = buf.join('\n'); buf = prev; return s; }
export const G = (x, y, fn) => push(`<g transform="translate(${n(x)} ${n(y)})">\n${capture(fn)}\n</g>`);
export const raw = (s) => push(s);
export const n = (v) => Math.round(v * 100) / 100;
export const esc = (s) => String(s).replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;');

// 区域裁剪 = 实现里的 ImGui 子窗口（滚动区）
export function clipped(x, y, w, h, fn) {
  const id = `clip${++clipSeq}`;
  push(`<clipPath id="${id}"><rect x="${n(x)}" y="${n(y)}" width="${n(w)}" height="${n(h)}"/></clipPath><g clip-path="url(#${id})">`);
  fn();
  push('</g>');
}

export function rect(x, y, w, h, o = {}) {
  let a = `x="${n(x)}" y="${n(y)}" width="${n(w)}" height="${n(h)}"`;
  if (o.r) a += ` rx="${o.r}"`;
  a += o.fill ? ` fill="${o.fill}"` : ' fill="none"';
  if (o.stroke) a += ` stroke="${o.stroke}" stroke-width="${o.sw ?? 1}"`;
  if (o.op != null) a += ` opacity="${o.op}"`;
  if (o.dash) a += ` stroke-dasharray="${o.dash}"`;
  push(`<rect ${a}/>`);
}
export function circle(cx, cy, r, o = {}) {
  push(`<circle cx="${n(cx)}" cy="${n(cy)}" r="${n(r)}" fill="${o.fill ?? 'none'}"${o.stroke ? ` stroke="${o.stroke}" stroke-width="${o.sw ?? 1}"` : ''}${o.op != null ? ` opacity="${o.op}"` : ''}/>`);
}
export function line(x1, y1, x2, y2, o = {}) {
  push(`<line x1="${n(x1)}" y1="${n(y1)}" x2="${n(x2)}" y2="${n(y2)}" stroke="${o.stroke ?? T.border}" stroke-width="${o.sw ?? 1}"${o.op != null ? ` opacity="${o.op}"` : ''}${o.dash ? ` stroke-dasharray="${o.dash}"` : ''}/>`);
}
export function text(x, y, s, o = {}) {
  push(`<text x="${n(x)}" y="${n(y)}" font-size="${o.size ?? 16}" fill="${o.fill ?? T.text}"${o.anchor ? ` text-anchor="${o.anchor}"` : ''}${o.weight ? ` font-weight="${o.weight}"` : ''}${o.op != null ? ` opacity="${o.op}"` : ''}${o.ls ? ` letter-spacing="${o.ls}"` : ''}>${esc(s)}</text>`);
}
// 文本宽度估算（CJK 全角 = 1em；拉丁按 PingFang 比例）
export function tw(s, size = 16) {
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
export function fit(s, maxW, size = 16) {
  if (tw(s, size) <= maxW) return s;
  let o = s;
  while (o.length && tw(o + '…', size) > maxW) o = o.slice(0, -1);
  return o + '…';
}
export function path(d, o = {}) {
  push(`<path d="${d}" fill="${o.fill ?? 'none'}"${o.stroke ? ` stroke="${o.stroke}" stroke-width="${o.sw ?? 1}"` : ''}${o.op != null ? ` opacity="${o.op}"` : ''}${o.cap ? ` stroke-linecap="${o.cap}"` : ''}/>`);
}

// ---------------- 图标（16×16 网格，1.5 描边） ----------------
export const ICONS = {
  chevR: '<polyline points="6,3.5 10.5,8 6,12.5"/>',
  chevD: '<polyline points="3.5,6 8,10.5 12.5,6"/>',
  search: '<circle cx="7" cy="7" r="4.2"/><line x1="10.2" y1="10.2" x2="14" y2="14"/>',
  plus: '<line x1="8" y1="3" x2="8" y2="13"/><line x1="3" y1="8" x2="13" y2="8"/>',
  minus: '<line x1="3" y1="8" x2="13" y2="8"/>',
  close: '<line x1="4" y1="4" x2="12" y2="12"/><line x1="12" y1="4" x2="4" y2="12"/>',
  check: '<polyline points="3.5,8.5 6.5,11.5 12.5,4.5"/>',
  folder: '<path d="M2 4.5h4l1.6 1.8H14v6.7a1 1 0 0 1-1 1H3a1 1 0 0 1-1-1z"/>',
  folderOpen: '<path d="M2 12.5V4.5h4l1.6 1.8H13v2.2"/><path d="M2 12.5l2.3-4.2h10.4l-2.3 4.2z"/>',
  save: '<path d="M3 2.5h8.7L14 4.8v8.7H3z"/><rect x="5.3" y="2.5" width="4.7" height="3.6"/><path d="M4.8 13.5V9.2h6.4v4.3"/>',
  undo: '<polyline points="6,3.5 2.5,7 6,10.5"/><path d="M2.5 7h7.2a4 4 0 0 1 0 8H7"/>',
  redo: '<polyline points="10,3.5 13.5,7 10,10.5"/><path d="M13.5 7H6.3a4 4 0 0 0 0 8H9"/>',
  play: '<polygon points="5,3 13,8 5,13" fill="currentColor" stroke="none"/>',
  pause: '<rect x="4.3" y="3.5" width="2.6" height="9" rx="0.7" fill="currentColor" stroke="none"/><rect x="9.1" y="3.5" width="2.6" height="9" rx="0.7" fill="currentColor" stroke="none"/>',
  stop: '<rect x="4" y="4" width="8" height="8" rx="1" fill="currentColor" stroke="none"/>',
  step: '<polygon points="4.2,3.5 10.8,8 4.2,12.5" fill="currentColor" stroke="none"/><line x1="12.6" y1="3.5" x2="12.6" y2="12.5"/>',
  tree: '<rect x="2.5" y="2.5" width="4" height="4" rx="0.8"/><rect x="9.5" y="9.5" width="4" height="4" rx="0.8"/><path d="M4.5 6.5V11a1 1 0 0 0 1 1h4"/>',
  sliders: '<line x1="2.5" y1="4.5" x2="13.5" y2="4.5"/><line x1="2.5" y1="11.5" x2="13.5" y2="11.5"/><circle cx="6" cy="4.5" r="1.6" fill="currentColor" stroke="none"/><circle cx="10" cy="11.5" r="1.6" fill="currentColor" stroke="none"/>',
  scene: '<path d="M8 2 14 5.5 8 9 2 5.5z"/><polyline points="2,8.5 8,12 14,8.5"/><polyline points="2,11.5 8,15 14,11.5"/>',
  game: '<rect x="2" y="3.5" width="12" height="9" rx="1"/><polygon points="6.5,6 10.5,8 6.5,10" fill="currentColor" stroke="none"/>',
  terminal: '<rect x="2" y="3" width="12" height="10" rx="1.2"/><polyline points="4.5,6.5 6.5,8 4.5,9.5"/><line x1="8" y1="9.5" x2="11.5" y2="9.5"/>',
  gauge: '<path d="M2.5 11.5a5.5 5.5 0 1 1 11 0"/><line x1="8" y1="11.5" x2="10.8" y2="6.8"/><circle cx="8" cy="11.5" r="1.2" fill="currentColor" stroke="none"/>',
  more: '<circle cx="3.6" cy="8" r="1.1" fill="currentColor" stroke="none"/><circle cx="8" cy="8" r="1.1" fill="currentColor" stroke="none"/><circle cx="12.4" cy="8" r="1.1" fill="currentColor" stroke="none"/>',
  warn: '<path d="M8 2.6 14.4 13.4H1.6z"/><line x1="8" y1="6.2" x2="8" y2="9.6"/><circle cx="8" cy="11.6" r="0.8" fill="currentColor" stroke="none"/>',
  err: '<circle cx="8" cy="8" r="5.6"/><line x1="5.8" y1="5.8" x2="10.2" y2="10.2"/><line x1="10.2" y1="5.8" x2="5.8" y2="10.2"/>',
  info: '<circle cx="8" cy="8" r="5.6"/><line x1="8" y1="7.2" x2="8" y2="11"/><circle cx="8" cy="4.9" r="0.8" fill="currentColor" stroke="none"/>',
  image: '<rect x="2" y="2.5" width="12" height="11" rx="1.2"/><circle cx="5.6" cy="6" r="1.2"/><polyline points="3.4,12 6.6,8.6 9,11 11,8.8 13,11"/>',
  camera: '<path d="M2 5.5h7.5v6H2z"/><path d="M9.5 8l4-2.2v5.4L9.5 9z"/>',
  sun: '<circle cx="8" cy="8" r="2.8"/><line x1="8" y1="1.6" x2="8" y2="3.2"/><line x1="8" y1="12.8" x2="8" y2="14.4"/><line x1="1.6" y1="8" x2="3.2" y2="8"/><line x1="12.8" y1="8" x2="14.4" y2="8"/><line x1="3.3" y1="3.3" x2="4.5" y2="4.5"/><line x1="11.5" y1="11.5" x2="12.7" y2="12.7"/><line x1="12.7" y1="3.3" x2="11.5" y2="4.5"/><line x1="4.5" y1="11.5" x2="3.3" y2="12.7"/>',
  ui: '<rect x="2" y="2.5" width="12" height="11" rx="1.2"/><line x1="2" y1="6" x2="14" y2="6"/><line x1="5" y1="9" x2="11" y2="9"/><line x1="5" y1="11" x2="9" y2="11"/>',
  box: '<path d="M8 2 14 5v6l-6 3-6-3V5z"/><path d="M2 5l6 3 6-3"/><line x1="8" y1="8" x2="8" y2="14"/>',
  prefab: '<path d="M8 2 14 5v6l-6 3-6-3V5z"/><path d="M2 5l6 3 6-3"/><line x1="8" y1="8" x2="8" y2="14"/><circle cx="11.4" cy="4" r="1.8" fill="#1D1D1F" stroke="none"/>',
  script: '<path d="M4 2h5.5L13 5.5V14H4z"/><polyline points="9.5,2 9.5,5.5 13,5.5"/><polyline points="7,8 5.5,10 7,12"/><polyline points="9.5,8 11,10 9.5,12"/>',
  audio: '<path d="M3 6.5v3h2.5L9 12.5v-9L5.5 6.5z"/><path d="M11 6a3 3 0 0 1 0 4"/>',
  tileset: '<rect x="2.5" y="2.5" width="4.8" height="4.8" rx="0.8" fill="currentColor" stroke="none"/><rect x="8.7" y="2.5" width="4.8" height="4.8" rx="0.8"/><rect x="2.5" y="8.7" width="4.8" height="4.8" rx="0.8"/><rect x="8.7" y="8.7" width="4.8" height="4.8" rx="0.8" fill="currentColor" stroke="none"/>',
  cursor: '<path d="M4 2l8 7-4.2.6 2.4 4.4-1.8 1-2.4-4.5L3.5 13z" fill="currentColor" stroke="none"/>',
  chevL: '<polyline points="10,3.5 5.5,8 10,12.5"/>',
  expand: '<polyline points="3,7 3,3 7,3"/><polyline points="13,9 13,13 9,13"/><line x1="3.5" y1="3.5" x2="7" y2="7"/><line x1="12.5" y1="12.5" x2="9" y2="9"/>',
  dock: '<rect x="2.5" y="3" width="11" height="10" rx="1.2"/><line x1="8" y1="5.5" x2="8" y2="10.5"/><polyline points="5.5,8 8,10.5 10.5,8"/>',
  start: '<line x1="4" y1="3.5" x2="4" y2="12.5"/><polygon points="12,3.5 5.5,8 12,12.5" fill="currentColor" stroke="none"/>',
  loop: '<path d="M3.5 7a4.5 4.5 0 0 1 7.7-3.2"/><polyline points="11.2,2.5 11.2,5.4 8.3,5.4"/><path d="M12.5 9a4.5 4.5 0 0 1-7.7 3.2"/><polyline points="4.8,13.5 4.8,10.6 7.7,10.6"/>',
  animset: '<rect x="2" y="3.5" width="12" height="9" rx="1.2"/><line x1="5" y1="3.5" x2="5" y2="12.5"/><line x1="11" y1="3.5" x2="11" y2="12.5"/>',
  clip: '<rect x="2.5" y="3" width="11" height="10" rx="1.5"/><polygon points="6.5,5.8 10.6,8 6.5,10.2" fill="currentColor" stroke="none"/>',
  move: '<line x1="8" y1="2.5" x2="8" y2="13.5"/><line x1="2.5" y1="8" x2="13.5" y2="8"/><polyline points="6,4.5 8,2.5 10,4.5"/><polyline points="6,11.5 8,13.5 10,11.5"/><polyline points="4.5,6 2.5,8 4.5,10"/><polyline points="11.5,6 13.5,8 11.5,10"/>',
  rotate: '<path d="M12.6 6.2A5 5 0 1 0 13 8.6"/><polyline points="12.4,2.6 12.7,6.3 9,6.2"/>',
  scale: '<rect x="2.5" y="9" width="4.5" height="4.5" rx="0.8"/><polyline points="8.5,2.5 13.5,2.5 13.5,7.5"/><line x1="13" y1="3" x2="8.4" y2="7.6"/>',
  grid: '<rect x="2.5" y="2.5" width="4.6" height="4.6" rx="0.8"/><rect x="8.9" y="2.5" width="4.6" height="4.6" rx="0.8"/><rect x="2.5" y="8.9" width="4.6" height="4.6" rx="0.8"/><rect x="8.9" y="8.9" width="4.6" height="4.6" rx="0.8"/>',
  magnet: '<path d="M3.5 3v5.2a4.5 4.5 0 0 0 9 0V3"/><line x1="3.5" y1="6" x2="6.5" y2="6"/><line x1="9.5" y1="6" x2="12.5" y2="6"/><line x1="3.5" y1="3" x2="3.5" y2="6"/><line x1="12.5" y1="3" x2="12.5" y2="6"/>',
  eye: '<path d="M1.8 8s2.3-4.2 6.2-4.2S14.2 8 14.2 8s-2.3 4.2-6.2 4.2S1.8 8 1.8 8z"/><circle cx="8" cy="8" r="1.9"/>',
  trash: '<line x1="3" y1="4.5" x2="13" y2="4.5"/><path d="M6 4.5V3h4v1.5"/><path d="M4.5 4.5 5.3 14h5.4l.8-9.5"/>',
  pencil: '<path d="M10.3 3.2l2.5 2.5-7.6 7.6-3 .5.5-3z"/>',
  copy: '<rect x="5.5" y="2.5" width="8" height="9.5" rx="1"/><path d="M3.5 5H2.5v8.5h8V12.5"/>',
  jump: '<path d="M8.5 2.5H12v9.5H2.5V8.5"/><polyline points="7,9 13.5,2.5 9.5,2.5"/><line x1="13.5" y1="2.5" x2="13.5" y2="6.5"/>',
  clock: '<circle cx="8" cy="8" r="5.6"/><polyline points="8,4.8 8,8 10.4,9.4"/>',
  dot: '<circle cx="8" cy="8" r="3" fill="currentColor" stroke="none"/>',
  filter: '<polygon points="2,3.5 14,3.5 9.3,8.6 9.3,13 6.7,11.5 6.7,8.6"/>',
  // ---- 批⓪b 原型修订新增（16 栅格 / 1.5 描边）----
  merge: '<path d="M2.5 4.5h3.2l3.6 7h4.2"/><path d="M2.5 11.5h11"/>',                       // 控制台「折叠」= 连续重复行合并
  brush: '<path d="M8.5 7.5l5-5c.6-.6 1.6-.6 2.2 0s.6 1.6 0 2.2l-5 5z"/><path d="M8.5 7.5c-2.2 0-3.8 1.4-4 3.5-.1 1-.6 1.6-1.5 2 1.2.9 2.6 1.3 4 1 2-.4 3-2 3-4.5z"/>', // 场景工具胶囊「笔刷」位
  reset: '<path d="M10.3 4A4.6 4.6 0 1 0 12.3 9.6"/><polyline points="11.8,2.2 9.6,4.1 11.8,6"/>',   // 字段级重置 ↺（InspectorPanel ResetIconButton）
  eyeOff: '<path d="M1.8 8s2.3-4.2 6.2-4.2S14.2 8 14.2 8s-2.3 4.2-6.2 4.2S1.8 8 1.8 8z"/><line x1="2.5" y1="13.5" x2="13.5" y2="2.5"/>', // 图层停用（DrawEyeIcon off = 斜线）
  lock: '<rect x="3.5" y="7" width="9" height="6.5" rx="1.2"/><path d="M5.5 7V5a2.5 2.5 0 0 1 5 0v2"/>',            // 图层锁定
  lockOpen: '<rect x="3.5" y="7" width="9" height="6.5" rx="1.2"/><path d="M5.5 7V5a2.5 2.5 0 0 1 4.6-1.4"/>',     // 图层未锁（DrawLockIcon 开口）
  chevU: '<polyline points="3.5,10 8,5.5 12.5,10"/>',
  detach: '<rect x="2.5" y="2.5" width="4" height="4" rx="0.8"/><rect x="9.5" y="9.5" width="4" height="4" rx="0.8"/><path d="M4.5 6.5v2.2"/><path d="M4.5 12.7V11a1 1 0 0 1 1-1h1.4"/><line x1="9.4" y1="6.6" x2="6.6" y2="9.4"/>', // 脱离父级（tree 图标断链版）
  // ---- 按需窗口面板（动画状态机 / 打包）----
  state: '<rect x="2.5" y="4.5" width="11" height="7" rx="2"/><line x1="5.5" y1="8" x2="10.5" y2="8"/>',
  transition: '<path d="M2.5 11.5c1.5-5.5 7-7.5 10-4.5"/><polyline points="9.5,5 12.5,7 11,10"/>',
  branch: '<path d="M3 8h4"/><path d="M7 8c2.5 0 2.5-4 5.5-4"/><path d="M7 8c2.5 0 2.5 4 5.5 4"/><polyline points="10,1.5 12.5,4 10,6.5"/><polyline points="10,9.5 12.5,12 10,14.5"/>',
  entry: '<line x1="2.5" y1="8" x2="9" y2="8"/><polyline points="6,4.5 9.5,8 6,11.5"/><line x1="13" y1="3" x2="13" y2="13"/>',
  archive: '<rect x="2.5" y="5.5" width="11" height="8" rx="1.2"/><path d="M2 2.5h12v3H2z"/><line x1="6.5" y1="2.5" x2="6.5" y2="5.5"/><line x1="9.5" y1="2.5" x2="9.5" y2="5.5"/>',
  installer: '<path d="M8 2.5v7"/><polyline points="5,6.5 8,9.5 11,6.5"/><path d="M2.5 11v1.5h11V11"/>',
  window: '<rect x="2" y="3" width="12" height="8.5" rx="1.2"/><line x1="6" y1="14" x2="10" y2="14"/><line x1="8" y1="11.5" x2="8" y2="14"/>',
  list: '<path d="M5.5 4h8"/><path d="M5.5 8h8"/><path d="M5.5 12h8"/><circle cx="2.8" cy="4" r="0.9" fill="currentColor" stroke="none"/><circle cx="2.8" cy="8" r="0.9" fill="currentColor" stroke="none"/><circle cx="2.8" cy="12" r="0.9" fill="currentColor" stroke="none"/>',
  // ---- 批④ 补画（引擎有语义、原 72 键无字形；16 栅格 / 1.5 描边）----
  entity: '<path d="M8 2.5l5.5 5.5L8 13.5 2.5 8z"/>', // 空实体（层级行；菱形区别于通用 box）
  styleSheet: '<rect x="2.5" y="2.5" width="11" height="11" rx="1.2"/><path d="M6.3 5.7c-.9 0-1.1.5-1.1 1.3v.5c0 .6-.3.9-.9.9.6 0 .9.3.9.9v.5c0 .8.2 1.3 1.1 1.3"/><path d="M9.7 5.7c.9 0 1.1.5 1.1 1.3v.5c0 .6.3.9.9.9-.6 0-.9.3-.9.9v.5c0 .8-.2 1.3-1.1 1.3"/>', // .rcss 样式表（花括号）
  sidebar: '<rect x="2.5" y="3" width="11" height="10" rx="1.2"/><line x1="6" y1="3" x2="6" y2="13"/>', // 目录树开关（左栏）
  star: '<path d="M8 2.6l1.7 3.4 3.7.5-2.7 2.6.6 3.7L8 11.1 4.7 12.8l.6-3.7-2.7-2.6 3.7-.5z"/>', // 收藏
  sort: '<line x1="5.5" y1="3.5" x2="5.5" y2="12.5"/><polyline points="3.7,10.7 5.5,12.7 7.3,10.7"/><line x1="10.5" y1="3.5" x2="10.5" y2="12.5"/><polyline points="8.7,5.5 10.5,3.5 12.3,5.5"/>', // 排序（双向箭头）
  home: '<path d="M2.5 8 8 3l5.5 5"/><path d="M4 7.5V13h8V7.5"/>', // 主目录
  import: '<path d="M2.5 11v2h11v-2"/><line x1="8" y1="2.5" x2="8" y2="9.5"/><polyline points="5,6.5 8,9.5 11,6.5"/>', // 导入
  folderPlus: '<path d="M2 4.5h4l1.6 1.8H14v6.7a1 1 0 0 1-1 1H3a1 1 0 0 1-1-1z"/><line x1="8" y1="7.8" x2="8" y2="12.2"/><line x1="5.8" y1="10" x2="10.2" y2="10"/>', // 新建文件夹
  stateMachine: '<rect x="2.5" y="9" width="4.5" height="3.5" rx="1"/><rect x="9" y="3.5" width="4.5" height="3.5" rx="1"/><path d="M5 9V6.5a1 1 0 0 1 1-1h3"/>', // .controller 状态机（两节点 + 连线）
  table: '<rect x="2.5" y="3" width="11" height="10" rx="1.2"/><line x1="2.5" y1="6.5" x2="13.5" y2="6.5"/><line x1="6.2" y1="6.5" x2="6.2" y2="13"/><line x1="9.8" y1="6.5" x2="9.8" y2="13"/>', // .tab 表
  font: '<line x1="4.5" y1="13" x2="8" y2="3"/><line x1="8" y1="3" x2="11.5" y2="13"/><line x1="6" y1="9.5" x2="10" y2="9.5"/>', // 字体资产
  assetScene: '<rect x="2.5" y="6.5" width="11" height="7" rx="1"/><line x1="2.5" y1="3.5" x2="13.5" y2="3.5"/><line x1="2.5" y1="3.5" x2="2.5" y2="6.5"/><line x1="13.5" y1="3.5" x2="13.5" y2="6.5"/><line x1="5.5" y1="3.5" x2="6.5" y2="6.5"/><line x1="8.5" y1="3.5" x2="9.5" y2="6.5"/><line x1="11.5" y1="3.5" x2="12.5" y2="6.5"/>', // .scene 场景文件（场记板）
};
export function icon(name, x, y, size, color = T.text, sw = 1.5, op = 1) {
  const def = ICONS[name] ?? ICONS.box;
  push(`<g transform="translate(${n(x)} ${n(y)}) scale(${n(size / 16)})" color="${color}" opacity="${op}"><g fill="none" stroke="currentColor" stroke-width="${n((sw * 16) / size)}" stroke-linecap="round" stroke-linejoin="round">${def}</g></g>`);
}
export function caret(x, y, color) { push(`<path d="M${n(x)} ${n(y - 2.5)}h8l-4 5z" fill="${color}"/>`); }

// ---------------- 基础控件 ----------------
export function button(x, y, label, o = {}) {
  const size = o.size ?? 16, h = o.h ?? 26, padX = o.padX ?? 10;
  const iw = o.icon ? 22 : 0;
  const w = o.w ?? padX * 2 + iw + tw(label, size) + (o.caret ? 16 : 0);
  const bx = o.right != null ? o.right - w : x;
  const col = o.disabled ? T.textDim : (o.color ?? T.text);
  rect(bx, y, w, h, { fill: o.fill ?? T.bgMid, r: o.r ?? 3, stroke: o.stroke, sw: o.sw ?? 1 });
  let cx = bx + padX;
  if (o.icon) { icon(o.icon, cx, y + (h - 16) / 2, 16, col, 1.5, o.disabled ? 0.45 : 1); cx += iw; }
  if (label) text(cx, y + h / 2 + size * 0.36, label, { size, fill: col, op: o.disabled ? 0.8 : undefined });
  if (o.caret) caret(bx + w - padX - 8, y + h / 2, col);
  return w;
}
export function iconBtn(x, y, name, o = {}) {
  const sz = o.sz ?? 24, isz = o.iconSize ?? 16;
  const on = !!o.on;
  if (on || o.hover || o.fill) rect(x, y, sz, sz, { fill: o.fill ?? (on ? T.accentDim : T.bgHover), r: 3 });
  icon(name, x + (sz - isz) / 2, y + (sz - isz) / 2, isz, o.disabled ? T.textDim : (on ? T.textBright : (o.color ?? T.text)), o.sw ?? 1.5, o.disabled ? 0.4 : (o.op ?? 1));
  return sz;
}
export function field(x, y, w, label, o = {}) {
  const h = o.h ?? 26, size = o.size ?? 16;
  rect(x, y, w, h, { fill: o.fill ?? T.bgMid, r: 3, stroke: o.stroke, sw: o.sw ?? 1 });
  if (o.focused) rect(x + 0.5, y + 0.5, w - 1, h - 1, { r: 2.5, stroke: T.accent, sw: 1.2 });
  let tx = x + 8;
  if (o.icon) { icon(o.icon, x + 8, y + (h - 16) / 2, 16, T.textDim, 1.5); tx = x + 30; }
  if (o.prefix) { text(x + 8, y + h / 2 + 13 * 0.36, o.prefix, { size: 13, fill: T.textDim }); tx = x + 22; }
  const rightPad = o.suffix ? tw(o.suffix, 13) + 20 : (o.clear ? 22 : (o.caret ? 20 : 8));
  const room = x + w - rightPad - tx;
  if (o.clip) {
    const id = `clip${++clipSeq}`;
    push(`<clipPath id="${id}"><rect x="${n(tx)}" y="${n(y)}" width="${n(Math.max(8, room))}" height="${h}"/></clipPath><g clip-path="url(#${id})">`);
    text(tx, y + h / 2 + size * 0.36, label, { size, fill: o.color ?? T.text });
    push('</g>');
  } else text(tx, y + h / 2 + size * 0.36, fit(label, Math.max(8, room), size), { size, fill: o.color ?? (o.hint ? T.textDim : T.text), anchor: o.alignRight ? 'end' : undefined });
  if (o.alignRight) { /* noop: 用 x 定位在调用侧 */ }
  if (o.suffix) text(x + w - 8, y + h / 2 + 13 * 0.36, o.suffix, { size: 13, fill: T.textDim, anchor: 'end' });
  if (o.clear) icon('close', x + w - 22, y + (h - 16) / 2, 16, T.textDim, 1.5);
  if (o.caret) caret(x + w - 16, y + h / 2, T.textDim);
  if (o.focused && !o.clip && !o.alignRight) line(tx + tw(label, size) + 2, y + 5, tx + tw(label, size) + 2, y + h - 5, { stroke: T.textBright, sw: 1.2 });
}
// 右对齐数值输入（Inspector 用）：值与单位靠右；o.disabled = 运行时字段 / 禁用态灰显
export function numField(x, y, w, value, o = {}) {
  const h = o.h ?? 24, dis = !!o.disabled;
  rect(x, y, w, h, { fill: o.fill ?? (dis ? T.bgDeep : T.bgMid), r: 3, stroke: o.stroke, sw: o.sw ?? 1 });
  if (o.prefix) text(x + 7, y + h / 2 + 13 * 0.36, o.prefix, { size: 13, fill: T.textDim });
  text(x + w - (o.suffix ? 16 : 7), y + h / 2 + 16 * 0.36, String(value), { size: o.size ?? 16, fill: o.color ?? (dis ? T.textDim : T.text), anchor: 'end' });
  if (o.suffix) text(x + w - 6, y + h / 2 + 13 * 0.36, o.suffix, { size: 13, fill: T.textDim, anchor: 'end' });
}
export function check(x, y, label, on, o = {}) {
  const off = !!o.disabled;
  rect(x, y, 16, 16, { fill: on && !off ? T.accent : T.bgMid, r: 3, stroke: on && !off ? T.accent : T.border, sw: 1 });
  if (on) icon('check', x + 0.5, y + 0.5, 15, off ? T.textDim : INK, 2.2);
  if (label) text(x + 24, y + 13, label, { size: o.size ?? 16, fill: o.color ?? T.text });
}
export function chip(x, y, label, o = {}) {
  const size = o.size ?? 13, h = o.h ?? 22;
  const w = o.w ?? tw(label, size) + (o.padX ?? 10) * 2;
  rect(x, y, w, h, { fill: o.fill ?? T.popup, r: o.r ?? h / 2, stroke: o.stroke ?? T.border, sw: o.sw ?? 1, op: o.op });
  text(x + w / 2, y + h / 2 + size * 0.36, label, { size, fill: o.color ?? T.textBright, anchor: 'middle' });
  return w;
}
export function tag(x, y, label, fill = T.accentDim, col = T.textBright) {
  const w = tw(label, 13) + 14;
  rect(x, y - 14, w, 21, { fill, r: 10.5 });
  text(x + 7, y + 1, label, { size: 13, fill: col });
  return w;
}
export function badge(x, y, num) {
  circle(x, y, 11, { fill: T.accent });
  text(x, y + 5, String(num), { anchor: 'middle', size: 13, fill: INK, weight: 700 });
}
export function callout(bx, by, num, tx, ty) {
  line(bx + (tx > bx ? 10 : -10), by + (ty > by ? 8 : -8), tx, ty, { stroke: T.accent, sw: 1, op: 0.7 });
  badge(bx, by, num);
}
// Play 态提示条：蓝底 + accent 点 + 亮字（检查器 Play 横幅 / 动画面板只读横幅共用；M4.7 D3）
export function playBanner(w, label, o = {}) {
  const h = o.h ?? 30;
  rect(0, 0, w, h, { fill: PLAY_BANNER_BG });
  circle(14, h / 2, 3, { fill: T.accent });
  text(26, h / 2 + 13 * 0.36, label, { size: 13, fill: T.textBright });
  if (o.right) text(w - 10, h / 2 + 13 * 0.36, o.right, { size: 13, fill: T.link, anchor: 'end' });
}
export function menu(x, y, items, w = 200) {
  const RH = 26;
  let h = 14;
  for (const it of items) h += it === '-' ? 9 : RH;
  rect(x + 2, y + 3, w, h, { fill: '#000000', op: 0.35, r: 4 });
  rect(x, y, w, h, { fill: T.menuBg, r: 3, stroke: T.border });
  let cy = y + 7;
  for (const it of items) {
    if (it === '-') { line(x + 8, cy + 4, x + w - 8, cy + 4); cy += 9; continue; }
    const col = it.disabled ? T.textDim : (it.danger ? T.error : T.text);
    if (it.hl) rect(x + 4, cy, w - 8, RH, { fill: T.bgHover, r: 3 });
    if (it.icon) icon(it.icon, x + 12, cy + 5, 16, col, 1.5, it.disabled ? 0.45 : 1);
    text(x + (it.icon ? 36 : 12), cy + 18, it.label, { fill: col });
    if (it.checked) icon('check', x + w - 26, cy + 5, 16, T.accent, 2);
    if (it.hint) text(x + w - (it.checked ? 32 : 12), cy + 18, it.hint, { size: 13, fill: T.textDim, anchor: 'end' });
    cy += RH;
  }
  return h;
}
export function scrollThumb(x, y, h, o = {}) {
  const w = o.w ?? 4;
  const trackH = o.trackH ?? h;
  rect(x, y, w, trackH, { fill: '#FFFFFF', op: 0.03, r: w / 2 });
  rect(x, y + (o.off ?? 0), w, h, { fill: T.textDim, op: 0.45, r: w / 2 });
}
export function emptyState(cx, cy, iconName, title, hint, o = {}) {
  icon(iconName, cx - 16, cy - 44, 32, T.textDim, 1.2, 0.9);
  text(cx, cy + 4, title, { size: 16, fill: T.text, anchor: 'middle' });
  if (hint) text(cx, cy + 28, hint, { size: 13, fill: T.textDim, anchor: 'middle' });
  if (o.action) {
    const bw = tw(o.action, 16) + 24;
    button(cx - bw / 2, cy + 44, o.action, { w: bw, h: 26, fill: T.accentDim, color: T.textBright });
  }
}

// ---------------- 编辑器框架（菜单 / 工具栏 / 页签 / 状态栏） ----------------
export function menuBar(w, o = {}) {
  rect(0, 0, w, S.menu, { fill: T.titleBg });
  let x = 12;
  for (const label of ['文件', '编辑', '资源', '实体', '窗口', '帮助']) {
    text(x, 19, label, { size: 16, fill: T.text });
    x += tw(label, 16) + 20;
  }
  if (o.project) text(w - 12, 19, o.project, { size: 13, fill: T.textDim, anchor: 'end' });
  line(0, S.menu - 0.5, w, S.menu - 0.5, { stroke: '#0D0D0F' });
}

export function toolBar(w, o = {}) {
  const playing = !!o.playing;
  rect(0, 0, w, S.toolbar, { fill: T.menuBg });
  // 左段：撤销 / 重做 / 保存（新增，接线既有命令）
  let x = 8;
  x += iconBtn(x, 7, 'undo', { disabled: !o.canUndo }) + 2;
  x += iconBtn(x, 7, 'redo', { disabled: !o.canRedo }) + 8;
  iconBtn(x, 7, 'save');
  if (o.dirty) circle(x + 19, 10, 3, { fill: T.warn });
  // 中段：Play / Pause / Step（水平居中）
  const pw = 78, ph = 28;
  const groupW = pw + 8 + 28 + 8 + 28;
  const gx = Math.round((w - groupW) / 2), gy = 5;
  rect(gx - 4, gy - 2, groupW + 8, ph + 4, { fill: T.titleBg, r: 4 });
  rect(gx, gy, pw, ph, { fill: playing ? T.stop : T.accentDim, r: 3 });
  icon(playing ? 'stop' : 'play', gx + 10, gy + 6, 16, playing ? '#FFFFFF' : T.textBright);
  text(gx + 32, gy + 19, playing ? '停止' : '播放', { size: 16, fill: playing ? '#FFFFFF' : T.textBright });
  iconBtn(gx + pw + 8, gy + 2, 'pause', { disabled: !playing, on: playing && o.paused, sz: 24 });
  iconBtn(gx + pw + 8 + 28 + 8, gy + 2, 'step', { disabled: !playing, sz: 24 });
  if (playing) {
    const label = 'Play 中';
    const cw = tw(label, 13) + 18;
    rect(gx + groupW + 18, gy + 4, cw, 20, { fill: T.popup, r: 10, stroke: T.accent, sw: 1 });
    circle(gx + groupW + 27, gy + 14, 3, { fill: T.accent });
    text(gx + groupW + 34, gy + 14 + 13 * 0.36, label, { size: 13, fill: T.textBright });
  }
  // 右段：Layout 下拉
  const lw = 150;
  button(w - 8 - lw, 6, o.layout ?? '默认布局', { w: lw, caret: true, h: 26 });
  line(0, S.toolbar - 0.5, w, S.toolbar - 0.5, { stroke: '#0D0D0F' });
}

export function statusBar(w, o = {}) {
  rect(0, 0, w, S.status, { fill: T.titleBg });
  line(0, 0.5, w, 0.5, { stroke: '#0D0D0F' });
  let x = 12;
  text(x, 18, o.scene ?? 'Grass.scene', { size: 16, fill: o.playing ? T.textBright : T.text });
  x += tw(o.scene ?? 'Grass.scene', 16) + 6;
  if (o.dirty) { circle(x + 2, 13, 3, { fill: T.warn }); x += 12; }
  text(x, 18, '·', { size: 13, fill: T.textDim }); x += 12;
  text(x, 18, o.project ?? 'svr-test', { size: 13, fill: T.textDim });
  if (o.noProject) {
    x += tw(o.project ?? '', 13) + 16;
    text(x, 18, '未打开项目', { size: 13, fill: T.error });
  }
  // 右段：自右向左排；分隔点只画在相邻两段之间（原 seg() 给最左一段也补了个点 = 多一个前导点）
  let rx = w - 12;
  const seg = (label, color = T.textDim, size = 13) => {
    const wd = tw(label, size);
    text(rx - wd, 18, label, { size, fill: color });
    rx -= wd + 16;
  };
  const segDot = () => { text(rx + 8, 18, '·', { size: 13, fill: T.textDim }); rx -= 12; };
  seg('62 FPS'); segDot();
  seg('1440×900'); segDot();
  seg('1.0×');
  if (o.lastBuild != null) { segDot(); seg(`编译 ${o.lastBuild}s`); }
  if (o.compiling) {
    segDot();
    const label = '编译中…';
    text(rx - tw(label, 13), 18, label, { size: 13, fill: T.warn });
    rx -= tw(label, 13) + 16;
  }
  if (o.playing) {
    segDot();
    const label = 'Play 中';
    const cw = tw(label, 13) + 16;
    rx -= cw;
    rect(rx, 5, cw, 17, { fill: T.accentDim, r: 8.5 });
    text(rx + cw / 2, 5 + 8.5 + 13 * 0.36, label, { size: 13, fill: T.textBright, anchor: 'middle' });
    rx -= 16;
  }
  const mid = `选中 ${o.selection ?? 2}  ·  实体 ${o.entities ?? 41}  ·  精灵 ${o.sprites ?? 37}`;
  text(w / 2, 18, mid, { size: 13, fill: T.textDim, anchor: 'middle' });
}

// 页签：tabs = [{label, badge?}]；active = 下标
export function tabBar(w, tabs, active) {
  rect(0, 0, w, S.tabs, { fill: T.titleBg });
  let x = 0;
  tabs.forEach((t, i) => {
    const label = t.badge != null ? `${t.label} (${t.badge})` : t.label;
    const wd = tw(label, 16) + (i === active ? 64 : 48);
    if (i === active) {
      path(`M${n(x)} ${S.tabs}V6q0-4 4-4h${n(wd - 8)}q4 0 4 4v${S.tabs - 6}z`, { fill: T.tabOn });
      text(x + 16, 20, label, { size: 16, fill: T.textBright });
      icon('close', x + wd - 26, 7, 16, T.textDim, 1.5);
    } else {
      text(x + 16, 20, label, { size: 16, fill: T.textDim });
    }
    x += wd;
  });
  line(0, S.tabs - 0.5, w, S.tabs - 0.5, { stroke: '#0D0D0F' });
  // 页签右侧空白区填充（与面板底同色）
  rect(x, 0, w - x, S.tabs, { fill: T.titleBg });
}

// 面板框：页签 + 主体（body 在局部坐标 0,0 起绘制，已裁到 body 区域）
export function panelBox(w, h, tabs, active, body) {
  tabBar(w, tabs, active);
  rect(0, S.tabs, w, h - S.tabs, { fill: T.bgDeep });
  clipped(0, S.tabs, w, h - S.tabs, () => G(0, S.tabs, body));
}

// ---------------- 像素素材（示意精灵；12×12 字符画） ----------------
export const PAL = {
  H: '#4A3123', S: '#F0C69A', K: '#1B1B1F', R: '#D9583F', D: '#30435F', B: '#6B4A2B',
  W: '#FFFFFF', Y: '#F2C94C', y: '#C9962A', X: '#1A1A1D', L: '#C9CED4', C: '#6FD3E0',
  E: '#E0453A', V: '#8E6FD0', G: '#6FBF4A', g: '#3F8A2E',
};
export const PIX = {
  idle: ['............', '...HHHHHH...', '..HHHHHHHH..', '..HSSSSSSH..', '..HSKSSKSS..', '...SSSSSS...', '....SSSS....', '..RRRRRRRR..', '.SRRRRRRRRS.', '.SRRRRRRRRS.', '...DD..DD...', '...BB..BB...'],
  run: ['............', '...HHHHHH...', '..HHHHHHHH..', '..HSSSSSSH..', '..HSSKSSKS..', '...SSSSSS...', '..RRRRRRRR..', '..SRRRRRRS..', '...RRRRRR...', '..DD....DD..', '.BB......BB.', '............'],
  attack: ['..........WW', '...HHHHHH.WW', '..HHHHHHHHWW', '..HSSSSSSH.W', '..HSKSSKSSSW', '...SSSSSS...', '..RRRRRRRR..', '..RRRRRRRR..', '...RRRRRR...', '...DD..DD...', '...BB..BB...', '............'],
  dead: ['............', '............', '............', '............', '............', '............', '............', '..BBBB.DD...', '...DD.RRRR..', '..RRRRRRHH..', '..SSSSHHHH..', '...SKSS.....'],
  shadow: ['............', '............', '............', '............', '............', '............', '............', '............', '....XXXX....', '..XXXXXXXX..', '.XXXXXXXXXX.', '..XXXXXXXX..'],
  spark: ['............', '............', '.....YY.....', '....YYYY....', '...YYWWYY...', '.YYYYWWYYYY.', '.YYWWWWWWYY.', '.YYYYWWYYYY.', '...YYWWYY...', '....YYYY....', '.....YY.....', '............'],
  dust: ['............', '............', '............', '...LL...L...', '..LLLL.LLL..', '.LLLLL.LLLL.', '.LLLLL.LLL..', '..LLL...L...', '............', '............', '............', '............'],
  coin: ['............', '............', '...YYYYYY...', '..YYyyyyYY..', '.YYyYYYYyYY.', '.YyYYWWYYyY.', '.YyYYWWYYyY.', '.YYyYYYYyYY.', '..YYyyyyYY..', '...YYYYYY...', '............', '............'],
  slime: ['............', '............', '....GGGG....', '..GGGGGGGG..', '.GGWKGGGWKG.', 'GGGWKGGGWKGG', 'GGGGGGGGGGGG', 'GGgggggggGGG', '.GGGGGGGGGG.', '..GGGGGGGG..', '............', '............'],
  tile: ['GGGgGGGgGGGg', 'GgGGGGgGGGGG', 'GGGGgGGGGGgG', 'gGGGGGgGGGGG', 'GGGgGGGGGgGG', 'GGGGgGGGGGGg', 'GgGGGGgGGGGG', 'GGGGgGGGGGgG', 'gGGGGGgGGGGG', 'GGGgGGGGGgGG', 'GGGGgGGGGGGg', 'GgGGGgGGGGGG'],
};
export function pixel(x, y, rows, pal = PAL, cell = 4) {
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

// ---------------- 原型页 ----------------
export function sheet(w, h, inner, title) {
  return `<svg xmlns="http://www.w3.org/2000/svg" width="${w}" height="${Math.round(h)}" viewBox="0 0 ${w} ${Math.round(h)}" font-family="${FONT}">\n<title>${esc(title)}</title>\n<rect width="${w}" height="${Math.round(h)}" fill="${T.page}"/>\n${inner}\n</svg>\n`;
}
export function heading(x, y, title, sub) {
  text(x, y, title, { size: 22, fill: T.textBright, weight: 700 });
  if (sub) text(x, y + 26, sub, { size: 14, fill: T.pageDim });
}
export function pageTitle(x, y, title, sub, tags = [], endX = 1360) {
  text(x, y, title, { size: 30, fill: T.textBright, weight: 700 });
  text(x, y + 30, sub, { size: 14, fill: T.pageDim });
  let tx = endX - x;
  for (let i = tags.length - 1; i >= 0; i--) {
    const t = tags[i];
    const wd = tw(t, 13) + 14;
    tx -= wd;
    tag(x + tx, y - 4, t);
    tx -= 10;
  }
}
