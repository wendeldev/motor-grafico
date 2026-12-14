#!/usr/bin/env python3
"""Personagens da KayKit (Skeletons, CC0, kaylousberg.com) no lugar dos mortos-vivos gerados por código.

Os personagens vêm sem animação; as animações ficam em arquivos separados do mesmo esqueleto (Rig_Medium_*).
Aqui elas são copiadas para dentro de cada personagem (os ossos têm os mesmos nomes), com nomes que o motor
reconhece sozinho: Idle, Walk, Attack, Hit, Jump.
"""
import json
import os
import struct

PASTA = os.path.join(os.path.dirname(os.path.abspath(__file__)), "kaykit")

# animação do motor -> (arquivo de animações, animação de lá)
ANIMS = [("Idle", "Rig_Medium_General", "Idle_A"),
         ("Walk", "Rig_Medium_MovementBasic", "Walking_A"),
         ("Attack", "Rig_Medium_General", "Throw"),
         ("Hit", "Rig_Medium_General", "Hit_A"),
         ("Jump", "Rig_Medium_MovementBasic", "Jump_Full_Short")]

# modelo do jogo -> (personagem da KayKit, altura em metros, simplificação: (divisões da grade, divisões da cor))
# Os que vêm aos montes nas hordas são simplificados bem forte (~1/5 dos triângulos; de longe, como a câmera do jogo
# vê, quase não muda); o Cavaleiro (elite, raro) fica com ~40%.
# Caminhos relativos a tools/valtorre/kaykit (personagens sem animação: ganham as do Rig_Medium) ou "wendel/..."
# (modelos que o dono do projeto mandou pelo tablet; os que já têm animação ficam com as deles).
TROCAS = {"esqueleto": ("Skeleton_Minion", 1.6, (12, 8)),
          "carnical": ("Skeleton_Rogue", 1.65, (12, 8)),
          "cavaleiro_ossudo": ("Skeleton_Warrior", 2.15, (18, 20)),
          # do dono do projeto
          "heroi": ("../wendel/Knight_Animado", 1.85, (18, 24)),
          "zumbi": ("../wendel/Zumbi", 1.75, (12, 8)),
          "mumia": ("../wendel/Mumia", 1.8, (12, 8)),
          "espectro": ("../wendel/Fantasma", 1.8, (12, 8)),
          "demonio": ("../wendel/Demonio", 2.6, (22, 64)),
          "gorm": ("../wendel/Barbarian", 1.85, (16, 16)),
          "lyra": ("../wendel/Mage", 1.75, (16, 16)),
          "dalia": ("../wendel/Rogue_Hooded", 1.75, (16, 16)),
          "anciao": ("../wendel/Anciao", 1.7, (16, 16)),
          "nina": ("../wendel/Mulher_Saia_Longa", 1.45, (16, 16)),
          # cenário (já leves: sem simplificar)
          "tufo_grama": ("../wendel/Tufo_Grama", 0.32, None),
          "tufo_flores": ("../wendel/Flores", 0.42, None),
          "cogumelos": ("../wendel/Cogumelos", 0.3, None),
          "pinheiro": ("../wendel/Pinheiro", 4.2, None),
          "arvore_copa": ("../wendel/Arvore_Copa", 4.6, None),
          "arbusto": ("../wendel/Arbusto", 0.85, None),
          "pedra_musgo": ("../wendel/Pedra_Musgo", 0.95, None)}

TAM = {5120: 1, 5121: 1, 5122: 2, 5123: 2, 5125: 4, 5126: 4}
N = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def ler(caminho):
    d = open(caminho, "rb").read()
    if d[:4] != b"glTF":
        raise ValueError("não é .glb: " + caminho)
    off, js, dados = 12, None, b""
    while off < len(d):
        n, tipo = struct.unpack_from("<II", d, off)
        pedaco = d[off + 8:off + 8 + n]
        off += 8 + n
        if tipo == 0x4E4F534A:
            js = json.loads(pedaco)
        elif tipo == 0x004E4942:
            dados = pedaco
    return js, bytearray(dados)


def gravar(caminho, js, dados):
    j = json.dumps(js, separators=(",", ":")).encode()
    j += b" " * ((4 - len(j) % 4) % 4)
    dados = bytes(dados) + b"\0" * ((4 - len(dados) % 4) % 4)
    total = 12 + 8 + len(j) + 8 + len(dados)
    with open(caminho, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, total))
        f.write(struct.pack("<II", len(j), 0x4E4F534A) + j)
        f.write(struct.pack("<II", len(dados), 0x004E4942) + dados)


