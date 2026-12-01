// Lemon 编辑器 · 面板绘制（设计稿）
// 全部按真实 16px 主字号 / 24px 行高绘制；坐标均为面板主体局部坐标。
import {
  T, S, G, raw, rect, circle, line, text, tw, fit, path, icon, caret,
  button, iconBtn, field, numField, check, chip, menu, scrollThumb, emptyState,
  pixel, PIX, clipped, playBanner,
} from './ui.mjs';

let gradSeq = 0;
const ENT = {
  group: { glyph: 'box', tint: T.textDim },
  prefab: { glyph: 'prefab', tint: T.accent },
  sprite: { glyph: 'image', tint: T.accent },
  light: { glyph: 'sun', tint: T.warn },
  camera: { glyph: 'camera', tint: T.textDim },
  ui: { glyph: 'ui', tint: '#9D88E6' },
  tile: { glyph: 'tileset', tint: '#5CCDC4' },
  script: { glyph: 'script', tint: T.ok },
  audio: { glyph: 'audio', tint: '#5CCDC4' },
};

// ============================================================ Hierarchy ====
function sceneHeader(w, y, name, count, o = {}) {
  rect(8, y, w - 16, 26, { fill: T.tableHead, r: 3 });
  icon(o.open === false ? 'chevR' : 'chevD', 12, y + 5, 16, T.textDim, 1.5);
  icon('scene', 30, y + 5, 16, T.accent, 1.4);
  text(52, y + 18, fit(name, w - 140, 16), { fill: o.dim ? T.textDim : T.text });
  text(w - 12, y + 18, String(count), { size: 13, fill: T.textDim, anchor: 'end' });
  if (o.dirty) circle(w - 24 - tw(String(count), 13), y + 13, 3, { fill: T.warn });
  if (o.badge) {
    const bw = tw(o.badge, 13) + 14;
    rect(w - 12 - tw(String(count), 13) - 16 - bw, y + 5, bw, 16, { fill: T.accentDim, r: 8 });
    text(w - 12 - tw(String(count), 13) - 16 - bw + 7, y + 16, o.badge, { size: 13, fill: T.textBright });
  }
}
function groupHeader(w, y, name, count, o = {}) {
  rect(8, y, w - 16, 26, { fill: '#232326', r: 3 });
  icon('chevD', 12, y + 5, 16, T.textDim, 1.5);
  icon(o.play ? 'game' : 'scene', 30, y + 5, 16, o.play ? T.accent : T.textDim, 1.4);
  text(52, y + 18, fit(name, w - 52 - (o.badge ? 92 : 48), 16), { fill: o.play ? T.textBright : T.text });
  if (o.badge) {
    const bw = tw(o.badge, 13) + 14;
    rect(w - 80, y + 5, bw, 16, { fill: T.accentDim, r: 8 });
    text(w - 80 + 7, y + 16, o.badge, { size: 13, fill: T.textBright });
  }
  text(w - 12, y + 18, String(count), { size: 13, fill: T.textDim, anchor: 'end' });
}
// Play 态组头（HierarchyPanel drawGroup）：引擎为纯文本组名 + 分隔线，文案自带计数
//（「Grass（根 41）」/「DontDestroyOnLoad（跨场幸存）」）；活动场 accent 着色。
// 组名取引擎全文后右侧不放重复计数，长组名（DDOL）不再塞图标。
function playGroupHeader(w, y, name, o = {}) {
  rect(8, y, w - 16, 26, { fill: '#232326', r: 3 });
  text(16, y + 18, name, { size: 16, fill: o.accent ? T.accent : T.text, op: o.accent ? 1 : 0.72 });
}
function entityRow(w, y, r) {
  if (r.sel) {
    rect(4, y, w - 8, 24, { fill: T.selRow, r: 3 });
    if (r.primary) rect(4, y, 2, 24, { fill: T.accent, r: 1 });
  } else if (r.hover) {
    rect(4, y, w - 8, 24, { fill: T.bgHover, r: 3 });
  }
  const indent = 12 + r.l * 14;
  if (r.open !== undefined) icon(r.open ? 'chevD' : 'chevR', indent, y + 4, 16, T.textDim, 1.5);
  const ic = ENT[r.kind] ?? ENT.group;
  icon(ic.glyph, indent + 18, y + 4, 16, r.dim ? T.textDim : ic.tint, 1.4, r.dim ? 0.5 : 1);
  const nx = indent + 40;
  const nameCol = r.sel ? T.textBright : (r.dim ? T.textDim : T.text);
  const maxName = w - 8 - nx - (r.hover ? 58 : (r.badge ? 58 : 10));
  if (r.rename) {
    field(nx - 4, y + 1, 150, r.name, { h: 22, size: 16, focused: true, fill: T.bgDeep });
  } else if (r.match) {
    text(nx, y + 17, r.match, { size: 16, fill: T.accent });
    text(nx + tw(r.match, 16), y + 17, r.name.slice(r.match.length), { size: 16, fill: T.textBright });
  } else {
    text(nx, y + 17, fit(r.name, maxName, 16), { size: 16, fill: nameCol });
  }
  // 行尾徽标（HierarchyPanel 批⑩：DDOL 行尾右对齐小徽——prefab 标识只在类型图标上，
  // 不再名称后加第二个 prefab 链标 = 评审「双重 prefab 标识」）
  if (r.badge) {
    const bw = tw(r.badge, 13) + 14;
    rect(w - 10 - bw, y + 4, bw, 16, { fill: T.accentDim, r: 8 });
    text(w - 10 - bw + 7, y + 16, r.badge, { size: 13, fill: T.textBright });
  }
  if (r.hover) {
    icon('plus', w - 48, y + 4, 16, T.textDim, 1.5);
    icon('more', w - 26, y + 4, 16, T.text, 1.5);
  }
}
// M12 批⑤ 层行（DrawLayerRow）：名称居左；行尾 眼睛→锁 图标 + 活动徽（徽在图标左侧）；
// 停用层名称与眼睛灰显，锁定锁图标用警告黄
function layerRow(w, y, r) {
  if (r.sel) {
    rect(4, y, w - 8, 24, { fill: T.selRow, r: 3 });
    rect(4, y, 2, 24, { fill: T.accent, r: 1 });
  }
  text(24, y + 17, fit(r.name, w - 24 - 92, 16), { size: 16, fill: r.enabled === false ? T.textDim : T.text });
  if (r.active) {
    const bw = tw('活动', 13) + 12;
    rect(w - 72 - bw, y + 4, bw, 16, { fill: T.accent, op: 0.22, r: 3 });
    text(w - 72 - bw + 6, y + 16, '活动', { size: 13, fill: T.accent });
  }
  icon(r.enabled === false ? 'eyeOff' : 'eye', w - 52, y + 4, 16, r.enabled === false ? T.textDim : T.text, 1.4);
  icon(r.locked ? 'lock' : 'lockOpen', w - 28, y + 4, 16, r.locked ? T.warn : T.textDim, 1.4);
}
// M12 批⑤ 瓦片地图组头（DrawTilemapGroup：TreeNodeEx「瓦片地图（N）」默认展开）；
// 行尾 + 照引擎画（HierarchyPanel.cpp:1021-1030，SmallButton "+" = 新建图层，
// tip = hier.layer_new，Play 中禁用——原型不画 Play 态瓦片组头）
function tilemapGroupHeader(w, y, count) {
  rect(8, y, w - 16, 26, { fill: '#232326', r: 3 });
  icon('chevD', 12, y + 5, 16, T.textDim, 1.5);
  icon('tileset', 30, y + 5, 16, '#5CCDC4', 1.4);
  text(52, y + 18, `瓦片地图（${count}）`, { fill: T.text });
  icon('plus', w - 30, y + 5, 16, T.textDim, 1.5);
}
// 树分段（DrawLayerSeparator「实体」）
function treeSepRow(w, y) {
  text(12, y + 17, '实体', { size: 13, fill: T.textDim });
  line(12 + tw('实体', 13) + 8, y + 12.5, w - 12, y + 12.5, { stroke: T.border, op: 0.6 });
}
function hierarchyHints(w, h, x = 8) {
  line(8, h - 26, w - 8, h - 26);
  text(x, h - 9, 'F2 重命名 · Del 删除 · Ctrl+D 复制', { size: 13, fill: T.textDim });
}
export function hierarchyBody(w, h, o = {}) {
  rect(0, 0, w, h, { fill: T.bgDeep });
  const createW = 54;
  const searchW = w - 16 - createW - 8;
  field(8, 8, searchW, o.query || '搜索实体名…', {
    icon: 'search', hint: !o.query, clear: !!o.query, h: 26, focused: !!o.focused,
  });
  button(w - 8 - createW, 8, '', { w: createW, h: 26, icon: 'plus', caret: true });
  let y = 42;
  if (o.query) {
    text(8, y + 15, o.resultLabel ?? '3 个匹配 · 含子级', { size: 13, fill: T.textDim });
    text(w - 8, y + 15, 'Esc 清除', { size: 13, fill: T.textDim, anchor: 'end' });
    y += 26;
  }
  if (o.empty) {
    emptyState(w / 2, 250, 'tree', '场景为空', '创建第一个实体，或把 Prefab 拖进场景', { action: '创建实体' });
    text(w / 2, 330, '也可以从资源面板拖入 Prefab', { size: 13, fill: T.textDim, anchor: 'middle' });
    hierarchyHints(w, h);
    return;
  }
  if (o.play) {
    // Play 态组序 = HierarchyPanel.cpp:432-441 现状：DDOL 置顶 → 已装载场景（活动 accent）→ 未分组兜底
    playGroupHeader(w, y, 'DontDestroyOnLoad（跨场景保留）'); y += 26;
    for (const r of [
      { l: 1, name: 'GameFlow', kind: 'script', badge: 'DDOL' },
      { l: 1, name: 'Transition', kind: 'ui', badge: 'DDOL' },
      { l: 1, name: 'AudioBus', kind: 'audio', badge: 'DDOL' },
    ]) { entityRow(w, y, r); y += 24; }
    y += 6;
    playGroupHeader(w, y, 'MainMenu（根 12）'); y += 26;
    for (const r of [
      { l: 1, name: 'Player', kind: 'prefab' },
      { l: 1, name: 'UIRoot', kind: 'ui' },
      { l: 1, name: 'SettingsMenu', kind: 'ui' },
    ]) { entityRow(w, y, r); y += 24; }
    y += 6;
    playGroupHeader(w, y, 'Grass（根 41）', { accent: true }); y += 26;
    for (const r of [
      { l: 1, name: 'World', kind: 'group', open: true },
      { l: 2, name: 'Ground', kind: 'tile' },
      { l: 1, name: 'Actors', kind: 'group', open: true },
      { l: 2, name: 'Player', kind: 'prefab', sel: true, primary: true, open: true },
      { l: 3, name: 'Weapon', kind: 'sprite' },
      { l: 3, name: 'Halo', kind: 'light' },
      { l: 2, name: 'Mob_01', kind: 'sprite' },
      { l: 2, name: 'Mob_02', kind: 'sprite' },
      { l: 2, name: 'Turret', kind: 'prefab' },
      { l: 1, name: 'FX', kind: 'group', open: true },
      { l: 2, name: 'Spark', kind: 'sprite' },
      { l: 1, name: 'Spawners', kind: 'group', open: true },
      { l: 2, name: 'Wave_01', kind: 'script' },
      { l: 1, name: 'UI', kind: 'ui' },
      { l: 1, name: 'Systems', kind: 'script' },
    ]) { entityRow(w, y, r); y += 24; }
    y += 6;
    playGroupHeader(w, y, '未分组'); y += 26;
    for (const r of [
      { l: 1, name: 'ScratchWorld', kind: 'group', open: false },
      { l: 1, name: 'DebugProbe', kind: 'script' },
    ]) { entityRow(w, y, r); y += 24; }
    hierarchyHints(w, h);
    return;
  }
  // 编辑态：瓦片地图组（M12 批⑤）→「实体」分隔 → 场景根行 + 实体树
  tilemapGroupHeader(w, y, 3); y += 26;
  for (const r of [
    { l: 1, name: 'Ground', active: true, sel: true },
    { l: 1, name: 'Decor', enabled: false },
    { l: 1, name: 'Walls', locked: true },
  ]) { layerRow(w, y, r); y += 24; }
  treeSepRow(w, y); y += 24;
  sceneHeader(w, y, 'Grass.scene', 41, { dirty: true }); y += 30;
  const rows = o.rows ?? [
    { l: 1, name: 'World', kind: 'group', open: true },
    { l: 2, name: 'Ground', kind: 'tile' },
    { l: 2, name: 'Camera', kind: 'camera' },
    { l: 2, name: 'Lights', kind: 'group', open: true },
    { l: 3, name: 'Torch_01', kind: 'light' },
    { l: 3, name: 'Torch_02', kind: 'light' },
    { l: 1, name: 'Actors', kind: 'group', open: true },
    { l: 2, name: 'Player', kind: 'prefab', open: true, sel: true, primary: true },
    { l: 3, name: 'Weapon', kind: 'sprite' },
    { l: 3, name: 'Halo', kind: 'light' },
    { l: 2, name: 'Mob_01', kind: 'sprite' },
    { l: 2, name: 'Mob_02', kind: 'sprite', hover: true },
    { l: 2, name: 'Mob_03', kind: 'sprite', sel: true },
    { l: 2, name: 'Boss', kind: 'sprite' },
    { l: 2, name: 'Turret', kind: 'prefab' },
    { l: 1, name: 'FX', kind: 'group', open: true },
    { l: 2, name: 'Spark', kind: 'sprite' },
    { l: 1, name: 'Spawners', kind: 'group', open: true },
    { l: 2, name: 'Wave_01', kind: 'script' },
    { l: 2, name: 'Wave_02', kind: 'script' },
    { l: 1, name: 'Props', kind: 'group', open: false },
    { l: 1, name: 'UI', kind: 'ui' },
    { l: 1, name: 'Systems', kind: 'script' },
  ];
  for (const r of rows) {
    entityRow(w, y, r);
    y += 24;
  }
  if (o.menuAt != null) {
    // 实体行右键 = HierarchyPanel node_ctx（InspectorPanel 无关）引擎全集逐字；
    // 快捷键内嵌在键值里（hier.rename_f2 等），不再自拟 hint 列。菜单项不带创建项
    //（创建族只存在于「+ 创建」下拉与空区右键——见层级页「右键菜单全集」区）。
    menu(70, o.menuAt, [
      { label: '重命名', icon: 'pencil', hint: 'F2' },
      { label: '复制', icon: 'copy', hint: 'Ctrl+D' },
      { label: '脱离父级', icon: 'detach' },
      '-',
      { label: '创建 Prefab', icon: 'prefab' },
      '-',
      { label: '删除', icon: 'trash', danger: true, hint: 'Del' },
    ], 232);
  }
  if (o.renameHint) {
    text(8, h - 62, '名称不能为空；回车确认 · Esc 取消', { size: 13, fill: T.textDim });
  }
  hierarchyHints(w, h);
}

