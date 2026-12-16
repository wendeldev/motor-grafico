#!/usr/bin/env python3
"""Teste do servidor MCP: conversa com o mg_mcp por stdin/stdout como um cliente MCP faria.

Uso: test_mcp.py <binário mg_mcp> <pasta temporária>
"""
import base64
import json
import os
import shutil
import subprocess
import sys
import zipfile

binary, tmp = sys.argv[1], sys.argv[2]
root = os.path.join(tmp, "projetos")
shutil.rmtree(root, ignore_errors=True)
env = dict(os.environ, ASAN_OPTIONS="verify_asan_link_order=0:detect_leaks=0")
proc = subprocess.Popen([binary, root], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, env=env)
fails = 0
next_id = 0


def rpc(method, params=None, notify=False):
    global next_id
    msg = {"jsonrpc": "2.0", "method": method}
    if params is not None:
        msg["params"] = params
    if not notify:
        next_id += 1
        msg["id"] = next_id
    proc.stdin.write(json.dumps(msg, ensure_ascii=False) + "\n")
    proc.stdin.flush()
    if notify:
        return None
    resp = json.loads(proc.stdout.readline())
    assert resp.get("id") == next_id, resp
    return resp


def call(name, **args):
    r = rpc("tools/call", {"name": name, "arguments": args})["result"]
    text = r["content"][0]["text"]
    images = [c for c in r["content"] if c["type"] == "image"]
    try:
        data = json.loads(text)
    except ValueError:
        data = text
    return data, r["isError"], images


def check(ok, what):
    global fails
    print(("[ok]    " if ok else "[FALHA] ") + what)
    if not ok:
        fails += 1


init = rpc("initialize", {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "teste", "version": "1"}})
check(init["result"]["serverInfo"]["name"] == "motor-grafico" and "tools" in init["result"]["capabilities"], "initialize")
rpc("notifications/initialized", notify=True)
tools = rpc("tools/list")["result"]["tools"]
names = {t["name"] for t in tools}
check({"criar_projeto", "pintar", "colocar_objetos", "testar", "print", "publicar"} <= names and
      all(t["inputSchema"]["type"] == "object" for t in tools), "tools/list (%d ferramentas)" % len(tools))

# Projeto vazio com a arte do exemplo.
r, err, _ = call("criar_projeto", nome="Jogo do Teste", arte_de_exemplo=True)
check(not err and r["projeto"] == "jogo-do-teste" and len(r["resumo"]["fases"]) == 1, "criar_projeto vazio")
P = "jogo-do-teste"
r, err, _ = call("criar_projeto", nome="Jogo do Teste")
check(err and "já existe" in r, "não sobrescreve projeto existente")

r, err, _ = call("importar_imagem", projeto=P, origem=os.path.join(root, P, "images", "tiles.png"), arquivo="chao.png",
                 nome="Chão", largura_quadro=32, altura_quadro=32)
check(not err and r["quadro"] == "32x32" and r["quadros"] == 8, "importar_imagem (sheet de tiles)")
tiles_sheet = r["sheet"]
r, err, _ = call("importar_imagem", projeto=P, origem=os.path.join(root, P, "images", "player.png"), nome="Herói")
check(not err and r["quadro"] == "32x32", "importar_imagem adivinha o quadro (%s)" % r.get("quadro") if not err else r)
hero_sheet = r["sheet"]
r, err, _ = call("importar_imagem", projeto=P, base64=base64.b64encode(b"isto nao e imagem").decode(), arquivo="ruim.png")
check(err and not os.path.exists(os.path.join(root, P, "images", "ruim.png")), "recusa arquivo que não é imagem")

r, err, _ = call("criar_tipo", projeto=P, modelo="platformPlayer", nome="Herói", sheet="Herói", quadro=0)
check(not err and r["tipo"], "criar_tipo herói")
r, err, _ = call("criar_tipo", projeto=P, modelo="collectible", nome="Moeda", sheet=hero_sheet, quadro=1)
check(not err, "criar_tipo moeda")

