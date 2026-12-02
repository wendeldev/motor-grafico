"""Sons e músicas de Cinzas de Valtorre, sintetizados (sem arquivos de fora). Uso: python3 sons.py <pasta>

Efeitos: WAV 22050 Hz mono. Músicas: OGG (ffmpeg/libvorbis), em loop.
Tudo determinístico (sementes fixas): rodar de novo dá os mesmos arquivos.
"""
import os
import subprocess
import sys
import wave

import numpy as np

SR = 22050
rng = np.random.default_rng(7)


# ------------------------------------------------------------------ blocos

def t_(dur):
    return np.arange(int(dur * SR)) / SR


def env(n, a=0.005, d=0.1, s=0.0, r=0.0, curva=4.0):
    """Envelope: ataque linear, queda exponencial até s, e soltura final."""
    t = np.arange(n) / SR
    e = np.where(t < a, t / max(a, 1e-6), s + (1 - s) * np.exp(-(t - a) * curva / max(d, 1e-6)))
    if r > 0:
        nr = int(r * SR)
        if nr < n:
            e[-nr:] *= np.linspace(1, 0, nr)
    return e


def noise(n):
    return rng.uniform(-1, 1, n)


def filtro(x, lo=None, hi=None, suave=0.15):
    """Passa-faixa por FFT: corta abaixo de lo e acima de hi (Hz), com bordas suaves."""
    X = np.fft.rfft(x)
    f = np.fft.rfftfreq(len(x), 1 / SR)
    g = np.ones_like(f)
    if hi:
        g *= 1 / (1 + (f / hi) ** (2 / suave * 0.25))
    if lo:
        g *= 1 / (1 + (lo / np.maximum(f, 1)) ** (2 / suave * 0.25))
    return np.fft.irfft(X * g, len(x))


def eco(x, tempo=1.6, mistura=0.25, brilho=3000):
    """Reverberação: convolução com ruído decaindo (sala de pedra)."""
    n = int(tempo * SR)
    ir = noise(n) * np.exp(-np.arange(n) / SR * 6.0 / tempo)
    ir = filtro(ir, hi=brilho)
    ir /= np.sqrt(np.sum(ir ** 2)) + 1e-9
    m = len(x) + n
    y = np.fft.irfft(np.fft.rfft(x, m) * np.fft.rfft(ir, m), m)[: len(x) + n]
    out = np.zeros(len(y))
    out[: len(x)] += x
    return out * (1 - mistura) + y * mistura * 0.6


def tom(freq, dur, forma="seno", fim=None, vib=0.0, vibf=5.0):
    """Oscilador com deslize de tom (freq -> fim) e vibrato."""
    n = int(dur * SR)
    f = np.full(n, float(freq)) if fim is None else freq * (fim / freq) ** np.linspace(0, 1, n)
    if vib:
        f = f * (1 + vib * np.sin(2 * np.pi * vibf * np.arange(n) / SR))
    fase = 2 * np.pi * np.cumsum(f) / SR
    if forma == "seno":
        return np.sin(fase)
    if forma == "serra":
        return 2 * ((fase / (2 * np.pi)) % 1) - 1
    if forma == "quadrada":
        return np.sign(np.sin(fase))
    if forma == "tri":
        return 2 * np.abs(2 * ((fase / (2 * np.pi)) % 1) - 1) - 1
    raise ValueError(forma)


def sino(freq, dur, brilho=2.0):
    """Sino (FM): metálico, decai devagar."""
    t = t_(dur)
    mod = brilho * np.exp(-t * 3) * np.sin(2 * np.pi * freq * 1.41 * t)
    return np.sin(2 * np.pi * freq * t + mod) * np.exp(-t * 2.2)


def corda(freq, dur, harm=10, bril=1.0):
    """Corda dedilhada (harmônicos que decaem mais rápido quanto mais agudos)."""
    t = t_(dur)
    x = np.zeros_like(t)
    for k in range(1, harm + 1):
        x += np.sin(2 * np.pi * freq * k * t) * np.exp(-t * (1.5 + k * 0.9 / bril)) / k
    return x * np.minimum(1, t / 0.004)


