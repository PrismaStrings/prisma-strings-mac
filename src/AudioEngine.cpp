#include "AudioEngine.h"
#include <cmath>
#include <algorithm>
#include <thread>
#include "I18n.h"

AudioEngine::AudioEngine()
{
    formats.registerBasicFormats();
    inRing.assign (32768, 0.0f);
    stWin.resize (kStL);
    for (int j = 0; j < kStL; ++j) stWin[(size_t) j] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) j / (float) kStL);
    stAccL.assign (kStL, 0.0f); stAccR.assign (kStL, 0.0f);
    stFifoL.assign (kStL / 2, 0.0f); stFifoR.assign (kStL / 2, 0.0f);
    stRef.assign (kStL / 2, 0.0f); stCand.assign (2 * kStSearch + kStL / 2, 0.0f);
}

// a trilha da gravacao acompanha o tamanho da musica; so encolhe se o pedaco que sobra estiver em silencio
// (abrir uma musica curta depois de uma longa nao deixa a tela achando que ela tem o tamanho da antiga)
void AudioEngine::fitTakeToBacking()
{
    const auto n = (size_t) backing.getNumSamples();
    if (take.size() < n) { take.resize (n, 0.0f); return; }
    if (std::all_of (take.begin() + (std::ptrdiff_t) n, take.end(), [] (float x) { return x == 0.0f; }))
        take.resize (n);
}

juce::int64 AudioEngine::getLengthSamples() const
{
    return juce::jmax (getContentLengthSamples(), freeLen.load());
}

juce::int64 AudioEngine::getContentLengthSamples() const
{
    return juce::jmax ((juce::int64) backing.getNumSamples(), (juce::int64) take.size());
}

void AudioEngine::startMetronomeOnly (double minutes)
{
    stop();
    pushUndo();                                   // a gravacao anterior volta com Desfazer
    {
        const juce::SpinLock::ScopedLockType sl (dataLock);
        stems.clear();
        backing.setSize (2, 0);
        take.clear();
        beats.clear();
    }
    tempoUnknown = false;
    metronomeOnly = true;
    freeLen = (juce::int64) (minutes * 60.0 * sr);
    pos = 0;
    ++backingVersion; ++takeVersion; ++stemsVersion;
}

bool AudioEngine::loadBacking (const juce::File& f, juce::String& err)
{
    std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (f));
    if (! r)
    {
        err = TRANS ("Nao consegui abrir esse arquivo de audio.");
        return false;
    }
    stop();
    juce::AudioBuffer<float> src (2, (int) r->lengthInSamples);
    r->read (&src, 0, (int) r->lengthInSamples, 0, true, r->numChannels > 1);
    if (r->numChannels == 1)
        src.copyFrom (1, 0, src, 0, 0, src.getNumSamples());

    juce::AudioBuffer<float> dst;
    if (std::abs (r->sampleRate - sr) < 1.0)
        dst = std::move (src);
    else
    {   // converte para a taxa do dispositivo
        const double ratio = r->sampleRate / sr;
        const int outLen = (int) std::ceil (src.getNumSamples() / ratio);
        dst.setSize (2, outLen);
        for (int c = 0; c < 2; ++c)
        {
            juce::LagrangeInterpolator interp;   // rapido (o sinc levava ~8,5 s por faixa)
            interp.process (ratio, src.getReadPointer (c), dst.getWritePointer (c), outLen);
        }
    }
    {
        const juce::SpinLock::ScopedLockType sl (dataLock);
        stems.clear();
        backing = std::move (dst);
        metronomeOnly = false; freeLen = 0;
        fitTakeToBacking();
    }
    backingName = f.getFileNameWithoutExtension();
    pos = 0;
    ++backingVersion; ++takeVersion; ++stemsVersion;
    return true;
}

