#include "MainComponent.h"
#include "Paths.h"
#include "BinaryData.h"
#include "I18n.h"

static const juce::Colour kBg (0xff0d0b16), kPanel (0xff18152a), kAccent (0xffff9100), kText (0xffffffff);

juce::File MainComponent::appFolder (const juce::String& sub) const
{
    auto f = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Prisma Strings").getChildFile (sub);
    f.createDirectory();
    return f;
}

MainComponent::MainComponent (bool demo) : demoMode (demo)
{
    juce::PropertiesFile::Options o;
    o.applicationName = demo ? "PrismaStringsDemo" : "PrismaStrings";
    o.filenameSuffix = ".settings";
    o.folderName = "Prisma Strings";
    o.osxLibrarySubFolder = "Application Support";
    props.setStorageParameters (o);
    auto* s = props.getUserSettings();

    // audio: 48 kHz (taxa dos modelos NAM), buffer pequeno
    std::unique_ptr<juce::XmlElement> saved (s->getXmlValue ("audio"));
    juce::AudioDeviceManager::AudioDeviceSetup pref;
    pref.sampleRate = 48000;
    pref.bufferSize = 128;
    if (! demoMode)
    {
        devices.initialise (2, 2, saved.get(), true, {}, saved ? nullptr : &pref);
        // sem configuracao salva (ou ainda no audio comum do Windows): prefere ASIO, como o Reaper
        if (devices.getCurrentAudioDeviceType() != "ASIO")
            for (auto* type : devices.getAvailableDeviceTypes())
                if (type->getTypeName() == "ASIO")
                {
                    type->scanForDevices();
                    auto names = type->getDeviceNames();
                    if (names.isEmpty()) break;
                    juce::String pick = names[0];
                    for (auto& n : names) if (n.containsIgnoreCase ("Focusrite") || n.containsIgnoreCase ("Scarlett")) pick = n;
                    devices.setCurrentAudioDeviceType ("ASIO", true);
                    auto setup = devices.getAudioDeviceSetup();
                    setup.outputDeviceName = setup.inputDeviceName = pick;
                    setup.sampleRate = 48000;
                    setup.bufferSize = 128;
                    setup.useDefaultInputChannels = setup.useDefaultOutputChannels = true;
                    devices.setAudioDeviceSetup (setup, true);
                    break;
                }
        devices.addAudioCallback (&engine);
    }

    for (auto* c : { &btnMusic, &btnAudio, &btnHome, &btnPlay, &btnRec, &btnErase, &btnUndo, &btnLeft, &btnRight,
                     &btnClear, &btnExport, &btnExportDI, &btnFit, &btnNAM, &btnIR, &btnResetTone, &btnGuide, &btnSep })
        addAndMakeVisible (c);
    for (auto* c : { &tglMetro, &tglMonitor, &tglNAM, &tglIR }) addAndMakeVisible (c);
    addAndMakeVisible (wave);
    addChildComponent (fret);
    addAndMakeVisible (btnTab);
    btnTab.setClickingTogglesState (true);
    btnTab.setColour (juce::TextButton::buttonOnColourId, palette::forInstrument ("baixo"));
    btnTab.setColour (juce::TextButton::textColourOnId, juce::Colours::black);
    btnTab.getProperties().set ("glow", (juce::int64) palette::forInstrument ("baixo").getARGB());
    // a tablatura e uma ferramenta extra: comeca escondida, abre pelo botao
    btnTab.setToggleState (props.getUserSettings()->getBoolValue ("tabVisible", false), juce::dontSendNotification);
    fret.setInstrument (findTabInstrument (props.getUserSettings()->getValue ("tabInstrumento", "baixo 4 cordas")));
    fret.onInstrumentChanged = [this] (int i)
    {
        props.getUserSettings()->setValue ("tabInstrumento", juce::String (tabInstruments()[(size_t) i].arquivo));
        loadTabFor (currentMusic);
    };
    fret.setVisible (btnTab.getToggleState());
    btnTab.onClick = [this]
    {
        fret.setVisible (btnTab.getToggleState());
        props.getUserSettings()->setValue ("tabVisible", btnTab.getToggleState());
        resized();
        // primeira vez: pergunta qual instrumento a pessoa toca
        if (btnTab.getToggleState() && ! props.getUserSettings()->containsKey ("tabInstrumento"))
            fret.pickInstrument();
    };
    btnTab.setTooltip (TRANS ("Mostra o braco do instrumento e a tablatura: cada nota acende no lugar certo enquanto a musica toca."));
    fret.onGenerate = [this] { generateTab(); };
    fret.onClose = [this]
    {
        btnTab.setToggleState (false, juce::dontSendNotification);
        fret.setVisible (false);
        props.getUserSettings()->setValue ("tabVisible", false);
        resized();
    };

    btnRec.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff8a2525));
    btnPlay.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2f5d3a));
    btnMusic.setColour (juce::TextButton::buttonColourId, kAccent.darker (0.3f));

    btnMusic.onClick = [this] { openMusic(); };
    btnAudio.onClick = [this] { openAudioSettings(); };
    // marcacao estilo Reaper: o play sai da marcacao e, ao parar, volta para ela (sem marcacao = inicio)
    btnHome.onClick = [this] { engine.cursorSec = 0.0; if (! engine.isPlaying()) engine.setPositionSeconds (0); };
    btnPlay.onClick = [this]
    {
        if (engine.isPlaying()) { engine.stop(); engine.setPositionSeconds (engine.cursorSec); }
        else
        {
            if (engine.loopOn)   // repetindo: comeca no trecho (a nao ser que a marcacao ja esteja dentro dele)
            {
                const auto c = (juce::int64) (engine.cursorSec * engine.getSampleRate());
                if (c < engine.loopA.load() || c >= engine.loopB.load()) engine.cursorSec = (double) engine.loopA.load() / engine.getSampleRate();
            }
            engine.setPositionSeconds (engine.cursorSec); engine.play();
        }
        updateButtons();
    };
    btnRec.onClick = [this]
    {
        if (engine.isRecording()) { engine.stop(); engine.setPositionSeconds (engine.cursorSec); }
        else { engine.setPositionSeconds (engine.cursorSec); engine.startRecording(); }
        updateButtons();
    };
    btnErase.onClick = [this] { if (wave.hasSelection()) { engine.eraseRange (wave.selStart(), wave.selEnd()); wave.clearSelection(); } };
    btnUndo.onClick = [this] { engine.undo(); };
    const int ms = (int) (engine.getSampleRate() / 1000.0);
    btnLeft.onClick = [this] { engine.nudgeTake (-(int) (engine.getSampleRate() / 1000.0)); };
    btnRight.onClick = [this] { engine.nudgeTake ((int) (engine.getSampleRate() / 1000.0)); };
    juce::ignoreUnused (ms);
    btnClear.onClick = [this] { engine.clearTake(); };
    btnExport.onClick = [this] { exportMix(); };
    addChildComponent (exportPanel);
    exportPanel.onRangeChanged = [this] (juce::int64 a, juce::int64 b) { wave.setSelection (a, b); };
    exportPanel.onExport = [this] (ExportPanel::Mode m, juce::int64 de, juce::int64 ate, bool mp3) { runExport (m, de, ate, mp3); };
    btnExportDI.onClick = [this] { exportDI(); };
    btnFit.onClick = [this] { wave.zoomToFit(); };
    btnNAM.onClick = [this] { loadNAM(); };
    btnIR.onClick = [this] { loadIR(); };
    btnResetTone.onClick = [this] { resetTone(); };
    addAndMakeVisible (btnLang);
    btnLang.setButtonText (i18n::current().toUpperCase() + juce::String::fromUTF8 (" \xe2\x96\xbc"));
    btnLang.setTooltip (TRANS ("Idioma do programa") + " / Language");
    btnLang.onClick = [this] { languageMenu(); };
    addAndMakeVisible (btnMoreTones);
    btnMoreTones.onClick = [this] { moreTonesMenu(); };
    btnMoreTones.setTooltip (TRANS ("Abrir a pasta dos seus timbres ou baixar mais amps e caixas gratis nos sites dos criadores."));
    addChildComponent (about);
    addChildComponent (donate);
    if (pix::enabled())
    {
        addAndMakeVisible (btnDonate);
        btnDonate.setTooltip (TRANS ("O Prisma e gratis. Quer apoiar? Pix aqui."));
        btnDonate.onClick = [this] { showDonate(); };
    }
    addChildComponent (updBanner);
    updBanner.onLater = [this] (const juce::String& v)
    {
        // "Depois": nao mostra de novo essa mesma versao por 3 dias
        props.getUserSettings()->setValue ("updAdiada", v);
        props.getUserSettings()->setValue ("updAdiadaEm", juce::Time::getCurrentTime().toMilliseconds());
    };
    if (! demoMode) startUpdateCheck();
    btnGuide.onClick = [this] { guide.setVisible (! guide.isVisible()); guide.toFront (false); };
    // Baixar / Separar abre um cartao no meio da janela (nao e mais outro programa)
    addChildComponent (sepPanel);
    sepPanel.onOpenInPrisma = [this] (const juce::File& f) { openFile (f); };
    btnSep.onClick = [this] { sepPanel.setBounds (getLocalBounds()); sepPanel.show(); };
    // Medley: trechos de varias musicas -> uma sessao nova
    addChildComponent (medley);
    addAndMakeVisible (btnMedley);
    medley.setStorage (props.getUserSettings());
    medley.onOpenInPrisma = [this] (const juce::File& f) { openFile (f); };
    medley.onListChanged = [this]
    {
        btnMedley.setButtonText (medley.numItems() > 0 ? "Medley (" + juce::String (medley.numItems()) + ")" : juce::String (TRANS ("Medley")));
    };
    medley.onListChanged();
    btnMedley.onClick = [this] { medley.setBounds (getLocalBounds()); medley.show(); };
    addAndMakeVisible (btnMetroOnly);
    btnMetroOnly.onClick = [this] { askMetronomeOnly(); };
    // ---- afinador ----
    addChildComponent (tuner);
    tuner.setStorage (props.getUserSettings());
    tuner.onClose = [this] { btnTuner.setToggleState (false, juce::dontSendNotification); };
    addAndMakeVisible (btnTuner);
    btnTuner.setClickingTogglesState (true);
    btnTuner.onClick = [this] { tuner.setVisible (btnTuner.getToggleState()); if (tuner.isVisible()) tuner.toFront (false); };
    btnTuner.setTooltip (TRANS ("Afinador: toque uma corda solta e veja a nota e quanto falta (usa a mesma entrada da gravacao)."));
    // ---- repetir trecho ----
    addAndMakeVisible (btnLoop);
    btnLoop.setClickingTogglesState (true);
    btnLoop.onClick = [this]
    {
        if (btnLoop.getToggleState() && ! wave.hasSelection())
        {
            btnLoop.setToggleState (false, juce::dontSendNotification);
            lblStatus.setText (TRANS ("Para repetir: arraste na onda para escolher o trecho e clique de novo em Repetir trecho."), juce::dontSendNotification);
            return;
        }
        engine.loopOn = btnLoop.getToggleState();
        if (engine.loopOn)
        {
            engine.loopA = wave.selStart(); engine.loopB = wave.selEnd();
            engine.cursorSec = (double) wave.selStart() / engine.getSampleRate();
            if (! engine.isPlaying()) engine.setPositionSeconds (engine.cursorSec);
            lblStatus.setText (TRANS ("Repetindo o trecho selecionado. Aperte Tocar (ou espaco). Para sair, clique de novo em Repetir trecho."), juce::dontSendNotification);
        }
    };
    btnLoop.setTooltip (TRANS ("Repete sem parar o trecho selecionado (arraste na onda para escolher). Otimo para estudar uma parte dificil."));
    // ---- velocidade ----
    addAndMakeVisible (cmbSpeed);
    for (int p : { 50, 60, 70, 75, 80, 85, 90, 95, 100, 110, 125 })
        cmbSpeed.addItem (tr ("Velocidade %1%", juce::String (p)), p);
    cmbSpeed.setSelectedId (100, juce::dontSendNotification);
    cmbSpeed.onChange = [this]
    {
        engine.speed = (float) cmbSpeed.getSelectedId() / 100.0f;
        if (cmbSpeed.getSelectedId() != 100)
            lblStatus.setText (tr ("Tocando a %1% sem mudar o tom. Para gravar, a musica volta sozinha para a velocidade normal.", juce::String (cmbSpeed.getSelectedId())),
                               juce::dontSendNotification);
    };
    cmbSpeed.setTooltip (TRANS ("Toca a musica mais devagar (ou mais rapido) sem mudar o tom, para estudar. A gravacao e sempre na velocidade normal."));
    btnMetroOnly.setTooltip (TRANS ("Tocar ou gravar so com o metronomo, sem musica: escolha o BPM, o compasso e a contagem e clique em Adicionar."));
    btnMedley.setTooltip (TRANS ("Medley: junte trechos de varias musicas numa so. Arraste na onda para escolher o trecho e use o botao direito > Adicionar este trecho ao medley."));
    wave.onAddToMedley = [this] (double a, double b)
    {
        if (! currentMusic.hasFileExtension ("prisma"))
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, TRANS ("Medley"),
                TRANS ("Para entrar no medley a musica precisa estar separada (botao Baixar / Separar). Assim o medley tambem fica com cada instrumento separado."));
            return;
        }
        medley.addItem (currentMusic, engine.backingName, a, b);
        wave.clearSelection();
        lblStatus.setText (tr ("Trecho adicionado ao medley (%1 trechos). Clique em Medley para ver a lista.", juce::String (medley.numItems())),
                           juce::dontSendNotification);
    };
    addChildComponent (guide);
    guide.onClose = [this] { props.getUserSettings()->setValue ("guideSeen", true); };
    if (! demoMode && ! props.getUserSettings()->getBoolValue ("guideSeen", false)) guide.setVisible (true);
    setupTooltips();

    tglMetro.setToggleState (props.getUserSettings()->getBoolValue ("metro", true), juce::dontSendNotification);
    engine.metronomeOn = tglMetro.getToggleState();
    tglMetro.onClick = [this] { engine.metronomeOn = tglMetro.getToggleState(); props.getUserSettings()->setValue ("metro", tglMetro.getToggleState());
                                btnClick.setToggleState (tglMetro.getToggleState(), juce::dontSendNotification); };
    tglMonitor.setToggleState (true, juce::dontSendNotification);
    tglMonitor.onClick = [this] { engine.monitorOn = tglMonitor.getToggleState(); };
    tglNAM.setToggleState (true, juce::dontSendNotification);
    tglIR.setToggleState (true, juce::dontSendNotification);
    tglNAM.onClick = tglIR.onClick = [this] { pushTone(); };

    auto label = [this] (juce::Label& l, const juce::String& t)
    {
        l.setText (t, juce::dontSendNotification);
        l.setColour (juce::Label::textColourId, kText.withAlpha (0.8f));
        addAndMakeVisible (l);
    };
    label (lblBpm, "BPM"); label (lblCount, TRANS ("Contagem (bips)")); label (lblInput, TRANS ("Entrada")); label (lblBacking, TRANS ("Volume musica"));
    label (lblStatus, ""); label (lblTime, "0:00.000"); label (lblNAM, TRANS ("nenhum amp")); label (lblKey, ""); label (lblIR, TRANS ("nenhuma caixa"));
    lblTime.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    lblTime.setColour (juce::Label::textColourId, kAccent);
    lblStatus.setFont (juce::FontOptions (12.0f));
    lblKey.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    lblKey.setColour (juce::Label::textColourId, kAccent);

    // BPM com 2 casas decimais (clique duplo para digitar); os botoes - e + andam de 1 em 1
    sldBpm.setSliderStyle (juce::Slider::LinearBar);
    sldBpm.setRange (30, 300, 0.01);
    sldBpm.setNumDecimalPlacesToDisplay (2);
    sldBpm.setMouseDragSensitivity (2000);
    sldBpm.setValue (s->getDoubleValue ("bpm", 120));
    sldBpm.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 70, 24);
    sldBpm.setColour (juce::Slider::trackColourId, juce::Colour (0x3300e5ff));
    sldBpm.setColour (juce::Slider::textBoxTextColourId, juce::Colours::white);
    btnBpmDown.onClick = [this] { sldBpm.setValue (sldBpm.getValue() - 1.0); };
    btnBpmUp.onClick   = [this] { sldBpm.setValue (sldBpm.getValue() + 1.0); };
    btnBpmDown.setTooltip ("BPM - 1");
    btnBpmUp.setTooltip ("BPM + 1");
    addAndMakeVisible (btnBpmDown);
    addAndMakeVisible (btnBpmUp);
    sldBpm.onValueChange = [this] { engine.bpm = (float) sldBpm.getValue(); };
    engine.bpm = (float) sldBpm.getValue();
    addAndMakeVisible (sldBpm);

    sldBacking.setSliderStyle (juce::Slider::LinearHorizontal);
    sldBacking.setRange (-30, 6, 0.5);
    sldBacking.setValue (0);
    sldBacking.setTextValueSuffix (" dB");
    sldBacking.setTextBoxStyle (juce::Slider::TextBoxRight, false, 60, 20);
    // MUSICA (todos) move todos os controles juntos (cada instrumento e o metronomo andam o mesmo tanto);
    // depois cada um pode subir/descer sozinho. Cada controle guarda o seu ajuste proprio; o geral soma por cima.
    sldBacking.onValueChange = [this] { masterDb = sldBacking.getValue(); applyMaster(); };
    addAndMakeVisible (sldBacking);

    sldCount.setSliderStyle (juce::Slider::IncDecButtons);
    sldCount.setRange (0, 64, 1);
    sldCount.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 36, 24);
    sldCount.setValue (props.getUserSettings()->getIntValue ("countIn", 4), juce::dontSendNotification);
    sldCount.onValueChange = [this] { engine.countInBeats = (int) sldCount.getValue(); props.getUserSettings()->setValue ("countIn", (int) sldCount.getValue()); };
    engine.countInBeats = (int) sldCount.getValue();
    cmbInput.addItemList ({ "1", "2" }, 1);
    cmbInput.setSelectedId (s->getIntValue ("input", 0) + 1);
    cmbInput.onChange = [this] { engine.inputChannel = cmbInput.getSelectedId() - 1; };
    engine.inputChannel = cmbInput.getSelectedId() - 1;
    addAndMakeVisible (sldCount);
    addAndMakeVisible (cmbInput);

    const juce::String names[] = { TRANS ("Ganho"), TRANS ("Graves"), TRANS ("Medios"), TRANS ("Agudos"), TRANS ("Brilho"), TRANS ("Volume") };
    for (int i = 0; i < 6; ++i)
    {
        auto& k = *knobs[i];
        k.s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k.s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 18);
        k.s.setRange (i == 0 ? -12.0 : -12.0, i == 0 ? 24.0 : 12.0, 0.1);
        k.s.setTextValueSuffix (" dB");
        k.s.setColour (juce::Slider::rotarySliderFillColourId, palette::rainbow (i));
        k.s.setColour (juce::Slider::thumbColourId, palette::rainbow (i).brighter (0.4f));
        k.l.setColour (juce::Label::textColourId, palette::rainbow (i));
        k.s.setDoubleClickReturnValue (true, 0.0);
        k.s.onValueChange = [this] { pushTone(); };
        k.l.setText (names[i], juce::dontSendNotification);
        k.l.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (k.s);
        addAndMakeVisible (k.l);
    }

    // restaura o ultimo timbre usado
    const char* keys[] = { "ganho", "graves", "medios", "agudos", "brilho", "volume" };
    if (demoMode) s->clear();   // demonstracao sempre comeca do zero
    for (int i = 0; i < 6; ++i)
        knobs[i]->s.setValue (s->getDoubleValue (keys[i], 0.0), juce::dontSendNotification);
    pushTone();
    if (! demoMode) installFactoryTones();
    if (juce::File f (s->getValue ("nam")); f.existsAsFile()) loadNAMFile (f);
    if (juce::File f (s->getValue ("ir")); f.existsAsFile()) loadIRFile (f);

    cmbNoise.addItemList ({ TRANS ("Ruido: desligado"), TRANS ("Ruido: leve"), TRANS ("Ruido: forte (zumbido 60 Hz)") }, 1);
    cmbNoise.setSelectedId (props.getUserSettings()->getIntValue ("ruido", 0) + 1, juce::dontSendNotification);
    cmbNoise.onChange = [this] { props.getUserSettings()->setValue ("ruido", cmbNoise.getSelectedId() - 1); pushTone(); };
    cmbNoise.setTooltip (TRANS ("Limpa ruido do captador: LEVE fecha o chiado quando voce nao toca; FORTE tambem tira o zumbido da rede eletrica (60 Hz). Nao altera a gravacao limpa."));
    addAndMakeVisible (cmbNoise);
    kVolume.s.setRange (-12.0, 24.0, 0.1);
    kVolume.l.setText (TRANS ("Volume (eu)"), juce::dontSendNotification);
    logo = findImage ("icon.png");   // dentro do programa so o prisma; o logo completo fica na abertura
    // metronomo como um instrumento: liga/desliga + volume proprio
    btnClick.setClickingTogglesState (true);
    btnClick.setToggleState (tglMetro.getToggleState(), juce::dontSendNotification);
    btnClick.onClick = [this] { tglMetro.setToggleState (btnClick.getToggleState(), juce::sendNotification); };
    btnClick.setTooltip (TRANS ("Metronomo: clique para ligar/desligar. A barra ao lado ajusta o volume do clique."));
    sldClick.setSliderStyle (juce::Slider::LinearHorizontal);
    sldClick.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    sldClick.setRange (-40.0, 6.0, 0.5);
    clickPersonalDb = props.getUserSettings()->getDoubleValue ("clickDb", -6.0);
    sldClick.setValue (clickPersonalDb, juce::dontSendNotification);
    sldClick.setDoubleClickReturnValue (true, -6.0);
    sldClick.setTooltip (TRANS ("Volume do metronomo (duplo clique volta ao normal)"));
    engine.clickGainDb = (float) sldClick.getValue();
    sldClick.onValueChange = [this]
    {
        engine.clickGainDb = (float) sldClick.getValue();
        clickPersonalDb = sldClick.getValue() - masterDb;          // o ajuste proprio, sem o geral
        props.getUserSettings()->setValue ("clickDb", clickPersonalDb);
        refreshDbLabels();
    };
    addAndMakeVisible (btnClick);
    addAndMakeVisible (sldClick);
    styleDbLabel (lblClickDb);
    addAndMakeVisible (lblClickDb);
    for (int i = 0; i < 6; ++i)
    {
        fav[i].onClick = [this, i] { favClicked (i); };
        fav[i].onRightClick = [this, i] { favMenu (i); };
        addAndMakeVisible (fav[i]);
    }
    refreshFavs();
    applyNeonStyle();
    setWantsKeyboardFocus (true);
    setSize (1180, 760);
    startTimerHz (20);
    updateButtons();
}

