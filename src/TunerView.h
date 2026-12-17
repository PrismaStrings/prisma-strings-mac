#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "AudioEngine.h"
#include "Palette.h"
#include <cmath>
#include "I18n.h"

// Afinador: le a entrada do instrumento (a mesma da gravacao) e mostra a nota e quantos cents falta.
// Deteccao de altura pelo metodo YIN, de 25 Hz (Si grave do baixo de 5 cordas) ate ~1200 Hz.
class TunerView : public juce::Component, private juce::Timer
{
public:
    explicit TunerView (AudioEngine& e) : eng (e)
    {
        buf.resize (kN); ds.resize (kN / 2); d.resize (kN / 2);
        addAndMakeVisible (btnClose);
        btnClose.onClick = [this] { setVisible (false); if (onClose) onClose(); };
        btnClose.setTooltip (TRANS ("Fechar o afinador"));
        // frequencia de referencia (La): 440 Hz e o padrao; tem quem afine em 432, 442, 415...
        for (auto* bt : { &btnMenos, &btnMais }) { addAndMakeVisible (bt); bt->setRepeatSpeed (400, 70); }
        btnMenos.onClick = [this] { setRef (ref - 1.0); };
        btnMais.onClick  = [this] { setRef (ref + 1.0); };
        // a frequencia tambem se digita (ex.: 420 + Enter); "Padrao" volta sempre para 440
        addAndMakeVisible (lblLa); addAndMakeVisible (lblHz); addAndMakeVisible (edRef); addAndMakeVisible (btnPadrao);
        lblLa.setJustificationType (juce::Justification::centredRight);
        edRef.setJustification (juce::Justification::centred);
        edRef.setInputRestrictions (5, "0123456789.,");
        edRef.setSelectAllWhenFocused (true);
        edRef.onReturnKey = [this] { aplicarDigitado(); unfocusAllComponents(); };
        edRef.onFocusLost = [this] { aplicarDigitado(); };
        edRef.onEscapeKey = [this] { updateRefText(); unfocusAllComponents(); };
        btnPadrao.onClick = [this] { setRef (440.0); };
        // toca a nota La na frequencia escolhida, para afinar de ouvido
        addAndMakeVisible (btnTocar);
        btnTocar.onClick = [this] { setTocando (eng.refToneHz.load() <= 0.0f); };
        btnTocar.setTooltip (TRANS ("Toca a nota La na frequencia escolhida, para afinar de ouvido. Clique de novo para parar."));
        btnMenos.setTooltip (TRANS ("Frequencia de referencia do La: abaixa 1 Hz (segure para ir mais rapido)."));
        btnMais.setTooltip (TRANS ("Frequencia de referencia do La: sobe 1 Hz (segure para ir mais rapido)."));
        edRef.setTooltip (TRANS ("Digite a frequencia do La (de 400 a 480) e aperte Enter."));
        btnPadrao.setTooltip (TRANS ("Volta para 440 Hz, o padrao."));
        updateRefText();
    }
    std::function<void()> onClose;
    void setStorage (juce::PropertySet* s) { store = s; if (store) ref = juce::jlimit (kRefMin, kRefMax, store->getDoubleValue ("afinadorLa", 440.0)); updateRefText(); }

    void visibilityChanged() override
    {
        if (isVisible()) { hist.clear(); freq = 0; startTimerHz (25); }
        else { stopTimer(); setTocando (false); }
    }
    void resized() override
    {
        btnClose.setBounds (getWidth() - 40, 10, 30, 26);
        auto r = juce::Rectangle<int> (getWidth() - 40 - 8 - 250, 10, 250, 26);
        btnPadrao.setBounds (r.removeFromRight (66)); r.removeFromRight (6);
        btnMais.setBounds (r.removeFromRight (26)); r.removeFromRight (3);
        lblHz.setBounds (r.removeFromRight (24));
        edRef.setBounds (r.removeFromRight (46));
        lblLa.setBounds (r.removeFromRight (36)); r.removeFromRight (3);
        btnMenos.setBounds (r.removeFromRight (26));
        btnTocar.setBounds (getWidth() / 2 - 80, getHeight() - 38, 160, 28);
    }

