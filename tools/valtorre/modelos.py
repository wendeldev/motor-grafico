"""Modelos low-poly de Cinzas de Valtorre (vila à noite). Uso: python3 modelos.py <pasta de saída>

Escala: 1 unidade = 1 metro. ALTURAS (abaixo) guarda a altura de cada modelo, para o projeto calcular a escala.
"""
import math
import os
import random
import sys

from glb import Modelo, rot_x, rot_z, rot_y

ALTURAS = {}
random.seed(7)

# Paleta noturna, um pouco dessaturada.
C = {
    "pedra": (0.36, 0.36, 0.40), "pedra_escura": (0.24, 0.24, 0.28), "pedra_clara": (0.50, 0.50, 0.54),
    "madeira": (0.36, 0.24, 0.15), "madeira_escura": (0.22, 0.15, 0.10), "reboco": (0.62, 0.56, 0.46),
    "telha": (0.34, 0.16, 0.13), "telha_azul": (0.18, 0.21, 0.30), "palha": (0.50, 0.40, 0.22),
    "janela": (1.0, 0.62, 0.25), "ferro": (0.28, 0.28, 0.30), "folha_escura": (0.12, 0.22, 0.14),
    "tronco_morto": (0.25, 0.21, 0.18), "runa": (0.35, 0.75, 1.0), "sino": (0.55, 0.42, 0.18),
}


def mat_padrao(m):
    return {k: m.material(k, v, rugosidade=0.9) for k, v in C.items() if k not in ("janela", "runa", "ferro", "sino")} | {
        "janela": m.material("janela", (1.0, 0.7, 0.35), rugosidade=0.5, emissivo=(1.0, 0.55, 0.2)),
        "runa": m.material("runa", (0.4, 0.8, 1.0), rugosidade=0.4, emissivo=(0.15, 0.45, 0.9)),
        "ferro": m.material("ferro", C["ferro"], rugosidade=0.5, metal=0.6),
        "sino": m.material("sino", C["sino"], rugosidade=0.4, metal=0.8),
    }


def salvar(m, pasta, nome, altura):
    m.salvar(os.path.join(pasta, nome + ".glb"))
    ALTURAS[nome] = altura


def janela(n, mt, x, y, z, larg=0.5, alt=0.6, eixo="z"):
    """Janela acesa encostada na parede (eixo = parede perpendicular a z ou x)."""
    if eixo == "z":
        n.caixa(mt["madeira_escura"], (x, y, z), (larg + 0.14, alt + 0.14, 0.06))
        n.caixa(mt["janela"], (x, y, z + (0.035 if z > 0 else -0.035)), (larg, alt, 0.04))
    else:
        n.caixa(mt["madeira_escura"], (x, y, z), (0.06, alt + 0.14, larg + 0.14))
        n.caixa(mt["janela"], (x + (0.035 if x > 0 else -0.035), y, z), (0.04, alt, larg))


def casa(pasta, nome, larg=4.0, prof=3.2, alt_parede=2.4, telha="telha", chamine=True, terreo_pedra=True):
    m = Modelo()
    mt = mat_padrao(m)
    n = m.no(nome)
    if terreo_pedra:
        n.caixa(mt["pedra"], (0, 0.45, 0), (larg + 0.1, 0.9, prof + 0.1))
        n.caixa(mt["reboco"], (0, 0.9 + (alt_parede - 0.9) / 2, 0), (larg, alt_parede - 0.9, prof))
    else:
        n.caixa(mt["reboco"], (0, alt_parede / 2, 0), (larg, alt_parede, prof))
    # vigas aparentes
    for x in (-larg / 2, 0, larg / 2):
        n.caixa(mt["madeira_escura"], (x, alt_parede / 2 + 0.2, prof / 2 + 0.02), (0.14, alt_parede - 0.4, 0.06))
        n.caixa(mt["madeira_escura"], (x, alt_parede / 2 + 0.2, -prof / 2 - 0.02), (0.14, alt_parede - 0.4, 0.06))
    n.caixa(mt["madeira_escura"], (0, alt_parede - 0.05, prof / 2 + 0.02), (larg, 0.14, 0.06))
    n.caixa(mt["madeira_escura"], (0, alt_parede - 0.05, -prof / 2 - 0.02), (larg, 0.14, 0.06))
    n.telhado(mt[telha], (0, alt_parede, 0), larg, prof, 1.6, beiral=0.25)
    # porta e janelas (frente = +z)
    n.caixa(mt["madeira"], (-larg / 4, 0.9, prof / 2 + 0.03), (0.8, 1.8, 0.08))
    n.caixa(mt["ferro"], (-larg / 4 + 0.25, 0.95, prof / 2 + 0.08), (0.08, 0.08, 0.05))
    janela(n, mt, larg / 4, 1.5, prof / 2 + 0.03)
    janela(n, mt, -larg / 4, 1.5, -prof / 2 - 0.03)
    janela(n, mt, larg / 4, 1.5, -prof / 2 - 0.03)
    janela(n, mt, larg / 2 + 0.03, 1.5, 0, eixo="x")
    if chamine:
        n.caixa(mt["pedra_escura"], (larg / 3, alt_parede + 1.3, -prof / 5), (0.5, 1.6, 0.5))
    salvar(m, pasta, nome, alt_parede + 2.1)


def ferraria(pasta):
    m = Modelo()
    mt = mat_padrao(m)
    n = m.no("ferraria")
    n.caixa(mt["pedra"], (0, 1.2, -0.6), (4.2, 2.4, 2.4))
    n.telhado(mt["telha"], (0, 2.4, -0.6), 4.2, 2.4, 1.3, beiral=0.2)
    # alpendre aberto com a forja acesa
    for x in (-2.0, 2.0):
        n.caixa(mt["madeira_escura"], (x, 1.1, 1.3), (0.2, 2.2, 0.2))
    n.caixa(mt["palha"], (0, 2.25, 1.0), (4.4, 0.12, 1.4))
    n.caixa(mt["pedra_escura"], (-1.0, 0.5, 0.9), (1.2, 1.0, 0.9))
    n.caixa(mt["janela"], (-1.0, 1.02, 0.9), (0.8, 0.06, 0.6))          # brasas
    n.caixa(mt["pedra_escura"], (-1.0, 1.9, 0.4), (0.6, 1.8, 0.6))      # chaminé da forja
    n.caixa(mt["ferro"], (1.0, 0.55, 1.0), (0.9, 0.3, 0.4))             # bigorna
    n.caixa(mt["madeira_escura"], (1.0, 0.25, 1.0), (0.5, 0.5, 0.5))
    janela(n, mt, 1.2, 1.4, -1.8 - 0.03)
    salvar(m, pasta, "ferraria", 3.7)


