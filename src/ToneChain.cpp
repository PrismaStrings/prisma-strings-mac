#include "ToneChain.h"
#include "NAM/dsp.h"
#include "NAM/get_dsp.h"
#include <cmath>
#include <filesystem>
#include "I18n.h"

// ---------- Biquad (RBJ Audio EQ Cookbook) ----------
static void norm (Biquad& q, double b0, double b1, double b2, double a0, double a1, double a2)
{
    q.b0 = (float) (b0 / a0); q.b1 = (float) (b1 / a0); q.b2 = (float) (b2 / a0);
    q.a1 = (float) (a1 / a0); q.a2 = (float) (a2 / a0);
}

void Biquad::setLowShelf (double sr, double f, double g)
{
    const double A = std::pow (10.0, g / 40.0), w = 2 * juce::MathConstants<double>::pi * f / sr;
    const double cs = std::cos (w), al = std::sin (w) / 2 * std::sqrt (2.0), sa = 2 * std::sqrt (A) * al;
    norm (*this, A * ((A + 1) - (A - 1) * cs + sa), 2 * A * ((A - 1) - (A + 1) * cs), A * ((A + 1) - (A - 1) * cs - sa),
          (A + 1) + (A - 1) * cs + sa, -2 * ((A - 1) + (A + 1) * cs), (A + 1) + (A - 1) * cs - sa);
}

void Biquad::setHighShelf (double sr, double f, double g)
{
    const double A = std::pow (10.0, g / 40.0), w = 2 * juce::MathConstants<double>::pi * f / sr;
    const double cs = std::cos (w), al = std::sin (w) / 2 * std::sqrt (2.0), sa = 2 * std::sqrt (A) * al;
    norm (*this, A * ((A + 1) + (A - 1) * cs + sa), -2 * A * ((A - 1) + (A + 1) * cs), A * ((A + 1) + (A - 1) * cs - sa),
          (A + 1) - (A - 1) * cs + sa, 2 * ((A - 1) - (A + 1) * cs), (A + 1) - (A - 1) * cs - sa);
}

void Biquad::setNotch (double sr, double f, double q)
{
    const double w = 2 * juce::MathConstants<double>::pi * f / sr, cs = std::cos (w), al = std::sin (w) / (2 * q);
    norm (*this, 1, -2 * cs, 1, 1 + al, -2 * cs, 1 - al);
}

void Biquad::setPeak (double sr, double f, double q, double g)
{
    const double A = std::pow (10.0, g / 40.0), w = 2 * juce::MathConstants<double>::pi * f / sr;
    const double cs = std::cos (w), al = std::sin (w) / (2 * q);
    norm (*this, 1 + al * A, -2 * cs, 1 - al * A, 1 + al / A, -2 * cs, 1 - al / A);
}

// ---------- ToneChain ----------
ToneChain::ToneChain() : conv() {}   // construtor padrao do JUCE: convolucao sem latencia
ToneChain::~ToneChain() = default;

void ToneChain::prepare (double sampleRate, int maxBlockSize)
{
    sr = sampleRate;
    maxBlock = juce::jmax (32, maxBlockSize);
    outBuf.allocate ((size_t) maxBlock, true);
    conv.prepare ({ sr, (juce::uint32) maxBlock, 1 });
    {
        const juce::SpinLock::ScopedLockType sl (modelLock);
        if (model)
            model->Reset (sr, maxBlock);
    }
    lowSh.reset(); mid.reset(); highSh.reset(); bright.reset();
    paramsDirty = true;
}

bool ToneChain::loadModel (const juce::File& file, juce::String& error)
{
    std::unique_ptr<nam::DSP> m;
    try
    {
        m = nam::get_dsp (std::filesystem::path (file.getFullPathName().toWideCharPointer()));
    }
    catch (const std::exception& e)
    {
        error = e.what();
        return false;
    }
    if (! m)
    {
        error = TRANS ("Arquivo NAM invalido");
        return false;
    }
    m->Reset (sr, maxBlock);
    const float normGain = m->HasLoudness() ? (float) std::pow (10.0, (-18.0 - m->GetLoudness()) / 20.0) : 1.0f;
    const double rate = m->GetExpectedSampleRate();
    {
        const juce::SpinLock::ScopedLockType sl (modelLock);
        oldModel = std::move (model);
        model = std::move (m);
        modelNorm = normGain;
        modelRate = rate;
    }
    oldModel.reset();   // libera o modelo antigo fora da thread de audio
    modelName = file.getFileNameWithoutExtension();
    return true;
}

