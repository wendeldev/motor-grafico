#!/usr/bin/env python3
"""Monta "Cinzas de Valtorre" — Etapa 1 (abertura + vila) — usando o servidor MCP do motor.

Uso (da raiz do repositório):  python3 tools/valtorre/montar.py [--refazer]
Gera os modelos (modelos.py) e o tileset (tileset.py), cria projetos/cinzas-de-valtorre e publica o .zip.
"""
import json
import os
import random
import shutil
import subprocess
import sys

AQUI = os.path.dirname(os.path.abspath(__file__))
RAIZ = os.path.abspath(os.path.join(AQUI, "..", ".."))
sys.path.insert(0, AQUI)
import modelos  # noqa: E402
import kaykit  # noqa: E402
import sons  # noqa: E402
import tileset  # noqa: E402

P = "cinzas-de-valtorre"
PX_POR_METRO = 28          # 1 m = 28 px (tile de 32 px ≈ 1,14 m)
TS = 32
COLS, ROWS = 44, 36
random.seed(11)


class Mcp:
    def __init__(self):
        binario = os.path.join(RAIZ, "build-mcp", "mg_mcp")
        subprocess.run(["bash", os.path.join(RAIZ, "tools", "mcp", "mg-mcp.sh")], stdin=subprocess.DEVNULL,
                       stdout=subprocess.DEVNULL, check=False)
        self.p = subprocess.Popen([binario, os.path.join(RAIZ, "projetos")], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                  text=True)
        self.n = 0

    def __call__(self, ferramenta, **args):
        self.n += 1
        self.p.stdin.write(json.dumps({"jsonrpc": "2.0", "id": self.n, "method": "tools/call",
                                       "params": {"name": ferramenta, "arguments": args}}, ensure_ascii=False) + "\n")
        self.p.stdin.flush()
        r = json.loads(self.p.stdout.readline())["result"]
        texto = r["content"][0]["text"]
        if r["isError"]:
            raise SystemExit("%s: %s" % (ferramenta, texto))
        try:
            return json.loads(texto)
        except ValueError:
            return texto