def capela(pasta):
    m = Modelo()
    mt = mat_padrao(m)
    n = m.no("capela")
    n.caixa(mt["pedra"], (0, 1.75, 0), (3.6, 3.5, 6.0))
    n.telhado(mt["telha_azul"], (0, 3.5, 0), 6.0, 3.6, 2.2, beiral=0.25, giro=90)
    for z in (-2.9, -1.0, 1.0, 2.9):
        for x in (-1.85, 1.85):
            n.caixa(mt["pedra_escura"], (x, 1.6, z), (0.3, 3.2, 0.4))   # contrafortes
    for z in (-1.6, 0.0, 1.6):
        janela(n, mt, 1.83, 2.0, z, larg=0.45, alt=1.2, eixo="x")
        janela(n, mt, -1.83, 2.0, z, larg=0.45, alt=1.2, eixo="x")
    # fachada (+z): porta dupla da cripta e rosácea
    n.caixa(mt["madeira_escura"], (0, 1.1, 3.03), (1.4, 2.2, 0.1))
    n.caixa(mt["ferro"], (0, 1.1, 3.1), (0.06, 2.0, 0.04))
    n.cilindro(mt["runa"], (0, 2.9, 3.02), 0.45, 0.05, lados=10)
    # torre do sino: só o toco (a torre caiu)
    n.caixa(mt["pedra"], (0, 4.3, -2.3), (1.6, 2.0, 1.6))
    for (x, y, z) in ((-0.6, 5.6, -2.9), (0.5, 5.4, -1.8), (0.6, 5.8, -2.8)):
        n.caixa(mt["pedra"], (x, y, z), (0.4, 0.7 + random.random() * 0.8, 0.4))
    # cruz/espiral no frontão
    n.caixa(mt["pedra_clara"], (0, 6.0, 3.0), (0.15, 0.9, 0.15))
    n.caixa(mt["pedra_clara"], (0, 6.15, 3.0), (0.6, 0.15, 0.15))
    salvar(m, pasta, "capela", 6.5)


def torre_caida(pasta):
    m = Modelo()
    mt = mat_padrao(m)
    n = m.no("torre_caida")
    for i in range(14):
        x, z = random.uniform(-1.6, 1.6), random.uniform(-1.2, 1.2)
        s = random.uniform(0.4, 0.9)
        n.caixa(mt["pedra"] if i % 3 else mt["pedra_escura"], (x, s / 2, z), (s, s * 0.8, s * 1.1), giro=random.uniform(0, 90))
    for i in range(3):
        n.caixa(mt["madeira_escura"], (random.uniform(-1, 1), 0.25, random.uniform(-0.8, 0.8)), (2.2, 0.18, 0.18),
                giro=random.uniform(0, 180))
    # o sino tombado
    n.cilindro(mt["sino"], (0.6, 0.3, 0.5), 0.55, 0.9, lados=10, raio_topo=0.3)
    salvar(m, pasta, "torre_caida", 1.3)


def poco(pasta):
    m = Modelo()
    mt = mat_padrao(m)
    n = m.no("poco")
    n.cilindro(mt["pedra"], (0, 0, 0), 0.9, 0.8, lados=10)
    n.cilindro(mt["pedra_escura"], (0, 0.8, 0), 0.75, 0.02, lados=10)
    for x in (-0.8, 0.8):
        n.caixa(mt["madeira_escura"], (x, 1.3, 0), (0.15, 1.4, 0.15))
    n.caixa(mt["madeira"], (0, 1.85, 0), (1.9, 0.12, 0.12))
    n.telhado(mt["telha"], (0, 2.0, 0), 1.6, 1.2, 0.6, beiral=0.1)
    n.cilindro(mt["madeira"], (0.2, 1.1, 0), 0.15, 0.25, lados=6)
    salvar(m, pasta, "poco", 2.6)


def pedra_selo(pasta):
    m = Modelo()
    mt = mat_padrao(m)
    n = m.no("pedra_selo")
    n.cilindro(mt["pedra_escura"], (0, 0, 0), 1.6, 0.35, lados=8)
    n.cilindro(mt["pedra"], (0, 0.35, 0), 1.2, 0.3, lados=8)
    n.cilindro(mt["pedra_clara"], (0, 0.65, 0), 0.55, 2.6, lados=5, raio_topo=0.25)     # o monólito
    for i in range(5):
        a = 2 * math.pi * i / 5 + 0.3
        n.caixa(mt["runa"], (math.cos(a) * 0.47, 1.4 + (i % 2) * 0.5, math.sin(a) * 0.47), (0.12, 0.35, 0.12))
    # braseiro apagado na frente (a Chama do Selo)
    n.cilindro(mt["ferro"], (0, 0.65, 1.0), 0.35, 0.3, lados=8, raio_topo=0.45)
    n.cilindro(mt["pedra_escura"], (0, 0.93, 1.0), 0.38, 0.03, lados=8)
    salvar(m, pasta, "pedra_selo", 3.25)


def arvore_morta(pasta):
    m = Modelo()
    mt = mat_padrao(m)
    n = m.no("arvore_morta")
    n.cilindro(mt["tronco_morto"], (0, 0, 0), 0.3, 3.2, lados=6, raio_topo=0.12)

    def galho(x, y, z, ang, comp, incl):
        a = math.radians(ang)
        for k in range(4):
            t = k / 4
            px = x + math.cos(a) * comp * t
            pz = z + math.sin(a) * comp * t
            py = y + incl * comp * t
            n.caixa(mt["tronco_morto"], (px, py, pz), (0.12 * (1 - t * 0.6), 0.12 * (1 - t * 0.6), comp / 4 + 0.05), giro=90 - ang)

    galho(0, 2.0, 0, 20, 1.4, 0.6)
    galho(0, 2.5, 0, 160, 1.2, 0.7)
    galho(0, 1.6, 0, 260, 1.0, 0.4)
    galho(0, 2.9, 0, 80, 0.9, 0.8)
    salvar(m, pasta, "arvore_morta", 3.6)


def pinheiro(pasta):
    m = Modelo()
    mt = mat_padrao(m)
    n = m.no("pinheiro")
    n.cilindro(mt["madeira_escura"], (0, 0, 0), 0.22, 1.0, lados=6)
    for i, (r, y) in enumerate(((1.4, 0.8), (1.1, 1.8), (0.8, 2.7))):
        n.cilindro(mt["folha_escura"], (0, y, 0), r, 1.5, lados=7, raio_topo=0.0, giro=i * 20)
    salvar(m, pasta, "pinheiro", 4.2)


def cerca(pasta):
    m = Modelo()
    mt = mat_padrao(m)
    n = m.no("cerca")
    for x in (-0.95, 0.95):
        n.caixa(mt["madeira_escura"], (x, 0.55, 0), (0.14, 1.1, 0.14))
    for y in (0.4, 0.85):
        n.caixa(mt["madeira"], (0, y, 0), (2.0, 0.1, 0.06))
    salvar(m, pasta, "cerca", 1.1)


def lampiao(pasta):
    m = Modelo()
    mt = mat_padrao(m)
    n = m.no("lampiao")
    n.cilindro(mt["ferro"], (0, 0, 0), 0.08, 2.4, lados=6)
    n.caixa(mt["ferro"], (0.25, 2.35, 0), (0.6, 0.06, 0.06))
    n.caixa(mt["janela"], (0.5, 2.05, 0), (0.22, 0.3, 0.22))
    n.cilindro(mt["ferro"], (0.5, 2.2, 0), 0.2, 0.15, lados=4, raio_topo=0.0, giro=45)
    salvar(m, pasta, "lampiao", 2.45)


def lapide(pasta, nome="lapide", cruz=False):
    m = Modelo()
    mt = mat_padrao(m)
    n = m.no(nome)
    if cruz:
        n.caixa(mt["pedra_clara"], (0, 0.6, 0), (0.18, 1.2, 0.14))
        n.caixa(mt["pedra_clara"], (0, 0.85, 0), (0.65, 0.16, 0.14))
    else:
        n.caixa(mt["pedra"], (0, 0.4, 0), (0.6, 0.8, 0.16))
        n.cilindro(mt["pedra"], (0, 0.8, 0), 0.3, 0.16, lados=8)
    n.caixa(mt["pedra_escura"], (0, 0.04, 0.25), (0.7, 0.08, 0.9))
    salvar(m, pasta, nome, 1.2 if cruz else 1.1)


