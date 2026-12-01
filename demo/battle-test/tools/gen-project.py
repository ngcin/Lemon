#!/usr/bin/env python3
"""battle-test 工程生成器（数据-only，不改引擎）。

从 TestDemo（yami-rpg-editor 工程，美术 CC0）拷最少素材，重打包成 6 张图集
（units / fx_blood / fx_zones / fx_proj / fx_hit / bullet），生成 41 个 clip、
子弹预制体、编队代理 prefab（SquadRed / SquadBlue：1 根 + 100 成员）、两个导演
场景（BattleSkills / BattleSquad）与项目清单；再按「运行当时」Assets/Scripts 下
的实际文件补 .meta（绝不改 .cs 本体），并产出 BattleAssetIds.g.cs（GUID 单源，
与主会话预置文件必须逐字节一致）。
重跑逐字节一致：所有 .meta 的 hash/importedAt 恒 0，JSON 键序固定；场景按编辑器
Save 的归一化形态（schemaVersion 3 紧凑、无尾换行）写，重跑不动盘上场景。

用法（在 Lemon/ 根）：
  python3 -I demo/battle-test/tools/gen-project.py [TestDemo/Assets 路径]
  缺省源 = /Users/ngcin/GameProjects/Games/TestDemo/Assets
"""
import json
import re
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]          # demo/battle-test
LEMON = ROOT.parents[1]                              # Lemon/（或 worktree 根）
DEFAULT_SRC = Path('/Users/ngcin/GameProjects/Games/TestDemo/Assets')
SRC = Path(sys.argv[1]) if len(sys.argv) > 1 else DEFAULT_SRC
BULLET_SRC = LEMON / 'demo/svr-test/Assets/bullet.png'

# ---- GUID 分配（16 hex；名字哈希推导——全宽/低 32 位两两唯一，重跑稳定）--------
# 与 combat-test 同款：FNV-1a 64（与引擎 Core/Fnv1a64.h 同算法），
# 避开低 32 位 < 0x10000 的零填充家族（guid-lint R5）。前缀 = 'battle-test/'。
def _fnv1a64(text):
    h = 0xcbf29ce484222325
    for b in text.encode('utf-8'):
        h = ((h ^ b) * 0x100000001b3) & 0xFFFFFFFFFFFFFFFF
    return h


def name_guid(name):
    h = _fnv1a64('battle-test/' + name)
    while h == 0 or (h & 0xFFFF0000) == 0:  # 零填充家族：确定性重哈希
        h = _fnv1a64(f'{h:016x}')
    return f'{h:016x}'


# 全部资产名（GUID 表的唯一真源；BattleAssetIds.g.cs 由本表渲染，改这里 = 改脚本侧常量）
SHEETS = ['units', 'fx_blood', 'fx_zones', 'fx_proj', 'fx_hit', 'bullet']
WALK = [f'walk_{i:02d}' for i in range(11)]
BLOOD = [f'blood_{i:02d}' for i in range(16)]
PROJ = [f'proj_{i:02d}' for i in range(8)]
SINGLE = ['fire_loop', 'smoke_loop', 'ring', 'spiral', 'fog', 'hit_once']

G = {
    'project':                    name_guid('project'),
    'project.lemon':              name_guid('project.lemon'),
    'README.md':                  name_guid('README.md'),
    'Prefabs/Bullet.prefab':      name_guid('Prefabs/Bullet.prefab'),
    'Prefabs/Bullet.prefab/entity': name_guid('Prefabs/Bullet.prefab/entity'),
    # 编队代理（squad A/B）：每边一个 1 根 + 100 成员的 prefab；只有根带 Meta（guid 在此发号）
    'Prefabs/SquadRed.prefab':    name_guid('Prefabs/SquadRed.prefab'),
    'Prefabs/SquadBlue.prefab':   name_guid('Prefabs/SquadBlue.prefab'),
    'Prefabs/SquadRed.prefab/root': name_guid('Prefabs/SquadRed.prefab/root'),
    'Prefabs/SquadBlue.prefab/root': name_guid('Prefabs/SquadBlue.prefab/root'),
}
G.update({f'Assets/{s}.png': name_guid(f'Assets/{s}.png') for s in SHEETS})
G.update({f'Assets/Animations/{c}.clip':
          name_guid(f'Assets/Animations/{c}.clip')
          for c in WALK + BLOOD + SINGLE + PROJ})

