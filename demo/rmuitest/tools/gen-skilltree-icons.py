#!/usr/bin/env python3
"""Skill-tree prototype icon sheet (Lemon demo/rmuitest).

Draws an 8x4 sheet of 128px monochrome glyphs at 4x supersampling.
White glyphs + per-node `image-color` tint keeps one texture for the tree.

Usage: python3 tools/gen-skilltree-icons.py <out.png>
"""
from __future__ import annotations

import math
import sys

from PIL import Image, ImageChops, ImageDraw

S = 512                      # draw canvas per icon (4x of 128)
OUT = 128                    # final cell size
COLS, ROWS = 8, 4
WHITE = 255


def layer() -> Image.Image:
    return Image.new("L", (S, S), 0)


def rotate(img: Image.Image, deg: float) -> Image.Image:
    return img.rotate(deg, resample=Image.BICUBIC, center=(S / 2, S / 2))


def star_points(cx: float, cy: float, outer: float, inner: float, n: int = 5):
    pts = []
    for i in range(n * 2):
        r = outer if i % 2 == 0 else inner
        a = -math.pi / 2 + i * math.pi / n
        pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return pts


def icon_coin() -> Image.Image:
    img = layer()
    d = ImageDraw.Draw(img)
    d.ellipse((86, 86, 426, 426), outline=WHITE, width=26)
    d.ellipse((146, 146, 366, 366), outline=WHITE, width=14)
    d.polygon(star_points(256, 256, 78, 32), fill=WHITE)
    return img


def icon_gem() -> Image.Image:
    img = layer()
    d = ImageDraw.Draw(img)
    d.polygon([(256, 60), (420, 196), (256, 452), (92, 196)], outline=WHITE, width=24)
    d.line((92, 196, 420, 196), fill=WHITE, width=20)
    d.line((188, 196, 256, 452), fill=WHITE, width=16)
    d.line((324, 196, 256, 452), fill=WHITE, width=16)
    d.line((256, 60, 188, 196), fill=WHITE, width=16)
    d.line((256, 60, 324, 196), fill=WHITE, width=16)
    return img


def icon_star() -> Image.Image:
    img = layer()
    ImageDraw.Draw(img).polygon(star_points(256, 256, 224, 92), fill=WHITE)
    return img


def icon_lock() -> Image.Image:
    img = layer()
    d = ImageDraw.Draw(img)
    d.arc((150, 60, 362, 272), 180, 360, fill=WHITE, width=28)
    d.rounded_rectangle((112, 224, 400, 456), radius=36, outline=WHITE, width=26)
    d.ellipse((228, 296, 284, 352), fill=WHITE)
    d.line((256, 330, 256, 402), fill=WHITE, width=20)
    return img


def icon_arrow_up() -> Image.Image:
    img = layer()
    ImageDraw.Draw(img).polygon(
        [(256, 60), (432, 252), (318, 252), (318, 452), (194, 452), (194, 252), (80, 252)],
        fill=WHITE,
    )
    return img


def icon_tree() -> Image.Image:
    img = layer()
    d = ImageDraw.Draw(img)
    d.line((256, 120, 256, 270), fill=WHITE, width=22)
    d.line((256, 270, 132, 340), fill=WHITE, width=22)
    d.line((256, 270, 380, 340), fill=WHITE, width=22)
    for cx, cy, r in ((256, 100, 52), (124, 350, 52), (388, 350, 52)):
        d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=WHITE)
    return img


def icon_cursor() -> Image.Image:
    img = layer()
    ImageDraw.Draw(img).polygon(
        [(150, 52), (398, 246), (272, 260), (332, 438), (252, 470), (196, 292), (110, 370)],
        fill=WHITE,
    )
    return img