def portao(pasta):
    m = Modelo()
    mt = mat_padrao(m)
    n = m.no("portao_vila")
    for x in (-2.0, 2.0):
        n.caixa(mt["pedra"], (x, 1.5, 0), (0.8, 3.0, 0.8))
        n.cilindro(mt["janela"], (x, 3.0, 0), 0.18, 0.3, lados=6)    # tochas
    n.caixa(mt["madeira_escura"], (0, 3.3, 0), (5.0, 0.35, 0.5))
    n.telhado(mt["telha"], (0, 3.45, 0), 5.0, 0.8, 0.6, beiral=0.15)
    n.caixa(mt["madeira"], (0, 3.0, 0.3), (1.6, 0.5, 0.06))            # placa
    salvar(m, pasta, "portao_vila", 4.1)


def carroca(pasta):
    m = Modelo()
    mt = mat_padrao(m)
    n = m.no("carroca")
    n.caixa(mt["madeira"], (0, 0.8, 0), (2.4, 0.15, 1.3))
    for z in (-0.62, 0.62):
        n.caixa(mt["madeira"], (0, 1.05, z), (2.4, 0.4, 0.08))
    for x in (-0.7, 0.7):
        for z in (-0.72, 0.72):
            n.cilindro(mt["madeira_escura"], (x, 0.45, z), 0.45, 0.1, lados=10, deitado=True)
    n.caixa(mt["madeira_escura"], (1.8, 0.75, 0), (1.4, 0.1, 0.1))
    n.caixa(mt["palha"], (-0.3, 1.1, 0), (1.4, 0.45, 1.0))
    salvar(m, pasta, "carroca", 1.4)


def barril(pasta):
    m = Modelo()
    mt = mat_padrao(m)
    n = m.no("barril")
    n.cilindro(mt["madeira"], (0, 0, 0), 0.35, 0.45, lados=8, raio_topo=0.42)
    n.cilindro(mt["madeira"], (0, 0.45, 0), 0.42, 0.45, lados=8, raio_topo=0.35)
    n.cilindro(mt["ferro"], (0, 0.42, 0), 0.43, 0.06, lados=8)
    salvar(m, pasta, "barril", 0.9)


def caixote(pasta):
    m = Modelo()
    mt = mat_padrao(m)
    n = m.no("caixote")
    n.caixa(mt["madeira"], (0, 0.35, 0), (0.7, 0.7, 0.7))
    n.caixa(mt["madeira_escura"], (0, 0.35, 0), (0.74, 0.12, 0.74))
    salvar(m, pasta, "caixote", 0.7)


# ------------------------------------------------------------------ personagens (partes articuladas + animações)

