#include <juce_gui_basics/juce_gui_basics.h>
#include "MainComponent.h"
#include "I18n.h"
#include "Palette.h"
#include "Pix.h"

#if JUCE_WINDOWS
// Barra de titulo do Windows (minimizar/maximizar/fechar) nas cores do Prisma, sem trocar por uma falsa:
// continua com o encaixe do Windows 11, arrastar, duplo clique etc.
#pragma comment (lib, "dwmapi.lib")
extern "C" __declspec (dllimport) long __stdcall DwmSetWindowAttribute (void*, unsigned long, const void*, unsigned long);
extern "C" __declspec (dllimport) int __stdcall ShowWindow (void*, int);
static void maximizarJanela (juce::Component& janela)
{
    if (auto* peer = janela.getPeer()) ShowWindow (peer->getNativeHandle(), 3);   // SW_MAXIMIZE
}
static void pintarBarraDoWindows (juce::Component& janela)
{
    auto* peer = janela.getPeer();
    if (peer == nullptr) return;
    auto* hwnd = peer->getNativeHandle();
    auto cor = [] (juce::uint32 argb) -> unsigned long   // ARGB do JUCE -> COLORREF (0x00BBGGRR)
    { return ((argb & 0xff) << 16) | (argb & 0xff00) | ((argb >> 16) & 0xff); };
    int escuro = 1, cantos = 2;                         // modo escuro + cantos arredondados
    unsigned long fundo = cor (0xff0d0b16), texto = cor (0xffe9e4ff), borda = cor (0xff8a7dff);
    DwmSetWindowAttribute (hwnd, 20, &escuro, sizeof (escuro));   // DWMWA_USE_IMMERSIVE_DARK_MODE
    DwmSetWindowAttribute (hwnd, 33, &cantos, sizeof (cantos));   // DWMWA_WINDOW_CORNER_PREFERENCE
    DwmSetWindowAttribute (hwnd, 34, &borda,  sizeof (borda));    // DWMWA_BORDER_COLOR
    DwmSetWindowAttribute (hwnd, 35, &fundo,  sizeof (fundo));    // DWMWA_CAPTION_COLOR
    DwmSetWindowAttribute (hwnd, 36, &texto,  sizeof (texto));    // DWMWA_TEXT_COLOR
}
#else
static void pintarBarraDoWindows (juce::Component&) {}
// Mac/Linux: ocupa a area util da tela (sem esconder a barra de menus nem o Dock), em vez da tela cheia nativa.
static void maximizarJanela (juce::Component& j)
{
    if (auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (j.getScreenBounds())) j.setBounds (d->userArea);
}
#endif

