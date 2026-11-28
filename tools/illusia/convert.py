#!/usr/bin/env python3
"""Conversor do Illusia (Crônicas de Lumen) para um projeto do Motor Gráfico — etapa 1: sprites e fases.

Entrada:
  --repo    pasta do repositório illusia-2 (sprites, atlas, camadas do herói)
  --data    JSON exportado por dump.ts (fases, terreno gerado, NPCs)
  --drawn   PNGs desenhados por render.ts (construções da vila e portal)
  --out     pasta do projeto a criar (project.json + images/)
  --stages  fases a converter (padrão: a vila e a 1ª região); "all" = todas

Unidades: 1 px do Illusia = 1 px do motor; tiles de 16 px. A tela mostra 360 px de altura, como no jogo.
"""
import argparse
import json
import math
import os
import shutil
import sys
import zipfile

from PIL import Image, ImageEnhance

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from content import Content  # noqa: E402  (etapa 2: inimigos, itens, missões e diálogos)

TS = 16                      # tamanho do tile no motor
SHEET_FILES = ['atlas', 'scenery', 'powers', 'bosses', 'items', 'mythic']

# Blocos de pixel art por região (igual a src/game/art/ground.ts).
PX_TILES = {
    'village': ('b_grass', 'b_grass_fill', 'b_grass2'),
    'forest': ('b_grass2', 'b_grass2_fill', 'b_grass'),
    'swamp': ('b_purple', 'b_purple_fill', 'b_purple2'),
    'ruins': ('b_moss', 'b_moss_fill', 'b_carved'),
    'desert': ('b_sand', 'b_sand_fill', 'b_carved2'),
    'cave': ('b_purple2', 'b_purple2_fill', 'b_ice'),
    'snow': ('b_snowbrick', 'b_snowbrick_fill', 'b_ice'),
    'volcano': ('b_lava', 'b_lava2_fill', 'b_lava2'),
    'castle': ('b_brick', 'b_brick_fill', 'b_purplebrick'),
    'sky': ('b_grass', 'b_grass_fill', 'b_grass2'),
}
PANO = {'village': 'pano_forest', 'forest': 'pano_forest', 'swamp': 'pano_haunted', 'ruins': 'pano_ruins',
        'desert': 'pano_desert', 'cave': 'pano_cave', 'snow': 'pano_snow', 'volcano': 'pano_volcano',
        'castle': 'pano_castle', 'sky': 'pano_sky'}
WATER_RGBA = (70, 150, 210, 150)
LANDMARK_W = {'house': 100, 'clinic': 92, 'forge': 112, 'tower': 50, 'gate': 96}
CHEST_SPRITE = {1: 'chest', 2: 'chest_blue', 3: 'chest_red'}


class Project:
    def __init__(self, name):
        self.next = 1
        self.p = {'format': 1, 'name': name, 'nextId': 1, 'sheets': [], 'animations': [], 'sounds': [],
                  'objectTypes': [], 'items': [], 'quests': [], 'events': [], 'scenes': [], 'settings': {},
                  'scripts': [], 'dialogs': [], 'models': [], 'paths': [], 'cutscenes': [], 'skills': []}

    def id(self, prefix):
        self.next += 1
        return f'{prefix}_{self.next}'

    def sheet(self, name, file, w, h, fw, fh):
        s = {'id': self.id('sheet'), 'name': name, 'file': file, 'imgW': w, 'imgH': h, 'frameW': fw, 'frameH': fh}
        self.p['sheets'].append(s)
        return s

    def anim(self, name, sheet, frames, fps, loop=True):
        a = {'id': self.id('anim'), 'name': name, 'sheet': sheet['id'], 'frames': frames, 'fps': fps, 'loop': loop}
        self.p['animations'].append(a)
        return a['id']

    def otype(self, name, sheet, frame=0, scale=1.0, w=24, h=24, behaviors=None, anims=None, **extra):
        t = {'id': self.id('type'), 'name': name, 'sheet': sheet['id'] if sheet else '', 'frame': frame,
             'scale': round(scale, 4), 'w': w, 'h': h, 'behaviors': behaviors or [], 'anims': anims or {}, 'vars': {}}
        t.update(extra)
        self.p['objectTypes'].append(t)
        return t