def main():
    pasta = os.path.join(RAIZ, "projetos", P)
    if os.path.exists(pasta):
        if "--refazer" not in sys.argv:
            raise SystemExit("projetos/%s já existe (use --refazer para montar de novo)" % P)
        shutil.rmtree(pasta)
    tmp = os.path.join(RAIZ, "build-mcp", "valtorre-assets")
    os.makedirs(tmp, exist_ok=True)
    modelos.main(tmp)
    kaykit.aplicar(tmp)   # esqueletos da KayKit (com as animações juntadas) no lugar dos gerados
    tileset.tiles(os.path.join(tmp, "chao.png"))
    alturas = json.load(open(os.path.join(tmp, "alturas.json")))

    mcp = Mcp()
    mcp("criar_projeto", nome="Cinzas de Valtorre", pasta=P)
    chao = mcp("importar_imagem", projeto=P, origem=os.path.join(tmp, "chao.png"), arquivo="chao.png", nome="Chão da vila",
               largura_quadro=64, altura_quadro=64)["sheet"]
    mid = {}
    for nome in alturas:
        mid[nome] = mcp("importar_modelo", projeto=P, origem=os.path.join(tmp, nome + ".glb"), nome=nome)["modelo"]
    # Sons e músicas (sintetizados por sons.py).
    pasta_sons = os.path.join(tmp, "sons")
    sons.main(pasta_sons)
    snd = {}
    for arq in sorted(os.listdir(pasta_sons)):
        nome = arq.rsplit(".", 1)[0]
        snd[nome] = mcp("importar_som", projeto=P, origem=os.path.join(pasta_sons, arq), arquivo=arq, nome=nome)["som"]

    # ------------------------------------------------------------------ tipos de objeto
    ops = []
    tipos = {}

    def tipo(tid, nome, modelo, larg_m, prof_m, solido=True, comps=None, sombra=True, minimap="auto", extra=None):
        w, h = max(8, round(larg_m * PX_POR_METRO)), max(8, round(prof_m * PX_POR_METRO))
        t = {"id": tid, "name": nome, "sheet": "", "frame": 0, "w": w, "h": h, "behaviors": list(comps or []),
             "shadow": sombra, "minimap": minimap}
        if solido:
            t["behaviors"].append({"type": "solid"})
        if modelo:
            t["model"] = mid[modelo]
            t["modelScale"] = round(alturas[modelo] * PX_POR_METRO / (h * 1.2), 4)
        if extra:
            t.update(extra)
        ops.append({"op": "adicionar", "caminho": "objectTypes", "valor": t})
        tipos[nome] = tid
        return tid

    # Sem sombra das luzes (cada luz com sombra desenha a cena mais 6 vezes: pesado no celular); o luar faz sombra.
    luz_tocha = {"type": "light", "color": "#ffb060", "radius": 5.5, "intensity": 1.5, "flicker": True, "shadows": False}
    tipo("t_casa_a", "Casa de pedra", "casa_a", 4.1, 3.3)
    tipo("t_casa_b", "Casa de palha", "casa_b", 3.5, 3.1)
    tipo("t_casa_c", "Casa grande", "casa_c", 4.7, 3.5)
    tipo("t_ferraria", "Ferraria", "ferraria", 4.4, 3.7,
         comps=[{"type": "light", "color": "#ff8a3a", "radius": 4.5, "intensity": 1.6, "flicker": True, "shadows": False},
                {"type": "particles", "preset": "fire", "mode": "continuous", "rate": 10, "speed": 25, "lifetime": 0.8,
                 "sizeStart": 4, "sizeEnd": 1}])
    tipo("t_capela", "Capela", "capela", 3.9, 6.2)
    tipo("t_torre", "Torre do sino caída", "torre_caida", 3.6, 2.8)
    tipo("t_poco", "Poço", "poco", 1.9, 1.9)
    tipo("t_selo", "Pedra-Selo", "pedra_selo", 3.2, 3.2,
         comps=[{"type": "light", "color": "#80b0ff", "radius": 3.5, "intensity": 0.9, "flicker": False, "shadows": False}])
    tipo("t_arvore_morta", "Árvore morta", "arvore_morta", 0.7, 0.7, extra={"wind": 0.12})
    tipo("t_pinheiro", "Pinheiro", "pinheiro", 1.4, 1.4, extra={"wind": 0.22})
    # Vegetação rasteira: só enfeite (sem colisão nem sombra), balança ao vento.
    for tid, nome, modelo, vento in (("t_tufo_grama", "Tufo de grama", "tufo_grama", 1.0),
                                      ("t_tufo_alto", "Capim alto", "tufo_alto", 1.0),
                                      ("t_tufo_flores", "Flores do campo", "tufo_flores", 0.9),
                                      ("t_tufo_seco", "Capim seco", "tufo_seco", 0.8),
                                      ("t_cogumelos", "Cogumelos", "cogumelos", 0.0)):
        tipo(tid, nome, modelo, 0.5, 0.5, solido=False, sombra=False, minimap="", extra={"wind": vento, "detail": True})
    # Cenário enviado pelo dono do projeto (tools/valtorre/wendel)
    tipo("t_arvore_copa", "Árvore de copa", "arvore_copa", 1.2, 1.2, extra={"wind": 0.16})
    tipo("t_arbusto", "Arbusto", "arbusto", 1.2, 1.0, solido=False, minimap="", extra={"wind": 0.3})
    tipo("t_pedra_musgo", "Pedra com musgo", "pedra_musgo", 1.0, 0.8, minimap="")
    tipo("t_cerca", "Cerca", "cerca", 2.0, 0.3)
    tipo("t_lampiao", "Lampião", "lampiao", 0.3, 0.3, comps=[luz_tocha])
    tipo("t_lapide", "Lápide", "lapide", 0.7, 0.3)
    tipo("t_lapide_cruz", "Lápide com cruz", "lapide_cruz", 0.7, 0.3)
    tipo("t_portao", "Portão da vila", "portao_vila", 5.0, 0.8, solido=False,
         comps=[{"type": "light", "color": "#ffb060", "radius": 4, "intensity": 1.2, "flicker": True, "shadows": False}])
    tipo("t_carroca", "Carroça", "carroca", 3.0, 1.5)
    tipo("t_barril", "Barril", "barril", 0.85, 0.85)
    tipo("t_caixote", "Caixote", "caixote", 0.75, 0.75)
    heroi = [{"type": "topdown", "speed": 105, "accel": 900, "controlled": True, "jumpSpeed": 0, "gravity3d": 900},
             {"type": "health", "max": 10, "team": "player", "invulnTime": 0.8, "destroyOnDeath": False},
             {"type": "meleeAttack", "damage": 2, "range": 34, "duration": 0.2, "cooldown": 0.32, "combo": 3,
              "comboWindow": 0.6, "finisherMul": 1.8},
             {"type": "cameraFollow", "smoothing": 6, "offsetY": 0},
             # o raio de luz em volta do herói (os mortos têm medo da luz)
             {"type": "light", "color": "#ffd9a8", "radius": 4.5, "intensity": 1.0, "flicker": False, "shadows": False}]
    tipo("t_heroi", "Andarilho", "heroi", 0.65, 0.5, solido=False, comps=heroi)
    for tid, nome, modelo in (("t_bertram", "Ancião Bertram", "anciao"), ("t_lyra", "Irmã Lyra", "lyra"),
                              ("t_gorm", "Gorm, o ferreiro", "gorm"), ("t_nina", "Nina", "nina")):
        # caixa larga = área de conversa; a escala do modelo compensa
        tipo(tid, nome, modelo, 1.6, 1.6, solido=False, minimap="npc")
    tipo("t_porta_cripta", "Porta da cripta (área)", None, 2.4, 1.2, solido=False, sombra=False, minimap="exit",
         extra={"invisible": True})
    # ---- Etapa 2: a horda do cemitério
    def morto(tid, nome, modelo, larg, vel, hp, atk, defesa, exp, extra_b=None):
        comps = [{"type": "enemyAI", "mode": "chase", "speed": vel, "chaseSpeed": vel, "chaseRange": 5000, "gravity": 0,
                  "contactDamage": 1, "knockback": 120, "turnAtLedges": False},
                 {"type": "health", "max": 3, "team": "enemy", "invulnTime": 0.12, "destroyOnDeath": True},
                 {"type": "rpgEnemy", "hp": hp, "atk": atk, "def": defesa, "exp": exp, "gold": 0}]
        comps += extra_b or []
        tipo(tid, nome, modelo, larg, larg * 0.8, solido=False, comps=comps, extra={"modelBlend": 0.12})
    morto("t_esqueleto", "Esqueleto", "esqueleto", 0.6, 46, 14, 4, 0, 3)
    morto("t_zumbi", "Zumbi", "zumbi", 0.65, 32, 26, 6, 1, 4)
    morto("t_carnical", "Carniçal", "carnical", 0.7, 72, 16, 7, 0, 5)
    morto("t_espectro", "Espectro", "espectro", 0.6, 56, 12, 5, 0, 4)
    morto("t_cavaleiro", "Cavaleiro Ossudo", "cavaleiro_ossudo", 0.9, 38, 220, 12, 4, 45,
          [{"type": "light", "color": "#ff4030", "radius": 2.5, "intensity": 0.9, "flicker": True, "shadows": False}])
    tipo("t_gema", "Gema de EXP", "gema", 0.35, 0.35, solido=False, sombra=False, minimap="item",
         comps=[{"type": "expGem", "value": 1, "magnet": 4.5, "speed": 300}])
    tipo("t_horda", "Gerador de hordas (cemitério)", None, 1, 1, solido=False, sombra=False, minimap="",
         comps=[{"type": "hordeSpawner", "type1": "t_esqueleto", "type2": "t_zumbi", "after2": 40, "type3": "t_carnical",
                 "after3": 110, "rateStart": 0.9, "rateEnd": 6.5, "rampSeconds": 270, "maxAlive": 130, "minDistance": 10,
                 "maxDistance": 14, "eliteType": "t_cavaleiro", "eliteEvery": 70, "stopVariable": "amanheceu",
                 "growthPerMinute": 0.45}],
         extra={"invisible": True})
    tipo("t_horda2", "Gerador de espectros", None, 1, 1, solido=False, sombra=False, minimap="",
         comps=[{"type": "hordeSpawner", "type1": "t_espectro", "rateStart": 0, "rateEnd": 1.2, "rampSeconds": 300,
                 "maxAlive": 130, "minDistance": 11, "maxDistance": 14, "eliteEvery": 0, "stopVariable": "amanheceu",
                 "growthPerMinute": 0.45}],
         extra={"invisible": True})
    tipo("t_mausoleu", "Mausoléu", "mausoleu", 3.2, 3.6)
    # ---- Etapa 3: a cripta e o chefe
    tipo("t_saque", "Saque (no chão)", "bolsa", 0.5, 0.5, solido=False, sombra=False, minimap="item")
    tipo("t_bau", "Baú", "bau", 1.4, 1.0, solido=False, minimap="item")
    tipo("t_bau_aberto", "Baú aberto", "bau_aberto", 1.1, 0.7)
    tipo("t_sarcofago", "Sarcófago", "sarcofago", 1.0, 2.2)
    tipo("t_coluna", "Coluna", "coluna", 0.9, 0.9)
    tipo("t_candelabro", "Candelabro", "candelabro", 0.6, 0.6,
         comps=[{"type": "light", "color": "#ffb060", "radius": 5, "intensity": 1.4, "flicker": True, "shadows": False}])
    tipo("t_altar", "Altar dos Vigilantes", "altar", 3.4, 2.2)
    tipo("t_altar_area", "Altar (área)", None, 3.6, 2.6, solido=False, sombra=False, minimap="exit", extra={"invisible": True})
    tipo("t_area_chefe", "Entrada da arena (área)", None, 4.6, 1.2, solido=False, sombra=False, extra={"invisible": True})
    tipo("t_chama", "Chama do Selo", None, 0.6, 0.6, solido=False, sombra=False,
         comps=[{"type": "light", "color": "#9fd0ff", "radius": 9, "intensity": 2.2, "flicker": True, "shadows": False},
                {"type": "particles", "preset": "fire", "mode": "continuous", "rate": 40, "speed": 55, "lifetime": 1.1,
                 "sizeStart": 9, "sizeEnd": 2, "color": "#a8d8ff", "colorEnd": "#ffffff"}],
         extra={"invisible": True})

    def morto_cripta(tid, nome, modelo, larg, vel, hp, atk, defesa, exp, loot=2, extra_b=None):
        comps = [{"type": "enemyAI", "mode": "chase", "speed": vel, "chaseSpeed": vel, "chaseRange": 260, "gravity": 0,
                  "contactDamage": 1, "knockback": 120, "turnAtLedges": False, "needSight": True},
                 {"type": "health", "max": 3, "team": "enemy", "invulnTime": 0.12, "destroyOnDeath": True},
                 {"type": "rpgEnemy", "hp": hp, "atk": atk, "def": defesa, "exp": exp, "gold": 2, "loot": loot}]
        comps += extra_b or []
        tipo(tid, nome, modelo, larg, larg * 0.8, solido=False, comps=comps, extra={"modelBlend": 0.12})
    morto_cripta("t_esqueleto_c", "Esqueleto da cripta", "esqueleto", 0.6, 52, 30, 7, 2, 8)
    morto_cripta("t_zumbi_c", "Múmia da cripta", "mumia", 0.65, 36, 55, 9, 3, 10)
    morto_cripta("t_carnical_c", "Carniçal da cripta", "carnical", 0.7, 78, 34, 10, 2, 12)
    morto_cripta("t_espectro_c", "Espectro da cripta", "espectro", 0.6, 60, 26, 8, 1, 10)
    morto_cripta("t_cavaleiro_c", "Cavaleiro Ossudo da cripta", "cavaleiro_ossudo", 0.9, 40, 320, 15, 6, 70, loot=25,
                 extra_b=[{"type": "light", "color": "#ff4030", "radius": 2.5, "intensity": 0.9, "flicker": True, "shadows": False}])
    aldric = [{"type": "enemyAI", "mode": "chase", "speed": 52, "chaseSpeed": 58, "chaseRange": 340, "gravity": 0,
               "contactDamage": 1, "knockback": 220, "turnAtLedges": False},
              {"type": "health", "max": 3, "team": "enemy", "invulnTime": 0.08, "destroyOnDeath": True},
              {"type": "rpgEnemy", "hp": 12500, "atk": 16, "def": 8, "exp": 600, "gold": 300, "boss": True, "enrage": True},
              {"type": "meleeAttack", "damage": 3, "range": 40, "duration": 0.3, "cooldown": 1.2},
              {"type": "enemyAbility", "kind": "slam", "cooldown": 6, "windup": 0.9, "damageMul": 2.0, "radius": 95},
              {"type": "enemyAbility", "kind": "charge", "cooldown": 9, "windup": 0.7, "damageMul": 1.8, "speed": 540,
               "range": 280},
              {"type": "enemyAbility", "kind": "shoot", "cooldown": 5, "windup": 0.6, "damageMul": 1.1, "count": 5, "radius": 14,
               "spread": 0.6, "speed": 300, "range": 430},
              {"type": "enemyAbility", "kind": "summon", "cooldown": 15, "windup": 1.0, "count": 3, "summon": "t_esqueleto_c"},
              {"type": "light", "color": "#a060ff", "radius": 4, "intensity": 1.3, "flicker": True, "shadows": False}]
    # ---- Ato II
    tipo("t_dalia", "Dália, a mercadora", "dalia", 1.6, 1.6, solido=False, minimap="npc")
    tipo("t_poco_area", "Poço (área)", None, 2.6, 2.6, solido=False, sombra=False, minimap="exit", extra={"invisible": True})
    tipo("t_alavanca", "Alavanca", "alavanca", 1.4, 1.2, solido=False, minimap="exit")
    tipo("t_alavanca_puxada", "Alavanca puxada", "alavanca_puxada", 0.8, 0.6)
    tipo("t_grade", "Grade de ferro", "grade", 4.4, 0.4)
    tipo("t_fita", "Fita de Nina", "fita", 1.2, 1.2, solido=False, sombra=False, minimap="item",
         comps=[{"type": "light", "color": "#ff5050", "radius": 2, "intensity": 0.8, "flicker": False, "shadows": False}])
    tipo("t_saida_cisternas", "Saída das cisternas (área)", None, 4.0, 1.4, solido=False, sombra=False, minimap="exit",
         extra={"invisible": True})
    morto("t_afogado", "Afogado", "afogado", 0.65, 40, 34, 8, 2, 6)
    # ---- Catacumbas
    morto_cripta("t_esqueleto_arm", "Esqueleto da armadilha", "esqueleto", 0.6, 56, 40, 9, 2, 10, loot=1)
    morto_cripta("t_afogado_c", "Afogado das catacumbas", "afogado", 0.65, 42, 70, 11, 3, 14)
    tipo("t_grade_arm", "Grade da armadilha", "grade", 4.4, 0.4)
    tipo("t_armadilha", "Sala dos ossos (área)", None, 2.0, 2.0, solido=False, sombra=False, extra={"invisible": True})
    tipo("t_santuario", "Santuário de cura", "santuario", 1.6, 1.6, solido=False, minimap="item",
         comps=[{"type": "light", "color": "#70ffb0", "radius": 3.5, "intensity": 1.2, "flicker": False, "shadows": False}])
    tipo("t_area_mara", "Câmara de Mara (área)", None, 4.6, 1.2, solido=False, sombra=False, extra={"invisible": True})
    tipo("t_saida_catacumbas", "Saída das catacumbas (área)", None, 3.0, 1.4, solido=False, sombra=False, minimap="exit",
         extra={"invisible": True})
    mara = [{"type": "enemyAI", "mode": "chase", "speed": 46, "chaseSpeed": 52, "chaseRange": 320, "gravity": 0,
             "contactDamage": 1, "knockback": 180, "turnAtLedges": False},
            {"type": "health", "max": 3, "team": "enemy", "invulnTime": 0.08, "destroyOnDeath": True},
            {"type": "rpgEnemy", "hp": 4000, "atk": 18, "def": 8, "exp": 800, "gold": 350, "boss": True, "enrage": True},
            {"type": "enemyAbility", "kind": "shoot", "cooldown": 3.5, "windup": 0.5, "damageMul": 1.0, "count": 7,
             "spread": 1.2, "speed": 260, "range": 420, "radius": 13},
            {"type": "enemyAbility", "kind": "slam", "cooldown": 7, "windup": 1.0, "damageMul": 2.2, "radius": 120},
            {"type": "enemyAbility", "kind": "summon", "cooldown": 16, "windup": 1.0, "count": 3, "summon": "t_afogado_c"},
            {"type": "light", "color": "#70d8ff", "radius": 4.5, "intensity": 1.4, "flicker": True, "shadows": False}]
    tipo("t_mara", "Mara, a Afogada", "mara", 1.0, 0.8, solido=False, comps=mara, extra={"modelBlend": 0.12, "shadowScale": 1.4})
    tipo("t_horda_cisternas", "Gerador de afogados", None, 1, 1, solido=False, sombra=False, minimap="",
         comps=[{"type": "hordeSpawner", "type1": "t_afogado", "type2": "t_esqueleto", "after2": 40, "type3": "t_espectro",
                 "after3": 90, "rateStart": 0.7, "rateEnd": 3.5, "rampSeconds": 180, "maxAlive": 70, "minDistance": 8,
                 "maxDistance": 12, "eliteType": "t_cavaleiro", "eliteEvery": 80, "stopVariable": "drenado",
                 "growthPerMinute": 0.5}],
         extra={"invisible": True})
    tipo("t_aldric", "Aldric, o Vigilante Caído", "aldric", 1.1, 0.9, solido=False, comps=aldric,
         extra={"modelBlend": 0.12, "shadowScale": 1.6})
    mcp("alterar", projeto=P, operacoes=ops)

    # ------------------------------------------------------------------ fase: a vila à noite
    luz = {"sunYaw": 210, "sunPitch": 38, "sunIntensity": 0.32, "ambient": 0.2, "sunColor": "#9fb4ff",
           "ambientColor": "#55618f", "shadows": True, "pointShadows": False, "reflections": False, "ao": 0.7,
           "sky": True, "skyTop": "#04060d", "skyHorizon": "#1c2440", "fogStart": 9, "fogEnd": 26}
    mcp("alterar", projeto=P, operacoes=[
        {"op": "mesclar", "caminho": "scenes/0", "valor": {
            "name": "Vila de Valtorre", "cols": COLS, "rows": ROWS, "projection": "3d", "bgColor": "#0a0d18",
            "camera3d": {"yaw": 0, "pitch": 52, "distance": 9.5, "fov": 50}, "lighting": luz}},
        {"op": "remover", "caminho": "scenes/0/layers/Fundo"},
        {"op": "mesclar", "caminho": "scenes/0/layers/Chão", "valor": {"tileset": chao, "solid": False}},
        {"op": "adicionar", "caminho": "scenes/0/layers", "posicao": 1, "valor": {
            "name": "Muralha", "kind": "tiles", "tileset": chao, "solid": True, "height3d": 1.3}},
        {"op": "definir", "caminho": "settings/title", "valor": {
            "enabled": True, "title": "Cinzas de Valtorre", "subtitle": "A Chama do Selo se apagou."}},
        {"op": "definir", "caminho": "settings/transition", "valor": {"type": "fade", "seconds": 1.2, "color": "#000000"}},
        # Jogo 3D com muitas luzes e hordas: começa na qualidade média (o jogador muda no menu de pausa).
        {"op": "definir", "caminho": "settings/export/graphicsQuality", "valor": "auto"},
    ])

    # chão: grama (com folhas secas aqui e ali), trilhas de terra, praça calçada, cemitério
    grama = [[1 if random.random() < 0.18 else 0 for _ in range(COLS)] for _ in range(ROWS)]
    mapa = [row[:] for row in grama]

    def ret(x0, y0, x1, y1, t):
        for y in range(max(0, y0), min(ROWS, y1 + 1)):
            for x in range(max(0, x0), min(COLS, x1 + 1)):
                mapa[y][x] = t

    ret(33, 2, 41, 10, 5)                  # cemitério
    ret(21, 22, 22, 35, 2)                 # estrada do portão até a praça
    ret(21, 7, 22, 12, 2)                  # caminho da capela
    ret(23, 6, 33, 7, 2)                   # caminho do cemitério
    ret(9, 25, 20, 26, 2)                  # ruela oeste
    ret(23, 25, 34, 26, 2)                 # ruela leste
    for y in range(12, 24):                # praça (oval calçada)
        for x in range(14, 31):
            if ((x - 22) / 8.5) ** 2 + ((y - 17.5) / 6.2) ** 2 <= 1:
                mapa[y][x] = 3
    legenda = {str(i): i for i in range(8)}
    mcp("pintar", projeto=P, camada="Chão", x=0, y=0, linhas=["".join(str(t) for t in row) for row in mapa], legenda=legenda)
    muro = [[" "] * COLS for _ in range(ROWS)]
    for x in range(COLS):
        muro[0][x] = "M"
        if not 20 <= x <= 23:
            muro[ROWS - 1][x] = "M"
    for y in range(ROWS):
        muro[y][0] = muro[y][COLS - 1] = "M"
    mcp("pintar", projeto=P, camada="Muralha", x=0, y=0, linhas=["".join(r) for r in muro], legenda={"M": 4})

    # ------------------------------------------------------------------ objetos
    objs = []

    def pos(nome, cx, cy, giro=0):
        """cx, cy = centro do objeto no mapa, em tiles."""
        objs.append({"tipo": nome, "x": round(cx * TS, 1), "y": round(cy * TS, 1), "giro": giro})

    pos("Capela", 22, 4.6)
    pos("Torre do sino caída", 26.8, 4.2)
    pos("Pedra-Selo", 22, 17)
    pos("Poço", 26.6, 20.4)
    pos("Casa de pedra", 14.2, 14.2, 90)
    pos("Casa grande", 14.0, 20.8, 90)
    pos("Casa de palha", 30.2, 14.2, -90)
    pos("Ferraria", 30.4, 21.0, -90)
    pos("Casa de palha", 10.0, 28.6, 0)
    pos("Casa de pedra", 34.4, 29.0, 0)
    pos("Casa grande", 8.5, 9.5, 0)
    pos("Casa de palha", 15.0, 31.0, 0)
    pos("Portão da vila", 22, 35.3)
    for (x, y) in ((20.2, 24.5), (23.8, 29.0), (20.2, 33.0), (16.5, 12.6), (27.5, 12.6), (16.5, 22.6), (27.5, 22.6),
                   (20.2, 9.5), (32.6, 7.6), (12.0, 26.6)):
        pos("Lampião", x, y)
    # cemitério: cerca, lápides e árvores mortas
    for x in range(34, 42, 2):
        pos("Cerca", x, 1.8)
        pos("Cerca", x, 10.8)
    for y in range(3, 11, 2):
        pos("Cerca", 42.0, y, 90)
        if y not in (5, 7):
            pos("Cerca", 33.0, y, 90)
    for i, (x, y) in enumerate((x, y) for y in (3.5, 5.5, 7.5, 9.5) for x in (35, 37, 39, 40.8)):
        pos("Lápide com cruz" if (i * 7) % 3 == 0 else "Lápide", x + random.uniform(-0.3, 0.3), y, random.uniform(-12, 12))
    for (x, y) in ((36.2, 6.4), (40.2, 4.2), (34.4, 9.0), (3.5, 16.0), (6.0, 33.0), (40.5, 22.0), (27.0, 31.5)):
        pos("Árvore morta", x, y, random.uniform(0, 360))
    for (x, y) in ((2.2, 2.4), (4.6, 3.2), (2.4, 6.0), (5.8, 5.6), (2.5, 21.5), (2.0, 25.0), (2.6, 30.5), (4.2, 33.4),
                   (41.0, 14.0), (41.6, 17.5), (39.8, 19.4), (41.5, 25.5), (41.0, 31.5), (38.4, 33.2), (12.5, 3.0), (16.0, 2.5),
                   (30.5, 2.6), (28.6, 9.6), (9.0, 15.5), (36.5, 12.5)):
        pos("Pinheiro", x + random.uniform(-0.3, 0.3), y + random.uniform(-0.3, 0.3), random.uniform(0, 360))
    pos("Carroça", 25.6, 28.4, 25)
    for (x, y) in ((33.3, 22.6), (33.8, 23.4), (12.0, 16.4)):
        pos("Barril", x, y)
    for (x, y) in ((12.2, 18.3), (11.6, 17.6), (25.8, 30.2), (18.0, 30.0)):
        pos("Caixote", x, y, random.uniform(0, 40))
    # personagens
    pos("Ancião Bertram", 20.2, 19.2, 0)
    pos("Irmã Lyra", 16.8, 22.0, 70)
    pos("Gorm, o ferreiro", 28.0, 22.6, -100)
    pos("Nina", 25.0, 21.6, 20)
    pos("Andarilho", 22.0, 28.5, 180)
    pos("Porta da cripta (área)", 22.0, 8.1)
    mcp("colocar_objetos", projeto=P, objetos=objs)

    # ------------------------------------------------------------------ história: abertura, diálogos, missão, capela
    def fala(quem, texto, **k):
        d = {"speaker": quem, "text": texto}
        d.update(k)
        return d

    def se(var, valor, op="=="):
        return {"var": var, "op": op, "value": valor}

    def muda(var, valor, op="set"):
        return {"var": var, "op": op, "value": valor}

    B, L, G, N = "Ancião Bertram", "Irmã Lyra", "Gorm", "Nina"
    novo = se("falou_bertram", 0)
    dialogos = [
        {"id": "dlg_bertram", "name": "Bertram", "lines": [
            fala(B, "Pelos deuses... alguém atravessou o portão vivo. Você ouviu o sino, não ouviu? Ele tocou sozinho, "
                    "na noite em que a torre caiu.", **{"if": novo}),
            fala(B, "Sou Bertram, o mais velho de Valtorre. Esta pedra é a Pedra-Selo. A Chama que ardia no braseiro "
                    "mantinha os mortos dormindo lá embaixo.", **{"if": novo}),
            fala(B, "Há sete noites ela se apagou. Desde então eles sobem da cripta, debaixo da capela, e levam quem "
                    "encontram.", **{"if": novo}, choices=[
                        {"text": "O que aconteceu com o Vigilante?", "goto": "aldric"},
                        {"text": "Como eu reacendo a Chama?", "goto": "chama"}]),
            fala(B, "Aldric desceu sozinho para reacender a Chama. Levou a última tocha benta... e as portas da cripta se "
                    "fecharam atrás dele. Nunca mais o vimos.", id="aldric", goto="pedido"),
            fala(B, "Só o fogo nascido no fundo da cripta, no altar dos Vigilantes, reacende o Selo. Ninguém aqui teve "
                    "coragem de descer.", id="chama", goto="pedido"),
            fala(B, "Fale com os outros antes de ir. Lyra, a curandeira. Gorm, o ferreiro. Até a pequena Nina sabe "
                    "coisas que eu não sei.", id="pedido"),
            fala(B, "Depois vá até a capela, ao norte. Que a luz que ainda resta te acompanhe.",
                 set=[muda("falou_bertram", 1), muda("conversas", 1, "add")], end=True),
            fala(B, "Fale com Lyra, Gorm e Nina. Depois, a capela ao norte.", **{"if": se("falou_bertram", 1)}, end=True),
        ], "choices": []},
        {"id": "dlg_lyra", "name": "Lyra", "lines": [
            fala(L, "Você está ferido? Não... ainda não. Mas vai estar, se for para onde eu acho que vai.",
                 **{"if": se("ouviu_lyra", 0)}),
            fala(L, "Meu irmão, Tomas, foi levado na terceira noite. Ouvi os passos deles arrastando no calçamento... "
                    "e depois, silêncio.", **{"if": se("ouviu_lyra", 0)}),
            fala(L, "Uma coisa eu aprendi: os mortos têm medo do fogo e da luz. Fique perto dos lampiões quando puder.",
                 **{"if": se("ouviu_lyra", 0)}),
            fala(L, "Leve estas poções. E se encontrar Tomas lá embaixo... traga-o de volta. Seja como for.",
                 **{"if": se("ouviu_lyra", 0)}, set=[muda("ouviu_lyra", 1), muda("conversas", 1, "add"),
                                                     muda("item:pocao", 3, "add")], end=True),
            fala(L, "A luz te guarde, andarilho.", end=True),
        ], "choices": []},
        {"id": "dlg_gorm", "name": "Gorm", "lines": [
            fala(G, "Hm. Mais um que acha que resolve isso com uma espada.", **{"if": se("ouviu_gorm", 0)}),
            fala(G, "Aldric era meu amigo. Nas últimas semanas vinha aqui de madrugada, pedindo para eu afiar uma lâmina "
                    "que não era dele. Lâmina negra. Fria ao toque.", **{"if": se("ouviu_gorm", 0)}),
            fala(G, "Dizia que ouvia alguém chamando lá de baixo. Achei que era o cansaço falando.",
                 **{"if": se("ouviu_gorm", 0)}, choices=[
                     {"text": "Pode afiar a minha?", "goto": "afiar"},
                     {"text": "Preciso ir.", "goto": "ir"}]),
            fala(G, "Deixa ver... gasta, mas é honesta. Pronto: agora corta até osso velho.", id="afiar",
                 set=[muda("ouviu_gorm", 1), muda("conversas", 1, "add"), muda("lamina_afiada", 1)], end=True),
            fala(G, "Vá. E se vir Aldric... não confie nos olhos dele.", id="ir",
                 set=[muda("ouviu_gorm", 1), muda("conversas", 1, "add")], end=True),
            fala(G, "A forja não apaga. Pelo menos esse fogo ainda é nosso.", end=True),
        ], "choices": []},
        {"id": "dlg_nina", "name": "Nina", "lines": [
            fala(N, "Você é um cavaleiro? Minha mãe disse para eu não falar com estranhos... mas você não parece morto.",
                 **{"if": se("ouviu_nina", 0)}),
            fala(N, "Sabe o poço? De noite, quando todo mundo dorme, alguém chama lá do fundo. Uma voz de homem. Ele diz o "
                    "meu nome.", **{"if": se("ouviu_nina", 0)}),
            fala(N, "Ninguém acredita em mim. Mas a voz sabe o nome de todo mundo da vila.",
                 **{"if": se("ouviu_nina", 0)}, set=[muda("ouviu_nina", 1), muda("conversas", 1, "add")], end=True),
            fala(N, "Não chega perto do poço de noite, tá?", end=True),
        ], "choices": []},
    ]
    abertura = {"id": "cs_abertura", "name": "Abertura: a história de Valtorre", "skippable": True, "steps": [
        {"type": "csFade", "mode": "out", "color": "#000000", "seconds": 0},
        {"type": "csCamera", "target": "point", "x": 22, "y": 18, "zoom": 0, "seconds": 0, "wait": True},
        {"type": "wait", "seconds": 1},
        {"type": "csText", "text": "Há trezentos anos, a vila de Valtorre foi erguida sobre a Pedra-Selo — a rocha que tranca "
                                   "o Abismo de Morvath, onde dorme tudo o que já morreu de forma errada.", "seconds": 7},
        {"type": "csText", "text": "Os Vigilantes, guardiões da vila, mantiveram acesa a Chama do Selo por gerações. "
                                   "Enquanto ela queimasse, os mortos dormiriam.", "seconds": 6},
        {"type": "csFade", "mode": "in", "color": "#000000", "seconds": 2.5},
        {"type": "csText", "text": "Há sete noites, a terra tremeu. A torre do sino caiu...", "seconds": 4},
        {"type": "csCamera", "target": "point", "x": 25, "y": 6, "zoom": 1.3, "seconds": 3, "wait": False},
        {"type": "cameraShake", "intensity": 6, "seconds": 1.2},
        {"type": "csText", "text": "...e a Chama se apagou.", "seconds": 3},
        {"type": "csCamera", "target": "point", "x": 22, "y": 8, "zoom": 1.1, "seconds": 3, "wait": False},
        {"type": "csText", "text": "Da cripta sob a capela subiram os mortos. Levaram o moleiro, os filhos do ferreiro, "
                                   "metade dos que moravam perto do cemitério.", "seconds": 6},
        {"type": "csCamera", "target": "point", "x": 37, "y": 6, "zoom": 1.2, "seconds": 3, "wait": False},
        {"type": "csText", "text": "Aldric, o último Vigilante, desceu à cripta para reacender a Chama. Nunca voltou.",
         "seconds": 5},
        {"type": "csFade", "mode": "out", "color": "#000000", "seconds": 1.5},
        {"type": "csText", "text": "Agora, a cada noite, eles voltam em maior número.\n\nE esta noite, um andarilho "
                                   "atravessa o portão de Valtorre...", "seconds": 6},
        {"type": "csCamera", "target": "back", "zoom": 1, "seconds": 0, "wait": True},
        {"type": "csFade", "mode": "in", "color": "#000000", "seconds": 2},
        {"type": "startQuest", "quest": "q_chama"},
        {"type": "message", "text": "Fale com o Ancião Bertram, perto da Pedra-Selo.", "seconds": 4},
    ]}
    capela = {"id": "cs_capela", "name": "A porta da cripta", "skippable": True, "steps": [
        {"type": "setGlobal", "name": "chegou_capela", "value": 1},
        {"type": "csCamera", "target": "point", "x": 22, "y": 6.5, "zoom": 1.4, "seconds": 2, "wait": True},
        {"type": "csText", "text": "As portas da cripta estão trancadas... por dentro.", "seconds": 3.5},
        {"type": "cameraShake", "intensity": 4, "seconds": 1.5},
        {"type": "csText", "text": "Do outro lado, algo arranha a madeira. E um sino que não existe mais começa a tocar.",
         "seconds": 5},
        {"type": "csCamera", "target": "point", "x": 37, "y": 6, "zoom": 1.2, "seconds": 2, "wait": True},
        {"type": "csText", "text": "No cemitério, a terra se mexe. Mãos ossudas rasgam o chão.", "seconds": 4},
        {"type": "csFade", "mode": "out", "color": "#000000", "seconds": 1.5},
        {"type": "csText", "text": "Os mortos não vão esperar a porta abrir.\n\nSobreviva até o amanhecer.", "seconds": 5},
        {"type": "goToScene", "scene": "cemiterio"},
    ]}
    missao = {"id": "q_chama", "name": "Reacender a Chama", "autoComplete": True, "rewards": [],
              "description": "A Chama do Selo se apagou e os mortos despertaram. Descubra o que aconteceu em Valtorre e vá até a "
                             "cripta sob a capela.",
              "objectives": [{"text": "Fale com o Ancião Bertram", "var": "falou_bertram", "target": 1},
                             {"text": "Ouça a Irmã Lyra", "var": "ouviu_lyra", "target": 1},
                             {"text": "Ouça Gorm, o ferreiro", "var": "ouviu_gorm", "target": 1},
                             {"text": "Ouça Nina", "var": "ouviu_nina", "target": 1},
                             {"text": "Vá até a porta da capela", "var": "chegou_capela", "target": 1}]}

    vila = mcp("resumo", projeto=P)["fases"][0]["id"]

    def evento(nome, gatilho, acoes, cond=None):
        return {"op": "adicionar", "caminho": "events", "valor": {"name": nome, "enabled": True, "scene": vila, "trigger": gatilho,
                                                                   "conditions": cond or [], "actions": acoes}}

    def area(tid):
        return {"type": "enterArea", "area": tid}

    ops = [{"op": "adicionar", "caminho": "dialogs", "valor": d} for d in dialogos]
    ops += [{"op": "adicionar", "caminho": "cutscenes", "valor": abertura},
            {"op": "adicionar", "caminho": "cutscenes", "valor": capela},
            {"op": "adicionar", "caminho": "quests", "valor": missao},
            {"op": "adicionar", "caminho": "items", "valor": {"id": "pocao", "name": "Poção de cura", "usable": True, "heal": 4,
                                                             "consume": True}},
            evento("Abertura", {"type": "start"}, [{"type": "playCutscene", "cutscene": "cs_abertura"}],
                   [{"type": "globalVar", "name": "viu_abertura", "op": "==", "value": 0}]),
            evento("Marca a abertura como vista", {"type": "start"}, [{"type": "setGlobal", "name": "viu_abertura", "value": 1}]),
            evento("Conversar com Bertram", area("t_bertram"), [{"type": "showDialog", "dialog": "dlg_bertram"}]),
            evento("Conversar com Lyra", area("t_lyra"), [{"type": "showDialog", "dialog": "dlg_lyra"}]),
            evento("Conversar com Gorm", area("t_gorm"), [{"type": "showDialog", "dialog": "dlg_gorm"}]),
            evento("Conversar com Nina", area("t_nina"), [{"type": "showDialog", "dialog": "dlg_nina"}]),
            evento("Capela: ainda não", area("t_porta_cripta"),
                   [{"type": "message", "text": "Bertram pediu que você ouvisse todos antes de descer.", "seconds": 3}],
                   [{"type": "globalVar", "name": "conversas", "op": "<", "value": 4}]),
            evento("Capela: a porta da cripta", area("t_porta_cripta"), [{"type": "playCutscene", "cutscene": "cs_capela"}],
                   [{"type": "globalVar", "name": "conversas", "op": ">=", "value": 4},
                    {"type": "globalVar", "name": "chegou_capela", "op": "==", "value": 0}])]
    mcp("alterar", projeto=P, operacoes=ops)
    etapa2(mcp, chao, luz)
    etapa3(mcp, chao)
    vila_id = mcp("resumo", projeto=P)["fases"][0]["id"]
    ato2_abertura(mcp, vila_id)
    ato2_cisternas(mcp, chao)
    ato2_catacumbas(mcp, chao)
    variar_tiles(mcp)
    espalhar_vegetacao(mcp)
    ligar_sons(mcp, snd, vila_id=vila_id)
    print(json.dumps(mcp("validar", projeto=P), ensure_ascii=False))
    return mcp


