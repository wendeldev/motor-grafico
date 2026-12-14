"""Tileset de Valtorre (quadros 64x64 numa tira; o tile do mapa tem 32 px, então a textura tem o dobro de detalhe).
Uso: python3 tileset.py <saida.png>

Quadros: 0 grama, 1 grama com folhas secas, 2 trilha de terra, 3 calçamento, 4 muro de pedra,
         5 terra de cemitério, 6 água escura, 7 tábuas,
         8 e 9 grama (variações), 10 calçamento (variação), 11 muro com musgo, 12 muro rachado.
As variações são sorteadas no mapa (montar.py) para o chão não ficar repetido.
Tudo é "costurável": o lado direito emenda no esquerdo e o de cima no de baixo.
"""
import sys

import numpy as np
from PIL import Image

T = 64
N = 13


def rng(seed):
    return np.random.default_rng(seed)


def ruido_suave(r, escala, oitavas=3):
    """Ruído de valor costurável (soma de grades aleatórias ampliadas), entre 0 e 1."""
    tot = np.zeros((T, T))
    peso = 1.0
    soma = 0.0
    for o in range(oitavas):
        g = max(2, int(T / escala * (2 ** o)))
        base = r.random((g, g))
        # ampliação bilinear com repetição nas bordas (costura)
        ys = np.arange(T) * g / T
        y0 = np.floor(ys).astype(int) % g
        y1 = (y0 + 1) % g
        fy = (ys - np.floor(ys))[:, None]
        xs = np.arange(T) * g / T
        x0 = np.floor(xs).astype(int) % g
        x1 = (x0 + 1) % g
        fx = (xs - np.floor(xs))[None, :]
        fy = fy * fy * (3 - 2 * fy)
        fx = fx * fx * (3 - 2 * fx)
        a = base[y0][:, x0] * (1 - fx) + base[y0][:, x1] * fx
        b = base[y1][:, x0] * (1 - fx) + base[y1][:, x1] * fx
        tot += (a * (1 - fy) + b * fy) * peso
        soma += peso
        peso *= 0.5
    return tot / soma


def cor(img, base, var):
    """img: 0..1 -> cor base +- var."""
    base = np.array(base, float)
    return base[None, None, :] + (img[..., None] - 0.5) * 2 * np.array(var, float)[None, None, :]


def salpicar(r, px, n, cores, tam=(1, 2)):
    for _ in range(n):
        x, y = r.integers(0, T, 2)
        s = int(r.integers(tam[0], tam[1] + 1))
        c = cores[int(r.integers(len(cores)))]
        for dy in range(s):
            for dx in range(s):
                px[(y + dy) % T, (x + dx) % T] = c