def personagem(pasta, nome, roupa, pele=(0.80, 0.62, 0.50), cabelo=(0.2, 0.15, 0.1), altura=1.0, largura=1.0,
               capuz=None, manto=None, barba=None, saia=False, cajado=False, espada=False, martelo=False, avental=None,
               olhos=(0.06, 0.05, 0.05), heroi=False):
    """heroi=True: o Andarilho com mais detalhe (peitoral de couro, ombreiras, braçadeiras, cinto com fivela e bolsa,
    joelheiras, cachecol e uma capa separada que esvoaça ao andar)."""
    m = Modelo()
    M = {
        "roupa": m.material("roupa", roupa), "pele": m.material("pele", pele), "cabelo": m.material("cabelo", cabelo),
        "olho": m.material("olho", olhos, rugosidade=0.3), "bota": m.material("bota", (0.16, 0.11, 0.08)),
        "madeira": m.material("madeira", C["madeira"]), "aco": m.material("aco", (0.65, 0.66, 0.70), rugosidade=0.35, metal=0.9),
        "ferro": m.material("ferro", C["ferro"], rugosidade=0.5, metal=0.6),
    }
    if capuz:
        M["capuz"] = m.material("capuz", capuz)
    if manto:
        M["manto"] = m.material("manto", manto)
    if barba:
        M["barba"] = m.material("barba", barba)
    if avental:
        M["avental"] = m.material("avental", avental)
    if heroi:
        M["couro"] = m.material("couro", (0.36, 0.22, 0.13), rugosidade=0.7)
        M["couro_esc"] = m.material("couro_esc", (0.2, 0.12, 0.08), rugosidade=0.75)
        M["metal"] = m.material("metal", (0.55, 0.56, 0.6), rugosidade=0.35, metal=0.85)
        M["latao"] = m.material("latao", (0.78, 0.6, 0.3), rugosidade=0.3, metal=0.9)
        M["capa"] = m.material("capa", manto or (0.32, 0.08, 0.08), rugosidade=0.9)
        manto = None   # a capa do herói é uma peça própria (anima)
    h = altura
    quadril = 0.85 * h
    ombro = 1.45 * h
    lw = 0.13 * largura
    tronco = m.no("tronco", pivo=(0, quadril, 0))
    tronco.caixa(M["roupa"], (0, quadril + 0.33 * h, 0), (0.46 * largura, 0.66 * h, 0.28 * largura))
    tronco.caixa(M["bota"], (0, quadril + 0.03 * h, 0), (0.48 * largura, 0.08 * h, 0.30 * largura))   # cinto
    if saia:
        tronco.cilindro(M["roupa"], (0, 0.18 * h, 0), 0.34 * largura, quadril - 0.18 * h, lados=8, raio_topo=0.24 * largura)
    if avental:
        tronco.caixa(M["avental"], (0, quadril + 0.05 * h, 0.16 * largura), (0.36 * largura, 0.9 * h, 0.04))
    if manto:
        tronco.caixa(M["manto"], (0, quadril + 0.05 * h, -0.17 * largura), (0.5 * largura, 1.1 * h, 0.06))
    if espada:
        tronco.caixa(M["aco"], (0.1, quadril + 0.35 * h, -0.2 * largura), (0.06, 0.9 * h, 0.03))       # bainha nas costas
        tronco.caixa(M["madeira"], (0.1, quadril + 0.85 * h, -0.2 * largura), (0.2, 0.05, 0.06))
    if heroi:
        z = 0.14 * largura
        tronco.caixa(M["couro"], (0, quadril + 0.42 * h, z + 0.01), (0.4 * largura, 0.4 * h, 0.04))       # peitoral
        tronco.caixa(M["couro_esc"], (0, quadril + 0.42 * h, z + 0.035), (0.05, 0.42 * h, 0.02))         # costura
        tronco.caixa(M["couro_esc"], (0.12, quadril + 0.5 * h, -z - 0.01), (0.06, 0.5 * h, 0.03))        # alça (costas)
        tronco.caixa(M["couro_esc"], (0, quadril + 0.03 * h, 0), (0.5 * largura, 0.09 * h, 0.32 * largura))  # cinto
        tronco.caixa(M["latao"], (0, quadril + 0.03 * h, z + 0.025), (0.08, 0.07, 0.03))                # fivela
        tronco.caixa(M["couro"], (-0.2 * largura, quadril - 0.05 * h, 0.06), (0.11, 0.13, 0.08))        # bolsa
        tronco.caixa(M["couro"], (0.18 * largura, quadril - 0.02 * h, 0.1), (0.07, 0.11, 0.05))         # bolsinha
        tronco.caixa(M["capa"], (0, ombro - 0.02, 0.02), (0.36 * largura, 0.08, 0.3 * largura))         # cachecol
        tronco.caixa(M["capa"], (0.06, ombro - 0.14, z + 0.02), (0.08, 0.2, 0.03))                      # ponta
        # capa: presa nos ombros, atrás; esvoaça na caminhada (nó próprio)
        capa = m.no("capa", pai=tronco, pivo=(0, ombro - quadril - 0.02, -0.16 * largura))
        capa.caixa(M["capa"], (0, ombro - 0.32 * h, -0.17 * largura), (0.52 * largura, 0.62 * h, 0.04))
        capa.caixa(M["capa"], (0, ombro - 0.82 * h, -0.18 * largura), (0.6 * largura, 0.42 * h, 0.04))
        capa.caixa(M["couro_esc"], (0, ombro - 0.03, -0.16 * largura), (0.5 * largura, 0.05, 0.05))   # gola
    cab = m.no("cabeca", pai=tronco, pivo=(0, ombro - quadril, 0))
    ycab = ombro + 0.2 * h
    cab.caixa(M["pele"], (0, ycab, 0), (0.3 * h, 0.32 * h, 0.3 * h))
    cab.caixa(M["olho"], (-0.07 * h, ycab + 0.03 * h, 0.151 * h), (0.05 * h, 0.05 * h, 0.01))
    cab.caixa(M["olho"], (0.07 * h, ycab + 0.03 * h, 0.151 * h), (0.05 * h, 0.05 * h, 0.01))
    if capuz:
        cab.caixa(M["capuz"], (0, ycab + 0.04 * h, -0.03 * h), (0.36 * h, 0.4 * h, 0.34 * h))
        cab.caixa(M["capuz"], (0, ycab + 0.2 * h, 0.02 * h), (0.36 * h, 0.08 * h, 0.36 * h))
        if heroi:   # aba na testa, laterais e a ponta caída atrás
            cab.caixa(M["capuz"], (0, ycab + 0.15 * h, 0.17 * h), (0.34 * h, 0.06 * h, 0.04 * h))
            for lado in (-1, 1):
                cab.caixa(M["capuz"], (lado * 0.17 * h, ycab - 0.02 * h, 0.12 * h), (0.04 * h, 0.3 * h, 0.1 * h))
            cab.caixa(M["capuz"], (0, ycab - 0.06 * h, -0.2 * h), (0.2 * h, 0.22 * h, 0.06 * h))
            cab.caixa(M["cabelo"], (0.05 * h, ycab + 0.1 * h, 0.15 * h), (0.16 * h, 0.05 * h, 0.03 * h))   # franja
    else:
        cab.caixa(M["cabelo"], (0, ycab + 0.15 * h, -0.02 * h), (0.32 * h, 0.08 * h, 0.32 * h))
        cab.caixa(M["cabelo"], (0, ycab + 0.02 * h, -0.14 * h), (0.32 * h, 0.28 * h, 0.06 * h))
    if barba:
        cab.caixa(M["barba"], (0, ycab - 0.14 * h, 0.12 * h), (0.24 * h, 0.22 * h, 0.08 * h))
    bracos = {}
    for lado, nome_b in ((-1, "braco_e"), (1, "braco_d")):
        x = lado * (0.23 * largura + 0.06)
        b = m.no(nome_b, pai=tronco, pivo=(x, ombro - quadril, 0))
        b.caixa(M["roupa"], (x, ombro - 0.2 * h, 0), (0.12 * largura, 0.42 * h, 0.13 * largura))
        b.caixa(M["pele"], (x, ombro - 0.5 * h, 0), (0.1 * largura, 0.16 * h, 0.1 * largura))
        if heroi:
            b.caixa(M["metal"], (x + lado * 0.02, ombro - 0.02, 0), (0.18 * largura, 0.09, 0.2 * largura))      # ombreira
            b.caixa(M["metal"], (x + lado * 0.04, ombro - 0.1, 0), (0.15 * largura, 0.06, 0.17 * largura))
            b.caixa(M["couro"], (x, ombro - 0.42 * h, 0), (0.13 * largura, 0.14 * h, 0.14 * largura))        # braçadeira
            b.caixa(M["couro_esc"], (x, ombro - 0.56 * h, 0), (0.11 * largura, 0.07 * h, 0.11 * largura))    # luva
        bracos[nome_b] = (b, x)
    bd, xd = bracos["braco_d"]
    mao = ombro - 0.56 * h
    if espada:
        bd.caixa(M["madeira"], (xd, mao, 0.05), (0.05, 0.05, 0.2))
        bd.caixa(M["ferro"], (xd, mao, 0.16), (0.2, 0.05, 0.04))
        bd.caixa(M["aco"], (xd, mao, 0.55), (0.06, 0.03, 0.75))
    if cajado:
        bd.cilindro(M["madeira"], (xd, 0.02, 0.08), 0.04, 1.75 * h, lados=5)
        bd.esfera(M["madeira"], (xd, 1.8 * h, 0.08), 0.08, detalhe=0)
    if martelo:
        bd.cilindro(M["madeira"], (xd, mao - 0.05, 0.05), 0.035, 0.55, lados=5)
        bd.caixa(M["ferro"], (xd, mao + 0.5, 0.05), (0.14, 0.14, 0.3))
    for lado, nome_p in ((-1, "perna_e"), (1, "perna_d")):
        x = lado * 0.11 * largura
        p = m.no(nome_p, pai=tronco, pivo=(x, 0, 0))
        if not saia:
            p.caixa(M["roupa"], (x, quadril / 2 + 0.06, 0), (lw, quadril - 0.12, lw + 0.02))
        p.caixa(M["bota"], (x, 0.08, 0.03), (lw + 0.02, 0.16, lw + 0.1))
        if heroi:
            p.caixa(M["couro"], (x, 0.24, 0.0), (lw + 0.05, 0.1, lw + 0.05))          # cano da bota
            p.caixa(M["metal"], (x, quadril * 0.48, 0.07), (lw * 0.8, 0.09, 0.04))   # joelheira
    # animações
    parado = {
        "braco_e": [(0, rot_z(-3)), (1.2, rot_z(-6)), (2.4, rot_z(-3))],
        "braco_d": [(0, rot_z(3)), (1.2, rot_z(6)), (2.4, rot_z(3))],
        "cabeca": [(0, rot_x(0)), (1.2, rot_x(4)), (2.4, rot_x(0))],
    }
    passo = 0.7
    andar = {
        "perna_e": [(0, rot_x(28)), (passo / 2, rot_x(-28)), (passo, rot_x(28))],
        "perna_d": [(0, rot_x(-28)), (passo / 2, rot_x(28)), (passo, rot_x(-28))],
        "braco_e": [(0, rot_x(-24)), (passo / 2, rot_x(24)), (passo, rot_x(-24))],
        "braco_d": [(0, rot_x(24)), (passo / 2, rot_x(-24)), (passo, rot_x(24))],
    }
    if heroi:   # a capa (rotação para trás = ângulo positivo em x) balança parada e esvoaça andando
        parado["capa"] = [(0, rot_x(4)), (1.2, rot_x(9)), (2.4, rot_x(4))]
        andar["capa"] = [(0, rot_x(24)), (passo / 4, rot_x(34)), (passo / 2, rot_x(22)), (3 * passo / 4, rot_x(33)),
                         (passo, rot_x(24))]
    m.animacao("idle", parado)
    m.animacao("walk", andar)
    m.animacao("attack", {
        "braco_d": [(0, rot_x(0)), (0.1, rot_x(-150)), (0.22, rot_x(60)), (0.35, rot_x(0))],
        "tronco": [(0, rot_y(0)), (0.1, rot_y(25)), (0.22, rot_y(-30)), (0.35, rot_y(0))],
    })
    m.animacao("hurt", {"tronco": [(0, rot_x(0)), (0.1, rot_x(-14)), (0.3, rot_x(0))]})
    salvar(m, pasta, nome, 1.75 * h + (0.15 if capuz else 0.1))


