// Lemon 编辑器 · 动画面板重设计（底部停靠 + 大窗模式）
// 现状依据：AnimationPanel v3.2（左列集/段 + 右区工具条/72px 当前帧/事件 chips/胶片带）。
import {
  T, G, rect, circle, line, text, tw, icon, button, iconBtn, field,
  numField, menu, pixel, PIX, PAL, tabBar, sheet, heading, pageTitle,
  reset, out, playBanner,
} from './ui.mjs';

const M = 40, PAGE = 1400;
const HURT_PAL = { ...PAL, R: '#B94A3F', H: '#5A3B2A', S: '#F3CDAE' };
const DASH_PAL = { ...PAL, R: '#3E6FB0', D: '#2D4A6E' };
const CAST_PAL = { ...PAL, R: '#6E5AA8', D: '#3E3568' };

const SEGS = [
  { name: 'idle', meta: '8 帧 · 0.67 s', pix: PIX.idle },
  { name: 'run', meta: '16 帧 · 1.33 s', pix: PIX.run, sel: true, dirty: true },
  { name: 'attack', meta: '5 帧 · 0.42 s', pix: PIX.attack },
  { name: 'hurt', meta: '3 帧 · 0.25 s', pix: PIX.run, pal: HURT_PAL },
  { name: 'dash', meta: '6 帧 · 0.50 s', pix: PIX.run, pal: DASH_PAL },
  { name: 'dead', meta: '5 帧 · 0.42 s', pix: PIX.dead },
  { name: 'cast', meta: '7 帧 · 0.58 s', pix: PIX.attack, pal: CAST_PAL },
  { name: 'walk', meta: '12 帧 · 1.00 s', pix: PIX.run },
  { name: 'jump', meta: '6 帧 · 0.50 s', pix: PIX.idle },
];
const EVENTS = [
  { frame: 2, name: 'footstep', id: 1 },
  { frame: 6, name: 'hit', id: 2 },
  { frame: 6, name: 'shoot', id: 3 },
];
const NFRAMES = 16;