def _copiar_accessor(src, sdados, i, dst, ddados):
    a = dict(src["accessors"][i])
    bv = src["bufferViews"][a["bufferView"]]
    tam = TAM[a["componentType"]] * N[a["type"]]
    if bv.get("byteStride", tam) != tam:
        raise ValueError("animação com byteStride não suportada")
    ini = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
    bruto = sdados[ini:ini + tam * a["count"]]
    while len(ddados) % 4:
        ddados.append(0)
    dst["bufferViews"].append({"buffer": 0, "byteOffset": len(ddados), "byteLength": len(bruto)})
    ddados.extend(bruto)
    a["bufferView"] = len(dst["bufferViews"]) - 1
    a.pop("byteOffset", None)
    dst["accessors"].append(a)
    return len(dst["accessors"]) - 1


def _ler_acc(js, dados, i):
    import numpy as np
    a = js["accessors"][i]
    bv = js["bufferViews"][a["bufferView"]]
    tipo = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
    n = N[a["type"]]
    ini = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
    arr = np.frombuffer(bytes(dados[ini:ini + TAM[a["componentType"]] * n * a["count"]]), dtype=tipo[a["componentType"]])
    return arr.reshape(a["count"], n) if n > 1 else arr


def _novo_acc(js, dados, arr, tipo_gl, tipo, alvo=None, minmax=False):
    while len(dados) % 4:
        dados.append(0)
    bruto = arr.tobytes()
    bv = {"buffer": 0, "byteOffset": len(dados), "byteLength": len(bruto)}
    if alvo:
        bv["target"] = alvo
    js["bufferViews"].append(bv)
    dados.extend(bruto)
    a = {"bufferView": len(js["bufferViews"]) - 1, "componentType": tipo_gl, "count": int(arr.shape[0]), "type": tipo}
    if minmax:
        a["min"] = [float(x) for x in arr.min(axis=0)]
        a["max"] = [float(x) for x in arr.max(axis=0)]
    js["accessors"].append(a)
    return len(js["accessors"]) - 1


def simplificar(js, dados, divisoes=22, cores=64):
    """Junta vértices próximos (mesma célula de uma grade e mesma cor da textura) e tira os triângulos que somem.

    Os personagens da KayKit têm ~5 mil triângulos; numa horda com dezenas deles o celular sofre. A grade é medida
    pelo tamanho do personagem inteiro, então peças pequenas (olhos) quase não mudam de forma relativa."""
    import numpy as np
    todos = [_ler_acc(js, dados, p["attributes"]["POSITION"]) for m in js["meshes"] for p in m["primitives"]]
    pts = np.concatenate(todos)
    celula = float((pts.max(axis=0) - pts.min(axis=0)).max()) / divisoes
    antes = depois = 0
    for m in js["meshes"]:
        if "eye" in m.get("name", "").lower():
            continue   # os olhos são peças minúsculas (e brilham): ficam como estão
        for p in m["primitives"]:
            at = p["attributes"]
            pos = _ler_acc(js, dados, at["POSITION"])
            uv = _ler_acc(js, dados, at["TEXCOORD_0"]) if "TEXCOORD_0" in at else np.zeros((len(pos), 2), np.float32)
            idx = _ler_acc(js, dados, p["indices"]).astype(np.int64).reshape(-1, 3)
            mat = js.get("materials", [{}])[p["material"]] if "material" in p else {}
            com_textura = "baseColorTexture" in mat.get("pbrMetallicRoughness", {})
            # sem textura, a cor é do material inteiro: a coordenada de textura não importa
            chave = np.concatenate([np.floor(pos / celula), np.round(uv * cores) if com_textura else 0 * uv],
                                   axis=1).astype(np.int64)
            _, rep, grupo = np.unique(chave, axis=0, return_index=True, return_inverse=True)
            grupo = grupo.reshape(-1)
            novo = grupo[idx]
            ok = (novo[:, 0] != novo[:, 1]) & (novo[:, 1] != novo[:, 2]) & (novo[:, 0] != novo[:, 2])
            novo = novo[ok]
            # triângulos repetidos (mesmos 3 vértices) também saem
            _, uni = np.unique(np.sort(novo, axis=1), axis=0, return_index=True)
            novo = novo[np.sort(uni)]
            antes += len(idx)
            depois += len(novo)
            # vértice representante: a média das posições do grupo (as outras grandezas vêm do primeiro)
            soma = np.zeros((len(rep), 3))
            np.add.at(soma, grupo, pos)
            cont = np.bincount(grupo, minlength=len(rep)).reshape(-1, 1)
            novos = {}
            for nome, i in at.items():
                arr = _ler_acc(js, dados, i)
                arr = (soma / cont).astype(np.float32) if nome == "POSITION" else arr[rep]
                a = js["accessors"][i]
                novos[nome] = _novo_acc(js, dados, np.ascontiguousarray(arr), a["componentType"], a["type"], 34962,
                                        minmax=nome == "POSITION")
            p["attributes"] = novos
            p["indices"] = _novo_acc(js, dados, np.ascontiguousarray(novo.reshape(-1).astype(np.uint16)), 5123,
                                     "SCALAR", 34963)
    return antes, depois


