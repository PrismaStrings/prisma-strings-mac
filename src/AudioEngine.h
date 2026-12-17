#pragma once
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "ToneChain.h"
#include <atomic>
#include <vector>

// Motor de audio: musica de fundo + uma faixa de gravacao (sinal limpo/DI) + timbre + metronomo.
struct StemData { juce::String name; std::vector<juce::int16> lr; juce::int64 len = 0; bool mute = false; };

class AudioEngine : public juce::AudioIODeviceCallback
{
public:
    AudioEngine();

    // ---- interface (thread da UI) ----
    bool loadBacking (const juce::File& f, juce::String& err);
    // Sessao do Separador (.prisma): varias faixas tocando juntas, cada uma com liga/desliga e volume
    bool loadSession (const juce::File& f, juce::String& err);   // sincrono (usa prepare + commit)
    struct Prepared
    {
        std::vector<std::unique_ptr<struct StemData>> stems;
        juce::AudioBuffer<float> mix;
        juce::String name, err;
        bool ok = false, isSession = false;
    };
    // pesado: pode rodar em qualquer thread; le as faixas em paralelo
    static Prepared prepare (const juce::File& f, double sampleRate, std::function<void (int done, int total)> progress);
    void commit (Prepared&& p);   // rapido: na thread da tela
    struct Stem
    {
        juce::String name;
        std::vector<juce::int16> lr;          // estereo intercalado, 16 bits (economiza memoria)
        juce::int64 len = 0;
        std::atomic<float> gain { 1.0f };
        std::atomic<bool> mute { false };
    };
    int getNumStems() const { return (int) stems.size(); }
    Stem& getStem (int i) { return *stems[(size_t) i]; }
    std::atomic<int> stemsVersion { 0 };
    void play();
    void stop();                       // para e, se estava gravando, finaliza a gravacao
    void startRecording();             // com contagem, se ligada
    bool isPlaying() const { return playing; }
    bool isRecording() const { return recording || demoRec; }
    double getPositionSeconds() const { return (double) pos.load() / sr; }
    void setPositionSeconds (double s);
    double getSampleRate() const { return sr; }
    juce::int64 getLengthSamples() const;          // inclui a "regua" do modo so metronomo
    juce::int64 getContentLengthSamples() const;   // so musica + gravacao (para exportar)

    // ---- so metronomo: sem musica, so o clique (BPM e compasso escolhidos) e a gravacao ----
    void startMetronomeOnly (double minutes);
    std::atomic<bool> metronomeOnly { false };
    std::atomic<juce::int64> freeLen { 0 };
    std::atomic<int> beatsPerBar { 0 };            // 0 = sem acento no 1o tempo

    // ---- estudo ----
    std::atomic<bool> loopOn { false };            // repetir o trecho A-B
    std::atomic<juce::int64> loopA { 0 }, loopB { 0 };
    std::atomic<float> speed { 1.0f };             // 1 = normal; 0,5 = metade (sem mudar o tom)
    void copyRecentInput (float* dst, int n) const;   // afinador
    std::atomic<float> refToneHz { 0.0f };           // afinador: toca a nota de referencia (0 = desligado)
    void prepareOffline() { mono.allocate (4096, true); tone.prepare (sr, 4096); }   // testes sem placa de som

    ToneChain& liveTone() { return tone; }

    // edicao (so com o transporte parado)
    void eraseRange (juce::int64 a, juce::int64 b);
    void nudgeTake (int samples);
    bool undo();
    void clearTake();

    // exportacao (offline, com outra copia da cadeia de timbre)
    // de/ate em amostras; ate < 0 = ate o fim. Trecho: entra e sai suave (10 ms) para nao estalar.
    bool exportMix (const juce::File& out, ToneChain& offlineTone, juce::String& err, juce::int64 de = 0, juce::int64 ate = -1);
    bool exportDI (const juce::File& out, juce::String& err, juce::int64 de = 0, juce::int64 ate = -1);

