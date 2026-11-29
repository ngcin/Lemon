#!/usr/bin/env node
// Lemon 编辑器 · 统一 UI 重设计 —— SVG 原型生成器（零依赖，仅设计稿用）。
// 用法（仓库根执行）：node docs/EditorUI/build-prototypes.mjs
// 产物：prototype-shell.svg · prototype-hierarchy.svg · prototype-inspector.svg
//       prototype-viewport.svg · prototype-diagnostics.svg · prototype-animation.svg
//       prototype-animcontroller.svg · prototype-package.svg
// 模块：ui.mjs（设计系统）· panels.mjs（核心面板）· animation.mjs（动画面板）· ondemand.mjs（按需窗口：动画状态机 / 打包）
// 配色 = Editor/Tooling/Theme.h / Theme.cpp 令牌换算（auditTokens 逐项审计）+ WCAG 对比度
// 门禁（必需配对 < 4.5:1 → 非零退出）；字号 = 16px 主 / 13px 次级（M11 已落地）。
// 本脚本只产出设计稿，不参与引擎构建、不改任何 Editor/ 代码。
import { readFileSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import {
  T, INK, S, G, raw, rect, circle, line, text, tw, fit, icon, button, chip, tag, badge,
  callout, menu, reset, out, sheet, pageTitle, heading, panelBox, menuBar,
  toolBar, statusBar, field, check, numField, emptyState, iconBtn, pixel, PIX,
  playBanner,
} from './ui.mjs';
import {
  hierarchyBody, inspectorBody, sceneBody, gameBody, consoleBody, profilerBody,
} from './panels.mjs';
import { animationSheet } from './animation.mjs';
import {
  L, PKG_LOG, PKG_PROBE, acNode, acAnyNode, acEdgeBetween, acCanvas, acInspector, acWindow,
  canvasGrid, banner, pkgWindow, pkgChip, pkgLogLine,
} from './ondemand.mjs';

const here = dirname(fileURLToPath(import.meta.url));
const PAGE = 1400, M = 40, CW = PAGE - M * 2;
const SHELL_W = 1520;

// ============================================================ 令牌审计（⓪b #13；M15 批① 扩 link/ink + 间距）====
// 读 Editor/Tooling/Theme.h 浮点色 → hex，与 ui.mjs T 表 / INK 逐项比对。
// 允许的差异只有 ui.mjs 头注登记的一条：textDim（D-② 提亮，Theme.h 仍 #838588 待批③回填）。
// 其余任一项与 Theme.h 不符 → 生成器非零退出；间距表 S 同源 Theme.h 尺寸 token。
function f2c(v) { return Math.round(v * 255); }
function rgba2hex(r, g, b) {
  const h = (v) => Math.max(0, Math.min(255, v)).toString(16).padStart(2, '0').toUpperCase();
  return `#${h(r)}${h(g)}${h(b)}`;
}
function composite(fg, alpha, bg) { // [r,g,b] 0..1 浮点叠底
  return [0, 1, 2].map((i) => fg[i] * alpha + bg[i] * (1 - alpha));
}
function readThemeTokens() {
  const thPath = join(here, '../../Editor/Tooling/Theme.h');
  let th;
  try {
    th = readFileSync(thPath, 'utf8');
  } catch (e) {
    return { ok: false, lines: [`✗ 读不到 Theme.h（${e.message}）——审计无法进行`] };
  }
  const k = {};
  for (const m of th.matchAll(/k(\w+)\{\s*([\d.eE+-]+)f?\s*,\s*([\d.eE+-]+)f?\s*,\s*([\d.eE+-]+)f?\s*(?:,\s*([\d.eE+-]+)f?\s*)?\}/g)) {
    k[m[1]] = [parseFloat(m[2]), parseFloat(m[3]), parseFloat(m[4]), m[5] != null ? parseFloat(m[5]) : 1];
  }
  const f = {};
  for (const m of th.matchAll(/k(\w+)\s*=\s*([\d.eE+-]+)f?\s*;/g)) f[m[1]] = parseFloat(m[2]);
  return { ok: true, k, f };
}
function auditTokens() {
  const r = readThemeTokens();
  if (!r.ok) return r;
  const { k } = r;
  const need = ['BgDeep', 'BgMid', 'BgHover', 'BgActive', 'PopupBg', 'Border', 'Accent', 'AccentDim',
    'SelectRow', 'PlayStop', 'Text', 'TextDim', 'TextBright', 'TextError', 'TextWarn', 'TextOk',
    'TitleBg', 'MenuBg', 'TabOn', 'TabOff', 'TableHead', 'Link', 'Ink'];
  const missing = need.filter((n) => !k[n]);
  if (missing.length) return { ok: false, lines: [`✗ Theme.h 缺 token：${missing.join(', ')}`] };
  const bgDeep = k.BgDeep;
  const conv = {
    bgDeep: k.BgDeep, bgMid: k.BgMid, bgHover: k.BgHover, bgActive: k.BgActive,
    popup: composite(k.PopupBg, k.PopupBg[3], bgDeep), border: k.Border,
    accent: k.Accent, accentDim: k.AccentDim, stop: k.PlayStop,
    text: k.Text, textDim: k.TextDim, textBright: k.TextBright,
    error: k.TextError, warn: k.TextWarn, ok: k.TextOk,
    selRow: composite(k.SelectRow, k.SelectRow[3], bgDeep), // α0.60 叠 bgDeep
    titleBg: k.TitleBg, menuBg: k.MenuBg, tabOn: k.TabOn, tabOff: k.TabOff, tableHead: k.TableHead,
    link: k.Link, ink: k.Ink,
  };
  const allowed = {
    textDim: 'D-② 提亮，Theme.h 仍 #838588（批③回填）',
  };
  const lines = [];
  let bad = 0;
  const tmap = {
    bgDeep: T.bgDeep, bgMid: T.bgMid, bgHover: T.bgHover, bgActive: T.bgActive, popup: T.popup,
    border: T.border, accent: T.accent, accentDim: T.accentDim, selRow: T.selRow, stop: T.stop,
    text: T.text, textDim: T.textDim, textBright: T.textBright, error: T.error, warn: T.warn, ok: T.ok,
    titleBg: T.titleBg, menuBg: T.menuBg, tabOn: T.tabOn, tabOff: T.tabOff, tableHead: T.tableHead,
    link: T.link, ink: INK,
  };
  for (const [name, want] of Object.entries(tmap)) {
    const got = rgba2hex(...conv[name].map(f2c));
    const same = got.toLowerCase() === want.toLowerCase();
    const tag = same ? '✓' : (allowed[name] ? '≈' : '✗');
    if (!same && !allowed[name]) bad++;
    lines.push(`${tag} ${name.padEnd(11)} 原型=${want}  Theme=${got}${same ? '' : allowed[name] ? `  （登记差异：${allowed[name]}）` : '  （未登记，审计不过）'}`);
  }
  // canvas / grid / page 族：原型页专用色，不在 Theme 审计范围
  lines.push('canvas/grid/gridMajor、page 族 = 原型页专用色，不在 Theme 审计范围');
  return { ok: bad === 0, lines };
}

function auditSpacing() {
  const r = readThemeTokens();
  if (!r.ok) return r;
  const pairs = [
    ['menu', 'MenuH'], ['toolbar', 'ToolbarH'], ['tabs', 'TabsH'], ['status', 'StatusH'],
    ['pad', 'Pad'], ['row', 'RowH'], ['ctrl', 'CtrlH'], ['gap', 'Gap'],
  ];
  const lines = [];
  let bad = 0;
  for (const [key, token] of pairs) {
    const want = S[key], got = r.f[token];
    const same = Number.isFinite(got) && Math.abs(got - want) < 1e-6;
    if (!same) bad++;
    lines.push(`${same ? '✓' : '✗'} S.${key.padEnd(8)} = ${want}  Theme.k${token} = ${got ?? '缺失'}`);
  }
  return { ok: bad === 0, lines };
}

// ============================================================ 对比度门禁（⓪b #14）====
function srgbLin(v) { v /= 255; return v <= 0.03928 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4); }
function lum(hex) {
  const r = parseInt(hex.slice(1, 3), 16), g = parseInt(hex.slice(3, 5), 16), b = parseInt(hex.slice(5, 7), 16);
  return 0.2126 * srgbLin(r) + 0.7152 * srgbLin(g) + 0.0722 * srgbLin(b);
}
function contrastRatio(a, b) {
  const l1 = Math.max(lum(a), lum(b)), l2 = Math.min(lum(a), lum(b));
  return (l1 + 0.05) / (l2 + 0.05);
}
const CONTRAST_PAIRS = [
  ['text', 'bgDeep'], ['text', 'bgMid'], ['text', 'menuBg'], ['text', 'tableHead'], ['text', 'bgHover'],
  ['textDim', 'bgDeep'], ['textDim', 'bgMid'], ['textDim', 'menuBg'], ['textDim', 'tableHead'], ['textDim', 'bgHover'],
  ['INK', 'accent'], ['link', 'selRow'], ['link', 'bgHover'],
];
const AUDIT_COLORS = { ...T, INK, link: T.link };
function contrastAudit() {
  const rows = [];
  let bad = 0;
  for (const [fg, bg] of CONTRAST_PAIRS) {
    const r = contrastRatio(AUDIT_COLORS[fg], AUDIT_COLORS[bg]);
    const ok = r >= 4.5;
    if (!ok) bad++;
    rows.push({ fg, bg, ratio: r, ok });
  }
  return { ok: bad === 0, rows };
}
const AUDIT = auditTokens();
const SPACING = auditSpacing();
const CONTRAST = contrastAudit();
console.log('== auditTokens：T 表 vs Editor/Tooling/Theme.h 换算 ==');
console.log(AUDIT.lines.join('\n'));
console.log('== auditSpacing：ui.mjs S 表 vs Theme.h 尺寸 token ==');
console.log(SPACING.lines.join('\n'));
console.log('== WCAG 对比度（必需配对，AA ≥ 4.5:1）==');
for (const r of CONTRAST.rows) {
  console.log(`${r.ok ? '✓' : '✗'} ${r.fg.padEnd(8)} × ${r.bg.padEnd(10)} ${r.ratio.toFixed(2)}:1${r.ok ? '' : '  < 4.5 —— 生成器非零退出'}`);
}
if (!AUDIT.ok || !SPACING.ok || !CONTRAST.ok) {
  console.error('FAIL: 令牌 / 间距审计或对比度门禁未通过');
  process.exit(1);
}

function panelLabel(x, y, title, desc) {
  text(x, y, title, { size: 15, fill: T.pageText });
  if (desc) text(x, y + 20, desc, { size: 13, fill: T.pageDim });
}
function bullets(x, y, lines, o = {}) {
  const gap = o.gap ?? 26, size = o.size ?? 14;
  lines.forEach((l, i) => {
    if (typeof l === 'string') text(x, y + i * gap, l, { size, fill: o.fill ?? T.pageText });
    else if (l && l.h) text(x, y + i * gap, l.h, { size: 15, fill: T.textBright });
    else if (l && l.d) text(x, y + i * gap, l.d, { size: 13, fill: T.pageDim });
  });
}
function numDot(x, y, n) {
  circle(x, y, 9, { fill: T.accent });
  text(x, y + 4.5, String(n), { size: 13, fill: '#FFFFFF', anchor: 'middle', weight: 700 });
}

