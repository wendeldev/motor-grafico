#pragma once
// Gerador de efeitos sonoros (estilo "sfxr"): um som curto feito de uma onda com envelope, deslize de tom,
// vibrato e arpejo. Sem arquivos: o editor guarda os parâmetros e grava um WAV no projeto.
#include <cstdint>
#include <string>
#include <vector>

#include "core/Json.h"

namespace mg {

struct SfxParams {
    int wave = 0;              // 0 quadrada, 1 dente de serra, 2 senoide, 3 ruído, 4 triângulo
    float freq = 440;          // tom inicial (Hz)
    float freqEnd = 440;       // tom final (Hz): deslize exponencial do início ao fim
    float attack = 0.01f;      // s
    float sustain = 0.1f;      // s
    float decay = 0.2f;        // s
    float punch = 0;           // 0..1: volume extra no começo do trecho sustentado
    float duty = 0.5f;         // quadrada: largura do pulso (0,05 a 0,5)
    float vibratoDepth = 0;    // 0..1 (fração do tom)
    float vibratoSpeed = 6;    // Hz
    float arpMul = 1;          // arpejo: multiplica o tom depois de arpTime (ex.: 1,5 = quinta acima)
    float arpTime = 0;         // s (0 = sem arpejo)
    float volume = 0.6f;       // 0..1
    uint32_t seed = 1;         // ruído
};

// Modelos: "coin", "jump", "shoot", "explosion", "hurt", "powerup", "blip". Com variation > 0, sorteia
// variações a partir da semente (mesma semente = mesmo som).
SfxParams sfxPreset(const std::string& name, uint32_t seed = 0, float variation = 0);
SfxParams sfxFromJson(const Json& j);
Json sfxToJson(const SfxParams& p);
// Amostras 16 bits mono; duração = attack + sustain + decay (máx. 5 s).
std::vector<int16_t> sfxSynth(const SfxParams& p, int rate = 22050);
bool writeWav(const std::string& path, const std::vector<int16_t>& samples, int rate);

} // namespace mg