SHEET_GUID = {f'Assets/{s}.png': G[f'Assets/{s}.png'] for s in SHEETS}


def assert_guids_unique(script_guids):
    """全宽与低 32 位两两互异 + 非零填充家族（发号面防线，重跑即验）。"""
    full, low = {}, {}
    groups = [(f'G.{k}', v) for k, v in G.items()] + [
        (f'script {k}', v) for k, v in script_guids.items()]
    for label, g in groups:
        if len(g) != 16 or int(g, 16) == 0:
            raise SystemExit(f'bad guid: {label} = {g}')
        if g in full:
            raise SystemExit(f'guid full-width duplicate: {label} vs {full[g]} = {g}')
        lo = int(g, 16) & 0xFFFFFFFF
        if lo in low:
            raise SystemExit(f'guid low32 duplicate: {label} vs {low[lo]} = {g}')
        if lo < 0x10000:
            raise SystemExit(f'guid zero-padded low32 family: {label} = {g}')
        full[g], low[lo] = label, label


# ---- TestDemo 源文件定位：按「去掉哈希的文件名」精确 glob，必须恰好 1 个命中----
_SRC_PAT = re.compile(r'\.[0-9a-f]{16}\.png$')


def src_png(rel_dir, stem):
    """在 SRC/rel_dir 下找 `<stem>.<16hex>.png`，恰好 1 个命中，否则报错退出。"""
    d = SRC / rel_dir
    if not d.is_dir():
        raise SystemExit(f'source dir missing: {d}')
    pat = re.compile(re.escape(stem) + r'\.[0-9a-f]{16}\.png$')
    hits = sorted(p for p in d.iterdir() if pat.fullmatch(p.name))
    if len(hits) != 1:
        raise SystemExit(f'expected exactly 1 match for {rel_dir}/{stem}.<hash>.png, '
                         f'got {len(hits)}: ' + (', '.join(p.name for p in hits) or '(none)'))
    return hits[0]


def ding_blood_files():
    """ding blood 48 个 dingbats-*，按文件名排序（重跑稳定），由调用方隔 3 取 1。"""
    d = SRC / 'Particles/Basic/ding blood'
    if not d.is_dir():
        raise SystemExit(f'source dir missing: {d}')
    files = sorted(p for p in d.iterdir()
                   if re.compile(r'dingbats-\d+\.[0-9a-f]{16}\.png$').fullmatch(p.name))
    if len(files) != 48:
        raise SystemExit(f'ding blood: expected 48 dingbats-*.png, got {len(files)}')
    return files


# ---- 源尺寸断言（规格值；文件拿错立刻炸，不静默）------------------------------
def _check(img, w, h, label):
    if img.size != (w, h):
        raise SystemExit(f'{label}: expected {w}x{h}, got {img.size[0]}x{img.size[1]}')