// ============================================================ Inspector ====
function compHeader(w, y, name, o = {}) {
  const hh = 28;
  if (o.hover) rect(4, y, w - 8, hh, { fill: T.tableHead, r: 3 });
  icon(o.open ? 'chevD' : 'chevR', 8, y + 6, 16, T.textDim, 1.5);
  icon(o.icon ?? 'box', 28, y + 6, 16, o.tint ?? T.textDim, 1.4);
  text(50, y + 19, name, { size: 16, fill: o.open ? T.textBright : T.text });
  if (o.inline) text(w - (o.more ? 36 : 8), y + 19, o.inline, { size: 13, fill: T.textDim, anchor: 'end' });
  if (o.more) icon('more', w - 28, y + 6, 16, T.textDim, 1.5);
  return hh;
}
function fieldLabel(x, y, label) { text(x, y + 16, label, { size: 13, fill: T.textDim }); }
function vecRow(w, y, label, a, b) {
  fieldLabel(8, y, label);
  numField(76, y, 128, a, { prefix: 'X' });
  numField(212, y, 128, b, { prefix: 'Y' });
}
// 两个短数值字段同行（Health 四字段 / SpriteRenderer 排序对用）
function pairRow(w, y, labelA, a, labelB, b, o = {}) {
  fieldLabel(8, y, labelA);
  numField(76, y, 68, a, o.aDisable ? { disabled: true } : {});
  fieldLabel(156, y, labelB);
  numField(216, y, 68, b, o.bDisable ? { disabled: true } : {});
}
function transformBody(w, y) {
  // 字段面 = 引擎 Transform2D 全集：位置 / 旋转 / 缩放（display.Transform2D.*）。
  // 「像素对齐」不进 Inspector——它是视口开关（D-⑤）
  let cy = y;
  vecRow(w, cy, '位置', '128', '−32'); cy += 30;
  fieldLabel(8, cy, '旋转');
  numField(76, cy, 96, '0', { suffix: '°' });
  cy += 30;
  vecRow(w, cy, '缩放', '1.00', '1.00'); cy += 30;
  return cy - y;
}
function spriteBody(w, y) {
  // 字段面与顺序 = ComponentCatalog kSpriteRenderer 声明序（display.json 逐字）：
  // 精灵 → 颜色 → 图层顺序 → 排序图层 → 按Y排序 → flags → 精灵 Guid。
  // flags 按位拆具名复选框（K6：kSrFlipX/kSrFlipY/kSrEnabled/kSrYSort，数据不动）；
  // 样本勾了按 Y 排序 → 图层顺序灰显（insp.ysort_tip：手填 order 不再生效）；
  // spriteGuid 字段 ED_HIDE → 值列「（内部）」（与引擎 TextDisabled 同）。
  let cy = y;
  fieldLabel(8, cy, '精灵');
  rect(76, cy, w - 84, 32, { fill: T.bgMid, r: 3, stroke: T.border });
  rect(80, cy + 4, 24, 24, { fill: T.canvas, r: 2, stroke: T.border });
  pixel(83, cy + 7, PIX.idle, undefined, 1.5);
  text(112, cy + 21, 'Hero/idle.png', { size: 16, fill: T.text });
  icon('folder', w - 62, cy + 8, 16, T.textDim, 1.5);
  icon('close', w - 34, cy + 8, 16, T.textDim, 1.5);
  cy += 38;
  fieldLabel(8, cy, '颜色');
  rect(76, cy, 24, 24, { fill: '#FFFFFF', r: 3, stroke: T.border });
  field(106, cy, 92, 'FFFFFF', { h: 24 });
  cy += 30;
  pairRow(w, cy, '图层顺序', '0', '排序图层', '0', { aDisable: true });
  cy += 30;
  check(76, cy + 4, '按 Y 排序', true);
  cy += 30;
  check(76, cy + 4, '启用', true);
  check(148, cy + 4, '翻转 X', false);
  check(238, cy + 4, '翻转 Y', false);
  cy += 30;
  fieldLabel(8, cy, '精灵 Guid');
  text(84, cy + 17, '（内部）', { size: 16, fill: T.textDim });
  cy += 30;
  return cy - y;
}
function healthBody(w, y) {
  // 字段面 = 引擎 Health 全集：最大值 / 当前值 / 无敌帧 / 无敌窗口（display.Health.*）
  let cy = y;
  pairRow(w, cy, '最大值', '100', '当前值', '84'); cy += 30;
  pairRow(w, cy, '无敌帧', '0', '无敌窗口', '0.1'); cy += 30;
  return cy - y;
}
function scriptsBody(w, y, o = {}) {
  let cy = y;
  const slot = (i, name, dup) => {
    fieldLabel(8, cy, `槽 ${i + 1}`);
    rect(76, cy, 200, 26, { fill: T.bgMid, r: 3, stroke: dup ? T.warn : T.border });
    text(84, cy + 18, name, { size: 16, fill: T.text });
    caret(258, cy + 13, T.textDim);
    icon('close', w - 32, cy + 5, 16, T.textDim, 1.5);
    if (dup) text(284, cy + 17, '同类型已添加', { size: 13, fill: T.warn });
    cy += 30;
  };
  slot(0, 'HeroController');
  slot(1, 'LaserWeapon');
  // 槽 1 的 manifest 字段表（DrawScriptFieldRow）：未覆盖字段值尾随 (默认) 禁用
  // 标记（insp.script_field_default，引擎 "(%s)" 半角括号），编辑写档后标记消失 = 已覆盖
  fieldLabel(14, cy, 'moveSpeed');
  numField(76, cy, 128, '3.0');
  text(212, cy + 17, '(默认)', { size: 13, fill: T.textDim });
  cy += 30;
  fieldLabel(14, cy, 'dashSpeed');
  numField(76, cy, 128, '8.5');
  cy += 30;
  button(76, cy, '添加脚本', { icon: 'plus', h: 24, size: 16, padX: 8 });
  text(178, cy + 17, '8 槽 · 同类型唯一', { size: 13, fill: T.textDim });
  // 「添加脚本」弹层现状（InspectorPanel add_script popup）：首项 = 新建脚本…
  //（insp.new_script），分隔后为类型表，已挂类型置灰并带 insp.script_attached
  // 前缀（zh「已挂 」/ en "attached "，同类型唯一）。
  // 弹层向上打开覆盖槽位行（真实弹层语义），不占正文流高度
  if (o.scriptMenu) {
    const items = [
      { label: '新建脚本…', icon: 'plus', hl: true },
      '-',
      { label: '已挂 HeroController', icon: 'script', disabled: true },
      { label: 'LaserWeapon', icon: 'script' },
    ];
    const mh = 14 + items.reduce((a, it) => a + (it === '-' ? 9 : 26), 0);
    menu(76, cy - mh - 6, items, 220);
  }
  cy += 30;
  return cy - y;
}
function addComponentBar(w, h) {
  line(8, h - 40, w - 8, h - 40);
  button(8, h - 32, '添加组件', { icon: 'plus', w: w - 16, h: 26, fill: T.bgMid });
}
function selectionHeader(w, y, o) {
  const iconName = o.prefab ? 'prefab' : 'image';
  icon(iconName, 8, y + 10, 24, T.accent, 1.3);
  if (o.multi) {
    text(42, y + 24, `${o.multi} 个实体`, { size: 16, fill: T.textBright });
    text(42, y + 44, `编辑主选中：${o.name}`, { size: 13, fill: T.textDim });
    let cx = 8;
    (o.chips ?? []).forEach((c, i) => {
      const wd = tw(c, 13) + 18;
      rect(cx, y + 54, wd, 22, { fill: i === 0 ? T.accentDim : T.bgMid, r: 11, stroke: i === 0 ? T.accent : T.border });
      text(cx + 9, y + 54 + 15, c, { size: 13, fill: i === 0 ? T.textBright : T.text });
      cx += wd + 6;
    });
    return 84;
  }
  text(42, y + 24, o.name ?? 'Player', { size: 16, fill: T.textBright });
  icon('pencil', 42 + tw(o.name ?? 'Player', 16) + 8, y + 12, 14, T.textDim, 1.4);
  text(42, y + 44, `id 1024 · guid 8f3a…c21`, { size: 13, fill: T.textDim });
  return 54;
}
function prefabBand(w, y, o = {}) {
  rect(8, y, w - 16, 28, { fill: T.tableHead, r: 3 });
  icon('prefab', 16, y + 6, 16, o.missing ? T.error : T.accent, 1.3);
  text(38, y + 19, o.missing ? 'hero.prefab（缺失）' : 'hero.prefab', {
    size: 16, fill: o.missing ? T.error : T.accent,
  });
  if (!o.missing) {
    // 三动作右对齐排布（Unpack 比 Break 宽——端锚 + 名义 16px 间距：tw() 低估 Chrome
    // 实际渲染 ~8px，名义 8px 会贴死（2026-11-29 主会话抽检实测），故间距加倍）
    text(w - 12, y + 19, 'Unpack', { size: 13, fill: T.text, anchor: 'end' });
    text(w - 72, y + 19, 'Revert', { size: 13, fill: T.text, anchor: 'end' });
    text(w - 126, y + 19, 'Apply', { size: 13, fill: T.text, anchor: 'end' });
  } else {
    text(w - 12, y + 19, 'Revert 不可用', { size: 13, fill: T.textDim, anchor: 'end' });
  }
}
export function inspectorBody(w, h, o = {}) {
  rect(0, 0, w, h, { fill: T.bgDeep });
  let y = 8;
  // Play 横幅右侧不放「Play World」跳转（用户追认 ⑥：Play World 原型侧全删）
  if (o.play) { playBanner(w, '▶ Play 模式：改动随 Stop 丢弃'); y = 38; }
  if (o.empty) {
    emptyState(w / 2, 180, 'sliders', '未选中实体', '在层级或场景视图中点选');
    text(w / 2, 280, 'Shift 点选多选 · Ctrl 点选加减', { size: 13, fill: T.textDim, anchor: 'middle' });
    return;
  }
  y += selectionHeader(w, y, o);
  if (o.prefab || o.prefabMissing) { prefabBand(w, y, { missing: o.prefabMissing }); y += 32; }
  line(8, y, w - 8, y); y += 6;
  // Transform2D
  const transformHeaderY = y;
  y += compHeader(w, y, 'Transform2D', { open: true, icon: 'move', tint: T.text, ...(o.compMenu ? { more: true } : {}) });
  y += 4 + transformBody(w, y + 2);
  // SpriteRenderer
  y += compHeader(w, y, 'SpriteRenderer', { open: !o.compact, icon: 'image', tint: T.accent, inline: o.compact ? 'Hero/idle.png' : null });
  if (!o.compact) y += 4 + spriteBody(w, y + 2);
  // Health
  y += compHeader(w, y, 'Health', { open: !o.compact, icon: 'box', tint: T.ok, inline: o.compact ? '84 / 100' : null });
  if (!o.compact) y += 4 + healthBody(w, y + 2);
  // 折叠态组件（样本 = 注册表真实组件；Collider2D/ParticleEmitter2D 并不存在，
  // 已换成 Trigger2D / ParticleEmitterRef——ComponentCatalog REGISTER 段）
  if (!o.lean) {
    y += compHeader(w, y, 'Light2D', { open: false, icon: 'sun', tint: T.warn, inline: '点光 · 半径 96' });
    y += compHeader(w, y, 'Animator2D', { open: false, icon: 'game', tint: T.accent, inline: 'hero.ani' });
  }
  if (!o.compact) {
    y += compHeader(w, y, 'Trigger2D', { open: false, icon: 'box', tint: T.textDim, inline: '半径 64' });
    y += compHeader(w, y, 'ParticleEmitterRef', { open: false, icon: 'sun', tint: T.warn, inline: '播放中' });
    y += compHeader(w, y, 'StatusEffects', { open: false, icon: 'box', tint: T.ok, inline: '2 个' });
  }
  // 脚本
  y += compHeader(w, y, '脚本', { open: !!o.scriptsOpen, icon: 'script', tint: T.ok, inline: o.scriptsOpen ? null : '2 个' });
  if (o.scriptsOpen) y += 4 + scriptsBody(w, y + 2, { scriptMenu: o.scriptMenu });
  // 提示
  if (!o.scriptsOpen && y < h - 96) {
    text(8, y + 20, '右键组件头 = 重置 / 全部折叠 / 全部展开', { size: 13, fill: T.textDim });
  }
  addComponentBar(w, h);
  if (o.compMenu) menu(w - 186, transformHeaderY + 30, [
    { label: '重置组件', icon: 'reset' }, '-', { label: '全部折叠', icon: 'chevU' }, { label: '全部展开', icon: 'chevD' },
  ], 186);
  if (o.addCompPopup) {
    // 按组件分类分组折叠：默认收起 + 组名 + 右端「可添加」计数；搜索态跨分类平铺。
    // 跟引擎 add_comp 现状：排除已挂载（meta.hasFn → continue）与受保护组件
    //（Transform2D / Meta / DestroyQueueTag）。样本实体已挂 Transform2D / SpriteRenderer /
    // Health / Light2D / Animator2D / Trigger2D / ParticleEmitterRef / StatusEffects，
    // 故计数与子项均为注册表中未挂的真实组件名。下图展开末组「UI 与音频」示意子项
    // 缩进（高度须落在面板主体内：py = 502 − ph − 40 ≥ 0）；空组不显示（「其他」在
    // 内置目录内恒空，故不画）。
    const groups = [
      ['核心', 1], ['渲染', 2], ['动画', 2], ['AI 与移动', 8], ['战斗', 6],
      ['成长与物品', 5], ['关卡与流程', 2],
      ['UI 与音频', 2, [['AudioSource', 'audio', '#5CCDC4'], ['UIDocument', 'ui', '#9D88E6']]],
    ];
    const pw = 320, rows = groups.reduce((n, g) => n + 1 + (g[2] ? g[2].length : 0), 0);
    const ph = 42 + rows * 26 + 30, px = w - pw - 8, py = h - ph - 40;
    rect(px + 2, py + 3, pw, ph, { fill: '#000000', op: 0.35, r: 4 });
    rect(px, py, pw, ph, { fill: T.menuBg, r: 3, stroke: T.border });
    field(px + 8, py + 8, pw - 16, '搜索组件…', { icon: 'search', h: 26, focused: true });
    let ly = py + 42;
    groups.forEach(([label, n, kids], gi) => {
      if (gi === 0) rect(px + 4, ly, pw - 8, 26, { fill: T.bgHover, r: 3 }); // 组头整行悬停示意
      icon(kids ? 'chevD' : 'chevR', px + 12, ly + 5, 16, T.textDim, 1.5);
      text(px + 36, ly + 18, label, { size: 16, fill: T.text });
      const cnt = String(n);
      text(px + pw - 12 - tw(cnt, 13), ly + 18, cnt, { size: 13, fill: T.textDim });
      ly += 26;
      (kids || []).forEach((it) => {
        icon(it[1], px + 32, ly + 5, 16, it[2], 1.4);
        text(px + 56, ly + 18, it[0], { size: 16, fill: T.text });
        ly += 26;
      });
    });
    line(px + 8, py + ph - 30, px + pw - 8, py + ph - 30);
    text(px + 12, py + ph - 12, '双击添加 · Esc 关闭', { size: 13, fill: T.textDim });
  }
}