function checker(x, y, w, h, cell = 8) {
  for (let yy = 0; yy < h; yy += cell) {
    for (let xx = 0; xx < w; xx += cell) {
      const on = ((Math.floor(xx / cell) + Math.floor(yy / cell)) % 2) === 0;
      rect(x + xx, y + yy, Math.min(cell, w - xx), Math.min(cell, h - yy), {
        fill: on ? '#242427' : '#1B1B1E',
      });
    }
  }
}
function frameData(i) {
  const pix = i % 5 === 4 ? PIX.attack : (i % 2 ? PIX.run : PIX.idle);
  return { pix, pal: PAL, dy: i % 2 ? 1 : 0 };
}
function frameCell(x, y, size, i, o = {}) {
  rect(x, y, size, size, { fill: '#141416', r: 2, stroke: '#2C2C30' });
  checker(x + 1, y + 1, size - 2, size - 2, 8);
  const d = frameData(i);
  const cell = Math.max(1, Math.floor((size * 0.72) / 12));
  const art = 12 * cell;
  pixel(x + (size - art) / 2, y + (size - art) / 2 + (d.dy || 0), d.pix, d.pal, cell);
  if (o.hover) rect(x, y, size, size, { fill: '#FFFFFF', op: 0.05 });
  if (o.sel) rect(x - 1, y - 1, size + 2, size + 2, { stroke: T.accent, sw: 2.5, r: 2 });
  else if (o.multi) rect(x - 1, y - 1, size + 2, size + 2, { stroke: T.accentDim, sw: 1.5, r: 2 });
  if (o.play) rect(x - 3, y - 3, size + 6, size + 6, { stroke: T.textBright, sw: 1.5, r: 3 });
  if (o.event) {
    circle(x + size - 6, y + 6, 3.5, { fill: T.warn });
    if (o.ring) circle(x + size - 6, y + 6, 6, { stroke: T.warn, sw: 1.5 });
  }
  const col = o.sel ? T.accent : T.textDim;
  text(x + size / 2, y + size + 13, String(i).padStart(2, '0'), {
    size: 13, fill: col, anchor: 'middle',
  });
}
function segThumb(x, y, size, pix, pal = PAL) {
  rect(x, y, size, size, { fill: '#141416', r: 2, stroke: '#2C2C30' });
  checker(x + 1, y + 1, size - 2, size - 2, 6);
  const cell = Math.max(1, Math.floor((size * 0.72) / 12));
  const art = 12 * cell;
  pixel(x + (size - art) / 2, y + (size - art) / 2, pix, pal, cell);
}
function segRow(x, y, w, seg, o = {}) {
  const h = o.h ?? 44, th = o.thumb ?? 32, sx = o.sx ?? 6, tx = o.tx ?? 46;
  const ns = o.nameSize ?? 16, ms = o.metaSize ?? 13;
  if (seg.sel) {
    rect(x, y, w, h, { fill: T.selRow, r: 3 });
    rect(x, y, 2, h, { fill: T.accent, r: 1 });
  } else if (o.hover) rect(x, y, w, h, { fill: T.bgHover, r: 3 });
  segThumb(x + sx, y + (h - th) / 2, th, seg.pix, seg.pal)
  text(x + tx, y + h * 0.42, seg.name, { size: ns, fill: seg.sel ? T.textBright : T.text });
  text(x + tx, y + h * 0.42 + ms + 5, seg.meta, {
    size: ms, fill: seg.dangling ? T.error : T.textDim,
  });
  if (seg.dirty && seg.sel) circle(x + w - 10, y + h / 2, 3, { fill: T.warn });
}
function leftColumn(x, y, w, h, o = {}) {
  const compact = !!o.compact;
  rect(x, y, w, h, { fill: T.bgDeep, r: 3, stroke: T.border });
  const cx = x + 8, cw = w - 16;
  if (!compact) {
    text(cx, y + 18, '动画集', { size: 13, fill: T.textDim });
    field(cx, y + 26, cw, 'hero.ani', { icon: 'animset', h: 26 });
    let ix = cx;
    for (const ic of ['plus', 'pencil', 'copy', 'minus']) {
      iconBtn(ix, y + 58, ic, { sz: 24 }); ix += 28;
    }
    text(x + w - 8, y + 75, '9 段', { size: 13, fill: T.textDim, anchor: 'end' });
    field(cx, y + 90, cw, '搜索动画…', { icon: 'search', h: 26, hint: true });
    let ry = y + 124;
    const rows = SEGS;
    for (const s of rows) { segRow(cx, ry, cw, s); ry += 44; }
  } else {
    field(cx, y + 8, cw, 'hero.ani', { icon: 'animset', h: 24 });
    let ix = cx;
    for (const ic of ['plus', 'pencil', 'copy', 'minus']) {
      iconBtn(ix, y + 38, ic, { sz: 24 }); ix += 28;
    }
    text(x + w - 8, y + 54, '9 段', { size: 13, fill: T.textDim, anchor: 'end' });
    field(cx, y + 66, cw, '搜索动画…', { icon: 'search', h: 24, hint: true, size: 13 });
    let ry = y + 96;
    for (const s of [SEGS[1], SEGS[0]]) { segRow(cx, ry, cw, s, { h: 40, thumb: 28, tx: 42, sx: 6 }); ry += 40; }
    text(cx, y + h - 10, '9 段 · 滚动查看更多', { size: 13, fill: T.textDim });
  }
}
function breadcrumb(x, y, o = {}) {
  if (o.bare) {
    text(x, y, 'run.clip', { size: 16, fill: T.textBright });
    if (o.dirty) circle(x + tw('run.clip', 16) + 8, y - 4, 3, { fill: T.warn });
    return;
  }
  const set = o.set ?? 'hero.ani', clip = o.clip ?? 'run';
  text(x, y, set, { size: 13, fill: T.textDim });
  let cx = x + tw(set, 13) + 8;
  text(cx, y, '/', { size: 13, fill: T.textDim }); cx += 12;
  text(cx, y, clip, { size: 16, fill: T.textBright });
  if (o.dirty) circle(cx + tw(clip, 16) + 8, y - 4, 3, { fill: T.warn });
}
function saveButton(x, y, dirty, disabled) {
  const w = 66, h = 24;
  // 只读态不亮强调边框（评审：条件应为 dirty && !disabled）
  rect(x, y, w, h, { fill: dirty && !disabled ? T.accentDim : T.bgMid, r: 3, stroke: dirty && !disabled ? T.accent : undefined, sw: 1 });
  icon('save', x + 8, y + 4, 16, disabled ? T.textDim : T.text, 1.5, disabled ? 0.4 : 1);
  text(x + 28, y + 17, '保存', { size: 16, fill: disabled ? T.textDim : T.text });
  if (dirty && !disabled) circle(x + w - 6, y + 5, 3, { fill: T.warn });
}
function bigToggle(x, y, floating, disabled) {
  iconBtn(x, y, floating ? 'dock' : 'expand', {
    sz: 24, on: false, disabled, color: T.accent, fill: T.bgMid,
  });
}
function frameOps(x, y, w, o = {}) {
  const compact = !!o.compact, dis = !!o.disabled;
  const addW = compact ? 88 : 100;
  button(x, y, '添加帧', { icon: 'plus', caret: true, w: addW, h: 26, fill: dis ? T.bgMid : T.accentDim, color: dis ? T.textDim : T.textBright, disabled: dis, padX: 8 });
  let cx = x + addW + 6;
  button(cx, y, '复制帧', { w: compact ? 60 : 66, h: 26, disabled: dis, padX: 8 });
  cx += (compact ? 60 : 66) + 6;
  button(cx, y, '删除帧', { w: compact ? 60 : 66, h: 26, disabled: dis, padX: 8 });
  cx += (compact ? 60 : 66) + 10;
  line(cx, y + 5, cx, y + 21, { stroke: T.border }); cx += 10;
  text(cx, y + 17, 'fps', { size: 13, fill: T.textDim }); cx += 24;
  numField(cx, y + 1, 50, '12', { h: 24, color: dis ? T.textDim : T.text });
  cx += 58;
  field(cx, y + 1, 84, '循环', { h: 24, caret: true, color: dis ? T.textDim : T.text, size: 16 });
  cx += 92;
  if (o.bare) {
    text(cx, y + 17, '名称', { size: 13, fill: T.textDim }); cx += 28;
    field(cx, y + 1, 80, 'run', { h: 24, color: dis ? T.textDim : T.text });
  }
}
function transport(x, y, o = {}) {
  const sz = o.sz ?? 24, gap = o.gap ?? 4;
  const dis = false;
  const bx = (i) => x + i * (sz + gap);
  iconBtn(bx(0), y, 'start', { sz, disabled: dis });
  iconBtn(bx(1), y, 'chevL', { sz, disabled: dis });
  // 播放键 = 主按钮（accentDim 底）
  rect(bx(2), y, sz, sz, { fill: T.accentDim, r: 3 });
  icon('play', bx(2) + 4, y + 4, sz - 8, T.textBright);
  iconBtn(bx(3), y, 'chevR', { sz, disabled: dis });
  return 4 * sz + 3 * gap;
}
function infoLine(x, y, o = {}) {
  text(x, y, '帧 7 / 16 · 0.083 s/帧 · 总长 1.33 s', { size: 13, fill: T.textDim });
  if (o.compact) return;
  circle(x + 3, y + 24, 3, { fill: T.warn });
  text(x + 10, y + 28, '有未保存改动', { size: 13, fill: T.warn });
  text(x, y + 52, 'Space 播放/暂停 · 拖入图片 = 加帧', { size: 13, fill: T.textDim });
}
function eventChips(x, y, w, o = {}) {
  text(x, y + 15, '帧事件', { size: 13, fill: T.textDim });
  let cx = x + 44;
  const compact = !!o.compact;
  const ro = !!o.ro;
  const items = compact ? EVENTS.slice(0, 2) : EVENTS;
  for (const e of items) {
    const lab = `${e.name}·#${e.id}`;
    const cw = tw(lab, 13) + 34;
    if (cx + cw > x + w - 70) break;
    rect(cx, y + 1, cw, 20, { fill: T.menuBg, r: 10, stroke: T.border });
    circle(cx + 9, y + 11, 3, { fill: T.warn });
    text(cx + 16, y + 15, lab, { size: 13, fill: T.text });
    icon('close', cx + cw - 17, y + 4, 12, T.textDim, 1.4);
    cx += cw + 6;
  }
  rect(cx, y + 1, 62, 20, { fill: T.popup, r: 10, stroke: ro ? T.border : T.accent });
  text(cx + 31, y + 15, '＋ 添加事件', { size: 13, fill: ro ? T.textDim : T.accent, anchor: 'middle' });
}
function stripHeader(x, y, w, o = {}) {
  iconBtn(x, y, 'minus', { sz: 18, iconSize: 14, color: T.textDim });
  iconBtn(x + 20, y, 'plus', { sz: 18, iconSize: 14, color: T.textDim });
  text(x + 46, y + 14, '帧列表', { size: 13, fill: T.textDim });
  text(x + 100, y + 14, '拖拽重排 · Del 删 · Ctrl+D 复制', { size: 13, fill: T.textDim });
  text(x + w, y + 14, '16 帧', { size: 13, fill: T.textDim, anchor: 'end' });
}
function filmstrip(x, y, w, h, o = {}) {
  rect(x, y, w, h, { fill: T.titleBg, r: 3, stroke: T.border });
  const compact = !!o.compact;
  const size = compact ? 44 : 76;
  const gap = compact ? 4 : 8;
  const count = compact ? 7 : NFRAMES;
  const cols = Math.max(1, Math.floor((w - 20 + gap) / (size + gap)));
  const pitch = size + 22;
  const top = compact ? 6 : 10;
  for (let i = 0; i < count; i++) {
    const c = i % cols, r = Math.floor(i / cols);
    const xx = x + 10 + c * (size + gap);
    const yy = y + top + r * pitch;
    frameCell(xx, yy, size, i, {
      sel: i === 6,
      event: EVENTS.some((e) => e.frame === i),
      ring: EVENTS.filter((e) => e.frame === i).length > 1,
    });
  }
  // 尾部拖放追加格（只读态不显示——拖放已被禁用）
  if (!o.ro) {
    const di = count;
    const c = di % cols, r = Math.floor(di / cols);
    const dx = x + 10 + c * (size + gap);
    const dy = y + top + r * pitch;
    rect(dx, dy, size, size, { fill: T.popup, r: 2, stroke: T.accentDim, sw: 1.5, dash: '4 4' });
    icon('plus', dx + size / 2 - 8, dy + size / 2 - 14, 16, T.textDim, 1.5);
    text(dx + size / 2, dy + size / 2 + 14, '追加', { size: 13, fill: T.textDim, anchor: 'middle' });
  }
}
function rightArea(x, y, w, h, o = {}) {
  const compact = !!o.compact, ro = !!o.ro, bare = !!o.bare;
  let cy = y;
  if (ro) {
    // Play 只读横幅 = 蓝色（M4.7 D3：Play 走蓝；黄只给「想编辑但被锁」），共用 playBanner()
    playBanner(w, 'Play 进行中：面板只读，改动下一局生效');
    cy += 30;
  }
  // 行 1：面包屑 + 保存 + 大窗/停靠
  breadcrumb(x, cy + 17, bare ? { bare: true, dirty: true } : { dirty: true });
  saveButton(x + w - 66, cy + 1, true, ro);
  bigToggle(x + w - 98, cy + 1, !compact, false);
  cy += compact ? 26 : 32;
  // 行 2：帧操作 + fps/循环（裸 clip 名称）
  frameOps(x, cy, w, { compact, disabled: ro, bare });
  cy += compact ? 30 : 36;
  // 预览/传输行
  if (compact) {
    const tw0 = transport(x, cy + 2, { sz: 22, gap: 2 });
    rect(x + tw0 + 6, cy, 28, 28, { fill: T.titleBg, r: 2, stroke: T.border });
    checker(x + tw0 + 7, cy + 1, 26, 26, 6);
    pixel(x + tw0 + 8, cy + 2, PIX.run, PAL, 2);
    text(x + tw0 + 42, cy + 17, '帧 7/16 · 12 fps · 1.33 s', { size: 13, fill: T.textDim });
    cy += 32;
  } else {
    const tw0 = transport(x, cy + 4, { sz: 24 });
    rect(x + tw0 + 12, cy, 72, 72, { fill: T.titleBg, r: 3, stroke: T.border });
    checker(x + tw0 + 13, cy + 1, 70, 70, 8);
    pixel(x + tw0 + 16, cy + 4, PIX.run, PAL, 4);
    infoLine(x + tw0 + 96, cy + 20);
    cy += 80;
  }
  // 帧事件 chips
  eventChips(x, cy, w, { compact, ro });
  cy += compact ? 22 : 26;
  // 帧列表头 + 胶片带
  stripHeader(x, cy, w, { compact });
  cy += compact ? 20 : 24;
  filmstrip(x, cy, w, h - (cy - y), { compact, ro });
}