# ------------------------------------------------------------------ mortos-vivos (leves: a horda tem muitos)

def morto_vivo(pasta, nome, corpo, pele, olhos, altura=1.0, largura=1.0, curvado=0.0, bracos_frente=False, flutua=False,
               armadura=None, arma=False, capuz=None, extra=None):
    """extra: detalhes por personagem — "zumbi" (camisa rasgada, costelas, cabelo ralo), "afogado" (algas, pele
    inchada, água pingando), "aldric" (coroa de espinhos, capa, runas acesas, espada grande), "mara" (cabelo longo,
    vestido em camadas, lágrimas que brilham)."""
    m = Modelo()
    M = {"corpo": m.material("corpo", corpo), "pele": m.material("pele", pele),
         "olho": m.material("olho", olhos, rugosidade=0.3, emissivo=olhos)}
    if armadura:
        M["arm"] = m.material("armadura", armadura, rugosidade=0.45, metal=0.7)
    if capuz:
        M["capuz"] = m.material("capuz", capuz)
    h = altura
    quadril = 0.0 if flutua else 0.8 * h
    ombro = (0.75 if flutua else 1.4) * h
    tronco = m.no("tronco", pivo=(0, quadril + (0.35 if flutua else 0), 0))
    base = quadril + (0.35 if flutua else 0)
    if flutua:   # espectro: manto em cone, sem pernas
        tronco.cilindro(M["corpo"], (0, base - 0.35, 0), 0.38 * largura, ombro - base + 0.5, lados=6, raio_topo=0.18 * largura)
    else:
        tronco.caixa(M["corpo"], (0, base + (ombro - base) / 2, -curvado * 0.3), (0.42 * largura, ombro - base, 0.24 * largura))
    if armadura:
        tronco.caixa(M["arm"], (0, ombro - 0.12 * h, -curvado * 0.3), (0.5 * largura, 0.22 * h, 0.3 * largura))
    cab = m.no("cabeca", pai=tronco, pivo=(0, ombro - base, curvado * 0.25))
    yc = ombro + 0.17 * h
    zc = curvado * 0.25
    cab.caixa(M["capuz"] if capuz else M["pele"], (0, yc, zc), (0.28 * h, 0.3 * h, 0.28 * h))
    for x in (-0.07, 0.07):
        cab.caixa(M["olho"], (x * h, yc + 0.03 * h, zc + 0.141 * h), (0.06 * h, 0.05 * h, 0.01))
    if armadura:
        cab.caixa(M["arm"], (0, yc + 0.12 * h, zc), (0.32 * h, 0.1 * h, 0.32 * h))
    for lado, nb in ((-1, "braco_e"), (1, "braco_d")):
        x = lado * (0.21 * largura + 0.06)
        b = m.no(nb, pai=tronco, pivo=(x, ombro - base, 0))
        b.caixa(M["pele"], (x, ombro - 0.28 * h, 0), (0.1 * largura, 0.56 * h, 0.1 * largura))
        if arma and lado == 1:
            b.caixa(M["arm"] if armadura else M["pele"], (x, ombro - 0.56 * h, 0.4), (0.06, 0.05, 0.85))
    if not flutua:
        for lado, np_ in ((-1, "perna_e"), (1, "perna_d")):
            x = lado * 0.1 * largura
            pn = m.no(np_, pai=tronco, pivo=(x, 0, 0))
            pn.caixa(M["corpo"], (x, quadril / 2 - base + quadril, 0), (0.12 * largura, quadril, 0.13 * largura))
            if extra in ("zumbi", "afogado"):   # canela à mostra e pé descalço
                pn.caixa(M["pele"], (x, 0.12 * h, 0.0), (0.135 * largura, 0.2 * h, 0.145 * largura))
                pn.caixa(M["pele"], (x, 0.03, 0.06), (0.11 * largura, 0.06, 0.2 * largura))
    zt = -curvado * 0.3
    if extra == "zumbi":
        rasgo = m.material("rasgo", tuple(c * 0.6 for c in corpo))
        osso = m.material("osso", (0.82, 0.8, 0.7))
        cabelo = m.material("cabelo_z", (0.16, 0.14, 0.12))
        sangue = m.material("sangue", (0.35, 0.06, 0.05), rugosidade=0.5)
        frente = zt + 0.125 * largura
        for (x, y, w_, h_) in ((-0.1, 0.55, 0.12, 0.2), (0.12, 0.3, 0.1, 0.16), (-0.02, 0.18, 0.18, 0.08)):
            tronco.caixa(rasgo, (x * largura, base + (ombro - base) * y, frente + 0.005), (w_ * largura, h_ * h, 0.02))
        for k in range(3):   # costelas aparecendo
            tronco.caixa(osso, (0.08 * largura, base + (ombro - base) * (0.5 + k * 0.1), frente + 0.012), (0.14 * largura, 0.025, 0.02))
        tronco.caixa(sangue, (-0.12 * largura, base + (ombro - base) * 0.75, frente + 0.01), (0.08, 0.1, 0.02))
        for (x, z) in ((-0.06, 0.02), (0.07, -0.05), (0.0, -0.08)):
            cab.caixa(cabelo, (x * h, yc + 0.16 * h, zc + z * h), (0.07 * h, 0.05 * h, 0.07 * h))
        cab.caixa(M["corpo"], (0, yc - 0.13 * h, zc + 0.12 * h), (0.18 * h, 0.05 * h, 0.06 * h))   # queixo caído
    if extra == "afogado":
        alga = m.material("alga", (0.18, 0.36, 0.18), rugosidade=0.6)
        gota = m.material("gota", (0.5, 0.85, 0.9), rugosidade=0.1, emissivo=(0.08, 0.25, 0.3))
        for (x, y, comp) in ((-0.16, 0.9, 0.5), (0.1, 0.95, 0.35), (0.2, 0.6, 0.3)):
            tronco.caixa(alga, (x * largura, base + (ombro - base) * y - comp * 0.4, zt + 0.13 * largura), (0.05, comp, 0.02))
        tronco.caixa(alga, (0, ombro - 0.02, zt), (0.46 * largura, 0.05, 0.27 * largura))          # alga no pescoço
        cab.caixa(alga, (-0.08 * h, yc + 0.15 * h, zc), (0.12 * h, 0.04 * h, 0.2 * h))
        cab.caixa(alga, (-0.13 * h, yc - 0.05 * h, zc - 0.05 * h), (0.04 * h, 0.3 * h, 0.05 * h))
        for (x, y) in ((-0.14, 0.4), (0.15, 0.25)):
            tronco.caixa(gota, (x * largura, base + (ombro - base) * y, zt + 0.14 * largura), (0.03, 0.06, 0.02))
    if extra == "aldric":
        runa = m.material("runa_a", (0.75, 0.3, 1.0), rugosidade=0.3, emissivo=(0.55, 0.15, 0.9))
        capa = m.material("capa_a", (0.18, 0.06, 0.14))
        for k in range(5):   # coroa de espinhos
            a = math.radians(k * 72)
            cab.caixa(M["arm"], (math.cos(a) * 0.15 * h, yc + 0.22 * h, zc + math.sin(a) * 0.15 * h), (0.05 * h, 0.14 * h, 0.05 * h),
                      giro=k * 72)
        tronco.caixa(capa, (0, base + (ombro - base) * 0.45 - 0.2, zt - 0.17 * largura), (0.6 * largura, ombro - base + 0.4, 0.05))
        tronco.caixa(runa, (0, base + (ombro - base) * 0.6, zt + 0.165 * largura), (0.06, 0.24 * h, 0.02))   # runa no peito
        tronco.caixa(runa, (0, base + (ombro - base) * 0.68, zt + 0.165 * largura), (0.18 * largura, 0.04, 0.02))
        for lado in (-1, 1):   # ombreiras com pontas
            x = lado * (0.21 * largura + 0.06)
            tronco.caixa(M["arm"], (x, ombro + 0.02, 0), (0.2 * largura, 0.12, 0.24 * largura))
            tronco.caixa(M["arm"], (x + lado * 0.06, ombro + 0.12, 0), (0.05, 0.14, 0.05))
    if extra == "mara":
        cabelo = m.material("cabelo_m", (0.05, 0.06, 0.08))
        veu = m.material("veu", tuple(min(1, c * 1.3) for c in corpo))
        lagrima = m.material("lagrima", (0.6, 1.0, 1.0), rugosidade=0.1, emissivo=(0.4, 0.9, 1.0))
        for (x, z, comp) in ((-0.13, 0.0, 0.55), (0.13, 0.0, 0.5), (0.0, -0.13, 0.65), (-0.09, -0.1, 0.6), (0.09, -0.1, 0.58)):
            cab.caixa(cabelo, (x * h, yc - comp * 0.35, zc + z * h), (0.07 * h, comp, 0.06 * h))   # cabelo longo e molhado
        for x in (-0.07, 0.07):
            cab.caixa(lagrima, (x * h, yc - 0.06 * h, zc + 0.145 * h), (0.025 * h, 0.12 * h, 0.01))
        tronco.cilindro(veu, (0, base - 0.4, 0), 0.46 * largura, 0.45, lados=7, raio_topo=0.36 * largura)   # barra do vestido
        tronco.cilindro(cabelo, (0, base - 0.42, 0), 0.47 * largura, 0.05, lados=7)
    frente = -70 if bracos_frente else 0
    passo = 0.9 if not flutua else 1.6
    canais = {"braco_e": [(0, rot_x(frente - 15)), (passo / 2, rot_x(frente + 15)), (passo, rot_x(frente - 15))],
              "braco_d": [(0, rot_x(frente + 15)), (passo / 2, rot_x(frente - 15)), (passo, rot_x(frente + 15))]}
    if not flutua:
        canais["perna_e"] = [(0, rot_x(25)), (passo / 2, rot_x(-25)), (passo, rot_x(25))]
        canais["perna_d"] = [(0, rot_x(-25)), (passo / 2, rot_x(25)), (passo, rot_x(-25))]
    else:
        canais["tronco"] = [(0, rot_x(4)), (passo / 2, rot_x(-4)), (passo, rot_x(4))]
    m.animacao("walk", canais)
    m.animacao("idle", {"cabeca": [(0, rot_z(-6)), (1.0, rot_z(6)), (2.0, rot_z(-6))],
                        "braco_e": [(0, rot_x(frente)), (2.0, rot_x(frente))]})
    m.animacao("attack", {"braco_d": [(0, rot_x(frente)), (0.12, rot_x(-140)), (0.3, rot_x(30)), (0.45, rot_x(frente))],
                          "braco_e": [(0, rot_x(frente)), (0.12, rot_x(-120)), (0.3, rot_x(20)), (0.45, rot_x(frente))]})
    m.animacao("hurt", {"tronco": [(0, rot_x(0)), (0.08, rot_x(-18)), (0.25, rot_x(0))]})
    salvar(m, pasta, nome, (ombro + 0.34 * h) + (0.15 if flutua else 0))