def icon_cannon() -> Image.Image:
    img = layer()
    d = ImageDraw.Draw(img)
    # wheel
    d.ellipse((70, 230, 390, 550), outline=WHITE, width=26)
    d.ellipse((190, 350, 270, 430), outline=WHITE, width=18)
    for a in (0, 45, 90, 135):
        r = 150
        dx, dy = math.cos(math.radians(a)) * r, math.sin(math.radians(a)) * r
        d.line((230 - dx, 390 - dy, 230 + dx, 390 + dy), fill=WHITE, width=14)
    # barrel
    barrel = layer()
    bd = ImageDraw.Draw(barrel)
    bd.line((230, 390, 430, 300), fill=WHITE, width=56)
    bd.ellipse((398, 258, 486, 346), outline=WHITE, width=22)
    img = ImageChops.lighter(img, rotate(barrel, 0))
    return img


def missile(draw: ImageDraw.ImageDraw, cx: float, cy: float, scale: float) -> None:
    def p(x, y):
        return (cx + (x - 256) * scale, cy + (y - 256) * scale)

    draw.polygon([p(256, 36), p(196, 150), p(316, 150)], fill=WHITE)
    draw.rounded_rectangle(
        (p(196, 150)[0], p(196, 150)[1], p(316, 340)[0], p(316, 340)[1]),
        radius=int(18 * scale), fill=WHITE,
    )
    draw.polygon([p(196, 270), p(122, 380), p(196, 344)], fill=WHITE)
    draw.polygon([p(316, 270), p(390, 380), p(316, 344)], fill=WHITE)
    draw.ellipse((p(232, 190)[0], p(232, 190)[1], p(280, 238)[0], p(280, 238)[1]), fill=0)


def icon_missile() -> Image.Image:
    img = layer()
    missile(ImageDraw.Draw(img), 256, 256, 1.0)
    d = ImageDraw.Draw(img)
    for x in (216, 256, 296):
        d.line((x, 366, x, 458), fill=WHITE, width=14)
    return img


def icon_missile_plus() -> Image.Image:
    img = layer()
    missile(ImageDraw.Draw(img), 230, 240, 0.78)
    d = ImageDraw.Draw(img)
    d.line((408, 330, 408, 454), fill=WHITE, width=24)
    d.line((346, 392, 470, 392), fill=WHITE, width=24)
    return img


def icon_ammo() -> Image.Image:
    img = layer()
    d = ImageDraw.Draw(img)
    for x in (150, 256, 362):
        d.rounded_rectangle((x - 36, 150, x + 36, 410), radius=30, outline=WHITE, width=22)
        d.line((x - 36, 300, x + 36, 300), fill=WHITE, width=14)
    d.line((106, 440, 406, 440), fill=WHITE, width=18)
    return img


def icon_crosshair() -> Image.Image:
    img = layer()
    d = ImageDraw.Draw(img)
    d.ellipse((116, 116, 396, 396), outline=WHITE, width=22)
    for x1, y1, x2, y2 in ((256, 40, 256, 100), (256, 412, 256, 472),
                           (40, 256, 100, 256), (412, 256, 472, 256)):
        d.line((x1, y1, x2, y2), fill=WHITE, width=26)
    d.ellipse((232, 232, 280, 280), fill=WHITE)
    return img


def icon_starburst() -> Image.Image:
    img = layer()
    d = ImageDraw.Draw(img)
    for i in range(8):
        a = math.radians(i * 45)
        r0, r1 = 66, 244
        d.line((256 + r0 * math.cos(a), 256 + r0 * math.sin(a),
                256 + r1 * math.cos(a), 256 + r1 * math.sin(a)), fill=WHITE, width=22)
    d.ellipse((196, 196, 316, 316), outline=WHITE, width=18)
    return img


def icon_orb() -> Image.Image:
    img = layer()
    d = ImageDraw.Draw(img)
    d.ellipse((60, 60, 452, 452), outline=WHITE, width=18)
    d.ellipse((130, 130, 382, 382), outline=WHITE, width=16)
    d.ellipse((202, 202, 310, 310), outline=WHITE, width=18)
    for x1, y1, x2, y2 in ((256, 28, 256, 78), (256, 434, 256, 484),
                           (28, 256, 78, 256), (434, 256, 484, 256)):
        d.line((x1, y1, x2, y2), fill=WHITE, width=18)
    return img


