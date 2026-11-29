// Lemon 编辑器 · 按需窗口面板（设计稿）：动画状态机 / 打包
// 内容与行为以引擎现状为准（不画引擎没有的字段、菜单项与状态）：
//   · AnimControllerPanel.cpp —— 顶栏（名称 / 入口 / 保存）+ 编辑期告警 + 左画布 / 右检查器。
//     检查器按选择切换：选中过渡 → 条件与求值序；选中状态 → 名称 / 入口 / 终态 / 过渡；
//     未选 → 参数表（默认折叠）。画布 = 状态节点 160×56 + 「任意状态」节点 120×40 +
//     直线边（箭头与标签在线段中点）。窗口可用宽 < 640 时画布与检查器上下堆叠。
//   · PackagePanel.cpp —— 状态行 / 产物形态 + 输出目录 + 开始 / 前置探测 / 流式日志。
// 坐标均为窗口局部坐标；标题栏 34px，正文从 (0, 34) 起。k = 放大倍率（细节图用）。
import {
  T, G, n, rect, circle, line, text, tw, fit, path, icon,
  button, iconBtn, field, numField, check, scrollThumb, emptyState, clipped,
} from './ui.mjs';

// ---- 文案（集中在此）。依据 = Unity 官方中文手册原文（docs.unity3d.com/cn/…/Manual）：
//   State = 状态；Transition = 过渡；Has Exit Time / Exit Time / Conditions / Parameters 保留英文；
//   Entry / Any State / Float·Bool·Trigger 未查到中文写法；Build 在正文译作「构建」。
//   成熟引擎没有对应的（终态 / 求值序 / 设为入口 / 段末 / 任意）沿用现有。
export const L = {
  ac: {
    panel: '动画状态机',
    name: '名称', entry: 'entry', save: '保存', unsaved: '有未保存改动',
    state: '状态', setEntry: '设为入口', isEntry: '（当前入口）', terminal: '终态', terminalBadge: '终',
    transitions: '过渡', addTransition: '+ 过渡', deleteState: '删除状态',
    order: '求值序', to: '目标', exitTime: 'Has Exit Time', conditions: '条件', addCond: '+ 条件', deleteEdge: '删除过渡',
    params: '参数', paramHint: 'float / bool / trigger', defNone: '（无默认值）', addParam: '+ 参数',
    any: '任意',
    canvasHint: '中键拖动平移 · 滚轮缩放 · F 适配视图 · 右键菜单',
    canvasHintShort: '中键平移 · 滚轮缩放 · F 适配',
    canvasHintPlay: 'Play 只读 · 中键拖动平移 · 滚轮缩放 · F 适配视图',
    dragHint: '拖到目标状态松开 · Esc 取消',
    renameTitle: '重命名状态',
    playBanner: 'Play 进行中：面板只读，改动下一局生效',
    hotBanner: 'Play 中动画资产被修改，退出 Play 后重新进入才生效',
    emptyTitle: '未打开状态机', emptyHint: '双击 Assets 中的状态机（.controller）打开，或新建',
    emptyAction: '新建状态机…',
    createTitle: '新建动画状态机（.controller）', createBtn: '创建',
    createErr: '已存在：Assets/Controllers/hero.controller',
    broken: '状态机解析失败：invalid token',
    brokenHint: ['在外部修复文件后，点击资源面板的「重扫」', '或重新选择目标'],
    inspHint: ['点选状态 → 名称与过渡', '点选过渡 → 条件与求值序', '点空白 → 参数表'],
    // 引擎真实文案（ControllerStructuralWarnings / exit_loop_fmt），仅作样本
    warnReach: 'jump：从 entry 不可达（无入边可达——死状态）',
    warnExitLoop: 'attack 的 Has Exit Time 过渡不会触发：集「hero.ani」绑定的 clip 为 Loop 模式（改为单次，或改用条件过渡）',
    // 右键菜单
    ctxNewState: '新建状态', ctxNewEdge: '新建过渡', ctxTerminal: '终态（任意过渡不触发）',
    ctxSetEntry: '设为入口', ctxDeleteState: '删除状态', ctxDeleteAny: '删除任意节点（清空 2 条全局过渡）',
  },
  pkg: {
    panel: '构建',
    state: {
      idle: '就绪', running: '构建中…',
      done: '完成 · 产物已输出到输出目录', fail: '失败（rc=1）', cancelled: '已取消',
    },
    forms: '产物形态', formZip: 'zip 分发（解压即跑）', formNsi: 'NSIS 安装器',
    out: '输出目录', pick: '选择…', start: '开始构建', cancel: '取消', projMissing: '未打开项目',
    probe: '前置检查', missing: '缺失',
    logEmpty: '暂无输出 · 点击「开始构建」后显示日志',
  },
};

