#!/usr/bin/env python3
"""Gera os modelos 3D de exemplo (originais, low-poly) em android/editor/src/main/assets/demo/models:
  arvore.glb - tronco + copa (dois nós; a copa é filha com translação), cores por material
  bau.glb    - caixa com textura PNG embutida no .glb
  pedra.obj  - pedra facetada com pedra.mtl (cor difusa)
  boneco.glb - personagem com esqueleto (skin) e animações Idle, Walk e Attack
  moeda3d.glb - moeda girando (animação de nó)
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
        "materials": [{"pbrMetallicRoughness": {"baseColorFactor": [0.45, 0.28, 0.12, 1], "metallicFactor": 0, "roughnessFactor": 0.9}},
                      {"pbrMetallicRoughness": {"baseColorFactor": [0.2, 0.6, 0.25, 1], "metallicFactor": 0, "roughnessFactor": 0.8}}],
    })

def chest():
    """Baú com material PBR completo: cor (textura), mapa de normais (tábuas em relevo, fechadura saliente)
    metal/rugosidade (madeira áspera, fechadura de metal polido) e oclusão (sulcos mais escuros)."""
    im = Image.new("RGBA", (64, 64), (160, 105, 50, 255)); d = ImageDraw.Draw(im)
    for y in range(0, 64, 16): d.line([0, y, 63, y], fill=(110, 70, 30, 255))
    d.rectangle([0, 0, 63, 63], outline=(90, 55, 20, 255), width=3)
    d.rectangle([26, 22, 37, 38], fill=(240, 200, 60, 255), outline=(150, 110, 20, 255))
    def png(img):
        buf = io.BytesIO(); img.save(buf, "PNG"); return buf.getvalue()
    # Altura: sulcos entre as tábuas e na borda, fechadura saliente.
    def height(x, y):
        if 26 <= x <= 37 and 22 <= y <= 38: return 1.0
        if x < 3 or x > 60 or y < 3 or y > 60: return 0.2
        if y % 16 in (0, 1): return 0.0
        return 0.5
    nm = Image.new("RGB", (64, 64)); mr = Image.new("RGB", (64, 64)); occ = Image.new("RGB", (64, 64))
    for y in range(64):
        for x in range(64):
            dx = height(min(63, x + 1), y) - height(max(0, x - 1), y)
            dy = height(x, min(63, y + 1)) - height(x, max(0, y - 1))
            s = 2.5
            n = (-dx * s, dy * s, 1.0)   # verde = "para cima" na imagem (convenção do glTF)
            l = math.sqrt(sum(c * c for c in n)); n = [c / l for c in n]
            nm.putpixel((x, y), tuple(int(round((c * 0.5 + 0.5) * 255)) for c in n))
            lock = 26 <= x <= 37 and 22 <= y <= 38
            mr.putpixel((x, y), (255, 70 if lock else 210, 255 if lock else 0))   # G = rugosidade, B = metal
            hh = height(x, y)
            o = 255 if hh >= 0.5 else int(110 + 145 * hh / 0.5)   # sulcos e borda: menos luz ambiente
            occ.putpixel((x, y), (o, o, o))
    g = GLB()
    P, N, T, I = box(1.0, 0.7, 0.7)
    imgs = [g.image(png(im)), g.image(png(nm)), g.image(png(mr)), g.image(png(occ))]
    prim = {"attributes": {"POSITION": g.floats(P, "VEC3"), "NORMAL": g.floats(N, "VEC3"), "TEXCOORD_0": g.floats(T, "VEC2")},
            "indices": g.indices(I), "material": 0}
    g.write(os.path.join(OUT, "bau.glb"), {
        "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0}],
        "meshes": [{"primitives": [prim]}],
        "materials": [{"pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicFactor": 1, "roughnessFactor": 1,
                                                "metallicRoughnessTexture": {"index": 2}},
                       "normalTexture": {"index": 1, "scale": 1}, "occlusionTexture": {"index": 3, "strength": 1}}],
        "textures": [{"source": 0}, {"source": 1}, {"source": 2}, {"source": 3}],
        "images": [{"bufferView": v, "mimeType": "image/png"} for v in imgs],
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

def quat_x(deg):
    a = math.radians(deg) / 2
    return [math.sin(a), 0, 0, math.cos(a)]

def quat_y(deg):
    a = math.radians(deg) / 2
    return [0, math.sin(a), 0, math.cos(a)]

def boneco():
    """Boneco com esqueleto (skin): cada peça presa a um osso. Animações Idle, Walk e Attack."""
    g = GLB()
    # ossos: (nome, pai, posição de repouso relativa ao pai)
    bones = [("raiz", -1, (0, 0, 0)), ("corpo", 0, (0, 0.9, 0)), ("cabeca", 1, (0, 0.6, 0)),
             ("braco_e", 1, (0.36, 0.5, 0)), ("braco_d", 1, (-0.36, 0.5, 0)),
             ("perna_e", 0, (0.14, 0.9, 0)), ("perna_d", 0, (-0.14, 0.9, 0))]
    world = []
    for name, parent, t in bones:
        pw = world[parent] if parent >= 0 else (0, 0, 0)
        world.append(tuple(pw[i] + t[i] for i in range(3)))
    # peças: (osso, cor, tamanho, posição do centro em repouso)
    parts = [(1, (0.2, 0.45, 0.85, 1), (0.5, 0.6, 0.3), (0, 1.2, 0)),
             (2, (0.95, 0.78, 0.6, 1), (0.36, 0.36, 0.34), (0, 1.68, 0)),
             (3, (0.95, 0.78, 0.6, 1), (0.16, 0.55, 0.16), (0.36, 1.12, 0)),
             (4, (0.95, 0.78, 0.6, 1), (0.16, 0.55, 0.16), (-0.36, 1.12, 0)),
             (5, (0.15, 0.2, 0.45, 1), (0.2, 0.9, 0.22), (0.14, 0.45, 0)),
             (6, (0.15, 0.2, 0.45, 1), (0.2, 0.9, 0.22), (-0.14, 0.45, 0))]
    prims, materials = [], []
    for bi, (bone, color, size, c) in enumerate(parts):
        P, N, T, I = box(size[0], size[1], size[2], 0)
        P = [(x + c[0], y + c[1] - size[1] / 2, z + c[2]) for (x, y, z) in P]
        joints = struct.pack("<%dB" % (4 * len(P)), *([bone, 0, 0, 0] * len(P)))
        jv = g._view(joints, 34962)
        g.accessors.append({"bufferView": jv, "componentType": 5121, "count": len(P), "type": "VEC4"})
        ja = len(g.accessors) - 1
        wa = g.floats([(1, 0, 0, 0)] * len(P), "VEC4")
        materials.append({"pbrMetallicRoughness": {"baseColorFactor": list(color), "metallicFactor": 0, "roughnessFactor": 0.7}})
        prims.append({"attributes": {"POSITION": g.floats(P, "VEC3"), "NORMAL": g.floats(N, "VEC3"),
                                     "JOINTS_0": ja, "WEIGHTS_0": wa}, "indices": g.indices(I), "material": bi})
    ibm = []
    for w in world:  # inversa da posição de repouso (só translação)
        ibm += [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -w[0], -w[1], -w[2], 1]
    ibv = g._view(struct.pack("<%df" % len(ibm), *ibm))
    g.accessors.append({"bufferView": ibv, "componentType": 5126, "count": len(world), "type": "MAT4"})
    iba = len(g.accessors) - 1
    nodes = [{"name": "Boneco", "mesh": 0, "skin": 0}]
    for name, parent, t in bones:
        nodes.append({"name": name, "translation": list(t)})
    for i, (name, parent, t) in enumerate(bones):
        if parent >= 0:
            nodes[parent + 1].setdefault("children", []).append(i + 1)
    def anim(name, chans):
        samplers, channels = [], []
        for node, path, times, values in chans:
            ti = g.floats([(t,) for t in times], "SCALAR")
            typ = "VEC4" if path == "rotation" else "VEC3"
            vi = g.floats([tuple(v) for v in values], typ)
            samplers.append({"input": ti, "output": vi, "interpolation": "LINEAR"})
            channels.append({"sampler": len(samplers) - 1, "target": {"node": node + 1, "path": path}})
        return {"name": name, "samplers": samplers, "channels": channels}
    W = [0, 0.2, 0.4, 0.6, 0.8]
    sw = [30, 0, -30, 0, 30]
    animations = [
        anim("Idle", [(1, "translation", [0, 0.6, 1.2], [(0, 0.9, 0), (0, 0.93, 0), (0, 0.9, 0)]),
                      (2, "rotation", [0, 0.6, 1.2], [quat_y(0), quat_y(12), quat_y(0)])]),
        anim("Walk", [(5, "rotation", W, [quat_x(a) for a in sw]), (6, "rotation", W, [quat_x(-a) for a in sw]),
                      (3, "rotation", W, [quat_x(-a) for a in sw]), (4, "rotation", W, [quat_x(a) for a in sw]),
                      (1, "translation", W, [(0, 0.9, 0), (0, 0.94, 0), (0, 0.9, 0), (0, 0.94, 0), (0, 0.9, 0)])]),
        anim("Attack", [(4, "rotation", [0, 0.12, 0.3], [quat_x(0), quat_x(-120), quat_x(0)]),
                        (1, "rotation", [0, 0.12, 0.3], [quat_y(0), quat_y(-25), quat_y(0)])]),
    ]
    g.write(os.path.join(OUT, "boneco.glb"), {
        "scene": 0, "scenes": [{"nodes": [0, 1]}], "nodes": nodes,
        "meshes": [{"primitives": prims}], "materials": materials,
        "skins": [{"joints": list(range(1, len(bones) + 1)), "inverseBindMatrices": iba, "skeleton": 1}],
        "animations": animations,
    })

def coin3d():
    """Moeda 3D: prisma octogonal achatado girando (animação de nó, sem esqueleto)."""
    g = GLB()
    seg, r, th = 10, 0.5, 0.12
    P, N, I = [], [], []
    for face_z, nz in ((th / 2, 1), (-th / 2, -1)):
        c = len(P); P.append((0, 0.5, face_z)); N.append((0, 0, nz))
        for i in range(seg):
            a = 2 * math.pi * i / seg; P.append((r * math.cos(a), 0.5 + r * math.sin(a), face_z)); N.append((0, 0, nz))
        for i in range(seg):
            I += [c, c + 1 + i, c + 1 + (i + 1) % seg]
    for i in range(seg):
        a0, a1 = 2 * math.pi * i / seg, 2 * math.pi * (i + 1) / seg
        b = len(P); n = (math.cos((a0 + a1) / 2), math.sin((a0 + a1) / 2), 0)
        for a, z in ((a0, th / 2), (a1, th / 2), (a1, -th / 2), (a0, -th / 2)):
            P.append((r * math.cos(a), 0.5 + r * math.sin(a), z)); N.append(n)
        I += [b, b + 1, b + 2, b, b + 2, b + 3]
    prim = {"attributes": {"POSITION": g.floats(P, "VEC3"), "NORMAL": g.floats(N, "VEC3")}, "indices": g.indices(I), "material": 0}
    times = [0, 0.25, 0.5, 0.75, 1.0]
    ti = g.floats([(t,) for t in times], "SCALAR")
    vi = g.floats([tuple(quat_y(90 * k)) for k in range(5)], "VEC4")
    g.write(os.path.join(OUT, "moeda3d.glb"), {
        "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"name": "moeda", "mesh": 0}],
        "meshes": [{"primitives": [prim]}],
        "materials": [{"pbrMetallicRoughness": {"baseColorFactor": [1.0, 0.8, 0.15, 1], "metallicFactor": 0.5, "roughnessFactor": 0.3}}],
        "animations": [{"name": "Girar", "samplers": [{"input": ti, "output": vi, "interpolation": "LINEAR"}],
                        "channels": [{"sampler": 0, "target": {"node": 0, "path": "rotation"}}]}],
    })

tree(); chest(); rock(); boneco(); coin3d()
print("ok:", sorted(os.listdir(OUT)))
