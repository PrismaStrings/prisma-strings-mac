#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "AudioEngine.h"
#include "WaveformView.h"
#include "Guide.h"
#include "Analysis.h"
#include "Palette.h"
#include "NeonLook.h"
#include "FretboardView.h"
#include "SeparatorPanel.h"
#include "MedleyPanel.h"
#include "ExportPanel.h"
#include "TunerView.h"
#include "AboutView.h"
#include "Update.h"

class MainComponent : public juce::Component, private juce::Timer
{
public:
    explicit MainComponent (bool demo = false);
    void startDemo (const juce::File& outDir, std::function<void()> onFinished);
    ~MainComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    void timerCallback() override;
    void setupTooltips();
    void updateGuide();
    // modo demonstracao
    void snap (int times = 1);
    void runDemoStep();
    void openMusic();
    void openAudioSettings();
    void loadNAM();
    void loadIR();
    void loadNAMFile (const juce::File&);
    void loadIRFile (const juce::File&);
    void pushTone();
    void resetTone();
    void exportMix();
    void exportDI();
    void autosaveDI();
    void saveSettings();
    void updateButtons();
    juce::File appFolder (const juce::String& sub) const;

    juce::AudioDeviceManager devices;
    AudioEngine engine;
    juce::ApplicationProperties props;
    std::unique_ptr<juce::FileChooser> chooser;

    WaveformView wave { engine };

    // ---- braco + tablatura (estilo Guitar Pro) ----
    FretboardView fret { engine };
    SeparatorPanel sepPanel;   // Baixar / Separar, dentro do Prisma
    MedleyPanel medley;        // trechos de varias musicas numa so
    ExportPanel exportPanel { engine };   // exportar inteira ou so um trecho, WAV ou MP3
    void runExport (ExportPanel::Mode m, juce::int64 de, juce::int64 ate, bool mp3);
    void markInOut (bool inicio);   // teclas I e O: inicio/fim do trecho onde a musica esta
    juce::TextButton btnMedley { TRANS ("Medley") };
    juce::TextButton btnMetroOnly { TRANS ("So metronomo") };   // tocar/gravar so com o clique, sem musica
    // estudo: afinador, repetir trecho e velocidade
    TunerView tuner { engine };
    juce::TextButton btnTuner { TRANS ("Afinador") }, btnLoop { TRANS ("Repetir trecho") };
    juce::ComboBox cmbSpeed;
    // timbres: os de fabrica (licenca livre) e links para baixar mais; tela Sobre com os creditos
    juce::TextButton btnMoreTones { TRANS ("Mais timbres...") };
    juce::TextButton btnDonate { TRANS ("Doar") };   // abre o Pix (so aparece se houver chave)
    DonateView donate;
    void showDonate();
    // aviso de versao nova (pergunta ao GitHub ao abrir; ver Update.h)
    UpdateBanner updBanner;
    update::Checker updChecker;
    void startUpdateCheck();
    void showUpdate (const update::Info&);
    void placeUpdateBanner();
    juce::TextButton btnLang;   // idioma (PT, EN, ES...)
    void languageMenu();
    AboutView about;
    void installFactoryTones();
    void moreTonesMenu();
    void showAbout();
    void mouseDown (const juce::MouseEvent&) override;
    void askMetronomeOnly();
    void startMetronomeOnly (double bpm, int beatsPerBar, int countIn);
    juce::TextButton btnTab { TRANS ("Braco / Tab") };
    juce::File currentMusic;
    std::atomic<bool> tabBusy { false };
    void loadTabFor (const juce::File& music);
    void generateTab();
    static juce::File songFolder (const juce::File& music);
    static juce::File findBassStem (const juce::File& music);
    static juce::File findStem (const juce::File& music, const juce::String& keyword);
    static juce::File stemFor (const juce::File& music, const TabInstrument& ins);
    static juce::File tabScript();
    static juce::File pythonExe();

    juce::TextButton btnMusic { TRANS ("Abrir musica...") }, btnAudio { TRANS ("Configurar audio") },
        btnHome { "|<" }, btnPlay { TRANS ("Tocar") }, btnRec { TRANS ("Gravar") },
        btnErase { TRANS ("Apagar trecho") }, btnUndo { TRANS ("Desfazer") }, btnLeft { "< 1 ms" }, btnRight { "1 ms >" },
        btnClear { TRANS ("Limpar gravacao") }, btnExport { TRANS ("Exportar mix...") }, btnExportDI { TRANS ("Salvar som limpo...") },
        btnFit { TRANS ("Ver tudo") }, btnSep { TRANS ("Baixar / Separar...") }, btnNAM { TRANS ("Amp (NAM)...") }, btnIR { TRANS ("Caixa (IR)...") }, btnResetTone { TRANS ("Voltar ao inicio") };
    juce::ToggleButton tglMetro { TRANS ("Metronomo") }, tglMonitor { TRANS ("Ouvir meu instrumento") }, tglNAM { TRANS ("Amp") }, tglIR { TRANS ("Caixa") };
    juce::Slider sldBpm, sldBacking;
    juce::ComboBox cmbInput, cmbNoise;
    juce::Slider sldCount;
    juce::Label lblBpm, lblCount, lblInput, lblBacking, lblStatus, lblTime, lblNAM, lblIR, lblKey;