// ============================================================ 通用小件 ====
// 浮动窗口：标题栏 34 + 正文（body 在局部坐标 (0, 34) 起绘制）
export function floatWindow(w, h, title, iconName, body) {
  rect(0, 0, w, h, { fill: T.bgDeep, r: 4, stroke: T.border });
  path(`M0 34V4q0-4 4-4h${n(w - 8)}q4 0 4 4v30z`, { fill: T.titleBg });
  line(0, 34.5, w, 34.5, { stroke: '#0D0D0F' });
  icon(iconName, 10, 9, 16, T.accent, 1.4);
  text(32, 22, title, { size: 16, fill: T.textBright });
  iconBtn(w - 36, 5, 'close', { sz: 24 });
  G(0, 34, body);
}

// 横幅：tone = play（蓝，M4.7 D3）| warn | error
export function banner(w, tone, msg) {
  const play = tone === 'play', err = tone === 'error';
  rect(0, 0, w, 26, { fill: play ? '#243444' : '#3A3320' });
  if (play) circle(14, 13, 3, { fill: T.accent });
  else icon(err ? 'err' : 'warn', 8, 5, 16, err ? T.error : T.warn, 1.4);
  const col = play ? T.textBright : err ? T.error : T.warn;
  text(play ? 26 : 32, 18, msg, { size: 13, fill: col });
}

// 画布点阵（32px 间距）
export function canvasGrid(w, h, k = 1) {
  rect(0, 0, w, h, { fill: T.canvas });
  let d = '';
  for (let y = 16 * k; y < h; y += 32 * k)
    for (let x = 16 * k; x < w; x += 32 * k) d += `M${x} ${y}h0.01`;
  path(d, { stroke: T.gridMajor, sw: 2 * k, cap: 'round' });
}

export const hline = (x, y, w, op = 1) => line(x, y + 0.5, x + w, y + 0.5, { stroke: T.border, op });

// 小标题：左 13px 灰字，右侧计数
export function sectionLabel(x, y, label, right, w) {
  text(x, y, label, { size: 13, fill: T.textDim });
  if (right != null) text(x + w, y, right, { size: 13, fill: T.textDim, anchor: 'end' });
}

// ============================================================ 动画状态机 ====
// 图空间布局（节点 160×56 圆角 6；任意状态节点 120×40——与实现同尺寸）
export const AC_ANY = { x: 16, y: 170, w: 120, h: 40 };
export const AC_N = {
  idle:   { x: 210, y: 28,  w: 160, h: 56 },
  run:    { x: 210, y: 170, w: 160, h: 56 },
  attack: { x: 420, y: 99,  w: 160, h: 56 },
  hurt:   { x: 210, y: 312, w: 160, h: 56 },
  dead:   { x: 420, y: 312, w: 160, h: 56 },
  jump:   { x: 420, y: 440, w: 160, h: 56 },
};
// 过渡：lat = 双向对的侧向平移（实现 = 10px）；lx / ly = 标签相对默认位置的错开；
// left = 标签放线左侧（竖向平行双线：左线标签在左、右线标签在右，互不遮挡）
export const AC_E = [
  { id: 'a', from: 'idle', to: 'run', label: 'speed>0.1', lat: 10, left: true },
  { id: 'b', from: 'run', to: 'idle', label: 'speed<0.1', lat: 10 },
  { id: 'c', from: 'run', to: 'attack', label: 'attack', lat: 10, ly: 36 },
  { id: 'd', from: 'attack', to: 'run', label: 'Has Exit Time', lat: 10, lx: -70 },
  { id: 'e', from: '*', to: 'hurt', label: 'hurt' },
  { id: 'f', from: '*', to: 'dead', label: 'hp<=0', lx: -130, ly: -34 },
  { id: 'g', from: 'hurt', to: 'run', label: 'Has Exit Time' },
];
const AC_PARAMS = [
  { name: 'speed', kind: 'float', def: '0.00' },
  { name: 'onGround', kind: 'bool' },
  { name: 'attack', kind: 'trigger' },
];
const HANDLES = (x, y, w, h, k) => [[x + w, y + h / 2], [x, y + h / 2], [x + w / 2, y], [x + w / 2, y + h]]
  .map(([hx, hy]) => circle(hx, hy, 5 * k, { fill: T.accent, stroke: T.canvas, sw: 1.5 * k }));