bool AudioEngine::readResampled (const juce::File& f, double sr, juce::AudioBuffer<float>& dst, juce::String& err)
{
    juce::AudioFormatManager fm;   // um por thread (leitura em paralelo)
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (! r) { err = tr ("Nao consegui abrir: %1", f.getFileName()); return false; }
    juce::AudioBuffer<float> src (2, (int) r->lengthInSamples);
    r->read (&src, 0, (int) r->lengthInSamples, 0, true, r->numChannels > 1);
    if (r->numChannels == 1) src.copyFrom (1, 0, src, 0, 0, src.getNumSamples());
    if (std::abs (r->sampleRate - sr) < 1.0) { dst = std::move (src); return true; }
    const double ratio = r->sampleRate / sr;
    const int outLen = (int) std::ceil (src.getNumSamples() / ratio);
    dst.setSize (2, outLen);
    for (int c = 0; c < 2; ++c)
    {
        juce::LagrangeInterpolator interp;   // rapido (o sinc levava ~8,5 s por faixa)
        interp.process (ratio, src.getReadPointer (c), dst.getWritePointer (c), outLen);
    }
   
    return true;
}

AudioEngine::Prepared AudioEngine::prepare (const juce::File& f, double sr, std::function<void (int, int)> progress)
{
    Prepared P;
    if (! f.hasFileExtension ("prisma"))
    {   // musica unica
        if (progress) progress (0, 1);
        P.ok = readResampled (f, sr, P.mix, P.err);
        P.name = f.getFileNameWithoutExtension();
        if (progress) progress (1, 1);
        return P;
    }
    P.isSession = true;
    auto v = juce::JSON::parse (f);
    auto* faixas = v["faixas"].getArray();
    if (faixas == nullptr || faixas->isEmpty()) { P.err = TRANS ("Sessao vazia ou invalida."); return P; }
    const int n = faixas->size();
    P.stems.resize ((size_t) n);
    std::vector<juce::String> errs ((size_t) n);
    std::atomic<int> done { 0 };
    if (progress) progress (0, n);
    std::vector<std::thread> th;
    for (int i = 0; i < n; ++i)
        th.emplace_back ([&, i]
        {
            const auto& fx = faixas->getReference (i);
            juce::AudioBuffer<float> b;
            juce::String e;
            if (readResampled (f.getParentDirectory().getChildFile (fx["arquivo"].toString()), sr, b, e))
            {
                auto s = std::make_unique<StemData>();
                s->name = fx["nome"].toString();
                s->mute = (bool) fx["mudo"];
                s->len = b.getNumSamples();
                s->lr.resize ((size_t) s->len * 2);
                const float* L = b.getReadPointer (0);
                const float* R = b.getReadPointer (1);
                for (juce::int64 k = 0; k < s->len; ++k)
                {
                    s->lr[(size_t) k * 2]     = (juce::int16) juce::jlimit (-32767.0f, 32767.0f, L[k] * 32767.0f);
                    s->lr[(size_t) k * 2 + 1] = (juce::int16) juce::jlimit (-32767.0f, 32767.0f, R[k] * 32767.0f);
                }
                P.stems[(size_t) i] = std::move (s);
            }
            else errs[(size_t) i] = e;
            const int d = ++done;
            if (progress) progress (d, n);
        });
    for (auto& x : th) x.join();
    for (auto& e : errs) if (e.isNotEmpty()) { P.err = e; return P; }
    // mistura completa (para desenhar a onda geral e analisar) a partir das faixas
    juce::int64 len = 0;
    for (auto& s : P.stems) len = juce::jmax (len, s->len);
    P.mix.setSize (2, (int) len);
    P.mix.clear();
    for (auto& s : P.stems)
        for (int c = 0; c < 2; ++c)
        {
            float* d = P.mix.getWritePointer (c);
            for (juce::int64 k = 0; k < s->len; ++k) d[k] += s->lr[(size_t) k * 2 + (size_t) c] * (1.0f / 32767.0f);
        }
    P.name = v["nome"].toString().isNotEmpty() ? v["nome"].toString() : f.getFileNameWithoutExtension();
    P.ok = true;
    return P;
}

void AudioEngine::commit (Prepared&& P)
{
    stop();
    std::vector<std::unique_ptr<Stem>> ns;
    for (auto& d : P.stems)
    {
        auto s = std::make_unique<Stem>();
        s->name = d->name;
        s->lr = std::move (d->lr);
        s->len = d->len;
        s->mute = d->mute;
        ns.push_back (std::move (s));
    }
    {
        const juce::SpinLock::ScopedLockType sl (dataLock);
        stems = std::move (ns);
        backing = std::move (P.mix);
        metronomeOnly = false; freeLen = 0;
        fitTakeToBacking();
    }
    beats.clear();
    backingName = P.name;
    pos = 0;
    ++backingVersion; ++takeVersion; ++stemsVersion;
}

