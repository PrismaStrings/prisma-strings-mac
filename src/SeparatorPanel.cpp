#include "SeparatorPanel.h"
#include "Paths.h"
#include "Palette.h"
#include "I18n.h"

static const juce::Colour kCard (0xff18152a), kRow (0xff231e3a), kText (0xffffffff), kSoft (0xffb9b4d0);

// ---------------- trabalho em segundo plano: roda o Python e repassa cada linha ----------------
struct SeparatorPanel::Worker : public juce::Thread
{
    Worker (SeparatorPanel& p, juce::StringArray a) : juce::Thread ("separador"), owner (&p), args (std::move (a)) {}
    ~Worker() override { proc.kill(); stopThread (4000); }

    void run() override
    {
        bool ok = proc.start (args, juce::ChildProcess::wantStdOut);
        std::string pending;
        char buf[1024];
        while (ok && ! threadShouldExit())
        {
            const int n = proc.readProcessOutput (buf, sizeof (buf));
            if (n <= 0) break;
            pending.append (buf, (size_t) n);
            size_t nl;
            while ((nl = pending.find ('\n')) != std::string::npos)
            {
                const auto line = juce::String::fromUTF8 (pending.data(), (int) nl).trimEnd();
                pending.erase (0, nl + 1);
                post ([line] (SeparatorPanel& s) { s.handleLine (line); });
            }
        }
        if (ok) ok = proc.waitForProcessToFinish (5000) && proc.getExitCode() == 0;
        post ([ok] (SeparatorPanel& s) { s.finished (ok); });
    }

    void post (std::function<void (SeparatorPanel&)> f)
    {
        juce::Component::SafePointer<SeparatorPanel> sp (owner.getComponent());
        juce::MessageManager::callAsync ([sp, f] { if (sp != nullptr) f (*sp); });
    }

    juce::Component::SafePointer<SeparatorPanel> owner;
    juce::StringArray args;
    juce::ChildProcess proc;
};

// ---------------- onde estao as coisas ----------------
juce::File SeparatorPanel::toolsDir()
{
    return paths::toolsDir();
}
juce::File SeparatorPanel::python() { return paths::pythonExe(); }
juce::File SeparatorPanel::script() { return toolsDir().getChildFile ("separador_cli.py"); }

juce::File SeparatorPanel::outputBase()
{
    // mesma regra do Separador: "pasta_saida.txt" ou "Musicas Separadas" na Area de Trabalho
    const auto cfg = toolsDir().getChildFile ("pasta_saida.txt");
    const auto txt = cfg.existsAsFile() ? cfg.loadFileAsString().trim() : juce::String();
    if (txt.isNotEmpty()) return juce::File (txt);
    return juce::File::getSpecialLocation (juce::File::userDesktopDirectory).getChildFile ("Musicas Separadas");
}

juce::String SeparatorPanel::shortName (const juce::File& src)
{
    auto n = src.getFileNameWithoutExtension();
    n = n.upToFirstOccurrenceOf (" [", false, false).upToFirstOccurrenceOf (" (", false, false).trim();
    n = n.removeCharacters ("<>:\"/\\|?*").trim();
    return n.isEmpty() ? juce::String ("musica") : n;
}

bool SeparatorPanel::alreadySeparated (const juce::File& src)
{
    const auto d = outputBase().getChildFile (shortName (src)).getChildFile ("faixas separadas");
    for (auto* f : { "01 Bateria.wav", "02 Baixo.wav", "03 Guitarra.wav", "04 Voz.wav", "05 Piano-Teclado.wav", "06 Outros.wav" })
        if (! d.getChildFile (f).existsAsFile()) return false;
    return true;
}