# ====================================================================== Etapa 2: a horda do cemitério

def poder(pid, nome, tipo_, icone, cor, desc, auto=False, mp=0, cd=2.0, dano=1.5, alcance=120, raio=30, vel=360, qtd=1,
          dur=0.4, acertos=1, empurrao=140, abertura=0.3, atravessa=False, cura=0.3, max_nv=5, nv_dano=0.25, nv_cd=0.07,
          nv_area=0.1, nv_qtd=0):
    return {"id": pid, "name": nome, "kind": tipo_, "icon": icone, "color": cor, "description": desc, "auto": auto, "mp": mp,
            "cooldown": cd, "damageMul": dano, "range": alcance, "radius": raio, "speed": vel, "count": qtd, "duration": dur,
            "hits": acertos, "knockback": empurrao, "spread": abertura, "pierce": atravessa, "heal": cura, "maxLevel": max_nv,
            "levelDamage": nv_dano, "levelCooldown": nv_cd, "levelArea": nv_area, "levelCount": nv_qtd, "unlockLevel": 1}


PODERES = [
    # Automáticos ("armas"): atacam sozinhos.
    poder("dardo_luz", "Dardo de Luz", "projectile", "✦", "#ffe08a", "Dispara no inimigo mais perto.", auto=True,
          cd=0.9, dano=1.1, alcance=300, raio=10, vel=420, nv_qtd=0, nv_cd=0.1),
    poder("laminas", "Lâminas Benditas", "orbit", "⚔", "#9fd0ff", "Lâminas giram em volta de você.", auto=True,
          cd=7, dano=0.8, alcance=62, raio=22, vel=300, qtd=2, dur=4.5, nv_qtd=1),
    poder("corrente", "Corrente de Raios", "chain", "⚡", "#b48cff", "Um raio que salta de inimigo em inimigo.",
          auto=True, cd=2.4, dano=1.4, alcance=200, raio=40, qtd=3, nv_qtd=1),
    poder("chama", "Chama Sagrada", "aura", "🔥", "#ff7a3a", "Fogo em volta que queima quem chega perto.", auto=True,
          cd=9, dano=0.5, raio=70, dur=5, acertos=10, empurrao=40, nv_area=0.15),
    poder("brasas", "Chuva de Brasas", "rain", "☄", "#ffa040", "Brasas caem sobre os inimigos.", auto=True,
          cd=3.6, dano=1.6, alcance=260, raio=34, qtd=3, nv_qtd=1),
    # Manuais (botões Poder 1..6).
    poder("onda_luz", "Onda de Luz", "area", "✺", "#fff1b0", "Explosão de luz em volta. Toque no botão.", mp=14,
          cd=5, dano=2.4, alcance=0, raio=95, dur=0.4, empurrao=260),
    poder("passo", "Passo Sombrio", "dash", "➶", "#b88cff", "Avança atravessando a horda, sem levar dano.", mp=6,
          cd=3, dano=1.2, alcance=150, raio=26, vel=620),
    poder("lanca", "Lança Celeste", "projectile", "➹", "#8fe3ff", "Leque de lanças que atravessam inimigos.", mp=12,
          cd=4, dano=2.0, alcance=380, raio=14, vel=520, qtd=5, abertura=0.5, atravessa=True, nv_qtd=1),
    poder("bencao", "Bênção de Lyra", "heal", "✚", "#7dffa0", "Recupera parte da vida.", mp=20, cd=18, cura=0.35,
          max_nv=3, nv_cd=0.15),
    poder("escudo", "Escudo de Fé", "shield", "⛨", "#d9e6ff", "Reduz o dano recebido por alguns segundos.", mp=15, cd=20,
          dur=6, max_nv=3, nv_cd=0.15),
    poder("furia", "Fúria do Vigilante", "fury", "♛", "#ff5050", "Seus golpes ficam muito mais fortes por um tempo.",
          mp=25, cd=26, dano=1.8, dur=8, max_nv=3, nv_cd=0.12),
]