def pad(freq, dur, vozes=5, desafino=0.006, corte=1200):
    """Pad de cordas/coro: serras desafinadas filtradas, ataque e soltura lentos."""
    x = np.zeros(int(dur * SR))
    for v in range(vozes):
        d = 1 + desafino * (v - vozes / 2)
        x += tom(freq * d, dur, "serra") / vozes
    x = filtro(x, hi=corte)
    n = len(x)
    e = np.minimum(1, np.arange(n) / (0.6 * SR)) * np.minimum(1, (n - np.arange(n)) / (0.8 * SR))
    return x * e


def norm(x, pico=0.9):
    m = np.max(np.abs(x)) + 1e-9
    return x / m * pico


def salvar_wav(caminho, x):
    x = np.clip(x, -1, 1)
    with wave.open(caminho, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes((x * 32767).astype(np.int16).tobytes())


def salvar_ogg(caminho, x):
    tmp = caminho + ".tmp.wav"
    salvar_wav(tmp, x)
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", tmp, "-c:a", "libvorbis", "-q:a", "2", caminho], check=True)
    os.remove(tmp)


def mix(n, *partes):
    """Soma partes (início em s, sinal) num buffer de n amostras."""
    y = np.zeros(n)
    for ini, x in partes:
        i = int(ini * SR)
        if i >= n:
            continue
        k = min(len(x), n - i)
        y[i: i + k] += x[:k]
    return y


# ------------------------------------------------------------------ efeitos

def efeitos():
    s = {}
    # golpe de espada: chiado de ar que desce
    n = int(0.22 * SR)
    s["espada"] = norm(filtro(noise(n), lo=800, hi=5000) * env(n, 0.01, 0.12) +
                       0.3 * tom(900, 0.22, "seno", fim=300) * env(n, 0.005, 0.08), 0.8)
    # acerto: baque grave + estalo
    n = int(0.18 * SR)
    s["acerto"] = norm(tom(160, 0.18, "seno", fim=60) * env(n, 0.002, 0.08) +
                       0.6 * filtro(noise(n), lo=1500, hi=6000) * env(n, 0.001, 0.02), 0.8)
    # osso quebrando (esqueleto morre)
    n = int(0.35 * SR)
    st = np.zeros(n)
    for k in range(6):
        i = int(rng.uniform(0, 0.2) * SR)
        m = int(0.03 * SR)
        st[i: i + m] += filtro(noise(m), lo=1200, hi=7000) * env(m, 0.001, 0.01)
    s["ossos"] = norm(eco(st, 0.4, 0.2)[:n], 0.8)
    # gemido de zumbi: voz grave com vibrato e formante
    n = int(0.9 * SR)
    v = tom(95, 0.9, "serra", fim=70, vib=0.03, vibf=6)
    v = filtro(v, lo=200, hi=900) * env(n, 0.1, 0.5, 0.3, 0.2)
    s["gemido"] = norm(v, 0.7)
    # lamento do espectro: assobio fantasmagórico
    n = int(1.1 * SR)
    g = tom(700, 1.1, "seno", fim=420, vib=0.02, vibf=5) + 0.4 * tom(1050, 1.1, "seno", fim=630, vib=0.02, vibf=5.3)
    s["espectro"] = norm(eco(g * env(n, 0.2, 0.6, 0.4, 0.3), 1.2, 0.4)[:n], 0.6)
    # herói ferido
    n = int(0.25 * SR)
    s["dor"] = norm(filtro(tom(220, 0.25, "serra", fim=150), lo=300, hi=1500) * env(n, 0.01, 0.12), 0.7)
    # gema de EXP: sininho cristalino
    s["gema"] = norm(mix(int(0.35 * SR), (0, sino(1568, 0.35, 1.2)), (0.02, 0.5 * sino(2093, 0.3, 0.8))), 0.5)
    # saque caindo: tum + brilho
    n = int(0.5 * SR)
    s["saque"] = norm(tom(120, 0.5, "seno", fim=70) * env(n, 0.002, 0.08) + 0.4 * sino(1318, 0.5), 0.7)
    # item raro/lendário: acorde brilhante subindo
    raro = mix(int(1.6 * SR), (0, sino(659, 1.4)), (0.07, sino(831, 1.4)), (0.14, sino(988, 1.4)), (0.21, sino(1319, 1.3)))
    s["raro"] = norm(eco(raro, 1.5, 0.35)[: int(1.8 * SR)], 0.8)
    # subir de nível: fanfarra de sinos em arpejo
    lv = mix(int(2.0 * SR), *[(i * 0.09, sino(f, 1.5, 1.5)) for i, f in enumerate([523, 659, 784, 1047, 1319])])
    s["nivel"] = norm(eco(lv, 1.8, 0.4)[: int(2.4 * SR)], 0.85)
    # poderes
    n = int(0.25 * SR)
    s["dardo"] = norm(tom(1200, 0.25, "seno", fim=2400) * env(n, 0.002, 0.1) + 0.3 * filtro(noise(n), lo=3000) * env(n, 0.001, 0.05), 0.5)
    n = int(0.7 * SR)
    s["onda"] = norm(eco(filtro(noise(n), hi=1800) * env(n, 0.01, 0.35) + 0.6 * tom(110, 0.7, "seno", fim=55) * env(n, 0.005, 0.3), 0.8, 0.3)[:n], 0.85)
    n = int(0.45 * SR)
    crack = np.zeros(n)
    for k in range(14):
        i = int(rng.uniform(0, 0.3) * SR)
        m = int(rng.uniform(0.005, 0.02) * SR)
        crack[i: i + m] += noise(m)
    s["raio"] = norm(filtro(crack, lo=600) * env(n, 0.001, 0.25) + 0.4 * tom(80, 0.45, "quadrada") * env(n, 0.001, 0.2), 0.75)
    n = int(0.9 * SR)
    s["fogo"] = norm(filtro(noise(n), lo=150, hi=1400) * env(n, 0.15, 0.5, 0.3, 0.3), 0.6)
    n = int(0.3 * SR)
    s["passo"] = norm(filtro(noise(n), lo=400, hi=3000) * env(n, 0.02, 0.15) * np.linspace(0.3, 1, n), 0.6)
    n = int(0.6 * SR)
    s["cura"] = norm(eco(mix(n, (0, sino(784, 0.6, 0.5)), (0.08, sino(1175, 0.5, 0.5))), 1.0, 0.4)[:n], 0.6)
    n = int(0.8 * SR)
    s["furia"] = norm(filtro(tom(70, 0.8, "serra", fim=110), hi=900) * env(n, 0.02, 0.5) + 0.4 * filtro(noise(n), hi=600) * env(n, 0.01, 0.3), 0.85)
    s["laminas"] = norm(filtro(noise(int(0.3 * SR)), lo=2500, hi=8000) * env(int(0.3 * SR), 0.05, 0.15) +
                        0.3 * sino(2637, 0.3, 0.5), 0.45)
    # baú abrindo: rangido + brilho
    n = int(0.9 * SR)
    rang = filtro(tom(180, 0.6, "serra", fim=320, vib=0.08, vibf=23), lo=300, hi=2500) * env(int(0.6 * SR), 0.05, 0.4)
    s["bau"] = norm(mix(n, (0, rang), (0.45, sino(1046, 0.45))), 0.7)
    # chefe: rugido grave
    n = int(1.4 * SR)
    rug = filtro(tom(60, 1.4, "serra", fim=45, vib=0.05, vibf=9) + 0.5 * noise(n), lo=40, hi=700)
    s["rugido"] = norm(eco(rug * env(n, 0.1, 0.9, 0.2, 0.3), 1.6, 0.35)[:n], 0.9)
    n = int(0.6 * SR)
    s["pancada"] = norm(eco(tom(70, 0.6, "seno", fim=35) * env(n, 0.002, 0.3) + 0.5 * filtro(noise(n), hi=900) * env(n, 0.002, 0.15), 0.8, 0.3)[:n], 0.95)
    return s


# ------------------------------------------------------------------ músicas

def nota(nome):
    tab = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}
    base = tab[nome[0]] + (1 if "#" in nome else -1 if "b" in nome[1:] else 0)
    oit = int(nome[-1])
    return 440 * 2 ** ((base + 12 * (oit + 1) - 69) / 12)