// ---------------- tela ----------------
static void colorir (juce::TextButton& b, juce::uint32 argb)
{
    const juce::Colour c (argb);
    b.setColour (juce::TextButton::buttonColourId, c);
    b.setColour (juce::TextButton::buttonOnColourId, c);
    const auto txt = c.getPerceivedBrightness() > 0.55f ? juce::Colours::black : juce::Colours::white;
    b.setColour (juce::TextButton::textColourOffId, txt);
    b.setColour (juce::TextButton::textColourOnId, txt);
    b.getProperties().set ("glow", (juce::int64) c.brighter (0.6f).getARGB());
}

SeparatorPanel::SeparatorPanel()
{
    setWantsKeyboardFocus (true);
    auto label = [this] (juce::Label& l, const juce::String& t, juce::Colour c = kText)
    {
        l.setText (t, juce::dontSendNotification);
        l.setColour (juce::Label::textColourId, c);
        l.setFont (juce::FontOptions (14.0f));
        addAndMakeVisible (l);
    };
    label (lblArq, TRANS ("Nenhuma musica escolhida"), kSoft);
    label (lblUrl, TRANS ("ou link do YouTube:"), kSoft);
    label (lblTom, TRANS ("Tom:"));
    label (lblCont, TRANS ("Contagem (bips):"));
    label (lblDest, TRANS ("Abrir em:"));
    label (lblStatus, "", kSoft);
    lblArq.setMinimumHorizontalScale (0.6f);

    addAndMakeVisible (edtUrl);
    edtUrl.setTextToShowWhenEmpty (TRANS ("cole aqui o link (https://...)"), kSoft.withAlpha (0.6f));
    edtUrl.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff120f20));
    edtUrl.setColour (juce::TextEditor::textColourId, kText);
    edtUrl.setColour (juce::TextEditor::outlineColourId, juce::Colour (0xff3a3358));
    edtUrl.setFont (juce::FontOptions (14.0f));
    edtUrl.onReturnKey = [this] { download(); };

    addAndMakeVisible (cmbTom);
    const juce::String tons[] = { TRANS ("Original"), TRANS ("-1/2 tom"), TRANS ("-1 tom"), TRANS ("-1 1/2 tom"), TRANS ("-2 tons"), TRANS ("+1/2 tom"), TRANS ("+1 tom") };
    for (int i = 0; i < 7; ++i) cmbTom.addItem (tons[i], i + 1);
    cmbTom.setSelectedId (1, juce::dontSendNotification);
    cmbTom.setTooltip (TRANS ("Muda o tom da musica (para tocar com afinacao mais baixa, por exemplo)."));

    addAndMakeVisible (tglMetro);
    tglMetro.setToggleState (true, juce::dontSendNotification);
    addAndMakeVisible (sldCont);
    sldCont.setSliderStyle (juce::Slider::IncDecButtons);
    sldCont.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 40, 24);
    sldCont.setRange (0, 64, 1);
    sldCont.setValue (4, juce::dontSendNotification);

    for (auto* t : { &tglMetro, &tglPrisma, &tglReaper })
    {
        t->setColour (juce::ToggleButton::tickColourId, juce::Colour (0xff00e676));
        t->setColour (juce::ToggleButton::textColourId, kText);
    }
    addAndMakeVisible (tglPrisma);
    addAndMakeVisible (tglReaper);
    tglPrisma.setRadioGroupId (77);
    tglReaper.setRadioGroupId (77);
    tglPrisma.setToggleState (true, juce::dontSendNotification);
    tglPrisma.onClick = tglReaper.onClick = [this] { updateTexts(); };

    for (auto* b : { &btnEscolher, &btnBaixar, &btnSoBaixar, &btnTudo, &btnBaixo, &btnBateria, &btnGuitarra, &btnVoz, &btnAbrir, &btnPasta, &btnFechar })
        addAndMakeVisible (b);
    colorir (btnEscolher, 0xffff9100);
    colorir (btnBaixar, 0xffff1744);
    colorir (btnSoBaixar, 0xff00b0ff);
    colorir (btnTudo, 0xffff2bd6);
    colorir (btnBaixo, palette::forInstrument ("baixo").getARGB());
    colorir (btnBateria, palette::forInstrument ("bateria").getARGB());
    colorir (btnGuitarra, palette::forInstrument ("guitarra").getARGB());
    colorir (btnVoz, palette::forInstrument ("voz").getARGB());
    colorir (btnAbrir, 0xff00e676);
    colorir (btnPasta, 0xff7c4dff);
    colorir (btnFechar, 0xff3a3358);

    btnEscolher.onClick = [this] { choose(); };
    btnBaixar.onClick = [this] { download(); };
    btnSoBaixar.onClick = [this] { download (true); };
    btnBaixar.setTooltip (TRANS ("Baixa a musica do link para separar aqui embaixo."));
    btnSoBaixar.setTooltip (TRANS ("So baixa a musica em MP3, sem separar e sem bip. Fica na pasta Downloads > Musicas do YouTube."));
    btnTudo.onClick = [this] { separate ("tudo"); };
    btnBaixo.onClick = [this] { separate ("bass"); };
    btnBateria.onClick = [this] { separate ("drums"); };
    btnGuitarra.onClick = [this] { separate ("guitar"); };
    btnVoz.onClick = [this] { separate ("vocals"); };
    btnFechar.onClick = [this] { closePanel(); };
    btnFechar.setTooltip (TRANS ("Fechar (Esc). Se estiver separando, continua por tras."));
    btnAbrir.onClick = [this]
    {
        if (! resultado.existsAsFile()) return;
        if (resultado.hasFileExtension ("mp3")) { resultado.startAsProcess(); return; }   // so baixou: toca no player do computador
        if (toPrisma() && ! resultado.hasFileExtension ("rpp") && onOpenInPrisma) { onOpenInPrisma (resultado); closePanel(); }
        else resultado.startAsProcess();
    };
    btnPasta.onClick = [this]
    {
        const auto d = outputBase().getChildFile (shortName (arquivo));
        (d.isDirectory() ? d : arquivo.getParentDirectory()).startAsProcess();
    };
    btnTudo.setTooltip (TRANS ("Separa a musica em 6 faixas: bateria, baixo, guitarra, voz, piano/teclado e outros."));
    for (auto* b : { &btnBaixo, &btnBateria, &btnGuitarra, &btnVoz })
        b->setTooltip (TRANS ("Cria um arquivo da musica SEM esse instrumento, para voce tocar no lugar dele."));

    updateTexts();
    setBusy (false);
}