def grama(seed, folhas=0):
    r = rng(seed)
    n = ruido_suave(r, 12)
    px = cor(n, (52, 84, 50), (12, 16, 10))
    # fiapos de capim: risquinhos claros e escuros
    for _ in range(260):
        x, y = r.integers(0, T, 2)
        comp = int(r.integers(2, 5))
        claro = r.random() < 0.5
        c = np.array((74, 112, 62) if claro else (34, 58, 34), float)
        inc = int(r.integers(-1, 2))
        for k in range(comp):
            px[(y - k) % T, (x + (k * inc) // 2) % T] = c
    if folhas:
        salpicar(r, px, folhas, [(118, 86, 46), (96, 66, 36), (132, 100, 52)], (1, 2))
    return px


def terra(seed, base, var, pedrinhas=40):
    r = rng(seed)
    n = ruido_suave(r, 16)
    px = cor(n, base, var)
    for _ in range(pedrinhas):
        x, y = r.integers(0, T, 2)
        s = int(r.integers(1, 3))
        c = np.array(base, float) + r.integers(10, 30)
        px[y:y + s, x:x + s] = c
        px[(y + s) % T, x:x + s] = np.array(base, float) - 18   # sombrinha embaixo
    return px


def pedras(seed, linhas, base, var, junta, irregular=True, musgo=0.0, racha=False):
    """Blocos com rejunte e chanfro (borda de cima/esquerda clara, de baixo/direita escura)."""
    r = rng(seed)
    px = cor(ruido_suave(r, 10), base, var)
    h = T // linhas
    blocos = np.zeros((T, T), int)
    bid = 0
    for li in range(linhas):
        y0 = li * h
        x = int(r.integers(0, 12)) if irregular else (li % 2) * (T // 4)
        larguras = []
        while sum(larguras) < T:
            larguras.append(int(r.integers(14, 28)) if irregular else T // 2)
        pos = x
        for wdt in larguras:
            bid += 1
            tom = r.uniform(-10, 10)
            for xx in range(pos, pos + wdt):
                blocos[y0:y0 + h, xx % T] = bid
                px[y0:y0 + h, xx % T] += tom
            pos += wdt
    # rejunte e chanfro
    out = px.copy()
    for y in range(T):
        for x in range(T):
            b = blocos[y, x]
            cima, baixo = blocos[(y - 1) % T, x], blocos[(y + 1) % T, x]
            esq, dir_ = blocos[y, (x - 1) % T], blocos[y, (x + 1) % T]
            if b != cima or b != esq:
                out[y, x] = junta
            elif blocos[(y - 2) % T, x] != b or blocos[y, (x - 2) % T] != b:
                out[y, x] = px[y, x] + 22
            elif b != baixo or b != dir_ or blocos[(y + 2) % T, x] != b:
                out[y, x] = px[y, x] - 20
    if musgo:
        m = ruido_suave(rng(seed + 7), 8)
        mask = m > (1 - musgo)
        out[mask] = out[mask] * 0.45 + np.array((52, 88, 44)) * 0.55
    if racha:
        x, y = T // 3, 4
        for k in range(46):
            out[y % T, x % T] = junta
            y += 1
            x += int(r.integers(-1, 2))
    return out


def agua(seed):
    r = rng(seed)
    n = ruido_suave(r, 8)
    px = cor(n, (22, 36, 48), (6, 10, 12))
    for _ in range(18):   # reflexos
        x, y = r.integers(0, T, 2)
        px[y, x:x + int(r.integers(3, 7))] = (48, 72, 92)
    return px


def tabuas(seed):
    r = rng(seed)
    px = np.zeros((T, T, 3))
    for i in range(4):
        x0 = i * 16
        tom = r.uniform(-12, 12)
        veio = ruido_suave(rng(seed + i), 4, 2)
        for x in range(x0, x0 + 16):
            for y in range(T):
                v = veio[y, (x * 5) % T]
                px[y, x] = np.array((104, 76, 50)) + tom + (v - 0.5) * 30
        px[:, x0] = (40, 28, 20)
        px[:, x0 + 15] = px[:, x0 + 15] - 18
        for y in (8, 56):   # pregos
            px[y, x0 + 7:x0 + 9] = (60, 60, 64)
    return px


def tiles(path):
    quadros = [
        grama(1),
        grama(2, folhas=40),
        terra(3, (88, 70, 50), (12, 10, 8), 50),
        pedras(4, 4, (96, 94, 100), (10, 10, 12), (42, 42, 46)),
        pedras(5, 3, (88, 88, 96), (8, 8, 10), (36, 36, 40), irregular=False),
        terra(6, (58, 48, 42), (10, 8, 8), 60),
        agua(7),
        tabuas(8),
        grama(9),
        grama(10, folhas=8),
        pedras(11, 4, (92, 90, 96), (10, 10, 12), (42, 42, 46)),
        pedras(12, 3, (86, 88, 92), (8, 8, 10), (36, 36, 40), irregular=False, musgo=0.35),
        pedras(13, 3, (88, 88, 96), (8, 8, 10), (36, 36, 40), irregular=False, racha=True),
    ]
    tira = np.concatenate([np.clip(q, 0, 255) for q in quadros], axis=1).astype(np.uint8)
    alfa = np.full(tira.shape[:2] + (1,), 255, np.uint8)
    Image.fromarray(np.concatenate([tira, alfa], axis=2), "RGBA").save(path)


if __name__ == "__main__":
    tiles(sys.argv[1])
