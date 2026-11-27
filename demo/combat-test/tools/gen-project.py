#!/usr/bin/env python3
"""combat-test 工程生成器（数据-only，不改引擎）。

从 TestDemo（yami-rpg-editor 工程，美术 CC0 / 编辑器 MIT）拷最少素材，
生成 sprite .meta（grid 切片）、clip/.ani、tileset、三档 tilemap 场景。
重跑逐字节一致：所有 .meta 的 hash/importedAt 恒 0，JSON 键序固定。

用法（在 Lemon/ 根）：  python3 -I demo/combat-test/tools/gen-project.py
"""
import json
import os
import shutil
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]          # demo/combat-test
LEMON = ROOT.parents[1]                              # Lemon/
SRC = Path('/Users/ngcin/GameProjects/Games/TestDemo/Assets')

# ---- GUID 分配（16 hex；低 32 位按类型内唯一）--------------------------------
G = {
    'project':      '7e5c000000000001',
    'player_sheet': '7e5c100000000001',
    'mob_sheet':    '7e5c100000000002',
    'hit_sheet':    '7e5c100000000004',
    'floor':        '7e5c100000000005',
    'wall':         '7e5c100000000006',
    'sword_sprite': '7e5c100000000007',
    'orb_sheet':    '7e5c100000000008',
    'tileset':      '7e5c400000000001',
    'player_ani':   '7e5c300000000001',
    'mob_ani':      '7e5c300000000002',
    'skill_ani':    '7e5c300000000003',
}
CLIPS = {
    'p_idle':  '7e5c200000000001', 'p_walk':  '7e5c200000000002',
    'p_attack':'7e5c200000000003', 'p_hurt':  '7e5c200000000004',
    'p_death': '7e5c200000000005',
    'm_idle':  '7e5c200000000011', 'm_walk':  '7e5c200000000012',
    'm_attack':'7e5c200000000013', 'm_hurt':  '7e5c200000000014',
    'm_death': '7e5c200000000015',
    'impact':  '7e5c200000000022',
    'orb_spin':'7e5c200000000023',
}
G.update(CLIPS)

SRC_FILES = {
    'player.png': SRC / 'Dungeon Assets/dungeon_hero_3.0353d952111812c9.png',
    'mob.png':    SRC / 'Dungeon Assets/dungeon_monster_0.dce0ddb8ecfb3e49.png',
    'hit.png':    SRC / 'Skills/005 - Monster Skills/Skill Anims/Sprite - Spark Hit.54e737cc5aea7148.png',
    # Flying Sword（104 - Flying Sword.trigger 引用的 sprite / trail particle image）
    'sword.png':  SRC / 'Skills/001 - Warrior Skills/Skill Anims/Sprite - Sword.924099c18893664d.png',
    # 环身火焰：TestDemo 300 - Fire Ball 的弹道图（680×54 = 10×6 格 × 68×9）
    'orb.png':    SRC / 'Skills/003 - Mage Skills/Skill Anims/Sprite - Fire Ball.16607ed2e8dccbb8.png',
}
# 瓦片改用 TestDemo 的 Overworld Grass（与原始游戏截图同款）：
# 192×336 = 12×21 @16px；floor=(1,2) 纯草地，wall=(10,2) 石墙（solid）
TILE_SRC = SRC / 'Scenes/Tilesets/Overworld Tileset Grass.cd96420d15c76e4f.png'
TILE_CROPS = {'floor.png': (1, 2), 'wall.png': (10, 2)}

# 切片：sheet 名 → (cell 宽, 高, 列数, 行数)。sword/trail 为整图单帧，不切片。
SHEETS = {
    'player.png': (16, 32, 9, 1),
    'mob.png':    (16, 32, 8, 1),
    'hit.png':    (32, 32, 7, 1),
    'orb.png':    (128, 48, 10, 6),
}
SHEET_GUID = {
    'player.png': G['player_sheet'], 'mob.png': G['mob_sheet'],
    'hit.png': G['hit_sheet'], 'orb.png': G['orb_sheet'],
}