// ============================================================ 1 · 整体框架 ====
function shellSheet() {
  reset();
  const W = SHELL_W;
  pageTitle(M, 52, '编辑器整体框架 · 重设计原型',
    'Lemon Editor UI v3 · 2026-11-27 定稿 · 2026-11-29 ⓪b 修订（可实现版） · 1440×900 实际尺寸 · 配色 = Theme.h 令牌（零换肤）',
    ['范围：框架 + 核心 6 面板', '配色：深灰 + 蓝', '布局：小幅增补', '落地：ImGui 优先'], 1480);
  heading(M, 128, '1 · 整体框架（1440×900 · 默认停靠比例不变）', '①–⑦ 为本稿标注；资源面板 v2 / 文件对话框沿用既有定稿，不在本次范围');
  const SY = 186;
  G(M, SY, () => {
    menuBar(1440, { project: 'svr-test' });
    G(0, 28, () => toolBar(1440, { dirty: true, canUndo: true, canRedo: false, layout: '默认布局' }));
    G(0, 66, () => {
      G(0, 0, () => panelBox(288, 808, [{ label: '层级' }], 0, () => hierarchyBody(288, 778, {})));
      G(1080, 0, () => panelBox(360, 808, [{ label: '检查器' }, { label: '瓦片面板' }], 0, () => inspectorBody(360, 778, { prefab: true })));
      G(288, 0, () => panelBox(792, 566, [{ label: '场景' }, { label: '游戏' }], 0, () => sceneBody(792, 536, {})));
      G(288, 566, () => panelBox(792, 242, [
        { label: '性能分析器' }, { label: '控制台', badge: 1 }, { label: '资源' }, { label: '动画' },
      ], 1, () => consoleBody(792, 212, {})));
      line(287.5, 0, 287.5, 808, { stroke: '#0D0D0F' });
      line(1080.5, 0, 1080.5, 808, { stroke: '#0D0D0F' });
      line(288, 565.5, 1080, 565.5, { stroke: '#0D0D0F' });
    });
    G(0, 874, () => statusBar(1440, { dirty: true, project: 'svr-test', selection: 2, entities: 41, sprites: 37 }));
  });
  // 编号标注
  callout(18, SY + 14, 1, 40, SY + 14);
  callout(18, SY + 47, 2, 40, SY + 47);
  callout(18, SY + 666, 3, 40, SY + 666);
  callout(18, SY + 887, 7, 40, SY + 887);
  callout(1502, SY + 666, 5, 1480, SY + 666);
  numDot(M + 288 + 792 - 24, SY + 66 + 15, 4);
  numDot(M + 288 + 792 - 24, SY + 66 + 566 + 15, 6);
  text(M + 288, SY + 912, '编号仅为本稿标注，不是编辑器 UI', { size: 13, fill: T.pageDim });

  // 编号图例
  const LY = SY + 900 + 44;
  const legend = [
    ['①', '菜单 28px：文件/编辑/资源/游戏对象/窗口/帮助（语言、布局等入口收进「窗口」）'],
    ['②', '工具栏 38px：左 撤销/重做/保存 · 中 Play/Pause/Step · 右 布局下拉'],
    ['③', '层级 288px（20%）：场景根行 + 实体树 + 底部快捷键提示'],
    ['④', '场景/游戏 792px：页签切换；工具胶囊悬浮在画布右上角'],
    ['⑤', '检查器 360px（25%）：选中头 + 组件 + 底部常驻「添加组件」'],
    ['⑥', '底部 242px：性能分析器 / 控制台 / 资源 / 动画（页签顺序 = 默认停靠序）'],
    ['⑦', '状态栏 26px：场景脏点 · 项目 · 选中/实体/精灵 · 缩放/分辨率/FPS/编译/Play'],
  ];
  let ly = LY;
  legend.forEach(([n, s], i) => {
    const x = i % 2 === 0 ? M : M + 700;
    const yy = ly + Math.floor(i / 2) * 28;
    numDot(x + 8, yy, n);
    text(x + 26, yy + 5, s, { size: 14, fill: T.pageText });
  });
  text(M, ly + 4 * 28 + 16, '参照：Unity（检查器/控制台/组件折叠）· Godot 4（顶栏 Play、画布工具胶囊、底部状态）· Defold（面板克制与密度）· Cocos（层级/资源快速导航）。', { size: 13, fill: T.pageDim });
  text(M, ly + 4 * 28 + 38, '取舍：只借成熟引擎的“信息位置与操作路径”，不引它们的视觉皮肤；不新增面板、不改默认停靠、不改资源面板。', { size: 13, fill: T.pageDim });

  // Play 态
  const PY = ly + 4 * 28 + 92;
  heading(M, PY, '2 · Play 态：同一框架，只换状态色与横幅', 'Stop 转红、暂停可用、Play 胶囊出现；状态栏 Play 徽与检查器横幅为蓝色系（非警告黄），见面板稿');
  // 引擎 Play 态在工具栏行尾追画 banner.play_mode 文本（EditorAppChrome.cpp:656-661，
  // accent 着色）——原型照键值画成工具栏下的蓝横幅行（playBanner 共用件）
  G(M, PY + 48, () => {
    menuBar(1440, { project: 'svr-test' });
    G(0, 28, () => toolBar(1440, { playing: true, paused: true, layout: '默认布局' }));
    G(0, 66, () => playBanner(1440, 'PLAY MODE — 改动在 Stop 后丢弃；游戏视图聚焦时键鼠进入游戏'));
    G(0, 96, () => statusBar(1440, { playing: true, dirty: false, project: 'svr-test', selection: 2, entities: 41, sprites: 37 }));
  });
  text(M, PY + 48 + 122 + 24, '引擎工具栏 Play 横幅照画（chrome.json banner.play_mode）；工具栏「Play 中」胶囊 = 设计新增（D2）。', { size: 13, fill: T.pageDim });
  text(M, PY + 48 + 122 + 46, 'Play 中布局不重排：Play/Pause/Step 永远在屏幕正中，肌肉记忆不随状态变化。', { size: 13, fill: T.pageDim });

  // 令牌
  const TY = PY + 48 + 122 + 76;
  heading(M, TY, '3 · 主题令牌（沿用 Theme.h，不换肤）', '深灰三级 + 蓝强调；换算逐项审计见生成器 auditTokens 输出（登记差异外全部 = Theme.h/Theme.cpp 换算值）');
  const TOKENS = [
    ['bgDeep', T.bgDeep, '窗口 / 面板底', null], ['bgMid', T.bgMid, '控件 / 输入框', null], ['bgHover', T.bgHover, '悬停', '变更'], ['bgActive', T.bgActive, '按下', null], ['border', T.border, '分隔 / 边框', null],
    ['titleBg', T.titleBg, '页签条 / 状态栏', null], ['menuBg', T.menuBg, '工具栏 / 菜单', null], ['tabOn', T.tabOn, '激活页签', null], ['tableHead', T.tableHead, '表头 / 分组行', null], ['popup', T.popup, '提示 / 浮标', null],
    ['accent', T.accent, '选中 / 链接 / Play', null], ['accentDim', T.accentDim, '选中底 / Play 键', null], ['selRow', T.selRow, '列表选中行', '变更'], ['stop', T.stop, 'Stop / 危险', null], ['textBright', T.textBright, '强调文本', null],
    ['text', T.text, '正文', null], ['textDim', T.textDim, '标签 / 次级', '变更'], ['error', T.error, '错误', null], ['warn', T.warn, '警告 / 脏点', null], ['ok', T.ok, '成功 / 达标', null],
    ['link', T.link, 'accent 链接（选中/悬停行）', '新增'],
  ];
  TOKENS.forEach(([name, hex, use, mark], i) => {
    const x = M + (i % 5) * 288, y = TY + 44 + Math.floor(i / 5) * 60;
    rect(x, y, 280, 52, { fill: T.bgDeep, r: 3, stroke: T.border, sw: 0.6 });
    rect(x + 8, y + 6, 40, 40, { fill: hex, r: 3, stroke: '#000000', sw: 0.4 });
    text(x + 58, y + 22, name, { size: 13, fill: T.text });
    text(x + 58, y + 40, `${hex} · ${use}`, { size: 13, fill: T.textDim });
    if (mark) {
      const mw = tw(mark, 13) + 12;
      rect(x + 280 - mw - 8, y + 8, mw, 17, { fill: mark === '新增' ? T.accentDim : '#3A3320', r: 8.5 });
      text(x + 280 - mw - 8 + mw / 2, y + 20, mark, { size: 13, fill: mark === '新增' ? T.textBright : T.warn, anchor: 'middle' });
    }
  });
  text(M, TY + 44 + 5 * 60 + 20, '「变更」：bgHover #35363A→#353639、selRow #263D56→#253D56（换算修正，已与 Theme.h 一致）、textDim #838588→#9EA0A4（D-② 提亮，Theme.h 待批③回填）；「新增」：link。', { size: 13, fill: T.pageDim });

  // 对比度表（⓪b #14：WCAG AA 必需配对；任一 < 4.5:1 → 生成器非零退出）
  const CTY = TY + 44 + 5 * 60 + 52;
  heading(M, CTY, '3b · 文字 × 底色对比度（AA ≥ 4.5:1 门禁）', '字号 13px 不变，靠 textDim 提亮达标（#8E9093 在 bgHover 上仍 3.77:1 → 提至 #9EA0A4）；计算在生成器内，逐次运行校验');
  CONTRAST.rows.forEach((r, i) => {
    const col = i < 7 ? 0 : 1;
    const x = M + col * 700, y = CTY + 44 + (col === 0 ? i : i - 7) * 24;
    rect(x, y, 660, 22, { fill: i % 2 ? T.bgMid : T.bgDeep, r: 3, op: 0.6 });
    rect(x + 8, y + 3, 16, 16, { fill: AUDIT_COLORS[r.fg], r: 3, stroke: T.border, sw: 0.6 });
    rect(x + 30, y + 3, 16, 16, { fill: AUDIT_COLORS[r.bg], r: 3, stroke: T.border, sw: 0.6 });
    text(x + 56, y + 16, `${r.fg} × ${r.bg}`, { size: 13, fill: T.text });
    text(x + 300, y + 16, `${r.ratio.toFixed(2)} : 1`, { size: 13, fill: r.ok ? T.ok : T.error });
    text(x + 648, y + 16, r.ok ? '✓ AA' : '✗ 不过', { size: 13, fill: r.ok ? T.ok : T.error, anchor: 'end' });
  });
  text(M, CTY + 44 + 7 * 24 + 16, '色块 = 配对双方实际色（前 = 文字，后 = 底色）；INK / link 为 ui.mjs 派生常量，其余取 T 表。', { size: 13, fill: T.pageDim });

  // 字号 / 间距 / 状态
  const SY2 = CTY + 44 + 7 * 24 + 52;
  heading(M, SY2, '4 · 字号 / 间距 / 控件状态', '两级字号；尺寸口径 = 语义尺寸表 S + 偶数栅格（D-③，尺寸照图），控件高度统一，避免面板之间“各长各的”');
  const c1 = M, c2 = M + 470, c3 = M + 900;
  text(c1, SY2 + 42, '字号', { size: 13, fill: T.textDim });
  text(c1, SY2 + 74, 'Player · SpriteRenderer · 资源扫描完成', { size: 16, fill: T.text });
  text(c1, SY2 + 96, '16px / 主文本：值、名称、菜单、日志', { size: 13, fill: T.pageDim });
  text(c1, SY2 + 130, 'id 1024 · guid 8f3a… · 选中 2 · 62 FPS · 12:04:31', { size: 13, fill: T.textDim });
  text(c1, SY2 + 152, '13px / 次级：标签、状态、时间、快捷键、徽标', { size: 13, fill: T.pageDim });
  text(c1, SY2 + 186, '仅两级字号，不引第三档——控制字体图集体积与加载时间。', { size: 13, fill: T.pageDim });
  text(c2, SY2 + 42, '间距', { size: 13, fill: T.textDim });
  [4, 8, 12, 16, 24, 32].forEach((v, i) => {
    const x = c2 + i * 62;
    rect(x, SY2 + 60 + (32 - v) / 2, v, v, { fill: T.accentDim, r: 2, stroke: T.accent, sw: 0.8 });
    text(x + v / 2, SY2 + 112, String(v), { size: 13, fill: T.pageDim, anchor: 'middle' });
  });
  text(c2, SY2 + 148, '行高 24 · 控件 24/26 · 页签 30 · 工具栏 38', { size: 13, fill: T.pageText });
  text(c2, SY2 + 170, '状态栏 26 · 面板内距 8 · 分区间距 16', { size: 13, fill: T.pageText });
  text(c3, SY2 + 42, '控件状态', { size: 13, fill: T.textDim });
  const states = [
    ['常态', T.bgMid, T.text, false], ['悬停', T.bgHover, T.text, false], ['选中', T.selRow, T.textBright, true],
    ['焦点', T.bgMid, T.text, false], ['禁用', T.bgMid, T.textDim, false], ['危险', T.bgMid, T.error, false],
  ];
  states.forEach(([label, fill, col, bar], i) => {
    const x = c3, y = SY2 + 58 + i * 30;
    rect(x, y, 330, 24, { fill, r: 3, stroke: label === '焦点' ? T.accent : undefined, sw: 1.2 });
    if (bar) rect(x, y, 2, 24, { fill: T.accent, r: 1 });
    text(x + 10, y + 17, `列表行 · ${label}`, { size: 16, fill: col });
    text(x + 320, y + 17, label === '焦点' ? '1.2px 蓝边' : label === '选中' ? '60% 蓝 + 左条' : '', { size: 13, fill: T.textDim, anchor: 'end' });
  });

  // 改动清单
  const CH = SY2 + 260;
  heading(M, CH, '5 · 改动清单（本稿决策点）', 'D1–D12 是实现期的检查表；标「新增」的控件都可单独砍掉而不破坏骨架');
  const D = [
    ['D1', '框架尺寸：菜单 28 / 工具栏 38 / 页签 30 / 状态栏 26；尺寸照图（语义尺寸表 + 偶数栅格，D-③）'],
    ['D2', '工具栏左段新增 撤销/重做/保存（接线既有命令，保存键带脏点）'],
    ['D3', '页签统一：激活连通面板 + 关闭 ×；控制台错误数进标题'],
    ['D4', '层级：场景根行 + 类型图标 + 悬停行操作 + 搜索结果计数'],
    ['D5', '检查器：字段标签 13px / 值 16px；组件悬停 ⋯；底部添加组件常驻'],
    ['D6', '场景：左上状态胶囊 + 左下迷你轴向；工具胶囊位置/交互不变'],
    ['D7', '游戏：工具条重排（比例 / Ui 预览 / 提示）；画布角标'],
    ['D8', '控制台：级别 chip + 搜索（新增，可砍）+ 跳转链接 + Play 分隔行'],
    ['D9', '性能：KPI 行 + 系统表内联条 + GC 状态'],
    ['D10', '状态栏：左场景/项目，右技术指标；Play/编译态独立'],
    ['D11', '新增自绘图标约 24 枚（16 栅格 / 1.5 描边），不引图标字体'],
    ['D12', '默认停靠不动；资源面板 v2 与文件对话框沿用既有定稿'],
  ];
  D.forEach(([k, s], i) => {
    const x = i % 2 === 0 ? M : M + 680;
    const y = CH + 40 + Math.floor(i / 2) * 26;
    tag(x, y, k); text(x + 52, y, s, { size: 14, fill: T.pageText });
  });
  return sheet(W, CH + 40 + 6 * 26 + 40, out(), 'Lemon 编辑器整体框架重设计原型');
}

