#!/usr/bin/env python3
"""Gera a biblioteca de arte e sons grátis do editor (android/editor/src/main/assets/biblioteca).

Tudo é desenhado e sintetizado por este programa: arte e sons originais, livres para qualquer uso (CC0), inclusive
em jogos vendidos. Rode de novo para refazer (o resultado é sempre o mesmo).

    python3 tools/biblioteca/gerar.py

Precisa de Pillow e numpy; as músicas viram .ogg com o ffmpeg (sem ffmpeg, ficam .wav).
"""
import json
import math
import os
import random
import shutil
import struct
import subprocess
import sys
import wave

import numpy as np
from PIL import Image, ImageDraw

RAIZ = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SAIDA = os.path.join(RAIZ, "android", "editor", "src", "main", "assets", "biblioteca")
F = 32  # tamanho do quadro
itens = []


def hexc(h, a=255):
    h = h.lstrip("#")
    return (int(h[0:2], 16), int(h[2:4], 16), int(h[4:6], 16), a)


CONTORNO = hexc("#1b1b26")


def escurece(c, k=0.7):
    return (int(c[0] * k), int(c[1] * k), int(c[2] * k), c[3])


def clareia(c, k=0.35):
    return (int(c[0] + (255 - c[0]) * k), int(c[1] + (255 - c[1]) * k), int(c[2] + (255 - c[2]) * k), c[3])


def folha(n, w=F, h=F):
    im = Image.new("RGBA", (w * n, h), (0, 0, 0, 0))
    return im, ImageDraw.Draw(im)


def salvar(im, rel):
    caminho = os.path.join(SAIDA, rel)
    os.makedirs(os.path.dirname(caminho), exist_ok=True)
    im.save(caminho, optimize=True)


def item(**kw):
    itens.append(kw)


def ret(d, box, cor, contorno=True, raio=0):
    if raio:
        d.rounded_rectangle(box, raio, fill=cor, outline=CONTORNO if contorno else None)
    else:
        d.rectangle(box, fill=cor, outline=CONTORNO if contorno else None)


# ---------------------------------------------------------------- personagens (32x32, 8 quadros)
# 0-1 parado, 2-5 andando, 6 pulando, 7 atacando

def personagem(nome, id_, roupa, pele, cabelo, calca, chapeu=None, arma="#c8d0dc"):
    roupa, pele, cabelo, calca = hexc(roupa), hexc(pele), hexc(cabelo), hexc(calca)
    im, d = folha(8)
    for q in range(8):
        ox = q * F
        bob = 1 if q == 1 else 0
        passo = [0, 0, 3, 1, -3, -1, 0, 0][q]
        pulo = q == 6
        # pernas
        for lado, fase in ((-1, passo), (1, -passo)):
            x = ox + 16 + lado * 3
            y0 = 22 - (2 if pulo else 0)
            dx = fase if not pulo else lado * 2
            ret(d, (x - 2 + dx, y0, x + 1 + dx, 29 - (3 if pulo else 0)), calca)
            ret(d, (x - 3 + dx, 28 - (3 if pulo else 0), x + 2 + dx, 30 - (3 if pulo else 0)), escurece(calca, 0.6))
        # corpo
        ret(d, (ox + 11, 14 + bob, ox + 21, 23 + bob), roupa, raio=2)
        d.line((ox + 12, 19 + bob, ox + 20, 19 + bob), fill=escurece(roupa))
        # braço de trás e da frente
        braco_y = 15 + bob
        if q == 7:   # ataque: braço esticado com espada
            ret(d, (ox + 20, braco_y, ox + 27, braco_y + 3), pele)
            d.line((ox + 27, braco_y - 7, ox + 27, braco_y + 1), fill=hexc(arma), width=2)
            d.line((ox + 25, braco_y + 1, ox + 29, braco_y + 1), fill=hexc("#8a5a2b"), width=1)
        elif pulo:
            ret(d, (ox + 19, braco_y - 5, ox + 22, braco_y + 2), pele)
            ret(d, (ox + 10, braco_y - 5, ox + 13, braco_y + 2), pele)
        else:
            sw = -passo
            ret(d, (ox + 19 + (sw > 0), braco_y, ox + 22 + (sw > 0), braco_y + 7), pele)
        # cabeça
        d.ellipse((ox + 10, 3 + bob, ox + 22, 15 + bob), fill=pele, outline=CONTORNO)
        d.chord((ox + 10, 2 + bob, ox + 22, 12 + bob), 180, 360, fill=cabelo, outline=CONTORNO)
        d.point((ox + 19, 9 + bob), fill=CONTORNO)
        d.point((ox + 19, 10 + bob), fill=CONTORNO)
        if chapeu == "elmo":
            d.rectangle((ox + 10, 3 + bob, ox + 22, 8 + bob), fill=hexc("#9aa4b2"), outline=CONTORNO)
            d.line((ox + 16, 1 + bob, ox + 16, 3 + bob), fill=hexc("#d04040"), width=2)
        elif chapeu == "mago":
            d.polygon([(ox + 9, 6 + bob), (ox + 23, 6 + bob), (ox + 17, -2 + bob)], fill=hexc("#5b3fa8"), outline=CONTORNO)
    rel = f"imagens/{id_}.png"
    salvar(im, rel)
    item(id=id_, cat="personagens", nome=nome, arquivo=rel, frameW=F, frameH=F,
         anims={"idle": {"frames": [0, 1], "fps": 3}, "walk": {"frames": [2, 3, 4, 5], "fps": 10},
                "jump": {"frames": [6], "fps": 1, "loop": False}, "fall": {"frames": [6], "fps": 1, "loop": False},
                "attack": {"frames": [7], "fps": 1, "loop": False}},
         preset="platformPlayer", w=14, h=28)


