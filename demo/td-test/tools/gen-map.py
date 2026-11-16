#!/usr/bin/env python3
"""td-test 地图单源生成器（项目内一次性工具，非游戏资产）。

设计（40×24，cell 32，世界 1280×768；视口 16:9=1280×720dp → 有效行 0..21）：
- 瓦片：0 地面 / 1 墙(solid) / 2 建造台(8) / 3 路障台(4, 主路横廊上)
- 主路（54 步）：row3 cols1-30 → col30 rows3-21 → row21 cols30-37（基地 37,21）
- 支路（60 步，非单调折返）：col1 rows3-18 → row18 cols1-6 → col6 rows15-18(北折)
  → row15 cols6-10 → col10 rows15-21 → row21 cols10-37
- **台位/预摆塔全部在廊线格上**：M9 地形钳制作用于一切 Velocity 实体（含弹体，
  MovementSystem D-②e）——墙包死格上的塔弹体出膛即卡死（实测 kills=0 教训）。
  塔不挡怪（无 NavBlocker），怪从塔身穿过，属引擎口径内的"廊上塔"。
- 路障台封死主路横廊任一格 ⇒ 主路不可达 ⇒ 流场重建、怪改走支路（改路用例）
- 自检：连通性 BFS（正常 / 封路障台两情形）、台位必须压走廊（弹体射界）、数量对账

输出：RLE 串、实体坐标、theme.rcss .pos-* 块（浮标契约 left=gx*32-8, top=gy*32-8）。
用法：python3 -I tools/gen-map.py
"""
from collections import deque

W, H = 40, 24
GROUND, WALL, PAD, BPAD = 0, 1, 2, 3

# ---- 走廊（地面）----
CORRIDOR = set()
for c in range(1, 31):  CORRIDOR.add((c, 3))    # 主路横廊
for r in range(3, 22):  CORRIDOR.add((30, r))   # 主路竖廊
for r in range(3, 19):  CORRIDOR.add((1, r))    # 支路纵廊
for c in range(1, 7):   CORRIDOR.add((c, 18))   # 支路横廊
for r in range(15, 19): CORRIDOR.add((6, r))    # 支路北折
for c in range(6, 11):  CORRIDOR.add((c, 15))   # 支路横廊
for r in range(15, 22): CORRIDOR.add((10, r))   # 支路纵廊
for c in range(1, 38):  CORRIDOR.add((c, 21))   # 底部合流廊

BLOCKER_PADS = [(10, 3), (16, 3), (22, 3), (28, 3)]              # 主路横廊上
TOWER_PADS = [(5, 3), (20, 3), (26, 3), (30, 6), (30, 12),       # 廊上台位
              (1, 12), (10, 18), (20, 21)]
PRE_TOWERS = [  # (cell, kind)：预摆塔（廊线格，不占台）
    ((3, 3), "arrow"), ((14, 3), "cannon"), ((25, 3), "slow"),
    ((30, 10), "cannon"), ((1, 15), "arrow"), ((16, 21), "slow"),
]
SPAWN = (1, 3)
BASE = (37, 21)
ALT_WP = (1, 10)  # 支路计程蹲点（改路验证观测格）


def build():
    g = [[WALL] * W for _ in range(H)]
    for (c, r) in CORRIDOR:
        g[r][c] = GROUND
    for (c, r) in TOWER_PADS:
        g[r][c] = PAD
    for (c, r) in BLOCKER_PADS:
        g[r][c] = BPAD
    return g


def bfs(g, blocked=frozenset()):
    """从 SPAWN 出发 4 邻接可达集合（blocked = 额外视作墙的格）。"""
    seen = {SPAWN}
    q = deque([SPAWN])
    while q:
        c, r = q.popleft()
        for dc, dr in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            n = (c + dc, r + dr)
            if not (0 <= n[0] < W and 0 <= n[1] < H):
                continue
            if n in seen or n in blocked or g[n[1]][n[0]] == WALL:
                continue
            seen.add(n)
            q.append(n)
    return seen


def rle(g):
    flat = [v for row in g for v in row]
    out, i = [], 0
    while i < len(flat):
        j = i
        while j < len(flat) and flat[j] == flat[i]:
            j += 1
        n = j - i
        out.append(f"{n}x{flat[i]}" if n > 1 else str(flat[i]))
        i = j
    return ";".join(out)


def check(g):
    errs = []
    if BASE not in bfs(g):
        errs.append("正常图：基地不可达")
    if BASE not in bfs(g, blocked=set(BLOCKER_PADS)):
        errs.append("封路障台：基地不可达（支路应保持畅通）")
    for name, cells in (("建造台", TOWER_PADS), ("路障台", BLOCKER_PADS),
                        ("预摆塔", [c for c, _ in PRE_TOWERS])):
        for cell in cells:
            if cell not in CORRIDOR:
                errs.append(f"{name}{cell} 不在廊线（弹体射界失效）")
    if len(TOWER_PADS) != 8:
        errs.append(f"建造台数 {len(TOWER_PADS)} ≠ 8")
    if len(BLOCKER_PADS) != 4:
        errs.append(f"路障台数 {len(BLOCKER_PADS)} ≠ 4")
    seen = [c for c, _ in PRE_TOWERS] + TOWER_PADS
    if len(set(seen)) != len(seen):
        errs.append("预摆塔/台位重叠")
    for r in range(H):
        for c in range(W):
            if g[r][c] == WALL and (c, r) in CORRIDOR:
                errs.append(f"走廊格 ({c},{r}) 被墙覆盖")
    return errs


def center(cell):
    return (cell[0] * 32 + 16, cell[1] * 32 + 16)


def main():
    g = build()
    errs = check(g)
    print("；".join(errs) if errs else "自检 OK（连通/封路改道/台位对账全过）")
    for r in range(H):
        print("".join(".#PB"[g[r][c]] for c in range(W)))
    print("\n-- RLE --")
    print(rle(g))
    print("\n-- 实体坐标（世界 px = cell 中心）--")
    print(f"Director(spawn) {SPAWN} -> {center(SPAWN)}")
    print(f"Base {BASE} -> {center(BASE)}")
    for cell, kind in PRE_TOWERS:
        print(f"tower:{kind} {cell} -> {center(cell)}")
    print("\n-- theme.rcss .pos-* --")
    for (c, r) in sorted(TOWER_PADS + BLOCKER_PADS, key=lambda t: (t[1], t[0])):
        print(f".pos-c{c}-{r} {{ left: {c * 32 - 8}dp; top: {r * 32 - 8}dp; }}")


if __name__ == "__main__":
    main()