class Converter:
    def __init__(self, args):
        self.args = args
        self.repo = args.repo
        self.data = json.load(open(args.data, encoding='utf-8'))
        self.atlas = json.load(open(os.path.join(self.repo, 'src/data/atlas.json'), encoding='utf-8'))
        self.sheets = {}
        self.out = args.out
        self.img_dir = os.path.join(self.out, 'images')
        self.proj = Project('Crônicas de Lumen')
        self.sprite_types = {}     # nome do sprite (decoração) -> tipo
        self.sprite_sheets = {}    # nome do sprite -> (sheet, nº de quadros)

    # ------------------------------------------------------------------ imagens
    def sheet_img(self, n):
        if n not in self.sheets:
            self.sheets[n] = Image.open(os.path.join(self.repo, 'public/sprites', SHEET_FILES[n] + '.webp')).convert('RGBA')
        return self.sheets[n]

    def frames_of(self, name):
        d = self.atlas[name]
        img = self.sheet_img(d.get('sheet', 0))
        return d, [(img.crop((x, y, x + w, y + h)), ax, ay) for x, y, w, h, ax, ay in d['frames']]

    def save(self, img, rel):
        path = os.path.join(self.out, rel)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        img.save(path, optimize=True)
        return rel

    def sprite_sheet(self, name):
        """Folha com os quadros do sprite lado a lado, todos com a âncora (pés) no meio da base."""
        if name in self.sprite_sheets:
            return self.sprite_sheets[name]
        d, frames = self.frames_of(name)
        left = max(ax for _, ax, _ in frames)
        right = max(im.width - ax for im, ax, _ in frames)
        half = max(left, right)
        above = max(ay for _, _, ay in frames)
        below = max(im.height - ay for im, _, ay in frames)
        fw, fh = int(math.ceil(half * 2)), int(math.ceil(above + below))
        strip = Image.new('RGBA', (fw * len(frames), fh), (0, 0, 0, 0))
        faces_left = d.get('faces', 1) == -1
        for i, (im, ax, ay) in enumerate(frames):
            if faces_left:   # o motor espera o desenho olhando para a direita
                im = im.transpose(Image.FLIP_LEFT_RIGHT)
                ax = im.width - ax
            strip.alpha_composite(im, (int(round(i * fw + half - ax)), int(round(above - ay))))
        rel = self.save(strip, f'images/sprites/{name}.png')
        sh = self.proj.sheet(name, rel, strip.width, strip.height, fw, fh)
        self.sprite_sheets[name] = (sh, len(frames), fh, below)
        return self.sprite_sheets[name]

    def deco_type(self, name, height=None, solid=False):
        """Tipo de decoração (sem colisão) com o sprite; altura = altura desejada em px (escala do desenho)."""
        key = (name, solid)
        if key in self.sprite_types:
            return self.sprite_types[key]
        if name not in self.atlas:
            return None
        sh, n, fh, _ = self.sprite_sheet(name)
        d = self.atlas[name]
        h0 = d['frames'][0][3]
        scale = (height / h0) if height else d.get('scale', 1)
        anims = {}
        if n > 1:
            anims['idle'] = self.proj.anim(name, sh, list(range(n)), 6)
        t = self.proj.otype(name, sh, 0, scale, w=max(8, int(d['frames'][0][2] * scale * 0.6)),
                            h=max(8, int(h0 * scale * 0.8)), anims=anims, minimap='hide')
        self.sprite_types[key] = t
        return t

    # ------------------------------------------------------------------ tileset por região
    def tileset(self, theme):
        """Tiles de 16 px recortados dos blocos da região (3 colunas = largura de 1 bloco de 48 px).

        Linhas: 0 grama acima do chão (sem colisão), 1 topo do chão, 2 logo abaixo, 3 recheio, 4 recheio escuro,
        5 topo da plataforma, 6-7 parte de baixo da plataforma, 8 água.
        """
        top_n, fill_n, plat_n = PX_TILES.get(theme, PX_TILES['forest'])

        def block(name, width):
            d, frames = self.frames_of(name)
            im = frames[0][0]
            h = max(1, round(width * im.height / im.width))
            return im.resize((width, h), Image.LANCZOS)

        W = 48
        top = block(top_n, W)
        fill = block(fill_n, W)
        # As frestas do recheio são transparentes: fundo com a cor média escurecida (sem riscos entre os tiles).
        avg = fill.convert('RGB').resize((1, 1), Image.BOX).getpixel((0, 0))
        backed = Image.new('RGBA', fill.size, tuple(int(c * 0.55) for c in avg) + (255,))
        fill = Image.alpha_composite(backed, fill)
        col = Image.new('RGBA', (W, 80), (0, 0, 0, 0))
        col.paste(backed.getpixel((0, 0)), (0, 16, W, 80))   # fundo sólido abaixo da linha do chão
        # recheio repetido a partir de logo abaixo do topo, depois o bloco do topo começando 8 px acima do chão
        y = 16 + top.height - 10
        while y < 80:
            col.alpha_composite(fill, (0, y))
            y += fill.height
        col.alpha_composite(top, (0, 8))
        fill_tile = Image.new('RGBA', (W, TS), (0, 0, 0, 0))
        y = 0
        while y < TS:
            fill_tile.alpha_composite(fill, (0, y))
            y += fill.height
        plat = block(plat_n, W)
        sheet = Image.new('RGBA', (W, TS * 9), (0, 0, 0, 0))
        sheet.alpha_composite(col.crop((0, 0, W, TS * 3)), (0, 0))          # linhas 0-2
        sheet.alpha_composite(fill_tile, (0, TS * 3))
        dark = ImageEnhance.Brightness(fill_tile).enhance(0.62)
        sheet.alpha_composite(dark, (0, TS * 4))
        pcrop = plat.crop((0, 0, W, min(plat.height, TS * 3)))
        sheet.alpha_composite(pcrop, (0, TS * 5))
        sheet.alpha_composite(Image.new('RGBA', (W, TS), WATER_RGBA), (0, TS * 8))
        rel = self.save(sheet, f'images/tiles/{theme}.png')
        sh = self.proj.sheet(f'Blocos ({theme})', rel, W, TS * 9, TS, TS)
        # colisão por tile: linha 0 (grama por cima), plataformas de baixo e água não colidem
        sh['tileCollision'] = {}
        for c in range(3):
            for r in (0, 6, 7, 8):
                sh['tileCollision'][str(r * 3 + c)] = 'none'
        return sh

    # ------------------------------------------------------------------ herói
    CLASS_INFO = {'warrior': ('Guerreiro', 'guerreiro', 'weapon_sword_comum'),
                  'mage': ('Maga', 'maga', 'weapon_staff_comum'),
                  'assassin': ('Assassino', 'assassino', 'weapon_dagger_comum')}

    def hero_look(self, cls):
        """Folha e animações da classe (camadas compostas com o equipamento inicial)."""
        lay = json.load(open(os.path.join(self.repo, 'spritesheets/layers.json'), encoding='utf-8'))
        name, slug, weapon = self.CLASS_INFO[cls]
        files = set(lay['files'][cls])
        # O personagem sempre veste o que está equipado: corpo + roupa comum + arma da classe.
        start = {'cape': None, 'body': 'body', 'face': 'face', 'hair': 'hair', 'pants': 'pants_comum',
                 'boots': 'boots_comum', 'armor': 'armor_comum', 'gloves': 'gloves_comum', 'weapon': weapon, 'halo': None}
        fw, fh = lay['frame']
        cols = lay['columns']
        feet_y = lay['feet'][1]
        base = None
        for part in lay['drawOrder']:
            f = start.get(part)
            if not f or f not in files:
                continue
            im = Image.open(os.path.join(self.repo, 'spritesheets', cls, f + '.png')).convert('RGBA')
            base = im if base is None else Image.alpha_composite(base, im)
        rows = base.height // fh
        # Corta cada quadro na linha dos pés (o motor apoia a base do quadro no chão) e tira o vazio de cima.
        top_cut = fh
        for r in range(rows):
            for c in range(cols):
                bb = base.crop((c * fw, r * fh, (c + 1) * fw, r * fh + feet_y)).getbbox()
                if bb:
                    top_cut = min(top_cut, bb[1])
        top_cut = max(0, top_cut - 2)
        nh = feet_y - top_cut
        sheet = Image.new('RGBA', (fw * cols, nh * rows), (0, 0, 0, 0))
        for r in range(rows):
            for c in range(cols):
                sheet.alpha_composite(base.crop((c * fw, r * fh + top_cut, (c + 1) * fw, r * fh + feet_y)), (c * fw, r * nh))
        rel = self.save(sheet, f'images/heroes/{slug}.png')
        sh = self.proj.sheet(name, rel, sheet.width, sheet.height, fw, nh)
        # altura do corpo no 1º quadro -> escala para 56 px na tela (DOLL_H do Illusia)
        bb = sheet.crop((0, 0, fw, nh)).getbbox()
        scale = 56.0 / (bb[3] - bb[1])
        anims = {}
        names = {'idle': 'idle', 'walk': 'run', 'jump': 'jump', 'fall': 'fall', 'attack': 'atk1', 'attack2': 'atk2',
                 'attack3': 'atk3', 'hurt': 'hurt'}
        by_name = {a['name']: a for a in lay['animations']}
        for state, an in names.items():
            a = by_name[an]
            anims[state] = self.proj.anim(f'{slug} {an}', sh, [a['row'] * cols + i for i in range(a['frames'])],
                                          max(a['fps'], 18) if an.startswith('atk') else a['fps'], a['loop'])
        return sh, scale, anims

    def hero(self):
        """Herói jogável (Guerreiro) e as aparências da Maga e do Assassino (para trocar de classe)."""
        sh, scale, anims = self.hero_look('warrior')
        w = self.data['world']
        behaviors = [
            {'type': 'platformer', 'speed': 140, 'accel': 2400, 'decel': 3000, 'gravity': w['gravity'],
             'jumpSpeed': w['jumpSpeed'], 'maxFall': 900, 'airControl': 1, 'coyote': 0.08, 'controlled': True,
             'stepUp': 18},
            {'type': 'health', 'max': 111, 'team': 'player', 'invulnTime': 0.8, 'destroyOnDeath': False},
            # combo de 3 golpes (o último bate 1,6×), como o ataque básico do Illusia
            {'type': 'meleeAttack', 'damage': 8, 'range': 30, 'duration': 0.3, 'cooldown': 0.12, 'combo': 3,
             'comboWindow': 0.45, 'finisherMul': 1.6},
            {'type': 'cameraFollow', 'smoothing': 8, 'offsetY': -20},
        ]
        hero = self.proj.otype('Guerreiro', sh, 0, scale, w=20, h=44, behaviors=behaviors, anims=anims, minimap='player')
        self.class_looks = {'warrior': hero}
        for cls in ('mage', 'assassin'):
            s2, sc2, an2 = self.hero_look(cls)
            self.class_looks[cls] = self.proj.otype(self.CLASS_INFO[cls][0] + ' (aparência)', s2, 0, sc2, w=20, h=44,
                                                    anims=an2, minimap='hide')
        return hero

    # ------------------------------------------------------------------ fases
    @staticmethod
    def seg_y(s, x):
        if s.get('y1') is None or s['x1'] == s['x0']:
            return s['y']
        k = max(0.0, min(1.0, (x - s['x0']) / (s['x1'] - s['x0'])))
        return s['y'] + (s['y1'] - s['y']) * k

    def ground_at(self, ground, x, width):
        cx = max(0, min(width - 0.01, x))
        for s in ground:
            if s['x0'] <= cx < s['x1']:
                return s['y']
        return ground[-1]['y']

    def convert_stage(self, st, hero_t, portal_types, tilesets, names):
        p = self.proj
        theme = st.get('theme', 'forest')
        width = st['width']
        cols = int(math.ceil(width / TS))
        rows = int(math.ceil(self.data['world']['height'] / TS))
        terr = st.get('terrain') or {}
        base = self.data['world']['baseGround']
        ground = terr.get('ground') or [{'x0': 0, 'x1': width, 'y': base}]
        if theme not in tilesets:
            tilesets[theme] = self.tileset(theme)
        ts = tilesets[theme]
        snap = lambda y: int(round(y / TS))

        g_tiles = [-1] * (cols * rows)     # chão (sólido)
        d_tiles = [-1] * (cols * rows)     # detalhes (grama por cima, parte de baixo das plataformas)
        p_tiles = [-1] * (cols * rows)     # plataformas (mão única)
        w_tiles = [-1] * (cols * rows)     # água
        tile = lambda row, c: row * 3 + (c % 3)
        surface = []
        for c in range(cols):
            r0 = snap(self.ground_at(ground, c * TS + TS / 2, width))
            surface.append(r0)
            for r in range(max(0, r0), rows):
                dd = r - r0
                g_tiles[r * cols + c] = tile(1 if dd == 0 else 2 if dd == 1 else 3 if dd < 5 else 4, c)
            if 0 < r0 <= rows:
                d_tiles[(r0 - 1) * cols + c] = tile(0, c)
        for pl in terr.get('platforms') or []:
            c0, c1 = int(pl['x0'] // TS), int(math.ceil(pl['x1'] / TS))
            for c in range(max(0, c0), min(cols, c1)):
                r = snap(self.seg_y(pl, c * TS + TS / 2))
                if 0 <= r < rows and r < surface[c]:
                    p_tiles[r * cols + c] = tile(5, c)
                    for k, row in ((1, 6), (2, 7)):
                        if r + k < surface[c] and d_tiles[(r + k) * cols + c] < 0:
                            d_tiles[(r + k) * cols + c] = tile(row, c)
        for wa in terr.get('water') or []:
            for c in range(max(0, int(wa['x0'] // TS)), min(cols, int(math.ceil(wa['x1'] / TS)))):
                for r in range(snap(wa['y']), surface[c]):
                    if 0 <= r < rows:
                        w_tiles[r * cols + c] = tile(8, c)

        sid = p.id('scene')
        lay = lambda name, kind, **kw: dict({'id': p.id('layer'), 'name': name, 'kind': kind, 'visible': True,
                                             'parallaxX': 1, 'parallaxY': 1, 'opacity': 1}, **kw)
        layers = []
        pano = PANO.get(theme)
        bg = '#4a9aa0'
        if pano and pano in self.atlas:
            psh, _, ph, _ = self.sprite_sheet(pano)
            # Céu = cor do topo do panorama; o panorama vai do alto da tela até um pouco abaixo da linha do chão
            # (a câmera segue o herói: o chão fica perto de 75% da altura da tela de 360 px).
            im = Image.open(os.path.join(self.out, psh['file'])).convert('RGB')
            top = im.crop((0, 0, im.width, 3)).resize((1, 1), Image.BOX).getpixel((0, 0))
            bg = '#%02x%02x%02x' % top
            # Preso ao mundo na vertical: a base fica logo abaixo da linha do chão (escondida pelo chão).
            sc = 320.0 / ph
            bottom = snap(base) * TS + 24
            layers.append(lay('Panorama', 'image', sheet=psh['id'], parallaxX=0.25, parallaxY=1, repeatX=True,
                              repeatY=False, offsetX=0, offsetY=round(bottom - ph * sc), scale=round(sc, 3)))
        objs_back = lay('Construções', 'objects', ySort=False)
        layers.append(objs_back)
        layers.append(lay('Detalhes', 'tiles', tileset=ts['id'], solid=False, oneWay=False, tiles=d_tiles))
        layers.append(lay('Plataformas', 'tiles', tileset=ts['id'], solid=True, oneWay=True, tiles=p_tiles))
        layers.append(lay('Chão', 'tiles', tileset=ts['id'], solid=True, oneWay=False, tiles=g_tiles))
        objs = lay('Objetos', 'objects', ySort=False)
        layers.append(objs)
        layers.append(lay('Água', 'tiles', tileset=ts['id'], solid=False, oneWay=False, tiles=w_tiles, opacity=0.85))

        inst = []
        uid = [0]

        def place(t, x, y, layer=objs, flip=False):
            uid[0] += 1
            inst.append({'uid': uid[0], 'type': t['id'], 'layer': layer['id'], 'x': round(x, 1), 'y': round(y, 1),
                         'z': 0, 'flip': flip, 'vars': {}})

        gy = lambda x: snap(self.ground_at(ground, x, width)) * TS
        for lm in st.get('landmarks') or []:
            t = self.landmark_type(lm)
            if t:
                place(t, lm['x'] + LANDMARK_W.get(lm['kind'], 100) / 2, snap(base) * TS + 4, objs_back)
        for dc in terr.get('decor') or []:
            t = self.deco_type(dc['name'], dc.get('h'))
            if t:
                place(t, dc['x'], snap(dc['y']) * TS, objs_back, flip=bool(dc.get('flip')))
        for ch in terr.get('chests') or []:
            t = self.deco_type(CHEST_SPRITE.get(ch.get('tier', 1), 'chest'), 22)
            if t:
                place(t, ch['x'], snap(ch['y']) * TS)
        for ld in terr.get('ladders') or []:
            t = self.ladder_type()
            y = snap(ld['bottom']) * TS
            top = snap(ld['top']) * TS
            while y > top:
                place(t, ld['x'], y)
                y -= 30
        for n in st.get('npcs') or []:
            npc = next((d for d in self.data['npcs'] if d['id'] == n['npcId']), None)
            if npc:
                t = self.npc_type(npc)
                if t:
                    place(t, n['x'], gy(n['x']), flip=n['x'] > st['spawn']['x'])
        for po in st.get('portals') or []:
            to = po['to']
            if to == '@map':
                # Portal do mapa do mundo: abre o menu de regiões e fases (diálogo montado na etapa 4).
                if self.map_portal is None:
                    self.map_portal = self.portal_type('Mapa do mundo')
                place(self.map_portal, po['x'], gy(po['x']))
                continue
            if to not in names:
                continue
            t = portal_types.get(to)
            if t is None:
                t = portal_types[to] = self.portal_type(names[to])
            if po.get('requiresClear'):
                self.portal_rules.append((t, st['id']))
            place(t, po['x'], gy(po['x']))
        scene_enemies = self.content.place_waves(st, place, gy)
        place(hero_t, st['spawn']['x'], gy(st['spawn']['x']))

        scene = {'id': sid, 'name': st['name'], 'cols': cols, 'rows': rows, 'tileSize': TS, 'bgColor': bg,
                 'level': st.get('level', 1),
                 'viewHeight': 360, 'music': '', 'nextUid': uid[0] + 1, 'projection': 'ortho', 'layers': layers,
                 'instances': inst, '_enemies': scene_enemies}
        p.p['scenes'].append(scene)
        return scene

    def first_stage_after(self, sid):
        ids = [s['id'] for s in self.selected]
        return next((i for i in ids if i != self.data['startStage']), sid)

    def landmark_type(self, lm):
        key = lm['kind'] + (str(lm.get('variant', 0)) if lm['kind'] == 'house' else '')
        if key in self.sprite_types:
            return self.sprite_types[key]
        src = os.path.join(self.args.drawn, key + '.png')
        if not os.path.exists(src):
            return None
        im = Image.open(src).convert('RGBA')
        bb = im.getbbox()
        # base do desenho = 6 px acima da borda de baixo (render.ts); centraliza na largura
        rel = self.save(im, f'images/structures/{key}.png')
        sh = self.proj.sheet(key, rel, im.width, im.height, im.width, im.height - 2)
        t = self.proj.otype({'house': 'Casa', 'clinic': 'Clínica', 'forge': 'Forja', 'tower': 'Torre',
                             'gate': 'Portão'}.get(lm['kind'], lm['kind']), sh, 0, 1.0, w=40, h=40, minimap='hide')
        self.sprite_types[key] = t
        return t

    def ladder_type(self):
        if 'ladder' in self.sprite_types:
            return self.sprite_types['ladder']
        sh, n, fh, _ = self.sprite_sheet('o_ladder')
        t = self.proj.otype('Escada', sh, 0, 0.5, w=16, h=30,
                            behaviors=[{'type': 'ladder', 'climbSpeed': 90}], minimap='hide')
        self.sprite_types['ladder'] = t
        return t

    def npc_type(self, npc):
        key = 'npc:' + npc['id']
        if key in self.sprite_types:
            return self.sprite_types[key]
        if npc.get('sprite') not in self.atlas:
            return None
        sh, n, fh, _ = self.sprite_sheet(npc['sprite'])
        d = self.atlas[npc['sprite']]
        sc = d.get('scale', 0.55)
        t = self.proj.otype(npc['name'], sh, 0, sc, w=24, h=int(d['frames'][0][3] * sc * 0.9), minimap='npc')
        self.sprite_types[key] = t
        return t

    def portal_type(self, dest_name):
        if 'portal_sheet' not in self.sprite_types:
            im = Image.open(os.path.join(self.args.drawn, 'portal.png')).convert('RGBA')
            rel = self.save(im, 'images/structures/portal.png')
            sh = self.proj.sheet('Portal', rel, im.width, im.height, 64, im.height - 6)
            self.sprite_types['portal_sheet'] = (sh, self.proj.anim('portal girando', sh, list(range(im.width // 64)), 10))
        sh, an = self.sprite_types['portal_sheet']
        return self.proj.otype('Portal → ' + dest_name, sh, 0, 1.0, w=28, h=56, anims={'idle': an}, minimap='goal')

    # ------------------------------------------------------------------ tudo
    def run(self):
        if os.path.exists(self.out):
            shutil.rmtree(self.out)
        os.makedirs(self.img_dir)
        stages = self.data['stages']
        if self.args.stages == 'all':
            sel = stages
        else:
            want = self.args.stages.split(',')
            sel = [s for s in stages if s['id'] in want]
        self.selected = sel
        hero_t = self.hero()
        self.content = Content(self)
        self.portal_rules = []
        self.map_portal = None
        tilesets, portal_types = {}, {}
        p = self.proj
        # ids das cenas primeiro (os portais apontam para elas)
        names = {s['id']: s['name'] for s in sel}
        scenes = {}
        for st in sel:
            scenes[st['id']] = self.convert_stage(st, hero_t, portal_types, tilesets, names)
        # Regras dos portais: perto do portal, botão ✋ (Ação 1) ou ↑ leva à fase.
        for to, t in portal_types.items():
            for inp in ('action1', 'up'):
                p.p['events'].append({
                    'id': p.id('ev'), 'name': f'{t["name"]} ({inp})', 'enabled': True, 'scene': '',
                    'trigger': {'type': 'button', 'input': inp},
                    'conditions': [{'type': 'touching', 'target': 'player', 'object': t['id'], 'negate': False}],
                    'actions': [{'type': 'goToScene', 'scene': scenes[to]['id'], 'transition': 'default'}]})
        self.content.build(scenes, sel, self.portal_rules)
        for sc in scenes.values():
            sc.pop('_enemies', None)
        start = scenes.get(self.data['startStage']) or next(iter(scenes.values()))
        p.p['settings'] = {'startScene': start['id'],
                           'transition': {'type': 'fade', 'seconds': 0.6, 'color': '#000000'},
                           'title': {'enabled': True, 'title': 'Crônicas de Lumen', 'subtitle': 'Illusia no Motor Gráfico',
                                     'bgColor': '#1e3a5f'}}
        p.p['touchControls'] = [
            {'label': '◀', 'action': 'left', 'x': 0.08, 'y': 0.82, 'r': 0.085},
            {'label': '▶', 'action': 'right', 'x': 0.22, 'y': 0.82, 'r': 0.085},
            {'label': '▲', 'action': 'jump', 'x': 0.90, 'y': 0.78, 'r': 0.09},
            {'label': '⚔', 'action': 'attack', 'x': 0.77, 'y': 0.86, 'r': 0.075},
            {'label': '✋', 'action': 'action1', 'x': 0.90, 'y': 0.55, 'r': 0.065},
            # poderes (com a recarga desenhada no botão)
            {'label': '①', 'action': 'skill1', 'x': 0.66, 'y': 0.72, 'r': 0.055},
            {'label': '②', 'action': 'skill2', 'x': 0.70, 'y': 0.56, 'r': 0.055},
            {'label': '③', 'action': 'skill3', 'x': 0.79, 'y': 0.45, 'r': 0.055},
            {'label': '④', 'action': 'skill4', 'x': 0.80, 'y': 0.64, 'r': 0.055},
        ]
        p.p['nextId'] = p.next + 1
        with open(os.path.join(self.out, 'project.json'), 'w', encoding='utf-8') as f:
            json.dump(p.p, f, ensure_ascii=False, separators=(',', ':'))
        if self.args.zip:
            with zipfile.ZipFile(self.args.zip, 'w', zipfile.ZIP_DEFLATED) as z:
                for root, _, files in os.walk(self.out):
                    for fn in files:
                        full = os.path.join(root, fn)
                        z.write(full, os.path.relpath(full, self.out))
        print(f'fases: {len(sel)}  tipos: {len(p.p["objectTypes"])}  folhas: {len(p.p["sheets"])}')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--repo', required=True)
    ap.add_argument('--data', required=True)
    ap.add_argument('--drawn', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--zip')
    ap.add_argument('--stages', default='all')
    Converter(ap.parse_args()).run()


if __name__ == '__main__':
    main()