PASSIVAS = [
    ("forca", "Força", "damage", 0.15, 5, "⚔", "#ff9040", "+15% de dano em tudo."),
    ("agilidade", "Agilidade", "speed", 0.08, 5, "»", "#9fffb0", "+8% de velocidade."),
    ("vigor", "Vigor", "maxHp", 0.15, 5, "♥", "#ff5a6a", "+15% de vida máxima."),
    ("foco", "Foco", "cooldown", 0.08, 5, "⌛", "#9fd0ff", "Poderes recarregam 8% mais rápido."),
    ("alcance", "Alcance", "area", 0.12, 5, "◎", "#ffd27a", "+12% de área dos poderes."),
    ("ima", "Ímã", "magnet", 0.4, 4, "✧", "#7fd8ff", "Puxa as gemas de mais longe."),
    ("regeneracao", "Regeneração", "regen", 0.6, 5, "✚", "#7dffa0", "Recupera vida aos poucos."),
    ("armadura", "Armadura", "armor", 2.0, 5, "⛨", "#c0c8d8", "+2 de defesa."),
    ("sabedoria", "Sabedoria", "exp", 0.12, 5, "★", "#fff08a", "+12% de EXP."),
    ("multiplicar", "Multiplicar", "count", 1, 2, "✶", "#ffb0f0", "+1 projétil, lâmina, salto ou brasa."),
]


def etapa2(mcp, chao, luz_vila):
    ops = []
    for s in PODERES:
        ops.append({"op": "adicionar", "caminho": "skills", "valor": s})
    passivas = [{"id": i, "name": n, "stat": st, "amount": a, "maxLevel": mx, "icon": ic, "color": c, "description": d}
                for (i, n, st, a, mx, ic, c, d) in PASSIVAS]
    ops.append({"op": "definir", "caminho": "rpg", "valor": {
        "enabled": True, "startClass": "andarilho", "expBase": 10, "expPow": 1.17, "maxLevel": 60, "mpRegen": 0.045,
        "defWeight": 0.9, "critMul": 2,
        "classes": [{"id": "andarilho", "name": "Andarilho", "hp": 100, "hpLv": 6, "mp": 50, "mpLv": 3, "atk": 10,
                     "atkLv": 1.2, "def": 2, "defLv": 0.3, "crit": 0.06, "slots": []}],
        "levelChoices": True, "choiceCount": 3, "gemType": "t_gema", "startSkills": ["dardo_luz", "onda_luz"],
        "passives": passivas, "enemyPerLevel": 0.08,
        "loot": {"enabled": True, "chance": 0.025, "dropType": "t_saque", "autoEquip": True}}})
    # Controles: joystick à esquerda; ataque grande à direita e os 6 poderes em arco em volta dele.
    controles = [{"label": "◎", "action": "left", "kind": "stick", "x": 0.13, "y": 0.74, "r": 0.13},
                 {"label": "⚔", "action": "attack", "x": 0.88, "y": 0.78, "r": 0.095},
                 {"label": "✋", "action": "action1", "x": 0.95, "y": 0.5, "r": 0.05}]
    arco = [(0.735, 0.86), (0.72, 0.68), (0.775, 0.52), (0.88, 0.47), (0.66, 0.53), (0.62, 0.75)]
    for i, (x, y) in enumerate(arco):
        controles.append({"label": str(i + 1), "action": "skill%d" % (i + 1), "x": x, "y": y, "r": 0.058})
    ops.append({"op": "definir", "caminho": "touchControls", "valor": controles})
    ops.append({"op": "definir", "caminho": "hud", "valor": {"elements": [
        {"kind": "level", "x": 0.02, "y": 0.02, "size": 0.9, "color": "#ffe6b0"},
        {"kind": "health", "style": "bar", "label": "Vida", "x": 0.02, "y": 0.075, "size": 1.1, "color": "#ff5a6e"},
        {"kind": "mp", "label": "MP", "x": 0.02, "y": 0.125, "size": 1.0, "color": "#5f9dff"},
        {"kind": "exp", "label": "EXP", "x": 0.02, "y": 0.17, "size": 0.8, "color": "#ffd36b"},
        {"kind": "quests", "x": 0.72, "y": 0.03, "size": 0.75, "color": "#ffffff"}]}})
    # A fase do cemitério: arena aberta à noite, com mausoléus, lápides e árvores mortas.
    cols, rows = 56, 56
    luz = dict(luz_vila)
    luz.update({"fogStart": 9, "fogEnd": 24, "ambient": 0.36, "ambientColor": "#6c78a8", "sunIntensity": 0.5,
                "sunColor": "#b4c4ff", "skyHorizon": "#2a2140", "skyTop": "#06050c"})
    ops.append({"op": "adicionar", "caminho": "scenes", "valor": {
        "id": "cemiterio", "name": "Cemitério de Valtorre", "cols": cols, "rows": rows, "tileSize": 32, "projection": "3d",
        "bgColor": "#0a0812", "camera3d": {"yaw": 0, "pitch": 55, "distance": 10.5, "fov": 50}, "lighting": luz,
        "level": 1,
        "layers": [{"name": "Chão", "kind": "tiles", "tileset": chao, "solid": False},
                   {"name": "Muralha", "kind": "tiles", "tileset": chao, "solid": True, "height3d": 1.4},
                   {"name": "Objetos", "kind": "objects"}],
        "instances": []}})
    mcp("alterar", projeto=P, operacoes=ops)
    # chão: terra de cemitério com manchas de grama e trilhas
    rnd = random.Random(21)
    mapa = [[5] * cols for _ in range(rows)]
    for _ in range(34):   # manchas de grama (em vez de quadradinhos soltos)
        bx, by, br = rnd.uniform(0, cols), rnd.uniform(0, rows), rnd.uniform(1.5, 4.5)
        for y in range(max(0, int(by - br)), min(rows, int(by + br) + 1)):
            for x in range(max(0, int(bx - br)), min(cols, int(bx + br) + 1)):
                if (x - bx) ** 2 + (y - by) ** 2 <= br * br * rnd.uniform(0.7, 1.0):
                    mapa[y][x] = 1 if rnd.random() < 0.35 else 0
    for k in range(cols):
        for w in (27, 28):
            mapa[w][k] = 2
            mapa[k][w] = 2
    legenda = {str(i): i for i in range(8)}
    mcp("pintar", projeto=P, fase="cemiterio", camada="Chão", x=0, y=0, linhas=["".join(str(t) for t in r) for r in mapa],
        legenda=legenda)
    muro = [[" "] * cols for _ in range(rows)]
    for k in range(cols):
        muro[0][k] = muro[rows - 1][k] = muro[k][0] = muro[k][cols - 1] = "M"
    mcp("pintar", projeto=P, fase="cemiterio", camada="Muralha", x=0, y=0, linhas=["".join(r) for r in muro], legenda={"M": 4})
    objs = []

    def pos(nome, cx, cy, giro=0):
        objs.append({"tipo": nome, "x": round(cx * TS, 1), "y": round(cy * TS, 1), "giro": giro})

    pos("Andarilho", 28, 30, 180)
    pos("Gerador de hordas (cemitério)", 2, 2)
    pos("Gerador de espectros", 3, 2)
    for (x, y, g) in ((14, 14, 45), (42, 14, -45), (14, 42, 135), (42, 42, -135), (28, 9, 0)):
        pos("Mausoléu", x, y, g)
    for (x, y) in ((20, 20), (36, 20), (20, 36), (36, 36), (28, 18), (28, 38), (18, 28), (38, 28)):
        pos("Lampião", x, y)
    for _ in range(70):   # lápides espalhadas (deixando a cruz das trilhas e o centro livres)
        while True:
            x, y = rnd.uniform(3, cols - 3), rnd.uniform(3, rows - 3)
            if abs(x - 28) > 2.5 and abs(y - 28) > 2.5 and (x - 28) ** 2 + (y - 30) ** 2 > 36:
                break
        pos("Lápide com cruz" if rnd.random() < 0.35 else "Lápide", x, y, rnd.uniform(-20, 20))
    for _ in range(16):
        while True:
            x, y = rnd.uniform(3, cols - 3), rnd.uniform(3, rows - 3)
            if abs(x - 28) > 3 and abs(y - 28) > 3:
                break
        pos("Árvore morta", x, y, rnd.uniform(0, 360))
    for (x, y) in ((4, 4), (6, 3), (3, 7), (52, 4), (50, 3), (52, 52), (4, 52), (6, 53), (50, 53)):
        pos("Pinheiro", x, y, rnd.uniform(0, 360))
    mcp("colocar_objetos", projeto=P, fase="cemiterio", objetos=objs)

    def evento(nome, cena, gatilho, acoes, cond=None):
        return {"op": "adicionar", "caminho": "events", "valor": {"name": nome, "enabled": True, "scene": cena,
                                                                   "trigger": gatilho, "conditions": cond or [],
                                                                   "actions": acoes}}

    chegada = {"id": "cs_cemiterio", "name": "Chegada ao cemitério", "skippable": True, "steps": [
        {"type": "csFade", "mode": "out", "color": "#000000", "seconds": 0},
        {"type": "csFade", "mode": "in", "color": "#000000", "seconds": 1.5},
        {"type": "message", "text": "Sobreviva até o amanhecer (5:00). Seus poderes atacam sozinhos; ⚔ e os botões são seus.",
         "seconds": 5},
    ]}
    amanhecer = {"id": "cs_amanhecer", "name": "O amanhecer", "skippable": True, "steps": [
        {"type": "slowMotion", "speed": 0.3, "seconds": 1.5},
        {"type": "csText", "text": "O primeiro raio de sol toca as lápides...", "seconds": 3},
        {"type": "csFade", "mode": "out", "color": "#fff1d0", "seconds": 2},
        {"type": "csText", "text": "Os mortos voltam para a terra. Por enquanto.", "seconds": 4},
        {"type": "csText", "text": "Você sobreviveu à primeira noite de Valtorre.\n\nNível {nivel} · {abates} mortos derrotados",
         "seconds": 5},
        {"type": "csText", "text": "Com a luz do dia, a porta da cripta range... e se abre.", "seconds": 4},
        {"type": "goToScene", "scene": "cripta"},
    ]}
    ops = [{"op": "adicionar", "caminho": "cutscenes", "valor": chegada},
           {"op": "adicionar", "caminho": "cutscenes", "valor": amanhecer},
           evento("Cemitério: começo", "cemiterio", {"type": "start"}, [{"type": "playCutscene", "cutscene": "cs_cemiterio"}]),
           evento("Cemitério: amanhecer", "cemiterio", {"type": "everyFrame"},
                  [{"type": "setGlobal", "name": "amanheceu", "value": 1},
                   {"type": "playCutscene", "cutscene": "cs_amanhecer"}],
                  [{"type": "globalVar", "name": "tempo", "op": ">=", "value": 300},
                   {"type": "globalVar", "name": "amanheceu", "op": "==", "value": 0}])]
    mcp("alterar", projeto=P, operacoes=ops)




# ====================================================================== Etapa 3: a cripta e Aldric

