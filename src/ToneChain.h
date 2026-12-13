#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <memory>

namespace nam { class DSP; }

// Biquad simples (formulas RBJ), sem alocacao: seguro para a thread de audio.
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void setLowShelf (double sr, double f, double gainDb);
    void setHighShelf (double sr, double f, double gainDb);
    void setPeak (double sr, double f, double q, double gainDb);
    void setNotch (double sr, double f, double q);
    void reset() { z1 = z2 = 0; }
    inline float process (float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

// Cadeia de timbre: Ganho -> NAM (amp) -> IR (caixa) -> EQ (Graves, Medios, Agudos, Brilho) -> Volume.
class ToneChain
{
public:
    struct Params
    {
        float ganhoDb = 0, graves = 0, medios = 0, agudos = 0, brilho = 0, volumeDb = 0;
        bool namOn = true, irOn = true;
        int ruido = 0;   // 0 desligado, 1 leve, 2 forte
    };

    ToneChain();
    ~ToneChain();

    void prepare (double sampleRate, int maxBlockSize);
    void process (float* mono, int numSamples);   // processa no lugar (thread de audio)
    // Uso offline: espera a IR carregar (o JUCE carrega em segundo plano) e passa silencio para assentar.
    void warmUp (double sampleRate, int blockSize);

    // Chamadas na thread da interface
    bool loadModel (const juce::File& file, juce::String& error);
    void loadIR (const juce::File& file);
    void setParams (const Params& p);
    Params getParams() const { return params; }
    juce::String getModelName() const { return modelName; }
    juce::String getIRName() const { return irName; }
    double getModelSampleRate() const { return modelRate; }
    bool hasModel() const { return model != nullptr; }
    bool hasIR() const { return irName.isNotEmpty(); }

private:
    void updateFilters();

    double sr = 48000;
    int maxBlock = 512;
    Params params;
    std::atomic<bool> paramsDirty { true };

    std::unique_ptr<nam::DSP> model, oldModel;
    juce::SpinLock modelLock;
    float modelNorm = 1.0f;
    double modelRate = 0;
    juce::String modelName, irName;

    juce::dsp::Convolution conv;
    juce::HeapBlock<float> outBuf;
    Biquad lowSh, mid, highSh, bright;
    Biquad hum[4];               // zumbido da rede (60 Hz e harmonicos)
    Biquad hiss;                 // chiado agudo (modo forte)
    float gateEnv = 0, gateGain = 1, gateThr = 0, gateFloor = 1, gAtt = 0, gRel = 0, eAtt = 0, eRel = 0;
    int ruidoMode = 0;
    float inGain = 1, outGain = 1;
};
