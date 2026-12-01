#!/usr/bin/env python3
"""Skill-tree layout generator (M9 S8).

Single source for:
  - demo/rmuitest/Assets/UI/skilltree.rml        (node/edge ids + static initial state)
  - demo/rmuitest/Assets/Scripts/SkillTreeGraph.g.cs (NodeIds / Edges for C#)

Layout/ids are design-time constants; balance/effects live in the hand-written
SkillTreeCatalog.cs. Re-run after editing NODES / EDGES:

  python3 demo/rmuitest/tools/gen-skilltree-layout.py
"""
from __future__ import annotations

import math
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]          # demo/rmuitest
RML_OUT = ROOT / "Assets/UI/skilltree.rml"
CS_OUT = ROOT / "Assets/Scripts/SkillTreeGraph.g.cs"

CELL = 66

# id, col, row, icon, school, shape, size, starter
NODES = [
    ("n-cross", 1, 0, "crosshair", "n-red", "", 46, False),
    ("n-ammo", 2, 0, "ammo", "n-red", "", 46, False),
    ("n-mplus", 3, 0, "missile_plus", "n-red", "", 46, False),
    ("n-missile", 4, 0, "missile", "n-red", "", 46, False),
    ("n-orb", 2, 1, "orb", "n-red", "", 46, False),
    ("n-moct", 3, 1, "missile", "n-red", "oct", 46, False),
    ("n-missile2", 4, 1, "missile", "n-red", "", 46, False),
    ("n-grenade", 2, 2, "grenade", "n-red", "round", 46, False),
    ("n-burst", 3, 2, "starburst", "n-red", "", 46, False),
    ("n-mplus2", 4, 2, "missile_plus", "n-red", "", 46, False),
    ("n-ammo2", 3, 3, "ammo", "n-white", "", 46, False),
    ("n-cannon", 4, 3, "cannon", "n-blue", "", 46, False),
    ("n-hub", 5, 4, "cannon", "n-blue", "hub", 58, True),
    ("n-fire1", 0, 4, "flame", "n-red", "", 46, False),
    ("n-fire2", 1, 4, "flame", "n-red", "", 46, False),
    ("n-fire3", 2, 4, "flame", "n-red", "", 46, False),
    ("n-fire4", 0, 5, "flame", "n-red", "round", 46, False),
    ("n-fire5", 1, 5, "flame", "n-red", "", 46, False),
    ("n-fireorb", 2, 5, "orb", "n-teal", "key", 54, False),
    ("n-fireburst", 2, 6, "starburst", "n-red", "", 46, False),
    ("n-ammo3", 4, 5, "ammo", "n-white", "", 46, False),
    ("n-bolorb", 3, 6, "orb", "n-white", "", 46, False),
    ("n-bolburst", 4, 6, "starburst", "n-red", "", 46, False),
    ("n-bolkey", 5, 6, "bolt", "n-teal", "key", 54, False),
    ("n-bolt1", 4, 7, "bolt", "n-purple", "", 46, False),
    ("n-bolt2", 5, 7, "bolt", "n-purple", "", 46, False),
    ("n-bolt3", 4, 8, "bolt", "n-purple", "", 46, False),
    ("n-bolt4", 5, 8, "bolt", "n-purple", "", 46, False),
    ("n-boot", 6, 1, "boot", "n-red", "", 46, False),
    ("n-plant1", 6, 2, "plant", "n-green", "", 46, False),
    ("n-plant2", 7, 2, "plant", "n-green", "", 46, False),
    ("n-plant3", 6, 3, "plant", "n-green", "", 46, False),
    ("n-plant4", 7, 3, "plant", "n-green", "", 46, False),
    ("n-heart1", 7, 4, "heart", "n-pink", "", 46, False),
    ("n-skull1", 8, 4, "skull", "n-green", "", 46, False),
    ("n-magnet", 7, 5, "magnet", "n-gold", "", 46, False),
    ("n-idol", 7, 6, "idol", "n-gold", "", 46, False),
    ("n-heart2", 8, 6, "heart", "n-pink", "", 46, False),
]