def etapa3(mcp, chao):
    cols, rows = 40, 64
    luz = {"sunYaw": 200, "sunPitch": 60, "sunIntensity": 0.0, "ambient": 0.3, "sunColor": "#ffffff", "ambientColor": "#7a7090",
           "shadows": False, "pointShadows": False, "reflections": False, "ao": 0.8, "sky": False,
           "skyTop": "#000000", "skyHorizon": "#06040a", "fogStart": 8, "fogEnd": 20}
    mcp("alterar", projeto=P, operacoes=[{"op": "adicionar", "caminho": "scenes", "valor": {
        "id": "cripta", "name": "Cripta dos Vigilantes", "cols": cols, "rows": rows, "tileSize": 32, "projection": "3d",
        "bgColor": "#05040a", "camera3d": {"yaw": 0, "pitch": 58, "distance": 9.5, "fov": 50}, "lighting": luz, "level": 6,
        "layers": [{"name": "Chão", "kind": "tiles", "tileset": chao, "solid": False},
                   {"name": "Paredes", "kind": "tiles", "tileset": chao, "solid": True, "height3d": 2.2},
                   {"name": "Objetos", "kind": "objects"}],
        "instances": []}}])
    # Salas cavadas na rocha: tudo parede, e as salas/corredores viram chão.
    solid = [[True] * cols for _ in range(rows)]

    def sala(x0, y0, x1, y1):
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                solid[y][x] = False

    sala(15, 54, 24, 61)   # entrada
    sala(18, 44, 21, 53)   # corredor
    sala(12, 34, 27, 43)   # salão central
    sala(2, 30, 10, 42)    # ossário (oeste)
    sala(10, 37, 12, 39)
    sala(29, 30, 37, 42)   # sarcófagos (leste)
    sala(27, 37, 29, 39)
    sala(18, 24, 21, 33)   # corredor norte
    sala(6, 3, 33, 23)     # arena do altar
    chao_l = ["".join("3" if not solid[y][x] else " " for x in range(cols)) for y in range(rows)]
    parede = ["".join("4" if solid[y][x] else " " for x in range(cols)) for y in range(rows)]
    mcp("pintar", projeto=P, fase="cripta", camada="Chão", x=0, y=0, linhas=chao_l, legenda={"3": 3})
    mcp("pintar", projeto=P, fase="cripta", camada="Paredes", x=0, y=0, linhas=parede, legenda={"4": 4})
    objs = []

    def pos(nome, cx, cy, giro=0):
        objs.append({"tipo": nome, "x": round(cx * TS, 1), "y": round(cy * TS, 1), "giro": giro})

    pos("Andarilho", 20, 59, 180)
    for (x, y) in ((16, 55), (23.5, 55), (13, 35), (26.5, 35), (13, 42.5), (26.5, 42.5), (3, 31), (3, 41.5), (36.5, 31),
                   (36.5, 41.5), (7, 4), (32.5, 4), (7, 22.5), (32.5, 22.5), (19, 26), (7, 13), (32.5, 13), (13, 4),
                   (26, 4)):
        pos("Candelabro", x, y)
    for (x, y) in ((15, 37), (24, 37), (15, 41), (24, 41)):
        pos("Coluna", x, y)
    for (x, y) in ((10, 8), (29.5, 8), (10, 16), (29.5, 16), (14, 12), (25.5, 12)):
        pos("Coluna", x, y)
    for (x, y, g) in ((31, 32, 0), (33.5, 32, 0), (36, 32, 0), (31, 40.5, 0), (36, 40.5, 0)):
        pos("Sarcófago", x, y, g)
    pos("Baú", 6, 31.5, 0)
    pos("Baú", 33.5, 40.5, 0)
    pos("Altar dos Vigilantes", 19.5, 5.2, 0)
    pos("Altar (área)", 19.5, 7.0)
    pos("Entrada da arena (área)", 19.5, 22.5)
    pos("Aldric, o Vigilante Caído", 19.5, 10, 0)
    rnd = random.Random(33)
    grupos = [("Esqueleto da cripta", 18, 56, 3), ("Múmia da cripta", 19, 39, 4), ("Esqueleto da cripta", 20, 36, 3),
              ("Esqueleto da cripta", 6, 36, 6), ("Cavaleiro Ossudo da cripta", 6, 39, 1), ("Carniçal da cripta", 33, 36, 4),
              ("Espectro da cripta", 33, 34, 2), ("Cavaleiro Ossudo da cripta", 19.5, 28, 1),
              ("Múmia da cripta", 19.5, 47, 2)]
    for nome, cx, cy, n in grupos:
        for k in range(n):
            pos(nome, cx + rnd.uniform(-1.6, 1.6), cy + rnd.uniform(-1.4, 1.4), rnd.uniform(0, 360))
    mcp("colocar_objetos", projeto=P, fase="cripta", objetos=objs)

    def fala(quem, texto, **k):
        d = {"speaker": quem, "text": texto}
        d.update(k)
        return d

    A = "Aldric"
    dlg = {"id": "dlg_aldric", "name": "Aldric", "choices": [], "lines": [
        fala(A, "Andarilho... então você também ouviu o sino."),
        fala(A, "Eu desci para reacender a Chama. Mas aqui no escuro uma voz me fez uma promessa: nunca mais perder ninguém."),
        fala(A, "Os mortos não morrem de novo, sabe? Eles só obedecem. É tão... silencioso.", choices=[
            {"text": "Aldric, essa voz está mentindo!", "goto": "mente"},
            {"text": "Os moradores precisam de você.", "goto": "vila"}]),
        fala(A, "Mentindo? Então prove. Mostre que a luz ainda queima.", id="mente", end=True),
        fala(A, "Valtorre precisa de silêncio. E você está fazendo barulho demais.", id="vila", end=True),
    ]}
    dlg_fim = {"id": "dlg_aldric_fim", "name": "Aldric (fim)", "choices": [], "lines": [
        fala(A, "A voz... se calou. Obrigado, andarilho."),
        fala(A, "A tocha benta ainda queima comigo. Leve-a ao altar... e reacenda a Chama."),
        fala(A, "E tome cuidado. A voz não era minha. Ela vem de mais fundo... do poço."),
    ]}
    entrada = {"id": "cs_cripta", "name": "Descida à cripta", "skippable": True, "steps": [
        {"type": "csFade", "mode": "out", "color": "#000000", "seconds": 0},
        {"type": "csText", "text": "Os degraus descem para o frio. Cheiro de cera velha e terra revirada.", "seconds": 4},
        {"type": "csFade", "mode": "in", "color": "#000000", "seconds": 2},
        {"type": "startQuest", "quest": "q_cripta"},
        {"type": "message", "text": "Encontre Aldric no altar dos Vigilantes. Baús guardam equipamentos.", "seconds": 5},
    ]}
    encontro = {"id": "cs_aldric", "name": "Encontro com Aldric", "skippable": True, "steps": [
        {"type": "setGlobal", "name": "encontrou_aldric", "value": 1},
        {"type": "csCamera", "target": "object", "object": "t_aldric", "zoom": 1.5, "seconds": 2, "wait": True},
        {"type": "cameraShake", "intensity": 3, "seconds": 1},
        {"type": "csDialog", "dialog": "dlg_aldric"},
        {"type": "csCamera", "target": "back", "zoom": 1, "seconds": 1, "wait": True},
        {"type": "message", "text": "Aldric, o Vigilante Caído", "seconds": 3},
    ]}
    vitoria = {"id": "cs_vitoria", "name": "Aldric libertado", "skippable": True, "steps": [
        {"type": "slowMotion", "speed": 0.25, "seconds": 2},
        {"type": "cameraShake", "intensity": 6, "seconds": 1.2},
        {"type": "wait", "seconds": 1.5},
        {"type": "csDialog", "dialog": "dlg_aldric_fim"},
        {"type": "message", "text": "Leve a tocha benta ao altar.", "seconds": 4},
    ]}
    final = {"id": "cs_final", "name": "A Chama reacesa", "skippable": True, "steps": [
        {"type": "setGlobal", "name": "chama_acesa", "value": 1},
        {"type": "csCamera", "target": "object", "object": "t_altar", "zoom": 1.6, "seconds": 2, "wait": True},
        {"type": "cameraShake", "intensity": 2, "seconds": 1},
        {"type": "csText", "text": "A Chama do Selo volta a arder, azul e fria como o luar.", "seconds": 4},
        {"type": "csFade", "mode": "out", "color": "#000000", "seconds": 2},
        {"type": "csText", "text": "Em Valtorre, pela primeira vez em sete noites, os sinos ficam em silêncio.", "seconds": 5},
        {"type": "csText", "text": "Mas no fundo do poço, alguém ainda chama o nome de Nina...", "seconds": 5},
        {"type": "csText", "text": "FIM DO ATO I\n\nATO II — A VOZ NO POÇO", "seconds": 4},
        {"type": "goToScene", "scene": "vila_dia"},
    ]}
    missao = {"id": "q_cripta", "name": "A Cripta dos Vigilantes", "autoComplete": True, "rewards": [],
              "description": "Desça à cripta, encontre Aldric e reacenda a Chama do Selo.",
              "objectives": [{"text": "Encontre Aldric", "var": "encontrou_aldric", "target": 1},
                             {"text": "Liberte Aldric", "var": "aldric_derrotado", "target": 1},
                             {"text": "Reacenda a Chama no altar", "var": "chama_acesa", "target": 1}]}

    def evento(nome, gatilho, acoes, cond=None):
        return {"op": "adicionar", "caminho": "events", "valor": {"name": nome, "enabled": True, "scene": "cripta",
                                                                   "trigger": gatilho, "conditions": cond or [],
                                                                   "actions": acoes}}

    g = lambda nome, op, v: {"type": "globalVar", "name": nome, "op": op, "value": v}
    ops = [{"op": "adicionar", "caminho": "dialogs", "valor": dlg},
           {"op": "adicionar", "caminho": "dialogs", "valor": dlg_fim},
           {"op": "adicionar", "caminho": "cutscenes", "valor": entrada},
           {"op": "adicionar", "caminho": "cutscenes", "valor": encontro},
           {"op": "adicionar", "caminho": "cutscenes", "valor": vitoria},
           {"op": "adicionar", "caminho": "cutscenes", "valor": final},
           {"op": "adicionar", "caminho": "quests", "valor": missao},
           evento("Cripta: começo", {"type": "start"}, [{"type": "playCutscene", "cutscene": "cs_cripta"}]),
           evento("Cripta: baú", {"type": "enterArea", "area": "t_bau"},
                  [{"type": "dropLoot", "at": "other", "count": 3, "minRarity": 1, "luck": 1.6},
                   {"type": "emitParticles", "target": "other", "preset": "sparks", "count": 24},
                   {"type": "spawn", "object": "t_bau_aberto", "at": "other", "dx": 0, "dy": 0},
                   {"type": "destroy", "target": "other"}]),
           evento("Cripta: Aldric aparece", {"type": "enterArea", "area": "t_area_chefe"},
                  [{"type": "playCutscene", "cutscene": "cs_aldric"}], [g("encontrou_aldric", "==", 0)]),
           evento("Cripta: Aldric derrotado", {"type": "death", "object": "t_aldric"},
                  [{"type": "setGlobal", "name": "aldric_derrotado", "value": 1},
                   {"type": "playCutscene", "cutscene": "cs_vitoria"}]),
           evento("Cripta: reacender a Chama", {"type": "enterArea", "area": "t_altar_area"},
                  [{"type": "spawn", "object": "t_chama", "at": "other", "dx": 0, "dy": -58},
                   {"type": "playCutscene", "cutscene": "cs_final"}],
                  [g("aldric_derrotado", ">=", 1), g("chama_acesa", "==", 0)]),
           evento("Cripta: altar antes da hora", {"type": "enterArea", "area": "t_altar_area"},
                  [{"type": "message", "text": "O braseiro está frio. A tocha benta está com Aldric.", "seconds": 3}],
                  [g("aldric_derrotado", "==", 0)])]
    mcp("alterar", projeto=P, operacoes=ops)


# ====================================================================== Ato II: as Cisternas Afogadas

