#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "Palette.h"
#include "I18n.h"

// Aviso de versao nova.
// Ao abrir, o programa pergunta ao GitHub qual e a release mais nova (so a "Latest": rascunho e pre-release nao contam).
// Se for maior que a versao instalada, aparece uma faixa no canto com "Baixar agora / O que mudou / Depois".
// Nao manda nenhum dado da pessoa; sem internet, simplesmente nao aparece nada.
namespace update
{
   #if JUCE_MAC
    // No Mac as versoes saem em um repositorio proprio (prisma-strings-mac), arquivo PrismaStrings-Mac.dmg
    inline constexpr const char* kApi      = "https://api.github.com/repos/PrismaStrings/prisma-strings-mac/releases/latest";
    inline constexpr const char* kDownload = "https://github.com/PrismaStrings/prisma-strings-mac/releases/latest/download/PrismaStrings-Mac.dmg";
    inline constexpr const char* kPage     = "https://github.com/PrismaStrings/prisma-strings-mac/releases/latest";
   #else
    inline constexpr const char* kApi      = "https://api.github.com/repos/PrismaStrings/prisma-strings/releases/latest";
    inline constexpr const char* kDownload = "https://github.com/PrismaStrings/prisma-strings/releases/latest/download/PrismaStrings-Setup.exe";
    inline constexpr const char* kPage     = "https://github.com/PrismaStrings/prisma-strings/releases/latest";
   #endif

    struct Info { juce::String version, page; };

    // "v0.3.2" -> {0,3,2}
    inline juce::Array<int> parts (juce::String v)
    {
        v = v.trim().trimCharactersAtStart ("vV");
        juce::Array<int> p;
        for (auto& s : juce::StringArray::fromTokens (v, ".", "")) p.add (s.getIntValue());
        while (p.size() < 3) p.add (0);
        return p;
    }

    inline bool isNewer (const juce::String& remote, const juce::String& local)
    {
        auto a = parts (remote), b = parts (local);
        for (int i = 0; i < juce::jmax (a.size(), b.size()); ++i)
        {
            const int x = a[i], y = b[i];
            if (x != y) return x > y;
        }
        return false;
    }

    // Pergunta ao GitHub a release mais nova (bloqueia ate ~6 s; usar fora da thread da tela). false = sem internet / erro.
    inline bool fetchLatest (Info& info, const juce::String& current)
    {
        auto opts = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                        .withConnectionTimeoutMs (6000)
                        .withExtraHeaders ("User-Agent: PrismaStrings/" + current + "\r\nAccept: application/vnd.github+json");
        auto in = juce::URL (kApi).createInputStream (opts);
        if (in == nullptr) return false;
        auto json = juce::JSON::parse (in->readEntireStreamAsString());
        if (json.getProperty ("draft", false) || json.getProperty ("prerelease", false)) return false;
        info.version = json.getProperty ("tag_name", "").toString().trimCharactersAtStart ("vV");
        info.page    = json.getProperty ("html_url", kPage).toString();
        return info.version.isNotEmpty();
    }

    // Busca em segundo plano; chama onFound na thread da tela so se houver versao nova.
    class Checker : private juce::Thread
    {
    public:
        Checker() : juce::Thread ("Prisma - versao nova") {}
        ~Checker() override { stopThread (9000); }

        std::function<void (Info)> onFound;
        void start (juce::String installed) { current = std::move (installed); startThread (juce::Thread::Priority::low); }

    private:
        juce::String current;

        void run() override
        {
            wait (4000);   // deixa o programa abrir primeiro
            if (threadShouldExit()) return;

            Info info;
            if (! fetchLatest (info, current) || ! isNewer (info.version, current) || threadShouldExit()) return;

            juce::MessageManager::callAsync ([cb = onFound, info] { if (cb) cb (info); });
        }
    };
}

// Faixa "Saiu a versao nova" (canto de baixo, em cima do painel de timbre).
class UpdateBanner : public juce::Component
{
public:
    UpdateBanner()
    {
        for (auto* b : { &btnGet, &btnNews, &btnLater }) addAndMakeVisible (b);
        auto cor = [] (juce::TextButton& b, juce::uint32 c)
        {
            b.setColour (juce::TextButton::buttonColourId, juce::Colour (c));
            b.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
        };
        cor (btnGet, 0xff00a868); cor (btnNews, 0xff2b7bff); cor (btnLater, 0xff3a3550);
        btnGet.onClick = [this]
        {
            juce::URL (update::kDownload).launchInDefaultBrowser();
            downloading = true;
            repaint();
        };
        btnNews.onClick = [this] { juce::URL (info.page.isNotEmpty() ? info.page : juce::String (update::kPage)).launchInDefaultBrowser(); };
        btnLater.onClick = [this] { setVisible (false); if (onLater) onLater (info.version); };
    }

    std::function<void (const juce::String&)> onLater;   // guarda "nao mostrar de novo por uns dias"

    void show (const update::Info& i)
    {
        info = i;
        downloading = false;
        btnGet.setButtonText (TRANS ("Baixar agora"));
        btnNews.setButtonText (TRANS ("O que mudou"));
        btnLater.setButtonText (TRANS ("Depois"));
        setVisible (true);
        toFront (false);
        repaint();
    }

    static constexpr int kW = 640, kH = 104;

    void resized() override
    {
        auto r = getLocalBounds().reduced (14, 10).removeFromBottom (32);
        btnLater.setBounds (r.removeFromRight (90)); r.removeFromRight (8);
        btnNews.setBounds (r.removeFromRight (130)); r.removeFromRight (8);
        btnGet.setBounds (r.removeFromRight (150));
    }

    void paint (juce::Graphics& g) override
    {
        auto c = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (juce::Colour (0xf7141126));
        g.fillRoundedRectangle (c, 12.0f);
        g.setGradientFill (palette::logoGradient (c.getX(), c.getRight(), 0));
        g.drawRoundedRectangle (c, 12.0f, 2.0f);

        auto in = getLocalBounds().reduced (16, 10);
        g.setGradientFill (palette::logoGradient ((float) in.getX(), (float) in.getX() + 420, 0));
        g.setFont (juce::FontOptions (19.0f, juce::Font::bold));
        g.drawText (TRANS ("Saiu a versao %1 do Prisma Strings!").replace ("%1", info.version), in.removeFromTop (26), juce::Justification::centredLeft);

        g.setColour (juce::Colours::white.withAlpha (0.8f));
        g.setFont (juce::FontOptions (13.0f));
        auto txt = downloading
                     ? TRANS ("Baixando no navegador. Quando terminar, feche o Prisma e abra o arquivo baixado.")
                     : TRANS ("E gratis. Instale por cima: suas musicas, timbres e configuracoes continuam.");
        g.drawFittedText (txt, in.removeFromTop (20), juce::Justification::centredLeft, 1);
    }

private:
    update::Info info;
    bool downloading = false;
    juce::TextButton btnGet, btnNews, btnLater;
};
