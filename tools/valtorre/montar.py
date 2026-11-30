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
    tileset.tiles(os.path.join(tmp, "chao.png"))
    alturas = json.load(open(os.path.join(tmp, "alturas.json")))

    mcp = Mcp()
    mcp("criar_projeto", nome="Cinzas de Valtorre", pasta=P)
    chao = mcp("importar_imagem", projeto=P, origem=os.path.join(tmp, "chao.png"), arquivo="chao.png", nome="Chão da vila",
               largura_quadro=32, altura_quadro=32)["sheet"]
    mid = {}
    for nome in alturas:
        mid[nome] = mcp("importar_modelo", projeto=P, origem=os.path.join(tmp, nome + ".glb"), nome=nome)["modelo"]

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

    luz_tocha = {"type": "light", "color": "#ffb060", "radius": 5.5, "intensity": 1.5, "flicker": True, "shadows": True}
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
    tipo("t_arvore_morta", "Árvore morta", "arvore_morta", 0.7, 0.7)
    tipo("t_pinheiro", "Pinheiro", "pinheiro", 1.4, 1.4)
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
             {"type": "meleeAttack", "damage": 2, "range": 30, "duration": 0.2, "cooldown": 0.4, "combo": 1,
              "comboWindow": 0.6, "finisherMul": 1.5},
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
    mcp("alterar", projeto=P, operacoes=ops)

    # ------------------------------------------------------------------ fase: a vila à noite
    luz = {"sunYaw": 210, "sunPitch": 38, "sunIntensity": 0.32, "ambient": 0.2, "sunColor": "#9fb4ff",
           "ambientColor": "#55618f", "shadows": True, "pointShadows": True, "reflections": True, "ao": 0.7,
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
        {"type": "csFade", "mode": "out", "color": "#000000", "seconds": 2},
        {"type": "csText", "text": "Fim do começo.\n\nA descida à cripta continua na próxima etapa.", "seconds": 5},
        {"type": "csCamera", "target": "back", "zoom": 1, "seconds": 0, "wait": True},
        {"type": "csFade", "mode": "in", "color": "#000000", "seconds": 1.5},
    ]}
    missao = {"id": "q_chama", "name": "Reacender a Chama", "autoComplete": True, "rewards": [],
              "description": "A Chama do Selo se apagou e os mortos despertaram. Descubra o que aconteceu em Valtorre e vá até a "
                             "cripta sob a capela.",
              "objectives": [{"text": "Fale com o Ancião Bertram", "var": "falou_bertram", "target": 1},
                             {"text": "Ouça a Irmã Lyra", "var": "ouviu_lyra", "target": 1},
                             {"text": "Ouça Gorm, o ferreiro", "var": "ouviu_gorm", "target": 1},
                             {"text": "Ouça Nina", "var": "ouviu_nina", "target": 1},
                             {"text": "Vá até a porta da capela", "var": "chegou_capela", "target": 1}]}

    def evento(nome, gatilho, acoes, cond=None):
        return {"op": "adicionar", "caminho": "events", "valor": {"name": nome, "enabled": True, "scene": "", "trigger": gatilho,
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
    print(json.dumps(mcp("validar", projeto=P), ensure_ascii=False))
    return mcp


if __name__ == "__main__":
    main()