// 状态节点。o = { sel, entry, terminal, dim（不可达灰化）, play（Play 当前态）, handles }
export function acNode(x, y, name, o = {}) {
  const k = o.k ?? 1, w = 160 * k, h = 56 * k, dim = !!o.dim;
  if (o.play) rect(x - 3 * k, y - 3 * k, w + 6 * k, h + 6 * k, { r: 9 * k, stroke: T.accent, sw: 2.5 * k });
  rect(x, y, w, h, { fill: T.bgMid, r: 6 * k, op: dim ? 0.55 : 1, stroke: o.sel ? T.accent : T.border, sw: (o.sel ? 2 : 1) * k });
  if (o.terminal) rect(x + 3 * k, y + 3 * k, w - 6 * k, h - 6 * k, { r: 4 * k, stroke: T.warn, sw: k, op: dim ? 0.5 : 0.85 });
  text(x + 10 * k, y + h / 2 + 16 * k * 0.36, fit(name, 136 * k, 16 * k), {
    size: 16 * k, fill: o.sel ? T.textBright : dim ? T.textDim : T.text, op: dim ? 0.85 : 1,
  });
  if (o.entry) {
    icon('entry', x + w - 62 * k, y + 6 * k, 14 * k, T.accent, 1.5, dim ? 0.6 : 1);
    text(x + w - 8 * k, y + 17 * k, L.ac.entry, { size: 13 * k, fill: T.accent, anchor: 'end', op: dim ? 0.6 : 1 });
  }
  if (o.terminal) text(x + 8 * k, y + h - 6 * k, L.ac.terminalBadge, { size: 13 * k, fill: T.warn, op: dim ? 0.6 : 1 });
  if (o.handles) HANDLES(x, y, w, h, k);
}

// 任意状态节点（虚线边框；只能连出；本体不可删）
export function acAnyNode(x, y, o = {}) {
  const k = o.k ?? 1, w = 120 * k, h = 40 * k;
  rect(x, y, w, h, { fill: T.tableHead, r: 6 * k, stroke: o.sel ? T.accent : T.border, sw: (o.sel ? 2 : 1) * k, dash: `${4 * k} ${3 * k}` });
  icon('branch', x + 10 * k, y + 12 * k, 16 * k, T.accent, 1.5);
  text(x + 32 * k, y + h / 2 + 16 * k * 0.36, L.ac.any, { size: 16 * k, fill: T.text });
  if (o.handles) HANDLES(x, y, w, h, k);
}

// 直线边：箭头在线段中点、沿方向；标签在中点右上（可错开）。ghost = 拖线幽灵线
function acEdge(a, b, label, o = {}) {
  const k = o.k ?? 1, col = o.sel ? T.accent : T.textDim;
  line(a.x, a.y, b.x, b.y, { stroke: col, sw: (o.sel ? 2.5 : 1.5) * k, dash: o.ghost ? `${5 * k} ${4 * k}` : undefined });
  const dx = b.x - a.x, dy = b.y - a.y, len = Math.hypot(dx, dy) || 1, ux = dx / len, uy = dy / len;
  const mx = (a.x + b.x) / 2, my = (a.y + b.y) / 2, as = (o.sel ? 11 : 9) * k;
  if (o.ghost) { circle(b.x, b.y, 4 * k, { fill: T.accent }); return; }
  path(`M${n(mx + ux * as * 0.55)} ${n(my + uy * as * 0.55)}L${n(mx - ux * as * 0.45 - uy * as * 0.5)} ${n(my - uy * as * 0.45 + ux * as * 0.5)}L${n(mx - ux * as * 0.45 + uy * as * 0.5)} ${n(my - uy * as * 0.45 - ux * as * 0.5)}z`, { fill: col });
  if (label && o.label !== false) {
    const fs = 13 * k, lw = tw(label, fs) + 14 * k;
    const lx = (o.left ? mx - 6 * k - lw : mx + 6 * k) + (o.lx ?? 0) * k, ly = my - 22 * k + (o.ly ?? 0) * k;
    rect(lx, ly, lw, 18 * k, { fill: T.canvas, r: 3 * k, stroke: o.sel ? T.accent : T.border, sw: k });
    text(lx + 7 * k, ly + 13 * k, label, { size: fs, fill: o.sel ? T.textBright : T.text });
  }
}

// 两节点间的边：端点 = 中心连线与节点边界的交点（与实现同算法）；lat = 侧向平移
export function acEdgeBetween(ra, rb, o = {}) {
  const k = o.k ?? 1;
  const ca = { x: ra.x + ra.w / 2, y: ra.y + ra.h / 2 }, cb = { x: rb.x + rb.w / 2, y: rb.y + rb.h / 2 };
  const dx = cb.x - ca.x, dy = cb.y - ca.y, len = Math.hypot(dx, dy) || 1;
  const bp = (r, sx, sy) => {
    const s = Math.min(r.w / 2 / Math.max(Math.abs(sx), 1e-4), r.h / 2 / Math.max(Math.abs(sy), 1e-4));
    return { x: r.x + r.w / 2 + sx * s, y: r.y + r.h / 2 + sy * s };
  };
  let a = bp(ra, dx, dy), b = bp(rb, -dx, -dy);
  if (o.lat) { const ox = -dy / len * o.lat * k, oy = dx / len * o.lat * k; a = { x: a.x + ox, y: a.y + oy }; b = { x: b.x + ox, y: b.y + oy }; }
  acEdge(a, b, o.label, o);
}