void ToneChain::loadIR (const juce::File& file)
{
    conv.loadImpulseResponse (file, juce::dsp::Convolution::Stereo::no, juce::dsp::Convolution::Trim::yes, 0,
                              juce::dsp::Convolution::Normalise::yes);
    irName = file.getFileNameWithoutExtension();
}

void ToneChain::warmUp (double sampleRate, int blockSize)
{
    juce::Thread::sleep (400);
    std::vector<float> z ((size_t) blockSize, 0.0f);
    for (int i = 0; i < (int) (sampleRate * 2.0) / blockSize; ++i)
    {
        std::fill (z.begin(), z.end(), 0.0f);
        process (z.data(), blockSize);
        if (i % 50 == 0) juce::Thread::sleep (20);
    }
    lowSh.reset(); mid.reset(); highSh.reset(); bright.reset();
}

void ToneChain::setParams (const Params& p)
{
    params = p;
    paramsDirty = true;
}

void ToneChain::updateFilters()
{
    ruidoMode = params.ruido;
    // portao de ruido: fecha quando nao ha nota (limiares no sinal limpo/DI)
    gateThr = juce::Decibels::decibelsToGain (ruidoMode == 2 ? -50.0f : -58.0f);
    gateFloor = juce::Decibels::decibelsToGain (ruidoMode == 2 ? -60.0f : -18.0f);
    eAtt = std::exp (-1.0f / (0.0005f * (float) sr));   // detector: 0,5 ms
    eRel = std::exp (-1.0f / (0.050f * (float) sr));    // 50 ms
    gAtt = std::exp (-1.0f / (0.001f * (float) sr));    // abre em 1 ms
    gRel = std::exp (-1.0f / (0.120f * (float) sr));    // fecha em 120 ms
    // entalhes bem estreitos (Q 60): tiram o zumbido da rede sem mexer nas notas (perda <= 0,4 dB ate no Si1 61,7 Hz)
    for (int k = 0; k < 4; ++k) hum[k].setNotch (sr, 60.0 * (k + 1), 60.0);
    hiss.setHighShelf (sr, 7000.0, -12.0);
    lowSh.setLowShelf (sr, 100.0, params.graves);
    mid.setPeak (sr, 650.0, 0.8, params.medios);
    highSh.setHighShelf (sr, 2500.0, params.agudos);
    bright.setHighShelf (sr, 6000.0, params.brilho);
    inGain = juce::Decibels::decibelsToGain (params.ganhoDb);
    outGain = juce::Decibels::decibelsToGain (params.volumeDb);
}

void ToneChain::process (float* x, int n)
{
    if (paramsDirty.exchange (false))
        updateFilters();

    if (ruidoMode > 0)
        for (int i = 0; i < n; ++i)
        {
            float v = x[i];
            v = hum[1].process (hum[0].process (v));            // leve e forte: 60 e 120 Hz
            if (ruidoMode == 2)
            {
                v = hum[3].process (hum[2].process (v));        // forte: tambem 180 e 240 Hz
                v = hiss.process (v);
            }
            const float a = std::abs (v);
            gateEnv = a > gateEnv ? eAtt * gateEnv + (1 - eAtt) * a : eRel * gateEnv + (1 - eRel) * a;
            const float target = gateEnv > gateThr ? 1.0f : gateFloor;
            gateGain = target > gateGain ? gAtt * gateGain + (1 - gAtt) * target : gRel * gateGain + (1 - gRel) * target;
            x[i] = v * gateGain;
        }

    for (int i = 0; i < n; ++i)
        x[i] *= inGain;

    // Amp (NAM). Se o modelo estiver sendo trocado neste instante, passa direto por um bloco.
    if (params.namOn)
    {
        const juce::SpinLock::ScopedTryLockType tl (modelLock);
        if (tl.isLocked() && model)
        {
            for (int start = 0; start < n; start += maxBlock)
            {
                const int len = juce::jmin (maxBlock, n - start);
                float* in = x + start;
                float* out = outBuf.get();
                model->process (&in, &out, len);
                for (int i = 0; i < len; ++i)
                    in[i] = out[i] * modelNorm;
            }
        }
    }

    // Caixa (IR)
    if (params.irOn && irName.isNotEmpty())
    {
        float* chans[] = { x };
        juce::dsp::AudioBlock<float> block (chans, 1, (size_t) n);
        conv.process (juce::dsp::ProcessContextReplacing<float> (block));
    }

    for (int i = 0; i < n; ++i)
        x[i] = bright.process (highSh.process (mid.process (lowSh.process (x[i])))) * outGain;
}