def icon_grenade() -> Image.Image:
    img = layer()
    d = ImageDraw.Draw(img)
    d.ellipse((96, 160, 416, 480), outline=WHITE, width=26)
    d.line((256, 180, 256, 460), fill=WHITE, width=14)
    d.line((116, 320, 396, 320), fill=WHITE, width=14)
    d.rounded_rectangle((208, 78, 304, 160), radius=14, fill=WHITE)
    d.line((304, 110, 392, 158), fill=WHITE, width=18)
    d.ellipse((382, 136, 438, 192), outline=WHITE, width=12)
    return img


def icon_flame() -> Image.Image:
    img = layer()
    d = ImageDraw.Draw(img)
    d.polygon([(256, 30), (318, 120), (302, 172), (356, 220), (380, 300),
               (366, 376), (330, 430), (288, 464), (256, 476), (220, 460),
               (182, 422), (150, 362), (142, 290), (166, 220), (216, 172),
               (198, 120)], fill=WHITE)
    # 小火芯（下方开口，保留厚边——避免整枚读成宝石）
    d.polygon([(256, 304), (292, 356), (276, 392), (292, 420), (268, 446),
               (256, 452), (244, 446), (220, 420), (236, 392), (220, 356)], fill=0)
    return img


def icon_bolt() -> Image.Image:
    img = layer()
    ImageDraw.Draw(img).polygon(
        [(304, 28), (138, 284), (250, 284), (188, 486), (382, 218), (270, 218)],
        fill=WHITE,
    )
    return img


def icon_heart() -> Image.Image:
    img = layer()
    d = ImageDraw.Draw(img)
    d.ellipse((76, 120, 276, 320), fill=WHITE)
    d.ellipse((236, 120, 436, 320), fill=WHITE)
    d.polygon([(86, 236), (426, 236), (256, 466)], fill=WHITE)
    return img


def icon_skull() -> Image.Image:
    img = layer()
    d = ImageDraw.Draw(img)
    d.ellipse((92, 56, 420, 384), fill=WHITE)
    d.rounded_rectangle((164, 312, 348, 468), radius=30, fill=WHITE)
    d.ellipse((172, 172, 238, 238), fill=0)
    d.ellipse((274, 172, 340, 238), fill=0)
    d.polygon([(256, 246), (224, 310), (288, 310)], fill=0)
    for x in (206, 256, 306):
        d.line((x, 396, x, 468), fill=0, width=12)
    return img


def icon_plant() -> Image.Image:
    img = layer()
    d = ImageDraw.Draw(img)
    d.line((256, 470, 256, 226), fill=WHITE, width=18)
    leaf_l = layer()
    ImageDraw.Draw(leaf_l).ellipse((64, 258, 250, 350), fill=WHITE)
    img = ImageChops.lighter(img, rotate(leaf_l, 20))
    leaf_r = layer()
    ImageDraw.Draw(leaf_r).ellipse((262, 186, 448, 278), fill=WHITE)
    img = ImageChops.lighter(img, rotate(leaf_r, -20))
    d = ImageDraw.Draw(img)
    d.ellipse((236, 148, 276, 188), fill=WHITE)
    return img


def icon_boot() -> Image.Image:
    img = layer()
    d = ImageDraw.Draw(img)
    d.polygon([(168, 54), (304, 54), (304, 294), (410, 294), (442, 414),
               (168, 414), (168, 214)], fill=WHITE)
    d.rounded_rectangle((140, 402, 462, 472), radius=12, fill=WHITE)
    d.line((200, 140, 286, 140), fill=0, width=10)
    d.line((200, 190, 286, 190), fill=0, width=10)
    return img