// 整张图（先边后节点——节点盖住线端）。o = { sel, selEdge, hover, playState, drag, k }
export function acDrawGraph(o = {}) {
  const k = o.k ?? 1, sc = (r) => ({ x: r.x * k, y: r.y * k, w: r.w * k, h: r.h * k });
  for (const e of AC_E)
    acEdgeBetween(e.from === '*' ? sc(AC_ANY) : sc(AC_N[e.from]), sc(AC_N[e.to]), {
      k, label: e.label, sel: o.selEdge === e.id, lat: e.lat, lx: e.lx, ly: e.ly, left: e.left,
    });
  for (const [name, r] of Object.entries(AC_N))
    acNode(r.x * k, r.y * k, name, {
      k, sel: o.sel === name, handles: o.hover === name, entry: name === 'idle',
      terminal: name === 'dead', dim: name === 'jump', play: o.playState === name,
    });
  acAnyNode(AC_ANY.x * k, AC_ANY.y * k, { k, handles: o.hover === '*' });
  if (o.drag) {
    const r = sc(AC_N[o.drag.from]);
    if (o.drag.to) { // 悬停的目标节点：提示可落点
      const t = sc(AC_N[o.drag.to]);
      rect(t.x - 2 * k, t.y - 2 * k, t.w + 4 * k, t.h + 4 * k, { r: 8 * k, stroke: T.accentDim, sw: 1.5 * k });
    }
    acEdge({ x: r.x + r.w, y: r.y + r.h / 2 }, { x: o.drag.at[0] * k, y: o.drag.at[1] * k }, '', { k, ghost: true, sel: true });
  }
}

// 画布。o.gx / gy = 图偏移；o.zoom = 缩放指示文字（false = 不画）；o.dragHint = 拖线提示
export function acCanvas(w, h, o = {}) {
  canvasGrid(w, h, o.k ?? 1);
  clipped(0, 0, w, h, () => G(o.gx ?? 0, o.gy ?? 0, () => acDrawGraph(o)));
  const z = o.zoom === false ? '' : o.zoom ?? '100%', zw = tw(z, 13) + 16;
  if (z) {
    rect(w - 8 - zw, h - 30, zw, 22, { fill: T.titleBg, r: 3, stroke: T.border, op: 0.94 });
    text(w - 16, h - 14, z, { size: 13, fill: T.textDim, anchor: 'end' });
  }
  if (o.dragHint) {
    const hw = tw(L.ac.dragHint, 13) + 20;
    rect(8, 8, hw, 24, { fill: T.titleBg, r: 3, stroke: T.accent, op: 0.95 });
    text(18, 24, L.ac.dragHint, { size: 13, fill: T.text });
  }
  if (o.hint !== false) {
    // 窄画布用短提示，避免压在节点上
    const hint = w < 440 ? L.ac.canvasHintShort : o.play ? L.ac.canvasHintPlay : L.ac.canvasHint;
    if (w < 440) rect(4, h - 27, tw(hint, 13) + 12, 20, { fill: T.canvas, op: 0.92, r: 3 });
    text(8, h - 14, hint, { size: 13, fill: T.textDim });
  }
}

// 顶栏：名称 / 入口 下拉 / 保存（脏点）。窄窗（< 520）入口下拉折到第二行；返回占用高度
function acTopBar(w, o) {
  const ro = !!o.play, col = ro ? T.textDim : T.text;
  const by = (y) => y + 13 + 13 * 0.36;
  const narrow = w < 520, sx = w - 8 - 66;
  text(8, by(6), L.ac.name, { size: 13, fill: T.textDim });
  field(44, 6, (narrow ? sx - 12 : 246) - 44, o.name ?? 'hero', { h: 26, color: col });
  saveKey(sx, 6, !!o.dirty, ro);
  if (narrow) {
    text(8, by(38), L.ac.entry, { size: 13, fill: T.textDim });
    field(44, 38, 140, o.entry ?? 'idle', { h: 26, caret: true, color: col });
    return 74;
  }
  text(254, by(6), L.ac.entry, { size: 13, fill: T.textDim });
  field(290, 6, 140, o.entry ?? 'idle', { h: 26, caret: true, color: col });
  if (o.dirty) text(sx - 12, by(6), L.ac.unsaved, { size: 13, fill: T.warn, anchor: 'end' });
  return 42;
}
function saveKey(x, y, dirty, disabled) {
  const on = dirty && !disabled, col = disabled ? T.textDim : on ? T.textBright : T.text;
  rect(x, y, 66, 26, { fill: on ? T.accentDim : T.bgMid, r: 3, stroke: on ? T.accent : T.border });
  icon('save', x + 8, y + 5, 16, col, 1.5, disabled ? 0.4 : 1);
  text(x + 28, y + 18, L.ac.save, { size: 16, fill: col });
  if (on) circle(x + 60, y + 5, 3, { fill: T.warn });
}

