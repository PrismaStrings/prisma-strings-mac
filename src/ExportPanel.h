#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "AudioEngine.h"
#include "Palette.h"
#include "I18n.h"

// Exportar (mix ou som limpo): musica inteira ou so um trecho, em WAV ou MP3.
// O trecho e o mesmo da onda principal (arrastar na onda ou teclas I e O). Aqui da para ajustar arrastando
// as bordas na onda pequena e ouvir antes de salvar (o trecho todo, so o inicio ou so o final).
class ExportPanel : public juce::Component, private juce::Timer
{
public:
    enum class Mode { mix, di };

    explicit ExportPanel (AudioEngine& e) : eng (e)
    {
        for (auto* t : { &tglTudo, &tglTrecho }) { addAndMakeVisible (t); t->setRadioGroupId (1); }
        for (auto* t : { &tglWav, &tglMp3 })     { addAndMakeVisible (t); t->setRadioGroupId (2); }
        tglTudo.onClick   = [this] { trecho = false; refresh(); };
        tglTrecho.onClick = [this] { if (! trecho) { trecho = true; if (b <= a) { a = 0; b = total; } } refresh(); };
        for (auto* l : { &lblRange, &lblHint })
        {
            addAndMakeVisible (l);
            l->setJustificationType (juce::Justification::centred);
        }
        lblRange.setFont (juce::FontOptions (17.0f, juce::Font::bold));
        lblHint.setFont (juce::FontOptions (13.0f));
        lblHint.setColour (juce::Label::textColourId, juce::Colour (0xffb9b4d0));
        lblHint.setText (TRANS ("Arraste na onda para escolher o trecho ou puxe as bordas. Na tela principal: teclas I (inicio) e O (fim) com a musica tocando."),
                         juce::dontSendNotification);
        for (auto* bt : { &btnOuvir, &btnIni, &btnFim, &btnCancelar, &btnExportar, &btnFechar }) addAndMakeVisible (bt);
        btnOuvir.onClick = [this] { if (previewing) stopPreview(); else preview (rangeA(), rangeB()); };
        btnIni.onClick   = [this] { preview (rangeA(), juce::jmin (rangeB(), rangeA() + (juce::int64) (3.0 * sr))); };
        btnFim.onClick   = [this] { preview (juce::jmax (rangeA(), rangeB() - (juce::int64) (3.0 * sr)), rangeB()); };
        btnOuvir.setTooltip (TRANS ("Toca exatamente o que vai para o arquivo (musica + voce, com o timbre)."));
        btnIni.setTooltip (TRANS ("Toca so os 3 primeiros segundos, para conferir onde o corte comeca."));
        btnFim.setTooltip (TRANS ("Toca so os 3 ultimos segundos, para conferir onde o corte termina."));
        btnCancelar.onClick = [this] { close(); };
        btnFechar.onClick   = [this] { close(); };
        btnExportar.onClick = [this] { doExport(); };
        setWantsKeyboardFocus (true);
    }

    std::function<void (Mode, juce::int64 de, juce::int64 ate, bool mp3)> onExport;   // ate = -1: musica inteira
    std::function<void (juce::int64 a, juce::int64 b)> onRangeChanged;              // devolve o trecho para a onda principal

    void show (Mode m, juce::int64 selA, juce::int64 selB, bool mp3)
    {
        if (eng.isPlaying()) eng.stop();
        mode = m;
        sr = eng.getSampleRate();
        total = mode == Mode::di ? (juce::int64) eng.getTake().size() : eng.getContentLengthSamples();
        trecho = selB > selA && selA < total;
        a = trecho ? juce::jlimit ((juce::int64) 0, total, selA) : 0;
        b = trecho ? juce::jlimit (a, total, selB) : total;
        (mp3 ? tglMp3 : tglWav).setToggleState (true, juce::dontSendNotification);
        tglMp3.setButtonText (TRANS ("MP3 (menor, bom para mandar no WhatsApp)"));
        tglWav.setButtonText (TRANS ("WAV (qualidade maxima)"));
        btnExportar.setButtonText (mode == Mode::mix ? TRANS ("Exportar") : TRANS ("Salvar"));
        buildPeaks();
        // durante a escuta o Prisma toca normal: sem repetir trecho e na velocidade 100%
        savedLoop = eng.loopOn.load(); savedSpeed = eng.speed.load();
        refresh();
        setVisible (true);
        toFront (true);
        grabKeyboardFocus();
    }