MainComponent::~MainComponent()
{
    setLookAndFeel (nullptr);
    saveSettings();
    *analysisAlive = false;
    if (! demoMode) devices.removeAudioCallback (&engine);
}

void MainComponent::saveSettings()
{
    auto* s = props.getUserSettings();
    if (auto xml = devices.createStateXml()) s->setValue ("audio", xml.get());
    s->setValue ("bpm", sldBpm.getValue());
    s->setValue ("input", cmbInput.getSelectedId() - 1);
    const char* keys[] = { "ganho", "graves", "medios", "agudos", "brilho", "volume" };
    for (int i = 0; i < 6; ++i) s->setValue (keys[i], knobs[i]->s.getValue());
    props.saveIfNeeded();
}

void MainComponent::pushTone()
{
    ToneChain::Params p;
    p.ganhoDb = (float) kGanho.s.getValue();
    p.graves = (float) kGraves.s.getValue();
    p.medios = (float) kMedios.s.getValue();
    p.agudos = (float) kAgudos.s.getValue();
    p.brilho = (float) kBrilho.s.getValue();
    p.volumeDb = (float) kVolume.s.getValue();
    p.namOn = tglNAM.getToggleState();
    p.irOn = tglIR.getToggleState();
    p.ruido = cmbNoise.getSelectedId() > 0 ? cmbNoise.getSelectedId() - 1 : 0;
    engine.liveTone().setParams (p);
}

void MainComponent::resetTone()
{
    for (auto* k : knobs) k->s.setValue (0.0, juce::dontSendNotification);
    pushTone();
}

void MainComponent::openMusic()
{
    chooser = std::make_unique<juce::FileChooser> (TRANS ("Escolha a musica"),
        juce::File (props.getUserSettings()->getValue ("musicDir",
            juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads").getFullPathName())),
        "*.prisma;*.wav;*.mp3;*.flac;*.aif;*.aiff;*.ogg");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this] (const juce::FileChooser& fc)
        {
            auto f = fc.getResult();
            if (! f.existsAsFile()) return;
            props.getUserSettings()->setValue ("musicDir", f.getParentDirectory().getFullPathName());
            openFile (f);
        });
}

void MainComponent::loadNAM()
{
    auto start = props.getUserSettings()->getValue ("namDir", appFolder ("NAM").getFullPathName());
    chooser = std::make_unique<juce::FileChooser> (TRANS ("Escolha o amp (arquivo .nam)"), juce::File (start), "*.nam");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) loadNAMFile (fc.getResult()); });
}

void MainComponent::loadNAMFile (const juce::File& f)
{
    juce::String err;
    if (! engine.liveTone().loadModel (f, err))
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, TRANS ("Amp (NAM)"), err);
        return;
    }
    props.getUserSettings()->setValue ("nam", f.getFullPathName());
    props.getUserSettings()->setValue ("namDir", f.getParentDirectory().getFullPathName());
    lblNAM.setText (f.getFileNameWithoutExtension(), juce::dontSendNotification);
}

void MainComponent::loadIR()
{
    // biblioteca do Prisma (Documentos\Prisma Strings\IR); se estiver vazia, as IRs do Reaper
    auto lib = appFolder ("IR");
    auto reaperIR = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("REAPER/Data/baixo_ir");
    auto def = (lib.getNumberOfChildFiles (juce::File::findFilesAndDirectories) > 0 || ! reaperIR.isDirectory()) ? lib : reaperIR;
    auto start = props.getUserSettings()->getValue ("irDir", def.getFullPathName());
    if (start.containsIgnoreCase ("REAPER") && def == lib) start = lib.getFullPathName();
    chooser = std::make_unique<juce::FileChooser> (TRANS ("Escolha a caixa (IR .wav)"), juce::File (start), "*.wav");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) loadIRFile (fc.getResult()); });
}

void MainComponent::loadIRFile (const juce::File& f)
{
    engine.liveTone().loadIR (f);
    props.getUserSettings()->setValue ("ir", f.getFullPathName());
    props.getUserSettings()->setValue ("irDir", f.getParentDirectory().getFullPathName());
    lblIR.setText (f.getFileNameWithoutExtension(), juce::dontSendNotification);
}

// Copia os timbres de fabrica (que vem com o instalador, ao lado do exe) para Documentos\Prisma Strings\NAM e IR,
// numa pasta "De fabrica". So copia o que falta: nao apaga nem sobrescreve nada do usuario.
void MainComponent::installFactoryTones()
{
    const auto src = paths::bundledTones();
    if (! src.isDirectory()) return;
    for (auto kind : { juce::String ("NAM"), juce::String ("IR") })
    {
        const auto from = src.getChildFile (kind);
        if (! from.isDirectory()) continue;
        const auto to = appFolder (kind).getChildFile ("De fabrica");
        for (const auto& e : juce::RangedDirectoryIterator (from, true, "*", juce::File::findFiles))
        {
            const auto dest = to.getChildFile (e.getFile().getRelativePathFrom (from));
            if (dest.existsAsFile()) continue;
            dest.getParentDirectory().createDirectory();
            e.getFile().copyFileTo (dest);
        }
    }
}