// 检查器列（按选择切换三态）。o.insp = state | edge | params
export function acInspector(w, h, o = {}) {
  rect(0, 0, w, h, { fill: T.bgDeep });
  if (o.stacked) hline(0, 0, w); else line(0.5, 0, 0.5, h, { stroke: T.border });
  clipped(0, 0, w, h, () => {
    if (o.insp === 'edge') acEdgeInspector(w, o);
    else if (o.insp === 'state') acStateInspector(w, o);
    else acParamsInspector(w, o);
  });
}

// 条件行：参数下拉 / 算子（trigger 固定）/ 值 / 删除
function acCondRow(w, y, c, ro) {
  const col = ro ? T.textDim : T.text, ox = 142;
  field(20, y, 116, c.param, { h: 24, caret: true, color: col });
  if (c.kind === 'trigger') {
    rect(ox, y, 84, 24, { fill: T.bgDeep, r: 3 });
    text(ox + 8, y + 17, 'trigger', { size: 13, fill: T.textDim });
  } else {
    field(ox, y, 64, c.op, { h: 24, size: 13, caret: true, color: col });
    if (c.kind === 'float') numField(ox + 70, y, 84, c.value, { h: 24, color: col });
    else check(ox + 76, y + 4, '', !!c.value, { color: col });
  }
  iconBtn(w - 34, y, 'close', { sz: 24, color: T.textDim });
}

function acStateInspector(w, o) {
  const ro = !!o.ro, col = ro ? T.textDim : T.text;
  let y = 8;
  icon('state', 8, y + 4, 16, col, 1.4);
  text(30, y + 17, L.ac.state, { size: 16, fill: ro ? T.textDim : T.textBright });
  y += 30;
  field(8, y, w - 16, o.sel ?? 'run', { h: 26, color: col });
  y += 34;
  const isEntry = o.sel === 'idle';
  button(8, y, L.ac.setEntry, { h: 24, size: 13, padX: 8, icon: 'entry', disabled: isEntry || ro });
  if (isEntry) text(8 + 38 + tw(L.ac.setEntry, 13) + 10, y + 17, L.ac.isEntry, { size: 13, fill: T.textDim });
  y += 32;
  check(8, y + 4, L.ac.terminal, !!o.terminal, { color: col, disabled: ro });
  y += 30;
  hline(8, y, w - 16, 0.7); y += 10;
  const outs = o.outs ?? [];
  sectionLabel(8, y + 12, L.ac.transitions, `${outs.length}`, w - 16); y += 20;
  outs.forEach((t, i) => {
    if (i === 0) rect(4, y, w - 8, 24, { fill: T.bgHover });
    icon('transition', 8, y + 4, 16, T.textDim, 1.5);
    text(30, y + 17, t.to, { size: 16, fill: col });
    text(w - 8, y + 16, t.summary, { size: 13, fill: T.textDim, anchor: 'end' });
    y += 24;
  });
  y += 4;
  button(8, y, L.ac.addTransition, { h: 24, size: 13, padX: 8, icon: 'plus', disabled: ro });
  y += 34;
  hline(8, y, w - 16, 0.7); y += 10;
  button(8, y, L.ac.deleteState, { h: 24, size: 13, padX: 8, icon: 'trash', color: T.error, disabled: ro });
}

function acEdgeInspector(w, o) {
  const ro = !!o.ro, col = ro ? T.textDim : T.text;
  const from = o.edgeFrom ?? 'run', to = o.edgeTo ?? 'attack', fl = from === '*' ? L.ac.any : from;
  let y = 8;
  text(8, y + 17, fl, { size: 16, fill: col });
  const fw = tw(fl, 16);
  icon('transition', 8 + fw + 8, y + 4, 16, T.textDim, 1.5);
  text(8 + fw + 30, y + 17, to, { size: 16, fill: ro ? T.textDim : T.textBright });
  y += 28;
  text(8, y + 13, `${L.ac.order} ${o.order ?? '2'}/${o.orderTotal ?? '2'}`, { size: 13, fill: T.textDim });
  y += 26;
  text(8, y + 17, L.ac.to, { size: 13, fill: T.textDim });
  field(52, y, 196, to, { h: 24, caret: true, color: col });
  check(258, y + 4, L.ac.exitTime, !!o.exitTime, { color: col, disabled: ro });
  y += 34;
  hline(8, y, w - 16, 0.7); y += 10;
  const conds = o.conds ?? [{ param: 'attack', kind: 'trigger' }];
  sectionLabel(8, y + 12, L.ac.conditions, `${conds.length}`, w - 16); y += 20;
  for (const c of conds) { acCondRow(w, y, c, ro); y += 30; }
  button(20, y, L.ac.addCond, { h: 24, size: 13, padX: 8, icon: 'plus', disabled: ro });
  y += 34;
  hline(8, y, w - 16, 0.7); y += 10;
  button(8, y, L.ac.deleteEdge, { h: 24, size: 13, padX: 8, icon: 'trash', color: T.error, disabled: ro });
}