# a, b, edge color class
EDGES = [
    ("n-cross", "n-ammo", "e-fire"),
    ("n-ammo", "n-mplus", "e-fire"),
    ("n-mplus", "n-missile", "e-fire"),
    ("n-ammo", "n-orb", "e-fire"),
    ("n-orb", "n-grenade", "e-fire"),
    ("n-grenade", "n-ammo2", "e-fire"),
    ("n-mplus", "n-moct", "e-fire"),
    ("n-moct", "n-burst", "e-fire"),
    ("n-burst", "n-ammo2", "e-fire"),
    ("n-missile", "n-missile2", "e-fire"),
    ("n-missile2", "n-mplus2", "e-fire"),
    ("n-mplus2", "n-cannon", "e-fire"),
    ("n-orb", "n-moct", "e-fire"),
    ("n-moct", "n-missile2", "e-fire"),
    ("n-grenade", "n-burst", "e-fire"),
    ("n-burst", "n-mplus2", "e-fire"),
    ("n-ammo2", "n-cannon", "e-blue"),
    ("n-cannon", "n-hub", "e-blue"),
    ("n-hub", "n-ammo3", "e-blue"),
    ("n-hub", "n-fireorb", "e-white"),
    ("n-hub", "n-plant3", "e-gold"),
    ("n-fire1", "n-fire2", "e-fire"),
    ("n-fire2", "n-fire3", "e-fire"),
    ("n-fire1", "n-fire4", "e-fire"),
    ("n-fire2", "n-fire5", "e-dim"),
    ("n-fire4", "n-fire5", "e-dim"),
    ("n-fire5", "n-fireorb", "e-fire"),
    ("n-fire3", "n-fireorb", "e-fire"),
    ("n-fireorb", "n-fireburst", "e-fire"),
    ("n-bolorb", "n-bolburst", "e-white"),
    ("n-bolburst", "n-bolkey", "e-purple"),
    ("n-ammo3", "n-bolburst", "e-blue"),
    ("n-ammo3", "n-bolkey", "e-blue"),
    ("n-bolburst", "n-bolt1", "e-purple"),
    ("n-bolt1", "n-bolt3", "e-purple"),
    ("n-bolt2", "n-bolt4", "e-purple"),
    ("n-bolt3", "n-bolt4", "e-purple"),
    ("n-bolt1", "n-bolt2", "e-purple"),
    ("n-bolkey", "n-bolt2", "e-purple"),
    ("n-fireburst", "n-bolorb", "e-fire"),
    ("n-plant1", "n-plant2", "e-gold"),
    ("n-plant1", "n-plant3", "e-dim"),
    ("n-plant2", "n-plant4", "e-gold"),
    ("n-plant3", "n-plant4", "e-gold"),
    ("n-plant4", "n-heart1", "e-green"),
    ("n-heart1", "n-skull1", "e-green"),
    ("n-heart1", "n-magnet", "e-gold"),
    ("n-magnet", "n-idol", "e-gold"),
    ("n-idol", "n-heart2", "e-gold"),
    ("n-skull1", "n-magnet", "e-green"),
]

ICON = {
    "coin": (0, 0), "gem": (1, 0), "star": (2, 0), "lock": (3, 0),
    "arrow_up": (4, 0), "tree": (5, 0), "cursor": (6, 0), "cannon": (7, 0),
    "missile": (0, 1), "missile_plus": (1, 1), "ammo": (2, 1), "crosshair": (3, 1),
    "starburst": (4, 1), "orb": (5, 1), "grenade": (6, 1), "flame": (7, 1),
    "bolt": (0, 2), "heart": (1, 2), "skull": (2, 2), "plant": (3, 2),
    "boot": (4, 2), "magnet": (5, 2), "clover": (6, 2), "shield": (7, 2),
    "idol": (0, 3), "snowflake": (1, 3),
}

