"""Tileset do chão de Valtorre à noite (quadros 32x32 numa tira). Uso: python3 tileset.py <saida.png>

Quadros: 0 grama, 1 grama com folhas secas, 2 trilha de terra, 3 calçamento, 4 muro de pedra,
         5 terra de cemitério, 6 água escura, 7 tábuas.
"""
import random
import sys

from PIL import Image

T = 32
random.seed(3)


def ruido(img, ox, base, var, pontos=0, cor_ponto=None):
    for y in range(T):
        for x in range(T):
            d = random.randint(-var, var)
            img.putpixel((ox + x, y), tuple(max(0, min(255, c + d)) for c in base) + (255,))
    for _ in range(pontos):
        img.putpixel((ox + random.randrange(T), random.randrange(T)), cor_ponto + (255,))


def tiles(path):
    img = Image.new("RGBA", (T * 8, T))
    ruido(img, 0, (46, 74, 48), 6, 40, (36, 60, 38))
    ruido(img, T, (48, 72, 46), 6, 30, (36, 58, 36))
    for _ in range(14):   # folhas secas
        x, y = random.randrange(T - 2), random.randrange(T - 2)
        for dx, dy in ((0, 0), (1, 0), (0, 1)):
            img.putpixel((T + x + dx, y + dy), (104, 78, 44, 255))
    ruido(img, 2 * T, (84, 68, 50), 8, 30, (70, 56, 40))
    # calçamento: pedras com rejunte
    for y in range(T):
        for x in range(T):
            junta = (y % 8 == 0) or ((x + (y // 8) * 4) % 10 == 0)
            c = (44, 44, 48) if junta else tuple(v + random.randint(-6, 6) for v in (92, 90, 96))
            img.putpixel((3 * T + x, y), c + (255,))
    # muro: blocos grandes
    for y in range(T):
        for x in range(T):
            junta = (y % 11 == 0) or ((x + (y // 11) * 8) % 16 == 0)
            c = (40, 40, 44) if junta else tuple(v + random.randint(-7, 7) for v in (86, 86, 94))
            img.putpixel((4 * T + x, y), c + (255,))
    ruido(img, 5 * T, (56, 46, 40), 7, 30, (44, 36, 30))
    ruido(img, 6 * T, (22, 34, 46), 4, 12, (40, 58, 74))
    for y in range(T):
        for x in range(T):
            junta = x % 8 == 0
            c = (40, 28, 20) if junta else tuple(v + random.randint(-6, 6) for v in (104, 76, 50))
            img.putpixel((7 * T + x, y), c + (255,))
    img.save(path)


if __name__ == "__main__":
    tiles(sys.argv[1])