def ato2_cisternas(mcp, chao):
    cols, rows = 46, 46
    luz = {"sunYaw": 200, "sunPitch": 60, "sunIntensity": 0.25, "ambient": 0.48, "sunColor": "#9fd8d0", "ambientColor": "#7aa4aa",
           "shadows": False, "pointShadows": False, "reflections": False, "ao": 0.8, "sky": True,
           "skyTop": "#3a6a66", "skyHorizon": "#0e2224", "fogStart": 9, "fogEnd": 22}
    mcp("alterar", projeto=P, operacoes=[{"op": "adicionar", "caminho": "scenes", "valor": {
        "id": "cisternas", "name": "Cisternas Afogadas", "cols": cols, "rows": rows, "tileSize": 32, "projection": "3d",
        "bgColor": "#030708", "camera3d": {"yaw": 0, "pitch": 56, "distance": 10, "fov": 50}, "lighting": luz, "level": 8,
        "layers": [{"name": "Chão", "kind": "tiles", "tileset": chao, "solid": False},
                   {"name": "Paredes", "kind": "tiles", "tileset": chao, "solid": True, "height3d": 2.6},
                   {"name": "Água", "kind": "tiles", "tileset": chao, "solid": False, "water": True, "opacity": 0.6,
                    "elevation3d": 0.25, "waterDepth": 2.0, "waterColor": "#1d5650", "caustics": True, "waterSlow": 0.7},
                   {"name": "Objetos", "kind": "objects"}],
        "instances": []}}])
    solid = [[True] * cols for _ in range(rows)]
    agua = [[False] * cols for _ in range(rows)]

    def sala(x0, y0, x1, y1, molhada=False):
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                solid[y][x] = False
                agua[y][x] = molhada

    sala(20, 40, 25, 44)                 # plataforma da corda (seca)
    sala(6, 12, 39, 39, molhada=True)    # a grande cisterna
    sala(1, 22, 5, 28)                   # sala oeste (alavanca 1)
    sala(40, 22, 44, 28)                 # sala leste (alavanca 2)
    sala(6, 4, 12, 11)                   # sala da fita
    sala(33, 4, 39, 11)                  # sala nordeste (alavanca 3)
    sala(20, 1, 25, 11)                  # corredor norte (grade e saída)
    sala(13, 7, 19, 8)                   # passagens
    sala(26, 7, 32, 8)
    sala(21, 36, 24, 39, molhada=False)  # degraus da plataforma
    mcp("pintar", projeto=P, fase="cisternas", camada="Chão", x=0, y=0,
        linhas=["".join("3" if not solid[y][x] else " " for x in range(cols)) for y in range(rows)], legenda={"3": 3})
    mcp("pintar", projeto=P, fase="cisternas", camada="Paredes", x=0, y=0,
        linhas=["".join("4" if solid[y][x] else " " for x in range(cols)) for y in range(rows)], legenda={"4": 4})
    mcp("pintar", projeto=P, fase="cisternas", camada="Água", x=0, y=0,
        linhas=["".join("6" if agua[y][x] else " " for x in range(cols)) for y in range(rows)], legenda={"6": 6})
    objs = []

    def pos(nome, cx, cy, giro=0):
        objs.append({"tipo": nome, "x": round(cx * TS, 1), "y": round(cy * TS, 1), "giro": giro})

    pos("Andarilho", 22.5, 42.5, 180)
    pos("Gerador de afogados", 2, 44)
    for (x, y) in ((12, 18), (22.5, 18), (33, 18), (12, 33), (33, 33), (17, 25.5), (28, 25.5)):
        pos("Coluna", x, y)
    for (x, y) in ((20.5, 43.5), (24.5, 43.5), (2, 23), (43, 23), (7, 5), (38, 5), (21, 2), (24, 2), (7, 13), (38, 13),
                   (7, 38), (38, 38), (12, 19), (33, 19), (12, 32), (33, 32), (22.5, 19)):
        pos("Candelabro", x, y)
    pos("Alavanca", 2.5, 27, 90)
    pos("Alavanca", 42.5, 27, -90)
    pos("Alavanca", 38, 9, -90)
    pos("Fita de Nina", 8, 6)
    pos("Grade de ferro", 22.5, 4.2)
    pos("Saída das cisternas (área)", 22.5, 2.2)
    mcp("colocar_objetos", projeto=P, fase="cisternas", objetos=objs)

    entrada = {"id": "cs_cisternas", "name": "As Cisternas Afogadas", "skippable": True, "steps": [
        {"type": "csFade", "mode": "out", "color": "#000000", "seconds": 0},
        {"type": "csText", "text": "A corda acaba num degrau de pedra. À frente, uma cisterna enorme, alagada até os joelhos.", "seconds": 5},
        {"type": "csFade", "mode": "in", "color": "#000000", "seconds": 2},
        {"type": "startQuest", "quest": "q_cisternas"},
        {"type": "message", "text": "Puxe as 3 alavancas para escoar a água. Na água você anda mais devagar.", "seconds": 5},
    ]}
    drenar = {"id": "cs_drenar", "name": "A água escoa", "skippable": True, "steps": [
        {"type": "cameraShake", "intensity": 5, "seconds": 2},
        {"type": "layerVisible", "layer": "Água", "visible": False},
        {"type": "csText", "text": "Um ronco fundo... a água escoa pelas grelhas do chão.", "seconds": 3.5},
        {"type": "destroyAll", "object": "t_grade", "sparks": True},
        {"type": "csCamera", "target": "point", "x": 22.5, "y": 5, "zoom": 1.3, "seconds": 1.5, "wait": True},
        {"type": "csText", "text": "Ao norte, a grade de ferro se ergue.", "seconds": 3},
        {"type": "csCamera", "target": "back", "zoom": 1, "seconds": 1, "wait": True},
    ]}
    saida = {"id": "cs_saida_cisternas", "name": "Rumo às catacumbas", "skippable": True, "steps": [
        {"type": "setGlobal", "name": "saiu_cisternas", "value": 1},
        {"type": "csFade", "mode": "out", "color": "#000000", "seconds": 2},
        {"type": "csText", "text": "Mais abaixo, ossos e pedra antiga. O ar cheira a velas apagadas há séculos.", "seconds": 4},
        {"type": "goToScene", "scene": "catacumbas"},
    ]}
    missao = {"id": "q_cisternas", "name": "As Cisternas Afogadas", "autoComplete": True, "rewards": [],
              "description": "Escoe a água das cisternas e siga a voz de Nina.",
              "objectives": [{"text": "Alavancas puxadas", "var": "alavancas", "target": 3},
                             {"text": "Encontre um rastro de Nina", "var": "achou_fita", "target": 1},
                             {"text": "Siga para o norte", "var": "saiu_cisternas", "target": 1}]}

    def evento(nome, gatilho, acoes, cond=None):
        return {"op": "adicionar", "caminho": "events", "valor": {"name": nome, "enabled": True, "scene": "cisternas",
                                                                   "trigger": gatilho, "conditions": cond or [],
                                                                   "actions": acoes}}

    g = lambda nome, op, v: {"type": "globalVar", "name": nome, "op": op, "value": v}
    area = lambda tid: {"type": "enterArea", "area": tid}
    ops = [{"op": "adicionar", "caminho": "cutscenes", "valor": c} for c in (entrada, drenar, saida)]
    ops += [{"op": "adicionar", "caminho": "quests", "valor": missao},
            {"op": "adicionar", "caminho": "items", "valor": {"id": "fita_nina", "name": "Fita vermelha de Nina"}},
            evento("Cisternas: começo", {"type": "start"}, [{"type": "playCutscene", "cutscene": "cs_cisternas"}]),
            evento("Cisternas: alavanca", area("t_alavanca"),
                   [{"type": "spawn", "object": "t_alavanca_puxada", "at": "other", "dx": 0, "dy": 0},
                    {"type": "destroy", "target": "other"},
                    {"type": "addGlobal", "name": "alavancas", "amount": 1},
                    {"type": "cameraShake", "intensity": 2, "seconds": 0.5},
                    {"type": "message", "text": "Alavanca {alavancas}/3", "seconds": 3}]),
            evento("Cisternas: escoar", {"type": "everyFrame"},
                   [{"type": "setGlobal", "name": "drenado", "value": 1}, {"type": "playCutscene", "cutscene": "cs_drenar"}],
                   [g("alavancas", ">=", 3), g("drenado", "==", 0)]),
            evento("Cisternas: fita de Nina", area("t_fita"),
                   [{"type": "setGlobal", "name": "achou_fita", "value": 1}, {"type": "addItem", "item": "fita_nina", "amount": 1},
                    {"type": "destroy", "target": "other"},
                    {"type": "message", "text": "A fita vermelha de Nina, presa numa grelha... ainda úmida. Ela passou por aqui.",
                     "seconds": 5}]),
            evento("Cisternas: saída", area("t_saida_cisternas"), [{"type": "playCutscene", "cutscene": "cs_saida_cisternas"}],
                   [g("drenado", ">=", 1), g("saiu_cisternas", "==", 0)])]
    mcp("alterar", projeto=P, operacoes=ops)


# ====================================================================== Ato II: as Catacumbas de Morvath

def ato2_catacumbas(mcp, chao):
    cols, rows = 56, 60
    luz = {"sunYaw": 200, "sunPitch": 60, "sunIntensity": 0.0, "ambient": 0.34, "sunColor": "#ffffff", "ambientColor": "#86789a",
           "shadows": False, "pointShadows": False, "reflections": False, "ao": 0.8, "sky": False,
           "skyTop": "#000000", "skyHorizon": "#07050b", "fogStart": 8, "fogEnd": 20}
    mcp("alterar", projeto=P, operacoes=[{"op": "adicionar", "caminho": "scenes", "valor": {
        "id": "catacumbas", "name": "Catacumbas de Morvath", "cols": cols, "rows": rows, "tileSize": 32, "projection": "3d",
        "bgColor": "#040308", "camera3d": {"yaw": 0, "pitch": 58, "distance": 9.5, "fov": 50}, "lighting": luz, "level": 10,
        "layers": [{"name": "Chão", "kind": "tiles", "tileset": chao, "solid": False},
                   {"name": "Paredes", "kind": "tiles", "tileset": chao, "solid": True, "height3d": 2.4},
                   {"name": "Água", "kind": "tiles", "tileset": chao, "solid": False, "water": True, "opacity": 0.6,
                    "elevation3d": 0.2, "waterDepth": 1.6, "waterColor": "#1d4650", "caustics": True, "waterSlow": 0.75},
                   {"name": "Objetos", "kind": "objects"}],
        "instances": []}}])
    solid = [[True] * cols for _ in range(rows)]
    agua = [[False] * cols for _ in range(rows)]

    def sala(x0, y0, x1, y1, molhada=False):
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                solid[y][x] = False
                agua[y][x] = molhada

    sala(24, 50, 31, 57)                 # entrada (escada das cisternas)
    sala(26, 42, 29, 49)                 # corredor
    sala(18, 32, 37, 41)                 # salão dos nichos
    sala(4, 30, 15, 43)                  # sala dos ossos (armadilha), oeste
    sala(16, 35, 17, 37)                 # porta oeste da armadilha
    sala(40, 30, 51, 40)                 # salão alagado (leste)
    sala(38, 34, 39, 36)
    sala(42, 41, 49, 48, molhada=False)  # nicho do santuário
    sala(26, 22, 29, 31)                 # corredor norte
    sala(8, 14, 22, 24)                  # galeria oeste (baú)
    sala(23, 18, 25, 19)
    sala(34, 12, 47, 24, molhada=True)   # galeria alagada (baú)
    sala(30, 17, 33, 19)
    sala(18, 3, 37, 16)                  # câmara de Mara
    sala(26, 1, 29, 2)                   # saída (para o fundo)
    for y in range(30, 41):
        for x in range(40, 52):
            agua[y][x] = True
    mcp("pintar", projeto=P, fase="catacumbas", camada="Chão", x=0, y=0,
        linhas=["".join("3" if not solid[y][x] else " " for x in range(cols)) for y in range(rows)], legenda={"3": 3})
    mcp("pintar", projeto=P, fase="catacumbas", camada="Paredes", x=0, y=0,
        linhas=["".join("4" if solid[y][x] else " " for x in range(cols)) for y in range(rows)], legenda={"4": 4})
    mcp("pintar", projeto=P, fase="catacumbas", camada="Água", x=0, y=0,
        linhas=["".join("6" if agua[y][x] and not solid[y][x] else " " for x in range(cols)) for y in range(rows)],
        legenda={"6": 6})
    objs = []

    def pos(nome, cx, cy, giro=0):
        objs.append({"tipo": nome, "x": round(cx * TS, 1), "y": round(cy * TS, 1), "giro": giro})

    pos("Andarilho", 27.5, 55, 180)
    for (x, y) in ((25, 51), (30.5, 51), (19, 33), (36.5, 33), (19, 40.5), (36.5, 40.5), (5, 31), (14.5, 31), (5, 42.5),
                   (14.5, 42.5), (41, 31), (50.5, 31), (43, 47.5), (9, 15), (21.5, 15), (35, 13), (46.5, 13), (19, 4),
                   (36.5, 4), (19, 15.5), (36.5, 15.5), (27, 23)):
        pos("Candelabro", x, y)
    for (x, y) in ((22, 36.5), (33.5, 36.5), (22.5, 7), (32.5, 7), (22.5, 12.5), (32.5, 12.5)):
        pos("Coluna", x, y)
    for (x, y, g) in ((19.5, 37.5, 90), (36, 37.5, -90), (10, 20, 0), (16, 20, 0), (10, 17, 0)):
        pos("Sarcófago", x, y, g)
    pos("Baú", 12, 16, 0)
    pos("Baú", 45, 14, 0)
    pos("Baú", 27.5, 33, 0)
    pos("Santuário de cura", 45.5, 45)
    pos("Sala dos ossos (área)", 9.5, 36.5)
    pos("Câmara de Mara (área)", 27.5, 16.4)
    pos("Mara, a Afogada", 27.5, 8, 0)
    pos("Saída das catacumbas (área)", 27.5, 1.6)
    rnd = random.Random(44)
    grupos = [("Esqueleto da cripta", 27.5, 45, 3), ("Múmia da cripta", 24, 37, 3), ("Carniçal da cripta", 31, 37, 3),
              ("Afogado das catacumbas", 46, 35, 5), ("Espectro da cripta", 45, 37, 2), ("Cavaleiro Ossudo da cripta", 15, 19, 1),
              ("Esqueleto da cripta", 13, 21, 3), ("Afogado das catacumbas", 40, 18, 4), ("Cavaleiro Ossudo da cripta", 27.5, 26, 1)]
    for nome, cx, cy, n in grupos:
        for k in range(n):
            pos(nome, cx + rnd.uniform(-1.4, 1.4), cy + rnd.uniform(-1.2, 1.2), rnd.uniform(0, 360))
    mcp("colocar_objetos", projeto=P, fase="catacumbas", objetos=objs)

    def fala(quem, texto, **k):
        d = {"speaker": quem, "text": texto}
        d.update(k)
        return d

    M_ = "Mara"
    dlg = {"id": "dlg_mara", "name": "Mara", "choices": [], "lines": [
        fala(M_, "Você tem o cheiro da minha casa... da Pedra-Selo, do pão da Lyra."),
        fala(M_, "Eu sou Mara. Mãe da Nina. Fui levada na primeira noite, e a água não me deixa morrer."),
        fala(M_, "Ele me faz cantar o nome dela, para ela descer até aqui. E ela desceu.", choices=[
            {"text": "Onde está a Nina?", "goto": "onde"},
            {"text": "Eu posso te libertar.", "goto": "libertar"}]),
        fala(M_, "Mais fundo. No coração do abismo, com Ele... o Sussurrante.", id="onde", goto="pedido"),
        fala(M_, "Então faça isso depressa.", id="libertar", goto="pedido"),
        fala(M_, "Não consigo parar as minhas mãos. Por favor... me liberte antes que eu machuque a minha filha.", id="pedido",
             end=True),
    ]}
    dlg_fim = {"id": "dlg_mara_fim", "name": "Mara (fim)", "choices": [], "lines": [
        fala(M_, "A água... ficou quieta. Obrigada."),
        fala(M_, "Diga à Nina que a mamãe parou de cantar. Que ela pode voltar para casa."),
        fala(M_, "Ele está esperando lá embaixo. Ele usa as nossas vozes... não acredite em nenhuma delas."),
    ]}
    entrada = {"id": "cs_catacumbas", "name": "As Catacumbas de Morvath", "skippable": True, "steps": [
        {"type": "csFade", "mode": "out", "color": "#000000", "seconds": 0},
        {"type": "csText", "text": "Paredes de ossos empilhados, mais velhos que Valtorre. Em algum lugar, uma mulher canta.", "seconds": 5},
        {"type": "csFade", "mode": "in", "color": "#000000", "seconds": 2},
        {"type": "startQuest", "quest": "q_catacumbas"},
        {"type": "message", "text": "Siga o canto para o norte. Santuários verdes curam.", "seconds": 5},
    ]}
    armadilha = {"id": "cs_armadilha", "name": "A sala dos ossos", "skippable": False, "steps": [
        {"type": "cameraShake", "intensity": 4, "seconds": 1},
        {"type": "csText", "text": "As grades descem! Os ossos das paredes se levantam!", "seconds": 2.5},
    ]}
    encontro = {"id": "cs_mara", "name": "Encontro com Mara", "skippable": True, "steps": [
        {"type": "setGlobal", "name": "encontrou_mara", "value": 1},
        {"type": "csCamera", "target": "object", "object": "t_mara", "zoom": 1.5, "seconds": 2, "wait": True},
        {"type": "csDialog", "dialog": "dlg_mara"},
        {"type": "csCamera", "target": "back", "zoom": 1, "seconds": 1, "wait": True},
        {"type": "message", "text": "Mara, a Afogada", "seconds": 3},
    ]}
    libertada = {"id": "cs_mara_fim", "name": "Mara libertada", "skippable": True, "steps": [
        {"type": "slowMotion", "speed": 0.3, "seconds": 2},
        {"type": "wait", "seconds": 1.2},
        {"type": "csDialog", "dialog": "dlg_mara_fim"},
        {"type": "message", "text": "Ao norte, uma escada desce para a escuridão.", "seconds": 4},
    ]}
    saida = {"id": "cs_saida_catacumbas", "name": "Rumo ao abismo", "skippable": True, "steps": [
        {"type": "setGlobal", "name": "saiu_catacumbas", "value": 1},
        {"type": "csFade", "mode": "out", "color": "#000000", "seconds": 2},
        {"type": "csText", "text": "A escada desce em espiral. Lá embaixo, mil vozes sussurram o seu nome, todas ao mesmo tempo.",
         "seconds": 5},
        {"type": "csText", "text": "Continua: O Coração do Abismo.", "seconds": 4},
        {"type": "endGame", "text": "Ato II — o Sussurrante espera."},
    ]}
    missao = {"id": "q_catacumbas", "name": "As Catacumbas de Morvath", "autoComplete": True, "rewards": [],
              "description": "Siga o canto pelas catacumbas e descubra para onde levaram Nina.",
              "objectives": [{"text": "Sobreviva à sala dos ossos", "var": "armadilha", "target": 2},
                             {"text": "Encontre quem canta", "var": "encontrou_mara", "target": 1},
                             {"text": "Liberte Mara", "var": "mara_libertada", "target": 1},
                             {"text": "Desça mais fundo", "var": "saiu_catacumbas", "target": 1}]}

    def evento(nome, gatilho, acoes, cond=None):
        return {"op": "adicionar", "caminho": "events", "valor": {"name": nome, "enabled": True, "scene": "catacumbas",
                                                                   "trigger": gatilho, "conditions": cond or [],
                                                                   "actions": acoes}}

    g = lambda nome, op, v: {"type": "globalVar", "name": nome, "op": op, "value": v}
    area = lambda tid: {"type": "enterArea", "area": tid}
    # Armadilha: grades nas duas saidas da sala (porta leste e saída sul ficam fechadas) e 10 esqueletos em volta.
    spawn = lambda tipo_, dx, dy: {"type": "spawn", "object": tipo_, "at": "other", "dx": dx * TS, "dy": dy * TS}
    ataque = [spawn("t_grade_arm", 7.5, 0)]
    for k in range(10):
        import math as _m
        a = 2 * _m.pi * k / 10
        ataque.append(spawn("t_esqueleto_arm", _m.cos(a) * 4.2, _m.sin(a) * 4.5))
    ops = [{"op": "adicionar", "caminho": "dialogs", "valor": dlg},
           {"op": "adicionar", "caminho": "dialogs", "valor": dlg_fim}]
    ops += [{"op": "adicionar", "caminho": "cutscenes", "valor": c} for c in (entrada, armadilha, encontro, libertada, saida)]
    ops += [{"op": "adicionar", "caminho": "quests", "valor": missao},
            evento("Catacumbas: começo", {"type": "start"}, [{"type": "playCutscene", "cutscene": "cs_catacumbas"}]),
            evento("Catacumbas: baú", area("t_bau"),
                   [{"type": "dropLoot", "at": "other", "count": 3, "minRarity": 1, "luck": 2},
                    {"type": "emitParticles", "target": "other", "preset": "sparks", "count": 24},
                    {"type": "spawn", "object": "t_bau_aberto", "at": "other", "dx": 0, "dy": 0},
                    {"type": "destroy", "target": "other"}]),
            evento("Catacumbas: santuário", area("t_santuario"),
                   [{"type": "heal", "target": "self", "amount": 99999}, {"type": "restoreMp"},
                    {"type": "emitParticles", "target": "other", "preset": "sparks", "count": 30},
                    {"type": "setGlobal", "name": "santuario_usado", "value": 1},
                    {"type": "message", "text": "A água verde fecha as suas feridas. O santuário se apaga.", "seconds": 3},
                    {"type": "destroy", "target": "other"}],
                   [g("santuario_usado", "==", 0)]),
            evento("Catacumbas: armadilha", area("t_armadilha"),
                   ataque + [{"type": "setGlobal", "name": "armadilha", "value": 1}, {"type": "playCutscene", "cutscene": "cs_armadilha"}],
                   [g("armadilha", "==", 0)]),
            evento("Catacumbas: armadilha vencida", {"type": "everyFrame"},
                   [{"type": "setGlobal", "name": "armadilha", "value": 2},
                    {"type": "destroyAll", "object": "t_grade_arm", "sparks": True},
                    {"type": "dropLoot", "at": "player", "count": 2, "minRarity": 2, "luck": 2},
                    {"type": "message", "text": "As grades sobem. Entre os ossos, algo brilha.", "seconds": 4}],
                   [g("armadilha", "==", 1), {"type": "count", "object": "t_esqueleto_arm", "op": "==", "value": 0}]),
            evento("Catacumbas: Mara aparece", area("t_area_mara"), [{"type": "playCutscene", "cutscene": "cs_mara"}],
                   [g("encontrou_mara", "==", 0)]),
            evento("Catacumbas: Mara libertada", {"type": "death", "object": "t_mara"},
                   [{"type": "setGlobal", "name": "mara_libertada", "value": 1}, {"type": "playCutscene", "cutscene": "cs_mara_fim"}]),
            evento("Catacumbas: saída", area("t_saida_catacumbas"), [{"type": "playCutscene", "cutscene": "cs_saida_catacumbas"}],
                   [g("mara_libertada", ">=", 1), g("saiu_catacumbas", "==", 0)])]
    mcp("alterar", projeto=P, operacoes=ops)


