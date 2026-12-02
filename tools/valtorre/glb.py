"""Gerador mínimo de modelos low-poly em .glb (glTF 2.0 binário), com sombreamento chapado.

Uso:
    m = Modelo()
    pedra = m.material("pedra", (0.4, 0.4, 0.45), rugosidade=0.9)
    corpo = m.no("corpo")                      # nó raiz (ou filho de outro: m.no("braco", pai=corpo, pivo=(...)))
    corpo.caixa(pedra, centro=(0, 0.5, 0), tamanho=(1, 1, 1))
    m.animacao("idle", {"braco": [(0, rot_x(0)), (1, rot_x(20)), (2, rot_x(0))]}, loop=True)
    m.salvar("pedra.glb")

Eixo Y para cima (padrão glTF); a engine encaixa a altura do modelo na caixa do objeto.
"""
import json
import math
import struct


def quat_eixo(eixo, graus):
    a = math.radians(graus) / 2
    x, y, z = eixo
    n = math.sqrt(x * x + y * y + z * z) or 1
    s = math.sin(a) / n
    return (x * s, y * s, z * s, math.cos(a))


def rot_x(g):
    return quat_eixo((1, 0, 0), g)


def rot_y(g):
    return quat_eixo((0, 1, 0), g)


def rot_z(g):
    return quat_eixo((0, 0, 1), g)


def _sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def _cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def _norm(v):
    n = math.sqrt(v[0] ** 2 + v[1] ** 2 + v[2] ** 2) or 1
    return (v[0] / n, v[1] / n, v[2] / n)


def _rot_y_pt(p, graus):
    a = math.radians(graus)
    c, s = math.cos(a), math.sin(a)
    return (p[0] * c + p[2] * s, p[1], -p[0] * s + p[2] * c)


