#!/usr/bin/env python3
"""Gera os modelos 3D de exemplo (originais, low-poly) em android/editor/src/main/assets/demo/models:
  arvore.glb - tronco + copa (dois nós; a copa é filha com translação), cores por material
  bau.glb    - caixa com textura PNG embutida no .glb
  pedra.obj  - pedra facetada com pedra.mtl (cor difusa)
Uso: python3 tools/gen_demo_models.py  (requer Pillow só para a textura do baú)
"""
import io, json, math, os, struct
from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "android", "editor", "src", "main", "assets", "demo", "models")
os.makedirs(OUT, exist_ok=True)

def box(sx, sy, sz, y0=0.0):
    """Caixa centrada em x/z, de y0 a y0+sy. Retorna (pos, normal, uv, índices)."""
    x, z = sx / 2, sz / 2
    faces = [  # normal, 4 cantos (anti-horário visto de fora)
        ((0, 0, 1), [(-x, y0, z), (x, y0, z), (x, y0 + sy, z), (-x, y0 + sy, z)]),
        ((0, 0, -1), [(x, y0, -z), (-x, y0, -z), (-x, y0 + sy, -z), (x, y0 + sy, -z)]),
        ((1, 0, 0), [(x, y0, z), (x, y0, -z), (x, y0 + sy, -z), (x, y0 + sy, z)]),
        ((-1, 0, 0), [(-x, y0, -z), (-x, y0, z), (-x, y0 + sy, z), (-x, y0 + sy, -z)]),
        ((0, 1, 0), [(-x, y0 + sy, z), (x, y0 + sy, z), (x, y0 + sy, -z), (-x, y0 + sy, -z)]),
        ((0, -1, 0), [(-x, y0, -z), (x, y0, -z), (x, y0, z), (-x, y0, z)]),
    ]
    P, N, T, I = [], [], [], []
    for n, corners in faces:
        b = len(P)
        for (c, uv) in zip(corners, [(0, 1), (1, 1), (1, 0), (0, 0)]):
            P.append(c); N.append(n); T.append(uv)
        I += [b, b + 1, b + 2, b, b + 2, b + 3]
    return P, N, T, I

def cone(r, h, y0, seg=8):
    P, N, I = [], [], []
    for i in range(seg):
        a0, a1 = 2 * math.pi * i / seg, 2 * math.pi * (i + 1) / seg
        p0 = (r * math.cos(a0), y0, r * math.sin(a0)); p1 = (r * math.cos(a1), y0, r * math.sin(a1)); top = (0, y0 + h, 0)
        # normal da face (aproximada pelo meio)
        am = (a0 + a1) / 2; n = (math.cos(am) * h, r, math.sin(am) * h); l = math.sqrt(sum(c * c for c in n)); n = tuple(c / l for c in n)
        b = len(P)
        P += [p1, p0, top]; N += [n, n, n]; I += [b, b + 1, b + 2]
    return P, N, I

class GLB:
    def __init__(self):
        self.bin = bytearray(); self.views = []; self.accessors = []
    def _view(self, data, target=None):
        while len(self.bin) % 4: self.bin += b"\0"
        v = {"buffer": 0, "byteOffset": len(self.bin), "byteLength": len(data)}
        if target: v["target"] = target
        self.bin += data; self.views.append(v); return len(self.views) - 1
    def floats(self, rows, typ):
        flat = [c for r in rows for c in r]
        view = self._view(struct.pack("<%df" % len(flat), *flat), 34962)
        acc = {"bufferView": view, "componentType": 5126, "count": len(rows), "type": typ}
        if typ == "VEC3":
            acc["min"] = [min(r[i] for r in rows) for i in range(3)]; acc["max"] = [max(r[i] for r in rows) for i in range(3)]
        self.accessors.append(acc); return len(self.accessors) - 1
    def indices(self, idx):
        view = self._view(struct.pack("<%dH" % len(idx), *idx), 34963)
        self.accessors.append({"bufferView": view, "componentType": 5123, "count": len(idx), "type": "SCALAR"})
        return len(self.accessors) - 1
    def image(self, png):
        return self._view(png)
    def write(self, path, gltf):
        gltf["asset"] = {"version": "2.0", "generator": "motor-grafico gen_demo_models.py"}
        gltf["buffers"] = [{"byteLength": len(self.bin)}]
        gltf["bufferViews"] = self.views; gltf["accessors"] = self.accessors
        js = json.dumps(gltf, separators=(",", ":")).encode()
        while len(js) % 4: js += b" "
        while len(self.bin) % 4: self.bin += b"\0"
        total = 12 + 8 + len(js) + 8 + len(self.bin)
        with open(path, "wb") as f:
            f.write(struct.pack("<4sII", b"glTF", 2, total))
            f.write(struct.pack("<I4s", len(js), b"JSON")); f.write(js)
            f.write(struct.pack("<I4s", len(self.bin), b"BIN\0")); f.write(self.bin)

