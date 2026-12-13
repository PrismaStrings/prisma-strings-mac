#include "Analysis.h"
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <cmath>
#include <numeric>
#include "I18n.h"

namespace analysis
{
static const char* kNotes[12] = { "D\xc3\xb3", "D\xc3\xb3#", "R\xc3\xa9", "Mi\xe2\x99\xad", "Mi", "F\xc3\xa1", "F\xc3\xa1#",
                                  "Sol", "L\xc3\xa1\xe2\x99\xad", "L\xc3\xa1", "Si\xe2\x99\xad", "Si" };

juce::String Result::keyName() const
{
    if (keyRoot < 0) return {};
    if (modeAmbiguous) return juce::String::fromUTF8 (kNotes[keyRoot]);
    return tr (keyMinor ? "%1 menor" : "%1 maior", i18n::keyNote (keyRoot, juce::String::fromUTF8 (kNotes[keyRoot])));
}

juce::String Result::scaleHint() const
{
    if (keyRoot < 0) return {};
    // rock/blues: sem terca clara, a pentatonica menor da tonica e a escolha padrao
    const bool menor = keyMinor || modeAmbiguous;
    return tr (juce::String::fromUTF8 (menor ? "Pentat\xc3\xb4nica de %1 menor" : "Pentat\xc3\xb4nica de %1 maior"),
               i18n::keyNote (keyRoot, juce::String::fromUTF8 (kNotes[keyRoot])));
}

std::vector<float> downmix (const float* const* ch, int nch, int n, double sr, double& outSr)
{
    const int d = juce::jmax (1, (int) std::round (sr / 12000.0));
    outSr = sr / d;
    std::vector<float> out ((size_t) (n / d));
    // filtro passa-baixa simples (media movel de 2*d amostras) antes de decimar
    for (size_t i = 0; i < out.size(); ++i)
    {
        double s = 0;
        int cnt = 0;
        const int a = (int) i * d - d / 2;
        for (int k = a; k < a + 2 * d; ++k)
            if (k >= 0 && k < n)
            {
                for (int c = 0; c < nch; ++c) s += ch[c][k];
                ++cnt;
            }
        out[i] = cnt ? (float) (s / (cnt * nch)) : 0.0f;
    }
    return out;
}

// ---------- envelope de ataques (fluxo espectral em escala log) ----------
static std::vector<float> onsetEnvelope (const std::vector<float>& x, double sr, int hop, int order)
{
    const int N = 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<float> win ((size_t) N), buf ((size_t) N * 2), prev ((size_t) N / 2 + 1, 0.0f);
    for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (2 * juce::MathConstants<float>::pi * i / N);
    const int maxBin = juce::jmin (N / 2, (int) (4000.0 * N / sr));
    std::vector<float> env;
    for (size_t start = 0; start + (size_t) N <= x.size(); start += (size_t) hop)
    {
        std::fill (buf.begin(), buf.end(), 0.0f);
        for (int i = 0; i < N; ++i) buf[(size_t) i] = x[start + (size_t) i] * win[(size_t) i];
        fft.performFrequencyOnlyForwardTransform (buf.data());
        float flux = 0;
        for (int k = 1; k <= maxBin; ++k)
        {
            const float l = std::log1p (buf[(size_t) k] * 10.0f);
            flux += juce::jmax (0.0f, l - prev[(size_t) k]);
            prev[(size_t) k] = l;
        }
        env.push_back (flux);
    }
    // remove a tendencia lenta (media de ~1 s) e normaliza
    const int w = juce::jmax (1, (int) (sr / hop));
    std::vector<float> out (env.size());
    double acc = 0;
    for (size_t i = 0; i < env.size(); ++i)
    {
        acc += env[i];
        if (i >= (size_t) w) acc -= env[i - (size_t) w];
        const double mean = acc / juce::jmin ((size_t) w, i + 1);
        out[i] = (float) juce::jmax (0.0, env[i] - mean);
    }
    double m = 0, s2 = 0;
    for (float v : out) { m += v; s2 += (double) v * v; }
    m /= juce::jmax ((size_t) 1, out.size());
    const double sd = std::sqrt (juce::jmax (1e-12, s2 / juce::jmax ((size_t) 1, out.size()) - m * m));
    for (auto& v : out) v = (float) (v / sd);
    return out;
}

// ---------- andamento: autocorrelacao com preferencia por ~120 BPM ----------
static double estimatePeriod (const std::vector<float>& o, double fps)
{
    const int lagMin = (int) std::floor (fps * 60.0 / 240.0), lagMax = (int) std::ceil (fps * 60.0 / 40.0);
    std::vector<double> r ((size_t) lagMax + 2, 0.0);
    for (int l = lagMin; l <= lagMax + 1; ++l)
    {
        double s = 0;
        for (size_t t = 0; t + (size_t) l < o.size(); ++t) s += (double) o[t] * o[t + (size_t) l];
        r[(size_t) l] = s / (double) (o.size() - (size_t) l);
    }
    int best = lagMin;
    double bestV = -1;
    for (int l = lagMin; l <= lagMax; ++l)
    {
        const double bpm = 60.0 * fps / l;
        const double w = std::exp (-0.5 * std::pow (std::log2 (bpm / 120.0), 2.0));   // 1 oitava de desvio
        if (r[(size_t) l] * w > bestV) { bestV = r[(size_t) l] * w; best = l; }
    }
    // refino parabolico
    const double a = r[(size_t) best - 1], b = r[(size_t) best], c = r[(size_t) best + 1];
    const double den = a - 2 * b + c;
    return best + (std::abs (den) > 1e-12 ? 0.5 * (a - c) / den : 0.0);
}

// ---------- batidas: programacao dinamica (Ellis 2007, igual ao librosa) ----------
static std::vector<int> trackBeats (const std::vector<float>& o, double period, double tightness = 100.0)
{
    const int n = (int) o.size();
    const int P = (int) std::round (period);
    // pontuacao local: envelope suavizado por gaussiana proporcional ao periodo
    std::vector<double> local ((size_t) n, 0.0);
    const int half = P;
    std::vector<double> g ((size_t) (2 * half + 1));
    for (int k = -half; k <= half; ++k) g[(size_t) (k + half)] = std::exp (-0.5 * std::pow (k * 32.0 / period, 2.0));
    for (int i = 0; i < n; ++i)
    {
        double s = 0;
        for (int k = -half; k <= half; ++k)
            if (i + k >= 0 && i + k < n) s += o[(size_t) (i + k)] * g[(size_t) (k + half)];
        local[(size_t) i] = s;
    }
    std::vector<double> cum ((size_t) n, 0.0);
    std::vector<int> back ((size_t) n, -1);
    const int wStart = (int) std::round (2 * period), wEnd = (int) std::round (period / 2);
    for (int i = 0; i < n; ++i)
    {
        double best = -1e30;
        int arg = -1;
        for (int d = wStart; d >= wEnd; --d)
        {
            const int p = i - d;
            if (p < 0) continue;
            const double v = cum[(size_t) p] - tightness * std::pow (std::log ((double) d / period), 2.0);
            if (v > best) { best = v; arg = p; }
        }
        cum[(size_t) i] = local[(size_t) i] + (arg >= 0 ? best : 0.0);
        back[(size_t) i] = arg;
    }
    // ultima batida: maior pontuacao no ultimo periodo
    int last = n - 1;
    double bv = -1e30;
    for (int i = juce::jmax (0, n - P); i < n; ++i)
        if (cum[(size_t) i] > bv) { bv = cum[(size_t) i]; last = i; }
    std::vector<int> beats;
    for (int b = last; b >= 0; b = back[(size_t) b]) beats.push_back (b);
    std::reverse (beats.begin(), beats.end());
    // corta batidas em silencio no comeco e no fim
    double rms = 0;
    for (double v : local) rms += v * v;
    rms = std::sqrt (rms / juce::jmax (1, n));
    while (! beats.empty() && local[(size_t) beats.front()] < 0.5 * rms) beats.erase (beats.begin());
    while (! beats.empty() && local[(size_t) beats.back()] < 0.5 * rms) beats.pop_back();
    return beats;
}

// ---------- tonalidade: croma + perfis de Krumhansl ----------
static void detectKey (const std::vector<float>& x, double sr, Result& r)
{
    const int order = 13, N = 1 << order, hop = N / 2;
    juce::dsp::FFT fft (order);
    std::vector<float> win ((size_t) N), buf ((size_t) N * 2);
    for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (2 * juce::MathConstants<float>::pi * i / N);
    // cada bin vai para a sua nota (MIDI); cada NOTA pesa igual (media dos bins dela),
    // senao os agudos, que tem muito mais bins por semitom, dominariam o resultado
    std::vector<int> note ((size_t) N / 2, -1);
    int binsPerNote[128] = {};
    for (int k = 1; k < N / 2; ++k)
    {
        const double f = k * sr / N;
        if (f < 40.0 || f > 300.0) continue;   // regiao grave: onde a tonica aparece com mais firmeza
        const int midi = (int) std::round (69 + 12 * std::log2 (f / 440.0));
        note[(size_t) k] = midi;
        ++binsPerNote[midi];
    }
    double chroma[12] = {};
    for (size_t start = 0; start + (size_t) N <= x.size(); start += (size_t) hop)
    {
        std::fill (buf.begin(), buf.end(), 0.0f);
        for (int i = 0; i < N; ++i) buf[(size_t) i] = x[start + (size_t) i] * win[(size_t) i];
        fft.performFrequencyOnlyForwardTransform (buf.data());
        double perNote[128] = {};
        for (int k = 1; k < N / 2; ++k)
            if (note[(size_t) k] >= 0) perNote[note[(size_t) k]] += buf[(size_t) k];
        double frame[12] = {}, mx = 0;
        for (int m = 0; m < 128; ++m)
            if (binsPerNote[m] > 0) frame[m % 12] += perNote[m] / binsPerNote[m];
        for (double v : frame) mx = juce::jmax (mx, v);
        if (mx <= 1e-9) continue;
        for (int i = 0; i < 12; ++i) chroma[i] += frame[i] / mx;   // cada trecho pesa igual
    }
    static const double maj[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
    static const double mnr[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
    auto corr = [&] (const double* prof, int root)
    {
        double ma = 0, mb = 0;
        for (int i = 0; i < 12; ++i) { ma += chroma[(i + root) % 12]; mb += prof[i]; }
        ma /= 12; mb /= 12;
        double sab = 0, saa = 0, sbb = 0;
        for (int i = 0; i < 12; ++i)
        {
            const double a = chroma[(i + root) % 12] - ma, b = prof[i] - mb;
            sab += a * b; saa += a * a; sbb += b * b;
        }
        return sab / std::sqrt (juce::jmax (1e-12, saa * sbb));
    };
    double best = -2;
    for (int root = 0; root < 12; ++root)
        for (int m = 0; m < 2; ++m)
        {
            const double c = corr (m ? mnr : maj, root);
            if (c > best) { best = c; r.keyRoot = root; r.keyMinor = m == 1; }
        }
    const double other = corr (r.keyMinor ? maj : mnr, r.keyRoot);   // mesma tonica, outro modo
    r.keyConfidence = (float) best;
    r.modeAmbiguous = (best - other) < 0.04;   // power chords: sem terca, maior/menor fica ambiguo
}

Result analyse (const std::vector<float>& x, double sr)
{
    Result r;
    if (x.size() < (size_t) (sr * 5)) return r;
    const int hop = juce::jmax (32, (int) std::round (sr / 93.75));   // ~10,7 ms (igual ao librosa a 22 kHz/512)
    const double fps = sr / hop;
    auto o = onsetEnvelope (x, sr, hop, 10);
    if (o.size() > 100)
    {
        const double period = estimatePeriod (o, fps);
        r.bpm = 60.0 * fps / period;
        const int N = 1 << 10;
        const auto bf = trackBeats (o, period);
        double onB = 0, onAll = 0;
        for (int b : bf) onB += o[(size_t) b];
        for (float v : o) onAll += v;
        if (! bf.empty() && onAll > 0)
            r.beatFit = (float) ((onB / bf.size()) / (onAll / o.size()));
        // calibrado: musicas reais 6,8-8,6; musicas fora de tempo 4,7-5,8
        r.tempoReliable = r.beatFit >= 6.3f;
        for (int b : bf)
            r.beats.push_back ((b * hop + N / 2) / sr);   // centro da janela
        if (r.beats.size() > 4)
        {   // BPM preciso (com casas decimais): reta que melhor passa por TODAS as batidas
            // (tempo = inicio + n * periodo). Cada batida tem erro de ~10 ms; com centenas delas o erro se cancela.
            std::vector<double> d;
            for (size_t i = 1; i < r.beats.size(); ++i) d.push_back (r.beats[i] - r.beats[i - 1]);
            auto dm = d;
            std::nth_element (dm.begin(), dm.begin() + (long) dm.size() / 2, dm.end());
            const double med = dm[dm.size() / 2];
            r.bpm = 60.0 / med;
            int regular = 0;
            for (double x : d) regular += std::abs (x / med - 1.0) < 0.25 ? 1 : 0;
            if (regular >= (int) d.size() * 9 / 10)   // sem batidas puladas/dobradas: usa a reta
            {
                const double n = (double) r.beats.size();
                double sx = 0, sy = 0, sxx = 0, sxy = 0;
                for (size_t i = 0; i < r.beats.size(); ++i)
                {
                    const double x = (double) i, y = r.beats[i];
                    sx += x; sy += y; sxx += x * x; sxy += x * y;
                }
                const double period = (n * sxy - sx * sy) / (n * sxx - sx * sx);
                if (period > 0.2 && period < 2.0) r.bpm = 60.0 / period;
            }
        }
    }
    detectKey (x, sr, r);
    return r;
}
} // namespace analysis
