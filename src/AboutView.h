#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "Palette.h"
#include "I18n.h"
#include "Pix.h"

// "Sobre o Prisma Strings": versao, creditos das bibliotecas e dos timbres que vem junto (exigido pelas licencas)
// e, quando houver chave Pix, o "Apoie o projeto".
class AboutView : public juce::Component
{
public:
    // chave Pix aleatoria e nome que aparece no Pix; vazio = nao mostra a parte de doacao
    static constexpr const char* kPixKey = pix::kKey;
    static constexpr const char* kPixName = "";

    AboutView()
    {
        addAndMakeVisible (btnClose);
        btnClose.onClick = [this] { setVisible (false); };
        btnClose.setTooltip (TRANS ("Fechar"));
        addAndMakeVisible (text);
        text.setMultiLine (true);
        text.setReadOnly (true);
        text.setScrollbarsShown (true);
        text.setCaretVisible (false);
        text.setColour (juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
        text.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        text.setColour (juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
        text.setColour (juce::TextEditor::textColourId, juce::Colours::white.withAlpha (0.85f));
        text.setFont (juce::FontOptions (14.0f));
        text.setText (credits());
        addAndMakeVisible (btnBug);
        btnBug.setTooltip (TRANS ("Abre o seu e-mail para escrever para sos@prismastrings.com"));
        btnBug.onClick = [] { juce::URL (juce::String ("mailto:sos@prismastrings.com?subject=Prisma%20Strings%20") + JUCE_APPLICATION_VERSION_STRING).launchInDefaultBrowser(); };
        btnBug.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2b7bff));
        if (juce::String (kPixKey).isNotEmpty())
        {
            addAndMakeVisible (btnPix);
            btnPix.setTooltip (TRANS ("Copia a chave Pix para voce colar no app do banco"));
            btnPix.onClick = [this]
            {
                juce::SystemClipboard::copyTextToClipboard (kPixKey);
                btnPix.setButtonText (TRANS ("Chave Pix copiada! Obrigado :)"));
            };
        }
    }

    void resized() override
    {
        auto c = card().reduced (24);
        btnClose.setBounds (card().getRight() - 46, card().getY() + 12, 30, 26);
        c.removeFromTop (70);
        {
            auto row = c.removeFromBottom (40);   // contato (defeito/duvida) e, se houver chave, o Pix lado a lado
            const int w = juce::jmin (380, (row.getWidth() - 12) / 2);
            if (btnPix.isVisible()) { btnBug.setBounds (row.withSizeKeepingCentre (w * 2 + 12, 36).removeFromLeft (w)); btnPix.setBounds (row.withSizeKeepingCentre (w * 2 + 12, 36).removeFromRight (w)); }
            else btnBug.setBounds (row.withSizeKeepingCentre (w, 36));
        }
        text.setBounds (c);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (0.55f));
        auto c = card().toFloat();
        g.setColour (juce::Colour (0xf7141126));
        g.fillRoundedRectangle (c, 14.0f);
        g.setGradientFill (palette::logoGradient (c.getX(), c.getRight(), 0));
        g.drawRoundedRectangle (c, 14.0f, 2.0f);
        g.setGradientFill (palette::logoGradient (c.getX() + 24, c.getX() + 250, 0));
        g.setFont (juce::FontOptions (26.0f, juce::Font::bold));
        g.drawText ("PRISMA STRINGS", c.reduced (24, 14).removeFromTop (34), juce::Justification::topLeft);
        g.setColour (juce::Colours::white.withAlpha (0.55f));
        g.setFont (juce::FontOptions (13.0f));
        g.drawText (tr ("versao %1  -  gratis, feito por um baixista para os amigos", JUCE_APPLICATION_VERSION_STRING),
                    c.reduced (24, 14).withTrimmedTop (36).removeFromTop (20), juce::Justification::topLeft);
    }

private:
    juce::Rectangle<int> card() const { return getLocalBounds().withSizeKeepingCentre (juce::jmin (900, getWidth() - 40), juce::jmin (620, getHeight() - 40)); }
    void mouseDown (const juce::MouseEvent& e) override { if (! card().contains (e.getPosition())) setVisible (false); }   // clicar fora fecha
    juce::TextButton btnClose { "X" }, btnPix { TRANS ("Apoie o projeto: copiar chave Pix") }, btnBug { TRANS ("Achou um defeito? Fale com a gente") };
    juce::TextEditor text;

    static juce::String credits()
    {
        juce::String s;
        auto line = [&s] (const juce::String& t) { s << t << "\n"; };
        if (juce::String (kPixKey).isNotEmpty())
        {
            line (TRANS ("APOIE O PROJETO"));
            line (tr ("O Prisma Strings e gratis. Se ele te ajudou e voce quiser, pode mandar qualquer valor por Pix (chave: %1). Nao e obrigatorio e nao libera nada a mais.",
                      juce::String (kPixKey) + (juce::String (kPixName).isNotEmpty() ? juce::String (" - ") + kPixName : juce::String())));
            line ({});
        }
        line (TRANS ("TIMBRES QUE VEM JUNTO (pasta Documentos > Prisma Strings > NAM e IR, subpasta De fabrica)"));
        line ("- " + TRANS ("Bass Suite: caixas de baixo sinteticas, dominio publico (CC0)."));
        line ("- " + TRANS ("Conner's Impulse Response Library (Practice Bass Amp), (c) 2022 Conner, licenca MIT."));
        line ("- " + TRANS ("IR: Darwin's Cat, darwinscat.com - caixas de baixo feitas no Orbit Bass Cab Builder, licenca CC BY 4.0."));
        line ("- " + TRANS ("WorldsBestBassTone, (c) 2025 Joel A. Jaffe, licenca MIT."));
        line ("- " + TRANS ("Tech21 dUg DP3X (Jason Z), comunidade Neural Amp Modeler no Facebook, licenca GNU GPL v3."));
        line ("- " + TRANS ("OctoBASS (October Production Co., Gianni Cappelletti), licenca GNU GPL v3."));
        line ("  " + TRANS ("O texto completo de cada licenca esta na pasta _licenca ao lado de cada timbre."));
        line ({});
        line (TRANS ("PROGRAMAS E BIBLIOTECAS USADOS"));
        line ("- " + TRANS ("JUCE (interface e audio), juce.com."));
        line ("- " + TRANS ("NeuralAmpModelerCore (amp NAM), Steven Atkinson, licenca MIT (usa Eigen, licenca MPL 2.0)."));
        line ("- " + TRANS ("Demucs (separacao dos instrumentos), Meta Research, licenca MIT."));
        line ("- " + TRANS ("PyTorch, licenca BSD."));
        line ("- " + TRANS ("librosa (analise de audio), licenca ISC."));
        line ("- " + TRANS ("yt-dlp (baixar video), dominio publico (Unlicense)."));
        line ("- " + TRANS ("PyGuitarPro (tablatura), licenca LGPL v3."));
        line ("- " + TRANS ("FFmpeg (conversao de audio), licenca GNU GPL v3 - codigo em ffmpeg.org."));
        line ("- " + TRANS ("ASIO e marca registrada da Steinberg Media Technologies GmbH."));
        line ({});
        line (TRANS ("AVISO"));
        line (TRANS ("Use o Baixar so com musicas que voce tem direito de usar. O programa vem sem garantia."));
        return s;
    }
};