// ============================================================ 2 · Hierarchy ====
function hierarchySheet() {
  reset();
  pageTitle(M, 52, '层级面板 · 重设计原型',
    'Hierarchy · 288×808（当前默认停靠 20% 宽）· 沿用深灰 + 蓝 · 只改信息层级与操作入口',
    ['场景根行 + 类型图标', '悬停行操作', '搜索命中着色', 'Play 场景组可视化'], 1360);
  heading(M, 112, '1 · 四种主状态（与当前停靠尺寸 1:1）', '面板标题 = 页签；内容区 8px 内距；行高 24px');

  const PY = 190, PW = 288, PH = 808;
  panelLabel(M, 158, '① 常态', '选中 Player + Mob_03；悬停 Mob_02 露出行操作');
  G(M, PY, () => panelBox(PW, PH, [{ label: '层级' }], 0, () => hierarchyBody(PW, PH - 30, {})));
  panelLabel(M + 312, 158, '② Play 态', 'DDOL 置顶 → 场景组（活动 accent）→ 未分组');
  G(M + 312, PY, () => panelBox(PW, PH, [{ label: '层级' }], 0, () => hierarchyBody(PW, PH - 30, { play: true })));
  panelLabel(M + 624, 158, '③ 搜索', '祖先保形变暗；命中段 accent；结果计数');
  const searchRows = [
    { l: 1, name: 'World', kind: 'group', open: true, dim: true },
    { l: 2, name: 'Camera', kind: 'camera', dim: true },
    { l: 1, name: 'Actors', kind: 'group', open: true, dim: true },
    { l: 2, name: 'Mob_01', kind: 'sprite', match: 'Mob' },
    { l: 2, name: 'Mob_02', kind: 'sprite', match: 'Mob' },
    { l: 2, name: 'Mob_03', kind: 'sprite', match: 'Mob', sel: true, primary: true },
    { l: 1, name: 'FX', kind: 'group', open: false, dim: true },
  ];
  G(M + 624, PY, () => panelBox(PW, PH, [{ label: '层级' }], 0, () => hierarchyBody(PW, PH - 30, {
    query: 'mob', focused: true, rows: searchRows, resultLabel: '3 个匹配 · 含子级 1 层',
  })));
  panelLabel(M + 936, 158, '④ 行操作', '右键菜单 + 重命名就地编辑；无模态');
  G(M + 936, PY, () => panelBox(PW, PH, [{ label: '层级' }], 0, () => hierarchyBody(PW, PH - 30, { menuAt: 192 })));

  // 细节
  const DY = PY + PH + 62;
  heading(M, DY, '2 · 状态与细节', '空状态、就地重命名、行结构 2× 放大');
  const TY = DY + 72;
  panelLabel(M, TY - 28, '⑤ 就地重命名', '只改实体名；空名提示在底部');
  G(M, TY, () => panelBox(PW, 430, [{ label: '层级' }], 0, () => hierarchyBody(PW, 400, {
    rows: [
      { l: 1, name: 'World', kind: 'group', open: true },
      { l: 1, name: 'Actors', kind: 'group', open: true },
      { l: 2, name: 'Player', kind: 'prefab', prefab: true, sel: true, primary: true, rename: true },
      { l: 2, name: 'Mob_01', kind: 'sprite' },
      { l: 2, name: 'Mob_02', kind: 'sprite' },
    ],
    renameHint: true,
  })));
  panelLabel(M + 312, TY - 28, '⑥ 空场景', '文案 + 下一步，不留空白');
  G(M + 312, TY, () => panelBox(PW, 430, [{ label: '层级' }], 0, () => hierarchyBody(PW, 400, { empty: true })));

  // 行结构 2×
  panelLabel(M + 624, TY - 28, '⑦ 行结构（2× 放大）', '24px 行高 = 2× 48；缩进 14/级');
  G(M + 624, TY, () => {
    rect(0, 0, 640, 430, { fill: T.bgDeep, r: 3, stroke: T.border, sw: 0.6 });
    rect(24, 24, 576, 48, { fill: T.tableHead, r: 6 });
    icon('chevD', 48, 40, 32, T.textDim, 1.5);
    icon('image', 90, 40, 32, T.accent, 1.4);
    text(138, 58, 'Player', { size: 32, fill: T.textBright });
    icon('plus', 504, 40, 32, T.textDim, 1.5);
    icon('more', 552, 40, 32, T.text, 1.5);
    rect(24, 84, 576, 48, { fill: T.selRow, r: 6 });
    rect(24, 84, 4, 48, { fill: T.accent, r: 2 });
    icon('chevD', 48, 100, 32, T.textDim, 1.5);
    icon('prefab', 90, 100, 32, T.accent, 1.4);
    text(138, 118, 'Player', { size: 32, fill: T.textBright });
    text(24, 168, '常态行', { size: 13, fill: T.pageDim });
    text(24, 188, '悬停 = bgHover；主选中 = selRow + 2px 左条；次选中 = selRow', { size: 13, fill: T.pageDim });
    text(24, 238, '缩进 12 + 14×级 · chevron 16 · 类型图标 16 · 名称 16 · 操作 16', { size: 13, fill: T.pageText });
    text(24, 264, '类型图标：精灵 / 灯光 / 相机 / 瓦片 / UI / 脚本 / Prefab', { size: 13, fill: T.pageText });
    text(24, 290, 'Prefab 实例 = 行首 prefab 图标 accent 着色（单一标识；名称后不再加第二个链标）', { size: 13, fill: T.pageText });
    text(24, 336, '悬停操作：＋ 添加子实体 · ⋯ 菜单（创建/重命名/复制/Prefab 化/删除）', { size: 13, fill: T.pageText });
    text(24, 362, '快捷键提示行可砍：F2 / Del / Ctrl+D', { size: 13, fill: T.pageText });
    text(24, 400, '不改：拖拽父子、空区摘根、右键菜单数据、Play 场景组数据源', { size: 13, fill: T.pageDim });
  });

  // 右键菜单全集（hierarchy.json 现状；图标 = 设计稿新增，文案逐字）
  const MY = TY + 430 + 56;
  heading(M, MY, '3 · 右键菜单全集', '引擎 hierarchy.json 现有项逐字收录，不得漏项；创建族只在「+ 创建」与空区右键');
  const menuCard = (x, w, title, items, menuW) => {
    G(x, MY + 52, () => {
      rect(0, 0, w, 272, { fill: T.bgDeep, r: 3, stroke: T.border, sw: 0.6 });
      text(16, 26, title, { size: 13, fill: T.pageDim });
      menu(16, 40, items, menuW);
    });
  };
  menuCard(M, 300, '实体行右键（node_ctx）', [
    { label: '重命名', icon: 'pencil', hint: 'F2' }, { label: '复制', icon: 'copy', hint: 'Ctrl+D' },
    { label: '脱离父级', icon: 'detach' }, '-',
    { label: '创建 Prefab', icon: 'prefab' }, '-',
    { label: '删除', icon: 'trash', danger: true, hint: 'Del' },
  ], 232);
  // 卡 2：创建族拆两组——「+ 创建」下拉（hier.create_*）与 空区右键
  //（hier.ctx_create_empty / hier.ctx_create_sprite / hier.ctx_create_ui_doc 逐字）
  G(M + 324, MY + 52, () => {
    rect(0, 0, 300, 272, { fill: T.bgDeep, r: 3, stroke: T.border, sw: 0.6 });
    text(16, 26, '＋ 创建（下拉）', { size: 13, fill: T.pageDim });
    menu(16, 40, [
      { label: '空实体', icon: 'box' }, { label: '精灵', icon: 'image' },
      { label: 'UI 文档', icon: 'ui' },
    ], 232);
    text(16, 158, '空区右键', { size: 13, fill: T.pageDim });
    menu(16, 170, [
      { label: '创建空实体', icon: 'box' }, { label: '创建精灵', icon: 'image' },
      { label: '创建 UI 文档', icon: 'ui' },
    ], 232);
  });
  menuCard(M + 648, 300, '图层行右键（layer_ctx）', [
    { label: '重命名', icon: 'pencil', hint: 'F2' }, { label: '复制', icon: 'copy', hint: 'Ctrl+D' },
    { label: '移到实体之上', icon: 'chevU' }, { label: '移到实体之下', icon: 'chevD' }, '-',
    { label: '删除', icon: 'trash', danger: true, hint: 'Del' },
  ], 218);
  menuCard(M + 972, 300, '瓦片地图组右键（group_ctx）', [
    { label: '新建图层…', icon: 'plus' }, { label: '全部显示', icon: 'eye' }, { label: '全部解锁', icon: 'lockOpen' },
  ], 190);

  // 说明
  const NY = MY + 52 + 272 + 56;
  heading(M, NY, '4 · 与当前实现的差异', '全部为视觉/入口层，不动 ECS 与拖放语义');
  bullets(M, NY + 40, [
    '· 场景根行（Grass.scene）：给树一个场景锚点；数量/脏点复用既有数据。',
    '· 类型图标按组件推导；颜色只落在图标，不染整行。',
    '· 搜索命中段 accent，祖先保形变暗；Esc 清除；计数含子级。',
    '· Play 组序 = DDOL → 已装载场景 → 未分组（引擎现状）；Play 组头去图标并左移（引擎为纯文本 + 分隔线）；组头框为设计稿画法。',
    '· 瓦片地图组 + 层行（眼睛 / 锁 / 活动徽）画进编辑态 = M12 批⑤ 现状补画。',
    '· 行操作从“先右键”变为悬停露出 ＋/⋯；右键菜单项与快捷键不变（图标为新增）。',
    '· 空状态给两个下一步（创建 / 拖入 Prefab）。',
    '· 场景页① 主卡不画出视野提示（其语义 = 可见 0 时才出现），以视口页「6 · 状态提示」专区呈现。',
  ], { gap: 26 });
  bullets(M + 700, NY + 40, [
    { h: '保留' },
    '· 拖拽父子、空区拖放摘根、成环拒绝的告警路径',
    '· 重命名只改 tag（24 字节截断保护不变）',
    '· F2 / Del / Ctrl+D 快捷键',
    '· 万级平铺层的 ImGuiListClipper 路径',
    '· Play 数据源 = 场景组视图（不新造数据）',
  ], { gap: 26 });
  return sheet(PAGE, NY + 40 + 9 * 26 + 56, out(), 'Lemon 层级面板重设计原型');
}