    void close()
    {
        stopPreview();
        eng.loopOn = savedLoop; eng.speed = savedSpeed;
        setVisible (false);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (0.62f));
        auto c = card.toFloat();
        for (int i = 4; i >= 1; --i)
        {
            g.setGradientFill (palette::titleGradient (c.getX(), c.getRight(), c.getY()));
            g.setOpacity (0.05f * i);
            g.fillRoundedRectangle (c.expanded ((float) (5 - i) * 3.0f), 18.0f);
        }
        g.setOpacity (1.0f);
        g.setColour (juce::Colour (0xff18152a));
        g.fillRoundedRectangle (c, 14.0f);
        g.setGradientFill (palette::titleGradient (c.getX(), c.getRight(), c.getY()));
        g.drawRoundedRectangle (c.reduced (1.0f), 14.0f, 2.0f);

        auto t = card.reduced (24, 0).withTrimmedTop (16).withHeight (36);
        g.setGradientFill (palette::titleGradient ((float) t.getX() + 150, (float) t.getRight() - 150, 0));
        g.setFont (juce::FontOptions (26.0f, juce::Font::bold));
        g.drawText (mode == Mode::mix ? TRANS ("Exportar mix") : TRANS ("Salvar som limpo"), t, juce::Justification::centred);
        g.setColour (juce::Colour (0xffb9b4d0));
        g.setFont (juce::FontOptions (14.0f));
        g.drawText (eng.backingName.isNotEmpty() ? eng.backingName : juce::String (TRANS ("Minha gravacao")),
                    t.translated (0, 34).withHeight (20), juce::Justification::centred);