class No:
    def __init__(self, modelo, nome, pai, pivo):
        self.m = modelo
        self.nome = nome
        self.pai = pai
        self.pivo = pivo          # posição do nó (relativa ao pai, em coordenadas do modelo)
        self.tris = {}            # material -> lista de (p0, p1, p2)
        self.filhos = []

    # ---- geometria (coordenadas do modelo; convertidas para locais do nó ao salvar)
    def tri(self, mat, a, b, c, ref=None):
        """ref: ponto de dentro da peça; a face é virada para fora dele (frente anti-horária, normal para fora)."""
        if ref is not None:
            n = _cross(_sub(b, a), _sub(c, a))
            m = ((a[0] + b[0] + c[0]) / 3 - ref[0], (a[1] + b[1] + c[1]) / 3 - ref[1], (a[2] + b[2] + c[2]) / 3 - ref[2])
            if n[0] * m[0] + n[1] * m[1] + n[2] * m[2] < 0:
                b, c = c, b
        self.tris.setdefault(mat, []).append((a, b, c))

    def quad(self, mat, a, b, c, d, ref=None):
        self.tri(mat, a, b, c, ref)
        self.tri(mat, a, c, d, ref)

    def caixa(self, mat, centro, tamanho, giro=0.0):
        cx, cy, cz = centro
        sx, sy, sz = (t / 2 for t in tamanho)
        p = [(-sx, -sy, -sz), (sx, -sy, -sz), (sx, sy, -sz), (-sx, sy, -sz),
             (-sx, -sy, sz), (sx, -sy, sz), (sx, sy, sz), (-sx, sy, sz)]
        p = [_rot_y_pt(v, giro) for v in p]
        p = [(v[0] + cx, v[1] + cy, v[2] + cz) for v in p]
        for f in ((0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (3, 7, 6, 2), (0, 4, 7, 3), (1, 2, 6, 5)):
            self.quad(mat, *(p[i] for i in f), ref=centro)

    def cilindro(self, mat, base, raio, altura, lados=8, raio_topo=None, giro=0.0, tampa=True, deitado=False):
        """Cilindro/tronco de cone em pé (eixo Y). raio_topo=0 vira cone. deitado=True: eixo Z (rodas)."""
        if deitado:
            tmp = No(self.m, "", None, (0, 0, 0))
            tmp.cilindro(mat, (0, 0, 0), raio, altura, lados, raio_topo, giro, tampa)
            bx, by, bz = base
            for a, b, c in tmp.tris[mat]:
                self.tri(mat, *((bx + p[0], by + p[2], bz + p[1]) for p in (a, c, b)))
            return
        rt = raio if raio_topo is None else raio_topo
        bx, by, bz = base
        ref = (bx, by + altura * (0.5 if rt > 1e-6 else 0.25), bz)
        anel = []
        for i in range(lados):
            a = 2 * math.pi * i / lados + math.radians(giro)
            anel.append((math.cos(a), math.sin(a)))
        for i in range(lados):
            (c0, s0), (c1, s1) = anel[i], anel[(i + 1) % lados]
            a = (bx + c0 * raio, by, bz + s0 * raio)
            b = (bx + c1 * raio, by, bz + s1 * raio)
            c = (bx + c1 * rt, by + altura, bz + s1 * rt)
            d = (bx + c0 * rt, by + altura, bz + s0 * rt)
            if rt > 1e-6:
                self.quad(mat, a, d, c, b, ref=ref)
            else:
                self.tri(mat, a, d, b, ref=ref)
            if tampa:
                self.tri(mat, (bx, by, bz), a, b, ref=ref)
                if rt > 1e-6:
                    self.tri(mat, (bx, by + altura, bz), c, d, ref=ref)

    def telhado(self, mat, centro, largura, profundidade, altura, beiral=0.1, giro=0.0):
        """Telhado de duas águas: cumeeira ao longo de X; centro = meio da base do telhado."""
        cx, cy, cz = centro
        w, d = largura / 2 + beiral, profundidade / 2 + beiral
        pts = {"a": (-w, 0, -d), "b": (w, 0, -d), "c": (w, 0, d), "e": (-w, 0, d), "t0": (-w, altura, 0), "t1": (w, altura, 0)}
        p = {k: _rot_y_pt(v, giro) for k, v in pts.items()}
        p = {k: (v[0] + cx, v[1] + cy, v[2] + cz) for k, v in p.items()}
        ref = (cx, cy + altura / 3, cz)
        self.quad(mat, p["a"], p["t0"], p["t1"], p["b"], ref=ref)
        self.quad(mat, p["c"], p["t1"], p["t0"], p["e"], ref=ref)
        self.tri(mat, p["a"], p["e"], p["t0"], ref=ref)
        self.tri(mat, p["b"], p["t1"], p["c"], ref=ref)
        self.quad(mat, p["a"], p["b"], p["c"], p["e"], ref=ref)

    def esfera(self, mat, centro, raio, detalhe=1, achatar=1.0):
        t = (1 + math.sqrt(5)) / 2
        v = [_norm(x) for x in [(-1, t, 0), (1, t, 0), (-1, -t, 0), (1, -t, 0), (0, -1, t), (0, 1, t), (0, -1, -t),
                                (0, 1, -t), (t, 0, -1), (t, 0, 1), (-t, 0, -1), (-t, 0, 1)]]
        f = [(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2), (10, 7, 6),
             (7, 1, 8), (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9), (4, 9, 5), (2, 4, 11), (6, 2, 10), (8, 6, 7),
             (9, 8, 1)]
        tris = [tuple(v[i] for i in tri) for tri in f]
        for _ in range(detalhe):
            novo = []
            for a, b, c in tris:
                ab = _norm(tuple((x + y) / 2 for x, y in zip(a, b)))
                bc = _norm(tuple((x + y) / 2 for x, y in zip(b, c)))
                ca = _norm(tuple((x + y) / 2 for x, y in zip(c, a)))
                novo += [(a, ab, ca), (b, bc, ab), (c, ca, bc), (ab, bc, ca)]
            tris = novo
        cx, cy, cz = centro
        for a, b, c in tris:
            pa, pb, pc = ((cx + p[0] * raio, cy + p[1] * raio * achatar, cz + p[2] * raio) for p in (a, b, c))
            self.tri(mat, pa, pb, pc, ref=centro)


class Modelo:
    def __init__(self):
        self.mats = []
        self.nos = []
        self.anims = []

    def material(self, nome, cor, rugosidade=0.85, metal=0.0, emissivo=None):
        self.mats.append({"nome": nome, "cor": cor, "rug": rugosidade, "metal": metal, "emis": emissivo})
        return len(self.mats) - 1

    def no(self, nome, pai=None, pivo=(0, 0, 0)):
        n = No(self, nome, pai, pivo)
        self.nos.append(n)
        if pai:
            pai.filhos.append(n)
        return n

    def animacao(self, nome, canais, loop=True):
        """canais: {nome_do_no: [(tempo, quat), ...]} (rotação)."""
        self.anims.append((nome, canais))

    def _pivo_abs(self, n):
        x, y, z = 0, 0, 0
        while n:
            x, y, z = x + n.pivo[0], y + n.pivo[1], z + n.pivo[2]
            n = n.pai
        return (x, y, z)

    def salvar(self, caminho):
        buf = bytearray()
        views, accessors = [], []

        def add_view(data, target=None):
            while len(buf) % 4:
                buf.append(0)
            off = len(buf)
            buf.extend(data)
            v = {"buffer": 0, "byteOffset": off, "byteLength": len(data)}
            if target:
                v["target"] = target
            views.append(v)
            return len(views) - 1

        def add_acc(floats, comps, tipo, target=None, minmax=False):
            data = struct.pack("<%df" % len(floats), *floats)
            a = {"bufferView": add_view(data, target), "componentType": 5126, "count": len(floats) // comps, "type": tipo}
            if minmax:
                a["min"] = [min(floats[i::comps]) for i in range(comps)]
                a["max"] = [max(floats[i::comps]) for i in range(comps)]
            accessors.append(a)
            return len(accessors) - 1

        meshes, nodes = [], []
        idx = {n: i for i, n in enumerate(self.nos)}
        for n in self.nos:
            base = self._pivo_abs(n)
            prims = []
            for mat, tris in n.tris.items():
                pos, nor = [], []
                for a, b, c in tris:
                    nn = _norm(_cross(_sub(b, a), _sub(c, a)))
                    for p in (a, b, c):
                        pos += [p[0] - base[0], p[1] - base[1], p[2] - base[2]]
                        nor += list(nn)
                pa = add_acc(pos, 3, "VEC3", 34962, minmax=True)
                na = add_acc(nor, 3, "VEC3", 34962)
                prims.append({"attributes": {"POSITION": pa, "NORMAL": na}, "material": mat})
            node = {"name": n.nome}
            if any(n.pivo):
                node["translation"] = list(n.pivo)
            if prims:
                meshes.append({"name": n.nome, "primitives": prims})
                node["mesh"] = len(meshes) - 1
            if n.filhos:
                node["children"] = [idx[f] for f in n.filhos]
            nodes.append(node)
        anims = []
        for nome, canais in self.anims:
            samplers, channels = [], []
            for no_nome, chaves in canais.items():
                alvo = next(i for i, n in enumerate(self.nos) if n.nome == no_nome)
                tempos = [k[0] for k in chaves]
                quats = [c for k in chaves for c in k[1]]
                ia = add_acc(tempos, 1, "SCALAR", minmax=True)
                oa = add_acc(quats, 4, "VEC4")
                samplers.append({"input": ia, "output": oa, "interpolation": "LINEAR"})
                channels.append({"sampler": len(samplers) - 1, "target": {"node": alvo, "path": "rotation"}})
            anims.append({"name": nome, "samplers": samplers, "channels": channels})
        mats = []
        for m in self.mats:
            mm = {"name": m["nome"], "pbrMetallicRoughness": {"baseColorFactor": list(m["cor"]) + [1.0],
                                                             "metallicFactor": m["metal"], "roughnessFactor": m["rug"]}}
            if m["emis"]:
                mm["emissiveFactor"] = list(m["emis"])
            mats.append(mm)
        raizes = [idx[n] for n in self.nos if n.pai is None]
        gltf = {"asset": {"version": "2.0", "generator": "Motor Gráfico — tools/valtorre/glb.py"},
                "scene": 0, "scenes": [{"nodes": raizes}], "nodes": nodes, "meshes": meshes, "materials": mats,
                "accessors": accessors, "bufferViews": views, "buffers": [{"byteLength": len(buf)}]}
        if anims:
            gltf["animations"] = anims
        js = json.dumps(gltf, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
        while len(js) % 4:
            js += b" "
        while len(buf) % 4:
            buf.append(0)
        total = 12 + 8 + len(js) + 8 + len(buf)
        with open(caminho, "wb") as f:
            f.write(struct.pack("<III", 0x46546C67, 2, total))
            f.write(struct.pack("<II", len(js), 0x4E4F534A) + js)
            f.write(struct.pack("<II", len(buf), 0x004E4942) + bytes(buf))