// ============================================================ 3 · Inspector ====
function inspectorSheet() {
  reset();
  pageTitle(M, 52, '检查器面板 · 重设计原型',
    'Inspector · 360×808（当前默认停靠 25% 宽）· 标签 13px 灰 / 值 16px；组件卡片化但不加阴影',
    ['字段行栅格', '组件悬停 ⋯', '底部添加组件', 'Play 横幅'], 1360);
  heading(M, 112, '1 · 三种主状态（与当前停靠尺寸 1:1）', 'Transform2D 默认展开；其余默认折叠；底部添加组件常驻');
  const PY = 190, PW = 360;
  panelLabel(M, 158, '① 常态（Prefab 实例）', '选中头 + 覆盖/Apply/Revert/Break 条');
  G(M, PY, () => panelBox(PW, 808, [{ label: '检查器' }, { label: '瓦片面板' }], 0, () => inspectorBody(PW, 778, { prefab: true })));
  panelLabel(M + 384, 158, '② Play 态', '蓝色提示条：改动随 Stop 丢弃；字段可编辑');
  G(M + 384, PY, () => panelBox(PW, 808, [{ label: '检查器' }], 0, () => inspectorBody(PW, 778, { prefab: true, play: true })));
  panelLabel(M + 768, 158, '③ 多选 + 空态', '多选编辑主选中；空态给下一步');
  G(M + 768, PY, () => panelBox(PW, 440, [{ label: '检查器' }], 0, () => inspectorBody(PW, 410, {
    multi: 3, name: 'Player', chips: ['Player', 'Mob_01', 'Mob_03'], prefab: true, compact: true, lean: true,
  })));
  G(M + 768, PY + 464, () => panelBox(PW, 344, [{ label: '检查器' }], 0, () => inspectorBody(PW, 314, { empty: true })));

  // 细节
  const DY = PY + 808 + 62;
  heading(M, DY, '2 · 细节状态', '脚本段、添加组件搜索、Prefab 缺失、组件悬浮菜单');
  const TY = DY + 72, TH = 532; // 500 时④「添加脚本」按钮半截字（评审复算 +32）
  panelLabel(M, TY - 28, '④ 脚本段展开', '槽位 = combo + ×；(默认) 标记在字段行尾');
  G(M, TY, () => panelBox(PW, TH, [{ label: '检查器' }], 0, () => inspectorBody(PW, TH - 30, {
    scriptsOpen: true, scriptMenu: true, prefab: true, compact: true, lean: true,
  })));
  panelLabel(M + 384, TY - 28, '⑤ 添加组件搜索', '底部常驻按钮打开；输入即过滤');
  G(M + 384, TY, () => panelBox(PW, TH, [{ label: '检查器' }], 0, () => inspectorBody(PW, TH - 30, { prefab: true, addCompPopup: true })));
  panelLabel(M + 768, TY - 28, '⑥ Prefab 缺失 + 组件菜单', '源资产缺失红字；⋯ = 重置/折叠/展开');
  G(M + 768, TY, () => panelBox(PW, TH, [{ label: '检查器' }], 0, () => inspectorBody(PW, TH - 30, {
    prefabMissing: true, compact: true, compMenu: true,
  })));

  // 结构细则
  const AY = TY + TH + 62;
  heading(M, AY, '3 · 结构细则', '字段行与组件头的尺寸；全部可在 ImGui 用既有控件 + 1px 边框实现');
  G(M, AY + 40, () => {
    rect(0, 0, 560, 330, { fill: T.bgDeep, r: 3, stroke: T.border, sw: 0.6 });
    text(16, 26, '字段行（1×）', { size: 13, fill: T.pageDim });
    text(16, 58, '位置', { size: 13, fill: T.textDim });
    numField(76, 42, 128, '128', { prefix: 'X' });
    numField(212, 42, 128, '−32', { prefix: 'Y' });
    text(16, 96, '旋转', { size: 13, fill: T.textDim });
    rect(16, 99.5, 26, 1.5, { fill: T.accent }); // label-scrub 悬停态（DragFloat 字段）
    numField(76, 80, 96, '0', { suffix: '°' });
    text(16, 134, '缩放', { size: 13, fill: T.textDim });
    numField(76, 118, 128, '1.00', { prefix: 'X' });
    numField(212, 118, 128, '1.00', { prefix: 'Y' });
    line(16, 154, 544, 154, { stroke: T.border, op: 0.5 });
    text(16, 182, '· 标签列 64px，13px 灰；控件 24px 高，数值右对齐', { size: 13, fill: T.pageText });
    text(16, 208, '· Vector2 分量前缀 X/Y 在框内，不额外占一列', { size: 13, fill: T.pageText });
    text(16, 234, '· 行距 6px；字段组之间 8px 分隔', { size: 13, fill: T.pageText });
    text(16, 260, '· 所有输入统一 3px 圆角 / 1px 边框 / bgMid 底', { size: 13, fill: T.pageText });
    text(16, 286, '· 焦点 = 1.2px accent 边，不改变填充色', { size: 13, fill: T.pageText });
    text(16, 312, '· 数值标签可拖擦（label-scrub）：悬停/拖动 = 名字下 accent 下划线（图中「旋转」）', { size: 13, fill: T.pageText });
  });
  G(M + 600, AY + 40, () => {
    rect(0, 0, 720, 300, { fill: T.bgDeep, r: 3, stroke: T.border, sw: 0.6 });
    text(16, 26, '组件头 / 选中头 / 底部条', { size: 13, fill: T.pageDim });
    rect(16, 40, 688, 28, { fill: T.tableHead, r: 3 });
    icon('chevD', 20, 46, 16, T.textDim, 1.5);
    icon('image', 40, 46, 16, T.accent, 1.4);
    text(62, 59, 'SpriteRenderer', { size: 16, fill: T.textBright });
    icon('more', 668, 46, 16, T.textDim, 1.5);
    text(16, 86, '组件头 28px：chevron / 图标 / 名称 / 悬停 ⋯；默认折叠（Transform2D 例外）', { size: 13, fill: T.pageText });
    rect(16, 108, 688, 28, { fill: T.tableHead, r: 3 });
    icon('prefab', 24, 114, 16, T.accent, 1.3);
    text(46, 127, 'hero.prefab', { size: 16, fill: T.accent });
    text(578, 127, 'Apply', { size: 13, fill: T.text });
    text(620, 127, 'Revert', { size: 13, fill: T.text });
    text(672, 127, 'Break', { size: 13, fill: T.text });
    text(16, 154, 'Prefab 条 28px：源链接 + 三个动作；缺失时整条转红并禁用 Revert', { size: 13, fill: T.pageText });
    rect(16, 178, 688, 32, { fill: T.bgMid, r: 3, stroke: T.border, sw: 0.6 });
    icon('plus', 316, 186, 16, T.text);
    text(340, 199, '添加组件', { size: 16, fill: T.text });
    text(16, 230, '底部条：通栏按钮，永远是面板最后一个元素（不随滚动跑掉）', { size: 13, fill: T.pageText });
    text(16, 262, 'Play 横幅 30px：蓝底强调，不占组件区；Stop 后自动消失', { size: 13, fill: T.pageText });
    text(16, 288, '选择头：类型图标 24 + 名称 16（可点改）+ id/guid 13 灰', { size: 13, fill: T.pageText });
  });

  // 控件类型全族（⓪b #4：InspectorPanel 反射控件族，每类画一个真实例子）
  const KY = AY + 40 + 330 + 24;
  heading(M, KY - 8, '3b · 字段控件类型', 'InspectorPanel 现有控件族各一个真实例子（组件名 / 字段名照 ComponentCatalog 注册面）');
  G(M, KY + 36, () => {
    rect(0, 0, 1320, 522, { fill: T.bgDeep, r: 3, stroke: T.border, sw: 0.6 }); // 15 行控件
    const row = (i, type, note, fn, noteX = 560) => {
      const y = 20 + i * 32;
      text(16, y + 17, type, { size: 13, fill: T.textDim });
      fn(y);
      text(noteX, y + 17, note, { size: 13, fill: T.pageDim });
    };
    row(0, '数值 · Float（拖擦）', 'Shooter.interval · DragFloat；标签悬停/拖动 = accent 下划线', (y) => {
      text(150, y + 16, '间隔', { size: 13, fill: T.textDim });
      rect(150, y + 19.5, 26, 1.5, { fill: T.accent });
      numField(230, y + 1, 96, '1.5');
    });
    row(1, '数值 · Int', 'Spawner.burst · DragInt', (y) => {
      text(150, y + 16, '突发数量', { size: 13, fill: T.textDim });
      numField(230, y + 1, 96, '13');
    });
    row(2, 'Bool 复选', 'Trigger2D.once · Checkbox', (y) => check(150, y + 4, '仅触发一次', false));
    row(3, '枚举下拉', 'Light2D.type · BeginCombo（kLightTypeNames，引擎存原始名）', (y) => {
      text(150, y + 16, '光源类型', { size: 13, fill: T.textDim });
      field(230, y, 120, 'Point', { h: 24, caret: true });
    });
    row(4, '颜色', 'Light2D.color · ColorEdit4（NoInputs + AlphaBar）', (y) => {
      text(150, y + 16, '颜色', { size: 13, fill: T.textDim });
      rect(230, y + 1, 24, 22, { fill: '#A9CBEA', r: 3, stroke: T.border });
      rect(262, y + 7, 80, 10, { fill: T.bgDeep, r: 2, stroke: T.border });
      rect(262, y + 7, 62, 10, { fill: '#A9CBEA', r: 2, op: 0.85 });
    });
    row(5, '资产槽', 'Animator2D.clipId · ClipRef 槽（下拉 / 拖入 / 清空）', (y) => {
      text(150, y + 16, '动画剪辑', { size: 13, fill: T.textDim });
      rect(230, y, 220, 26, { fill: T.bgMid, r: 3, stroke: T.border });
      icon('clip', 238, y + 5, 16, T.accent, 1.4);
      text(262, y + 18, 'run.clip', { size: 16, fill: T.text });
      icon('folder', 414, y + 5, 16, T.textDim, 1.5);
      icon('close', 436, y + 5, 16, T.textDim, 1.5);
    });
    row(6, '实体引用', 'Chase.target · EntityRef = 只读文本 + 右键「选中该实体」（不做下拉）', (y) => {
      text(150, y + 16, '目标', { size: 13, fill: T.textDim });
      text(230, y + 17, 'Mob_02', { size: 16, fill: T.text });
      text(302, y + 17, '右键：选中该实体', { size: 13, fill: T.textDim });
    });
    row(7, '只读（内部）', 'Meta.guid / SpriteRenderer.spriteGuid · FieldHint::Hide → TextDisabled', (y) => {
      text(150, y + 16, 'Guid', { size: 13, fill: T.textDim });
      text(238, y + 17, '（内部）', { size: 16, fill: T.textDim });
    });
    row(8, '脚本字段 默认/已覆盖', '未覆盖 =(默认) 标记（引擎 "(%s)" 半角）；编辑写档后消失 = 已覆盖', (y) => {
      text(150, y + 16, 'moveSpeed', { size: 13, fill: T.textDim });
      numField(230, y + 1, 96, '3.0');
      text(334, y + 17, '(默认)', { size: 13, fill: T.textDim });
      text(420, y + 16, 'dashSpeed', { size: 13, fill: T.textDim });
      numField(500, y + 1, 96, '8.5');
    }, 620);
    row(9, 'TeamRef 下拉', 'Chase.targetTeam · BeginCombo（预览/项 =「序号 TeamName」，8 档）', (y) => {
      text(150, y + 16, '目标队伍', { size: 13, fill: T.textDim });
      field(230, y, 120, '1 monsters', { h: 24, caret: true });
    });
    row(10, '文本 · Blob24', 'Meta.tag · InputText（24 字节，超出截断 23）', (y) => {
      text(150, y + 16, '标签', { size: 13, fill: T.textDim });
      field(230, y, 120, 'Player', { h: 24 });
    });
    row(11, 'Vec2 双分量', 'Patrol.a · DragFloat2（X/Y 分量同框）', (y) => {
      text(150, y + 16, '点 A', { size: 13, fill: T.textDim });
      numField(230, y + 1, 96, '128', { prefix: 'X' });
      numField(336, y + 1, 96, '−32', { prefix: 'Y' });
    });
    row(12, 'Double', 'IncrementalState.rate · DragScalar（%.3f）', (y) => {
      text(150, y + 16, '速率', { size: 13, fill: T.textDim });
      numField(230, y + 1, 96, '1.250');
    });
    row(13, 'Float · 度数后缀', 'Transform2D.rot · ED_DEG（弧度存储按角度编辑；后缀 TextDisabled deg）', (y) => {
      text(150, y + 16, '旋转', { size: 13, fill: T.textDim });
      numField(230, y + 1, 96, '30');
      text(332, y + 17, 'deg', { size: 13, fill: T.textDim });
    });
    row(14, '字段级重置', 'Transform2D.pos · FieldHint::Reset（↺ 在名称列尾紧贴值框；tip = insp.reset_field_tip_fmt）', (y) => {
      text(150, y + 16, '位置', { size: 13, fill: T.textDim });
      icon('reset', 206, y + 5, 16, T.textDim, 1.5);
      numField(230, y + 1, 96, '128', { prefix: 'X' });
      numField(336, y + 1, 96, '−32', { prefix: 'Y' });
    });
  });

  const NY = KY + 36 + 522 + 52;
  heading(M, NY, '4 · 与当前实现的差异', '零结构改动；全部落在 InspectorPanel 内部');
  bullets(M, NY + 40, [
    '· 字段标签 13px / 值 16px：表单从文本列变成键值栅格。',
    '· 组件头悬停 ⋯：把既有右键菜单显性化，不新增命令。',
    '· SpriteRenderer.flags 按位拆具名复选框（K6，数据不动）；「按 Y 排序」勾选后图层顺序灰显。',
    '· 「像素对齐」引擎无此字段（现状 = 网格显示 / 吸附，EditorApp.h）——D-⑤：不进 Inspector；Health 补 无敌帧 / 无敌窗口 = 现状补画。',
    '· 脚本段沿用 8 槽 + 同类型唯一；补画 manifest 字段表与「新建脚本…」弹层（现状已有）。',
    '· 底部「添加组件」改搜索式列表（能力升级）；列表排除已挂载与受保护组件 = 引擎现状。',
    '· 选择头增加可点改名称与 id/guid 行。',
    '· 多选只可视化“编辑主选中”，不做差异比较。',
    '· 示例数据取舍：Health 两行双列排（引擎纵向单列）；折叠样本组件 6→5（换成真实注册面）；层级页实体树 / Play 组样本行各裁 2–3 行。',
    '· 3b 实体引用行的行内提示「右键：选中该实体」= 设计新增（insp.select_entity 是引擎右键菜单项文案，无行内提示键）。',
    '· 灰显态禁用框底 bgDeep 与面板同色致控件框不可见；引擎为 BeginDisabled 整控件灰显，实现批可再敲定。',
  ], { gap: 26 });
  bullets(M + 700, NY + 40, [
    { h: '保留' },
    '· 反射注册表驱动：新增组件零编辑器代码',
    '· C# 字段元数据通道与影子值袋',
    '· 属性级 Undo / Play 中禁用 Undo',
    '· 动画/Clip/Prefab 资产槽的拖入与清空',
    '· 组件默认折叠记忆（按类型粘滞）',
  ], { gap: 26 });
  return sheet(PAGE, NY + 40 + 11 * 26 + 56, out(), 'Lemon 检查器面板重设计原型');
}

