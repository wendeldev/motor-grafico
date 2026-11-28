#include "audio/Sfx.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace mg {

namespace {
float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed ? seed : 0x9E3779B9u) {}
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uni() { return (next() % 100000) / 100000.f; }          // 0..1
    float sym() { return uni() * 2 - 1; }                          // -1..1
};
}

SfxParams sfxPreset(const std::string& name, uint32_t seed, float variation) {
    SfxParams p;
    if (name == "coin") {
        p.wave = 0; p.freq = 988; p.freqEnd = 988; p.attack = 0.002f; p.sustain = 0.05f; p.decay = 0.22f;
        p.punch = 0.4f; p.duty = 0.35f; p.arpMul = 1.335f; p.arpTime = 0.06f; p.volume = 0.5f;
    } else if (name == "jump") {
        p.wave = 0; p.freq = 260; p.freqEnd = 620; p.attack = 0.005f; p.sustain = 0.06f; p.decay = 0.16f;
        p.duty = 0.25f; p.volume = 0.5f;
    } else if (name == "shoot") {
        p.wave = 1; p.freq = 900; p.freqEnd = 180; p.attack = 0.001f; p.sustain = 0.04f; p.decay = 0.15f;
        p.punch = 0.3f; p.volume = 0.45f;
    } else if (name == "explosion") {
        p.wave = 3; p.freq = 900; p.freqEnd = 60; p.attack = 0.003f; p.sustain = 0.15f; p.decay = 0.55f;
        p.punch = 0.6f; p.volume = 0.7f;
    } else if (name == "hurt") {
        p.wave = 1; p.freq = 420; p.freqEnd = 140; p.attack = 0.001f; p.sustain = 0.05f; p.decay = 0.2f;
        p.vibratoDepth = 0.15f; p.vibratoSpeed = 30; p.volume = 0.55f;
    } else if (name == "powerup") {
        p.wave = 4; p.freq = 330; p.freqEnd = 880; p.attack = 0.01f; p.sustain = 0.25f; p.decay = 0.25f;
        p.vibratoDepth = 0.05f; p.vibratoSpeed = 12; p.arpMul = 1.5f; p.arpTime = 0.18f; p.volume = 0.5f;
    } else {   // blip / clique
        p.wave = 0; p.freq = 1400; p.freqEnd = 1400; p.attack = 0.001f; p.sustain = 0.02f; p.decay = 0.04f;
        p.duty = 0.5f; p.volume = 0.4f;
    }
    p.seed = seed ? seed : 1;
    if (variation > 0) {
        Rng r(seed * 2654435761u + 12345);
        float v = clampf(variation, 0, 1);
        auto mul = [&](float x, float amt) { return x * std::pow(2.f, r.sym() * amt * v); };
        p.freq = clampf(mul(p.freq, 0.6f), 30, 8000);
        p.freqEnd = clampf(mul(p.freqEnd, 0.6f), 30, 8000);
        p.sustain = clampf(mul(p.sustain, 0.5f), 0.005f, 2);
        p.decay = clampf(mul(p.decay, 0.5f), 0.01f, 3);
        p.punch = clampf(p.punch + r.sym() * 0.3f * v, 0, 1);
        if (p.wave == 0) p.duty = clampf(p.duty + r.sym() * 0.2f * v, 0.05f, 0.5f);
        if (p.vibratoDepth > 0) p.vibratoDepth = clampf(p.vibratoDepth * (1 + r.sym() * v), 0, 1);
    }
    return p;
}

SfxParams sfxFromJson(const Json& j) {
    SfxParams p;
    p.wave = std::max(0, std::min(4, j.getInt("wave", 0)));
    auto f = [&](const char* k, float def, float lo, float hi) { return clampf((float)j.getNum(k, def), lo, hi); };
    p.freq = f("freq", 440, 20, 12000);
    p.freqEnd = f("freqEnd", p.freq, 20, 12000);
    p.attack = f("attack", 0.01f, 0, 2);
    p.sustain = f("sustain", 0.1f, 0, 3);
    p.decay = f("decay", 0.2f, 0, 3);
    p.punch = f("punch", 0, 0, 1);
    p.duty = f("duty", 0.5f, 0.05f, 0.5f);
    p.vibratoDepth = f("vibratoDepth", 0, 0, 1);
    p.vibratoSpeed = f("vibratoSpeed", 6, 0, 60);
    p.arpMul = f("arpMul", 1, 0.25f, 4);
    p.arpTime = f("arpTime", 0, 0, 3);
    p.volume = f("volume", 0.6f, 0, 1);
    p.seed = (uint32_t)std::max(1, j.getInt("seed", 1));
    return p;
}