def musica_vila(dur=64):
    """Vila: melancólica, lenta (Ré menor), cordas dedilhadas sobre um pad e sinos distantes."""
    n = int(dur * SR)
    y = np.zeros(n)
    acordes = [["D3", "A3", "F4"], ["Bb2", "F3", "D4"], ["C3", "G3", "E4"], ["A2", "E3", "C#4"]]
    bar = dur / 8
    for i in range(8):
        ac = acordes[i % 4]
        for f in ac:
            y += mix(n, (i * bar, 0.16 * pad(nota(f), bar + 1.0, corte=900)))
        for k, f in enumerate(ac + [ac[1]]):   # dedilhado
            y += mix(n, (i * bar + k * bar / 4, 0.28 * corda(nota(f) * 2, 2.5)))
    melodia = ["A4", "F4", "G4", "E4", "F4", "D4", "E4", "C#4"]
    for i, f in enumerate(melodia):
        y += mix(n, (i * bar + bar * 0.5, 0.18 * sino(nota(f), 3.0, 0.8)))
    y = eco(y, 2.5, 0.35)[:n]
    return norm(y * np.minimum(1, np.arange(n) / SR / 2), 0.7)


def bumbo(dur=0.4):
    n = int(dur * SR)
    return tom(110, dur, "seno", fim=40) * env(n, 0.001, 0.18)