def gema(pasta):
    m = Modelo()
    cr = m.material("cristal", (0.45, 0.8, 1.0), rugosidade=0.2, emissivo=(0.2, 0.6, 1.0))
    n = m.no("gema")
    n.cilindro(cr, (0, 0.25, 0), 0.22, 0.25, lados=4, raio_topo=0.0)
    n.cilindro(cr, (0, 0.25, 0), 0.22, 0.02, lados=4, tampa=False)
    tmp = m.no("baixo", pai=n)
    tmp.cilindro(cr, (0, 0.0, 0), 0.0001, 0.25, lados=4, raio_topo=0.22)
    salvar(m, pasta, "gema", 0.5)


def mausoleu(pasta):
    m = Modelo()
    mt = mat_padrao(m)
    n = m.no("mausoleu")
    n.caixa(mt["pedra_escura"], (0, 0.15, 0), (3.2, 0.3, 3.6))
    n.caixa(mt["pedra"], (0, 1.4, -0.2), (2.6, 2.2, 2.8))
    for x in (-1.15, 1.15):
        n.cilindro(mt["pedra_clara"], (x, 0.3, 1.35), 0.16, 2.2, lados=6)
    n.telhado(mt["pedra_escura"], (0, 2.5, 0.1), 3.0, 3.4, 1.0, beiral=0.1, giro=90)
    n.caixa(mt["madeira_escura"], (0, 1.0, 1.21), (1.0, 1.5, 0.06))
    n.caixa(mt["runa"], (0, 2.15, 1.22), (0.5, 0.08, 0.04))
    salvar(m, pasta, "mausoleu", 3.6)


# ------------------------------------------------------------------ cripta e chefe (Etapa 3)

def bau(pasta, nome, aberto=False):
    m = Modelo()
    mt = mat_padrao(m)
    ouro = m.material("ouro", (0.85, 0.65, 0.2), rugosidade=0.35, metal=0.9)
    n = m.no(nome)
    n.caixa(mt["madeira"], (0, 0.32, 0), (1.1, 0.64, 0.7))
    for x in (-0.5, 0.5):
        n.caixa(ouro, (x, 0.32, 0), (0.08, 0.66, 0.74))
    if aberto:
        n.caixa(mt["madeira"], (0, 0.85, -0.42), (1.1, 0.5, 0.1))
        n.caixa(mt["janela"], (0, 0.6, 0), (0.95, 0.06, 0.55))   # brilho dentro
    else:
        n.caixa(mt["madeira_escura"], (0, 0.72, 0), (1.14, 0.18, 0.74))
        n.caixa(ouro, (0, 0.5, 0.36), (0.18, 0.22, 0.04))
    salvar(m, pasta, nome, 1.1 if aberto else 0.82)


def sarcofago(pasta):
    m = Modelo()
    mt = mat_padrao(m)
    n = m.no("sarcofago")
    n.caixa(mt["pedra_escura"], (0, 0.35, 0), (1.0, 0.7, 2.2))
    n.caixa(mt["pedra"], (0, 0.78, 0), (0.9, 0.16, 2.1))
    n.caixa(mt["pedra_clara"], (0, 0.9, 0.2), (0.35, 0.1, 1.2))   # a figura deitada na tampa
    n.esfera(mt["pedra_clara"], (0, 0.95, -0.55), 0.16, detalhe=0)
    salvar(m, pasta, "sarcofago", 1.1)