void MainComponent::moreTonesMenu()
{
    struct Site { const char* name; const char* url; };
    static const Site sites[] = {
        { "TONE3000 - milhares de amps (NAM) e caixas (IR)", "https://www.tone3000.com" },
        { "Darwin's Cat - caixas de baixo (IR)", "https://darwinscat.com/felitronics/ir/bass-cab-free-irs" },
        { "Shift Line - caixas de baixo (IR)", "https://shift-line.com/card.php?device=10108" },
        { "OctoBASS - distorcao para baixo (NAM)", "https://github.com/gianni-cappelletti/October-Production-Co/releases" },
        { "Neural Amp Modeler - o que e NAM", "https://www.neuralampmodeler.com" },
    };
    juce::PopupMenu m;
    m.addItem (1, TRANS ("Abrir a pasta dos meus timbres"));
    m.addSeparator();
    m.addSectionHeader (TRANS ("Baixar gratis (site de cada criador)"));
    for (int i = 0; i < (int) std::size (sites); ++i) m.addItem (10 + i, TRANS (sites[i].name));
    m.addSeparator();
    m.addItem (2, TRANS ("Sobre o Prisma Strings / creditos"));
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&btnMoreTones),
        [this] (int r)
        {
            if (r == 1) appFolder ("NAM").getParentDirectory().startAsProcess();
            else if (r == 2) showAbout();
            else if (r >= 10 && r < 10 + (int) std::size (sites))
            {
                juce::URL (sites[r - 10].url).launchInDefaultBrowser();
                lblStatus.setText (TRANS ("Baixou? Coloque o .nam na pasta Documentos > Prisma Strings > NAM e o .wav da caixa na pasta IR."),
                                   juce::dontSendNotification);
            }
        });
}

void MainComponent::languageMenu()
{
    juce::PopupMenu m;
    int id = 1;
    for (auto& l : i18n::kLangs)
        m.addItem (id++, juce::String::fromUTF8 (l.name), true, i18n::current() == l.code);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&btnLang), [this] (int r)
    {
        if (r < 1 || r > (int) std::size (i18n::kLangs)) return;
        const juce::String code (i18n::kLangs[r - 1].code);
        if (code == i18n::current()) return;
        i18n::saveLanguage (code);
        i18n::apply (code);   // a pergunta ja aparece no idioma novo
        props.getUserSettings()->setValue ("idioma", code);
        saveSettings();
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, i18n::nameOf (code),
            TRANS ("O Prisma vai reiniciar para trocar o idioma."), TRANS ("Reiniciar agora"), TRANS ("Depois"), this,
            juce::ModalCallbackFunction::create ([] (int ok)
            {
                if (ok == 0) return;
               #if JUCE_MAC
                // no Mac um .app ja aberto nao abre de novo; "open -n" cria uma instancia nova
                juce::ChildProcess().start (juce::StringArray { "/usr/bin/open", "-n", juce::File::getSpecialLocation (juce::File::currentApplicationFile).getFullPathName(), "--args", "--reiniciar" });
               #else
                juce::File::getSpecialLocation (juce::File::currentExecutableFile).startAsProcess ("--reiniciar");
               #endif
                juce::JUCEApplication::getInstance()->systemRequestedQuit();
            }));
    });
}

void MainComponent::showAbout()
{
    about.setBounds (getLocalBounds());
    donate.setBounds (getLocalBounds());
    about.setVisible (true);
    about.toFront (true);
}

void MainComponent::startUpdateCheck()
{
    updChecker.onFound = [safe = juce::Component::SafePointer<MainComponent> (this)] (update::Info info)
    {
        if (safe == nullptr) return;
        auto* s = safe->props.getUserSettings();
        const auto tres = (juce::int64) 3 * 24 * 60 * 60 * 1000;
        if (s->getValue ("updAdiada") == info.version
            && juce::Time::getCurrentTime().toMilliseconds() - (juce::int64) s->getValue ("updAdiadaEm", "0").getLargeIntValue() < tres)
            return;
        safe->showUpdate (info);
    };
    updChecker.start (JUCE_APPLICATION_VERSION_STRING);
}

void MainComponent::showUpdate (const update::Info& info)
{
    placeUpdateBanner();
    updBanner.show (info);
}

void MainComponent::placeUpdateBanner()
{
    // em cima da onda, a direita (logo abaixo das barrinhas dos instrumentos): nao cobre nenhum botao
    const int w = juce::jmin (UpdateBanner::kW, getWidth() - 24);
    updBanner.setBounds (getWidth() - w - 24, 12 + 72 + 6 + 36 + 6 + 44 + 34, w, UpdateBanner::kH);
}

void MainComponent::showDonate()
{
    donate.setBounds (getLocalBounds());
    donate.setVisible (true);
    donate.toFront (true);
}

void MainComponent::mouseDown (const juce::MouseEvent& e)
{
    // clicar no logo ou no nome abre o "Sobre"
    if (logoArea.withWidth (logoArea.getWidth() + 290).contains (e.getPosition())) showAbout();
}

void MainComponent::openAudioSettings()
{
    auto* sel = new juce::AudioDeviceSelectorComponent (devices, 1, 2, 2, 2, false, false, false, false);
    sel->setSize (520, 420);
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (sel);
    o.dialogTitle = TRANS ("Configurar audio (use ASIO ou Windows Audio exclusivo, 48 kHz, buffer 64-128)");
    o.dialogBackgroundColour = kBg;
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.launchAsync();
}

void MainComponent::autosaveDI()
{
    auto f = appFolder ("Gravacoes").getChildFile (juce::Time::getCurrentTime().formatted ("%Y-%m-%d_%H-%M-%S")
                                                   + (engine.backingName.isNotEmpty() ? " - " + engine.backingName : juce::String())
                                                   + " (som limpo).wav");
    juce::String err;
    engine.exportDI (f, err);
}

void MainComponent::exportMix()
{
    exportPanel.setBounds (getLocalBounds());
    exportPanel.show (ExportPanel::Mode::mix, wave.selStart(), wave.selEnd(), props.getUserSettings()->getBoolValue ("exportMp3", false));
}

void MainComponent::exportDI()
{
    if (engine.getTake().empty())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, TRANS ("Salvar som limpo"),
                                                TRANS ("Ainda nao tem gravacao para salvar. Grave primeiro (botao Gravar ou tecla R)."));
        return;
    }
    exportPanel.setBounds (getLocalBounds());
    exportPanel.show (ExportPanel::Mode::di, wave.selStart(), wave.selEnd(), props.getUserSettings()->getBoolValue ("exportMp3", false));
}

// "2m31s a 4m29s": vai no nome do arquivo quando e so um trecho
static juce::String nomeDoTrecho (juce::int64 de, juce::int64 ate, double sr)
{
    auto t = [sr] (juce::int64 s) { const int x = (int) std::lround ((double) s / sr); return juce::String (x / 60) + "m" + juce::String (x % 60).paddedLeft ('0', 2) + "s"; };
    return " (" + t (de) + " a " + t (ate) + ")";
}

void MainComponent::runExport (ExportPanel::Mode m, juce::int64 de, juce::int64 ate, bool mp3)
{
    props.getUserSettings()->setValue ("exportMp3", mp3);
    const bool mix = m == ExportPanel::Mode::mix;
    const bool temGravacao = ! engine.getTake().empty();
    // sem gravacao, sai so a musica (com as faixas como estao no mixer): sem o "com meu instrumento" no nome
    juce::String nome = mix ? (engine.backingName.isNotEmpty() ? engine.backingName : juce::String ("mix")) + (temGravacao ? " - com meu instrumento" : "")
                            : juce::String ("meu som limpo");
    if (ate >= 0) nome += nomeDoTrecho (de, ate, engine.getSampleRate());
    const juce::String ext = mp3 ? "mp3" : "wav";
    auto def = appFolder (mix ? "Exportados" : "Gravacoes").getChildFile (juce::File::createLegalFileName (nome) + "." + ext);
    chooser = std::make_unique<juce::FileChooser> (mix ? TRANS ("Exportar mix") : TRANS ("Salvar som limpo (DI)"), def, "*." + ext);
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
        [this, mix, de, ate, mp3, ext] (const juce::FileChooser& fc)
        {
            auto f = fc.getResult();
            if (f == juce::File()) return;
            f = f.withFileExtension (ext);
            // MP3: primeiro um WAV temporario, depois o mesmo conversor do "So baixar (MP3)"
            const auto wav = mp3 ? juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("prisma-export", ".wav")
                                 : f;
            juce::String err;
            bool ok = false;
            if (mix)
            {
                ToneChain off;
                off.prepare (engine.getSampleRate(), 512);
                auto* s = props.getUserSettings();
                if (juce::File md (s->getValue ("nam")); md.existsAsFile()) off.loadModel (md, err);
                if (juce::File ir (s->getValue ("ir")); ir.existsAsFile()) off.loadIR (ir);
                off.setParams (engine.liveTone().getParams());
                off.warmUp (engine.getSampleRate(), 512);
                err.clear();
                ok = engine.exportMix (wav, off, err, de, ate);
            }
            else ok = engine.exportDI (wav, err, de, ate);

            auto pronto = [this] (bool good, const juce::File& file, const juce::String& e)
            {
                if (good) file.revealToUser();
                juce::AlertWindow::showMessageBoxAsync (good ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon,
                                                        TRANS ("Exportar"), good ? TRANS ("Pronto:") + "\n" + file.getFullPathName() : e);
            };
            if (! ok || ! mp3) { pronto (ok, f, err); return; }

            const auto py = paths::pythonExe(), script = paths::toolsDir().getChildFile ("separador_cli.py");
            if (! py.existsAsFile() || ! script.existsAsFile())
            {
                const auto w = f.withFileExtension ("wav");
                wav.moveFileTo (w);
                pronto (false, w, TRANS ("Para salvar em MP3 o Prisma precisa do Separador de Musicas. Salvei em WAV:") + "\n" + w.getFullPathName());
                return;
            }
            engine.busyTitle = TRANS ("Convertendo para MP3...");
            engine.busyDetail = f.getFileName();
            engine.busyFraction = 2.0f;
            juce::Component::SafePointer<MainComponent> safe (this);
            juce::Thread::launch ([safe, py, script, wav, f, pronto]
            {
                juce::ChildProcess p;
                bool good = p.start (juce::StringArray { py.getFullPathName(), script.getFullPathName(), "mp3", wav.getFullPathName(), f.getFullPathName() },
                                     juce::ChildProcess::wantStdOut | juce::ChildProcess::wantStdErr);
                const auto saida = good ? p.readAllProcessOutput() : juce::String();
                good = good && p.waitForProcessToFinish (180000) && f.existsAsFile() && f.getSize() > 0 && saida.contains ("FIM");
                wav.deleteFile();
                juce::MessageManager::callAsync ([safe, good, f, pronto, saida]
                {
                    if (safe == nullptr) return;
                    safe->engine.busyFraction = -1.0f;
                    pronto (good, f, TRANS ("Nao consegui converter para MP3.") + "\n" + saida.trim().getLastCharacters (300));
                });
            });
        });
}

void MainComponent::testExport (double de, double ate, const juce::File& out, bool mp3, bool di)
{
    const double sr = engine.getSampleRate();
    const auto a = (juce::int64) (de * sr), b = ate > de ? (juce::int64) (ate * sr) : (juce::int64) -1;
    if (b > a) wave.setSelection (a, b);
    const auto wav = out.withFileExtension ("wav");
    juce::String err;
    bool ok;
    if (di) ok = engine.exportDI (wav, err, a, b);
    else
    {
        ToneChain off;
        off.prepare (sr, 512);
        off.setParams (engine.liveTone().getParams());
        off.warmUp (sr, 512);
        ok = engine.exportMix (wav, off, err, a, b);
    }
    juce::String log = (ok ? "OK " : "ERRO " + err + " ") + wav.getFullPathName() + "\n";
    if (ok && mp3)
    {
        juce::ChildProcess p;
        const auto mp = out.withFileExtension ("mp3");
        p.start (juce::StringArray { paths::pythonExe().getFullPathName(), paths::toolsDir().getChildFile ("separador_cli.py").getFullPathName(),
                                     "mp3", wav.getFullPathName(), mp.getFullPathName() }, juce::ChildProcess::wantStdOut | juce::ChildProcess::wantStdErr);
        log += p.readAllProcessOutput() + "\n";
    }
    out.withFileExtension ("txt").replaceWithText (log);
    if (di) exportDI(); else exportMix();
}

void MainComponent::markInOut (bool inicio)
{
    const double sr = engine.getSampleRate();
    const auto total = engine.getContentLengthSamples();
    if (total <= 0) return;
    const auto p = juce::jlimit ((juce::int64) 0, total, (juce::int64) ((engine.isPlaying() ? engine.getPositionSeconds() : engine.cursorSec) * sr));
    juce::int64 a = wave.hasSelection() ? wave.selStart() : 0, b = wave.hasSelection() ? wave.selEnd() : total;
    if (inicio) { a = p; if (b <= a) b = total; }
    else        { b = p; if (b <= a) a = 0; }
    if (b <= a) return;
    wave.setSelection (a, b);
    lblStatus.setText (tr ("Trecho: de %1 ate %2. Exportar mix agora oferece salvar so esse trecho.",
                           ExportPanel::fmt ((double) a / sr), ExportPanel::fmt ((double) b / sr)), juce::dontSendNotification);
}

void MainComponent::updateButtons()
{
    btnPlay.setButtonText (engine.isPlaying() && ! engine.isRecording() ? TRANS ("Parar") : TRANS ("Tocar"));
    btnRec.setButtonText (engine.isRecording() ? TRANS ("Parar gravacao") : TRANS ("Gravar"));
    const bool idle = ! engine.isPlaying();
    for (auto* b : { &btnErase, &btnUndo, &btnLeft, &btnRight, &btnClear, &btnExport, &btnExportDI, &btnMusic })
        b->setEnabled (idle);
}