bool AudioEngine::loadSession (const juce::File& f, juce::String& err)
{
    auto P = prepare (f, sr, {});
    if (! P.ok) { err = P.err; return false; }
    commit (std::move (P));
    return true;
}

void AudioEngine::setPositionSeconds (double s)
{
    if (! playing)
        pos = (juce::int64) juce::jmax (0.0, s * sr);
}

void AudioEngine::play()
{
    if (playing) return;
    playing = true;
}

void AudioEngine::startRecording()
{
    if (playing) stop();
    const double beat = 60.0 / juce::jmax (30.0f, bpm.load()) * sr;
    const juce::int64 start = pos.load();
    recStart = start;
    recWritten = 0;
    // reserva espaco: ate o fim da musica + 10 minutos de folga (nada de alocar durante o audio)
    const size_t need = (size_t) juce::jmax ((juce::int64) (sr * 600), getLengthSamples() - start + (juce::int64) (sr * 60));
    if (recBuf.size() < need) recBuf.resize (need);
    std::fill (recBuf.begin(), recBuf.end(), 0.0f);
    pos = start - (juce::int64) (countInBeats.load() * beat);   // contagem antes: posicao negativa
    recording = true;
    playing = true;
}

void AudioEngine::stop()
{
    const bool wasRec = recording.exchange (false);
    playing = false;
    if (wasRec)
        finishRecording();
}

void AudioEngine::finishRecording()
{
    // o que entra na interface chega atrasado (latencia de entrada + saida): adianta a gravacao
    const juce::int64 L = latencySamples;
    const juce::int64 n = recWritten - L;
    if (n <= 0) return;
    pushUndo();
    {
        const juce::SpinLock::ScopedLockType sl (dataLock);
        const juce::int64 end = recStart + n;
        if ((juce::int64) take.size() < end)
            take.resize ((size_t) end, 0.0f);
        std::copy (recBuf.begin() + L, recBuf.begin() + L + n, take.begin() + recStart);
    }
    pos = recStart + n;
    ++takeVersion;
}

void AudioEngine::pushUndo()
{
    undoStack.push_back (take);
    if (undoStack.size() > 15)
        undoStack.erase (undoStack.begin());
}

bool AudioEngine::undo()
{
    if (playing || undoStack.empty()) return false;
    {
        const juce::SpinLock::ScopedLockType sl (dataLock);
        take = std::move (undoStack.back());
    }
    undoStack.pop_back();
    ++takeVersion;
    return true;
}

void AudioEngine::eraseRange (juce::int64 a, juce::int64 b)
{
    if (playing) return;
    a = juce::jlimit ((juce::int64) 0, (juce::int64) take.size(), a);
    b = juce::jlimit ((juce::int64) 0, (juce::int64) take.size(), b);
    if (b <= a) return;
    pushUndo();
    {
        const juce::SpinLock::ScopedLockType sl (dataLock);
        // apaga com micro-fades de 2 ms nas bordas para nao estalar
        const int fade = (int) juce::jmin ((juce::int64) (sr * 0.002), (b - a) / 2);
        for (int i = 0; i < fade; ++i)
        {
            const float g = 1.0f - (float) i / (float) fade;
            take[(size_t) (a + i)] *= g;
            take[(size_t) (b - 1 - i)] *= g;
        }
        std::fill (take.begin() + a + fade, take.begin() + b - fade, 0.0f);
    }
    ++takeVersion;
}

void AudioEngine::nudgeTake (int samples)
{
    if (playing || samples == 0 || take.empty()) return;
    pushUndo();
    {
        const juce::SpinLock::ScopedLockType sl (dataLock);
        std::vector<float> t (take.size(), 0.0f);
        for (size_t i = 0; i < take.size(); ++i)
        {
            const juce::int64 j = (juce::int64) i + samples;
            if (j >= 0 && j < (juce::int64) t.size()) t[(size_t) j] = take[i];
        }
        take = std::move (t);
    }
    ++takeVersion;
}