def candelabro(pasta):
    m = Modelo()
    mt = mat_padrao(m)
    n = m.no("candelabro")
    n.cilindro(mt["ferro"], (0, 0, 0), 0.25, 0.08, lados=6)
    n.cilindro(mt["ferro"], (0, 0.08, 0), 0.05, 1.5, lados=6)
    for x in (-0.25, 0, 0.25):
        n.cilindro(mt["reboco"], (x, 1.55, 0), 0.04, 0.22, lados=5)
        n.cilindro(mt["janela"], (x, 1.77, 0), 0.03, 0.08, lados=4, raio_topo=0.0)
    n.caixa(mt["ferro"], (0, 1.55, 0), (0.6, 0.04, 0.06))
    salvar(m, pasta, "candelabro", 1.85)


def coluna(pasta):
    m = Modelo()
    mt = mat_padrao(m)
    n = m.no("coluna")
    n.caixa(mt["pedra_escura"], (0, 0.15, 0), (0.9, 0.3, 0.9))
    n.cilindro(mt["pedra"], (0, 0.3, 0), 0.32, 3.0, lados=8)
    n.caixa(mt["pedra_escura"], (0, 3.45, 0), (0.9, 0.3, 0.9))
    salvar(m, pasta, "coluna", 3.6)


def altar(pasta):
    m = Modelo()
    mt = mat_padrao(m)
    n = m.no("altar")
    n.caixa(mt["pedra_escura"], (0, 0.15, 0), (3.4, 0.3, 2.2))
    n.caixa(mt["pedra"], (0, 0.6, 0), (2.2, 0.6, 1.2))
    n.cilindro(mt["ferro"], (0, 0.9, 0), 0.45, 0.4, lados=8, raio_topo=0.6)   # o braseiro da Chama
    n.cilindro(mt["pedra_escura"], (0, 1.28, 0), 0.55, 0.03, lados=8)
    for x in (-1.3, 1.3):
        n.cilindro(mt["pedra_clara"], (x, 0.3, -0.7), 0.18, 2.4, lados=6)
        n.caixa(mt["runa"], (x, 2.0, -0.52), (0.12, 0.35, 0.04))
    salvar(m, pasta, "altar", 2.7)


def bolsa(pasta):
    m = Modelo()
    couro = m.material("couro", (0.45, 0.3, 0.16))
    brilho = m.material("brilho", (1.0, 0.9, 0.5), rugosidade=0.3, emissivo=(0.9, 0.7, 0.2))
    n = m.no("bolsa")
    n.esfera(couro, (0, 0.22, 0), 0.24, detalhe=0, achatar=0.9)
    n.cilindro(couro, (0, 0.38, 0), 0.08, 0.12, lados=5)
    n.caixa(brilho, (0.1, 0.42, 0.1), (0.06, 0.06, 0.06))
    salvar(m, pasta, "bolsa", 0.5)


# ------------------------------------------------------------------ cisternas (Ato II)

def alavanca(pasta, nome, puxada=False):
    m = Modelo()
    mt = mat_padrao(m)
    n = m.no(nome)
    n.caixa(mt["pedra_escura"], (0, 0.3, 0), (0.8, 0.6, 0.6))
    n.caixa(mt["ferro"], (0, 0.62, 0), (0.5, 0.06, 0.3))
    ang = -40 if puxada else 40
    import math as _m
    a = _m.radians(ang)
    for k in range(5):
        t = (k + 0.5) / 5
        n.caixa(mt["ferro"], (0, 0.65 + _m.cos(a) * 0.9 * t, _m.sin(a) * 0.9 * t), (0.08, 0.2, 0.08))
    n.esfera(mt["janela"] if not puxada else mt["runa"], (0, 0.65 + _m.cos(a) * 0.95, _m.sin(a) * 0.95), 0.1, detalhe=0)
    salvar(m, pasta, nome, 1.7)


def grade(pasta):
    m = Modelo()
    mt = mat_padrao(m)
    n = m.no("grade")
    for x in range(9):
        n.caixa(mt["ferro"], (-2.0 + x * 0.5, 1.4, 0), (0.08, 2.8, 0.08))
    for y in (0.4, 1.4, 2.4):
        n.caixa(mt["ferro"], (0, y, 0), (4.3, 0.1, 0.1))
    salvar(m, pasta, "grade", 2.8)


def fita(pasta):
    m = Modelo()
    vermelho = m.material("fita", (0.85, 0.1, 0.12), rugosidade=0.6, emissivo=(0.35, 0.02, 0.03))
    n = m.no("fita")
    n.caixa(vermelho, (0, 0.03, 0), (0.6, 0.04, 0.1), giro=20)
    n.caixa(vermelho, (0.1, 0.05, 0.08), (0.35, 0.04, 0.08), giro=-35)
    n.caixa(vermelho, (-0.12, 0.05, -0.06), (0.3, 0.04, 0.08), giro=60)
    salvar(m, pasta, "fita", 0.3)


def santuario(pasta):
    m = Modelo()
    mt = mat_padrao(m)
    cura = m.material("agua_cura", (0.5, 1.0, 0.7), rugosidade=0.2, emissivo=(0.2, 0.8, 0.45))
    n = m.no("santuario")
    n.cilindro(mt["pedra_escura"], (0, 0, 0), 0.9, 0.25, lados=8)
    n.cilindro(mt["pedra"], (0, 0.25, 0), 0.35, 0.6, lados=8, raio_topo=0.25)
    n.cilindro(mt["pedra"], (0, 0.85, 0), 0.75, 0.25, lados=10, raio_topo=0.85)
    n.cilindro(cura, (0, 1.06, 0), 0.72, 0.04, lados=10)
    salvar(m, pasta, "santuario", 1.15)


def _lamina(n, mat, x, z, alt, larg, ang, incl, curva=0.0):
    """Folha de capim: dois triângulos finos (frente e verso), inclinada para fora e um pouco curvada."""
    a = math.radians(ang)
    dx, dz = math.cos(a), math.sin(a)          # para onde ela tomba
    px, pz = -dz * larg / 2, dx * larg / 2      # largura, de lado
    meio = (x + dx * incl * 0.45, alt * 0.55, z + dz * incl * 0.45)
    ponta = (x + dx * (incl + curva), alt, z + dz * (incl + curva))
    b1, b2 = (x + px, 0.0, z + pz), (x - px, 0.0, z - pz)
    m1, m2 = (meio[0] + px * 0.6, meio[1], meio[2] + pz * 0.6), (meio[0] - px * 0.6, meio[1], meio[2] - pz * 0.6)
    for (p, q, r) in ((b1, b2, m1), (b2, m2, m1), (m1, m2, ponta)):
        n.tri(mat, p, q, r)
        n.tri(mat, p, r, q)


def tufo(pasta, nome, cores, folhas=9, altura=0.55, flores=None, seed=1):
    """Tufo de capim (balança ao vento no jogo). cores: tons de verde (ou palha); flores: cor das flores."""
    rnd = random.Random(seed)
    m = Modelo()
    mats = [m.material("capim%d" % i, c, rugosidade=0.95) for i, c in enumerate(cores)]
    n = m.no(nome)
    for k in range(folhas):
        ang = k * 360 / folhas + rnd.uniform(-20, 20)
        r = rnd.uniform(0.02, 0.12)
        a = math.radians(ang)
        alt = altura * rnd.uniform(0.6, 1.0)
        _lamina(n, mats[k % len(mats)], math.cos(a) * r, math.sin(a) * r, alt, rnd.uniform(0.05, 0.08), ang,
                rnd.uniform(0.08, 0.22), rnd.uniform(0.0, 0.12))
    if flores:
        fl = m.material("flor", flores, rugosidade=0.6, emissivo=tuple(c * 0.12 for c in flores))
        miolo = m.material("miolo", (0.95, 0.8, 0.25), rugosidade=0.6)
        for k in range(3):
            a = math.radians(k * 120 + rnd.uniform(-30, 30))
            x, z, h = math.cos(a) * 0.12, math.sin(a) * 0.12, altura * rnd.uniform(0.8, 1.1)
            n.caixa(mats[0], (x, h / 2, z), (0.02, h, 0.02))
            for j in range(5):
                b = math.radians(j * 72)
                n.caixa(fl, (x + math.cos(b) * 0.04, h, z + math.sin(b) * 0.04), (0.05, 0.02, 0.05), giro=j * 72)
            n.caixa(miolo, (x, h + 0.015, z), (0.035, 0.03, 0.035))
    salvar(m, pasta, nome, altura)