// 参数表（未选中时；默认折叠）。o.paramsOpen 控制展开
function acParamsInspector(w, o) {
  const ro = !!o.ro, col = ro ? T.textDim : T.text;
  const ps = o.params ?? AC_PARAMS;
  let y = 8;
  icon(o.paramsOpen ? 'chevD' : 'chevR', 8, y + 6, 16, T.textDim, 1.5);
  icon('sliders', 28, y + 4, 16, col, 1.4);
  text(50, y + 17, L.ac.params, { size: 16, fill: ro ? T.textDim : T.textBright });
  text(w - 8, y + 17, `${ps.length}/8`, { size: 13, fill: T.textDim, anchor: 'end' });
  if (!o.paramsOpen) return;
  y += 28;
  text(8, y + 13, L.ac.paramHint, { size: 13, fill: T.textDim }); y += 24;
  for (const p of ps) {
    field(8, y, 150, p.name, { h: 24, color: col });
    field(164, y, 100, p.kind, { h: 24, size: 13, caret: true, color: col });
    if (p.kind === 'float') numField(270, y, 84, p.def, { h: 24, color: col });
    else text(270, y + 17, L.ac.defNone, { size: 13, fill: T.textDim });
    iconBtn(w - 34, y, 'close', { sz: 24, color: T.textDim });
    y += 30;
  }
  button(8, y, L.ac.addParam, { h: 24, size: 13, padX: 8, icon: 'plus', disabled: ro });
  y += 38;
  hline(8, y, w - 16, 0.7); y += 12;
  for (const s of L.ac.inspHint) { text(8, y + 13, s, { size: 13, fill: T.textDim }); y += 20; }
}

// 整窗。o.mode = edit（默认）| empty | create | broken；编辑态：sel / selEdge / hover / insp / play / hot / warns
export function acWindow(w, h, o = {}) {
  floatWindow(w, h, L.ac.panel, 'state', () => {
    const bh = h - 34;
    if (o.mode === 'empty') { emptyState(w / 2, bh / 2 - 10, 'branch', L.ac.emptyTitle, L.ac.emptyHint, o.play ? {} : { action: L.ac.emptyAction }); return; }
    if (o.mode === 'create') {
      text(16, 24, L.ac.createTitle, { size: 16, fill: T.textBright });
      text(16, 46, 'Assets/Controllers', { size: 13, fill: T.textDim });
      field(16, 58, w - 32 - 72, 'new-controller', { h: 26 });
      button(w - 16 - 64, 58, L.ac.createBtn, { w: 64, h: 26, fill: T.accentDim, color: T.textBright });
      if (o.createErr) { icon('err', 16, 96, 16, T.error, 1.4); text(38, 109, fit(L.ac.createErr, w - 54, 13), { size: 13, fill: T.error }); }
      return;
    }
    if (o.mode === 'broken') {
      icon('err', 16, 20, 16, T.error, 1.4);
      text(38, 33, fit(L.ac.broken, w - 54, 16), { size: 16, fill: T.error });
      L.ac.brokenHint.forEach((s, i) => text(16, 57 + i * 20, s, { size: 13, fill: T.textDim }));
      return;
    }
    let y = acTopBar(w, o);
    if (o.play) {
      G(0, y, () => banner(w, 'play', L.ac.playBanner)); y += 30;
      if (o.hot) { G(0, y, () => banner(w, 'error', L.ac.hotBanner)); y += 30; }
    }
    for (const wm of o.warns ?? []) {
      icon('warn', 10, y + 3, 16, T.warn, 1.4);
      text(32, y + 16, wm, { size: 13, fill: T.warn });
      y += 22;
    }
    // Play 只读 = 检查器整体禁用；画布是观察面，仍可平移缩放
    const ro = o.play ? { ...o, ro: true } : o;
    const pad = 8, availW = w - pad * 2, availH = bh - y - pad;
    if (availW >= 640) {
      const cw = Math.round(availW * 0.58);
      G(pad, y, () => acCanvas(cw, availH, ro));
      G(pad + cw + 8, y, () => acInspector(availW - cw - 8, availH, ro));
    } else {
      const ch = Math.round(availH * 0.55);
      G(pad, y, () => acCanvas(availW, ch, ro));
      G(pad, y + ch, () => acInspector(availW, availH - ch, { ...ro, stacked: true }));
    }
  });
}