# ====================================================================== vegetação

def variar_tiles(mcp):
    """Troca parte dos tiles por variações do tileset (grama 8/9, calçamento 10, muro com musgo 11 e rachado 12),
    para o chão e os muros não parecerem carimbados. Semente fixa por fase."""
    proj = json.load(open(os.path.join(RAIZ, "projetos", P, "project.json")))
    trocas = {0: [(8, 0.3), (9, 0.18)], 3: [(10, 0.45)], 4: [(11, 0.16), (12, 0.08)]}
    simbolos = {8: "a", 9: "b", 10: "c", 11: "d", 12: "e"}
    for sc in proj["scenes"]:
        rnd = random.Random(sum(map(ord, sc["id"])) * 7)
        cols = sc["cols"]
        for layer in sc["layers"]:
            if layer["kind"] != "tiles" or layer.get("water"):
                continue
            linhas, mudou = [], False
            for y in range(sc["rows"]):
                ln = []
                for x in range(cols):
                    t = layer["tiles"][y * cols + x]
                    novo = None
                    r = rnd.random()
                    for alvo, chance in trocas.get(t, []):
                        if r < chance:
                            novo = alvo
                            break
                        r -= chance
                    ln.append(simbolos[novo] if novo is not None else " ")
                    mudou |= novo is not None
                linhas.append("".join(ln).rstrip())
            if mudou:
                mcp("pintar", projeto=P, fase=sc["id"], camada=layer["name"], x=0, y=0, linhas=linhas,
                    legenda={v: k for k, v in simbolos.items()})