void MainComponent::timerCallback()
{
    // repetir trecho acompanha a selecao; sem selecao, desliga
    if (engine.loopOn)
    {
        if (wave.hasSelection()) { engine.loopA = wave.selStart(); engine.loopB = wave.selEnd(); }
        else { engine.loopOn = false; btnLoop.setToggleState (false, juce::dontSendNotification); }
    }
    // so metronomo: a regua cresce sozinha enquanto toca (nao tem fim de musica)
    if (engine.metronomeOnly)
    {
        const auto p = (juce::int64) (engine.getPositionSeconds() * engine.getSampleRate());
        const auto room = (juce::int64) (60.0 * engine.getSampleRate());
        if (p > engine.freeLen.load() - room) engine.freeLen = p + 2 * room;
    }
    const double t = engine.getPositionSeconds();
    const double at = std::abs (t);
    lblTime.setText ((t < 0 ? "-" : "") + juce::String ((int) (at / 60)) + ":"
                     + juce::String (std::fmod (at, 60.0), 3).paddedLeft ('0', 6), juce::dontSendNotification);

    warning.clear();
    auto& tone = engine.liveTone();
    if (tone.hasModel() && tone.getModelSampleRate() > 0 && std::abs (tone.getModelSampleRate() - engine.getSampleRate()) > 1)
        warning = tr ("Atencao: o amp foi capturado em %1 kHz e o audio esta em %2 kHz. Ajuste para %1 kHz em Configurar audio.",
                      juce::String (tone.getModelSampleRate() / 1000.0, 1), juce::String (engine.getSampleRate() / 1000.0, 1));
    lblStatus.setText (warning.isNotEmpty() ? warning : engine.latencyInfo
                       + TRANS ("   |   Dica: desligue o botao Direct da Scarlett para ouvir o timbre do programa."),
                       juce::dontSendNotification);
    lblStatus.setColour (juce::Label::textColourId, warning.isNotEmpty() ? juce::Colour (0xffff8060) : kText.withAlpha (0.6f));

    if (engine.stemsVersion != seenStems) rebuildStemStrip();
    updateGuide();
    if (wasRecording && ! engine.isRecording() && ! demoMode) autosaveDI();
    wasRecording = engine.isRecording();
    // a musica acabou sozinha: volta para a marcacao, pronta para o proximo espaco
    if (wasPlaying && ! engine.isPlaying() && ! demoMode) engine.setPositionSeconds (engine.cursorSec);
    wasPlaying = engine.isPlaying();
    updateButtons();
    repaint (meterArea);
}

bool MainComponent::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::spaceKey) { btnPlay.triggerClick(); return true; }
    if (k.getTextCharacter() == 'r' || k.getTextCharacter() == 'R') { btnRec.triggerClick(); return true; }
    if (! k.getModifiers().isAnyModifierKeyDown())
    {
        const auto c = k.getTextCharacter();
        if (c == 'i' || c == 'I') { markInOut (true);  return true; }
        if (c == 'o' || c == 'O') { markInOut (false); return true; }
    }
    if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) { btnErase.triggerClick(); return true; }
    if (k == juce::KeyPress ('z', juce::ModifierKeys::ctrlModifier, 0)) { btnUndo.triggerClick(); return true; }
    if (k == juce::KeyPress::homeKey) { btnHome.triggerClick(); return true; }
    // setas: esquerda/direita rolam a musica na tela (Ctrl = uma tela inteira); cima/baixo = zoom
    if (k.getKeyCode() == juce::KeyPress::leftKey || k.getKeyCode() == juce::KeyPress::rightKey)
    {
        const double passo = k.getModifiers().isCtrlDown() ? 0.9 : 0.15;
        wave.scrollByScreens (k.getKeyCode() == juce::KeyPress::leftKey ? -passo : passo);
        return true;
    }
    if (k.getKeyCode() == juce::KeyPress::upKey)   { wave.zoomCentre (0.8); return true; }
    if (k.getKeyCode() == juce::KeyPress::downKey) { wave.zoomCentre (1.25); return true; }
    if (const auto c = k.getTextCharacter(); c >= '1' && c <= '6' && ! k.getModifiers().isAnyModifierKeyDown())
    {
        const int i = c - '1';
        if (props.getUserSettings()->containsKey (favKey (i))) { loadFav (i); return true; }
    }
    return false;
}

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (kBg);
    // espaco reservado para o logo
    if (logo.isValid())
        g.drawImage (logo, logoArea.toFloat(), juce::RectanglePlacement::centred);
    else
    {
        g.setColour (kPanel);
        g.fillRoundedRectangle (logoArea.toFloat(), 8.0f);
        g.setColour (kText.withAlpha (0.35f));
        g.drawRoundedRectangle (logoArea.toFloat().reduced (1), 8.0f, 1.0f);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText ("LOGO", logoArea, juce::Justification::centred);
    }

    g.setGradientFill (palette::logoGradient ((float) logoArea.getRight() + 14, (float) logoArea.getRight() + 250, 0));
    g.setFont (juce::FontOptions (26.0f, juce::Font::bold));
    g.drawText ("PRISMA STRINGS", logoArea.getRight() + 14, logoArea.getY() + 4, 280, 30, juce::Justification::left);
    g.setColour (kText.withAlpha (0.5f));
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (TRANS ("separar  -  gravar  -  timbre") + "  |  v" + JUCE_APPLICATION_VERSION_STRING, logoArea.getRight() + 14, logoArea.getY() + 34, 300, 18, juce::Justification::left);

    // painel do timbre
    auto tonePanel = getLocalBounds().removeFromBottom (206).reduced (12, 8);
    g.setColour (kPanel);
    g.fillRoundedRectangle (tonePanel.toFloat(), 8.0f);
    g.setGradientFill (palette::titleGradient ((float) tonePanel.getX(), (float) tonePanel.getRight(), 0));
    g.drawRoundedRectangle (tonePanel.toFloat().reduced (0.5f), 8.0f, 2.0f);
    g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    g.drawText (TRANS ("TIMBRE"), tonePanel.reduced (12, 6), juce::Justification::topLeft);

    // medidores de entrada e saida
    auto drawMeter = [&] (juce::Rectangle<int> r, float pk, const juce::String& name)
    {
        g.setColour (juce::Colour (0xff15151a));
        g.fillRect (r);
        const float db = juce::Decibels::gainToDecibels (pk, -60.0f);
        const float frac = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
        g.setColour (db > -1 ? juce::Colours::red : db > -6 ? juce::Colours::yellow : juce::Colour (0xff40c060));
        g.fillRect (r.withWidth ((int) (r.getWidth() * frac)));
        g.setColour (kText.withAlpha (0.7f));
        g.drawText (name + "  " + (pk > 0 ? juce::String (db, 1) + " dB" : juce::String ("-inf")), r.reduced (4, 0), juce::Justification::centredLeft);
    };
    auto m = meterArea;
    drawMeter (m.removeFromTop (m.getHeight() / 2 - 1), engine.inputPeak, TRANS ("Entrada"));
    m.removeFromTop (2);
    drawMeter (m, engine.outputPeak, TRANS ("Saida"));
}

void MainComponent::resized()
{
    sepPanel.setBounds (getLocalBounds());
    medley.setBounds (getLocalBounds());
    exportPanel.setBounds (getLocalBounds());
    placeUpdateBanner();
    auto r = getLocalBounds().reduced (12);
    auto top = r.removeFromTop (72);
    logoArea = top.removeFromLeft (logo.isValid() ? 72 : 64);
    btnLang.setBounds (top.removeFromLeft (300).removeFromRight (52).withSizeKeepingCentre (52, 24).translated (0, -10));
    btnAudio.setBounds (top.removeFromRight (150).reduced (0, 16));
    top.removeFromRight (8);
    btnMusic.setBounds (top.removeFromRight (150).reduced (0, 16));
    top.removeFromRight (8);
    btnSep.setBounds (top.removeFromRight (150).reduced (0, 16));
    top.removeFromRight (8);
    btnGuide.setBounds (top.removeFromRight (70).reduced (0, 16));
    top.removeFromRight (8);
    btnTuner.setBounds (top.removeFromRight (96).reduced (0, 16));
    top.removeFromRight (8);
    if (btnDonate.isVisible()) { btnDonate.setBounds (top.removeFromRight (84).reduced (0, 16)); top.removeFromRight (8); }
    top.removeFromRight (4);
    meterArea = top.removeFromRight (juce::jmin (220, top.getWidth())).reduced (0, 12);

    r.removeFromTop (6);
    auto tr = r.removeFromTop (36);
    btnHome.setBounds (tr.removeFromLeft (44)); tr.removeFromLeft (4);
    btnPlay.setBounds (tr.removeFromLeft (90)); tr.removeFromLeft (4);
    btnRec.setBounds (tr.removeFromLeft (120)); tr.removeFromLeft (12);
    lblTime.setBounds (tr.removeFromLeft (140)); tr.removeFromLeft (8);
    tglMetro.setBounds (tr.removeFromLeft (110));
    lblBpm.setBounds (tr.removeFromLeft (36));
    btnBpmDown.setBounds (tr.removeFromLeft (26).reduced (0, 5));
    sldBpm.setBounds (tr.removeFromLeft (78).reduced (2, 5));
    btnBpmUp.setBounds (tr.removeFromLeft (26).reduced (0, 5)); tr.removeFromLeft (8);
    lblCount.setBounds (tr.removeFromLeft (100));
    sldCount.setBounds (tr.removeFromLeft (100).reduced (0, 4)); tr.removeFromLeft (8);
    lblInput.setBounds (tr.removeFromLeft (56));
    cmbInput.setBounds (tr.removeFromLeft (50).reduced (0, 5)); tr.removeFromLeft (8);
    tglMonitor.setBounds (tr.removeFromLeft (180));
    lblKey.setBounds ({});

    r.removeFromTop (6);
    {
        // cada instrumento: botao + barrinha, com os decibeis em branco em cima da barrinha (como no Reaper)
        auto strip = r.removeFromTop (44);
        {
            auto m = strip.removeFromLeft (262).withSizeKeepingCentre (262, 34);
            lblBacking.setBounds (m.removeFromLeft (112));
            sldBacking.setBounds (m.reduced (0, 6));
        }
        strip.removeFromLeft (10);
        auto place = [] (juce::Rectangle<int> c, juce::Component& btn, int btnW, juce::Slider& s, juce::Label& db)
        {
            btn.setBounds (c.removeFromLeft (btnW).withSizeKeepingCentre (btnW, 28));
            c.removeFromLeft (2);
            db.setBounds (c.removeFromTop (16));
            s.setBounds (c.removeFromTop (22));
        };
        place (strip.removeFromLeft (170).reduced (3, 2), btnClick, 96, sldClick, lblClickDb);
        strip.removeFromLeft (6);
        const int w = stemUI.empty() ? 0 : juce::jmin (190, strip.getWidth() / (int) stemUI.size());
        for (auto& s : stemUI)
        {
            auto c = strip.removeFromLeft (w).reduced (3, 2);
            place (c, s->on, juce::jlimit (52, 92, c.getWidth() - 64), s->vol, s->db);   // a barrinha fica com pelo menos ~60 px
        }
        r.removeFromTop (4);
    }
    auto bottom = r.removeFromBottom (206);
    auto status = r.removeFromBottom (20);
    lblStatus.setBounds (status);
    // tela estreita: os controles de estudo vao para uma segunda linha
    const bool twoRows = getWidth() < 1500;
    auto edit = r.removeFromBottom (twoRows ? 72 : 34);
    juce::Rectangle<int> practice;
    if (twoRows) { practice = edit.removeFromBottom (34); edit.removeFromBottom (4); }
    r.removeFromBottom (6);
    if (fret.isVisible())
    {
        fret.setBounds (r.removeFromBottom (juce::jlimit (190, 320, juce::jmin (r.getHeight() * 55 / 100, r.getHeight() - 170))));
        r.removeFromBottom (6);
    }
    wave.setBounds (r);
    guide.setBounds (r.getRight() - 350, r.getY() + 8, 340, juce::jmin (r.getHeight() - 16, 380));

    btnErase.setBounds (edit.removeFromLeft (110).reduced (0, 2)); edit.removeFromLeft (4);
    btnUndo.setBounds (edit.removeFromLeft (84).reduced (0, 2)); edit.removeFromLeft (8);
    btnLeft.setBounds (edit.removeFromLeft (60).reduced (0, 2)); edit.removeFromLeft (4);
    btnRight.setBounds (edit.removeFromLeft (60).reduced (0, 2)); edit.removeFromLeft (4);
    btnFit.setBounds (edit.removeFromLeft (74).reduced (0, 2)); edit.removeFromLeft (8);
    btnClear.setBounds (edit.removeFromLeft (114).reduced (0, 2)); edit.removeFromLeft (8);
    {
        auto& row = twoRows ? practice : edit;   // tela estreita: vao para a segunda linha
        btnTab.setBounds (row.removeFromLeft (110).reduced (0, 2)); row.removeFromLeft (4);
        btnMedley.setBounds (row.removeFromLeft (104).reduced (0, 2)); row.removeFromLeft (4);
        btnMetroOnly.setBounds (row.removeFromLeft (118).reduced (0, 2)); row.removeFromLeft (16);
    }
    btnExport.setBounds (edit.removeFromRight (128).reduced (0, 2)); edit.removeFromRight (4);
    btnExportDI.setBounds (edit.removeFromRight (138).reduced (0, 2)); edit.removeFromRight (8);
    if (! twoRows) { edit.removeFromLeft (16); practice = edit; }
    btnLoop.setBounds (practice.removeFromLeft (128).reduced (0, 2)); practice.removeFromLeft (6);
    cmbSpeed.setBounds (practice.removeFromLeft (170).reduced (0, 3));
    tuner.setBounds (wave.getX() + 10, wave.getY() + 10, juce::jmin (400, wave.getWidth() - 20), 196);


    auto tp = bottom.reduced (12, 8).reduced (12, 6);
    {
        auto favRow = tp.removeFromTop (36).withTrimmedTop (10);
        favRow.removeFromLeft (80);   // espaco do titulo TRANS ("TIMBRE")
        const int w = juce::jmin (170, favRow.getWidth() / 6);
        for (auto& b : fav) b.setBounds (favRow.removeFromLeft (w).reduced (3, 1));
    }
    tp.removeFromTop (4);
    auto left = tp.removeFromLeft (300);
    auto row = [&] (juce::TextButton& b, juce::ToggleButton& t, juce::Label& l)
    {
        auto rr = left.removeFromTop (34);
        b.setBounds (rr.removeFromLeft (120).reduced (0, 3));
        rr.removeFromLeft (6);
        t.setBounds (rr.removeFromLeft (70));
        l.setBounds (rr);
        left.removeFromTop (6);
    };
    row (btnNAM, tglNAM, lblNAM);
    row (btnIR, tglIR, lblIR);
    {
        auto rr = left.removeFromTop (30);
        btnResetTone.setBounds (rr.removeFromLeft (130));
        rr.removeFromLeft (8);
        cmbNoise.setBounds (rr.reduced (0, 2));
    }
    left.removeFromTop (4);
    btnMoreTones.setBounds (left.removeFromTop (26).removeFromLeft (130));
    about.setBounds (getLocalBounds());
    donate.setBounds (getLocalBounds());
    tp.removeFromLeft (20);
    const int w = tp.getWidth() / 6;
    for (auto* k : knobs)
    {
        auto c = tp.removeFromLeft (w).reduced (6, 0);
        k->l.setBounds (c.removeFromTop (18));
        k->s.setBounds (c);
    }
}

