#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "I18n.h"

// Painel TRANS ("Primeiros passos"): checklist que se marca sozinha conforme o usuario avanca.
class GuidePanel : public juce::Component
{
public:
    struct Step { juce::String title, hint; bool done = false; };

    GuidePanel()
    {
        steps = {
            { TRANS ("Configurar o audio"), TRANS ("Clique em Configurar audio: Windows Audio (Exclusive Mode), sua interface, 48000 Hz, buffer 128.") },
            { TRANS ("Sinal chegando"), TRANS ("Toque o instrumento: a barra Entrada (no topo) tem que se mexer. Escolha a Entrada 1 ou 2.") },
            { TRANS ("Escolher o amp"), TRANS ("Amp (NAM)...: carregue uma captura .nam (ja vem alguns; baixe mais em Mais timbres...).") },
            { TRANS ("Escolher a caixa"), TRANS ("Caixa (IR)...: carregue um arquivo de caixa (.wav).") },
            { TRANS ("Abrir uma musica"), TRANS ("Abrir musica...: escolha a musica para tocar junto (mp3, wav, flac).") },
            { TRANS ("Gravar"), TRANS ("Aperte Gravar (ou a tecla R) e toque. Barra de espaco para parar.") },
        };
        addAndMakeVisible (close);
        close.onClick = [this] { setVisible (false); if (onClose) onClose(); };
    }

    std::function<void()> onClose;
    void setDone (int i, bool d) { if (steps[(size_t) i].done != d) { steps[(size_t) i].done = d; repaint(); } }

    void resized() override { close.setBounds (getWidth() - 34, 8, 26, 26); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xf0262630));
        g.fillRoundedRectangle (r, 10.0f);
        g.setColour (juce::Colour (0xfff0a030));
        g.drawRoundedRectangle (r.reduced (1), 10.0f, 1.5f);
        g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
        g.drawText (TRANS ("Primeiros passos"), 16, 10, getWidth() - 60, 24, juce::Justification::left);

        int done = 0;
        for (auto& s : steps) done += s.done ? 1 : 0;
        g.setColour (juce::Colours::white.withAlpha (0.6f));
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (tr ("%1 de %2 feitos", juce::String (done), juce::String ((int) steps.size())), 16, 32, 200, 16,
                    juce::Justification::left);

        int y = 58;
        bool nextMarked = false;
        for (size_t i = 0; i < steps.size(); ++i)
        {
            const auto& s = steps[i];
            const bool isNext = ! s.done && ! nextMarked;
            if (isNext) nextMarked = true;
            const int h = isNext ? 64 : 30;
            if (isNext)
            {
                g.setColour (juce::Colour (0x33f0a030));
                g.fillRoundedRectangle (10.0f, (float) y - 2, (float) getWidth() - 20, (float) h, 6.0f);
            }
            g.setColour (s.done ? juce::Colour (0xff40c060) : isNext ? juce::Colour (0xfff0a030) : juce::Colours::grey);
            g.fillEllipse (18.0f, (float) y + 4, 18.0f, 18.0f);
            g.setColour (juce::Colours::black);
            g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
            g.drawText (s.done ? juce::String::fromUTF8 ("\xe2\x9c\x93") : juce::String ((int) i + 1), 18, y + 4, 18, 18,
                        juce::Justification::centred);
            g.setColour (s.done ? juce::Colours::white.withAlpha (0.5f) : juce::Colours::white);
            g.setFont (juce::FontOptions (14.0f, isNext ? juce::Font::bold : juce::Font::plain));
            g.drawText (s.title, 46, y + 2, getWidth() - 56, 22, juce::Justification::left);
            if (isNext)
            {
                g.setColour (juce::Colours::white.withAlpha (0.75f));
                g.setFont (juce::FontOptions (12.0f));
                g.drawFittedText (s.hint, 46, y + 24, getWidth() - 60, 36, juce::Justification::topLeft, 2);
            }
            y += h + 4;
        }
        if (done == (int) steps.size())
        {
            g.setColour (juce::Colour (0xff40c060));
            g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
            g.drawText (TRANS ("Tudo pronto! Bom estudo."), 16, y + 6, getWidth() - 32, 20, juce::Justification::left);
        }
    }

private:
    std::vector<Step> steps;
    juce::TextButton close { "X" };
};