    void paint (juce::Graphics& g) override
    {
        auto c = getLocalBounds().toFloat().reduced (2);
        g.setColour (juce::Colour (0xf0141126));
        g.fillRoundedRectangle (c, 14.0f);
        g.setGradientFill (palette::titleGradient (c.getX(), c.getRight(), 0));
        g.drawRoundedRectangle (c, 14.0f, 2.0f);

        g.setColour (juce::Colours::white.withAlpha (0.6f));
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (TRANS ("AFINADOR"), c.reduced (16, 10).removeFromTop (18), juce::Justification::topLeft);

        auto area = c.reduced (20, 0).withTrimmedTop (30);
        if (freq <= 0)
        {
            g.setColour (juce::Colours::white.withAlpha (0.7f));
            g.setFont (juce::FontOptions (16.0f));
            g.drawText (TRANS ("Toque uma corda solta..."), area.removeFromTop (70), juce::Justification::centred);
            g.setFont (juce::FontOptions (12.0f));
            g.setColour (juce::Colours::white.withAlpha (0.45f));
            g.drawText (TRANS ("(usa a mesma entrada da gravacao)"), area.removeFromTop (20), juce::Justification::centred);
            return;
        }
        const double midi = 69.0 + 12.0 * std::log2 (freq / ref);
        const int note = (int) std::lround (midi);
        const double cents = (midi - note) * 100.0;
        static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        static const char* pt[] = { "Do", "Do#", "Re", "Re#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si" };
        const int pc = ((note % 12) + 12) % 12, oct = note / 12 - 1;
        const bool ok = std::abs (cents) < 5.0;
        const auto col = ok ? juce::Colour (0xff39e05a) : std::abs (cents) < 20 ? juce::Colour (0xffffe14d) : juce::Colour (0xffff5252);

        auto top = area.removeFromTop (64);
        g.setColour (col);
        g.setFont (juce::FontOptions (48.0f, juce::Font::bold));
        g.drawText (juce::String (names[pc]) + juce::String (oct), top.removeFromLeft (top.getWidth() * 0.5f), juce::Justification::centredRight);
        g.setColour (juce::Colours::white.withAlpha (0.8f));
        g.setFont (juce::FontOptions (16.0f));
        g.drawText ((i18n::usesSolfege() ? "   " + i18n::noteName (pc) : juce::String()) + "   " + juce::String (freq, 1) + " Hz", top, juce::Justification::centredLeft);

        // regua de -50 a +50 cents
        auto bar = area.removeFromTop (34).reduced (0, 6);
        g.setColour (juce::Colour (0xff2a2545));
        g.fillRoundedRectangle (bar, 6.0f);
        g.setColour (juce::Colour (0xff39e05a).withAlpha (0.35f));
        g.fillRect (bar.withSizeKeepingCentre (bar.getWidth() * 0.1f, bar.getHeight()));
        g.setColour (juce::Colours::white.withAlpha (0.5f));
        g.fillRect (bar.getCentreX() - 1.0f, bar.getY() - 3, 2.0f, bar.getHeight() + 6);
        const float x = bar.getCentreX() + (float) juce::jlimit (-50.0, 50.0, cents) / 50.0f * bar.getWidth() * 0.5f;
        g.setColour (col);
        g.fillRoundedRectangle (x - 5, bar.getY() - 4, 10, bar.getHeight() + 8, 4.0f);

        g.setColour (juce::Colours::white.withAlpha (0.85f));
        g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        const juce::String dica = ok ? TRANS ("Afinado!") : cents < 0 ? tr ("Grave: aperte a tarraxa (suba)  %1 cents", juce::String (cents, 0))
                                                              : tr ("Agudo: afrouxe um pouco  +%1 cents", juce::String (cents, 0));
        g.drawText (dica, area.removeFromTop (22), juce::Justification::centred);
    }

private:
    static constexpr int kN = 4096;
    AudioEngine& eng;
    std::vector<float> buf, ds, d;
    std::vector<double> hist;
    double freq = 0;
    juce::TextButton btnClose { "X" };
    static constexpr double kRefMin = 400.0, kRefMax = 480.0;
    double ref = 440.0;
    juce::PropertySet* store = nullptr;
    juce::TextButton btnMenos { "-" }, btnMais { "+" }, btnPadrao { TRANS ("Padrao") };
    juce::Label lblLa, lblHz { {}, "Hz" };
    juce::TextEditor edRef;
    juce::TextButton btnTocar;
    void setTocando (bool on)
    {
        eng.refToneHz = on ? (float) ref : 0.0f;
        btnTocar.setButtonText (on ? TRANS ("Parar a nota") : TRANS ("Tocar") + " " + i18n::noteName (9) + " (" + juce::String ((int) std::lround (ref)) + " Hz)");
        btnTocar.setColour (juce::TextButton::buttonColourId, on ? juce::Colour (0xff1f7a34) : juce::Colour (0xff2a2545));
    }
    void updateRefText()
    {
        lblLa.setText (i18n::noteName (9) + " =", juce::dontSendNotification);
        setTocando (eng.refToneHz.load() > 0.0f);
        edRef.setText (juce::String ((int) std::lround (ref)), false);
    }
    void aplicarDigitado()
    {
        const double v = edRef.getText().replaceCharacter (',', '.').getDoubleValue();
        if (v > 0) setRef (v); else updateRefText();
    }
    void setRef (double v)
    {
        ref = juce::jlimit (kRefMin, kRefMax, std::round (v));
        if (store) store->setValue ("afinadorLa", ref);
        if (eng.refToneHz.load() > 0.0f) eng.refToneHz = (float) ref;   // tocando: a nota acompanha
        updateRefText();
        repaint();
    }