def compactar(js, dados):
    """Regrava o binário só com o que ainda é usado (as malhas antigas ficam de fora)."""
    usados = set()
    for a in js["accessors"]:
        usados.add(a["bufferView"])
    for im in js.get("images", []):
        if "bufferView" in im:
            usados.add(im["bufferView"])
    novo, mapa, bvs = bytearray(), {}, []
    vivos = set()
    for m in js["meshes"]:
        for p in m["primitives"]:
            vivos.update(p["attributes"].values())
            vivos.add(p["indices"])
    for an in js.get("animations", []):
        for s in an["samplers"]:
            vivos.update((s["input"], s["output"]))
    for sk in js.get("skins", []):
        if "inverseBindMatrices" in sk:
            vivos.add(sk["inverseBindMatrices"])
    amap, accs = {}, []
    for i, a in enumerate(js["accessors"]):
        if i in vivos:
            amap[i] = len(accs)
            accs.append(dict(a))
    usados = {a["bufferView"] for a in accs} | {im["bufferView"] for im in js.get("images", []) if "bufferView" in im}
    for i, bv in enumerate(js["bufferViews"]):
        if i not in usados:
            continue
        while len(novo) % 4:
            novo.append(0)
        ini = bv.get("byteOffset", 0)
        nb = dict(bv)
        nb["byteOffset"] = len(novo)
        novo.extend(dados[ini:ini + bv["byteLength"]])
        mapa[i] = len(bvs)
        bvs.append(nb)
    for a in accs:
        a["bufferView"] = mapa[a["bufferView"]]
    for im in js.get("images", []):
        if "bufferView" in im:
            im["bufferView"] = mapa[im["bufferView"]]
    for m in js["meshes"]:
        for p in m["primitives"]:
            p["attributes"] = {k: amap[v] for k, v in p["attributes"].items()}
            p["indices"] = amap[p["indices"]]
    for an in js.get("animations", []):
        for s in an["samplers"]:
            s["input"], s["output"] = amap[s["input"]], amap[s["output"]]
    for sk in js.get("skins", []):
        if "inverseBindMatrices" in sk:
            sk["inverseBindMatrices"] = amap[sk["inverseBindMatrices"]]
    js["accessors"], js["bufferViews"] = accs, bvs
    return novo


def juntar(personagem, saida, simples=(22, 64)):
    js, dados = ler(os.path.join(PASTA, personagem + ".glb"))
    if simples:
        simplificar(js, dados, *simples)
    nos = {n.get("name"): i for i, n in enumerate(js["nodes"])}
    rigs = {}
    # já veio animado: fica com as animações dele; sem esqueleto (cenário): nada a juntar
    proprias = bool(js.get("animations")) or not js.get("skins")
    if not proprias:
        js["animations"] = []
    for nome, rig, anim in ([] if proprias else ANIMS):
        if rig not in rigs:
            rigs[rig] = ler(os.path.join(PASTA, rig + ".glb"))
        src, sdados = rigs[rig]
        a = next(x for x in src["animations"] if x["name"] == anim)
        nova = {"name": nome, "samplers": [], "channels": []}
        for s in a["samplers"]:
            nova["samplers"].append({"input": _copiar_accessor(src, sdados, s["input"], js, dados),
                                     "output": _copiar_accessor(src, sdados, s["output"], js, dados),
                                     "interpolation": s.get("interpolation", "LINEAR")})
        for c in a["channels"]:
            alvo = src["nodes"][c["target"]["node"]].get("name")
            if alvo not in nos:
                continue
            nova["channels"].append({"sampler": c["sampler"], "target": {"node": nos[alvo], "path": c["target"]["path"]}})
        js["animations"].append(nova)
    dados = compactar(js, dados)
    js["buffers"] = [{"byteLength": len(dados)}]
    gravar(saida, js, dados)


def aplicar(tmp):
    """Troca os modelos gerados (tmp/<nome>.glb) pelos da KayKit e ajusta as alturas."""
    caminho = os.path.join(tmp, "alturas.json")
    alturas = json.load(open(caminho))
    for nome, (personagem, altura, simples) in TROCAS.items():
        juntar(personagem, os.path.join(tmp, nome + ".glb"), simples)
        alturas[nome] = altura
    with open(caminho, "w") as f:
        json.dump(alturas, f, indent=1)


if __name__ == "__main__":
    import sys
    juntar(sys.argv[1], sys.argv[2])