void AudioEngine::clearTake()
{
    if (playing) return;
    pushUndo();
    {
        const juce::SpinLock::ScopedLockType sl (dataLock);
        std::fill (take.begin(), take.end(), 0.0f);
    }
    ++takeVersion;
}

void AudioEngine::setBeats (std::vector<double> secs)
{
    std::vector<juce::int64> b;
    for (double s : secs) b.push_back ((juce::int64) (s * sr));
    const juce::SpinLock::ScopedLockType sl (dataLock);
    beats = std::move (b);
}

float AudioEngine::clickSample (juce::int64 p, double rate)
{
    if (tempoUnknown && p >= 0) return 0.0f;   // so a contagem (p < 0) continua
    if (! beats.empty() && p >= 0)
    {   // segue as batidas reais: distancia ate a ultima batida antes de p
        auto it = std::upper_bound (beats.begin(), beats.end(), p);
        if (it == beats.begin()) return 0.0f;
        const double t = (double) (p - *(it - 1)) / sr / rate;
        if (t > 0.04) return 0.0f;
        return (float) (0.5 * std::sin (2 * juce::MathConstants<double>::pi * 1500.0 * t) * std::exp (-t / 0.008));
    }
    // clique sintetizado: 1500 Hz nos tempos; contagem (posicao negativa) em 2500 Hz
    const double beat = 60.0 / juce::jmax (30.0f, bpm.load()) * sr;
    const double ph = std::fmod ((double) p, beat);
    const double t = (ph < 0 ? ph + beat : ph) / sr / rate;
    if (t > 0.04) return 0.0f;
    double f = p < 0 ? 2500.0 : 1500.0, amp = 0.5;
    const int bpb = beatsPerBar.load();
    if (p >= 0 && bpb > 1 && metronomeOnly.load() && ((juce::int64) std::floor ((double) p / beat)) % bpb == 0) { f = 2000.0; amp = 0.7; }   // 1o tempo do compasso
    return (float) (amp * std::sin (2 * juce::MathConstants<double>::pi * f * t) * std::exp (-t / 0.008));
}

void AudioEngine::audioDeviceAboutToStart (juce::AudioIODevice* d)
{
    sr = d->getCurrentSampleRate();
    blockSize = d->getCurrentBufferSizeSamples();
    latencySamples = d->getInputLatencyInSamples() + d->getOutputLatencyInSamples();
    mono.allocate ((size_t) juce::jmax (blockSize, 4096), true);
    tone.prepare (sr, juce::jmax (blockSize, 4096));
    latencyInfo = juce::String (d->getTypeName()) + " | " + juce::String (sr / 1000.0, 1) + " kHz | buffer "
                + juce::String (blockSize) + TRANS (" | latencia total ")
                + juce::String (1000.0 * (latencySamples + blockSize) / sr, 1) + " ms";
}

void AudioEngine::audioDeviceStopped() {}

// ---------- som da musica num ponto (para o esticador) ----------
void AudioEngine::srcStereo (juce::int64 p, float bg, float& l, float& r) const
{
    l = r = 0.0f;
    if (p < 0) return;
    if (! stems.empty())
    {
        for (auto& s : stems)
            if (! s->mute && p < s->len)
            {
                const float g = bg * s->gain.load() * (1.0f / 32767.0f);
                l += g * s->lr[(size_t) p * 2];
                r += g * s->lr[(size_t) p * 2 + 1];
            }
    }
    else if (p < backing.getNumSamples())
    {
        l = bg * backing.getSample (0, (int) p);
        r = bg * backing.getSample (1, (int) p);
    }
}

// ---------- mais devagar (ou mais rapido) sem mudar o tom: WSOLA ----------
// Pedacos de ~43 ms da musica sao sobrepostos com janela; cada pedaco e escolhido (dentro de +-8 ms)
// onde ele mais se parece com a continuacao do anterior, para nao "embolar" as notas.
void AudioEngine::stretchReset (double src)
{
    stSrc = src; stOutSrc = src;
    stFresh = true; stFifoCount = 0; stFifoRead = 0;
    std::fill (stAccL.begin(), stAccL.end(), 0.0f);
    std::fill (stAccR.begin(), stAccR.end(), 0.0f);
}