        // onda pequena: a musica inteira, com o trecho aceso
        auto w = waveArea.toFloat();
        g.setColour (juce::Colour (0xff0f0c1c));
        g.fillRoundedRectangle (w, 8.0f);
        const float mid = w.getCentreY(), half = w.getHeight() * 0.44f;
        const float xa = sampleToX (rangeA()), xb = sampleToX (rangeB());
        const auto on = juce::Colour (0xff39e05a), off = juce::Colour (0xff4a4560);
        for (int x = 0; x < waveArea.getWidth(); ++x)
        {
            const size_t i = (size_t) ((double) x / waveArea.getWidth() * (double) peaks.size());
            const float v = i < peaks.size() ? peaks[i] : 0.0f;
            const float px = w.getX() + (float) x;
            g.setColour (px >= xa && px <= xb ? on : off);
            g.drawVerticalLine ((int) px, mid - v * half, mid + v * half + 1.0f);
        }
        if (trecho)
        {
            g.setColour (juce::Colour (0xffff9100));
            for (float x : { xa, xb })
            {
                g.fillRect (x - 1.0f, w.getY(), 2.0f, w.getHeight());
                g.fillRoundedRectangle (x - 6.0f, w.getY() - 2.0f, 12.0f, 10.0f, 3.0f);   // alca para puxar
            }
            g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
            g.drawText (fmt (rangeA()), (int) xa - 60, (int) w.getBottom() + 2, 120, 16, juce::Justification::centred);
            g.drawText (fmt (rangeB()), (int) xb - 60, (int) w.getBottom() + 2, 120, 16, juce::Justification::centred);
        }
        if (previewing)
        {
            const float x = sampleToX ((juce::int64) (eng.getPositionSeconds() * sr));
            g.setColour (juce::Colours::white);
            g.fillRect (x - 1.0f, w.getY(), 2.0f, w.getHeight());
        }
    }

    void resized() override
    {
        card = getLocalBounds().withSizeKeepingCentre (juce::jmin (760, getWidth() - 40), juce::jmin (500, getHeight() - 30));
        btnFechar.setBounds (card.getRight() - 44, card.getY() + 12, 32, 28);
        auto r = card.reduced (28, 0).withTrimmedTop (82);
        waveArea = r.removeFromTop (96);
        r.removeFromTop (22);
        auto row = r.removeFromTop (28);
        tglTudo.setBounds (row.removeFromLeft (row.getWidth() / 2).reduced (40, 0));
        tglTrecho.setBounds (row.reduced (40, 0));
        r.removeFromTop (6);
        lblRange.setBounds (r.removeFromTop (26));
        lblHint.setBounds (r.removeFromTop (34));
        r.removeFromTop (6);
        row = r.removeFromTop (34);
        const int bw = 170, gap = 12;
        auto bx = row.withSizeKeepingCentre (bw * 3 + gap * 2, 34);
        btnOuvir.setBounds (bx.removeFromLeft (bw)); bx.removeFromLeft (gap);
        btnIni.setBounds (bx.removeFromLeft (bw)); bx.removeFromLeft (gap);
        btnFim.setBounds (bx);
        r.removeFromTop (14);
        row = r.removeFromTop (28);
        tglWav.setBounds (row.removeFromLeft (row.getWidth() / 2).reduced (20, 0));
        tglMp3.setBounds (row.reduced (20, 0));
        auto bottom = card.reduced (28, 0).removeFromBottom (58).withTrimmedBottom (16);
        btnExportar.setBounds (bottom.removeFromRight (160));
        bottom.removeFromRight (12);
        btnCancelar.setBounds (bottom.removeFromRight (130));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! card.contains (e.getPosition())) { close(); return; }
        if (! waveArea.expanded (0, 8).contains (e.getPosition()) || total <= 0) { drag = Drag::none; return; }
        const float x = (float) e.x;
        if (trecho && std::abs (x - sampleToX (a)) <= 7.0f)      drag = Drag::edgeA;
        else if (trecho && std::abs (x - sampleToX (b)) <= 7.0f) drag = Drag::edgeB;
        else { drag = Drag::fresh; anchor = xToSample (x); }
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (drag == Drag::none) return;
        const auto s = xToSample ((float) e.x);
        if (drag == Drag::edgeA)      a = juce::jmin (s, b);
        else if (drag == Drag::edgeB) b = juce::jmax (s, a);
        else if (std::abs (e.getDistanceFromDragStartX()) > 3) { a = juce::jmin (anchor, s); b = juce::jmax (anchor, s); trecho = true; }
        refresh();
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        if (drag != Drag::none && trecho && b > a && onRangeChanged) onRangeChanged (a, b);
        drag = Drag::none;
    }

    bool keyPressed (const juce::KeyPress& k) override
    {
        if (k == juce::KeyPress::escapeKey) { close(); return true; }
        if (k == juce::KeyPress::spaceKey)  { btnOuvir.triggerClick(); return true; }
        if (k == juce::KeyPress::returnKey) { doExport(); return true; }
        return true;   // com a tela aberta, as teclas nao vao para o Prisma por tras
    }

    static juce::String fmt (double sec)
    {
        sec = juce::jmax (0.0, sec);
        const int m = (int) (sec / 60.0);
        return juce::String (m) + ":" + juce::String (sec - m * 60.0, 1).paddedLeft ('0', 4);
    }