// ============================================================ 4 · Viewport ====
function toolPill2x() {
  const pw = (6 + 6 * 24 + 6 * 8) * 2, ph = 60;
  rect(0, 0, pw, ph, { fill: T.bgMid, r: 30, stroke: T.border });
  let bx = 6;
  [['cursor', false], ['move', true], ['rotate', false], ['scale', false]].forEach(([name, on]) => {
    iconBtn(bx, 6, name, { on, sz: 48, iconSize: 32 }); bx += 48 + 16;
  });
  bx -= 8;
  line(bx, 16, bx, 44, { stroke: T.border });
  bx += 8;
  iconBtn(bx, 6, 'grid', { on: true, sz: 48, iconSize: 32 }); bx += 48 + 16;
  iconBtn(bx, 6, 'magnet', { sz: 48, iconSize: 32 });
}
function viewportSheet() {
  reset();
  pageTitle(M, 52, '场景 / 游戏视图 · 重设计原型',
    'SceneView + GameView · 792×566（中心停靠 1:1）· 悬浮件只用圆角 + 1px 边，不用阴影/模糊',
    ['工具胶囊不变', '状态胶囊化', 'Gizmo 2D 轴向', 'Ui 预览 / 比例'], 1360);
  const X = M, PW = 792, PH = 566;

  // 场景常态
  heading(M, 112, '1 · 场景视图（编辑态）', '画布 = 引擎相机渲染；叠加物只有状态胶囊、工具胶囊、迷你轴向');
  panelLabel(X, 158, '① 编辑态：选中 Player（移动工具）', '网格 32 / 主网格 128；选中框 + 四角手柄 + X/Y Gizmo');
  G(X, 190, () => panelBox(PW, PH, [{ label: '场景' }, { label: '游戏' }], 0, () => sceneBody(PW, PH - 30, {})));
  bullets(X + PW + 32, 210, [
    { h: '保留' },
    '· 工具胶囊仍在画布右上角：Q/W/E/R 不变，网格/吸附独立开关',
    '· 拾取、框选、吸附、像素对齐、Ctrl 拖复制',
    '· 拖放落点不吃胶囊区域（既有矩形单源防穿透）',
    { h: '变化' },
    '· 左上角纯文本 → 状态胶囊（缩放 / 坐标 / 可见数分段）',
    '· 左下角新增 24px 迷你轴向（X 红 / Y 绿）',
    '· 选中框四角手柄统一 6×6；主选中 1.5px accent 边',
    '· Play 中场景画布不加自拟提示条——指示只在工具栏 / 状态栏 / 检查器横幅',
  ], { gap: 26 });

  // 场景笔刷
  const PY2 = 190 + PH + 70;
  heading(X, PY2 - 54, '2 · 场景视图（瓦片笔刷态）', '瓦片模式不新增面板；SceneView 内笔刷态 + 底部提示条');
  panelLabel(X, PY2, '② 3×3 笔刷：悬停格 + 幽灵预览 + 提示条', '“编辑器不另做预览路径”——幽灵只是同一落笔几何的着色版');
  G(X, PY2 + 32, () => panelBox(PW, PH, [{ label: '场景' }, { label: '游戏' }], 0, () => sceneBody(PW, PH - 30, { brush: true })));
  bullets(X + PW + 32, PY2 + 52, [
    { h: '保留' },
    '· 五件笔刷：笔刷 / 矩形 / 洪水 / 取色 / 擦除',
    '· 笔画区域快照 + 连续拖拽合并的 Undo',
    '· 碰撞标志编辑与流场 overlay 的既有入口',
    { h: '变化' },
    '· 画布底部 26px 提示条（可砍）；文案 = tilemap.paint_hint 逐字',
    '· paint_hint 键在语言包但引擎 C++ 无调用点 = 设计新增（可砍）',
    '· 工具胶囊加「笔刷」激活位（brush 图标），「移动」不再保持激活',
    '· 幽灵与 hover 格共用 accent；非法落笔沿用红/黄语义',
    '· 笔刷尺寸/变体仍在瓦片面板，不在画布弹新窗',
  ], { gap: 26 });

  // 游戏 Play
  const PY3 = PY2 + 32 + PH + 70;
  heading(X, PY3 - 54, '3 · 游戏视图（Play · 16:9）', '工具栏 = 比例 + Ui 预览；画布 letterbox 居中，角标给分辨率');
  panelLabel(X, PY3, '③ Play 16:9：游戏画面 + HUD', 'Play 中 Ui 预览开关挂起（既有语义）；画面即实机');
  G(X, PY3 + 32, () => panelBox(PW, PH, [{ label: '场景' }, { label: '游戏' }], 1, () => gameBody(PW, PH - 30, { aspect: '16:9', playing: true })));
  bullets(X + PW + 32, PY3 + 52, [
    { h: '保留' },
    '· GameView = Play 时即游戏画面；RtUi 槽叠画',
    '· Ui 预览与 Play 通路同钩同 RenderInterface',
    '· Aspect：Free / 16:9 / 4:3 / 1:1 letterbox',
    { h: '变化' },
    '· 工具条左 = 比例下拉 + 当前分辨率；右 = Ui 预览开关',
    '· 画布右下角给 “分辨率 · 比例” 角标',
    '· Play 提示 = 画布左上 13px 灰字（vp.json 逐字；见 6 · 状态提示）',
  ], { gap: 26 });

  // 游戏 4:3 + Ui 预览
  const PY4 = PY3 + 32 + PH + 70;
  heading(X, PY4 - 54, '4 · 游戏视图（4:3 + Ui 预览 · 编辑态）', '两个状态可独立组合：比例只改 letterbox；Ui 预览只加文档叠层');
  panelLabel(X, PY4, '④ 4:3 letterbox + Ui 预览文档', '编辑器特权视图；不改 Play 语义，退出 Play 即恢复');
  G(X, PY4 + 32, () => panelBox(PW, PH, [{ label: '场景' }, { label: '游戏' }], 1, () => gameBody(PW, PH - 30, { aspect: '4:3', uipreview: true })));
  bullets(X + PW + 32, PY4 + 52, [
    { h: '保留' },
    '· 双击 .rml 装载同一 LoadUiDocument 路径',
    '· 改盘热重载即见效；输入注入复用 Play 通路',
    '· Play 中开关挂起，退出 Play 恢复',
    { h: '变化' },
    '· Ui 预览用右上角小胶囊标注“编辑文档”',
    '· letterbox 两侧留黑，不加网格/标尺',
    '· 预览文档居中，不遮工具栏',
  ], { gap: 26 });

  // 2× 细节
  const DY = PY4 + 32 + PH + 100;
  heading(M, DY, '5 · 悬浮件细节（2×）', '全部 16 栅格图标 + 1px 边；圆角只在胶囊与控件上');
  G(M, DY + 50, () => toolPill2x());
  text(M, DY + 138, '24px 按钮 · 8px 间隔 · 激活 accentDim', { size: 13, fill: T.pageDim });
  G(M + 460, DY + 40, () => {
    const hgt = 48;
    rect(0, 0, 360, hgt, { fill: '#161618', r: 6, stroke: T.border });
    let x = 14;
    ['缩放 1.00', 'x −128  y 64', '可见 37'].forEach((s, i) => {
      if (i) { text(x, 32, '·', { size: 26, fill: T.textDim }); x += 20; }
      text(x, 32, s, { size: 26, fill: T.text }); x += tw(s, 26) + 8;
    });
  });
  text(M + 460, DY + 138, '13px 文字 · 半透明底 + 1px 边', { size: 13, fill: T.pageDim });
  G(M + 860, DY + 40, () => {
    line(60, 60, 152, 60, { stroke: '#D96C6C', sw: 3 });
    raw('<polygon points="168,60 152,51 152,69" fill="#D96C6C"/>');
    line(60, 60, 60, 12, { stroke: '#6FBF4A', sw: 3 });
    raw('<polygon points="60,0 51,12 69,12" fill="#6FBF4A"/>');
    rect(52, 52, 16, 16, { r: 2, stroke: T.textBright, sw: 2.4 }); // 空心（不遮挡被选精灵）
    text(176, 56, 'X', { size: 26, fill: '#D96C6C' });
    text(44, 8, 'Y', { size: 26, fill: '#6FBF4A' });
  });
  text(M + 860, DY + 138, 'X 红 / Y 绿 · 中心 8px 空心方块', { size: 13, fill: T.pageDim });
  // 比例行
  text(M, DY + 196, '比例与 letterbox：只改黑边，不重建 RT 内容', { size: 13, fill: T.pageDim });
  G(M, DY + 216, () => {
    const tiles = [['16:9', 160, 90], ['4:3', 160, 120], ['1:1', 120, 120]];
    let x = 0;
    tiles.forEach(([label, w, h]) => {
      rect(x, 0, 160, 120, { fill: '#0C0C0E', stroke: T.border });
      rect(x + (160 - w) / 2, (120 - h) / 2, w, h, { fill: '#22301F', r: 2 });
      text(x + 80, 146, `${label} · letterbox`, { size: 13, fill: T.pageDim, anchor: 'middle' });
      x += 184;
    });
  });

  // 状态提示（vp.json 逐字；⓪b #9）
  const EY = DY + 216 + 176;
  heading(M, EY, '6 · 状态提示（viewport.json 逐字）', '出视野 / 输入路由 / 点击聚焦——引擎画在视口内文本行（TextDisabled），不加胶囊');
  const vpHint = (x, bg, lines) => {
    G(x, EY + 52, () => {
      rect(0, 0, 420, 96, { fill: bg, r: 3, stroke: T.border });
      lines.forEach(([s, dy]) => text(10, dy, s, { size: 13, fill: T.textDim }));
    });
  };
  vpHint(M, T.canvas, [
    ['缩放 1.00x  中心 (−128, 64)  可见 0', 24],
    ['选中对象在视野外 —— 按 F 聚焦', 48],
  ]);
  vpHint(M + 440, '#0C0C0E', [['键鼠输入已进入游戏（WASD / 空格）', 24]]);
  vpHint(M + 880, '#0C0C0E', [['点击聚焦后键鼠进游戏', 24]]);
  text(M, EY + 52 + 96 + 22, '左：场景视图（vp.status_fmt + vp.offscreen_hint，可见 0 时出现）；中/右：游戏视图 Play 态聚焦与未聚焦两态（画布左上）。', { size: 13, fill: T.pageDim });
  return sheet(PAGE, EY + 240, out(), 'Lemon 场景/游戏视图重设计原型');
}