// ---------------- metronomo automatico: batidas detectadas pelo Separador ----------------
void MainComponent::loadBeatsFor (const juce::File& music)
{
    engine.setBeats ({});
    engine.tempoUnknown = false;
    lblBpm.setText ("BPM", juce::dontSendNotification);
    const auto name = music.getFileName().toLowerCase();
    if (name.contains ("contagem") || name.contains ("clique")) return;   // arquivos deslocados pela contagem
    for (auto dir : { music.getParentDirectory(), music.getParentDirectory().getParentDirectory() })
    {
        auto jf = dir.getChildFile ("batidas.json");
        if (! jf.existsAsFile()) continue;
        auto v = juce::JSON::parse (jf);
        auto* arr = v["beats"].getArray();
        if (arr == nullptr || arr->isEmpty()) continue;
        if (v.hasProperty ("confiavel") && ! (bool) v["confiavel"]) return;   // Separador: sem tempo fixo
        std::vector<double> secs;
        for (auto& b : *arr) secs.push_back ((double) b);
        engine.setBeats (std::move (secs));
        sldBpm.setValue ((double) v["bpm"], juce::sendNotification);
        lblBpm.setText (TRANS ("BPM auto"), juce::dontSendNotification);
        tglMetro.setToggleState (true, juce::sendNotification);
        return;
    }
}

// ---------------- dicas (passar o mouse) ----------------
void MainComponent::setupTooltips()
{
    btnAudio.setTooltip (TRANS ("Escolha a interface de audio. Use Windows Audio (Exclusive Mode) ou ASIO, 48000 Hz e buffer 64-128 para tocar sem atraso."));
    btnMusic.setTooltip (TRANS ("Abra a musica para tocar junto (mp3, wav, flac). Se ela veio do Separador, o BPM e o metronomo se ajustam sozinhos."));
    btnSep.setTooltip (TRANS ("Baixe do YouTube e separe a musica por instrumento (abre aqui mesmo, no meio da tela)."));
    btnGuide.setTooltip (TRANS ("Mostra/esconde os Primeiros passos."));
    btnHome.setTooltip (TRANS ("Leva a marcacao para o inicio da musica (tecla Home)."));
    btnPlay.setTooltip (TRANS ("Toca/para (barra de espaco). Toca a partir da marcacao laranja e, ao parar, volta para ela. Clique na onda para mudar a marcacao; sem marcacao, volta para o inicio."));
    btnRec.setTooltip (TRANS ("Grava o som LIMPO do seu instrumento (tecla R). Voce ouve com o timbre e pode trocar de timbre depois sem regravar."));
    tglMetro.setTooltip (TRANS ("Liga o clique do metronomo. Em musicas do Separador ele segue as batidas reais da musica."));
    sldBpm.setTooltip (TRANS ("Andamento do metronomo, com 2 casas decimais. Duplo clique para digitar (ex.: 106.37). 'BPM auto' = detectado na musica."));
    sldCount.setTooltip (TRANS ("Quantos bips antes de comecar a gravar (0 = nenhum), num som mais agudo. Bom para musica que ja comeca tocando."));
    lblKey.setTooltip (TRANS ("Tom da musica detectado automaticamente, com a escala sugerida para improvisar."));
    cmbInput.setTooltip (TRANS ("Em qual entrada da interface o seu instrumento esta ligado."));
    tglMonitor.setTooltip (TRANS ("Ouvir o instrumento pelo programa (com timbre). Desligue o botao Direct da Scarlett para nao ouvir dobrado."));
    btnErase.setTooltip (TRANS ("Arraste na onda para selecionar um trecho e apague (tecla Delete). Ctrl+Z desfaz."));
    btnUndo.setTooltip (TRANS ("Desfaz a ultima edicao (Ctrl+Z)."));
    btnLeft.setTooltip (TRANS ("Adianta a gravacao 1 milissegundo (para alinhar com a musica)."));
    btnRight.setTooltip (TRANS ("Atrasa a gravacao 1 milissegundo."));
    btnFit.setTooltip (TRANS ("Mostra a musica inteira. Roda do mouse = zoom ate cada amostra; Shift + roda = rolar."));
    btnClear.setTooltip (TRANS ("Apaga toda a gravacao (da para desfazer)."));
    btnExport.setTooltip (TRANS ("Salva a musica + o seu instrumento com o timbre, inteira ou so um trecho, em WAV ou MP3."));
    btnExportDI.setTooltip (TRANS ("Salva so o som limpo do seu instrumento (para usar em outros programas), inteiro ou so um trecho."));
    sldBacking.setTooltip (TRANS ("Volume da musica de fundo."));
    btnNAM.setTooltip (TRANS ("Escolha o amplificador (captura NAM). Ja vem alguns na pasta \"De fabrica\"; baixe mais em \"Mais timbres...\"."));
    btnIR.setTooltip (TRANS ("Escolha a caixa do amplificador (arquivo IR .wav)."));
    tglNAM.setTooltip (TRANS ("Liga/desliga o amplificador."));
    tglIR.setTooltip (TRANS ("Liga/desliga a caixa."));
    btnResetTone.setTooltip (TRANS ("Zera os 6 botoes do timbre."));
    const juce::String tips[] = {
        TRANS ("Ganho: quanto sinal entra no amp. Mais ganho = mais saturacao e peso."),
        TRANS ("Graves: corpo e peso (abaixo de ~100 Hz)."),
        TRANS ("Medios: presenca e 'soco' (~650 Hz). Corte para som mais escavado."),
        TRANS ("Agudos: definicao e ataque (acima de ~2,5 kHz)."),
        TRANS ("Brilho: o 'ar' e o estalo das cordas (acima de ~6 kHz)."),
        TRANS ("Volume: volume final do instrumento.") };
    for (int i = 0; i < 6; ++i) knobs[i]->s.setTooltip (TRANS (tips[i]) + TRANS ("  (duplo clique volta ao zero)"));
}

void MainComponent::updateGuide()
{
    if (engine.inputPeak > 0.003f) sawSignal = true;
    guide.setDone (0, demoMode || engine.latencyInfo.isNotEmpty());
    guide.setDone (1, sawSignal);
    guide.setDone (2, engine.liveTone().hasModel());
    guide.setDone (3, engine.liveTone().hasIR());
    guide.setDone (4, engine.getBacking().getNumSamples() > 0);
    bool rec = false;
    for (float v : engine.getTake()) if (v != 0.0f) { rec = true; break; }
    guide.setDone (5, rec);
}

// ---------------- modo demonstracao: gera as imagens do manual ----------------
void MainComponent::snap (int times)
{
    auto img = createComponentSnapshot (getLocalBounds(), true, 1.0f);
    juce::Rectangle<int> tr = demoTargetRect;
    if (demoTarget != nullptr) tr = getLocalArea (demoTarget->getParentComponent(), demoTarget->getBounds());
    for (int i = 0; i < times; ++i)
    {
        auto f = demoDir.getChildFile ("f" + juce::String (demoFrame).paddedLeft ('0', 5) + ".png");
        f.deleteFile();
        if (auto os = f.createOutputStream()) juce::PNGImageFormat().writeImageToStream (img, *os);
        demoLog->writeText (juce::String (demoFrame) + "\t" + demoScene + "\t" + demoCaption + "\t"
                            + juce::String (tr.getX()) + "," + juce::String (tr.getY()) + "," + juce::String (tr.getWidth()) + ","
                            + juce::String (tr.getHeight()) + "\n", false, false, nullptr);
        ++demoFrame;
    }
    demoLog->flush();
}

void MainComponent::runDemoStep()
{
    if (demoIdx >= demoSteps.size()) { demoLog = nullptr; if (demoFinished) demoFinished(); return; }
    const int wait = demoSteps[demoIdx++]();
    juce::Timer::callAfterDelay (juce::jmax (1, wait), [this] { runDemoStep(); });
}

void MainComponent::startDemo (const juce::File& outDir, std::function<void()> onFinished)
{
    demoDir = outDir;
    demoDir.createDirectory();
    demoDir.getChildFile ("frames.tsv").deleteFile();
    demoLog = std::make_unique<juce::FileOutputStream> (demoDir.getChildFile ("frames.tsv"));
    demoFinished = std::move (onFinished);
    guide.setVisible (false);

    const juce::File tower (juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("demo-prisma"));   // musica de demonstracao (so no PC do autor)
    const juce::File backingF = tower.getChildFile ("demo.wav");
    const juce::File bassF = tower.getChildFile ("faixas separadas/02 Baixo.wav");
    const juce::File namF = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory()
                                .getChildFile ("../../../libs/NeuralAmpModelerCore/example_models/wavenet_a1_standard.nam");
    const juce::File namDemo = demoDir.getChildFile ("Amp de exemplo.nam");
    namF.copyFileTo (namDemo);
    const juce::File irF = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                               .getChildFile ("REAPER/Data/baixo_ir/01 Ampeg SVT 8x10 - SM57 borda.wav");

    auto scene = [this] (juce::String id, juce::String cap, juce::Component* target)
    { demoSteps.push_back ([=] { demoScene = id; demoCaption = cap; demoTarget = target; demoTargetRect = {}; return 30; }); };
    auto hold = [this] (int n) { demoSteps.push_back ([=] { snap (n); return 30; }); };
    auto act = [this] (std::function<void()> f, int waitMs) { demoSteps.push_back ([=] { f(); return waitMs; }); };

    act ([this] { guide.setVisible (true); }, 150);
    scene ("01-guia", TRANS ("O Guia mostra o proximo passo e marca sozinho o que voce ja fez"), &guide);
    hold (14);
    act ([this] { guide.setVisible (false); }, 100);

    scene ("02-audio", TRANS ("Configurar audio: sua interface, 48000 Hz, buffer 64-128"), &btnAudio);
    hold (12);

    scene ("03-musica", TRANS ("Abrir musica: escolha a musica (de preferencia sem o seu instrumento)"), &btnMusic);
    hold (6);
    act ([this, backingF] { juce::String e; engine.loadBacking (backingF, e); loadBeatsFor (backingF); analyseMusic(); }, 4000);
    hold (6);
    scene ("03-musica", TRANS ("Musica do Separador: BPM e metronomo se ajustam sozinhos (BPM auto)"), &sldBpm);
    hold (10);
    scene ("03b-separar", TRANS ("Baixar / Separar: baixa do YouTube e separa a musica por instrumento"), &btnSep);
    hold (10);

    scene ("04-amp", TRANS ("Amp (NAM): carregue uma captura de amplificador"), &btnNAM);
    hold (6);
    act ([this, namDemo] { loadNAMFile (namDemo); }, 400);
    hold (6);
    scene ("04-amp", TRANS ("Caixa (IR): carregue a caixa do amplificador"), &btnIR);
    hold (6);
    act ([this, irF] { loadIRFile (irF); }, 400);
    hold (8);

    scene ("05-timbre", TRANS ("Ajuste nos 6 botoes, como num amp de verdade (duplo clique volta ao zero)"), nullptr);
    act ([this] { demoTargetRect = kGanho.l.getBounds().getUnion (kVolume.s.getBounds()).expanded (8); }, 30);
    for (int i = 0; i <= 16; ++i)
        act ([this, i] {
            const double f = i / 16.0;
            kGanho.s.setValue (8 * f); kGraves.s.setValue (3 * f); kMedios.s.setValue (4 * f); kBrilho.s.setValue (2.5 * f);
            snap (1); }, 30);
    hold (8);

    scene ("06-gravar", TRANS ("Gravar (tecla R): voce ouve com o timbre; fica guardado o som limpo"), &btnRec);
    act ([this, bassF] {
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (bassF));
        std::vector<float> full;
        if (r)
        {
            juce::AudioBuffer<float> b (1, (int) r->lengthInSamples);
            r->read (&b, 0, (int) r->lengthInSamples, 0, true, false);
            const double ratio = r->sampleRate / engine.getSampleRate();
            full.resize ((size_t) (b.getNumSamples() / ratio));
            juce::WindowedSincInterpolator it;
            it.process (ratio, b.getReadPointer (0), full.data(), (int) full.size());
        }
        demoFull = std::move (full);
        engine.setTakeDemo (std::vector<float> (demoFull.size(), 0.0f));
        engine.setPosDemo ((juce::int64) (20 * engine.getSampleRate()));
    }, 300);
    hold (4);
    act ([this] { engine.demoRec = true; }, 30);
    for (int i = 1; i <= 24; ++i)
        act ([this, i] {
            const auto sr = engine.getSampleRate();
            const auto a = (juce::int64) (20 * sr), b = a + (juce::int64) (i * 1.5 * sr);
            std::vector<float> t (demoFull.size(), 0.0f);
            for (auto k = a; k < juce::jmin (b, (juce::int64) t.size()); ++k) t[(size_t) k] = demoFull[(size_t) k];
            engine.setTakeDemo (std::move (t));
            engine.setPosDemo (b);
            snap (1); }, 80);
    act ([this] { engine.demoRec = false; engine.setTakeDemo (demoFull); wave.zoomToFit(); }, 300);
    hold (8);

    scene ("07-zoom", TRANS ("Roda do mouse: zoom ate ver cada amostra (precisao de milissegundo)"), &wave);
    hold (4);
    for (int i = 0; i < 26; ++i)
        act ([this] { wave.zoomBy (0.62, wave.getWidth() * 0.4f); snap (1); }, 60);
    hold (10);
    act ([this] { wave.zoomToFit(); }, 100);

    scene ("08-editar", TRANS ("Arraste para selecionar um trecho e apague (Delete). Ctrl+Z desfaz"), &btnErase);
    act ([this] { const auto sr = engine.getSampleRate(); wave.setSelection ((juce::int64) (30 * sr), (juce::int64) (40 * sr)); }, 100);
    hold (8);
    act ([this] { engine.eraseRange (wave.selStart(), wave.selEnd()); wave.clearSelection(); }, 300);
    hold (8);
    act ([this] { engine.undo(); demoTarget = &btnUndo; }, 300);
    hold (8);

    scene ("09-metronomo", TRANS ("Metronomo e contagem: bips antes de comecar, em som mais agudo"), &tglMetro);
    hold (4);
    act ([this] { tglMetro.setToggleState (true, juce::sendNotification); sldCount.setValue (4); }, 100);
    hold (10);

    scene ("10-exportar", TRANS ("Exportar mix (musica + voce) ou salvar so o som limpo"), &btnExport);
    hold (12);

    juce::Timer::callAfterDelay (1200, [this] { runDemoStep(); });
}