function animBigWindow(w = 780, h = 600) {
  rect(0, 0, w, h, { fill: T.bgDeep, r: 4, stroke: T.border });
  rect(0, 0, w, 34, { fill: T.titleBg });
  line(0, 34.5, w, 34.5, { stroke: '#0D0D0F' });
  icon('animset', 10, 9, 16, T.accent, 1.4);
  text(32, 22, '动画', { size: 16, fill: T.textBright });
  text(w - 44, 22, '大窗', { size: 13, fill: T.textDim, anchor: 'end' });
  iconBtn(w - 36, 5, 'close', { sz: 24 });
  G(0, 34, () => {
    leftColumn(8, 8, 222, h - 42, {});
    line(238.5, 8, 238.5, h - 50, { stroke: T.border });
    rightArea(246, 8, w - 254, h - 50, {});
  });
}
function animBottomDock(w = 792, h = 242) {
  // 页签顺序 = SetupDefaultLayout 底部区停靠序（EditorAppChrome.cpp:69-74）：
  // Profiler → Console → Assets → Animation
  tabBar(w, [
    { label: '性能分析器' }, { label: '控制台', badge: 1 }, { label: '资源' }, { label: '动画' },
  ], 3);
  rect(0, 30, w, h - 30, { fill: T.bgDeep });
  G(0, 30, () => {
    leftColumn(8, 6, 222, h - 42, { compact: true });
    line(238.5, 6, 238.5, h - 42, { stroke: T.border });
    rightArea(246, 6, w - 254, h - 48, { compact: true });
  });
}