// ============================================================ 5 · Diagnostics ====
function diagnosticsSheet() {
  reset();
  pageTitle(M, 52, '控制台 + 性能分析器 · 重设计原型',
    'Console + Profiler · 底部停靠 792×242（展开 792×420）· 信息密度优先，不加卡片阴影',
    ['级别 chip', '搜索（可砍）', '跳转链接', 'KPI 行'], 1360);
  const X = M, PW = 792;
  heading(M, 120, '1 · 控制台（常态）', '工具栏 36px：级别 chip 带计数 + 搜索 + 折叠/自动滚动/清空');
  G(X, 170, () => panelBox(PW, 242, [{ label: '性能分析器' }, { label: '控制台', badge: 1 }, { label: '资源' }, { label: '动画' }], 1, () => consoleBody(PW, 212, { collapse: true })));
  bullets(X + PW + 32, 190, [
    { h: '保留' },
    '· 级别过滤 / 清空 / 自动滚动 / 连续重复折叠',
    '· 脚本异常红字与点击跳脚本行',
    '· 右键复制全部 / 最近一条',
    { h: '变化' },
    '· 勾选框 → 级别 chip（计数着色：Warn 黄 / Error 红）',
    '· 新增搜索框（可砍）；命中段高亮 + 页脚命中计数',
    '· 折叠开关图标 = merge（连续重复行合并语义，原漏斗）',
    '· 跳转入口唯一：行内 accent 链接（删行尾跳转图标与「跳转」字样）',
  ], { gap: 26 });

  heading(M, 452, '2 · 控制台（搜索 + Play 分隔）', 'Play 进入点用一条分隔行标出；搜索态显示匹配计数');
  G(X, 502, () => panelBox(PW, 242, [{ label: '性能分析器' }, { label: '控制台', badge: 1 }, { label: '资源' }, { label: '动画' }], 1, () => consoleBody(PW, 212, {
    query: 'Null', focused: true, playDivider: true, hint: '1 个匹配 · Enter 跳转 · Esc 清除',
    rows: [
      { t: '12:04:31', level: 'info', msg: '资源扫描完成：25 个资产，体检红字 0' },
      { t: '12:04:41', level: 'err', msg: 'HeroController.cs:42 — NullReferenceException: target is null', link: 'Hero.cs:42', hover: true },
      { t: '12:04:45', level: 'info', msg: 'TilePalette 装载 arena.tileset（47 类规则）' },
    ],
  })));
  bullets(X + PW + 32, 522, [
    { h: '搜索' },
    '· 选项：仅过滤现有环（简单）或进环形缓冲查询（成本高）',
    '· 建议先做“仅过滤 + 命中计数”，不做全文索引',
    { h: 'Play 分隔' },
    '· 进入/退出 Play 各插一行分隔（编辑器写入的标记行）',
    '· 分隔行不参与级别过滤与复制',
  ], { gap: 26 });

  heading(M, 784, '3 · 控制台（过滤后为空）', '空态说明“为什么空 + 怎么恢复”，不显示空白列表');
  G(X, 834, () => panelBox(PW, 242, [{ label: '性能分析器' }, { label: '控制台', badge: 1 }, { label: '资源' }, { label: '动画' }], 1, () => consoleBody(PW, 212, {
    query: 'Null', focused: true, rows: [], emptyAt: 54,
    emptyLabel: '当前过滤下没有日志', emptyHint: '调整级别筛选或搜索关键字',
  })));
  text(X + PW + 32, 854, '空态同时是“过滤说明”：保留搜索框与级别 chip，用户能立刻改条件。', { size: 14, fill: T.pageText });
  text(X + PW + 32, 880, '若只做最小版：砍搜索，空态仍保留。', { size: 13, fill: T.pageDim });

  heading(M, 1132, '4 · 性能分析器（底部停靠 242）', 'KPI 行 + 帧时间曲线 + 系统表；GC 纪律常显');
  G(X, 1182, () => panelBox(PW, 242, [{ label: '性能分析器' }, { label: '控制台', badge: 1 }, { label: '资源' }, { label: '动画' }], 0, () => profilerBody(PW, 212, {})));
  bullets(X + PW + 32, 1202, [
    { h: 'KPI' },
    '· 帧率 / GPU / 托管分配 / 热重载（全部既有数据）',
    '· GC / 热重载具体数值只在此行（与底部状态行去重，评审 P2）',
    { h: '表' },
    '· 系统名 / 最近 / 峰值 / 次数 + 最近列内联条',
    '· 内联条 = 同一数值的视觉辅助，不新增统计',
  ], { gap: 26 });

  heading(M, 1490, '5 · 性能分析器（悬浮拉高 420）', '拉高只增加曲线高度与系统行数；布局不变');
  G(X, 1540, () => panelBox(PW, 420, [{ label: '性能分析器' }, { label: '控制台', badge: 1 }, { label: '资源' }, { label: '动画' }], 0, () => profilerBody(PW, 390, { tall: true, play: true })));
  bullets(X + PW + 32, 1560, [
    { h: '保留' },
    '· PlotLines 曲线 + avg/max 叠加文案',
    '· 系统表与 --stats 同源；执行序 = 注册序',
    '· GC 每帧分配 > 0 红字；热重载泄漏红字',
    '· 重置峰值 / GPU 时间戳开关',
    { h: '变化' },
    '· KPI 行承担“先看什么”的角色',
    '· 系统表加内联条，扫读更快',
    '· 底部达标定性 = prof.gc_zero 逐字「（零分配 ✔）」；数值只在 KPI 行',
  ], { gap: 26 });

  // 细节
  const DY = 1540 + 420 + 62;
  heading(M, DY, '6 · 细节（2×）', '级别 chip / 日志行 / KPI 块');
  G(M, DY + 44, () => {
    const chip2 = (x, label, count, on, color) => {
      const wd = tw(label, 26) + tw(String(count), 26) + 52;
      rect(x, 0, wd, 48, { fill: on ? T.accentDim : T.bgMid, r: 6 });
      text(x + 20, 34, label, { size: 26, fill: on ? T.textBright : T.textDim });
      text(x + wd - 20, 34, String(count), { size: 26, fill: color, anchor: 'end' });
    };
    chip2(0, '全部', 128, true, T.textBright);
    chip2(220, '警告', 3, false, T.warn);
    chip2(440, '错误', 1, false, T.error);
  });
  text(M, DY + 116, '级别 chip：24px 高 / 3px 圆角；计数与标签同尺寸，计数着色', { size: 13, fill: T.pageDim });
  G(M + 640, DY + 44, () => {
    rect(0, 0, 640, 48, { fill: T.bgHover, r: 6 });
    text(12, 32, '12:04:41', { size: 26, fill: T.textDim });
    icon('err', 128, 8, 32, T.error, 1.4);
    // 正文起点 176→168、与链接间距 24→8：修 2× 日志行链接溢出卡右缘 ~16px（O4）
    text(168, 32, 'NullReference', { size: 26, fill: T.link });
    text(168 + tw('NullReference', 26), 32, 'Exception', { size: 26, fill: T.error });
    const lx = 168 + tw('NullReferenceException', 26) + 8;
    text(lx, 32, 'Hero.cs:42', { size: 26, fill: T.accent });
    line(lx, 42, lx + tw('Hero.cs:42', 26), 42, { stroke: T.accent, sw: 2, op: 0.6 });
  });
  text(M + 640, DY + 116, '日志行：时间 13 / 图标 16 / 正文 16；命中段高亮；跳转入口 = 行内 accent 链接（单一）', { size: 13, fill: T.pageDim });
  return sheet(PAGE, DY + 190, out(), 'Lemon 控制台与性能分析器重设计原型');
}