def build_atlases():
    from PIL import Image
    assets = ROOT / 'Assets'
    assets.mkdir(parents=True, exist_ok=True)
    lanczos = Image.Resampling.LANCZOS
    nearest = Image.Resampling.NEAREST

    # units.png：128×352，格 16×32，8 列 × 11 行。
    # 第 0–5 行 = dungeon_monster_{0,1,2,4,5,9}（128×32 原样）；
    # 第 6–10 行 = dungeon_hero_{0,3,4,6,7}（144×32 取前 128 px 即前 8 帧）。
    MONSTERS, HEROES = [0, 1, 2, 4, 5, 9], [0, 3, 4, 6, 7]
    units = Image.new('RGBA', (128, 352), (0, 0, 0, 0))
    for t, n in enumerate(MONSTERS):
        im = Image.open(src_png('Dungeon Assets', f'dungeon_monster_{n}')).convert('RGBA')
        _check(im, 128, 32, f'dungeon_monster_{n}')
        units.paste(im, (0, t * 32))
    for i, n in enumerate(HEROES):
        im = Image.open(src_png('Dungeon Assets', f'dungeon_hero_{n}')).convert('RGBA')
        _check(im, 144, 32, f'dungeon_hero_{n}')
        units.paste(im.crop((0, 0, 128, 32)), (0, (len(MONSTERS) + i) * 32))
    units.save(assets / 'units.png')

    # fx_blood.png：256×256，格 64×64，4×4；排序后下标 0,3,…,45 共 16 个，LANCZOS。
    blood = Image.new('RGBA', (256, 256), (0, 0, 0, 0))
    for k, p in enumerate(ding_blood_files()[0:46:3]):
        im = Image.open(p).convert('RGBA')
        _check(im, 512, 512, p.name)
        blood.paste(im.resize((64, 64), lanczos), ((k % 4) * 64, (k // 4) * 64))
    blood.save(assets / 'fx_blood.png')

    # fx_zones.png：512×512，格 128×128，4×4；512×512 粒子图一律 LANCZOS 缩。
    # 0–7 fire / 8–11 smoke2 / 12 target_26 / 13 target_2 / 14 spiral_15 / 15 magic_particles_3
    zone_cells = [src_png('Particles/Color/fire', f'fire_{n}')
                  for n in (8, 12, 16, 20, 24, 28, 32, 36)]          # 按数字精确匹配
    zone_cells += [src_png('Particles/Complex/smoke', f'smoke2_{n}')
                   for n in (1, 8, 16, 24)]
    zone_cells += [src_png('Particles/Basic/targets', 'target_26'),
                   src_png('Particles/Basic/targets', 'target_2'),
                   src_png('Particles/Basic/spiral', 'spiral_15'),
                   src_png('Particles/Color/magic particles', 'magic_particles_3')]
    zones = Image.new('RGBA', (512, 512), (0, 0, 0, 0))
    for k, p in enumerate(zone_cells):
        im = Image.open(p).convert('RGBA')
        _check(im, 512, 512, p.name)
        zones.paste(im.resize((128, 128), lanczos), ((k % 4) * 128, (k // 4) * 128))
    zones.save(assets / 'fx_zones.png')

    # fx_proj.png：256×128，格 64×64，4 列 × 2 行（批文件写「256×64」与「格 64×64、
    # 4×2」自相矛盾——2 行 × 64 px 必须 128 高；引擎 TextureStore.cpp 对
    # 网格超出图面直接红字不切，256×64 会让 proj_00..07 八个 clip 全废，故取 256×128）。
    # 0,1 Spark 第 0、2 帧（63×32 居中不缩放）；2 Fire Ball 首段 68×54→64×51；
    # 3 Burn 首帧 45×90→32×64；4 Sword 首列 128×128→64×64；5 武器 16×32 NEAREST×2；
    # 6 muzzle_flash_18 / 7 energyball_4（512×512 LANCZOS）。
    proj = Image.new('RGBA', (256, 128), (0, 0, 0, 0))

    def paste_center(cell_img, k):
        proj.paste(cell_img, ((k % 4) * 64 + (64 - cell_img.width) // 2,
                              (k // 4) * 64 + (64 - cell_img.height) // 2))

    spark = Image.open(src_png('Skills/005 - Monster Skills/Skill Anims',
                               'Sprite - Spark')).convert('RGBA')
    _check(spark, 315, 32, 'Sprite - Spark')          # 5 帧 × 63
    paste_center(spark.crop((0, 0, 63, 32)), 0)
    paste_center(spark.crop((2 * 63, 0, 3 * 63, 32)), 1)
    fireball = Image.open(src_png('Skills/003 - Mage Skills/Skill Anims',
                                  'Sprite - Fire Ball')).convert('RGBA')
    _check(fireball, 680, 54, 'Sprite - Fire Ball')   # 10 段 × 68
    paste_center(fireball.crop((0, 0, 68, 54)).resize((64, 51), lanczos), 2)
    burn = Image.open(src_png('Skills/003 - Mage Skills/Skill Anims',
                              'Sprite - Fire Ball - Burn')).convert('RGBA')
    _check(burn, 630, 90, 'Sprite - Fire Ball - Burn')  # 14 帧 × 45
    paste_center(burn.crop((0, 0, 45, 90)).resize((32, 64), lanczos), 3)
    sword = Image.open(src_png('Skills/001 - Warrior Skills/Skill Anims',
                               'Sprite - Sword')).convert('RGBA')
    _check(sword, 768, 128, 'Sprite - Sword')         # 6 列 × 128
    paste_center(sword.crop((0, 0, 128, 128)).resize((64, 64), lanczos), 4)
    weapon = Image.open(src_png('Dungeon Assets/Dungeon Weapons',
                                'dungeon_weapon_22')).convert('RGBA')
    _check(weapon, 16, 32, 'dungeon_weapon_22')
    paste_center(weapon.resize((32, 64), nearest), 5)  # 箭类像素画 NEAREST 放大 2 倍
    muzzle = Image.open(src_png('Particles/Complex/muzzle flash',
                                'muzzle_flash_18')).convert('RGBA')
    _check(muzzle, 512, 512, 'muzzle_flash_18')
    paste_center(muzzle.resize((64, 64), lanczos), 6)
    energy = Image.open(src_png('Particles/Color/energyball', 'energyball_4')).convert('RGBA')
    _check(energy, 512, 512, 'energyball_4')
    paste_center(energy.resize((64, 64), lanczos), 7)
    proj.save(assets / 'fx_proj.png')

    # fx_hit.png：Spark Hit（224×32 = 7×32）像素画原样，不缩放。
    hit_src = src_png('Skills/005 - Monster Skills/Skill Anims', 'Sprite - Spark Hit')
    with Image.open(hit_src) as im:
        _check(im, 224, 32, 'Sprite - Spark Hit')
    shutil.copyfile(hit_src, assets / 'fx_hit.png')

    # bullet.png：16×16 单图，拷自 svr-test（只读源）。
    if not BULLET_SRC.is_file():
        raise SystemExit(f'missing bullet source: {BULLET_SRC}')
    shutil.copyfile(BULLET_SRC, assets / 'bullet.png')

    # 切片 .meta：sheet 名 → (cell 宽, 高, 列数, 行数)；bullet 为整图单帧，不切片。
    for name, (cw, ch, cols, rows) in {
        'units.png':   (16, 32, 8, 11),
        'fx_blood.png': (64, 64, 4, 4),
        'fx_zones.png': (128, 128, 4, 4),
        'fx_proj.png': (64, 64, 4, 2),
        'fx_hit.png':  (32, 32, 7, 1),
    }.items():
        dump_json(assets / (name + '.meta'),
                  meta(G[f'Assets/{name}'], 'sprite',
                       {'cell': [cw, ch], 'frames': [cols, rows], 'slice': 'grid'}))
    dump_json(assets / 'bullet.png.meta', meta(G['Assets/bullet.png'], 'sprite'))


def write_anim_assets():
    """41 个 clip（格式同 svr-test/Assets/hero-walk.clip；loop 必须 JSON 布尔）。"""
    assets = ROOT / 'Assets'
    anim = assets / 'Animations'
    anim.mkdir(parents=True, exist_ok=True)
    clip_defs = []
    for t in range(11):   # 单位行走：第 t 行第 4..7 格
        clip_defs.append((f'walk_{t:02d}', 10, True,
                          [('Assets/units.png', t * 8 + c) for c in (4, 5, 6, 7)]))
    for k in range(16):   # 血迹 16 形：fx_blood 第 k 格
        clip_defs.append((f'blood_{k:02d}', 1, False, [('Assets/fx_blood.png', k)]))
    clip_defs.append(('fire_loop', 10, True,
                      [('Assets/fx_zones.png', c) for c in range(8)]))
    clip_defs.append(('smoke_loop', 6, True,
                      [('Assets/fx_zones.png', c) for c in range(8, 12)]))
    clip_defs.append(('ring', 1, False, [('Assets/fx_zones.png', 12)]))
    clip_defs.append(('spiral', 1, False, [('Assets/fx_zones.png', 14)]))
    clip_defs.append(('fog', 1, False, [('Assets/fx_zones.png', 15)]))
    clip_defs.append(('hit_once', 28, False,
                      [('Assets/fx_hit.png', c) for c in range(7)]))
    for k in range(8):    # 弹体 8 形：fx_proj 第 k 格
        clip_defs.append((f'proj_{k:02d}', 1, False, [('Assets/fx_proj.png', k)]))
    if len(clip_defs) != 41:
        raise SystemExit(f'clip count {len(clip_defs)} != 41')
    for key, fps, loop, frames in clip_defs:
        dump_json(anim / (key + '.clip'), {
            'schemaVersion': 1, 'name': key, 'fps': fps, 'loop': loop,
            'frames': [{'sheet': SHEET_GUID[s], 'cell': c} for s, c in frames],
        }, pretty=True)
        dump_json(anim / (key + '.clip.meta'),
                  meta(G[f'Assets/Animations/{key}.clip'], 'clip'))


def write_prefab():
    """Bullet.prefab 仿 svr-test/Prefabs/Bullet.prefab（单行 JSON）。"""
    dump_json(ROOT / 'Prefabs' / 'Bullet.prefab', {
        'schemaVersion': 1, 'name': 'prefab',
        'entities': [{'components': {
            'Meta': {'guid': dec(G['Prefabs/Bullet.prefab/entity']), 'layer': 0,
                     'prefabId': 0, 'tag': 'Bullet', 'team': 0},
            'Projectile': {'damage': 8.0, 'hitRadius': 6.0, 'homing': 0,
                           'knockback': 40.0, 'lifetime': 2.0, 'pierce': 0,
                           'speed': 320.0},
            'SpriteRenderer': {'colorRGBA': 4294967295, 'flags': 4, 'sortOrder': 3,
                               'sortingLayer': 0,
                               'spriteGuid': dec(G['Assets/bullet.png']), 'spriteId': 0},
            'Transform2D': {'pos': [0.0, 0.0], 'rot': 0.0, 'scale': [0.2, 0.2]},
            'Velocity': {'v': [0.0, 0.0]},
        }}],
    })
    dump_json(ROOT / 'Prefabs' / 'Bullet.prefab.meta',
              meta(G['Prefabs/Bullet.prefab'], 'prefab'))
    write_squad_prefabs()


# ---- 编队代理 prefab（M9 S6 squad A/B）-------------------------------------
# 每边 1 队 = 1 个根（Meta/Transform2D/Hierarchy）+ 100 名成员（10×10 方阵）。
# 成员**不带** Meta / Health / Velocity / Shooter：不进命中候选、不进分离/AI，
# 只有 SpriteRenderer（队色烘进 colorRGBA）+ Animator2D（clipId 由导演运行时补写）
# + Hierarchy（父=根、next/prev 成链）。EntityRef 写成 "eN" = 档内实体下标（根 = e0，
# 成员 i = e(i+1)）——与 SceneArchive 的 EntityRef remap 语义一致。
SQUAD_MEMBERS = 100                       # 10 × 10（SquadBattle 默认 SquadMembersPerSquad）
SQUAD_COLS = 10
SQUAD_MEMBER_PITCH = (3.8, 4.0)           # 成员局部间距（同逐单位模式的 3.8×4 px 阵）
SQUAD_UNIT_SCALE = 0.25
SQUAD_UNIT_TYPES = [0, 2, 4, 6, 8]        # 5 种单位混排（怪物 0/2/4 + 英雄 6/8）
SQUAD_TINTS = {'Red': 0xFF6E6EFF, 'Blue': 0xFFFF8C6E}  # 同 BattleConfig.RedTint/BlueTint


def squad_member_type(i):
    """成员 i 的单位类型（0..10 = units 图集行号，取 SQUAD_UNIT_TYPES 之一）。
    与 Assets/Scripts/SquadBattle.cs 的 MemberType() 必须逐位一致：prefab 档的
    Animator2D.clipId 只能是 0（clipId 是运行时派生值），成员动画由导演按这个
    分布补写 walk clip。"""
    return SQUAD_UNIT_TYPES[(i * 3 + i // 7) % len(SQUAD_UNIT_TYPES)]


def squad_prefab(team):
    """根 + 100 成员；成员顺序 = Hierarchy 链序 = 成员序号 i（导演按链读句柄）。"""
    key = f'Prefabs/Squad{team}.prefab'
    tint = SQUAD_TINTS[team]
    entities = [{'components': {
        'Hierarchy': {'firstChild': 'e1', 'next': None, 'parent': None, 'prev': None},
        'Meta': {'guid': dec(G[f'{key}/root']), 'layer': 0, 'prefabId': 0,
                 'tag': 'Squad', 'team': 0},   # team 出生时由导演覆盖
        'Transform2D': {'pos': [0.0, 0.0], 'rot': 0.0, 'scale': [1.0, 1.0]},
    }}]
    for i in range(SQUAD_MEMBERS):
        col, row = i % SQUAD_COLS, i // SQUAD_COLS
        px = (col - (SQUAD_COLS - 1) * 0.5) * SQUAD_MEMBER_PITCH[0]
        py = (row - (SQUAD_COLS - 1) * 0.5) * SQUAD_MEMBER_PITCH[1]
        entities.append({'components': {
            'Animator2D': {'clipId': 0, 'curFrame': 0, 'loop': 1, 'playOnStart': 1,
                           'speed': 1.0, 'time': 0.0},
            'Hierarchy': {'firstChild': None,
                          'next': f'e{i + 2}' if i + 1 < SQUAD_MEMBERS else None,
                          'parent': 'e0',
                          'prev': f'e{i}' if i > 0 else None},
            'SpriteRenderer': {'colorRGBA': tint, 'flags': 4, 'sortOrder': 0,
                               'sortingLayer': 0,
                               'spriteGuid': dec(G['Assets/units.png']), 'spriteId': 0},
            'Transform2D': {'pos': [round(px, 4), round(py, 4)], 'rot': 0.0,
                            'scale': [SQUAD_UNIT_SCALE, SQUAD_UNIT_SCALE]},
        }})
    return {'schemaVersion': 1, 'name': 'prefab', 'entities': entities}


def write_squad_prefabs():
    for team in ('Red', 'Blue'):
        dump_json(ROOT / 'Prefabs' / f'Squad{team}.prefab', squad_prefab(team))
        dump_json(ROOT / 'Prefabs' / f'Squad{team}.prefab.meta',
                  meta(G[f'Prefabs/Squad{team}.prefab'], 'prefab'))


def write_scene():
    """两个导演场景与 svr-test/Scenes/Battle.scene 同构（场景无 .meta）。
    格式 = 编辑器 Save 归一化后的形态（schemaVersion 3 + 紧凑分隔符 + 无尾换行）：
    生成器重跑与盘上逐字节一致（旧版写 schema 2 + 空格分隔，编辑器打开即改写）。"""
    dump_scene(ROOT / 'Scenes' / 'BattleSkills.scene', {
        'schemaVersion': 3,
        'name': 'battle-skills',
        'entities': [_director_entity(1802026113000010001, 'BattleSkills')],
    })
    dump_scene(ROOT / 'Scenes' / 'BattleSquad.scene', {
        'schemaVersion': 3,
        'name': 'battle-squad',
        'entities': [_director_entity(1802026113000010002, 'SquadBattle')],
    })


def _director_entity(meta_guid, script_class):
    return {
        'components': {
            'Hierarchy': {'firstChild': None, 'next': None, 'parent': None, 'prev': None},
            'Meta': {'guid': meta_guid, 'layer': 0, 'prefabId': 0,
                     'tag': 'BattleDirector', 'team': 0},
            'Transform2D': {'pos': [0.0, 0.0], 'rot': 0.0, 'scale': [1.0, 1.0]},
        },
        'scripts': [{'class': script_class, 'guid': 0}],
    }


def collect_script_guids():
    """只为「运行当时」已存在的 Assets/Scripts/*.cs 与 Game.csproj 发号。"""
    scripts = ROOT / 'Assets' / 'Scripts'
    scripts.mkdir(parents=True, exist_ok=True)
    names = sorted(p.name for p in scripts.iterdir()
                   if p.is_file() and (p.name.endswith('.cs') or p.name == 'Game.csproj'))
    return {n: name_guid('Assets/Scripts/' + n) for n in names}


def write_script_metas(script_guids):
    scripts = ROOT / 'Assets' / 'Scripts'
    for name, guid in script_guids.items():
        dump_json(scripts / (name + '.meta'), meta(guid, 'script'))
    return list(script_guids)


def write_asset_ids():
    """BattleAssetIds.g.cs —— 与主会话预置文件逐字节一致（不一致即报错退出）；
    一致且已在盘上则跳过写入（另一子智能体并行在 Scripts/ 里干活，绝不碰 .cs）。"""
    target = ROOT / 'Assets/Scripts/BattleAssetIds.g.cs'
    cs = _asset_ids_text()
    if target.is_file():
        old = target.read_text(encoding='utf-8')
        if old == cs:
            print(f'  BattleAssetIds.g.cs: byte-identical, skipped write ({target})')
            return
        for i, (a, b) in enumerate(zip(old, cs)):
            if a != b:
                raise SystemExit(f'BattleAssetIds.g.cs mismatch at char {i}: '
                                 f'existing {a!r} vs generated {b!r}')
        raise SystemExit(f'BattleAssetIds.g.cs mismatch: existing {len(old)} chars '
                         f'vs generated {len(cs)} chars')
    target.write_text(cs, encoding='utf-8')
    print(f'  BattleAssetIds.g.cs: written ({target})')


def _asset_ids_text():
    def arr(items, key_fmt):
        lines = [f'        "{G[key_fmt.format(c)]}", // {c}' for c in items]
        return '\n'.join(lines)

    return f'''// <auto-generated by demo/battle-test/tools/gen-project.py — 勿手改；重跑逐字节一致 />
// 资产 GUID 单源：名字哈希（FNV-1a 64 of "battle-test/" + 相对路径，combat-test 同款）。
// 用法：Assets.SpriteOf(BattleAssetIds.UnitsSheet)；Anim.ClipId(BattleAssetIds.WalkClips[t])。
namespace Game;

public static class BattleAssetIds
{{
    public const string Project  = "{G['project']}";
    public const string BulletPrefab = "{G['Prefabs/Bullet.prefab']}";
    public const string SquadRedPrefab  = "{G['Prefabs/SquadRed.prefab']}";   // 编队代理（BattleSquad.scene）
    public const string SquadBluePrefab = "{G['Prefabs/SquadBlue.prefab']}";

    // 图集（6 张 PNG = 6 个纹理页；bullet 单页 = Prefab 引用，避免切片图集取格歧义）
    public const string UnitsSheet = "{G['Assets/units.png']}";     // cell 16x32, 8 列 x 11 行
    public const string FxBlood    = "{G['Assets/fx_blood.png']}";  // cell 64x64, 4 x 4
    public const string FxZones    = "{G['Assets/fx_zones.png']}";  // cell 128x128, 4 x 4
    public const string FxProj     = "{G['Assets/fx_proj.png']}";   // cell 64x64, 4 x 2
    public const string FxHit      = "{G['Assets/fx_hit.png']}";    // cell 32x32, 7 x 1
    public const string Bullet      = "{G['Assets/bullet.png']}";    // 16x16 单图（Bullet.prefab 用）

    // 单位行走：11 型（0..5 怪物 / 6..10 英雄），每型 = units 图集第 t 行第 4..7 格
    public static readonly string[] WalkClips = new[] {{
{arr(WALK, 'Assets/Animations/{}.clip')}
    }};

    // 血迹 16 形（单帧 clip，各指 fx_blood 第 k 格）
    public static readonly string[] BloodClips = new[] {{
{arr(BLOOD, 'Assets/Animations/{}.clip')}
    }};

    // 范围/旋风表现：fire_loop = fx_zones 0..7 格循环；smoke_loop = 8..11 格循环；ring/spiral/fog = 单帧 12/14/15 格
    public const string FireLoop  = "{G['Assets/Animations/fire_loop.clip']}";
    public const string SmokeLoop = "{G['Assets/Animations/smoke_loop.clip']}";
    public const string Ring      = "{G['Assets/Animations/ring.clip']}";
    public const string Spiral    = "{G['Assets/Animations/spiral.clip']}";
    public const string Fog       = "{G['Assets/Animations/fog.clip']}";

    // 受击火花：fx_hit 0..6 格单次播放
    public const string HitOnce   = "{G['Assets/Animations/hit_once.clip']}";

    // 弹体 8 形（单帧 clip，各指 fx_proj 第 k 格）：0,1 冲击波 / 2 火球 / 3 火球燃烧 / 4 飞剑 / 5 箭 / 6 冰锥 / 7 光球
    public static readonly string[] ProjClips = new[] {{
{arr(PROJ, 'Assets/Animations/{}.clip')}
    }};
}}
'''


def dump_json(path, obj, pretty=False):
    path.parent.mkdir(parents=True, exist_ok=True)
    text = json.dumps(obj, ensure_ascii=False, sort_keys=True,
                      indent=2 if pretty else None)
    path.write_text(text + '\n', encoding='utf-8')


def dump_scene(path, obj):
    """场景 = 编辑器 SceneArchive::Save 的归一化形态：紧凑分隔符、无尾换行。
    （生成器重跑与盘上逐字节一致；与 dump_json 的「单行 + 尾换行」不同。）"""
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(obj, ensure_ascii=False, sort_keys=True,
                               separators=(',', ':')), encoding='utf-8')


def meta(guid, typ, importer=None):
    d = {'guid': guid, 'hash': 0, 'importedAt': 0, 'type': typ}
    if importer is not None:
        d['importer'] = importer
    return d


def dec(hexstr):
    return int(hexstr, 16)


def main():
    script_guids = collect_script_guids()
    assert_guids_unique(script_guids)
    build_atlases()
    write_anim_assets()
    write_prefab()
    write_scene()
    write_script_metas(script_guids)
    dump_json(ROOT / 'project.lemon', {
        'schemaVersion': 1, 'name': 'battle-test', 'engineVersion': '0.5.0-m9',
        'guid': G['project'], 'entryScene': 'Scenes/BattleSkills.scene',
    }, pretty=True)
    # project.lemon / README.md 的 .meta 照 combat-test 同名文件形态（type generic）；
    # hash/importedAt 恒 0（编辑器首次导入后会改写为真值，生成器输出保持可重现）。
    dump_json(ROOT / 'project.lemon.meta', meta(G['project.lemon'], 'generic'))
    dump_json(ROOT / 'README.md.meta', meta(G['README.md'], 'generic'))
    write_asset_ids()
    print('battle-test generated:', ROOT)
    print(f'  src={SRC}')
    print(f'  scripts got .meta: {", ".join(script_guids) or "(none)"}')


if __name__ == '__main__':
    main()
