#!/usr/bin/env python3
"""Gera os sprites e sons originais do projeto de exemplo (pixel art procedural).

Uso: python3 tools/gen_demo_assets.py
Saída: android/editor/src/main/assets/demo/{images,sounds}
Requer Pillow apenas para gerar (os arquivos gerados ficam versionados no repositório).
"""
import math, os, random, struct, wave
from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "android", "editor", "src", "main", "assets", "demo")
IMG = os.path.join(OUT, "images")
SND = os.path.join(OUT, "sounds")
os.makedirs(IMG, exist_ok=True)
os.makedirs(SND, exist_ok=True)

OUTLINE = (34, 28, 48, 255)

def rect(d, x0, y0, x1, y1, c):
    d.rectangle([x0, y0, x1, y1], fill=c)

def hero_frame(d, ox, legs=0, jump=False, attack=False, bob=0):
    skin, armor, armor_d, hair = (250, 205, 160, 255), (70, 120, 210, 255), (45, 80, 150, 255), (120, 70, 40, 255)
    y = bob
    # pernas
    if jump:
        rect(d, ox + 11, 22 + y, ox + 14, 26 + y, armor_d); rect(d, ox + 17, 21 + y, ox + 20, 25 + y, armor_d)
    else:
        l = [0, 2, 0, -2][legs % 4]
        rect(d, ox + 11, 24 + y, ox + 14, 31, armor_d); rect(d, ox + 17, 24 + y, ox + 20, 31, armor_d)
        if l > 0: rect(d, ox + 11, 29, ox + 14, 31, (0, 0, 0, 0)); rect(d, ox + 9, 28, ox + 12, 31, armor_d)
        if l < 0: rect(d, ox + 17, 29, ox + 20, 31, (0, 0, 0, 0)); rect(d, ox + 19, 28, ox + 22, 31, armor_d)
    # corpo
    d.rectangle([ox + 9, 13 + y, ox + 22, 24 + y], fill=armor, outline=OUTLINE)
    rect(d, ox + 10, 19 + y, ox + 21, 20 + y, (240, 200, 60, 255))  # cinto
    # cabeça
    d.rectangle([ox + 10, 3 + y, ox + 21, 13 + y], fill=skin, outline=OUTLINE)
    rect(d, ox + 10, 3 + y, ox + 21, 5 + y, hair)
    rect(d, ox + 17, 7 + y, ox + 18, 9 + y, OUTLINE)  # olho
    # braço / espada
    if attack:
        rect(d, ox + 21, 15 + y, ox + 25, 17 + y, skin)
        rect(d, ox + 25, 15 + y, ox + 31, 16 + y, (220, 225, 235, 255))
        rect(d, ox + 24, 13 + y, ox + 24, 18 + y, (160, 110, 40, 255))
    else:
        rect(d, ox + 19, 15 + y, ox + 21, 21 + y, skin)