def icon_magnet() -> Image.Image:
    img = layer()
    d = ImageDraw.Draw(img)
    d.arc((120, 212, 392, 484), 0, 180, fill=WHITE, width=74)
    d.line((157, 120, 157, 348), fill=WHITE, width=74)
    d.line((355, 120, 355, 348), fill=WHITE, width=74)
    d.rectangle((104, 92, 210, 156), fill=WHITE)
    d.rectangle((302, 92, 408, 156), fill=WHITE)
    return img


def icon_clover() -> Image.Image:
    img = layer()
    d = ImageDraw.Draw(img)
    for cx, cy in ((256, 152), (256, 360), (152, 256), (360, 256)):
        d.ellipse((cx - 82, cy - 82, cx + 82, cy + 82), fill=WHITE)
    d.line((256, 330, 256, 470), fill=WHITE, width=18)
    return img


def icon_shield() -> Image.Image:
    img = layer()
    d = ImageDraw.Draw(img)
    d.polygon([(256, 56), (420, 128), (400, 300), (256, 456), (112, 300), (92, 128)],
              outline=WHITE, width=26)
    d.line((256, 132, 256, 360), fill=WHITE, width=16)
    d.line((172, 232, 340, 232), fill=WHITE, width=16)
    return img


def icon_idol() -> Image.Image:
    img = layer()
    d = ImageDraw.Draw(img)
    d.ellipse((52, 52, 460, 460), outline=WHITE, width=22)
    d.ellipse((176, 150, 336, 310), fill=WHITE)
    d.rounded_rectangle((196, 286, 316, 396), radius=18, fill=WHITE)
    d.ellipse((204, 208, 244, 248), fill=0)
    d.ellipse((268, 208, 308, 248), fill=0)
    d.polygon([(256, 250), (236, 288), (276, 288)], fill=0)
    for x in (222, 256, 290):
        d.line((x, 340, x, 396), fill=0, width=8)
    return img


def icon_snowflake() -> Image.Image:
    img = layer()
    d = ImageDraw.Draw(img)
    for i in range(3):
        a = math.radians(i * 60)
        for sign in (-1, 1):
            d.line((256, 256, 256 + sign * 240 * math.cos(a),
                    256 + sign * 240 * math.sin(a)), fill=WHITE, width=18)
    for i in range(6):
        a = math.radians(i * 60)
        tx = 256 + 190 * math.cos(a)
        ty = 256 + 190 * math.sin(a)
        for side in (-1, 1):
            b = a + side * math.radians(28)
            d.line((tx, ty, tx + 62 * math.cos(b), ty + 62 * math.sin(b)),
                   fill=WHITE, width=14)
    return img


ICONS = [
    icon_coin, icon_gem, icon_star, icon_lock,
    icon_arrow_up, icon_tree, icon_cursor, icon_cannon,
    icon_missile, icon_missile_plus, icon_ammo, icon_crosshair,
    icon_starburst, icon_orb, icon_grenade, icon_flame,
    icon_bolt, icon_heart, icon_skull, icon_plant,
    icon_boot, icon_magnet, icon_clover, icon_shield,
    icon_idol, icon_snowflake,
]


def main() -> int:
    out = sys.argv[1] if len(sys.argv) > 1 else "skilltree.png"
    sheet = Image.new("RGBA", (COLS * OUT, ROWS * OUT), (0, 0, 0, 0))
    for i, fn in enumerate(ICONS):
        mask = fn().resize((OUT, OUT), resample=Image.LANCZOS)
        cell = Image.new("RGBA", (OUT, OUT), (255, 255, 255, 0))
        cell.putalpha(mask)
        sheet.paste(cell, ((i % COLS) * OUT, (i // COLS) * OUT), cell)
    sheet.save(out)
    print(f"wrote {out} {sheet.width}x{sheet.height} ({len(ICONS)} icons)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