# Camada de tiles usa a sheet importada.
res, _, _ = call("resumo", projeto=P)
fase = res["fases"][0]
tl = [l for l in fase["camadas"] if l["tipo"] == "tiles"][0]
r, err, _ = call("alterar", projeto=P, operacoes=[
    {"op": "definir", "caminho": "scenes/0/layers/%s/tileset" % tl["id"], "valor": tiles_sheet},
    {"op": "definir", "caminho": "scenes/0/layers/%s/solid" % tl["id"], "valor": True},
    {"op": "definir", "caminho": "name", "valor": "Jogo do Teste 🎮"},
])
check(not err, "alterar (sheet da camada, nome com emoji)")
r, err, _ = call("alterar", projeto=P, operacoes=[{"op": "adicionar", "caminho": "scenes/0/layers", "posicao": 1,
                                                  "valor": {"name": "Colinas", "kind": "image"}}])
lay, _, _ = call("ler", projeto=P, caminho="scenes/0/layers")
check(not err and lay[1]["name"] == "Colinas" and lay[1]["id"] and lay[2]["id"] == tl["id"], "adicionar numa posição (camada atrás do chão)")
call("desfazer", projeto=P)
r, err, _ = call("alterar", projeto=P, operacoes=[{"op": "definir", "caminho": "name", "valor": "x"},
                                                  {"op": "voar", "caminho": "name"}])
res2, _, _ = call("resumo", projeto=P)
check(err and res2["nome"] == "Jogo do Teste 🎮", "alterar é tudo-ou-nada")

# Chão inteiro + uma plataforma, desenhados em texto.
r, err, _ = call("pintar", projeto=P, retangulos=[{"x": 0, "y": 10, "largura": 40, "altura": 2, "tile": 1}])
check(not err and r["tilesAlterados"] == 80, "pintar retângulo (%s)" % r)
r, err, _ = call("pintar", projeto=P, x=8, y=7, linhas=["#####", "  .  "], legenda={"#": 0})
check(not err and r["tilesAlterados"] == 5, "pintar com linhas e legenda")
m, err, _ = call("ver_mapa", projeto=P, x=6, y=6, largura=10, altura=6)
check(not err and m["linhas"][1] == "..00000..." and m["linhas"][4] == "1111111111" and m["legenda"]["1"] == 1,
      "ver_mapa: " + " | ".join(m["linhas"]) if not err else str(m))

r, err, _ = call("colocar_objetos", projeto=P, objetos=[{"tipo": "Herói", "coluna": 2, "linha": 9}] +
                 [{"tipo": "Moeda", "coluna": c, "linha": 9} for c in (6, 10, 14)])
check(not err and len(r["uids"]) == 4, "colocar_objetos")
lido, err, _ = call("ler", projeto=P, caminho="scenes/0/instances/%d" % r["uids"][0])
check(not err and lido["x"] == 80 and lido["y"] == 320, "ler instância por uid (pés na base da célula)")
lido, err, _ = call("ler", projeto=P, caminho="scenes/0/layers/%s" % tl["id"])
check(not err and "tiles" not in lido, "ler não manda os tiles")

v, err, _ = call("validar", projeto=P)
check(not err and v["ok"], "validar: %s" % v)
call("alterar", projeto=P, operacoes=[{"op": "definir", "caminho": "scenes/0/layers/%s/tileset" % tl["id"], "valor": ""}])
v, err, _ = call("validar", projeto=P)
check(not err and not v["ok"] and "tileset" in v["problemas"][0], "validar acha camada sem tileset")
call("desfazer", projeto=P)
v, err, _ = call("validar", projeto=P)
check(not err and v["ok"] and v["fases"][0]["heroi"], "validar: %s" % v)

t, err, imgs = call("testar", projeto=P, segundos=6, roteiro=[{"de": 0.5, "ate": 6, "botoes": ["right"]}], prints=[2])
check(not err and t["andouParaDireita"] > 150 and t["mortes"] == 0 and len(imgs) == 2,
      "testar: andou %s, %d prints" % (t.get("andouParaDireita"), len(imgs))
      if not err else t)
png = base64.b64decode(imgs[0]["data"]) if imgs else b""
check(png[:8] == b"\x89PNG\r\n\x1a\n", "print do teste é PNG")