// ---------------- analise automatica: BPM, batidas e tom ----------------
void MainComponent::analyseMusic()
{
    const auto& b = engine.getBacking();
    if (b.getNumSamples() == 0) return;
    auto copy = std::make_shared<juce::AudioBuffer<float>> (b);   // copia rapida; o resto roda em segundo plano
    const double sr = engine.getSampleRate();
    const int gen = ++analysisGen;
    const bool haveBeats = engine.hasBeats();   // batidas.json do Separador tem prioridade
    engine.musicInfo.clear();
    engine.busyTitle = TRANS ("Analisando tom e andamento...");
    engine.busyDetail = TRANS ("descobrindo BPM, batidas e escala");
    engine.busyFraction = 2.0f;
    analysing = true;
    auto alive = analysisAlive;
    juce::Thread::launch ([this, copy, sr, gen, haveBeats, alive]
    {
        double dsr = 0;
        auto mono = analysis::downmix (copy->getArrayOfReadPointers(), copy->getNumChannels(), copy->getNumSamples(), sr, dsr);
        auto res = analysis::analyse (mono, dsr);
        juce::MessageManager::callAsync ([this, res, gen, haveBeats, alive]
        {
            if (! *alive || gen != analysisGen) return;
            analysing = false;
            engine.busyFraction = -1.0f;
            if (! haveBeats) applyAnalysis (res);
            else { auto r2 = res; r2.beats.clear(); r2.bpm = 0; r2.tempoReliable = true; applyAnalysis (r2); }
        });
    });
}

void MainComponent::applyAnalysis (const analysis::Result& r)
{
    if (! r.beats.empty() && ! r.tempoReliable)
    {
        engine.setBeats ({});
        engine.tempoUnknown = true;
        lblBpm.setText ("BPM ?", juce::dontSendNotification);
        engine.musicInfo = (r.keyRoot >= 0 ? TRANS ("Tom: ") + r.keyName() + "   |   " : juce::String())
                         + TRANS ("Andamento nao identificado (musica sem tempo fixo)");
        return;
    }
    engine.tempoUnknown = false;
    if (! r.beats.empty())
    {
        engine.setBeats (r.beats);
        sldBpm.setValue (std::round (r.bpm * 100.0) / 100.0, juce::sendNotification);
        lblBpm.setText (TRANS ("BPM auto"), juce::dontSendNotification);
    }
    engine.musicInfo = r.keyRoot >= 0 ? TRANS ("Tom: ") + r.keyName() + "   |   " + r.scaleHint()
                                      + "   |   " + juce::String (sldBpm.getValue(), 2).replaceCharacter ('.', ',') + " BPM" : juce::String();
    lblKey.setText ({}, juce::dontSendNotification);
}

// ---------------- abrir musica ou sessao do Separador ----------------
void MainComponent::openFile (const juce::File& f)
{
    // tudo o que e pesado roda em segundo plano: a tela nunca trava
    const int gen = ++loadGen;
    loading = true;
    engine.stop();
    engine.musicInfo.clear();
    engine.busyTitle = TRANS ("Carregando os audios...");
    engine.busyDetail = f.getFileNameWithoutExtension();
    engine.busyFraction = 0.0f;
    updateButtons();
    auto alive = analysisAlive;
    const double sr = engine.getSampleRate();
    juce::Thread::launch ([this, f, gen, sr, alive]
    {
        auto prog = [this, gen, alive] (int d, int n)
        {
            juce::MessageManager::callAsync ([this, gen, alive, d, n]
            {
                if (*alive && gen == loadGen)
                {
                    engine.busyFraction = n > 0 ? (float) d / (float) n : 0.0f;
                    engine.busyDetail = n > 1 ? tr ("%1 de %2 faixas prontas", juce::String (d), juce::String (n)) : juce::String (TRANS ("lendo o arquivo..."));
                }
            });
        };
        auto P = std::make_shared<AudioEngine::Prepared> (AudioEngine::prepare (f, sr, prog));
        juce::MessageManager::callAsync ([this, f, gen, alive, P]
        {
            if (! *alive || gen != loadGen) return;
            loading = false;
            engine.busyFraction = -1.0f;
            if (! P->ok)
            {
                engine.musicInfo.clear();
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, TRANS ("Abrir"), P->err);
                return;
            }
            engine.commit (std::move (*P));
            engine.cursorSec = reopenCursor >= 0.0 ? reopenCursor : 0.0;   // reaberta depois de juntar: fica onde estava
            reopenCursor = -1.0;
            engine.setPositionSeconds (engine.cursorSec);
            currentMusic = f;
            loadTabFor (f);
            loadBeatsFor (f);
            analyseMusic();
            updateButtons();
        });
    });
}

// ---------------- linha de faixas: liga/desliga e volume de cada instrumento ----------------
void MainComponent::rebuildStemStrip()
{
    seenStems = engine.stemsVersion;
    for (auto& s : stemUI) { removeChildComponent (&s->on); removeChildComponent (&s->vol); removeChildComponent (&s->db); }
    stemUI.clear();
    for (int i = 0; i < engine.getNumStems(); ++i)
    {
        auto& st = engine.getStem (i);
        auto ui = std::make_unique<StemUI>();
        ui->on.setButtonText (TRANS (st.name));
        const auto col = palette::forInstrument (st.name);
        ui->on.setClickingTogglesState (true);
        ui->on.setColour (juce::TextButton::buttonOnColourId, col);
        ui->on.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff15121f));
        ui->on.setColour (juce::TextButton::textColourOnId, col.getPerceivedBrightness() > 0.55f ? juce::Colours::black : juce::Colours::white);
        ui->on.setColour (juce::TextButton::textColourOffId, col.withAlpha (0.6f));
        ui->on.getProperties().set ("glow", (juce::int64) col.getARGB());
        ui->vol.setColour (juce::Slider::trackColourId, col.withAlpha (0.8f));
        ui->vol.setColour (juce::Slider::thumbColourId, col);
        ui->on.setToggleState (! st.mute, juce::dontSendNotification);
        ui->on.setTooltip (tr ("Liga/desliga %1 na musica de fundo. Desligue o instrumento que voce vai tocar. Botao direito: juntar com outro instrumento (quando o separador confundiu um com o outro).", TRANS (st.name)));
        ui->on.onClick = [this, i] { engine.getStem (i).mute = ! stemUI[(size_t) i]->on.getToggleState(); };
        ui->on.onRightClick = [this, i] { stemMenu (i); };
        ui->vol.setSliderStyle (juce::Slider::LinearHorizontal);
        ui->vol.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        ui->vol.setColour (juce::Slider::backgroundColourId, juce::Colour (0xff2a2545));
        ui->vol.setRange (0.0, 1.5, 0.01);
        ui->personal = st.gain.load();
        const float shown = juce::jlimit (0.0f, 1.5f, ui->personal * juce::Decibels::decibelsToGain ((float) masterDb, -100.0f));
        ui->vol.setValue (shown, juce::dontSendNotification);
        st.gain = shown;
        ui->vol.setDoubleClickReturnValue (true, 1.0);
        ui->vol.setTooltip (tr ("Volume de %1 (duplo clique volta ao normal)", TRANS (st.name)));
        ui->vol.onValueChange = [this, i]
        {
            auto& u = *stemUI[(size_t) i];
            engine.getStem (i).gain = (float) u.vol.getValue();
            const float mk = juce::Decibels::decibelsToGain ((float) masterDb, -100.0f);
            u.personal = mk > 0.0f ? (float) u.vol.getValue() / mk : (float) u.vol.getValue();
            refreshDbLabels();
        };
        styleDbLabel (ui->db);
        addAndMakeVisible (ui->on);
        addAndMakeVisible (ui->vol);
        addAndMakeVisible (ui->db);
        stemUI.push_back (std::move (ui));
    }
    applyMaster();
    resized();
}

// ---------------- juntar / separar de novo instrumentos da sessao (.prisma) ----------------
void MainComponent::stemMenu (int i)
{
    if (i >= engine.getNumStems()) return;
    juce::PopupMenu m;
    const auto nome = engine.getStem (i).name;
    m.addSectionHeader (TRANS (nome));
    const bool sessao = currentMusic.hasFileExtension ("prisma") && ! isBusy();
    juce::PopupMenu juntar;
    for (int j = 0; j < engine.getNumStems(); ++j)
        if (j != i) juntar.addItem (100 + j, TRANS (engine.getStem (j).name));
    m.addSubMenu (TRANS ("Juntar com..."), juntar, sessao);
    bool juntada = false;
    if (sessao)
        if (auto* fx = juce::JSON::parse (currentMusic)["faixas"].getArray(); fx != nullptr && i < fx->size())
            juntada = fx->getReference (i)["junta"].isArray();
    m.addItem (2, TRANS ("Separar de novo (desfazer a juncao)"), juntada);
    m.addItem (3, TRANS ("Renomear..."), sessao);
    if (! currentMusic.hasFileExtension ("prisma"))
        m.addItem (0, TRANS ("(juntar so funciona em musica separada pelo Separador)"), false);
    juce::Component::SafePointer<MainComponent> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safe, i] (int r)
    {
        if (safe == nullptr || r == 0) return;
        if (r == 2) safe->unmergeStem (i);
        else if (r == 3) safe->renameStem (i);
        else if (r >= 100) safe->mergeStems (i, r - 100);
    });
}

// le o .prisma, aplica a mudanca (em segundo plano, pode escrever audio), grava e reabre a sessao
void MainComponent::rewriteSession (std::function<juce::String (juce::Array<juce::var>&, const juce::File&)> change,
                                    const juce::String& title)
{
    const auto sess = currentMusic;
    if (! sess.hasFileExtension ("prisma") || isBusy()) return;
    loading = true;
    engine.stop();
    engine.busyTitle = title;
    engine.busyDetail = TRANS ("um momento");
    engine.busyFraction = 2.0f;
    reopenCursor = engine.cursorSec;
    auto alive = analysisAlive;
    juce::Thread::launch ([this, sess, change, alive]
    {
        auto v = juce::JSON::parse (sess);
        juce::String err;
        if (auto* fx = v["faixas"].getArray())
        {
            err = change (*fx, sess.getParentDirectory());
            if (err.isEmpty())
            {
                sess.copyFileTo (sess.withFileExtension ("prisma.bak"));   // copia de seguranca
                if (! sess.replaceWithText (juce::JSON::toString (v)))
                    err = TRANS ("Nao consegui salvar a sessao.");
            }
        }
        else err = TRANS ("Sessao invalida.");
        juce::MessageManager::callAsync ([this, sess, err, alive]
        {
            if (! *alive) return;
            loading = false;
            engine.busyFraction = -1.0f;
            if (err.isNotEmpty())
            {
                reopenCursor = -1.0;
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, TRANS ("Juntar instrumentos"), err);
                return;
            }
            openFile (sess);
        });
    });
}

void MainComponent::mergeStems (int a, int b)
{
    if (a == b) return;
    const auto na = engine.getStem (a).name, nb = engine.getStem (b).name;
    rewriteSession ([a, b] (juce::Array<juce::var>& fx, const juce::File& dir) -> juce::String
    {
        if (a >= fx.size() || b >= fx.size()) return TRANS ("A sessao mudou; abra a musica de novo.");
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        auto ler = [&] (const juce::var& e, juce::AudioBuffer<float>& buf, double& sr) -> bool
        {
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (dir.getChildFile (e["arquivo"].toString())));
            if (r == nullptr) return false;
            sr = r->sampleRate;
            buf.setSize (2, (int) r->lengthInSamples);
            r->read (&buf, 0, (int) r->lengthInSamples, 0, true, true);
            return true;
        };
        juce::AudioBuffer<float> A, B;
        double srA = 0, srB = 0;
        if (! ler (fx[a], A, srA) || ! ler (fx[b], B, srB)) return TRANS ("Nao consegui ler as faixas.");
        if (srA != srB) return TRANS ("As faixas tem taxas de amostragem diferentes.");
        const int len = juce::jmax (A.getNumSamples(), B.getNumSamples());
        juce::AudioBuffer<float> M (2, len);
        M.clear();
        for (int ch = 0; ch < 2; ++ch)
        {
            M.addFrom (ch, 0, A, ch, 0, A.getNumSamples());
            M.addFrom (ch, 0, B, ch, 0, B.getNumSamples());
        }
        if (const float pk = M.getMagnitude (0, len); pk > 0.99f) M.applyGain (0.99f / pk);   // nao estoura
        // o nome que fica e o do instrumento clicado ("Guitarra"); o arquivo leva todos os nomes juntados
        const auto nome = fx[a]["nome"].toString();
        juce::StringArray todos;
        for (auto* e : { &fx.getReference (a), &fx.getReference (b) })
        {
            if (auto* j = (*e)["junta"].getArray()) for (auto& x : *j) todos.add (x["nome"].toString());
            else todos.add ((*e)["nome"].toString());
        }
        const auto rel = juce::File (dir.getChildFile (fx[a]["arquivo"].toString().replaceCharacter ('\\', '/'))).getParentDirectory()
                             .getChildFile (juce::File::createLegalFileName ("juntas - " + todos.joinIntoString (" + ")) + ".wav");
        rel.deleteFile();
        std::unique_ptr<juce::OutputStream> os (rel.createOutputStream());
        if (os == nullptr) return TRANS ("Nao consegui gravar a faixa juntada.");
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), srA, 2, 24, {}, 0));
        if (w == nullptr) return TRANS ("Nao consegui gravar a faixa juntada.");
        os.release();
        w->writeFromAudioSampleBuffer (M, 0, len);
        w.reset();
        // guarda as originais para poder separar de novo
        juce::Array<juce::var> orig;
        for (auto* e : { &fx.getReference (a), &fx.getReference (b) })
        {
            if (auto* j = (*e)["junta"].getArray()) orig.addArray (*j);
            else orig.add (*e);
        }
        auto* o = new juce::DynamicObject();
        o->setProperty ("nome", nome);
        o->setProperty ("arquivo", rel.getRelativePathFrom (dir).replaceCharacter ('\\', '/'));
        o->setProperty ("mudo", (bool) fx[a]["mudo"] && (bool) fx[b]["mudo"]);
        o->setProperty ("junta", orig);
        // faixa de uma juncao anterior que acabou de entrar nesta: nao serve mais
        for (auto* e : { &fx.getReference (a), &fx.getReference (b) })
            if ((*e)["junta"].isArray())
                if (auto old = dir.getChildFile ((*e)["arquivo"].toString().replaceCharacter ('\\', '/')); old != rel) old.deleteFile();
        fx.set (a, juce::var (o));
        fx.remove (b);
        return {};
    }, tr ("Juntando %1 com %2...", TRANS (na), TRANS (nb)));
}

