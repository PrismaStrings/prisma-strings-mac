#pragma once
#include <juce_core/juce_core.h>
#include <vector>

// Analise automatica da musica: andamento (BPM), batidas e tonalidade.
// Roda numa thread em segundo plano, sobre o audio ja reduzido para ~12 kHz mono.
namespace analysis
{
struct Result
{
    double bpm = 0;
    float beatFit = 0;              // encaixe: forca media dos ataques nas batidas / media geral
    bool tempoReliable = false;     // false = musica sem tempo fixo / nao identificado
    std::vector<double> beats;      // segundos
    int keyRoot = -1;               // 0 = Do ... 11 = Si
    bool keyMinor = false;
    float keyConfidence = 0;        // correlacao 0..1
    bool modeAmbiguous = false;     // maior/menor indefinido (ex.: power chords)
    juce::String keyName() const;   // ex.: "Mi menor"
    juce::String scaleHint() const; // ex.: "Pentatonica de Mi menor"
};

// mono: audio mono; sr: taxa desse audio (idealmente 11-12 kHz)
Result analyse (const std::vector<float>& mono, double sr);

// reduz para ~12 kHz mono (media simples dos canais + decimacao com filtro)
std::vector<float> downmix (const float* const* chans, int numChans, int numSamples, double sr, double& outSr);
}