    struct Knob { juce::Slider s; juce::Label l; };
    Knob kGanho, kGraves, kMedios, kAgudos, kBrilho, kVolume;
    Knob* knobs[6] = { &kGanho, &kGraves, &kMedios, &kAgudos, &kBrilho, &kVolume };

    juce::Rectangle<int> logoArea, meterArea;
    juce::Image logo;
    juce::String warning;
    bool wasRecording = false, wasPlaying = false;

    juce::TooltipWindow tooltips { this, 500 };
    juce::TextButton btnGuide { TRANS ("Guia") }, btnClick { TRANS ("Metronomo") }, btnBpmDown { "-" }, btnBpmUp { "+" };
    juce::Slider sldClick;
    GuidePanel guide;
    bool sawSignal = false, demoMode = false;

    juce::File demoDir;
    std::unique_ptr<juce::FileOutputStream> demoLog;
    std::vector<std::function<int()>> demoSteps;   // cada passo devolve quantos ms esperar
    size_t demoIdx = 0;
    int demoFrame = 0;
    juce::String demoScene, demoCaption;
    juce::Component* demoTarget = nullptr;
    juce::Rectangle<int> demoTargetRect;
    std::function<void()> demoFinished;
    std::vector<float> demoFull;
    void loadBeatsFor (const juce::File& music);
public:
    void openFile (const juce::File& f);
    bool isBusy() const { return loading || analysing || tabBusy || medley.isWorking(); }
    void testGenerateTab() { generateTab(); }
    void testMerge (int a, int b) { if (b < 0) unmergeStem (a); else mergeStems (a, b); }
    void testBuildMedley() { medley.build(); }
    void testStudy() { const double sr = engine.getSampleRate(); wave.setSelection ((juce::int64) (31 * sr), (juce::int64) (46 * sr));
                       btnLoop.setToggleState (true, juce::sendNotificationSync); cmbSpeed.setSelectedId (75, juce::sendNotificationSync); }
    void testShowTuner() { btnTuner.setToggleState (true, juce::sendNotificationSync); }
    void testShowAbout() { installFactoryTones(); showAbout(); }
    void testShowDonate() { showDonate(); }
    // teste da exportacao de trecho: marca o trecho, abre a janela e grava o arquivo (WAV e, se pedir, MP3)
    void testExport (double de, double ate, const juce::File& out, bool mp3, bool di);
    void testShowUpdate (const juce::String& v) { showUpdate ({ v, update::kPage }); }   // a foto "sobre" tambem testa a copia dos timbres de fabrica
    void testMetronomeOnly (double bpm, int bpb) { startMetronomeOnly (bpm, bpb, 4); }
    // teste: grava num WAV "segs" segundos tocando a partir de "from" na velocidade "spd" (com repeticao opcional a-b)
    void testRender (float spd, double from, double segs, const juce::File& out, double la = 0, double lb = 0)
    {
        devices.closeAudioDevice();
        engine.prepareOffline();
        const double sr = engine.getSampleRate();
        engine.speed = spd; engine.metronomeOn = false; engine.monitorOn = false;
        if (lb > la) { engine.loopA = (juce::int64) (la * sr); engine.loopB = (juce::int64) (lb * sr); engine.loopOn = true; }
        engine.setPositionSeconds (from); engine.play();
        const int blk = 480, total = (int) (segs * sr);
        juce::AudioBuffer<float> o (2, total), tmp (2, blk);
        for (int done = 0; done < total; done += blk)
        {
            float* outs[2] = { tmp.getWritePointer (0), tmp.getWritePointer (1) };
            engine.audioDeviceIOCallbackWithContext (nullptr, 0, outs, 2, blk, {});
            const int k = juce::jmin (blk, total - done);
            o.copyFrom (0, done, tmp, 0, 0, k); o.copyFrom (1, done, tmp, 1, 0, k);
        }
        engine.stop();
        out.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> os (out.createOutputStream().release());
        if (auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (16)))
            w->writeFromAudioSampleBuffer (o, 0, total);
    }
    // teste da nota do afinador: grava 2 s da saida (musica parada) com a nota ligada
    void testTone (float hz, const juce::File& out)
    {
        devices.closeAudioDevice();
        engine.prepareOffline();
        engine.metronomeOn = false; engine.monitorOn = false;
        engine.refToneHz = hz;
        const double sr = engine.getSampleRate();
        const int blk = 480, total = (int) (2.0 * sr);
        juce::AudioBuffer<float> o (1, total), tmp (2, blk);
        for (int done = 0; done < total; done += blk)
        {
            float* outs[2] = { tmp.getWritePointer (0), tmp.getWritePointer (1) };
            engine.audioDeviceIOCallbackWithContext (nullptr, 0, outs, 2, blk, {});
            o.copyFrom (0, done, tmp, 0, 0, juce::jmin (blk, total - done));
        }
        engine.refToneHz = 0.0f;
        out.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> os (out.createOutputStream().release());
        if (auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (1).withBitsPerSample (24)))
            w->writeFromAudioSampleBuffer (o, 0, total);
    }
    void testShowMedley() { medley.setBounds (getLocalBounds()); medley.show(); }
    void testAddMedley (double a, double b) { if (wave.onAddToMedley) wave.onAddToMedley (a, b); }
    void testShowSeparator() { sepPanel.setBounds (getLocalBounds()); sepPanel.show(); }
    void testMaster (double db) { sldBacking.setValue (db, juce::sendNotificationSync); }
    void testStemVol (int i, double v) { if (i < (int) stemUI.size()) stemUI[(size_t) i]->vol.setValue (v, juce::sendNotificationSync); }
    juce::String testVolumes() const
    {
        juce::String s = "geral " + juce::String (masterDb, 1) + " dB | metronomo " + juce::String (sldClick.getValue(), 1) + " dB";
        for (int i = 0; i < (int) stemUI.size(); ++i)
            s << " | " << stemUI[(size_t) i]->on.getButtonText() << " " << juce::String (juce::Decibels::gainToDecibels ((float) stemUI[(size_t) i]->vol.getValue()), 1) << " dB";
        return s;
    }
    void testShowTab (int instrument) { btnTab.setToggleState (true, juce::dontSendNotification); fret.setVisible (true);
                                        fret.setInstrument (instrument); loadTabFor (currentMusic); resized(); }
    void testSeek (double s) { engine.setPositionSeconds (s); fret.repaint(); }
    void snapshotTo (const juce::File& png);
    static juce::Image findLogo();
    static juce::Image findImage (const juce::String& name);
    void applyNeonStyle();
    NeonLook neon;