NODE_BY_ID = {n[0]: n for n in NODES}


def rect(name: str) -> str:
    col, row = ICON[name]
    return f"{col * 128} {row * 128} 128 128"


def node_markup(node) -> str:
    nid, col, row, icon, school, shape, size, starter = node
    off = (CELL - size) // 2
    left, top = col * CELL + off, row * CELL + off
    cls = f"node {school}"
    if shape:
        cls += f" {shape}"
    if starter:
        cls += " state-inactive selected affordable"
    else:
        cls += " state-hidden"
    return (
        f'      <div id="{nid}" class="{cls}" '
        f'style="left: {left}dp; top: {top}dp;" data-event="skill-pick">\n'
        f'        <span class="ring"/>\n'
        f'        <span class="ring ring2"/>\n'
        f'        <img class="icon" src="skilltree.png" rect="{rect(icon)}"/>\n'
        f'        <img class="cursor" src="skilltree.png" rect="{rect("cursor")}"/>\n'
        f'      </div>'
    )


def edge_markup(edge) -> str:
    a, b, color = edge
    _, c1, r1, *_ = NODE_BY_ID[a]
    _, c2, r2, *_ = NODE_BY_ID[b]
    x1, y1 = c1 * CELL + CELL // 2, r1 * CELL + CELL // 2
    x2, y2 = c2 * CELL + CELL // 2, r2 * CELL + CELL // 2
    dx, dy = x2 - x1, y2 - y1
    length = math.hypot(dx, dy)
    angle = math.degrees(math.atan2(dy, dx))
    return (
        f'      <div id="e-{a}-{b}" class="edge {color} state-hidden" '
        f'style="left: {x1}dp; top: {y1 - 1}dp; width: {length:.1f}dp; '
        f'transform: rotate({angle:.2f}deg);"/>'
    )