// ============================================================ 7 · AnimController ====
let rcSeq = 0;
// 圆角裁剪：让画布等方角内容不溢出卡片的圆角
function roundedClip(w, h, r, fn) {
  const id = `rc${++rcSeq}`;
  raw(`<clipPath id="${id}"><path d="M0 ${r}V${h - r}Q0 ${h} ${r} ${h}H${w - r}Q${w} ${h} ${w} ${h - r}V${r}Q${w} 0 ${w - r} 0H${r}Q0 0 0 ${r}Z"/></clipPath><g clip-path="url(#${id})">`);
  fn();
  raw('</g>');
}
// 文案对照表：现有 → 新 · 依据（宽 680）。返回表格底边 y
function termTable(x, y, rows) {
  rect(x, y - 26, 680, 24, { fill: T.tableHead, r: 3 });
  text(x + 10, y - 9, '现有', { size: 13, fill: T.textDim });
  text(x + 210, y - 9, '新', { size: 13, fill: T.textDim });
  text(x + 470, y - 9, '依据', { size: 13, fill: T.textDim });
  rows.forEach(([a, b, why], i) => {
    const yy = y + 16 + i * 24;
    if (i) line(x, yy - 17.5, x + 680, yy - 17.5, { stroke: T.border, op: 0.35 });
    text(x + 10, yy, fit(a, 190, 13), { size: 13, fill: T.pageText });
    text(x + 210, yy, fit(b, 250, 13), { size: 13, fill: T.textBright });
    text(x + 470, yy, fit(why, 190, 13), { size: 13, fill: T.pageDim });
  });
  return y + 16 + rows.length * 24;
}

// 依据 = Unity 官方中文手册原文：State = 状态；Transition = 过渡；Has Exit Time 保留英文；
// Entry / Any State 未查到中文写法（见 ondemand.mjs 文案注释）
const AC_TERMS = [
  ['节点（检查器标题）', '状态', 'Unity 手册：State = 状态'],
  ['出边 / 边 / 新建出边 / 删除边', '过渡 / 新建过渡 / 删除过渡', 'Unity：Transition = 过渡'],
  ['任意（节点名）', '任意（不变）', '未查到官方中文写法'],
  ['entry（顶栏标签 / 角标）', 'entry（不变）', 'Unity 手册保留英文'],
  ['段末', '段末（不变）', 'Has Exit Time 官方保留英文'],
  ['参数（黑板 ≤8）', '参数 3/8', '去内部术语；上限进悬停提示'],
  ['终态 / 求值序 / 设为入口', '不变', '成熟引擎无对应，沿用现有'],
  ['画布提示长句（9 项操作）', '精简为 4 项（见画布左下）', '其余进右键菜单与悬停提示'],
  ['检查器操作提示三行', '点选状态 → 名称与过渡 等', '精简解释'],
  ['Play 只读横幅（含快照说明）', 'Play 进行中：面板只读，改动下一局生效', '精简解释'],
];

function animControllerSheet() {
  reset();
  const ac = L.ac, W1 = 1040, bx = M + W1 + 24;
  pageTitle(M, 52, '动画状态机 · 重设计原型',
    'AnimController · 按需浮动窗口（不进默认停靠）· 左画布 + 右检查器 · 样式沿用统一设计系统，内容按引擎现状',
    ['浮动窗口', '三态检查器', '直线边', '编辑期告警'], 1360);

  // 1 · 主窗口
  heading(M, 112, '1 · 主窗口（1040×680 · 浮动）', '选中状态 run；「任意」节点在左，五个状态在右；顶栏下方是编辑期告警（引擎真实文案）');
  G(M, 150, () => acWindow(W1, 680, {
    sel: 'run', hover: 'attack', insp: 'state', name: 'hero', entry: 'idle', dirty: true,
    warns: [ac.warnReach, ac.warnExitLoop],
    outs: [{ to: 'idle', summary: 'speed<0.1' }, { to: 'attack', summary: 'attack' }],
  }));
  bullets(bx, 170, [
    { h: '保留' },
    '· 名称 / entry / 保存',
    '· 编辑期告警',
    '· 节点拖动、平移缩放',
    '· 直线边，箭头在中点',
    '· 检查器三态',
    '· 本地撤销、Del 删除',
    { h: '变化' },
    '· 入口 / 终态标记更醒目',
    '· 边标签加底、不重叠',
    '· 告警压缩为 13px',
    '· 画布角标显示缩放',
    '· 画布提示精简',
  ], { gap: 24 });

  // 2 · 检查器的另外两种选择
  const y2 = 150 + 680 + 64, IH = 440, CW = 384, IW = 422;
  heading(M, y2, '2 · 检查器的另外两种选择', '左：选中一条过渡（画布局部 + 过渡检查器）　右：未选中（参数表，默认折叠，此处展开）');
  G(M, y2 + 48, () => {
    rect(0, 0, CW + 8 + IW, IH, { fill: T.bgDeep, r: 4 });
    roundedClip(CW + 8 + IW, IH, 4, () => {
      acCanvas(CW, IH, { gx: -200, selEdge: 'c', hint: false });
      G(CW + 8, 0, () => acInspector(IW, IH, { insp: 'edge', conds: [{ param: 'attack', kind: 'trigger' }] }));
    });
    rect(0, 0, CW + 8 + IW, IH, { r: 4, stroke: T.border });
  });
  G(M + CW + 8 + IW + 32, y2 + 48, () => {
    rect(0, 0, IW, IH, { fill: T.bgDeep, r: 4 });
    acInspector(IW, IH, { insp: 'params', paramsOpen: true });
    rect(0, 0, IW, IH, { r: 4, stroke: T.border });
  });
  panelLabel(M, y2 + 48 + IH + 28, '选中过渡：条件与求值序', '目标下拉与「段末」同行；条件行 = 参数 / 算子 / 值');
  panelLabel(M + CW + 8 + IW + 32, y2 + 48 + IH + 28, '未选中：参数表', 'float 带默认值；bool / trigger 无默认值；上限 8 个');

  // 3 · 右键菜单与弹窗
  const y3 = y2 + 48 + IH + 84, CW3 = 312, CH3 = 250, cy3 = y3 + 48;
  heading(M, y3, '3 · 右键菜单与弹窗', '状态 / 任意节点 / 画布空白三种右键；双击状态改名；从边缘圆点拖线建过渡');
  const card = (x, fn) => G(x, cy3, () => {
    rect(0, 0, CW3, CH3, { fill: T.bgDeep, r: 4 });
    roundedClip(CW3, CH3, 4, fn);
    rect(0, 0, CW3, CH3, { r: 4, stroke: T.border });
  });
  card(M, () => {
    canvasGrid(CW3, CH3);
    acNode(24, 24, 'hurt', { sel: true });
    menu(46, 72, [
      { label: ac.ctxSetEntry, icon: 'entry' },
      { label: ac.ctxTerminal, icon: 'stop', checked: true },
      { label: ac.ctxNewEdge, icon: 'transition' },
      '-',
      { label: ac.ctxDeleteState, icon: 'trash', danger: true },
    ], 262);
  });
  card(M + 336, () => {
    canvasGrid(CW3, CH3);
    acAnyNode(96, 28, {});
    menu(8, 86, [
      { label: ac.ctxNewEdge, icon: 'transition' },
      { label: ac.ctxDeleteAny, icon: 'trash', danger: true },
    ], 296);
  });
  card(M + 672, () => {
    canvasGrid(CW3, CH3);
    menu(16, 14, [{ label: ac.ctxNewState, icon: 'plus' }], 190);
    rect(19, 101, 280, 84, { fill: '#000000', op: 0.35, r: 4 });
    rect(16, 98, 280, 84, { fill: T.menuBg, r: 3, stroke: T.border });
    text(28, 122, ac.renameTitle, { size: 16, fill: T.textBright });
    field(28, 134, 256, 'run', { h: 26, focused: true });
  });
  card(M + 1008, () => acCanvas(CW3, CH3, {
    k: 0.75, gx: -130, gy: -20, drag: { from: 'run', at: [460, 130], to: 'attack' }, dragHint: true, hint: false, zoom: false,
  }));
  panelLabel(M, cy3 + CH3 + 24, '状态右键', '入口可设；终态为勾选项');
  panelLabel(M + 336, cy3 + CH3 + 24, '任意节点右键', '「删除」= 清空全部全局过渡，节点本体保留');
  panelLabel(M + 672, cy3 + CH3 + 24, '画布空白右键 · 双击改名', '新状态落在右键处');
  panelLabel(M + 1008, cy3 + CH3 + 24, '拖线建过渡', '从边缘圆点拖出；松开落在目标节点上');

  // 4 · Play 只读
  const y4 = cy3 + CH3 + 76, H4 = 520;
  heading(M, y4, '4 · Play 只读', '只读横幅（蓝色，M4.7 D3）；当前状态高亮；检查器禁用；画布仍可平移缩放');
  G(M, y4 + 48, () => acWindow(W1, H4, { play: true, insp: 'params', paramsOpen: true, playState: 'run', zoom: '80%', k: 0.8, gx: 58, gy: 4 }));
  bullets(bx, y4 + 68, [
    { h: '保留' },
    '· 快照语义：改动不落盘',
    '· 画布可平移缩放适配',
    '· 当前状态高亮',
    { h: '变化' },
    '· 只读横幅改蓝色',
    '· 检查器整体禁用态',
    '· 横幅文案精简',
  ], { gap: 24 });
  G(M, y4 + 48 + H4 + 22, () => banner(560, 'error', ac.hotBanner));
  panelLabel(M, y4 + 48 + H4 + 62, 'Play 中磁盘改档：横幅下方追加一条红色提示', '');

  // 5 · 非编辑态与窄窗
  const y5 = y4 + 48 + H4 + 110, CW5 = 312, CH5 = 300, cy5 = y5 + 48;
  heading(M, y5, '5 · 非编辑态与窄窗', '未打开 / 新建表单（含错误行）/ 坏档 / 窗口可用宽 < 640 时画布与检查器上下堆叠（示意）');
  G(M, cy5, () => acWindow(CW5, CH5, { mode: 'empty' }));
  G(M + 336, cy5, () => acWindow(CW5, CH5, { mode: 'create', createErr: true }));
  G(M + 672, cy5, () => acWindow(CW5, CH5, { mode: 'broken' }));
  G(M + 1008, cy5, () => acWindow(CW5, CH5, { sel: 'run', insp: 'state', k: 0.4, gx: 26, gy: 8, zoom: '40%', outs: [{ to: 'idle', summary: 'speed<0.1' }] }));
  panelLabel(M, cy5 + CH5 + 24, '未打开', '「新建状态机…」进入表单');
  panelLabel(M + 336, cy5 + CH5 + 24, '新建', '落 Assets/Controllers/；起步档 = 单状态 Idle');
  panelLabel(M + 672, cy5 + CH5 + 24, '坏档', '红字只读；外部修复后重扫');
  panelLabel(M + 1008, cy5 + CH5 + 24, '窄窗（示意）', '上下堆叠：画布占 55% 高');

  // 6 · 细节（1.5×）
  const y6 = cy5 + CH5 + 76, DH = 500, dy6 = y6 + 48;
  heading(M, y6, '6 · 细节（1.5×）', '状态节点的六种态；任意节点与四向拖线把手；过渡线的三种形态');
  G(M, dy6, () => {
    rect(0, 0, 640, DH, { fill: T.canvas, r: 4 });
    roundedClip(640, DH, 4, () => {
      canvasGrid(640, DH, 1.5);
      [['run', {}, '常态'], ['run', { sel: true }, '选中'], ['idle', { entry: true }, '入口（entry）'],
       ['dead', { terminal: true }, '终态'], ['jump', { dim: true }, '不可达（灰化）'], ['run', { play: true }, 'Play 当前态']]
        .forEach(([nm, st, lb], i) => {
          const x = i % 2 ? 344 : 56, y = 54 + Math.floor(i / 2) * 146;
          acNode(x, y, nm, { ...st, k: 1.5 });
          text(x + 120, y + 84 + 26, lb, { size: 13, fill: T.pageDim, anchor: 'middle' });
        });
    });
    rect(0, 0, 640, DH, { r: 4, stroke: T.border });
  });
  G(M + 680, dy6, () => {
    rect(0, 0, 640, DH, { fill: T.canvas, r: 4 });
    roundedClip(640, DH, 4, () => {
      canvasGrid(640, DH);
      acAnyNode(24, 24, { handles: true });
      acNode(24, 100, 'run', { handles: true });
      text(160, 96, '把手 = 各边中点，半径 5；悬停时出现，拖出即建过渡', { size: 13, fill: T.pageDim });
      const ra = { x: 24, y: 190, w: 160, h: 56 }, rb = { x: 456, y: 190, w: 160, h: 56 };
      acEdgeBetween(ra, rb, { label: 'speed>0.1' });
      text(200, 262, '常态：灰 1.5px · 箭头 9px 在线段中点 · 标签在中点右上', { size: 13, fill: T.pageDim });
      acEdgeBetween({ ...ra, y: 268 }, { ...rb, y: 268 }, { label: 'attack', sel: true });
      text(200, 340, '选中：强调色 2.5px · 箭头 11px', { size: 13, fill: T.pageDim });
      const pa = { ...ra, y: 366 }, pb = { ...rb, y: 366 };
      acEdgeBetween(pa, pb, { label: 'speed>0.1', lat: 10, ly: 36 });
      acEdgeBetween(pb, pa, { label: 'speed<0.1', lat: 10 });
      text(200, 462, '双向过渡：平行双线各偏一侧 10px · 标签上下错开（现为重叠）', { size: 13, fill: T.pageDim });
    });
    rect(0, 0, 640, DH, { r: 4, stroke: T.border });
  });

  // 7 · 差异与文案
  const y7 = dy6 + DH + 56;
  heading(M, y7, '7 · 与当前实现的差异 · 文案对照', '行为与数据零改动；文案照 Unity 官方中文手册，没有对应的沿用现有');
  bullets(M, y7 + 58, [
    { h: '保留' },
    '· 图管结构 + 检查器管细节',
    '· 任意节点 / 终态 / 入口语义',
    '· 直线边、拖线建边、Del、本地撤销',
    '· 编辑期告警与保存门禁',
    '· 空态新建、坏档只读、窄窗堆叠',
  ], { gap: 26 });
  bullets(M + 310, y7 + 58, [
    { h: '变化' },
    '· 入口 / 终态标记改强调色',
    '· 边标签加底、双向错开',
    '· 画布加点阵底与缩放角标',
    '· 告警与提示行 13px',
    '· 窗口标题栏沿用统一样式',
  ], { gap: 26 });
  const yEnd = termTable(M + 620, y7 + 70, AC_TERMS);
  return sheet(PAGE, Math.max(yEnd, y7 + 58 + 6 * 26) + 56, out(), 'Lemon 动画状态机面板重设计原型');
}