void AudioEngine::stretchFrame (float spd, float bg)
{
    constexpr int L = kStL, H = kStL / 2, S = kStSearch, C = kStL / 2;
    const juce::int64 target = (juce::int64) std::llround (stSrc);
    juce::int64 best = target;
    float l, r;
    if (! stFresh)
    {
        for (int j = 0; j < C; ++j) { srcStereo (stPrev + H + j, bg, l, r); stRef[(size_t) j] = l + r; }
        for (int k = 0; k < 2 * S + C; ++k) { srcStereo (target - S + k, bg, l, r); stCand[(size_t) k] = l + r; }
        double bestScore = -1e30;
        int bestD = S;
        for (int d = 0; d <= 2 * S; d += 2)
        {
            double xc = 0, e = 1e-9;
            for (int j = 0; j < C; j += 4)
            {
                const float c = stCand[(size_t) (d + j)];
                xc += stRef[(size_t) j] * c;
                e += c * c;
            }
            const double score = xc / std::sqrt (e);
            if (score > bestScore) { bestScore = score; bestD = d; }
        }
        best = target - S + bestD;
    }
    for (int j = 0; j < L; ++j)
    {
        srcStereo (best + j, bg, l, r);
        stAccL[(size_t) j] += stWin[(size_t) j] * l;
        stAccR[(size_t) j] += stWin[(size_t) j] * r;
    }
    std::copy (stAccL.begin(), stAccL.begin() + H, stFifoL.begin());
    std::copy (stAccR.begin(), stAccR.begin() + H, stFifoR.begin());
    std::copy (stAccL.begin() + H, stAccL.end(), stAccL.begin());
    std::copy (stAccR.begin() + H, stAccR.end(), stAccR.begin());
    std::fill (stAccL.begin() + (L - H), stAccL.end(), 0.0f);
    std::fill (stAccR.begin() + (L - H), stAccR.end(), 0.0f);
    stFifoCount = H; stFifoRead = 0;
    stPrev = best;
    stSrc += H * (double) spd;
    stFresh = false;
}

void AudioEngine::copyRecentInput (float* dst, int n) const
{
    const auto mask = (juce::int64) inRing.size() - 1;
    const juce::int64 end = inRingPos.load();
    for (int i = 0; i < n; ++i)
        dst[i] = inRing[(size_t) ((end - n + i) & mask)];
}