r, err, imgs = call("print", projeto=P)
check(not err and r["tamanho"] == "1280x384" and len(imgs) == 1, "print da fase inteira (%s)" % r)

r, err, _ = call("desfazer", projeto=P)
res3, _, _ = call("resumo", projeto=P)
check(not err and r["desfeitos"] == 1 and sum(res3["fases"][0]["objetos"].values()) == 0, "desfazer (tira os objetos)")
call("colocar_objetos", projeto=P, objetos=[{"tipo": "Herói", "coluna": 2, "linha": 9}])

r, err, _ = call("publicar", projeto=P)
zpath = os.path.join(root, P + ".zip")
ok = not err and os.path.exists(zpath)
if ok:
    with zipfile.ZipFile(zpath) as z:
        check(z.testzip() is None, "zip íntegro (CRC)")
        names_in = z.namelist()
        proj = json.loads(z.read("project.json").decode("utf-8"))
        ok = names_in[0] == "project.json" and "images/chao.png" in names_in and proj["name"] == "Jogo do Teste 🎮" and \
            not any(n.startswith(".") for n in names_in)
check(ok, "publicar gera o .zip com project.json na raiz")

# Volta do tablet: zip feito pelo Java (descritor de dados, deflate), com uma mudança e o .claude.json do tablet.
with zipfile.ZipFile(zpath) as z:
    entries = {n: z.read(n) for n in z.namelist()}
proj = json.loads(entries["project.json"])
proj["name"] = "Mexido no tablet"
entries["project.json"] = json.dumps(proj, ensure_ascii=False).encode("utf-8")
entries[".claude.json"] = b'{"path":"projetos/jogo-do-teste.zip","sha":"x"}'
tab = os.path.join(tmp, "do-tablet.zip")
with zipfile.ZipFile(tab, "w", zipfile.ZIP_DEFLATED) as z:
    for n, d in entries.items():
        z.writestr(n, d)
r, err, _ = call("receber", projeto=P, zip=tab)
check(not err and r["resumo"]["nome"] == "Mexido no tablet" and not os.path.exists(os.path.join(root, P, ".claude.json")),
      "receber o projeto do tablet (%s)" % (r if err else r["arquivos"]))
evil = os.path.join(tmp, "mau.zip")
with zipfile.ZipFile(evil, "w") as z:
    z.writestr("project.json", "{}")
    z.writestr("../../fora.txt", "x")
r, err, _ = call("receber", projeto=P, zip=evil)
check(err and "perigosa" in r and not os.path.exists(os.path.join(tmp, "fora.txt")), "receber recusa zip com ../")

lst, err, _ = call("listar_projetos")
check(not err and lst["projetos"][0]["publicado"], "listar_projetos")

r, err, _ = call("criar_projeto", nome="Exemplo", tipo="exemplo")
check(not err and len(r["resumo"]["fases"]) >= 5, "criar_projeto exemplo")
v, err, _ = call("validar", projeto="exemplo")
check(not err and v["ok"], "exemplo valida")
m, err, _ = call("importar_modelo", projeto="exemplo", origem=os.path.join(root, "exemplo", "models", "bau.glb"), arquivo="bau2.glb",
                 nome="Baú 2")
lm, _, _ = call("ler", projeto="exemplo", caminho="models/Baú 2")
check(not err and lm["file"] == "models/bau2.glb", "importar_modelo")
r, err, imgs = call("print", projeto="exemplo", fase="Fase 4 (3D)", neblina=False)
if err and "OpenGL" in r:
    print("(print 3D pulado: %s)" % r)
else:
    png = base64.b64decode(imgs[0]["data"]) if imgs else b""
    check(not err and png[:4] == b"\x89PNG" and len(png) > 20000, "print de fase 3D (OpenGL)")