    // dados para desenhar
    const juce::AudioBuffer<float>& getBacking() const { return backing; }
    const std::vector<float>& getTake() const { return take; }
    juce::int64 getRecStart() const { return recStart; }
    std::atomic<int> takeVersion { 0 }, backingVersion { 0 };
    juce::String backingName, musicInfo;   // musicInfo: tom e escala detectados
    // marcacao (como o cursor do Reaper): o play comeca aqui e, ao parar, a musica volta para ca. So na thread da tela.
    double cursorSec = 0.0;

    // modo demonstracao (gera os GIFs do manual)
    std::atomic<bool> demoRec { false };
    void setTakeDemo (std::vector<float> t) { take = std::move (t); ++takeVersion; }
    void setPosDemo (juce::int64 p) { pos = p; }

    // batidas detectadas (Separador): o clique segue a musica de verdade
    void setBeats (std::vector<double> secs);
    bool hasBeats() const { return ! beats.empty(); }

    // opcoes
    std::atomic<bool> metronomeOn { true }, monitorOn { true };
    std::atomic<bool> tempoUnknown { false };
    // painel de progresso (carregando/analisando): fracao < 0 = escondido; 2 = barra animada (sem porcentagem)
    std::atomic<float> busyFraction { -1.0f };
    juce::String busyTitle, busyDetail;   // musica sem tempo fixo: metronomo nao clica
    std::atomic<int> countInBeats { 0 }, inputChannel { 0 };
    std::atomic<float> bpm { 120.0f }, backingGainDb { 0.0f }, clickGainDb { -6.0f };
    std::atomic<float> inputPeak { 0.0f }, outputPeak { 0.0f };
    juce::String latencyInfo;

    // juce::AudioIODeviceCallback
    void audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut,
                                           int numSamples, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice* d) override;
    void audioDeviceStopped() override;

private:
    void finishRecording();
    void fitTakeToBacking();   // chamar com dataLock
    void pushUndo();
    float clickSample (juce::int64 p, double rate = 1.0);
    void srcStereo (juce::int64 p, float bg, float& l, float& r) const;
    // esticador (mais devagar sem mudar o tom)
    static constexpr int kStL = 1536, kStSearch = 512;
    void stretchReset (double src);
    void stretchFrame (float spd, float bg);
    std::vector<float> stWin, stAccL, stAccR, stFifoL, stFifoR, stRef, stCand;
    int stFifoCount = 0, stFifoRead = 0;
    double stSrc = 0, stOutSrc = 0;
    juce::int64 stPrev = 0, stExpect = -1;
    bool stFresh = true, stActive = false;
    // afinador: ultimas amostras da entrada
    std::vector<float> inRing;
    std::atomic<juce::int64> inRingPos { 0 };

    double sr = 48000;
    int blockSize = 512, latencySamples = 0;
    juce::AudioBuffer<float> backing;        // musica, ja na taxa do dispositivo
    std::vector<float> take;                 // gravacao limpa (DI), alinhada com a musica
    std::vector<float> recBuf;               // buffer da gravacao em andamento
    std::vector<std::vector<float>> undoStack;
    std::vector<juce::int64> beats;   // em amostras
    std::vector<std::unique_ptr<Stem>> stems;
    static bool readResampled (const juce::File& f, double sr, juce::AudioBuffer<float>& out, juce::String& err);
    juce::HeapBlock<float> mono;

    std::atomic<bool> playing { false }, recording { false };
    std::atomic<juce::int64> pos { 0 };
    juce::int64 recStart = 0, recWritten = 0;
    double tonePhase = 0.0, toneHzNow = 440.0;   // nota de referencia do afinador (so na thread de audio)
    float toneAmp = 0.0f;
    ToneChain tone;
    juce::AudioFormatManager formats;
    juce::SpinLock dataLock;
};