void MainComponent::renameStem (int i)
{
    if (i >= engine.getNumStems() || ! currentMusic.hasFileExtension ("prisma")) return;
    auto* w = new juce::AlertWindow (TRANS ("Renomear"), TRANS ("Qual o nome deste instrumento?"), juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("nome", engine.getStem (i).name);
    w->addButton (TRANS ("Salvar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton (TRANS ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<MainComponent> safe (this);
    const auto sess = currentMusic;
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w, i, sess] (int r)
    {
        if (r != 1 || safe == nullptr || safe->currentMusic != sess || i >= safe->engine.getNumStems()) return;
        const auto novo = w->getTextEditorContents ("nome").trim().substring (0, 40);
        if (novo.isEmpty()) return;
        auto v = juce::JSON::parse (sess);
        if (auto* fx = v["faixas"].getArray(); fx != nullptr && i < fx->size())
            if (auto* o = fx->getReference (i).getDynamicObject())
            {
                o->setProperty ("nome", novo);
                sess.replaceWithText (juce::JSON::toString (v));
            }
        safe->engine.getStem (i).name = novo;
        if (i < (int) safe->stemUI.size()) safe->stemUI[(size_t) i]->on.setButtonText (novo);
        safe->wave.repaint();
    }), true);
}

void MainComponent::unmergeStem (int a)
{
    rewriteSession ([a] (juce::Array<juce::var>& fx, const juce::File& dir) -> juce::String
    {
        if (a >= fx.size()) return TRANS ("A sessao mudou; abra a musica de novo.");
        auto* orig = fx[a]["junta"].getArray();
        if (orig == nullptr) return TRANS ("Esse instrumento nao foi juntado.");
        const auto copia = *orig;
        dir.getChildFile (fx[a]["arquivo"].toString()).deleteFile();
        fx.remove (a);
        for (int k = 0; k < copia.size(); ++k) fx.insert (a + k, copia[k]);
        // volta cada faixa para o lugar original (os arquivos do Separador comecam com 01, 02...)
        auto ordem = [] (const juce::var& e)
        {
            auto chave = [] (const juce::var& x) { const auto n = juce::File (x["arquivo"].toString().replaceCharacter ('\\', '/')).getFileName();
                                                   return n.containsOnly ("0123456789") || ! juce::CharacterFunctions::isDigit (n[0]) ? 99 : n.getIntValue(); };
            int k = chave (e);
            if (auto* j = e["junta"].getArray()) for (auto& x : *j) k = juce::jmin (k, chave (x));
            return k;
        };
        std::stable_sort (fx.begin(), fx.end(), [&] (const juce::var& x, const juce::var& y) { return ordem (x) < ordem (y); });
        return {};
    }, TRANS ("Separando de novo..."));
}

// ---------------- logo (docs/logo.png) e foto da tela ----------------
juce::Image MainComponent::findLogo() { return findImage ("logo.png"); }

juce::Image MainComponent::findImage (const juce::String& name)
{
    // embutidas no programa (docs/*.png): nunca somem, em qualquer PC
    int size = 0;
    if (auto* data = BinaryData::getNamedResource (name.replaceCharacter ('.', '_').toRawUTF8(), size))
        if (auto img = juce::ImageCache::getFromMemory (data, size); img.isValid())
            return img;
    const auto exeDir = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory();
    for (auto f : { exeDir.getChildFile (name),
                    exeDir.getChildFile ("../../../docs/" + name),
                    juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Prisma Strings/" + name) })
        if (f.existsAsFile())
            if (auto img = juce::ImageFileFormat::loadFrom (f); img.isValid())
                return img;
    return {};
}

void MainComponent::snapshotTo (const juce::File& png)
{
    auto img = createComponentSnapshot (getLocalBounds(), true, 1.0f);
    png.deleteFile();
    if (auto os = png.createOutputStream()) juce::PNGImageFormat().writeImageToStream (img, *os);
    // junto: onde fica cada controle (para os videos/manual apontarem certinho)
    juce::Array<juce::var> list;
    std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
    {
        for (auto* ch : c.getChildren())
        {
            if (! ch->isVisible()) continue;
            juce::String txt;
            if (auto* b = dynamic_cast<juce::Button*> (ch)) txt = b->getButtonText();
            else if (auto* cb = dynamic_cast<juce::ComboBox*> (ch)) txt = "combo:" + cb->getText();
            else if (auto* l = dynamic_cast<juce::Label*> (ch)) txt = "label:" + l->getText();
            else if (dynamic_cast<juce::Slider*> (ch) != nullptr) txt = "slider";
            else txt = "comp:" + juce::String (typeid (*ch).name());
            auto r = getLocalArea (ch->getParentComponent(), ch->getBounds());
            auto* o = new juce::DynamicObject();
            o->setProperty ("t", txt); o->setProperty ("x", r.getX()); o->setProperty ("y", r.getY());
            o->setProperty ("w", r.getWidth()); o->setProperty ("h", r.getHeight());
            list.add (juce::var (o));
            walk (*ch);
        }
    };
    walk (*this);
    png.withFileExtension ("json").replaceWithText (juce::JSON::toString (juce::var (list)));
}

// ---------------- visual neon: cada botao com uma cor viva ----------------
void MainComponent::applyNeonStyle()
{
    setLookAndFeel (&neon);
    auto paint = [] (juce::TextButton& b, juce::uint32 argb)
    {
        const juce::Colour c (argb);
        b.setColour (juce::TextButton::buttonColourId, c);
        b.setColour (juce::TextButton::buttonOnColourId, c);
        const auto txt = c.getPerceivedBrightness() > 0.55f ? juce::Colours::black : juce::Colours::white;
        b.setColour (juce::TextButton::textColourOffId, txt);
        b.setColour (juce::TextButton::textColourOnId, txt);
        b.getProperties().set ("glow", (juce::int64) c.brighter (0.6f).getARGB());
    };
    paint (btnPlay, 0xff00e676);     paint (btnRec, 0xffff1744);      paint (btnHome, 0xff00e5ff);
    paint (btnMusic, 0xffff9100);    paint (btnSep, 0xffff2bd6);      paint (btnAudio, 0xff2979ff);
    paint (btnGuide, 0xffffea00);     paint (btnMedley, 0xffd500f9);    paint (btnMetroOnly, 0xff18ffff);   paint (btnTuner, 0xff39e05a);   paint (btnLoop, 0xffffa31a);
    paint (btnBpmDown, 0xff00e5ff);  paint (btnBpmUp, 0xff00e5ff);
    paint (btnErase, 0xffff5252);    paint (btnUndo, 0xffffc400);     paint (btnLeft, 0xff18ffff);
    paint (btnRight, 0xff18ffff);    paint (btnFit, 0xff1de9b6);      paint (btnClear, 0xffff4081);
    paint (btnExportDI, 0xff7c4dff); paint (btnExport, 0xff00b0ff);
    paint (btnNAM, 0xffff9100);      paint (btnIR, 0xff2979ff);       paint (btnResetTone, 0xffb388ff);
    paint (btnMoreTones, 0xff39e05a);   paint (btnLang, 0xff8a7dff);   paint (btnDonate, 0xffff3d8b);

    for (auto* t : { &tglMetro, &tglMonitor, &tglNAM, &tglIR })
    {
        t->setColour (juce::ToggleButton::tickColourId, juce::Colour (0xff00e676));
        t->setColour (juce::ToggleButton::textColourId, juce::Colours::white);
    }
    {
        const juce::Colour mc (0xffe0f7ff);
        btnClick.setColour (juce::TextButton::buttonOnColourId, mc);
        btnClick.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff15121f));
        btnClick.setColour (juce::TextButton::textColourOnId, juce::Colours::black);
        btnClick.setColour (juce::TextButton::textColourOffId, mc.withAlpha (0.6f));
        btnClick.getProperties().set ("glow", (juce::int64) juce::Colour (0xff18ffff).getARGB());
        sldClick.setColour (juce::Slider::trackColourId, mc);
        sldClick.setColour (juce::Slider::thumbColourId, juce::Colour (0xff18ffff));
        sldClick.setColour (juce::Slider::backgroundColourId, juce::Colour (0xff2a2545));
    }
    lblBacking.setText (TRANS ("MUSICA (todos)"), juce::dontSendNotification);
    lblBacking.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    lblBacking.setColour (juce::Label::textColourId, juce::Colour (0xffffea00));
    sldBacking.setColour (juce::Slider::trackColourId, juce::Colour (0xffffea00));
    sldBacking.setColour (juce::Slider::thumbColourId, juce::Colour (0xffffffff));
    sldBacking.setTooltip (TRANS ("Volume de TODOS os instrumentos da musica de uma vez. Abaixe para o seu instrumento ficar na frente."));
    lblTime.setColour (juce::Label::textColourId, juce::Colour (0xff00e5ff));
    for (auto* l : { &lblBpm, &lblCount, &lblInput }) l->setColour (juce::Label::textColourId, juce::Colours::white);
}

// ---------------- timbres favoritos ----------------
void MainComponent::refreshFavs()
{
    auto* s = props.getUserSettings();
    for (int i = 0; i < 6; ++i)
    {
        auto& b = fav[i];
        const auto col = palette::rainbow (i);
        const bool has = s->containsKey (favKey (i));
        const auto v = juce::JSON::parse (s->getValue (favKey (i)));
        b.setButtonText (has ? juce::String (i + 1) + "  " + v["nome"].toString() : juce::String (i + 1) + "  " + TRANS ("+ salvar favorito"));
        b.setClickingTogglesState (false);
        b.setToggleState (i == activeFav, juce::dontSendNotification);
        b.setColour (juce::TextButton::buttonColourId, has ? (i == activeFav ? col : col.withAlpha (0.35f)) : juce::Colour (0xff15121f));
        b.setColour (juce::TextButton::textColourOffId, has ? (i == activeFav ? juce::Colours::black : juce::Colours::white) : col.withAlpha (0.7f));
        b.getProperties().set ("glow", (juce::int64) col.getARGB());
        b.setTooltip (has ? tr ("Favorito %1", juce::String (i + 1)) + ": " + v["nome"].toString()
                            + "\n" + TRANS ("Amp") + ": " + juce::File (v["nam"].toString()).getFileNameWithoutExtension()
                            + "\n" + TRANS ("Caixa") + ": " + juce::File (v["ir"].toString()).getFileNameWithoutExtension()
                            + "\n" + tr ("Clique ou tecla %1 para carregar. Botao direito: salvar por cima, renomear, limpar.", juce::String (i + 1))
                          : TRANS ("Clique para guardar o timbre atual aqui (amp, caixa, botoes e ruido)."));
    }
}

void MainComponent::saveFav (int i, const juce::String& name)
{
    auto* s = props.getUserSettings();
    juce::DynamicObject::Ptr o = new juce::DynamicObject();
    o->setProperty ("nome", name);
    o->setProperty ("nam", s->getValue ("nam"));
    o->setProperty ("ir", s->getValue ("ir"));
    const char* keys[] = { "ganho", "graves", "medios", "agudos", "brilho", "volume" };
    for (int k = 0; k < 6; ++k) o->setProperty (keys[k], knobs[k]->s.getValue());
    o->setProperty ("namOn", tglNAM.getToggleState());
    o->setProperty ("irOn", tglIR.getToggleState());
    o->setProperty ("ruido", cmbNoise.getSelectedId() - 1);
    s->setValue (favKey (i), juce::JSON::toString (juce::var (o.get()), true));
    props.saveIfNeeded();
    activeFav = i;
    refreshFavs();
}

void MainComponent::loadFav (int i)
{
    const auto v = juce::JSON::parse (props.getUserSettings()->getValue (favKey (i)));
    if (! v.isObject()) return;
    if (juce::File f (v["nam"].toString()); f.existsAsFile()) loadNAMFile (f);
    if (juce::File f (v["ir"].toString()); f.existsAsFile()) loadIRFile (f);
    const char* keys[] = { "ganho", "graves", "medios", "agudos", "brilho", "volume" };
    for (int k = 0; k < 6; ++k) knobs[k]->s.setValue ((double) v[keys[k]], juce::dontSendNotification);
    tglNAM.setToggleState ((bool) v["namOn"], juce::dontSendNotification);
    tglIR.setToggleState ((bool) v["irOn"], juce::dontSendNotification);
    cmbNoise.setSelectedId ((int) v["ruido"] + 1, juce::dontSendNotification);
    pushTone();
    activeFav = i;
    refreshFavs();
}

void MainComponent::favClicked (int i)
{
    if (! props.getUserSettings()->containsKey (favKey (i)))
    {   // vazio: guarda o timbre atual com um nome automatico (amp + caixa)
        auto amp = lblNAM.getText(), cab = lblIR.getText();
        juce::String nome = (engine.liveTone().hasModel() ? amp.substring (0, 18) : juce::String (TRANS ("Sem amp")))
                          + (engine.liveTone().hasIR() ? " + " + cab.substring (0, 14) : juce::String());
        saveFav (i, nome.trim());
    }
    else
        loadFav (i);
}

