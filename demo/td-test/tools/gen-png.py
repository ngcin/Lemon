#!/usr/bin/env python3
"""td-test 程序化 PNG 生成器（项目内一次性工具，非游戏资产；D10 hermetic 同口径）。

产物（16×16 RGBA，标准库 struct+zlib，无过滤行）：
- Assets/autotile/v00..v46.png     47 变体自动瓦片（石墙：邻接方向无墙则描边）
  （地形/路障台/实体图已换 Kenney CC0 真素材（Assets/kenney/），blockerpad.png 退役）
  canonical 掩码复刻 Engine/ECS/AutotileRule.h：角落位仅当相邻两边位均在时有效。

用法：python3 -I tools/gen-png.py
"""
import os
import struct
import zlib

SIZE = 16


def chunk(typ, data):
    return (struct.pack(">I", len(data)) + typ + data
            + struct.pack(">I", zlib.crc32(typ + data) & 0xFFFFFFFF))


def write_png(path, px):
    raw = b"".join(b"\x00" + b"".join(bytes(p) for p in row) for row in px)
    png = (b"\x89PNG\r\n\x1a\n"
           + chunk(b"IHDR", struct.pack(">IIBBBBB", SIZE, SIZE, 8, 6, 0, 0, 0))
           + chunk(b"IDAT", zlib.compress(raw, 9))
           + chunk(b"IEND", b""))
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(png)


def blank(c):
    return [[c] * SIZE for _ in range(SIZE)]


# ---- 调色（RGBA；与模板低饱和 2D 风格协调）----
GROUND = (52, 58, 48, 255)
GROUND_DK = (40, 45, 38, 255)
WALL = (96, 100, 108, 255)
WALL_DK = (64, 68, 76, 255)
WALL_LT = (128, 132, 140, 255)
HAZ_Y = (222, 180, 60, 255)
HAZ_K = (44, 40, 36, 255)
EDGE = (30, 32, 36, 255)


def blockerpad():
    """路障台：石台面 + 黄黑斜纹条 + 暗描边（台面语义同 pad，可辨识度优先）。"""
    px = blank(WALL)
    for y in range(SIZE):
        for x in range(SIZE):
            if x in (0, SIZE - 1) or y in (0, SIZE - 1):
                px[y][x] = WALL_DK
            elif (x + y) % 6 < 3 and 2 <= x <= SIZE - 3 and 2 <= y <= SIZE - 3:
                px[y][x] = HAZ_Y
    for y in range(SIZE):
        for x in range(SIZE):
            if 2 <= x <= SIZE - 3 and 2 <= y <= SIZE - 3 and (x + y) % 6 >= 3:
                px[y][x] = HAZ_K
    return px


def canonical(mask):
    """复刻 CanonicalAutotileMask：角落位仅当相邻两边位均在。"""
    N, NE, E, SE, S, SW, W, NW = (1 << i for i in range(8))
    if not (mask & N and mask & E):
        mask &= ~NE
    if not (mask & E and mask & S):
        mask &= ~SE
    if not (mask & S and mask & W):
        mask &= ~SW
    if not (mask & W and mask & N):
        mask &= ~NW
    return mask


def autotile(mask):
    """石墙变体：位=1 邻接同组（墙连续，不描边）；位=0 该侧描边+露地色角。"""
    N, NE, E, SE, S, SW, W, NW = (1 << i for i in range(8))
    px = blank(GROUND)
    for y in range(SIZE):
        for x in range(SIZE):
            if (x ^ y) & 3 == 0:  # 地面暗纹
                px[y][x] = GROUND_DK
    # 墙体（描边内缩 2px；邻接侧到边，非邻接侧留边）
    for y in range(SIZE):
        for x in range(SIZE):
            inside = True
            if not mask & N and y < 2:
                inside = False
            if not mask & S and y > SIZE - 3:
                inside = False
            if not mask & W and x < 2:
                inside = False
            if not mask & E and x > SIZE - 3:
                inside = False
            if inside:
                px[y][x] = WALL
    # 描边（墙缘 1px）：仅当该侧无邻接墙
    for i in range(SIZE):
        if not mask & N:
            px[0][i] = EDGE
        if not mask & S:
            px[SIZE - 1][i] = EDGE
        if not mask & W:
            px[i][0] = EDGE
        if not mask & E:
            px[i][SIZE - 1] = EDGE
    # 外角点（两侧均无邻接 → 角落 2×2 收口；corner 位缺失同语义）
    for (cy, cx) in ((0, 0), (0, SIZE - 1), (SIZE - 1, 0), (SIZE - 1, SIZE - 1)):
        n_s = (mask & N) if cy == 0 else (mask & S)
        e_w = (mask & W) if cx == 0 else (mask & E)
        if not n_s and not e_w:
            px[cy][cx] = EDGE
    # 内侧高光：邻接侧墙根一条亮线（连续感）
    for i in range(2, SIZE - 2):
        if mask & N and not (mask & W and i < 3) and not (mask & E and i > SIZE - 4):
            px[2][i] = WALL_LT
        if mask & S and not (mask & W and i < 3) and not (mask & E and i > SIZE - 4):
            px[SIZE - 3][i] = WALL_DK
    return px


def main():
    root = os.path.normpath(os.path.join(os.path.dirname(__file__), ".."))
    masks = sorted({canonical(m) for m in range(256)})
    assert len(masks) == 47, f"canonical 类数 {len(masks)} ≠ 47"
    atdir = os.path.join(root, "Assets", "autotile")
    for i, m in enumerate(masks):
        write_png(os.path.join(atdir, f"v{i:02d}.png"), autotile(m))
    print(f"OK autotile v00..v{len(masks)-1:02d}.png ({len(masks)} 变体)")


if __name__ == "__main__":
    main()