SeparatorPanel::~SeparatorPanel() { worker.reset(); }
bool SeparatorPanel::isWorking() const { return worker != nullptr && worker->isThreadRunning(); }

void SeparatorPanel::updateTexts()
{
    btnTudo.setButtonText (toPrisma() ? TRANS ("Separar TODAS as linhas  -  abre aqui no Prisma, uma faixa por instrumento")
                                      : TRANS ("Separar TODAS as linhas  -  abre no Reaper, uma faixa por instrumento"));
    // no Prisma o metronomo e a contagem sao os do proprio Prisma
    for (auto* c : std::initializer_list<juce::Component*> { &tglMetro, &lblCont, &sldCont })
        c->setEnabled (! toPrisma() && ! isWorking());
    tglMetro.setTooltip (toPrisma() ? TRANS ("No Prisma o metronomo e o do proprio Prisma (botao Metronomo la em cima).")
                                    : TRANS ("Coloca o clique do metronomo junto da musica."));
}

void SeparatorPanel::show()
{
    if (! python().existsAsFile() || ! script().existsAsFile())
        lblStatus.setText (TRANS ("O Separador de Musicas nao esta instalado neste computador."), juce::dontSendNotification);
    else if (! isWorking() && lblStatus.getText().isEmpty())
        lblStatus.setText (TRANS ("Escolha uma musica do computador ou cole um link do YouTube."), juce::dontSendNotification);
    setVisible (true);
    toFront (true);
    grabKeyboardFocus();
}