// ============================================================ SceneView ====
function gridFill(w, h) {
  rect(0, 0, w, h, { fill: T.canvas });
  for (let x = 0; x < w; x += 32) line(x + 0.5, 0, x + 0.5, h, { stroke: x % 128 === 0 ? T.gridMajor : T.grid, sw: 1 });
  for (let yy = 0; yy < h; yy += 32) line(0, yy + 0.5, w, yy + 0.5, { stroke: yy % 128 === 0 ? T.gridMajor : T.grid, sw: 1 });
}
function groundPatch(x, y, cols, rows, cell = 32) {
  for (let r = 0; r < rows; r++) {
    for (let c = 0; c < cols; c++) {
      const alt = (r * 7 + c * 3) % 5;
      const fill = alt === 0 ? '#2C452C' : alt === 1 ? '#304A2F' : alt === 2 ? '#294129' : alt === 3 ? '#2E472D' : '#2B432B';
      rect(x + c * cell, y + r * cell, cell, cell, { fill });
      rect(x + c * cell + 0.5, y + r * cell + 0.5, cell - 1, cell - 1, { stroke: '#243826', sw: 1 });
      if (alt === 1) { rect(x + c * cell + 8, y + r * cell + 10, 3, 3, { fill: '#3E5F37' }); rect(x + c * cell + 20, y + r * cell + 22, 4, 2, { fill: '#3E5F37' }); }
      if (alt === 3) rect(x + c * cell + 14, y + r * cell + 6, 2, 4, { fill: '#22371F' });
    }
  }
}
function dirtPath(x, y, cols, rows, cell = 32) {
  for (let r = 0; r < rows; r++) {
    for (let c = 0; c < cols; c++) {
      const alt = (r + c) % 3;
      rect(x + c * cell, y + r * cell, cell, cell, { fill: alt === 0 ? '#4A3B2A' : alt === 1 ? '#55442F' : '#4F3E2B' });
      rect(x + c * cell + 0.5, y + r * cell + 0.5, cell - 1, cell - 1, { stroke: '#3D3122', sw: 1 });
      if (alt === 2) rect(x + c * cell + 10, y + r * cell + 18, 4, 2, { fill: '#5E4C35' });
    }
  }
}
function shadow(x, y, rx, ry) {
  raw(`<ellipse cx="${x}" cy="${y}" rx="${rx}" ry="${ry}" fill="#0C0F0A" opacity="0.35"/>`);
}
function halo(x, y, r) {
  const id = `haloG${++gradSeq}`;
  raw(`<defs><radialGradient id="${id}"><stop offset="0" stop-color="#EFC858" stop-opacity="0.20"/><stop offset="0.55" stop-color="#EFC858" stop-opacity="0.06"/><stop offset="1" stop-color="#EFC858" stop-opacity="0"/></radialGradient></defs>`);
  raw(`<circle cx="${x}" cy="${y}" r="${r}" fill="url(#${id})"/>`);
}
function gizmo(cx, cy) {
  const L = 46;
  // X 轴（右）
  line(cx, cy, cx + L, cy, { stroke: '#D96C6C', sw: 2 });
  raw(`<polygon points="${cx + L + 8},${cy} ${cx + L},${cy - 4.5} ${cx + L},${cy + 4.5}" fill="#D96C6C"/>`);
  // Y 轴（上）
  line(cx, cy, cx, cy - L, { stroke: '#6FBF4A', sw: 2 });
  raw(`<polygon points="${cx},${cy - L - 8} ${cx - 4.5},${cy - L} ${cx + 4.5},${cy - L}" fill="#6FBF4A"/>`);
  // 中心 = 空心小方块（评审 P2：10px 实心白块遮挡被选精灵）
  rect(cx - 4, cy - 4, 8, 8, { r: 1, stroke: T.textBright, sw: 1.2 });
}
function selectionBox(x, y, w, h) {
  rect(x, y, w, h, { stroke: T.accent, sw: 1.5 });
  for (const [hx, hy] of [[x, y], [x + w, y], [x, y + h], [x + w, y + h]]) {
    rect(hx - 3, hy - 3, 6, 6, { fill: T.textBright, stroke: T.accent, sw: 1 });
  }
}
function statusPill(w, o = {}) {
  // 内容 = vp.status_fmt 段（缩放 / 中心 / 可见）；Play 态不再加「Play World」段——
  // Play 提示只在引擎实际有的位置（工具栏按钮转 Stop / 状态栏 Play 徽 / 检查器横幅）
  const segs = ['缩放 1.00', 'x −128  y 64', '可见 37'];
  let wd = 16;
  segs.forEach((s) => { wd += tw(s, 13) + 14; });
  rect(8, 8, wd, 24, { fill: '#161618', r: 3, stroke: T.border, op: 0.94 });
  let x = 8 + 8;
  segs.forEach((s, i) => {
    if (i) { text(x, 24, '·', { size: 13, fill: T.textDim }); x += 12; }
    text(x, 24, s, { size: 13, fill: T.text });
    x += tw(s, 13) + 2;
  });
}
function toolPill(w, o = {}) {
  const brush = !!o.brush;
  const nBtn = brush ? 5 : 4;
  // 胶囊宽 = 基线公式 6 + 6*24 + 6*8（工具 4 + 网格/吸附 2 键）；笔刷态 +1 键
  const pw = 6 + (nBtn + 2) * 24 + (nBtn + 2) * 8, ph = 30;
  const x = w - pw - 8, y = 8;
  rect(x, y, pw, ph, { fill: T.bgMid, r: 15, stroke: T.border, op: 0.96 });
  let bx = x + 3;
  // 笔刷态（评审 P2）：「笔刷」为激活位（brush 图标），「移动」不再保持激活
  const tools = brush
    ? [['cursor', false], ['brush', true], ['move', false], ['rotate', false], ['scale', false]]
    : [['cursor', false], ['move', true], ['rotate', false], ['scale', false]];
  tools.forEach(([name, on]) => { iconBtn(bx, y + 3, name, { on, sz: 24 }); bx += 24 + 8; });
  bx -= 4;
  line(bx + 0.5, y + 8, bx + 0.5, y + 22, { stroke: T.border });
  bx += 4;
  iconBtn(bx, y + 3, 'grid', { on: true, sz: 24 }); bx += 24 + 8;
  iconBtn(bx, y + 3, 'magnet', { sz: 24 });
}
export function sceneBody(w, h, o = {}) {
  gridFill(w, h);
  groundPatch(12, 100, 24, 13);
  dirtPath(352, 100, 3, 13);
  // 光晕 + 实体
  halo(404, 268, 110);
  shadow(404, 306, 26, 8); pixel(380, 252, PIX.idle, undefined, 4);
  shadow(556, 292, 20, 6); pixel(538, 268, PIX.slime, undefined, 4);
  shadow(616, 316, 18, 5); pixel(600, 292, PIX.slime, undefined, 4);
  shadow(676, 212, 18, 5); pixel(660, 188, PIX.slime, undefined, 4);
  pixel(288, 300, PIX.coin, undefined, 2);
  pixel(200, 420, PIX.coin, undefined, 2);
  pixel(482, 226, PIX.spark, undefined, 2);
  pixel(300, 236, PIX.dust, undefined, 2);
  // 选中框 + Gizmo
  selectionBox(372, 244, 64, 70);
  gizmo(404, 278);
  // 角标与悬浮
  statusPill(w);
  toolPill(w, { brush: o.brush });
  // 左下迷你轴向
  line(24, h - 34, 24, h - 62, { stroke: '#6FBF4A', sw: 2 });
  raw(`<polygon points="24,${h - 70} 20,${h - 62} 28,${h - 62}" fill="#6FBF4A"/>`);
  line(24, h - 34, 52, h - 34, { stroke: '#D96C6C', sw: 2 });
  raw(`<polygon points="60,${h - 34} 52,${h - 38} 52,${h - 30}" fill="#D96C6C"/>`);
  text(30, h - 18, '世界', { size: 13, fill: T.textDim });
  if (o.brush) {
    const bx = 496, by = 232, cell = 32;
    rect(bx - cell, by - cell, cell * 3, cell * 3, { fill: T.accent, op: 0.10 });
    rect(bx - cell, by - cell, cell * 3, cell * 3, { stroke: T.accent, sw: 1.5 });
    // 笔刷幽灵瓦片（中心格）
    rect(bx, by, cell, cell, { fill: '#4E8C4A', op: 0.45 });
    rect(bx, by, cell, cell, { stroke: T.textBright, sw: 1 });
    icon('brush', bx + 10, by + 8, 18, T.textBright, 1.5);
    // 提示条文案 = tilemap.paint_hint 逐字（panels.json:22）；无「Shift 直线」「右键擦除」
    const label = '左键绘制 · 右键平移';
    const cw = tw(label, 13) + 22;
    rect((w - cw) / 2, h - 48, cw, 26, { fill: '#161618', r: 4, stroke: T.border, op: 0.95 });
    text(w / 2, h - 30, label, { size: 13, fill: T.text, anchor: 'middle' });
  }
}