void AudioEngine::audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut,
                                                    int n, const juce::AudioIODeviceCallbackContext&)
{
    for (int c = 0; c < numOut; ++c)
        if (out[c]) juce::FloatVectorOperations::clear (out[c], n);
    if (n > 4096) return;

    const int ch = inputChannel.load();
    const float* inp = (ch < numIn && in[ch]) ? in[ch] : nullptr;
    float ip = 0;
    if (inp)
    {
        const auto mask = (juce::int64) inRing.size() - 1;
        juce::int64 w = inRingPos.load();
        for (int i = 0; i < n; ++i) { ip = juce::jmax (ip, std::abs (inp[i])); inRing[(size_t) (w++ & mask)] = inp[i]; }
        inRingPos = w;                                   // afinador
    }
    inputPeak = juce::jmax (ip, inputPeak.load() * 0.9f);

    const juce::SpinLock::ScopedTryLockType tl (dataLock);
    if (! tl.isLocked()) return;

    const bool isPlay = playing, isRec = recording;
    const float spd = isRec ? 1.0f : juce::jlimit (0.25f, 2.0f, speed.load());
    const bool stretching = isPlay && std::abs (spd - 1.0f) > 0.001f;
    const juce::int64 p0 = pos.load();
    // repetir trecho: ao passar do fim (B) volta para o comeco (A)
    const juce::int64 la = loopA.load(), lb = loopB.load();
    const bool looping = isPlay && ! isRec && loopOn.load() && lb - la > (juce::int64) (0.1 * sr) && p0 < lb;
    auto posAt = [&] (int i) -> juce::int64
    {
        const juce::int64 p = p0 + i;
        return (looping && p >= lb) ? la + (p - lb) : p;
    };
    float* m = mono.get();

    // sinal que passa pelo timbre: entrada ao vivo (gravando/monitorando) + gravacao (tocando, fora da gravacao)
    for (int i = 0; i < n; ++i)
    {
        float s = 0;
        if (inp && (isRec || monitorOn.load())) s += inp[i];
        if (isPlay && ! isRec && ! stretching)
        {
            const juce::int64 p = posAt (i);
            if (p >= 0 && p < (juce::int64) take.size()) s += take[(size_t) p];
        }
        m[i] = s;
    }

    if (isRec && inp)
        for (int i = 0; i < n; ++i)
            if (p0 + i >= recStart && recWritten < (juce::int64) recBuf.size())
                recBuf[(size_t) recWritten++] = inp[i];

    tone.process (m, n);

    const float bg = juce::Decibels::decibelsToGain (backingGainDb.load());
    const float cg = juce::Decibels::decibelsToGain (clickGainDb.load());
    const bool click = metronomeOn.load();
    const int cnt = countInBeats.load();

    if (stretching && (stExpect != p0 || ! stActive)) stretchReset ((double) p0);
    stActive = stretching;

    float op = 0;
    for (int i = 0; i < n; ++i)
    {
        float l = m[i], r = m[i];
        if (stretching)
        {
            if (looping && stOutSrc >= (double) lb) stretchReset ((double) la);
            if (stFifoRead >= stFifoCount) stretchFrame (spd, bg);
            l += stFifoL[(size_t) stFifoRead];
            r += stFifoR[(size_t) stFifoRead];
            ++stFifoRead;
            if (click)
            {
                const float c = cg * clickSample ((juce::int64) stOutSrc, spd);
                l += c; r += c;
            }
            stOutSrc += spd;
        }
        else if (isPlay)
        {
            const juce::int64 p = isRec ? p0 + i : posAt (i);
            float sl, sr2;
            srcStereo (p, bg, sl, sr2);
            l += sl; r += sr2;
            if (click || (isRec && cnt > 0 && p < recStart))
            {
                const float c = cg * clickSample (p < recStart && isRec ? p - recStart - 1 : p);
                l += c; r += c;
            }
        }
        // afinador: nota de referencia (entra e sai suave, sem estalo)
        {
            const float hz = refToneHz.load();
            if (hz > 0.0f) toneHzNow = hz;
            toneAmp += ((hz > 0.0f ? 0.25f : 0.0f) - toneAmp) * (float) (1.0 / (0.02 * sr));
            if (toneAmp > 1.0e-4f)
            {
                tonePhase += juce::MathConstants<double>::twoPi * toneHzNow / sr;
                if (tonePhase > juce::MathConstants<double>::twoPi) tonePhase -= juce::MathConstants<double>::twoPi;
                const float v = toneAmp * (float) (0.8 * std::sin (tonePhase) + 0.2 * std::sin (2.0 * tonePhase));
                l += v; r += v;
            }
        }
        if (numOut > 0 && out[0]) out[0][i] = l;
        if (numOut > 1 && out[1]) out[1][i] = r;
        op = juce::jmax (op, std::abs (l), std::abs (r));
    }
    outputPeak = juce::jmax (op, outputPeak.load() * 0.9f);

    if (isPlay)
    {
        const juce::int64 np = stretching ? (juce::int64) stOutSrc : (isRec ? p0 + n : posAt (n));
        pos = np;
        stExpect = np;
        if (! isRec && ! metronomeOnly.load() && np >= getLengthSamples() && getLengthSamples() > 0)
            playing = false;
    }
}
// ---------- exportacao ----------
static bool writeWav (const juce::File& f, const juce::AudioBuffer<float>& b, double sr, juce::String& err)
{
    f.deleteFile();
    std::unique_ptr<juce::FileOutputStream> os (f.createOutputStream());
    if (! os) { err = TRANS ("Nao consegui criar o arquivo."); return false; }
    juce::WavAudioFormat wav;
    auto opts = juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (b.getNumChannels()).withBitsPerSample (24);
    std::unique_ptr<juce::OutputStream> stream (os.release());
    auto w = wav.createWriterFor (stream, opts);
    if (! w) { err = TRANS ("Falha ao gravar WAV."); return false; }
    w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    return true;
}