def hero():
    im = Image.new("RGBA", (256, 32), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    hero_frame(d, 0, bob=0); hero_frame(d, 32, bob=1)
    for i in range(4): hero_frame(d, 64 + 32 * i, legs=i, bob=(i % 2))
    hero_frame(d, 192, jump=True)
    hero_frame(d, 224, attack=True)
    im.save(os.path.join(IMG, "player.png"))

def slime():
    im = Image.new("RGBA", (128, 32), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    def blob(ox, w, h, col, eye=True):
        x0, x1 = ox + 16 - w // 2, ox + 16 + w // 2
        d.ellipse([x0, 31 - h, x1, 31 + h // 3], fill=col, outline=OUTLINE)
        rect(d, ox, 32, ox + 31, 40, (0, 0, 0, 0))
        d.line([x0 + 1, 31, x1 - 1, 31], fill=OUTLINE)
        if eye:
            rect(d, ox + 12, 31 - h + 6, ox + 13, 31 - h + 8, OUTLINE); rect(d, ox + 19, 31 - h + 6, ox + 20, 31 - h + 8, OUTLINE)
    green = (90, 200, 90, 255)
    blob(0, 24, 14, green); blob(32, 26, 12, green); blob(64, 24, 14, (255, 140, 140, 255)); blob(96, 30, 10, (60, 170, 60, 255))
    im.save(os.path.join(IMG, "slime.png"))

def coin():
    im = Image.new("RGBA", (64, 16), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    for i, w in enumerate([12, 8, 3, 8]):
        cx = 16 * i + 8
        d.ellipse([cx - w // 2, 2, cx + w // 2, 14], fill=(255, 205, 40, 255), outline=(170, 110, 20, 255))
        if w > 4: rect(d, cx - 1, 5, cx, 10, (255, 240, 150, 255))
    im.save(os.path.join(IMG, "coin.png"))

def tiles():
    random.seed(7)
    im = Image.new("RGBA", (128, 64), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    dirt, dirt_d = (150, 95, 55, 255), (120, 72, 40, 255)
    # 0 grama
    rect(d, 0, 0, 31, 31, dirt); rect(d, 0, 0, 31, 7, (80, 180, 70, 255)); rect(d, 0, 8, 31, 9, (60, 140, 55, 255))
    for _ in range(10): x, y = random.randint(1, 29), random.randint(12, 29); rect(d, x, y, x + 1, y + 1, dirt_d)
    # 1 terra
    rect(d, 32, 0, 63, 31, dirt)
    for _ in range(14): x, y = random.randint(33, 61), random.randint(1, 29); rect(d, x, y, x + 1, y + 1, dirt_d)
    # 2 pedra
    rect(d, 64, 0, 95, 31, (130, 130, 145, 255))
    for (x0, y0, x1, y1) in [(64, 0, 79, 15), (80, 0, 95, 15), (64, 16, 71, 31), (72, 16, 87, 31), (88, 16, 95, 31)]:
        d.rectangle([x0, y0, x1, y1], outline=(90, 90, 105, 255))
    # 3 tijolo
    rect(d, 96, 0, 127, 31, (180, 80, 60, 255))
    for row in range(4):
        y = row * 8; d.line([96, y, 127, y], fill=(120, 50, 40, 255))
        off = 0 if row % 2 == 0 else 8
        for x in range(96 + off, 128, 16): d.line([x, y, x, y + 7], fill=(120, 50, 40, 255))
    # 4 plataforma de madeira (só a parte de cima)
    rect(d, 0, 32, 31, 41, (170, 120, 60, 255)); d.rectangle([0, 32, 31, 41], outline=(110, 70, 30, 255))
    d.line([10, 33, 10, 40], fill=(110, 70, 30, 255)); d.line([21, 33, 21, 40], fill=(110, 70, 30, 255))
    # 5 arbusto
    for (cx, cy, r) in [(42, 58, 8), (52, 54, 9), (58, 59, 6)]:
        d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(60, 160, 70, 255), outline=(35, 100, 45, 255))
    rect(d, 32, 63, 63, 63, (0, 0, 0, 0))
    # 6 flores
    for (x, c) in [(70, (255, 90, 120, 255)), (80, (255, 230, 80, 255)), (89, (150, 120, 255, 255))]:
        d.line([x, 63, x, 55], fill=(60, 140, 55, 255)); d.ellipse([x - 2, 51, x + 2, 55], fill=c)
    # 7 bandeira
    rect(d, 103, 34, 104, 63, (200, 200, 210, 255)); d.polygon([(105, 35), (122, 40), (105, 46)], fill=(230, 50, 60, 255))
    rect(d, 101, 61, 106, 63, (90, 90, 100, 255))
    im.save(os.path.join(IMG, "tiles.png"))

def background():
    im = Image.new("RGBA", (384, 216)); d = ImageDraw.Draw(im)
    for y in range(216):
        t = y / 215
        d.line([0, y, 383, y], fill=(int(90 + 120 * t), int(170 + 60 * t), int(240 + 10 * t), 255))
    for (cx, cy) in [(60, 40), (200, 70), (320, 30)]:
        for dx, r in [(-14, 10), (0, 14), (14, 10)]:
            d.ellipse([cx + dx - r, cy - r, cx + dx + r, cy + r], fill=(255, 255, 255, 230))
    im.save(os.path.join(IMG, "background.png"))
    im = Image.new("RGBA", (384, 216), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    pts = [(0, 216)] + [(x, 150 - 30 * math.sin(x / 384 * 2 * math.pi * 2) - 12 * math.sin(x / 30)) for x in range(0, 385, 4)] + [(384, 216)]
    d.polygon(pts, fill=(110, 190, 120, 255))
    pts2 = [(0, 216)] + [(x, 180 - 15 * math.sin(x / 384 * 2 * math.pi * 3 + 1)) for x in range(0, 385, 4)] + [(384, 216)]
    d.polygon(pts2, fill=(80, 160, 95, 255))
    im.save(os.path.join(IMG, "hills.png"))

def wav(name, samples, rate=22050):
    with wave.open(os.path.join(SND, name), "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(rate)
        w.writeframes(b"".join(struct.pack("<h", int(max(-1, min(1, s)) * 12000)) for s in samples))

def sounds():
    r = 22050
    coin = []
    for i in range(int(r * 0.18)):
        t = i / r; f = 988 if t < 0.06 else 1319
        coin.append((1 if math.sin(2 * math.pi * f * t) > 0 else -1) * (1 - t / 0.18) * 0.6)
    wav("coin.wav", coin)
    jump = []
    for i in range(int(r * 0.16)):
        t = i / r; f = 300 + 900 * t / 0.16
        jump.append(math.sin(2 * math.pi * f * t) * (1 - t / 0.16) * 0.7)
    wav("jump.wav", jump)
    random.seed(3)
    hit = [random.uniform(-1, 1) * (1 - i / (r * 0.2)) * 0.8 for i in range(int(r * 0.2))]
    wav("hit.wav", hit)

def iso():
    """Tileset isométrico: quadros 64x64, losango de 64x32 na base do quadro.
    0 grama, 1 caminho de pedra, 2 água, 3 bloco de pedra (alto), 4 árvore, 5 flores."""
    im = Image.new("RGBA", (384, 64), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    def diamond(ox, top, col, edge):
        pts = [(ox + 32, top), (ox + 63, top + 16), (ox + 32, top + 31), (ox, top + 16)]
        d.polygon(pts, fill=col, outline=edge)
    random.seed(11)
    diamond(0, 32, (95, 175, 80, 255), (70, 140, 60, 255))
    for _ in range(12):
        x, y = random.randint(14, 50), random.randint(40, 56); d.point((x, y), fill=(70, 140, 60, 255))
    diamond(64, 32, (160, 160, 170, 255), (120, 120, 130, 255))
    for (x, y) in [(84, 44), (100, 50), (92, 54), (108, 44)]: d.ellipse([x - 4, y - 2, x + 4, y + 2], outline=(120, 120, 130, 255))
    diamond(128, 32, (70, 130, 220, 255), (50, 100, 190, 255))
    d.line([(150, 46), (166, 46)], fill=(170, 210, 255, 255)); d.line([(156, 52), (170, 52)], fill=(170, 210, 255, 255))
    # bloco alto: topo em y 0..32, laterais até a base
    ox = 192
    d.polygon([(ox, 16), (ox + 32, 32), (ox + 32, 63), (ox, 48)], fill=(110, 110, 125, 255), outline=(80, 80, 95, 255))
    d.polygon([(ox + 63, 16), (ox + 32, 32), (ox + 32, 63), (ox + 63, 48)], fill=(140, 140, 155, 255), outline=(80, 80, 95, 255))
    diamond(ox, 0, (175, 175, 190, 255), (80, 80, 95, 255))
    # árvore sobre grama
    diamond(256, 32, (95, 175, 80, 255), (70, 140, 60, 255))
    d.rectangle([284, 30, 291, 50], fill=(120, 80, 40, 255))
    d.ellipse([268, 2, 308, 38], fill=(50, 140, 60, 255), outline=(30, 100, 40, 255))
    # flores sobre grama
    diamond(320, 32, (95, 175, 80, 255), (70, 140, 60, 255))
    for (x, y, c) in [(340, 44, (255, 90, 120, 255)), (352, 50, (255, 230, 80, 255)), (360, 42, (150, 120, 255, 255))]:
        d.ellipse([x - 2, y - 2, x + 2, y + 2], fill=c)
    im.save(os.path.join(IMG, "iso.png"))

def blocks3d():
    """Texturas quadradas para a fase 3D: 0 grama, 1 muro de pedra, 2 caixa de madeira, 3 água, 4 caminho."""
    random.seed(21)
    im = Image.new("RGBA", (160, 32), (0, 0, 0, 255)); d = ImageDraw.Draw(im)
    rect(d, 0, 0, 31, 31, (95, 175, 80, 255))
    for _ in range(40):
        x, y = random.randint(0, 31), random.randint(0, 31); d.point((x, y), fill=(70, 140, 60, 255))
    rect(d, 32, 0, 63, 31, (135, 135, 150, 255))
    for row in range(4):
        y = row * 8; d.line([32, y, 63, y], fill=(90, 90, 105, 255))
        off = 0 if row % 2 == 0 else 8
        for x in range(32 + off, 64, 16): d.line([x, y, x, y + 7], fill=(90, 90, 105, 255))
    rect(d, 64, 0, 95, 31, (170, 120, 60, 255))
    d.rectangle([64, 0, 95, 31], outline=(110, 70, 30, 255)); d.rectangle([66, 2, 93, 29], outline=(110, 70, 30, 255))
    d.line([66, 2, 93, 29], fill=(110, 70, 30, 255)); d.line([93, 2, 66, 29], fill=(110, 70, 30, 255))
    rect(d, 96, 0, 127, 31, (70, 130, 220, 255))
    d.line([100, 10, 112, 10], fill=(170, 210, 255, 255)); d.line([108, 20, 122, 20], fill=(170, 210, 255, 255))
    rect(d, 128, 0, 159, 31, (165, 160, 150, 255))
    for (x, y) in [(134, 6), (148, 10), (138, 20), (152, 24), (142, 13)]: d.ellipse([x - 3, y - 2, x + 3, y + 2], outline=(120, 115, 105, 255))
    im.save(os.path.join(IMG, "blocos3d.png"))

hero(); slime(); coin(); tiles(); background(); iso(); blocks3d(); sounds()
print("ok:", sorted(os.listdir(IMG)), sorted(os.listdir(SND)))