// ============================================================ GameView ====
function nightGame(w, h) {
  rect(0, 0, w, h, { fill: '#16211A' });
  groundPatch(0, h - 300, Math.ceil(w / 32), 10);
  dirtPath(w * 0.42, h - 300, 2, 10);
  halo(w * 0.34, h * 0.55, 120);
  shadow(w * 0.34, h * 0.66, 26, 8); pixel(w * 0.34 - 24, h * 0.55, PIX.idle, undefined, 4);
  shadow(w * 0.58, h * 0.62, 20, 6); pixel(w * 0.58 - 20, h * 0.52, PIX.slime, undefined, 4);
  shadow(w * 0.68, h * 0.69, 20, 6); pixel(w * 0.68 - 20, h * 0.59, PIX.slime, undefined, 4);
  pixel(w * 0.48, h * 0.48, PIX.spark, undefined, 2);
  // 夜色压暗 + 暗角
  rect(0, 0, w, h, { fill: '#0A1622', op: 0.28 });
  const vid = `vig${++gradSeq}`;
  raw(`<defs><radialGradient id="${vid}" cx="50%" cy="50%" r="72%"><stop offset="0.55" stop-color="#000000" stop-opacity="0"/><stop offset="1" stop-color="#000000" stop-opacity="0.45"/></radialGradient></defs>`);
  rect(0, 0, w, h, { fill: `url(#${vid})` });
  // HUD：血条 / 波次 / 经验（血条下移让开画布左上的 Play 输入路由提示行）
  rect(16, 30, 156, 12, { fill: '#0E0F12', r: 6, stroke: '#000000', sw: 1 });
  rect(17, 31, 132, 10, { fill: '#C94A3F', r: 5 });
  text(180, 41, '84 / 100', { size: 13, fill: T.textBright });
  const wave = 'WAVE 3';
  text(w / 2, 26, wave, { size: 16, fill: T.textBright, anchor: 'middle' });
  rect(w / 2 - 42, 34, 84, 4, { fill: '#0E0F12', r: 2 });
  rect(w / 2 - 42, 34, 52, 4, { fill: T.accent, r: 2 });
  rect(0, h - 8, w, 8, { fill: '#0E0F12' });
  rect(0, h - 8, w * 0.62, 8, { fill: '#4C92D9', r: 0 });
}
function uiPreviewDialog(w, h) {
  const pw = 280, ph = 190;
  const x = (w - pw) / 2, y = (h - ph) / 2;
  rect(x + 2, y + 4, pw, ph, { fill: '#000000', op: 0.45, r: 6 });
  rect(x, y, pw, ph, { fill: '#14161A', r: 6, stroke: '#3C4350' });
  text(x + pw / 2, y + 34, '暂停', { size: 16, fill: T.textBright, anchor: 'middle' });
  const btn = (i, label) => {
    rect(x + 24, y + 54 + i * 40, pw - 48, 30, { fill: '#232A36', r: 4, stroke: '#3C4350' });
    text(x + pw / 2, y + 54 + i * 40 + 20, label, { size: 16, fill: T.text, anchor: 'middle' });
  };
  btn(0, '继续');
  btn(1, '设置');
  btn(2, '退出到主菜单');
}
export function gameBody(w, h, o = {}) {
  rect(0, 0, w, h, { fill: T.bgDeep });
  // 工具条
  field(8, 6, 96, o.aspect ?? '16:9', { h: 26, caret: true });
  text(112, 23, '显示比例', { size: 13, fill: T.textDim });
  text(184, 23, o.res ?? '1280×720', { size: 13, fill: T.textDim });
  const ut = 'Ui 预览';
  const uw = tw(ut, 13) + 30;
  const ux = w - 8 - uw;
  rect(ux, 7, uw, 24, { fill: o.uipreview ? T.accentDim : T.bgMid, r: 3, stroke: o.uipreview ? T.accent : undefined });
  circle(ux + 10, 19, 3.5, { fill: o.uipreview ? T.accent : T.textDim });
  text(ux + 18, 23, ut, { size: 13, fill: o.uipreview ? T.textBright : T.text });
  text(ux - 14, 23, 'Play 时即游戏画面', { size: 13, fill: T.textDim, anchor: 'end' });
  line(0, 36.5, w, 36.5);
  // 画布
  const cw = w, ch = h - 37;
  rect(0, 37, cw, ch, { fill: '#0C0C0E' });
  const ratio = o.aspect === '4:3' ? 4 / 3 : o.aspect === '1:1' ? 1 : 16 / 9;
  let iw = cw, ih = ch;
  if (o.aspect !== '自由') {
    if (iw / ih > ratio) iw = ih * ratio; else ih = iw / ratio;
  }
  const ix = (cw - iw) / 2, iy = 37 + (ch - ih) / 2;
  clipped(ix, iy, iw, ih, () => G(ix, iy, () => nightGame(iw, ih)));
  if (o.uipreview) {
    G(ix, iy, () => uiPreviewDialog(iw, ih));
    const label = 'UI 预览 · 编辑文档';
    const bw = tw(label, 13) + 20;
    const cx = ix + iw - bw - 8;
    rect(cx, iy + 8, bw, 24, { fill: '#161618', r: 3, stroke: T.accent, op: 0.95 });
    text(cx + 10, iy + 24, label, { size: 13, fill: T.accent });
  }
  // Play 态提示 = 引擎实际位置：画布左上 13px 灰字（ViewportPanels.cpp:1279-1281，
  // vp.input_routed / vp.click_to_focus 逐字）；右上角自拟「Play · 运行中」角标已删
  if (o.playing) {
    text(ix + 10, iy + 20, o.unfocused ? '点击聚焦后键鼠进游戏' : '键鼠输入已进入游戏（WASD / 空格）', { size: 13, fill: T.textDim });
  }
  // 画布角标
  const meta = `${o.res ?? '1280×720'} · ${o.aspect ?? '16:9'}`;
  text(ix + iw - 8, iy + ih - 10, meta, { size: 13, fill: T.textDim, anchor: 'end' });
  // 黑边提示（4:3 时）
  if (o.aspect === '4:3') {
    text(ix / 2, iy + ih / 2, 'letterbox', { size: 13, fill: T.textDim, anchor: 'middle' });
    text(ix + iw + ix / 2, iy + ih / 2, 'letterbox', { size: 13, fill: T.textDim, anchor: 'middle' });
  }
}