HEAD = """<rml>
<head>
<!-- 技能树交互原型（M9 S8 · Game UI；布局/边 id 由 tools/gen-skilltree-layout.py 生成）
     设计画布 1280×720dp；节点/连线坐标为设计期常量（树容器原点 430,126）。
     图标 = skilltree.png 单图集（<img rect> 切片 + image-color 着色）。
     交互：data-event="skill-pick"；初始仅 n-hub 可见选中，其余 state-hidden。
     预览：双击本资产装载 → GameView 工具栏开「Ui 预览」；或 Scenes/SkilltreePreview.scene 进 Play。 -->
<title>skilltree</title>
<link type="text/rcss" rel="stylesheet" href="uikit.rcss"/>
<link type="text/rcss" rel="stylesheet" href="skilltree.rcss"/>
<style>
/* 屏幕几何（L3 层）：树容器原点 + 9×9 格（66dp/格，594×594dp）。
   组件配色/尺寸在 skilltree.rcss（L2 层）。 */
#tree { left: 430dp; top: 126dp; width: 594dp; height: 594dp; overflow: hidden; }
</style>
</head>
<body>
<div id="backdrop"/>

<!-- 顶部资源（金币 / 宝石 / 星） -->
<div id="currencies">
  <div class="chip wide">
    <img class="chip-ico ico-gold" src="skilltree.png" rect="0 0 128 128"/>
    <span id="gold-num" class="chip-num">199</span>
  </div>
  <div class="chip">
    <img class="chip-ico ico-purple" src="skilltree.png" rect="128 0 128 128"/>
    <span id="gem-num" class="chip-num">0</span>
  </div>
  <div class="chip">
    <img class="chip-ico ico-red" src="skilltree.png" rect="256 0 128 128"/>
    <span id="star-num" class="chip-num">0</span>
  </div>
</div>

<!-- 左侧分类：技能树（当前） / 精通 / 付费锁 -->
<div id="menu">
  <div class="menu-row active">
    <img class="menu-ico ico-purple" src="skilltree.png" rect="640 0 128 128"/>
    <span class="menu-label">技能树</span>
  </div>
  <div class="menu-row hot">
    <img class="menu-ico ico-gold" src="skilltree.png" rect="512 0 128 128"/>
    <span class="menu-label">精通</span>
  </div>
  <div class="menu-row locked">
    <img class="menu-ico" src="skilltree.png" rect="384 0 128 128"/>
    <img class="menu-coin ico-gold-dim" src="skilltree.png" rect="0 0 128 128"/>
    <span class="menu-price">2000</span>
  </div>
  <div class="menu-row locked">
    <img class="menu-ico" src="skilltree.png" rect="384 0 128 128"/>
    <span class="menu-label">Full Game</span>
  </div>
  <div class="menu-row locked">
    <img class="menu-ico" src="skilltree.png" rect="384 0 128 128"/>
    <span class="menu-label">Full Game</span>
  </div>
  <div class="menu-row locked">
    <img class="menu-ico" src="skilltree.png" rect="384 0 128 128"/>
    <span class="menu-label">Full Game</span>
  </div>
</div>

<!-- 右上详情卡：初始 = 指挥中枢（无存档开局） -->
<div id="detail">
  <div id="d-title" class="d-title">指挥中枢</div>
  <div class="d-value"><span id="v-cur" class="v-cur">未激活</span><span id="v-arrow" class="v-arrow">&gt;</span><span id="v-next" class="v-next">激活</span></div>
  <div class="d-split">
    <div id="d-cost-cell" class="d-cell"><img class="d-coin" src="skilltree.png" rect="0 0 128 128"/><span id="d-cost" class="d-cost">0</span></div>
    <div id="d-count" class="d-cell d-count"><span id="d-rank">0 / 1</span><span id="d-state">点击激活</span></div>
  </div>
</div>

<!-- 顶部中间：事件/阻断 Toast -->
<div id="toast"><span id="toast-text">技能树已启动</span></div>

<div id="tree">
  <!-- 连线层（旋转细条；节点层覆盖线端；初始全隐） -->
  <div id="edges">
"""


TAIL = """  </div>
  <!-- 节点层：环/光标为节点子元素（.selected 才显示） -->
  <div id="nodes">
"""


def main() -> None:
    assert len({n[0] for n in NODES}) == len(NODES), "duplicate node id"
    for a, b, _ in EDGES:
        assert a in NODE_BY_ID and b in NODE_BY_ID, (a, b)

    lines = [HEAD.rstrip("\n")]
    lines.extend(edge_markup(e) for e in EDGES)
    lines.append(TAIL.rstrip("\n"))
    lines.extend(node_markup(n) for n in NODES)
    lines.append("  </div>")
    lines.append("</div>")
    lines.append("</body>")
    lines.append("</rml>")
    RML_OUT.write_text("\n".join(lines) + "\n", encoding="utf-8")

    cs = [
        "// <auto-generated />",
        "// 由 demo/rmuitest/tools/gen-skilltree-layout.py 生成；勿手改。",
        "// 只含 id / 边（逻辑图）；名称/费用/效果在 SkillTreeCatalog.cs。",
        "public static class SkillTreeGraph",
        "{",
        "    public static readonly string[] NodeIds =",
        "    {",
    ]
    for n in NODES:
        cs.append(f'        "{n[0]}",')
    cs.append("    };")
    cs.append("")
    cs.append("    public static readonly (string A, string B)[] Edges =")
    cs.append("    {")
    for a, b, _ in EDGES:
        cs.append(f'        ("{a}", "{b}"),')
    cs.append("    };")
    cs.append("}")
    CS_OUT.write_text("\n".join(cs) + "\n", encoding="utf-8")
    print(f"wrote {RML_OUT} ({len(NODES)} nodes / {len(EDGES)} edges)")
    print(f"wrote {CS_OUT}")


if __name__ == "__main__":
    main()