CLIP_DEFS = [
    # (key, fps, loop, [(sheet, cell)...])
    ('p_idle',   8, True,  [('player.png', i) for i in (0, 1, 2, 3)]),
    ('p_walk',  12, True,  [('player.png', i) for i in (4, 5, 6, 7)]),
    ('p_attack',10, False, [('player.png', 8), ('player.png', 0), ('player.png', 8)]),
    ('p_hurt',  10, False, [('player.png', 8)]),
    ('p_death',  6, False, [('player.png', i) for i in (4, 5, 6, 7, 8)]),
    ('m_idle',   8, True,  [('mob.png', i) for i in (0, 1, 2, 3)]),
    ('m_walk',  12, True,  [('mob.png', i) for i in (4, 5, 6, 7)]),
    ('m_attack',10, False, [('mob.png', 4), ('mob.png', 5)]),
    ('m_hurt',  10, False, [('mob.png', 0)]),
    ('m_death',  6, False, [('mob.png', i) for i in (4, 5, 6, 7)]),
    ('impact',  14, False, [('hit.png', i) for i in range(7)]),
    # 环身火球：60 帧尾部火焰流（loop）
    ('orb_spin', 30, True, [('orb.png', i) for i in range(60)]),
]

ANI_DEFS = [
    ('player_ani', [('idle', 'p_idle'), ('walk', 'p_walk'), ('attack', 'p_attack'),
                    ('hurt', 'p_hurt'), ('death', 'p_death')]),
    ('mob_ani',    [('idle', 'm_idle'), ('walk', 'm_walk'), ('attack', 'm_attack'),
                    ('hurt', 'm_hurt'), ('death', 'm_death')]),
    ('skill_ani',  [('impact', 'impact'), ('orb', 'orb_spin')]),
]

# 怪数按用户反馈上调（原 50/500/2000 太稀疏）；场景尺寸不变。
TIER = {'S': (64, 150), 'M': (128, 600), 'L': (256, 2400)}
CELL = 16


def dump_json(path, obj, pretty=False):
    path.parent.mkdir(parents=True, exist_ok=True)
    text = json.dumps(obj, ensure_ascii=False, sort_keys=True,
                      indent=2 if pretty else None)
    path.write_text(text + '\n', encoding='utf-8')


def meta(guid, typ, importer=None):
    d = {'guid': guid, 'hash': 0, 'importedAt': 0, 'type': typ}
    if importer is not None:
        d['importer'] = importer
    return d


def dec(hexstr):
    return int(hexstr, 16)