// ---------------- 状态 / 细节 ----------------
function readonlyTile(w = 620, h = 250) {
  rect(0, 0, w, h, { fill: T.bgDeep, r: 4, stroke: T.border });
  rightArea(12, 10, w - 24, h - 20, { compact: true, ro: true });
}
function emptyTile(w = 620, h = 250) {
  rect(0, 0, w, h, { fill: T.bgDeep, r: 4, stroke: T.border });
  icon('animset', w / 2 - 18, 60, 36, T.textDim, 1.2, 0.9);
  text(w / 2, 124, '打开动画', { size: 16, fill: T.text, anchor: 'middle' });
  text(w / 2, 150, '双击 Assets 中的动画集（.ani）或动画剪辑（.clip）打开', { size: 13, fill: T.textDim, anchor: 'middle' });
  text(w / 2, 172, '左侧选择动画，或点 ＋ 新建', { size: 13, fill: T.textDim, anchor: 'middle' });
}
function bareTile(w = 560, h = 220) {
  rect(0, 0, w, h, { fill: T.bgDeep, r: 4, stroke: T.border });
  rightArea(10, 8, w - 20, h - 16, { compact: true, bare: true });
}
function segRowsDetail(w = 560, h = 230) {
  rect(0, 0, w, h, { fill: T.bgDeep, r: 4, stroke: T.border });
  text(16, 26, '段行（2×）：选中 / 脏点 / 悬空', { size: 13, fill: T.textDim });
  const rowH = 76, th = 56;
  let y = 38;
  segRow(16, y, w - 32, { ...SEGS[1] }, { h: rowH, thumb: th, sx: 8, tx: 76, nameSize: 28, metaSize: 24 });
  y += rowH + 8;
  segRow(16, y, w - 32, { ...SEGS[4] }, { h: rowH, thumb: th, sx: 8, tx: 76, nameSize: 28, metaSize: 24, hover: true });
  text(16, h - 22, '44 行高 · 32 缩略图 · 名称 16 / 元信息 13 · 选中 = selRow + 2px 左条 · 双击改名', { size: 13, fill: T.pageDim });
}
function frameCellsDetail(w = 560, h = 230) {
  rect(0, 0, w, h, { fill: T.bgDeep, r: 4, stroke: T.border });
  text(16, 26, '帧格（2×）：常态 / 悬停 / 当前帧 / 事件帧 + 多选', { size: 13, fill: T.textDim });
  const size = 104;
  const states = [
    ['常态', {}], ['悬停', { hover: true }], ['当前帧', { sel: true }], ['事件 + 多选', { multi: true, event: true, ring: true }],
  ];
  states.forEach(([label, st], i) => {
    const x = 20 + i * (size + 8);
    frameCell(x, 44, size, i, st);
    text(x + size / 2, 180, label, { size: 13, fill: T.pageDim, anchor: 'middle' });
  });
  text(16, h - 22, '当前 = 2.5px accent · 多选 = 1.5px accentDim · 事件旗点 warn · 播放游标 1.5px textBright', { size: 13, fill: T.pageDim });
}
function menusTile(w = 560, h = 220) {
  rect(0, 0, w, h, { fill: T.bgDeep, r: 4, stroke: T.border });
  text(16, 26, '帧右键（左） / 段右键（右）', { size: 13, fill: T.pageDim });
  // 菜单样式与层级右键统一：带图标行（评审 P2：层级带图标、动画/组件不带——二选一取统一）
  menu(16, 38, [
    { label: '在之前插入副本', icon: 'plus' }, { label: '在之后插入副本', icon: 'plus' }, '-',
    { label: '删除帧', icon: 'trash', danger: true, hint: 'Del' },
    '-', { label: '添加帧事件…', icon: 'warn' }, { label: '编辑帧事件…', icon: 'pencil' },
  ], 250);
  menu(296, 38, [
    { label: '重命名', icon: 'pencil' }, { label: '从集移除', icon: 'minus' }, '-',
    { label: '删除动画文件', icon: 'trash', danger: true },
  ], 220);
}
function addMenuTile(w = 260, h = 200) {
  rect(0, 0, w, h, { fill: T.bgDeep, r: 4, stroke: T.border });
  button(16, 16, '添加帧', { icon: 'plus', caret: true, w: 100, h: 26, fill: T.accentDim, color: T.textBright });
  menu(16, 50, [
    { label: '空帧（插到选中后）', icon: 'plus', hl: true }, { label: '从精灵表…', icon: 'image' },
    { label: '从图片文件…', icon: 'folder' }, { label: '从动画剪辑复制…', icon: 'copy' },
  ], 228);
}
function toggleTile(w = 260, h = 140) {
  rect(0, 0, w, h, { fill: T.bgDeep, r: 4, stroke: T.border });
  text(16, 26, '大窗切换（同一面板状态）', { size: 13, fill: T.textDim });
  rect(16, 42, 104, 28, { fill: T.accentDim, r: 3 });
  icon('expand', 24, 48, 16, T.textBright);
  text(46, 61, '大窗', { size: 16, fill: T.textBright });
  rect(132, 42, 104, 28, { fill: T.bgMid, r: 3 });
  icon('dock', 140, 48, 16, T.text);
  text(162, 61, '停靠', { size: 16, fill: T.text });
  text(16, 96, '底部 ↔ 780×600 浮动；不是第二份编辑数据', { size: 13, fill: T.pageDim });
  text(16, 118, '窗口标题 = 动画（身份稳定）；资产名在面包屑', { size: 13, fill: T.pageDim });
}
function eventTile(w = 400, h = 130) {
  rect(0, 0, w, h, { fill: T.bgDeep, r: 4, stroke: T.border });
  text(16, 26, '帧事件 chips：全部打点一览', { size: 13, fill: T.textDim });
  eventChips(16, 38, w - 32, {});
  text(16, 84, '点击跳帧 / × 删除 / 右键编辑；＋ 在选中帧打点', { size: 13, fill: T.pageDim });
  text(16, 106, '帧格右上角旗点 = 该帧有事件；多事件加细环', { size: 13, fill: T.pageDim });
}