def tree():
    g = GLB()
    P, N, T, I = box(0.3, 1.0, 0.3)
    trunk = {"attributes": {"POSITION": g.floats(P, "VEC3"), "NORMAL": g.floats(N, "VEC3")}, "indices": g.indices(I), "material": 0}
    P2, N2, I2 = cone(0.9, 1.6, 0.0)
    P3, N3, I3 = cone(0.7, 1.2, 0.7)
    b = len(P2)
    crown = {"attributes": {"POSITION": g.floats(P2 + P3, "VEC3"), "NORMAL": g.floats(N2 + N3, "VEC3")},
             "indices": g.indices(I2 + [i + b for i in I3]), "material": 1}
    g.write(os.path.join(OUT, "arvore.glb"), {
        "scene": 0, "scenes": [{"nodes": [0]}],
        "nodes": [{"name": "tronco", "mesh": 0, "children": [1]}, {"name": "copa", "mesh": 1, "translation": [0, 0.8, 0]}],
        "meshes": [{"primitives": [trunk]}, {"primitives": [crown]}],
        "materials": [{"pbrMetallicRoughness": {"baseColorFactor": [0.45, 0.28, 0.12, 1]}},
                      {"pbrMetallicRoughness": {"baseColorFactor": [0.2, 0.6, 0.25, 1]}}],
    })

def chest():
    im = Image.new("RGBA", (64, 64), (160, 105, 50, 255)); d = ImageDraw.Draw(im)
    for y in range(0, 64, 16): d.line([0, y, 63, y], fill=(110, 70, 30, 255))
    d.rectangle([0, 0, 63, 63], outline=(90, 55, 20, 255), width=3)
    d.rectangle([26, 22, 37, 38], fill=(240, 200, 60, 255), outline=(150, 110, 20, 255))
    buf = io.BytesIO(); im.save(buf, "PNG")
    g = GLB()
    P, N, T, I = box(1.0, 0.7, 0.7)
    img = g.image(buf.getvalue())
    prim = {"attributes": {"POSITION": g.floats(P, "VEC3"), "NORMAL": g.floats(N, "VEC3"), "TEXCOORD_0": g.floats(T, "VEC2")},
            "indices": g.indices(I), "material": 0}
    g.write(os.path.join(OUT, "bau.glb"), {
        "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0}],
        "meshes": [{"primitives": [prim]}],
        "materials": [{"pbrMetallicRoughness": {"baseColorTexture": {"index": 0}}}],
        "textures": [{"source": 0}], "images": [{"bufferView": img, "mimeType": "image/png"}],
    })

def rock():
    # Octaedro achatado e deformado = pedra facetada.
    v = [(0.6, 0.25, 0), (-0.55, 0.2, 0.05), (0, 0.22, 0.5), (0.05, 0.18, -0.6), (0.1, 0.7, 0.05), (0, 0, 0)]
    f = [(1, 3, 5), (3, 2, 5), (2, 4, 5), (4, 1, 5), (3, 1, 6), (2, 3, 6), (4, 2, 6), (1, 4, 6)]
    with open(os.path.join(OUT, "pedra.mtl"), "w") as m:
        m.write("# pedra de exemplo\nnewmtl pedra\nKd 0.55 0.55 0.6\n")
    with open(os.path.join(OUT, "pedra.obj"), "w") as o:
        o.write("# pedra de exemplo (motor-grafico)\nmtllib pedra.mtl\n")
        for p in v: o.write("v %.3f %.3f %.3f\n" % p)
        o.write("usemtl pedra\n")
        for a, b, c in f: o.write("f %d %d %d\n" % (a, b, c))

tree(); chest(); rock()
print("ok:", sorted(os.listdir(OUT)))