// ============================================================ 打包 ====
// 日志样本：全部取自 tools/package-win.sh 与 PackageRunner.cpp 的真实输出行。
// 行 = [类型, 文本, 结果]；类型 = runner / stage / out / result
export const PKG_LOG = {
  ready: [
    ['runner', 'package-runner: dry-run 启动（.lemon/pkg/run-20261128-161002）'],
    ['stage', '== package-win: repo=/Users/ngcin/ZCodeProject/GameEngine/Lemon'],
    ['stage', '== [probe] 前置探测'],
    ['out', 'probe: prlctl=OK vm(Windows 11)=OK packager=OK makensis=MISSING'],
    ['out', 'probe: project=OK csproj=Game/Game.csproj'],
    ['result', 'RESULT package-win(dry-run): probe prlctl=OK vm=OK packager=OK makensis=MISSING => OK', true],
  ],
  running: [
    ['runner', 'package-runner: 打包启动（.lemon/pkg/run-20261128-161030）'],
    ['stage', '== package-win: repo=/Users/ngcin/ZCodeProject/GameEngine/Lemon'],
    ['stage', '== [probe] 前置探测'],
    ['out', 'probe: prlctl=OK vm(Windows 11)=OK packager=OK makensis=OK'],
    ['stage', '== [prep] 生成 VM 侧脚本 + csproj 重锚'],
    ['stage', '== [tar] 引擎工作树 + 游戏工程'],
    ['stage', '== [vm] 就绪检查'],
    ['stage', '== [stage:extract] OK (9s 累计)'],
    ['stage', '== [stage:build] OK (128s 累计)'],
    ['stage', '== [stage:fixture] OK (141s 累计)'],
  ],
  done: [
    ['runner', 'package-runner: 打包启动（.lemon/pkg/run-20261128-161030）'],
    ['stage', '== [vm] 就绪检查'],
    ['stage', '== [stage:extract] OK (9s 累计)'],
    ['stage', '== [stage:build] OK (128s 累计)'],
    ['stage', '== [stage:fixture] OK (141s 累计)'],
    ['stage', '== [stage:pkg] OK (176s 累计)'],
    ['stage', '== [zip] mac 侧归档'],
    ['stage', '== [nsi] mac 侧 makensis 出安装器'],
    ['result', 'RESULT package-win: zip=OK nsi=OK run=20261128-161030 elapsed=215s => OK', true],
  ],
  fail: [
    ['runner', 'package-runner: 打包启动（.lemon/pkg/run-20261128-161030）'],
    ['stage', '== [vm] 就绪检查'],
    ['stage', '== [stage:extract] OK (9s 累计)'],
    ['stage', '== [stage:build] FAIL'],
    ['result', 'RESULT package-win: stage:build FAIL => FAIL', false],
  ],
  cancelled: [
    ['runner', 'package-runner: 打包启动（.lemon/pkg/run-20261128-161030）'],
    ['stage', '== [vm] 就绪检查'],
    ['stage', '== [stage:extract] OK (9s 累计)'],
    ['runner', 'package-runner: 已取消（VM 侧已在跑的段会自然结束，产物路径见共享目录）'],
  ],
};

// 状态行：就绪（灰） / 打包中（黄，带取消） / 完成（绿） / 失败（红） / 已取消（黄）
export function pkgStatus(w, state) {
  const tone = state === 'done' ? 'ok' : state === 'fail' ? 'error' : state === 'idle' ? 'idle' : 'warn';
  const col = tone === 'ok' ? T.ok : tone === 'error' ? T.error : tone === 'warn' ? T.warn : T.textDim;
  rect(0, 0, w, 28, { fill: T.titleBg });
  if (state === 'running') circle(16, 14, 4, { fill: T.warn });
  else icon(tone === 'ok' ? 'check' : tone === 'error' ? 'err' : 'info', 8, 6, 16, col, 1.4);
  text(32, 18, L.pkg.state[state] ?? state, { size: 16, fill: tone === 'idle' ? T.textDim : tone === 'ok' ? T.ok : tone === 'error' ? T.error : T.textBright });
  if (state === 'running') button(w - 8 - 60, 3, L.pkg.cancel, { w: 60, h: 22, size: 13, padX: 8 });
}

// 前置探测：小标题 + 标签行（绿点 = OK，红点 + 红字 = MISSING；超宽自动折行）。返回占用高度
export function pkgProbe(w, y, items, k = 1) {
  text(8 * k, y + 13 * k, L.pkg.probe, { size: 13 * k, fill: T.textDim });
  let cx = 8 * k, cy = y + 22 * k;
  const maxW = w - 8 * k, rowH = 22 * k;
  for (const it of items) {
    const wd = pkgChip(0, 0, it, k, true);
    if (cx > 8 * k && cx + wd > maxW) { cx = 8 * k; cy += rowH + 6 * k; }
    pkgChip(cx, cy, it, k);
    cx += wd + 6 * k;
  }
  return cy + rowH - y;
}
export function pkgChip(x, y, it, k = 1, measure = false) {
  const ok = it.ok, col = ok ? T.ok : T.error, fs = 13 * k;
  const state = ok ? '' : L.pkg.missing;
  const wd = 30 * k + tw(it.k, fs) + (state ? 6 * k + tw(state, fs) : 0);
  if (measure) return wd;
  rect(x, y, wd, 22 * k, { fill: T.popup, r: 3 * k, stroke: ok ? T.border : col, sw: k });
  circle(x + 11 * k, y + 11 * k, 3.5 * k, { fill: col });
  text(x + 20 * k, y + 15 * k, it.k, { size: fs, fill: ok ? T.text : T.textBright });
  if (state) text(x + 20 * k + tw(it.k, fs) + 6 * k, y + 15 * k, state, { size: fs, fill: col });
  return wd;
}
export const PKG_PROBE = [
  { k: 'prlctl', ok: true }, { k: 'vm(Windows 11)', ok: true }, { k: 'packager', ok: true },
  { k: 'makensis', ok: false }, { k: 'project', ok: true },
];