    void timerCallback() override
    {
        eng.copyRecentInput (buf.data(), kN);
        const double sr = eng.getSampleRate() / 2.0;   // reduz pela metade (mais rapido)
        double rms = 0;
        for (int i = 0; i < kN / 2; ++i) { ds[(size_t) i] = 0.5f * (buf[(size_t) (2 * i)] + buf[(size_t) (2 * i + 1)]); rms += ds[(size_t) i] * ds[(size_t) i]; }
        rms = std::sqrt (rms / (kN / 2));
        const double f = rms > 0.002 ? yin (sr) : 0.0;
        if (f > 0)
        {
            hist.push_back (f);
            if (hist.size() > 5) hist.erase (hist.begin());
            auto s = hist; std::sort (s.begin(), s.end());
            freq = s[s.size() / 2];
            silentFrames = 0;
        }
        else if (++silentFrames > 25) { freq = 0; hist.clear(); }   // ~1 s sem som: limpa
        repaint();
    }
    int silentFrames = 0;

    double yin (double sr)
    {
        const int half = kN / 2;
        const int tauMax = juce::jmin (half / 2, (int) (sr / 25.0)), tauMin = (int) (sr / 1300.0);
        const int W = half - tauMax;
        d[0] = 1.0f;
        double run = 0;
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            double s = 0;
            for (int j = 0; j < W; ++j) { const double x = ds[(size_t) j] - ds[(size_t) (j + tau)]; s += x * x; }
            run += s;
            d[(size_t) tau] = (float) (run > 0 ? s * tau / run : 1.0);
        }
        int tau = -1;
        for (int t = juce::jmax (2, tauMin); t < tauMax; ++t)
            if (d[(size_t) t] < 0.15f)
            {
                while (t + 1 < tauMax && d[(size_t) (t + 1)] < d[(size_t) t]) ++t;
                tau = t;
                break;
            }
        if (tau < 0) return 0.0;
        const double a = d[(size_t) (tau - 1)], b = d[(size_t) tau], c = d[(size_t) (tau + 1)];
        const double den = a - 2 * b + c;
        const double t = tau + (std::abs (den) > 1e-12 ? 0.5 * (a - c) / den : 0.0);
        return sr / t;
    }
};