// trecho [de, ate) dentro de [0, total); devolve falso se nao sobrar nada
static bool clampRange (juce::int64& de, juce::int64& ate, juce::int64 total)
{
    if (ate < 0 || ate > total) ate = total;
    de = juce::jlimit ((juce::int64) 0, total, de);
    return ate > de;
}

// entrada/saida suave quando o arquivo nao comeca/termina onde a musica comeca/termina
static void fadeEdges (juce::AudioBuffer<float>& b, double sr, bool fadeIn, bool fadeOut)
{
    const int n = juce::jmin (b.getNumSamples() / 2, (int) (sr * 0.010));
    if (n <= 1) return;
    for (int c = 0; c < b.getNumChannels(); ++c)
    {
        if (fadeIn)  b.applyGainRamp (c, 0, n, 0.0f, 1.0f);
        if (fadeOut) b.applyGainRamp (c, b.getNumSamples() - n, n, 1.0f, 0.0f);
    }
}

bool AudioEngine::exportDI (const juce::File& out, juce::String& err, juce::int64 de, juce::int64 ate)
{
    const auto total = (juce::int64) take.size();
    if (! clampRange (de, ate, total)) { err = TRANS ("Nada para exportar nesse trecho."); return false; }
    juce::AudioBuffer<float> b (1, (int) (ate - de));
    std::copy (take.begin() + (std::ptrdiff_t) de, take.begin() + (std::ptrdiff_t) ate, b.getWritePointer (0));
    fadeEdges (b, sr, de > 0, ate < total);
    return writeWav (out, b, sr, err);
}

bool AudioEngine::exportMix (const juce::File& out, ToneChain& t, juce::String& err, juce::int64 de, juce::int64 ate)
{
    const auto total = getContentLengthSamples();
    if (! clampRange (de, ate, total)) { err = TRANS ("Nada para exportar nesse trecho."); return false; }
    const int len = (int) (ate - de);
    juce::AudioBuffer<float> b (2, len);
    b.clear();
    const int blk = 512;
    t.prepare (sr, blk);
    std::vector<float> tmp (blk);
    auto takeAt = [this] (juce::int64 i) { return (size_t) i < take.size() ? take[(size_t) i] : 0.0f; };
    // o amp "esquenta" com o meio segundo antes do trecho (o som do inicio fica igual ao da musica inteira)
    for (juce::int64 s = juce::jmax ((juce::int64) 0, de - (juce::int64) (sr * 0.5)); s < de; s += blk)
    {
        const int k = (int) juce::jmin ((juce::int64) blk, de - s);
        for (int i = 0; i < k; ++i) tmp[(size_t) i] = takeAt (s + i);
        t.process (tmp.data(), k);
    }
    const float bg = juce::Decibels::decibelsToGain (backingGainDb.load());
    for (int s = 0; s < len; s += blk)
    {
        const int k = juce::jmin (blk, len - s);
        for (int i = 0; i < k; ++i) tmp[(size_t) i] = takeAt (de + s + i);
        t.process (tmp.data(), k);
        for (int i = 0; i < k; ++i)
        {
            const juce::int64 g = de + s + i;   // posicao na musica
            float l = tmp[(size_t) i], r = tmp[(size_t) i];
            if (! stems.empty())
            {
                for (auto& st : stems)
                    if (! st->mute && g < st->len)
                    {
                        const float gn = bg * st->gain.load() * (1.0f / 32767.0f);
                        l += gn * st->lr[(size_t) g * 2];
                        r += gn * st->lr[(size_t) g * 2 + 1];
                    }
            }
            else if (g < backing.getNumSamples())
            {
                l += bg * backing.getSample (0, (int) g);
                r += bg * backing.getSample (1, (int) g);
            }
            b.setSample (0, s + i, l);
            b.setSample (1, s + i, r);
        }
    }
    const float pk = b.getMagnitude (0, len);
    if (pk > 0.99f) b.applyGain (0.99f / pk);
    fadeEdges (b, sr, de > 0, ate < total);
    return writeWav (out, b, sr, err);
}