// ============================================================ 8 · Package ====
// 依据 = Unity 官方中文手册 Build Settings 页：正文「Build 将应用程序构建到播放器中」；
// 按钮 Build、窗口名 Build Settings、Scenes In Build、Switch Platform 均保留英文
const PKG_TERMS = [
  ['打包（面板名 / 文件菜单项）', '构建', 'Build 译作构建，待你确认'],
  ['开始打包（Windows）', '开始构建', '同上；括号冗余'],
  ['打包中…（VM 构建，日志见下方）', '构建中…', '精简解释'],
  ['完成——产物已落输出目录', '完成 · 产物已输出到输出目录', '精简'],
  ['已取消（VM 侧已在跑的段…）', '已取消', '解释进悬停提示'],
  ['前置：', '前置检查', '补成完整词'],
  ['MISSING', '缺失', '界面语言统一为中文'],
  ['（暂无输出——点「开始打包」…）', '暂无输出 · 点击「开始构建」后显示日志', '精简'],
];

function packageSheet() {
  reset();
  const pk = L.pkg, PW = 640, allOk = PKG_PROBE.map((it) => ({ ...it, ok: true }));
  pageTitle(M, 52, '构建 · 重设计原型',
    'Package 面板（原名「打包」）· 按需浮动窗口（文件菜单打开）· 状态行 / 产物形态与输出目录 / 前置检查 / 流式日志 · 内容按引擎现状',
    ['浮动窗口', '五种运行状态', '前置检查', '流式日志'], 1360);

  // 1 · 两个主状态
  heading(M, 112, '1 · 两个主状态（640×560 · 浮动）', '左：就绪（打开面板即自动跑一次前置探测）　右：构建中（参数锁定、可取消，日志流式追加、恒滚尾）');
  G(M, 150, () => pkgWindow(PW, 560, { state: 'idle', log: PKG_LOG.ready }));
  G(M + PW + 32, 150, () => pkgWindow(PW, 560, { state: 'running', log: PKG_LOG.running, probe: allOk }));
  panelLabel(M, 728, '就绪：参数可改；前置探测里缺 makensis 标红', '日志样本取自 tools/package-win.sh 的真实输出行');
  panelLabel(M + PW + 32, 728, '构建中：参数面禁用；阶段行用强调色', 'RESULT 行是唯一结论行：绿 = 成功，红 = 失败');

  // 2 · 其余状态
  const y2 = 150 + 560 + 104, sw = 640, sh = 372, sy = y2 + 48;
  heading(M, y2, '2 · 其余状态', '完成 / 失败 / 已取消 / 未打开项目（参数面禁用，提示在开始按钮同行）');
  G(M, sy, () => pkgWindow(sw, sh, { state: 'done', log: PKG_LOG.done, probe: allOk }));
  G(M + sw + 32, sy, () => pkgWindow(sw, sh, { state: 'fail', log: PKG_LOG.fail, probe: allOk }));
  panelLabel(M, sy + sh + 26, '完成：RESULT 行为绿', '产物落在输出目录');
  panelLabel(M + sw + 32, sy + sh + 26, '失败：RESULT 行为红', '状态行带退出码');
  const sy2 = sy + sh + 78;
  G(M, sy2, () => pkgWindow(sw, sh, { state: 'cancelled', log: PKG_LOG.cancelled, probe: allOk }));
  G(M + sw + 32, sy2, () => pkgWindow(sw, sh, { state: 'idle', noProject: true, log: [], probe: [] }));
  panelLabel(M, sy2 + sh + 26, '已取消', '运行器追加一行取消说明');
  panelLabel(M + sw + 32, sy2 + sh + 26, '未打开项目', '参数面禁用；无探测输出时不显示前置检查');

  // 3 · 细节（2×）
  const y3 = sy2 + sh + 110, KH = 384;
  heading(M, y3, '3 · 细节（2×）', '前置探测标签与四类日志行');
  G(M, y3 + 48, () => {
    rect(0, 0, 1320, KH, { fill: T.bgDeep, r: 4, stroke: T.border });
    text(24, 34, '前置探测：绿点 = 就绪；红点 + 红字 = 缺失', { size: 13, fill: T.pageDim });
    let x = 24;
    for (const it of PKG_PROBE) x += pkgChip(x, 48, it, 2) + 12;
    text(24, 158, '日志行：运行器 / 阶段 = 强调色；探测输出 = 灰；RESULT = 底色 + 左条', { size: 13, fill: T.pageDim });
    pkgLogLine(24, 172, 1272, PKG_LOG.ready[0], 2);
    pkgLogLine(24, 220, 1272, ['stage', '== [stage:build] OK (128s 累计)'], 2);
    pkgLogLine(24, 268, 1272, ['out', 'probe: prlctl=OK vm(Windows 11)=OK packager=OK makensis=OK'], 2);
    pkgLogLine(24, 316, 1272, PKG_LOG.fail.at(-1), 2);
  });

  // 4 · 差异与文案
  const y4 = y3 + 48 + KH + 56;
  heading(M, y4, '4 · 与当前实现的差异 · 文案对照', '行为零改动：参数收集 → PackageRunner → 流式日志；文案照 Unity 官方中文手册，没有对应的沿用现有');
  bullets(M, y4 + 58, [
    { h: '保留' },
    '· 两种产物形态（至少留一个）',
    '· 输出目录与内置目录选择器',
    '· 运行中禁改参数、可取消',
    '· 前置探测与门禁同源',
    '· RESULT 单一结论行、恒滚尾',
    '· 未开项目 / Play 中禁开',
  ], { gap: 26 });
  bullets(M + 310, y4 + 58, [
    { h: '变化' },
    '· 状态行改为带图标的状态条',
    '· 两个产物复选并作一行',
    '· 探测结果改为标签（原为着色文本）',
    '· 标签列出全部探测项（现为最后一条）',
    '· RESULT 行加底色与左条',
    '· 日志区独立底色与边框',
    '· 窗口标题栏沿用统一样式',
  ], { gap: 26 });
  const yEnd = termTable(M + 620, y4 + 70, PKG_TERMS);
  return sheet(PAGE, Math.max(yEnd, y4 + 58 + 8 * 26) + 56, out(), 'Lemon 构建面板（原「打包」）重设计原型');
}

// ---------------- 输出 ----------------
writeFileSync(join(here, 'prototype-shell.svg'), shellSheet());
writeFileSync(join(here, 'prototype-hierarchy.svg'), hierarchySheet());
writeFileSync(join(here, 'prototype-inspector.svg'), inspectorSheet());
writeFileSync(join(here, 'prototype-viewport.svg'), viewportSheet());
writeFileSync(join(here, 'prototype-diagnostics.svg'), diagnosticsSheet());
writeFileSync(join(here, 'prototype-animation.svg'), animationSheet());
writeFileSync(join(here, 'prototype-animcontroller.svg'), animControllerSheet());
writeFileSync(join(here, 'prototype-package.svg'), packageSheet());
console.log('ok: prototype-shell.svg · prototype-hierarchy.svg · prototype-inspector.svg · prototype-viewport.svg · prototype-diagnostics.svg · prototype-animation.svg · prototype-animcontroller.svg · prototype-package.svg');