Json sfxToJson(const SfxParams& p) {
    Json j = Json::object();
    j["wave"] = p.wave; j["freq"] = p.freq; j["freqEnd"] = p.freqEnd;
    j["attack"] = p.attack; j["sustain"] = p.sustain; j["decay"] = p.decay; j["punch"] = p.punch;
    j["duty"] = p.duty; j["vibratoDepth"] = p.vibratoDepth; j["vibratoSpeed"] = p.vibratoSpeed;
    j["arpMul"] = p.arpMul; j["arpTime"] = p.arpTime; j["volume"] = p.volume; j["seed"] = (int)p.seed;
    return j;
}

std::vector<int16_t> sfxSynth(const SfxParams& p, int rate) {
    rate = std::max(8000, std::min(48000, rate));
    float total = std::min(5.f, p.attack + p.sustain + p.decay);
    size_t n = (size_t)std::max(1.f, total * rate);
    std::vector<int16_t> out(n);
    Rng rng(p.seed);
    double phase = 0;
    float noise = rng.sym();
    float lp = 0;   // filtro simples (tira o chiado agudo do ruído)
    for (size_t i = 0; i < n; ++i) {
        float t = (float)i / rate;
        // Envelope: sobe no ataque, segura (com "punch" decaindo), desce no decaimento.
        float env;
        if (t < p.attack) env = p.attack > 0 ? t / p.attack : 1;
        else if (t < p.attack + p.sustain) env = 1 + p.punch * (1 - (t - p.attack) / std::max(1e-4f, p.sustain));
        else env = 1 - (t - p.attack - p.sustain) / std::max(1e-4f, p.decay);
        env = clampf(env, 0, 2);
        // Tom: deslize exponencial, vibrato e arpejo.
        float k = total > 0 ? t / total : 0;
        float fr = p.freq * std::pow(p.freqEnd / std::max(1.f, p.freq), k);
        if (p.arpTime > 0 && t >= p.arpTime) fr *= p.arpMul;
        if (p.vibratoDepth > 0) fr *= 1 + p.vibratoDepth * 0.5f * std::sin(6.2831853f * p.vibratoSpeed * t);
        fr = clampf(fr, 20, (float)rate * 0.45f);
        double prev = phase;
        phase += fr / rate;
        phase -= std::floor(phase);
        float ph = (float)phase, s;
        switch (p.wave) {
            case 1: s = 2 * ph - 1; break;
            case 2: s = std::sin(6.2831853f * ph); break;
            case 3:
                if (phase < prev) noise = rng.sym();   // novo valor a cada ciclo: o tom muda o "grão" do ruído
                lp += (noise - lp) * 0.5f;
                s = lp;
                break;
            case 4: s = 1 - 4 * std::fabs(ph - 0.5f); break;
            default: s = ph < p.duty ? 1.f : -1.f; break;
        }
        float v = clampf(s * env * p.volume, -1, 1);
        out[i] = (int16_t)std::lround(v * 32000);
    }
    // Sem estalo no fim.
    size_t fade = std::min(n, (size_t)(rate * 0.004f));
    for (size_t i = 0; i < fade; ++i) out[n - 1 - i] = (int16_t)(out[n - 1 - i] * (float)i / std::max<size_t>(1, fade));
    return out;
}

bool writeWav(const std::string& path, const std::vector<int16_t>& s, int rate) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    auto u32 = [&](uint32_t v) { uint8_t b[4] = {(uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24)}; std::fwrite(b, 1, 4, f); };
    auto u16 = [&](uint16_t v) { uint8_t b[2] = {(uint8_t)v, (uint8_t)(v >> 8)}; std::fwrite(b, 1, 2, f); };
    uint32_t data = (uint32_t)(s.size() * 2);
    std::fwrite("RIFF", 1, 4, f); u32(36 + data); std::fwrite("WAVE", 1, 4, f);
    std::fwrite("fmt ", 1, 4, f); u32(16); u16(1); u16(1); u32((uint32_t)rate); u32((uint32_t)rate * 2); u16(2); u16(16);
    std::fwrite("data", 1, 4, f); u32(data);
    for (int16_t v : s) u16((uint16_t)v);
    bool ok = std::ferror(f) == 0;
    std::fclose(f);
    return ok;
}

} // namespace mg