void MainComponent::favMenu (int i)
{
    const bool has = props.getUserSettings()->containsKey (favKey (i));
    juce::PopupMenu m;
    m.addSectionHeader (tr ("Favorito %1", juce::String (i + 1)));
    m.addItem (1, TRANS ("Salvar o timbre atual aqui"));
    m.addItem (2, TRANS ("Renomear..."), has);
    m.addItem (3, TRANS ("Limpar"), has);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&fav[i]), [this, i] (int r)
    {
        auto* s = props.getUserSettings();
        const auto v = juce::JSON::parse (s->getValue (favKey (i)));
        if (r == 1) saveFav (i, v["nome"].toString().isNotEmpty() ? v["nome"].toString() : tr ("Favorito %1", juce::String (i + 1)));
        if (r == 3) { s->removeValue (favKey (i)); if (activeFav == i) activeFav = -1; refreshFavs(); }
        if (r == 2)
        {
            auto* w = new juce::AlertWindow (tr ("Renomear favorito %1", juce::String (i + 1)), TRANS ("Nome do timbre:"), juce::MessageBoxIconType::NoIcon);
            w->addTextEditor ("nome", v["nome"].toString());
            w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
            w->addButton (TRANS ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
            w->enterModalState (true, juce::ModalCallbackFunction::create ([this, i, w] (int res)
            {
                if (res == 1)
                {
                    auto obj = juce::JSON::parse (props.getUserSettings()->getValue (favKey (i)));
                    if (auto* d = obj.getDynamicObject())
                    {
                        d->setProperty ("nome", w->getTextEditorContents ("nome").trim().substring (0, 30));
                        props.getUserSettings()->setValue (favKey (i), juce::JSON::toString (obj, true));
                        refreshFavs();
                    }
                }
            }), true);
        }
    });
}

// ---------------- braco + tablatura: acha/gera a tablatura da musica aberta ----------------
juce::File MainComponent::songFolder (const juce::File& music)
{
    auto dir = music.getParentDirectory();
    if (dir.getFileName().equalsIgnoreCase ("faixas separadas")) dir = dir.getParentDirectory();
    return dir;
}

juce::File MainComponent::findBassStem (const juce::File& music)
{
    return findStem (music, tabInstruments()[0].faixa);
}

// faixa separada de um instrumento ("baixo", "guitarra"...) da musica aberta
juce::File MainComponent::findStem (const juce::File& music, const juce::String& keyword)
{
    const auto dir = songFolder (music);
    if (music.hasFileExtension ("prisma"))
        if (auto* arr = juce::JSON::parse (music)["faixas"].getArray())
            for (auto& t : *arr)
                if (t["nome"].toString().containsIgnoreCase (keyword))
                {
                    auto f = dir.getChildFile (t["arquivo"].toString().replaceCharacter ('\\', '/'));
                    if (f.existsAsFile()) return f;
                }
    for (auto& f : dir.getChildFile ("faixas separadas").findChildFiles (juce::File::findFiles, false, "*.wav"))
        if (f.getFileName().containsIgnoreCase (keyword)) return f;
    return {};
}

juce::File MainComponent::stemFor (const juce::File& music, const TabInstrument& ins)
{
    auto f = findStem (music, ins.faixa);
    if (! f.existsAsFile() && juce::String (ins.faixa2).isNotEmpty()) f = findStem (music, ins.faixa2);
    return f;
}

juce::File MainComponent::tabScript()
{
    const auto exeDir = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory();
    for (auto f : { exeDir.getChildFile ("tablatura.py"), paths::bundledTools().getChildFile ("tablatura.py"), exeDir.getChildFile ("../../../tools/tablatura.py"),
                    juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("separador-baixo/tablatura.py") })
        if (f.existsAsFile()) return f;
    return {};
}

juce::File MainComponent::pythonExe()
{
    auto f = paths::pythonExe();
    return f.existsAsFile() ? f : juce::File();
}

void MainComponent::loadTabFor (const juce::File& music)
{
    fret.setTab ({});
    if (music == juce::File()) return;
    const auto& ins = tabInstruments()[(size_t) fret.getInstrument()];
    const auto tabDir = songFolder (music).getChildFile ("tablatura");
    // " - baixo" e o nome das primeiras tablaturas (antes da escolha de instrumento): eram sempre baixo de 4 cordas
    const bool legacyOk = juce::String (ins.arquivo) == "baixo 4 cordas";
    for (auto& j : tabDir.findChildFiles (juce::File::findFiles, false, "*.json"))
        if (j.getFileNameWithoutExtension().endsWithIgnoreCase (" - " + juce::String (ins.arquivo))
            || (legacyOk && j.getFileNameWithoutExtension().endsWithIgnoreCase (" - baixo")))
        {
            auto t = Tablature::load (j);
            if (t.valid()) { t.instrumento = ins.nome; t.fretless = ins.fretless; fret.setTab (std::move (t)); return; }
        }
    const juce::String faixa (stemFor (music, ins).existsAsFile() && ! findStem (music, ins.faixa).existsAsFile() ? ins.faixa2 : ins.faixa);
    const bool hasStem = stemFor (music, ins).existsAsFile();
    const bool hasTools = pythonExe().existsAsFile() && tabScript().existsAsFile();
    if (! hasStem)
        fret.setCanGenerate (false, tr ("Esta musica nao tem a faixa de %1 separada. Separe a musica no Separador para ver a tablatura.", TRANS (faixa)));
    else if (! hasTools)
        fret.setCanGenerate (false, TRANS ("Para gerar a tablatura e preciso ter o Separador de Musicas instalado."));
    else
        fret.setCanGenerate (true, tr ("Ainda nao tem tablatura de %1 para esta musica. Clique para o Prisma ouvir a faixa de %2 e escrever onde tocar (leva uns 20 segundos).",
                                       TRANS (ins.nome).toLowerCase(), TRANS (faixa)));
}

void MainComponent::generateTab()
{
    if (tabBusy || currentMusic == juce::File()) return;
    const auto& ins = tabInstruments()[(size_t) fret.getInstrument()];
    const auto stem = stemFor (currentMusic, ins);
    const auto py = pythonExe(), script = tabScript();
    if (! stem.existsAsFile() || ! py.existsAsFile() || ! script.existsAsFile()) return;
    const auto dir = songFolder (currentMusic);
    const auto beats = dir.getChildFile ("batidas.json");
    auto tabDir = dir.getChildFile ("tablatura");
    tabDir.createDirectory();
    auto name = currentMusic.getFileNameWithoutExtension().upToFirstOccurrenceOf (" - separada", false, true);
    if (currentMusic.getParentDirectory().getFileName().equalsIgnoreCase ("faixas separadas")) name = dir.getFileName();
    const auto out = tabDir.getChildFile (name + " - " + ins.arquivo).getFullPathName();
    juce::StringArray cordas;
    for (int i = 0; i < (int) ins.cordas.size(); ++i)
        cordas.add (juce::String (ins.cordas[(size_t) i]) + (i == ins.soSolta ? "o" : ""));

    tabBusy = true;
    fret.setMessage (TRANS ("Ouvindo a faixa separada e escrevendo a tablatura..."));
    engine.busyTitle = tr ("Escrevendo a tablatura: %1...", TRANS (ins.nome).toLowerCase());
    engine.busyDetail = TRANS ("ouvindo nota por nota");
    engine.busyFraction = 2.0f;
    auto alive = analysisAlive;
    const auto music = currentMusic;
    juce::StringArray args { py.getFullPathName(), script.getFullPathName(), stem.getFullPathName(),
                             beats.existsAsFile() ? beats.getFullPathName() : juce::String ("-"), out,
                             cordas.joinIntoString (","), ins.nome, juce::String (ins.maxCasa), juce::String (ins.programa) };
    juce::Thread::launch ([this, args, alive, music]
    {
        juce::ChildProcess p;
        juce::String log;
        bool ok = p.start (args, juce::ChildProcess::wantStdOut | juce::ChildProcess::wantStdErr);
        if (ok) { log = p.readAllProcessOutput(); ok = p.waitForProcessToFinish (15 * 60 * 1000) && p.getExitCode() == 0; }
        juce::MessageManager::callAsync ([this, ok, log, alive, music]
        {
            if (! *alive) return;
            tabBusy = false;
            engine.busyFraction = -1.0f;
            if (music != currentMusic) return;
            loadTabFor (music);
            if (! ok)
                fret.setMessage (TRANS ("Nao consegui escrever a tablatura:") + "\n" + log.getLastCharacters (300));
        });
    });
}
// ---------------- MUSICA (todos): desloca todos os controles juntos ----------------
void MainComponent::applyMaster()
{
    const float mk = juce::Decibels::decibelsToGain ((float) masterDb, -100.0f);
    if (engine.getNumStems() > 0)
    {
        engine.backingGainDb = 0.0f;                    // o geral ja vai dentro de cada instrumento
        for (int i = 0; i < (int) stemUI.size() && i < engine.getNumStems(); ++i)
        {
            auto& u = *stemUI[(size_t) i];
            const float v = juce::jlimit (0.0f, 1.5f, u.personal * mk);
            u.vol.setValue (v, juce::dontSendNotification);
            engine.getStem (i).gain = v;
        }
    }
    else
        engine.backingGainDb = (float) masterDb;        // musica de um arquivo so: nao tem controles separados
    const double c = juce::jlimit (-40.0, 6.0, clickPersonalDb + masterDb);
    sldClick.setValue (c, juce::dontSendNotification);
    engine.clickGainDb = (float) c;
    refreshDbLabels();
}

void MainComponent::styleDbLabel (juce::Label& l)
{
    l.setFont (juce::FontOptions (12.5f, juce::Font::bold));
    l.setColour (juce::Label::textColourId, juce::Colours::white);
    l.setJustificationType (juce::Justification::centred);
    l.setBorderSize ({});
    l.setInterceptsMouseClicks (false, false);
}

void MainComponent::refreshDbLabels()
{
    auto txt = [] (double db) { return db <= -59.5 ? juce::String ("-inf dB")
                                                   : (db > 0.05 ? "+" : "") + juce::String (db, 1) + " dB"; };
    lblClickDb.setText (txt (sldClick.getValue()), juce::dontSendNotification);
    for (auto& s : stemUI)
        s->db.setText (txt (juce::Decibels::gainToDecibels ((float) s->vol.getValue(), -60.0f)), juce::dontSendNotification);
}

// ---------------- so metronomo: tocar/gravar so com o clique ----------------
void MainComponent::askMetronomeOnly()
{
    if (engine.isPlaying()) engine.stop();
    auto* w = new juce::AlertWindow (TRANS ("So metronomo"),
        TRANS ("Toque ou grave so com o clique, sem musica.") + "\n" + TRANS ("Depois de adicionar, o BPM la em cima continua mudando o andamento na hora."), juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("bpm", juce::String (sldBpm.getValue(), 2).trimCharactersAtEnd ("0").trimCharactersAtEnd ("."), TRANS ("BPM (andamento):"));
    juce::StringArray compassos { TRANS ("2 tempos (2/4)"), TRANS ("3 tempos (3/4 - valsa)"), TRANS ("4 tempos (4/4)"), TRANS ("5 tempos (5/4)"),
                                  TRANS ("6 tempos (6/8)"), TRANS ("7 tempos (7/8)"), TRANS ("Sem acento (todos iguais)") };
    w->addComboBox ("compasso", compassos, TRANS ("Compasso (o 1o tempo bipa diferente):"));
    const int bpbSalvo = props.getUserSettings()->getIntValue ("metroBpb", 4);
    w->getComboBoxComponent ("compasso")->setSelectedItemIndex (bpbSalvo >= 2 && bpbSalvo <= 7 ? bpbSalvo - 2 : 6);
    juce::StringArray bips;
    for (int i = 0; i <= 8; ++i) bips.add (i == 0 ? TRANS ("Sem contagem") : tr ("%1 bips", juce::String (i)));
    w->addComboBox ("contagem", bips, TRANS ("Contagem antes de gravar:"));
    w->getComboBoxComponent ("contagem")->setSelectedItemIndex (juce::jlimit (0, 8, (int) sldCount.getValue()));
    w->addButton (TRANS ("Adicionar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton (TRANS ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<MainComponent> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int r)
    {
        if (r != 1 || safe == nullptr) return;
        const double bpm = w->getTextEditorContents ("bpm").replaceCharacter (',', '.').getDoubleValue();
        const int ci = w->getComboBoxComponent ("compasso")->getSelectedItemIndex();
        const int bpb = ci >= 0 && ci <= 5 ? ci + 2 : 0;
        const int cnt = w->getComboBoxComponent ("contagem")->getSelectedItemIndex();
        safe->startMetronomeOnly (bpm > 0 ? bpm : safe->sldBpm.getValue(), bpb, juce::jmax (0, cnt));
    }), true);
}

void MainComponent::startMetronomeOnly (double bpm, int beatsPerBar, int countIn)
{
    bpm = juce::jlimit (30.0, 300.0, bpm);
    ++loadGen;                                   // cancela uma musica que ainda estivesse abrindo
    engine.startMetronomeOnly (5.0);
    engine.beatsPerBar = beatsPerBar;
    props.getUserSettings()->setValue ("metroBpb", beatsPerBar);
    sldBpm.setValue (bpm, juce::sendNotification);
    lblBpm.setText ("BPM", juce::dontSendNotification);
    sldCount.setValue (countIn, juce::sendNotification);
    tglMetro.setToggleState (true, juce::sendNotification);
    currentMusic = juce::File();
    engine.musicInfo.clear();
    engine.backingName = TRANS ("So metronomo") + "  -  " + juce::String (bpm, 2).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " BPM"
                       + (beatsPerBar > 1 ? "  -  " + tr ("%1 tempos", juce::String (beatsPerBar)) : juce::String());
    engine.cursorSec = 0.0;
    if (fret.isVisible()) { fret.setVisible (false); btnTab.setToggleState (false, juce::dontSendNotification); }
    lblStatus.setText (TRANS ("So metronomo: aperte Tocar para ouvir o clique ou Gravar para gravar em cima dele. A gravacao anterior volta com Desfazer."), juce::dontSendNotification);
    updateButtons();
    resized();
    repaint();
}