def copy_assets():
    from PIL import Image
    assets = ROOT / 'Assets'
    assets.mkdir(parents=True, exist_ok=True)
    for name, src in SRC_FILES.items():
        if not src.exists():
            raise SystemExit(f'missing source asset: {src}')
        shutil.copyfile(src, assets / name)
    # 原 sword PNG 是「黑色实心剑 + 透明底」（yami 用 additive/raw-light 渲染成白）。
    # Lemon tint 是乘法 → 黑剑乘白仍是黑。这里按 alpha 转白，并把「青色拖尾光束 +
    # 剑身青晕」直接烘焙进 sprite：每把剑视觉完全一致，且不再需要每剑点光/拖尾实体。
    from PIL import ImageFilter
    sword_path = assets / 'sword.png'
    src = Image.open(sword_path).convert('RGBA')
    sw, sh = src.size                     # 768×128
    OX = 900                              # 剑右移，左侧留出与剑身等长的青色光束
    canvas = Image.new('RGBA', (sw + OX, sh), (0, 0, 0, 0))

    # 1) 拖尾光束 = 宽软光晕 + 细亮核心 + 粒子斑点（三层，全部烘焙进 sprite）
    from PIL import ImageDraw
    import random
    core = Image.new('RGBA', canvas.size, (0, 0, 0, 0))
    cp = core.load()
    for x in range(OX):
        t = x / OX                        # 0 = 最远端，1 = 剑尾
        av = int(255 * (t ** 1.5))        # 剑尾最亮，向远端渐隐
        for y in range(sh):
            dy = abs(y - sh / 2) / (sh / 2)
            cp[x, y] = (90, 240, 255, max(0, int(av * max(0.0, 1.0 - dy * 1.5))))
    core = core.filter(ImageFilter.GaussianBlur(2))
    # 光晕：核心再模糊一层并降 alpha，形成柔和外扩辉光
    halo = core.filter(ImageFilter.GaussianBlur(12))
    halo.putalpha(halo.getchannel('A').point(lambda v: v * 190 // 255))
    canvas.alpha_composite(halo)
    canvas.alpha_composite(core)
    # 粒子斑点：沿光束确定性撒点（亮青/白，近剑尾更密更亮）
    rnd = random.Random(0xC0FFEE)
    dots = Image.new('RGBA', canvas.size, (0, 0, 0, 0))
    dp = ImageDraw.Draw(dots)
    for _ in range(200):
        t = rnd.random() ** 0.7           # 偏向剑尾
        x = int(t * OX)
        y = int(sh / 2 + rnd.gauss(0, 20))
        if not (0 <= y < sh):
            continue
        r = rnd.choice((1, 2, 2, 3, 4))
        a = int(rnd.uniform(130, 255) * (0.45 + 0.55 * t))
        col = (200, 250, 255, a) if rnd.random() < 0.3 else (80, 220, 255, a)
        dp.ellipse((x - r, y - r, x + r, y + r), fill=col)
    canvas.alpha_composite(dots.filter(ImageFilter.GaussianBlur(1)))

    # 2) 剑身青晕（alpha 模糊染色）
    white = Image.new('RGBA', src.size, (255, 255, 255, 0))
    white.putalpha(src.getchannel('A'))
    glow_a = white.getchannel('A').filter(ImageFilter.GaussianBlur(8)).point(
        lambda v: v * 170 // 255)
    glow = Image.new('RGBA', src.size, (0, 210, 255, 0))
    glow.putalpha(glow_a)
    canvas.alpha_composite(glow, (OX, 0))
    # 3) 纯白剑体
    canvas.alpha_composite(white, (OX, 0))
    canvas.save(sword_path)

    # 环身火球：把原弹道条（68×9，彗头在左）重排进 128×48 大格，
    # 彗头放到格子中心（Lemon sprite 以中心为轴），再烘焙橙色光晕 + 白热核心。
    # 这样 Transform2D.Pos = 火球本体位置，绕玩家旋转时判定与视觉同点。
    import math
    orb_path = assets / 'orb.png'
    osrc = Image.open(orb_path).convert('RGBA')
    ocw, och = 68, 9
    ncols, nrows = 10, 6
    ncw, nch = 128, 48
    hx, hy = ncw // 2, nch // 2
    glow = Image.new('RGBA', (ncw, nch), (0, 0, 0, 0))
    gp = glow.load()
    for y in range(nch):
        for x in range(ncw):
            d = math.hypot(x - hx, y - hy)
            if d > 34:
                continue
            t = max(0.0, 1.0 - d / 34.0)
            gp[x, y] = (255, int(120 + 100 * t), int(20 + 55 * t),
                        int(165 * (t ** 1.8)))
    glow = glow.filter(ImageFilter.GaussianBlur(7))
    core = Image.new('RGBA', (ncw, nch), (0, 0, 0, 0))
    cp = core.load()
    for y in range(nch):
        for x in range(ncw):
            d = math.hypot(x - hx, y - hy)
            if d > 14:
                continue
            t = max(0.0, 1.0 - d / 14.0)
            cp[x, y] = (255, 255, int(175 + 80 * t), int(225 * (t ** 1.5)))
    core = core.filter(ImageFilter.GaussianBlur(2))
    baked = Image.new('RGBA', (ncw * ncols, nch * nrows), (0, 0, 0, 0))
    for r in range(nrows):
        for c in range(ncols):
            fr = osrc.crop((c * ocw, r * och, (c + 1) * ocw, (r + 1) * och))
            px = fr.load()
            for y in range(och):
                for x in range(ocw):
                    rr, gg, bb, aa = px[x, y]
                    if aa:
                        px[x, y] = (min(255, int(rr * 1.45)),
                                    min(255, int(gg * 1.35)),
                                    min(255, int(bb * 1.2)), aa)
            ox, oy = c * ncw, r * nch
            baked.alpha_composite(glow, (ox, oy))
            # 彗头（源图 x≈0..15）对齐大格中心
            baked.alpha_composite(fr, (ox + hx - 8, oy + hy - 4))
            baked.alpha_composite(core, (ox, oy))
    baked.save(orb_path)

    sheet = Image.open(TILE_SRC).convert('RGBA')
    for name, (col, row) in TILE_CROPS.items():
        sheet.crop((col * 16, row * 16, col * 16 + 16, row * 16 + 16)).save(assets / name)
    for name, (cw, ch, cols, rows) in SHEETS.items():
        dump_json(assets / (name + '.meta'),
                  meta(SHEET_GUID[name], 'sprite',
                       {'cell': [cw, ch], 'frames': [cols, rows], 'slice': 'grid'}))
    for name, guid in (('floor.png', G['floor']), ('wall.png', G['wall']),
                       ('sword.png', G['sword_sprite'])):
        dump_json(assets / (name + '.meta'), meta(guid, 'sprite'))
    dump_json(assets / 'arena.tileset', {
        'schemaVersion': 1, 'name': 'combat-dungeon', 'cell': [CELL, CELL],
        'tiles': [
            {'sprite': G['floor'], 'solid': False, 'group': 0},
            {'sprite': G['wall'],  'solid': True,  'group': 0},
        ]}, pretty=True)
    dump_json(assets / 'arena.tileset.meta', meta(G['tileset'], 'tileset'))


def write_anim_assets():
    assets = ROOT / 'Assets'
    anim = assets / 'Animations'
    for key, fps, loop, frames in CLIP_DEFS:
        aid = CLIPS[key]
        dump_json(anim / (key + '.clip'), {
            'schemaVersion': 1, 'name': key, 'fps': fps, 'loop': loop,
            'frames': [{'sheet': SHEET_GUID[s], 'cell': c} for s, c in frames],
        }, pretty=True)
        dump_json(anim / (key + '.clip.meta'), meta(aid, 'clip'))
    for key, segs in ANI_DEFS:
        dump_json(anim / (key + '.ani'), {
            'schemaVersion': 1, 'name': key,
            'segments': [{'name': n, 'clip': CLIPS[c]} for n, c in segs],
        }, pretty=True)
        dump_json(anim / (key + '.ani.meta'), meta(G[key], 'animset'))


def rle(vals):
    out = []
    i = 0
    while i < len(vals):
        v = vals[i]
        j = i + 1
        while j < len(vals) and vals[j] == v:
            j += 1
        n = j - i
        out.append(str(v) if n == 1 else f'{n}x{v}')
        i = j
    return ';'.join(out)


def build_map(w, h):
    """边框 + 内部规则柱阵；返回 row-major grid 与连通性自检。"""
    g = [0] * (w * h)
    for x in range(w):
        g[x] = g[(h - 1) * w + x] = 1
    for y in range(h):
        g[y * w] = g[y * w + w - 1] = 1
    # 内墙柱阵：每 12 格一根 2x2 柱，中心留十字通道
    pillar = []
    for y in range(10, h - 8, 12):
        for x in range(10, w - 8, 12):
            for dy in range(2):
                for dx in range(2):
                    g[(y + dy) * w + x + dx] = 1
            pillar.append((x, y))
    # BFS 自检：玩家起点到所有可走格连通
    start = (h // 2) * w + w // 2
    seen = {start}
    queue = [start]
    while queue:
        i = queue.pop()
        x, y = i % w, i // w
        for nx, ny in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
            if 0 <= nx < w and 0 <= ny < h:
                ni = ny * w + nx
                if g[ni] == 0 and ni not in seen:
                    seen.add(ni)
                    queue.append(ni)
    walk = sum(1 for v in g if v == 0)
    if len(seen) != walk:
        raise SystemExit(f'map {w}x{h} not connected: {len(seen)}/{walk}')
    return g, pillar


def entity(components, scripts=None):
    d = {'components': components}
    if scripts:
        d['scripts'] = [{'class': c, 'guid': 0} for c in scripts]
    return d


def tf(x, y, scale=2.0):
    # 角色视觉放大 2×（原截图人物相对瓦片更大）；16×32 帧 → 32×64 世界像素
    return {'Transform2D': {'pos': [float(x), float(y)], 'rot': 0.0,
                            'scale': [scale, scale]}}


def scene_entities(w, h):
    cx, cy = w * CELL / 2.0, h * CELL / 2.0
    player = entity({
        **tf(cx, cy),
        'SpriteRenderer': {'colorRGBA': 0xFFFFFFFF, 'flags': 4, 'sortOrder': 10,
                           'sortingLayer': 0,
                           'spriteGuid': dec(G['player_sheet']), 'spriteId': 0},
        'Animator2D': {'clipId': dec(CLIPS['p_idle']) & 0xFFFFFFFF, 'time': 0.0,
                       'speed': 1.0, 'loop': 1, 'playOnStart': 1, 'curFrame': 0},
        'AnimGraph': {'controllerGuid': 0, 'setGuid': dec(G['player_ani'])},
        'Health': {'max': 100.0, 'cur': 100.0, 'iFrames': 0.0, 'iFrameWindow': 0.0},
        'Meta': {'guid': 0, 'layer': 0, 'prefabId': 0, 'tag': 'Player', 'team': 0},
        'Velocity': {'v': [0.0, 0.0]},
    }, scripts=['PlayerBrain'])
    director = entity({
        **tf(cx - 48, cy),
        'Meta': {'guid': 0, 'layer': 0, 'prefabId': 0, 'tag': 'Director', 'team': 0},
    }, scripts=['CombatDirector'])
    return [player, director]


def write_scenes():
    for tier, (dim, mobs) in TIER.items():
        grid, _ = build_map(dim, dim)
        doc = {
            'schemaVersion': 2,
            'name': f'Combat{tier}',
            'entities': scene_entities(dim, dim),
            'tilemap': {'w': dim, 'h': dim, 'cell': CELL,
                        'tileset': G['tileset'], 'tiles': rle(grid)},
        }
        name = 'Combat.scene' if tier == 'S' else f'Combat{tier}.scene'
        dump_json(ROOT / 'Scenes' / name, doc)


def write_script_metas():
    scripts = ROOT / 'Assets' / 'Scripts'
    scripts.mkdir(parents=True, exist_ok=True)
    ids = {
        'GameMain.cs': '7e5c500000000001', 'CombatConfig.cs': '7e5c500000000002',
        'CombatDirector.cs': '7e5c500000000003', 'PlayerBrain.cs': '7e5c500000000004',
        'MobBrain.cs': '7e5c500000000005', 'SwordSystems.cs': '7e5c500000000006',
        'EffectBrain.cs': '7e5c500000000008', 'Game.csproj': '7e5c500000000009',
        'OrbitSystems.cs': '7e5c50000000000a',
    }
    for name, guid in ids.items():
        dump_json(scripts / (name + '.meta'), meta(guid, 'script'))


def main():
    copy_assets()
    write_anim_assets()
    write_script_metas()
    write_scenes()
    dump_json(ROOT / 'project.lemon', {
        'schemaVersion': 1, 'name': 'combat-test', 'engineVersion': '0.5.0-m9',
        'guid': G['project'], 'entryScene': 'Scenes/Combat.scene',
    }, pretty=True)
    print('combat-test generated:', ROOT)
    for tier, (dim, mobs) in TIER.items():
        print(f'  tier={tier} map={dim}x{dim} mobs={mobs}')


if __name__ == '__main__':
    main()