# ---------------------------------------------------------------- inimigos

def slime(nome, id_, cor):
    c = hexc(cor)
    im, d = folha(4)
    for q in range(4):
        ox = q * F
        a = [0, 2, 0, -2][q]
        d.ellipse((ox + 4 - a, 14 + a, ox + 28 + a, 30), fill=c, outline=CONTORNO)
        d.ellipse((ox + 9 - a // 2, 17 + a, ox + 14, 21 + a), fill=clareia(c, 0.6))
        d.rectangle((ox + 12, 21 + a, ox + 13, 24 + a), fill=CONTORNO)
        d.rectangle((ox + 18, 21 + a, ox + 19, 24 + a), fill=CONTORNO)
    rel = f"imagens/{id_}.png"
    salvar(im, rel)
    item(id=id_, cat="inimigos", nome=nome, arquivo=rel, frameW=F, frameH=F,
         anims={"idle": {"frames": [0, 1, 2, 3], "fps": 5}, "walk": {"frames": [0, 1, 2, 3], "fps": 7}},
         preset="enemy", w=22, h=14)


def morcego():
    im, d = folha(4)
    corpo = hexc("#4a3a6a")
    for q in range(4):
        ox = q * F
        asa = [-6, -2, 4, -2][q]
        d.polygon([(ox + 16, 16), (ox + 2, 12 + asa), (ox + 6, 20), (ox + 10, 18)], fill=escurece(corpo), outline=CONTORNO)
        d.polygon([(ox + 16, 16), (ox + 30, 12 + asa), (ox + 26, 20), (ox + 22, 18)], fill=escurece(corpo), outline=CONTORNO)
        d.ellipse((ox + 11, 11, ox + 21, 23), fill=corpo, outline=CONTORNO)
        d.point((ox + 14, 15), fill=hexc("#ff4040"))
        d.point((ox + 18, 15), fill=hexc("#ff4040"))
    salvar(im, "imagens/morcego.png")
    item(id="morcego", cat="inimigos", nome="Morcego", arquivo="imagens/morcego.png", frameW=F, frameH=F,
         anims={"idle": {"frames": [0, 1, 2, 3], "fps": 10}, "walk": {"frames": [0, 1, 2, 3], "fps": 12}},
         preset="enemy", w=18, h=12, voa=True)


def fantasma():
    im, d = folha(4)
    c = hexc("#e8f0ff", 230)
    for q in range(4):
        ox = q * F
        y = [0, -1, -2, -1][q]
        pts = [(ox + 7, 28 + y)]
        for k in range(5):
            pts.append((ox + 7 + k * 4.5 + 2.25, 25 + y + (2 if (k + q) % 2 else 0)))
        pts += [(ox + 25, 28 + y), (ox + 25, 12 + y)]
        d.pieslice((ox + 7, 3 + y, ox + 25, 21 + y), 180, 360, fill=c, outline=CONTORNO)
        d.polygon(pts + [(ox + 7, 12 + y)], fill=c)
        d.line(pts, fill=CONTORNO)
        d.ellipse((ox + 11, 10 + y, ox + 14, 14 + y), fill=CONTORNO)
        d.ellipse((ox + 18, 10 + y, ox + 21, 14 + y), fill=CONTORNO)
    salvar(im, "imagens/fantasma.png")
    item(id="fantasma", cat="inimigos", nome="Fantasma", arquivo="imagens/fantasma.png", frameW=F, frameH=F,
         anims={"idle": {"frames": [0, 1, 2, 3], "fps": 5}, "walk": {"frames": [0, 1, 2, 3], "fps": 6}},
         preset="enemy", w=16, h=22, voa=True)


def esqueleto():
    im, d = folha(4)
    osso = hexc("#ece6d6")
    for q in range(4):
        ox = q * F
        p = [2, 0, -2, 0][q]
        d.line((ox + 14 + p, 22, ox + 13 - p, 30), fill=osso, width=2)
        d.line((ox + 18 - p, 22, ox + 19 + p, 30), fill=osso, width=2)
        for k in range(3):
            d.line((ox + 12, 14 + k * 3, ox + 20, 14 + k * 3), fill=osso, width=1)
        d.line((ox + 16, 13, ox + 16, 23), fill=osso, width=2)
        d.line((ox + 20, 15, ox + 24 - p, 22), fill=osso, width=2)
        d.ellipse((ox + 10, 2, ox + 22, 13), fill=osso, outline=CONTORNO)
        d.rectangle((ox + 13, 6, ox + 15, 8), fill=CONTORNO)
        d.rectangle((ox + 18, 6, ox + 20, 8), fill=CONTORNO)
    salvar(im, "imagens/esqueleto.png")
    item(id="esqueleto", cat="inimigos", nome="Esqueleto", arquivo="imagens/esqueleto.png", frameW=F, frameH=F,
         anims={"idle": {"frames": [1], "fps": 1}, "walk": {"frames": [0, 1, 2, 3], "fps": 8}},
         preset="enemy", w=14, h=28)


def zumbi():
    """Zumbi: anda devagar, mancando, com os braços esticados para a frente (8 quadros como os personagens)."""
    pele, roupa, calca = hexc("#7fb069"), hexc("#6a5a8a"), hexc("#4a4a3a")
    im, d = folha(8)
    for q in range(8):
        ox = q * F
        passo = [0, 0, 2, 1, -2, -1, 0, 0][q]
        bob = [0, 1, 0, 1, 0, 1, 0, 0][q]
        for lado, fase in ((-1, passo), (1, -passo)):
            x = ox + 16 + lado * 3
            ret(d, (x - 2 + fase, 22, x + 1 + fase, 29), calca)
            ret(d, (x - 3 + fase, 28, x + 2 + fase, 30), escurece(calca, 0.6))
        ret(d, (ox + 11, 14 + bob, ox + 21, 23 + bob), roupa, raio=2)
        d.line((ox + 13, 23 + bob, ox + 15, 20 + bob), fill=escurece(roupa, 0.5))   # roupa rasgada
        d.line((ox + 18, 16 + bob, ox + 20, 18 + bob), fill=escurece(roupa, 0.5))
        alc = 7 if q != 7 else 10   # braços esticados (ataque: mais longe)
        ret(d, (ox + 18, 15 + bob, ox + 18 + alc, 18 + bob), pele)
        ret(d, (ox + 17, 18 + bob, ox + 16 + alc, 21 + bob), escurece(pele, 0.85))
        d.ellipse((ox + 10, 3 + bob, ox + 22, 15 + bob), fill=pele, outline=CONTORNO)
        d.chord((ox + 10, 2 + bob, ox + 22, 10 + bob), 180, 360, fill=hexc("#3a3a2a"), outline=CONTORNO)
        d.rectangle((ox + 18, 8 + bob, ox + 20, 10 + bob), fill=hexc("#ffeeaa"))
        d.point((ox + 19, 9 + bob), fill=hexc("#c02020"))
        d.line((ox + 17, 12 + bob, ox + 21, 12 + bob), fill=escurece(pele, 0.5))
    salvar(im, "imagens/zumbi.png")
    item(id="zumbi", cat="inimigos", nome="Zumbi", arquivo="imagens/zumbi.png", frameW=F, frameH=F,
         anims={"idle": {"frames": [0, 1], "fps": 2}, "walk": {"frames": [2, 3, 4, 5], "fps": 6},
                "attack": {"frames": [7], "fps": 1, "loop": False}},
         preset="enemy", w=14, h=28)


# ---------------------------------------------------------------- cenário (árvores e enfeites, 64x64)

def cenario():
    G = 64
    rnd = random.Random("cenario")
    # Árvore de copa redonda
    im, d = folha(1, G, G)
    ret(d, (28, 36, 35, 63), hexc("#7a4a24"))
    for (x, y, r, c) in ((32, 22, 18, "#3f9a3a"), (20, 30, 12, "#358a32"), (44, 30, 12, "#358a32"), (32, 16, 12, "#5fbf4a")):
        d.ellipse((x - r, y - r, x + r, y + r), fill=hexc(c), outline=CONTORNO)
    for _ in range(10):
        x, y = rnd.randrange(16, 48), rnd.randrange(8, 38)
        d.point((x, y), fill=hexc("#8ad86a"))
    salvar(im, "imagens/arvore.png")
    item(id="arvore", cat="cenario", nome="Árvore", arquivo="imagens/arvore.png", frameW=G, frameH=G, anims={},
         preset="solidBlock", w=16, h=56)
    # Pinheiro com neve
    im, d = folha(1, G, G)
    ret(d, (29, 50, 34, 63), hexc("#6a4424"))
    for k, (w, y0) in enumerate(((26, 34), (21, 20), (15, 6))):
        pts = [(32 - w, y0 + 20), (32, y0 - 4), (32 + w, y0 + 20)]
        d.polygon(pts, fill=hexc("#2f6a4a"), outline=CONTORNO)
        d.polygon([(32 - w // 2, y0 + 6), (32, y0 - 4), (32 + w // 2, y0 + 6)], fill=hexc("#f4f8ff"))
    salvar(im, "imagens/pinheiro_neve.png")
    item(id="pinheiro_neve", cat="cenario", nome="Pinheiro com neve", arquivo="imagens/pinheiro_neve.png", frameW=G,
         frameH=G, anims={}, preset="solidBlock", w=16, h=58)
    # Cacto
    im, d = folha(1, G, G)
    verde = hexc("#4a9a4a")
    ret(d, (27, 14, 37, 63), verde, raio=5)
    ret(d, (14, 28, 22, 46), verde, raio=4)
    ret(d, (14, 42, 30, 48), verde, raio=3)
    ret(d, (42, 22, 50, 40), verde, raio=4)
    ret(d, (34, 36, 50, 42), verde, raio=3)
    for _ in range(14):
        x, y = rnd.randrange(28, 37), rnd.randrange(16, 60)
        d.point((x, y), fill=hexc("#e8f0c0"))
    salvar(im, "imagens/cacto.png")
    item(id="cacto", cat="cenario", nome="Cacto", arquivo="imagens/cacto.png", frameW=G, frameH=G, anims={},
         preset="solidBlock", w=14, h=50)
    # Lápide
    im, d = folha(1, G, G)
    pedra = hexc("#8a8f99")
    d.rounded_rectangle((20, 26, 44, 60), 10, fill=pedra, outline=CONTORNO)
    d.rectangle((20, 36, 44, 60), fill=pedra, outline=CONTORNO)
    d.line((21, 37, 43, 37), fill=pedra)
    ret(d, (30, 32, 34, 50), escurece(pedra, 0.7), contorno=False)
    ret(d, (26, 37, 38, 40), escurece(pedra, 0.7), contorno=False)
    d.rectangle((14, 59, 50, 63), fill=hexc("#3f6a3a"))
    salvar(im, "imagens/lapide.png")
    item(id="lapide", cat="cenario", nome="Lápide", arquivo="imagens/lapide.png", frameW=G, frameH=G, anims={},
         preset="solidBlock", w=22, h=30)


# ---------------------------------------------------------------- itens (16x16)

def itens_coletaveis():
    G = 16
    # moeda girando
    im, d = folha(4, G, G)
    ouro = hexc("#ffcc33")
    for q in range(4):
        ox = q * G
        w = [6, 4, 1, 4][q]
        d.ellipse((ox + 8 - w, 2, ox + 8 + w, 14), fill=ouro, outline=escurece(ouro, 0.55))
        if w > 2:
            d.line((ox + 8, 5, ox + 8, 11), fill=clareia(ouro, 0.6))
    salvar(im, "imagens/moeda.png")
    item(id="moeda", cat="itens", nome="Moeda", arquivo="imagens/moeda.png", frameW=G, frameH=G,
         anims={"idle": {"frames": [0, 1, 2, 3], "fps": 8}}, preset="collectible", w=12, h=12, coleta="moeda")
    simples = {
        "coracao": ("Coração", lambda d: (d.polygon([(8, 14), (1, 6), (4, 2), (8, 5), (12, 2), (15, 6)], fill=hexc("#ff4d6d"), outline=CONTORNO))),
        "gema": ("Gema", lambda d: (d.polygon([(8, 1), (14, 6), (8, 15), (2, 6)], fill=hexc("#45d4ff"), outline=CONTORNO),
                                     d.line((5, 6, 11, 6), fill=hexc("#c8f4ff")))),
        "chave": ("Chave", lambda d: (d.ellipse((1, 4, 8, 11), outline=hexc("#ffcc33"), width=2),
                                       d.line((8, 8, 15, 8), fill=hexc("#ffcc33"), width=2), d.line((13, 8, 13, 11), fill=hexc("#ffcc33"), width=2))),
        "pocao": ("Poção", lambda d: (d.rectangle((6, 1, 10, 5), fill=hexc("#c8a070"), outline=CONTORNO),
                                       d.ellipse((2, 4, 14, 15), fill=hexc("#e0405a"), outline=CONTORNO), d.point((5, 8), fill=(255, 255, 255, 255)))),
        "estrela": ("Estrela", lambda d: d.polygon([(8 + 7 * math.cos(math.radians(-90 + k * 36)) * (1 if k % 2 == 0 else 0.45),
                                                      8.5 + 7 * math.sin(math.radians(-90 + k * 36)) * (1 if k % 2 == 0 else 0.45)) for k in range(10)],
                                                     fill=hexc("#ffe14d"), outline=CONTORNO)),
    }
    for id_, (nome, fn) in simples.items():
        im = Image.new("RGBA", (G, G), (0, 0, 0, 0))
        fn(ImageDraw.Draw(im))
        salvar(im, f"imagens/{id_}.png")
        item(id=id_, cat="itens", nome=nome, arquivo=f"imagens/{id_}.png", frameW=G, frameH=G, anims={},
             preset="collectible", w=12, h=12, coleta=id_)
    # baú fechado / aberto
    im, d = folha(2)
    for q in range(2):
        ox = q * F
        madeira = hexc("#9a6a3a")
        ret(d, (ox + 4, 14, ox + 28, 29), madeira)
        if q == 0:
            ret(d, (ox + 4, 8, ox + 28, 16), clareia(madeira, 0.15), raio=3)
        else:
            ret(d, (ox + 4, 4, ox + 28, 9), clareia(madeira, 0.15), raio=3)
            d.rectangle((ox + 6, 14, ox + 26, 17), fill=hexc("#ffcc33"))
        d.rectangle((ox + 14, 14, ox + 18, 19), fill=hexc("#ffcc33"), outline=CONTORNO)
    salvar(im, "imagens/bau.png")
    item(id="bau", cat="itens", nome="Baú", arquivo="imagens/bau.png", frameW=F, frameH=F, anims={},
         preset="decoration", w=24, h=16)


# ---------------------------------------------------------------- blocos (tilesets 32x32, 8 peças)
# 0 topo (com grama/neve), 1 meio, 2 pedra, 3 tijolo, 4 plataforma fina, 5 decoração, 6 água, 7 espinhos

def tileset(nome, id_, topo, terra, pedra, tijolo, deco):
    rnd = random.Random(id_)
    topo, terra, pedra, tijolo, deco = map(hexc, (topo, terra, pedra, tijolo, deco))
    im, d = folha(8)

    def manchas(ox, base, n=10):
        for _ in range(n):
            x, y = rnd.randrange(2, 30), rnd.randrange(8, 30)
            d.rectangle((ox + x, y, ox + x + 1, y + 1), fill=escurece(base, 0.82))

    d.rectangle((0, 0, F - 1, F - 1), fill=terra)
    manchas(0, terra)
    d.rectangle((0, 0, F - 1, 8), fill=topo)
    for x in range(0, F, 4):
        d.polygon([(x, 8), (x + 2, 11), (x + 4, 8)], fill=topo)
    d.line((0, 0, F, 0), fill=clareia(topo))
    d.rectangle((F, 0, 2 * F - 1, F - 1), fill=terra)
    manchas(F, terra, 14)
    d.rectangle((2 * F, 0, 3 * F - 1, F - 1), fill=pedra)
    for _ in range(6):
        x, y = rnd.randrange(0, 26), rnd.randrange(0, 26)
        d.rectangle((2 * F + x, y, 2 * F + x + 6, y + 4), outline=escurece(pedra, 0.75))
    d.rectangle((3 * F, 0, 4 * F - 1, F - 1), fill=escurece(tijolo, 0.6))
    for r in range(4):
        off = 0 if r % 2 == 0 else 8
        for c in range(-1, 3):
            x = 3 * F + off + c * 16
            x0, x1 = max(3 * F, x + 1), min(4 * F - 1, x + 15)
            if x1 >= x0:
                d.rectangle((x0, r * 8 + 1, x1, r * 8 + 7), fill=tijolo)
    d.rectangle((4 * F, 0, 5 * F - 1, 9), fill=escurece(terra, 1.1), outline=CONTORNO)
    d.rectangle((4 * F, 0, 5 * F - 1, 3), fill=topo)
    for k in range(5):
        x = 5 * F + 4 + k * 5
        d.line((x, 31, x + rnd.randrange(-2, 3), 31 - rnd.randrange(6, 14)), fill=deco, width=2)
    agua = hexc("#3a8fd8", 200)
    d.rectangle((6 * F, 4, 7 * F - 1, F - 1), fill=agua)
    for x in range(0, F, 8):
        d.arc((6 * F + x, 0, 6 * F + x + 8, 8), 0, 180, fill=clareia(agua, 0.5))
    for k in range(4):
        x = 7 * F + k * 8
        d.polygon([(x, 31), (x + 4, 18), (x + 8, 31)], fill=hexc("#c8d0dc"), outline=CONTORNO)
    rel = f"imagens/{id_}.png"
    salvar(im, rel)
    item(id=id_, cat="blocos", nome=nome, arquivo=rel, frameW=F, frameH=F, anims={}, tileset=True,
         colisao={"4": "oneWay", "5": "none", "6": "none"},
         terreno={"name": nome + " (chão)", "kind": "3x3", "tiles": [0, 0, 0, 1, 1, 1, 1, 1, 1], "edgesConnect": True})


def tileset3d(nome, id_, chao, muro, caixa, caminho, manchas_chao="#000000"):
    """Blocos para fases 3D (5 quadros, como o blocos3d do exemplo): 0 chão, 1 muro, 2 caixa, 3 água, 4 caminho."""
    rnd = random.Random(id_)
    chao, muro, caixa, caminho, mc = map(hexc, (chao, muro, caixa, caminho, manchas_chao))
    im, d = folha(5)
    d.rectangle((0, 0, F - 1, F - 1), fill=chao)
    for _ in range(26):
        x, y = rnd.randrange(0, 31), rnd.randrange(0, 31)
        d.rectangle((x, y, x, y + 1), fill=escurece(chao, 0.8) if mc[:3] == (0, 0, 0) else mc)
    d.rectangle((F, 0, 2 * F - 1, F - 1), fill=escurece(muro, 0.6))
    for r in range(4):
        off = 0 if r % 2 == 0 else 8
        for c in range(-1, 3):
            x = F + off + c * 16
            x0, x1 = max(F, x + 1), min(2 * F - 1, x + 15)
            if x1 >= x0:
                d.rectangle((x0, r * 8 + 1, x1, r * 8 + 7), fill=muro)
    ret(d, (2 * F, 0, 3 * F - 1, F - 1), caixa)
    ret(d, (2 * F + 3, 3, 3 * F - 4, F - 4), escurece(caixa, 0.85))
    d.line((2 * F + 3, 3, 3 * F - 4, F - 4), fill=escurece(caixa, 0.55), width=2)
    d.line((3 * F - 4, 3, 2 * F + 3, F - 4), fill=escurece(caixa, 0.55), width=2)
    agua = hexc("#3a7fd0")
    d.rectangle((3 * F, 0, 4 * F - 1, F - 1), fill=agua)
    for k in range(3):
        y = 6 + k * 10
        d.line((3 * F + 4 + k * 5, y, 3 * F + 14 + k * 5, y), fill=clareia(agua, 0.6))
    d.rectangle((4 * F, 0, 5 * F - 1, F - 1), fill=caminho)
    for _ in range(5):
        x, y = rnd.randrange(2, 24), rnd.randrange(2, 26)
        d.ellipse((4 * F + x, y, 4 * F + x + 6, y + 4), outline=escurece(caminho, 0.7))
    rel = f"imagens/{id_}.png"
    salvar(im, rel)
    item(id=id_, cat="blocos", nome=nome + " (3D)", arquivo=rel, frameW=F, frameH=F, anims={}, tileset=True, blocos3d=True)


# ---------------------------------------------------------------- fundos (384x216)

def fundo(nome, id_, topo, base, colinas, extra=None):
    W, H = 384, 216
    topo, base = np.array(hexc(topo)[:3], float), np.array(hexc(base)[:3], float)
    g = np.linspace(0, 1, H)[:, None]
    arr = (topo[None, :] * (1 - g) + base[None, :] * g)
    arr = np.repeat(arr[:, None, :], W, axis=1).astype(np.uint8)
    im = Image.fromarray(arr, "RGB").convert("RGBA")
    d = ImageDraw.Draw(im)
    rnd = random.Random(id_)
    if extra == "estrelas":
        for _ in range(90):
            x, y = rnd.randrange(W), rnd.randrange(int(H * 0.6))
            d.point((x, y), fill=(255, 255, 230, rnd.randrange(120, 255)))
        d.ellipse((300, 24, 330, 54), fill=(250, 245, 220, 255))
    elif extra == "sol":
        d.ellipse((290, 30, 340, 80), fill=(255, 240, 160, 255))
    elif extra == "caverna":
        for x in range(0, W, 18):
            h = rnd.randrange(14, 46)
            d.polygon([(x, 0), (x + 9, h), (x + 18, 0)], fill=(40, 34, 48, 255))
    for k, (cor, alt) in enumerate(colinas):
        c = hexc(cor)
        pts = [(0, H)]
        fase, amp = rnd.random() * 6, 10 + 8 * k
        for x in range(0, W + 8, 8):
            pts.append((x, H - alt + amp * math.sin(x / (40 + 25 * k) + fase)))
        pts.append((W, H))
        d.polygon(pts, fill=c)
    rel = f"imagens/{id_}.png"
    salvar(im, rel)
    item(id=id_, cat="fundos", nome=nome, arquivo=rel, frameW=W, frameH=H, anims={}, fundo=True)


# ---------------------------------------------------------------- sons

TAXA = 22050


def salvar_wav(amostras, rel):
    caminho = os.path.join(SAIDA, rel)
    os.makedirs(os.path.dirname(caminho), exist_ok=True)
    a = np.clip(amostras, -1, 1)
    with wave.open(caminho, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(TAXA)
        w.writeframes((a * 32000).astype("<i2").tobytes())


def env(n, ataque=0.005, queda=None):
    t = np.arange(n) / TAXA
    e = np.minimum(1, t / max(ataque, 1e-4))
    dur = n / TAXA
    e *= np.clip(1 - t / dur, 0, 1) ** (queda or 1.5)
    return e


def onda(freq, dur, tipo="quadrada"):
    n = int(dur * TAXA)
    f = np.broadcast_to(np.asarray(freq, float), (n,)) if np.ndim(freq) else np.full(n, float(freq))
    fase = np.cumsum(f) / TAXA
    if tipo == "quadrada":
        return np.where((fase % 1) < 0.5, 0.5, -0.5)
    if tipo == "triangulo":
        return 2 * np.abs(2 * (fase % 1) - 1) - 1
    if tipo == "seno":
        return np.sin(2 * np.pi * fase)
    return np.random.default_rng(int(abs(f[0]))).uniform(-1, 1, n)   # ruído


def sons():
    def var(f0, f1, dur):
        return np.geomspace(f0, f1, int(dur * TAXA))
    defs = {
        "pulo": ("Pulo", lambda: onda(var(280, 720, 0.18), 0.18) * env(int(0.18 * TAXA)) * 0.6),
        "moeda": ("Moeda", lambda: np.concatenate([onda(988, 0.06), onda(1319, 0.22)]) * env(int(0.28 * TAXA), queda=2) * 0.5),
        "dano": ("Dano", lambda: (onda(var(400, 90, 0.25), 0.25) * 0.6 + onda(0, 0.25, "ruido") * 0.25) * env(int(0.25 * TAXA))),
        "explosao": ("Explosão", lambda: onda(0, 0.7, "ruido") * env(int(0.7 * TAXA), queda=3) * 0.9 *
                     np.convolve(np.ones(int(0.7 * TAXA)), [1], "same")),
        "tiro": ("Tiro / magia", lambda: onda(var(1400, 200, 0.2), 0.2) * env(int(0.2 * TAXA), queda=2) * 0.5),
        "powerup": ("Power-up", lambda: onda(var(300, 1200, 0.5), 0.5, "triangulo") * env(int(0.5 * TAXA), ataque=0.02) *
                    (0.6 + 0.4 * onda(18, 0.5, "seno")) * 0.6),
        "passo": ("Passo", lambda: onda(0, 0.06, "ruido") * env(int(0.06 * TAXA), queda=4) * 0.5),
        "porta": ("Porta", lambda: (onda(var(120, 60, 0.4), 0.4, "triangulo") * 0.6 + onda(0, 0.4, "ruido") * 0.1) * env(int(0.4 * TAXA))),
        "vitoria": ("Vitória", lambda: np.concatenate([onda(f, d, "quadrada") * env(int(d * TAXA), queda=0.6) * 0.45
                                                      for f, d in ((523, 0.12), (659, 0.12), (784, 0.12), (1047, 0.45))])),
        "derrota": ("Derrota", lambda: np.concatenate([onda(f, d, "triangulo") * env(int(d * TAXA), queda=0.8) * 0.6
                                                      for f, d in ((392, 0.25), (349, 0.25), (311, 0.25), (262, 0.6))])),
        "clique": ("Clique de botão", lambda: onda(1800, 0.03) * env(int(0.03 * TAXA), queda=3) * 0.4),
        "ataque": ("Golpe de espada", lambda: onda(0, 0.15, "ruido") * env(int(0.15 * TAXA), queda=2) * 0.5 *
                   np.linspace(0.2, 1, int(0.15 * TAXA))),
    }
    for id_, (nome, fn) in defs.items():
        rel = f"sons/{id_}.wav"
        salvar_wav(fn(), rel)
        item(id="som_" + id_, cat="sons", nome=nome, arquivo=rel, som=True)


NOTAS = {n: 440 * 2 ** ((i - 9) / 12) for i, n in enumerate(["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"])}


def nota(nome):
    if nome == "-":
        return 0
    oit = int(nome[-1])
    return NOTAS[nome[:-1]] * 2 ** (oit - 4)


def musica(id_, nome, bpm, melodia, baixo, timbre="quadrada", bateria=True):
    beat = 60 / bpm / 2   # colcheia
    total = len(melodia) * beat
    n = int(total * TAXA)
    mix = np.zeros(n)

    def tocar(seq, tipo, vol, oitava_baixo=False):
        for k, nm in enumerate(seq):
            f = nota(nm)
            if not f:
                continue
            if oitava_baixo:
                f /= 2
            i0 = int(k * beat * TAXA)
            dur = beat * 0.95
            s = onda(f, dur, tipo) * env(int(dur * TAXA), ataque=0.005, queda=0.9) * vol
            mix[i0:i0 + len(s)] += s[: n - i0]

    tocar(melodia, timbre, 0.28)
    tocar(baixo, "triangulo", 0.35, True)
    if bateria:
        for k in range(len(melodia)):
            i0 = int(k * beat * TAXA)
            if k % 4 == 0:
                s = onda(var_kick := np.geomspace(150, 45, int(0.12 * TAXA)), 0.12, "seno") * env(int(0.12 * TAXA), queda=2) * 0.5
            elif k % 4 == 2:
                s = onda(0, 0.08, "ruido") * env(int(0.08 * TAXA), queda=3) * 0.18
            else:
                s = onda(0, 0.02, "ruido") * env(int(0.02 * TAXA), queda=3) * 0.06
            mix[i0:i0 + len(s)] += s[: n - i0]
    tmp = os.path.join(SAIDA, "sons", f"{id_}.wav")
    salvar_wav(mix * 0.9, f"sons/{id_}.wav")
    rel = f"sons/{id_}.wav"
    if shutil.which("ffmpeg"):
        ogg = os.path.join(SAIDA, "sons", f"{id_}.ogg")
        subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", tmp, "-c:a", "vorbis", "-strict", "-2", "-ac", "2", "-b:a", "64k", ogg],
                       check=True)
        os.remove(tmp)
        rel = f"sons/{id_}.ogg"
    item(id="musica_" + id_, cat="musicas", nome=nome, arquivo=rel, som=True, musica=True)


def musicas():
    def rep(s, k):
        return (s.split() * k)
    musica("aventura", "Aventura (alegre)", 140,
           rep("E5 - G5 E5 C5 - D5 E5 F5 - A5 F5 D5 - E5 F5 G5 - C6 G5 E5 - F5 G5 A5 G5 F5 E5 D5 - C5 -", 2),
           rep("C3 - C3 - G3 - G3 - F3 - F3 - C3 - C3 - A2 - A2 - F3 - F3 - G3 - G3 - C3 - C3 -", 2))
    musica("caverna", "Caverna (mistério)", 100,
           rep("A4 - - C5 - - E5 - D5 - - B4 - - G4 - A4 - - E5 - - G5 - F5 - - D5 - - - -", 2),
           rep("A2 - - - A2 - - - F2 - - - F2 - - - D2 - - - D2 - - - E2 - - - E2 - - -", 2), timbre="triangulo", bateria=False)
    musica("batalha", "Batalha (rápida)", 168,
           rep("A4 A4 C5 A4 D5 A4 E5 D5 C5 C5 E5 C5 G5 E5 D5 C5 A4 A4 C5 A4 D5 A4 E5 G5 A5 G5 E5 D5 C5 B4 A4 -", 2),
           rep("A2 A2 A2 A2 A2 A2 A2 A2 F2 F2 F2 F2 G2 G2 G2 G2 A2 A2 A2 A2 A2 A2 A2 A2 F2 F2 G2 G2 E2 E2 E2 E2", 2))


def main():
    if os.path.isdir(SAIDA):
        shutil.rmtree(SAIDA)
    os.makedirs(SAIDA)
    personagem("Herói azul", "heroi_azul", "#3e7bd6", "#f2c29b", "#5a3a1e", "#3a3a4a")
    personagem("Heroína vermelha", "heroina_vermelha", "#d6453e", "#e8b48a", "#2b1a10", "#4a3a2a")
    personagem("Cavaleiro", "cavaleiro", "#8a94a4", "#f2c29b", "#6a4a2a", "#555d6a", chapeu="elmo")
    personagem("Mago", "mago", "#5b3fa8", "#f2c29b", "#d8d8d8", "#3a2a5a", chapeu="mago", arma="#ffcc33")
    slime("Slime verde", "slime_verde", "#58c95a")
    slime("Slime de lava", "slime_lava", "#ff7a3a")
    morcego()
    fantasma()
    esqueleto()
    zumbi()
    cenario()
    itens_coletaveis()
    tileset("Floresta", "blocos_floresta", "#5fbf4a", "#8a5a34", "#8c8c96", "#b05a3a", "#3f9a3a")
    tileset("Caverna", "blocos_caverna", "#6a6a7a", "#4a3f4f", "#5d5d6a", "#6a4a3a", "#7a9a5a")
    tileset("Castelo", "blocos_castelo", "#9aa4b2", "#5d6470", "#7a808c", "#8a8f99", "#6a8a4a")
    tileset("Neve", "blocos_neve", "#f4f8ff", "#7a8aa8", "#a8b4c8", "#8090b0", "#d0e0f0")
    tileset("Deserto", "blocos_deserto", "#ecd28a", "#c89a5a", "#b8a07a", "#c87a4a", "#5a9a4a")
    tileset3d("Floresta", "blocos3d_floresta", "#4f9a3e", "#7a808c", "#9a6a3a", "#8a6a44")
    tileset3d("Caverna", "blocos3d_caverna", "#4a4452", "#5d5d6a", "#6a4a3a", "#6a6070")
    tileset3d("Castelo", "blocos3d_castelo", "#6a707a", "#9aa4b2", "#8a5a34", "#8a8f99")
    tileset3d("Neve", "blocos3d_neve", "#eef4fc", "#a8b4c8", "#8a6a4a", "#c8d4e4", "#c8d8ee")
    tileset3d("Deserto", "blocos3d_deserto", "#e2c47a", "#c89a5a", "#a87a4a", "#c8a66a")
    tileset3d("Cemitério", "blocos3d_cemiterio", "#3a5a36", "#5a5d66", "#5a4430", "#5d5a52")
    fundo("Céu de dia", "fundo_dia", "#5aa8f0", "#cfe8fb", [("#9ad07a", 70), ("#6ab05a", 40)], "sol")
    fundo("Noite estrelada", "fundo_noite", "#0b1030", "#2a3a6a", [("#1d2a4a", 70), ("#121c34", 40)], "estrelas")
    fundo("Pôr do sol", "fundo_por_do_sol", "#3a2a6a", "#ff9a5a", [("#6a3a5a", 70), ("#3a2440", 40)], "sol")
    fundo("Caverna escura", "fundo_caverna", "#1a1622", "#3a2f45", [("#2a2333", 50)], "caverna")
    sons()
    musicas()
    with open(os.path.join(SAIDA, "indice.json"), "w", encoding="utf-8") as f:
        json.dump({"versao": 1, "licenca": "CC0 — arte e sons originais gerados por tools/biblioteca/gerar.py", "itens": itens},
                  f, ensure_ascii=False, indent=1)
    total = sum(os.path.getsize(os.path.join(r, x)) for r, _, fs in os.walk(SAIDA) for x in fs)
    print(f"{len(itens)} itens, {total / 1024:.0f} KB em {SAIDA}")


if __name__ == "__main__":
    sys.exit(main())
