"""Etapa 2 do conversor do Illusia: inimigos comuns, ouro e EXP, fases vencidas (portal liberado), itens e
equipamentos, missões dos NPCs e diálogos (loja, cura e missões com ramos)."""
import math
import re

from PIL import Image

PLAYER = {'hp': 111, 'atk': 11.5, 'def': 3.5}   # Guerreiro nível 1 (stats.ts)
MELEE_BASE = 8                                    # dano do golpe sem arma (a Espada de Treino soma +4)
DEF_WEIGHT = 0.9
ICON = 32


def base_damage(atk, df, mul=1.0):
    """Mesma fórmula do Illusia (stats.ts): a² / (a + defesa × 0,9)."""
    a = atk * mul
    return max(1.0, a * a / (a + max(0.0, df) * DEF_WEIGHT))


def monster_level(n):
    return n if n <= 5 else n + 2


def var_name(s):
    return re.sub(r'[^a-z0-9_]', '_', s.lower())


class Content:
    def __init__(self, conv):
        self.c = conv
        self.p = conv.proj
        self.d = conv.data
        self.enemies = {e['id']: e for e in self.d['enemies']}
        self.regions = self.d['regions']
        self.enemy_types = {}       # id do inimigo -> tipo do motor
        self.enemy_region = {}      # id do inimigo -> região (0..8)
        self.icon_cells = []        # (nome do sprite no atlas) na folha de ícones
        self.icon_sheet = None
        self.items = {}             # id -> item do motor
        self.events = self.p.p['events']

    # ------------------------------------------------------------------ inimigos
    def is_common(self, eid):
        """Inimigo das ondas que entra no projeto (comuns e chefes da campanha; os míticos de evento ficam de fora)."""
        e = self.enemies.get(eid)
        return e is not None and not eid.startswith('my_')

    def region_of_stage(self, st):
        return st.get('region')

    def enemy_type(self, eid, region):
        """Tipo do motor para o inimigo comum, com os atributos no meio da região (fase 5)."""
        if eid in self.enemy_types:
            return self.enemy_types[eid]
        e = self.enemies[eid]
        level = monster_level(region * 10 + 5)
        sc = self.d['enemyLevels'][eid][level - 1]
        sprite = e.get('sprite')
        if not sprite or sprite not in self.c.atlas:
            return None
        sh, n, fh, _ = self.c.sprite_sheet(sprite)
        ad = self.c.atlas[sprite]
        scale = ad.get('scale', 1) * e.get('spriteScale', 1)
        h0 = ad['frames'][0][3]
        # vida: quantos golpes o Guerreiro nível 1 precisa, igual ao Illusia
        player_hit = base_damage(PLAYER['atk'], sc['armor'])
        hp = max(1, round(sc['hp'] / player_hit * (MELEE_BASE + 4)))
        contact = max(1, round(base_damage(sc['atk'], PLAYER['def'])))
        flyer = e['shape'] == 'flyer'
        anims = {}
        if n > 1:
            an = self.p.anim(e['name'], sh, list(range(n)), 8)
            anims = {'idle': an, 'walk': an}
        if e.get('bossAnim'):
            # Chefe: uma animação por estado (prancha de chefes), desenhado a 0,8 da altura do sprite como no jogo.
            scale *= 0.8
            for state, key in (('idle', 'idle'), ('walk', 'walk'), ('attack', 'atk1'), ('attack2', 'atk2'),
                               ('attack3', 'atk3'), ('hurt', 'hit')):
                name = f'boss_{e["bossAnim"]}_{key}'
                if name in self.c.atlas:
                    s2, n2, _, _ = self.c.sprite_sheet(name)
                    anims[state] = self.p.anim(f'{e["name"]} {key}', s2, list(range(n2)), 6 if key in ('idle', 'walk') else 8,
                                               key in ('idle', 'walk'))
        beh = [
            {'type': 'enemyAI', 'mode': 'patrolChase', 'speed': round(e['speed'] * 0.6), 'chaseSpeed': e['speed'],
             'chaseRange': 220, 'gravity': 0 if flyer else 1500, 'turnAtLedges': True, 'targetType': '',
             'contactDamage': contact, 'knockback': 220, 'pathfinding': False, 'needSight': False},
            {'type': 'health', 'max': hp, 'team': 'enemy', 'invulnTime': 0.25, 'destroyOnDeath': True},
            # RPG: atributos do Illusia no nível 1; a fase dá o nível (vida, ataque e EXP crescem pela curva do jogo)
            {'type': 'rpgEnemy', 'hp': e['hp'], 'atk': e['atk'], 'def': e['def'], 'exp': round(e['exp'] * 1.2, 2),
             'gold': e['gold'], 'boss': bool(e.get('boss')), 'enrage': bool(e.get('enrage'))},
        ]
        # Habilidades dos chefes (com aviso antes), com os efeitos da prancha do chefe (bfx_<chefe>_N).
        for k, ab in enumerate(e.get('abilities') or []):
            b = {'type': 'enemyAbility', 'kind': ab['kind'], 'cooldown': ab.get('cooldown', 6), 'windup': ab.get('windup', 0.8),
                 'damageMul': ab.get('damageMul', 1.5), 'radius': ab.get('radius', 80), 'speed': ab.get('speed', 400),
                 'range': ab.get('range', 300), 'count': ab.get('count', 3), 'spread': ab.get('spread', 0.3), 'fx': '',
                 'summon': ''}
            if ab['kind'] == 'shoot':
                b['radius'] = 10
            if ab['kind'] == 'charge':
                b['range'] = 260
            if ab['kind'] == 'summon':
                st = self.enemy_type(ab['enemyId'], region)
                b['summon'] = st['id'] if st else ''
            fxn = f'bfx_{e["bossAnim"]}_{k}' if e.get('bossAnim') else ''
            if fxn in self.c.atlas and ab['kind'] in ('slam', 'shoot'):
                s3, n3, _, _ = self.c.sprite_sheet(fxn)
                b['fx'] = self.p.anim(f'{e["name"]} golpe {k + 1}', s3, list(range(n3)), 8, False)
                fw = s3['frameW']
                b['fxScale'] = round(max(0.4, (ab.get('radius', 80) * 2 if ab['kind'] == 'slam' else 40) / fw), 2)
            beh.append(b)
        if e.get('boss'):
            beh[0]['chaseRange'] = 320
            beh[0]['turnAtLedges'] = True
        t = self.p.otype(e['name'], sh, 0, scale, w=max(10, round(e['radius'] * 1.6)),
                         h=max(10, round(min(h0 * scale * 0.85, e['radius'] * 2.4))), behaviors=beh, anims=anims,
                         minimap='enemy', shadow=False)
        t['vars'] = {'ouro': round(sc['gold']), 'exp': round(sc['exp'])}
        self.enemy_types[eid] = t
        self.enemy_region[eid] = region
        return t

    def place_waves(self, st, place, gy):
        """Inimigos das ondas (chefes incluídos) espalhados logo depois do ponto onde a onda começava."""
        region = st.get('region')
        if region is None:
            return 0
        n = 0
        for w in st.get('waves') or []:
            k = 0
            for grp in w['enemies']:
                if not self.is_common(grp['enemyId']):
                    continue
                t = self.enemy_type(grp['enemyId'], region)
                if t is None:
                    continue
                for _ in range(grp['count']):
                    x = min(st['width'] - 140, w['triggerX'] + 140 + k * 55)
                    y = gy(x) - (90 if self.enemies[grp['enemyId']]['shape'] == 'flyer' else 0)
                    place(t, x, y, flip=True)
                    k += 1
                    n += 1
        return n

    # ------------------------------------------------------------------ ícones e itens
    def icon(self, sprite):
        if sprite not in self.c.atlas:
            return 0
        if sprite not in self.icon_cells:
            self.icon_cells.append(sprite)
        return self.icon_cells.index(sprite)

    def build_icon_sheet(self):
        cols = 16
        rows = max(1, math.ceil(len(self.icon_cells) / cols))
        img = Image.new('RGBA', (cols * ICON, rows * ICON), (0, 0, 0, 0))
        for i, name in enumerate(self.icon_cells):
            _, frames = self.c.frames_of(name)
            im = frames[0][0]
            k = min((ICON - 2) / im.width, (ICON - 2) / im.height)
            im = im.resize((max(1, round(im.width * k)), max(1, round(im.height * k))), Image.LANCZOS)
            img.alpha_composite(im, ((i % cols) * ICON + (ICON - im.width) // 2, (i // cols) * ICON + (ICON - im.height) // 2))
        rel = self.c.save(img, 'images/items/icones.png')
        self.icon_sheet['file'] = rel
        self.icon_sheet['imgW'], self.icon_sheet['imgH'] = img.width, img.height

    def item(self, iid, name, sprite, **extra):
        if iid in self.items:
            return self.items[iid]
        it = {'id': iid, 'name': name, 'sheet': self.icon_sheet['id'], 'frame': self.icon(sprite)}
        it.update(extra)
        self.p.p['items'].append(it)
        self.items[iid] = it
        return it

    def bag_item(self, bid):
        b = next((x for x in self.d['bagItems'] if x['id'] == bid), None)
        if b is None:
            return None
        extra = {}
        m = re.search(r'Recupera (\d+)% da vida', b['description'])
        if b['kind'] == 'potion' and (m or 'toda a vida' in b['description'] or 'Vida e MP cheios' in b['description']):
            pct = int(m.group(1)) if m else 100
            extra = {'usable': True, 'heal': round(PLAYER['hp'] * pct / 100), 'consume': True}
        return self.item(b['id'], b['name'], 'it_' + b['id'], **extra)

    def equip_item(self, eid):
        e = next((x for x in self.d['equipment'] if x['id'] == eid), None)
        if e is None:
            return None
        icon = e.get('icon') or 'icon_' + e['id']
        # ataque da peça soma no golpe; vida soma na vida máxima (defesa, crítico e MP: etapa 3)
        return self.item(e['id'], e['name'], icon, slot=e['slot'], damage=e.get('atk', 0), maxHp=e.get('hp', 0))

    # ------------------------------------------------------------------ regras
    def rule(self, name, trigger, conds, acts, scene=''):
        self.events.append({'id': self.p.id('ev'), 'name': name, 'enabled': True, 'scene': scene,
                            'trigger': trigger, 'conditions': conds, 'actions': acts})

    @staticmethod
    def gvar(name, op, value):
        return {'type': 'globalVar', 'name': name, 'op': op, 'value': value, 'negate': False}

    # ------------------------------------------------------------------ tudo
    def build(self, scenes, stages, portal_rules):
        p = self.p
        self.icon_sheet = p.sheet('Ícones', 'images/items/icones.png', 32, 32, ICON, ICON)
        gold = self.item('ouro', 'Ouro', 'it_coin')
        self.items['ouro'] = gold
        for b in self.d['bagItems']:
            if b['kind'] in ('potion', 'quest'):
                self.bag_item(b['id'])
        start_eq = self.equip_item('training_sword')

        # Ouro, EXP e "restam" ao derrotar cada inimigo comum.
        for eid, t in self.enemy_types.items():
            # EXP e ouro são do RPG (automáticos); a regra só conta os inimigos que faltam na fase.
            self.rule(f'Derrotou {t["name"]}', {'type': 'death', 'object': t['id']}, [],
                      [{'type': 'addGlobal', 'name': 'restam', 'amount': -1}])
            for dr in self.enemies[eid].get('drops') or []:
                it = self.equip_item(dr['itemId']) or self.bag_item(dr['itemId'])
                if it:
                    self.rule(f'{t["name"]} deixa {it["name"]}', {'type': 'death', 'object': t['id']},
                              [{'type': 'chance', 'percent': round(dr['chance'] * 100, 1), 'negate': False}],
                              [{'type': 'addItem', 'item': it['id'], 'amount': 1},
                               {'type': 'message', 'text': f'Você achou: {it["name"]}!', 'seconds': 2.5}])

        # Fases vencidas: todos os inimigos derrotados libera o portal da próxima fase.
        for st in stages:
            sc = scenes[st['id']]
            n = sc.get('_enemies', 0)
            if n <= 0:
                continue
            v = 'venceu_' + st['id']
            self.rule(f'{st["name"]}: contar inimigos', {'type': 'start'}, [],
                      [{'type': 'setGlobal', 'name': 'restam', 'value': n}], scene=sc['id'])
            self.rule(f'{st["name"]}: fase vencida', {'type': 'everyFrame'},
                      [self.gvar('restam', '<=', 0), self.gvar(v, '<', 1)],
                      [{'type': 'setGlobal', 'name': v, 'value': 1},
                       {'type': 'message', 'text': 'Fase vencida! O portal para a próxima está aberto.', 'seconds': 3}],
                      scene=sc['id'])
        # Portais que pedem a fase vencida: trava + aviso.
        for (portal_t, from_sid) in portal_rules:
            v = 'venceu_' + from_sid
            for ev in self.events:
                if any(c.get('object') == portal_t['id'] for c in ev['conditions']) and ev['actions'] and \
                        ev['actions'][0]['type'] == 'goToScene':
                    ev['conditions'].append(self.gvar(v, '>=', 1))
            self.rule(f'{portal_t["name"]}: trancado', {'type': 'button', 'input': 'action1'},
                      [{'type': 'touching', 'target': 'player', 'object': portal_t['id'], 'negate': False},
                       self.gvar(v, '<', 1)],
                      [{'type': 'message', 'text': 'Derrote todos os monstros da fase para abrir este portal.', 'seconds': 2.5}])

        # Herói derrotado: volta à vila com a vida cheia (como no Illusia).
        hero = next(t for t in p.p['objectTypes'] if t['name'] == 'Guerreiro')
        village = next((scenes[s['id']] for s in stages if s['id'] == self.d['startStage']), None)
        acts = [{'type': 'message', 'text': 'Você foi derrotado... de volta à vila.', 'seconds': 3}]
        acts.append({'type': 'goToScene', 'scene': village['id'], 'transition': 'fade'} if village else
                    {'type': 'restartScene', 'transition': 'fade'})
        self.rule('Herói derrotado', {'type': 'death', 'object': hero['id']}, [], acts)
        # Começo do jogo: Espada de Treino equipada.
        self.rule('Equipamento inicial', {'type': 'start'}, [{'type': 'item', 'item': start_eq['id'], 'op': '<', 'value': 1,
                                                               'negate': False}],
                  [{'type': 'addItem', 'item': start_eq['id'], 'amount': 1}, {'type': 'equip', 'item': start_eq['id']}])

        self.rpg()
        self.quests_and_npcs(scenes, stages)
        self.world_map(scenes, stages)
        self.music(scenes, stages)
        self.build_icon_sheet()

        # HUD: vida em barra, ouro, EXP, missões e minimapa.
        p.p['hud'] = {'elements': [
            {'kind': 'level', 'x': 0.02, 'y': 0.02, 'size': 0.9, 'color': '#ffffff'},
            {'kind': 'health', 'style': 'bar', 'label': 'Vida', 'x': 0.02, 'y': 0.075, 'size': 1.1, 'color': '#ff5a6e'},
            {'kind': 'mp', 'label': 'MP', 'x': 0.02, 'y': 0.125, 'size': 1.0, 'color': '#4f8dff'},
            {'kind': 'exp', 'label': 'EXP', 'x': 0.02, 'y': 0.17, 'size': 0.8, 'color': '#9fe07a'},
            {'kind': 'item', 'item': 'ouro', 'label': 'Ouro', 'x': 0.02, 'y': 0.215, 'size': 0.9, 'color': '#ffd36b'},
            {'kind': 'quests', 'x': 0.55, 'y': 0.03, 'size': 0.8, 'color': '#ffffff'},
            {'kind': 'minimap', 'x': 0.80, 'y': 0.12, 'size': 0.9, 'color': '#ffffff', 'explore': False, 'reveal': 6}]}

    # ------------------------------------------------------------------ RPG: classes e poderes
    KIND_MAP = {'melee': 'slash', 'dash': 'dash', 'projectile': 'projectile', 'aoe': 'area', 'blast': 'area',
                'strike': 'area', 'erupt': 'rain', 'rain': 'rain', 'heal': 'heal', 'shield': 'shield', 'cloud': 'area',
                'empower': 'fury'}
    CLASS_NUM = {'warrior': 1, 'mage': 2, 'assassin': 3}

    def starter_weapon(self, cls):
        kind = self.d['classWeapon'][cls]
        if cls == 'warrior':
            return 'training_sword'
        cands = [e for e in self.d['equipment'] if e['slot'] == 'weapon' and e.get('weaponKind') == kind
                 and not e.get('dropOnly') and not e.get('passOnly') and e.get('price', 0) > 0]
        cands.sort(key=lambda e: e['price'])
        return cands[0]['id'] if cands else 'training_sword'

    def rpg(self):
        p = self.p
        # Poderes: os 24 do Illusia, com o efeito mais parecido da engine e a animação do jogo (fx2_<id>).
        for c in self.d['classes']:
            for s in c['skills']:
                kind = self.KIND_MAP.get(s['kind'], 'slash')
                fx_anim, fw = '', 80
                fxname = s.get('fx') or 'fx2_' + s['id']
                if fxname in self.c.atlas:
                    sh, n, fh, _ = self.c.sprite_sheet(fxname)
                    fw = sh['frameW']
                    fx_anim = p.anim(s['name'], sh, list(range(n)), 14, False)
                r, rng = s.get('radius', 30), s.get('range', 80)
                sk = {'id': s['id'], 'name': s['name'], 'class': c['id'], 'kind': kind, 'mp': s['mpCost'],
                      'cooldown': s['cooldown'], 'damageMul': s.get('damageMul', 2), 'range': rng, 'radius': r,
                      'knockback': s.get('knockback', 150), 'unlockLevel': s.get('unlockLevel', 1), 'fx': fx_anim,
                      'speed': s.get('speed', 400), 'count': s.get('count', 1), 'pierce': bool(s.get('pierce')),
                      'description': s.get('description', '')}
                if kind == 'slash':
                    sk['duration'] = 0.3
                    sk['fxScale'] = round(max(0.6, rng / fw), 2)
                elif kind == 'projectile':
                    sk['spread'] = 0.12 if sk['count'] > 1 else 0
                    sk['fxScale'] = round(max(0.35, r * 3 / fw), 2)
                elif kind == 'area':
                    sk['duration'] = 0.45
                    sk['fxScale'] = round(max(0.6, r * 2 / fw), 2)
                    if s['kind'] in ('blast', 'strike'):
                        sk['range'] = rng          # à frente
                    elif s['kind'] == 'cloud':
                        sk['range'] = rng
                        sk['duration'] = s.get('duration', 5)
                        sk['hits'] = int(sk['duration'] * 2)
                    else:
                        sk['range'] = 0            # em volta
                elif kind == 'rain':
                    sk['count'] = s.get('count', 4)
                    sk['duration'] = 0.45
                    sk['fxScale'] = round(max(0.6, r * 2 / fw), 2)
                elif kind == 'heal':
                    sk['heal'] = 0.4
                    sk['duration'] = 0.6
                elif kind in ('shield', 'fury'):
                    sk['duration'] = s.get('duration', 8)
                    if kind == 'fury':
                        sk['damageMul'] = 1.6
                p.p['skills'].append(sk)
        # Classes: atributos do Illusia (nível 1: 100 + 11/nível de vida etc., vezes os multiplicadores da classe).
        classes = []
        for c in self.d['classes']:
            m = c['mods']
            ids = [s['id'] for s in sorted(c['skills'], key=lambda s: s.get('unlockLevel', 1))]
            # 4 botões; cada um evolui: 1º e 5º poder, 2º e 6º, 3º e 7º, 4º e 8º (pelo nível em que liberam)
            slots = [[ids[k], ids[k + 4]] if k + 4 < len(ids) else [ids[k]] for k in range(min(4, len(ids)))]
            classes.append({'id': c['id'], 'name': c['name'], 'hp': 100 * m['hp'], 'hpLv': 11 * m['hp'],
                            'mp': 40 * m['mp'], 'mpLv': 4 * m['mp'], 'atk': 10 * m['atk'], 'atkLv': 1.5 * m['atk'],
                            'def': 3 * m['def'], 'defLv': 0.5 * m['def'], 'crit': round(0.05 * m['crit'], 3),
                            'slots': slots})
        p.p['rpg'] = {'enabled': True, 'startClass': 'warrior', 'classes': classes, 'expBase': 34, 'expPow': 1.27,
                      'maxLevel': 99, 'defWeight': 0.9, 'critMul': 2, 'enemyPerLevel': 0.105, 'enemyHpPow': 1.42,
                      'enemyAtkPow': 1.32, 'enemyExpPow': 1.15, 'enemyGoldPow': 1, 'goldItem': 'ouro', 'mpRegen': 0.02}
        # Classe escolhida: variável "classe" (1, 2, 3). Ao entrar em cada fase o herói veste a aparência dela.
        self.rule('Classe inicial', {'type': 'start'}, [self.gvar('classe', '<', 1)],
                  [{'type': 'setGlobal', 'name': 'classe', 'value': 1}])
        hero = next(t for t in p.p['objectTypes'] if t['name'] == 'Guerreiro')
        for cls, num in self.CLASS_NUM.items():
            if cls == 'warrior':
                continue
            look = self.c.class_looks[cls]
            self.rule(f'Aparência: {look["name"]}', {'type': 'start'}, [self.gvar('classe', '==', num)],
                      [{'type': 'copyLook', 'target': 'player', 'object': look['id']}])

    def class_choices(self):
        """Escolhas de classe para o diálogo da Ivy (troca classe, aparência e arma inicial)."""
        out = []
        for c in self.d['classes']:
            num = self.CLASS_NUM[c['id']]
            look = self.c.class_looks[c['id']]
            wpn = self.equip_item(self.starter_weapon(c['id']))
            out.append({'text': f'{c["name"]}: {c["description"]}', 'goto': 'classe_ok',
                        'set': [{'var': 'classe', 'op': 'set', 'value': num},
                                {'var': 'item:' + wpn['id'], 'op': 'set', 'value': 1}],
                        'actions': [{'type': 'setClass', 'class': c['id']},
                                    {'type': 'copyLook', 'target': 'player', 'object': look['id']},
                                    {'type': 'equip', 'item': wpn['id']}]})
        out.append({'text': 'Voltar', 'goto': 'menu'})
        return out

    # ------------------------------------------------------------------ mapa do mundo e música
    def world_map(self, scenes, stages):
        """Portal "Mapa do mundo": menu com a vila e as 9 regiões; cada região lista as fases já liberadas
        (a 1ª fase de cada região abre quando a última da anterior é vencida; dentro dela, fase a fase)."""
        mp = self.c.map_portal
        if mp is None:
            return
        ids = [s['id'] for s in stages]
        village = scenes.get(self.d['startStage'])
        first = {'speaker': 'Mapa do mundo', 'text': 'Para onde?', 'choices': []}
        if village:
            first['choices'].append({'text': 'Vila de Lumen', 'goto': 'fim',
                                     'actions': [{'type': 'goToScene', 'scene': village['id'], 'transition': 'default'}]})
        lines = [first]
        for r, reg in enumerate(self.regions):
            region_stages = [s for s in stages if s.get('region') == r]
            if not region_stages:
                continue
            cond = None if r == 0 else {'var': 'venceu_s%02d' % (r * 10), 'op': '>=', 'value': 1}
            ch = {'text': f'{r + 1}. {reg["name"]}', 'goto': f'reg{r}'}
            if cond:
                ch['if'] = cond
            first['choices'].append(ch)
            stage_choices = []
            for st in region_stages:
                n = st.get('index', 0)
                c = {'text': st['name'].replace(reg['name'] + ' ', 'Fase ') + (' (chefe)' if n % 10 in (0, 5) else ''),
                     'goto': 'fim', 'actions': [{'type': 'goToScene', 'scene': scenes[st['id']]['id'], 'transition': 'default'}]}
                if n > 1:
                    c['if'] = {'var': 'venceu_s%02d' % (n - 1), 'op': '>=', 'value': 1}
                stage_choices.append(c)
            stage_choices.append({'text': 'Voltar', 'goto': 'inicio'})
            lines.append({'id': f'reg{r}', 'speaker': reg['name'], 'text': 'Escolha a fase (vença uma para liberar a próxima).',
                          'choices': stage_choices})
        first['id'] = 'inicio'
        first['choices'].append({'text': 'Fechar', 'goto': 'fim'})
        dlg = {'id': 'dlg_mapa', 'name': 'Mapa do mundo', 'lines': lines, 'choices': []}
        self.p.p['dialogs'].append(dlg)
        for inp in ('action1', 'up'):
            self.rule(f'Mapa do mundo ({inp})', {'type': 'button', 'input': inp},
                      [{'type': 'touching', 'target': 'player', 'object': mp['id'], 'negate': False}],
                      [{'type': 'showDialog', 'dialog': 'dlg_mapa'}])

    def music(self, scenes, stages):
        """Músicas gravadas do Illusia (render.cjs + music.ts): uma por região, a de chefe nas fases 5 e 10."""
        src = self.c.args.drawn
        import os
        import shutil
        import subprocess
        added = {}
        for st in stages:
            n = st.get('index', 0)
            track = 'boss' if n and n % 10 in (0, 5) else st.get('theme', 'village')
            if track not in added:
                wav = os.path.join(src, f'music_{track}.wav')
                if not os.path.exists(wav):
                    continue
                os.makedirs(os.path.join(self.c.out, 'sounds'), exist_ok=True)
                rel = f'sounds/musica_{track}.ogg'
                try:   # OGG (pequeno); sem ffmpeg, fica o WAV
                    subprocess.run(['ffmpeg', '-loglevel', 'error', '-y', '-i', wav, '-c:a', 'libvorbis', '-q:a', '2',
                                    os.path.join(self.c.out, rel)], check=True)
                except (OSError, subprocess.CalledProcessError):
                    rel = f'sounds/musica_{track}.wav'
                    shutil.copy(wav, os.path.join(self.c.out, rel))
                sid = 'mus_' + track
                self.p.p['sounds'].append({'id': sid, 'name': 'Música: ' + track, 'file': rel})
                added[track] = sid
            scenes[st['id']]['music'] = added[track]

    # ------------------------------------------------------------------ missões e NPCs
    def goal_var(self, q):
        g = q['goal']
        if g['kind'] == 'kill':
            return 'mata_' + var_name(q['id'])
        if g['kind'] == 'clear':
            return 'venceu_' + g['stageId']
        return 'item:' + g['itemId']

    def goal_types(self, g):
        """Tipos de inimigo que contam para a missão (os que existem no projeto)."""
        ids = g.get('enemyIds')
        out = []
        for eid, t in self.enemy_types.items():
            if ids and eid not in ids:
                continue
            if g.get('region') is not None and self.enemy_region.get(eid) != g['region']:
                continue
            out.append(t)
        return out

    def quests_and_npcs(self, scenes, stages):
        p = self.p
        names = {s['id']: s['name'] for s in stages}
        by_giver = {}
        for q in self.d['quests']:
            by_giver.setdefault(q['giver'], []).append(q)
        for giver, qs in by_giver.items():
            for idx, q in enumerate(qs):
                g = q['goal']
                target = g.get('count', 1)
                rewards = []
                if q['reward'].get('gold'):
                    rewards.append({'type': 'addItem', 'item': 'ouro', 'amount': q['reward']['gold']})
                if q['reward'].get('exp'):
                    rewards.append({'type': 'addExp', 'amount': q['reward']['exp']})
                if q['reward'].get('item'):
                    it = self.equip_item(q['reward']['item']) or self.bag_item(q['reward']['item'])
                    if it:
                        rewards.append({'type': 'addItem', 'item': it['id'], 'amount': 1})
                rewards.append({'type': 'message', 'text': q['thanks'], 'seconds': 4})
                p.p['quests'].append({'id': q['id'], 'name': q['title'], 'description': g['label'],
                                      'objectives': [{'text': g['label'], 'var': self.goal_var(q), 'target': target}],
                                      'rewards': rewards, 'autoComplete': True, 'notify': True})
                # próxima missão do mesmo NPC
                self.rule(f'Missão {q["title"]}: concluída', {'type': 'questDone', 'quest': q['id']}, [],
                          [{'type': 'setGlobal', 'name': 'etapa_' + giver, 'value': idx + 1}])
                if g['kind'] == 'kill':
                    for t in self.goal_types(g):
                        self.rule(f'Missão {q["title"]}: {t["name"]}', {'type': 'death', 'object': t['id']},
                                  [{'type': 'questState', 'quest': q['id'], 'state': 'active', 'negate': False}],
                                  [{'type': 'addGlobal', 'name': self.goal_var(q), 'amount': 1}])
                elif g['kind'] == 'collect':
                    it = self.bag_item(g['itemId'])
                    for t in self.goal_types(g):
                        self.rule(f'Missão {q["title"]}: {it["name"]} de {t["name"]}', {'type': 'death', 'object': t['id']},
                                  [{'type': 'questState', 'quest': q['id'], 'state': 'active', 'negate': False},
                                   {'type': 'chance', 'percent': 35, 'negate': False}],
                                  [{'type': 'addItem', 'item': it['id'], 'amount': 1},
                                   {'type': 'message', 'text': f'{it["name"]}!', 'seconds': 1.5}])
        # Diálogos dos NPCs e regra de conversa (✋ perto do NPC).
        for npc in self.d['npcs']:
            t = self.c.sprite_types.get('npc:' + npc['id'])
            if not t:
                continue
            dlg = self.npc_dialog(npc, by_giver.get(npc['id'], []), names)
            p.p['dialogs'].append(dlg)
            for inp in ('action1', 'up'):
                self.rule(f'Falar com {npc["name"]} ({inp})', {'type': 'button', 'input': inp},
                          [{'type': 'touching', 'target': 'player', 'object': t['id'], 'negate': False}],
                          [{'type': 'showDialog', 'dialog': dlg['id']}])

    def npc_dialog(self, npc, quests, names):
        who = npc['name']
        lines = [{'speaker': who, 'text': tx} for tx in npc['dialog']]
        menu = {'id': 'menu', 'speaker': who, 'text': 'Posso ajudar em mais alguma coisa?', 'choices': []}
        lines.append(menu)
        tail = []
        for idx, q in enumerate(quests):
            qv = 'quest:' + q['id']
            menu['choices'].append({'text': 'Missão: ' + q['title'], 'goto': 'q_' + q['id'],
                                    'if': {'var': 'etapa_' + npc['id'], 'op': '==', 'value': idx}})
            g = q['goal']
            tail.append({'id': 'q_' + q['id'], 'speaker': who, 'if': {'var': qv, 'op': '==', 'value': 1},
                         'text': f'Como vai? {g["label"]}: {{{self.goal_var(q)}}}/{g.get("count", 1)}', 'goto': 'menu'})
            if q.get('requiresStage'):
                tail.append({'speaker': who, 'if': {'var': 'venceu_' + q['requiresStage'], 'op': '<', 'value': 1},
                             'text': f'Volte quando tiver vencido {names.get(q["requiresStage"], q["requiresStage"])}.',
                             'goto': 'menu'})
            for k, tx in enumerate(q['intro']):
                ln = {'speaker': who, 'text': tx}
                if k == len(q['intro']) - 1:
                    ln['choices'] = [{'text': 'Aceitar', 'goto': 'aceitou',
                                      'set': [{'var': qv, 'op': 'set', 'value': 1}]},
                                     {'text': 'Agora não', 'goto': 'menu'}]
                tail.append(ln)
        if quests:
            tail.append({'id': 'aceitou', 'speaker': who, 'text': 'Conto com você!', 'goto': 'menu'})
        if npc['id'] == 'ivy':
            menu['choices'].append({'text': 'Trocar de classe', 'goto': 'classe'})
            tail.append({'id': 'classe', 'speaker': who, 'text': 'Qual caminho você quer seguir?', 'choices': self.class_choices()})
            tail.append({'id': 'classe_ok', 'speaker': who, 'text': 'Boa escolha! Seus poderes mudaram (botões ①②③④).',
                         'goto': 'menu'})
        if npc['action'] == 'heal':
            menu['choices'].append({'text': 'Cuidar das feridas', 'goto': 'cura'})
            tail.append({'id': 'cura', 'speaker': who, 'text': 'Pronto. Novo em folha!', 'goto': 'menu',
                         'actions': [{'type': 'heal', 'target': 'player', 'amount': 9999}]})
        if npc['action'] == 'shop':
            menu['choices'].append({'text': 'Comprar poções', 'goto': 'pocoes'})
            menu['choices'].append({'text': 'Comprar equipamento', 'goto': 'armas'})
            pots = []
            for b in self.d['bagItems']:
                price = (b.get('price') or {}).get('gold')
                if b['kind'] == 'potion' and price and b['id'] in self.items:
                    pots.append({'text': f'{b["name"]} ({price} ouro)', 'goto': 'comprou',
                                 'if': {'var': 'item:ouro', 'op': '>=', 'value': price},
                                 'set': [{'var': 'item:ouro', 'op': 'add', 'value': -price},
                                         {'var': 'item:' + b['id'], 'op': 'add', 'value': 1}]})
            pots.append({'text': 'Voltar', 'goto': 'menu'})
            tail.append({'id': 'pocoes', 'speaker': who, 'text': 'Poções fresquinhas. Você tem {item:ouro} de ouro.',
                         'choices': pots})
            # Equipamentos: uma lista por classe (só a arma da classe), cada um checando o ouro.
            for ci, kind in ((1, 'sword'), (2, 'staff'), (3, 'dagger')):
                arms = []
                for eid in npc.get('shop') or []:
                    e = next((x for x in self.d['equipment'] if x['id'] == eid), None)
                    if not e or not e.get('price'):
                        continue
                    wk = e.get('weaponKind') or ('sword' if e['slot'] == 'weapon' else None)
                    if wk and wk != kind:
                        continue
                    it = self.equip_item(eid)
                    arms.append({'text': f'{e["name"]} ({e["price"]} ouro)', 'goto': 'comprou',
                                 'if': {'var': 'item:ouro', 'op': '>=', 'value': e['price']},
                                 'set': [{'var': 'item:ouro', 'op': 'add', 'value': -e['price']},
                                         {'var': 'item:' + it['id'], 'op': 'add', 'value': 1}]})
                arms.append({'text': 'Voltar', 'goto': 'menu'})
                ln = {'speaker': who, 'if': {'var': 'classe', 'op': '==', 'value': ci},
                      'text': 'Lâminas, cajados e armaduras. Você tem {item:ouro} de ouro.', 'choices': arms}
                if ci == 1:
                    ln['id'] = 'armas'
                tail.append(ln)
            tail.append({'id': 'comprou', 'speaker': who,
                         'text': 'Obrigada! Equipe no inventário (Pausa → Inventário).', 'goto': 'menu'})
        menu['choices'].append({'text': 'Até logo', 'goto': 'fim'})
        return {'id': 'dlg_' + npc['id'], 'name': who, 'lines': lines + tail, 'choices': []}