def espalhar_vegetacao(mcp):
    """Tufos de capim, flores e cogumelos pelo chão (longe de muros, caminhos e objetos), balançando ao vento.

    Tiles do chão: 0/1 grama, 2 trilha, 3 calçamento, 5 terra do cemitério. Sorteio com semente fixa: sai igual
    toda vez que o projeto é montado."""
    proj = json.load(open(os.path.join(RAIZ, "projetos", P, "project.json")))
    planos = {
        # fase: {tile do chão: [(tipo, chance por tile)]}
        "scene_1": {0: [("Tufo de grama", 0.55), ("Capim alto", 0.06), ("Flores do campo", 0.06), ("Arbusto", 0.012),
                        ("Pedra com musgo", 0.006)],
                    1: [("Tufo de grama", 0.3), ("Capim seco", 0.12), ("Arbusto", 0.01)]},
        "vila_dia": {0: [("Tufo de grama", 0.55), ("Capim alto", 0.06), ("Flores do campo", 0.09), ("Arbusto", 0.012),
                         ("Pedra com musgo", 0.006)],
                     1: [("Tufo de grama", 0.3), ("Capim seco", 0.12), ("Arbusto", 0.01)]},
        "cemiterio": {0: [("Tufo de grama", 0.4), ("Capim alto", 0.08)],
                      1: [("Capim seco", 0.25), ("Tufo de grama", 0.1)],
                      5: [("Capim seco", 0.07), ("Cogumelos", 0.012), ("Pedra com musgo", 0.006)]},
        "catacumbas": {3: [("Cogumelos", 0.01)]},
        "cisternas": {3: [("Cogumelos", 0.012)]},
    }
    for sc in proj["scenes"]:
        plano = planos.get(sc["id"])
        if not plano:
            continue
        cols, rows = sc["cols"], sc["rows"]
        chao = next(l for l in sc["layers"] if l["kind"] == "tiles")
        base = {8: 0, 9: 0, 10: 3}   # variações (variar_tiles) contam como o tile original
        piso = [base.get(t, t) for t in chao["tiles"]]
        muros = [l for l in sc["layers"] if l["kind"] == "tiles" and l.get("solid")]
        ocupado = set()
        for inst in sc["instances"]:
            cx, cy = int(inst["x"] // TS), int(inst["y"] // TS)
            for dx in (-1, 0, 1):
                for dy in (-2, -1, 0):
                    ocupado.add((cx + dx, cy + dy))
        rnd = random.Random(sum(map(ord, sc["id"])))
        objs = []
        for y in range(rows):
            for x in range(cols):
                t = piso[y * cols + x]
                if t not in plano or (x, y) in ocupado:
                    continue
                perto_muro = any(m["tiles"][yy * cols + xx] >= 0 for m in muros for xx in range(max(0, x - 1), min(cols, x + 2))
                                 for yy in range(max(0, y - 1), min(rows, y + 2)))
                if perto_muro:
                    continue
                # os vizinhos também precisam ser do mesmo tipo de chão (nada de capim no meio da trilha)
                if any(piso[yy * cols + xx] not in plano for xx in (x - 1, x + 1) for yy in (y,)
                       if 0 <= xx < cols):
                    continue
                for _ in range(2):   # até dois tufos por tile (em moitas)
                    for nome, chance in plano[t]:
                        if rnd.random() < chance:
                            objs.append({"tipo": nome, "x": round((x + rnd.uniform(0.1, 0.9)) * TS, 1),
                                         "y": round((y + rnd.uniform(0.2, 1.0)) * TS, 1), "giro": rnd.uniform(0, 360)})
                            break
        # Árvores de copa: só onde há grama em volta (3x3), longe de tudo e uma longe da outra.
        if sc["id"] in ("scene_1", "vila_dia"):
            arvores = []
            for y in range(2, rows - 2):
                for x in range(2, cols - 2):
                    viz = [(xx, yy) for xx in range(x - 2, x + 3) for yy in range(y - 2, y + 3)]
                    if any(piso[yy * cols + xx] not in (0, 1) or (xx, yy) in ocupado for xx, yy in viz):
                        continue
                    if any(m["tiles"][yy * cols + xx] >= 0 for m in muros for xx, yy in viz):
                        continue
                    if any(abs(ax - x) < 5 and abs(ay - y) < 5 for ax, ay in arvores):
                        continue
                    if rnd.random() < 0.25:
                        arvores.append((x, y))
            for (x, y) in arvores:
                objs.append({"tipo": "Árvore de copa", "x": (x + 0.5) * TS, "y": (y + 0.9) * TS, "giro": rnd.uniform(0, 360)})
                # tira o capim de baixo da árvore
                objs[:] = [o for o in objs if o["tipo"] == "Árvore de copa" or abs(o["x"] - (x + 0.5) * TS) > 24
                           or abs(o["y"] - (y + 0.9) * TS) > 24]
        if objs:
            mcp("colocar_objetos", projeto=P, fase=sc["id"], objetos=objs)


# ====================================================================== sons e música

def ligar_sons(mcp, snd, vila_id):
    tipos = {
        "t_heroi": {"attackSound": "espada", "hurtSound": "dor"},
        "t_esqueleto": {"hurtSound": "acerto", "deathSound": "ossos"},
        "t_zumbi": {"hurtSound": "acerto", "deathSound": "gemido"},
        "t_carnical": {"hurtSound": "acerto", "deathSound": "ossos"},
        "t_espectro": {"hurtSound": "acerto", "deathSound": "espectro"},
        "t_cavaleiro": {"hurtSound": "acerto", "deathSound": "ossos", "attackSound": "espada"},
        "t_esqueleto_c": {"hurtSound": "acerto", "deathSound": "ossos"},
        "t_zumbi_c": {"hurtSound": "acerto", "deathSound": "gemido"},
        "t_carnical_c": {"hurtSound": "acerto", "deathSound": "ossos"},
        "t_espectro_c": {"hurtSound": "acerto", "deathSound": "espectro"},
        "t_cavaleiro_c": {"hurtSound": "acerto", "deathSound": "ossos", "attackSound": "espada"},
        "t_aldric": {"hurtSound": "acerto", "deathSound": "rugido", "attackSound": "pancada"},
        "t_gema": {"pickupSound": "gema"},
        "t_saque": {"pickupSound": "saque"},
        "t_afogado": {"hurtSound": "acerto", "deathSound": "gemido"},
        "t_afogado_c": {"hurtSound": "acerto", "deathSound": "gemido"},
        "t_esqueleto_arm": {"hurtSound": "acerto", "deathSound": "ossos"},
        "t_mara": {"hurtSound": "acerto", "deathSound": "espectro", "attackSound": "onda"},
    }
    poderes = {"dardo_luz": "dardo", "laminas": "laminas", "corrente": "raio", "chama": "fogo", "brasas": "fogo",
               "onda_luz": "onda", "passo": "passo", "lanca": "dardo", "bencao": "cura", "escudo": "cura", "furia": "furia"}
    ops = []
    for tid, m in tipos.items():
        ops.append({"op": "mesclar", "caminho": "objectTypes/" + tid, "valor": {k: snd[v] for k, v in m.items()}})
    for pid, som in poderes.items():
        ops.append({"op": "definir", "caminho": "skills/%s/sound" % pid, "valor": snd[som]})
    ops.append({"op": "definir", "caminho": "rpg/levelUpSound", "valor": snd["nivel"]})
    ops.append({"op": "definir", "caminho": "rpg/loot/rareSound", "valor": snd["raro"]})
    for fase, mus in ((vila_id, "musica_vila"), ("vila_dia", "musica_vila"), ("cemiterio", "musica_cemiterio"),
                      ("cripta", "musica_cripta"), ("cisternas", "musica_cemiterio"), ("catacumbas", "musica_cripta")):
        ops.append({"op": "definir", "caminho": "scenes/%s/music" % fase, "valor": snd[mus]})
    # Baú rangendo e o rugido de Aldric ao aparecer.
    ops.append({"op": "adicionar", "caminho": "events/Cripta: baú/actions", "posicao": 0,
                "valor": {"type": "playSound", "sound": snd["bau"], "volume": 1}})
    ops.append({"op": "adicionar", "caminho": "events/Cisternas: alavanca/actions", "posicao": 0,
                "valor": {"type": "playSound", "sound": snd["bau"], "volume": 1}})
    ops.append({"op": "adicionar", "caminho": "cutscenes/cs_drenar/steps", "posicao": 0,
                "valor": {"type": "playSound", "sound": snd["rugido"], "volume": 0.8}})
    ops.append({"op": "adicionar", "caminho": "events/Catacumbas: baú/actions", "posicao": 0,
                "valor": {"type": "playSound", "sound": snd["bau"], "volume": 1}})
    ops.append({"op": "adicionar", "caminho": "events/Catacumbas: santuário/actions", "posicao": 0,
                "valor": {"type": "playSound", "sound": snd["cura"], "volume": 1}})
    ops.append({"op": "adicionar", "caminho": "cutscenes/cs_armadilha/steps", "posicao": 0,
                "valor": {"type": "playSound", "sound": snd["pancada"], "volume": 1}})
    ops.append({"op": "adicionar", "caminho": "cutscenes/cs_mara/steps", "posicao": 2,
                "valor": {"type": "playSound", "sound": snd["espectro"], "volume": 1}})
    ops.append({"op": "adicionar", "caminho": "cutscenes/cs_aldric/steps", "posicao": 2,
                "valor": {"type": "playSound", "sound": snd["rugido"], "volume": 1}})
    mcp("alterar", projeto=P, operacoes=ops)


# ====================================================================== Ato II: a abertura (a vila de dia)

def ato2_abertura(mcp, vila_id):
    # A mesma vila, de dia: cópia da fase (os tiles vêm da original pelo "__src").
    vila = mcp("ler", projeto=P, caminho="scenes/" + vila_id)
    dia = dict(vila)
    dia["id"] = "vila_dia"
    dia["name"] = "Vila de Valtorre (dia)"
    dia["__src"] = vila_id
    dia["lighting"] = dict(vila["lighting"], sunIntensity=0.95, sunPitch=48, sunYaw=150, sunColor="#fff1d8", ambient=0.55,
                           ambientColor="#c8d4ee", skyTop="#7f9cc4", skyHorizon="#d8dde6", fogStart=14, fogEnd=34,
                           pointShadows=False)
    dia["bgColor"] = "#c8d2de"
    dia["music"] = ""
    mcp("alterar", projeto=P, operacoes=[{"op": "adicionar", "caminho": "scenes", "valor": dia}])
    mcp("remover_objetos", projeto=P, fase="vila_dia", tipo="t_nina")
    mcp("remover_objetos", projeto=P, fase="vila_dia", tipo="t_porta_cripta")
    mcp("colocar_objetos", projeto=P, fase="vila_dia", objetos=[
        {"tipo": "Dália, a mercadora", "x": 24.6 * TS, "y": 23.2 * TS, "giro": -30},
        {"tipo": "Poço (área)", "x": 26.6 * TS, "y": 21.2 * TS}])

    def fala(quem, texto, **k):
        d = {"speaker": quem, "text": texto}
        d.update(k)
        return d

    def se(var, valor, op="=="):
        return {"var": var, "op": op, "value": valor}

    def muda(var, valor, op="set"):
        return {"var": var, "op": op, "value": valor}

    B, L, G, D = "Ancião Bertram", "Irmã Lyra", "Gorm", "Dália"
    dialogos = [
        {"id": "dlg_bertram2", "name": "Bertram (Ato II)", "choices": [], "lines": [
            fala(B, "Andarilho! A Nina sumiu esta noite. Junto ao poço só ficaram os sapatinhos dela... e uma marca de mão "
                    "gelada na pedra.", **{"if": se("falou_bertram2", 0)}),
            fala(B, "O poço foi cavado antes da vila, sobre algo mais velho que a Pedra-Selo. Meu avô dizia que lá embaixo "
                    "correm águas que não vêm de lugar nenhum.", **{"if": se("falou_bertram2", 0)}),
            fala(B, "Fale com Lyra e com Gorm antes de descer. E tem uma mercadora nova na praça: talvez ela tenha o que "
                    "você precisa.", **{"if": se("falou_bertram2", 0)},
                 set=[muda("falou_bertram2", 1), muda("conversas2", 1, "add")], end=True),
            fala(B, "Lyra, Gorm, a mercadora... depois, o poço. Traga a menina de volta.", end=True),
        ]},
        {"id": "dlg_lyra2", "name": "Lyra (Ato II)", "choices": [], "lines": [
            fala(L, "Eu sabia que você ia descer. Fiz isto a noite inteira: um Amuleto da Maré.", **{"if": se("ouviu_lyra2", 0)}),
            fala(L, "Ele segura o ar no peito quando a água escura subir. E... se encontrar a mãe da Nina lá embaixo, seja "
                    "gentil. Ela foi levada na primeira noite.", **{"if": se("ouviu_lyra2", 0)},
                 set=[muda("ouviu_lyra2", 1), muda("conversas2", 1, "add"), muda("item:amuleto_mare", 1), muda("item:pocao", 2, "add"),
                      muda("equipar_amuleto", 1)], end=True),
            fala(L, "Que a Chama te guarde, lá embaixo também.", end=True),
        ]},
        {"id": "dlg_gorm2", "name": "Gorm (Ato II)", "choices": [], "lines": [
            fala(G, "Tirei o metal da armadura de Aldric e forjei de novo. Ele ia querer que isso protegesse alguém.",
                 **{"if": se("ouviu_gorm2", 0)}),
            fala(G, "A Lâmina do Vigilante. Ainda está morna da forja... e acho que da raiva dele também.",
                 **{"if": se("ouviu_gorm2", 0)},
                 set=[muda("ouviu_gorm2", 1), muda("conversas2", 1, "add"), muda("item:lamina_vigilante", 1),
                      muda("equipar_lamina", 1)], end=True),
            fala(G, "Volte inteiro. Não tenho metal para outra.", end=True),
        ]},
        {"id": "dlg_dalia", "name": "Dália (loja)", "choices": [], "lines": [
            fala(D, "Viajo de vila em vila comprando o que os mortos deixam para trás. Você tem cara de quem traz bastante.",
                 **{"if": se("conheceu_dalia", 0)}, set=[muda("conheceu_dalia", 1)]),
            fala(D, "Ouro na mão, mercadoria na sua. O que vai ser? (Itens do saque você vende no inventário.)", id="loja",
                 choices=[{"text": "Poção de cura — 25 ouro", "goto": "pocao_ok"},
                          {"text": "Saco misterioso (item raro ou melhor) — 150 ouro", "goto": "saco_ok"},
                          {"text": "Só olhando.", "goto": "tchau"}]),
            fala(D, "Uma poção. Beba devagar.", id="pocao_ok", **{"if": se("item:ouro", 25, ">=")},
                 set=[muda("item:ouro", -25, "add"), muda("item:pocao", 1, "add")], goto="loja"),
            fala(D, "Faltou ouro, andarilho.", **{"if": se("item:ouro", 25, "<")}, goto="loja"),
            fala(D, "Não me pergunte de onde veio. Abra lá fora.", id="saco_ok", **{"if": se("item:ouro", 150, ">=")},
                 set=[muda("item:ouro", -150, "add"), muda("sacos", 1, "add")], goto="loja"),
            fala(D, "Esse saco custa mais do que você tem.", **{"if": se("item:ouro", 150, "<")}, goto="loja"),
            fala(D, "Volte quando os bolsos pesarem.", id="tchau", end=True),
        ]},
    ]
    abertura = {"id": "cs_ato2", "name": "Ato II: a abertura", "skippable": True, "steps": [
        {"type": "csFade", "mode": "out", "color": "#000000", "seconds": 0},
        {"type": "csCamera", "target": "point", "x": 26.6, "y": 21, "zoom": 1.3, "seconds": 0, "wait": True},
        {"type": "csText", "text": "Três dias de paz.", "seconds": 3},
        {"type": "csText", "text": "Na quarta noite, o sino que não existe voltou a tocar.", "seconds": 4},
        {"type": "csFade", "mode": "in", "color": "#000000", "seconds": 2},
        {"type": "csText", "text": "De manhã, a cama de Nina estava vazia.", "seconds": 4},
        {"type": "csCamera", "target": "back", "zoom": 1, "seconds": 1.5, "wait": True},
        {"type": "startQuest", "quest": "q_poco"},
        {"type": "message", "text": "Fale com o Ancião Bertram na praça.", "seconds": 4},
    ]}
    descida = {"id": "cs_descida", "name": "A descida ao poço", "skippable": True, "steps": [
        {"type": "setGlobal", "name": "desceu_poco", "value": 1},
        {"type": "csCamera", "target": "point", "x": 26.6, "y": 20.4, "zoom": 1.6, "seconds": 2, "wait": True},
        {"type": "csText", "text": "Você amarra a corda na roldana e desce. A água lá embaixo está quente como sangue.", "seconds": 4},
        {"type": "csFade", "mode": "out", "color": "#000000", "seconds": 2},
        {"type": "csText", "text": "Lá do fundo, uma voz de menina canta o seu nome.", "seconds": 4},
        {"type": "goToScene", "scene": "cisternas"},
    ]}
    missao = {"id": "q_poco", "name": "A Voz no Poço", "autoComplete": True, "rewards": [],
              "description": "Nina sumiu. Prepare-se na vila e desça pelo poço atrás da voz.",
              "objectives": [{"text": "Fale com Bertram", "var": "falou_bertram2", "target": 1},
                             {"text": "Fale com Lyra", "var": "ouviu_lyra2", "target": 1},
                             {"text": "Fale com Gorm", "var": "ouviu_gorm2", "target": 1},
                             {"text": "Conheça a mercadora", "var": "conheceu_dalia", "target": 1},
                             {"text": "Desça pelo poço", "var": "desceu_poco", "target": 1}]}

    def evento(nome, gatilho, acoes, cond=None):
        return {"op": "adicionar", "caminho": "events", "valor": {"name": nome, "enabled": True, "scene": "vila_dia",
                                                                   "trigger": gatilho, "conditions": cond or [],
                                                                   "actions": acoes}}

    g = lambda nome, op, v: {"type": "globalVar", "name": nome, "op": op, "value": v}
    area = lambda tid: {"type": "enterArea", "area": tid}
    ops = [{"op": "adicionar", "caminho": "dialogs", "valor": d} for d in dialogos]
    ops += [{"op": "adicionar", "caminho": "items", "valor": {
                "id": "amuleto_mare", "name": "Amuleto da Maré", "slot": "amuleto", "mp": 30, "def": 4, "crit": 0.02}},
            {"op": "adicionar", "caminho": "items", "valor": {
                "id": "lamina_vigilante", "name": "Lâmina do Vigilante", "slot": "arma", "damage": 38, "crit": 0.07}},
            {"op": "adicionar", "caminho": "cutscenes", "valor": abertura},
            {"op": "adicionar", "caminho": "cutscenes", "valor": descida},
            {"op": "adicionar", "caminho": "quests", "valor": missao},
            evento("Ato II: começo", {"type": "start"}, [{"type": "playCutscene", "cutscene": "cs_ato2"}],
                   [g("viu_ato2", "==", 0)]),
            evento("Ato II: marca o começo", {"type": "start"}, [{"type": "setGlobal", "name": "viu_ato2", "value": 1}]),
            evento("Ato II: Bertram", area("t_bertram"), [{"type": "showDialog", "dialog": "dlg_bertram2"}]),
            evento("Ato II: Lyra", area("t_lyra"), [{"type": "showDialog", "dialog": "dlg_lyra2"}]),
            evento("Ato II: Gorm", area("t_gorm"), [{"type": "showDialog", "dialog": "dlg_gorm2"}]),
            evento("Ato II: Dália", area("t_dalia"), [{"type": "showDialog", "dialog": "dlg_dalia"}]),
            evento("Ato II: equipa o amuleto", {"type": "everyFrame"},
                   [{"type": "equip", "item": "amuleto_mare"}, {"type": "setGlobal", "name": "equipar_amuleto", "value": 2}],
                   [g("equipar_amuleto", "==", 1)]),
            evento("Ato II: equipa a lâmina", {"type": "everyFrame"},
                   [{"type": "equip", "item": "lamina_vigilante"}, {"type": "setGlobal", "name": "equipar_lamina", "value": 2},
                    {"type": "message", "text": "Lâmina do Vigilante — equipada", "seconds": 3}],
                   [g("equipar_lamina", "==", 1)]),
            evento("Ato II: saco misterioso", {"type": "everyFrame"},
                   [{"type": "dropLoot", "at": "self", "count": 1, "minRarity": 2, "luck": 2.5},
                    {"type": "addGlobal", "name": "sacos", "amount": -1}],
                   [g("sacos", ">", 0)]),
            evento("Ato II: poço (ainda não)", area("t_poco_area"),
                   [{"type": "message", "text": "Prepare-se antes: fale com Bertram, Lyra e Gorm.", "seconds": 3}],
                   [g("conversas2", "<", 3)]),
            evento("Ato II: descer pelo poço", area("t_poco_area"), [{"type": "playCutscene", "cutscene": "cs_descida"}],
                   [g("conversas2", ">=", 3), g("desceu_poco", "==", 0)])]
    mcp("alterar", projeto=P, operacoes=ops)


if __name__ == "__main__":
    main()