void SeparatorPanel::closePanel() { setVisible (false); }

void SeparatorPanel::setFile (const juce::File& f)
{
    arquivo = f;
    lblArq.setText (f.getFileName(), juce::dontSendNotification);
    lblArq.setColour (juce::Label::textColourId, kText);
    lblStatus.setText (alreadySeparated (f) ? TRANS ("Essa ja foi separada antes: vai ser rapido.")
                                            : TRANS ("Pronto. A primeira separacao leva cerca de 1 minuto."), juce::dontSendNotification);
    setBusy (false);
}

void SeparatorPanel::setBusy (bool b)
{
    const bool tem = arquivo.existsAsFile();
    for (auto* c : { &btnTudo, &btnBaixo, &btnBateria, &btnGuitarra, &btnVoz })
        c->setEnabled (! b && tem);
    btnEscolher.setEnabled (! b);
    btnBaixar.setEnabled (! b);
    btnSoBaixar.setEnabled (! b);
    edtUrl.setEnabled (! b);
    cmbTom.setEnabled (! b);
    tglPrisma.setEnabled (! b);
    tglReaper.setEnabled (! b);
    btnAbrir.setEnabled (! b && resultado.existsAsFile());
    btnPasta.setEnabled (! b && tem);
    updateTexts();
    repaint();
}

void SeparatorPanel::choose()
{
    chooser = std::make_unique<juce::FileChooser> (TRANS ("Escolha a musica"),
        juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads"),
        "*.mp3;*.wav;*.flac;*.m4a;*.ogg;*.webm;*.aac;*.opus;*.mp4");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
                          {
                              if (fc.getResult().existsAsFile()) { resultado = juce::File(); setFile (fc.getResult()); }
                          });
}

void SeparatorPanel::download (bool soMusica)
{
    const auto url = edtUrl.getText().trim();
    if (! url.startsWith ("http"))
    {
        lblStatus.setText (TRANS ("Cole o link do YouTube no campo (comecando com https://)."), juce::dontSendNotification);
        return;
    }
    run ({ soMusica ? "so_baixar" : "baixar", url }, soMusica ? "so_baixar" : "baixar");
}

void SeparatorPanel::separate (const juce::String& acao)
{
    if (! arquivo.existsAsFile()) return;
    static const int semitons[] = { 0, -1, -2, -3, -4, 1, 2 };
    jobAcao = acao;
    run ({ "separar", arquivo.getFullPathName(), acao, juce::String (semitons[juce::jlimit (0, 6, cmbTom.getSelectedId() - 1)]),
           tglMetro.getToggleState() ? "1" : "0", juce::String ((int) sldCont.getValue()), toPrisma() ? "prisma" : "reaper" },
         "separar");
}

void SeparatorPanel::run (const juce::StringArray& a, const juce::String& kind)
{
    if (isWorking()) return;
    if (! python().existsAsFile() || ! script().existsAsFile())
    {
        lblStatus.setText (TRANS ("O Separador de Musicas nao esta instalado neste computador."), juce::dontSendNotification);
        return;
    }
    juce::StringArray args { python().getFullPathName(), script().getFullPathName() };
    args.addArray (a);
    jobKind = kind;
    gotError = false;
    progress = 0.0;
    lblStatus.setColour (juce::Label::textColourId, kText);
    lblStatus.setText (kind != "separar" ? TRANS ("Buscando o video...") : TRANS ("Comecando..."), juce::dontSendNotification);
    worker = std::make_unique<Worker> (*this, args);
    worker->startThread();
    setBusy (true);
}