def caixa(dur=0.25):
    n = int(dur * SR)
    return filtro(noise(n), lo=900, hi=7000) * env(n, 0.001, 0.08) + 0.3 * tom(190, dur) * env(n, 0.001, 0.05)


def musica_batalha(dur=48, bpm=124):
    """Cemitério: tensa e rápida (Mi menor), ostinato grave de cordas, tambores e coro sombrio."""
    n = int(dur * SR)
    y = np.zeros(n)
    tempo = 60 / bpm
    batidas = int(dur / tempo)
    for b in range(batidas):
        t = b * tempo
        if b % 2 == 0:
            y += mix(n, (t, 0.9 * bumbo()))
        if b % 4 == 2:
            y += mix(n, (t, 0.5 * caixa()))
        if b % 8 == 7:
            y += mix(n, (t + tempo / 2, 0.35 * caixa()))
    graves = ["E2", "E2", "G2", "E2", "C2", "C2", "D2", "B1"]
    for b in range(batidas * 2):
        f = nota(graves[(b // 4) % len(graves)])
        y += mix(n, (b * tempo / 2, 0.22 * filtro(corda(f, tempo, harm=6), hi=1200)))
    acordes = [["E3", "B3", "G4"], ["C3", "G3", "E4"], ["D3", "A3", "F#4"], ["B2", "F#3", "D#4"]]
    compasso = tempo * 8
    for i in range(int(dur / compasso) + 1):
        for f in acordes[i % 4]:
            y += mix(n, (i * compasso, 0.12 * pad(nota(f), compasso + 0.6, corte=1500, vozes=6)))
    y = eco(y, 1.4, 0.22)[:n]
    return norm(y, 0.75)


def musica_cripta(dur=56):
    """Cripta: escura e lenta, drone grave, coro distante e gotas/sinos; tambor de guerra raro."""
    n = int(dur * SR)
    y = 0.25 * pad(nota("D2"), dur, vozes=4, corte=400) + 0.18 * pad(nota("A2"), dur, vozes=4, corte=500)
    coro = [["D4", "F4", "A4"], ["Eb4", "G4", "Bb4"], ["D4", "F4", "A4"], ["C4", "Eb4", "G4"]]
    trecho = dur / 4
    for i, ac in enumerate(coro):
        for f in ac:
            y += mix(n, (i * trecho, 0.07 * pad(nota(f), trecho + 1.5, vozes=7, desafino=0.01, corte=1800)))
    for k in range(24):
        y += mix(n, (rng.uniform(0, dur - 2), 0.1 * sino(rng.choice([nota("A5"), nota("D6"), nota("F5")]), 2.5, 0.6)))
    for b in range(0, int(dur / 2.4)):
        if b % 4 in (0, 1):
            y += mix(n, (b * 2.4, 0.5 * bumbo(0.8)))
    y = eco(y, 3.0, 0.45)[:n]
    return norm(y * np.minimum(1, np.arange(n) / SR / 3), 0.65)


def main(pasta):
    os.makedirs(pasta, exist_ok=True)
    for nome, x in efeitos().items():
        salvar_wav(os.path.join(pasta, nome + ".wav"), x)
    salvar_ogg(os.path.join(pasta, "musica_vila.ogg"), musica_vila())
    salvar_ogg(os.path.join(pasta, "musica_cemiterio.ogg"), musica_batalha())
    salvar_ogg(os.path.join(pasta, "musica_cripta.ogg"), musica_cripta())
    print("sons em", pasta)


if __name__ == "__main__":
    main(sys.argv[1])