private:
    enum class Drag { none, edgeA, edgeB, fresh };

    juce::String fmt (juce::int64 s) const { return fmt ((double) s / sr); }
    juce::int64 rangeA() const { return trecho ? a : 0; }
    juce::int64 rangeB() const { return trecho ? b : total; }
    float sampleToX (juce::int64 s) const
    {
        return (float) waveArea.getX() + (total > 0 ? (float) ((double) s / (double) total * waveArea.getWidth()) : 0.0f);
    }
    juce::int64 xToSample (float x) const
    {
        const double f = juce::jlimit (0.0, 1.0, (x - (double) waveArea.getX()) / juce::jmax (1, waveArea.getWidth()));
        return (juce::int64) (f * (double) total);
    }

    void buildPeaks()
    {
        const int n = 700;
        peaks.assign ((size_t) n, 0.0f);
        if (total <= 0) return;
        const auto& bk = eng.getBacking();
        const auto& tk = eng.getTake();
        const bool useBacking = bk.getNumSamples() > 0;   // no som limpo tambem: a musica ajuda a achar o ponto
        const float* l = useBacking ? bk.getReadPointer (0) : nullptr;
        const float* r = useBacking && bk.getNumChannels() > 1 ? bk.getReadPointer (1) : l;
        for (juce::int64 s = 0; s < total; s += 3)
        {
            float v = 0.0f;
            if (l != nullptr && s < bk.getNumSamples()) v = juce::jmax (std::abs (l[s]), std::abs (r[s]));
            if ((size_t) s < tk.size()) v = juce::jmax (v, std::abs (tk[(size_t) s]));
            auto& p = peaks[(size_t) (s * n / total)];
            p = juce::jmax (p, v);
        }
        const float mx = *std::max_element (peaks.begin(), peaks.end());
        if (mx > 0.0f) for (auto& p : peaks) p /= mx;
    }

    void refresh()
    {
        tglTudo.setButtonText (tr ("Musica inteira (%1)", fmt (total)));
        tglTrecho.setButtonText (TRANS ("So o trecho"));
        (trecho ? tglTrecho : tglTudo).setToggleState (true, juce::dontSendNotification);
        lblRange.setText (trecho ? tr ("De %1 ate %2   =   %3", fmt (a), fmt (b), fmt (b - a))
                                 : tr ("Musica inteira: %1", fmt (total)), juce::dontSendNotification);
        lblRange.setColour (juce::Label::textColourId, trecho ? juce::Colour (0xffff9100) : juce::Colours::white);
        btnOuvir.setButtonText (previewing ? TRANS ("Parar") : (trecho ? TRANS ("Ouvir o trecho") : TRANS ("Ouvir")));
        btnIni.setButtonText (TRANS ("Ouvir o inicio (3 s)"));
        btnFim.setButtonText (TRANS ("Ouvir o final (3 s)"));
        btnExportar.setEnabled (rangeB() - rangeA() >= (juce::int64) (0.1 * sr));
        repaint();
    }

    void preview (juce::int64 from, juce::int64 to)
    {
        if (to <= from) return;
        if (eng.isPlaying()) eng.stop();
        eng.loopOn = false;
        eng.speed = 1.0f;
        eng.setPositionSeconds ((double) from / sr);
        eng.play();
        previewEnd = to;
        previewing = true;
        startTimerHz (30);
        refresh();
    }
    void stopPreview()
    {
        if (! previewing) return;
        previewing = false;
        stopTimer();
        if (eng.isPlaying()) eng.stop();
        eng.setPositionSeconds (eng.cursorSec);
        refresh();
    }
    void timerCallback() override
    {
        if (! eng.isPlaying() || (juce::int64) (eng.getPositionSeconds() * sr) >= previewEnd) stopPreview();
        else repaint (waveArea.expanded (2));
    }

    void doExport()
    {
        if (! btnExportar.isEnabled()) return;
        const auto de = rangeA(), ate = trecho ? b : (juce::int64) -1;
        const bool mp3 = tglMp3.getToggleState();
        if (trecho && onRangeChanged) onRangeChanged (a, b);
        const auto m = mode;
        close();
        if (onExport) onExport (m, de, ate, mp3);
    }

    AudioEngine& eng;
    Mode mode = Mode::mix;
    double sr = 48000.0;
    juce::int64 total = 0, a = 0, b = 0, anchor = 0, previewEnd = 0;
    bool trecho = false, previewing = false, savedLoop = false;
    float savedSpeed = 1.0f;
    Drag drag = Drag::none;
    std::vector<float> peaks;
    juce::Rectangle<int> card, waveArea;
    juce::ToggleButton tglTudo, tglTrecho, tglWav, tglMp3;
    juce::Label lblRange, lblHint;
    juce::TextButton btnOuvir, btnIni, btnFim, btnCancelar { TRANS ("Cancelar") }, btnExportar { TRANS ("Exportar") }, btnFechar { "X" };
};