// ---------------- 页面 ----------------
export function animationSheet() {
  reset();
  pageTitle(M, 52, '动画面板 · 重设计原型',
    'Animation · 底部停靠 792×242 / 大窗 780×600 · 沿用深灰 + 蓝；本轮只改布局、层级与大窗入口',
    ['底部 + 大窗', '集 / 段主从', '胶片带主体', '帧事件'], 1360);
  heading(M, 112, '1 · 大窗模式（780×600 浮动工作台 · 主编辑态）', '左列集/段；右侧工具条 + 当前帧预览 + 事件 chips + 胶片带；大窗只是同一面板的更大窗口');
  G(M, 190, () => animBigWindow(780, 600));
  bulletsRight(860, 212, [
    { h: '左列' },
    '· 集名（可改）+ 图标行：新建 / 改名 / 复制 / 移除',
    '· 搜索；段行 = 首帧缩略图 + 名称 + 帧数/时长',
    '· 选中 = selRow + 2px 左条；脏点在行尾',
    '· 底部提示：动画 = 一段一 .clip',
    { h: '顶部' },
    '· 面包屑「集 / 段」+ 保存（脏点）+ 大窗/停靠',
    '· 第二行：添加帧▾ / 复制 / 删除 / fps / 循环',
    { h: '预览' },
    '· 回起点 · 上一帧 · 播放 · 下一帧（标准键序）',
    '· 72px 当前帧 + 帧号/单帧时长/总长 + 脏状态',
    '· Space 播放/暂停；拖图入预览 = 加帧',
    { h: '事件与胶片带' },
    '· 事件 chips：全部打点；点击跳帧、× 删、右键编辑',
    '· 胶片带网格换行；帧号 13px；拖拽重排 / 拖图换图',
    '· 尾部虚线格 = 拖图追加；缩放 40–128',
  ]);

  const y2 = 190 + 600 + 82;
  heading(M, y2, '2 · 底部紧凑态（792×242 · 默认停靠）', '大窗按钮在右上角；左列保留段切换，工具条合并，胶片带一行滚动');
  G(M, y2 + 56, () => animBottomDock(792, 242));
  bulletsRight(860, y2 + 76, [
    { h: '为什么仍是底部' },
    '· 动画编辑要在场景里看实体上下文；底部让 Scene 常驻',
    '· 面板本身是宽矮工作台：左列 + 右侧一行预览 + 胶片带',
    { h: '紧凑做法' },
    '· 集/段左列保留，显示少量行并滚动',
    '· 工具条压缩为一行：传输 + 当前帧 + 帧操作 + fps/loop',
    '· 胶片带一行 8 格（44px），其余滚动',
    '· 面板拉高 = 胶片带多行；要完整编辑点「大窗」',
    { h: '不变' },
    '· 默认停靠/标签组不变；不抢 Scene 标签',
    '· 打开仍由双击 .clip/.ani 或 Window 菜单触发',
  ]);

  const y3 = y2 + 56 + 242 + 78;
  heading(M, y3, '3 · 状态：Play 只读 / 未打开', '只读 = 编辑与保存禁用、传输可用；空态给出下一步');
  G(M, y3 + 60, () => readonlyTile(620, 250));
  text(M, y3 + 330, 'Play 只读：帧编辑/新建/保存禁用；播放、切帧、查看事件可用；改动下一局生效。', { size: 13, fill: T.pageDim });
  G(M + 644, y3 + 60, () => emptyTile(620, 250));
  text(M + 644, y3 + 330, '空态：不显示空白左列；提示双击 .ani/.clip；集内用 ＋ 新建动画。', { size: 13, fill: T.pageDim });

  const y4 = y3 + 60 + 250 + 92;
  heading(M, y4, '4 · 细节（2×）', '段行、帧格、菜单与裸 clip；全部为现有操作面的视觉整理');
  G(M, y4 + 56, () => segRowsDetail(560, 230));
  G(M + 584, y4 + 56, () => frameCellsDetail(560, 230));
  G(M, y4 + 56 + 230 + 24, () => menusTile(560, 220));
  text(M + 584, y4 + 56 + 230 + 16, '裸 clip：无集时左列隐藏；名称在工具条内联编辑；保存/帧操作同右区。', { size: 13, fill: T.pageDim });
  G(M + 584, y4 + 56 + 230 + 24, () => bareTile(560, 220));
  G(M, y4 + 56 + 230 + 24 + 220 + 24, () => addMenuTile(260, 200));
  G(M + 284, y4 + 56 + 230 + 24 + 220 + 24, () => toggleTile(260, 140));
  G(M + 568, y4 + 56 + 230 + 24 + 220 + 24, () => eventTile(400, 140));

  const y5 = y4 + 56 + 230 + 24 + 220 + 24 + 200 + 62;
  heading(M, y5, '5 · 与当前实现的差异', '不新增数据/资源格式；只换界面与入口');
  bulletsRight(M, y5 + 40, [
    '· 大窗按钮：底部 ↔ 780×600 浮动，同一面板状态；默认仍底部。',
    '· 工具条分两行：面包屑/保存/大窗 + 帧操作/属性；窄态再合并。',
    '· 传输键序改为标准「回起点 · 上一帧 · 播放 · 下一帧」。',
    '· 左列增加集/段面包屑与段计数；段行保留缩略图 + 帧数。',
    '· 事件 chips 保留，帧格旗点/多事件环保留；视觉层级加强。',
  ], { gap: 26 });
  bulletsRight(M + 700, y5 + 40, [
    { h: '保留' },
    '· 集/段结构、双击 .clip/.ani 打开',
    '· 四通道加帧、帧多选/重排/Del/Ctrl+D',
    '· 帧事件注册表与 chips 交互',
    '· fps/loop、保存（段+集连存）、Play 只读',
    '· 40–128 胶片带缩放',
  ], { gap: 26 });
  text(M, y5 + 40 + 6 * 26 + 26, '已确认（D-⑩）：大窗默认 780×600 不改；底部紧凑保留左列。', { size: 13, fill: T.pageDim });
  return sheet(PAGE, y5 + 40 + 6 * 26 + 70, out(), 'Lemon 动画面板重设计原型');
}

// 小工具：本文件内使用；避免与 ui.mjs 的 bullets 重复
function bulletsRight(x, y, lines, o = {}) {
  const gap = o.gap ?? 24, size = o.size ?? 14;
  lines.forEach((l, i) => {
    if (typeof l === 'string') text(x, y + i * gap, l, { size, fill: T.pageText });
    else if (l && l.h) text(x, y + i * gap, l.h, { size: 14, fill: T.textBright, weight: 600 });
  });
}