// ============================================================ Console ====
function levelChip(x, y, label, count, on, countColor) {
  const wd = tw(label, 13) + tw(String(count), 13) + 26;
  rect(x, y, wd, 24, { fill: on ? T.accentDim : T.bgMid, r: 3 });
  text(x + 10, y + 17, label, { size: 13, fill: on ? T.textBright : T.textDim });
  text(x + wd - 10, y + 17, String(count), { size: 13, fill: countColor, anchor: 'end' });
  return wd;
}
function logRow(w, y, r, q) {
  if (r.hover) rect(4, y, w - 8, 24, { fill: T.bgHover, r: 3 });
  text(8, y + 17, r.t, { size: 13, fill: T.textDim });
  const lv = r.level === 'err' ? ['err', T.error] : r.level === 'warn' ? ['warn', T.warn] : ['info', T.textDim];
  icon(lv[0], 64, y + 4, 16, lv[1], 1.4);
  const col = r.level === 'err' ? T.error : r.level === 'warn' ? T.warn : T.text;
  // 搜索态：命中段 accent 高亮（其余按级别色）——过滤 + 高亮 + 计数（页脚 hint）
  if (q) {
    const i = r.msg.indexOf(q);
    if (i >= 0) {
      text(88, y + 17, r.msg.slice(0, i), { fill: col });
      let mx = 88 + tw(r.msg.slice(0, i), 16);
      text(mx, y + 17, q, { size: 16, fill: T.link });
      mx += tw(q, 16);
      text(mx, y + 17, r.msg.slice(i + q.length), { size: 16, fill: col });
    } else text(88, y + 17, r.msg, { fill: col });
  } else text(88, y + 17, r.msg, { fill: col });
  if (r.link) {
    // 跳转入口只有一个 = 行内 accent 链接（评审 P2：时间/链接/「跳转」字样/行尾图标多入口并存）
    const lx = 88 + tw(r.msg, 16) + 10;
    text(lx, y + 17, r.link, { size: 16, fill: T.accent });
    line(lx, y + 20, lx + tw(r.link, 16), y + 20, { stroke: T.accent, sw: 1, op: 0.6 });
  }
  if (r.count) {
    const label = `×${r.count}`;
    const cw = tw(label, 13) + 14;
    const cx = 88 + tw(r.msg, 16) + 8;
    rect(cx, y + 3, cw, 18, { fill: T.popup, r: 9, stroke: T.border });
    text(cx + 7, y + 16, label, { size: 13, fill: T.textDim });
  }
  if (r.source) text(w - 8, y + 17, r.source, { size: 13, fill: r.sourceColor ?? T.textDim, anchor: 'end' });
}
export function consoleBody(w, h, o = {}) {
  rect(0, 0, w, h, { fill: T.bgDeep });
  let x = 8;
  x += levelChip(x, 6, '全部', 128, true, T.textBright) + 6;
  x += levelChip(x, 6, '信息', 124, false, T.textDim) + 6;
  x += levelChip(x, 6, '警告', 3, false, T.warn) + 6;
  x += levelChip(x, 6, '错误', 1, false, T.error) + 10;
  const right = 8 + 26 * 3 + 16;
  const searchW = Math.max(120, w - x - right - 12);
  field(x, 6, searchW, o.query || '搜索日志…', { icon: 'search', hint: !o.query, h: 24, size: 13, focused: !!o.focused });
  let rx = w - 8;
  rx -= 26; iconBtn(rx, 6, 'trash');
  rx -= 26; iconBtn(rx, 6, 'chevD', { on: true });
  rx -= 26; iconBtn(rx, 6, 'merge', { on: o.collapse }); // 「折叠重复」= 合并连续重复行（原漏斗图标）
  line(0, 36.5, w, 36.5);
  const y0 = 38, RH = 24;
  const rows = o.rows ?? [
    { t: '12:04:31', level: 'info', msg: '资源扫描完成：25 个资产，体检红字 0' },
    { t: '12:04:35', level: 'warn', msg: '热重载替换 2 个行为；未释放 0', source: '脚本', sourceColor: T.ok },
    { t: '12:04:41', level: 'err', msg: 'HeroController.cs:42 — NullReferenceException: target is null', link: 'Hero.cs:42' },
    { t: '12:04:42', level: 'warn', msg: 'TargetBoard：忽略无 Health 实体', count: 12 },
    { t: '12:04:45', level: 'info', msg: 'TilePalette 装载 arena.tileset（47 类规则）' },
    { t: '12:04:48', level: 'info', msg: '编辑器布局已保存（默认布局）' },
  ];
  if (o.playDivider) {
    rows.splice(1, 0, { divider: true, t: '12:04:33', msg: '进入 Play' });
  }
  let y = y0;
  clipped(0, y0, w, h - y0, () => {
    for (const r of rows) {
      if (r.divider) {
        circle(14, y + 12, 3, { fill: T.accent });
        const label = `▶ ${r.msg}`;
        text(24, y + 17, label, { size: 13, fill: T.accent });
        const lx = 24 + tw(label, 13) + 12;
        line(lx, y + 12.5, w - 8, y + 12.5, { stroke: T.border });
        y += 26;
        continue;
      }
      logRow(w, y, r, o.query);
      y += RH;
    }
    if (o.emptyAt != null) {
      y = o.emptyAt;
      const label = o.emptyLabel ?? '当前过滤下没有日志';
      text(w / 2, y + 12, label, { size: 16, fill: T.text, anchor: 'middle' });
      text(w / 2, y + 36, o.emptyHint ?? '调整级别筛选或搜索关键字', { size: 13, fill: T.textDim, anchor: 'middle' });
    }
  });
  if (o.hint) text(w - 8, h - 9, o.hint, { size: 13, fill: T.textDim, anchor: 'end' });
  if (o.emptyAt == null) scrollThumb(w - 8, y0 + 2, 70, { trackH: h - y0 - 14, off: h > 260 ? 60 : 0 });
}

