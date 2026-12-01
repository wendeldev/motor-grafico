#!/usr/bin/env python3
"""Confere a biblioteca grátis: arquivos existem, imagens batem com a grade de quadros, animações dentro da folha,
sons são WAV/OGG válidos, tamanho total razoável para ir dentro do app."""
import json
import os
import sys
import wave

from PIL import Image

B = os.path.join(os.path.dirname(__file__), "..", "..", "android", "editor", "src", "main", "assets", "biblioteca")
idx = json.load(open(os.path.join(B, "indice.json"), encoding="utf-8"))
falhas = 0


def falha(msg):
    global falhas
    falhas += 1
    print("[FALHA]", msg)


cats = {}
for it in idx["itens"]:
    cats[it["cat"]] = cats.get(it["cat"], 0) + 1
    f = os.path.join(B, it["arquivo"])
    if not os.path.isfile(f):
        falha(f"{it['id']}: arquivo {it['arquivo']} não existe")
        continue
    if it.get("som"):
        if f.endswith(".wav"):
            with wave.open(f) as w:
                if w.getnframes() < 100:
                    falha(f"{it['id']}: som vazio")
        elif not open(f, "rb").read(4) == b"OggS":
            falha(f"{it['id']}: não é OGG")
        continue
    im = Image.open(f)
    fw, fh = it["frameW"], it["frameH"]
    if im.width % fw or im.height % fh:
        falha(f"{it['id']}: {im.width}x{im.height} não é múltiplo de {fw}x{fh}")
    n = (im.width // fw) * (im.height // fh)
    for st, a in it.get("anims", {}).items():
        if any(q < 0 or q >= n for q in a["frames"]):
            falha(f"{it['id']}: animação {st} usa quadro fora da folha ({n} quadros)")
    if im.convert("RGBA").getextrema()[3][1] == 0:
        falha(f"{it['id']}: imagem toda transparente")
total = sum(os.path.getsize(os.path.join(r, x)) for r, _, fs in os.walk(B) for x in fs)
if total > 2 * 1024 * 1024:
    falha(f"biblioteca grande demais para o app: {total // 1024} KB")
for c in ("personagens", "inimigos", "itens", "blocos", "fundos", "sons", "musicas"):
    if not cats.get(c):
        falha(f"categoria {c} vazia")
print(f"BIBLIOTECA: {len(idx['itens'])} itens ({', '.join(f'{k} {v}' for k, v in cats.items())}), {total // 1024} KB, "
      + ("tudo ok" if not falhas else f"{falhas} falhas"))
sys.exit(1 if falhas else 0)