void SeparatorPanel::handleLine (const juce::String& line)
{
    const auto tipo = line.upToFirstOccurrenceOf (" ", false, false);
    const auto v = line.fromFirstOccurrenceOf (" ", false, false);
    if (tipo == "MSG") lblStatus.setText (i18n::fromPython (v), juce::dontSendNotification);
    else if (tipo == "PROG") { progress = v.getIntValue() / 100.0; repaint (barArea); }
    else if (tipo == "BAIXADO")
    {
        resultado = juce::File();
        edtUrl.clear();
        arquivo = juce::File (v);
        lblArq.setText (arquivo.getFileName(), juce::dontSendNotification);
        lblArq.setColour (juce::Label::textColourId, kText);
    }
    else if (tipo == "FIM") resultado = juce::File (v);
    else if (tipo == "ERRO")
    {
        gotError = true;
        lblStatus.setColour (juce::Label::textColourId, juce::Colour (0xffff5252));
        lblStatus.setText (TRANS ("Deu erro: ") + v.upToFirstOccurrenceOf ("||", false, false).trim(), juce::dontSendNotification);
        lblStatus.setTooltip (v);
    }
}

void SeparatorPanel::finished (bool ok)
{
    worker.reset();
    progress = ok ? 1.0 : -1.0;
    setBusy (false);
    if (! ok)
    {
        if (! gotError)
        {
            lblStatus.setColour (juce::Label::textColourId, juce::Colour (0xffff5252));
            lblStatus.setText (jobKind != "separar" ? TRANS ("Nao consegui baixar esse link.") : TRANS ("Nao consegui separar essa musica."), juce::dontSendNotification);
        }
        return;
    }
    lblStatus.setColour (juce::Label::textColourId, juce::Colour (0xff00e676));
    if (jobKind == "so_baixar")
    {
        // so a musica: mostra onde ficou e abre a pasta com o arquivo marcado
        resultado = arquivo;
        lblStatus.setText (TRANS ("Pronto! MP3 salvo em Downloads > Musicas do YouTube."), juce::dontSendNotification);
        lblStatus.setTooltip (arquivo.getFullPathName());
        setBusy (false);
        if (arquivo.existsAsFile()) arquivo.revealToUser();
        return;
    }
    if (jobKind == "baixar")
    {
        lblStatus.setText (TRANS ("Baixado! Agora escolha o que fazer com a musica."), juce::dontSendNotification);
        setBusy (false);
        return;
    }
    // separou: no Prisma, ja abre sozinho
    if (resultado.existsAsFile() && toPrisma() && ! resultado.hasFileExtension ("rpp") && onOpenInPrisma)
    {
        onOpenInPrisma (resultado);
        closePanel();
    }
    else if (resultado.hasFileExtension ("rpp"))
        resultado.startAsProcess();
}

void SeparatorPanel::mouseDown (const juce::MouseEvent& e)
{
    if (! card.contains (e.getPosition())) closePanel();   // clicar fora fecha (o trabalho continua)
}

bool SeparatorPanel::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { closePanel(); return true; }
    return true;   // enquanto a tela esta aberta, as teclas nao vao para o Prisma por tras
}

void SeparatorPanel::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.62f));
    auto c = card.toFloat();
    // brilho colorido em volta do cartao
    for (int i = 4; i >= 1; --i)
    {
        g.setGradientFill (palette::titleGradient (c.getX(), c.getRight(), c.getY()));
        g.setOpacity (0.05f * i);
        g.fillRoundedRectangle (c.expanded ((float) (5 - i) * 3.0f), 18.0f);
    }
    g.setOpacity (1.0f);
    g.setColour (kCard);
    g.fillRoundedRectangle (c, 14.0f);
    g.setGradientFill (palette::titleGradient (c.getX(), c.getRight(), c.getY()));
    g.drawRoundedRectangle (c.reduced (1.0f), 14.0f, 2.0f);

    auto t = card.reduced (24, 0).withTrimmedTop (18).withHeight (40);
    g.setGradientFill (palette::titleGradient ((float) t.getX() + 120, (float) t.getRight() - 120, 0));
    g.setFont (juce::FontOptions (28.0f, juce::Font::bold));
    g.drawText (TRANS ("Baixar / Separar"), t, juce::Justification::centred);
    g.setColour (kSoft);
    g.setFont (juce::FontOptions (14.0f));
    g.drawText (TRANS ("Escolha uma musica e o que voce quer fazer com ela"), t.translated (0, 38).withHeight (20), juce::Justification::centred);

    g.setColour (kRow);
    for (auto r : { rowFile, rowUrl, rowOpts, rowDest })
        g.fillRoundedRectangle (r.toFloat(), 8.0f);

    // barra de progresso arco-iris
    auto b = barArea.toFloat();
    g.setColour (juce::Colour (0xff120f20));
    g.fillRoundedRectangle (b, 5.0f);
    if (progress > 0.0)
    {
        g.setGradientFill (palette::titleGradient (b.getX(), b.getRight(), b.getY()));
        g.fillRoundedRectangle (b.withWidth ((float) (b.getWidth() * juce::jlimit (0.0, 1.0, progress))), 5.0f);
    }
}