// ============================================================ Profiler ====
function kpi(x, y, w, label, value, unit, color = T.textBright) {
  if (x > 20) line(x - 12, y, x - 12, y + 34, { stroke: T.border, op: 0.6 });
  text(x, y + 11, label, { size: 13, fill: T.textDim });
  text(x, y + 32, value, { size: 16, fill: color });
  const vw = tw(value, 16);
  text(x + vw + 6, y + 32, unit, { size: 13, fill: T.textDim });
}
function sparkline(x, y, w, h, pts, color = T.accent) {
  const max = Math.max(...pts) * 1.15;
  let d = `M${x} ${y + h}`;
  pts.forEach((v, i) => { d += ` L${x + (i / (pts.length - 1)) * w} ${y + h - (v / max) * h}`; });
  return d;
}
export function profilerBody(w, h, o = {}) {
  rect(0, 0, w, h, { fill: T.bgDeep });
  // KPI 行
  kpi(8, 8, 0, '帧率', '62', 'FPS', T.ok);
  kpi(190, 8, 0, 'GPU', '4.2', 'ms');
  kpi(340, 8, 0, '托管分配', '0', 'B/帧', T.ok);
  kpi(516, 8, 0, '热重载', '3', '次 · 未回收 0');
  // Play 态来源不再画「Play World」徽——Play 提示只在工具栏 / 状态栏 / 检查器横幅
  line(0, 50.5, w, 50.5);
  // 帧时间曲线
  const px = 8, py = 82, pw = 250, ph = o.tall ? 140 : 92;
  text(px, py - 8, '帧时间 16.1 ms · 峰值 22.4 ms', { size: 13, fill: T.textDim });
  rect(px, py, pw, ph, { fill: T.titleBg, r: 3, stroke: T.border });
  for (let i = 1; i < 4; i++) line(px, py + (ph * i) / 4, px + pw, py + (ph * i) / 4, { stroke: T.border, op: 0.45 });
  const pts = [12, 14, 13, 15, 16, 15, 18, 14, 16, 17, 15, 22, 16, 15, 14, 17, 16, 15, 16, 14, 16, 15, 17, 16, 15, 16, 14, 15, 16, 15, 16, 14];
  raw(`<path d="${sparkline(px, py, pw, ph - 2, pts)}" fill="none" stroke="${T.accent}" stroke-width="1.5"/>`);
  text(px + 6, py + 14, '60', { size: 13, fill: T.textDim });
  text(px + pw - 6, py + ph - 6, '240 帧', { size: 13, fill: T.textDim, anchor: 'end' });
  // 系统表
  const tx = 284, tw0 = w - tx - 8, hy = 74;
  rect(tx, hy, tw0, 24, { fill: T.tableHead, r: 3 });
  text(tx + 10, hy + 16, '系统', { size: 13, fill: T.textDim });
  text(tx + tw0 - 190, hy + 16, '最近', { size: 13, fill: T.textDim, anchor: 'end' });
  text(tx + tw0 - 110, hy + 16, '峰值', { size: 13, fill: T.textDim, anchor: 'end' });
  text(tx + tw0 - 10, hy + 16, '次数', { size: 13, fill: T.textDim, anchor: 'end' });
  const systems = [
    ['Render', '3.10', '4.80', '60', 0.62],
    ['Physics', '0.42', '1.20', '60', 0.18],
    ['Scripts', '0.81', '2.40', '60', 0.35],
    ['Animation', '0.22', '0.60', '60', 0.10],
    ['Audio', '0.06', '0.31', '60', 0.05],
    ['Tilemap', '0.11', '0.42', '60', 0.08],
  ];
  let sy = hy + 26;
  const maxRows = o.tall ? systems.length : 3;
  systems.slice(0, maxRows).forEach((r, i) => {
    if (i % 2) rect(tx, sy, tw0, 24, { fill: '#FFFFFF', op: 0.025, r: 3 });
    text(tx + 10, sy + 17, r[0], { size: 16, fill: T.text });
    // 内联条（最近列）
    const bw = Math.max(6, r[4] * 72);
    rect(tx + tw0 - 190 - bw, sy + 9, bw, 6, { fill: T.accent, op: 0.25, r: 3 });
    text(tx + tw0 - 190, sy + 17, r[1], { size: 16, fill: T.text, anchor: 'end' });
    text(tx + tw0 - 110, sy + 17, r[2], { size: 16, fill: T.textDim, anchor: 'end' });
    text(tx + tw0 - 10, sy + 17, r[3], { size: 13, fill: T.textDim, anchor: 'end' });
    sy += 24;
  });
  // 底部状态：GC / 热重载的具体数值只在 KPI 行出现（评审 P2：与状态行重复只留一处），
  // 达标定性 = 引擎 prof.gc_zero 逐字（zh「（零分配 ✔）」/ en " (zero alloc ✔)"）
  const by = h - 28;
  line(8, by - 2, w - 8, by - 2, { stroke: T.border, op: 0.6 });
  circle(14, by + 12, 3, { fill: T.ok });
  text(24, by + 17, '（零分配 ✔）', { size: 13, fill: T.ok });
  button(w - 8 - 78, by + 3, '重置峰值', { right: w - 8, h: 22, size: 13, padX: 8, w: 78 });
  check(w - 230, by + 5, 'GPU 时间戳', false, { size: 13, color: T.textDim });
}