def cogumelos(pasta):
    """Cogumelos que brilham fraco (cemitério e catacumbas)."""
    m = Modelo()
    pe = m.material("pe", (0.85, 0.82, 0.72), rugosidade=0.8)
    chapeu = m.material("chapeu", (0.35, 0.8, 0.75), rugosidade=0.5, emissivo=(0.08, 0.45, 0.4))
    n = m.no("cogumelos")
    for (x, z, h, r) in ((0, 0, 0.22, 0.09), (0.12, 0.06, 0.15, 0.06), (-0.09, 0.1, 0.12, 0.05)):
        n.cilindro(pe, (x, 0, z), r * 0.35, h, lados=5)
        n.cilindro(chapeu, (x, h, z), r, r * 0.7, lados=7, raio_topo=r * 0.2)
    salvar(m, pasta, "cogumelos", 0.28)


def main(pasta):
    os.makedirs(pasta, exist_ok=True)
    casa(pasta, "casa_a")
    casa(pasta, "casa_b", larg=3.4, prof=3.0, alt_parede=2.2, telha="palha", chamine=False, terreo_pedra=False)
    casa(pasta, "casa_c", larg=4.6, prof=3.4, alt_parede=2.8, telha="telha_azul")
    ferraria(pasta)
    capela(pasta)
    torre_caida(pasta)
    poco(pasta)
    pedra_selo(pasta)
    arvore_morta(pasta)
    pinheiro(pasta)
    cerca(pasta)
    tufo(pasta, "tufo_grama", [(0.22, 0.42, 0.2), (0.3, 0.52, 0.24), (0.18, 0.34, 0.17)], folhas=11, altura=0.32, seed=1)
    tufo(pasta, "tufo_alto", [(0.24, 0.45, 0.2), (0.32, 0.5, 0.22)], folhas=12, altura=0.6, seed=2)
    tufo(pasta, "tufo_flores", [(0.24, 0.45, 0.22), (0.3, 0.5, 0.25)], folhas=7, altura=0.32, flores=(0.75, 0.7, 1.0), seed=3)
    tufo(pasta, "tufo_seco", [(0.48, 0.42, 0.26), (0.38, 0.34, 0.22), (0.3, 0.33, 0.2)], folhas=10, altura=0.42, seed=4)
    cogumelos(pasta)
    lampiao(pasta)
    lapide(pasta)
    lapide(pasta, "lapide_cruz", cruz=True)
    portao(pasta)
    carroca(pasta)
    barril(pasta)
    caixote(pasta)
    personagem(pasta, "heroi", roupa=(0.22, 0.24, 0.28), capuz=(0.15, 0.13, 0.14), manto=(0.32, 0.08, 0.08), espada=True,
               olhos=(0.9, 0.75, 0.4), heroi=True)
    personagem(pasta, "anciao", roupa=(0.42, 0.40, 0.38), barba=(0.85, 0.85, 0.85), cabelo=(0.8, 0.8, 0.8), saia=True,
               cajado=True, altura=0.95)
    personagem(pasta, "lyra", roupa=(0.78, 0.80, 0.84), capuz=(0.22, 0.30, 0.52), saia=True, pele=(0.86, 0.70, 0.58),
               largura=0.9)
    personagem(pasta, "gorm", roupa=(0.30, 0.24, 0.20), avental=(0.40, 0.26, 0.14), barba=(0.45, 0.22, 0.10),
               cabelo=(0.45, 0.22, 0.10), martelo=True, largura=1.35, altura=1.05, pele=(0.74, 0.54, 0.42))
    morto_vivo(pasta, "esqueleto", corpo=(0.82, 0.8, 0.72), pele=(0.88, 0.86, 0.78), olhos=(1.0, 0.25, 0.15), largura=0.8)
    morto_vivo(pasta, "zumbi", corpo=(0.28, 0.25, 0.2), pele=(0.45, 0.55, 0.38), olhos=(0.9, 0.9, 0.3), curvado=0.4,
               bracos_frente=True, extra="zumbi")
    morto_vivo(pasta, "carnical", corpo=(0.3, 0.22, 0.3), pele=(0.55, 0.45, 0.55), olhos=(1.0, 0.4, 0.9), altura=0.85,
               curvado=0.7, largura=1.1)
    morto_vivo(pasta, "espectro", corpo=(0.55, 0.7, 0.85), pele=(0.75, 0.85, 0.95), olhos=(0.4, 0.9, 1.0), flutua=True,
               capuz=(0.4, 0.5, 0.65))
    morto_vivo(pasta, "cavaleiro_ossudo", corpo=(0.75, 0.72, 0.64), pele=(0.85, 0.83, 0.75), olhos=(1.0, 0.1, 0.05),
               altura=1.35, largura=1.2, armadura=(0.3, 0.3, 0.34), arma=True)
    gema(pasta)
    mausoleu(pasta)
    morto_vivo(pasta, "aldric", corpo=(0.12, 0.11, 0.15), pele=(0.42, 0.38, 0.48), olhos=(0.75, 0.3, 1.0), altura=1.55,
               largura=1.35, armadura=(0.16, 0.14, 0.2), arma=True, capuz=(0.1, 0.08, 0.12), extra="aldric")
    bau(pasta, "bau")
    bau(pasta, "bau_aberto", aberto=True)
    sarcofago(pasta)
    candelabro(pasta)
    coluna(pasta)
    altar(pasta)
    bolsa(pasta)
    morto_vivo(pasta, "afogado", corpo=(0.22, 0.32, 0.32), pele=(0.42, 0.58, 0.56), olhos=(0.4, 1.0, 0.8), curvado=0.35,
               bracos_frente=True, extra="afogado")
    alavanca(pasta, "alavanca")
    alavanca(pasta, "alavanca_puxada", puxada=True)
    grade(pasta)
    fita(pasta)
    morto_vivo(pasta, "mara", corpo=(0.3, 0.45, 0.5), pele=(0.62, 0.76, 0.8), olhos=(0.55, 0.95, 1.0), altura=1.25,
               flutua=True, capuz=(0.06, 0.08, 0.1), extra="mara")
    santuario(pasta)
    personagem(pasta, "dalia", roupa=(0.45, 0.2, 0.5), capuz=(0.6, 0.45, 0.2), saia=True, pele=(0.7, 0.52, 0.4),
               largura=0.95, cabelo=(0.1, 0.08, 0.06))
    personagem(pasta, "nina", roupa=(0.62, 0.14, 0.14), cabelo=(0.55, 0.32, 0.12), saia=True, altura=0.62, largura=0.8)
    with open(os.path.join(pasta, "alturas.json"), "w") as f:
        import json
        json.dump(ALTURAS, f, indent=1)
    print("%d modelos em %s" % (len(ALTURAS), pasta))


if __name__ == "__main__":
    main(sys.argv[1])