void SeparatorPanel::resized()
{
    card = getLocalBounds().withSizeKeepingCentre (juce::jmin (700, getWidth() - 40), juce::jmin (640, getHeight() - 30));
    auto r = card.reduced (24, 0);
    btnFechar.setBounds (card.getRight() - 44, card.getY() + 12, 32, 28);
    r.removeFromTop (90);

    rowFile = r.removeFromTop (52);
    {
        auto x = rowFile.reduced (10, 9);
        btnEscolher.setBounds (x.removeFromRight (180));
        lblArq.setBounds (x);
    }
    r.removeFromTop (10);
    rowUrl = r.removeFromTop (52);
    {
        auto x = rowUrl.reduced (10, 9);
        lblUrl.setBounds (x.removeFromLeft (130));
        btnSoBaixar.setBounds (x.removeFromRight (150));
        x.removeFromRight (6);
        btnBaixar.setBounds (x.removeFromRight (90));
        x.removeFromRight (8);
        edtUrl.setBounds (x.reduced (0, 2));
    }
    r.removeFromTop (10);
    rowOpts = r.removeFromTop (46);
    {
        auto x = rowOpts.reduced (10, 8);
        lblTom.setBounds (x.removeFromLeft (40));
        cmbTom.setBounds (x.removeFromLeft (130));
        x.removeFromLeft (20);
        tglMetro.setBounds (x.removeFromLeft (120));
        lblCont.setBounds (x.removeFromLeft (125));
        sldCont.setBounds (x.removeFromLeft (110));
    }
    r.removeFromTop (10);
    rowDest = r.removeFromTop (46);
    {
        auto x = rowDest.reduced (10, 8);
        lblDest.setBounds (x.removeFromLeft (80));
        tglPrisma.setBounds (x.removeFromLeft (170));
        tglReaper.setBounds (x.removeFromLeft (120));
    }
    r.removeFromTop (14);
    btnTudo.setBounds (r.removeFromTop (54));
    r.removeFromTop (8);
    {
        auto a = r.removeFromTop (40), b = r.removeFromTop (48).withTrimmedTop (8);
        btnBaixo.setBounds (a.removeFromLeft (a.getWidth() / 2 - 4)); a.removeFromLeft (8); btnBateria.setBounds (a);
        btnGuitarra.setBounds (b.removeFromLeft (b.getWidth() / 2 - 4)); b.removeFromLeft (8); btnVoz.setBounds (b);
    }
    r.removeFromTop (16);
    barArea = r.removeFromTop (10);
    r.removeFromTop (4);
    lblStatus.setBounds (r.removeFromTop (24));
    auto bottom = card.reduced (24, 0).removeFromBottom (58).withTrimmedBottom (18);
    btnAbrir.setBounds (bottom.removeFromLeft (bottom.getWidth() / 2 - 4));
    bottom.removeFromLeft (8);
    btnPasta.setBounds (bottom);
}