t, err, _ = call("testar", projeto=P, segundos=2, print_final=False, teleportes=[{"t": 1, "x": 30, "y": 9}])
check(not err and abs(t["heroi"]["x"] - 960) < 40 and any("teleporte" in e for e in t["eventos"]), "testar com teleporte")
t, err, _ = call("testar", projeto="exemplo", segundos=8, piloto_automatico=True, print_final=False)
check(not err and t["andouParaDireita"] > 300, "piloto automático anda pela fase do exemplo (%s px)" % (t if err else t["andouParaDireita"]))
r, err, _ = call("assistente", frase="Quero criar uma fase em uma floresta com zumbis à noite", nome="Floresta", pasta="floresta")
check(not err and "zumbis" in r["entendi"] and r["plano"]["style"] == "3d", "assistente entende a frase")
v, err, _ = call("validar", projeto="floresta")
check(not err and v["ok"], "jogo do assistente valida")
b, err, _ = call("blueprint", acao="blocos")
check(not err and any(c["categoria"] == "fluxo" for c in b), "blueprint: categorias de blocos")
b, err, _ = call("blueprint", acao="blocos", categoria="fluxo")
check(not err and any(x["type"] == "branch" for x in b), "blueprint: blocos de fluxo")
b, err, _ = call("blueprint", projeto="floresta", acao="listar")
check(not err and any(e.startswith("perseguir") for e in b["exemplos"]), "blueprint: exemplos do projeto")
b, err, _ = call("blueprint", projeto="floresta", acao="exemplo", exemplo="vitoria")
check(not err and not [p for p in b["problemas"] if p.startswith("erro")], "blueprint: exemplo sem erros (%s)" % (b if err else b["problemas"]))
b, err, _ = call("blueprint", projeto="floresta", acao="salvar", blueprint={
    "name": "Placar", "nodes": [
        {"id": "a", "type": "event:start"},
        {"id": "b", "type": "setVar", "params": {"name": "placar"}},
        {"id": "c", "type": "math", "params": {"op": "*", "a": 7, "b": 6}}],
    "links": [{"from": "a", "fromPin": "out", "to": "b", "toPin": "in"},
              {"from": "c", "fromPin": "result", "to": "b", "toPin": "value"}]})
check(not err and b["problemas"] == [], "blueprint: salvar sem problemas (%s)" % b)
t, err, _ = call("testar", projeto="floresta", segundos=1, print_final=False)
check(not err and t.get("variaveis", {}).get("placar") == 42, "blueprint roda no jogo (%s)" % (t if err else t.get("variaveis")))
b, err, _ = call("blueprint", projeto="floresta", acao="salvar", blueprint={"name": "Ruim", "nodes": [{"id": "x", "type": "nada"}]})
check(not err and any("desconhecido" in p for p in b["problemas"]), "blueprint: aponta bloco desconhecido")
v, err, _ = call("validar", projeto="floresta")
check(not err and not v["ok"] and any("blueprint Ruim" in p for p in v["problemas"]), "validar mostra erro de blueprint")
c, err, _ = call("blueprint", projeto="floresta", acao="consertar", id=b["id"])
check(not err and c["consertos"] and not any(p.startswith("erro") for p in c["problemas"]), "blueprint: consertar (%s)" % c)
b, err, _ = call("blueprint", projeto="floresta", acao="apagar", id=b["id"])
check(not err, "blueprint: apagar")
r, err, _ = call("criar_projeto", nome="Tiro", pasta="tiro", tipo="fps")
t, err, _ = call("testar", projeto="tiro", segundos=2, print_final=False, roteiro=[{"de": 0, "ate": 1, "girar": 90}])
check(not err, "testar com girar (primeira pessoa)")
r, err, _ = call("ler", projeto="../etc", caminho="")
check(err, "recusa caminho fora da pasta de projetos")
c, err, _ = call("catalogo")
check(not err and "behaviors" in c and "actions" in c, "catalogo")
c, err, _ = call("catalogo", grupo="behaviors", tipo="platformer")
check(not err and c.get("type") == "platformer", "catalogo de um comportamento")
bad = rpc("metodo/inexistente")
check("error" in bad, "método desconhecido responde erro")

proc.stdin.close()
proc.wait(timeout=30)
check(proc.returncode == 0, "servidor terminou sem erro")
print("MCP: %d falhas" % fails)
sys.exit(1 if fails else 0)