// 日志行：阶段与运行器行 = 强调色；probe 行 = 灰；RESULT 行 = 底色 + 左条
export function pkgLogLine(x, y, w, ln, k = 1) {
  const [kind, s, ok] = ln, fs = 13 * k, rh = 22 * k;
  if (kind === 'result') {
    const col = ok ? T.ok : T.error;
    rect(x, y, w, rh, { fill: col, op: 0.12 });
    rect(x, y, 3 * k, rh, { fill: col });
    icon(ok ? 'check' : 'err', x + 10 * k, y + 3 * k, 16 * k, col, 1.6);
    text(x + 34 * k, y + 15 * k, fit(s, w - 44 * k, fs), { size: fs, fill: col });
  } else {
    const col = kind === 'stage' || kind === 'runner' ? T.accent : T.textDim;
    text(x + 10 * k, y + 15 * k, fit(s, w - 20 * k, fs), { size: fs, fill: col });
  }
}

// 参数面：产物形态（两个复选，至少留一个）/ 输出目录 / 开始。运行中与未开项目时禁用。返回占用高度
function pkgParams(w, y, o) {
  const dis = o.state === 'running' || o.noProject;
  const col = dis ? T.textDim : T.text;
  let cy = y + 8;
  text(8, cy + 12, L.pkg.forms, { size: 13, fill: T.textDim }); cy += 22;
  check(8, cy + 2, L.pkg.formZip, o.zip ?? true, { color: col, disabled: dis });
  check(8 + 24 + tw(L.pkg.formZip, 16) + 32, cy + 2, L.pkg.formNsi, o.nsi ?? true, { color: col, disabled: dis });
  cy += 32;
  text(8, cy + 17, L.pkg.out, { size: 13, fill: T.textDim });
  field(76, cy, w - 76 - 8 - 70, o.out ?? '/Users/ngcin/ZCodeProject/GameEngine/demo/svr-test/.lemon/pkg', { h: 26, color: col });
  button(w - 8 - 64, cy + 1, L.pkg.pick, { w: 64, h: 24, size: 13, disabled: dis });
  cy += 34;
  button(8, cy, L.pkg.start, { w: w - 16, h: 28, fill: dis ? T.bgMid : T.accentDim, color: dis ? T.textDim : T.textBright, icon: 'play', disabled: dis });
  if (o.noProject) text(w - 16, cy + 18, L.pkg.projMissing, { size: 13, fill: T.warn, anchor: 'end' });
  cy += 28 + 10;
  return cy - y;
}

// 日志区（恒滚尾；空态给说明——矮窗退化为单行居中文字）
export function pkgLog(w, h, lines = []) {
  rect(0, 0, w, h, { fill: T.titleBg, r: 3, stroke: T.border });
  if (!lines.length) {
    if (h < 100) text(w / 2, h / 2 + 5, fit(L.pkg.logEmpty, w - 16, 13), { size: 13, fill: T.textDim, anchor: 'middle' });
    else emptyState(w / 2, h / 2 - 6, 'list', L.pkg.logEmpty, '', {});
    return;
  }
  clipped(0, 0, w, h, () => {
    // 只画放得下的最后几行（滚尾）
    const rh = 22, fitN = Math.max(1, Math.floor((h - 12) / rh));
    lines.slice(-fitN).forEach((ln, i) => pkgLogLine(0, 6 + i * rh, w - 4, ln));
  });
  if (h >= 66) scrollThumb(w - 6, 6, Math.max(30, h * 0.3), { trackH: h - 12 });
}

// 整窗。o.state = idle | running | done | fail | cancelled；o.noProject；o.log；o.probe（空 = 无探测输出）
export function pkgWindow(w, h, o = {}) {
  floatWindow(w, h, L.pkg.panel, 'box', () => {
    let y = 0;
    pkgStatus(w, o.state ?? 'idle'); y += 37;
    y += pkgParams(w, y, o);
    hline(8, y, w - 16); y += 13;
    const probe = o.probe ?? PKG_PROBE;
    if (probe.length) {
      y += pkgProbe(w, y, probe) + 9;
      hline(8, y, w - 16); y += 8;
    }
    G(8, y, () => pkgLog(w - 16, h - 34 - y - 8, o.log ?? []));
  });
}