// Tela de abertura: logo + "carregando" em arco-iris (3 s fixos com o Pix ao lado).
class SplashWindow : public juce::Component, private juce::Timer
{
public:
    explicit SplashWindow (std::function<void()> done) : onDone (std::move (done))
    {
        logo = MainComponent::findLogo();
        setSize (pix::enabled() ? 980 : 720, 520);
        setOpaque (true);
        addToDesktop (juce::ComponentPeer::windowAppearsOnTaskbar);
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
        toFront (true);
        start = juce::Time::getMillisecondCounterHiRes();
        startTimerHz (60);
    }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff07060d));
        auto r = getLocalBounds().reduced (10);
        auto bar = r.removeFromBottom (54);
        if (pix::enabled())   // apoio por Pix do lado direito
        {
            auto side = r.removeFromRight (250).reduced (8, 6);
            g.setColour (juce::Colour (0xff141126));
            g.fillRoundedRectangle (side.toFloat(), 12.0f);
            g.setGradientFill (palette::logoGradient ((float) side.getX(), (float) side.getRight(), 0));
            g.drawRoundedRectangle (side.toFloat(), 12.0f, 1.5f);
            auto s = side.reduced (14, 12);
            g.setGradientFill (palette::logoGradient ((float) s.getX(), (float) s.getRight(), 0));
            g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
            g.drawFittedText (TRANS ("Gostou? Apoie o Prisma"), s.removeFromTop (28), juce::Justification::centred, 1);
            g.setColour (juce::Colours::white.withAlpha (0.75f));
            g.setFont (juce::FontOptions (13.0f));
            g.drawFittedText (TRANS ("O programa e gratis. Qualquer valor por Pix ajuda."), s.removeFromTop (40), juce::Justification::centred, 2);
            s.removeFromTop (6);
            pix::drawQr (g, s.removeFromTop (196).withSizeKeepingCentre (196, 196).toFloat());
            s.removeFromTop (10);
            g.setColour (juce::Colour (0xff39e05a));
            g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
            g.drawFittedText (juce::String ("Pix: ") + pix::kKey, s.removeFromTop (22), juce::Justification::centred, 1);
            g.setColour (juce::Colours::white.withAlpha (0.5f));
            g.setFont (juce::FontOptions (12.0f));
            g.drawFittedText (TRANS ("Tambem no botao Doar, la em cima"), s.removeFromTop (20), juce::Justification::centred, 1);
            r.removeFromRight (6);
        }
        if (logo.isValid())
            g.drawImage (logo, r.toFloat(), juce::RectanglePlacement::centred);
        else
        {
            g.setGradientFill (palette::titleGradient ((float) r.getX() + 100, (float) r.getRight() - 100, 0));
            g.setFont (juce::FontOptions (64.0f, juce::Font::bold));
            g.drawText ("PRISMA", r, juce::Justification::centred);
        }
        const float prog = (float) juce::jlimit (0.0, 1.0, (juce::Time::getMillisecondCounterHiRes() - start) / durationMs);
        auto track = bar.removeFromTop (12).reduced (60, 0).toFloat();
        g.setColour (juce::Colour (0xff1d1a30));
        g.fillRoundedRectangle (track, 6.0f);
        g.setGradientFill (palette::titleGradient (track.getX(), track.getRight(), 0));
        g.fillRoundedRectangle (track.withWidth (juce::jmax (12.0f, track.getWidth() * prog)), 6.0f);
        g.setColour (juce::Colours::white.withAlpha (0.8f));
        g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
        const juce::String msgs[] = { TRANS ("Carregando o Prisma..."), TRANS ("Preparando o audio..."), TRANS ("Afinando as cordas..."), TRANS ("Pronto!") };
        g.drawText (msgs[juce::jmin (3, (int) (prog * 4))], bar, juce::Justification::centred);
        g.setColour (juce::Colour (0xffff2bd6).withAlpha (0.7f));
        g.drawRect (getLocalBounds(), 2);
    }
private:
    void timerCallback() override
    {
        repaint();
        if (juce::Time::getMillisecondCounterHiRes() - start >= durationMs)
        {
            stopTimer();
            auto cb = std::move (onDone);
            cb();   // cria a janela principal (e apaga esta tela)
        }
    }
    juce::Image logo;
    double start = 0;
    const double durationMs = 3000.0;   // 3 s fixos, sem pular no clique (pedido do dono, 17/12/2026; antes eram 7 s com o Pix)
    std::function<void()> onDone;
};

int runRender (const juce::StringArray& args, juce::String& log);
int runAnalyse (const juce::StringArray& args, juce::String& log);

class PrismaApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "Prisma Strings"; }
    const juce::String getApplicationVersion() override { return "0.1.0"; }
    // instancia unica para o uso normal (o Separador manda a sessao para a janela aberta);
    // os modos de teste (--render, --analyse, --demo) sempre rodam separados
    bool moreThanOneInstanceAllowed() override { return getCommandLineParameters().trimStart().startsWith ("--"); }
    void anotherInstanceStarted (const juce::String& cmd) override { openFromCommandLine (cmd); }
    void openFromCommandLine (const juce::String& cmd)
    {
        juce::File f (cmd.trim().unquoted());
        if (window && f.existsAsFile())
            if (auto* mc = dynamic_cast<MainComponent*> (window->getContentComponent()))
            {
                mc->openFile (f);
                window->toFront (true);
            }
    }

    void initialise (const juce::String& cmd) override
    {
        auto args = juce::StringArray::fromTokens (cmd, true);
        args.trim();
        for (auto& s : args) s = s.unquoted();
        // idioma: antes de criar qualquer tela. "--idioma=en" (testes) escolhe sem salvar; "--reiniciar" vem da troca de idioma
        juce::String idioma = i18n::chooseLanguage();
        for (int i = args.size(); --i >= 0;)
        {
            if (args[i].startsWith ("--idioma=")) { idioma = args[i].fromFirstOccurrenceOf ("=", false, false); args.remove (i); }
            else if (args[i] == "--reiniciar") args.remove (i);
        }
        i18n::apply (idioma);
        if (args.size() > 0 && args[0] == "--analyse")
        {
            juce::String log;
            const int rc = runAnalyse (args, log);
            juce::File (args.size() > 2 ? args[2] + ".log" : "analyse.log").replaceWithText (log + "\n");
            setApplicationReturnValue (rc);
            quit();
            return;
        }
        if (args.size() > 1 && args[0] == "--versao-teste")   // --versao-teste saida.txt: pergunta ao GitHub de verdade e anota a resposta
        {
            const juce::File out (args[1]);
            juce::Thread::launch ([this, out]
            {
                update::Info info;
                const juce::String cur (JUCE_APPLICATION_VERSION_STRING);
                const bool ok = update::fetchLatest (info, cur);
                out.replaceWithText ("instalada=" + cur + "\nok=" + juce::String (ok ? 1 : 0) + "\ngithub=" + info.version
                                     + "\npagina=" + info.page + "\nmais_nova=" + juce::String (ok && update::isNewer (info.version, cur) ? 1 : 0) + "\n");
                juce::MessageManager::callAsync ([this] { quit(); });
            });
            return;
        }
        if (args.size() > 0 && args[0] == "--render")
        {
            juce::String log;
            const int rc = runRender (args, log);
            // sem console no Windows: o resultado vai para um arquivo ao lado da saida
            juce::File (args.size() > 4 ? args[4] + ".log" : "render.log").replaceWithText (log + "\n");
            setApplicationReturnValue (rc);
            quit();
            return;
        }
        if (args.size() > 1 && args[0] == "--splash-snap")   // foto da tela de abertura no meio do carregamento
        {
            const juce::File out (args[1]);
            splash = std::make_unique<SplashWindow> ([this] { quit(); });
            juce::Timer::callAfterDelay (1100, [this, out]
            {
                auto img = splash->createComponentSnapshot (splash->getLocalBounds(), true, 1.0f);
                out.deleteFile();
                if (auto os = out.createOutputStream()) juce::PNGImageFormat().writeImageToStream (img, *os);
            });
            return;
        }
        if (args.size() > 2 && args[0] == "--snap-early")   // foto no meio do carregamento (confere o painel)
        {
            window = std::make_unique<MainWindow> (true);
            if (auto* mc = dynamic_cast<MainComponent*> (window->getContentComponent()))
            {
                mc->openFile (juce::File (args[1]));
                const juce::File out (args[2]);
                juce::Timer::callAfterDelay (150, [this, mc, out] { mc->snapshotTo (out); quit(); });
            }
            return;
        }
        if (args.size() > 2 && args[0] == "--snap")   // --snap arquivo foto.png: abre, espera a analise, fotografa a tela
        {
            window = std::make_unique<MainWindow> (true);
            if (auto* mc = dynamic_cast<MainComponent*> (window->getContentComponent()))
            {
                mc->openFile (juce::File (args[1]));
                const juce::File out (args[2]);
                const auto t0 = juce::Time::getMillisecondCounterHiRes();
                // opcionais: segundo para posicionar a musica e "gerar" (escreve a tablatura antes da foto)
                snapSeek = args.size() > 3 ? args[3].getDoubleValue() : -1.0;
                // "gerar", "gerar:3" (gera para o instrumento 3) ou "ver:3" (so mostra o painel do instrumento 3)
                const auto opt = args.size() > 4 ? args[4] : juce::String();
                snapOpt = opt;
                snapGenerate = opt.startsWith ("gerar");
                snapSep = opt == "sep";   // foto com a tela Baixar / Separar aberta
                snapMedley = opt.startsWith ("medley") || opt.startsWith ("montar");
                snapBuild = opt.startsWith ("montar");   // "montar:30:46:120:140" adiciona 2 trechos e monta   // "medley" ou "medley:30:46" (adiciona o trecho e mostra a lista)
                if (snapMedley && opt.containsChar (':')) { auto p = juce::StringArray::fromTokens (opt, ":", ""); snapMedA = p[1].getDoubleValue(); snapMedB = p[2].getDoubleValue(); }
                // "juntar:2:4" junta as faixas 2 e 4; "desfazer:2" separa de novo a faixa 2
                if (opt.startsWith ("juntar:") || opt.startsWith ("desfazer:"))
                {
                    auto p = juce::StringArray::fromTokens (opt, ":", "");
                    snapMergeA = p[1].getIntValue(); snapMergeB = opt.startsWith ("juntar") ? p[2].getIntValue() : -1;
                    if (p.size() >= 5) { snapMerge2A = p[3].getIntValue(); snapMerge2B = p[4].getIntValue(); }   // segunda juncao seguida
                }
                snapInstr = (snapSep || snapMedley || snapMergeA >= 0 || opt.startsWith ("metro") || opt.startsWith ("render") || opt.startsWith ("exportar") || opt.startsWith ("nota") || opt == "afinador" || opt == "sobre" || opt == "doar" || opt.startsWith ("versao") || opt == "estudo") ? -1 : opt.containsChar (':') ? opt.fromFirstOccurrenceOf (":", false, false).getIntValue() : (opt.isNotEmpty() ? 0 : -1);
                juce::Timer::callAfterDelay (300, [this, mc, out, t0] { waitAndSnap (mc, out, t0); });
            }
            return;
        }
        if (args.size() > 1 && args[0] == "--demo")
        {
            window = std::make_unique<MainWindow> (true);
            if (auto* mc = dynamic_cast<MainComponent*> (window->getContentComponent()))
                mc->startDemo (juce::File (args[1]), [this] { quit(); });
            return;
        }
        // tela de abertura por 3 s; depois a janela principal
        splash = std::make_unique<SplashWindow> ([this, cmd]
        {
            window = std::make_unique<MainWindow>();
            openFromCommandLine (cmd);
            juce::MessageManager::callAsync ([this] { splash = nullptr; });
        });
    }

    void shutdown() override { splash = nullptr; window = nullptr; }
    void waitAndSnap (MainComponent* mc, juce::File out, double t0)
    {
        if (mc->isBusy() && juce::Time::getMillisecondCounterHiRes() - t0 < 240000)
        {
            juce::Timer::callAfterDelay (200, [this, mc, out, t0] { waitAndSnap (mc, out, t0); });
            return;
        }
        if (snapMergeA >= 0) { mc->testMerge (snapMergeA, snapMergeB); snapMergeA = snapMerge2A; snapMergeB = snapMerge2B; snapMerge2A = -1;
                               juce::Timer::callAfterDelay (600, [this, mc, out, t0] { waitAndSnap (mc, out, t0); }); return; }
        if (snapMedley) { if (snapMedB > snapMedA) mc->testAddMedley (snapMedA, snapMedB);
                          if (snapBuild) { auto p = juce::StringArray::fromTokens (snapOpt, ":", ""); if (p.size() >= 5) mc->testAddMedley (p[3].getDoubleValue(), p[4].getDoubleValue());
                                           mc->testBuildMedley(); snapBuild = false; snapMedley = false;
                                           juce::Timer::callAfterDelay (1500, [this, mc, out, t0] { waitAndSnap (mc, out, t0); }); return; }
                          mc->testShowMedley(); snapMedley = false;
                          juce::Timer::callAfterDelay (400, [this, mc, out, t0] { waitAndSnap (mc, out, t0); }); return; }
        if (snapOpt == "estudo") { snapOpt.clear(); mc->testStudy(); juce::Timer::callAfterDelay (300, [this, mc, out, t0] { waitAndSnap (mc, out, t0); }); return; }
        if (snapOpt.startsWith ("versao")) { auto v = snapOpt.fromFirstOccurrenceOf (":", false, false); snapOpt.clear();   // "versao:0.3.9" mostra o aviso de versao nova
                                              mc->testShowUpdate (v.isNotEmpty() ? v : juce::String ("9.9.9"));
                                              juce::Timer::callAfterDelay (400, [this, mc, out, t0] { waitAndSnap (mc, out, t0); }); return; }
        if (snapOpt == "doar") { snapOpt.clear(); mc->testShowDonate(); juce::Timer::callAfterDelay (400, [this, mc, out, t0] { waitAndSnap (mc, out, t0); }); return; }
        if (snapOpt == "sobre") { snapOpt.clear(); mc->testShowAbout(); juce::Timer::callAfterDelay (400, [this, mc, out, t0] { waitAndSnap (mc, out, t0); }); return; }
        if (snapOpt == "afinador") { snapOpt.clear(); mc->testShowTuner(); juce::Timer::callAfterDelay (400, [this, mc, out, t0] { waitAndSnap (mc, out, t0); }); return; }
        if (snapOpt.startsWith ("render")) { auto p = juce::StringArray::fromTokens (snapOpt, ":", ""); snapOpt.clear();   // "render:0.75:30:8[:la:lb]"
                                             mc->testRender (p[1].getFloatValue(), p[2].getDoubleValue(), p[3].getDoubleValue(), out.withFileExtension ("wav"),
                                                             p[4].getDoubleValue(), p[5].getDoubleValue()); }
        if (snapOpt.startsWith ("nota:")) { const float hz = snapOpt.fromFirstOccurrenceOf (":", false, false).getFloatValue(); snapOpt.clear();   // "nota:432"
                                            mc->testTone (hz, out.withFileExtension ("wav")); }
        if (snapOpt.startsWith ("exportar")) { auto p = juce::StringArray::fromTokens (snapOpt, ":", ""); snapOpt.clear();   // "exportar:de:ate[:mp3][:di]"
                                               mc->testExport (p[1].getDoubleValue(), p[2].getDoubleValue(), out, p.contains ("mp3"), p.contains ("di"));
                                               juce::Timer::callAfterDelay (500, [this, mc, out, t0] { waitAndSnap (mc, out, t0); }); return; }
        if (snapOpt.startsWith ("metro")) { auto p = juce::StringArray::fromTokens (snapOpt, ":", ""); snapOpt.clear();   // "metro:96:3"
                                            mc->testMetronomeOnly (p[1].getDoubleValue(), p[2].getIntValue());
                                            juce::Timer::callAfterDelay (400, [this, mc, out, t0] { waitAndSnap (mc, out, t0); }); return; }
        if (snapSep) { mc->testShowSeparator(); snapSep = false; juce::Timer::callAfterDelay (400, [this, mc, out, t0] { waitAndSnap (mc, out, t0); }); return; }
        if (snapInstr >= 0) { mc->testShowTab (snapInstr); snapInstr = -1; }
        if (snapGenerate)
        {
            snapGenerate = false;
            mc->testGenerateTab();
            juce::Timer::callAfterDelay (300, [this, mc, out, t0] { waitAndSnap (mc, out, t0); });
            return;
        }
        if (snapSeek >= 0) mc->testSeek (snapSeek);
        // teste do volume geral: PRISMA_TESTE_GERAL=-17 (e PRISMA_TESTE_BAIXO=1.0 sobe so a faixa 2 depois)
        juce::String vols;
        const auto geral = juce::SystemStats::getEnvironmentVariable ("PRISMA_TESTE_GERAL", {});
        if (geral.isNotEmpty())
        {
            vols << "antes:  " << mc->testVolumes() << "\n";
            mc->testMaster (geral.getDoubleValue());
            vols << "geral:  " << mc->testVolumes() << "\n";
            const auto bx = juce::SystemStats::getEnvironmentVariable ("PRISMA_TESTE_BAIXO", {});
            if (bx.isNotEmpty()) { mc->testStemVol (1, bx.getDoubleValue()); vols << "baixo:  " << mc->testVolumes() << "\n"; }
            mc->testMaster (0.0);
            vols << "volta:  " << mc->testVolumes() << "\n";
            mc->testMaster (geral.getDoubleValue());
        }
        juce::Timer::callAfterDelay (400, [this, mc, out, t0, vols]
        {
            mc->snapshotTo (out);
            out.withFileExtension ("txt").replaceWithText ("carregou e analisou em "
                + juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, 1) + " s\n" + vols);
            quit();
        });
    }
    void systemRequestedQuit() override { quit(); }

private:
    double snapSeek = -1.0;
    bool snapGenerate = false, snapSep = false, snapMedley = false, snapBuild = false;
    juce::String snapOpt;
    double snapMedA = 0, snapMedB = 0;
    int snapMergeA = -1, snapMergeB = -1, snapMerge2A = -1, snapMerge2B = -1;
    int snapInstr = -1;
    struct MainWindow : public juce::DocumentWindow
    {
        explicit MainWindow (bool demo = false) : DocumentWindow ("Prisma Strings", juce::Colour (0xff0d0b16), DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new MainComponent (demo), true);
            if (auto img = MainComponent::findImage ("icon.png"); img.isValid()) setIcon (img);
            setResizable (true, true);
            setResizeLimits (1000, 650, 4000, 3000);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
            pintarBarraDoWindows (*this);
            if (! demo) maximizarJanela (*this);   // sempre abre maximizado, em qualquer PC (maximizar, nao tela cheia)
        }
        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };
    std::unique_ptr<MainWindow> window;
    std::unique_ptr<SplashWindow> splash;
};

START_JUCE_APPLICATION (PrismaApp)