private:
    void rebuildStemStrip();
    struct RightClickButton : juce::TextButton
    {
        std::function<void()> onRightClick;
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu()) { if (onRightClick) onRightClick(); return; }
            juce::TextButton::mouseDown (e);
        }
        void mouseUp (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu()) juce::TextButton::mouseUp (e); }
    };
    struct StemUI { RightClickButton on; juce::Slider vol; juce::Label db; float personal = 1.0f; };
    juce::Label lblClickDb;          // decibeis em cima de cada barrinha, igual o Reaper
    void refreshDbLabels();
    static void styleDbLabel (juce::Label&);
    // juntar instrumentos que o separador confundiu (ex.: guitarra que caiu no piano)
    void stemMenu (int i);
    void mergeStems (int a, int b);
    void unmergeStem (int a);
    void renameStem (int i);
    void rewriteSession (std::function<juce::String (juce::Array<juce::var>& faixas, const juce::File& dir)> change,
                         const juce::String& title);
    double reopenCursor = -1.0;   // personal: volume proprio, sem o geral
    double masterDb = 0.0, clickPersonalDb = -6.0;
    void applyMaster();
    // ---- timbres favoritos ----
    struct FavButton : juce::TextButton
    {
        std::function<void()> onRightClick;
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu()) { if (onRightClick) onRightClick(); return; }
            juce::TextButton::mouseDown (e);
        }
    };
    FavButton fav[6];
    int activeFav = -1;
    void favClicked (int i);
    void favMenu (int i);
    void saveFav (int i, const juce::String& name);
    void loadFav (int i);
    void refreshFavs();
    juce::String favKey (int i) const { return "fav" + juce::String (i); }
    std::vector<std::unique_ptr<StemUI>> stemUI;
    int seenStems = -1;
    void analyseMusic();
    void applyAnalysis (const analysis::Result&);
    std::shared_ptr<std::atomic<bool>> analysisAlive = std::make_shared<std::atomic<bool>> (true);
    int analysisGen = 0;
    std::atomic<bool> loading { false }, analysing { false };
    int loadGen = 0;
};
